#pragma once

#include "contracts/contracts.h"

#include <QString>
#include <QStringView>

#include <optional>

namespace modernime {

inline constexpr auto kSherpaRuntime = "sherpa-onnx-v2.0.4";
inline constexpr auto kPunctuationModel = "sherpa-onnx-punct-ct-transformer-zh-en-vocab272727-2024-04-12-int8";

struct VoiceModelSpec {
    QString id;
    QString directory;
    QString encoder;
    QString decoder;
    QString joiner;
    QString tokens;
    QString modeling_unit;
    QString bpe_vocab;
    QString source;
    QString license;
    bool supports_hotwords = false;
};

struct VoiceHotword {
    QString phrase;
    float score = 0.0F; // Zero uses the recognizer's global score.
};

// Resolves only files declared in model.json and confined to the model directory.
std::optional<VoiceModelSpec> loadVoiceModelSpec(const QString &directory, QString *error = nullptr);
bool isValidVoiceModelId(QStringView modelId);
std::optional<VoiceHotword> voiceHotwordForLexeme(const Lexeme &lexeme);

} // namespace modernime
