#include "language-core/punctuation_engine.h"

#include <QRegularExpression>
#include <QString>

#include <algorithm>

namespace modernime {

std::optional<std::string> PunctuationEngine::map(char ascii, const PunctuationContext &context) {
    const bool chinese = shouldUseChinese(ascii, context);
    if (context.mode == PunctuationMode::Smart && context.input_mode == InputMode::Auto &&
        !context.terminal && !context.url && !context.email && !context.code_context) {
        if (auto pair = mapSmartPair(ascii, chinese, context)) return pair;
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
        (?<![\p{L}\p{N}_@./\\])
        (?:
            (?:(?=\p{L})\p{Han}){3,}[ ][a-z]{2,24}
          | (?:(?=\p{L})\p{Han}){2,}[ ][A-Z][a-z]{1,23}
          | (?:(?=\p{L})\p{Han})+：?[ ]?(?:
                [A-Z][a-z]*[A-Z][a-zA-Z]* | [a-z](?:[A-Z][a-z]+)?[A-Z]{2}
              | (?:[01]?[0-9]|2[0-3]):[0-5][0-9](?::[0-5][0-9])?
              | [vV][0-9]{1,4}(?:\.[0-9]{1,4}){1,3}
            )
        )\z
    )"), QRegularExpression::ExtendedPatternSyntaxOption);
    return ending.match(text).hasMatch();
}

bool PunctuationEngine::followsAsciiSyntax(char key, std::string_view before) {
    constexpr size_t kMaxLineBytes = 192;
    if (before.size() > kMaxLineBytes) before.remove_prefix(before.size() - kMaxLineBytes);
    const auto lineStart = before.find_last_of("\r\n");
    if (lineStart != std::string_view::npos) before.remove_prefix(lineStart + 1);
    if (before.empty() || before.size() == kMaxLineBytes) return false;
    if (key == '(') {
        // Match the whole line before the opening parenthesis, excluding indentation.
        if (!before.ends_with(' ') && !before.ends_with('\t')) return false;
        const auto first = before.find_first_not_of(" \t");
        if (first == std::string_view::npos) return false;
        const auto statement = before.substr(first, before.find_last_not_of(" \t") - first + 1);
        return statement == "if" || statement == "else if" || statement == "while" || statement == "for" ||
               statement == "foreach" || statement == "switch" || statement == "catch";
    }
    // A Chinese sentence can introduce a command. Only the contiguous ASCII
    // portion can supply its name, and a semicolon still belongs to the sentence.
    const auto boundary = std::find_if(before.rbegin(), before.rend(), [](unsigned char ch) { return ch >= 0x80; });
    if (boundary != before.rend()) {
        if (key == ';') return false;
        before.remove_prefix(boundary.base() - before.begin());
        if (before.empty() || (before.front() != ' ' && before.front() != '\t')) return false;
    }
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    if (!std::ranges::any_of(before, letter)) return false;
    if (key == ';') return true;
    if (key != '"' && key != '\'') return false;

    // Reserve straight quotes for assignments and command options such as -m and --message=.
    const auto last = before.find_last_not_of(" \t");
    const auto trimmed = before.substr(0, last + 1);
    if (trimmed.ends_with('=')) return true;
    const auto space = trimmed.find_last_of(" \t");
    if (space == std::string_view::npos || trimmed.size() == before.size()) return false;
    auto option = trimmed.substr(space + 1);
    if (!option.starts_with('-')) return false;
    option.remove_prefix(option.starts_with("--") ? 2 : 1);
    return !option.empty() && letter(option.front()) && std::ranges::any_of(trimmed.substr(0, space), letter);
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

bool PunctuationEngine::closesChineseMark(char key) const {
    if (!depth_) return false;
    const auto open = openings_[depth_ - 1];
    return (key == '>' && open == Opening::ChineseTitle) || (key == ']' && open == Opening::ChineseLabel);
}

std::optional<std::string> PunctuationEngine::mapSmartPair(char ascii, bool chinese, const PunctuationContext &context) {
    if (closesChineseMark(ascii)) {
        --depth_;
        return ascii == '>' ? "》" : "】";
    }
    const auto open = depth_ ? openings_[depth_ - 1] : Opening::None;
    if (ascii == ')' && (open == Opening::AsciiParen || open == Opening::ChineseParen)) {
        --depth_;
        return open == Opening::ChineseParen ? "）" : ")";
    }
    if (ascii == '"' && (open == Opening::AsciiQuote || open == Opening::ChineseQuote)) {
        --depth_;
        return open == Opening::ChineseQuote ? "”" : "\"";
    }
    if (ascii == '\'' && open == Opening::AsciiSingleQuote) {
        --depth_;
        return "'";
    }
    const bool asciiArgument = open == Opening::AsciiParen && !context.after_chinese_word;
    if (asciiArgument && ascii == ',') return ",";
    const bool argumentQuote = ascii == '\'' && (asciiArgument || context.ascii_syntax);
    const bool chineseMark = chinese && (ascii == '<' || ascii == '[');
    if (ascii != '"' && ascii != '(' && !argumentQuote && !chineseMark) return std::nullopt;
    if (depth_ == openings_.size()) {
        resetPairs();
        return std::nullopt;
    }
    if (chineseMark) {
        openings_[depth_++] = ascii == '<' ? Opening::ChineseTitle : Opening::ChineseLabel;
        return ascii == '<' ? "《" : "【";
    }
    if (argumentQuote) {
        openings_[depth_++] = Opening::AsciiSingleQuote;
        return "'";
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
        if (context.terminal || context.url || context.email || context.code_context || context.ascii_syntax) return false;
        if (isClauseMark(ascii) && context.input_mode == InputMode::Auto && context.after_mixed_term) return true;
    }

    // Keep decimal points and time separators ASCII immediately after digits.
    if (context.after_digit && isNumberSeparator(ascii)) return false;

    if (context.mode == PunctuationMode::Chinese) return true;

    if (context.input_mode == InputMode::Auto && context.after_ascii_word) return false;
    return true;
}

} // namespace modernime
