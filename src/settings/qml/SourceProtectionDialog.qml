import QtQuick 2.15

ConfirmationDialog {
    width: Math.min(552, parent ? parent.width - 36 : 552)

    function request(title, message, action, protectedAction, callback) {
        if (!settings.sourceProtectionNeeded) {
            if (message.length) ask(title, message, action, false, callback)
            else callback()
            return
        }
        const risk = qsTr("Fcitx 5 可能把 GNOME 输入源替换成单一键盘布局。重新登录也不会恢复原列表。")
        const change = qsTr("为保留输入源，将关闭 Fcitx 5 的「允许覆盖系统 XKB 设置」。此更改对当前账号的所有 Wayland 桌面持续生效。")
        const body = risk + "\n\n" + change + (message.length ? "\n\n" + message : "")
        ask(title, body, protectedAction, false, function() {
            if (settings.protectInputSources()) callback()
        })
    }
}
