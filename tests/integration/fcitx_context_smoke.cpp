#include "fcitx_context_client.h"

#include "contracts/xdg.h"

#include <QElapsedTimer>
#include <QFile>
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <iostream>
#include <memory>

namespace modernime::test {

int preferenceCount() {
    const auto path = modernime::xdgPaths().data / "user.db";
    sqlite3 *db = nullptr;
    const auto rc = sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> handle(db, sqlite3_close);
    require(rc == SQLITE_OK, "Could not open the test profile");
    sqlite3_stmt *query = nullptr;
    const auto prepared = sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM input_preference WHERE scope=''", -1, &query, nullptr);
    const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(query, sqlite3_finalize);
    require(prepared == SQLITE_OK && sqlite3_step(query) == SQLITE_ROW, "Could not read preference count");
    return sqlite3_column_int(query, 0);
}

class TestClient final : public FcitxContextClient {
public:
    void run(const QString &candidateUi) {
        connectToFcitx();
        checkColdStart();
        checkNativePanel();
        checkRecovery(candidateUi);
        checkPrivateInput();
        checkLearningReset();
        checkStructuredInput();
        checkComposition();
        checkFocusAndModeChanges();
        checkMixedCommands();
        checkClientReset();
        checkBatchedClientEdits();
        checkLineBoundaries();
        checkLongClientText();
        checkPathsAndUrls();
        checkTerminalPunctuation();
        checkShuangpin();
        checkLongComposition();
        checkForgetShortcut();
        checkPausedLearningAndExit();
    }

private:
    void checkColdStart() {
        require(!registered(kService), "Test must start without a running service");
        type("nihao");
        await([&] { return clientPreedit_ == "nihao"; }, "Missing client preedit before the first selection");
        require(!registered(kService), "Typing should not require a running service");
        key(FcitxKey_space);
        expectCommit("你好");
        key(FcitxKey_space);
        await([] { return registered(kService); }, "First selection did not activate Service1");
        await([] { return preferenceCount() == 1; }, "First selection was lost");
        const auto manual = service("UpsertLexeme", {R"({"reading":"smokeword","output":"冷启动","pinned":true})"});
        require(!manual.toString().isEmpty(), "Cannot add a word to the new profile");
        type("smokeword");
        await([&] { return !candidates_.empty() && candidates_.first().second == "冷启动"; },
              "Live lexicon refresh did not reach the first composition");
        key(FcitxKey_space);
        expectCommit("冷启动");
    }

    void checkNativePanel() {
        config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
        configure();
        type("zhongguo");
        await([&] { return !candidates_.empty() && candidates_.first().second == "中国"; }, "No native candidates");
        require(selected_ == 0 && candidates_.first().first.startsWith('1'), "Native candidate lacks a selection label");
        key(FcitxKey_Right);
        await([&] { return selected_ == 1; }, "Native cursor did not move");
        key(FcitxKey_Page_Down);
        await([&] { return pageHasPrevious_; }, "Native panel did not advance");
        key(FcitxKey_minus);
        await([&] { return !pageHasPrevious_; }, "Native panel did not return");
        key(FcitxKey_Escape);
        await([&] { return candidates_.empty(); }, "Native panel stayed visible");
    }

    void checkRecovery(const QString &candidateUi) {
        config_.candidate_ui_mode = modernime::CandidateUiMode::Modern;
        configure();
        type("nihao");
        await([&] { return !candidates_.empty(); }, "Missing popup suppressed the fallback panel");
        key(FcitxKey_Page_Down);
        key(FcitxKey_Right);
        await([&] { return pageHasPrevious_ && selected_ == 1; }, "Fallback navigation failed");
        const auto page = candidates_;
        startPopup(candidateUi);
        await([] {
            const auto status = popup();
            return status["preedit"] == "nihao" && status["page"] == 2 && status["selected"] == 1;
        }, "Popup did not recover the current composition");
        await([&] { return candidates_.empty(); }, "Fallback panel remained after popup recovery");
        stopPopup();
        await([&] { return candidates_ == page && selected_ == 1; }, "Owner loss reset the native panel");
        key(FcitxKey_Escape);
        type("nihao");
        key(FcitxKey_space);
        expectCommit("你好");
        startPopup(candidateUi);
    }

