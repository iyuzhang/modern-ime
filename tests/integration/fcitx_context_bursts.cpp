#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkDelayedLiteralCommit() {
    const auto report = [&](const QString &text) {
        const auto caret = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, caret, caret});
    };
    const auto start = [&] {
        report("中 ");
        type("helloW");
        expectSingleCommit("helloW");
        capabilities(CapabilityFlag::NoFlag, false);
    };
    const auto resume = [&](const QString &echo) {
        report(echo);
        capabilities();
    };
    const auto expectFresh = [&] {
        require(key(FcitxKey_n), "An unrelated update reused delayed keystrokes");
        key(FcitxKey_Escape);
    };
    const auto combined = [&](const QString &echo, uint cursor = 8u, uint anchor = 8u) {
        start();
        resume("中 hello");
        direct("o");
        context("Reset");
        context("SetSurroundingText", {echo, cursor, anchor});
    };
    combined("中 helloWo");
    direct("r");
    context("Reset");
    context("SetSurroundingTextPosition", {9u, 9u});
    direct("ld ");
    combined("中 helloWo");
    context("SetSurroundingTextPosition", {9u, 9u});
    direct("rld ");
    for (const auto &changed : {"中 helloWn", "中 helloWo ", "中 hellowo", "中 helloXo", "尾 helloWo"}) {
        combined(changed);
        expectFresh();
    }
    combined("中 helloWo", 8u, 9u);
    expectFresh();
    combined("中 helloWo", 7u, 7u);
    expectFresh();
    combined("中 helloWo");
    key(FcitxKey_Left);
    expectFresh();
    start();
    resume("中 hell");
    direct("or");
    context("Reset");
    report("中 helloW");
    direct("ld ");
    start();
    direct("o");
    resume("中 hello");
    direct("rl");
    context("Reset");
    report("中 helloWo");
    direct("d ");
    const auto delayedTail = [&](const QString &preedit, size_t earlyKeys = 1, bool expire = false) {
        constexpr std::string_view tail = "orl";
        start();
        resume(preedit);
        direct(tail.substr(0, earlyKeys));
        context("Reset");
        report("中 helloW");
        direct(tail.substr(earlyKeys));
        if (expire) QThread::msleep(600);
        context("Reset");
    };
    for (const auto &preedit : {"中 hell", "中 hello"}) {
        for (size_t earlyKeys : {1u, 2u}) {
            delayedTail(preedit, earlyKeys);
            report("中 helloWo");
            direct("d ");
        }
    }
    for (const auto &changed : {"中 helloW", "中 helloWx", "尾 helloWo", "中 helloWo "}) {
        delayedTail("中 hello");
        report(changed);
        expectFresh();
    }
    delayedTail("中 hello");
    context("SetSurroundingText", {"中 helloWo", 9u, 8u});
    expectFresh();
    delayedTail("中 hell");
    context("SetSurroundingText", {"中 helloWo", 9u, 8u});
    report("中 helloWo");
    expectFresh();
    delayedTail("中 hell");
    context("FocusOut");
    context("FocusIn");
    report("中 helloWo");
    expectFresh();
    delayedTail("中 hello");
    capabilities(CapabilityFlag::Sensitive);
    capabilities();
    report("中 helloWo");
    expectFresh();
    delayedTail("中 hello");
    report("中 helloWo");
    direct("d");
    context("Reset");
    report("中 helloWor");
    expectFresh();
    delayedTail("中 hello", 2, true);
    report("中 helloWo");
    expectFresh();
    for (const auto &changed : {"中 hello", "中 helloX", "中 otherWo", "中 helloWx", "中 helloWo ", "尾 helloW"}) {
        start();
        resume("中 hel");
        direct("orl");
        context("Reset");
        report(changed);
        expectFresh();
    }
    start();
    resume("中 helloW");
    direct("orl");
    context("Reset");
    report("中 helloWo");
    expectFresh();
    start();
    resume("中 hello");
    direct("orl");
    key(FcitxKey_BackSpace);
    context("Reset");
    report("中 helloW");
    expectFresh();
    start();
    resume("中 hell");
    direct("or");
    context("Reset");
    context("FocusOut");
    context("FocusIn");
    report("中 helloW");
    expectFresh();
    start();
    resume("中 hello");
    direct("or");
    context("Reset");
    context("SetSurroundingText", {"中 helloW", 8u, 7u});
    expectFresh();
    start();
    resume("中 hello");
    direct("orl");
    context("Reset");
    report("中 helloWo");
    direct("d");
    context("Reset");
    report("中 helloWo");
    expectFresh();
    start();
    resume("中 hello");
    direct("orlds");
    context("Reset");
    report("中 helloW");
    expectFresh();
    start();
    resume("中 hello");
    direct("or");
    QThread::msleep(600);
    context("Reset");
    report("中 helloW");
    expectFresh();
    for (const auto privacy : {CapabilityFlag::Sensitive, CapabilityFlag::Password}) {
        start();
        resume("中 hel");
        direct("orl");
        context("Reset");
        capabilities(privacy);
        capabilities();
        report("中 helloWo");
        expectFresh();
    }
    start();
    resume("中 hello");
    direct("or");
    key(FcitxKey_Left);
    context("Reset");
    report("中 helloW");
    expectFresh();
    report("");
}

