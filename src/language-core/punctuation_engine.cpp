#include "language-core/punctuation_engine.h"

namespace modernime {

std::optional<std::string> PunctuationEngine::map(char ascii, const PunctuationContext &context) {
    if (!shouldUseChinese(ascii, context)) return std::nullopt;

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

void PunctuationEngine::resetQuotes() {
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

bool PunctuationEngine::shouldUseChinese(char ascii, const PunctuationContext &context) const {
    if (!isMappable(ascii)) return false;
    if (context.mode == PunctuationMode::English || context.input_mode == InputMode::English) return false;

    // Keep decimal points and time separators ASCII immediately after digits.
    if (context.after_digit && (ascii == '.' || ascii == ':' || ascii == ',')) return false;

    if (context.mode == PunctuationMode::Chinese) return true;

    // Smart mode suppresses Chinese punctuation in technical or ASCII-word contexts.
    if (context.terminal || context.url || context.email || context.code_context) return false;
    if (context.input_mode == InputMode::Auto && context.after_ascii_word) return false;
    return true;
}

} // namespace modernime
