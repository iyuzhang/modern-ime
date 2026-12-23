#pragma once

#include "contracts/contracts.h"

#include <array>
#include <optional>
#include <string>

namespace modernime {

struct PunctuationContext {
    PunctuationMode mode = PunctuationMode::Smart;
    InputMode input_mode = InputMode::Auto;
    bool terminal = false;
    bool url = false;
    bool email = false;
    bool code_context = false;
    bool after_ascii_word = false;
    bool after_chinese_word = false;
    bool after_digit = false;
};

// Maps punctuation according to input mode, context and opening delimiters.
class PunctuationEngine {
public:
    // Resolves punctuation to commit, or delegates the key to the client.
    std::optional<std::string> map(char ascii, const PunctuationContext &context);

    // Discards unmatched delimiters after a focus change or an external edit.
    void resetPairs();

    // Reports whether a smart quote or parenthesis is waiting for its closing key.
    bool hasOpenPair() const { return depth_ != 0; }

    // Reports whether the given character has a Chinese punctuation mapping.
    static bool isMappable(char ascii);

    static bool isNumberSeparator(char ascii) { return ascii == '.' || ascii == ':' || ascii == ','; }

private:
    enum class Opening : unsigned char { None, AsciiParen, ChineseParen, AsciiQuote, ChineseQuote };
    std::optional<std::string> mapSmartPair(char ascii, bool chinese, bool afterChinese);
    bool shouldUseChinese(char ascii, const PunctuationContext &context) const;

    std::array<Opening, 8> openings_{};
    size_t depth_ = 0;
    bool double_quote_open_ = false;
    bool single_quote_open_ = false;
};

} // namespace modernime
