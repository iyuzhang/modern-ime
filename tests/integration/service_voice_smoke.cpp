#include "contracts/contracts.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>

#include <stdexcept>

namespace {
constexpr auto kService = "org.modernime.Service1";
constexpr auto kServicePath = "/org/modernime/Service1";
constexpr auto kWorker = "org.modernime.VoiceWorker1";
constexpr auto kWorkerPath = "/org/modernime/VoiceWorker1";

class TestWorker final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.VoiceWorker1")
public slots:
    bool Start(const QString &id, qulonglong generation) {
        event_ = {};
        event_.session_id = id.toStdString();
        event_.focus_generation = generation;
        if (id == QStringLiteral("error")) {
            event_.error = modernime::ErrorCode::ModelMissing;
            publish(modernime::VoiceState::Error);
            return false;
        }
        event_.text = "下午三点半";
        publish(modernime::VoiceState::Listening);
        return true;
    }

    bool Stop(const QString &id) {
        if (event_.session_id != id.toStdString()) return false;
        event_.text = "下午三点半，百分之三点五。";
        publish(modernime::VoiceState::Review);
        return true;
    }

    bool Cancel(const QString &) { return true; }

private:
    void publish(modernime::VoiceState state) {
        event_.state = state;
        auto signal = QDBusMessage::createTargetedSignal(message().service(), kWorkerPath, kWorker, QStringLiteral("Event"));
        signal << QString::fromStdString(modernime::serialize(event_));
        connection().send(signal);
    }

    modernime::VoiceEvent event_;
};

class Listener final : public QObject {
    Q_OBJECT
public:
    QStringList events;

public slots:
    void receive(const QString &json) { events.push_back(json); }
};

class VoicePanel final : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.UI1")
public:
    int updates = 0;
    int hides = 0;
    QString lastEvent;

public slots:
    void ShowVoiceEvent(const QString &event) {
        ++updates;
        lastEvent = event;
    }
    void HideSession(const QString &) { ++hides; }
};

void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

bool eventually(const auto &predicate, int timeout = 4000) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout) {
        QCoreApplication::processEvents();
        if (predicate()) return true;
        QThread::msleep(20);
    }
    return false;
}

QVariant call(const QDBusConnection &bus, const QString &method, const QVariantList &args = {}) {
    auto message = QDBusMessage::createMethodCall(kService, kServicePath, kService, method);
    message.setArguments(args);
    const auto reply = bus.call(message, QDBus::Block, 5000);
    check(reply.type() == QDBusMessage::ReplyMessage, "service request failed");
    return reply.arguments().value(0);
}

bool start(const QDBusConnection &bus, const QString &id) {
    return call(bus, "StartVoice", {id, QVariant::fromValue<qulonglong>(42)}).toBool();
}

void prepareService(const QString &binary, QProcess &service, const QString &home) {
    const auto app = home + "/modern-ime-service";
    check(QFile::copy(binary, app), "copying service failed");
    check(QFile::link(QCoreApplication::applicationFilePath(), home + "/modern-ime-voice-worker"), "linking fixture failed");
    QFile pactl(home + "/pactl");
    check(pactl.open(QIODevice::WriteOnly), "opening probe fixture failed");
    pactl.write("#!/bin/sh\necho '1 test.source'\n");
    pactl.close();
    check(pactl.setPermissions(QFile::ReadOwner | QFile::ExeOwner), "chmod failed");
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("HOME", home);
    env.insert("PATH", home + ":/usr/bin:/bin");
    for (const auto *name : {"XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME", "XDG_RUNTIME_DIR"}) {
        env.insert(name, home + "/" + name);
    }
    service.setProcessEnvironment(env);
    service.setProcessChannelMode(QProcess::ForwardedChannels);
    service.start(app);
    check(service.waitForStarted(1000), "starting service failed");
}

