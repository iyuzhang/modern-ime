#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
constexpr size_t SAMPLE_COUNT = 500;
constexpr size_t SYNTHETIC_LEXICON_SIZE = 10'000;
constexpr std::array<std::string_view, 1> SHORT_INPUTS{"nihao"};
constexpr std::array<std::string_view, 3> LONG_INPUTS{
    "miaokongchumoban", "woxianghezhenzhunaicha", "jintiankeyiqichifan",
};

std::optional<double> candidateP95(const modernime::LanguageCore &core, std::span<const std::string_view> inputs, size_t candidateLimit) {
    std::vector<double> milliseconds;
    milliseconds.reserve(SAMPLE_COUNT);
    for (size_t iteration = 0; iteration < SAMPLE_COUNT; ++iteration) {
        const auto started = std::chrono::steady_clock::now();
        const auto candidates = core.candidates(inputs[iteration % inputs.size()], candidateLimit);
        const auto finished = std::chrono::steady_clock::now();
        if (candidates.empty()) return std::nullopt;
        milliseconds.push_back(std::chrono::duration<double, std::milli>(finished - started).count());
    }
    std::sort(milliseconds.begin(), milliseconds.end());
    return milliseconds.at(SAMPLE_COUNT * 95 / 100 - 1);
}

bool populateLexicon(modernime::LanguageCore &core) {
    constexpr std::array<std::string_view, 10> SYLLABLES{
        "jin", "tian", "ke", "yi", "qi", "chi", "fan", "xiang", "zhen", "zhu",
    };
    constexpr std::array<std::string_view, 10> CHARACTERS{
        "今", "天", "可", "以", "起", "吃", "饭", "想", "珍", "珠",
    };
    modernime::Lexeme matchingEntry;
    matchingEntry.reading = LONG_INPUTS.front();
    matchingEntry.output = "妙控触摸板";
    if (!core.lexicon().upsert(std::move(matchingEntry))) return false;

    for (size_t index = 0; index + 1 < SYNTHETIC_LEXICON_SIZE; ++index) {
        modernime::Lexeme entry;
        auto combination = index;
        for (size_t position = 0; position < 4; ++position) {
            entry.reading += SYLLABLES[combination % SYLLABLES.size()];
            entry.output += CHARACTERS[combination % SYLLABLES.size()];
            combination /= SYLLABLES.size();
        }
        if (!core.lexicon().upsert(std::move(entry))) return false;
    }
    return true;
}
} // namespace

int main() {
    modernime::LanguageCore core(":memory:");
    const auto shortP95 = candidateP95(core, SHORT_INPUTS, 9);
    const auto longP95 = candidateP95(core, LONG_INPUTS, 35);
    if (!shortP95 || !longP95 || !populateLexicon(core)) return 2;
    const auto start = std::chrono::steady_clock::now();
    core.refreshUserLexicon();
    const auto refreshMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const auto populatedP95 = candidateP95(core, LONG_INPUTS, 35);
    if (!populatedP95) return 2;

    std::cout << "keyboard_candidate_model_p95_ms=" << *shortP95 << '\n';
    std::cout << "keyboard_long_candidate_model_p95_ms=" << *longP95 << '\n';
    std::cout << "keyboard_populated_lexicon_candidate_model_p95_ms=" << *populatedP95 << '\n';
    std::cout << "keyboard_10k_han_lexicon_refresh_ms=" << refreshMs << '\n';
    if (*shortP95 <= 20.0 && refreshMs <= 5000.0) return 0;
    std::cerr << "Exceeded the 20 ms short-input or 5000 ms refresh budget\n";
    const auto *enforce = std::getenv("MODERN_IME_ENFORCE_LATENCY");
    return enforce && std::string_view(enforce) == "1" ? 3 : 0;
}
