#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

TEST_CASE("candidates_keepsRawEnglishTokens") {
    modernime::LanguageCore core(":memory:");
    for (const auto word : {"GitHub", "music_version"}) {
        const auto candidates = core.candidates(word, 5);
        REQUIRE_FALSE(candidates.empty());
        CHECK(candidates.front().text == word);
        CHECK(candidates.front().literal);
    }
}

TEST_CASE("candidates_generatesChineseCandidates") {
    modernime::LanguageCore core(":memory:");
    const auto candidates = core.candidates("nihao", 9);
    REQUIRE_FALSE(candidates.empty());
    CHECK(candidates.front().text == "你好");
}

TEST_CASE("automatic mixed input promotes developer words without hiding Chinese") {
    modernime::LanguageCore core(":memory:");
    const auto candidates = core.candidates("main", 9);
    REQUIRE_FALSE(candidates.empty());
    REQUIRE(candidates.front().text == "main");
    REQUIRE(candidates.front().literal);
    REQUIRE(std::any_of(candidates.begin(), candidates.end(), [](const modernime::Candidate &candidate) { return !candidate.literal; }));
    modernime::InputContextFeatures chinese;
    chinese.mode = modernime::InputMode::Chinese;
    const auto chineseCandidates = core.candidates("main", 9, chinese);
    REQUIRE_FALSE(chineseCandidates.empty());
    REQUIRE_FALSE(chineseCandidates.front().literal);
    REQUIRE(chineseCandidates.back().literal);
}

TEST_CASE("automatic mixed input recognizes common shell commands and aliases") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    for (const auto token : {"ls", "ll", "cd", "pwd", "rg", "rm", "grep", "docker", "kubectl", "systemctl"}) {
        const auto candidates = core.candidates(token, 9, features);
        REQUIRE_FALSE(candidates.empty());
        REQUIRE(candidates.front().text == token);
        REQUIRE(candidates.front().literal);
        REQUIRE_FALSE(core.shouldAutoCommitLiteral(token, features, candidates));
    }
    for (const auto token : {"su", "du", "man", "ping"}) {
        const auto candidates = core.candidates(token, 9, features);
        REQUIRE_FALSE(candidates.front().literal);
        REQUIRE_FALSE(core.shouldAutoCommitLiteral(token, features, candidates));
    }
    const auto bash = core.candidates("bash", 9, features);
    REQUIRE(bash.front().text == "bash");
    REQUIRE(bash.front().literal);
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("bash", features, bash));
}

TEST_CASE("automatic mixed input preserves case and code structure") {
    modernime::LanguageCore core(":memory:");
    for (const auto token : {"React", "useEffect", "std::vector", "sha256", "user_id"}) {
        const auto candidates = core.candidates(token, 7);
        REQUIRE_FALSE(candidates.empty());
        REQUIRE(candidates.front().text == token);
        REQUIRE(candidates.front().literal);
    }
}

TEST_CASE("candidates_keepsRecognizedTechnicalWordsEditableThroughTheirLastLetter") {
    modernime::LanguageCore core(":memory:");
    for (const auto token : {"add", "checkout", "log", "compose", "example", "freeze", "kernel", "project",
                             "reset", "search", "show", "stop", "switch", "template", "hello", "world"}) {
        CAPTURE(token);
        const auto candidates = core.candidates(token, 9);
        REQUIRE_FALSE(candidates.empty());
        CHECK(candidates.front().text == token);
        CHECK(candidates.front().literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(token, {}, candidates));
    }
    for (const auto token : {"an", "can", "cache", "data", "keyi", "nihao", "run", "shang"}) {
        CAPTURE(token);
        const auto candidates = core.candidates(token, 9);
        REQUIRE_FALSE(candidates.empty());
        CHECK_FALSE(candidates.front().literal);
    }
    REQUIRE(core.lexicon().recordInputPreference("checkout", "editor", false));
    core.refreshUserLexicon();
    modernime::InputContextFeatures features;
    features.scope = "editor";
    CHECK_FALSE(core.candidates("checkout", 9, features).front().literal);
}

