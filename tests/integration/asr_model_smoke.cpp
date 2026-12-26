#include "contracts/xdg.h"
#include "contracts/voice_model.h"
#include "language-core/voice_format.h"
#include "voice-worker/sherpa_api.h"
#include "voice-worker/recognition_input.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <vector>

namespace {
uint32_t readU32(const char *value) {
    return static_cast<uint32_t>(static_cast<unsigned char>(value[0])) |
           (static_cast<uint32_t>(static_cast<unsigned char>(value[1])) << 8U) |
           (static_cast<uint32_t>(static_cast<unsigned char>(value[2])) << 16U) |
           (static_cast<uint32_t>(static_cast<unsigned char>(value[3])) << 24U);
}

uint16_t readU16(const char *value) {
    return static_cast<uint16_t>(static_cast<unsigned char>(value[0])) |
           (static_cast<uint16_t>(static_cast<unsigned char>(value[1])) << 8U);
}

bool readPcm16Wave(const QString &path, int *sampleRate, std::vector<float> *samples) {
    QFile wave(path);
    if (!QFileInfo(path).isFile() || !wave.open(QIODevice::ReadOnly)) return false;
    const auto bytes = wave.readAll();
    if (wave.error() != QFile::NoError) return false;
    if (bytes.size() < 44 || std::memcmp(bytes.constData(), "RIFF", 4) != 0 || std::memcmp(bytes.constData() + 8, "WAVE", 4) != 0) return false;
    int channels = 0;
    qsizetype offset = 12;
    QByteArray audio;
    while (offset + 8 <= bytes.size()) {
        const char *chunk = bytes.constData() + offset;
        const auto size = static_cast<qsizetype>(readU32(chunk + 4));
        const auto payload = offset + 8;
        if (size < 0 || size > bytes.size() - payload) return false;
        if (std::memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            if (readU16(chunk + 8) != 1 || readU16(chunk + 8 + 14) != 16) return false;
            channels = readU16(chunk + 8 + 2);
            const auto rate = readU32(chunk + 8 + 4);
            if (rate < 8'000 || rate > 192'000) return false;
            *sampleRate = static_cast<int>(rate);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            audio = bytes.mid(payload, size);
        }
        offset = payload + size + (size % 2);
    }
    if (channels != 1 || *sampleRate <= 0 || audio.isEmpty() || audio.size() % 2 != 0) return false;
    samples->reserve(static_cast<size_t>(audio.size() / 2));
    for (qsizetype index = 0; index < audio.size(); index += 2) samples->push_back(static_cast<float>(static_cast<int16_t>(readU16(audio.constData() + index))) / 32768.0F);
    return true;
}

QString normalizedForCer(QString value) {
    value = value.normalized(QString::NormalizationForm_KC).toCaseFolded();
    value.remove(QRegularExpression(QStringLiteral("[\\s\\p{P}\\p{S}]+")));
    return value;
}

double characterErrorRate(const QString &expected, const QString &actual) {
    const auto reference = normalizedForCer(expected).toUcs4();
    const auto hypothesis = normalizedForCer(actual).toUcs4();
    if (reference.empty()) return hypothesis.empty() ? 0.0 : 1.0;
    std::vector<size_t> previous(static_cast<size_t>(hypothesis.size()) + 1);
    std::vector<size_t> current(previous.size());
    for (size_t index = 0; index < previous.size(); ++index) previous[index] = index;
    for (qsizetype referenceIndex = 0; referenceIndex < reference.size(); ++referenceIndex) {
        current[0] = static_cast<size_t>(referenceIndex) + 1;
        for (qsizetype hypothesisIndex = 0; hypothesisIndex < hypothesis.size(); ++hypothesisIndex) {
            const auto substitution = previous[static_cast<size_t>(hypothesisIndex)] + (reference.at(referenceIndex) == hypothesis.at(hypothesisIndex) ? 0U : 1U);
            current[static_cast<size_t>(hypothesisIndex) + 1] = std::min({previous[static_cast<size_t>(hypothesisIndex) + 1] + 1, current[static_cast<size_t>(hypothesisIndex)] + 1, substitution});
        }
        previous.swap(current);
    }
    return static_cast<double>(previous.back()) / static_cast<double>(reference.size());
}

struct TimedTranscript {
    QString text;
    double seconds = 0.0;
    bool punctuation_fallback = false;
};

int recognize(const modernime::SherpaApi &api, const modernime::SherpaOnnxOnlineRecognizer *recognizer,
              int sampleRate, const std::vector<float> &samples, TimedTranscript &result) {
    try {
        const auto *stream = api.createStream(recognizer);
        if (!stream) return 5;
        const auto releaseStream = qScopeGuard([&] { api.destroyStream(stream); });

        QElapsedTimer timer;
        timer.start();
        modernime::RecognitionInput input(sampleRate);
        constexpr size_t kStreamingChunk = 3'200;
        for (size_t offset = 0; offset < samples.size(); offset += kStreamingChunk) {
            const auto count = std::min(kStreamingChunk, samples.size() - offset);
            const auto chunk = input.accept({samples.data() + offset, count});
            if (!chunk.empty()) api.acceptWaveform(stream, sampleRate, chunk.data(), static_cast<int32_t>(chunk.size()));
            while (api.isReady(recognizer, stream)) api.decode(recognizer, stream);
        }
        api.finishStream(recognizer, stream, sampleRate);
        const auto *output = api.getResult(recognizer, stream);
        if (!output) return 6;
        const auto releaseResult = qScopeGuard([&] { api.destroyResult(output); });
        if (!output->text) return 6;
        result.text = QString::fromUtf8(output->text).trimmed();
        result.seconds = static_cast<double>(timer.nsecsElapsed()) / 1'000'000'000.0;
        return 0;
    } catch (...) {
        QTextStream(stderr) << "Could not load or run the speech recognizer. Check the model and runtime.\n";
        return 4;
    }
}

int punctuate(const modernime::SherpaApi &api, const modernime::SherpaOnnxOfflinePunctuation *punctuation,
              const QString &input, TimedTranscript &result) {
    try {
        QElapsedTimer timer;
        timer.start();
        const auto *output = api.addOfflinePunctuation(punctuation, input.toUtf8().constData());
        if (!output) return 8;
        const auto releaseText = qScopeGuard([&] { api.freeOfflinePunctuationText(output); });
        const auto checked = modernime::applyVoicePunctuation(input.toStdString(), output);
        result.text = QString::fromStdString(checked.text);
        result.punctuation_fallback = checked.fallback;
        result.seconds = static_cast<double>(timer.nsecsElapsed()) / 1'000'000'000.0;
        return 0;
    } catch (...) {
        QTextStream(stderr) << "Could not load or run the punctuation model.\n";
        return 8;
    }
}

struct Evaluation {
    QStringList waves;
    QString expected;
    std::optional<double> max_cer;
    bool json = false;
};

int evaluate(const modernime::SherpaApi &api, const modernime::SherpaOnnxOnlineRecognizer *recognizer,
             const modernime::SherpaOnnxOfflinePunctuation *punctuation, const QString &wav, const Evaluation &options) {
    int sampleRate = 0;
    std::vector<float> samples;
    if (!readPcm16Wave(wav, &sampleRate, &samples)) {
        QTextStream(stderr) << "Cannot read mono PCM16 WAV (8–192 kHz): " << wav << '\n';
        return 2;
    }
    TimedTranscript raw;
    if (const int code = recognize(api, recognizer, sampleRate, samples, raw)) return code;
    TimedTranscript punctuated;
    if (!raw.text.isEmpty()) {
        if (const int code = punctuate(api, punctuation, raw.text, punctuated)) return code;
    }
    // Preserve the single-sample smoke checks. Count empty hypotheses in a corpus instead of dropping them.
    if (options.waves.size() == 1) {
        if (raw.text.isEmpty()) return 6;
        if (!punctuated.text.contains(QRegularExpression(QStringLiteral("[，。！？,.!?]")))) return 9;
    }
    const auto &expected = options.expected;
    const double cer = expected.isEmpty() ? 0.0 : characterErrorRate(expected, raw.text);
    if (options.json) {
        QJsonObject resultObject;
        resultObject.insert(QStringLiteral("wav"), wav);
        resultObject.insert(QStringLiteral("audio_seconds"), static_cast<double>(samples.size()) / sampleRate);
        resultObject.insert(QStringLiteral("decode_seconds"), raw.seconds);
        resultObject.insert(QStringLiteral("rtf"), raw.seconds / (static_cast<double>(samples.size()) / sampleRate));
        resultObject.insert(QStringLiteral("punctuation_seconds"), punctuated.seconds);
        resultObject.insert(QStringLiteral("raw_text"), raw.text);
        resultObject.insert(QStringLiteral("text"), punctuated.text);
        resultObject.insert(QStringLiteral("punctuation_fallback"), punctuated.punctuation_fallback);
        resultObject.insert(QStringLiteral("formatted_text"),
                            QString::fromStdString(modernime::formatVoiceNumbers(punctuated.text.toStdString())));
        if (!expected.isEmpty()) {
            resultObject.insert(QStringLiteral("expected"), expected);
            resultObject.insert(QStringLiteral("cer"), cer);
        }
        QTextStream(stdout) << QJsonDocument(resultObject).toJson(QJsonDocument::Compact) << '\n';
    } else {
        QTextStream(stdout) << punctuated.text << '\n';
    }
    if (options.max_cer && cer > *options.max_cer) return 11;
    return 0;
}

int run(const modernime::SherpaApi &api, const modernime::SherpaOnnxOnlineRecognizerConfig &config,
        const QString &punctuationPath, const Evaluation &options) {
    if (!QFileInfo(punctuationPath).isFile()) {
        QTextStream(stderr) << "The offline punctuation model is missing.\n";
        return 7;
    }
    const auto encodedPath = punctuationPath.toUtf8();
    modernime::SherpaOnnxOfflinePunctuationConfig punctuationConfig{};
    punctuationConfig.model.ct_transformer = encodedPath.constData();
    punctuationConfig.model.num_threads = 1;
    punctuationConfig.model.provider = "cpu";
    try {
        const auto *recognizer = api.createRecognizer(&config);
        if (!recognizer) return 4;
        const auto releaseRecognizer = qScopeGuard([&] { api.destroyRecognizer(recognizer); });
        const auto *punctuation = api.createOfflinePunctuation(&punctuationConfig);
        if (!punctuation) return 7;
        const auto releasePunctuation = qScopeGuard([&] { api.destroyOfflinePunctuation(punctuation); });
        for (const auto &wav : options.waves) {
            if (const int code = evaluate(api, recognizer, punctuation, wav, options)) return code;
        }
        return 0;
    } catch (...) {
        QTextStream(stderr) << "Could not load the recognition or punctuation model.\n";
        return 4;
    }
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("modern-ime-asr-smoke"));
    app.setApplicationVersion(QStringLiteral(MODERN_IME_VERSION));
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("wav"), QStringLiteral("PCM16 mono WAV to evaluate (repeat with --json for a corpus)"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("model-dir"), QStringLiteral("ASR model directory (defaults to the installed production model)"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("expected"), QStringLiteral("Reference transcript used to calculate CER"), QStringLiteral("text")});
    parser.addOption({QStringLiteral("max-cer"), QStringLiteral("Fail when CER exceeds this ratio"), QStringLiteral("ratio")});
    parser.addOption({QStringLiteral("hotwords"), QStringLiteral("Optional sherpa hotwords file"), QStringLiteral("path")});
    parser.addOption({QStringLiteral("json"), QStringLiteral("Print machine-readable evaluation output")});
    parser.process(app);
    Evaluation options;
    options.waves = parser.values(QStringLiteral("wav"));
    options.expected = parser.value(QStringLiteral("expected"));
    options.json = parser.isSet(QStringLiteral("json"));
    if (options.waves.isEmpty() || options.waves.contains(QString{})) {
        QTextStream(stderr) << "Specify --wav with a mono PCM16 recording. The installer does not download samples.\n";
        return 2;
    }
    if (options.waves.size() > 1 && (!options.json || parser.isSet(QStringLiteral("expected")) ||
                                     parser.isSet(QStringLiteral("max-cer")))) {
        QTextStream(stderr) << "Multiple WAVs require --json without --expected or --max-cer.\n";
        return 10;
    }
    if (parser.isSet(QStringLiteral("max-cer"))) {
        bool parsed = false;
        const double maximum = parser.value(QStringLiteral("max-cer")).toDouble(&parsed);
        if (!parsed || !std::isfinite(maximum) || maximum < 0.0 || normalizedForCer(options.expected).isEmpty()) {
            QTextStream(stderr) << "--max-cer requires a finite non-negative ratio and --expected text.\n";
            return 10;
        }
        options.max_cer = maximum;
    }
    const auto paths = modernime::xdgPaths();
    const auto model = parser.value(QStringLiteral("model-dir")).isEmpty()
                           ? QString::fromStdString((paths.data / "models" / modernime::kDefaultVoiceModel).string())
                           : parser.value(QStringLiteral("model-dir"));
    const auto runtime = QString::fromStdString((paths.data / "runtime" / modernime::kSherpaRuntime / "lib" / "libsherpa-onnx-c-api.so").string());
    modernime::SherpaApi api;
    QString error;
    if (!api.load(runtime, &error)) {
        QTextStream(stderr) << error << '\n';
        return 3;
    }
    const auto spec = modernime::loadVoiceModelSpec(model, &error);
    if (!spec) {
        QTextStream(stderr) << error << '\n';
        return 4;
    }
    const auto encoder = spec->encoder.toUtf8();
    const auto decoder = spec->decoder.toUtf8();
    const auto joiner = spec->joiner.toUtf8();
    const auto tokens = spec->tokens.toUtf8();
    const auto modelingUnit = spec->modeling_unit.toUtf8();
    const auto bpeVocab = spec->bpe_vocab.toUtf8();
    modernime::SherpaOnnxOnlineRecognizerConfig config{};
    config.feat_config.sample_rate = 16'000;
    config.feat_config.feature_dim = 80;
    config.model_config.transducer.encoder = encoder.constData();
    config.model_config.transducer.decoder = decoder.constData();
    config.model_config.transducer.joiner = joiner.constData();
    config.model_config.tokens = tokens.constData();
    config.model_config.provider = "cpu";
    config.model_config.num_threads = 2;
    config.model_config.modeling_unit = modelingUnit.constData();
    if (!bpeVocab.isEmpty()) config.model_config.bpe_vocab = bpeVocab.constData();
    config.decoding_method = "modified_beam_search";
    config.max_active_paths = 4;
    const auto hotwordsPath = parser.value(QStringLiteral("hotwords"));
    const auto hotwords = hotwordsPath.toUtf8();
    if (parser.isSet(QStringLiteral("hotwords"))) {
        const QFileInfo file(hotwordsPath);
        if (!spec->supports_hotwords || !file.isFile() || !file.isReadable() || file.size() <= 0) {
            QTextStream(stderr) << "--hotwords requires a compatible model and a readable, non-empty file.\n";
            return 10;
        }
        config.hotwords_file = hotwords.constData();
        config.hotwords_score = 2.0F;
    }
    const auto punctuationPath = QString::fromStdString((paths.data / "models" / modernime::kPunctuationModel / "model.int8.onnx").string());
    return run(api, config, punctuationPath, options);
}
