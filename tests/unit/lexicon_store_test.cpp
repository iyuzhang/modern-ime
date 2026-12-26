#include "language-core/lexicon_store.h"

#include <QTemporaryDir>
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <limits>
#include <sqlite3.h>

TEST_CASE("lexiconStore_roundTripsManualEntries") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.upsert({.reading = "github actions", .output = "GitHub Actions",
                          .language_tag = "en", .kind = "manual", .pinned = true}));
    modernime::LexiconStore restored(":memory:");
    REQUIRE(restored.importJson(store.exportJson()));
    const auto matching = restored.matching("github actions");
    REQUIRE(matching.size() == 1);
    CHECK(matching.front().pinned);
    CHECK(matching.front().output == "GitHub Actions");
}

TEST_CASE("lexiconStore_rejectsInvalidBackup") {
    modernime::LexiconStore store(":memory:");
    REQUIRE_FALSE(store.importJson("{}"));
}

TEST_CASE("remove_rejectsStaleConfirmationAfterIdReuse") {
    modernime::LexiconStore store(":memory:");
    const auto first = store.upsert({.reading = "xuexi", .output = "学习"});
    REQUIRE(first);
    const modernime::LexemeIdentity original{first->reading, first->output};
    REQUIRE(store.remove(first->id, original));
    CHECK_FALSE(store.remove(first->id));
    const auto replacement = store.upsert({.reading = "shuru", .output = "输入"});
    REQUIRE(replacement);
    REQUIRE(replacement->id == first->id);
    CHECK_FALSE(store.remove(first->id, original));
    CHECK_FALSE(store.remove(first->id, modernime::LexemeIdentity{"shuru", "学习"}));
    CHECK_FALSE(store.remove(first->id, modernime::LexemeIdentity{"xuexi", "输入"}));
    REQUIRE(store.matching("shuru").size() == 1);
    CHECK(store.remove(replacement->id, modernime::LexemeIdentity{"shuru", "输入"}));
}

TEST_CASE("clearLearned_keepsWordsWithoutSelectionHistory") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.recordSelection("a", "自定义"));
    REQUIRE(store.recordSelection("b", "已屏蔽"));
    REQUIRE(store.upsert({.reading = "a", .output = "自定义", .kind = "manual", .pinned = true}));
    REQUIRE(store.blockEntry("b", "已屏蔽"));
    const auto original = store.list();
    REQUIRE(original.size() == 2);
    CHECK(std::all_of(original.begin(), original.end(), [](auto &e) { return e.select_count > 0; }));
    REQUIRE(store.clearLearned());
    modernime::LexiconStore restored(":memory:");
    REQUIRE(restored.importJson(store.exportJson()));
    const auto entries = restored.list();
    REQUIRE(entries.size() == 2);
    for (const auto &word : entries) {
        CHECK(word.select_count == 0);
        CHECK(word.last_selected_at == 0);
        CHECK(word.negative_count == 0);
        CHECK((word.pinned || word.blocked));
    }
}

