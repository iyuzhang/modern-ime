#include "settings/gnome_login.h"

#include "contracts/fcitx_bus.h"
#include "contracts/fcitx_layout.h"
#include "contracts/xdg.h"

#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <unistd.h>

namespace modernime::gnomelogin {
namespace {

QString entryPath() {
    return QString::fromStdString((xdgPaths().config.parent_path() / "autostart/modern-ime-fcitx5.desktop").string());
}

QString startupCommand(const QString &name) {
    const auto path = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("autostart/") + name);
    if (path.isEmpty() || !QFileInfo(path).isFile()) return {};
    const QSettings entry(path, QSettings::IniFormat);
    if (entry.value(QStringLiteral("Desktop Entry/Hidden")).toBool() ||
        !entry.value(QStringLiteral("Desktop Entry/X-GNOME-Autostart-enabled"), true).toBool()) return {};
    return entry.value(QStringLiteral("Desktop Entry/Exec")).toString();
}

bool gnomeWayland() {
    return qgetenv("XDG_SESSION_TYPE") == "wayland" && gnomeWaylandSession();
}

QByteArray desktopEntry() {
    auto path = QCoreApplication::applicationFilePath().toUtf8();
    if (!path.startsWith('/') || path.contains('\n') || path.contains('\r') || path.contains('=')) return {};
    // Escape the quoted Exec argument first, then the desktop-entry string.
    auto command = path;
    command.replace("\\", "\\\\").replace("\"", "\\\"").replace("`", "\\`").replace("$", "\\$");
    command.replace("%", "%%").replace("\\", "\\\\");
    path.replace("\\", "\\\\");
    return QByteArray("[Desktop Entry]\nType=Application\nName=Fcitx 5 for Modern IME\n"
                      "Name[zh_CN]=为 Modern 输入法启动 Fcitx 5\nOnlyShowIn=GNOME;\n"
                      "StartupNotify=false\nTryExec=") + path + "\nExec=\"" + command + "\" --gnome-autostart\n";
}

bool otherLauncher() {
    return !startupCommand(QStringLiteral("org.fcitx.Fcitx5.desktop")).isEmpty() ||
           !startupCommand(QStringLiteral("fcitx5.desktop")).isEmpty();
}

bool canManageLogin() {
    // Respect im-config on desktops where it still runs at Wayland login.
    // Its profile hook can run even when im-launch.desktop is hidden.
    if (qgetenv("IM_CONFIG_PHASE") != "1") {
        return !startupCommand(QStringLiteral("im-launch.desktop")).contains(QStringLiteral("im-launch"));
    }
    // Keep the stock IBus environment so confined GTK apps can use Wayland.
    const QFileInfo choice(QDir::home().filePath(QStringLiteral(".xinputrc")));
    return !choice.exists() && !choice.isSymLink() && qgetenv("XMODIFIERS") == "@im=ibus" &&
           qgetenv("QT_IM_MODULE") == "ibus" && !qEnvironmentVariableIsSet("QT_IM_MODULES") &&
           !qEnvironmentVariableIsSet("GTK_IM_MODULE");
}

} // namespace

State state() {
    if (!gnomeWayland()) return State::Unavailable;
    const QFileInfo info(entryPath());
    if (info.isSymLink() || QFileInfo(info.absolutePath()).isSymLink()) return State::Conflict;
    if (!info.exists()) {
        if (otherLauncher()) return State::External;
        return canManageLogin() ? State::Off : State::Unavailable;
    }
    QFile file(info.absoluteFilePath());
    const auto expected = desktopEntry();
    if (!info.isFile() || info.ownerId() != getuid() || expected.isEmpty() || info.size() != expected.size() ||
        !file.open(QIODevice::ReadOnly) || file.readAll() != expected) return State::Conflict;
    return canManageLogin() && !otherLauncher() ? State::Enabled : State::Paused;
}

bool setEnabled(bool enabled) {
    const auto path = entryPath();
    const auto current = state();
    if (!enabled) return (current == State::Enabled || current == State::Paused) && QFile::remove(path);
    if (current != State::Off || !preservesInputSources(fcitxWaylandConfig())) return false;
    const auto entry = desktopEntry();
    const auto folder = QFileInfo(path).absolutePath();
    if (entry.isEmpty() || !QDir().mkpath(folder)) return false;
    // Publish a complete launcher without replacing anything created since the prompt.
    QTemporaryFile temp(folder + QStringLiteral("/.modern-ime-XXXXXX"));
    return temp.open() && temp.write(entry) == entry.size() && temp.flush() &&
           ::link(QFile::encodeName(temp.fileName()).constData(), QFile::encodeName(path).constData()) == 0;
}

int startAtLogin() {
    if (state() != State::Enabled || !preservesInputSources(fcitxWaylandConfig())) return 0;
    auto *bus = QDBusConnection::sessionBus().interface();
    if (!bus) return 1;
    const auto running = bus->isServiceRegistered(fcitxbus::kService);
    if (!running.isValid()) return 1;
    if (running.value()) return 0;

    // Keep Fcitx in the desktop's foreground process slot without replacing a running instance.
    ::execlp("fcitx5", "fcitx5", static_cast<char *>(nullptr));
    return 1;
}

} // namespace modernime::gnomelogin
