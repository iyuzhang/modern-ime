#include "language-core/punctuation_engine.h"

namespace modernime {

std::optional<std::string> PunctuationEngine::map(char ascii, const PunctuationContext &context) {
    const bool chinese = shouldUseChinese(ascii, context);
    if (context.mode == PunctuationMode::Smart && context.input_mode == InputMode::Auto &&
        !context.terminal && !context.url && !context.email && !context.code_context) {
        if (auto pair = mapSmartPair(ascii, chinese, context.after_chinese_word)) return pair;
    } else {
        depth_ = 0;
    }
    if (!chinese) return std::nullopt;

    switch (ascii) {
    case ',': return "，";
    case '.': return "。";
    case '?': return "？";
    case '!': return "！";
    case ':': return "：";
    case ';': return "；";
    case '(': return "（";
    case ')': return "）";
    case '[': return "【";
    case ']': return "】";
    case '<': return "《";
    case '>': return "》";
    case '\\': return "、";
    case '^': return "……";
    case '$': return "￥";
    case '~': return "～";
    case '_':
        // Reserve underscore for code identifiers in Smart mode.
        return context.mode == PunctuationMode::Chinese ? std::optional<std::string>("——") : std::nullopt;
    case '"': {
        const char *result = double_quote_open_ ? "”" : "“";
        double_quote_open_ = !double_quote_open_;
        return std::string(result);
    }
    case '\'': {
        const char *result = single_quote_open_ ? "’" : "‘";
        single_quote_open_ = !single_quote_open_;
        return std::string(result);
    }
    default:
        return std::nullopt;
    }
}

void PunctuationEngine::resetPairs() {
    depth_ = 0;
    double_quote_open_ = false;
    single_quote_open_ = false;
}

bool PunctuationEngine::isMappable(char ascii) {
    switch (ascii) {
    case ',':
    case '.':
    case '?':
    case '!':
    case ':':
    case ';':
    case '(':
    case ')':
    case '[':
    case ']':
    case '<':
    case '>':
    case '\\':
    case '^':
    case '$':
    case '~':
    case '_':
    case '"':
    case '\'':
        return true;
    default:
        return false;
    }
}

std::optional<std::string> PunctuationEngine::mapSmartPair(char ascii, bool chinese, bool afterChinese) {
    const auto open = depth_ ? openings_[depth_ - 1] : Opening::None;
    if (ascii == ')' && (open == Opening::AsciiParen || open == Opening::ChineseParen)) {
        --depth_;
        return open == Opening::ChineseParen ? "）" : ")";
    }
    if (ascii == '"' && (open == Opening::AsciiQuote || open == Opening::ChineseQuote)) {
        --depth_;
        return open == Opening::ChineseQuote ? "”" : "\"";
    }
    const bool asciiArgument = open == Opening::AsciiParen && !afterChinese;
    if (asciiArgument && ascii == ',') return ",";
    if (ascii != '"' && ascii != '(') return std::nullopt;
    if (depth_ == openings_.size()) {
        resetPairs();
        return std::nullopt;
    }
    const bool wide = chinese && !asciiArgument;
    if (ascii == '(') {
        openings_[depth_++] = wide ? Opening::ChineseParen : Opening::AsciiParen;
        return wide ? "（" : "(";
    }
    openings_[depth_++] = wide ? Opening::ChineseQuote : Opening::AsciiQuote;
    return wide ? "“" : "\"";
}

bool PunctuationEngine::shouldUseChinese(char ascii, const PunctuationContext &context) const {
    if (!isMappable(ascii)) return false;
    if (context.mode == PunctuationMode::English || context.input_mode == InputMode::English) return false;

    // Keep decimal points and time separators ASCII immediately after digits.
    if (context.after_digit && (ascii == '.' || ascii == ':' || ascii == ',')) return false;

    if (context.mode == PunctuationMode::Chinese) return true;

    // Suppress Chinese punctuation in technical or ASCII-word contexts.
    if (context.terminal || context.url || context.email || context.code_context) return false;
    if (context.input_mode == InputMode::Auto && context.after_ascii_word) return false;
    return true;
}

} // namespace modernime
