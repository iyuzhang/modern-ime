#include "contracts/contracts.h"
#include "language-core/english_completer.h"
#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include "language-core/opencc_converter.h"
#include "language-core/punctuation_engine.h"
#include "language-core/special_input.h"
#include "language-core/u_mode_resolver.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>

TEST_CASE("punctuationEngine_mapsChineseAndPairedQuotes") {
    modernime::PunctuationEngine engine;
    modernime::PunctuationContext ctx;
    ctx.mode = modernime::PunctuationMode::Chinese;
    ctx.input_mode = modernime::InputMode::Chinese;

    REQUIRE(engine.map(',', ctx) == "，");
    REQUIRE(engine.map('.', ctx) == "。");
    REQUIRE(engine.map('?', ctx) == "？");
    REQUIRE(engine.map('!', ctx) == "！");
    REQUIRE(engine.map(':', ctx) == "：");
    REQUIRE(engine.map(';', ctx) == "；");
    REQUIRE(engine.map('(', ctx) == "（");
    REQUIRE(engine.map(')', ctx) == "）");
    REQUIRE(engine.map('[', ctx) == "【");
    REQUIRE(engine.map(']', ctx) == "】");
    REQUIRE(engine.map('<', ctx) == "《");
    REQUIRE(engine.map('>', ctx) == "》");
    REQUIRE(engine.map('\\', ctx) == "、");
    REQUIRE(engine.map('^', ctx) == "……");
    REQUIRE(engine.map('_', ctx) == "——");
    REQUIRE(engine.map('"', ctx) == "“");
    REQUIRE(engine.map('"', ctx) == "”");
    REQUIRE(engine.map('\'', ctx) == "‘");
    REQUIRE(engine.map('\'', ctx) == "’");
    engine.resetPairs();
    REQUIRE(engine.map('"', ctx) == "“");
}

TEST_CASE("punctuationEngine_smartModeRespectsAsciiDigitTerminalAndCodeContexts") {
    modernime::PunctuationEngine engine;

    modernime::PunctuationContext afterChinese;
    afterChinese.mode = modernime::PunctuationMode::Smart;
    afterChinese.input_mode = modernime::InputMode::Auto;
    REQUIRE(engine.map(',', afterChinese) == "，");
    REQUIRE(engine.map('.', afterChinese) == "。");
    REQUIRE_FALSE(engine.map('_', afterChinese).has_value());

    modernime::PunctuationContext afterAscii = afterChinese;
    afterAscii.after_ascii_word = true;
    REQUIRE_FALSE(engine.map(',', afterAscii).has_value());
    REQUIRE_FALSE(engine.map(':', afterAscii).has_value());

    modernime::PunctuationContext afterDigit = afterChinese;
    afterDigit.after_digit = true;
    REQUIRE_FALSE(engine.map('.', afterDigit).has_value());
    REQUIRE_FALSE(engine.map(':', afterDigit).has_value());
    REQUIRE_FALSE(engine.map(',', afterDigit).has_value());
    REQUIRE(engine.map('!', afterDigit) == "！");

    modernime::PunctuationContext terminal = afterChinese;
    terminal.terminal = true;
    REQUIRE_FALSE(engine.map(',', terminal).has_value());

    modernime::PunctuationContext englishPunc = afterChinese;
    englishPunc.mode = modernime::PunctuationMode::English;
    REQUIRE_FALSE(engine.map(',', englishPunc).has_value());
}

TEST_CASE("Straight quotes and semicolons depend on the current line and explicit syntax") {
    using modernime::PunctuationEngine;
    for (const auto *line : {"git commit -m ", "git commit --message ", "请看 git commit -m ",
                             "例如 ssh -i ", "cmd --flag=", "env NAME = ",
                             "中文\n  NAME=", "  command\t-q\t"}) {
        CAPTURE(line);
        CHECK(PunctuationEngine::followsAsciiSyntax('"', line));
        CHECK(PunctuationEngine::followsAsciiSyntax('\'', line));
        CHECK_FALSE(PunctuationEngine::followsAsciiSyntax(',', line));
    }
    for (const auto *line : {"git commit -m", "中文 -m ", "git 后面加 -m ", "label ",
                             "word - ", "123 = ", "A -- ", "\t", ""}) {
        CAPTURE(line);
        CHECK_FALSE(PunctuationEngine::followsAsciiSyntax('"', line));
    }
    CHECK(PunctuationEngine::followsAsciiSyntax(';', "上一行\nSELECT 1"));
    CHECK_FALSE(PunctuationEngine::followsAsciiSyntax(';', "SELECT 1\n123"));
    CHECK_FALSE(PunctuationEngine::followsAsciiSyntax(';', "本次共 10"));
    CHECK_FALSE(PunctuationEngine::followsAsciiSyntax(';', "请看 PDF"));
    CHECK_FALSE(PunctuationEngine::followsAsciiSyntax(';', std::string(1024, 'x')));
}

TEST_CASE("Spaced control statements keep ASCII parentheses at the start of a line") {
    using modernime::PunctuationEngine;
    for (const auto *line : {"if ", "  while  ", "\tfor\t", "前一行\n  switch ", "catch ", "else if ", "foreach "}) {
        CAPTURE(line);
        CHECK(PunctuationEngine::followsAsciiSyntax('(', line));
        CHECK_FALSE(PunctuationEngine::followsAsciiSyntax('"', line));
    }
    for (const auto *line : {"", "   ", "diff ", "IF ", "for example ", "请看 if ", "what if ", "if", "API ",
                             "if \n", "switch: ", "else if you ", "\t#if ", "如果 "}) {
        CAPTURE(line);
        CHECK_FALSE(PunctuationEngine::followsAsciiSyntax('(', line));
    }
    CHECK_FALSE(PunctuationEngine::followsAsciiSyntax('(', std::string(200, ' ') + "if "));
}

