#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include "language-core/quantity.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace modernime;

TEST_CASE("quantityHints_distinguishesNumbersFromIdentifiers") {
    for (const auto text : {"1", "今年2026", "付款 12.50", "出发时间9", "合计1,200.75", "-5", "第3", "¥98"}) {
        CAPTURE(text);
        CHECK(QuantityHints(text).active());
    }
    for (const auto text : {"", "7 ", "8.", "lib64", "ARMv8", "v1.0", "a_42", "#345", "/tmp/3", "0x12", "1.2.3",
                            "版本3", "版本 30.14", "订单号： 7", "型号: 2", "方案1", "项目8", "图3",
                            "选项 2", "错误码 401", "时间09:30", "用户10001", "用户 10001", "频道5"}) {
        CAPTURE(text);
        CHECK_FALSE(QuantityHints(text).active());
    }
}

TEST_CASE("query_ranksCompleteUnitsAfterNumbers") {
    LanguageCore core(":memory:");
    InputContextFeatures number;
    number.quantity = QuantityHints("3");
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
    check("dao", "道");
    check("fute", "伏特");
    number.quantity = QuantityHints::afterDigit();
    check("ge", "个");
    check("nian", "年");
    check("yuan", "元");
    check("hao", "号");
    CHECK(core.candidates("shi", 7, number).front().text == core.candidates("shi", 7).front().text);
    number.quantity = QuantityHints("第3");
    check("ke", "课");
    number.quantity = QuantityHints("8000");
    CHECK(core.candidates("shi", 7, number).front().text == core.candidates("shi", 7).front().text);
    CHECK(core.candidates("zhe", 9, number) == core.candidates("zhe", 9));
    number.quantity = QuantityHints("9.5");
    check("yuan", "元");
    CHECK(core.candidates("hao", 9, number) == core.candidates("hao", 9));
    number.quantity = QuantityHints("3");
    ConfigSnapshot config;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    check("dmbj", "点半");
    check("ge", "个");
}

TEST_CASE("query_resolvesCountersUsingExistingNeighbors") {
    LanguageCore core(":memory:");
    const auto check = [&](std::string_view before, std::string_view keys,
                           std::string_view after, std::string_view expected) {
        CAPTURE(before, keys, after);
        InputContextFeatures features;
        features.quantity = QuantityHints(before, after);
        const auto result = core.query(keys, 7, features);
        REQUIRE_FALSE(result.candidates.empty());
        CHECK(result.candidates.front().text == expected);
        CHECK(result.top_sentence == expected);
        CHECK(result.candidates.front().consumed_input == keys.size());
    };
    check("2", "ke", "树", "棵");
    check("2", "ke", "星", "颗");
    check("2", "ke", "盐", "克");
    check("旅行箱里有3", "jian", "衣服", "件");
    check("3", "jian", "办公室", "间");
    check("21", "shi", "纪", "世");
    check("明天上午 9", "shi", "", "时");
    check("地址 302", "shi", "", "室");
    check("办公楼： 201", "shi", "。", "室");
    check("三单元1201", "shi", "", "室");
    check("二棟 803", "shi", "", "室");
    check("房号: 510", "shi", "", "室");
    check("房号: 510", "shi", "什么", "是");
    check("花园面积80", "ping", "方米", "平");
    check("9", "dao", "15", "到");
    check("9", "dao", "菜", "道");
    check("3", "zhi", "蓝色钢笔", "支");
    check("3", "zhi", "猫", "只");
    check("复印5", "fen", "。", "份");
    check("3", "mei", "元", "美");
    check("3", "mei", "硬币", "枚");
    check("25", "li", "米", "厘");
    check("25", "li", "药", "粒");
    check("第3", "zhang", "。", "章");
    check("25", "duo", "花", "朵");
    check("50", "duo", "次", "多");
    check("30", "she", "氏度", "摄");
    check("98.6", "hua", "氏度", "华");
    check("30", "he", "40", "和");
    check("3", "zhi", "后", "之");
    check("3", "zhihou", "。", "之后");
}

