#include "fcitx_context_client.h"

namespace modernime::test {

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
