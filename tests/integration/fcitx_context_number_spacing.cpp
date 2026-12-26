#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkDelayedNumber() {
    const auto number = [&](std::string_view keys, const QString &inserted, const QString &expected) {
        context("Reset");
        context("SetSurroundingText", {"🙂 。", 2u, 2u});
        direct(keys);
        type("n");
        const auto cursor = static_cast<uint>(inserted.size()) + 2;
        context("SetSurroundingText", {"🙂 " + inserted + "。", cursor, cursor});
        type("ian ");
        expectSingleCommit(expected);
    };
    number("3", "3", " 年");
    number("2026", "2026", " 年");
    number("3", "7", "年");
    number("3", "33", "年");
    number("3", "v", "年");

    context("SetSurroundingText", {"树", 0u, 0u});
    direct("2");
    type("k");
    context("SetSurroundingText", {"2树", 1u, 1u});
    type("e ");
    expectSingleCommit(" 棵");

    context("SetSurroundingText", {"", 0u, 0u});
    direct("3");
    type("n");
    context("SetSurroundingText", {"3", 1u, 0u});
    type("ian ");
    expectSingleCommit("年");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkPendingQuantity() {
    const auto start = [&] {
        context("Reset");
        context("SetSurroundingText", {"2026 年 12。", 9u, 9u});
        type("yue ");
        expectSingleCommit(" 月");
    };
    start();
    require(key(FcitxKey_2), "A digit caught up with the previous commit and lost its separator");
    expectSingleCommit(" 2");
    context("SetSurroundingText", {"2026 年 12 月。", 11u, 11u});
    context("SetSurroundingText", {"2026 年 12 月 2。", 13u, 13u});
    direct("3");
    context("SetSurroundingText", {"2026 年 12 月 23。", 14u, 14u});
    type("ri.");
    expectSingleCommit(" 日。");

    const auto burst = [&] {
        start();
        require(key(FcitxKey_2), "Lost the first digit of a pending quantity");
        expectSingleCommit(" 2");
        require(key(FcitxKey_3), "A direct digit could arrive after the next commit");
        expectSingleCommit("3");
    };
    burst();
    type("ri.");
    expectSingleCommit(" 日。");
    burst();
    type("r");
    context("SetSurroundingText", {"2026 年 12 月。", 11u, 11u});
    type("i.");
    expectSingleCommit(" 日。");
    burst();
    type("r");
    context("SetSurroundingText", {"2026 年 12 月 23。", 14u, 14u});
    type("i.");
    expectSingleCommit(" 日。");
    burst();
    type("r");
    context("SetSurroundingText", {"2026 年 12 月 24。", 14u, 14u});
    type("i.");
    expectSingleCommit("日。");
    burst();
    context("SetSurroundingText", {" 。", 1u, 1u});
    type("ri.");
    expectSingleCommit("日。");

    for (const bool reported : {false, true}) {
        context("Reset");
        context("SetSurroundingText", {"2027", 4u, 4u});
        type("nian ");
        expectSingleCommit(" 年");
        require(key(FcitxKey_8), "Lost the first digit before a measure word");
        expectSingleCommit(" 8");
        type("y");
        if (reported) context("SetSurroundingText", {"2027 年 8", 8u, 8u});
        type("ue ");
        expectSingleCommit(" 月");
    }

    for (const bool partial : {false, true}) {
        context("Reset");
        context("SetSurroundingText", {"2027", 4u, 4u});
        type("nian 8yue ");
        expectCommit(" 年 8 月");
        if (partial) context("SetSurroundingText", {"2027 年 8", 8u, 8u});
        type("14ri.");
        expectCommit(" 14 日。");
    }

    const auto queued = [&](std::string_view keys, const QString &expected) {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        type(keys);
        expectCommit(expected);
    };
    queued("changdu 3.5mi.", "长度 3.5 米。");
    queued("yigong 1,200yuan.", "一共 1,200 元。");
    queued("dizhi 302shi.", "地址 302 室。");
    queued("mingtian 9:00,", "明天 9:00，");
    queued("shijian 23:61,", "时间 23:61,");
    queued("banben 3.1.4", "版本 3.1.4");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("yigong ");
    expectSingleCommit("一共");
    type(" 52");
    expectCommit(" 52");
    type("y");
    context("SetSurroundingText", {"一共 52", 5u, 5u});
    type("uan.");
    expectSingleCommit(" 元。");

    start();
    QThread::msleep(550);
    direct("2");
    start();
    type(" 23");
    expectCommit(" 23");
    start();
    context("SetSurroundingText", {"2026 年 12。", 5u, 5u});
    direct("2");
    start();
    context("SetSurroundingText", {"2026 年 12 月。", 11u, 9u});
    direct("2");
    for (const auto action : {FcitxKey_BackSpace, FcitxKey_Left, FcitxKey_Return, FcitxKey_Delete}) {
        start();
        key(action);
        direct("2");
    }
    start();
    context("Reset");
    direct("2");
    start();
    context("FocusOut");
    context("FocusIn");
    direct("2");
    context("Reset");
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