TEST_CASE("Bilingual clauses preserve dots and colons in filenames, versions and times") {
    using modernime::PunctuationEngine;
    for (const auto *text : {"请发 PDF", "使用HTTP", "系统是 iOS", "兼容 iPadOS", "你用的是 Python", "使用 Git", "支持 Linux",
                             "推荐用 python", "我提了个 pr", "现在是 8:05", "开始：23:59:30", "安装 v2.0.4"}) {
        CAPTURE(text);
        CHECK(PunctuationEngine::followsMixedTerm(text));
    }
    for (const auto *text : {"PDF", "Look at PDF", "文档 PDF ", "请发 pdf", "符号 X", "格式 key_ID", "表格 A1",
                             "参数 parseURL", "内容 kABC", "函数 getID", "路径 ./中文PDF", "链接 https://example.org/下载PDF",
                             "地址 10.0.0.1", "请看 a.pdf", "使用 std::ID", "路径 /PDF", "金额 100", "时间 25:01",
                             "现在 08:61", "今天 8:45:00.1", "列名：id", "版本 v2.", "链接 https://example.org/API",
                             "你使用的是 foo_bar", "切换分支 git log", "工具路径：bin", "输入参数 parseUrl",
                             "完整路径 ./task", "请设置 foo2", "使用命令 x", "你使用的是 https://api"}) {
        CAPTURE(text);
        CHECK_FALSE(PunctuationEngine::followsMixedTerm(text));
    }
    CHECK(PunctuationEngine::followsMixedTerm("升级到 ", "V2.0"));
    CHECK_FALSE(PunctuationEngine::followsMixedTerm("升级到 ", "1.0"));

    PunctuationEngine engine;
    modernime::PunctuationContext context;
    context.after_digit = context.after_ascii_word = context.after_mixed_term = true;
    CHECK(engine.map(',', context) == "，");
    CHECK(engine.map('!', context) == "！");
    CHECK(engine.map('?', context) == "？");
    CHECK(engine.map(';', context) == "；");
    CHECK_FALSE(engine.map('.', context));
    CHECK_FALSE(engine.map(':', context));
    context.terminal = true;
    CHECK_FALSE(engine.map(',', context));
    CHECK_FALSE(engine.map('?', context));
    context.terminal = false;
    context.url = true;
    CHECK_FALSE(engine.map('!', context));
    context.url = false;
    context.email = true;
    CHECK_FALSE(engine.map(';', context));
    context.email = false;
    context.code_context = true;
    CHECK_FALSE(engine.map('?', context));
}

TEST_CASE("punctuationEngine_pairsSmartDelimitersAcrossLanguageChanges") {
    modernime::PunctuationEngine engine;
    modernime::PunctuationContext neutral;
    auto chinese = neutral;
    chinese.after_chinese_word = true;
    auto ascii = neutral;
    ascii.after_ascii_word = true;
    CHECK(engine.map('(', chinese) == "（");
    CHECK(engine.hasOpenPair());
    CHECK(engine.map('"', neutral) == "“");
    CHECK(engine.map('"', ascii) == "”");
    CHECK(engine.hasOpenPair());
    CHECK(engine.map(')', ascii) == "）");
    CHECK_FALSE(engine.hasOpenPair());
    CHECK(engine.map('(', ascii) == "(");
    CHECK(engine.map('"', neutral) == "\"");
    CHECK(engine.map('"', chinese) == "\"");
    CHECK(engine.map(',', neutral) == ",");
    CHECK(engine.map(',', chinese) == "，");
    CHECK(engine.map(')', chinese) == ")");
    CHECK(engine.map(',', neutral) == "，");
    CHECK(engine.map('(', neutral) == "（");
    CHECK(engine.map('(', ascii) == "(");
    CHECK(engine.map(')', neutral) == ")");
    CHECK(engine.map(')', ascii) == "）");
}

TEST_CASE("Chinese titles and labels keep their closing mark after a Latin word") {
    modernime::PunctuationEngine engine;
    modernime::PunctuationContext prose;
    auto latin = prose;
    latin.after_ascii_word = true;
    CHECK(engine.map('<', prose) == "《");
    CHECK(engine.map('[', prose) == "【");
    CHECK_FALSE(engine.map('>', latin));
    CHECK(engine.map(']', latin) == "】");
    CHECK(engine.map('>', latin) == "》");
    CHECK_FALSE(engine.hasOpenPair());
    CHECK_FALSE(engine.map('>', latin));
    CHECK_FALSE(engine.map('[', latin));
    CHECK_FALSE(engine.map('<', latin));
    CHECK_FALSE(engine.hasOpenPair());

    CHECK(engine.map('<', prose) == "《");
    engine.resetPairs();
    CHECK_FALSE(engine.map('>', latin));
    CHECK(engine.map('[', prose) == "【");
    latin.terminal = true;
    CHECK_FALSE(engine.map(']', latin));
    CHECK_FALSE(engine.hasOpenPair());
}

