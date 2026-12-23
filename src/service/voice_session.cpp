#include "service/service.h"

#include "contracts/fcitx_bus.h"
#include "contracts/logging.h"
#include "contracts/voice_model.h"
#include "language-core/voice_format.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QJsonDocument>

#include <utility>

namespace modernime {
namespace {

constexpr auto kWorker = "org.modernime.VoiceWorker1";
constexpr auto kWorkerPath = "/org/modernime/VoiceWorker1";

bool isFcitxProcess(const QString &sender);
QDBusMessage workerCall(const QString &owner, const QString &method, const QVariantList &args = {});
void updatePanel(const QString &method, const QString &value);

} // namespace

bool Service::StartVoice(const QString &sessionId, qulonglong focusGeneration) {
    return startVoice(sessionId, focusGeneration, false);
}

bool Service::StartVoiceForInputPanel(const QString &sessionId, qulonglong focusGeneration) {
    return startVoice(sessionId, focusGeneration, true);
}

bool Service::startVoice(const QString &sessionId, qulonglong focusGeneration, bool inputPanel) {
    if (!calledFromDBus() || !isFcitxProcess(message().service()) || sessionId.isEmpty() ||
        sessionId.size() > 128 || voice_.active()) return false;
    resetSession();
    voice_.id = sessionId;
    voice_.generation = focusGeneration;
    voice_.input_panel = inputPanel;
    voice_.format_numbers = config_.voice_format_numbers;
    voice_.owner = message().service();
    voice_client_watcher_.setWatchedServices({voice_.owner});
    if (!selectedMicrophoneAvailable()) {
        failSession(ErrorCode::AudioDeviceMissing);
        return false;
    }
    if (!ensureVoiceWorker()) {
        failSession(ErrorCode::ModelLoadFailed);
        return false;
    }
    setDelayedReply(true);
    voice_.pending_start = message();
    if (!worker_owner_.isEmpty()) sendStart();
    return false;
}

bool Service::StopVoice(const QString &sessionId) {
    if (!ownsSession(sessionId) || !voice_.active() || worker_owner_.isEmpty() || voice_.pending_start) return false;
    const auto request = workerCall(worker_owner_, QStringLiteral("Stop"), {sessionId});
    auto *watcher = new QDBusPendingCallWatcher(connection().asyncCall(request, 4'000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, sessionId](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        if (voice_.id == sessionId && voice_.active() && call->isError()) {
            failSession(ErrorCode::RecognizerTooSlow);
            stopWorker();
        }
    });
    return true;
}

bool Service::CancelVoice(const QString &sessionId) {
    if (!ownsSession(sessionId)) return false;
    cancelSession();
    return true;
}

QString Service::GetVoiceResult(const QString &sessionId) {
    return ownsSession(sessionId) ? voice_.result : QString{};
}

void Service::initializeVoice() {
    auto bus = QDBusConnection::sessionBus();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &Service::stopWorker);
    voice_client_watcher_.setConnection(bus);
    voice_client_watcher_.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&voice_client_watcher_, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        if (voice_.owner == name) cancelSession();
    });
    voice_worker_watcher_.setConnection(bus);
    voice_worker_watcher_.setWatchMode(QDBusServiceWatcher::WatchForRegistration);
    voice_worker_watcher_.setWatchedServices({QString::fromLatin1(kWorker)});
    connect(&voice_worker_watcher_, &QDBusServiceWatcher::serviceRegistered, this, &Service::workerReady);
    connect(&voice_worker_, &QProcess::finished, this, &Service::onVoiceWorkerFinished);
    bus.connect(QString::fromLatin1(kWorker), QString::fromLatin1(kWorkerPath), QString::fromLatin1(kWorker),
                QStringLiteral("Event"), this, SLOT(onVoiceEvent(QString)));

    voice_start_timer_.setSingleShot(true);
    connect(&voice_start_timer_, &QTimer::timeout, this, [this] {
        if (voice_.active()) failSession(ErrorCode::ModelLoadFailed);
        stopWorker();
    });
    voice_expiry_timer_.setSingleShot(true);
    connect(&voice_expiry_timer_, &QTimer::timeout, this, &Service::resetSession);
    voice_hotword_refresh_timer_.setSingleShot(true);
    voice_hotword_refresh_timer_.setInterval(30'000);
    connect(&voice_hotword_refresh_timer_, &QTimer::timeout, this, [this] {
        ReloadVoiceModels();
    });
    QTimer::singleShot(0, this, &Service::prewarmVoiceWorker);
}

