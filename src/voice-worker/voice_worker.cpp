#include "voice-worker/voice_worker.h"

#include "contracts/voice_model.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonDocument>
#include <QJsonObject>

#include <utility>

namespace modernime {
namespace {
constexpr float kBluetoothInputGain = 4.0F;
constexpr int kCaptureStallMs = 1'000;
constexpr int kResultLifetimeMs = 30'000;
}

VoiceWorker::VoiceWorker(QString source, QString modelId, QString serviceOwner, QObject *parent)
    : QObject(parent), service_owner_(std::move(serviceOwner)), source_(std::move(source)),
      model_id_(isValidVoiceModelId(modelId) ? std::move(modelId) : QString::fromLatin1(kDefaultVoiceModel)) {
    input_gain_ = source_.startsWith(QStringLiteral("bluez_input.")) ? kBluetoothInputGain : 1.0F;
    meter_timer_.setInterval(200);
    connect(&meter_timer_, &QTimer::timeout, this, &VoiceWorker::publishMeter);
    result_expiry_.setSingleShot(true);
    connect(&result_expiry_, &QTimer::timeout, this, [this] { final_result_.clear(); });
    pw_init(nullptr, nullptr);
}

VoiceWorker::~VoiceWorker() {
    closeStream();
    clearAudio();
    finishWarmup();
    closePunctuation();
    closeVad();
    closeRecognizer();
    pw_deinit();
}

bool VoiceWorker::Warmup() {
    if (!authorized() || !canCapture()) return false;
    if (listening_ || finalizing_) return true;
    return connectStream() && !prepareModel();
}

bool VoiceWorker::Start(const QString &sessionId, qulonglong focusGeneration) {
    if (!authorized()) return false;
    if (sessionId.isEmpty() || finalizing_) return rejectRequest(sessionId, focusGeneration);
    if (listening_) {
        if (session_id_ == sessionId && focus_generation_ == focusGeneration) return true;
        return rejectRequest(sessionId, focusGeneration);
    }

    QElapsedTimer startTimer;
    startTimer.start();
    session_id_ = sessionId;
    focus_generation_ = focusGeneration;
    resetCaptureCounters();
    silent_capture_monitor_.reset();
    last_error_.store(-1, std::memory_order_relaxed);
    last_result_chars_.store(0, std::memory_order_relaxed);
    vad_speech_detected_ = false;
    transcript_.clear();
    final_result_.clear();
    result_expiry_.stop();
    publish(VoiceState::Starting);

    // Capture the first syllable while the recognizer loads in the background.
    if (!openStream()) return failSession(ErrorCode::AudioDeviceMissing);
    if (const auto error = prepareModel()) return failSession(*error);
    listening_ = true;
    meter_timer_.start();
    start_latency_ms_.store(startTimer.elapsed(), std::memory_order_relaxed);
    publish(VoiceState::Listening);
    return true;
}

bool VoiceWorker::Stop(const QString &sessionId) {
    if (!authorized()) return false;
    if (sessionId != session_id_) return rejectRequest(sessionId, 0);
    if (finalizing_) return true;
    if (!listening_) return rejectRequest(sessionId, focus_generation_);

    finalization_timer_.start();
    const auto state = stream_state_.load(std::memory_order_acquire);
    if (state != PW_STREAM_STATE_STREAMING) return failSession(ErrorCode::AudioDeviceMissing);
    pauseCapture();
    listening_ = false;
    finalizing_ = true;
    publish(VoiceState::Finalizing, previewVoiceTranscript(transcript_));
    const auto minimum = silent_capture_monitor_.recoveryAttempted() ? 1ULL : 1'600ULL;
    if (isDigitallySilentCapture(frames_.load(), peak_.load(), minimum)) {
        failSession(ErrorCode::AudioStreamSilent);
        return true;
    }
    if (warming_up_.load(std::memory_order_acquire)) meter_timer_.start();
    else finishSession();
    return true;
}

bool VoiceWorker::Cancel(const QString &sessionId) {
    if (!authorized() || sessionId != session_id_ || sessionId.isEmpty()) return false;
    if (listening_) pauseCapture();
    releaseSession();
    final_result_.clear();
    result_expiry_.stop();
    publish(VoiceState::Idle);
    return true;
}

QString VoiceWorker::GetResult(const QString &sessionId) const {
    return authorized() && sessionId == session_id_ ? final_result_ : QString{};
}

QString VoiceWorker::Status() {
    if (!authorized()) return {};
    QJsonObject value;
    const bool warmingUp = warming_up_.load(std::memory_order_acquire);
    value.insert(QStringLiteral("source"), source_);
    value.insert(QStringLiteral("model_id"), model_id_);
    value.insert(QStringLiteral("listening"), listening_);
    value.insert(QStringLiteral("finalizing"), finalizing_);
    value.insert(QStringLiteral("frames"), static_cast<qint64>(frames_.load(std::memory_order_relaxed)));
    value.insert(QStringLiteral("audio_seconds"), static_cast<double>(frames_.load(std::memory_order_relaxed)) / 16'000.0);
    value.insert(QStringLiteral("speech_frames"), static_cast<qint64>(speech_frames_.load(std::memory_order_relaxed)));
    value.insert(QStringLiteral("level"), level_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("peak"), peak_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("input_gain"), input_gain_);
    value.insert(QStringLiteral("audio_overrun"), audio_overrun_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("digital_silence"), isDigitallySilentCapture(frames_.load(std::memory_order_relaxed), peak_.load(std::memory_order_relaxed)));
    value.insert(QStringLiteral("silent_stream_recoveries"), static_cast<qint64>(silent_stream_recoveries_.load(std::memory_order_relaxed)));
    value.insert(QStringLiteral("silent_stream_recovery_attempted"), silent_capture_monitor_.recoveryAttempted());
    value.insert(QStringLiteral("stream_state"), QString::fromLatin1(pw_stream_state_as_string(static_cast<pw_stream_state>(stream_state_.load(std::memory_order_relaxed)))));
    value.insert(QStringLiteral("warming_up"), warmingUp);
    value.insert(QStringLiteral("recognizer_loaded"), !warmingUp && recognizer_ != nullptr);
    value.insert(QStringLiteral("vad_loaded"), !warmingUp && vad_ != nullptr);
    value.insert(QStringLiteral("vad_speech_detected"), vad_speech_detected_);
    value.insert(QStringLiteral("punctuation_loaded"), !warmingUp && punctuation_ != nullptr);
    value.insert(QStringLiteral("hotwords_enabled"), !warmingUp && hotwords_enabled_);
    value.insert(QStringLiteral("warmup_ms"), warmup_ms_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("start_latency_ms"), start_latency_ms_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("finalization_ms"), finalization_ms_.load(std::memory_order_relaxed));
    value.insert(QStringLiteral("punctuation_failures"), static_cast<qint64>(punctuation_failures_.load(std::memory_order_relaxed)));
    value.insert(QStringLiteral("last_result_chars"), last_result_chars_.load(std::memory_order_relaxed));
    const int lastError = last_error_.load(std::memory_order_relaxed);
    value.insert(QStringLiteral("last_error"), lastError < 0 ? QString{} : QString::fromStdString(errorCodeName(static_cast<ErrorCode>(lastError))));
    return QJsonDocument(value).toJson(QJsonDocument::Compact);
}

bool VoiceWorker::authorized() const {
    return calledFromDBus() && message().service() == service_owner_;
}

bool VoiceWorker::rejectRequest(const QString &session, qulonglong generation) {
    VoiceEvent event;
    event.session_id = session.toStdString();
    event.focus_generation = generation;
    event.state = VoiceState::Error;
    event.error = ErrorCode::InvalidRequest;
    sendEvent(QString::fromUtf8(serialize(event)));
    return false;
}

void VoiceWorker::sendEvent(const QString &serialized) const {
    auto signal = QDBusMessage::createTargetedSignal(service_owner_, QStringLiteral("/org/modernime/VoiceWorker1"),
                                                     QStringLiteral("org.modernime.VoiceWorker1"), QStringLiteral("Event"));
    signal << serialized;
    QDBusConnection::sessionBus().send(signal);
}

void VoiceWorker::publish(VoiceState state, std::string text, std::optional<ErrorCode> error) {
    if (state == VoiceState::Review) {
        last_result_chars_.store(QString::fromStdString(text).size(), std::memory_order_relaxed);
        last_error_.store(-1, std::memory_order_relaxed);
    } else if (state == VoiceState::Error) {
        last_result_chars_.store(0, std::memory_order_relaxed);
        last_error_.store(static_cast<int>(error.value_or(ErrorCode::InvalidRequest)), std::memory_order_relaxed);
    }
    VoiceEvent event{.session_id = session_id_.toStdString(), .focus_generation = focus_generation_, .state = state,
                     .text = std::move(text), .level = level_.load(std::memory_order_relaxed),
                     .stability = state == VoiceState::Review ? 1.0F : 0.0F, .error = error};
    const auto serialized = QString::fromUtf8(serialize(event));
    if (state == VoiceState::Review) {
        final_result_ = serialized;
        result_expiry_.start(kResultLifetimeMs);
    }
    sendEvent(serialized);
}

void VoiceWorker::publishMeter() {
    if (finalizing_) {
        if (!warming_up_.load(std::memory_order_acquire)) finishSession();
        return;
    }
    if (!listening_) return;
    const auto frames = frames_.load(std::memory_order_acquire);
    if (frames != previous_frames_) {
        previous_frames_ = frames;
        last_progress_.restart();
    }
    if (stream_state_.load(std::memory_order_acquire) != PW_STREAM_STATE_STREAMING ||
        last_progress_.elapsed() >= kCaptureStallMs) {
        failSession(ErrorCode::AudioDeviceMissing);
        return;
    }
    const auto silentAction = silent_capture_monitor_.observe(frames, peak_.load(std::memory_order_relaxed));
    if (silentAction == SilentCaptureAction::Reconnect) {
        publish(VoiceState::Starting);
        if (!reconnectSilentStream()) failSession(ErrorCode::AudioStreamSilent);
        return;
    }
    if (silentAction == SilentCaptureAction::Fail) {
        failSession(ErrorCode::AudioStreamSilent);
        return;
    }
    if (audio_overrun_.load(std::memory_order_relaxed)) {
        failSession(ErrorCode::AudioBufferOverrun);
        return;
    }
    if (warming_up_.load(std::memory_order_acquire)) return;
    try {
        if (!prepareDecoder()) return;
        decodeAudio(3);
        publish(VoiceState::Listening, previewVoiceTranscript(transcript_));
    } catch (...) {
        failSession(ErrorCode::ModelLoadFailed);
    }
}

void VoiceWorker::finishSession() {
    try {
        if (!prepareDecoder()) return;
        finalizeRecognition();
    } catch (...) {
        failSession(ErrorCode::ModelLoadFailed);
        return;
    }
    releaseSession();
}

void VoiceWorker::releaseSession() {
    meter_timer_.stop();
    if (finalizing_) finalization_ms_.store(finalization_timer_.elapsed(), std::memory_order_relaxed);
    listening_ = false;
    finalizing_ = false;
    closeRecognitionStream();
    if (!warming_up_.load(std::memory_order_acquire) && vad_) sherpa_.vadReset(vad_);
    clearAudio();
    transcript_.clear();
}

bool VoiceWorker::failSession(ErrorCode error) {
    closeStream();
    releaseSession();
    publish(VoiceState::Error, {}, error);
    return false;
}

} // namespace modernime
