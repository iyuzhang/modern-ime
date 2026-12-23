#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkConsecutiveCommits() {
    const auto start = [&] {
        context("Reset");
        context("SetSurroundingText", {"上。", 1u, 1u});
        type("shao ");
        expectSingleCommit("少");
        type("(");
        expectSingleCommit("（");
    };
    const auto finish = [&](const QString &text, uint cursor, uint anchor, const QString &expected) {
        type("git");
        context("SetSurroundingText", {text, cursor, anchor});
        type("gui ");
        expectSingleCommit(expected);
    };

    start();
    type("nihao ");
    expectSingleCommit("你好");
    type("git");
    context("SetSurroundingText", {"上少。", 2u, 2u});
    context("SetSurroundingText", {"上少（。", 3u, 3u});
    type("gui");
    context("SetSurroundingText", {"上少（你好。", 5u, 5u});
    type(" ");
    expectSingleCommit(" gitgui ");

    start();
    type("nihao ");
    expectSingleCommit("你好");
    finish("上少（你好。", 5, 5, " gitgui ");
    start();
    context("SetSurroundingText", {"上少。", 2u, 2u});
    type("nihao ");
    expectSingleCommit("你好");
    finish("上少（你好。", 5, 5, " gitgui ");
    for (const auto &text : {"上少（你们。", "上少。你好。", "上多（你好。", "上少（你。",
                             "上少（你好你。", "下少（你好。", "上少（你好！", "上你好。"}) {
        start();
        type("nihao ");
        expectSingleCommit("你好");
        const auto cursor = static_cast<uint>(QString::fromUtf8(text).size() - 1);
        finish(text, cursor, cursor, "gitgui ");
    }
    start();
    type("nihao ");
    expectSingleCommit("你好");
    finish("上少（你好。", 4, 4, "gitgui ");
    start();
    type("nihao ");
    expectSingleCommit("你好");
    finish("上少（你好。", 5, 4, "gitgui ");
    start();
    type("nihao ");
    expectSingleCommit("你好");
    context("FocusOut");
    context("FocusIn");
    finish("上少（你好。", 5, 5, "gitgui ");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
}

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

void FcitxContextClient::checkResetBeforeEcho() {
    const auto start = [&] {
        context("SetSurroundingText", {"你好，", 3u, 3u});
        type("shijie ");
        expectSingleCommit("世界");
        context("Reset");
    };
    start();
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    key(FcitxKey_period);
    expectSingleCommit("。");
    start();
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    key(FcitxKey_3);
    expectSingleCommit(" 3");
    start();
    context("SetSurroundingText", {"你好，shijie", 9u, 9u});
    direct(".");
    start();
    context("SetSurroundingText", {"你好，shixie", 5u, 5u});
    direct(".");
    start();
    context("Reset");
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    direct(".");
    start();
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    direct(".");
    start();
    capabilities(CapabilityFlag::Sensitive);
    capabilities();
    context("SetSurroundingText", {"你好，shijie", 5u, 5u});
    direct(".");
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

void FcitxContextClient::checkDigitEdits() {
    const auto start = [&] {
        context("Reset");
        context("SetSurroundingText", {"世界", 2u, 2u});
        key(FcitxKey_3);
        expectSingleCommit(" 3");
    };
    for (const auto &suffix : {"2:30", "23.45", "23,456", "92.168.0.1", ",000.25"}) {
        start();
        direct(suffix);
        context("SetSurroundingText", {"", 0u, 0u});
    }
    for (const auto &suffix : {".14", ":10", ",000"}) {
        start();
        context("SetSurroundingText", {"世界 3", 2u, 2u});
        direct(suffix);
        context("SetSurroundingText", {"", 0u, 0u});
        start();
        context("SetSurroundingText", {"世界 3", 4u, 4u});
        capabilities(CapabilityFlag::NoFlag, false);
        direct(suffix);
        capabilities();
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        type("shijie ");
        expectSingleCommit("世界");
        context("SetSurroundingText", {"shijie", 2u, 2u});
        key(FcitxKey_3);
        expectSingleCommit(" 3");
        context("SetSurroundingText", {"shijie", 2u, 2u});
        direct(suffix);
        context("SetSurroundingText", {"", 0u, 0u});
    }
    start();
    context("SetSurroundingText", {"世界 3", 4u, 4u});
    context("SetSurroundingTextPosition", {2u, 2u});
    key(FcitxKey_period);
    expectSingleCommit("。");
    for (const auto &changed : {"全新", "外界"}) {
        start();
        context("SetSurroundingText", {changed, 2u, 2u});
        key(FcitxKey_period);
        expectSingleCommit("。");
        start();
        context("Reset");
        context("SetSurroundingText", {changed, 2u, 2u});
        key(FcitxKey_period);
        expectSingleCommit("。");
        start();
        context("Reset");
        context("SetSurroundingText", {changed, 2u, 2u});
        key(FcitxKey_0);
        expectSingleCommit(" 0");
    }
    start();
    context("Reset");
    context("SetSurroundingText", {"世界", 2u, 0u});
    context("SetSurroundingTextPosition", {2u, 2u});
    key(FcitxKey_period);
    expectSingleCommit("。");
    for (const auto &separator : {".", ",", ":"}) {
        start();
        context("SetSurroundingText", {"世界 3", 4u, 4u});
        direct(separator);
        context("SetSurroundingText", {QStringLiteral("世界 3") + separator, 5u, 5u});
        context("SetSurroundingTextPosition", {2u, 2u});
        key(FcitxKey_period);
        expectSingleCommit("。");
    }
    start();
    direct(".");
    context("Reset");
    context("SetSurroundingText", {"世界", 2u, 2u});
    direct("14");
    start();
    type("n");
    context("SetSurroundingText", {"世界", 2u, 2u});
    context("SetSurroundingText", {"世界 3", 4u, 4u});
    type("ian ");
    expectSingleCommit(" 年");
    context("SetSurroundingText", {"", 0u, 0u});
}

} // namespace modernime::test