TEST_CASE("punctuationEngine_resetsSmartPairsOnExternalEditsOrExplicitModes") {
    modernime::PunctuationEngine engine;
    modernime::PunctuationContext ctx;
    ctx.after_ascii_word = true;
    CHECK(engine.map('(', ctx) == "(");
    engine.resetPairs();
    ctx.after_ascii_word = false;
    CHECK(engine.map(')', ctx) == "）");
    ctx.terminal = true;
    CHECK_FALSE(engine.map('"', ctx));
    ctx.terminal = false;
    ctx.after_ascii_word = true;
    CHECK(engine.map('(', ctx) == "(");
    ctx.mode = modernime::PunctuationMode::Chinese;
    CHECK(engine.map(')', ctx) == "）");
    ctx.mode = modernime::PunctuationMode::English;
    CHECK_FALSE(engine.map('(', ctx));
    ctx.mode = modernime::PunctuationMode::Smart;
    ctx.input_mode = modernime::InputMode::Chinese;
    CHECK(engine.map('(', ctx) == "（");
    ctx.input_mode = modernime::InputMode::Auto;
    for (int n = 0; n < 40; ++n) engine.map('(', ctx);
    engine.resetPairs();
    ctx.after_ascii_word = false;
    CHECK(engine.map('"', ctx) == "“");
}

TEST_CASE("specialInput_vModeConvertsNumbersCurrencyDatesAndArithmetic") {
    REQUIRE(modernime::SpecialInputResolver::isVModeInput("v123"));
    REQUIRE(modernime::SpecialInputResolver::isVModeInput("v(1+2)*3"));
    REQUIRE_FALSE(modernime::SpecialInputResolver::isVModeInput("vim"));

    const auto numbers = modernime::SpecialInputResolver::resolveVMode("v123.45");
    REQUIRE(numbers.size() >= 3);
    CHECK(std::any_of(numbers.begin(), numbers.end(), [](const modernime::Candidate &c) { return c.text == "一百二十三点四五"; }));
    CHECK(std::any_of(numbers.begin(), numbers.end(), [](const modernime::Candidate &c) { return c.text == "壹佰贰拾叁点肆伍"; }));
    CHECK(std::any_of(numbers.begin(), numbers.end(), [](const modernime::Candidate &c) { return c.text == "壹佰贰拾叁元肆角伍分"; }));

    const auto math = modernime::SpecialInputResolver::resolveVMode("v(12+8)*3");
    REQUIRE(math.size() >= 2);
    CHECK(math.front().text == "60");
    CHECK(math.at(1).text == "(12+8)*3=60");

    const auto date = modernime::SpecialInputResolver::resolveVMode("v2026.12.8");
    REQUIRE(date.size() >= 2);
    CHECK(date.front().text == "2026年12月8日");
    CHECK(date.at(1).text == "二〇二六年十二月八日");
}

TEST_CASE("specialInput_quickExpressionsResolveDateTimeWeekday") {
    std::tm fixed{};
    fixed.tm_year = 2026 - 1900;
    fixed.tm_mon = 11;
    fixed.tm_mday = 8;
    fixed.tm_hour = 22;
    fixed.tm_min = 5;
    fixed.tm_sec = 9;
    fixed.tm_wday = 2;

    const auto date = modernime::SpecialInputResolver::resolveQuickExpressions("rq", fixed);
    REQUIRE(date.size() == 3);
    CHECK(date.at(0).text == "2026年12月8日");
    CHECK(date.at(1).text == "2026-12-08");
    CHECK(date.at(2).text == "2026/12/08");

    const auto time = modernime::SpecialInputResolver::resolveQuickExpressions("sj", fixed);
    REQUIRE(time.size() == 2);
    CHECK(time.at(0).text == "22:05");
    CHECK(time.at(1).text == "22:05:09");

    const auto week = modernime::SpecialInputResolver::resolveQuickExpressions("xq", fixed);
    REQUIRE(week.size() == 2);
    CHECK(week.at(0).text == "星期二");
    CHECK(week.at(1).text == "周二");
}

TEST_CASE("specialInput_vModePreservesZerosAndChecksCalendarDates") {
    using modernime::SpecialInputResolver;
    const auto amount = SpecialInputResolver::resolveVMode("v10001.02");
    REQUIRE(amount.size() == 3);
    CHECK(amount.front().text == "一万零一点零二");
    CHECK(amount.back().text == "壹万零壹元零贰分");
    const auto large = SpecialInputResolver::resolveVMode("v100000001");
    REQUIRE_FALSE(large.empty());
    CHECK(large.front().text == "一亿零一");

    const auto leapDay = SpecialInputResolver::resolveVMode("v2024.02.29");
    REQUIRE_FALSE(leapDay.empty());
    CHECK(leapDay.front().text == "2024年2月29日");
    CHECK(SpecialInputResolver::resolveVMode("v2025.2.29").empty());
    CHECK(SpecialInputResolver::resolveVMode("v2026.4.31").empty());
    CHECK(SpecialInputResolver::resolveVMode("v2026.5.31.1").empty());
}

TEST_CASE("specialInput_vModeHandlesSmallValuesAndInvalidExpressions") {
    using modernime::SpecialInputResolver;
    const auto fraction = SpecialInputResolver::resolveVMode("v1/10000000");
    REQUIRE_FALSE(fraction.empty());
    CHECK(fraction.front().text == "1e-07");
    const auto decimal = SpecialInputResolver::resolveVMode("v0.1+0.2");
    REQUIRE_FALSE(decimal.empty());
    CHECK(decimal.front().text == "0.3");
    CHECK(SpecialInputResolver::resolveVMode("v1/(3-3)").empty());
    CHECK(SpecialInputResolver::resolveVMode("v(2+1").empty());
    CHECK(SpecialInputResolver::resolveVMode("v1" + std::string(4096, '-') + "1").empty());
}

