#pragma once

#include "contracts/contracts.h"

#include <string_view>
#include <vector>

namespace modernime {

// Resolves u-mode special inputs in full-pinyin mode:
// 1. Radical/component chaizi decomposition with tone-marked pinyin annotations (e.g. "ujinjinjin" -> "鑫")
// 2. Direct Unicode hex codepoint entry (e.g. "ux4e2d" -> "中", "ux1f680" -> "🚀")
// 3. Curated symbol categories (arrows, math, circled numbers, Greek letters, units, punctuation)
class UModeResolver {
public:
    // Reports whether input activates u-mode (full-pinyin only; never used in Shuangpin).
    static bool isUModeInput(std::string_view input);

    // Resolves u-mode candidates for chaizi decomposition, Unicode codepoints, and symbols.
    static std::vector<Candidate> resolve(std::string_view input, size_t limit = 35);
};

} // namespace modernime
