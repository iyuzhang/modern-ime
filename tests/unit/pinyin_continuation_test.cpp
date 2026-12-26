#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace modernime;

TEST_CASE("query_usesThePreviousWordOnlyForMatchingReadings") {
    LanguageCore core(":memory:");
    PinyinSession session;
    InputContextFeatures features;
    const auto query = [&](std::string_view word, std::string_view reading) {
        features.previous_chinese_word = word;
        return core.query(reading, 20, features, false, &session);
    };
    const auto normal = query("", "shijian");
    REQUIRE(normal.candidates.front().text == "时间");
    const auto ranked = query("突发", "shijian");
    REQUIRE_FALSE(ranked.candidates.empty());
    const auto &top = ranked.candidates.front();
    CHECK(top.text == "事件");
    CHECK(top.source == CandidateSource::Continuation);
    CHECK(top.consumed_input == 7);
    CHECK(top.full_pinyin == normal.candidates.front().full_pinyin);
    CHECK(ranked.top_sentence == top.text);
    CHECK(ranked.segmented_preedit == normal.segmented_preedit);
    CHECK(ranked.syllable_boundaries == normal.syllable_boundaries);
    CHECK(std::ranges::count(ranked.candidates, top.text, &Candidate::text) == 1);
    CHECK(std::ranges::count(ranked.candidates, "时间", &Candidate::text) == 1);
    CHECK(query("安排", "shijian").top_sentence == "时间");
    CHECK(query("我", "xiangbazheduan").top_sentence == "想把这段");
    CHECK(query("", "shijian").top_sentence == "时间");
    CHECK(query("突发", "shi'jian").top_sentence == "事件");
    CHECK(query("突发", "shi'jie").top_sentence == "世界");
    CHECK(query("突发", "shijia").candidates.front().source != CandidateSource::Continuation);
    CHECK(query("突发", "shijian").top_sentence == "事件");
    CHECK(core.candidates("shijian", 1, features).front().text == "事件");
    CHECK(query("git", "shijian").top_sentence == "时间");
    CHECK(query("突发", "git").candidates.front().literal);

    ConfigSnapshot config;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK(query("突发", "uijm").top_sentence == "事件");
    CHECK(query("安排", "uijm").top_sentence == "时间");
}

TEST_CASE("query_distinguishesStandaloneHistoryFromWordsLearnedTogether") {
    LanguageCore core(":memory:");
    const auto accept = [&](const std::string &raw, const std::string &word) {
        const auto options = core.candidates(raw, 1);
        REQUIRE_FALSE(options.empty());
        const auto &first = options.front();
        REQUIRE(first.text == word);
        core.learnInMemory(raw, first.full_pinyin, word, "editor", false, first.word_segments, false, false);
    };
    accept("fasong", "发送");
    accept("youjian", "邮件");
    accept("shubiao", "鼠标");
    InputContextFeatures features;
    features.previous_chinese_word = "鼠标";
    const auto ranked = core.query("youjian", 7, features);
    REQUIRE_FALSE(ranked.candidates.empty());
    CHECK(ranked.candidates.front().text == "右键");
    CHECK(ranked.top_sentence == "右键");
    CHECK(core.query("youjian", 7).top_sentence == "邮件");

    LanguageCore personal(":memory:");
    features.previous_chinese_word = "反复";
    REQUIRE(personal.query("lianxi", 7, features).top_sentence == "练习");
    personal.learnHistory("lian'xi", "联系", {"联系"});
    CHECK(personal.query("lianxi", 7, features).top_sentence == "练习");
    personal.learnHistory("fan'fu'lian'xi", "反复联系", {"反复", "联系"});
    CHECK(personal.query("lianxi", 7, features).top_sentence == "联系");
}

TEST_CASE("query_keepsALearnedSingleCharacterAfterAPrefix") {
    LanguageCore core(":memory:");
    core.learnHistory("chuan", "穿", {"穿"});
    core.learnHistory("ji'de'duo", "记得多", {"记得", "多"});
    InputContextFeatures features;
    features.previous_chinese_word = "多";
    REQUIRE(core.query("chuan", 5).top_sentence == "穿");
    CHECK(core.query("chuan", 5, features).top_sentence == "穿");
}

TEST_CASE("query_keepsThePreviousWordWhileALearnedChoiceIsOnProbation") {
    LanguageCore core(":memory:");
    InputContextFeatures features;
    features.previous_chinese_word = "突发";
    const auto pick = [&] {
        REQUIRE(core.lexicon().recordSelection("shijian", "时间"));
        core.refreshUserLexicon();
        return core.candidates("shijian", 5, features);
    };
    const auto first = pick();
    REQUIRE(first.size() > 1);
    CHECK(first[0].text == "事件");
    CHECK(first[1].text == "时间");
    const auto second = pick();
    REQUIRE_FALSE(second.empty());
    CHECK(second.front().text == "时间");
    CHECK(second.front().source == CandidateSource::LearnedPromoted);

    core.penalizeInMemory("shijian", "时间");
    const auto rejected = core.query("shijian", 5, features);
    REQUIRE_FALSE(rejected.candidates.empty());
    CHECK(rejected.candidates.front().source != CandidateSource::Continuation);
    CHECK(rejected.candidates.front().text != "时间");
    CHECK(rejected.top_sentence == rejected.candidates.front().text);
}

TEST_CASE("query_preservesExplicitPreferencesAndRestrictsContinuationToProse") {
    LanguageCore core(":memory:");
    InputContextFeatures features;
    features.previous_chinese_word = "突发";
    for (auto field : {&InputContextFeatures::terminal, &InputContextFeatures::email,
                       &InputContextFeatures::url, &InputContextFeatures::code_context}) {
        InputContextFeatures other;
        other.*field = true;
        const auto normal = core.candidates("shijian", 1, other);
        other.previous_chinese_word = features.previous_chinese_word;
        CHECK(core.candidates("shijian", 1, other) == normal);
    }
    features.traditional_chinese = true;
    CHECK(core.candidates("shijian", 1, features).front().text == "事件");
    features.traditional_chinese = false;
    REQUIRE(core.lexicon().upsert({.reading = "shijian", .output = "实践", .pinned = true}));
    core.refreshUserLexicon();
    CHECK(core.candidates("shijian", 1, features).front().text == "实践");
    REQUIRE(core.lexicon().blockEntry("ban", "班"));
    core.refreshUserLexicon();
    features.previous_chinese_word = "上";
    const auto filtered = core.query("ban", 35, features);
    CHECK(std::ranges::count(filtered.candidates, "班", &Candidate::text) == 0);
    CHECK(filtered.top_sentence != "班");
}
