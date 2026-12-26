#include "fcitx_context_client.h"

#include "contracts/xdg.h"

#include <QFile>
#include <sqlite3.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

namespace modernime::test {

namespace {

int preferenceCount() {
    const auto path = modernime::xdgPaths().data / "user.db";
    sqlite3 *db = nullptr;
    const auto rc = sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> handle(db, sqlite3_close);
    require(rc == SQLITE_OK, "Could not open the test profile");
    require(sqlite3_busy_timeout(db, 1000) == SQLITE_OK, "Could not configure the test profile reader");
    const auto check = [db](int result, int expected, const char *operation) {
        if (result == expected) return;
        throw std::runtime_error(std::string(operation) + " (SQLite " +
                                 std::to_string(sqlite3_extended_errcode(db)) + "): " + sqlite3_errmsg(db));
    };
    sqlite3_stmt *query = nullptr;
    const auto prepared = sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM input_preference WHERE scope=''", -1, &query, nullptr);
    const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(query, sqlite3_finalize);
    check(prepared, SQLITE_OK, "Could not prepare preference count");
    check(sqlite3_step(query), SQLITE_ROW, "Could not read preference count");
    return sqlite3_column_int(query, 0);
}

} // namespace

void FcitxContextClient::checkColdStart() {
    require(!registered(kService), "Test must start without a running service");
    type("nihao");
    await([&] { return clientPreedit_ == "nihao"; }, "Missing client preedit before the first selection");
    require(!registered(kService), "Typing should not require a running service");
    const auto privateMode = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
    for (const auto *file : {"user.db", "user.db-wal", "user.db-shm"}) {
        const auto path = modernime::xdgPaths().data / file;
        require(std::filesystem::status(path).permissions() == privateMode, "Cold-start database is not private");
    }
    key(FcitxKey_space);
    expectCommit("你好");
    require(key(FcitxKey_space), "The first space could overtake the initial commit");
    expectSingleCommit(" ");
    context("SetSurroundingText", {"你好", 2u, 2u});
    type("git ");
    expectSingleCommit("git ");
    context("SetSurroundingText", {"你好 git ", 7u, 7u});
    await([] { return registered(kService); }, "First selection did not activate Service1");
    await([] { return preferenceCount() == 1; }, "First selection was lost");
    const auto manual = service("UpsertLexeme", {R"({"reading":"smokeword","output":"冷启动","pinned":true})"});
    require(!manual.toString().isEmpty(), "Cannot add a word to the new profile");
    type("smokeword");
    await([&] { return !candidates_.empty() && candidates_.first().second == "冷启动"; },
          "Live lexicon refresh did not reach the first composition");
    key(FcitxKey_space);
    expectCommit("冷启动");
}

void FcitxContextClient::checkPrivateInput() {
    type("zhong");
    await([] { return popup()["preedit"] == "zhong"; }, "No popup before entering private mode");
    capabilities(CapabilityFlag::Sensitive);
    await([] { return !popup()["visible"].toBool(); }, "Old composition survived privacy transition");
    require(service("ClearLearned").toBool(), "Could not reset private test profile");
    context("SetSurroundingText", {"A", 1u, 1u});
    type("nihao");
    await([&] { return !candidates_.empty(); }, "Sensitive field cannot use native pinyin");
    require(popup()["preedit"].toString().isEmpty(), "Sensitive input reached external popup");
    key(FcitxKey_space);
    expectCommit("你好");
    type("sample");
    key(FcitxKey_Return);
    expectCommit("sample");
    type("denglu");
    require(!key(FcitxKey_Delete, KeyState::Ctrl), "Sensitive input allowed persistent edits");
    key(FcitxKey_2);
    await([&] { return !committed_.isEmpty(); }, "Sensitive selection was not committed");
    committed_.clear();
    require(!key(FcitxKey_F8), "Sensitive field intercepted the voice hotkey");
    type("zhong");
    capabilities();
    await([&] { return preedit_.isEmpty() && candidates_.empty(); }, "Private composition survived exit");
    capabilities(CapabilityFlag::Password);
    require(!key(FcitxKey_a), "Password field intercepted a letter");
    capabilities();
    context("SetSurroundingText", {"", 0u, 0u});
    context("Reset");
    require(preferenceCount() == 0, "Private input created preferences");
    require(!service("ListLexemes", {"denglu"}).toString().contains("denglu"), "Private input was learned");
}

void FcitxContextClient::checkLearningReset() {
    type("nihao");
    key(FcitxKey_space);
    expectCommit("你好");
    capabilities(CapabilityFlag::Sensitive);
    capabilities();
    context("Reset");
    require(preferenceCount() == 0, "Privacy transition flushed a pending selection");
    type("shijie");
    key(FcitxKey_space);
    expectCommit("世界");
    require(service("ClearLearned").toBool(), "Could not clear pending learning");
    QThread::msleep(1750);
    require(preferenceCount() == 0, "A pending selection repopulated a cleared profile");
}

void FcitxContextClient::checkPinyinCorrections() {
    const auto raw = "wozaiimenkoudengni";
    const QString expected = "我在门口等你";
    type(raw);
    await([&] { return popup()["candidate_keys"].toObject()[expected] == 1; },
          "Modern panel mixed the correction label into the candidate");
    key(FcitxKey_space);
    expectCommit(expected);
    key(FcitxKey_Escape);

    config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
    configure();
    const auto labeled = [&] {
        return !candidates_.empty() && candidates_.first().second == expected + " 纠错";
    };
    type(raw);
    await(labeled, "Missing native correction label");
    require(clientPreedit_ == raw, "Correction replaced the editable reading");
    require(!key(FcitxKey_Delete, KeyState::Ctrl), "Forgetting a correction changed the dictionary");
    key(FcitxKey_BackSpace);
    key(FcitxKey_i);
    await(labeled, "Backspace did not restore the correction");
#ifdef MODERN_IME_TEST_ENGLISH
    QFile preference(QString::fromStdString((xdgPaths().config / "interface-language").string()));
    require(preference.open(QIODevice::NewOnly | QIODevice::WriteOnly), "Cannot create the test language preference");
    require(preference.write("en\n") == 3, "Cannot write the test language preference");
    preference.close();
    controller("ReloadAddonConfig", {"modernime"});
    await([&] {
        return !candidates_.empty() && candidates_.first().second == expected + " Typo" && auxUp_.contains("[Smart]");
    }, "Native panel did not switch language during composition");
    require(clientPreedit_ == raw, "Switching language changed the editable reading");
#endif
    key(FcitxKey_space);
    expectCommit(expected);
#ifdef MODERN_IME_TEST_ENGLISH
    require(preference.remove(), "Cannot reset the test language preference");
    controller("ReloadAddonConfig", {"modernime"});
#endif
    for (qsizetype i = 0; i < expected.size(); ++i) key(FcitxKey_BackSpace);
    type(raw);
    await(labeled, "Backspace penalized a correction");
    key(FcitxKey_comma);
    expectCommit(expected + "，");
    key(FcitxKey_Escape);

    capabilities(CapabilityFlag::Sensitive);
    type(raw);
    await(labeled, "Sensitive field lost its local conversion");
    require(!popup()["visible"].toBool(), "A sensitive correction reached the external panel");
    key(FcitxKey_space);
    expectCommit(expected);
    capabilities();
    config_.learn_from_input = false;
    configure();
    type(raw);
    key(FcitxKey_Return);
    expectCommit(raw);
    config_.learn_from_input = true;
    configure();
    require(preferenceCount() == 0, "Correction created a preference");
    require(!service("ListLexemes", {raw}).toString().contains(raw), "Correction was learned or blocked");
}

void FcitxContextClient::checkMixedPinyin() {
    const auto saved = config_;
    config_.candidate_ui_mode = CandidateUiMode::Native;
    configure();
    const auto raw = "dakaigithub";
    const auto begin = [&] {
        context("Reset");
        type(raw);
        await([&] {
            return clientPreedit_ == raw && candidates_.size() >= 2 &&
                   candidates_.first().second == "打开 GitHub";
        }, "The technical term replaced the reading or lost its first choice");
    };
    begin();
    require(!key(FcitxKey_Delete, KeyState::Ctrl), "Forgetting a generated phrase changed the dictionary");
    key(FcitxKey_BackSpace);
    key(FcitxKey_b);
    key(FcitxKey_space);
    expectSingleCommit("打开 GitHub");
    begin();
    const auto second = candidates_.at(1).second;
    key(FcitxKey_2);
    expectSingleCommit(second);
    begin();
    type("kankan");
    key(FcitxKey_comma);
    expectSingleCommit("打开 GitHub 看看，");
    begin();
    key(FcitxKey_comma);
    expectSingleCommit("打开 GitHub，");
    context("Reset");
    type("ubuntuanzhuang");
    key(FcitxKey_space);
    expectSingleCommit("Ubuntu 安装");
    begin();
    key(FcitxKey_Left, KeyState::Ctrl);
    await([&] { return highlighted_ == "dakai"; }, "Ctrl+Left split the English term");
    key(FcitxKey_Right, KeyState::Ctrl);
    key(FcitxKey_space);
    expectSingleCommit("打开 GitHub");
    context("Reset");
    require(preferenceCount() == 0, "A mixed phrase created a learned preference");
    require(!service("ListLexemes", {raw}).toString().contains(raw), "A mixed phrase entered the user dictionary");
    config_.learn_from_input = false;
    configure();
    begin();
    key(FcitxKey_Return);
    expectSingleCommit(raw);
    begin();
    key(FcitxKey_equal);
    expectSingleCommit("dakaigithub=");
    begin();
    key(FcitxKey_slash);
    expectSingleCommit("dakaigithub/");
    context("Reset");
    config_ = saved;
    configure();
}

void FcitxContextClient::checkStructuredInput() {
    config_.candidate_ui_mode = modernime::CandidateUiMode::Native;
    configure();
    const auto commitRaw = [&](const char *token) {
        type(token);
        key(FcitxKey_Return);
        expectCommit(token);
        key(FcitxKey_Escape);
    };
    for (const auto token : {"v10001", "ux4E2D", "ni'hao", "abcdefghijklmnopqrstuvwxyzabc"}) {
        commitRaw(token);
    }
    for (const auto prefix : {"user@", "foo/", "test_", "https:", "x=", "key="}) {
        type(prefix);
        expectCommit(prefix);
        require(!key(FcitxKey_x), "A structured token did not enter passthrough");
        key(FcitxKey_space);
    }
    for (const auto digit : std::string_view("12345678901234567890")) {
        require(!key(digit), "A standalone number was intercepted");
    }
    key(FcitxKey_space);
    config_.input_mode = modernime::InputMode::Chinese;
    configure();
    for (const auto token : {"user@example", "alpha_beta", "camelCase"}) commitRaw(token);
    for (const auto field : {CapabilityFlag::Email, CapabilityFlag::Url}) {
        capabilities(field);
        commitRaw("ordinary");
    }
    capabilities();
    config_.input_mode = modernime::InputMode::Auto;
    configure();
    require(preferenceCount() == 0, "A structured token reached the preference store");
    commitRaw("key");
    commitRaw("keyi");
    type("git ");
    expectSingleCommit("git ");
    key(FcitxKey_Escape);
    await([] { return preferenceCount() == 3; }, "Short editable English choices stopped learning");
    require(service("ClearLearned").toBool(), "Could not clear the English preference fixture");
}

void FcitxContextClient::highlightPrefix(const QString &text) {
    const auto prefix = [&] { return std::ranges::find(candidates_, text, &StringPair::second); };
    await([&] { return prefix() != candidates_.end(); }, "Missing the expected prefix");
    const auto index = prefix() - candidates_.begin();
    for (qsizetype i = 0; i < index; ++i) {
        require(key(FcitxKey_Right), "Could not highlight the prefix");
    }
}

void FcitxContextClient::checkCharacterLearning() {
    const auto takeCharacter = [&](uint symbol) {
        type("nihaoshijie");
        highlightPrefix("你好");
        require(key(symbol), "Character selection was ignored");
    };
    require(preferenceCount() == 0, "Character selection needs a clean profile");
    for (const auto symbol : {FcitxKey_bracketleft, FcitxKey_bracketright}) {
        takeCharacter(symbol);
        key(FcitxKey_space);
        expectSingleCommit(symbol == FcitxKey_bracketleft ? "你世界" : "好世界");
        key(FcitxKey_Escape);
    }
    context("Reset");
    const auto saved = service("ListLexemes", {"nihaoshijie"}).toString();
    require(!saved.contains("你世界") && !saved.contains("好世界"), "An extracted character created a phrase");
    require(preferenceCount() == 0, "An extracted character taught the reading of the original phrase");
    takeCharacter(FcitxKey_bracketleft);
    key(FcitxKey_Home);
    key(FcitxKey_BackSpace);
    key(FcitxKey_End);
    await([&] { return clientPreedit_ == "nihaoshijie"; }, "Undo did not restore the complete reading");
    highlightPrefix("你好");
    key(FcitxKey_space);
    key(FcitxKey_space);
    expectSingleCommit("你好世界");
    key(FcitxKey_Escape);
    await([] { return preferenceCount() == 1; }, "Undo did not restore normal learning");
    require(service("ClearLearned").toBool(), "Could not reset the character selection fixture");
}

void FcitxContextClient::checkContinuation() {
    const auto start = [&] {
        context("Reset");
        capabilities();
        context("SetSurroundingText", {"", 0u, 0u});
    };
    const auto writePrefix = [&] {
        start();
        type("tufa ");
        expectSingleCommit("突发");
    };
    const auto expectFirst = [&](const QString &word) {
        await([&] { return clientPreedit_.endsWith("shijian") && !candidates_.empty() &&
                           candidates_.first().second == word; }, "Unexpected continuation");
    };
    writePrefix();
    context("SetSurroundingText", {"突发", 2u, 2u});
    type("shijian");
    expectFirst("事件");
    key(FcitxKey_comma);
    expectSingleCommit("事件，");
    context("Reset");
    await([] { return preferenceCount() > 0; }, "The initial word was not learned");
    require(preferenceCount() == 1, "A continuation became an unrelated preference");
    require(service("ClearLearned").toBool(), "Could not reset continuation learning");

    config_.learn_from_input = false;
    configure();
    start();
    type("tufashijian");
    highlightPrefix("突发");
    key(FcitxKey_space);
    expectFirst("事件");
    key(FcitxKey_space);
    expectSingleCommit("突发事件");
    start();
    type("tufashijian");
    highlightPrefix("突发");
    key(FcitxKey_period);
    expectSingleCommit("突发事件。");

    for (const auto &text : {QStringLiteral(""), QStringLiteral("突发。"), QStringLiteral("安排"),
                             QStringLiteral("突发 ")}) {
        writePrefix();
        const auto end = static_cast<uint>(text.size());
        context("SetSurroundingText", {text, end, end});
        type("shijian");
        expectFirst("时间");
    }
    writePrefix();
    context("SetSurroundingText", {"突发", 2u, 0u});
    type("shijian");
    expectFirst("时间");
    start();
    context("SetSurroundingText", {"突发", 2u, 2u});
    type("shijian");
    expectFirst("时间");
    writePrefix();
    context("SetSurroundingText", {"突发", 2u, 2u});
    capabilities(CapabilityFlag::Sensitive);
    type("shijian");
    expectFirst("时间");
    start();
    config_.traditional_chinese = true;
    configure();
    type("tufa ");
    expectSingleCommit("突發");
    context("SetSurroundingText", {"突發", 2u, 2u});
    type("shijian");
    expectFirst("事件");
    start();
    type("tufa ");
    expectSingleCommit("突發");
    context("SetSurroundingText", {"突发", 2u, 2u});
    type("shijian");
    expectFirst("時間");

    start();
    config_.traditional_chinese = false;
    config_.learn_from_input = true;
    configure();
}

void FcitxContextClient::checkForgetShortcut() {
    config_.learn_from_input = false;
    configure();
    type("denglu");
    await([&] { return preedit_ == "deng lu" && candidates_.size() > 2; }, "No candidates for forget test");
    require(!key(FcitxKey_Delete, KeyState::Ctrl_Alt), "Intercepted Ctrl+Alt+Delete");
    for (const auto symbol : {FcitxKey_2, FcitxKey_at}) {
        const auto old = candidates_[1].second;
        require(key(symbol, KeyState::Ctrl_Shift), "Ctrl+Shift+2 was ignored");
        await([&] { return candidates_.size() > 1 && candidates_[1].second != old; },
              "Forget left candidate 2 unchanged");
    }
    key(FcitxKey_Escape);
    await([] { return service("ListLexemes", {"denglu"}).toString().contains("\"blocked\":true"); },
          "Pausing automatic learning prevented an explicit forget request");
}

void FcitxContextClient::checkPausedLearningAndExit() {
    config_.learn_from_input = true;
    config_.input_mode = modernime::InputMode::Auto;
    configure();
    require(service("ClearLearned").toBool(), "Could not reset the learning fixture");
    const auto historyPath = modernime::xdgPaths().data / "libime" / "user.history";
    await([&] { return std::filesystem::exists(historyPath); }, "No empty libime history");
    const auto readHistory = [&] {
        QFile file(historyPath);
        require(file.open(QIODevice::ReadOnly), "Cannot inspect the test history");
        return file.readAll();
    };
    const auto baseline = readHistory();

    type("wozaiimenkoudengni ");
    expectCommit("我在门口等你");
    key(FcitxKey_Escape);
    type("nihao ");
    expectCommit("你好");
    config_.learn_from_input = false;
    configure();
    config_.learn_from_input = true;
    configure();
    key(FcitxKey_Escape);
    for (int n = 0; n < 2; ++n) {
        require(service("RecordSelection", {"shijie", "视界"}).toBool(), "Cannot seed a learned word");
    }
    require(preferenceCount() == 0, "A selection queued before the pause was learned on resume");
    config_.learn_from_input = false;
    configure();
    type("shijie");
    const auto promoted = [&] { return !candidates_.empty() && candidates_.first().second == "视界"; };
    await(promoted, "Pause hid an existing learned word");
    service("Shutdown");
    await([] { return !registered(kService); }, "Could not stop the test service");
    key(FcitxKey_space);
    expectCommit("视界");
    key(FcitxKey_BackSpace);
    key(FcitxKey_BackSpace);
    type("shijie");
    await(promoted, "Backspace penalized a learned word while paused");
    key(FcitxKey_2);
    await([&] { return !committed_.isEmpty(); }, "Cannot choose an alternative while paused");
    committed_.clear();
    for (int n = 0; n < 2; ++n) {
        type("keyi");
        key(FcitxKey_Return);
        expectCommit("keyi");
    }
    type("keyi");
    await([&] { return !candidates_.empty() && candidates_.first().second == "可以"; },
          "Paused raw commits changed in-memory preferences");
    key(FcitxKey_Escape);
    type("git ");
    expectSingleCommit("git ");
    type("nihao ");
    expectCommit("你好");
    context("Reset");
    context("DestroyIC");
    stopPopup();
    controller("Exit");
    await([] { return !registered(kFcitx); }, "Fcitx did not exit");
    require(!registered(kService), "Paused input sent learning requests to the service");
    require(preferenceCount() == 0, "Paused input changed stored preferences");
    require(readHistory() == baseline, "A correction or paused input changed libime history");
}

} // namespace modernime::test
