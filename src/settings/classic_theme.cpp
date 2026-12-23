#include "settings/classic_theme.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <algorithm>
#include <cerrno>
#include <optional>
#include <fcntl.h>
#include <stdio.h>

namespace modernime {
namespace {

using ThemeFiles = QMap<QString, QByteArray>;
struct Palette {
    QString id;
    QString name;
    QColor background;
    QColor bottom;
    QColor border;
    QColor accent;
    QColor foreground;
    QColor selected;
    QColor highlight;
    QColor badge;
    QString mascot;
};

std::optional<Palette> parsePalette(const QVariantMap &theme);
ThemeFiles renderTheme(const Palette &palette);
QString publishTheme(const QDir &parent, const QString &target, const ThemeFiles &files);

} // namespace

QVariantMap exportClassicTheme(const QVariantMap &theme, const QString &dataHome) {
    QVariantMap result{{QStringLiteral("state"), QStringLiteral("failed")}};
    const auto palette = parsePalette(theme);
    if (!palette || !QDir::isAbsolutePath(dataHome)) return result;

    QDir parent(dataHome);
    for (const auto &folder : {QStringLiteral("fcitx5"), QStringLiteral("themes")}) {
        const auto path = parent.filePath(folder);
        if (QFileInfo(path).isSymLink() || !parent.mkpath(folder)) return result;
        parent.setPath(path);
    }
    const QString target = parent.filePath(QStringLiteral("modern-ime-") + palette->id);
    result.insert(QStringLiteral("path"), target);
    result.insert(QStringLiteral("name"), palette->name);
    result.insert(QStringLiteral("state"), publishTheme(parent, target, renderTheme(*palette)));
    return result;
}

namespace {

std::optional<Palette> parsePalette(const QVariantMap &theme) {
    const auto id = theme.value(QStringLiteral("id")).toString();
    static const QRegularExpression validId(QStringLiteral("\\A[a-z][a-z0-9-]{0,31}\\z"));
    if (!validId.match(id).hasMatch()) return std::nullopt;
    auto words = id.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    for (auto &word : words) word[0] = word.at(0).toUpper();

    const auto color = [&theme](const char *key) {
        return QColor::fromString(theme.value(QString::fromLatin1(key)).toString());
    };
    const auto mascot = theme.value(QStringLiteral("mascot")).toString();
    static const QRegularExpression resource(QStringLiteral("\\A[a-z-]+-mascot[.]png\\z"));
    if (!mascot.isEmpty() && !resource.match(mascot).hasMatch()) return std::nullopt;

    const Palette palette{id, QStringLiteral("Modern IME · ") + words.join(QLatin1Char(' ')),
                          color("bgTop"), color("bgBottom"), color("border"), color("accent"),
                          color("candidate"), color("selected"), color("selTop"), color("badgeText"), mascot};
    for (const auto &value : {palette.background, palette.bottom, palette.border, palette.accent,
                              palette.foreground, palette.selected, palette.highlight, palette.badge}) {
        if (!value.isValid() || value.alpha() != 255) return std::nullopt;
    }
    return palette;
}

QByteArray png(const QImage &image) {
    QBuffer buffer;
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) return {};
    return buffer.data();
}

QByteArray roundedPanel(int radius, const QColor &top, const QColor &bottom, const QColor &edge) {
    // Classic UI stretches the center, keeping the margins of each rounded corner intact.
    const int side = 4 * radius;
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient gradient(0, 0, 0, side);
    gradient.setColorAt(0, top);
    gradient.setColorAt(1, bottom);
    painter.setPen(QPen(edge, 1.0));
    painter.setBrush(gradient);
    painter.drawRoundedRect(QRectF(0.5, 0.5, side - 1, side - 1), radius, radius);
    painter.end();
    return png(image);
}

QByteArray mark(int size, const QColor &color, const QPolygonF &points) {
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(points);
    painter.end();
    return png(image);
}

ThemeFiles renderTheme(const Palette &palette) {
    QFile file(QStringLiteral(":/fcitx5/classic-theme.conf.in"));
    if (!file.open(QFile::ReadOnly)) return {};
    auto config = file.readAll();
    config.replace("@NAME@", palette.name.toUtf8());
    config.replace("@FG@", palette.foreground.name().toLatin1());
    config.replace("@BG@", palette.background.name().toLatin1());
    config.replace("@BORDER@", palette.border.name().toLatin1());
    config.replace("@ACCENT@", palette.accent.name().toLatin1());
    config.replace("@SELECTED@", palette.selected.name().toLatin1());
    config.replace("@HIGHLIGHT@", palette.highlight.name().toLatin1());
    config.replace("@BADGE@", palette.badge.name().toLatin1());

    ThemeFiles files;
    if (palette.mascot.isEmpty()) {
        config.replace("@RIGHT@", "6");
        config.replace("@OVERLAY@", "");
    } else {
        // Reserve the full width of the illustration beyond the candidates and paging controls.
        const QImage image(QStringLiteral(":/themes/") + palette.mascot);
        if (image.isNull()) return {};
        const auto mascot = image.scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        files.insert(QStringLiteral("mascot.png"), png(mascot));
        config.replace("@RIGHT@", QByteArray::number(mascot.width() + 6));
        config.replace("@OVERLAY@", "Overlay=mascot.png\nGravity=Center Right\nOverlayOffsetX=3\n"
                                    "OverlayOffsetY=0\nHideOverlayIfOversize=True\n");
    }
    files.insert(QStringLiteral("theme.conf"), config);
    files.insert(QStringLiteral("panel.png"), roundedPanel(10, palette.background, palette.bottom, palette.border));
    files.insert(QStringLiteral("selected.png"), roundedPanel(6, palette.highlight, palette.highlight, palette.accent));
    files.insert(QStringLiteral("prev.png"), mark(24, palette.accent, {{14, 7}, {9, 12}, {14, 17}}));
    files.insert(QStringLiteral("next.png"), mark(24, palette.accent, {{10, 7}, {15, 12}, {10, 17}}));
    files.insert(QStringLiteral("check.png"), mark(16, palette.accent, {{3, 8}, {6, 11}, {13, 4}}));
    files.insert(QStringLiteral("submenu.png"), mark(16, palette.foreground, {{6, 4}, {10, 8}, {6, 12}}));
    return files;
}

bool matchesTheme(const QDir &target, const ThemeFiles &files) {
    for (const auto &[name, content] : files.asKeyValueRange()) {
        const QFileInfo info(target.filePath(name));
        if (!info.isFile() || info.isSymLink() || info.size() != content.size()) return false;
        QFile file(info.absoluteFilePath());
        if (!file.open(QFile::ReadOnly) || file.read(content.size() + 1) != content) return false;
    }
    return true;
}

QString publishTheme(const QDir &parent, const QString &target, const ThemeFiles &files) {
    const auto failed = QStringLiteral("failed");
    if (files.isEmpty() || std::any_of(files.cbegin(), files.cend(), [](const auto &file) { return file.isEmpty(); })) {
        return failed;
    }
    const QFileInfo info(target);
    if (info.isSymLink() || info.exists()) {
        return !info.isSymLink() && info.isDir() && matchesTheme(QDir(target), files)
            ? QStringLiteral("unchanged") : QStringLiteral("conflict");
    }

    QTemporaryDir staging(parent.filePath(QStringLiteral(".modern-ime-XXXXXX")));
    if (!staging.isValid()) return failed;
    for (const auto &[name, content] : files.asKeyValueRange()) {
        QFile file(staging.filePath(name));
        if (!file.open(QFile::WriteOnly | QFile::NewOnly) || file.write(content) != content.size() || !file.flush()) {
            return failed;
        }
    }
    // Publish all files together and refuse to replace a concurrently created theme.
    if (::renameat2(AT_FDCWD, QFile::encodeName(staging.path()).constData(),
                    AT_FDCWD, QFile::encodeName(target).constData(), RENAME_NOREPLACE) != 0) {
        return errno == EEXIST ? QStringLiteral("conflict") : failed;
    }
    staging.setAutoRemove(false);
    return QStringLiteral("created");
}

} // namespace
} // namespace modernime