bool Service::ensureVoiceWorker() {
    if (voice_worker_.state() != QProcess::NotRunning) return true;
    const auto command = QCoreApplication::applicationDirPath() + QStringLiteral("/modern-ime-voice-worker");
    voice_worker_.start(command, {QStringLiteral("--source"), QString::fromStdString(config_.microphone),
                                 QStringLiteral("--model"), QString::fromStdString(config_.model_id)});
    if (!voice_worker_.waitForStarted(500)) {
        logError("service", "voice worker did not start");
        return false;
    }
    voice_start_timer_.start(1'500);
    return true;
}

void Service::workerReady() {
    auto *bus = QDBusConnection::sessionBus().interface();
    const auto owner = bus->serviceOwner(QString::fromLatin1(kWorker));
    if (!owner.isValid()) return;
    const auto pid = bus->servicePid(owner.value());
    if (!pid.isValid() || pid.value() != voice_worker_.processId()) return;
    voice_start_timer_.stop();
    worker_owner_ = owner.value();
    if (voice_.pending_start) sendStart();
    else QDBusConnection::sessionBus().asyncCall(workerCall(worker_owner_, QStringLiteral("Warmup")));
}

void Service::prewarmVoiceWorker() {
    if (voice_.active() || config_.microphone.empty() || !selectedMicrophoneAvailable()) return;
    const auto model = loadVoiceModelSpec(QString::fromStdString((paths_.data / "models" / config_.model_id).string()));
    if (model && model->id == QString::fromStdString(config_.model_id)) ensureVoiceWorker();
}

void Service::sendStart() {
    const auto request = workerCall(worker_owner_, QStringLiteral("Start"), {voice_.id, voice_.generation});
    const auto session = voice_.id;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request, 3'500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, session](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        if (!voice_.pending_start || session != voice_.id) return;
        const QDBusReply<bool> started(call->reply());
        if (!started.isValid() || !started.value()) {
            failSession(ErrorCode::ModelLoadFailed);
            stopWorker();
            return;
        }
        QDBusConnection::sessionBus().send(voice_.pending_start->createReply(true));
        voice_.pending_start.reset();
    });
}

void Service::restartVoiceWorkerForModelConfig() {
    voice_hotword_refresh_timer_.stop();
    if (voice_.active()) {
        worker_reload_pending_ = true;
        return;
    }
    worker_reload_pending_ = false;
    stopWorker();
    QTimer::singleShot(0, this, &Service::prewarmVoiceWorker);
}

void Service::stopWorker() {
    voice_start_timer_.stop();
    worker_owner_.clear();
    if (voice_worker_.state() == QProcess::NotRunning) return;
    voice_worker_.terminate();
    if (!voice_worker_.waitForFinished(750)) {
        voice_worker_.kill();
        voice_worker_.waitForFinished(750);
    }
}

void Service::onVoiceWorkerFinished(int, QProcess::ExitStatus) {
    voice_start_timer_.stop();
    worker_owner_.clear();
    if (voice_.active()) failSession(ErrorCode::ModelLoadFailed);
}