int runTests(const QString &binary, bool expiry) {
    const auto owner = QDBusConnection::sessionBus();
    auto second = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "observer");
    QTemporaryDir dir;
    check(dir.isValid(), "temporary directory unavailable");
    QProcess service;
    prepareService(binary, service, dir.path());
    check(eventually([&] { return owner.interface()->isServiceRegistered(kService).value(); }), "service did not register");
    check(!start(owner, "inactive"), "accepted a non-Fcitx process");
    auto fcitx = owner;
    check(fcitx.registerService("org.fcitx.Fcitx5"), "could not claim test Fcitx name");
    VoicePanel panel;
    check(second.registerService("org.modernime.UI1"), "could not claim panel name");
    check(second.registerObject("/org/modernime/UI1", &panel, QDBusConnection::ExportAllSlots), "panel fixture failed");
    Listener client, observer;
    check(fcitx.connect(kService, kServicePath, kService, "VoiceUpdated", &client, SLOT(receive(QString))), "client listener failed");
    check(second.connect(kService, kServicePath, kService, "VoiceUpdated", &observer, SLOT(receive(QString))), "observer listener failed");
    check(!call(owner, "UpdateConfig", {R"({"protocol_version":1,"microphone":"speaker.monitor"})"}).toBool(),
          "accepted an output monitor");
    check(call(owner, "UpdateConfig", {R"({"protocol_version":1,"microphone":"test.source"})"}).toBool(), "setup failed");
    check(!start(owner, "error"), "worker failure not reported");
    check(eventually([&] { return client.events.join("").contains("ModelMissing"); }), "worker error overwritten");
    check(start(owner, "first"), "first session did not start");
    check(eventually([&] { return client.events.join("").contains("下午三点半"); }), "preview was reformatted");
    check(call(owner, "UpdateConfig", {R"({"protocol_version":1,"voice_format_numbers":false})"}).toBool(),
          "could not disable formatting");
    check(!call(second, "CancelVoice", {"first"}).toBool(), "observer could cancel a session");
    check(!call(second, "StopVoice", {"first"}).toBool(), "observer could stop a session");
    check(!call(owner, "UpsertLexeme", {R"({"reading":"nihao","output":"你好"})"}).toString().isEmpty(),
          "hotword update failed");
    check(call(owner, "StopVoice", {"first"}).toBool(), "hotword update interrupted capture");
    const auto formatted = QStringLiteral("下午3:30，3.5%。");
    check(eventually([&] { return client.events.join("").contains(formatted); }), "client transcript not formatted");
    const auto result = call(owner, "GetVoiceResult", {"first"}).toString();
    check(result.contains(formatted) && client.events.contains(result), "stored and delivered results differ");
    check(eventually([&] { return panel.lastEvent == result; }), "panel and client results differ");
    check(call(second, "GetVoiceResult", {"first"}).toString().isEmpty(), "observer could read final transcript");
    check(call(owner, "CancelVoice", {"first"}).toBool(), "owner could not discard result");
    check(call(owner, "GetVoiceResult", {"first"}).toString().isEmpty(), "cancelled result still available");

    check(eventually([&] { return panel.updates > 0 && panel.hides == 1; }), "external feedback unavailable");
    const auto updates = panel.updates;
    client.events.clear();
    check(call(owner, "StartVoiceForInputPanel", {"native", QVariant::fromValue<qulonglong>(42)}).toBool(),
          "native session did not start");
    check(call(owner, "UpdateConfig", {R"({"protocol_version":1,"voice_format_numbers":true})"}).toBool(),
          "could not re-enable formatting");
    check(call(owner, "StopVoice", {"native"}).toBool(), "native session did not stop");
    check(eventually([&] { return client.events.join("").contains("下午三点半，百分之三点五。"); }),
          "format preference changed during capture");
    check(client.events.contains(call(owner, "GetVoiceResult", {"native"}).toString()), "native result mismatch");
    check(call(owner, "CancelVoice", {"native"}).toBool(), "could not discard native result");
    QCoreApplication::processEvents();
    check(panel.updates == updates && panel.hides == 1, "native dictation contacted the external panel");

    check(start(owner, "second"), "second session did not start");
    check(call(owner, "StopVoice", {"second"}).toBool(), "second session did not stop");
    check(eventually([&] { return !call(owner, "GetVoiceResult", {"second"}).toString().isEmpty(); }), "second result missing");
    if (expiry) {
        QThread::sleep(32);
        check(call(owner, "GetVoiceResult", {"second"}).toString().isEmpty(), "result did not expire");
    }
    const auto name = QStringLiteral("temporary-client");
    {
        const auto temporary = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
        check(start(temporary, "temporary"), "temporary session did not start");
        check(call(owner, "GetVoiceResult", {"second"}).toString().isEmpty(), "new session did not clear previous result");
    }
    QDBusConnection::disconnectFromBus(name);
    check(eventually([&] { return start(owner, "after-disconnect"); }), "disconnected client retained the microphone");
    check(call(owner, "UpdateConfig", {R"({"protocol_version":1,"microphone":""})"}).toBool(), "clear device failed");
    check(eventually([&] { return !owner.interface()->isServiceRegistered(kWorker).value(); }), "worker still active");
    check(observer.events.isEmpty(), "transcript was broadcast on the session bus");
    call(owner, "Shutdown");
    check(service.waitForFinished(2000), "service shutdown failed");
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--source")) {
        TestWorker worker;
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerObject(kWorkerPath, &worker, QDBusConnection::ExportAllSlots) || !bus.registerService(kWorker)) return 2;
        return app.exec();
    }
    try {
        return runTests(app.arguments().at(1), app.arguments().contains("--expiry"));
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
}

#include "service_voice_smoke.moc"
