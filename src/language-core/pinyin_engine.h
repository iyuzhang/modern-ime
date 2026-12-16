#pragma once

#include "contracts/contracts.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace libime {
class PinyinIME;
class PinyinPrediction;
} // namespace libime

namespace modernime {

struct PinyinDecodeResult {
    std::vector<Candidate> sentences;
    std::vector<Candidate> prefixes;
    std::string segmented_preedit;
    std::string top_sentence;
};

// Wraps libime PinyinIME with multi-dictionary loading, Shuangpin profiles,
// configurable fuzzy pinyin, persistent UserDict/HistoryBigram learning, and
// next-word prediction.
class PinyinEngine {
public:
    PinyinEngine(std::filesystem::path systemDictionary,
                 std::filesystem::path persistenceDir = {},
                 std::vector<std::filesystem::path> extraDictDirs = {});
    ~PinyinEngine();
    PinyinEngine(const PinyinEngine &) = delete;
    PinyinEngine &operator=(const PinyinEngine &) = delete;

    // Applies pinyin scheme (Full Pinyin or Shuangpin) and fuzzy pinyin flags.
    void configure(PinyinScheme scheme, const FuzzyPinyinConfig &fuzzy);

    // Decodes an ASCII pinyin or Shuangpin buffer into sentences, prefixes, and segmented preedit.
    PinyinDecodeResult decode(std::string_view input) const;

    // Teaches HistoryBigram with word segments and optionally adds a new custom word to UserDict.
    void learnWord(std::string_view fullPinyin, std::string_view output,
                   const std::vector<std::string> &segments = {},
                   bool addToUserDict = false);

    // Injects a qualifying user lexeme into UserDict when its reading can be segmented into full pinyin.
    void syncUserLexeme(std::string_view reading, std::string_view output,
                        bool explicitUserWord = false, bool promoted = false);

    // Reports whether reading cleanly matches output without typo correction or half-truncated finals.
    bool isCleanPinyinMatch(std::string_view reading, std::string_view output,
                            std::string_view fullPinyin = {}) const;

    // Removes a word from UserDict and forgets it from HistoryBigram.
    void forgetWord(std::string_view fullPinyin, std::string_view output);

    // Clears UserDict and HistoryBigram (e.g. after ClearLearned).
    void clearUserModel();

    // Persists UserDict and HistoryBigram atomically if modified since last save.
    void saveUserModel() const;

    // Predicts likely next words from recent committed Chinese word segments and last word pinyin.
    std::vector<Candidate> predict(const std::vector<std::string> &recentWords,
                                   std::string_view lastFullPinyin,
                                   size_t limit) const;

    // Reports whether a legacy user model migration requires saving clean model files.
    bool needsMigrationSave() const;

    // Reports whether the underlying libime engine is initialized.
    bool ready() const;

    // Reports whether Shuangpin mode is currently active.
    bool isShuangpin() const;

    // Returns display names of all loaded system and extra dictionaries.
    std::vector<std::string> loadedDictionaries() const;

    // Reloads extra user and system dictionaries live without restarting the engine.
    void reloadExtraDictionaries();

    // Attempts to segment an unquoted ASCII pinyin reading into quote-separated full pinyin.
    std::string inferFullPinyin(std::string_view reading, std::string_view output) const;

private:
    bool isKnownWord(std::string_view fullPinyin, std::string_view output) const;
    void loadExtraDictionaries(const std::vector<std::filesystem::path> &extraDictDirs);
    void loadUserModel();

    std::unique_ptr<libime::PinyinIME> ime_;
    std::unique_ptr<libime::PinyinPrediction> prediction_;
    std::filesystem::path persistence_dir_;
    std::vector<std::filesystem::path> extra_dict_dirs_;
    size_t extra_dict_start_index_ = 0;
    size_t base_dictionaries_count_ = 0;
    std::vector<std::string> loaded_dictionaries_;
    PinyinScheme scheme_ = PinyinScheme::FullPinyin;
    FuzzyPinyinConfig fuzzy_{};
    mutable bool dirty_ = false;
    bool migrated_from_legacy_ = false;
};

} // namespace modernime
