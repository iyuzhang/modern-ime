#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkCursorSpacing() {
    context("DestroyIC");
    connectToFcitx();
    const auto move = [&](int left, int top = 50, int width = 0, int height = 30) {
        context("SetCursorRect", {left, top, width, height});
    };
    const auto start = [&](CapabilityFlag flag = CapabilityFlag::NoFlag) {
        context("Reset");
        capabilities(flag, false);
        move(50);
    };
    const auto han = [&] {
        type("nihao");
        move(117);
        type(" ");
        expectSingleCommit("你好");
    };
    const auto digit = [&] {
        require(!key(FcitxKey_3), "Unexpected commit of a direct digit");
    };
    const auto finish = [&](const QString &expected) {
        type("nihao ");
        expectSingleCommit(expected);
    };

    start();
    han();
    move(102);
    type("git ");
    expectSingleCommit(" git ");
    start();
    han();
    move(102);
    type("std:");
    expectSingleCommit(" std:");
    start();
    han();
    move(124);
    move(117);
    type("std:");
    expectSingleCommit(" std:");
    start();
    han();
    type("s");
    move(124);
    type("t");
    move(103);
    type("d:");
    expectSingleCommit(" std:");
    start();
    han();
    type("g");
    move(105);
    type("it ");
    expectSingleCommit(" git ");
    for (const auto left : {0, 117, 125}) {
        start();
        han();
        type("g");
        move(left);
        type("it ");
        expectSingleCommit("git ");
    }
    start();
    han();
    type("g");
    move(105, 90);
    type("it ");
    expectSingleCommit("git ");
    start();
    han();
    type("g");
    move(105, 50, 12);
    type("it ");
    expectSingleCommit("git ");
    start();
    han();
    type("g");
    move(124);
    move(131);
    type("it ");
    expectSingleCommit("git ");
    start();
    han();
    type("g");
    move(124);
    move(106, 50, 2);
    type("it ");
    expectSingleCommit("git ");
    start();
    han();
    type("g");
    QThread::msleep(150);
    move(105);
    type("it ");
    expectSingleCommit("git ");
    start();
    han();
    move(102);
    require(key(FcitxKey_3), "Missing space after a Chinese commit");
    expectSingleCommit(" 3");
    move(121);
    type("g");
    move(133);
    type("e ");
    expectSingleCommit(" 个");

    start();
    han();
    move(102);
    move(55);
    digit();
    start();
    han();
    move(102);
    move(77, 50, 25);
    type("git ");
    expectSingleCommit("git ");

    start();
    key(FcitxKey_Shift_R);
    require(!key(FcitxKey_a), "An English letter was consumed in direct mode");
    move(68);
    key(FcitxKey_Shift_R);
    finish(" 你好");
    start();
    key(FcitxKey_Shift_R);
    key(FcitxKey_a);
    move(68);
    key(FcitxKey_space);
    move(76);
    key(FcitxKey_Shift_R);
    finish("你好");
    start();
    key(FcitxKey_Shift_L);
    require(controller("CurrentInputMethod") != "modernime", "Global switch was intercepted");
    key(FcitxKey_a);
    move(68);
    key(FcitxKey_Shift_L);
    finish("你好");

    start();
    han();
    move(102);
    type(" ");
    move(109);
    digit();
    move(122);
    type("hao ");
    expectSingleCommit(" 号");
    start();
    digit();
    finish("你好");
    start();
    digit();
    move(62);
    move(65);
    finish("你好");
    start();
    digit();
    move(62, 80);
    finish("你好");
    start();
    digit();
    move(62, 50, 12);
    finish("你好");
    start();
    digit();
    move(62, 50, 0, 20);
    finish("你好");
    for (const auto left : {44, 50, 131}) {
        start();
        digit();
        move(left);
        finish("你好");
    }

    for (const auto sym : {FcitxKey_space, FcitxKey_Left, FcitxKey_BackSpace, FcitxKey_Return, FcitxKey_Delete}) {
        start();
        digit();
        move(62);
        key(sym);
        finish("你好");
    }
    start();
    digit();
    move(62);
    key(FcitxKey_v, KeyState::Ctrl);
    finish("你好");
    start();
    digit();
    move(62);
    context("Reset");
    finish("你好");
    start();
    digit();
    move(62);
    context("FocusOut");
    context("FocusIn");
    finish("你好");
    start();
    digit();
    move(62);
    QThread::msleep(550);
    finish("你好");
    config_.input_mode = InputMode::Chinese;
    configure();
    for (const auto flag : {CapabilityFlag::Terminal, CapabilityFlag::Url, CapabilityFlag::Email,
                            CapabilityFlag::Digit, CapabilityFlag::Number, CapabilityFlag::Dialable,
                            CapabilityFlag::Sensitive}) {
        start(flag);
        digit();
        move(62);
        finish("你好");
    }
    start();
    config_.input_mode = InputMode::Auto;
    config_.insert_spacing = false;
    configure();
    han();
    move(102);
    digit();
    move(115);
    type("ge ");
    expectSingleCommit("个");
    config_.insert_spacing = true;
    configure();
    start();
    digit();
    move(62);
    capabilities();
    context("SetSurroundingText", {"中", 1u, 1u});
    finish("你好");
}

} // namespace modernime::test
