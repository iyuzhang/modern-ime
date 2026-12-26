#pragma once

#include "contracts/contracts.h"

#include <memory>

class QString;
class QTranslator;

namespace modernime {

struct PanelMode {
    InputMode mode;
    PinyinScheme scheme;
    bool prediction;
    bool temporary;
    bool traditional;
    bool single_character;
    PunctuationMode punctuation;
    bool selecting_prefix = false;
};

struct VoiceReviewPage {
    std::string text;
    uint32_t page = 1;
    uint32_t pages = 1;
};

VoiceReviewPage voiceReviewPage(std::string_view transcript, uint32_t page, bool nativePanel);

// Keeps the addon's translations private to Modern IME inside the Fcitx process.
class PanelText final {
public:
    PanelText();
    ~PanelText();

    bool setEnglish(bool english);
    QTranslator *translator() const;

    std::string modeBadge(const PanelMode &mode, bool showSmartPunctuation = false) const;
    std::string digitHint(bool literal, bool canChoose, const ConfigSnapshot &config) const;
    std::string correctionLabel() const;
    QString annotation(const QString &tag) const;
    std::string finishTypingHint() const;
    std::string voiceStatus(VoiceState state) const;
    std::string voiceControlHint(VoiceState state, const ConfigSnapshot &config,
                                 uint32_t page = 1, uint32_t pages = 1) const;
    std::string voiceErrorText(ErrorCode error) const;
    std::string voiceErrorHint(ErrorCode error) const;
    std::string listeningPrompt() const;

private:
    QString localized(const char *source) const;
    std::string label(const char *source) const;
    std::string schemeName(PinyinScheme scheme) const;

    std::unique_ptr<QTranslator> translator_;
    bool english_ = false;
};

} // namespace modernime