TEST_CASE("candidates_onlyPrefersAmbiguousSubcommandsAfterTheirOwnCommand") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.scope = "editor";
    features.subcommands = modernime::SubcommandHints("npm");
    for (const auto token : {"run", "ci"}) {
        CAPTURE(token);
        const auto candidates = core.candidates(token, 9, features);
        REQUIRE_FALSE(candidates.empty());
        CHECK(candidates.front().text == token);
        CHECK(candidates.front().literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(token, features, candidates));
        CHECK_FALSE(core.candidates(token, 9).front().literal);
    }
    for (const auto token : {"an", "can", "gui", "nihao", "runhua"}) {
        CAPTURE(token);
        CHECK_FALSE(core.candidates(token, 9, features).front().literal);
    }
    features.subcommands = modernime::SubcommandHints("git");
    CHECK(core.candidates("gui", 9, features).front().literal);
    CHECK_FALSE(core.candidates("run", 9, features).front().literal);
    CHECK_FALSE(core.candidates("get", 9, features).front().literal);
    features.subcommands = modernime::SubcommandHints("kubectl");
    CHECK(core.candidates("get", 9, features).front().literal);
    features.subcommands = modernime::SubcommandHints("docker");
    CHECK(core.candidates("run", 9, features).front().literal);
    features.mode = modernime::InputMode::Chinese;
    CHECK_FALSE(core.candidates("run", 9, features).front().literal);
    features.mode = modernime::InputMode::Auto;
    for (const auto word : {"go", "echo", "run", "get"}) {
        REQUIRE(core.lexicon().recordInputPreference(word, "editor", false));
    }
    REQUIRE(core.lexicon().upsert({.reading = "ci", .output = "自定义", .pinned = true}));
    REQUIRE(core.lexicon().upsert({.reading = "git", .output = "版本库", .pinned = true}));
    core.refreshUserLexicon();
    features.subcommands = modernime::SubcommandHints("kubectl");
    for (const auto word : {"go", "echo", "run", "get"}) {
        CAPTURE(word);
        CHECK_FALSE(core.candidates(word, 9, features).front().literal);
    }
    CHECK(core.candidates("git", 9, features).front().text == "版本库");
    features.subcommands = modernime::SubcommandHints("npm");
    CHECK_FALSE(core.candidates("run", 9, features).front().literal);
    CHECK(core.candidates("ci", 9, features).front().text == "自定义");
}

TEST_CASE("query_preservesLiteralIdentityAndShuangpinSyllables") {
    modernime::LanguageCore core(":memory:");
    for (const auto word : {"up", "ui", "us", "go"}) {
        CAPTURE(word);
        const auto response = core.query(word, 9);
        REQUIRE_FALSE(response.candidates.empty());
        CHECK(response.candidates.front().text == word);
        CHECK(response.candidates.front().literal);
        CHECK(response.candidates.front().source == modernime::CandidateSource::Literal);
    }
    modernime::ConfigSnapshot config;
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    const auto shuangpin = core.query("go", 9);
    REQUIRE_FALSE(shuangpin.candidates.empty());
    CHECK_FALSE(shuangpin.candidates.front().literal);
}

