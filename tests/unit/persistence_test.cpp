#include "contracts/xdg.h"
#include "language-core/language_core.h"
#include "language-core/lexicon_store.h"
#include "language-core/pinyin_engine.h"

#include <libime/pinyin/pinyindictionary.h>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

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