TEST_CASE("query_respectsUserChoicesAndExcludesProtectedContexts") {
    LanguageCore core(":memory:");
    for (auto field : {&InputContextFeatures::terminal, &InputContextFeatures::email,
                       &InputContextFeatures::url, &InputContextFeatures::code_context}) {
        InputContextFeatures features;
        features.*field = true;
        const auto normal = core.candidates("ge", 9, features);
        features.quantity = QuantityHints("3");
        CHECK(core.candidates("ge", 9, features) == normal);
    }
    InputContextFeatures number;
    number.quantity = QuantityHints("3");
    for (const auto keys : {"git", "key", "yua", "gezi", "xian", "xiao", "xiaos"}) {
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

TEST_CASE("query_keepsUnitSymbolsEditableAndPreservesTypedCase") {
    LanguageCore core(":memory:");
    InputContextFeatures number;
    number.quantity = QuantityHints("9.5");
    for (const auto *keys : {"g", "m", "kg", "mm", "cm", "ms", "min", "kw", "mah", "hz", "gb", "px", "fps"}) {
        CAPTURE(keys);
        const auto response = core.query(keys, 9, number);
        REQUIRE_FALSE(response.candidates.empty());
        const auto &first = response.candidates.front();
        CHECK(first.text == keys);
        CHECK(first.annotation == "单位");
        CHECK(first.source == CandidateSource::Quantity);
        CHECK(first.literal);
        CHECK(response.top_sentence == keys);
        CHECK_FALSE(core.shouldAutoCommitLiteral(keys, number, response.candidates));
        CHECK(std::ranges::count(response.candidates, keys, &Candidate::text) == 1);
        CHECK(core.candidates(keys, 1, number).front().text == keys);
    }
    const auto bytes = core.candidates("gb", 7, number);
    REQUIRE(bytes.size() > 2);
    CHECK(bytes[1].text == "GB");
    CHECK(bytes[1].consumed_input == 2);
    CHECK(bytes[1].literal);
    CHECK(bytes[1].source == CandidateSource::Quantity);
    CHECK_FALSE(bytes[2].literal);
    CHECK(core.candidates("miao", 7, number).front().text == "秒");
    CHECK(core.candidates("ge", 7, number).front().text == "个");
    CHECK(core.candidates("mi", 7, number).front().text == "米");
    CHECK(core.candidates("kg", 7).front().text != "kg");
}

TEST_CASE("query_respectsModeAndPreferencesBeforeUnitSymbols") {
    LanguageCore core(":memory:");
    for (auto field : {&InputContextFeatures::terminal, &InputContextFeatures::email,
                       &InputContextFeatures::url, &InputContextFeatures::code_context}) {
        InputContextFeatures features;
        features.*field = true;
        const auto normal = core.candidates("kg", 7, features);
        features.quantity = QuantityHints("3");
        CHECK(core.candidates("kg", 7, features) == normal);
    }
    for (auto mode : {InputMode::Chinese, InputMode::English}) {
        InputContextFeatures features;
        features.mode = mode;
        const auto normal = core.candidates("kg", 7, features);
        features.quantity = QuantityHints("3");
        CHECK(core.candidates("kg", 7, features) == normal);
    }
    InputContextFeatures number;
    number.quantity = QuantityHints("3");
    number.scope = "editor";
    REQUIRE(core.lexicon().upsert({.reading = "ms", .output = "美食", .pinned = true}));
    REQUIRE(core.lexicon().recordInputPreference("min", number.scope, false));
    core.refreshUserLexicon();
    CHECK(core.candidates("ms", 7, number).front().text == "美食");
    CHECK_FALSE(core.candidates("min", 7, number).front().literal);
    ConfigSnapshot config;
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK(core.candidates("kg", 7, number) == core.candidates("kg", 7));
}
