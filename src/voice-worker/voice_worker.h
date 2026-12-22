#pragma once

#include "contracts/contracts.h"
#include "contracts/audio_health.h"
#include "voice-worker/sherpa_api.h"

#include <QDBusContext>
#include <QDeadlineTimer>
#include <QObject>
#include <QElapsedTimer>
#include <QTimer>

#include <pipewire/pipewire.h>

#include <atomic>
#include <array>
#include <future>
#include <optional>
#include <string>

struct spa_hook;

namespace modernime {

class VoiceWorker final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.modernime.VoiceWorker1")
public:
    VoiceWorker(QString source, QString modelId, QString serviceOwner, QObject *parent = nullptr);
    ~VoiceWorker() override;
    static void process(void *data);
    static void stateChanged(void *data, pw_stream_state oldState, pw_stream_state state, const char *error);
public slots:
    bool Warmup();
    bool Start(const QString &sessionId, qulonglong focusGeneration);
    bool Stop(const QString &sessionId);
    bool Cancel(const QString &sessionId);
    QString GetResult(const QString &sessionId) const;
    QString Status();
private:
    bool authorized() const;
    bool rejectRequest(const QString &session, qulonglong generation);
    void sendEvent(const QString &serialized) const;
    void publishMeter();
    void finishSession();
    void releaseSession();
    bool failSession(ErrorCode error);
    void clearAudio();
    void pauseCapture();
    bool canCapture() const;
    bool openStream();
    bool connectStream();
    bool setStreamActive(bool active, QDeadlineTimer deadline);
    void closeStream();
    void resetCaptureCounters();
    bool reconnectSilentStream();
    bool openRecognizer(ErrorCode *error);
    bool loadRuntime(ErrorCode *error);
    std::optional<ErrorCode> prepareModel();
    std::optional<ErrorCode> finishWarmup();
    bool prepareDecoder();
    void finalizeRecognition();
    bool openVad();
    void closeVad();
    bool openPunctuation();
    void closePunctuation();
    std::string punctuate(const std::string &text);
    void closeRecognitionStream();
    void closeRecognizer();
    void decodeAudio(size_t maximumChunks);
    void updateTranscript();
    void publish(VoiceState state, std::string text = {}, std::optional<ErrorCode> error = std::nullopt);
    static constexpr size_t kAudioRingFrames = 16'000 * 30;
    static constexpr size_t kDecodeChunkFrames = 3'200;
    const QString service_owner_;
    const QString source_;
    QString model_id_;
    QString session_id_;
    qulonglong focus_generation_ = 0;
    QTimer meter_timer_;
    QTimer result_expiry_;
    QElapsedTimer finalization_timer_;
    QElapsedTimer last_progress_;
    uint64_t previous_frames_ = 0;
    float input_gain_ = 1.0F;
    std::atomic<float> level_{0.0F};
    std::atomic<float> peak_{0.0F};
    std::atomic<uint64_t> frames_{0};
    std::atomic<uint64_t> speech_frames_{0};
    std::atomic<uint64_t> write_sequence_{0};
    std::atomic<uint64_t> read_sequence_{0};
    std::atomic<bool> accepting_samples_{false};
    std::atomic<bool> audio_overrun_{false};
    std::atomic<int> stream_state_{PW_STREAM_STATE_UNCONNECTED};
    std::atomic<bool> warming_up_{false};
    std::atomic<qint64> warmup_ms_{-1};
    std::atomic<qint64> start_latency_ms_{-1};
    std::atomic<qint64> finalization_ms_{-1};
    std::atomic<uint64_t> punctuation_failures_{0};
    std::atomic<int> last_result_chars_{0};
    std::atomic<int> last_error_{-1};
    std::atomic<uint64_t> silent_stream_recoveries_{0};
    SilentCaptureMonitor silent_capture_monitor_;
    bool vad_speech_detected_ = false;
    bool hotwords_enabled_ = false;
    std::array<float, kAudioRingFrames> audio_ring_{};
    std::array<float, kDecodeChunkFrames> decode_buffer_{};
    std::string transcript_;
    QString final_result_;
    bool listening_ = false;
    bool finalizing_ = false;
    pw_thread_loop *loop_ = nullptr;
    pw_context *context_ = nullptr;
    pw_core *core_ = nullptr;
    pw_stream *stream_ = nullptr;
    ::spa_hook *stream_listener_opaque_ = nullptr;
    SherpaApi sherpa_;
    const SherpaOnnxOnlineRecognizer *recognizer_ = nullptr;
    const SherpaOnnxOnlineStream *recognition_stream_ = nullptr;
    const SherpaOnnxVoiceActivityDetector *vad_ = nullptr;
    const SherpaOnnxOfflinePunctuation *punctuation_ = nullptr;
    std::future<std::optional<ErrorCode>> warmup_future_;
};

} // namespace modernime