void FcitxContextClient::checkOrderedLiterals() {
    const auto start = [&](const QString &text) {
        context("Reset");
        const auto end = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, end, end});
    };
    // GTK and Qt can replay an unhandled key only after the next commit.
    // Withhold their document updates until the entire burst has arrived.
    context("DestroyIC");
    connectToFcitx();
    capabilities(CapabilityFlag::KeyEventOrderFix);
    // Qt can omit the initial empty-field report, then acknowledge only the first word.
    type("yong ");
    expectSingleCommit("用");
    context("SetSurroundingText", {"用", 1u, 1u});
    require(key(FcitxKey_space), "A late first document report lost the queued space");
    type("G");
    expectCommit(" G");

    start("");
    type("nihao ");
    expectSingleCommit("你好");
    context("SetSurroundingText", {"你好", 2u, 2u});
    require(key(FcitxKey_space), "A confirmed word left an explicit space behind the next commit");
    expectSingleCommit(" ");
    type("G");
    expectSingleCommit("G");
    // The space and initial letter can arrive together, after the token has started.
    context("SetSurroundingText", {"你好 G", 4u, 4u});
    type("PU?");
    expectCommit("PU？");

    start("");
    type("xiufu  `");
    expectCommit("修复 `");
    context("SetSurroundingText", {"修复", 2u, 2u});
    type("b");
    context("SetSurroundingText", {"修复 ", 3u, 3u});
    type("ug`!");
    expectCommit("bug`！");
    start("你好");
    type("(OK)");
    expectCommit("（OK）");
    start("你好");
    type("(12.5)");
    expectCommit("（12.5）");
    start("你好");
    type("\"API\"");
    expectCommit("“API”");
    start("请看");
    type("P");
    expectSingleCommit(" P");
    context("SetSurroundingText", {"请看 P", 4u, 4u});
    type("DF?");
    expectCommit("DF？");

    // The same client must still receive ordinary editing keys and shortcuts.
    start("hello ");
    type("A");
    expectSingleCommit("A");
    direct("rray[1][i]");
    start("");
    type("`x");
    expectCommit("`x");
    require(!key(FcitxKey_c, KeyState::Ctrl), "Inline code intercepted a shortcut");
    type("nihao ");
    expectSingleCommit("你好");
    start("");
    capabilities(CapabilityFlag::KeyEventOrderFix, false);
    direct("`v12`");
    capabilities();
    start("");
}

} // namespace modernime::test