TEST_CASE("query_ranksExactShuangpinSyllablesAheadOfShellAliasesInOrdinaryText") {
    using modernime::PinyinScheme;
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    for (const auto scheme : {PinyinScheme::ShuangpinXiaohe, PinyinScheme::ShuangpinZiranma,
                              PinyinScheme::ShuangpinMS, PinyinScheme::ShuangpinZiguang,
                              PinyinScheme::ShuangpinABC, PinyinScheme::ShuangpinZhongwenzhixing,
                              PinyinScheme::ShuangpinPinyinJiajia}) {
        CAPTURE(scheme);
        config.pinyin_scheme = scheme;
        core.applyConfig(config);
        for (const auto word : {"ll", "ls", "ln"}) {
            CAPTURE(word);
            const auto result = core.query(word, 9);
            REQUIRE_FALSE(result.candidates.empty());
            CHECK_FALSE(result.candidates.front().literal);
            CHECK_FALSE(result.candidates.front().full_pinyin.empty());
            CHECK(result.candidates.back().literal);
            CHECK(result.candidates.back().text == word);
            CHECK_FALSE(core.shouldAutoCommitLiteral(word, {}, result.candidates));
        }
    }
    config.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK(core.query("ll", 9).segmented_preedit == "liang");
    CHECK(core.query("ls", 9).segmented_preedit == "long");
    CHECK(core.query("ln", 9).segmented_preedit == "liao");
    CHECK_FALSE(core.prefersLiteral("cd"));
    config.pinyin_scheme = PinyinScheme::ShuangpinZiranma;
    core.applyConfig(config);
    CHECK(core.prefersLiteral("cd"));
    CHECK(core.prefersLiteral("llm"));
    config.pinyin_scheme = PinyinScheme::FullPinyin;
    core.applyConfig(config);
    CHECK(core.prefersLiteral("ll"));
}

TEST_CASE("query_offersTechnicalCompletionsWithoutOverridingShuangpin") {
    using modernime::PinyinScheme;
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    const auto completion = [](const modernime::Candidate &item) { return item.annotation == "英文"; };
    for (const auto scheme : {PinyinScheme::ShuangpinXiaohe, PinyinScheme::ShuangpinZiranma,
                              PinyinScheme::ShuangpinMS, PinyinScheme::ShuangpinZiguang,
                              PinyinScheme::ShuangpinABC, PinyinScheme::ShuangpinZhongwenzhixing,
                              PinyinScheme::ShuangpinPinyinJiajia}) {
        CAPTURE(scheme);
        config.pinyin_scheme = scheme;
        config.enable_english_completion = false;
        core.applyConfig(config);
        const auto baseline = core.candidates("kuber", 9);
        REQUIRE(baseline.size() >= 3);
        CHECK(std::none_of(baseline.begin(), baseline.end(), completion));
        config.enable_english_completion = true;
        core.applyConfig(config);
        const auto mixed = core.candidates("kuber", 9);
        REQUIRE(mixed.size() >= 4);
        CHECK(mixed[0] == baseline[0]);
        CHECK(mixed[1] == baseline[1]);
        CHECK(mixed[2].text == "kubernetes");
        CHECK(mixed[2].literal);
        CHECK(mixed[2].source == modernime::CandidateSource::Literal);
        CHECK(std::count_if(mixed.begin(), mixed.end(), completion) == 1);
        CHECK(mixed.back().text == "kuber");
        modernime::InputContextFeatures chinese;
        chinese.mode = modernime::InputMode::Chinese;
        CHECK(core.candidates("kuber", 9, chinese) == baseline);
        const auto shortReading = core.candidates("buff", 9);
        CHECK(std::none_of(shortReading.begin(), shortReading.end(), completion));
    }
}

TEST_CASE("query_keepsCommandArgumentsEditableInShuangpin") {
    using modernime::PinyinScheme;
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    for (const auto scheme : {PinyinScheme::ShuangpinXiaohe, PinyinScheme::ShuangpinZiranma,
                              PinyinScheme::ShuangpinMS, PinyinScheme::ShuangpinZiguang,
                              PinyinScheme::ShuangpinABC, PinyinScheme::ShuangpinZhongwenzhixing,
                              PinyinScheme::ShuangpinPinyinJiajia}) {
        CAPTURE(scheme);
        config.pinyin_scheme = scheme;
        core.applyConfig(config);
        const auto check = [&](const char *command, const char *argument) {
            CAPTURE(command, argument);
            modernime::InputContextFeatures features;
            features.subcommands = modernime::SubcommandHints(command);
            const auto words = core.candidates(argument, 9, features);
            REQUIRE_FALSE(words.empty());
            CHECK(words.front().literal);
            CHECK(words.front().text == argument);
            CHECK_FALSE(core.shouldAutoCommitLiteral(argument, features, words));
            features.mode = modernime::InputMode::Chinese;
            CHECK_FALSE(core.candidates(argument, 9, features).front().literal);
        };
        check("git", "add");
        check("git", "checkout");
        check("git", "log");
        check("npm", "install");
        check("pip", "install");
        check("apt", "update");
        check("docker", "compose");
        check("compose", "up");
        modernime::InputContextFeatures features;
        features.subcommands = modernime::SubcommandHints("git");
        CHECK_FALSE(core.candidates("install", 9, features).front().literal);
    }
}

