#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkInlineCommitEcho() {
    const auto echo = [&](const QString &text, uint cursor, uint anchor) {
        context("SetSurroundingText", {"", 0u, 0u});
        type("nihao ");
        expectSingleCommit("你好");
        context("SetSurroundingText", {text, cursor, anchor});
    };
    echo("nihao", 2, 2);
    require(key(FcitxKey_3), "A confirmed inline preedit hid the preceding Chinese commit");
    expectSingleCommit(" 3");
    direct("14");
    const auto digitEcho = [&](const QString &text, uint cursor, const QString &expected) {
        echo("nihao", 2, 2);
        key(FcitxKey_3);
        expectSingleCommit(" 3");
        context("SetSurroundingText", {"nihao", 2u, 2u});
        type("n");
        context("SetSurroundingText", {text, cursor, cursor});
        type("ian ");
        expectSingleCommit(expected);
    };
    digitEcho("你好 3", 4, " 年");
    digitEcho("你好 7", 4, "年");
    digitEcho("你好 33", 5, "年");
    digitEcho("你好a3", 4, "年");
    const auto delayedDigit = [&](const QString &text, uint cursor, bool pauseReporting, const QString &expected) {
        echo("你好", 2, 2);
        key(FcitxKey_3);
        expectSingleCommit(" 3");
        if (pauseReporting) capabilities(CapabilityFlag::NoFlag, false);
        type("n");
        context("SetSurroundingText", {text, cursor, cursor});
        if (pauseReporting) capabilities();
        type("ian ");
        expectSingleCommit(expected);
    };
    delayedDigit("你好 3", 4, true, " 年");
    delayedDigit("你好 3", 4, false, " 年");
    delayedDigit("你好 7", 4, true, "年");
    delayedDigit("你好 3 ", 5, true, "年");
    delayedDigit("你好 3", 2, true, "年");
    echo("nihao", 2, 2);
    direct(" 3");
    echo("nihao", 3, 3);
    direct("3");
    echo("nihao", 2, 1);
    direct("3");
    echo("nikey", 2, 2);
    direct("3");
    echo("nihao", 2, 2);
    capabilities(CapabilityFlag::Number);
    direct("3");
    capabilities();
    echo("nihao", 2, 2);
    require(key(FcitxKey_comma), "A previous inline preedit forced ASCII punctuation");
    expectSingleCommit("，");
    context("SetSurroundingText", {"你好，", 3u, 3u});
    type("shijie ");
    expectSingleCommit("世界");
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    key(FcitxKey_period);
    expectSingleCommit("。");

    echo("nihao", 2, 2);
    type("g");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("it ");
    expectSingleCommit(" git ");

    context("SetSurroundingText", {"git status ", 11u, 11u});
    type("n");
    context("SetSurroundingText", {"", 0u, 0u});
    type("ihao ");
    expectSingleCommit("你好");
    context("SetSurroundingText", {"nihao", 2u, 2u});
    type("g");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("it ");
    expectSingleCommit(" git ");

    context("SetSurroundingText", {"nihao", 2u, 2u});
    type("s");
    context("SetSurroundingText", {"你好，", 3u, 3u});
    type("hijie ");
    expectSingleCommit("世界");
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    key(FcitxKey_period);
    expectSingleCommit("。");

    context("SetSurroundingText", {"你好世界", 4u, 4u});
    type("z");
    context("SetSurroundingText", {"你好世界", 2u, 2u});
    type("hongguo ");
    expectSingleCommit("中国");
    context("SetSurroundingText", {"你好zhongguo", 4u, 4u});
    key(FcitxKey_comma);
    expectSingleCommit("，");

    context("SetSurroundingText", {"你", 1u, 1u});
    type("shijie ");
    expectSingleCommit("世界");
    context("SetSurroundingText", {"你shijie好", 3u, 3u});
    key(FcitxKey_comma);
    expectSingleCommit("，");

    context("SetSurroundingText", {"你", 1u, 1u});
    type("nihao ");
    expectSingleCommit("你好");
    context("SetSurroundingText", {"xnihao", 3u, 3u});
    require(!key(FcitxKey_comma), "A different insertion offset matched an echoed preedit");

    context("SetSurroundingText", {"git status\n", 11u, 11u});
    type("nihao ");
    expectSingleCommit("你好");
    context("SetSurroundingText", {"nihao", 2u, 2u});
    type("g");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("it ");
    expectSingleCommit(" git ");

    echo("nikey", 2, 2);
    require(!key(FcitxKey_comma), "Unrelated ASCII text was treated as an echoed preedit");
    echo("nihao", 3, 3);
    require(!key(FcitxKey_comma), "A moved cursor kept the previous commit");
    for (const auto reset : {FcitxKey_Left, FcitxKey_BackSpace, FcitxKey_Home, FcitxKey_Delete}) {
        echo("nihao", 2, 2);
        key(reset);
        require(!key(FcitxKey_comma), "A cursor edit retained a stale preedit");
    }
    echo("nihao", 2, 2);
    context("SetSurroundingText", {"nx", 2u, 2u});
    require(!key(FcitxKey_comma), "A new surrounding text did not clear an echoed preedit");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkDigitReset() {
    const auto start = [&] {
        context("SetSurroundingText", {"", 0u, 0u});
        type("shijie ");
        expectSingleCommit("世界");
    };
    const auto interrupted = [&] {
        start();
        context("SetSurroundingText", {"shijie", 2u, 2u});
        key(FcitxKey_3);
        expectSingleCommit(" 3");
        capabilities(CapabilityFlag::NoFlag, false);
        context("Reset");
        context("SetSurroundingText", {"世界", 2u, 2u});
        capabilities();
    };
    for (const auto &suffix : {".14", ":10", ",000"}) {
        interrupted();
        direct(suffix);
    }
    interrupted();
    context("SetSurroundingText", {"新世界", 3u, 3u});
    key(FcitxKey_period);
    expectSingleCommit("。");
    interrupted();
    direct("0");
    context("Reset");
    context("SetSurroundingText", {"世界 30", 5u, 5u});
    type("nian ");
    expectSingleCommit(" 年");
    interrupted();
    context("SetSurroundingText", {"新世界", 3u, 3u});
    key(FcitxKey_0);
    expectSingleCommit(" 0");
    interrupted();
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"世界", 2u, 2u});
    key(FcitxKey_0);
    expectSingleCommit(" 0");

    start();
    context("SetSurroundingText", {"shiji", 2u, 2u});
    context("SetSurroundingText", {"shijie", 6u, 6u});
    key(FcitxKey_3);
    expectSingleCommit(" 3");
    for (const auto &prefix : {"shijX", "shij", "shiji ", "shijie"}) {
        start();
        context("SetSurroundingText", {prefix, 2u, 2u});
        context("SetSurroundingText", {"shijie", 6u, 6u});
        direct("3");
    }
    start();
    context("SetSurroundingText", {"shiji", 2u, 2u});
    context("SetSurroundingText", {"shijie", 5u, 5u});
    direct("3");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkSmartPairs() {
    context("Reset");
    type("nihao(hello)");
    expectCommit("你好（hello）");
    type("nihao\"hello\"");
    expectCommit("你好“hello”");
    type("nihao(\"hello\")");
    expectCommit("你好（“hello”）");
    type("main()");
    expectCommit("main()");
    type("printf(\"hello\")");
    expectCommit("printf(\"hello\")");
    type("hello(nihao,shijie)");
    expectCommit("hello(你好，世界)");
    type("\"hello\"\"nihao\"");
    expectCommit("“hello”“你好”");
    key(FcitxKey_quotedbl);
    expectCommit("“");
    context("FocusOut");
    context("FocusIn");
    type("\"\"");
    expectCommit("“”");
    key(FcitxKey_quotedbl);
    expectCommit("“");
    require(!key(FcitxKey_z, KeyState::Ctrl), "The engine intercepted undo");
    type("\"nihao\"");
    expectCommit("“你好”");
    type("nihao(");
    expectCommit("你好（");
    context("SetSurroundingText", {"你好（", 3u, 3u});
    type("helloW");
    expectCommit("helloW");
    context("SetSurroundingText", {"你好（helloW", 9u, 9u});
    direct("o");
    context("Reset");
    context("SetSurroundingText", {"你好（helloWo", 10u, 10u});
    direct("rld");
    key(FcitxKey_parenright);
    expectCommit("）");
    context("SetSurroundingText", {"", 0u, 0u});
    for (const auto move : {FcitxKey_Home, FcitxKey_Left, FcitxKey_BackSpace, FcitxKey_Delete, FcitxKey_Return}) {
        type("main(");
        expectCommit("main(");
        key(move);
        key(FcitxKey_quotedbl);
        expectCommit("“");
        key(FcitxKey_Escape);
    }
    type("main(");
    expectCommit("main(");
    context("FocusOut");
    context("FocusIn");
    type("\"nihao\"");
    expectCommit("“你好”");
    type("main(");
    expectCommit("main(");
    config_.punctuation_mode = PunctuationMode::English;
    configure();
    require(!key(FcitxKey_quotedbl), "An explicit ASCII quote was remapped");
    config_.punctuation_mode = PunctuationMode::Smart;
    configure();
    type("\"nihao\"");
    expectCommit("“你好”");
}

