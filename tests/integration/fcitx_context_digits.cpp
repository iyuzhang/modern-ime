#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkDigitRouting() {
    const auto saved = config_;
    config_.candidate_ui_mode = CandidateUiMode::Native;
    config_.traditional_chinese = false;
    config_.learn_from_input = false;
    config_.insert_spacing = true;
    configure();

    context("SetSurroundingText", {"版本 ", 3u, 3u});
    type("v2.1");
    await([&] {
        return preedit_ == "v2.1" && candidates_.size() >= 2 && candidates_.first().second == "v2.1" &&
               candidates_[1].second == "二点一";
    }, "The version label did not preserve a short version and its number alternative");
    key(FcitxKey_comma);
    expectSingleCommit("v2.1，");
    context("SetSurroundingText", {"更新到", 3u, 3u});
    type("v10.20,");
    expectSingleCommit(" v10.20，");
    context("SetSurroundingText", {"版本号：", 4u, 4u});
    type("v2 ");
    expectSingleCommit("v2 ");
    context("SetSurroundingText", {"计算 ", 3u, 3u});
    type("v2.1 ");
    expectSingleCommit("二点一");

    context("SetSurroundingText", {"今天12", 4u, 4u});
    type("yue ");
    expectSingleCommit(" 月");
    context("SetSurroundingText", {"付29.90元", 6u, 6u});
    type("yuan ");
    expectSingleCommit(" 元");
    context("SetSurroundingText", {"9", 1u, 1u});
    type("dian");
    context("SetSurroundingText", {"9dian", 5u, 5u});
    type("ban");
    context("SetSurroundingText", {"9dianban", 8u, 8u});
    key(FcitxKey_space);
    expectSingleCommit(" 点半");
    context("SetSurroundingText", {"时延500。", 5u, 5u});
    type("ms ");
    expectSingleCommit("ms");
    context("SetSurroundingText", {"方案2以", 3u, 3u});
    type("ke ");
    expectSingleCommit(" 可");
    context("SetSurroundingText", {"时间09:40", 7u, 7u});
    type("qian ");
    expectSingleCommit(" 前");
    context("SetSurroundingText", {"面积90方米", 4u, 4u});
    type("pin");
    context("SetSurroundingText", {"面积90pin方米", 7u, 7u});
    type("g ");
    expectSingleCommit(" 平");
    context("SetSurroundingText", {"32", 2u, 2u});
    type("gb");
    require(key(FcitxKey_2), "Cannot select the unit with conventional capitalization");
    expectSingleCommit("GB");
    context("SetSurroundingText", {"3", 1u, 1u});
    type("ge ");
    expectSingleCommit(" 个");
    context("SetSurroundingText", {"2.5", 3u, 3u});
    type("miao ");
    expectSingleCommit(" 秒");
    context("SetSurroundingText", {"", 0u, 0u});

    const auto startVersion = [&] {
        type("sha");
        await([&] {
            return preedit_ == "sha" && candidates_.size() >= 2 && candidates_[1].first.isEmpty() &&
                   auxUp_.contains("数字直输");
        }, "A version prefix displayed inactive number shortcuts");
    };
    const auto selectSecond = [&](const QString &prefix = {}) {
        await([&] {
            return candidates_.size() >= 2 && candidates_[1].first.startsWith('2') &&
                   !auxUp_.contains("数字直输");
        }, "Number shortcuts did not return after candidate navigation");
        const auto choice = candidates_[1].second;
        require(key(FcitxKey_2), "The second candidate was not selectable");
        expectCommit(prefix + choice);
    };

    startVersion();
    require(!key(FcitxKey_2, KeyState::Ctrl_Shift), "An invisible number shortcut could forget a candidate");
    key(FcitxKey_2);
    expectCommit("sha2");
    require(!key(FcitxKey_5) && !key(FcitxKey_6), "The rest of a version number was intercepted");
    key(FcitxKey_space);

    type("qt6");
    expectCommit("qt6");
    key(FcitxKey_space);

    for (const auto *prefix : {"arm", "aarch", "sqlite"}) {
        type(prefix);
        await([&] { return clientPreedit_ == prefix && auxUp_.contains("数字直输"); },
              qPrintable(QString("Missing direct digit hint for %1").arg(prefix)));
        const bool sqlite = std::string_view(prefix) == "sqlite";
        key(sqlite ? FcitxKey_3 : FcitxKey_6);
        expectSingleCommit(QString::fromLatin1(prefix) + (sqlite ? "3" : "6"));
        direct(sqlite ? " " : "4 ");
    }
    type("v2r");
    expectSingleCommit("v2r");
    direct("ay ");
    type("v2");
    key(FcitxKey_Return);
    expectSingleCommit("v2");
    type("md");
    await([&] { return candidates_.size() >= 5 && candidates_[4].first.startsWith('5'); },
          "Common Chinese initials lost digit selection");
    const auto fifth = candidates_[4].second;
    key(FcitxKey_5);
    expectCommit(fifth);
    context("Reset");
    checkUnboundDigits();
    checkDigitPolicy();
    checkCandidateRefresh();

    config_.next_candidate_hotkey = "Control+2";
    configure();
    startVersion();
    require(!key(FcitxKey_2, KeyState::Ctrl_Shift), "Ctrl+2 consumed the shifted number shortcut");
    key(FcitxKey_2, KeyState::Ctrl);
    selectSecond();
    config_.next_candidate_hotkey = "Control+Shift+BackSpace";
    configure();
    startVersion();
    key(FcitxKey_BackSpace, KeyState::Ctrl_Shift);
    selectSecond();
    config_.previous_candidate_hotkey = "Control+j";
    config_.next_candidate_hotkey = "Control+k";
    configure();
    startVersion();
    await([&] { return auxUp_.contains("Ctrl+J / Ctrl+K"); }, "Digit hint ignored custom navigation keys");
    key(FcitxKey_k, KeyState::Ctrl);
    selectSecond();
    config_.previous_candidate_hotkey = "Left";
    config_.next_candidate_hotkey = "Right";
    configure();

    for (const auto navigation : {FcitxKey_Right, FcitxKey_Page_Down, FcitxKey_equal, FcitxKey_Tab, FcitxKey_Home}) {
        startVersion();
        key(navigation);
        selectSecond();
    }
    startVersion();
    key(FcitxKey_Right);
    key(FcitxKey_Left);
    controller("ReloadAddonConfig", {"modernime"});
    require(key(FcitxKey_0) && key(FcitxKey_9), "An out-of-range number escaped the preedit");
    selectSecond();

    type("wo'sha");
    key(FcitxKey_Tab);
    key(FcitxKey_space);
    await([&] { return preedit_ == "我sha"; }, "Missing selected Chinese prefix");
    selectSecond("我");

    type("v12");
    await([&] {
        return preedit_ == "v12" && candidates_.size() >= 2 && candidates_[1].first.isEmpty() &&
               auxUp_.contains("数字续写");
    }, "An unfinished expression displayed number shortcuts");
    key(FcitxKey_3);
    key(FcitxKey_space);
    expectCommit("一百二十三");
    type("v12");
    key(FcitxKey_Right);
    await([&] { return preedit_ == "v12" && !auxUp_.contains("数字续写"); },
          "Navigation kept appending expression digits");
    selectSecond();

    config_.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    configure();
    type("qt");
    await([&] { return preedit_ == "que"; }, "The Shuangpin syllable was lost");
    selectSecond();

    config_.pinyin_scheme = PinyinScheme::FullPinyin;
    config_.candidate_ui_mode = CandidateUiMode::Modern;
    configure();
    type("sha");
    await([] {
        const auto status = popup();
        return status["preedit"] == "sha" && status["digit_hint"].toString().contains("数字直输") &&
               status["candidate_keys"].toObject().isEmpty();
    }, "The modern panel advertised an inactive digit shortcut");
    key(FcitxKey_Right);
    QString choice;
    await([&] {
        const auto status = popup();
        if (status["selected"] != 1 || !status["digit_hint"].toString().isEmpty()) return false;
        const auto keys = status["candidate_keys"].toObject();
        for (auto it = keys.begin(); it != keys.end(); ++it) {
            if (it.value() == 2) choice = it.key();
        }
        return !choice.isEmpty();
    }, "The modern panel did not restore digit shortcuts");
    controller("ReloadAddonConfig", {"modernime"});
    key(FcitxKey_2);
    expectCommit(choice);

    config_ = saved;
    configure();
}