TEST_CASE("query_respectsCommandContextAndPersonalPreferencesInShuangpin") {
    modernime::LanguageCore core(":memory:");
    modernime::ConfigSnapshot config;
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    modernime::InputContextFeatures features;
    features.terminal = true;
    CHECK(core.candidates("ls", 9, features).front().literal);
    features.mode = modernime::InputMode::Chinese;
    CHECK_FALSE(core.candidates("ls", 9, features).front().literal);
    features = {};
    features.code_context = true;
    CHECK(core.candidates("ll", 9, features).front().literal);
    features = {};
    features.subcommands = modernime::SubcommandHints("npm");
    CHECK(core.candidates("ci", 9, features).front().literal);
    CHECK_FALSE(core.candidates("ci", 9).front().literal);
    CHECK_FALSE(core.candidates("ls", 9, features).front().literal);
    features = {};
    features.scope = "editor";
    REQUIRE(core.lexicon().recordInputPreference("ls", features.scope, true));
    REQUIRE(core.lexicon().recordInputPreference("up", features.scope, false));
    core.refreshUserLexicon();
    CHECK(core.candidates("ls", 9, features).front().literal);
    features.subcommands = modernime::SubcommandHints("compose");
    CHECK_FALSE(core.candidates("up", 9, features).front().literal);
}

TEST_CASE("advanceComposition_rejectsIncompleteLiteralCandidates") {
    const modernime::Candidate truncated{"key", "原文", false, true, 3};
    CHECK_FALSE(modernime::advanceComposition({}, "keyi", truncated));
    const auto complete = modernime::advanceComposition({}, "key", truncated);
    REQUIRE(complete);
    CHECK(complete->complete);
    CHECK(complete->composed_text == "key");
}

TEST_CASE("query_preservesUnconvertedInputAcrossDecoderWindows") {
    modernime::LanguageCore core(":memory:");
    modernime::PinyinSession session;
    modernime::InputContextFeatures features;
    features.mode = modernime::InputMode::Chinese;
    std::string sentence;
    for (int repeat = 0; repeat < 32; ++repeat) sentence += "zhongguoren";
    auto remaining = sentence;
    std::string converted;
    std::string reading;
    while (!remaining.empty()) {
        const auto response = core.query(remaining, 9, features, false, &session);
        REQUIRE_FALSE(response.candidates.empty());
        const auto &choice = response.candidates.front();
        REQUIRE_FALSE(choice.literal);
        REQUIRE(choice.consumed_input <= 96);
        const auto next = modernime::advanceComposition(converted, remaining, choice);
        REQUIRE(next);
        REQUIRE(next->remaining_input.size() < remaining.size());
        CHECK(next->complete == next->remaining_input.empty());
        reading += next->selected_reading;
        remaining = next->remaining_input;
        converted = next->composed_text;
        CHECK(reading + remaining == sentence);
    }
    std::string expected;
    for (int repeat = 0; repeat < 32; ++repeat) expected += "中国人";
    CHECK(converted == expected);
}

