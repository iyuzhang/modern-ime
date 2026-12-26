#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkSmartPairs() {
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("nihao<hello>shijie ");
    expectCommit("你好《hello》世界");
    context("Reset");
    type("[P");
    expectCommit("【P");
    context("SetSurroundingText", {"【P", 2u, 2u});
    direct("DF");
    context("SetSurroundingText", {"【PDF", 4u, 4u});
    type("]shijie ");
    expectCommit("】世界");
    const auto saved = config_;
    const auto label = [&] {
        context("Reset");
        context("SetSurroundingText", {"", 0u, 0u});
        type("[");
        expectSingleCommit("【");
        context("SetSurroundingText", {"【", 1u, 1u});
        type("nihao]");
    };
    label();
    expectSingleCommit("你好】");
    context("SetSurroundingText", {"【nihao", 4u, 4u});
    require(key(FcitxKey_period), "A closed label inherited the preedit spelling");
    expectSingleCommit("。");
    config_.bracket_select_char = false;
    configure();
    label();
    expectSingleCommit("你好】");
    config_.next_page_hotkey = "bracketright";
    configure();
    label();
    await([&] { return !preedit_.isEmpty() && pageHasPrevious_; }, "Closing a label overrode explicit paging");
    key(FcitxKey_Escape);
    config_ = saved;
    configure();
    const auto delayedLabel = [&] {
        context("Reset");
        context("SetSurroundingText", {"你好", 2u, 2u});
        type("[P");
        expectCommit("【P");
        context("SetSurroundingText", {"你好【P", 4u, 4u});
        direct("DF");
        context("SetSurroundingText", {"你好【PDF", 6u, 6u});
        type("]");
        expectSingleCommit("】");
        context("SetSurroundingText", {"你好【PDF", 6u, 6u});
    };
    delayedLabel();
    require(key(FcitxKey_period), "The period used the stale last letter of a closed label");
    expectSingleCommit("。");
    delayedLabel();
    QThread::msleep(550);
    require(key(FcitxKey_period), "A pause restored a stale word inside a closed label");
    expectSingleCommit("。");
    delayedLabel();
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"你好【PDF", 6u, 6u});
    require(!key(FcitxKey_period), "A different field inherited a closing bracket");
    delayedLabel();
    context("SetSurroundingText", {"你好【URL", 6u, 6u});
    require(!key(FcitxKey_period), "Unrelated text inherited a closing bracket");
    delayedLabel();
    context("SetSurroundingText", {"你好【PDF", 5u, 5u});
    require(!key(FcitxKey_period), "A cursor move inherited a closing bracket");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("<");
    expectSingleCommit("《");
    context("SetSurroundingText", {"《", 1u, 1u});
    context("SetSurroundingText", {"API 《", 3u, 3u});
    require(!key(FcitxKey_greater), "A mouse move kept an unrelated Chinese title open");
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("nihao(hello)");
    expectCommit("你好（hello）");
    type("nihao\"hello\"");
    expectCommit("你好“hello”");
    type("nihao(\"hello\")");
    expectCommit("你好（“hello”）");
    type("main()");
    expectCommit("main()");
    type("print('hello')");
    expectCommit("print('hello')");
    type("main('");
    expectCommit("main('");
    type("nihao ')");
    expectCommit("你好')");
    type("xi'an");
    key(FcitxKey_Return);
    expectCommit("xi'an");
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

