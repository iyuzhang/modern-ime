#include "language-core/punctuation_engine.h"

#include <QRegularExpression>
#include <QString>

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

bool PunctuationEngine::followsMixedTerm(std::string_view before, std::string_view pending) {
    constexpr size_t limit = 64;
    if (before.empty() || pending.size() > limit) return false;
    if (before.size() > limit) before.remove_prefix(before.size() - limit);
    auto text = QString::fromUtf8(before.data(), static_cast<qsizetype>(before.size()));
    if (!pending.empty()) text += QString::fromUtf8(pending.data(), static_cast<qsizetype>(pending.size()));

    // Require a nearby Han letter. Exclude bare numbers, identifiers, paths and network addresses.
    static const QRegularExpression ending(QStringLiteral(R"(
        (?<![\p{L}\p{N}_@./\\])(?:(?=\p{L})\p{Han})+：?[ ]?
        (?:
            [A-Z][a-z]*[A-Z][a-zA-Z]* | [a-z](?:[A-Z][a-z]+)?[A-Z]{2}
          | (?:[01]?[0-9]|2[0-3]):[0-5][0-9](?::[0-5][0-9])?
          | [vV][0-9]{1,4}(?:\.[0-9]{1,4}){1,3}
        )\z
    )"), QRegularExpression::ExtendedPatternSyntaxOption);
    return ending.match(text).hasMatch();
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

    if (context.mode == PunctuationMode::Smart) {
        if (context.terminal || context.url || context.email || context.code_context) return false;
        if (isClauseMark(ascii) && context.input_mode == InputMode::Auto && context.after_mixed_term) return true;
    }

    // Keep decimal points and time separators ASCII immediately after digits.
    if (context.after_digit && isNumberSeparator(ascii)) return false;

    if (context.mode == PunctuationMode::Chinese) return true;

    if (context.input_mode == InputMode::Auto && context.after_ascii_word) return false;
    return true;
}

} // namespace modernime
