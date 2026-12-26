#include "voice-worker/voice_worker.h"

#include "contracts/voice_model.h"
#include "contracts/xdg.h"

#include <QFileInfo>
#include <QScopeGuard>
#include <QThread>

#include <algorithm>
#include <utility>

namespace modernime {
namespace {
QString modelDirectory(const QString &modelId) {
    const auto paths = xdgPaths();
    return QString::fromStdString((paths.data / "models" / modelId.toStdString()).string());
}
} // namespace

std::optional<ErrorCode> VoiceWorker::prepareModel() {
    if (warming_up_.load(std::memory_order_acquire)) return {};
    finishWarmup();
    if (recognizer_ && vad_ && punctuation_) return {};
    ErrorCode error = ErrorCode::ModelLoadFailed;
    if (!loadRuntime(&error)) return error;

    // Keep the D-Bus loop available for an immediate release or cancellation during cold startup.
    warming_up_.store(true, std::memory_order_release);
    try {
        warmup_future_ = std::async(std::launch::async, [this]() -> std::optional<ErrorCode> {
            QElapsedTimer timer;
            timer.start();
            ErrorCode modelError = ErrorCode::ModelLoadFailed;
            bool ready = false;
            try {
                ready = openRecognizer(&modelError);
                if (ready) {
                    openVad();
                    openPunctuation();
                }
            } catch (...) {
                modelError = ErrorCode::ModelLoadFailed;
            }
            warmup_ms_.store(timer.elapsed(), std::memory_order_relaxed);
            warming_up_.store(false, std::memory_order_release);
            return ready ? std::nullopt : std::optional<ErrorCode>{modelError};
        });
    } catch (...) {
        warming_up_.store(false, std::memory_order_release);
        return ErrorCode::ModelLoadFailed;
    }
    return {};
}

std::optional<ErrorCode> VoiceWorker::finishWarmup() {
    if (warmup_future_.valid()) return warmup_future_.get();
    return {};
}

bool VoiceWorker::prepareDecoder() {
    if (recognition_stream_) return true;
    if (const auto error = finishWarmup()) return failSession(*error);
    if (!recognizer_) return failSession(ErrorCode::ModelLoadFailed);
    if (vad_) sherpa_.vadReset(vad_);
    recognition_input_ = RecognitionInput(16'000);
    recognition_stream_ = sherpa_.createStream(recognizer_);
    if (!recognition_stream_) return failSession(ErrorCode::ModelLoadFailed);
    return true;
}

void VoiceWorker::finalizeRecognition() {
    decodeAudio(0);
    sherpa_.finishStream(recognizer_, recognition_stream_, 16'000);
    updateTranscript();
    if (vad_) {
        sherpa_.vadFlush(vad_);
        vad_speech_detected_ = vad_speech_detected_ || sherpa_.vadDetected(vad_) != 0 || sherpa_.vadEmpty(vad_) == 0;
    }
    const bool hasSpeech = vad_ ? vad_speech_detected_ : speech_frames_.load(std::memory_order_relaxed) >= 1'600;
    if (audio_overrun_.load(std::memory_order_relaxed)) {
        publish(VoiceState::Error, {}, ErrorCode::AudioBufferOverrun);
    } else if (!hasSpeech) {
        publish(VoiceState::Error, {}, ErrorCode::EmptySpeech);
    } else if (transcript_.empty()) {
        publish(VoiceState::Error, {}, ErrorCode::RecognizerNoResult);
    } else {
        publish(VoiceState::Review, punctuate(transcript_));
    }
}

bool VoiceWorker::openRecognizer(ErrorCode *error) {
    if (recognizer_) return true;
    const auto paths = xdgPaths();
    const auto model = modelDirectory(model_id_);
    QString manifestError;
    const auto spec = loadVoiceModelSpec(model, &manifestError);
    if (!spec || spec->id != model_id_) {
        if (error) *error = QFileInfo(model).isDir() ? ErrorCode::ModelCorrupt : ErrorCode::ModelMissing;
        return false;
    }
    if (!loadRuntime(error)) return false;

    const auto encoder = spec->encoder.toUtf8();
    const auto decoder = spec->decoder.toUtf8();
    const auto joiner = spec->joiner.toUtf8();
    const auto tokens = spec->tokens.toUtf8();
    const auto modelingUnit = spec->modeling_unit.toUtf8();
    const auto bpeVocab = spec->bpe_vocab.toUtf8();
    const auto hotwordsPath = paths.data / "voice-hotwords.txt";
    const auto hotwords = hotwordsPath.string();
    SherpaOnnxOnlineRecognizerConfig config{};
    config.feat_config.sample_rate = 16'000;
    config.feat_config.feature_dim = 80;
    config.model_config.transducer.encoder = encoder.constData();
    config.model_config.transducer.decoder = decoder.constData();
    config.model_config.transducer.joiner = joiner.constData();
    config.model_config.tokens = tokens.constData();
    config.model_config.provider = "cpu";
    config.model_config.num_threads = std::clamp(QThread::idealThreadCount() / 2, 1, 2);
    config.model_config.modeling_unit = modelingUnit.constData();
    if (!bpeVocab.isEmpty()) config.model_config.bpe_vocab = bpeVocab.constData();
    // Beam search retains plausible alternatives instead of permanently
    // discarding a rare short phrase at its first ambiguous frame. It is also
    // required by sherpa-onnx contextual biasing, which is layered on later.
    config.decoding_method = "modified_beam_search";
    config.max_active_paths = 4;
    hotwords_enabled_ = false;
    if (spec->supports_hotwords && userFileState(hotwordsPath) == UserFileState::Regular &&
        QFileInfo(QString::fromStdString(hotwords)).size() > 0) {
        config.hotwords_file = hotwords.c_str();
        config.hotwords_score = 2.0F;
    }
    recognizer_ = sherpa_.createRecognizer(&config);
    if (!recognizer_) {
        if (error) *error = ErrorCode::ModelLoadFailed;
        return false;
    }
    hotwords_enabled_ = config.hotwords_file != nullptr;
    return true;
}

bool VoiceWorker::loadRuntime(ErrorCode *error) {
    if (sherpa_.ready()) return true;
    const auto runtime = QString::fromStdString((xdgPaths().data / "runtime" / kSherpaRuntime / "lib" / "libsherpa-onnx-c-api.so").string());
    if (!QFileInfo(runtime).isFile()) {
        if (error) *error = ErrorCode::ModelMissing;
        return false;
    }
    if (QFileInfo(runtime).size() == 0) {
        if (error) *error = ErrorCode::ModelCorrupt;
        return false;
    }
    QString loadingError;
    if (!sherpa_.load(runtime, &loadingError)) {
        if (error) *error = ErrorCode::ModelLoadFailed;
        return false;
    }

    return true;
}

bool VoiceWorker::openVad() {
    if (vad_) return true;
    if (!sherpa_.ready()) return false;
    const auto vadPath = QString::fromStdString((xdgPaths().data / "models" / "silero-vad" / "silero_vad.onnx").string());
    if (!QFileInfo(vadPath).isFile() || QFileInfo(vadPath).size() == 0) return false;
    const auto encodedPath = vadPath.toUtf8();
    SherpaOnnxVadModelConfig config{};
    config.silero_vad.model = encodedPath.constData();
    config.silero_vad.threshold = 0.35F;
    config.silero_vad.min_silence_duration = 0.25F;
    config.silero_vad.min_speech_duration = 0.15F;
    config.silero_vad.window_size = 512;
    config.silero_vad.max_speech_duration = 30.0F;
    config.sample_rate = 16'000;
    config.num_threads = 1;
    config.provider = "cpu";
    try {
        vad_ = sherpa_.createVoiceActivityDetector(&config, 30.0F);
    } catch (...) {
        // Keep punctuation available if the optional VAD file is damaged.
        return false;
    }
    return vad_ != nullptr;
}

void VoiceWorker::closeVad() {
    if (vad_ && sherpa_.ready()) sherpa_.destroyVoiceActivityDetector(vad_);
    vad_ = nullptr;
}

bool VoiceWorker::openPunctuation() {
    if (punctuation_) return true;
    if (!sherpa_.ready()) return false;
    const auto modelPath = QString::fromStdString((xdgPaths().data / "models" / kPunctuationModel / "model.int8.onnx").string());
    if (!QFileInfo(modelPath).isFile() || QFileInfo(modelPath).size() == 0) return false;
    const auto encodedPath = modelPath.toUtf8();
    SherpaOnnxOfflinePunctuationConfig config{};
    config.model.ct_transformer = encodedPath.constData();
    config.model.num_threads = 1;
    config.model.provider = "cpu";
    try {
        punctuation_ = sherpa_.createOfflinePunctuation(&config);
        if (punctuation_) return true;
    } catch (...) {
        // Keep recognition and the sentence-ending fallback available.
    }
    punctuation_failures_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

void VoiceWorker::closePunctuation() {
    if (punctuation_ && sherpa_.ready()) sherpa_.destroyOfflinePunctuation(punctuation_);
    punctuation_ = nullptr;
}

std::string VoiceWorker::punctuate(const std::string &text) {
    if (text.empty()) return {};
    if (!punctuation_) return finalizeVoiceTranscript(text);
    try {
        const auto *result = sherpa_.addOfflinePunctuation(punctuation_, text.c_str());
        if (!result) {
            punctuation_failures_.fetch_add(1, std::memory_order_relaxed);
            return finalizeVoiceTranscript(text);
        }
        const auto release = qScopeGuard([&] { sherpa_.freeOfflinePunctuationText(result); });
        auto checked = applyVoicePunctuation(text, result);
        if (checked.fallback) punctuation_failures_.fetch_add(1, std::memory_order_relaxed);
        return std::move(checked.text);
    } catch (...) {
        punctuation_failures_.fetch_add(1, std::memory_order_relaxed);
    }
    return finalizeVoiceTranscript(text);
}

void VoiceWorker::closeRecognitionStream() {
    if (recognition_stream_) sherpa_.destroyStream(recognition_stream_);
    recognition_stream_ = nullptr;
}

void VoiceWorker::closeRecognizer() {
    closeRecognitionStream();
    if (recognizer_ && sherpa_.ready()) sherpa_.destroyRecognizer(recognizer_);
    recognizer_ = nullptr;
}

void VoiceWorker::updateTranscript() {
    if (!recognizer_ || !recognition_stream_) return;
    const auto *result = sherpa_.getResult(recognizer_, recognition_stream_);
    if (!result) return;
    if (result->text) transcript_ = result->text;
    sherpa_.destroyResult(result);
}

void VoiceWorker::decodeAudio(size_t maximumChunks) {
    if (!recognition_stream_ || !sherpa_.ready()) return;
    size_t decoded = 0;
    while (maximumChunks == 0 || decoded < maximumChunks) {
        const auto read = read_sequence_.load(std::memory_order_relaxed);
        const auto written = write_sequence_.load(std::memory_order_acquire);
        if (read == written) break;
        const auto count = static_cast<size_t>(std::min<uint64_t>(kDecodeChunkFrames, written - read));
        for (uint64_t i = 0; i < count; ++i) decode_buffer_[i] = audio_ring_[(read + i) % kAudioRingFrames];
        read_sequence_.store(read + count, std::memory_order_release);
        const auto input = recognition_input_.accept({decode_buffer_.data(), count});
        if (!input.empty()) {
            sherpa_.acceptWaveform(recognition_stream_, 16'000, input.data(), static_cast<int32_t>(input.size()));
        }
        if (vad_) {
            sherpa_.vadAcceptWaveform(vad_, decode_buffer_.data(), static_cast<int32_t>(count));
            vad_speech_detected_ = vad_speech_detected_ || sherpa_.vadDetected(vad_) != 0 || sherpa_.vadEmpty(vad_) == 0;
        }
        while (sherpa_.isReady(recognizer_, recognition_stream_)) sherpa_.decode(recognizer_, recognition_stream_);
        updateTranscript();
        ++decoded;
    }
}

} // namespace modernime