void FcitxContextClient::checkPunctuationToggle() {
    const auto saved = config_;
    config_.candidate_ui_mode = CandidateUiMode::Native;
    config_.punctuation_mode = PunctuationMode::Smart;
    configure();
    const auto toggle = [&] {
        require(key(FcitxKey_period, KeyState::Ctrl), "The punctuation shortcut was passed through");
    };
    const auto badge = [&](const QString &label) {
        await([&] { return auxUp_.contains(label) && clientPreedit_ == "nihao" && !candidates_.empty(); },
              qPrintable(QString("Missing %1 while composing").arg(label)));
    };
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("nihao");
    badge("[智能]");
    key(FcitxKey_Right);
    await([&] { return selected_ == 1; }, "Could not move the selection");
    toggle();
    badge("英文标点");
    toggle();
    badge("中文标点");
    toggle();
    badge("[智能]");
    require(selected_ == 1, "Changing punctuation moved the candidate selection");
    key(FcitxKey_Escape);
    context("SetSurroundingText", {"hello", 5u, 5u});
    require(!key(FcitxKey_comma), "Smart punctuation did not return after a complete cycle");
    context("SetSurroundingText", {"", 0u, 0u});
    type("nihao,");
    expectSingleCommit("你好，");

    context("SetSurroundingText", {"", 0u, 0u});
    toggle();
    type("nihao.");
    expectSingleCommit("你好.");
    config_.punctuation_toggle_hotkey.clear();
    configure();
    type("nihao.");
    expectSingleCommit("你好。");
    config_.punctuation_toggle_hotkey = saved.punctuation_toggle_hotkey;
    for (const auto mode : {PunctuationMode::English, PunctuationMode::Chinese}) {
        config_.punctuation_mode = mode;
        configure();
        const bool english = mode == PunctuationMode::English;
        toggle();
        type("nihao");
        badge(english ? "中文标点" : "英文标点");
        toggle();
        badge(english ? "英文标点" : "中文标点");
        key(FcitxKey_Escape);
    }
    config_ = saved;
    configure();
}

