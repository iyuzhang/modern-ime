#pragma once

#include <libime/pinyin/pinyinencoder.h>

#include <cstddef>
#include <string_view>

namespace modernime {

inline constexpr size_t kMaxPinyinSyllableKeys = 6;

// Selects a complete input prefix for one bounded libime decode.
std::string_view pinyinWindow(std::string_view input, libime::PinyinFuzzyFlags flags,
                              const libime::ShuangpinProfile *profile = nullptr);

} // namespace modernime