TEST_CASE("specialInput_emojiMatchesPinyin") {
    const auto happy = modernime::SpecialInputResolver::resolveEmoji("kaixin");
    REQUIRE_FALSE(happy.empty());
    CHECK(happy.front().text == "😊");
    CHECK(happy.front().annotation == "表情");
    CHECK(modernime::SpecialInputResolver::resolveEmoji("nonexistent").empty());

    modernime::LanguageCore core(":memory:");
    const auto hua = core.candidates("hua", 9);
    REQUIRE(hua.size() >= 5);
    CHECK(hua.at(0).annotation != "表情");
    CHECK(hua.at(1).annotation != "表情");
    CHECK(hua.at(2).annotation != "表情");
    CHECK(hua.at(3).text == "🌸");
    CHECK(hua.at(4).text == "🌹");

    const auto kaixin = core.candidates("kaixin", 9);
    REQUIRE(kaixin.size() >= 3);
    CHECK(kaixin.at(0).text == "开心");
    CHECK(kaixin.at(1).text == "😊");
}

TEST_CASE("languageCore_shuangpinXiaoheAndFuzzyPinyinDecodeChinese") {
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    REQUIRE(core.isShuangpin());

    modernime::InputContextFeatures chinese;
    chinese.mode = modernime::InputMode::Chinese;
    const auto xiaohe = core.candidates("nihc", 9, chinese);
    REQUIRE_FALSE(xiaohe.empty());
    CHECK(std::any_of(xiaohe.begin(), xiaohe.end(), [](const modernime::Candidate &c) { return c.text == "你好"; }));

    config.pinyin_scheme = modernime::PinyinScheme::FullPinyin;
    config.fuzzy_pinyin.z_zh = true;
    config.fuzzy_pinyin.in_ing = true;
    core.applyConfig(config);
    REQUIRE_FALSE(core.isShuangpin());

    const auto fuzzy = core.candidates("zongguo", 9, chinese);
    CHECK(std::any_of(fuzzy.begin(), fuzzy.end(), [](const modernime::Candidate &c) { return c.text == "中国"; }));

    const auto typo = core.candidates("shuagn", 9, chinese);
    CHECK(std::any_of(typo.begin(), typo.end(), [](const modernime::Candidate &c) { return c.text == "双"; }));

    const auto veUe = core.candidates("lue", 9, chinese);
    CHECK(std::any_of(veUe.begin(), veUe.end(), [](const modernime::Candidate &c) { return c.text == "略"; }));
}

TEST_CASE("languageCore_usesRawKeyOffsetsAndSchemeSpecificPunctuation") {
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    modernime::InputContextFeatures chinese;
    chinese.mode = modernime::InputMode::Chinese;
    CHECK_FALSE(core.acceptsShuangpinFinal("m", ';'));
    CHECK(core.query("xi'an", 9, chinese).syllable_boundaries == std::vector<size_t>{0, 3, 5});
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK_FALSE(core.acceptsShuangpinFinal("m", ';'));
    CHECK(core.query("vsgo", 9, chinese).syllable_boundaries == std::vector<size_t>{0, 2, 4});
    for (const auto scheme : {modernime::PinyinScheme::ShuangpinMS, modernime::PinyinScheme::ShuangpinZiguang}) {
        config.pinyin_scheme = scheme;
        core.applyConfig(config);
        CHECK(core.acceptsShuangpinFinal("m", ';'));
        CHECK(core.acceptsShuangpinFinal("ni'm", ';'));
        CHECK_FALSE(core.acceptsShuangpinFinal("m;", ';'));
        const auto result = core.query("m;", 9, chinese);
        CHECK(result.segmented_preedit == "ming");
        CHECK(core.isCleanPinyinMatch("m;", "明", "ming"));
        CHECK(std::any_of(result.candidates.begin(), result.candidates.end(), [](const auto &item) {
            return item.text == "明" && item.full_pinyin == "ming";
        }));
    }
}

TEST_CASE("languageCore_learnedWordParticipatesInSentenceAndForgetBlocksCandidate") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;

    core.learnInMemory("miaokong", "miao'kong", "妙控", "", false, {"妙控"}, true);
    const auto sentence = core.candidates("miaokongchumoban", 15, features);
    REQUIRE_FALSE(sentence.empty());
    CHECK(std::any_of(sentence.begin(), sentence.end(), [](const modernime::Candidate &c) {
        return c.text.find("妙控") != std::string::npos;
    }));

    const auto queried = core.query("woxianghezhenzhunaicha", 9, features);
    const bool segmented = queried.segmented_preedit.find('\'') != std::string::npos ||
                           queried.segmented_preedit.find(' ') != std::string::npos;
    CHECK(segmented);

    core.forgetInMemory("nihao", "ni'hao", "你好");
    const auto afterForget = core.candidates("nihao", 9, features);
    CHECK(std::none_of(afterForget.begin(), afterForget.end(), [](const modernime::Candidate &c) {
        return c.text == "你好";
    }));
}

