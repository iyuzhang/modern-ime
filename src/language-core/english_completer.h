#pragma once

#include "contracts/contracts.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace modernime {

// Provides fast offline English and developer-vocabulary prefix completion
// with automatic case preservation and zero external dependencies.
class EnglishCompleter {
public:
    enum class Vocabulary { All, Builtin, Technical };

    explicit EnglishCompleter(std::filesystem::path systemWordList = "/usr/share/dict/words");

    // Returns up to limit completion candidates for an ASCII letter prefix.
    std::vector<Candidate> complete(std::string_view prefix, size_t limit,
                                    Vocabulary vocabulary = Vocabulary::All) const;

    // Checks for a built-in word or strong prefix without promoting arbitrary system dictionary entries.
    bool hasBuiltinMatch(std::string_view token) const;

    // Checks for an exact lowercase word in the active vocabulary.
    bool hasWord(std::string_view token) const;

    // Limits literal preferences to short lowercase words that can compete with pinyin.
    static bool isLearnableWord(std::string_view token);

    // Reports total indexed vocabulary size.
    size_t wordCount() const;

private:
    struct WordEntry {
        std::string word;
        uint16_t priority = 0;
    };

    void loadBuiltinVocabulary();
    void loadSystemWordList(const std::filesystem::path &path);
    void finalizeIndex();

    std::vector<WordEntry> words_;
};

} // namespace modernime
