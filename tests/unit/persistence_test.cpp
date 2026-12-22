#include "contracts/xdg.h"
#include "language-core/pinyin_engine.h"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace fs = std::filesystem;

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
