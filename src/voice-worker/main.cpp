#include "voice-worker/voice_worker.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("modern-ime-voice-worker"));
    app.setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("source"), QStringLiteral("PipeWire source name"), QStringLiteral("source")});
    parser.addOption({QStringLiteral("model"), QStringLiteral("Installed local model identifier"), QStringLiteral("model")});
    parser.process(app);

    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return 1;
    const auto service = QStringLiteral("org.modernime.Service1");
    QDBusServiceWatcher watcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange);
    QObject::connect(&watcher, &QDBusServiceWatcher::serviceOwnerChanged, &app, &QCoreApplication::quit);
    bus.connect({}, QStringLiteral("/org/freedesktop/DBus/Local"), QStringLiteral("org.freedesktop.DBus.Local"),
                QStringLiteral("Disconnected"), &app, SLOT(quit()));
    const auto owner = bus.interface()->serviceOwner(service);
    if (!owner.isValid() || owner.value().isEmpty()) return 1;

    modernime::VoiceWorker worker(parser.value(QStringLiteral("source")), parser.value(QStringLiteral("model")), owner.value());
    if (!bus.registerObject(QStringLiteral("/org/modernime/VoiceWorker1"), &worker, QDBusConnection::ExportAllSlots) ||
        !bus.registerService(QStringLiteral("org.modernime.VoiceWorker1"))) return 1;
    return app.exec();
}