TEST_CASE("query_incrementalSessionsTrackEditsAndDictionaryChanges") {
    modernime::LanguageCore core(":memory:");
    modernime::PinyinSession first, second;
    const auto check = [&](modernime::PinyinSession &session, std::string_view input) {
        CAPTURE(input);
        const auto incremental = core.query(input, 9, {}, false, &session);
        const auto fresh = core.query(input, 9);
        REQUIRE_FALSE(incremental.candidates.empty());
        REQUIRE_FALSE(fresh.candidates.empty());
        CHECK(incremental.candidates.front() == fresh.candidates.front());
        CHECK(incremental.syllable_boundaries == fresh.syllable_boundaries);
    };
    for (const auto token : {"n", "ni", "nih", "niha", "nihao", "nih", "nihao", "xian", "xi'an"}) {
        check(first, token);
        check(second, "zhongguo");
    }
    first.reset();
    check(first, "nihao");
    core.forgetInMemory("nihao", "ni'hao", "你好");
    check(first, "nihao");
    core.clearUserModel();
    core.reloadExtraDictionaries();
    check(second, "zhongguo");
    modernime::ConfigSnapshot config;
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    check(first, "nihc");
    check(second, "vsgo");
}

TEST_CASE("mixed input learns literal versus Chinese choice with application scope") {
    modernime::LanguageCore core(":memory:");
    REQUIRE(core.lexicon().recordInputPreference("main", "writer", false));
    REQUIRE(core.lexicon().recordInputPreference("main", "code", true));
    core.refreshUserLexicon();
    modernime::InputContextFeatures writer;
    writer.scope = "writer";
    modernime::InputContextFeatures code;
    code.scope = "code";
    REQUIRE_FALSE(core.candidates("main", 9, writer).front().literal);
    REQUIRE(core.candidates("main", 9, code).front().literal);
    REQUIRE(core.lexicon().recordInputPreference("main", "code", false));
    core.refreshUserLexicon();
    REQUIRE_FALSE(core.candidates("main", 9, code).front().literal);
}

TEST_CASE("a code delimiter in surrounding context promotes the literal token") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    features.code_context = true;
    const auto candidates = core.candidates("shi", 7, features);
    REQUIRE_FALSE(candidates.empty());
    REQUIRE(candidates.front().text == "shi");
    REQUIRE(candidates.front().literal);
}

TEST_CASE("shouldAppendDigit_keepsVersionNumbersAvailableUntilChinesePreferenceIsEstablished") {
    modernime::LanguageCore core(":memory:");
    REQUIRE(core.shouldAppendDigit("sha"));
    REQUIRE(core.shouldAppendDigit("utf"));
    REQUIRE_FALSE(core.shouldAppendDigit("main"));
    REQUIRE_FALSE(core.shouldAppendDigit("shi"));
    modernime::InputContextFeatures code;
    code.code_context = true;
    REQUIRE(core.shouldAppendDigit("a", code));

    modernime::InputContextFeatures editor;
    editor.scope = "editor";
    REQUIRE(core.lexicon().recordInputPreference("sha", editor.scope, false));
    core.refreshUserLexicon();
    CHECK(core.shouldAppendDigit("sha", editor));
    REQUIRE(core.lexicon().recordInputPreference("sha", editor.scope, false));
    core.refreshUserLexicon();
    CHECK_FALSE(core.shouldAppendDigit("sha", editor));
    CHECK(core.shouldAppendDigit("sha", code));
    REQUIRE(core.lexicon().recordInputPreference("sha", "terminal", true));
    modernime::InputContextFeatures terminal;
    terminal.scope = "terminal";
    core.refreshUserLexicon();
    CHECK(core.shouldAppendDigit("sha", terminal));
    CHECK_FALSE(core.shouldAppendDigit("sha", editor));
}

