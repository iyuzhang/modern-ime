import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: setup
    property bool showAction: true
    readonly property bool languageSupport: settings.desktopSetup === "language-support"
    readonly property bool plasma: settings.desktopSetup === "plasma-wayland"
    readonly property bool command: settings.desktopSetup === "im-config"

    title: qsTr("登录时使用 Fcitx 5")
    subtitle: {
        if (plasma) return qsTr("在系统设置的「虚拟键盘」中选择 Fcitx 5，点击「应用」。由 Plasma 启动输入法可让原生 Wayland 应用正常接入。")
        if (languageSupport) return qsTr("打开「语言支持」，在「语言」页将「键盘输入法系统」设为 Fcitx 5。无需应用到整个系统。关闭后注销并重新登录。")
        if (command) return qsTr("如需更改当前账号的默认输入法框架，可在终端执行下方命令，然后注销并重新登录。")
        return qsTr("在桌面的输入法设置中选择 Fcitx 5，注销并重新登录。")
    }

    DarkButton {
        visible: setup.showAction && (setup.languageSupport || setup.plasma)
        text: setup.plasma ? qsTr("打开虚拟键盘设置") : qsTr("打开语言支持")
        onClicked: settings.openDesktopSetup()
    }

    TextArea {
        visible: setup.command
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
