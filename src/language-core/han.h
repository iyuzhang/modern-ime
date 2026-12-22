#pragma once

#include <fcitx-utils/utf8.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace modernime {

inline constexpr size_t kMinLearnedHanChars = 2;
inline constexpr size_t kMaxLearnedHanChars = 8;
inline constexpr size_t kMaxAutoUserDictChars = 4;

inline constexpr bool isHanChar(uint32_t character) {
    return (character >= 0x3400 && character <= 0x9FFF) ||
           (character >= 0xF900 && character <= 0xFAFF) ||
           (character >= 0x20000 && character <= 0x323AF);
}

inline bool isAllHan(std::string_view text) {
    if (text.empty()) return false;
    for (const auto ch : fcitx::utf8::MakeUTF8CharRange(text)) {
        if (!isHanChar(ch)) return false;
    }
    return true;
}

} // namespace modernime
