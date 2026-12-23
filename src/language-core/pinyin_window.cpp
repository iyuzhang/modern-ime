#include "language-core/pinyin_window.h"

#include <libime/core/segmentgraph.h>

#include <algorithm>
#include <array>
#include <string>

namespace modernime {
namespace {

constexpr size_t kFullKeys = 96;
constexpr size_t kFullSyllables = 36;
constexpr size_t kShuangpinKeys = 48;
constexpr size_t kShuangpinSyllables = 18;
constexpr size_t kMaxInitials = 18;
constexpr size_t kMaxPaths = 2048;
constexpr size_t kShortInputKeys = 12;
static_assert((1u << (kShortInputKeys - 1)) <= kMaxPaths);

size_t syllableBoundary(const libime::SegmentGraph &graph, size_t keys, size_t syllables);
size_t segmentationLimit(std::string_view input, libime::PinyinFuzzyFlags flags);

} // namespace

std::string_view pinyinWindow(std::string_view input, libime::PinyinFuzzyFlags flags,
                              const libime::ShuangpinProfile *profile) {
    // Each gap is either a syllable boundary or not. Up to 12 keys
    // therefore fit the path budget even if every split is possible.
    if (input.size() <= kShortInputKeys || (profile && input.size() <= kShuangpinSyllables)) return input;

    // Look past the key limit by a syllable so that cutting the window
    // does not split the next syllable or a pair of Shuangpin keys.
    const auto keys = profile ? kShuangpinKeys : kFullKeys;
    const auto probe = std::string(input.substr(0, keys + kMaxPinyinSyllableKeys));
    const libime::PinyinFuzzyFlags exact;
    if (profile) {
        const auto graph = libime::PinyinEncoder::parseUserShuangpin(probe, *profile, exact);
        return input.substr(0, syllableBoundary(graph, keys, kShuangpinSyllables));
    }

    const auto graph = libime::PinyinEncoder::parseUserPinyin(probe, exact);
    auto end = syllableBoundary(graph, keys, kFullSyllables);
    // Recheck the actual prefix with the decoder's fuzzy flags. Truncating
    // the final syllable can give an earlier segment new interpretations.
    while (end > kShortInputKeys) {
        const auto limit = segmentationLimit(input.substr(0, end), flags);
        if (limit == end) break;
        end = syllableBoundary(graph, limit, kFullSyllables);
    }
    return input.substr(0, end);
}

namespace {

size_t syllableBoundary(const libime::SegmentGraph &graph, size_t keys, size_t syllables) {
    const auto *node = &graph.start();
    size_t initials = 0;
    while (syllables && node->nextSize()) {
        const auto nexts = node->nexts();
        const auto next = std::max_element(nexts.begin(), nexts.end(), [](const auto &lhs, const auto &rhs) {
            return lhs.index() < rhs.index();
        });
        if (next->index() > keys) break;
        const auto part = graph.segment(node->index(), next->index());
        if (part.front() != '\'') {
            const bool initial = part.size() == 1 || part == "zh" || part == "ch" || part == "sh";
            if (initial && ++initials > kMaxInitials) break;
            --syllables;
        }
        node = &*next;
    }
    return node->index() ? node->index() : std::min(keys, graph.size());
}

size_t segmentationLimit(std::string_view input, libime::PinyinFuzzyFlags flags) {
    // Count paths in key order without enumerating them. Each occurrence
    // of xian, for example, can be read as one syllable or as xi + an.
    const auto graph = libime::PinyinEncoder::parseUserPinyin(std::string(input), flags);
    std::array<size_t, kFullKeys + 1> paths{};
    paths.front() = 1;
    for (size_t offset = 0; offset <= graph.size(); ++offset) {
        if (!paths[offset]) continue;
        if (paths[offset] > kMaxPaths) return offset - 1;
        for (const auto &next : graph.node(offset).nexts()) paths[next.index()] += paths[offset];
    }
    return input.size();
}

} // namespace
} // namespace modernime
