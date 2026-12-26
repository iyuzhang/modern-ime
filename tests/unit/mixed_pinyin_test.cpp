#include "language-core/han.h"
#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace {

using namespace modernime;

bool containsMixed(const CompositionQuery &query) {
    return std::ranges::any_of(query.candidates, [](const Candidate &candidate) {
        return candidate.source == CandidateSource::Mixed;
    });
}

TEST_CASE("query_composesOneTechnicalTermAtChineseWordBoundaries") {
    LanguageCore core(":memory:");
    const auto check = [&](std::string_view raw, std::string_view expected, std::string_view preedit,
                           const std::vector<size_t> &boundaries, std::string_view tail) {
        CAPTURE(raw);
        const auto response = core.query(raw, 9);
        REQUIRE_FALSE(response.candidates.empty());
        const auto &first = response.candidates.front();
        CHECK(first.source == CandidateSource::Mixed);
        CHECK_FALSE(first.literal);
        CHECK(first.annotation == "混输");
        CHECK(first.text == expected);
        CHECK(first.canonical_text == expected);
        CHECK(response.top_sentence == expected);
        CHECK(response.segmented_preedit == preedit);
        CHECK(response.syllable_boundaries == boundaries);
        CHECK(first.consumed_input == raw.size());
        CHECK(first.full_pinyin == tail);
        CHECK(first.word_segments.empty() == tail.empty());
        CHECK(core.digitAction(raw, {}, response.candidates) == DigitAction::Select);
        CHECK(std::ranges::any_of(response.candidates, [&](const Candidate &item) {
            return item.literal && item.text == raw;
        }));
        CHECK(std::ranges::all_of(response.candidates, [](const Candidate &item) {
            return item.source == CandidateSource::Mixed || item.literal || isAllHan(item.text);
        }));
        const auto advance = advanceComposition({}, raw, first);
        REQUIRE(advance);
        CHECK(advance->complete);
        CHECK(advance->composed_text == expected);
    };
    check("dakaigithub", "打开 GitHub", "da kai github", {0, 2, 5, 11}, "");
    check("ubuntuanzhuang", "Ubuntu 安装", "ubuntu an zhuang", {0, 6, 8, 14}, "an'zhuang");
    check("dakaigithubkankan", "打开 GitHub 看看", "da kai github kan kan", {0, 2, 5, 11, 14, 17}, "kan'kan");
    check("gitde", "Git 的", "git de", {0, 3, 5}, "de");
    check("hegit", "和 Git", "he git", {0, 2, 5}, "");
    CHECK(core.query("anzhuangdocker", 1).candidates.at(0).text == "安装 Docker");
    CHECK(core.query("qugithub", 5).candidates.at(0).text == "去 GitHub");
    CHECK(core.query("githuba", 5).candidates.at(0).text == "GitHub 啊");
    CHECK(core.query("githubma", 5).candidates.at(0).text == "GitHub 吗");
}

TEST_CASE("query_preservesSpellingAcrossMixedScriptAndSpacingPreferences") {
    LanguageCore core(":memory:");
    ConfigSnapshot config;
    config.insert_spacing = false;
    core.applyConfig(config);
    const auto compact = core.query("dakaigithubkankan", 5);
    REQUIRE_FALSE(compact.candidates.empty());
    CHECK(compact.candidates.front().text == "打开GitHub看看");
    InputContextFeatures traditional;
    traditional.traditional_chinese = true;
    const auto result = core.query("dakaigithub", 5, traditional);
    REQUIRE_FALSE(result.candidates.empty());
    CHECK(result.candidates.front().text == "打開GitHub");
    CHECK(result.top_sentence == "打開GitHub");
    CHECK(result.candidates.front().canonical_text == "打开GitHub");
}

TEST_CASE("query_limitsTechnicalTermsToFullPinyinInAutomaticProse") {
    LanguageCore core(":memory:");
    const auto raw = "dakaigithub";
    REQUIRE(containsMixed(core.query(raw, 5)));
    for (const auto field : {&InputContextFeatures::terminal, &InputContextFeatures::email,
                             &InputContextFeatures::url, &InputContextFeatures::code_context}) {
        InputContextFeatures features;
        features.*field = true;
        CHECK_FALSE(containsMixed(core.query(raw, 5, features)));
    }
    for (const auto mode : {InputMode::Chinese, InputMode::English}) {
        InputContextFeatures features;
        features.mode = mode;
        CHECK_FALSE(containsMixed(core.query(raw, 5, features)));
    }
    CHECK_FALSE(containsMixed(core.query(raw, 5, {}, true)));
    ConfigSnapshot config;
    config.enable_english_completion = false;
    core.applyConfig(config);
    CHECK_FALSE(containsMixed(core.query(raw, 5)));
    config.enable_english_completion = true;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK_FALSE(containsMixed(core.query(raw, 5)));
}

TEST_CASE("query_keepsCompleteChineseReadingsIdentifiersAndPersonalEntries") {
    LanguageCore core(":memory:");
    for (const auto raw : {"bugou", "apima", "debug", "github", "vscodedemo", "usbmode",
                           "zhegeapifu", "zhegebug",
                           "dakaigithub/dir", "dakaigithub=1", "dakaiGitHub", "dakai'github"}) {
        CAPTURE(raw);
        CHECK_FALSE(containsMixed(core.query(raw, 9)));
    }
    for (const auto raw : {"usbmode", "vscodedemo", "dakaigithub=1", "dakaigithub/dir"}) {
        CAPTURE(raw);
        CHECK(core.query(raw, 9).candidates.at(0).text == raw);
    }
    InputContextFeatures editor;
    editor.scope = "editor";
    const auto raw = "dakaigithub";
    REQUIRE(core.lexicon().recordInputPreference(raw, editor.scope, false));
    core.refreshUserLexicon();
    CHECK_FALSE(containsMixed(core.query(raw, 9, editor)));
    REQUIRE(core.lexicon().upsert({.reading = raw, .output = "打开代码仓库", .pinned = true}));
    core.refreshUserLexicon();
    CHECK(core.query(raw, 9).candidates.at(0).text == "打开代码仓库");
}

} // namespace
