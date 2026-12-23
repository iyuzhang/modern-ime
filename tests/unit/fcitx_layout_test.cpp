#include "contracts/fcitx_layout.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QTemporaryDir>

#include <filesystem>

namespace {

QByteArray contents(const std::filesystem::path &path) {
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

void writeFile(const std::filesystem::path &path, const QByteArray &data) {
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(data) == data.size());
}

} // namespace

TEST_CASE("preserveInputSources_createsOnlyOnRequestAndIsIdempotent") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto path = std::filesystem::path(root.path().toStdString()) / "fcitx5/conf/wayland.conf";
    CHECK_FALSE(modernime::preservesInputSources(path));
    CHECK_FALSE(std::filesystem::exists(path.parent_path()));
    REQUIRE(modernime::preserveInputSources(path));
    CHECK(contents(path) == "Allow Overriding System XKB Settings=False\n");
    const auto time = std::filesystem::last_write_time(path);
    CHECK(modernime::preserveInputSources(path));
    CHECK(std::filesystem::last_write_time(path) == time);
}

TEST_CASE("preserveInputSources_preservesUnrelatedValuesAndTheUsersLineEndings") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto path = std::filesystem::path(root.path().toStdString()) / "wayland.conf";
    const QByteArray other("# Keep me\r\nOther=12\r\n[Group]\r\nAllow Overriding System XKB Settings=True");
    for (const QByteArray &initial : {QByteArray(), QByteArray("Allow Overriding System XKB Settings=True\r\n")}) {
        writeFile(path, initial + other);
        CHECK_FALSE(modernime::preservesInputSources(path));
        REQUIRE(modernime::preserveInputSources(path));
        CHECK(contents(path) == "Allow Overriding System XKB Settings=False\r\n" + other);
    }
}

TEST_CASE("preserveInputSources_refusesLinksAndUnreadableContent") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const std::filesystem::path base(root.path().toStdString());
    const auto target = base / "existing";
    const auto path = base / "wayland.conf";
    writeFile(target, "Keep=true");
    std::filesystem::create_symlink(target, path);
    CHECK_FALSE(modernime::preserveInputSources(path));
    std::filesystem::remove(path);
    std::filesystem::create_hard_link(target, path);
    CHECK_FALSE(modernime::preserveInputSources(path));
    std::filesystem::remove(path);
    CHECK(contents(target) == "Keep=true");
    for (const QByteArray &data : {QByteArray("a\0b", 3), QByteArray(300000, 'x')}) {
        writeFile(path, data);
        CHECK_FALSE(modernime::preserveInputSources(path));
        CHECK(contents(path) == data);
    }
}

TEST_CASE("preserveInputSources_usesTheEffectiveFcitxOption") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto path = std::filesystem::path(root.path().toStdString()) / "wayland.conf";
    const QByteArray enabled("Allow Overriding System XKB Settings=True\n");
    const QByteArray disabled("Allow Overriding System XKB Settings=False\n");
    writeFile(path, enabled + disabled);
    REQUIRE(modernime::preservesInputSources(path));
    CHECK(modernime::preserveInputSources(path));
    CHECK(contents(path) == enabled + disabled);
    writeFile(path, disabled + enabled);
    CHECK_FALSE(modernime::preservesInputSources(path));
    REQUIRE(modernime::preserveInputSources(path));
    CHECK(contents(path) == disabled + disabled);
}

TEST_CASE("preserveInputSources_refusesLinkedFcitxDirectoriesAndRelativePaths") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto base = std::filesystem::path(root.path().toStdString());
    const auto target = base / "other";
    const auto pkg = base / "fcitx5";
    const auto path = pkg / "conf" / "wayland.conf";
    REQUIRE(std::filesystem::create_directory(target));
    std::filesystem::create_directory_symlink(target, pkg);
    CHECK_FALSE(modernime::preserveInputSources(path));
    CHECK(std::filesystem::is_empty(target));
    std::filesystem::remove(pkg);
    REQUIRE(std::filesystem::create_directory(pkg));
    std::filesystem::create_directory_symlink(target, pkg / "conf");
    CHECK_FALSE(modernime::preserveInputSources(path));
    CHECK(std::filesystem::is_empty(target));
    CHECK_FALSE(modernime::preserveInputSources("relative/wayland.conf"));
    CHECK(modernime::fcitxWaylandConfig().is_absolute());
}
