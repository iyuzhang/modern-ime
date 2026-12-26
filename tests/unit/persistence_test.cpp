#include "contracts/xdg.h"
#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include "language-core/pinyin_engine.h"

#include <libime/pinyin/pinyindictionary.h>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

std::string dictionaryText(const fs::path &root) {
    libime::PinyinDictionary dictionary;
    constexpr auto user = libime::PinyinDictionary::UserDict;
    dictionary.load(user, (root / "libime/user.dict").c_str(), libime::PinyinDictFormat::Binary);
    std::ostringstream entries;
    dictionary.save(user, entries, libime::PinyinDictFormat::Text);
    return entries.str();
}

std::string modelFile(const fs::path &file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

}

TEST_CASE("ensureXdgDirectories_securesOnlyTheApplicationDirectories") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const modernime::XdgPaths paths{root / "config", root / "data", root / "state", root / "cache", root / "run"};
    fs::create_directory(paths.data);
    fs::permissions(paths.data, fs::perms::all);
    const auto parent = fs::status(root).permissions();
    REQUIRE(modernime::ensureXdgDirectories(paths));
    REQUIRE(modernime::ensureXdgDirectories(paths));
    for (auto child : {paths.config, paths.data, paths.state, paths.cache, paths.runtime, paths.data / "libime"}) {
        REQUIRE(fs::status(child).permissions() == fs::perms::owner_all);
    }
    REQUIRE(fs::status(root).permissions() == parent);
}

TEST_CASE("ensureXdgDirectories_doesNotChangeTargetsOfDirectoryLinks") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const modernime::XdgPaths paths{root / "config", root / "data", root / "state", root / "cache", root / "run"};
    fs::create_directory(root / "separate");
    fs::permissions(root / "separate", fs::perms::all);
    fs::create_directory_symlink(root / "separate", paths.data);
    REQUIRE_FALSE(modernime::ensureXdgDirectories(paths));
    REQUIRE(fs::status(root / "separate").permissions() == fs::perms::all);
}

TEST_CASE("lexiconStore_createsPrivateFilesWithoutChangingExistingModes") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    fs::create_directory(root / "storage");
    fs::create_directory_symlink(root / "storage", root / "data");
    const auto path = root / "data" / "user.db";
    const auto privateMode = fs::perms::owner_read | fs::perms::owner_write;
    {
        modernime::LexiconStore store(path);
        REQUIRE(store.healthy());
        REQUIRE(store.recordSelection("nihao", "你好"));
        modernime::LexiconStore second(path);
        REQUIRE(second.healthy());
        REQUIRE(second.list().size() == 1);
        for (const auto *name : {"user.db", "user.db-wal", "user.db-shm"}) {
            CAPTURE(name);
            CHECK(fs::status(root / "storage" / name).permissions() == privateMode);
        }
    }
    const auto existingMode = privateMode | fs::perms::group_read;
    fs::permissions(path, existingMode);
    modernime::LexiconStore reopened(path);
    REQUIRE(reopened.healthy());
    REQUIRE(reopened.list().size() == 1);
    REQUIRE(fs::status(path).permissions() == existingMode);
}

