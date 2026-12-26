#include "settings/classic_theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJSEngine>
#include <QTemporaryDir>

#include <cstdio>
#include <stdexcept>

namespace {

void check(bool ok, const char *reason);
QVariantList palettes(const QString &path);
void checkTheme(const QVariantMap &theme, const QString &directory);
void checkConflicts(const QVariantMap &theme, const QString &directory);

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        check(argc == 2, "Expected the path to CandidateThemes.js");
        QTemporaryDir root;
        check(root.isValid(), "Temporary directory creation failed");
        const QString directory = root.filePath(QStringLiteral("本机 data"));
        const auto themes = palettes(QString::fromLocal8Bit(argv[1]));
        check(themes.size() == 16, "Missing a built-in theme");
        for (const auto &theme : themes) checkTheme(theme.toMap(), directory);
        checkConflicts(themes.constFirst().toMap(), directory);
        std::puts("Exported the 16 built-in palettes and preserved existing themes.");
    } catch (const std::exception &error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}

namespace {

void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

QVariantList palettes(const QString &path) {
    QFile file(path);
    check(file.open(QFile::ReadOnly), "Cannot read theme definitions");
    QJSEngine js;
    js.installExtensions(QJSEngine::TranslationExtension);
    const auto script = QString::fromUtf8(file.readAll()).remove(QStringLiteral(".pragma library"));
    const auto value = js.evaluate(script + QStringLiteral("\nthemes"), path);
    check(!value.isError() && value.isArray(), "Could not load the built-in palettes");
    return value.toVariant().toList();
}

void checkTheme(const QVariantMap &theme, const QString &directory) {
    const auto result = modernime::exportClassicTheme(theme, directory);
    check(result.value("state") == "created", "Failed to export a built-in theme");
    const QDir target(result.value("path").toString());
    check(target.dirName() == QStringLiteral("modern-ime-") + theme.value("id").toString(), "Wrong directory");
    QFile file(target.filePath("theme.conf"));
    check(file.open(QIODevice::ReadOnly), "Missing theme definition");
    const auto config = file.readAll();
    check(!config.contains('@') && config.contains(result.value("name").toString().toUtf8()), "Unexpanded fields");
    check(config.contains(theme.value("candidate").toByteArray()), "Missing text color");
    check(config.contains(theme.value("selected").toByteArray()), "Missing selected text color");
    for (const auto *asset : {"panel.png", "selected.png", "next.png", "prev.png", "check.png", "submenu.png"}) {
        const QImage image(target.filePath(QString::fromLatin1(asset)));
        check(!image.isNull() && image.hasAlphaChannel() && image.pixelColor(0, 0).alpha() == 0, "Invalid theme image");
        check(config.contains(QByteArray("Image=") + asset), "Unreferenced theme asset");
    }
    const QImage mascot(target.filePath("mascot.png"));
    if (theme.value("mascot").toString().isEmpty()) {
        check(mascot.isNull() && !config.contains("Overlay="), "Unexpected illustration");
    } else {
        check(mascot.size() == QSize(56, 56) && mascot.hasAlphaChannel(), "Missing illustration");
        check(config.contains("Overlay=mascot.png") && config.contains("Gravity=Center Right"), "Misplaced illustration");
        check(config.contains("Right=62") && config.contains("HideOverlayIfOversize=True"), "Missing reserved space");
    }
    check(modernime::exportClassicTheme(theme, directory).value("state") == "unchanged", "Non-idempotent export");
}

void checkConflicts(const QVariantMap &theme, const QString &directory) {
    auto invalid = theme;
    invalid.insert("id", QStringLiteral("../foreign"));
    check(modernime::exportClassicTheme(invalid, directory).value("state") == "failed", "Accepted a path as an ID");
    invalid = theme;
    invalid.insert("accent", QStringLiteral("#112233\nName=Other"));
    check(modernime::exportClassicTheme(invalid, directory).value("state") == "failed", "Accepted an invalid color");

    invalid = theme;
    invalid.insert("mascot", QStringLiteral("../icons/modern-ime.svg"));
    check(modernime::exportClassicTheme(invalid, directory).value("state") == "failed", "Accepted a resource path");

    const auto target = modernime::exportClassicTheme(theme, directory).value("path").toString();
    QFile config(QDir(target).filePath("theme.conf"));
    check(config.open(QIODevice::WriteOnly | QIODevice::Append), "Cannot change local theme");
    check(config.write("# private edits\n") > 0, "Cannot update local theme");
    config.close();
    check(modernime::exportClassicTheme(theme, directory).value("state") == "conflict", "Replaced a customized theme");
    check(config.open(QIODevice::ReadOnly) && config.readAll().endsWith("# private edits\n"), "Lost local edits");
    config.close();
    const auto local = target + QStringLiteral("-local");
    check(QDir().rename(target, local) && QFile::link(local, target), "Cannot create theme link");
    check(modernime::exportClassicTheme(theme, directory).value("state") == "conflict", "Followed theme directory link");
    const auto second = directory + QStringLiteral("/other");
    check(QDir().mkpath(second) && QFile::link(local, second + "/fcitx5"), "Cannot create parent link");
    check(modernime::exportClassicTheme(theme, second).value("state") == "failed", "Followed parent link");
    check(!QFile::exists(local + "/themes"), "Created a theme through a link");
}

} // namespace
