#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkDigitRouting() {
    const auto saved = config_;
    config_.candidate_ui_mode = CandidateUiMode::Native;
    config_.traditional_chinese = false;
    config_.learn_from_input = false;
    configure();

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

    for (const auto navigation : {FcitxKey_Right, FcitxKey_Page_Down, FcitxKey_equal, FcitxKey_Tab, FcitxKey_Home}) {
        startVersion();
        key(navigation);
        selectSecond();
    }
    startVersion();
    key(FcitxKey_Right);
    key(FcitxKey_Left);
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
    key(FcitxKey_2);
    expectCommit(choice);

    config_ = saved;
    configure();
}

} // namespace modernime::test
