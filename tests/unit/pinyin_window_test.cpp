#include "language-core/pinyin_window.h"

#include "language-core/pinyin_engine.h"

#include <catch2/catch_test_macros.hpp>

#include <libime/core/segmentgraph.h>
#include <libime/pinyin/shuangpinprofile.h>

#include <string>

using modernime::pinyinWindow;
using Flag = libime::PinyinFuzzyFlag;

TEST_CASE("pinyinWindow_keepsNaturalClausesAndRespectsSyllableBoundaries") {
    const libime::PinyinFuzzyFlags exact;
    const std::string clause = "ruguomingtianzaoshangqilaifaxianwaimianhaizaixiayu";
    CHECK(pinyinWindow(clause, exact) == clause);
    std::string sentence;
    for (int i = 0; i < 18; ++i) sentence += "zhong";
    const auto input = sentence + "guozhuang";
    CHECK(pinyinWindow(input, exact) == sentence + "guo");
    std::string shortSyllables;
    for (int i = 0; i < 36; ++i) shortSyllables += "ni";
    CHECK(pinyinWindow(shortSyllables + "hao", exact) == shortSyllables);
    CHECK(pinyinWindow(std::string(108, 'n'), exact) == std::string(18, 'n'));
    for (const auto *initial : {"sh", "ch", "zh"}) {
        std::string repeated;
        for (int i = 0; i < 72; ++i) repeated += initial;
        CHECK(pinyinWindow(repeated, exact).size() <= 36);
    }
}

TEST_CASE("pinyinWindow_limitsAmbiguityOnTheActualDecodedPrefix") {
    const libime::PinyinFuzzyFlags fuzzy{Flag::Inner, Flag::InnerShort, Flag::PartialFinal,
                                         Flag::CommonTypo, Flag::AdvancedTypo, Flag::VE_UE};
    std::string repeated;
    for (int i = 0; i < 36; ++i) repeated += "xian";
    for (const std::string &input : {repeated, std::string("xiengananananaoxianaoania"),
                                     std::string("xianinanianexietiantianjianaoania")}) {
        CAPTURE(input);
        for (size_t length = 1; length <= input.size(); ++length) {
            const auto keys = std::string_view(input).substr(0, length);
            const auto window = pinyinWindow(keys, fuzzy);
            CAPTURE(keys, window);
            REQUIRE_FALSE(window.empty());
            REQUIRE(keys.starts_with(window));
            REQUIRE(window.size() <= 96);
            const auto graph = libime::PinyinEncoder::parseUserPinyin(std::string(window), fuzzy);
            size_t paths = 0;
            graph.dfs([&](const auto &, const auto &) { return ++paths <= 2048; });
            REQUIRE(paths <= 2048);
        }
    }
}

TEST_CASE("pinyinWindow_preservesShuangpinPairsAndSeparators") {
    const libime::PinyinFuzzyFlags exact;
    const libime::ShuangpinProfile profile(libime::ShuangpinBuiltinProfile::Xiaohe);
    std::string text;
    for (int i = 0; i < 9; ++i) text += "nihc";
    CHECK(pinyinWindow(text + "nihc", exact, &profile) == text);
    const std::string marked = "xi'an'xi'an'xi'an'xi'an'xi'an";
    CHECK(pinyinWindow(marked, exact) == marked);
}

TEST_CASE("decode_preservesShuangpinEditingStopsBeyondTheCandidateWindow") {
    modernime::PinyinEngine engine("/usr/share/libime/sc.dict");
    engine.configure(modernime::PinyinScheme::ShuangpinXiaohe, {});
    std::string input;
    for (int i = 0; i < 9; ++i) input += "nihc";
    const auto result = engine.decode(input + "ni'hcn");
    REQUIRE_FALSE(result.sentences.empty());
    CHECK(result.sentences.front().consumed_input == input.size());
    REQUIRE(result.syllable_boundaries.size() == 21);
    CHECK(result.syllable_boundaries[18] == input.size());
    CHECK(result.syllable_boundaries[19] == input.size() + 3);
    CHECK(result.syllable_boundaries[20] == input.size() + 5);
}
