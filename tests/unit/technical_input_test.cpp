#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

TEST_CASE("query_keepsCompleteChineseWordsBesideRecognizedEnglish") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures editor;
    editor.scope = "editor";
    const auto checkTechnical = [&](std::string_view token) {
        CAPTURE(token);
        const auto response = core.query(token, 35, editor);
        REQUIRE_FALSE(response.candidates.empty());
        CHECK(response.candidates.front().text == token);
        CHECK(response.candidates.front().literal);
        CHECK(response.segmented_preedit == token);
        CHECK(response.top_sentence == token);
        CHECK(std::ranges::all_of(response.candidates, &modernime::Candidate::literal));
    };
    for (const auto token : {"kuber", "git", "docker"}) checkTechnical(token);
    for (int i = 0; i < 2; ++i) REQUIRE(core.lexicon().recordInputPreference("kuber", editor.scope, true));
    core.refreshUserLexicon();
    checkTechnical("kuber");

    const auto key = core.candidates("key", 35, editor);
    CHECK(std::ranges::any_of(key, [](const auto &item) {
        return !item.literal && item.text == "可以" && item.consumed_input == 3;
    }));
    CHECK(core.candidates("keyi", 35, editor).front().text == "可以");
    auto chinese = editor;
    chinese.mode = modernime::InputMode::Chinese;
    for (const auto token : {"kuber", "docker", "git", "app", "echo", "key", "ai", "er", "ou"}) {
        CAPTURE(token);
        CHECK_FALSE(core.candidates(token, 35, chinese).front().literal);
    }
    REQUIRE(core.lexicon().recordInputPreference("docker", editor.scope, false));
    REQUIRE(core.lexicon().upsert({.reading = "git", .output = "版本库", .pinned = true}));
    core.refreshUserLexicon();
    CHECK_FALSE(core.candidates("docker", 35, editor).front().literal);
    CHECK(core.candidates("git", 35, editor).front().text == "版本库");
}

TEST_CASE("digitAction_preservesInitialsAndExpressionShortcutsInText") {
    using modernime::DigitAction;
    using modernime::PinyinScheme;
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures editor;
    editor.scope = "editor";
    const auto action = [&](std::string_view input) {
        const auto choices = core.candidates(input, 35, editor);
        REQUIRE_FALSE(choices.empty());
        return core.digitAction(input, editor, choices);
    };
    for (const auto token : {"sqlite", "arm", "aarch"}) {
        CAPTURE(token);
        CHECK(action(token) == DigitAction::AppendLiteral);
    }
    for (const auto token : {"md", "amd", "x", "h", "abc"}) CHECK(action(token) == DigitAction::Select);
    for (const auto token : {"v", "v2", "v8", "v12", "ux4e"}) CHECK(action(token) == DigitAction::AppendExpression);
    editor.mode = modernime::InputMode::Chinese;
    for (const auto token : {"sqlite", "arm", "aarch", "md", "amd"}) CHECK(action(token) == DigitAction::Select);
    editor.mode = modernime::InputMode::Auto;

    modernime::ConfigSnapshot config;
    for (const auto scheme : {PinyinScheme::ShuangpinXiaohe, PinyinScheme::ShuangpinZiranma,
                              PinyinScheme::ShuangpinMS, PinyinScheme::ShuangpinZiguang,
                              PinyinScheme::ShuangpinABC, PinyinScheme::ShuangpinZhongwenzhixing,
                              PinyinScheme::ShuangpinPinyinJiajia}) {
        CAPTURE(scheme);
        config.pinyin_scheme = scheme;
        core.applyConfig(config);
        CHECK(action("md") == DigitAction::Select);
        CHECK(action("arm") == DigitAction::Select);
        for (const auto raw : {"lib", "libqt", "gtk", "pip"}) CHECK(action(raw) == DigitAction::Select);
        CHECK(action("sqlite") == DigitAction::AppendLiteral);
        const auto initials = core.candidates("x", 9, editor);
        REQUIRE_FALSE(initials.empty());
        CHECK_FALSE(initials.front().literal);
        CHECK_FALSE(core.startsCodeIdentifier("x", editor, initials.front(), true));
    }
    config.pinyin_scheme = PinyinScheme::FullPinyin;
    config.enable_quick_expressions = false;
    core.applyConfig(config);
    CHECK(action("v") == DigitAction::AppendLiteral);
    editor.terminal = true;
    CHECK(action("md") == DigitAction::AppendLiteral);
    editor.terminal = false;
    REQUIRE(core.lexicon().recordInputPreference("sqlite", editor.scope, false));
    REQUIRE(core.lexicon().recordInputPreference("md", editor.scope, true));
    core.refreshUserLexicon();
    CHECK(action("sqlite") == DigitAction::Select);
    CHECK(action("md") == DigitAction::Select);
    REQUIRE(core.lexicon().recordInputPreference("md", editor.scope, true));
    REQUIRE(core.lexicon().upsert({.reading = "arm", .output = "自定义短语", .pinned = true}));
    core.refreshUserLexicon();
    CHECK(action("md") == DigitAction::AppendLiteral);
    CHECK(action("arm") == DigitAction::Select);
}