void FcitxContextClient::checkUnboundDigits() {
    const auto saved = config_;
    const auto start = [&](int size) {
        context("Reset");
        config_.candidate_count = size;
        configure();
        type("x");
        await([&] { return clientPreedit_ == "x" && candidates_.size() == size; },
              "Missing x candidates");
    };
    const auto choose = [&](int number) {
        const auto item = candidates_[number - 1];
        require(item.first.startsWith(QString::number(number)), "Missing digit selection label");
        require(key(FcitxKey_0 + number), "A visible candidate shortcut was not handled");
        expectCommit(item.second);
    };

    config_.candidate_count = 7;
    configure();
    type("insta");
    await([&] { return candidates_.size() > 1 && candidates_[1].second == "install"; },
          "Missing English completion");
    choose(2);
    type("insta");
    await([&] { return candidates_.size() > 1 && candidates_.first().second == "insta"; },
          "Missing exact literal for unbound shortcut");
    key(FcitxKey_9);
    expectSingleCommit("insta9");
    direct("6 ");
    config_.enable_english_completion = false;
    configure();
    type("git");
    await([&] { return candidates_.size() == 1 && auxUp_.contains("数字直输"); },
          "The only literal candidate kept a number shortcut");
    key(FcitxKey_1);
    expectSingleCommit("git1");
    direct(" ");
    config_.enable_english_completion = true;
    configure();
    type("lib");
    await([&] { return auxUp_.contains("数字直输"); }, "Missing library digit hint");
    key(FcitxKey_6);
    expectSingleCommit("lib6");
    direct("4 ");
    type("lib");
    key(FcitxKey_Right);
    await([&] { return selected_ == 1 && candidates_.size() > 1 && candidates_[1].first.startsWith('2'); },
          "Navigation did not restore Chinese shortcuts for lib");
    choose(2);
    start(7);
    key(FcitxKey_8);
    expectSingleCommit("x8");
    direct("6_64 ");
    start(5);
    key(FcitxKey_6);
    expectSingleCommit("x6");
    direct("4 ");
    start(7);
    choose(6);
    start(9);
    choose(8);
    start(7);
    key(FcitxKey_Right);
    require(key(FcitxKey_8), "An unbound digit escaped after navigation");
    choose(2);
    config_.input_mode = InputMode::Chinese;
    start(7);
    require(key(FcitxKey_8), "An unbound digit escaped in Chinese mode");
    choose(2);
    config_ = saved;
    configure();
}

