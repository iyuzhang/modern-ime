#include "contracts/fcitx_layout.h"

#include "contracts/xdg.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>

#include <fcitx-config/iniparser.h>
#include <fcitx-utils/unixfd.h>
#if __has_include(<fcitx-utils/standardpaths.h>)
#include <fcitx-utils/standardpaths.h>
#endif

#include <cstdio>
#include <fcntl.h>
#include <optional>
#include <sys/mman.h>
#include <unistd.h>

namespace modernime {
namespace {

constexpr auto kOverride = "Allow Overriding System XKB Settings";
constexpr auto kDisabled = "Allow Overriding System XKB Settings=False";
constexpr auto kCreated = "# Modern IME: created wayland.conf";
constexpr auto kAdded = "# Modern IME: added XKB override";
constexpr auto kPrevious = "# Modern IME: previous line: ";
constexpr qint64 kMaxConfigBytes = 256 * 1024;

struct Settings {
    QByteArray contents;
    fcitx::RawConfig options;
    bool missing = false;
};

struct Undo {
    QByteArray contents;
    bool removeFile = false;
};

std::filesystem::path addonConfigDirectory();
std::optional<Settings> readSettings(const std::filesystem::path &file);
std::optional<Undo> undoPlan(const Settings &settings);
bool createSettings(const QString &path, const QByteArray &contents);
bool updateSettings(const std::filesystem::path &file, const Settings &previous, const QByteArray &contents);

} // namespace

bool gnomeWaylandSession() {
    auto desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    if (desktop.isEmpty()) desktop = qEnvironmentVariable("DESKTOP_SESSION");
    if (!desktop.split(QLatin1Char(':')).contains(QStringLiteral("GNOME"), Qt::CaseInsensitive)) return false;
    const auto session = qgetenv("XDG_SESSION_TYPE");
    if (session == "wayland" || !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) return true;
    // Match libwayland's default socket when the session launcher omits both variables.
    const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return session.isEmpty() && !runtime.isEmpty() &&
           QFileInfo::exists(QDir(runtime).filePath(QStringLiteral("wayland-0")));
}

std::filesystem::path fcitxWaylandConfig() { return addonConfigDirectory() / "wayland.conf"; }

bool matchesClassicColors(const QVariantMap &selection, bool allowMissing) {
    const auto settings = readSettings(addonConfigDirectory() / "classicui.conf");
    if (!settings) return false;
    if (settings->missing) return allowMissing;

    // Use Fcitx's parser for the same quoting rules and localized comments as the running panel.
    const auto &options = settings->options;
    if (const auto *dark = options.valueByPath("UseDarkTheme")) {
        if ((*dark == "True") != selection.contains(QStringLiteral("DarkTheme"))) return false;
    }
    for (auto entry = selection.cbegin(); entry != selection.cend(); ++entry) {
        const auto &key = entry.key();
        const auto expected = entry.value().toString();
        if (const auto *value = options.valueByPath(key.toStdString())) {
            if (*value != expected.toStdString()) return false;
        } else if (!allowMissing) {
            // Fcitx 5.1.25 comments out implicit defaults. Also require a matching live GetConfig reply.
            const auto line = QByteArray("# ") + key.toUtf8() + '=' + expected.toUtf8();
            if (!settings->contents.split('\n').contains(line)) return false;
        }
    }
    return true;
}

bool preservesInputSources(const std::filesystem::path &file) {
    const auto settings = readSettings(file);
    if (!settings) return false;
    const auto option = settings->options.get(kOverride);
    return option && option->value() == "False";
}

bool canUndoInputSourceProtection(const std::filesystem::path &file) {
    const auto settings = readSettings(file);
    return settings && undoPlan(*settings).has_value();
}

bool undoInputSourceProtection(const std::filesystem::path &file) {
    const auto settings = readSettings(file);
    if (!settings) return false;
    const auto plan = undoPlan(*settings);
    if (!plan) return false;
    if (!plan->removeFile) return updateSettings(file, *settings, plan->contents);

    // Remove only the unchanged file we created. An empty user file can hide system defaults.
    const auto current = readSettings(file);
    return current && current->contents == settings->contents && QFile::remove(QString::fromStdString(file.string()));
}

bool preserveInputSources(const std::filesystem::path &file) {
    const auto settings = readSettings(file);
    if (!settings) return false;
    const auto option = settings->options.get(kOverride);
    if (option && option->value() == "False") return true;

    // Save the prior line next to the edit so both changes are published together.
    auto lines = settings->contents.split('\n');
    if (option) {
        if (!option->lineNumber() || option->value() != "True") return false;
        const auto index = option->lineNumber() - 1;
        if (index >= lines.size()) return false;
        const auto line = lines.at(index);
        if (!line.trimmed().startsWith(QByteArray(kOverride) + '=')) return false;
        lines[index] = QByteArray(kDisabled) + (line.endsWith('\r') ? "\r" : "");
        lines.insert(index, QByteArray(kPrevious) + line);
    } else {
        const auto cr = settings->contents.contains("\r\n") ? "\r" : "";
        lines.prepend(QByteArray(kDisabled) + cr);
        lines.prepend(QByteArray(settings->missing ? kCreated : kAdded) + cr);
    }
    const auto contents = lines.join('\n');
    if (contents.size() > kMaxConfigBytes) return false;
    const bool saved = settings->missing ? createSettings(QString::fromStdString(file.string()), contents)
                                         : updateSettings(file, *settings, contents);
    return saved && preservesInputSources(file);
}

namespace {

std::filesystem::path addonConfigDirectory() {
#if __has_include(<fcitx-utils/standardpaths.h>)
    const auto base = fcitx::StandardPaths::global().userDirectory(fcitx::StandardPathsType::PkgConfig);
#else
    const std::filesystem::path base = fcitx::StandardPath::global().userDirectory(fcitx::StandardPath::Type::PkgConfig);
#endif
    return base / "conf";
}

std::optional<Settings> readSettings(const std::filesystem::path &file) {
    if (!file.is_absolute() || QFileInfo(QString::fromStdString(file.parent_path().parent_path().string())).isSymLink()) {
        return std::nullopt;
    }
    Settings settings;
    const auto state = userFileState(file);
    if (state == UserFileState::Missing) {
        settings.missing = true;
        return settings;
    }
    if (state != UserFileState::Regular) return std::nullopt;
    const int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return std::nullopt;
    QFile input;
    if (!input.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return std::nullopt;
    }
    settings.contents = input.read(kMaxConfigBytes + 1);
    if (input.error() != QFileDevice::NoError || settings.contents.size() > kMaxConfigBytes ||
        settings.contents.contains('\0')) return std::nullopt;
    if (settings.contents.isEmpty()) return settings;
    if (::lseek(fd, 0, SEEK_SET) != 0) return std::nullopt;
    fcitx::readFromIni(settings.options, fd);
    return settings;
}

bool parseProposedSettings(Settings &settings) {
    if (settings.contents.isEmpty()) return true;
    // Parse the draft without a disk copy. Newer Fcitx versions require a real descriptor even for FILE*.
    const auto draft = fcitx::UnixFD::own(::memfd_create("modern-ime-layout", MFD_CLOEXEC));
    const auto size = settings.contents.size();
    if (!draft.isValid() || ::write(draft.fd(), settings.contents.constData(), size) != size ||
        ::lseek(draft.fd(), 0, SEEK_SET) != 0) return false;
    fcitx::readFromIni(settings.options, draft.fd());
    return true;
}

std::optional<Undo> undoPlan(const Settings &settings) {
    const auto option = settings.options.get(kOverride);
    if (!option || option->value() != "False" || option->lineNumber() < 2) return std::nullopt;
    auto lines = settings.contents.split('\n');
    const auto index = option->lineNumber() - 1;
    if (index >= lines.size()) return std::nullopt;
    const auto cr = lines.at(index).endsWith('\r') ? "\r" : "";
    if (lines.at(index) != QByteArray(kDisabled) + cr) return std::nullopt;
    const auto marker = lines.at(index - 1);
    const bool original = marker.startsWith(kPrevious);
    if (original) {
        const auto prior = marker.sliced(qstrlen(kPrevious));
        if (!prior.trimmed().startsWith(QByteArray(kOverride) + '=')) return std::nullopt;
        lines[index] = prior;
    } else {
        if (marker != QByteArray(kCreated) + cr && marker != QByteArray(kAdded) + cr) return std::nullopt;
        lines.removeAt(index);
    }
    lines.removeAt(index - 1);

    // Never expose a hidden duplicate or activate an unrelated line from a modified comment.
    Settings restored;
    restored.contents = lines.join('\n');
    if (!parseProposedSettings(restored)) return std::nullopt;
    const auto previous = restored.options.get(kOverride);
    if (original) {
        if (!previous || previous->value() != "True" || previous->lineNumber() != index) return std::nullopt;
    } else if (previous) {
        return std::nullopt;
    }
    const bool created = settings.contents == QByteArray(kCreated) + '\n' + kDisabled + '\n';
    return Undo{restored.contents, created};
}

bool createSettings(const QString &path, const QByteArray &contents) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QTemporaryFile temp(path + QStringLiteral(".XXXXXX"));
    if (!temp.open() || temp.write(contents) != contents.size() || !temp.flush()) return false;
    return ::renameat2(AT_FDCWD, QFile::encodeName(temp.fileName()).constData(),
                       AT_FDCWD, QFile::encodeName(path).constData(), RENAME_NOREPLACE) == 0;
}

bool updateSettings(const std::filesystem::path &file, const Settings &previous, const QByteArray &contents) {
    QSaveFile output(QString::fromStdString(file.string()));
    if (!output.open(QIODevice::WriteOnly) || output.write(contents) != contents.size()) return false;
    const auto current = readSettings(file);
    return current && !current->missing && current->contents == previous.contents && output.commit();
}

} // namespace
} // namespace modernime
