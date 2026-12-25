#pragma once

#include <string_view>

namespace modernime::literal {

inline constexpr std::string_view kCodeSymbols = "._-/@:+#>=\\";
inline constexpr std::string_view kUrlSymbols = "?&=%~!$'()*,;[]";

inline size_t leadingLetters(std::string_view text) {
    const auto end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
    return end == std::string_view::npos ? text.size() : end;
}

inline bool isPairEdit(char ch) {
    return (ch >= '0' && ch <= '9') || std::string_view(" .,:").find(ch) != std::string_view::npos;
}

inline bool isInlineCodeByte(char ch) {
    return ch >= ' ' && ch <= '~' && ch != '`';
}

inline bool isTokenByte(char ch, bool url, bool smart = true) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
           kCodeSymbols.find(ch) != std::string_view::npos ||
           (smart && ch == '[') ||
           (url && kUrlSymbols.find(ch) != std::string_view::npos);
}

} // namespace modernime::literal
