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
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace modernime {

class LexiconStore;

enum class DigitAction { Select, AppendLiteral, AppendExpression };

struct CompositionAdvance {
    std::string composed_text;
    std::string remaining_input;
    std::string selected_reading;
    bool complete = false;
};

struct CompositionQuery {
    std::vector<Candidate> candidates;
    std::string segmented_preedit;
    std::vector<size_t> syllable_boundaries;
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
                           bool singleCharOnly = false, PinyinSession *session = nullptr) const;

    // Generates ranked candidates for the given input buffer.
    std::vector<Candidate> candidates(std::string_view input, size_t limit,
                                      const InputContextFeatures &features = {}) const;

    // Reports whether literal English/code should outrank Chinese candidates.
    bool prefersLiteral(std::string_view input, const InputContextFeatures &features = {}) const;

    // Reports whether a token with strong structural code signals should auto-commit immediately.
    bool shouldAutoCommitLiteral(std::string_view input, const InputContextFeatures &features,
                                 const std::vector<Candidate> &candidates) const;

    // Resolves a slash following an unconfirmed directory name.
    bool startsRelativePath(std::string_view input, const InputContextFeatures &features) const;

    // Resolve a possible identifier before assignment or indexing on the first candidate.
    bool startsCodeIdentifier(std::string_view input, const InputContextFeatures &features,
                              const Candidate &first, bool preserveShortcuts) const;

    // Reports whether a digit should be appended to input instead of selecting a candidate.
    bool shouldAppendDigit(std::string_view input, const InputContextFeatures &features = {}) const;

    // Resolves number-key behavior for both the current candidate panel and its keyboard shortcuts.
    DigitAction digitAction(std::string_view input, const InputContextFeatures &features,
                            std::span<const Candidate> candidates) const;

    // Reports whether input activates v-mode when quick expressions are enabled.
    bool isSpecialInput(std::string_view input) const;

    // Reports whether input activates full-pinyin u-mode (chaizi/Unicode/symbols).
    bool isUModeCandidate(std::string_view input) const;

    // Reloads extra dictionaries live without restarting the engine.
    void reloadExtraDictionaries();

    // Normalizes whitespace before committing text to an application.
    std::string normalizeForCommit(std::string_view text) const;

    // Reloads immutable user-lexicon and preference snapshots outside the key hot path.
    void refreshUserLexicon();

    // Updates in-memory preferences, HistoryBigram, and optionally lexicon/UserDict on commit.
    void learnInMemory(std::string_view reading, std::string_view fullPinyin,
                       std::string_view output, std::string_view scope,
                       bool literal, const std::vector<std::string> &segments = {},
                       bool addToUserDict = false, bool recordLexeme = true,
                       double baseWeight = 0.0);

    // Updates the Chinese word history without recording a language preference.
    void learnHistory(std::string_view fullPinyin, std::string_view output, const std::vector<std::string> &segments);

    // Penalizes an unpinned learned lexeme in memory without erasing HistoryBigram history.
    void penalizeInMemory(std::string_view reading, std::string_view output);

    // Blocks a candidate in memory and forgets it from UserDict and HistoryBigram.
    void forgetInMemory(std::string_view reading, std::string_view fullPinyin,
                        std::string_view output);

    // Explicitly clears libime UserDict and HistoryBigram when learned history is cleared.
    void clearUserModel();

    // Persists UserDict and HistoryBigram atomically when dirty.
    void saveUserModel() const;

    // Reports whether reading cleanly matches output without typo correction or half-truncated finals.
    bool isCleanPinyinMatch(std::string_view reading, std::string_view output,
                            std::string_view fullPinyin = {}) const;

    // Reports whether reading/output is already tracked as an active learned lexeme.
    bool hasLearnedLexeme(std::string_view reading, std::string_view output) const;

    // Reports whether reading has a curated or promoted learned user lexeme.
    bool hasPromotedUserLexeme(std::string_view reading) const;

    // Predicts likely next Chinese words from recently committed word segments and trailing pinyin.
    std::vector<Candidate> predictNext(const std::vector<std::string> &recentWords, size_t limit,
                                       std::string_view lastFullPinyin = {},
                                       std::optional<bool> traditional = std::nullopt) const;

    // Returns names of all loaded system and extra dictionaries.
    std::vector<std::string> loadedDictionaries() const;

    // Reports whether Shuangpin mode is active.
    bool isShuangpin() const;

    // Checks whether punctuation completes a Shuangpin syllable at the cursor.
    bool acceptsShuangpinFinal(std::string_view prefix, char key) const;

    LexiconStore &lexicon();
    const LexiconStore &lexicon() const;
    bool ready() const;

private:
    struct MatchedUserLexemes {
        std::vector<Candidate> curated;
        std::vector<Candidate> promoted_learned;
        std::optional<Candidate> probation_learned;
        std::unordered_set<std::string> demoted_outputs;
    };

    bool isBlocked(std::string_view reading, std::string_view output) const;
    bool isCompleteShuangpinSyllable(std::string_view input) const;
    MatchedUserLexemes collectUserLexemes(std::string_view raw, bool singleCharOnly,
                                          const std::unordered_map<std::string, const Candidate *> &decodedByText,
                                          int64_t now) const;
    void syncLexemesToPinyinEngine(const std::vector<Lexeme> &entries);

    bool offerMixedPinyin(std::string_view raw, PinyinDecodeResult &decoded) const;

    std::unique_ptr<PinyinEngine> pinyin_;
    std::unique_ptr<LexiconStore> lexicon_;
    InputClassifier classifier_;
    EnglishCompleter english_;
    OpenCCConverter opencc_;
    std::unordered_map<std::string, std::vector<Lexeme>> user_lexicon_index_;
    std::unordered_set<std::string> blocked_pairs_;
    std::unordered_set<std::string> synced_user_dict_pairs_;
    bool user_dictionary_checked_ = false;
    bool traditional_chinese_ = false;
    bool enable_emoji_ = true;
    DigitPolicy digit_policy_ = DigitPolicy::Smart;
    bool enable_quick_expressions_ = true;
    bool enable_english_completion_ = true;
    bool insert_spacing_ = true;
};

} // namespace modernime
