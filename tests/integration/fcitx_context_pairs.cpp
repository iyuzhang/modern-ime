#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::reportEnd(const QString &text) {
    const auto cursor = static_cast<uint>(text.toUcs4().size());
    context("SetSurroundingText", {text, cursor, cursor});
}

void FcitxContextClient::checkDelayedArguments() {
    const auto arguments = [&](bool confirmed = false) {
        context("Reset");
        reportEnd("");
        type("printf(\"hello\"");
        expectCommit("printf(\"hello\"");
        reportEnd("printf(\"hello\"");
        key(FcitxKey_comma);
        expectSingleCommit(",");
        if (confirmed) reportEnd("printf(\"hello\",");
        capabilities(CapabilityFlag::NoFlag, false);
        direct("42");
    };
    const auto delayedArguments = [&] {
        arguments();
        context("Reset");
        capabilities();
    };
    delayedArguments();
    key(FcitxKey_parenright);
    expectCommit(")");
    delayedArguments();
    reportEnd("printf(\"hello\",42");
    key(FcitxKey_parenright);
    expectCommit(")");
    for (const auto *changed : {"other(\"hello\"", "printf(\"hello\",49", "printf(\"hello\",42 "}) {
        delayedArguments();
        reportEnd(changed);
        key(FcitxKey_parenright);
        expectCommit("）");
    }
    delayedArguments();
    context("FocusOut");
    context("FocusIn");
    key(FcitxKey_parenright);
    expectCommit("）");

    for (const bool delimiterReported : {false, true}) {
        for (const bool beforeReset : {false, true}) {
            arguments(delimiterReported);
            if (beforeReset) reportEnd("printf(\"hello\",42");
            context("Reset");
            if (!beforeReset) reportEnd("printf(\"hello\",42");
            capabilities();
            key(FcitxKey_parenright);
            expectCommit(")");
        }
    }
    for (const bool extend : {false, true}) {
        arguments();
        direct(extend ? "12345" : "1234");
        context("Reset");
        capabilities();
        reportEnd(extend ? "printf(\"hello\",4212345" : "printf(\"hello\",421234");
        key(FcitxKey_parenright, KeyState::Shift);
        expectCommit(extend ? "）" : ")");
    }
    arguments();
    context("Reset");
    reportEnd("printf(\"hello\"");
    capabilities();
    key(FcitxKey_parenright);
    expectCommit("）");
    reportEnd("");
}

void FcitxContextClient::checkInterruptedPairs() {
    const auto open = [&] {
        context("Reset");
        reportEnd("");
        type("main(");
        expectSingleCommit("main(");
        capabilities(CapabilityFlag::NoFlag, false);
        capabilities();
        context("Reset");
    };
    open();
    reportEnd("main(");
    key(FcitxKey_parenright);
    expectCommit(")");
    open();
    reportEnd("main(");
    type("\"hello\")");
    expectCommit("\"hello\")");
    open();
    reportEnd("main(");
    require(key(FcitxKey_n), "A confirmed pair swallowed pinyin");
    key(FcitxKey_Escape);
    open();
    context("SetSurroundingText", {"main(", 5u, 4u});
    key(FcitxKey_parenright);
    expectCommit("）");
    for (const auto *changed : {"", "test(", "main()", " main("}) {
        open();
        reportEnd(changed);
        key(FcitxKey_parenright);
        expectCommit("）");
    }
    open();
    context("Reset");
    reportEnd("main(");
    key(FcitxKey_parenright);
    expectCommit("）");
    for (const auto field : {CapabilityFlag::Url, CapabilityFlag::Email, CapabilityFlag::Number}) {
        open();
        capabilities(field);
        capabilities();
        reportEnd("main(");
        key(FcitxKey_parenright);
        expectCommit("）");
    }
    open();
    capabilities(CapabilityFlag::Password);
    capabilities();
    reportEnd("main(");
    key(FcitxKey_parenright);
    expectCommit("）");
    open();
    reportEnd("main(");
    reportEnd("else(");
    key(FcitxKey_parenright);
    expectCommit("）");
    open();
    QThread::msleep(550);
    reportEnd("main(");
    key(FcitxKey_parenright);
    expectCommit("）");
    reportEnd("");
}

void FcitxContextClient::checkSplitPairUpdates() {
    const auto open = [&] {
        context("Reset");
        reportEnd("");
        type("main(");
        expectSingleCommit("main(");
    };
    open();
    context("Reset");
    context("SetSurroundingText", {"main(", 0u, 0u});
    context("SetSurroundingTextPosition", {5u, 5u});
    key(FcitxKey_parenright);
    expectCommit(")");
    open();
    context("SetSurroundingText", {"main(", 5u, 4u});
    context("Reset");
    context("SetSurroundingTextPosition", {5u, 5u});
    key(FcitxKey_parenright);
    expectCommit("）");
    open();
    reportEnd("main(");
    context("Reset");
    reportEnd("main(");
    key(FcitxKey_parenright);
    expectCommit("）");
    context("Reset");
    reportEnd("abc 1234567890123456 ");
    type("main(");
    expectSingleCommit("main(");
    context("Reset");
    reportEnd("中 1234567890123456 main(");
    key(FcitxKey_parenright);
    expectCommit("）");
    context("Reset");
    reportEnd("");
    type("printf(");
    expectSingleCommit("printf(");
    capabilities(CapabilityFlag::NoFlag, false);
    key(FcitxKey_quotedbl);
    expectSingleCommit("\"");
    context("Reset");
    reportEnd("printf(\"");
    capabilities();
    type("hello\",");
    expectCommit("hello\",");
    context("Reset");
    reportEnd("");
    type("printf(");
    expectSingleCommit("printf(");
    context("SetSurroundingText", {"printf(", 6u, 6u});
    key(FcitxKey_quotedbl);
    expectSingleCommit("\"");
    context("SetSurroundingTextPosition", {7u, 7u});
    context("Reset");
    reportEnd("printf(\"");
    type("hello\")");
    expectCommit("hello\")");
    context("Reset");
    reportEnd("");
    type("printf(\"");
    expectCommit("printf(\"");
    reportEnd("printf(\"");
    type("hello\"");
    expectSingleCommit("hello\"");
    context("SetSurroundingText", {"printf(\"hello\"", 8u, 8u});
    context("Reset");
    context("SetSurroundingTextPosition", {14u, 14u});
    type(",)");
    expectCommit(",)");
    context("Reset");
    reportEnd("");
    type("nihao(");
    expectSingleCommit("你好（");
    context("SetSurroundingText", {"nihao", 3u, 3u});
    reportEnd("");
    context("Reset");
    reportEnd("你好（");
    type("hello)");
    expectSingleCommit("hello）");
    reportEnd("上文\n");
    type("shijie\"");
    expectSingleCommit("世界“");
    context("SetSurroundingText", {"shijie", 3u, 3u});
    reportEnd("上文\n");
    context("Reset");
    reportEnd("世界“");
    type("hello\"");
    expectSingleCommit("hello”");
    reportEnd("");
    type("\"");
    expectSingleCommit("“");
    reportEnd("“");
    type("hello\"");
    expectSingleCommit("hello”");
    capabilities(CapabilityFlag::NoFlag, false);
    reportEnd("“hello");
    capabilities();
    key(FcitxKey_quotedbl);
    expectSingleCommit("“");
    context("Reset");
    reportEnd("");
}

} // namespace modernime::test