TEST_CASE("languageCore_singleCommitDoesNotPolluteUserDictAndSegmentHistoryImprovesRanking") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;

    core.learnInMemory("nideshen", "ni'de'shen", "你的身", "", false, {"你的", "身"}, false);
    const auto shenmei = core.candidates("nideshenmei", 9, features);
    REQUIRE_FALSE(shenmei.empty());
    CHECK(shenmei.front().text == "你的审美");
    CHECK(std::any_of(shenmei.begin(), shenmei.begin() + std::min<size_t>(6, shenmei.size()),
                      [](const modernime::Candidate &c) { return c.text == "你的"; }));

    core.learnInMemory("dazidakuaile", "da'zi'da'kuai'le", "打字打快了", "", false, {"打字", "打", "快", "了"}, false);
    const auto dazi = core.candidates("dazidakuaile", 9, features);
    REQUIRE_FALSE(dazi.empty());
    CHECK(dazi.front().text == "打字打快了");

    const auto predicted = core.predictNext({"你的", "审美"}, 5, "shen'mei");
    REQUIRE_FALSE(predicted.empty());
    CHECK(std::none_of(predicted.begin(), predicted.end(), [](const modernime::Candidate &c) {
        return c.text == "。" || c.text == "、" || c.text == "，";
    }));
}

TEST_CASE("languageCore_openccConvertsSimplifiedToTraditionalWhenEnabled") {
    modernime::OpenCCConverter converter;
    REQUIRE(converter.available());
    const auto traditional = "國家";
    CHECK(converter.toTraditional("现代输入法") == "現代輸入法");
    CHECK(converter.toTraditional("GitHub") == "GitHub");

    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    config.traditional_chinese = true;
    core.applyConfig(config);
    modernime::InputContextFeatures features;
    const auto checkOutput = [&](std::string_view expected) {
        const auto response = core.query("guojia", 9, features);
        REQUIRE_FALSE(response.candidates.empty());
        CHECK(response.candidates.front().text == expected);
        CHECK(response.candidates.front().canonical_text == "国家");
        CHECK(response.top_sentence == expected);
    };
    checkOutput(traditional);
    features.traditional_chinese = false;
    checkOutput("国家");
    features.traditional_chinese = true;
    checkOutput(traditional);
}

TEST_CASE("lexiconStore_recordCommitAndBlockEntryPersist") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.healthy());
    REQUIRE(store.recordCommit("miaokong", "妙控", "kate", false));
    const auto matched = store.matching("miaokong");
    REQUIRE(matched.size() == 1);
    CHECK(matched.front().output == "妙控");
    CHECK(matched.front().select_count == 1);

    REQUIRE(store.blockEntry("miaokong", "妙控"));
    CHECK(store.matching("miaokong").empty());
    const auto all = store.list("miaokong");
    REQUIRE(all.size() == 1);
    CHECK(all.front().blocked);
}

TEST_CASE("configSnapshot_newInputFeaturesRoundTripWithV1BackwardsCompatibility") {
    modernime::ConfigSnapshot input;
    input.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    input.fuzzy_pinyin.z_zh = true;
    input.fuzzy_pinyin.l_n = true;
    input.fuzzy_pinyin.advanced_typo = false;
    input.punctuation_mode = modernime::PunctuationMode::Chinese;
    input.digit_policy = modernime::DigitPolicy::Literal;
    input.shift_tap_toggle = false;
    input.traditional_chinese = true;
    input.bracket_select_char = false;
    input.minus_equal_page = false;
    input.enable_prediction = true;
    input.enable_emoji = false;
    input.enable_quick_expressions = false;
    input.enable_english_completion = false;
    input.show_segmented_preedit = false;
    input.commit_preedit_on_focus_out = true;
    input.candidate_ui_mode = modernime::CandidateUiMode::Native;
    input.punctuation_toggle_hotkey = "Control+comma";
    input.traditional_toggle_hotkey = "Control+Shift+T";

    const auto parsed = modernime::parseConfigSnapshot(modernime::serialize(input));
    REQUIRE(parsed);
    CHECK(parsed->pinyin_scheme == modernime::PinyinScheme::ShuangpinXiaohe);
    CHECK(parsed->fuzzy_pinyin.z_zh);
    CHECK(parsed->fuzzy_pinyin.l_n);
    CHECK_FALSE(parsed->fuzzy_pinyin.advanced_typo);
    CHECK(parsed->punctuation_mode == modernime::PunctuationMode::Chinese);
    CHECK(parsed->digit_policy == modernime::DigitPolicy::Literal);
    CHECK_FALSE(parsed->shift_tap_toggle);
    CHECK(parsed->traditional_chinese);
    CHECK_FALSE(parsed->bracket_select_char);
    CHECK_FALSE(parsed->minus_equal_page);
    CHECK(parsed->enable_prediction);
    CHECK_FALSE(parsed->enable_emoji);
    CHECK_FALSE(parsed->enable_quick_expressions);
    CHECK_FALSE(parsed->enable_english_completion);
    CHECK_FALSE(parsed->show_segmented_preedit);
    CHECK(parsed->commit_preedit_on_focus_out);
    CHECK(parsed->candidate_ui_mode == modernime::CandidateUiMode::Native);
    CHECK(parsed->punctuation_toggle_hotkey == "Control+comma");
    CHECK(parsed->traditional_toggle_hotkey == "Control+Shift+T");

    const auto legacy = modernime::parseConfigSnapshot(R"({"protocol_version":1,"input_mode":"auto"})");
    REQUIRE(legacy);
    CHECK(legacy->pinyin_scheme == modernime::PinyinScheme::FullPinyin);
    CHECK(legacy->punctuation_mode == modernime::PunctuationMode::Smart);
    CHECK(legacy->digit_policy == modernime::DigitPolicy::Smart);
    const auto unknown = modernime::parseConfigSnapshot(R"({"protocol_version":1,"digit_policy":"unknown"})");
    REQUIRE(unknown);
    CHECK(unknown->digit_policy == modernime::DigitPolicy::Smart);
    CHECK(legacy->shift_tap_toggle);
    CHECK_FALSE(legacy->commit_preedit_on_focus_out);
    CHECK(legacy->fuzzy_pinyin.common_typo);
    CHECK(legacy->fuzzy_pinyin.advanced_typo);
    CHECK(legacy->fuzzy_pinyin.ve_ue);
    CHECK(legacy->enable_english_completion);
}