void Service::onVoiceEvent(const QString &serialized) {
    if (!voice_.active()) return;
    auto event = parseVoiceEvent(serialized.toStdString());
    if (!event || event->session_id != voice_.id.toStdString() || event->focus_generation != voice_.generation) return;
    if (voice_.format_numbers && event->state == VoiceState::Review && !event->error)
        event->text = formatVoiceNumbers(event->text);
    publishVoiceEvent(*event);
}

void Service::publishVoiceEvent(const VoiceEvent &event) {
    const auto serialized = QString::fromStdString(serialize(event));
    if (!voice_.input_panel) updatePanel(QStringLiteral("ShowVoiceEvent"), serialized);
    auto signal = QDBusMessage::createTargetedSignal(voice_.owner, QStringLiteral("/org/modernime/Service1"),
                                                     QStringLiteral("org.modernime.Service1"), QStringLiteral("VoiceUpdated"));
    signal << serialized;
    auto bus = QDBusConnection::sessionBus();
    bus.send(signal);
    if (event.state != VoiceState::Review && event.state != VoiceState::Error) return;
    if (event.error) logError("voice", errorCodeName(*event.error));
    voice_.result = serialized;
    if (voice_.pending_start) {
        bus.send(voice_.pending_start->createReply(false));
        voice_.pending_start.reset();
    }
    voice_expiry_timer_.start(30'000);
    if (worker_reload_pending_) restartVoiceWorkerForModelConfig();
}

bool Service::ownsSession(const QString &id) const {
    return calledFromDBus() && !id.isEmpty() && id == voice_.id && message().service() == voice_.owner;
}

void Service::cancelSession() {
    if (!worker_owner_.isEmpty()) {
        QDBusConnection::sessionBus().asyncCall(workerCall(worker_owner_, QStringLiteral("Cancel"), {voice_.id}));
    }
    if (!voice_.input_panel) updatePanel(QStringLiteral("HideSession"), voice_.id);
    resetSession();
    if (worker_reload_pending_) restartVoiceWorkerForModelConfig();
}

void Service::resetSession() {
    if (voice_.pending_start) QDBusConnection::sessionBus().send(voice_.pending_start->createReply(false));
    voice_expiry_timer_.stop();
    voice_client_watcher_.setWatchedServices({});
    voice_ = {};
}

void Service::failSession(ErrorCode code) {
    VoiceEvent event;
    event.session_id = voice_.id.toStdString();
    event.focus_generation = voice_.generation;
    event.state = VoiceState::Error;
    event.error = code;
    publishVoiceEvent(event);
}

QJsonObject Service::voiceWorkerStatus() const {
    if (worker_owner_.isEmpty()) return {};
    const auto reply = QDBusConnection::sessionBus().call(workerCall(worker_owner_, QStringLiteral("Status")), QDBus::Block, 250);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) return {};
    return QJsonDocument::fromJson(reply.arguments().front().toString().toUtf8()).object();
}

namespace {

bool isFcitxProcess(const QString &sender) {
    auto *bus = QDBusConnection::sessionBus().interface();
    const auto fcitx = bus->servicePid(fcitxbus::kService);
    const auto caller = bus->servicePid(sender);
    return fcitx.isValid() && caller.isValid() && fcitx.value() == caller.value();
}

QDBusMessage workerCall(const QString &owner, const QString &method, const QVariantList &args) {
    auto call = QDBusMessage::createMethodCall(owner, QString::fromLatin1(kWorkerPath), QString::fromLatin1(kWorker), method);
    call.setAutoStartService(false);
    call.setArguments(args);
    return call;
}

void updatePanel(const QString &method, const QString &value) {
    auto request = QDBusMessage::createMethodCall(QString::fromLatin1(CANDIDATE_UI_SERVICE), QString::fromLatin1(CANDIDATE_UI_PATH),
                                                  QString::fromLatin1(CANDIDATE_UI_SERVICE), method);
    request << value;
    QDBusConnection::sessionBus().call(request, QDBus::NoBlock);
}

} // namespace
} // namespace modernime
