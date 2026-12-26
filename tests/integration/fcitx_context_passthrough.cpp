#include "fcitx_context_client.h"

#include <string>

namespace modernime::test {

void FcitxContextClient::checkAssignments() {
    const auto saved = config_;
    config_.learn_from_input = false;
    configure();
    for (const auto *name : {"x", "k", "name", "mode", "key"}) {
        context("Reset");
        type(name);
        key(FcitxKey_equal);
        expectSingleCommit(QString::fromLatin1(name) + "=");
        direct("nihao ");
    }
    const auto page = [&](std::string_view input) {
        type(input);
        require(key(FcitxKey_equal), "Paging key was sent to the editor");
        await([&] { return !preedit_.isEmpty() && pageHasPrevious_; }, "Assignment swallowed a page change");
        require(key(FcitxKey_minus), "Cannot page back after an equals sign");
        await([&] { return !pageHasPrevious_; }, "Minus did not return to the first page");
        key(FcitxKey_Escape);
    };
    page("nihao");
    page("zhongwen");
    page("pinyin");
    page("nh");

    config_.input_mode = InputMode::Chinese;
    configure();
    page("x");
    page("name");
    config_.input_mode = InputMode::Auto;
    config_.next_page_hotkey = "equal";
    configure();
    page("x");
    config_.next_page_hotkey = saved.next_page_hotkey;
    config_.minus_equal_page = false;
    configure();
    type("myvariable=");
    expectSingleCommit("myvariable=");
    direct("beijing ");
    config_ = saved;
    configure();
}

void FcitxContextClient::checkMixedCommands() {
    const auto expectChineseRun = [&] {
        type("run");
        await([&] {
            return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run";
        }, "A command affected unrelated pinyin");
        key(FcitxKey_Escape);
    };

    type("run");
    await([&] { return preedit_ == "run" && !candidates_.empty() && candidates_.first().second != "run"; },
          "Missing standalone Chinese reading for run");
    const auto reading = candidates_.first().second;
    key(FcitxKey_space);
    expectSingleCommit(reading);
    context("SetSurroundingText", {"", 0u, 0u});
    type("go run ");
    expectCommit("go run ");
    expectChineseRun();
    type("uv run ");
    expectCommit("uv run ");
    type("flatpak run ");
    expectCommit("flatpak run ");
    type("go mod tidy ");
    expectCommit("go mod tidy ");
    type("fcitx5");
    expectSingleCommit("fcitx5");
    direct(" ");
    type("ftp:");
    expectSingleCommit("ftp:");
    direct("//example.org/a?b=1 ");
    type("mailto:");
    expectSingleCommit("mailto:");
    direct("foo@example.org ");
    type("flatpak run org.");
    expectCommit("flatpak run org.");
    direct("gnome.TextEditor ");
    const auto npm = [&] {
        reportEnd("");
        type("npm ");
        expectSingleCommit("npm ");
    };
    npm();
    reportEnd("npm ");
    context("SetSurroundingTextPosition", {0u, 0u});
    expectChineseRun();
    npm();
    reportEnd("npm ");
    reportEnd("abc ");
    expectChineseRun();
    npm();
    reportEnd("npm ");
    reportEnd("npm ");
    type("run ");
    expectSingleCommit("run ");
    npm();
    capabilities(CapabilityFlag::NoFlag, false);
    reportEnd("npm ");
    capabilities();
    type("run ");
    expectSingleCommit("run ");
    npm();
    capabilities(CapabilityFlag::NoFlag, false);
    reportEnd("abc ");
    capabilities();
    expectChineseRun();
    const auto interrupted = [&] {
        npm();
        context("Reset");
    };
    interrupted();
    reportEnd("npm ");
    type("run ");
    expectSingleCommit("run ");
    context("Reset");
    reportEnd("npm run ");
    type("dev ");
    expectSingleCommit("dev ");
    interrupted();
    reportEnd("abc ");
    expectChineseRun();
    interrupted();
    context("SetSurroundingText", {"npm ", 4u, 0u});
    expectChineseRun();
    interrupted();
    reportEnd("npm ");
    context("SetSurroundingTextPosition", {0u, 0u});
    expectChineseRun();
    interrupted();
    context("Reset");
    reportEnd("npm ");
    expectChineseRun();
    interrupted();
    capabilities(CapabilityFlag::Sensitive);
    capabilities();
    reportEnd("npm ");
    expectChineseRun();
    interrupted();
    context("FocusOut");
    context("FocusIn");
    reportEnd("npm ");
    expectChineseRun();
    interrupted();
    expectChineseRun();
    reportEnd("");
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

void FcitxContextClient::direct(std::string_view text) {
    for (const auto ch : text) {
        if (key(ch)) {
            throw std::runtime_error("Unexpected conversion at [" + std::string(1, ch) + "] while typing " +
                                     std::string(text));
        }
    }
}

void FcitxContextClient::checkClientReset() {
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

void FcitxContextClient::checkInlineCode() {
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    for (const auto sample : {"`v12`", "`./src/*.cpp`", "`arr[0] = {ok: true}`", "`git commit -m 'Fix API'`"}) {
        direct(sample);
        type("nihao ");
        expectCommit("你好");
        context("Reset");
    }

    context("SetSurroundingText", {"命令：", 3u, 3u});
    direct("`v12`");
    context("Reset");
    // A closing delimiter after pasted content must not start a new span.
    context("SetSurroundingText", {"`变量名", 4u, 4u});
    direct("`");
    context("SetSurroundingText", {"`变量名`", 5u, 5u});
    type("nihao ");
    expectCommit("你好");

    // GNOME Text Editor reports Return together with the opening delimiter.
    // As more text arrives, GTK shortens the previous line in the same edit.
    context("Reset");
    context("SetSurroundingText", {"`v12`", 5u, 5u});
    require(!key(FcitxKey_Return), "Return before a code span was intercepted");
    direct("`");
    context("SetSurroundingText", {"v12`\n`", 6u, 6u});
    direct("a");
    context("SetSurroundingText", {"2`\n`a", 5u, 5u});
    direct("rr[0]`");
    context("SetSurroundingText", {"`arr[0]`", 8u, 8u});
    type("nihao ");
    expectCommit("你好");

    context("Reset");
    context("SetSurroundingText", {"你好", 2u, 2u});
    require(!key(FcitxKey_Return), "Return following Chinese text was intercepted");
    direct("`");
    context("SetSurroundingText", {"你好\n`", 4u, 4u});
    direct("v12`");

    // A caret jump to another delimiter is not the pending edit. A report
    // before the next key also overrides any inference from Return.
    context("Reset");
    context("SetSurroundingText", {"上一行\n ", 5u, 5u});
    direct("`");
    context("SetSurroundingText", {"上一行\n `", 6u, 6u});
    direct("a");
    context("SetSurroundingText", {"`b", 2u, 2u});
    type("nihao ");
    expectCommit(" 你好");
    context("Reset");
    context("SetSurroundingText", {"上一行", 3u, 3u});
    require(!key(FcitxKey_Return), "Return before moving to another span was intercepted");
    context("SetSurroundingText", {"`代码", 3u, 3u});
    direct("`");
    context("SetSurroundingText", {"`代码`", 4u, 4u});
    type("nihao ");
    expectCommit("你好");

    // A single-line field can consume Return without inserting anything.
    // The user is closing a pasted span, not starting another one.
    context("Reset");
    context("SetSurroundingText", {"`abc", 4u, 4u});
    require(!key(FcitxKey_Return), "Single-line Return was intercepted");
    direct("`");
    context("SetSurroundingText", {"`abc`", 5u, 5u});
    require(key(FcitxKey_n), "Return without a newline reopened a closed code span");
    type("ihao ");
    expectCommit("你好");

    context("Reset");
    context("SetSurroundingText", {"test", 4u, 4u});
    require(!key(FcitxKey_Return), "Auto-indented Return was intercepted");
    direct("`");
    context("SetSurroundingText", {"test\n    `", 10u, 10u});
    direct("arr[0]`");

    // A delayed space can hide the opening position. The first reply may
    // already show the completed edit with the mouse at the start of the line.
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct(" `abc");
    context("SetSurroundingText", {" `abc", 0u, 0u});
    type("nihao ");
    expectCommit("你好");

    // Cursor moves and selections may arrive without an input context reset.
    for (const auto anchor : {0u, 4u}) {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        direct("`abc");
        context("SetSurroundingText", {"`abc", 4u, 4u});
        context("SetSurroundingText", {"`abc", 0u, anchor});
        type("nihao ");
        expectCommit("你好");
    }

    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("`");
    context("Reset");
    context("SetSurroundingText", {"``", 1u, 1u});
    direct("v12`");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    // A reset during a direct edit must be confirmed at the same caret.
    direct("`npm ");
    context("Reset");
    context("SetSurroundingText", {"`npm ", 5u, 5u});
    direct("run build`");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("`demo");
    context("Reset");
    context("SetSurroundingText", {"other", 5u, 5u});
    type("nihao ");
    expectCommit(" 你好");

    for (const auto move : {FcitxKey_Left, FcitxKey_Return, FcitxKey_Escape, FcitxKey_Tab, FcitxKey_BackSpace}) {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        direct("`");
        require(!key(move), "A navigation key was intercepted inside inline code");
        type("nihao ");
        expectCommit("你好");
    }
    context("Reset");
    direct("`ab");
    key(FcitxKey_BackSpace);
    direct("bc`");
    type("v12 ");
    expectCommit("十二");
    context("Reset");
    direct("`demo ");
    context("FocusOut");
    context("FocusIn");
    type("nihao ");
    expectCommit("你好");
}

void FcitxContextClient::checkGlobsAndSubscripts() {
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("*");
    context("SetSurroundingText", {"", 0u, 0u});
    context("SetSurroundingText", {"*", 1u, 1u});
    direct(".js ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("*");
    context("SetSurroundingText", {"*", 1u, 1u});
    context("SetSurroundingText", {"", 0u, 0u});
    context("SetSurroundingText", {"好", 1u, 1u});
    require(key(FcitxKey_period), "A removed star started a glob");
    expectSingleCommit("。");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("shijie ");
    expectSingleCommit("世界");
    context("SetSurroundingText", {"shijie", 2u, 2u});
    require(!key(FcitxKey_Return), "Return after an inline preedit was intercepted");
    direct("*");
    context("SetSurroundingText", {"世界\n", 3u, 3u});
    context("SetSurroundingText", {"*", 1u, 1u});
    direct(".mjs ");
    const auto afterReturn = [&] {
        context("Reset");
        context("SetSurroundingText", {"世界", 2u, 2u});
        require(!key(FcitxKey_Return), "Return before a glob was intercepted");
        direct("*");
    };
    afterReturn();
    context("SetSurroundingText", {"世界\n", 3u, 3u});
    context("SetSurroundingText", {"*", 1u, 1u});
    direct(".js ");
    afterReturn();
    context("SetSurroundingText", {"世界", 2u, 2u});
    context("SetSurroundingText", {"世界\n*", 4u, 4u});
    direct(".cpp ");
    afterReturn();
    context("SetSurroundingText", {"世界*", 3u, 3u});
    require(key(FcitxKey_period), "Return without a newline started a glob");
    expectSingleCommit("。");
    afterReturn();
    context("SetSurroundingText", {"编辑\n", 3u, 3u});
    context("SetSurroundingText", {"*", 1u, 1u});
    require(key(FcitxKey_period), "Another line inherited the glob");
    expectSingleCommit("。");
    const auto delayedGlob = [&] {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        direct("*.");
        context("Reset");
    };
    delayedGlob();
    context("SetSurroundingText", {"*.", 2u, 2u});
    direct("js ");
    for (const auto &reply : {QVariantList{"-.", 2u, 2u}, QVariantList{"*!", 2u, 2u},
                              QVariantList{"*.", 1u, 1u}, QVariantList{"*.", 2u, 1u},
                              QVariantList{"*.", 0u, 0u}, QVariantList{"*.", 1u, 2u},
                              QVariantList{"*", 1u, 1u}, QVariantList{"*.a", 2u, 2u}}) {
        delayedGlob();
        context("SetSurroundingText", reply);
        type("nihao ");
        expectSingleCommit("你好");
    }
    delayedGlob();
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"*.", 2u, 2u});
    type("nihao ");
    expectSingleCommit("你好");
    context("Reset");
    context("SetSurroundingText", {"查找 ", 3u, 3u});
    direct("*.");
    context("Reset");
    context("SetSurroundingText", {"查找 *.", 5u, 5u});
    direct("js ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("*");
    context("Reset");
    context("SetSurroundingText", {"*", 1u, 1u});
    direct(".cpp ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    context("SetSurroundingText", {"参见 ", 3u, 3u});
    direct("*");
    context("SetSurroundingText", {"参见 *", 4u, 4u});
    context("SetSurroundingText", {"参见 *", 2u, 2u});
    type(".nihao ");
    expectCommit("。你好");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("./data/part-?.log ");
    direct("~/test-?.py ");
    direct("~/src/**/*.cpp ");
    direct("./file*.log ");
    context("Reset");
    context("SetSurroundingText", {"src/**", 6u, 6u});
    direct("/*.js ");
    context("SetSurroundingText", {"", 0u, 0u});
    type("A");
    expectSingleCommit("A");
    direct("rray[0]");
    context("SetSurroundingText", {"Array[0]", 8u, 8u});
    direct("[i] ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("~/src/file*");
    context("Reset");
    context("SetSurroundingText", {"~/src/file*", 11u, 11u});
    direct(".log ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("A");
    expectSingleCommit("A");
    direct("rray[0");
    context("SetSurroundingText", {"Array[0", 7u, 7u});
    direct("]");
    context("SetSurroundingText", {"Array[0", 7u, 7u});
    context("SetSurroundingText", {"Array[0]", 8u, 8u});
    direct(".name ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("shijie ");
    expectSingleCommit("世界");
    context("SetSurroundingText", {"shijie", 2u, 2u});
    require(!key(FcitxKey_Return), "Return before an array was intercepted");
    type("A");
    expectSingleCommit("A");
    context("SetSurroundingText", {"世界\n", 3u, 3u});
    context("SetSurroundingText", {"A", 1u, 1u});
    direct("rray[0");
    context("SetSurroundingText", {"Array[0", 7u, 7u});
    direct("]");
    context("SetSurroundingText", {"Array[0", 7u, 7u});
    context("SetSurroundingText", {"Array[0]", 8u, 8u});
    direct(".next ");
    const auto interrupt = [&] {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        type("A");
        expectSingleCommit("A");
        direct("rray[1");
        context("SetSurroundingText", {"Array[1", 7u, 7u});
        direct("]");
        context("Reset");
    };
    interrupt();
    context("SetSurroundingText", {"Array[1]", 8u, 8u});
    direct("[i] ");
    interrupt();
    context("SetSurroundingText", {"Array[1]", 8u, 8u});
    direct(".field ");
    for (const auto text : {"Other[1]", "Array[1*", "Array[1!"}) {
        interrupt();
        context("SetSurroundingText", {QString::fromLatin1(text), 8u, 8u});
        type(".nihao ");
        expectCommit("。你好");
    }
    context("Reset");
    context("SetSurroundingText", {"请看 ", 3u, 3u});
    direct("*.hpp ");
    for (const bool split : {false, true}) {
        context("Reset");
        context("SetSurroundingText", {"请看", 2u, 2u});
        direct(" *");
        if (split) context("SetSurroundingText", {"请看 ", 3u, 3u});
        context("SetSurroundingText", {"请看 *", 4u, 4u});
        direct(".hpp ");
    }
    context("Reset");
    context("SetSurroundingText", {"支持", 2u, 2u});
    direct(" .");
    context("SetSurroundingText", {"支持 .", 4u, 4u});
    direct("/src/*");
    context("SetSurroundingText", {"支持 ./src/*", 10u, 10u});
    direct(".hpp ");
    capabilities(CapabilityFlag::NoFlag, false);
    context("Reset");
    type("A");
    expectSingleCommit("A");
    direct("rray[1][i].name ");
    direct("*.cpp ");
    capabilities();
    for (const auto &text : {QStringLiteral("参见[附录]"), QStringLiteral("支持 *TCP/IP*")}) {
        context("Reset");
        const auto end = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, end, end});
        type(".nihao ");
        expectCommit("。你好");
    }
    context("Reset");
    context("SetSurroundingText", {"*", 1u, 1u});
    type("T");
    expectSingleCommit("T");
    direct("CP/IP*");
    context("SetSurroundingText", {"*TCP/IP*", 8u, 8u});
    type(".nihao ");
    expectCommit("。你好");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    direct("*");
    type("P");
    expectSingleCommit("P");
    direct("DF*");
    context("SetSurroundingText", {"*PDF*", 5u, 5u});
    type("nihao ");
    expectCommit("你好");
    for (const auto name : {"x", "a", "key"}) {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        type(name);
        key(FcitxKey_bracketleft);
        expectSingleCommit(QString::fromLatin1(name) + "[");
        direct("i]");
        const auto prefix = QString::fromLatin1(name) + "[i]";
        const auto end = static_cast<uint>(prefix.size());
        context("SetSurroundingText", {prefix, end, end});
        direct("[0] ");
    }
    context("SetSurroundingText", {"", 0u, 0u});
    type("arr");
    key(FcitxKey_Return);
    expectSingleCommit("arr");
    context("SetSurroundingText", {"arr", 3u, 3u});
    direct("[0] ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("nihao[");
    expectSingleCommit("你");
    type("nihao]");
    expectSingleCommit("好");
}

void FcitxContextClient::checkPathsAndUrls() {
    context("Reset");
    direct("./build/app ");
    direct("../src/main.cpp ");
    direct("~/src/app ");
    direct("--output=tmp ");
    for (const bool surrounding : {true, false}) {
        capabilities(CapabilityFlag::NoFlag, surrounding);
        for (const auto name : {"src", "etc", "docs", "assets", "tests", "lib", "usr", "bin", "qt", "py", "pictures"}) {
            context("Reset");
            context("SetSurroundingText", {"", 0u, 0u});
            type(name);
            require(key(FcitxKey_slash), "A relative directory did not consume the slash");
            const auto path = QString::fromLatin1(name) + "/";
            expectSingleCommit(path);
            const auto end = static_cast<uint>(path.size());
            context("SetSurroundingText", {path, end, end});
            direct("main.cpp ");
        }
    }
    capabilities();
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("shi/");
    expectSingleCommit("是/");
    context("Reset");
    type("src");
    await([&] { return candidates_.size() >= 2; }, "Missing alternatives for src");
    const auto second = candidates_[1].second;
    key(FcitxKey_Right);
    key(FcitxKey_slash);
    expectSingleCommit(second + "/");
    for (const auto ch : {'/', '.'}) {
        context("Reset");
        type("insta");
        await([&] { return candidates_.size() >= 2 && candidates_[1].second == "install"; },
              "Missing an English completion for insta");
        key(FcitxKey_Right);
        key(ch);
        const auto completed = QString("install") + QChar::fromLatin1(ch);
        expectSingleCommit(completed);
        const auto end = static_cast<uint>(completed.size());
        context("SetSurroundingText", {completed, end, end});
        direct("sh ");
        context("SetSurroundingText", {"", 0u, 0u});
    }

    for (const bool surrounding : {true, false}) {
        capabilities(CapabilityFlag::NoFlag, surrounding);
        for (const auto separator : {FcitxKey_space, FcitxKey_Return, FcitxKey_KP_Enter}) {
            context("SetSurroundingText", {"", 0u, 0u});
            type("nihao ");
            expectCommit("你好");
            if (surrounding && separator == FcitxKey_space) {
                require(key(separator), "A queued separator used a different channel from the word");
                expectSingleCommit(" ");
            } else {
                require(!key(separator), "A word boundary was not passed through");
            }
            direct("./src/main.cpp ");
            type("nihao ");
            expectCommit("你好");
            require(key(FcitxKey_period), "A period after Chinese started a file path");
            expectCommit("。");
        }
        const auto chinese = [&] {
            context("Reset");
            context("SetSurroundingText", {"", 0u, 0u});
            type("nihao ");
            expectCommit("你好");
        };
        if (surrounding) {
            chinese();
            context("SetSurroundingText", {"你好", 2u, 0u});
            direct("./src/main.cpp ");
        }
        for (const auto command : {FcitxKey_a, FcitxKey_x, FcitxKey_z, FcitxKey_BackSpace}) {
            chinese();
            require(!key(command, KeyState::Ctrl), "The input method intercepted an editor shortcut");
            require(!key(FcitxKey_period), qPrintable(QString("Previous sentence persisted after Ctrl+%1, surrounding=%2")
                                                        .arg(static_cast<int>(command)).arg(surrounding)));
            direct("/src/main.cpp ");
        }
        for (const auto deletion : {FcitxKey_BackSpace, FcitxKey_Delete}) {
            chinese();
            key(FcitxKey_a, KeyState::Ctrl);
            require(!key(deletion), "The input method swallowed a selection deletion");
            direct("../src/main.cpp ");
        }
        chinese();
        key(FcitxKey_Home);
        direct("~/src/main.cpp ");
        chinese();
        key(FcitxKey_BackSpace);
        key(FcitxKey_BackSpace);
        direct("./main.cpp ");
        chinese();
        key(FcitxKey_BackSpace);
        key(FcitxKey_period);
        expectCommit("。");
        chinese();
        key(FcitxKey_s, KeyState::Ctrl);
        key(FcitxKey_period);
        expectCommit("。");
    }
    capabilities();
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

} // namespace modernime::test
