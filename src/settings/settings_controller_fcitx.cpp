#include "settings/settings_controller.h"

#include "contracts/fcitx_bus.h"
#include "contracts/xdg.h"
#include "settings/classic_theme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QGuiApplication>
#include <QStandardPaths>

namespace modernime {

void SettingsController::repairFcitx() {
    submit(QStringLiteral("RepairFcitx"), {}, [this](const QVariant &reply) {
        if (!reply.isValid()) return;
        const bool ok = reply.toBool();
        emit notification(ok ? tr("已加入当前输入法组。现在可以切换并试打。")
                             : tr("启用失败。请在「诊断」检查 Fcitx5 和当前输入法组。"), !ok);
        refresh();
    });
}

void SettingsController::switchForTyping() { queryInputMethod(true); }

void SettingsController::checkInputMethod() {
    if (!checking_input_method_ && !refreshing_) queryInputMethod(false);
}

void SettingsController::queryInputMethod(bool switchToModernIme) {
    const auto *window = QGuiApplication::focusWindow();
    if (!connected() || !window || !diagnostics_.value(QStringLiteral("profile_contains_modernime")).toBool()) return;

    auto bus = QDBusConnection::sessionBus();
    if (switchToModernIme) {
        auto message = fcitxbus::controllerCall(QStringLiteral("SetCurrentIM"));
        message << QStringLiteral("modernime");
        bus.send(message);
    }

    // A switch supersedes a pending check. Fcitx reports the most recently focused input context.
    const auto id = ++input_method_request_;
    checking_input_method_ = true;
    const auto request = fcitxbus::controllerCall(QStringLiteral("CurrentInputMethod"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(request, 2'000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id, window, switchToModernIme] {
        watcher->deleteLater();
        if (id != input_method_request_) return;
        checking_input_method_ = false;
        if (!connected() || window != QGuiApplication::focusWindow()) return;
        const bool active = watcher->reply().arguments().value(0).toString() == QStringLiteral("modernime");
        if (switchToModernIme && !active) {
            emit notification(tr("未能自动切换，请在 Fcitx5 菜单中选择 Modern 输入法。"), true);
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
    const auto program = QStandardPaths::findExecutable(QStringLiteral("fcitx5-config-qt"));
    if (program.isEmpty() || !QProcess::startDetached(program, QStringList{})) {
        emit notification(tr("未能打开 Fcitx 配置，请安装 fcitx5-config-qt 后重试。"), true);
    }
}

} // namespace modernime
