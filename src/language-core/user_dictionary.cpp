#include "language-core/pinyin_engine.h"

#include "language-core/han.h"

#include <fcitx-utils/utf8.h>
#include <libime/pinyin/pinyindata.h>
#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinime.h>

#include <algorithm>
#include <array>
#include <set>
#include <sstream>
#include <unordered_set>

namespace modernime {
namespace {

using Spelling = std::pair<std::string, std::string>;

constexpr size_t kMaxChars = kMaxLearnedHanChars;
constexpr size_t kSyllableSize = 6;
constexpr size_t kMaxLength = kMaxChars * (kSyllableSize + 1);

bool isSyllable(std::string_view text) {
    const auto [begin, end] = libime::getPinyinMapV2().equal_range(text);
    return std::any_of(begin, end, [](const auto &entry) {
        return entry.flags() == libime::PinyinFuzzyFlag::None;
    });
}

// Find an exact, unambiguous segmentation with one syllable per character.
// Running the sentence decoder for every row blocks Fcitx at startup and can
// turn abbreviations or aliases into unrelated pronunciations.
std::string fullSpelling(std::string_view reading, size_t chars) {
    if (chars == 0 || chars > kMaxChars || reading.size() < chars ||
        reading.size() > chars * (kSyllableSize + 1) || reading.back() == '\'') return {};
    constexpr int ambiguous = -1;
    std::array<std::array<int, kMaxLength + 1>, kMaxChars + 1> previous{};
    previous[0][0] = 1;
    for (size_t start = 0; start < reading.size(); ++start) {
        for (size_t end = start + 1; end <= std::min(start + kSyllableSize, reading.size()); ++end) {
            if (reading[end - 1] == '\'') break;
            if (!isSyllable(reading.substr(start, end - start))) continue;
            const size_t next = end < reading.size() && reading[end] == '\'' ? end + 1 : end;
            for (size_t count = 0; count < chars; ++count) {
                const int source = previous[count][start];
                if (source == 0) continue;
                int &destination = previous[count + 1][next];
                destination = destination || source == ambiguous ? ambiguous : static_cast<int>(start + 1);
            }
        }
    }
    if (previous[chars][reading.size()] <= 0) return {};
    std::string result(reading);
    for (size_t end = reading.size(); chars > 1; --chars) {
        end = static_cast<size_t>(previous[chars][end] - 1);
        if (reading[end - 1] != '\'') result.insert(end, 1, '\'');
    }
    return result;
}

std::set<Spelling> storedSpellings(libime::PinyinDictionary &dictionary) {
    std::stringstream entries;
    dictionary.save(libime::PinyinDictionary::UserDict, entries, libime::PinyinDictFormat::Text);
    std::set<Spelling> result;
    std::string word, pronunciation, weight;
    while (entries >> word >> pronunciation >> weight) result.emplace(word, pronunciation);
    return result;
}

} // namespace

void PinyinEngine::reconcileUserDictionary(const std::vector<PinyinUserWord> &entries) {
    if (!ime_) return;
    auto &dictionary = *ime_->dict();
    constexpr auto user = libime::PinyinDictionary::UserDict;
    const auto stored = storedSpellings(dictionary);
    std::set<Spelling> active;
    std::unordered_set<std::string_view> unresolved;
    for (const auto &entry : entries) {
        if (entry.output.size() > kMaxChars * 4 || !isAllHan(entry.output)) continue;
        const size_t chars = fcitx::utf8::length(entry.output);
        if (chars < kMinLearnedHanChars || chars > (entry.curated ? kMaxChars : kMaxAutoUserDictChars)) continue;
        const auto pronunciation = fullSpelling(entry.reading, chars);
        if (pronunciation.empty()) {
            // For Shuangpin or initials the learned pronunciation is known
            // only to libime. Never replace it with a guessed full spelling.
            if (!entry.curated) unresolved.insert(entry.output);
            continue;
        }
        const auto [item, added] = active.emplace(entry.output, pronunciation);
        if (!added || stored.contains(*item)) continue;
        if (!entry.curated && isKnownWord(pronunciation, entry.output)) continue;
        dictionary.addWord(user, pronunciation, entry.output);
        ++revision_;
        dirty_ = true;
    }
    for (const auto &item : stored) {
        const auto &[word, pronunciation] = item;
        if (active.contains(item) || unresolved.contains(word)) continue;
        if (dictionary.removeWord(user, pronunciation, word)) {
            ++revision_;
            dirty_ = true;
        }
    }
}

} // namespace modernime