void FcitxContextClient::checkDigitPolicy() {
    const auto saved = config_;
    const auto setPolicy = [&](DigitPolicy policy) {
        config_.digit_policy = policy;
        configure();
    };
    const auto second = [&] {
        await([&] { return candidates_.size() >= 2 && candidates_[1].first.startsWith('2') &&
                          !auxUp_.contains("数字直输"); },
              "Missing numbered choices after a digit policy change");
        const auto choice = candidates_[1].second;
        require(key(FcitxKey_2), "The advertised shortcut did not select a candidate");
        expectSingleCommit(choice);
        context("Reset");
    };
    const auto literal = [&] {
        await([&] { return auxUp_.contains("数字直输") && candidates_.size() > 1 && candidates_[1].first.isEmpty(); },
              "Literal digits were labeled as candidate shortcuts");
    };
    config_.candidate_count = 7;
    setPolicy(DigitPolicy::Select);
    type("qt");
    second();
    type("x");
    require(key(FcitxKey_8), "An unbound digit escaped in selection mode");
    second();
    type("qt");
    setPolicy(DigitPolicy::Literal);
    literal();
    key(FcitxKey_6);
    expectSingleCommit("qt6");
    direct(" ");
    type("foo2");
    expectSingleCommit("foo2");
    direct("ge ");
    type("insta");
    literal();
    key(FcitxKey_Right);
    second();
    type("shi");
    literal();
    key(FcitxKey_Tab);
    second();
    type("md");
    literal();
    setPolicy(DigitPolicy::Smart);
    second();
    setPolicy(DigitPolicy::Literal);
    type("v12 ");
    expectSingleCommit("十二");
    config_.input_mode = InputMode::Chinese;
    configure();
    type("qt");
    second();
    config_ = saved;
    configure();
}

void FcitxContextClient::checkCandidateRefresh() {
    const auto highlight = [&] {
        context("Reset");
        type("sha");
        key(FcitxKey_Page_Down);
        key(FcitxKey_Right);
        await([&] { return pageHasPrevious_ && selected_ == 1 && candidates_.size() > 1; },
              "Could not highlight a version candidate on page two");
        return candidates_[1].second;
    };
    const auto expected = highlight();
    controller("ReloadAddonConfig", {"modernime"});
    key(FcitxKey_space);
    expectCommit(expected);

    const auto pageSize = config_.candidate_count;
    highlight();
    config_.candidate_count = 5;
    configure();
    await([&] {
        return !pageHasPrevious_ && selected_ == 0 && candidates_.size() == 5 && auxUp_.contains("数字直输");
    }, "Resizing the page kept an obsolete selection");
    key(FcitxKey_2);
    expectCommit("sha2");
    key(FcitxKey_space);
    config_.candidate_count = pageSize;
    configure();

    highlight();
    const auto result = service("UpsertLexeme", {R"({"reading":"sha","output":"测试置顶","pinned":true})"});
    const auto id = QJsonDocument::fromJson(result.toString().toUtf8()).object()["id"].toInteger();
    require(id > 0, "Could not pin the new first candidate");
    await([&] {
        return !pageHasPrevious_ && selected_ == 0 && !candidates_.empty() && candidates_.first().second == "测试置顶";
    }, "New ranking retained a stale page or highlight");
    key(FcitxKey_space);
    expectCommit("测试置顶");
    context("Reset");
    type("sha");
    await([&] { return !candidates_.empty() && candidates_.first().second == "测试置顶"; },
          "Pinned candidate was not available");
    key(FcitxKey_Right);
    require(service("DeleteLexeme", {QVariant::fromValue<qlonglong>(id)}).toBool(), "Could not remove the pinned word");
    await([&] { return selected_ == 0 && auxUp_.contains("数字直输"); },
          "Removing the pinned word left stale digit shortcuts");
    key(FcitxKey_2);
    expectCommit("sha2");
    key(FcitxKey_space);
}

} // namespace modernime::test
