#pragma once

#include "contracts/contracts.h"
#include "language-core/quantity.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace modernime {

// Carries only known subcommands for the next word without retaining user text.
class SubcommandHints {
public:
    SubcommandHints() = default;
    explicit SubcommandHints(std::string_view command);

    bool active() const { return !words_.empty() || directory_; }
    bool contains(std::string_view token) const;

    // Reports whether this reading also has a command-specific meaning.
    static bool isArgument(std::string_view token);

private:
    std::span<const std::string_view> words_;
    bool directory_ = false;
};

struct InputContextFeatures {
    InputMode mode = InputMode::Auto;
    std::string scope;
    bool terminal = false;
    bool url = false;
    bool email = false;
    bool code_context = false;
    bool after_version_label = false;
    std::optional<bool> traditional_chinese;
    SubcommandHints subcommands{};
    QuantityHints quantity{};
    std::string_view previous_chinese_word{};

    // Limits unit symbols to automatic input in ordinary text.
    std::string_view suggestedUnit(std::string_view input) const {
        if (mode != InputMode::Auto || terminal || email || url || code_context) return {};
        return quantity.unitSymbol(input);
    }
};

// Classifies tokens between Chinese composition and literal English/code input
// using token structure, developer vocabulary, pinyin collision checks, and
// per-application learned preferences.
class InputClassifier {
public:
    // Replaces the in-memory preference map from the persisted store.
    void setPreferences(const std::vector<InputPreference> &preferences);

    // Applies an immediate in-memory preference increment without SQLite I/O.
    void recordPreferenceInMemory(std::string_view token, std::string_view scope, bool literal);

    // Reports whether literal English/code should be ranked first.
    bool prefersLiteral(std::string_view input, const InputContextFeatures &features,
                        bool completeShuangpin = false) const;

    // Reports whether a token with strong code/structural signals should auto-commit immediately.
    bool shouldAutoCommitLiteral(std::string_view input, const InputContextFeatures &features) const;

    // Reports whether the user has an explicit learned preference for Chinese on this token.
    bool hasLearnedChinesePreference(std::string_view input, const InputContextFeatures &features) const;

    // Reports whether a digit should be appended to the token instead of selecting a candidate.
    bool shouldAppendDigit(std::string_view input, const InputContextFeatures &features, bool shuangpin,
                           std::span<const Candidate> candidates) const;

    // Recognizes a software version label before a possible v-mode number.
    static bool followsVersionLabel(std::string_view before);

    // Recognizes the first digit of a common numbered identifier.
    static bool startsNumberedIdentifier(std::string_view input, char digit);

    // Recognizes URI schemes and reverse domain names at their first separator.
    static bool startsAddress(std::string_view input, char separator);

    // Recognizes a variable or parameter at the equals key.
    static bool isAssignmentName(std::string_view input);

    // Recognizes a common directory after cd or before a slash.
    static bool isDirectoryName(std::string_view input);

    // Reports whether input is a recognized developer word or shell command.
    static bool isDeveloperWord(std::string_view input);

    // Reports whether input contains uppercase letters, digits, or code punctuation.
    static bool hasDeveloperStructure(std::string_view input);

    // Reports whether input consists exclusively of Latin/number/code-token bytes.
    static bool looksLikeLatinOrNumber(std::string_view input);

    // Reports whether input consists exclusively of lowercase ASCII letters or apostrophes.
    static bool isPinyinInput(std::string_view input);

    // Reports whether input can be segmented entirely into complete pinyin syllables.
    static bool hasCompletePinyinReading(std::string_view input);

    // Returns a lowercase ASCII copy of input.
    static std::string normalizedToken(std::string_view input);

private:
    enum class PreferenceRule { Any, RepeatedLiteral, RepeatedChinese };

    std::optional<bool> learnedLiteralPreference(std::string_view input,
                                                 const InputContextFeatures &features,
                                                 PreferenceRule rule = PreferenceRule::Any) const;

    std::unordered_map<std::string, InputPreference> input_preferences_;
};

} // namespace modernime
