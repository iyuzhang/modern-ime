#include "language-core/lexicon_store.h"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

#include <string>

namespace {

std::string backup(std::string entries) {
    return R"({"format":"modern-ime-lexicon","version":1,"entries":)" + entries + "}";
}

void changeDatabase(const std::string &path, const char *sql) {
    sqlite3 *db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

} // namespace

TEST_CASE("importJson_mergesLegacyBackupsWithoutReplacingExistingEntries") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.upsert({.reading = "gongju", .output = "工具", .pinned = true}));
    REQUIRE(store.blockEntry("kefu", "客服"));
    const auto legacy = backup(R"([{"reading":"gongju","output":"工具","kind":"learned"},
                                    {"reading":"kefu","output":"客服"},
                                    {"reading":"yx","output":"邮箱 {date}"}])");
    REQUIRE(store.importJson(legacy));
    REQUIRE(store.importJson(legacy));
    REQUIRE(store.list().size() == 3);
    const auto entries = store.matching("gongju");
    REQUIRE(entries.size() == 1);
    REQUIRE(entries.front().pinned);
    REQUIRE(entries.front().kind == "manual");
    REQUIRE(store.matching("kefu").empty());
    const auto imported = store.matching("yx");
    REQUIRE(imported.size() == 1);
    REQUIRE(imported.front().select_count == 0);
    REQUIRE(imported.front().output == "邮箱 {date}");
}

TEST_CASE("exportJson_preservesSelectionStatisticsWithoutExportingApplicationHistory") {
    modernime::LexiconStore source(":memory:");
    REQUIRE(source.recordCommit("gongju", "工具", "private-app", false));
    REQUIRE(source.recordSelection("gongju", "工具"));
    REQUIRE(source.penalizeEntry("gongju", "工具"));
    const auto original = source.list().at(0);
    const auto document = source.exportJson();
    REQUIRE(document.find("private-app") == std::string::npos);
    modernime::LexiconStore restored(":memory:");
    REQUIRE(restored.importJson(document));
    REQUIRE(restored.importJson(document));
    const auto entry = restored.list().at(0);
    REQUIRE(entry.select_count == 2);
    REQUIRE(entry.negative_count == 1);
    REQUIRE(entry.last_selected_at == original.last_selected_at);
    REQUIRE(restored.inputPreferences().empty());
}

TEST_CASE("importJson_rejectsInvalidEntriesAsOneBatch") {
    modernime::LexiconStore store(":memory:");
    REQUIRE_FALSE(store.importJson(R"({"format":"modern-ime-lexicon","version":1})"));
    REQUIRE_FALSE(store.importJson(backup("{}")));
    REQUIRE_FALSE(store.importJson(backup("null")));
    REQUIRE_FALSE(store.importJson(backup(R"([{"reading":"a","output":"啊"},{"reading":"a","output":"啊"}])")));
    const std::string prefix = R"([{"reading":"ceshi","output":"测试"},)";
    const std::string badEntries[] = {
        R"({"reading":")" + std::string(257, 'a') + R"(","output":"例"})",
        R"({"reading":"a","output":")" + std::string(1025, 'a') + R"("})",
        R"({"reading":"a\u0000b","output":"例"})",
        R"({"reading":"li","output":"例","kind":"illegal"})",
        R"({"reading":"li","output":"例","blocked":"false"})",
        R"({"reading":"li","output":"例","base_weight":-1})",
        R"({"reading":"li","output":"例","negative_count":-1})",
        R"({"reading":"li","output":"例","select_count":1.5})",
        R"({"reading":"li","output":"例","last_selected_at":false})",
        "true",
    };
    for (const auto &bad : badEntries) {
        CAPTURE(bad);
        REQUIRE_FALSE(store.importJson(backup(prefix + bad + "]")));
        REQUIRE(store.list().empty());
    }
    REQUIRE(store.importJson(backup("[]")));
}

TEST_CASE("importJson_rollsBackAfterAWriteFailureAndAllowsRetry") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = dir.filePath("user.db").toStdString();
    modernime::LexiconStore store(path);
    REQUIRE(store.upsert({.reading = "a", .output = "啊", .pinned = true}));
    changeDatabase(path, "CREATE TRIGGER test_failure BEFORE INSERT ON selection_stat "
                         "BEGIN SELECT RAISE(ABORT,'test failure'); END");
    const auto document = backup(R"([{"reading":"b","output":"吧"},{"reading":"c","output":"从","select_count":1}])");
    REQUIRE_FALSE(store.importJson(document));
    REQUIRE(store.list().size() == 1);
    REQUIRE(store.matching("b").empty());
    REQUIRE(store.matching("c").empty());
    changeDatabase(path, "DROP TRIGGER test_failure");
    REQUIRE(store.importJson(document));
    REQUIRE(store.list().size() == 3);
}

TEST_CASE("exportJson_distinguishesReadFailureFromAnEmptyLexicon") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = dir.filePath("user.db").toStdString();
    modernime::LexiconStore store(path);
    REQUIRE_FALSE(store.exportJson().empty());
    REQUIRE(store.recordSelection("nihao", "你好"));
    REQUIRE(store.snapshot());
    changeDatabase(path, "DROP TABLE selection_stat");
    REQUIRE(store.exportJson().empty());
    REQUIRE_FALSE(store.tryList());
    REQUIRE_FALSE(store.snapshot());
    REQUIRE_FALSE(store.lastError().empty());
    modernime::LexiconStore unavailable(dir.path().toStdString());
    REQUIRE_FALSE(unavailable.healthy());
    REQUIRE(unavailable.exportJson().empty());
    REQUIRE_FALSE(unavailable.importJson(backup("[]")));
    REQUIRE_FALSE(unavailable.snapshot());
}

TEST_CASE("importJson_rollsBackWhenTheMergedBackupWouldExceedItsLimit") {
    modernime::LexiconStore store(":memory:");
    REQUIRE(store.recordSelection("nihao", "你好"));
    const auto before = store.exportJson();
    std::string items = "[";
    const std::string output(990, 'x');
    for (int i = 0; i < 30'000; ++i) {
        if (i != 0) items += ',';
        items += R"({"reading":")" + std::to_string(100'000 + i) + R"(","output":")" + output + R"("})";
    }
    const auto document = backup(std::move(items) + "]");
    REQUIRE(document.size() < modernime::kMaxLexiconBackupBytes);
    std::string reason;
    REQUIRE_FALSE(store.importJson(document, &reason));
    CHECK(reason == "merged lexicon exceeds backup limits");
    CHECK(store.exportJson() == before);
}

TEST_CASE("clearLearned_rollsBackAllChangesWhenHistoryCannotBeCleared") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto database = (dir.path() + "/user.db").toStdString();
    modernime::LexiconStore store(database);
    REQUIRE(store.recordCommit("nihao", "你好", "editor", false));
    REQUIRE(store.upsert({.reading = "nihao", .output = "你好", .pinned = true}));
    REQUIRE(store.recordSelection("kaishi", "开始"));
    const auto before = store.exportJson();
    changeDatabase(database,
        "CREATE TRIGGER fail_history BEFORE DELETE ON input_preference BEGIN SELECT RAISE(ABORT, 'blocked'); END");
    REQUIRE_FALSE(store.clearLearned());
    REQUIRE(store.exportJson() == before);
    CHECK_FALSE(store.inputPreferences().empty());
}
