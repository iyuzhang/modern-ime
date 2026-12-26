#include "settings/settings_controller.h"

#include "contracts/fcitx_bus.h"
#include "contracts/fcitx_layout.h"
#include "contracts/fcitx_setup.h"
#include "contracts/xdg.h"
#include "settings/classic_theme.h"
#include "settings/gnome_login.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QGuiApplication>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

namespace modernime {

namespace {

bool launch(const QString &executable, const QStringList &arguments = {}) {
    const auto path = QStandardPaths::findExecutable(executable);
    return !path.isEmpty() && QProcess::startDetached(path, arguments);
}

bool fcitxStopped() {
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.interface()) return false;
    const auto running = bus.interface()->isServiceRegistered(fcitxbus::kService);
    return running.isValid() && !running.value();
}

} // namespace

QString SettingsController::desktopSetup() const {
    const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'));
    if (wayland() && desktops.contains(QStringLiteral("KDE"), Qt::CaseInsensitive)) {
        return QStringLiteral("plasma-wayland");
    }
    if (gnomelogin::state() != gnomelogin::State::Unavailable) return QStringLiteral("gnome-login");
    if (desktops.contains(QStringLiteral("GNOME"), Qt::CaseInsensitive) &&
        !QStandardPaths::findExecutable(QStringLiteral("gnome-language-selector")).isEmpty()) {
        return QStringLiteral("language-support");
    }
    return QStandardPaths::findExecutable(QStringLiteral("im-config")).isEmpty()
        ? QStringLiteral("manual") : QStringLiteral("im-config");
}

QString SettingsController::loginState() const {
    switch (gnomelogin::state()) {
    case gnomelogin::State::Unavailable: return {};
    case gnomelogin::State::Paused: return QStringLiteral("paused");
    case gnomelogin::State::Enabled: return QStringLiteral("enabled");
    case gnomelogin::State::External: return QStringLiteral("external");
    case gnomelogin::State::Conflict: return QStringLiteral("conflict");
    case gnomelogin::State::Off: return QStringLiteral("off");
    }
    return {};
}

void SettingsController::setLoginEnabled(bool enabled) {
    if (!gnomelogin::setEnabled(enabled)) {
        emit notification(tr("无法更改登录启动项。请检查当前账号的自启动目录和输入源保护设置。"), true);
    } else {
        emit notification(enabled ? tr("已设置在下次登录 GNOME Wayland 时启动 Fcitx 5。")
                                  : tr("已移除启动项。当前会话和输入源保护设置保持不变。"));
    }
    emit statusChanged();
}

bool SettingsController::sourceProtectionNeeded() const {
    return gnomeWaylandSession() && !preservesInputSources(fcitxWaylandConfig());
}

bool SettingsController::protectInputSources() {
    if (!gnomeWaylandSession()) return true;
    if (!preserveInputSources(fcitxWaylandConfig())) {
        emit notification(tr("无法保护 GNOME 输入源，操作已停止。请检查 Fcitx 5 的 conf/wayland.conf 文件及写入权限。"), true);
        return false;
    }
    emit statusChanged();
    emit notification(tr("设置已保存。下次启动 Fcitx 5 时将保留 GNOME 输入源。"), false);
    return true;
}

bool SettingsController::canUndoSourceProtection() const {
    return gnomeWaylandSession() && canUndoInputSourceProtection(fcitxWaylandConfig());
}

bool SettingsController::undoSourceProtection() {
    if (!fcitxStopped()) {
        emit notification(tr("请先保存工作并退出 Fcitx 5，再撤销输入源保护。"), true);
        return false;
    }
    const bool ok = gnomeWaylandSession() && undoInputSourceProtection(fcitxWaylandConfig());
    emit statusChanged();
    emit notification(ok ? tr("已还原 Fcitx 5 的键盘设置。登录启动项保持不变。")
                         : tr("无法撤销。请检查 wayland.conf 中的保护记录和写入权限。"), !ok);
    return ok;
}

bool SettingsController::startFcitx() {
    if (!connected() || desktopSetup() == QStringLiteral("plasma-wayland")) return false;
    if (!fcitxStopped()) {
        refresh();
        return false;
    }
    if (sourceProtectionNeeded()) {
        emit notification(tr("键盘布局设置已变化。请重新确认后再试。"), true);
        return false;
    }
    if (launch(QStringLiteral("fcitx5"))) return true;
    emit notification(tr("无法启动 Fcitx 5。请检查是否已安装 fcitx5，然后重试。"), true);
    return false;
}

void SettingsController::openDesktopSetup() {
    if (sourceProtectionNeeded()) {
        emit notification(tr("键盘布局设置已变化。请重新确认后再试。"), true);
        return;
    }
    const auto setup = desktopSetup();
    if (setup == QStringLiteral("language-support") && launch(QStringLiteral("gnome-language-selector"))) return;
    if (setup == QStringLiteral("plasma-wayland")) {
        const QStringList args{QStringLiteral("kcm_virtualkeyboard")};
        if (launch(QStringLiteral("systemsettings"), args) || launch(QStringLiteral("systemsettings5"), args)) return;
    }
    emit notification(tr("未能打开桌面设置，请按说明手动选择 Fcitx 5。"), true);
}