void FcitxContextClient::checkDirectPairEdits() {
    const auto report = [&](const QString &text) {
        const auto cursor = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, cursor, cursor});
    };
    const auto start = [&](const char *prefix) {
        context("Reset");
        report("");
        type(prefix);
        expectCommit(prefix);
        report(prefix);
    };
    const auto numericArgument = [&](const char *prefix, std::string_view keys) {
        start(prefix);
        auto text = QString::fromLatin1(prefix);
        for (const char ch : keys) {
            require(!key(ch), "A numeric argument was intercepted");
            text.append(QLatin1Char(ch));
            context("Reset");
            report(text);
        }
    };
    numericArgument("hello(", "3.14");
    key(FcitxKey_parenright);
    expectCommit(")");
    numericArgument("printf(\"hello\",", " 42");
    key(FcitxKey_parenright);
    expectCommit(")");
    numericArgument("hello(", "3");
    require(key(FcitxKey_n), "A numeric argument forced code passthrough");
    key(FcitxKey_Escape);

    for (const auto *edit : {"hello(!", "hello(34"}) {
        start("hello(");
        direct("3");
        context("Reset");
        report(edit);
        key(FcitxKey_parenright);
        expectCommit("）");
    }
    numericArgument("hello(", "3");
    report("hello(4");
    key(FcitxKey_parenright);
    expectCommit("）");
    numericArgument("hello(", "3");
    capabilities(CapabilityFlag::Sensitive);
    capabilities();
    key(FcitxKey_parenright);
    expectCommit("）");
    report("");
}

void FcitxContextClient::checkTerminalPunctuation() {
    context("DestroyIC");
    for (const auto *program : {"xfce4-terminal", "org.gnome.Terminal"}) {
        connectToFcitx(program);
        capabilities(CapabilityFlag::NoFlag, false);
        type("zhongwen ");
        expectCommit("中文");
        require(!key(FcitxKey_comma), "An unmarked terminal pane received Chinese punctuation");
        type("nihao,");
        expectSingleCommit("你好,");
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
    }
    connectToFcitx();
}

} // namespace modernime::test