TEST_CASE("lexiconStore_recoversAfterAnInitialWriterReleasesTheDatabase") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto database = dir.filePath("user.db").toStdString();
    sqlite3 *writer = nullptr;
    const int opened = sqlite3_open(database.c_str(), &writer);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> connection(writer, sqlite3_close);
    REQUIRE(opened == SQLITE_OK);
    REQUIRE(sqlite3_exec(writer, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) == SQLITE_OK);

    SECTION("transient lock") {
        auto opening = std::async(std::launch::async, [&] {
            return std::make_unique<modernime::LexiconStore>(database);
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        REQUIRE(sqlite3_exec(writer, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
        const auto store = opening.get();
        REQUIRE(store->healthy());
        REQUIRE(store->lastError().empty());
        REQUIRE(store->recordSelection("nihao", "你好"));
    }
    SECTION("persistent lock") {
        modernime::LexiconStore blocked(database);
        REQUIRE_FALSE(blocked.healthy());
        REQUIRE_FALSE(blocked.lastError().empty());
        REQUIRE_FALSE(blocked.recordSelection("nihao", "你好"));
        REQUIRE(sqlite3_exec(writer, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
        modernime::LexiconStore recovered(database);
        REQUIRE(recovered.healthy());
        REQUIRE(recovered.list().empty());
    }
}

TEST_CASE("lexiconStore_startsTwoWritersDuringAConcurrentReadOrWalWrite") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto database = dir.filePath("user.db").toStdString();
    sqlite3 *peer = nullptr;
    const int opened = sqlite3_open(database.c_str(), &peer);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> connection(peer, sqlite3_close);
    REQUIRE(opened == SQLITE_OK);
    SECTION("reader during the first journal mode change") {
        REQUIRE(sqlite3_exec(peer, "BEGIN; SELECT count(*) FROM sqlite_master", nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    SECTION("writer while opening an existing WAL database") {
        REQUIRE(sqlite3_exec(peer, "PRAGMA journal_mode=WAL; BEGIN IMMEDIATE", nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    auto record = [&](const char *reading, const char *output) {
        modernime::LexiconStore store(database);
        return store.healthy() && store.lastError().empty() && store.recordSelection(reading, output);
    };
    auto engine = std::async(std::launch::async, record, "nihao", "你好");
    auto service = std::async(std::launch::async, record, "shijie", "世界");
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    REQUIRE(sqlite3_exec(peer, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(engine.get());
    REQUIRE(service.get());
    REQUIRE(sqlite3_exec(peer, "SELECT count(*) FROM lexeme", nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt *statement = nullptr;
    REQUIRE(sqlite3_prepare_v2(peer, "PRAGMA journal_mode", -1, &statement, nullptr) == SQLITE_OK);
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> mode(statement, sqlite3_finalize);
    REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
    REQUIRE(std::string(reinterpret_cast<const char *>(sqlite3_column_text(statement, 0))) == "wal");
    mode.reset();
    modernime::LexiconStore reopened(database);
    const auto words = reopened.list();
    REQUIRE(words.size() == 2);
    CHECK(words[0].select_count == 1);
    CHECK(words[1].select_count == 1);
}

TEST_CASE("lexiconStore_keepsUnrecognizedFilesIntact") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = dir.filePath("user.db").toStdString();
    std::ofstream(path) << "unrecognized";
    modernime::LexiconStore store(path);
    REQUIRE_FALSE(store.healthy());
    REQUIRE_FALSE(store.lastError().empty());
    REQUIRE(modelFile(path) == "unrecognized");
}

TEST_CASE("lexiconStore_preservesOtherFilesWhenAProfileContainsLinks") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const auto target = root / "separate";
    const auto path = root / "user.db";
    fs::create_symlink(target, path);
    CHECK_FALSE(modernime::LexiconStore(path).healthy());
    CHECK_FALSE(fs::exists(target));
    REQUIRE(fs::remove(path));
    std::ofstream(target) << "unrelated";
    fs::create_hard_link(target, path);
    CHECK_FALSE(modernime::LexiconStore(path).healthy());
    REQUIRE(fs::remove(path));
    for (const auto *suffix : {"-shm", "-wal", "-journal"}) {
        CAPTURE(suffix);
        const auto linked = fs::path(path.string() + suffix);
        fs::create_symlink(target, linked);
        CHECK_FALSE(modernime::LexiconStore(path).healthy());
        CHECK(fs::is_symlink(linked));
        CHECK(modelFile(target) == "unrelated");
        fs::remove(linked);
    }
}

TEST_CASE("saveUserModel_doesNotPublishThroughExistingOrDanglingLinks") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const auto model = root / "libime";
    fs::create_directory(model);
    const auto target = root / "outside";
    for (const auto *name : {"user.dict", "user.history", ".model_v2"}) {
        CAPTURE(name);
        for (bool exists : {false, true}) {
            CAPTURE(exists);
            if (exists) std::ofstream(target) << "not a model";
            fs::create_symlink(target, model / name);
            {
                modernime::PinyinEngine engine("/usr/share/libime/sc.dict", model);
                REQUIRE(engine.ready());
                engine.learnWord("ni'hao", "你好", {"你好"});
                engine.saveUserModel();
            }
            CHECK(fs::is_symlink(model / name));
            CHECK(fs::exists(target) == exists);
            if (exists) CHECK(modelFile(target) == "not a model");
            fs::remove(target);
            fs::remove_all(model);
            fs::create_directory(model);
        }
    }
}

TEST_CASE("saveUserModel_preservesRestoredFilesAfterAnIncompleteStartup") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const auto model = root / "libime";
    const auto dictionary = model / "user.dict";
    const auto history = model / "user.history";
    {
        modernime::PinyinEngine engine("/usr/share/libime/sc.dict", model);
        REQUIRE(engine.ready());
        engine.learnWord("ni'hao", "你好", {"你好"});
    }
    const auto originalDict = modelFile(dictionary);
    const auto originalHistory = modelFile(history);
    REQUIRE_FALSE(originalDict.empty());
    REQUIRE_FALSE(originalHistory.empty());
    fs::rename(dictionary, root / "original");
    fs::create_directory(dictionary);
    {
        modernime::PinyinEngine engine("/usr/share/libime/sc.dict", model);
        REQUIRE(engine.ready());
        engine.setPersistenceEnabled(true);
        engine.learnWord("shi'jie", "世界", {"世界"});
        fs::remove(dictionary);
        fs::rename(root / "original", dictionary);
        engine.saveUserModel();
    }
    REQUIRE(modelFile(dictionary) == originalDict);
    REQUIRE(modelFile(history) == originalHistory);
    {
        modernime::PinyinEngine engine("/usr/share/libime/sc.dict", model);
        engine.learnWord("shi'jie", "世界", {"世界"});
    }
    REQUIRE(modelFile(history) != originalHistory);
}

TEST_CASE("saveUserModel_retriesWhenAStorageFailureIsResolved") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path model = fs::path(dir.path().toStdString()) / "libime";
    modernime::PinyinEngine engine("/usr/share/libime/sc.dict", model);
    REQUIRE(engine.ready());
    fs::create_directories(model / "user.history");
    engine.learnWord("ni'hao", "你好", {"你好"});
    engine.saveUserModel();
    REQUIRE_FALSE(fs::exists(model / ".model_v2"));
    REQUIRE(fs::remove(model / "user.history"));
    engine.saveUserModel();
    REQUIRE(fs::file_size(model / "user.history") > 0);
    REQUIRE(fs::file_size(model / "user.dict") > 0);
    REQUIRE(fs::exists(model / ".model_v2"));
    for (const auto &file : fs::directory_iterator(model)) {
        REQUIRE(file.status().permissions() == (fs::perms::owner_read | fs::perms::owner_write));
    }
}

TEST_CASE("refreshUserLexicon_removesDeletedWordsFromTheRunningAndPersistedDictionary") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    modernime::LanguageCore language(root / "user.db");
    REQUIRE(language.ready());
    auto &store = language.lexicon();
    const auto word = store.upsert({.reading = "men'gui", .output = "门龟"});
    REQUIRE(word);
    REQUIRE(store.upsert({.reading = "yun'ya", .output = "云鸭"}));
    language.refreshUserLexicon();
    language.saveUserModel();
    REQUIRE(dictionaryText(root).find("门龟") != std::string::npos);
    REQUIRE(store.remove(word->id));
    language.refreshUserLexicon();
    language.saveUserModel();
    const auto entries = dictionaryText(root);
    REQUIRE(entries.find("门龟") == std::string::npos);
    REQUIRE(entries.find("云鸭") != std::string::npos);
}

TEST_CASE("refreshUserLexicon_keepsRealShuangpinSyllablesAndReconcilesOfflineEdits") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    const auto database = root / "user.db";
    {
        modernime::LanguageCore language(database);
        REQUIRE(language.ready());
        auto &store = language.lexicon();
        REQUIRE(store.upsert({.reading = "men'gui", .output = "门龟"}));
        language.refreshUserLexicon();
        REQUIRE(store.recordCommit("m;ya", "明鸭", "test", false, true, 1.0));
        language.learnInMemory("m;ya", "ming'ya", "明鸭", "test", false, {"明鸭"}, true, true, 1.0);
        language.saveUserModel();
        const auto initial = dictionaryText(root);
        REQUIRE(initial.find("门龟") != std::string::npos);
        REQUIRE(initial.find("明鸭 ming'ya") != std::string::npos);
    }
    {
        modernime::LexiconStore offline(database);
        REQUIRE(offline.blockEntry("men'gui", "门龟"));
    }
    {
        modernime::LanguageCore language(database);
        language.saveUserModel();
        const auto updated = dictionaryText(root);
        REQUIRE(updated.find("门龟") == std::string::npos);
        REQUIRE(updated.find("明鸭 ming'ya") != std::string::npos);
        REQUIRE(language.lexicon().penalizeEntry("m;ya", "明鸭"));
        language.refreshUserLexicon();
        language.saveUserModel();
        REQUIRE(dictionaryText(root).find("明鸭") == std::string::npos);
    }
}

TEST_CASE("refreshUserLexicon_preservesLegacyModelsWhenTheDatabaseIsUnavailable") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    fs::create_directory(root / "user.db");
    fs::create_directory(root / "libime");
    std::ofstream(root / "libime/user.dict") << "dictionary";
    std::ofstream(root / "libime/user.history") << "history";
    {
        modernime::LanguageCore language(root / "user.db");
        REQUIRE_FALSE(language.ready());
        language.learnInMemory("nihao", "ni'hao", "你好", "test", false, {"你好"}, true, true, 1.0);
        language.refreshUserLexicon();
        language.saveUserModel();
    }
    REQUIRE_FALSE(fs::exists(root / "libime/.model_v2"));
    REQUIRE(modelFile(root / "libime/user.dict") == "dictionary");
    REQUIRE(modelFile(root / "libime/user.history") == "history");
}

TEST_CASE("refreshUserLexicon_preservesDistinctReadingsWithoutGuessingAbbreviations") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const fs::path root(dir.path().toStdString());
    modernime::LanguageCore language(root / "user.db");
    auto &store = language.lexicon();
    REQUIRE(store.upsert({.reading = "mengui", .output = "门龟"}));
    const auto first = store.upsert({.reading = "chong'xing", .output = "重行"});
    REQUIRE(first);
    REQUIRE(store.upsert({.reading = "zhong'xing", .output = "重行"}));
    REQUIRE(store.upsert({.reading = "gdx", .output = "过东西"}));
    REQUIRE(store.upsert({.reading = "fangan", .output = "方案"}));
    language.refreshUserLexicon();
    language.saveUserModel();
    const auto entries = dictionaryText(root);
    REQUIRE(entries.find("门龟 men'gui") != std::string::npos);
    REQUIRE(entries.find("重行 chong'xing") != std::string::npos);
    REQUIRE(entries.find("重行 zhong'xing") != std::string::npos);
    REQUIRE(entries.find("过东西") == std::string::npos);
    REQUIRE(entries.find("方案") == std::string::npos);
    REQUIRE(language.candidates("gdx", 5).front().text == "过东西");
    REQUIRE(language.candidates("fangan", 5).front().text == "方案");
    REQUIRE(store.remove(first->id));
    language.refreshUserLexicon();
    language.saveUserModel();
    const auto remaining = dictionaryText(root);
    REQUIRE(remaining.find("重行 chong'xing") == std::string::npos);
    REQUIRE(remaining.find("重行 zhong'xing") != std::string::npos);
}
