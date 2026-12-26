#pragma once

#include "contracts/contracts.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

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
    bool after_mixed_term = false;
    bool ascii_syntax = false;
};

// Maps punctuation according to input mode, context and opening delimiters.
class PunctuationEngine {
public:
    // Resolves punctuation to commit, or delegates the key to the client.
    std::optional<std::string> map(char ascii, const PunctuationContext &context);

    // Discards unmatched delimiters after a focus change or an external edit.
    void resetPairs();

    // Reports whether a smart opening delimiter is waiting for its closing key.
    bool hasOpenPair() const { return depth_ != 0; }

    // Distinguish a Chinese title or label from an operator or subscript.
    bool closesChineseMark(char key) const;

    // Only a quoted ASCII argument can close with the same key used for xi'an.
    bool inSingleQuotedArgument() const { return depth_ && openings_[depth_ - 1] == Opening::AsciiSingleQuote; }

    // Reports whether the given character has a Chinese punctuation mapping.
    static bool isMappable(char ascii);

    // Identifies a Chinese clause ending in a Latin word, clock time or version label.
    static bool followsMixedTerm(std::string_view before, std::string_view pending = {});

    // Recognizes a statement terminator or quoted argument on an ASCII line.
    static bool followsAsciiSyntax(char key, std::string_view before);

    // Exclude dots and colons that can still extend filenames, versions or addresses.
    static bool isClauseMark(char ascii) {
        return ascii == ',' || ascii == ';' || ascii == '?' || ascii == '!';
    }

    static bool isNumberSeparator(char ascii) { return ascii == '.' || ascii == ':' || ascii == ','; }

private:
    enum class Opening : unsigned char {
        None, AsciiParen, ChineseParen, AsciiQuote, ChineseQuote, AsciiSingleQuote, ChineseTitle, ChineseLabel
    };
    std::optional<std::string> mapSmartPair(char ascii, bool chinese, const PunctuationContext &context);
    bool shouldUseChinese(char ascii, const PunctuationContext &context) const;

    std::array<Opening, 8> openings_{};
    size_t depth_ = 0;
    bool double_quote_open_ = false;
    bool single_quote_open_ = false;
};

} // namespace modernime