TEST_CASE("digitAction_usesTheRenderedCandidateAndActiveScheme") {
    using modernime::DigitAction;
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    const auto action = [&](std::string_view input) {
        const auto choices = core.candidates(input, 9, features);
        REQUIRE_FALSE(choices.empty());
        return core.digitAction(input, features, choices);
    };
    CHECK(action("qt") == DigitAction::AppendLiteral);
    CHECK(action("sha") == DigitAction::AppendLiteral);
    CHECK(action("v12") == DigitAction::AppendExpression);
    CHECK(action("ux4e") == DigitAction::AppendExpression);
    features.mode = modernime::InputMode::Chinese;
    CHECK(action("sha") == DigitAction::Select);
    CHECK(action("v12") == DigitAction::AppendExpression);
    features = {};

    modernime::ConfigSnapshot config;
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinXiaohe;
    core.applyConfig(config);
    CHECK(action("v") == DigitAction::Select);
    CHECK(action("ux") == DigitAction::Select);
    CHECK(action("qt") == DigitAction::Select);
    CHECK(action("node") == DigitAction::AppendLiteral);
    features.terminal = true;
    CHECK(action("qt") == DigitAction::AppendLiteral);
    features = {};
    config.pinyin_scheme = modernime::PinyinScheme::ShuangpinZiguang;
    core.applyConfig(config);
    CHECK(action("v") == DigitAction::AppendExpression);
    config.enable_quick_expressions = false;
    core.applyConfig(config);
    CHECK(action("v") == DigitAction::Select);

    REQUIRE(core.lexicon().upsert({.reading = "sha", .output = "自定义短语"}));
    REQUIRE(core.lexicon().recordSelection("qt", "其他"));
    core.refreshUserLexicon();
    CHECK(action("sha") == DigitAction::Select);
    CHECK(action("qt") == DigitAction::AppendLiteral);
    REQUIRE(core.lexicon().recordSelection("qt", "其他"));
    core.refreshUserLexicon();
    CHECK(action("qt") == DigitAction::Select);
}

TEST_CASE("shouldAutoCommitLiteral_completePinyinDeveloperWordsStayEditable") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;

    for (const std::string_view token : {"sha", "shang", "shao", "shanghai", "data", "cache", "bashi"}) {
        CAPTURE(token);
        const auto candidates = core.candidates(token, 9, features);
        REQUIRE_FALSE(candidates.empty());
        CHECK_FALSE(candidates.front().literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(token, features, candidates));
        CHECK(candidates.back().text == token);
        CHECK(candidates.back().literal);
    }

    for (const std::string_view token : {"git", "gitgui", "gitlab", "agent", "env", "nano", "tee"}) {
        CAPTURE(token);
        const auto candidates = core.candidates(token, 9, features);
        REQUIRE_FALSE(candidates.empty());
        CHECK(candidates.front().text == token);
        CHECK(candidates.front().literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(token, features, candidates));
    }

    const auto sha256 = core.candidates("sha256", 9, features);
    REQUIRE_FALSE(sha256.empty());
    CHECK(sha256.front().text == "sha256");
    CHECK(sha256.front().literal);
    CHECK(core.shouldAutoCommitLiteral("sha256", features, sha256));

    features.code_context = true;
    const auto explicitCode = core.candidates("sha", 9, features);
    REQUIRE_FALSE(explicitCode.empty());
    CHECK(explicitCode.front().literal);
    CHECK(core.shouldAutoCommitLiteral("sha", features, explicitCode));
}

TEST_CASE("shouldAutoCommitLiteral_pureLowercasePrefixesNeverTruncateLongerWords") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;

    for (const std::string_view prefix : {"ll", "tr", "cp", "ls", "cd", "ps", "int", "pip", "sql", "env", "tar", "stat", "java", "http"}) {
        CAPTURE(prefix);
        const auto candidates = core.candidates(prefix, 9, features);
        REQUIRE_FALSE(candidates.empty());
        CHECK_FALSE(core.shouldAutoCommitLiteral(prefix, features, candidates));
    }

    for (const std::string_view word : {"llm", "llama", "llvm", "lldb", "true", "cpu", "cpp", "lsof", "lsp", "cdn",
                                        "psql", "status", "database", "gemini", "module", "rebase", "javascript", "https", "sqlite"}) {
        CAPTURE(word);
        const auto candidates = core.candidates(word, 9, features);
        REQUIRE_FALSE(candidates.empty());
        CHECK(candidates.front().text == word);
        CHECK(candidates.front().literal);
        CHECK_FALSE(core.shouldAutoCommitLiteral(word, features, candidates));
    }

    const auto interfacePrefix = core.candidates("inter", 9, features);
    REQUIRE(interfacePrefix.size() >= 2);
    CHECK(std::any_of(interfacePrefix.begin(), interfacePrefix.end(), [](const modernime::Candidate &c) {
        return c.text == "interface" && c.literal;
    }));
}

