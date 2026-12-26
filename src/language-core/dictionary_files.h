#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace modernime {

inline constexpr auto kSharedPinyinDirectory = "/usr/share/fcitx5/pinyin/dictionaries";

struct DictionaryFile {
    std::filesystem::path path;
    std::uintmax_t bytes;
    std::string id;
    std::string pack;
};

std::vector<DictionaryFile> dictionaryFiles(const std::filesystem::path &directory);
bool removeDictionaryFile(const std::filesystem::path &directory, const std::string &name,
                          std::optional<std::string_view> expectedId);

} // namespace modernime
