#include "voice-worker/voice_worker.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/utils/hook.h>

#include <QThread>

#include <algorithm>
#include <cmath>

namespace modernime {
namespace {
constexpr float kSpeechLevel = 0.003F;
constexpr qint64 kStreamReadyTimeoutMs = 3'000;

const pw_stream_events kStreamEvents = [] {
    pw_stream_events events{};
    events.version = PW_VERSION_STREAM_EVENTS;
    events.state_changed = VoiceWorker::stateChanged;
    events.process = VoiceWorker::process;
    return events;
}();

} // namespace

void VoiceWorker::process(void *data) {
    auto *self = static_cast<VoiceWorker *>(data);
    auto *buffer = pw_stream_dequeue_buffer(self->stream_);
    if (!buffer) return;
    auto *spa = buffer->buffer;
    if (self->accepting_samples_.load(std::memory_order_acquire) && spa && spa->n_datas > 0 && spa->datas &&
        spa->datas[0].data && spa->datas[0].chunk) {
        const auto &channel = spa->datas[0];
        const auto offset = std::min(channel.chunk->offset, channel.maxsize);
        const auto bytes = std::min(channel.chunk->size, channel.maxsize - offset);
        const auto count = bytes / sizeof(float);
        const auto *samples = static_cast<const float *>(channel.data) + offset / sizeof(float);
        const bool silence = (channel.chunk->flags & (SPA_CHUNK_FLAG_EMPTY | SPA_CHUNK_FLAG_CORRUPTED)) != 0;
        double sum = 0.0;
        float peak = 0.0F;
        uint64_t speech = 0;
        auto write = self->write_sequence_.load(std::memory_order_relaxed);
        const auto read = self->read_sequence_.load(std::memory_order_acquire);
        for (uint32_t i = 0; i < count; ++i) {
            const float raw = silence || !std::isfinite(samples[i]) ? 0.0F : samples[i];
            const auto sample = std::clamp(raw * self->input_gain_, -1.0F, 1.0F);
            sum += static_cast<double>(sample) * sample;
            peak = std::max(peak, std::abs(sample));
            if (std::abs(sample) >= kSpeechLevel) ++speech;
            if (write - read < kAudioRingFrames) self->audio_ring_[write++ % kAudioRingFrames] = sample;
            else self->audio_overrun_.store(true, std::memory_order_relaxed);
        }
        self->write_sequence_.store(write, std::memory_order_release);
        self->level_.store(count ? static_cast<float>(std::sqrt(sum / count)) : 0.0F, std::memory_order_relaxed);
        self->peak_.store(std::max(peak, self->peak_.load(std::memory_order_relaxed)), std::memory_order_relaxed);
        self->frames_.fetch_add(count, std::memory_order_relaxed);
        self->speech_frames_.fetch_add(speech, std::memory_order_relaxed);
    }
    pw_stream_queue_buffer(self->stream_, buffer);
}

void VoiceWorker::stateChanged(void *data, pw_stream_state, pw_stream_state state, const char *) {
    static_cast<VoiceWorker *>(data)->stream_state_.store(state, std::memory_order_release);
}

bool VoiceWorker::canCapture() const {
    return !source_.trimmed().isEmpty() && !source_.endsWith(QStringLiteral(".monitor")) &&
           source_ != QStringLiteral("-1") && !source_.contains(QChar::Null);
}

void VoiceWorker::pauseCapture() {
    if (!setStreamActive(false, QDeadlineTimer(kStreamReadyTimeoutMs))) closeStream();
}

void VoiceWorker::clearAudio() {
    audio_ring_.fill(0.0F);
    decode_buffer_.fill(0.0F);
    level_.store(0.0F, std::memory_order_relaxed);
}

bool VoiceWorker::openStream() {
    // Connection and the first sample share a single budget within the service's Start timeout.
    const QDeadlineTimer deadline(kStreamReadyTimeoutMs);
    if (!canCapture() || !connectStream() || !setStreamActive(true, deadline)) {
        closeStream();
        return false;
    }
    previous_frames_ = 0;
    last_progress_.start();
    return true;
}

bool VoiceWorker::connectStream() {
    if (stream_) {
        const auto state = static_cast<pw_stream_state>(stream_state_.load(std::memory_order_acquire));
        if (state != PW_STREAM_STATE_ERROR && state != PW_STREAM_STATE_UNCONNECTED) return true;
        closeStream();
    }
    loop_ = pw_thread_loop_new("modern-ime-audio", nullptr);
    if (!loop_) return false;
    context_ = pw_context_new(pw_thread_loop_get_loop(loop_), nullptr, 0);
    if (!context_) {
        closeStream();
        return false;
    }
    core_ = pw_context_connect(context_, nullptr, 0);
    if (!core_) {
        closeStream();
        return false;
    }
    stream_ = pw_stream_new(core_, "Modern IME Voice Capture",
                            pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture",
                                              PW_KEY_MEDIA_ROLE, "Communication", PW_KEY_TARGET_OBJECT,
                                              source_.toUtf8().constData(), "node.dont-fallback", "true",
                                              "node.dont-move", "true", nullptr));
    if (!stream_) {
        closeStream();
        return false;
    }
    stream_listener_opaque_ = new spa_hook{};
    pw_stream_add_listener(stream_, stream_listener_opaque_, &kStreamEvents, this);

