#include "language-core/language_core.h"

#include "language-core/han.h"
#include "language-core/mixed_terms.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace modernime {
namespace {

constexpr size_t kMinPinyinLetters = 2;
constexpr size_t kMinEnglishLetters = 3;
constexpr size_t kLongTermLetters = 5;
constexpr size_t kMaxMixedLength = 48;
constexpr size_t kMaxMixedCandidates = 3;

struct Term {
    std::string key;
    std::string_view text;
};

struct Split {
    std::string_view left;
    std::string_view term;
    std::string_view right;
};

// Prefers longer names such as GitHub over Git.
const std::vector<Term> &terms() {
    static const auto index = [] {
        std::vector<Term> result;
        result.reserve(std::size(kMixedTerms));
        for (auto name : kMixedTerms) {
            auto key = InputClassifier::normalizedToken(name);
            std::erase(key, ' ');
            result.push_back({std::move(key), name});
        }
        std::ranges::stable_sort(result, std::greater{}, [](const Term &term) { return term.key.size(); });
        return result;
    }();
    return index;
}

bool possibleReading(std::string_view part, bool longTerm) {
    if (part.empty()) return true;
    if (longTerm && (part == "a" || part == "e" || part == "o")) return true;
    return InputClassifier::hasCompletePinyinReading(part);
}

std::optional<Split> splitInput(std::string_view input) {
    if (input.size() < kMinEnglishLetters + kMinPinyinLetters || input.size() > kMaxMixedLength ||
        input.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos) return std::nullopt;
    for (const auto &[key, text] : terms()) {
        // Require two letters for short names (git + de). Only longer names can take a lone vowel.
        const bool longTerm = key.size() >= kLongTermLetters;
        if (input.size() <= key.size() || (!longTerm && input.size() < key.size() + kMinPinyinLetters)) continue;
        const auto start = input.find(key);
        if (start == std::string_view::npos) continue;
        const auto left = input.substr(0, start);
        const auto right = input.substr(start + key.size());
        if (!possibleReading(left, longTerm) || !possibleReading(right, longTerm)) continue;
        return Split{left, text, right};
    }
    return std::nullopt;
}

// Checks the decoder's actual reading, including one-letter syllables like a.
bool exactReading(std::string_view raw, const Candidate &candidate) {
    if (candidate.consumed_input != raw.size() || candidate.full_pinyin.empty() || !isAllHan(candidate.text)) return false;
    for (char c : candidate.full_pinyin) {
        if (c == '\'') continue;
        if (!raw.starts_with(c)) return false;
        raw.remove_prefix(1);
    }
    return raw.empty();
}

bool keepPinyin(std::string_view raw, const PinyinDecodeResult &decoded) {
    if (InputClassifier::hasCompletePinyinReading(raw) ||
        (!decoded.sentences.empty() && exactReading(raw, decoded.sentences.front()))) return true;
    // Leave a pending initial alone, including the last g in bu g... (不管).
    const auto stem = raw.substr(0, raw.size() - 1);
    return InputClassifier::hasCompletePinyinReading(stem) ||
        ((raw.ends_with("zh") || raw.ends_with("ch") || raw.ends_with("sh")) &&
         InputClassifier::hasCompletePinyinReading(stem.substr(0, stem.size() - 1)));
}

bool knownEnglish(const EnglishCompleter &english, std::string_view part) {
    if (part.size() < kMinEnglishLetters) return false;
    return InputClassifier::isDeveloperWord(part) || InputClassifier::isDirectoryName(part) ||
           InputClassifier::isAssignmentName(part) || english.hasWord(part);
}

std::optional<PinyinDecodeResult> decodePart(const PinyinEngine &engine, std::string_view part) {
    if (part.empty()) return PinyinDecodeResult{};
    auto result = engine.decode(part);
    if (result.sentences.empty() || !exactReading(part, result.sentences.front())) return std::nullopt;
    const auto reading = result.sentences.front().full_pinyin;
    std::erase_if(result.sentences, [&](const Candidate &c) {
        return c.full_pinyin != reading || !exactReading(part, c);
    });
    return result;
}

// Keeps raw key offsets for cursor movement and treats the English term as one unit.
void setPreedit(PinyinDecodeResult &decoded, const PinyinDecodeResult &left,
                std::string_view term, const PinyinDecodeResult &right, size_t end) {
    std::string text = left.segmented_preedit;
    if (!text.empty()) text += ' ';
    text += term;
    if (!right.segmented_preedit.empty()) text += ' ' + right.segmented_preedit;
    decoded.segmented_preedit = std::move(text);
    auto &stops = decoded.syllable_boundaries;
    stops = left.syllable_boundaries;
    if (stops.empty()) stops.push_back(0);
    stops.push_back(end);
    for (size_t pos : right.syllable_boundaries) {
        if (pos != 0) stops.push_back(end + pos);
    }
}

Candidate compose(const Candidate *left, const Candidate *right, std::string_view term,
                  size_t length, std::string_view space) {
    Candidate candidate;
    candidate.annotation = "混输";
    candidate.source = CandidateSource::Mixed;
    candidate.consumed_input = length;
    if (left) {
        candidate.text = left->text;
        candidate.text += space;
    }
    candidate.text += term;
    if (right) {
        candidate.text += space;
        candidate.text += right->text;
        // Keep only the Chinese tail as context for the next word.
        candidate.full_pinyin = right->full_pinyin;
        candidate.word_segments = right->word_segments;
        if (candidate.word_segments.empty()) candidate.word_segments.push_back(right->text);
    }
    candidate.canonical_text = candidate.text;
    return candidate;
}

} // namespace

bool LanguageCore::offerMixedPinyin(std::string_view raw, PinyinDecodeResult &decoded) const {
    const auto split = splitInput(raw);
    if (!split || keepPinyin(raw, decoded) || english_.hasWord(raw) ||
        knownEnglish(english_, split->left) || knownEnglish(english_, split->right)) return false;
    const auto left = decodePart(*pinyin_, split->left);
    if (!left) return false;
    const auto right = decodePart(*pinyin_, split->right);
    if (!right) return false;

    std::vector<Candidate> choices;
    const auto add = [&](size_t l, size_t r) {
        if (choices.size() >= kMaxMixedCandidates) return;
        auto choice = compose(left->sentences.empty() ? nullptr : &left->sentences[l],
                              right->sentences.empty() ? nullptr : &right->sentences[r],
                              split->term, raw.size(), insert_spacing_ ? " " : "");
        if (!isBlocked(raw, choice.text)) choices.push_back(std::move(choice));
    };
    add(0, 0);
    for (size_t i = 1; i < kMaxMixedCandidates; ++i) {
        if (i < right->sentences.size()) add(0, i);
        if (i < left->sentences.size()) add(i, 0);
    }
    if (choices.empty()) return false;
    const auto end = raw.size() - split->right.size();
    setPreedit(decoded, *left, raw.substr(split->left.size(), end - split->left.size()), *right, end);
    // Keep the raw spelling and Han alternatives. Drop incomplete decodes like 打开过ithub.
    std::erase_if(decoded.sentences, [](const Candidate &item) {
        return !item.literal && !isAllHan(item.text);
    });
    decoded.top_sentence = choices.front().text;
    decoded.sentences.insert(decoded.sentences.begin(),
                             std::make_move_iterator(choices.begin()), std::make_move_iterator(choices.end()));
    return true;
}

} // namespace modernime
