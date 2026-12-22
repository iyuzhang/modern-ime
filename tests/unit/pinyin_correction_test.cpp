#include "language-core/language_core.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

namespace {

using namespace modernime;

bool hasCorrection(const CompositionQuery &result) {
    return std::ranges::any_of(result.candidates, [](const Candidate &candidate) {
        return candidate.source == CandidateSource::Correction;
    });
}

TEST_CASE("query_recoversRepeatedAndSwappedKeysWithoutChangingTheReading") {
    LanguageCore core(":memory:");
    for (const auto &[raw, clean] : {std::pair{"wozaiimenkoudengni", "wozaimenkoudengni"},
                                     std::pair{"chongxinqidondgiannao", "chongxinqidongdiannao"}}) {
        CAPTURE(raw);
        PinyinSession session;
        CompositionQuery result;
        const std::string_view keys(raw);
        for (size_t i = 1; i <= keys.size(); ++i) {
            result = core.query(keys.substr(0, i), 35, {}, false, &session);
        }
        const auto expected = core.candidates(clean, 1);
        REQUIRE_FALSE(expected.empty());
        REQUIRE_FALSE(result.candidates.empty());
        const auto &first = result.candidates.front();
        CHECK(first.source == CandidateSource::Correction);
        CHECK(first.annotation == "纠错");
        CHECK(first.text == expected.front().text);
        CHECK(first.full_pinyin == expected.front().full_pinyin);
        CHECK(result.top_sentence == first.text);
        CHECK_FALSE(core.isCleanPinyinMatch(keys, first.text, first.full_pinyin));
        REQUIRE_FALSE(result.syllable_boundaries.empty());
        CHECK(result.syllable_boundaries.back() == keys.size());
        const auto advance = advanceComposition("之前", keys, first);
        REQUIRE(advance);
        CHECK(advance->complete);
        CHECK(advance->selected_reading == keys);
        CHECK(advance->composed_text == "之前" + first.text);
        CHECK(std::ranges::any_of(result.candidates, [&](const Candidate &candidate) {
            return candidate.literal && candidate.text == keys;
        }));

        core.query(keys.substr(0, keys.size() - 1), 35, {}, false, &session);
        const auto restored = core.query(keys, 35, {}, false, &session);
        REQUIRE_FALSE(restored.candidates.empty());
        CHECK(restored.candidates.front().text == first.text);
        CHECK(restored.segmented_preedit == result.segmented_preedit);
        CHECK(restored.syllable_boundaries == result.syllable_boundaries);
        session.reset();
        CHECK_FALSE(hasCorrection(core.query(clean, 35, {}, false, &session)));
    }
}

TEST_CASE("query_limitsCorrectionsToUnresolvedFullPinyinSentences") {
    LanguageCore core(":memory:");
    const auto raw = "wozaiimenkoudengni";
    REQUIRE(hasCorrection(core.query(raw, 35)));
    CHECK_FALSE(hasCorrection(core.query(raw, 35, {}, true)));
    for (const auto token : {"building", "zhongguorenmingongheguo", "configurationmanager",
                             "wozaii'menkoudengni", "nihao", "jintianwanshangchishenme"}) {
        CAPTURE(token);
        CHECK_FALSE(hasCorrection(core.query(token, 35)));
    }
    CHECK_FALSE(hasCorrection(core.query("nihaonihaonihao" + std::string(raw), 35)));
    InputContextFeatures features;
    features.terminal = true;
    CHECK_FALSE(hasCorrection(core.query(raw, 35, features)));
    features.terminal = false;
    features.mode = InputMode::English;
    CHECK_FALSE(hasCorrection(core.query(raw, 35, features)));

    ConfigSnapshot config;
    config.fuzzy_pinyin.advanced_typo = false;
    core.applyConfig(config);
    CHECK_FALSE(hasCorrection(core.query(raw, 35)));
    config.fuzzy_pinyin.advanced_typo = true;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK_FALSE(hasCorrection(core.query(raw, 35)));
}

TEST_CASE("query_preservesPersonalMappingsForAReadingWithATypo") {
    LanguageCore core(":memory:");
    const auto raw = "wozaiimenkoudengni";
    REQUIRE(hasCorrection(core.query(raw, 35)));
    core.learnInMemory(raw, {}, "自定义短语", "", false);
    const auto result = core.query(raw, 35);
    CHECK_FALSE(hasCorrection(result));
    CHECK(std::ranges::any_of(result.candidates, [](const auto &candidate) {
        return candidate.text == "自定义短语" && candidate.source == CandidateSource::LearnedProbation;
    }));
}

} // namespace