TEST_CASE("inputClassifier_pinyinContinuationPrefixNeverAutoCommits") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.scope = "wezterm-gui";
    features.terminal = true;

    for (int i = 0; i < 3; ++i) {
        REQUIRE(core.lexicon().recordInputPreference("key", features.scope, true));
        REQUIRE(core.lexicon().recordInputPreference("chat", features.scope, true));
    }
    REQUIRE(core.lexicon().recordInputPreference("keyi", features.scope, false));
    core.refreshUserLexicon();

    const auto keyCandidates = core.candidates("key", 9, features);
    REQUIRE_FALSE(keyCandidates.empty());
    CHECK(keyCandidates.front().text == "key");
    CHECK(keyCandidates.front().literal);
    CHECK_FALSE(core.shouldAutoCommitLiteral("key", features, keyCandidates));

    const auto keyiCandidates = core.candidates("keyi", 9, features);
    REQUIRE_FALSE(keyiCandidates.empty());
    CHECK(keyiCandidates.front().text == "可以");
    CHECK_FALSE(keyiCandidates.front().literal);

    const auto chatCandidates = core.candidates("chat", 9, features);
    REQUIRE_FALSE(chatCandidates.empty());
    CHECK(chatCandidates.front().text == "chat");
    CHECK(chatCandidates.front().literal);
    CHECK_FALSE(core.shouldAutoCommitLiteral("chat", features, chatCandidates));

    const auto gitCandidates = core.candidates("git", 9, features);
    REQUIRE_FALSE(gitCandidates.empty());
    CHECK(gitCandidates.front().text == "git");
    CHECK(gitCandidates.front().literal);
    CHECK_FALSE(core.shouldAutoCommitLiteral("git", features, gitCandidates));
    CHECK_FALSE(core.shouldAutoCommitLiteral("agent", features, core.candidates("agent", 9, features)));
    CHECK(core.shouldAutoCommitLiteral("React", features, core.candidates("React", 9, features)));
    CHECK(core.shouldAutoCommitLiteral("std::vector", features, core.candidates("std::vector", 9, features)));
}

TEST_CASE("isLearnableWord_onlyAcceptsShortLowercaseAsciiWords") {
    for (const auto word : {"i", "key", "keyi", "git", "abcdefghijklmnopqrstuvwxyzab"}) {
        CAPTURE(word);
        CHECK(modernime::EnglishCompleter::isLearnableWord(word));
    }
    for (const auto word : {"", "GitHub", "foo_bar", "hello.world", "file.txt", "home/file", "user@example",
                            "12345678901234567890", "ux4E2D", "v10001", "ni'hao", "m;", "中文",
                            "abcdefghijklmnopqrstuvwxyzabc"}) {
        CAPTURE(word);
        CHECK_FALSE(modernime::EnglishCompleter::isLearnableWord(word));
    }
}

TEST_CASE("englishCompleter_completesTechWordsAndPreservesCase") {
    modernime::EnglishCompleter completer({});
    const auto lower = completer.complete("kuber", 4);
    REQUIRE_FALSE(lower.empty());
    CHECK(lower.front().text == "kubernetes");
    CHECK(lower.front().literal);
    CHECK(lower.front().annotation == "英文");

    const auto capitalized = completer.complete("Kuber", 4);
    REQUIRE_FALSE(capitalized.empty());
    CHECK(capitalized.front().text == "Kubernetes");

    const auto upper = completer.complete("KUBER", 4);
    REQUIRE_FALSE(upper.empty());
    CHECK(upper.front().text == "KUBERNETES");

    CHECK(completer.complete("ku", 4).empty());
}

TEST_CASE("languageCore_englishCompletionDoesNotClutterNormalChinesePinyin") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.mode = modernime::InputMode::Auto;

    const auto english = core.query("kuber", 9, features);
    CHECK(english.segmented_preedit == "kuber");
    const auto &kuber = english.candidates;
    REQUIRE(kuber.size() >= 2);
    CHECK(kuber[0].text == "kuber");
    CHECK(kuber[1].text == "kubernetes");
    CHECK(kuber[1].annotation == "英文");

    const auto chinese = core.query("nihao", 9, features);
    CHECK((chinese.segmented_preedit == "ni hao" || chinese.segmented_preedit == "ni'hao"));
    const auto &nihao = chinese.candidates;
    REQUIRE_FALSE(nihao.empty());
    CHECK(nihao.front().text == "你好");
    CHECK(std::none_of(nihao.begin(), nihao.end(), [](const auto &c) { return c.annotation == "英文"; }));
}