void SettingsController::repairFcitx() {
    const auto method = gnomeWaylandSession() ? QStringLiteral("RepairFcitxPreservingLayout")
                                              : QStringLiteral("RepairFcitx");
    submit(method, {}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        emit notification(ok ? tr("已将 Modern IME 加入当前输入法组。")
                             : tr("启用失败。若刚升级，请注销并重新登录。也可在「诊断」中检查 Fcitx 5 和当前输入法组。"), !ok);
        refresh();
    });
}

QVariantMap SettingsController::fcitxChoice() const {
    auto choice = diagnostics_.value(QStringLiteral("fcitx_preference")).toMap();
    if (choice.isEmpty()) return {};
    const auto modern = QStringLiteral("modernime");
    const bool restore = choice.value(QStringLiteral("method")) == modern;
    choice.insert(QStringLiteral("restore"), restore);
    if (restore) {
        const auto &before = previous_fcitx_preference_;
        if (before.isEmpty() || choice.value(QStringLiteral("owner")) != before.value(QStringLiteral("owner")) ||
            choice.value(QStringLiteral("group")) != before.value(QStringLiteral("group"))) return {};
        choice.insert(QStringLiteral("target"), before.value(QStringLiteral("method")));
        choice.insert(QStringLiteral("label"), before.value(QStringLiteral("label")));
    } else {
        choice.insert(QStringLiteral("target"), modern);
    }
    return choice;
}

void SettingsController::applyFcitxChoice(const QVariantMap &choice) {
    if (choice.isEmpty() || choice != fcitxChoice() || sourceProtectionNeeded()) {
        emit notification(tr("输入法设置已变化，请刷新后重试。"), true);
        refresh();
        return;
    }
    const QVariantList args{choice.value(QStringLiteral("owner")), choice.value(QStringLiteral("group")),
                            choice.value(QStringLiteral("method")), choice.value(QStringLiteral("target")),
                            gnomeWaylandSession()};
    submit(QStringLiteral("SetFcitxPreference"), args, [this, choice](const QVariant &reply) {
        if (!reply.isValid()) return;
        if (reply.toBool()) {
            const bool restore = choice.value(QStringLiteral("restore")).toBool();
            previous_fcitx_preference_ = restore ? QVariantMap{} : choice;
            emit notification(restore ? tr("已还原当前组的首选输入法。") : tr("已将 Modern IME 设为当前组的首选输入法。"));
        } else {
            emit notification(tr("未能确认更改。请检查 Fcitx 5 当前分组和首选输入法。"), true);
        }
        refresh();
    });
}

void SettingsController::switchForTyping() { queryInputMethod(true); }

void SettingsController::checkInputMethod() {
    if (!checking_input_method_ && !refreshing_) queryInputMethod(false);
}

void SettingsController::queryInputMethod(bool switchToModernIme, bool allowRetry) {
    const QPointer<QWindow> window = QGuiApplication::focusWindow();
    if (!connected() || !window || !diagnostics_.value(QStringLiteral("profile_contains_modernime")).toBool()) return;

    const QPointer<QObject> focus = QGuiApplication::focusObject();
    const auto sameEditor = [window, focus] {
        return window && window == QGuiApplication::focusWindow() && focus && focus == QGuiApplication::focusObject();
    };
    auto bus = QDBusConnection::sessionBus();
    if (switchToModernIme) {
        bus.send(fcitxbus::setupRequest(fcitxsetup::kPractice, QStringLiteral("modern-ime-settings")));
    }

    // A switch supersedes a pending check. Fcitx reports the most recently focused input context.
    const auto id = ++input_method_request_;
    checking_input_method_ = true;
    const auto request = fcitxbus::controllerCall(QStringLiteral("CurrentInputMethod"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request, 2'000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, id, sameEditor, switchToModernIme, allowRetry] {
        watcher->deleteLater();
        if (id != input_method_request_) return;
        checking_input_method_ = false;
        if (!connected() || !sameEditor()) return;
        const bool active = watcher->reply().arguments().value(0).toString() == QStringLiteral("modernime");
        if (switchToModernIme && allowRetry && !active) {
            // Give the frontend time to register the new focus with Fcitx.
            checking_input_method_ = true;
            QTimer::singleShot(180, this, [this, id, sameEditor] {
                if (id != input_method_request_) return;
                checking_input_method_ = false;
                if (sameEditor()) queryInputMethod(true, false);
            });
            return;
        }
        const auto key = QStringLiteral("fcitx_active");
        if (diagnostics_.value(key) == active) return;
        diagnostics_.insert(key, active);
        emit statusChanged();
    });
}

QVariantMap SettingsController::exportFcitxTheme(const QVariantMap &theme) {
    return exportClassicTheme(theme, QString::fromStdString(xdgPaths().data.parent_path().string()));
}

void SettingsController::openFcitxSettings() {
    if (!launch(QStringLiteral("fcitx5-config-qt"))) {
        emit notification(tr("未能打开 Fcitx 配置，请安装 fcitx5-config-qt 后重试。"), true);
    }
}

} // namespace modernime
