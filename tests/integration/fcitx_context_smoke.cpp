#include "fcitx_context_client.h"

#include <QElapsedTimer>

#include <algorithm>
#include <array>
#include <iostream>

namespace modernime::test {

void FcitxContextClient::run(const QString &candidateUi) {
    connectToFcitx();
    checkColdStart();
    checkNativePanel();
    checkRecovery(candidateUi);
    checkPrivateInput();
    checkLearningReset();
    checkPinyinCorrections();
    checkMixedPinyin();
    checkStructuredInput();
    checkCharacterLearning();
    checkContinuation();
    checkPrefixSelection();
    checkComposition();
    checkDigitRouting();
    checkFocusAndModeChanges();
    checkInlinePreedit();
    checkDigitSpacing();
    checkCursorSpacing();
    checkQueuedSpacing();
    checkDelayedCommit();
    checkDelayedNumber();
    checkPendingQuantity();
    checkDelayedSeparators();
    checkConsecutiveCommits();
    checkInlineCommitEcho();
    checkResetBeforeEcho();
    checkDigitReset();
    checkDigitEdits();
    checkAssignments();
    checkMixedCommands();
    checkClientReset();
    checkBatchedClientEdits();
    checkSplitAcknowledgements();
    checkOverlappingDirectKeys();
    checkDelayedLiteralCommit();
    checkSplitCaretUpdates();
    checkLineBoundaries();
    checkLongClientText();
    checkOrderedLiterals();
    checkInlineCode();
    checkGlobsAndSubscripts();
    checkPathsAndUrls();
    checkSmartPairs();
    checkDirectPairEdits();
    checkDelayedArguments();
    checkInterruptedPairs();
    checkSplitPairUpdates();
    checkPunctuationToggle();
    checkMixedPunctuation();
    checkTerminalPunctuation();
    checkShuangpin();
    checkLongComposition();
    checkForgetShortcut();
    checkPausedLearningAndExit();
}

void FcitxContextClient::checkNativePanel() {
    config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
    configure();
    type("zhongguo");
    await([&] { return !candidates_.empty() && candidates_.first().second == "中国"; }, "No native candidates");
    const int horizontal = layoutHint_;
    require(selected_ == 0 && candidates_.first().first.startsWith('1'), "Native candidate lacks a selection label");
    key(FcitxKey_Right);
    await([&] { return selected_ == 1; }, "Native cursor did not move");
    key(FcitxKey_Page_Down);
    await([&] { return pageHasPrevious_; }, "Native panel did not advance");
    key(FcitxKey_minus);
    await([&] { return !pageHasPrevious_; }, "Native panel did not return");
    key(FcitxKey_Escape);
    await([&] { return candidates_.empty(); }, "Native panel stayed visible");

    checkNativeLayout(horizontal);

    const auto voiceKey = [&](KeyState state, bool release) {
        return context("ProcessKeyEvent", {uint(FcitxKey_F8), 74u, static_cast<uint>(state), release, ++time_}).toBool();
    };
    require(!voiceKey(KeyState::NoState, false), "Unconfigured dictation intercepted F8");
    require(!voiceKey(KeyState::Repeat, false), "Unconfigured dictation intercepted a repeat");
    require(!voiceKey(KeyState::NoState, true), "Unconfigured dictation intercepted the release");
    config_.microphone = "unavailable-test-device";
    configure();
    type("nihao");
    await([&] { return !candidates_.empty() && clientPreedit_ == "nihao"; }, "Missing preedit before dictation");
    const auto page = candidates_;
    require(voiceKey(KeyState::NoState, false), "Voice hotkey escaped a pending composition");
    await([&] { return auxUp_.contains("选词后听写"); }, "No guidance when starting dictation during typing");
    require(voiceKey(KeyState::NoState, true), "Voice release escaped a pending composition");
    require(candidates_ == page && clientPreedit_ == "nihao", "Dictation replaced the active candidate page");
    key(FcitxKey_space);
    expectSingleCommit("你好");

    QThread::msleep(200);
    require(voiceKey(KeyState::NoState, false), "Voice hotkey leaked to the application");
    await([&] { return auxUp_.contains("麦克风") && auxUp_.contains("未找到"); }, "Missing native microphone error");
    require(voiceKey(KeyState::Repeat, false), "Repeated voice hotkey leaked to the application");
    require(voiceKey(KeyState::NoState, true), "Voice release leaked to the application");
    QCoreApplication::processEvents();
    require(auxUp_.contains("麦克风"), "Key repeat dismissed the microphone error");
    require(clientPreedit_.isEmpty() && committed_.isEmpty(), "Voice feedback reached the document");
    type("nihao");
    await([&] { return !candidates_.empty() && !auxUp_.contains("麦克风"); }, "Voice feedback hid a new composition");
    key(FcitxKey_space);
    expectSingleCommit("你好");
}

void FcitxContextClient::checkNativeLayout(int horizontal) {
    config_.layout = CandidateLayout::Vertical;
    configure();
    type("zhongguo");
    await([&] { return !candidates_.empty() && candidates_.first().second == "中国"; }, "No vertical candidates");
    const int vertical = layoutHint_;
    require(vertical != horizontal, "Native orientation preference ignored");
    key(FcitxKey_Escape);
    config_.layout = CandidateLayout::Horizontal;
    configure();

    const auto sentence = "womenjintianyiqiqugongyuansanburanhouhuijiachifan";
    type(sentence);
    await([&] { return !candidates_.empty() && clientPreedit_ == sentence; }, "Long composition did not reach the panel");
    require(layoutHint_ == vertical, "Long candidates can push the first choice off screen");
    const auto first = candidates_.first().second;
    key(FcitxKey_Escape);
    config_.candidate_count = 3;
    configure();
    type(sentence);
    await([&] { return candidates_.size() == 3 && clientPreedit_ == sentence; }, "Missing short page");
    require(layoutHint_ == horizontal && candidates_.first().second == first, "Short page lost its layout or first choice");
    key(FcitxKey_Escape);
    config_.candidate_count = 7;
    configure();
}

void FcitxContextClient::checkRecovery(const QString &candidateUi) {
    config_.candidate_ui_mode = modernime::CandidateUiMode::Modern;
    configure();
    type("nihao");
    await([&] { return !candidates_.empty(); }, "Missing popup suppressed the fallback panel");
    key(FcitxKey_Page_Down);
    key(FcitxKey_Right);
    await([&] { return pageHasPrevious_ && selected_ == 1; }, "Fallback navigation failed");
    const auto page = candidates_;
    startPopup(candidateUi);
    await([] {
        const auto status = popup();
        return status["preedit"] == "nihao" && status["page"] == 2 && status["selected"] == 1;
    }, "Popup did not recover the current composition");
    await([&] { return candidates_.empty(); }, "Fallback panel remained after popup recovery");
    stopPopup();
    await([&] { return candidates_ == page && selected_ == 1; }, "Owner loss reset the native panel");
    key(FcitxKey_Escape);
    type("nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    startPopup(candidateUi);
}

void FcitxContextClient::checkComposition() {
    config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
    config_.traditional_chinese = true;
    configure();
    type("zhongguo");
    key(FcitxKey_F, KeyState::Ctrl_Shift);
    key(FcitxKey_space);
    expectCommit("中国");
    type("v(12+8)*3");
    key(FcitxKey_space);
    expectCommit("60");
    type("ux4E2D");
    key(FcitxKey_space);
    expectCommit("中");
    type("ux20");
    key(FcitxKey_space);
    expectCommit(" ");
    type("nihao");
    key(FcitxKey_Tab);
    key(FcitxKey_comma);
    expectSingleCommit("你好，");
    type("nihao,");
    expectSingleCommit("你好，");
    type("shijie.");
    expectSingleCommit("世界。");
    type("nihao");
    key(FcitxKey_Tab);
    key(FcitxKey_space);
    key(FcitxKey_Home);
    key(FcitxKey_BackSpace);
    key(FcitxKey_Return);
    expectCommit("nihao");
}

void FcitxContextClient::checkFocusAndModeChanges() {
    config_.traditional_chinese = false;
    config_.voice_hotkey.clear();
    config_.traditional_toggle_hotkey.clear();
    config_.punctuation_toggle_hotkey.clear();
    configure();
    require(!key(FcitxKey_F, KeyState::Ctrl_Shift), "Disabled shortcut intercepted editor search");
    require(!key(FcitxKey_period, KeyState::Ctrl), "Disabled shortcut intercepted quick fixes");
    require(!key(FcitxKey_F8), "Disabled shortcut intercepted problem navigation");
    config_.microphone.clear();
    const ConfigSnapshot defaults;
    config_.voice_hotkey = defaults.voice_hotkey;
    config_.traditional_toggle_hotkey = defaults.traditional_toggle_hotkey;
    config_.punctuation_toggle_hotkey = defaults.punctuation_toggle_hotkey;
    configure();
    require(!key(FcitxKey_F8), "Clearing the microphone did not restore problem navigation");
    type("zhongguo");
    key(FcitxKey_F, KeyState::Ctrl_Shift);
    await([&] { return auxUp_.contains("繁") && !candidates_.empty() && candidates_.first().second == "中國"; },
          "Traditional Chinese did not update the active composition");
    config_.traditional_toggle_hotkey.clear();
    configure();
    await([&] { return !auxUp_.contains("繁") && !candidates_.empty() && candidates_.first().second == "中国"; },
          "Disabling the binding left the Traditional Chinese override active");
    key(FcitxKey_Escape);
    config_.traditional_toggle_hotkey = defaults.traditional_toggle_hotkey;
    configure();
    type("nihao");
    await([&] { return clientPreedit_ == "nihao"; }, "Missing raw input before focus change");
    require(focusOutText_.isEmpty(), "Raw input would be committed by the frontend on focus change");
    key(FcitxKey_Tab);
    key(FcitxKey_space);
    await([&] { return clientPreedit_ == "你hao"; }, "Missing partial selection before focus change");
    require(focusOutText_.isEmpty(), "Partially selected input was marked for automatic commit");
    context("FocusOut");
    context("FocusIn");
    type("nihao ");
    expectSingleCommit("你好");

    config_.commit_preedit_on_focus_out = true;
    configure();
    type("nihao");
    await([&] { return focusOutText_ == "nihao"; }, "Explicit focus-out commit did not reach the frontend");
    context("FocusOut");
    await([&] { return committed_ == "nihao"; }, "Fcitx did not commit raw input on focus out");
    committed_.clear();
    committedWithPreedit_ = false;
    context("FocusIn");
    require(!key(FcitxKey_space), "Focus change retained old candidates");
    config_.commit_preedit_on_focus_out = false;
    configure();
    type("nihao");
    key(FcitxKey_Shift_L);
    expectCommit("nihao");
    require(!key(FcitxKey_a), "Global Fcitx switch failed");
    key(FcitxKey_Shift_L);
    config_.input_mode = modernime::InputMode::English;
    configure();
    require(!key(FcitxKey_F, KeyState::Ctrl_Shift), "English mode intercepted the editor's search shortcut");
    key(FcitxKey_Shift_R);
    type("nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    key(FcitxKey_Shift_R);
    require(!key(FcitxKey_a), "Shift did not return to direct English input");
    config_.input_mode = modernime::InputMode::Auto;
    configure();
}

void FcitxContextClient::checkInlinePreedit() {
    const auto report = [&](const QString &before, const QString &after = {}) {
        const auto cursor = static_cast<uint>(before.toUcs4().size());
        context("SetSurroundingText", {before + after, cursor, cursor});
    };
    const auto compose = [&](QString before, std::string_view keys, const QString &after = {}) {
        report(before, after);
        for (const auto keySym : keys) {
            key(keySym);
            before.append(QLatin1Char(keySym));
            report(before, after);
        }
    };
    compose("", "nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    compose("你好", "shijie");
    key(FcitxKey_space);
    expectCommit("世界");
    compose("Qt6", "nihao");
    key(FcitxKey_space);
    expectCommit(" 你好");
    compose("Qt", "nihao");
    report("Qtni", "hao");
    key(FcitxKey_space);
    expectCommit(" 你好");
    compose(QString(16 * 1024 - 5, 'a'), "nihao");
    key(FcitxKey_space);
    expectCommit(" 你好");
    report("nihao");
    type("nihao ");
    expectCommit(" 你好");
    context("SetSurroundingText", {"甲旧乙", 2u, 1u});
    type("nihao");
    report("甲nihao", "乙");
    key(FcitxKey_space);
    expectCommit("你好");
    compose("🙂中", "hello", "后");
    key(FcitxKey_W);
    expectCommit(" helloW");
    report("🙂中 helloW", "后");
    direct("o");
    context("Reset");
    report("🙂中 helloWo", "后");
    direct("rld ");
    compose("", "nihaox");
    key(FcitxKey_BackSpace);
    report("nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    compose("", "nihao");
    key(FcitxKey_Tab);
    key(FcitxKey_space);
    await([&] { return clientPreedit_ == "你hao"; }, "Missing a partially selected inline preedit");
    report(clientPreedit_);
    key(FcitxKey_space);
    expectCommit("你好");
    compose("Qt", "ni");
    key(FcitxKey_v, KeyState::Ctrl);
    context("Reset");
    compose("粘贴", "nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    report("");
    type("nihao");
    report("paste");
    key(FcitxKey_space);
    expectCommit("你好");
    report("");
}

void FcitxContextClient::checkDigitSpacing() {
    const auto report = [&](const QString &before) {
        const auto cursor = static_cast<uint>(before.toUcs4().size());
        context("SetSurroundingText", {before, cursor, cursor});
    };
    context("Reset");
    report("版本");
    require(key(FcitxKey_3), "Missing space before the version number");
    expectSingleCommit(" 3");
    direct("0");
    report("版本 30");
    direct(".");
    report("版本 30.");
    direct("14");
    report("版本 30.14");
    type("hao ");
    expectCommit(" 好");
    report("版本");
    direct(" 3");
    report("版本 3");
    direct(".14");
    report("你好");
    direct(" ./src/main.cpp ");
    report("你好");
    direct(" ");
    type("git ");
    expectSingleCommit("git ");
    report("你好");
    direct(" ");
    type("C");
    expectSingleCommit("C");
    direct("++ ");
    report("版本");
    direct(" ");
    require(!key(FcitxKey_BackSpace), "The manual separator could not be deleted");
    require(key(FcitxKey_3), "A deleted separator suppressed automatic spacing");
    expectSingleCommit(" 3");
    report("版本");
    direct(" ");
    report("语言");
    require(key(FcitxKey_2), "A new caret retained a stale separator");
    expectSingleCommit(" 2");
    report("今年 ");
    direct("2026");
    report("今年 2026");
    type("nian ");
    expectCommit(" 年");
    for (const auto flag : {CapabilityFlag::Sensitive, CapabilityFlag::Password, CapabilityFlag::Url,
                            CapabilityFlag::Email, CapabilityFlag::Terminal, CapabilityFlag::Number,
                            CapabilityFlag::Digit, CapabilityFlag::Dialable}) {
        context("Reset");
        capabilities(flag);
        report("版本");
        direct("3");
    }
    capabilities();
    context("Reset");
    context("SetSurroundingText", {"甲乙", 2u, 1u});
    direct("3");
    context("Reset");
    config_.insert_spacing = false;
    configure();
    report("版本");
    direct("3");
    report("版本3");
    type("hao ");
    expectCommit("好");
    config_.insert_spacing = true;
    configure();
    report("");
}

void FcitxContextClient::checkDelayedCommit() {
    context("DestroyIC");
    connectToFcitx();
    type("n");
    context("SetSurroundingTextPosition", {0u, 0u});
    type("ihao ");
    expectCommit("你好");
    type("g");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("it ");
    expectCommit(" git ");
    context("SetSurroundingText", {"🙂你好", 2u, 2u});
    type("shijie ");
    expectCommit("世界");
    type("g");
    context("SetSurroundingText", {"🙂你世界好", 4u, 4u});
    type("it ");
    expectCommit(" git ");
    context("SetSurroundingText", {"API", 3u, 3u});
    type("nihao ");
    expectCommit(" 你好");
    type("g");
    context("SetSurroundingText", {"API 你好", 6u, 6u});
    type("it ");
    expectCommit(" git ");

    const auto reject = [&](const QString &text, uint cursor, uint anchor) {
        context("SetSurroundingText", {"", 0u, 0u});
        type("nihao ");
        expectCommit("你好");
        type("g");
        if (!text.isNull()) context("SetSurroundingText", {text, cursor, anchor});
        else QThread::msleep(150);
        type("it ");
        expectCommit("git ");
    };
    reject("你", 1, 1);
    reject("欢迎", 2, 2);
    reject("你好你好", 4, 4);
    reject("你好", 2, 1);
    reject({}, 0, 0);
    for (const auto &reply : {QStringLiteral("好"), QStringLiteral("你好")}) {
        context("SetSurroundingText", {"", 0u, 0u});
        type("nihao");
        key(FcitxKey_Tab);
        key(FcitxKey_space);
        key(FcitxKey_space);
        expectCommit("你好");
        type("g");
        const auto cursor = static_cast<uint>(reply.size());
        context("SetSurroundingText", {reply, cursor, cursor});
        type("it ");
        expectCommit(reply == "你好" ? " git " : "git ");
    }
    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    require(key(FcitxKey_space, KeyState::Ctrl_Alt), "Could not switch to Chinese");
    type("nihao ");
    expectCommit("你好");
    key(FcitxKey_space, KeyState::Ctrl_Alt);
    type("g");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("it ");
    expectSingleCommit(" git ");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkDelayedSeparators() {
    context("Reset");
    context("SetSurroundingText", {"终端", 2u, 2u});
    type("git ");
    expectSingleCommit(" git ");
    type("status ");
    expectSingleCommit("status ");

    context("Reset");
    context("SetSurroundingText", {"", 0u, 0u});
    type("keyi ");
    expectSingleCommit("可以");
    type(" ");
    expectSingleCommit(" ");
    context("SetSurroundingText", {"可以", 2u, 2u});
    type("3.14");
    expectCommit("3.14");
    context("SetSurroundingText", {"可以 3.14", 7u, 7u});
    direct("5");

    context("Reset");
    context("SetSurroundingText", {" ", 1u, 1u});
    type("nihao ");
    expectSingleCommit("你好");
    direct("/");
    context("SetSurroundingText", {" 你好/", 4u, 4u});
    type("nihao ");
    expectSingleCommit("你好");
    context("SetSurroundingText", {"", 0u, 0u});
}

void FcitxContextClient::checkShuangpin() {
    using modernime::PinyinScheme;
    type("m");
    config_.pinyin_scheme = PinyinScheme::ShuangpinMS;
    configure();
    type(";tm");
    key(FcitxKey_space);
    expectCommit("明天");
    type("vim;du ");
    expectSingleCommit("知名度");
    type("pip; ");
    expectSingleCommit("批评");
    type("vim;");
    key(FcitxKey_Return);
    expectSingleCommit("vim;");
    type("pip");
    key(FcitxKey_Right);
    key(FcitxKey_semicolon);
    expectSingleCommit("pipe;");
    type("sudo vim;");
    expectCommit("sudo vim;");
    type("npm vim;du ");
    expectCommit("npm 知名度");
    for (const auto *literal : {"git;", "cat;", "linux;"}) {
        type(literal);
        expectSingleCommit(literal);
    }
    capabilities(CapabilityFlag::Terminal);
    type("pip;");
    expectSingleCommit("pip;");
    capabilities();
    config_.pinyin_scheme = PinyinScheme::ShuangpinZiguang;
    configure();
    type("m;");
    await([&] { return preedit_ == "ming"; }, "Ziguang did not accept the semicolon final");
    key(FcitxKey_Escape);
    type("pip; ");
    expectSingleCommit("批评");
    type("v10001");
    key(FcitxKey_space);
    expectCommit("一万零一");
    config_.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    configure();
    type("apt install git ");
    expectCommit("apt install git ");
    type("docker compose up ");
    expectCommit("docker compose up ");
    type("git add ");
    expectCommit("git add ");
    require(!key(FcitxKey_period), "Shuangpin converted a path argument to a full stop");
    key(FcitxKey_space);
    type("v");
    await([&] { return preedit_ == "zh" && candidates_.size() > 1; }, "Missing Shuangpin zh initial");
    const auto first = candidates_.first().second;
    require(first != "v", "Shuangpin zh did not produce a Chinese candidate");
    key(FcitxKey_1);
    expectCommit(first);
    type("vsgo");
    key(FcitxKey_BackSpace, KeyState::Ctrl);
    key(FcitxKey_Return);
    expectCommit("vs");
    const std::string clause = "rugomktmzcuhqildfaxmwdmmhdzdxxyujqdd";
    type(clause + "sj");
    key(FcitxKey_BackSpace, KeyState::Ctrl);
    key(FcitxKey_Return);
    expectSingleCommit(QString::fromStdString(clause));
    type(clause + "sjni");
    key(FcitxKey_Left, KeyState::Ctrl);
    key(FcitxKey_BackSpace, KeyState::Ctrl);
    key(FcitxKey_Return);
    expectSingleCommit(QString::fromStdString(clause + "ni"));
    type("nihc;");
    expectCommit("你好；");
    type("v(1+2*3) ");
    expectCommit("7");
    type("kuber");
    await([&] { return candidates_.size() >= 3 && candidates_[2].second == "kubernetes"; },
          "No technical word available in Shuangpin");
    key(FcitxKey_3);
    expectCommit("kubernetes");
    config_.pinyin_scheme = PinyinScheme::FullPinyin;
    configure();
}

void FcitxContextClient::measureTyping(std::string_view pattern, int repeats) {
    std::string input;
    for (int n = 0; n < repeats; ++n) input += pattern;
    std::array<qint64, 16> head{}, tail{};
    QElapsedTimer timer;
    for (size_t i = 0; i < input.size(); ++i) {
        QCoreApplication::processEvents();
        timer.start();
        const bool accepted = key(static_cast<uint>(input[i]));
        const auto elapsed = timer.nsecsElapsed();
        require(accepted, "Long preedit lost an input key");
        if (i < head.size()) head[i] = elapsed;
        if (input.size() - i <= tail.size()) tail[input.size() - i - 1] = elapsed;
    }
    const auto medianMs = [](auto samples) {
        std::sort(samples.begin(), samples.end());
        return (samples[7] + samples[8]) / 2'000'000.0;
    };
    std::cout << "Fcitx D-Bus press + release, pattern=" << pattern << " keys=" << input.size()
              << " median_ms_first16=" << medianMs(head) << " median_ms_last16=" << medianMs(tail) << '\n';
    key(FcitxKey_Return);
    expectCommit(QString::fromStdString(input));
}

void FcitxContextClient::checkLongComposition() {
    config_.input_mode = modernime::InputMode::Chinese;
    configure();
    measureTyping("q", 96);
    measureTyping("n", 96);
    measureTyping("xian", 36);
    measureTyping("nihao", 20);
    type("ruguomingtianzaoshangqilaifaxianwaimianhaizaixiayu");
    key(FcitxKey_space);
    expectSingleCommit("如果明天早上起来发现外面还在下雨");
    for (int i = 0; i < 16; ++i) type("nihao");
    key(FcitxKey_space);
    await([&] { return preedit_.startsWith("你好") && preedit_.endsWith("hao"); },
          "Long prefix selection consumed the undecoded suffix");
    require(committed_.isEmpty(), "Long preedit committed prematurely");
    key(FcitxKey_space);
    expectCommit(QStringLiteral("你好").repeated(16));
    for (int i = 0; i < 24; ++i) type("nihao");
    key(FcitxKey_comma);
    expectSingleCommit(QStringLiteral("你好").repeated(24) + "，");
    for (int i = 0; i < 24; ++i) type("nihao");
    key(FcitxKey_space);
    key(FcitxKey_Escape);
    require(committed_.isEmpty(), "Cancelling a long conversion committed a prefix");
}

} // namespace modernime::test

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        modernime::test::require(argc == 2, "Missing candidate UI path");
        modernime::test::FcitxContextClient client;
        client.run(QString::fromLocal8Bit(argv[1]));
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