TEST_CASE("uModeResolver_chaiziUnicodeSymbolsAndShuangpinExclusion") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.mode = modernime::InputMode::Auto;

    const auto xin = core.query("ujinjinjin", 9, features);
    CHECK(xin.special_mode);
    REQUIRE_FALSE(xin.candidates.empty());
    CHECK(xin.candidates.front().text == "鑫");
    CHECK(xin.candidates.front().annotation.find("xīn") != std::string::npos);

    const auto unicode = core.query("ux4e2d", 9, features);
    CHECK(unicode.special_mode);
    REQUIRE_FALSE(unicode.candidates.empty());
    CHECK(unicode.candidates.front().text == "中");
    CHECK(unicode.candidates.front().annotation == "U+4E2D");
    CHECK(core.shouldAppendDigit("ux", features));
    CHECK(core.shouldAppendDigit("ux4e", features));
    const auto upper = core.query("ux4E2D", 9, features);
    REQUIRE(upper.special_mode);
    REQUIRE_FALSE(upper.candidates.empty());
    CHECK(upper.candidates.front().text == "中");
    CHECK_FALSE(core.shouldAutoCommitLiteral("ux4E", features, {}));
    CHECK(modernime::UModeResolver::resolve("ux7F", 9).empty());
    CHECK(modernime::UModeResolver::resolve("ux80", 9).empty());
    CHECK(modernime::UModeResolver::resolve("uxD800", 9).empty());
    CHECK(modernime::UModeResolver::resolve("ux110000", 9).empty());

    const auto arrows = core.query("ujt", 9, features);
    CHECK(arrows.special_mode);
    REQUIRE_FALSE(arrows.candidates.empty());
    CHECK(arrows.candidates.front().text == "→");

    const auto ubuntu = core.query("ubuntu", 9, features);
    CHECK_FALSE(ubuntu.special_mode);
    REQUIRE_FALSE(ubuntu.candidates.empty());
    CHECK(ubuntu.candidates.front().text == "ubuntu");
    CHECK(ubuntu.candidates.front().literal);

    modernime::ConfigSnapshot shuangpinCfg;
    shuangpinCfg.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(shuangpinCfg);
    CHECK_FALSE(core.isUModeCandidate("ujinjinjin"));
}

TEST_CASE("specialInput_expandsDynamicPhraseMacrosInUserLexicon") {
    std::tm fixedTime{};
    fixedTime.tm_year = 2026 - 1900;
    fixedTime.tm_mon = 11;
    fixedTime.tm_mday = 9;
    fixedTime.tm_hour = 21;
    fixedTime.tm_min = 45;
    fixedTime.tm_wday = 3;

    const auto expanded = modernime::SpecialInputResolver::expandPhraseMacros(
        "日报 {date} {date_cn} {time} {week}", fixedTime);
    CHECK(expanded == "日报 2026-12-09 2026年12月9日 21:45 星期三");

    modernime::LanguageCore core(":memory:");
    modernime::Lexeme phrase;
    phrase.reading = "sig";
    phrase.output = "Signed {date}";
    phrase.kind = "manual";
    phrase.pinned = true;
    REQUIRE(core.lexicon().upsert(phrase));
    core.refreshUserLexicon();

    const auto results = core.candidates("sig", 9);
    REQUIRE_FALSE(results.empty());
    CHECK(results.front().text.starts_with("Signed "));
    CHECK(results.front().text.find("{date}") == std::string::npos);
    CHECK(results.front().annotation == "短语");
}

TEST_CASE("languageCore_singleCharOnlyFiltersToSingleHanCharacters") {
    modernime::LanguageCore core(":memory:");
    const auto single = core.query("nihao", 9, {}, true);
    REQUIRE_FALSE(single.candidates.empty());
    CHECK(single.candidates.front().text == "你");
    CHECK(std::none_of(single.candidates.begin(), single.candidates.end(), [](const auto &c) {
        return c.text == "你好";
    }));
}

TEST_CASE("pinyinEngine_reloadExtraDictionariesHotLoadsAndRemovesUserDict") {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tempDir = std::filesystem::temp_directory_path() / ("modern-ime-dict-test-" + std::to_string(stamp));
    std::filesystem::create_directories(tempDir);

    modernime::LanguageCore core(":memory:", "/usr/share/libime/sc.dict", {tempDir});
    const auto beforeCount = core.loadedDictionaries().size();

    const auto dictPath = tempDir / "custom-test.txt";
    {
        std::ofstream out(dictPath);
        out << "星穹铁道 xing'qiong'tie'dao 0.0\n";
    }
    core.reloadExtraDictionaries();
    CHECK(core.loadedDictionaries().size() == beforeCount + 1);
    const auto loaded = core.candidates("xingqiongtiedao", 9);
    CHECK(std::any_of(loaded.begin(), loaded.end(), [](const auto &c) { return c.text == "星穹铁道"; }));

    std::filesystem::remove(dictPath);
    core.reloadExtraDictionaries();
    CHECK(core.loadedDictionaries().size() == beforeCount);

    std::filesystem::remove_all(tempDir);
}

TEST_CASE("pinyinEngine_keepsValidDictionariesAcrossBrokenFilesAndDeduplicatesAliases") {
    QTemporaryDir temporary;
    REQUIRE(temporary.isValid());
    const auto directory = std::filesystem::path(temporary.path().toStdString());
    const auto regular = directory / "a.txt";
    const auto second = directory / "c.txt";
    std::ofstream(regular) << "星穹铁道 xing'qiong'tie'dao 0.0\n";
    std::ofstream(directory / "b.dict") << "invalid\n";
    std::ofstream(second) << "词条测试 ci'tiao'ce'shi 0.0\n";
    std::ofstream(directory / "empty.txt");
    std::ofstream(directory / ".hidden.txt") << "词条测试 ci'tiao'ce'shi 0.0\n";
    std::filesystem::create_symlink(regular, directory / "link.txt");
    std::filesystem::create_hard_link(regular, directory / "copy.txt");
    std::filesystem::create_directory(directory / "not-a-file.dict");

    modernime::LanguageCore core(":memory:", "/usr/share/libime/sc.dict", {directory, directory});
    const auto names = core.loadedDictionaries();
    CHECK(std::count(names.begin(), names.end(), "a.txt") == 1);
    CHECK(std::count(names.begin(), names.end(), "c.txt") == 1);
    for (const auto *name : {"b.dict", "empty.txt", ".hidden.txt", "link.txt", "copy.txt", "not-a-file.dict"}) {
        CHECK(std::find(names.begin(), names.end(), name) == names.end());
    }

    std::filesystem::remove(regular);
    core.reloadExtraDictionaries();
    const auto reloaded = core.loadedDictionaries();
    CHECK(std::find(reloaded.begin(), reloaded.end(), "a.txt") == reloaded.end());
    CHECK(std::count(reloaded.begin(), reloaded.end(), "copy.txt") == 1);
    CHECK(std::count(reloaded.begin(), reloaded.end(), "c.txt") == 1);
}