TEST_CASE("Command hints apply only to known arguments and address delimiters") {
    using modernime::InputClassifier;
    using modernime::SubcommandHints;
    CHECK(SubcommandHints("cd").contains("src"));
    CHECK_FALSE(SubcommandHints("git").contains("src"));
    CHECK_FALSE(SubcommandHints("cd").contains("shijie"));
    CHECK_FALSE(SubcommandHints("npm").contains("insta"));
    CHECK(SubcommandHints("go").contains("mod"));
    CHECK(SubcommandHints("flatpak").contains("run"));
    CHECK(SubcommandHints("uv").contains("run"));
    CHECK_FALSE(SubcommandHints("go").contains("ci"));
    CHECK_FALSE(SubcommandHints("unknown").contains("run"));
    CHECK(SubcommandHints::isArgument("run"));
    CHECK_FALSE(SubcommandHints::isArgument("runhua"));
    CHECK(InputClassifier::startsAddress("org", '.'));
    CHECK_FALSE(InputClassifier::startsAddress("org", ':'));
    CHECK(InputClassifier::startsAddress("mailto", ':'));
    CHECK_FALSE(InputClassifier::startsAddress("mailto", '.'));
    CHECK_FALSE(InputClassifier::startsAddress("nihao", '.'));
    CHECK_FALSE(InputClassifier::startsAddress("shijian", ':'));
}

TEST_CASE("Equals respects explicit Chinese choices and paging in mixed input") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures editor;
    editor.scope = "editor";
    const auto starts = [&](std::string_view input, bool pageKeys = true) {
        const auto candidates = core.candidates(input, 9, editor);
        REQUIRE_FALSE(candidates.empty());
        return core.startsCodeIdentifier(input, editor, candidates.front(), pageKeys);
    };
    for (const auto *name : {"x", "k", "name", "mode", "time", "user", "key"}) {
        CAPTURE(name);
        CHECK(starts(name));
    }
    for (const auto *pinyin : {"shijie", "nihao", "zhongwen", "nh", "xi'an", "wo", "shang", "pinyin"}) {
        CAPTURE(pinyin);
        CHECK_FALSE(starts(pinyin));
    }
    CHECK(starts("nihao", false));
    CHECK_FALSE(starts("xi'an", false));
    editor.mode = modernime::InputMode::Chinese;
    CHECK_FALSE(starts("x"));
    CHECK_FALSE(starts("name", false));
    editor.mode = modernime::InputMode::Auto;
    REQUIRE(core.lexicon().recordInputPreference("name", editor.scope, false));
    REQUIRE(core.lexicon().upsert({.reading = "k", .output = "自定义", .pinned = true}));
    core.refreshUserLexicon();
    CHECK_FALSE(starts("name"));
    CHECK_FALSE(starts("k"));
    editor.terminal = true;
    CHECK(starts("name"));
    CHECK_FALSE(starts("k", false));
    CHECK(modernime::InputClassifier::hasDeveloperStructure("x="));
    CHECK(modernime::InputClassifier::looksLikeLatinOrNumber("x="));
    CHECK(modernime::InputClassifier::hasDeveloperStructure("x["));
    CHECK(modernime::InputClassifier::looksLikeLatinOrNumber("x["));
}

TEST_CASE("query_distinguishesVExpressionsFromVersionedIdentifiers") {
    modernime::LanguageCore core(":memory:");
    for (const auto input : {"v2", "v8", "v2.", "v8+", "v2.3", "v2*10", "v(1+2)*3", "v2026.12.23"}) {
        CAPTURE(input);
        const auto response = core.query(input, 9);
        CHECK(response.special_mode);
        CHECK_FALSE(core.shouldAutoCommitLiteral(input, {}, response.candidates));
    }
    for (const auto input : {"v2r", "v2ray", "v8engine", "v2_1", "v2.1beta", "v2a3"}) {
        CAPTURE(input);
        const auto response = core.query(input, 9);
        CHECK_FALSE(response.special_mode);
        REQUIRE_FALSE(response.candidates.empty());
        CHECK(response.candidates.front().literal);
        CHECK(core.shouldAutoCommitLiteral(input, {}, response.candidates));
    }
}

TEST_CASE("Version labels keep short tags editable without disabling calculations") {
    using modernime::InputClassifier;
    for (const auto *label : {"版本", "更新到 ", "软件版本号：", "升級至", "版本是 ", "切换到", "新版是",
                              "版本号为 ", "version = ", "Release: ", "TAG "}) {
        CAPTURE(label);
        CHECK(InputClassifier::followsVersionLabel(label));
    }
    for (const auto *text : {"", "今天 ", "日期：", "合计 ", "conversion ", "base_tag", "标签名", "版本 2 ", "版本\n"}) {
        CAPTURE(text);
        CHECK_FALSE(InputClassifier::followsVersionLabel(text));
    }
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.after_version_label = true;
    for (const auto *input : {"v1", "v2.0", "v24.04", "v2025.11.22"}) {
        CAPTURE(input);
        const auto response = core.query(input, 9, features);
        REQUIRE(response.candidates.size() > 1);
        CHECK(response.top_sentence == input);
        CHECK(response.candidates.front().literal);
        CHECK_FALSE(response.candidates[1].literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(input, features, response.candidates));
        CHECK(core.query(input, 1, features).top_sentence == input);
    }
    CHECK(core.query("v2+3", 9, features).top_sentence == "5");
    features.mode = modernime::InputMode::Chinese;
    CHECK(core.query("v2", 9, features).top_sentence == "二");
    CHECK(core.query("v2", 9).top_sentence == "二");
}

