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

} // namespace modernime::test
