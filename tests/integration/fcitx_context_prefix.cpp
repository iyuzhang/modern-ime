#include "fcitx_context_client.h"

namespace modernime::test {

void FcitxContextClient::checkPrefixSelection() {
    config_.candidate_ui_mode = CandidateUiMode::Native;
    config_.learn_from_input = false;
    configure();
    const auto move = [&](uint keySym) {
        require(key(keySym, KeyState::Ctrl), "The application received a syllable navigation key");
    };
    const auto prefix = [&](const QString &raw, const QString &part, const QString &first) {
        await([&] {
            return clientPreedit_ == raw && highlighted_ == part && !candidates_.empty() &&
                   candidates_.first().second == first && auxUp_.contains("选段");
        }, "The prefix and the highlighted syllables did not agree");
        require(committed_.isEmpty(), "Moving the preedit cursor committed text");
        require(focusOutText_.isEmpty(), "A highlighted segment could leak on focus loss");
    };
    const auto whole = [&](const QString &raw) {
        await([&] { return clientPreedit_ == raw && highlighted_.isEmpty() && !auxUp_.contains("选段"); },
              "Returning to full composition left a highlighted prefix");
    };

    type("tufashijian");
    key(FcitxKey_Page_Down);
    move(FcitxKey_Left);
    move(FcitxKey_Left);
    prefix("tufashijian", "tufa", "突发");
    require(!pageHasPrevious_ && selected_ == 0, "Prefix inherited the previous page");
    move(FcitxKey_Right);
    await([&] { return highlighted_ == "tufashi"; }, "Prefix navigation lost a syllable boundary");
    move(FcitxKey_Left);
    key(FcitxKey_space);
    await([&] {
        return clientPreedit_ == "突发shijian" && highlighted_.isEmpty() &&
               !candidates_.empty() && candidates_.first().second == "事件";
    }, "The remaining reading did not follow the selected prefix");
    key(FcitxKey_space);
    expectSingleCommit("突发事件");

    type("nihaoshijie");
    await([&] { return clientPreedit_ == "nihaoshijie" && !candidates_.empty(); }, "Missing the original reading");
    const auto original = candidates_;
    key(FcitxKey_Home);
    move(FcitxKey_Right);
    move(FcitxKey_Right);
    prefix("nihaoshijie", "nihao", "你好");
    key(FcitxKey_End);
    whole("nihaoshijie");
    await([&] { return candidates_ == original && selected_ == 0; }, "End did not restore the full candidate page");
    key(FcitxKey_space);
    expectSingleCommit(original.first().second);
    type("nihaoshijie");
    move(FcitxKey_Left);
    move(FcitxKey_Left);
    key(FcitxKey_comma);
    expectSingleCommit("你好世界，");

    type("xi'an");
    move(FcitxKey_Left);
    await([&] { return highlighted_ == "xi'" && !candidates_.empty(); }, "Lost apostrophe at the boundary");
    key(FcitxKey_1);
    await([&] { return clientPreedit_.endsWith("an") && !clientPreedit_.contains("xi"); },
          "The selected syllable left a separator in the suffix");
    key(FcitxKey_Home);
    key(FcitxKey_BackSpace);
    whole("xi'an");
    key(FcitxKey_Return);
    expectSingleCommit("xi'an");

    type("nihao");
    move(FcitxKey_Left);
    key(FcitxKey_Delete);
    whole("niao");
    key(FcitxKey_h);
    whole("nihao");
    key(FcitxKey_space);
    expectSingleCommit("你好");
    type("nihao");
    move(FcitxKey_Left);
    key(FcitxKey_Return);
    expectSingleCommit("nihao");

    config_.pinyin_scheme = PinyinScheme::ShuangpinXiaohe;
    configure();
    type("vsgo");
    move(FcitxKey_Left);
    prefix("vsgo", "vs", "中");
    move(FcitxKey_Right);
    whole("vsgo");
    key(FcitxKey_space);
    expectSingleCommit("中国");
    config_.pinyin_scheme = PinyinScheme::FullPinyin;
    configure();

    capabilities(CapabilityFlag::Sensitive);
    type("nihao");
    move(FcitxKey_Left);
    whole("nihao");
    key(FcitxKey_Escape);
    capabilities();

    type("xueshengmen");
    move(FcitxKey_Left);
    prefix("xueshengmen", "xuesheng", "学生");
    require(key(FcitxKey_Delete, KeyState::Ctrl), "Could not forget a prefix");
    await([&] {
        return !candidates_.empty() && candidates_.first().second != "学生" && highlighted_ == "xuesheng";
    }, "Forgetting a prefix closed the selection or left the rejected word");
    key(FcitxKey_Escape);
    await([] { return service("ListLexemes", {"xuesheng"}).toString().contains("学生"); },
          "The prefix was not blocked for its own reading");
    require(!service("ListLexemes", {"xueshengmen"}).toString().contains("学生"),
            "Forgetting a prefix affected the unselected suffix");
    config_.learn_from_input = true;
    configure();
}

} // namespace modernime::test