    void checkPrivateInput() {
        type("zhong");
        await([] { return popup()["preedit"] == "zhong"; }, "No popup before entering private mode");
        capabilities(CapabilityFlag::Sensitive);
        await([] { return !popup()["visible"].toBool(); }, "Old composition survived privacy transition");
        require(service("ClearLearned").toBool(), "Could not reset private test profile");
        context("SetSurroundingText", {"A", 1u, 1u});
        type("nihao");
        await([&] { return !candidates_.empty(); }, "Sensitive field cannot use native pinyin");
        require(popup()["preedit"].toString().isEmpty(), "Sensitive input reached external popup");
        key(FcitxKey_space);
        expectCommit("你好");
        type("sample");
        key(FcitxKey_Return);
        expectCommit("sample");
        type("denglu");
        require(!key(FcitxKey_Delete, KeyState::Ctrl), "Sensitive input allowed persistent edits");
        key(FcitxKey_2);
        await([&] { return !committed_.isEmpty(); }, "Sensitive selection was not committed");
        committed_.clear();
        require(!key(FcitxKey_F8), "Sensitive field intercepted the voice hotkey");
        type("zhong");
        capabilities();
        await([&] { return preedit_.isEmpty() && candidates_.empty(); }, "Private composition survived exit");
        capabilities(CapabilityFlag::Password);
        require(!key(FcitxKey_a), "Password field intercepted a letter");
        capabilities();
        context("SetSurroundingText", {"", 0u, 0u});
        context("Reset");
        require(preferenceCount() == 0, "Private input created preferences");
        require(!service("ListLexemes", {"denglu"}).toString().contains("denglu"), "Private input was learned");
    }

    void checkLearningReset() {
        type("nihao");
        key(FcitxKey_space);
        expectCommit("你好");
        capabilities(CapabilityFlag::Sensitive);
        capabilities();
        context("Reset");
        require(preferenceCount() == 0, "Privacy transition flushed a pending selection");
        type("shijie");
        key(FcitxKey_space);
        expectCommit("世界");
        require(service("ClearLearned").toBool(), "Could not clear pending learning");
        QThread::msleep(1750);
        require(preferenceCount() == 0, "A pending selection repopulated a cleared profile");
    }

    void checkStructuredInput() {
        config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
        configure();
        const auto commitRaw = [&](const char *token) {
            type(token);
            key(FcitxKey_Return);
            expectCommit(token);
            key(FcitxKey_Escape);
        };
        for (const auto token : {"v10001", "ux4E2D", "ni'hao", "abcdefghijklmnopqrstuvwxyzabc"}) {
            commitRaw(token);
        }
        for (const auto prefix : {"user@", "foo/", "test_", "https:"}) {
            type(prefix);
            expectCommit(prefix);
            require(!key(FcitxKey_x), "A structured token did not enter passthrough");
            key(FcitxKey_space);
        }
        for (const auto digit : std::string_view("12345678901234567890")) {
            require(!key(digit), "A standalone number was intercepted");
        }
        key(FcitxKey_space);
        config_.input_mode = modernime::InputMode::Chinese;
        configure();
        for (const auto token : {"user@example", "alpha_beta", "camelCase"}) commitRaw(token);
        for (const auto field : {CapabilityFlag::Email, CapabilityFlag::Url}) {
            capabilities(field);
            commitRaw("ordinary");
        }
        capabilities();
        config_.input_mode = modernime::InputMode::Auto;
        configure();
        require(preferenceCount() == 0, "A structured token reached the preference store");
        commitRaw("key");
        commitRaw("keyi");
        type("git ");
        expectCommit("git ");
        key(FcitxKey_Escape);
        await([] { return preferenceCount() == 3; }, "Short editable English choices stopped learning");
        require(service("ClearLearned").toBool(), "Could not clear the English preference fixture");
    }

