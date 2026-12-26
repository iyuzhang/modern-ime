import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: setup
    property bool showAction: true
    property bool showUndo: false
    readonly property bool canUndo: showUndo && settings.canUndoSourceProtection
    readonly property bool languageSupport: settings.desktopSetup === "language-support"
    readonly property bool plasma: settings.desktopSetup === "plasma-wayland"
    readonly property bool command: settings.desktopSetup === "im-config"
    readonly property bool canKeepSources: !plasma && settings.sourceProtectionNeeded
    readonly property bool gnomeLogin: settings.desktopSetup === "gnome-login"
    readonly property string login: gnomeLogin ? settings.loginState : ""
    readonly property bool hasEntry: login === "enabled" || login === "paused"
    readonly property bool canOpenSettings: showAction && (languageSupport || plasma || hasEntry || login === "off")

    SourceProtectionDialog { id: protection }

    function changeLogin() {
        if (hasEntry) {
            protection.ask(qsTr("移除登录启动项？"), qsTr("只移除 Modern IME 创建的启动项。不会退出正在运行的 Fcitx 5，也不会更改输入源保护。"),
                           qsTr("移除启动项"), false, function() { settings.setLoginEnabled(false) })
        } else if (login === "off") {
            const message = qsTr("仅为当前账号添加启动项。登录 GNOME Wayland 后，Fcitx 5 可能接管其他输入法的输入。可以在「诊断」中撤销。")
            protection.request(qsTr("登录时启动 Fcitx 5？"), message, qsTr("添加启动项"), qsTr("保留输入源并添加"),
                               function() { settings.setLoginEnabled(true) })
        }
    }

    title: qsTr("登录时使用 Fcitx 5")
    subtitle: {
        if (login === "enabled") {
            return settings.sourceProtectionNeeded ? qsTr("已暂停登录启动。保留 GNOME 输入源后，下次登录时恢复。")
                                                   : qsTr("已设置在登录 GNOME Wayland 时启动 Fcitx 5。仅对当前账号生效。")
        }
        if (login === "paused") return qsTr("检测到其他登录设置，已暂停此启动项。如不再需要，可以移除。")
        if (login === "external" && settings.sourceProtectionNeeded)
            return qsTr("已有 Fcitx 5 启动项。下次登录时，它可能把 GNOME 输入源替换为单一布局。请在注销前选择是否保留。")
        if (login === "external") return qsTr("已发现其他 Fcitx 5 启动项。请用创建它的工具管理，避免重复启动。")
        if (login === "conflict") return qsTr("启动项内容已变更或无法读取。请检查自启动目录中的 modern-ime-fcitx5.desktop。")
        if (login === "off") return qsTr("如果每次登录 GNOME Wayland 后都需要手动启动 Fcitx 5，可以在这里添加启动项。")
        if (plasma) return qsTr("在「虚拟键盘」里选择「Fcitx 5」，点击「应用」。有些系统还会列出实验性的「Fcitx 5 Wayland 启动器」。")
        if (settings.sourceProtectionNeeded && languageSupport)
            return qsTr("可先保留 GNOME 的键盘布局和输入法。要更改登录设置，请打开「语言支持」。")
        if (settings.sourceProtectionNeeded)
            return qsTr("更改登录设置前，请先保留 GNOME 的键盘布局和输入法。")
        if (languageSupport) return qsTr("打开「语言支持」，在「语言」页将「键盘输入法系统」设为 Fcitx 5。无需应用到整个系统。关闭后注销并重新登录。")
        if (command) return qsTr("如需更改当前账号的默认输入法框架，可在终端执行下方命令，然后注销并重新登录。")
        return qsTr("在桌面的输入法设置中选择 Fcitx 5，注销并重新登录。")
    }

    Flow {
        Layout.fillWidth: true
        spacing: 8
        visible: setup.canKeepSources || setup.canOpenSettings || setup.canUndo
        DarkButton {
            id: keepSources
            visible: setup.canKeepSources
            text: qsTr("保留 GNOME 输入源…")
            onClicked: protection.request(qsTr("保留 GNOME 输入源？"), "", "", qsTr("保留输入源"), function() {
                if (desktopAction.visible) desktopAction.forceActiveFocus(Qt.TabFocusReason)
                else if (commandText.visible) commandText.forceActiveFocus(Qt.TabFocusReason)
            })
        }
        DarkButton {
            id: desktopAction
            visible: setup.canOpenSettings
            accelerator: "Alt+D"
            text: {
                if (setup.gnomeLogin) return setup.hasEntry ? qsTr("移除启动项…") : qsTr("添加启动项…")
                return setup.plasma ? qsTr("打开虚拟键盘设置") : qsTr("打开语言支持")
            }
            onClicked: {
                if (setup.gnomeLogin) setup.changeLogin()
                else protection.request(qsTr("打开语言支持？"), "", "", qsTr("保留输入源并打开"),
                                        function() { settings.openDesktopSetup() })
            }
        }
        DarkButton {
            visible: setup.canUndo
            text: qsTr("撤销输入源保护…")
            accelerator: "Alt+U"
            onClicked: {
                const message = qsTr("请先保存工作并退出 Fcitx 5。这里只还原本程序改过的键盘设置。下次启动 Fcitx 5 时，它可能会覆盖 GNOME 输入源。")
                const startup = setup.login === "enabled" ? "\n\n" + qsTr("本程序添加的登录启动项会暂停，仍可单独移除。") : ""
                protection.ask(qsTr("撤销输入源保护？"), message + startup, qsTr("撤销保护"), true, function() {
                    if (settings.undoSourceProtection()) keepSources.forceActiveFocus(Qt.TabFocusReason)
                })
            }
        }
    }

    TextArea {
        id: commandText
        visible: setup.command && !settings.sourceProtectionNeeded
        Layout.fillWidth: true
        text: "im-config -n fcitx5"
        Accessible.name: qsTr("为当前账号选择 Fcitx 5 的命令")
        color: "#d7e6ff"
        font.family: "monospace"
        font.pixelSize: 13
        readOnly: true
        selectByMouse: true
        padding: 12
        background: Rectangle {
            color: "#101620"
            radius: 8
            border.color: parent.activeFocus ? "#86b3ff" : "#334259"
        }
    }
}