TEST_CASE("shouldAutoCommitLiteral_learnedPinyinCollisionStillAwaitsConfirmation") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    REQUIRE(core.lexicon().recordInputPreference("sha", {}, true));
    core.refreshUserLexicon();

    const auto candidates = core.candidates("sha", 9, features);
    REQUIRE_FALSE(candidates.empty());
    CHECK(candidates.front().literal);
    CHECK_FALSE(core.shouldAutoCommitLiteral("sha", features, candidates));
}

TEST_CASE("high confidence literals auto commit while ambiguous pinyin stays editable") {
    modernime::LanguageCore core(":memory:");
    modernime::InputContextFeatures features;
    const auto git = core.candidates("git", 9, features);
    const auto main = core.candidates("main", 9, features);
    const auto nihao = core.candidates("nihao", 9, features);
    const auto react = core.candidates("React", 9, features);
    const auto vector = core.candidates("std::vector", 9, features);
    REQUIRE(git.front().text == "git");
    REQUIRE(git.front().literal);
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("git", features, git));
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("main", features, main));
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("nihao", features, nihao));
    REQUIRE(core.shouldAutoCommitLiteral("React", features, react));
    REQUIRE(core.shouldAutoCommitLiteral("std::vector", features, vector));
    for (const auto token : {"n", "ai"}) {
        REQUIRE(core.lexicon().recordInputPreference(token, {}, true));
        REQUIRE(core.lexicon().recordInputPreference(token, {}, true));
    }
    core.refreshUserLexicon();
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("n", features, core.candidates("n", 9, features)));
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("ai", features, core.candidates("ai", 9, features)));
    REQUIRE(core.lexicon().recordInputPreference("main", {}, true));
    core.refreshUserLexicon();
    const auto learnedMain = core.candidates("main", 9, features);
    REQUIRE(learnedMain.front().literal);
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("main", features, learnedMain));
    modernime::InputContextFeatures terminal;
    terminal.scope = "wezterm-gui";
    terminal.terminal = true;
    REQUIRE(core.lexicon().recordInputPreference("nihao", terminal.scope, true));
    core.refreshUserLexicon();
    const auto accidentallyRawNihao = core.candidates("nihao", 9, terminal);
    REQUIRE_FALSE(accidentallyRawNihao.front().literal);
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("nihao", terminal, accidentallyRawNihao));
    REQUIRE(core.lexicon().recordInputPreference("nihao", terminal.scope, true));
    core.refreshUserLexicon();
    const auto repeatedlyRawNihao = core.candidates("nihao", 9, terminal);
    REQUIRE(repeatedlyRawNihao.front().literal);
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("nihao", terminal, repeatedlyRawNihao));
    features.mode = modernime::InputMode::Chinese;
    REQUIRE_FALSE(core.shouldAutoCommitLiteral("React", features, react));
}

TEST_CASE("pinyin prefix candidates preserve the unconsumed sentence suffix") {
    modernime::LanguageCore core(":memory:");
    const auto candidates = core.candidates("miaokongchumoban", 35);
    const auto prefix = std::find_if(candidates.begin(), candidates.end(), [](const modernime::Candidate &candidate) {
        return candidate.text == "妙";
    });
    REQUIRE(prefix != candidates.end());
    REQUIRE(prefix->consumed_input == 4);
    const auto first = modernime::advanceComposition({}, "miaokongchumoban", *prefix);
    REQUIRE(first);
    REQUIRE(first->composed_text == "妙");
    REQUIRE(first->selected_reading == "miao");
    REQUIRE(first->remaining_input == "kongchumoban");
    REQUIRE_FALSE(first->complete);

    const auto remaining = core.candidates(first->remaining_input, 35);
    const auto touchpad = std::find_if(remaining.begin(), remaining.end(), [](const modernime::Candidate &candidate) {
        return candidate.text == "控触摸板";
    });
    REQUIRE(touchpad != remaining.end());
    const auto completed = modernime::advanceComposition(first->composed_text, first->remaining_input, *touchpad);
    REQUIRE(completed);
    REQUIRE(completed->complete);
    REQUIRE(completed->composed_text == "妙控触摸板");
    REQUIRE(completed->selected_reading == "kongchumoban");
    REQUIRE(completed->remaining_input.empty());

    const auto direct = std::find_if(candidates.begin(), candidates.end(), [](const modernime::Candidate &candidate) {
        return candidate.text == "妙控触摸板";
    });
    REQUIRE(direct != candidates.end());
}