    void checkComposition() {
        config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
        config_.traditional_chinese = true;
        configure();
        type("zhongguo");
        key(FcitxKey_F, KeyState::Ctrl_Shift);
        key(FcitxKey_space);
        expectCommit("中国");
        type("v(12+8)*3");
        key(FcitxKey_space);
        expectCommit("60");
        type("ux4E2D");
        key(FcitxKey_space);
        expectCommit("中");
        type("ux20");
        key(FcitxKey_space);
        expectCommit(" ");
        type("nihao");
        key(FcitxKey_Tab);
        key(FcitxKey_comma);
        expectCommit("你好，");
        type("nihao");
        key(FcitxKey_Tab);
        key(FcitxKey_space);
        key(FcitxKey_Home);
        key(FcitxKey_BackSpace);
        key(FcitxKey_Return);
        expectCommit("nihao");
    }

    void checkFocusAndModeChanges() {
        config_.traditional_chinese = false;
        configure();
        type("nihao");
        context("FocusOut");
        await([&] { return committed_ == "nihao"; }, "Fcitx did not commit raw input on focus out");
        committed_.clear();
        committedWithPreedit_ = false;
        context("FocusIn");
        require(!key(FcitxKey_space), "Focus change retained old candidates");
        type("nihao");
        key(FcitxKey_Shift_L);
        expectCommit("nihao");
        require(!key(FcitxKey_a), "Global Fcitx switch failed");
        key(FcitxKey_Shift_L);
        config_.input_mode = modernime::InputMode::English;
        configure();
        require(!key(FcitxKey_F, KeyState::Ctrl_Shift), "English mode intercepted the editor's search shortcut");
        key(FcitxKey_Shift_R);
        type("nihao");
        key(FcitxKey_space);
        expectCommit("你好");
        key(FcitxKey_Shift_R);
        require(!key(FcitxKey_a), "Shift did not return to direct English input");
        config_.input_mode = modernime::InputMode::Auto;
        configure();
    }

    void checkMixedCommands() {
        const auto expectChineseRun = [&] {
            type("run");
            await([&] {
                return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run";
            }, "A command affected unrelated pinyin");
            key(FcitxKey_Escape);
        };

        type("npm run build ");
        expectCommit("npm run build ");
        type("docker run ");
        expectCommit("docker run ");
        type("npm run dev ");
        expectCommit("npm run dev ");
        type("go run ");
        expectCommit("go run ");
        type("docker compose ");
        expectCommit("docker compose ");
        context("Reset");
        type("up ");
        expectCommit("up ");
        expectChineseRun();
        type("npm ");
        expectCommit("npm ");
        key(FcitxKey_BackSpace);
        expectChineseRun();
        type("npm ");
        expectCommit("npm ");
        key(FcitxKey_z, KeyState::Ctrl);
        expectChineseRun();
        type("npm ");
        expectCommit("npm ");
        context("FocusOut");
        context("FocusIn");
        expectChineseRun();
        type("git checkout nihao ");
        expectCommit("git checkout 你好");
        type("git add ");
        expectCommit("git add ");
        require(!key(FcitxKey_period), "Command path became Chinese punctuation");
        key(FcitxKey_space);
        type("npm run");
        expectCommit("npm ");
        await([&] { return !candidates_.empty() && candidates_.first().second == "run"; },
              "No editable subcommand");
        require(key(FcitxKey_space, KeyState::Ctrl_Alt), "Cannot override a command with Chinese");
        await([&] { return !candidates_.empty() && candidates_.first().second != "run"; },
              "The manual Chinese override did not rerank the current word");
        const auto chinese = candidates_.first().second;
        key(FcitxKey_space);
        expectCommit(chinese);
        key(FcitxKey_space, KeyState::Ctrl_Alt);
    }

    void direct(std::string_view text) {
        for (const auto ch : text) {
            if (key(ch)) throw std::runtime_error("Unexpected conversion while typing " + std::string(text));
        }
    }

