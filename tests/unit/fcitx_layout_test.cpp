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
    CHECK(contents(path).endsWith("Allow Overriding System XKB Settings=False\n"));
    const auto time = std::filesystem::last_write_time(path);
    CHECK(modernime::preserveInputSources(path));
    CHECK(std::filesystem::last_write_time(path) == time);
    CHECK(modernime::canUndoInputSourceProtection(path));
    REQUIRE(modernime::undoInputSourceProtection(path));
    CHECK_FALSE(std::filesystem::exists(path));
    CHECK_FALSE(modernime::undoInputSourceProtection(path));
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
        CHECK(contents(path).endsWith("Allow Overriding System XKB Settings=False\r\n" + other));
        REQUIRE(modernime::undoInputSourceProtection(path));
        CHECK(contents(path) == initial + other);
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
    CHECK_FALSE(modernime::canUndoInputSourceProtection(path));
    CHECK_FALSE(modernime::undoInputSourceProtection(path));
    writeFile(path, disabled + enabled);
    CHECK_FALSE(modernime::preservesInputSources(path));
    REQUIRE(modernime::preserveInputSources(path));
    CHECK(modernime::preservesInputSources(path));
    REQUIRE(modernime::undoInputSourceProtection(path));
    CHECK(contents(path) == disabled + enabled);
}

TEST_CASE("Undoing input source protection preserves later edits and the original file") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto path = std::filesystem::path(root.path().toStdString()) / "wayland.conf";
    const QByteArray other("Foo=1\n[Group]\nAllow Overriding System XKB Settings=True\n");
    REQUIRE(modernime::preserveInputSources(path));
    writeFile(path, contents(path) + other);
    REQUIRE(modernime::undoInputSourceProtection(path));
    CHECK(contents(path) == other);
    for (const QByteArray &before : {QByteArray(), QByteArray("  Allow Overriding System XKB Settings=\"True\""),
                                     QByteArray("# custom\nAllow Overriding System XKB Settings=True\n")}) {
        writeFile(path, before);
        REQUIRE(modernime::preserveInputSources(path));
        writeFile(path, "Another=2\n" + contents(path));
        REQUIRE(modernime::undoInputSourceProtection(path));
        CHECK(contents(path) == "Another=2\n" + before);
        CHECK_FALSE(modernime::canUndoInputSourceProtection(path));
    }
    writeFile(path, {});
    REQUIRE(modernime::preserveInputSources(path));
    REQUIRE(modernime::undoInputSourceProtection(path));
    CHECK(contents(path).isEmpty());
}

TEST_CASE("Undoing input source protection requires the effective line and its marker") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto base = std::filesystem::path(root.path().toStdString());
    const auto path = base / "wayland.conf";
    const QByteArray enabled("Allow Overriding System XKB Settings=True\n");
    const QByteArray disabled("Allow Overriding System XKB Settings=False\n");
    REQUIRE(modernime::preserveInputSources(path));
    const auto marked = contents(path);
    for (const auto &changed : {disabled, enabled + marked, marked + disabled, marked + enabled, marked + marked,
                                QByteArray(marked).replace(disabled, "# moved\n" + disabled),
                                QByteArray(marked).replace(disabled, enabled)}) {
        writeFile(path, changed);
        CHECK_FALSE(modernime::canUndoInputSourceProtection(path));
        CHECK_FALSE(modernime::undoInputSourceProtection(path));
        CHECK(contents(path) == changed);
    }
    writeFile(path, marked);
    std::filesystem::create_hard_link(path, base / "link");
    CHECK_FALSE(modernime::undoInputSourceProtection(path));
    CHECK(contents(path) == marked);
}

TEST_CASE("Input source protection leaves room for the undo record before publishing") {
    QTemporaryDir root;
    REQUIRE(root.isValid());
    const auto path = std::filesystem::path(root.path().toStdString()) / "wayland.conf";
    const QByteArray full(256 * 1024 - 8, '#');
    writeFile(path, full);
    CHECK_FALSE(modernime::preserveInputSources(path));
    CHECK(contents(path).compare(full) == 0);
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