TEST_CASE("candidates_longPinyinKeepsWholeSentencesAndShortPrefixesOnFirstPage") {
    modernime::LanguageCore core(":memory:");

    const auto candidates = core.candidates("woxianghezhenzhunaicha", 35);
    REQUIRE(candidates.size() >= 7);
    for (size_t index = 0; index < 3; ++index) {
        CHECK(candidates.at(index).consumed_input == std::string_view("woxianghezhenzhunaicha").size());
    }
    CHECK(std::any_of(candidates.begin(), candidates.begin() + 3, [](const modernime::Candidate &candidate) {
        return candidate.text == "我想喝珍珠奶茶";
    }));
    CHECK(std::any_of(candidates.begin(), candidates.begin() + 7, [](const modernime::Candidate &candidate) {
        return candidate.text == "我想" && candidate.consumed_input == 7;
    }));
    CHECK(std::any_of(candidates.begin(), candidates.begin() + 7, [](const modernime::Candidate &candidate) {
        return candidate.text == "我" && candidate.consumed_input == 2;
    }));
}

TEST_CASE("refreshUserLexicon_promotesARepeatedNonDefaultSentence") {
    modernime::LanguageCore core(":memory:");
    const std::string reading = "miaokongchumoban";
    const auto fresh = core.candidates(reading, 35);
    REQUIRE(fresh.size() >= 3);
    const auto choice = std::find_if(fresh.begin() + 2, fresh.end(), [&](const modernime::Candidate &candidate) {
        return !candidate.literal && candidate.consumed_input == reading.size() &&
               core.isCleanPinyinMatch(reading, candidate.text, candidate.full_pinyin);
    });
    REQUIRE(choice != fresh.end());
    REQUIRE(choice->text != fresh.front().text);
    REQUIRE(core.lexicon().recordSelection(reading, choice->text));
    core.refreshUserLexicon();

    const auto probationCandidates = core.candidates(reading, 35);
    REQUIRE(probationCandidates.size() >= 2);
    REQUIRE(probationCandidates.front().text == fresh.front().text);
    REQUIRE(probationCandidates.at(1).text == choice->text);
    REQUIRE(probationCandidates.at(1).source == modernime::CandidateSource::LearnedProbation);

    REQUIRE(core.lexicon().recordSelection(reading, choice->text));
    core.refreshUserLexicon();

    const auto candidates = core.candidates(reading, 35);
    REQUIRE_FALSE(candidates.empty());
    REQUIRE(candidates.front().text == choice->text);
    REQUIRE(candidates.front().annotation == "个人词库");
    REQUIRE(candidates.front().source == modernime::CandidateSource::LearnedPromoted);
    REQUIRE(candidates.front().consumed_input == reading.size());
}

TEST_CASE("composition learning preserves explicit pinyin separators") {
    const modernime::Candidate prefix{"妙", "拼音", false, false, 4};
    const auto advance = modernime::advanceComposition({}, "miao'kong", prefix);
    REQUIRE(advance);
    REQUIRE(advance->selected_reading == "miao'");
    REQUIRE(advance->remaining_input == "kong");
}

TEST_CASE("pinyin conversion keeps raw input as the final fallback candidate") {
    modernime::LanguageCore core(":memory:");
    const auto candidates = core.candidates("nihao", 9);
    REQUIRE(candidates.size() == 9);
    REQUIRE(candidates.back().text == "nihao");
    REQUIRE(candidates.back().literal);
}