    void checkClientReset() {
        const auto interrupt = [&] {
            context("SetSurroundingText", {"中 ", 2u, 2u});
            type("helloW");
            expectCommit("helloW");
            context("SetSurroundingText", {"中 helloW", 8u, 8u});
            require(!key(FcitxKey_o), "Camel case did not enter passthrough");
            context("Reset");
        };
        const auto expectFresh = [&] {
            require(key(FcitxKey_n), "A reset leaked code passthrough into new text");
            key(FcitxKey_Escape);
        };
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        QThread::msleep(900);
        direct("rld ");
        expectFresh();
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        require(!key(FcitxKey_BackSpace), "Direct input swallowed Backspace");
        context("Reset");
        context("SetSurroundingText", {"中 helloW", 8u, 8u});
        direct("orld ");
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 8u});
        expectFresh();
        interrupt();
        context("SetSurroundingText", {"helloWo", 7u, 7u});
        expectFresh();
        interrupt();
        context("SetSurroundingText", {"中 hellowo", 9u, 9u});
        expectFresh();
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        context("SetSurroundingText", {"中 helloXo", 9u, 9u});
        expectFresh();
        interrupt();
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        context("SetSurroundingTextPosition", {7u, 7u});
        expectFresh();
        interrupt();
        key(FcitxKey_BackSpace);
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        expectFresh();
        interrupt();
        context("FocusOut");
        context("FocusIn");
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        expectFresh();
        for (const auto privacy : {CapabilityFlag::Sensitive, CapabilityFlag::Password}) {
            interrupt();
            capabilities(privacy);
            capabilities();
            context("SetSurroundingText", {"中 helloWo", 9u, 9u});
            expectFresh();
        }
        interrupt();
        capabilities(CapabilityFlag::NoFlag, false);
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        expectFresh();
        capabilities();
        for (const auto move : {FcitxKey_Home, FcitxKey_End, FcitxKey_Left, FcitxKey_Right, FcitxKey_Delete}) {
            interrupt();
            context("SetSurroundingText", {"中 helloWo", 9u, 9u});
            require(!key(move), "A direct input token intercepted navigation or deletion");
            expectFresh();
        }
        interrupt();
        QThread::msleep(600);
        context("SetSurroundingText", {"中 helloWo", 9u, 9u});
        expectFresh();
        context("SetSurroundingText", {"", 0u, 0u});
    }

    void checkBatchedClientEdits() {
        type("https:");
        expectCommit("https:");
        context("SetSurroundingText", {"https:", 6u, 6u});
        direct("//example.or");
        context("SetSurroundingText", {"https://example.or", 18u, 18u});
        direct("g/docs?");
        context("Reset");
        context("SetSurroundingText", {"https://example.org/docs?", 25u, 25u});
        direct("q=1&b=a%20b ");
        const auto delayedSlash = [&](bool acknowledged) {
            context("SetSurroundingText", {"", 0u, 0u});
            type("https:");
            expectCommit("https:");
            if (acknowledged) context("SetSurroundingText", {"https:", 6u, 6u});
            direct("/");
            context("Reset");
        };
        const auto expectFresh = [&] {
            require(key(FcitxKey_n), "An unrelated client update turned normal text into a URL");
            key(FcitxKey_Escape);
        };
        delayedSlash(false);
        context("SetSurroundingText", {"https:", 6u, 6u});
        direct("/");
        context("Reset");
        context("SetSurroundingText", {"https://", 8u, 8u});
        direct("example.org?q=1 ");
        delayedSlash(true);
        context("SetSurroundingText", {"https:", 6u, 6u});
        expectFresh();
        delayedSlash(false);
        context("SetSurroundingText", {"https:/", 6u, 6u});
        expectFresh();
        delayedSlash(false);
        context("SetSurroundingText", {"https:", 6u, 6u});
        context("SetSurroundingText", {"httpS:", 6u, 6u});
        expectFresh();
        context("SetSurroundingText", {"可以使用", 4u, 4u});
        type("std:");
        expectCommit(" std:");
        capabilities(CapabilityFlag::NoFlag, false);
        context("SetSurroundingText", {"可以使用std", 7u, 7u});
        capabilities();
        direct(":");
        context("Reset");
        context("SetSurroundingText", {"可以使用 std:", 9u, 9u});
        direct("vector ");
        context("SetSurroundingText", {"可以使用", 4u, 4u});
        type("std:");
        expectCommit(" std:");
        capabilities(CapabilityFlag::NoFlag, false);
        direct(":");
        context("Reset");
        context("SetSurroundingText", {"可以使用 std::", 10u, 10u});
        capabilities();
        direct("vector ");
        context("SetSurroundingText", {"", 0u, 0u});
        type("hello@");
        expectCommit("hello@");
        capabilities(CapabilityFlag::NoFlag, false);
        context("SetSurroundingText", {"hello", 5u, 5u});
        capabilities();
        direct("e");
        context("Reset");
        context("SetSurroundingText", {"hello@e", 7u, 7u});
        direct("xampl");
        require(!key(FcitxKey_BackSpace) && !key(FcitxKey_BackSpace), "Batched corrections were swallowed");
        context("Reset");
        context("SetSurroundingText", {"hello@exam", 10u, 10u});
        direct("ple.org ");
        context("SetSurroundingText", {"", 0u, 0u});
    }

    void checkLineBoundaries() {
        for (const bool currentLineOnly : {true, false}) {
            context("SetSurroundingText", {"你好\n", 3u, 3u});
            type("helloW");
            expectCommit("helloW");
            capabilities(CapabilityFlag::NoFlag, false);
            const auto prefix = currentLineOnly ? QString{} : QStringLiteral("你好\n");
            const auto offset = static_cast<uint>(prefix.size());
            context("SetSurroundingText", {prefix + "helloW", offset + 6u, offset + 6u});
            capabilities();
            direct("o");
            context("Reset");
            context("SetSurroundingText", {prefix + "helloWo", offset + 7u, offset + 7u});
            direct("rld ");
        }
        context("SetSurroundingText", {"", 0u, 0u});
    }

    void checkLongClientText() {
        for (const auto bytes : {16383, 16384, 16385, 50 * 1024, 250 * 1024, 1024 * 1024}) {
            const auto count = (bytes - 8) / 3;
            const auto prefix = QStringLiteral("文").repeated(count) + QString(bytes - 7 - 3 * count, ' ');
            const auto setText = [&](const QString &value) {
                const auto offset = static_cast<uint>(prefix.size() + value.size());
                context("SetSurroundingText", {prefix + value, offset, offset});
            };
            setText("");
            type("helloW");
            expectCommit("helloW");
            setText("helloW");
            direct("o");
            context("Reset");
            setText("helloWo");
            direct("r");
            context("Reset");
            setText("helloWor");
            direct("ld ");
        }
        const auto insertBeforeTail = [&] {
            context("SetSurroundingText", {"🙂中後", 2u, 2u});
            type("helloW");
            expectCommit(" helloW");
            context("SetSurroundingText", {"🙂中 helloW後", 9u, 9u});
            direct("o");
            context("Reset");
        };
        insertBeforeTail();
        context("SetSurroundingText", {"🙂中 helloWo後", 10u, 10u});
        direct("rld ");
        for (const auto edited : {"abcHelloWo後", "🙂中 helloWo"}) {
            insertBeforeTail();
            context("SetSurroundingText", {edited, 10u, 10u});
            require(key(FcitxKey_n), "An edited UTF-8 prefix or tail reused an old byte offset");
            key(FcitxKey_Escape);
        }
        const auto oversized = QStringLiteral("文").repeated(350000) + ' ';
        context("SetSurroundingText", {oversized, 350001u, 350001u});
        type("helloW");
        expectCommit("helloW");
        direct("o");
        context("Reset");
        context("SetSurroundingText", {oversized + "helloWo", 350008u, 350008u});
        require(key(FcitxKey_n), "A client reset exceeded the UTF-8 scan limit");
        key(FcitxKey_Escape);
        context("SetSurroundingText", {"", 0u, 0u});
    }

    void checkPathsAndUrls() {
        context("Reset");
        direct("./build/app ");
        direct("../src/main.cpp ");
        direct("~/src/app ");
        direct("--output=tmp ");
        context("SetSurroundingText", {"git commit ", 11u, 11u});
        direct("-");
        context("Reset");
        context("SetSurroundingText", {"git commit -", 12u, 12u});
        direct("m ");
        context("SetSurroundingText", {"", 0u, 0u});
        type("https:");
        expectCommit("https:");
        direct("//example.org?q=1&x=a%20b#docs ");
        type("helloW");
        expectCommit("helloW");
        direct("orld?");
        type("nihao ");
        expectCommit("你好");
        key(FcitxKey_period);
        expectCommit("。");
    }

    void checkTerminalPunctuation() {
        context("DestroyIC");
        connectToFcitx("xfce4-terminal");
        capabilities(CapabilityFlag::NoFlag, false);
        type("zhongwen ");
        expectCommit("中文");
        require(!key(FcitxKey_comma), "An unmarked terminal pane received Chinese punctuation");
        capabilities();
        type("yingwen ");
        expectCommit("英文");
        key(FcitxKey_period);
        expectCommit("。");
        capabilities(CapabilityFlag::Terminal);
        type("zhongwen ");
        expectCommit("中文");
        require(!key(FcitxKey_period), "An explicit terminal capability was ignored");
        context("DestroyIC");
        connectToFcitx();
    }

    void checkShuangpin() {
        using modernime::PinyinScheme;
        type("m");
        config_.pinyin_scheme = PinyinScheme::ShuangpinMS;
        configure();
        type(";tm");
        key(FcitxKey_space);
        expectCommit("明天");
        config_.pinyin_scheme = PinyinScheme::ShuangpinZiguang;
        configure();
        type("m;");
        await([&] { return preedit_ == "ming"; }, "Ziguang did not accept the semicolon final");
        key(FcitxKey_Escape);
        type("v10001");
        key(FcitxKey_space);
        expectCommit("一万零一");
        config_.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
        configure();
        type("v");
        await([&] { return preedit_ == "zh" && candidates_.size() > 1; }, "Missing Shuangpin zh initial");
        const auto first = candidates_.first().second;
        require(first != "v", "Shuangpin zh did not produce a Chinese candidate");
        key(FcitxKey_1);
        expectCommit(first);
        type("vsgo");
        key(FcitxKey_BackSpace, KeyState::Ctrl);
        key(FcitxKey_Return);
        expectCommit("vs");
        type("nihc;");
        expectCommit("你好；");
        config_.pinyin_scheme = PinyinScheme::FullPinyin;
        configure();
    }

    void measureTyping(std::string_view pattern, int repeats) {
        std::string input;
        for (int n = 0; n < repeats; ++n) input += pattern;
        std::array<qint64, 16> head{}, tail{};
        QElapsedTimer timer;
        for (size_t i = 0; i < input.size(); ++i) {
            QCoreApplication::processEvents();
            timer.start();
            const bool accepted = key(static_cast<uint>(input[i]));
            const auto elapsed = timer.nsecsElapsed();
            require(accepted, "Long preedit lost an input key");
            if (i < head.size()) head[i] = elapsed;
            if (input.size() - i <= tail.size()) tail[input.size() - i - 1] = elapsed;
        }
        const auto medianMs = [](auto samples) {
            std::sort(samples.begin(), samples.end());
            return (samples[7] + samples[8]) / 2'000'000.0;
        };
        std::cout << "Fcitx D-Bus press + release, pattern=" << pattern << " keys=" << input.size()
                  << " median_ms_first16=" << medianMs(head) << " median_ms_last16=" << medianMs(tail) << '\n';
        key(FcitxKey_Return);
        expectCommit(QString::fromStdString(input));
    }

    void checkLongComposition() {
        config_.input_mode = modernime::InputMode::Chinese;
        configure();
        measureTyping("q", 96);
        measureTyping("n", 96);
        measureTyping("xian", 24);
        measureTyping("nihao", 20);
        for (int i = 0; i < 16; ++i) type("nihao");
        key(FcitxKey_space);
        await([&] { return preedit_.startsWith("你好") && preedit_.endsWith("hao"); },
              "Long prefix selection consumed the undecoded suffix");
        require(committed_.isEmpty(), "Long preedit committed prematurely");
        key(FcitxKey_space);
        expectCommit(QStringLiteral("你好").repeated(16));
        for (int i = 0; i < 24; ++i) type("nihao");
        key(FcitxKey_comma);
        expectCommit(QStringLiteral("你好").repeated(24) + "，");
        for (int i = 0; i < 24; ++i) type("nihao");
        key(FcitxKey_space);
        key(FcitxKey_Escape);
        require(committed_.isEmpty(), "Cancelling a long conversion committed a prefix");
    }

    void checkForgetShortcut() {
        config_.learn_from_input = false;
        configure();
        type("denglu");
        await([&] { return preedit_ == "deng lu" && candidates_.size() > 2; }, "No candidates for forget test");
        require(!key(FcitxKey_Delete, KeyState::Ctrl_Alt), "Intercepted Ctrl+Alt+Delete");
        for (const auto symbol : {FcitxKey_2, FcitxKey_at}) {
            const auto old = candidates_[1].second;
            require(key(symbol, KeyState::Ctrl_Shift), "Ctrl+Shift+2 was ignored");
            await([&] { return candidates_.size() > 1 && candidates_[1].second != old; },
                  "Forget left candidate 2 unchanged");
        }
        key(FcitxKey_Escape);
        await([] { return service("ListLexemes", {"denglu"}).toString().contains("\"blocked\":true"); },
              "Pausing automatic learning prevented an explicit forget request");
    }

    void checkPausedLearningAndExit() {
        config_.learn_from_input = true;
        config_.input_mode = modernime::InputMode::Auto;
        configure();
        require(service("ClearLearned").toBool(), "Could not reset the learning fixture");
        const auto historyPath = modernime::xdgPaths().data / "libime" / "user.history";
        await([&] { return std::filesystem::exists(historyPath); }, "No empty libime history");
        const auto readHistory = [&] {
            QFile file(historyPath);
            require(file.open(QIODevice::ReadOnly), "Cannot inspect the test history");
            return file.readAll();
        };
        const auto baseline = readHistory();

        type("nihao ");
        expectCommit("你好");
        config_.learn_from_input = false;
        configure();
        config_.learn_from_input = true;
        configure();
        key(FcitxKey_Escape);
        for (int n = 0; n < 2; ++n) {
            require(service("RecordSelection", {"shijie", "视界"}).toBool(), "Cannot seed a learned word");
        }
        require(preferenceCount() == 0, "A selection queued before the pause was learned on resume");
        config_.learn_from_input = false;
        configure();
        type("shijie");
        const auto promoted = [&] { return !candidates_.empty() && candidates_.first().second == "视界"; };
        await(promoted, "Pause hid an existing learned word");
        service("Shutdown");
        await([] { return !registered(kService); }, "Could not stop the test service");
        key(FcitxKey_space);
        expectCommit("视界");
        key(FcitxKey_BackSpace);
        key(FcitxKey_BackSpace);
        type("shijie");
        await(promoted, "Backspace penalized a learned word while paused");
        key(FcitxKey_2);
        await([&] { return !committed_.isEmpty(); }, "Cannot choose an alternative while paused");
        committed_.clear();
        for (int n = 0; n < 2; ++n) {
            type("keyi");
            key(FcitxKey_Return);
            expectCommit("keyi");
        }
        type("keyi");
        await([&] { return !candidates_.empty() && candidates_.first().second == "可以"; },
              "Paused raw commits changed in-memory preferences");
        key(FcitxKey_Escape);
        type("git ");
        expectCommit("git ");
        type("nihao ");
        expectCommit("你好");
        context("Reset");
        context("DestroyIC");
        stopPopup();
        controller("Exit");
        await([] { return !registered(kFcitx); }, "Fcitx did not exit");
        require(!registered(kService), "Paused input sent learning requests to the service");
        require(preferenceCount() == 0, "Paused input changed stored preferences");
        require(readHistory() == baseline, "Paused input changed libime history");
    }
};

} // namespace modernime::test

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        modernime::test::require(argc == 2, "Missing candidate UI path");
        modernime::test::TestClient client;
        client.run(QString::fromLocal8Bit(argv[1]));
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