void FcitxContextClient::checkMixedPunctuation() {
    const auto start = [&](const QString &text) {
        context("Reset");
        const auto cursor = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, cursor, cursor});
    };
    for (const auto *text : {"请看 PDF", "连接VPN", "现在是 09:30", "开场时间：8:15", "安装 V1.2.3"}) {
        start(text);
        require(key(FcitxKey_comma), "Missing comma at the end of a bilingual clause");
        expectSingleCommit("，");
    }
    for (const auto *text : {"PDF", "Next PDF", "支持 CPU/GPU", "链接 https://example.org/PDF",
                             "使用 std::ID", "价格 1", "数值 3.14", "地址 10.0.0.1", "时间 25:30"}) {
        start(text);
        require(!key(FcitxKey_comma), "A technical or numeric comma was changed");
    }
    for (const auto *text : {"你用的是 python", "我提了个 pr"}) {
        start(text);
        require(key(FcitxKey_question), "A Chinese question lost its question mark");
        expectSingleCommit("？");
    }
    start("你用的是 ");
    type("python?");
    expectSingleCommit("python？");

    for (const auto *text : {"if ", "  while  ", "前一行\n\tfor "}) {
        start(text);
        key(FcitxKey_parenleft);
        expectSingleCommit("(");
        key(FcitxKey_parenright);
        expectSingleCommit(")");
    }
    for (const auto *text : {"请看 if ", "what if ", "API "}) {
        start(text);
        key(FcitxKey_parenleft);
        expectSingleCommit("（");
        key(FcitxKey_parenright);
        expectSingleCommit("）");
    }

    start("select id, name from users limit 10");
    require(!key(FcitxKey_semicolon), "SQL terminator was converted");
    start("今天总计 10");
    key(FcitxKey_semicolon);
    expectSingleCommit("；");

    start("git commit -m ");
    key(FcitxKey_quotedbl);
    expectSingleCommit("\"");
    type("nihao\"");
    expectSingleCommit("你好\"");
    start("请看 git commit -m ");
    key(FcitxKey_quotedbl);
    expectSingleCommit("\"");
    type("nihao\"");
    expectSingleCommit("你好\"");
    start("版本说明 ");
    key(FcitxKey_quotedbl);
    expectSingleCommit("“");
    key(FcitxKey_quotedbl);
    expectSingleCommit("”");

    start("请看 ");
    type("P");
    expectSingleCommit("P");
    direct("DF");
    context("SetSurroundingText", {"请看 PDF", 6u, 6u});
    key(FcitxKey_question);
    expectSingleCommit("？");
    start("请看 PDF");
    key(FcitxKey_exclam);
    expectSingleCommit("！");
    start("更新 README");
    key(FcitxKey_semicolon);
    expectSingleCommit("；");
    const auto delayed = [&](const QString &initial, std::string_view remaining) {
        start("请看 ");
        const auto first = initial.left(1);
        type(first.toStdString());
        expectSingleCommit(first);
        direct(initial.mid(1).toStdString());
        const auto reported = QStringLiteral("请看 ") + initial;
        const auto cursor = static_cast<uint>(reported.size());
        context("SetSurroundingText", {reported, cursor, cursor});
        direct(remaining);
    };
    start("支持 ");
    type("iO");
    expectSingleCommit("iO");
    direct("S");
    key(FcitxKey_question);
    expectSingleCommit("？");
    start("请看 ");
    type("P");
    expectSingleCommit("P");
    direct("DF");
    context("SetSurroundingText", {"打开 ", 3u, 3u});
    require(!key(FcitxKey_comma), "A changed document inherited an unconfirmed acronym");
    start("请看 ");
    type("P");
    expectSingleCommit("P");
    direct("DF");
    context("SetSurroundingText", {"请看 PDF", 6u, 6u});
    context("SetSurroundingText", {"请看 ", 3u, 3u});
    require(!key(FcitxKey_comma), "An erased acronym affected punctuation");
    delayed("P", "DF");
    key(FcitxKey_exclam);
    expectSingleCommit("！");
    delayed("H", "TTP");
    key(FcitxKey_comma);
    expectSingleCommit("，");
    delayed("V1.", "2");
    key(FcitxKey_question);
    expectSingleCommit("？");
    delayed("PDF", ".md");
    require(!key(FcitxKey_question), "A delayed filename extension received a Chinese question mark");
    delayed("API", "_v2");
    require(!key(FcitxKey_semicolon), "A delayed identifier received a Chinese semicolon");
    delayed("USB", "3");
    require(!key(FcitxKey_comma), "A delayed digit received a Chinese comma");
    delayed("P", "DF");
    context("SetSurroundingText", {"其他 X", 4u, 4u});
    require(!key(FcitxKey_exclam), "A changed prefix inherited a pending acronym");
    delayed("P", "DF");
    context("FocusOut");
    context("FocusIn");
    context("SetSurroundingText", {"请看 P", 4u, 4u});
    require(!key(FcitxKey_exclam), "A different input field inherited a pending acronym");
    for (const auto *text : {"PDF", "Next PDF", "查看 src/API", "请看 ID.txt", "使用 std::ID"}) {
        start(text);
        direct("?");
    }
    start("版本 ");
    type("v1.2.3,");
    expectSingleCommit("v1.2.3，");
    start("版本 ");
    type("V");
    expectSingleCommit("V");
    direct("1.2.3");
    const QString typed = QStringLiteral("版本 V1.2.3");
    const auto cursor = static_cast<uint>(typed.size());
    context("SetSurroundingText", {typed, cursor, cursor});
    require(key(FcitxKey_comma), "A literal version hid a Chinese clause boundary");
    expectSingleCommit("，");
    for (auto flag : {CapabilityFlag::Url, CapabilityFlag::Email, CapabilityFlag::Terminal,
                      CapabilityFlag::Digit, CapabilityFlag::Number, CapabilityFlag::Dialable}) {
        capabilities(flag);
        start("文档 PDF");
        require(!key(FcitxKey_comma), "A protected field received a Chinese comma");
    }
    capabilities(CapabilityFlag::Sensitive);
    for (const auto *text : {"文档 PDF", "Next PDF"}) {
        start(text);
        require(key(FcitxKey_comma), "A private field consulted its surrounding text");
        expectSingleCommit("，");
    }
    capabilities();
    config_.punctuation_mode = PunctuationMode::Chinese;
    configure();
    start("");
    type("O");
    expectSingleCommit("O");
    direct("K");
    key(FcitxKey_period);
    expectSingleCommit("。");
    start("");
    type("key.");
    expectSingleCommit("key。");
    start("");
    type("Q");
    expectSingleCommit("Q");
    direct("t6.5");
    key(FcitxKey_space);
    for (const auto *suffix : {"lice@example.org", "/src/main.cpp", "bc://example.org/a?b=1", "pp1.25"}) {
        start("");
        type("A");
        expectSingleCommit("A");
        direct(suffix);
    }
    config_.punctuation_mode = PunctuationMode::English;
    configure();
    start("请看 PDF");
    require(!key(FcitxKey_comma), "The ASCII punctuation preference was ignored");
    config_.punctuation_mode = PunctuationMode::Smart;
    configure();
    start("");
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
