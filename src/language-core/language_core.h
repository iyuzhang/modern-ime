#pragma once

#include "contracts/contracts.h"
#include "language-core/english_completer.h"
#include "language-core/input_classifier.h"
#include "language-core/opencc_converter.h"
#include "language-core/pinyin_engine.h"
#include "language-core/punctuation_engine.h"
#include "language-core/special_input.h"
#include "language-core/u_mode_resolver.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace modernime {

class LexiconStore;

struct CompositionAdvance {
    std::string composed_text;
    std::string remaining_input;
    std::string selected_reading;
    bool complete = false;
};

struct CompositionQuery {
    std::vector<Candidate> candidates;
    std::string segmented_preedit;
    std::string top_sentence;
    bool special_mode = false;
};

// Advances segmented composition by consuming the selected candidate's bytes.
std::optional<CompositionAdvance> advanceComposition(std::string_view composedText,
                                                     std::string_view input,
                                                     const Candidate &candidate);

// Orchestrates pinyin decoding, user lexicon indexing, smart Chinese/English
// classification, special expressions, emoji, prediction, and script conversion.
class LanguageCore {
public:
    explicit LanguageCore(std::filesystem::path database,
                          std::filesystem::path systemDictionary = "/usr/share/libime/sc.dict",
                          std::vector<std::filesystem::path> extraDictDirs = {});
    ~LanguageCore();

    // Applies runtime decoding preferences from the active configuration.
    void applyConfig(const ConfigSnapshot &config);

    // Queries candidates together with segmented preedit and top sentence preview.
    CompositionQuery query(std::string_view input, size_t limit,
                           const InputContextFeatures &features = {},
                           bool singleCharOnly = false) const;

    // Generates ranked candidates for the given input buffer.
    std::vector<Candidate> candidates(std::string_view input, size_t limit,
                                      const InputContextFeatures &features = {}) const;

    // Reports whether literal English/code should outrank Chinese candidates.
    bool prefersLiteral(std::string_view input, const InputContextFeatures &features = {}) const;

    // Reports whether a high-confidence literal token should auto-commit immediately.
    bool shouldAutoCommitLiteral(std::string_view input, const InputContextFeatures &features,
                                 const std::vector<Candidate> &candidates) const;

    // Reports whether input is a recognized developer word or shell command.
    bool knownDeveloperWord(std::string_view input) const;

    // Reports whether a digit should be appended to input instead of selecting a candidate.
    bool shouldAppendDigit(std::string_view input, const InputContextFeatures &features = {}) const;

    // Reports whether input activates v-mode when quick expressions are enabled.
    bool isSpecialInput(std::string_view input) const;

    // Reports whether input activates full-pinyin u-mode (chaizi/Unicode/symbols).
    bool isUModeCandidate(std::string_view input) const;

    // Reloads extra dictionaries live without restarting the engine.
    void reloadExtraDictionaries();

    // Normalizes whitespace before committing text to an application.
    std::string normalizeForCommit(std::string_view text) const;

    // Converts text to Traditional Chinese when traditional output is enabled.
    std::string convertOutputScript(std::string_view text, bool forceTraditional = false) const;

    // Reloads immutable user-lexicon and preference snapshots outside the key hot path.
    void refreshUserLexicon();

    // Updates in-memory lexicon, preferences, UserDict, and HistoryBigram immediately on commit.
    void learnInMemory(std::string_view reading, std::string_view fullPinyin,
                       std::string_view output, std::string_view scope,
                       bool literal, const std::vector<std::string> &segments = {});

    // Blocks a candidate in memory and forgets it from UserDict and HistoryBigram.
    void forgetInMemory(std::string_view reading, std::string_view fullPinyin,
                        std::string_view output);

    // Persists UserDict and HistoryBigram atomically when dirty.
    void saveUserModel() const;

    // Predicts likely next Chinese words from recently committed words.
    std::vector<Candidate> predictNext(const std::vector<std::string> &recentWords, size_t limit) const;

    // Returns names of all loaded system and extra dictionaries.
    std::vector<std::string> loadedDictionaries() const;

    // Reports whether Shuangpin mode is active.
    bool isShuangpin() const;

    LexiconStore &lexicon();
    const LexiconStore &lexicon() const;
    bool ready() const;

private:
    bool isBlocked(std::string_view reading, std::string_view output) const;
    void appendUserLexiconMatches(std::string_view raw, bool singleCharOnly, const auto &append) const;
    void syncLexemesToPinyinEngine(const std::vector<Lexeme> &entries);

    std::unique_ptr<PinyinEngine> pinyin_;
    std::unique_ptr<LexiconStore> lexicon_;
    InputClassifier classifier_;
    EnglishCompleter english_;
    OpenCCConverter opencc_;
    std::unordered_map<std::string, std::vector<Lexeme>> user_lexicon_index_;
    std::unordered_set<std::string> blocked_pairs_;
    std::unordered_set<std::string> synced_user_dict_pairs_;
    size_t last_learned_count_ = 0;
    bool traditional_chinese_ = false;
    bool enable_emoji_ = true;
    bool enable_quick_expressions_ = true;
    bool enable_english_completion_ = true;
};

} // namespace modernime
