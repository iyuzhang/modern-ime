#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include "language-core/quantity.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace modernime;

TEST_CASE("numberBeforeCaret_distinguishesNumbersFromIdentifiers") {
    for (const auto text : {"1", "今年2026", "付款 12.50", "时间09:30", "合计1,200.75", "-5", "第3", "¥98"}) {
        CAPTURE(text);
        CHECK(numberBeforeCaret(text) != NumberContext::None);
    }
    for (const auto text : {"", "7 ", "8.", "lib64", "ARMv8", "v1.0", "a_42", "#345", "/tmp/3", "0x12", "1.2.3",
                            "版本3", "版本 30.14", "订单号： 7", "型号: 2"}) {
        CAPTURE(text);
        CHECK(numberBeforeCaret(text) == NumberContext::None);
    }
}

TEST_CASE("query_ranksCompleteUnitsAfterNumbers") {
    LanguageCore core(":memory:");
    InputContextFeatures number;
    number.number = NumberContext::Integer;
    const auto check = [&](std::string_view reading, std::string_view expected) {
        CAPTURE(reading);
        const auto original = core.query(reading, 35);
        const auto ranked = core.query(reading, 35, number);
        REQUIRE_FALSE(ranked.candidates.empty());
        const auto &top = ranked.candidates.front();
        CHECK(top.text == expected);
        CHECK(top.consumed_input == reading.size());
        CHECK_FALSE(top.literal);
        CHECK(ranked.top_sentence == expected);
        CHECK(ranked.segmented_preedit == original.segmented_preedit);
        CHECK(std::ranges::count(ranked.candidates, top.text, &Candidate::text) == 1);
        CHECK(core.query(reading, 1, number).candidates.front().text == expected);
    };
    check("ge", "个");
    check("hao", "号");
    check("nian", "年");
    check("yue", "月");
    check("yuan", "元");
    check("dianban", "点半");
    check("xiaoshi", "小时");
    check("miao", "秒");
    number.number = NumberContext::Decimal;
    check("yuan", "元");
    CHECK(core.candidates("hao", 9, number) == core.candidates("hao", 9));
    number.number = NumberContext::Integer;
    ConfigSnapshot config;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    check("dmbj", "点半");
    check("ge", "个");
}

TEST_CASE("query_respectsUserChoicesAndExcludesProtectedContexts") {
    LanguageCore core(":memory:");
    for (auto field : {&InputContextFeatures::terminal, &InputContextFeatures::email,
                       &InputContextFeatures::url, &InputContextFeatures::code_context}) {
        InputContextFeatures features;
        features.*field = true;
        const auto normal = core.candidates("ge", 9, features);
        features.number = NumberContext::Integer;
        CHECK(core.candidates("ge", 9, features) == normal);
    }
    InputContextFeatures number;
    number.number = NumberContext::Integer;
    for (const auto keys : {"git", "key", "g", "yua", "gezi", "xian", "xiao", "xiaos"}) {
        CAPTURE(keys);
        CHECK(core.candidates(keys, 9, number) == core.candidates(keys, 9));
    }
    REQUIRE(core.lexicon().upsert({.reading = "yuan", .output = "圆", .pinned = true}));
    REQUIRE(core.lexicon().blockEntry("ge", "个"));
    core.refreshUserLexicon();
    CHECK(core.candidates("yuan", 7, number).front().text == "圆");
    const auto filtered = core.query("ge", 12, number);
    CHECK(std::ranges::count(filtered.candidates, "个", &Candidate::text) == 0);
    CHECK(filtered.top_sentence != "个");
    number.traditional_chinese = true;
    CHECK(core.candidates("xiaoshi", 7, number).front().text == "小時");
}
