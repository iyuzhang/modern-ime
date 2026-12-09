#pragma once

#include "contracts/contracts.h"

#include <ctime>
#include <optional>
#include <string_view>
#include <vector>

namespace modernime {

// Resolves dynamic date/time/weekday expressions, v-mode number/currency/date/math
// conversions, and curated pinyin-to-emoji suggestions.
class SpecialInputResolver {
public:
    // Reports whether input activates v-mode (e.g. "v123", "v1+2*3", "v2026.12.8").
    static bool isVModeInput(std::string_view input);

    // Resolves v-mode candidates for numbers, currency, Chinese dates, and math.
    static std::vector<Candidate> resolveVMode(std::string_view input);

    // Resolves dynamic date/time/weekday candidates for triggers like "rq", "sj", "xq".
    static std::vector<Candidate> resolveQuickExpressions(std::string_view input,
                                                          std::optional<std::tm> nowOverride = std::nullopt);

    // Returns curated emoji candidates matching an exact pinyin reading.
    static std::vector<Candidate> resolveEmoji(std::string_view input);

    // Expands dynamic template macros ({date}, {date_cn}, {time}, {datetime}, {week})
    // in manual or replacement user phrases.
    static std::string expandPhraseMacros(std::string_view text,
                                          std::optional<std::tm> nowOverride = std::nullopt);
};

} // namespace modernime
