import QtQuick 2.15

ConfirmationDialog {
    width: Math.min(552, parent ? parent.width - 36 : 552)

    function request(title, message, action, protectedAction, callback) {
        if (!settings.sourceProtectionNeeded) {
            if (message.length) ask(title, message, action, false, callback)
            else callback()
            return
        }
        const risk = qsTr("保留现有键盘布局和输入法，避免 Fcitx 5 将 GNOME 输入源替换为单一布局。")
        const change = qsTr("这会关闭 Fcitx 5 的「允许覆盖系统 XKB 设置」，对当前账号的所有 Wayland 桌面持续生效。原设置会记在 wayland.conf 的注释中，可在「诊断」撤销。")
        const body = (message.length ? message + "\n\n" : "") + risk + "\n\n" + change
        ask(title, body, protectedAction, false, function() {
            if (settings.protectInputSources()) callback()
        })
    }
}