TEST_CASE("recording selections increments learned statistics transactionally") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const auto database = std::filesystem::path(temp.path().toStdString()) / "test.db";
    modernime::LexiconStore store(database);
    REQUIRE(store.recordSelection("balala", "巴拉拉"));
    REQUIRE(store.recordSelection("balala", "巴拉拉"));
    const auto entries = store.matching("balala");
    REQUIRE(entries.size() == 1);
    REQUIRE(entries.front().kind == "learned");
    REQUIRE(entries.front().select_count == 2);
    REQUIRE(entries.front().last_selected_at > 0);
}
TEST_CASE("mixed input preferences persist globally and per application") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const auto database = std::filesystem::path(temp.path().toStdString()) / "test.db";
    modernime::LexiconStore store(database);
    REQUIRE(store.recordInputPreference("main", "code", true));
    REQUIRE(store.recordInputPreference("main", "code", false));
    const auto preferences = store.inputPreferences();
    const auto global = std::find_if(preferences.begin(), preferences.end(), [](const modernime::InputPreference &preference) { return preference.token == "main" && preference.scope.empty(); });
    const auto scoped = std::find_if(preferences.begin(), preferences.end(), [](const modernime::InputPreference &preference) { return preference.token == "main" && preference.scope == "code"; });
    REQUIRE(global != preferences.end());
    REQUIRE(scoped != preferences.end());
    REQUIRE(global->literal_count == 1);
    REQUIRE(global->chinese_count == 1);
    REQUIRE(scoped->literal_count == 1);
    REQUIRE(scoped->chinese_count == 1);
    REQUIRE(store.clearLearned());
    REQUIRE(store.inputPreferences().empty());
}
TEST_CASE("version two preference tables gain the last-choice column") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const auto database = std::filesystem::path(temp.path().toStdString()) / "test.db";
    sqlite3 *handle = nullptr;
    REQUIRE(sqlite3_open(database.c_str(), &handle) == SQLITE_OK);
    REQUIRE(sqlite3_exec(handle,
                         "CREATE TABLE schema_meta(schema_version INTEGER NOT NULL,created_at INTEGER NOT NULL);"
                         "INSERT INTO schema_meta VALUES(2,0);"
                         "CREATE TABLE input_preference(token TEXT NOT NULL,scope TEXT NOT NULL DEFAULT '',literal_count INTEGER NOT NULL DEFAULT 0,chinese_count INTEGER NOT NULL DEFAULT 0,last_selected_at INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(token,scope)) WITHOUT ROWID;",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(handle);
    modernime::LexiconStore store(database);
    REQUIRE(store.healthy());
    REQUIRE(store.recordInputPreference("main", "code", true));
    const auto preferences = store.inputPreferences();
    REQUIRE(preferences.size() == 2);
    REQUIRE(std::all_of(preferences.begin(), preferences.end(), [](const modernime::InputPreference &preference) { return preference.last_literal; }));
}

TEST_CASE("lexiconStore_penalizeUpsertsStatAndUpsertPreservesStats") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.healthy());
    REQUIRE(store.upsert({.reading = "denglu", .output = "登陆", .kind = "learned"}));
    REQUIRE(store.penalizeEntry("denglu", "登陆"));
    auto matched = store.matching("denglu");
    REQUIRE(matched.size() == 1);
    CHECK(matched.front().select_count == 0);
    CHECK(matched.front().negative_count == 1);

    REQUIRE(store.recordCommit("denglu", "登陆", "kate", false, true, 1.0));
    REQUIRE(store.recordCommit("denglu", "登陆", "kate", false, true, std::numeric_limits<double>::quiet_NaN()));
    const auto updated = store.upsert({.reading = "denglu", .output = "登陆", .kind = "learned", .base_weight = 1.0});
    REQUIRE(updated);
    CHECK(updated->select_count == 2);
    CHECK(updated->negative_count == 0);

    REQUIRE(store.upsert({.reading = "sig", .output = "签名", .kind = "manual", .pinned = false, .base_weight = 0.1}));
    REQUIRE(store.recordCommit("sig", "签名", "kate", false, true, 5.0));
    const auto manualMatched = store.matching("sig");
    REQUIRE(manualMatched.size() == 1);
    CHECK(manualMatched.front().base_weight == 0.1);

    REQUIRE(store.recordCommit("nihao", "", "kate", false, false, 0.0));
    CHECK(store.matching("nihao").empty());
}

TEST_CASE("lexiconStore_clearLearnedPreservesPinnedAndBlockedAndPrunesStale") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const auto database = std::filesystem::path(temp.path().toStdString()) / "test.db";
    {
        modernime::LexiconStore store(database);
        REQUIRE(store.healthy());
        REQUIRE(store.upsert({.reading = "pinword", .output = "固定学词", .kind = "learned", .pinned = true}));
        REQUIRE(store.blockEntry("bad", "坏词"));
        REQUIRE(store.recordCommit("stale", "过期词", "kate", false, true, 0.0));
        REQUIRE(store.recordCommit("active", "活跃词", "kate", false, true, 0.0));
        REQUIRE(store.recordCommit("active", "活跃词", "kate", false, true, 0.0));
        REQUIRE(store.recordCommit("hated", "拉踩词", "kate", false, true, 0.0));
        REQUIRE(store.penalizeEntry("hated", "拉踩词"));
        REQUIRE(store.penalizeEntry("hated", "拉踩词"));
        REQUIRE(store.penalizeEntry("hated", "拉踩词"));
    }

    sqlite3 *handle = nullptr;
    REQUIRE(sqlite3_open(database.c_str(), &handle) == SQLITE_OK);
    REQUIRE(sqlite3_exec(handle,
                         "UPDATE selection_stat SET last_selected_at=100 WHERE lexeme_id=(SELECT id FROM lexeme WHERE reading='stale');"
                         "UPDATE lexeme SET updated_at=100 WHERE reading='stale';",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(handle);

    {
        modernime::LexiconStore store(database);
        REQUIRE(store.pruneLearned(5000, 90 * 86400));
        CHECK(store.matching("stale").empty());
        CHECK(store.matching("hated").empty());
        CHECK(store.matching("active").size() == 1);

        REQUIRE(store.clearLearned());
        CHECK(store.matching("active").empty());
        CHECK(store.matching("pinword").size() == 1);
        const auto blocked = store.list("bad");
        REQUIRE(blocked.size() == 1);
        CHECK(blocked.front().blocked);
    }
}