    spa_audio_info_raw format{};
    format.format = SPA_AUDIO_FORMAT_F32;
    format.rate = 16'000;
    format.channels = 1;
    format.position[0] = SPA_AUDIO_CHANNEL_MONO;
    uint8_t buffer[1024];
    spa_pod_builder builder{};
    spa_pod_builder_init(&builder, buffer, sizeof(buffer));
    const spa_pod *params[1] = {spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &format)};
    stream_state_.store(PW_STREAM_STATE_CONNECTING, std::memory_order_release);
    if (pw_stream_connect(stream_, PW_DIRECTION_INPUT, PW_ID_ANY,
                          static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS |
                                                       PW_STREAM_FLAG_INACTIVE | PW_STREAM_FLAG_DONT_RECONNECT),
                          params, 1) < 0) {
        closeStream();
        return false;
    }
    if (pw_thread_loop_start(loop_) < 0) {
        closeStream();
        return false;
    }

    // Establish and negotiate the device while inactive. Keeping this paused
    // stream alive avoids re-opening a Bluetooth HFP graph for every phrase,
    // but an inactive stream does not receive or retain microphone samples.
    QElapsedTimer readyTimer;
    readyTimer.start();
    while (readyTimer.elapsed() < kStreamReadyTimeoutMs) {
        const auto state = static_cast<pw_stream_state>(stream_state_.load(std::memory_order_acquire));
        if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) break;
        if (state == PW_STREAM_STATE_PAUSED || state == PW_STREAM_STATE_STREAMING) return true;
        QThread::msleep(5);
    }
    closeStream();
    return false;
}

bool VoiceWorker::setStreamActive(bool active, QDeadlineTimer deadline) {
    if (!stream_ || !loop_ || deadline.hasExpired()) return false;
    pw_thread_loop_lock(loop_);
    accepting_samples_.store(active, std::memory_order_release);
    const int result = pw_stream_set_active(stream_, active);
    pw_thread_loop_unlock(loop_);
    if (result < 0) return false;

    while (!deadline.hasExpired()) {
        const auto state = static_cast<pw_stream_state>(stream_state_.load(std::memory_order_acquire));
        if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) return false;
        if (active && state == PW_STREAM_STATE_STREAMING && frames_.load(std::memory_order_acquire) > 0) return true;
        if (!active && state == PW_STREAM_STATE_PAUSED) return true;
        QThread::msleep(5);
    }
    return false;
}

void VoiceWorker::closeStream() {
    meter_timer_.stop();
    accepting_samples_.store(false, std::memory_order_release);
    if (loop_) pw_thread_loop_stop(loop_);
    if (stream_listener_opaque_) {
        spa_hook_remove(stream_listener_opaque_);
        delete stream_listener_opaque_;
        stream_listener_opaque_ = nullptr;
    }
    if (stream_) {
        pw_stream_destroy(stream_);
        stream_ = nullptr;
    }
    if (core_) {
        pw_core_disconnect(core_);
        core_ = nullptr;
    }
    if (context_) {
        pw_context_destroy(context_);
        context_ = nullptr;
    }
    if (loop_) {
        pw_thread_loop_destroy(loop_);
        loop_ = nullptr;
    }
    stream_state_.store(PW_STREAM_STATE_UNCONNECTED, std::memory_order_release);
}

void VoiceWorker::resetCaptureCounters() {
    frames_.store(0, std::memory_order_relaxed);
    speech_frames_.store(0, std::memory_order_relaxed);
    level_.store(0.0F, std::memory_order_relaxed);
    peak_.store(0.0F, std::memory_order_relaxed);
    write_sequence_.store(0, std::memory_order_relaxed);
    read_sequence_.store(0, std::memory_order_relaxed);
    audio_overrun_.store(false, std::memory_order_relaxed);
}

bool VoiceWorker::reconnectSilentStream() {
    closeStream();
    resetCaptureCounters();
    if (!openStream()) return false;
    silent_stream_recoveries_.fetch_add(1, std::memory_order_relaxed);
    meter_timer_.start();
    publish(VoiceState::Listening);
    return true;
}

} // namespace modernime
