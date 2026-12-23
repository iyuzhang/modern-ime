#pragma once

#include <string_view>

namespace modernime::literal {

inline constexpr std::string_view kCodeSymbols = "._-/@:+#>=\\";
inline constexpr std::string_view kUrlSymbols = "?&=%~!$'()*,;[]";

inline bool isPairEdit(char ch) {
    return (ch >= '0' && ch <= '9') || std::string_view(" .,:").find(ch) != std::string_view::npos;
}

inline bool isTokenByte(char ch, bool url) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
           kCodeSymbols.find(ch) != std::string_view::npos ||
           (url && kUrlSymbols.find(ch) != std::string_view::npos);
}

} // namespace modernime::literal