TEST_CASE("startsRelativePath_respectsModeAndExplicitChinesePreferences") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures editor;
    editor.scope = "editor";
    for (const auto *root : {"src", "assets", "bin", "docs", "usr", "tests", "etc", "tmp"}) {
        CAPTURE(root);
        CHECK(core.startsRelativePath(root, editor));
    }
    for (const auto *word : {"shi", "fou", "nan", "nv", "zhong", "wen", "shuru", "s", "sr"}) {
        CAPTURE(word);
        CHECK_FALSE(core.startsRelativePath(word, editor));
    }
    CHECK_FALSE(core.candidates("src", 7, editor).front().literal);
    editor.mode = modernime::InputMode::Chinese;
    CHECK_FALSE(core.startsRelativePath("src", editor));
    editor.mode = modernime::InputMode::Auto;
    REQUIRE(core.lexicon().upsert({.reading = "src", .output = "生日餐", .pinned = true}));
    REQUIRE(core.lexicon().recordInputPreference("bin", editor.scope, false));
    core.refreshUserLexicon();
    CHECK_FALSE(core.startsRelativePath("src", editor));
    CHECK_FALSE(core.startsRelativePath("bin", editor));
}

TEST_CASE("digitAction_recognizesVersionsWithoutOverridingPinyinOrUserWords") {
    using modernime::DigitAction;
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    const auto action = [&](std::string_view raw) {
        const auto items = core.candidates(raw, 35, features);
        REQUIRE_FALSE(items.empty());
        return core.digitAction(raw, features, items);
    };
    for (const auto raw : {"gtk", "glib", "gnome", "gcc", "java", "pip", "riscv", "lib", "libqt", "libgtk", "libpng"}) {
        CAPTURE(raw);
        CHECK(action(raw) == DigitAction::AppendLiteral);
    }
    for (const auto raw : {"x", "libai", "libing", "libie", "libcx", "libmm", "li'bei", "git", "base", "debian"}) {
        CAPTURE(raw);
        CHECK(action(raw) == DigitAction::Select);
    }
    modernime::ConfigSnapshot config;
    config.enable_english_completion = false;
    core.applyConfig(config);
    CHECK(action("git") == DigitAction::AppendLiteral);
    features.mode = modernime::InputMode::Chinese;
    for (const auto raw : {"gtk", "lib", "libqt", "gcc"}) CHECK(action(raw) == DigitAction::Select);
    features.mode = modernime::InputMode::Auto;
    REQUIRE(core.lexicon().recordInputPreference("lib", "", false));
    REQUIRE(core.lexicon().upsert({.reading = "gtk", .output = "自定义", .pinned = true}));
    core.refreshUserLexicon();
    CHECK(action("lib") == DigitAction::Select);
    CHECK(action("gtk") == DigitAction::Select);
}

TEST_CASE("digitPolicy_respectsExplicitCandidatesAndSpecialModes") {
    using modernime::DigitAction;
    using modernime::DigitPolicy;
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    modernime::InputContextFeatures features;
    const auto action = [&](std::string_view input) {
        const auto choices = core.candidates(input, 9, features);
        REQUIRE_FALSE(choices.empty());
        return core.digitAction(input, features, choices);
    };
    REQUIRE(core.lexicon().upsert({.reading = "foo", .output = "项目名称", .pinned = true}));
    core.refreshUserLexicon();
    for (const auto policy : {DigitPolicy::Select, DigitPolicy::Literal}) {
        config.digit_policy = policy;
        core.applyConfig(config);
        const auto expected = policy == DigitPolicy::Literal ? DigitAction::AppendLiteral : DigitAction::Select;
        for (const auto raw : {"qt", "sha", "abc", "md", "nihao", "x", "lib", "gtk", "git"}) {
            CAPTURE(raw);
            CHECK(action(raw) == expected);
        }
        CHECK(action("foo") == DigitAction::Select);
        CHECK(action("ni'hao") == DigitAction::Select);
        CHECK(action("ujinjinjin") == DigitAction::Select);
        CHECK(action("ux4e") == DigitAction::AppendExpression);
        CHECK(action("v12") == DigitAction::AppendExpression);
        features.mode = modernime::InputMode::Chinese;
        CHECK(action("qt") == DigitAction::Select);
        features.mode = modernime::InputMode::Auto;
    }
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK(action("qt") == DigitAction::AppendLiteral);
    CHECK(action("v") == DigitAction::Select);
}