TEST_CASE("pinyinEngine_isCleanPinyinMatchRejectsTyposAndAcceptsFuzzyJianpinShuangpin") {
    modernime::LanguageCore core(":memory:");
    CHECK(core.isCleanPinyinMatch("chonggou", "重构", "chong'gou"));
    CHECK(core.isCleanPinyinMatch("grck", "个人词库", "ge'ren'ci'ku"));
    CHECK(core.isCleanPinyinMatch("zhg", "中国", "zhong'guo"));
    CHECK(core.isCleanPinyinMatch("xi'an", "西安", "xi'an"));
    CHECK(core.isCleanPinyinMatch("lue", "略", "lve"));

    CHECK_FALSE(core.isCleanPinyinMatch("chongou", "重构", "chong'gou"));
    CHECK_FALSE(core.isCleanPinyinMatch("chognxin", "重新", "chong'xin"));
    CHECK_FALSE(core.isCleanPinyinMatch("dengl", "登陆", "deng'lu"));
    CHECK_FALSE(core.isCleanPinyinMatch("ranh", "然后", "ran'hou"));
    CHECK_FALSE(core.isCleanPinyinMatch("grenciku", "个人词库", "ge'ren'ci'ku"));
    CHECK_FALSE(core.isCleanPinyinMatch("foxmail", "佛像买了", "fo'xiang'mai'le"));
    CHECK_FALSE(core.isCleanPinyinMatch("zongguo", "中国", "zhong'guo"));

    modernime::ConfigSnapshot fuzzyCfg;
    fuzzyCfg.fuzzy_pinyin.z_zh = true;
    core.applyConfig(fuzzyCfg);
    CHECK(core.isCleanPinyinMatch("zongguo", "中国", "zhong'guo"));

    modernime::ConfigSnapshot shuangpinCfg;
    shuangpinCfg.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(shuangpinCfg);
    CHECK(core.isCleanPinyinMatch("nihc", "你好", "ni'hao"));
    CHECK_FALSE(core.isCleanPinyinMatch("nih", "你好", "ni'hao"));
}

TEST_CASE("languageCore_probationDemotionMetadataAndTraditionalCanonicalLearning") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;

    const auto baseline = core.candidates("denglu", 9, features);
    REQUIRE(baseline.size() >= 2);
    const std::string systemFirst = baseline.front().text;
    const std::string chosenSecond = baseline.at(1).text;
    REQUIRE(systemFirst != chosenSecond);

    core.learnInMemory("denglu", "deng'lu", chosenSecond, "kate", false, {chosenSecond}, false, true, 0.0);
    const auto probation = core.candidates("denglu", 9, features);
    REQUIRE(probation.size() >= 2);
    CHECK(probation.front().text == systemFirst);
    CHECK(probation.at(1).text == chosenSecond);
    CHECK(probation.at(1).source == modernime::CandidateSource::LearnedProbation);

    core.learnInMemory("denglu", "deng'lu", chosenSecond, "kate", false, {chosenSecond}, false, true, 0.0);
    const auto promoted = core.candidates("denglu", 9, features);
    REQUIRE_FALSE(promoted.empty());
    CHECK(promoted.front().text == chosenSecond);
    CHECK(promoted.front().source == modernime::CandidateSource::LearnedPromoted);
    CHECK(promoted.front().full_pinyin == "deng'lu");
    CHECK_FALSE(promoted.front().word_segments.empty());

    core.penalizeInMemory("denglu", chosenSecond);
    const auto demoted = core.candidates("denglu", 9, features);
    REQUIRE_FALSE(demoted.empty());
    CHECK(demoted.front().text == systemFirst);

    REQUIRE(core.lexicon().recordSelection("kuber", "库博"));
    core.refreshUserLexicon();
    const auto kuber = core.candidates("kuber", 9, features);
    REQUIRE(kuber.size() >= 2);
    CHECK(kuber.front().text == "kuber");
    CHECK(kuber.front().literal);

    core.learnInMemory("ba", "ba", "把", "kate", false, {"把"}, false, true, 0.0);
    core.learnInMemory("ba", "ba", "把", "kate", false, {"把"}, false, true, 0.0);
    CHECK_FALSE(core.hasPromotedUserLexeme("ba"));

    modernime::OpenCCConverter opencc;
    if (opencc.available()) {
        modernime::ConfigSnapshot trad;
        trad.traditional_chinese = true;
        core.applyConfig(trad);
        const auto guojia = core.candidates("guojia", 9, features);
        const auto match = std::find_if(guojia.begin(), guojia.end(), [](const modernime::Candidate &c) {
            return c.canonical_text == "国家";
        });
        REQUIRE(match != guojia.end());
        CHECK(match->text == "國家");
    }
}
