import QtQuick 2.15
import QtQuick.Layouts 1.15

RowLayout {
    id: options
    required property var themeData
    required property bool available
    signal openDisplaySettings()

    visible: available
    Layout.fillWidth: true
    spacing: 10

    function confirmExport() {
        const theme = themeData
        const label = qsTranslate("CandidateThemes", theme.name)
        const contents = qsTr("为 Fcitx5 经典用户界面创建一份独立配色。仅导出颜色，不包含动画和角色图案。")
        const scope = qsTr("导出不会自动切换主题。在 Fcitx 中手动选用后，共用这个面板的其他输入法也会使用该配色。")
        confirmation.ask(qsTr("导出「%1」的配色？").arg(label), contents + "\n\n" + scope,
                         qsTr("导出配色"), false, function() {
                             if (options.available) options.showResult(settings.exportFcitxTheme(theme))
                         })
    }

    function showResult(result) {
        const path = result.path ? "\n\n" + qsTr("主题目录") + "\n" + result.path : ""
        if (result.state === "created" || result.state === "unchanged") {
            const title = result.state === "created" ? qsTr("配色已导出") : qsTr("已存在相同配色")
            const steps = qsTr("Fcitx 设置未更改。打开 Fcitx 配置，进入「附加组件」→「经典用户界面」→「主题」，选择「%1」。")
            outcome.ask(title, steps.arg(result.name) + path, qsTr("打开 Fcitx 配置"), false,
                        function() { settings.openFcitxSettings() })
        } else if (result.state === "conflict") {
            const message = qsTr("目标路径已存在，未覆盖任何文件。请核对目录，或选择其他配色。")
            outcome.ask(qsTr("主题目录已被占用"), message + path, "", false, null)
        } else {
            const message = qsTr("请检查写入权限和可用空间，并确认 fcitx5 和 themes 目录不是符号链接。")
            outcome.ask(qsTr("未能导出配色"), message + path, "", false, null)
        }
    }

    onAvailableChanged: {
        if (!available) {
            confirmation.close()
            outcome.close()
        }
    }

    ConfirmationDialog { id: confirmation }
    ConfirmationDialog {
        id: outcome
        cancelLabel: qsTr("关闭")
    }

    Text {
        Layout.fillWidth: true
        text: settings.wayland
              ? qsTr("Wayland 使用原生面板。导出配色后，可在 Fcitx 5 的「经典用户界面」中手动启用。")
              : qsTr("Fcitx 5 原生面板不会自动采用下方主题。")
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        color: "#f5ce83"
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }
    DarkButton {
        visible: !settings.wayland
        text: qsTr("更改显示方式")
        implicitHeight: 32
        onClicked: options.openDisplaySettings()
    }
    DarkButton {
        text: qsTr("导出配色…")
        variant: settings.wayland ? "primary" : "secondary"
        implicitHeight: 32
        onClicked: options.confirmExport()
    }
}
