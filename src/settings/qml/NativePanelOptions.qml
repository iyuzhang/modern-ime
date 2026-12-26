import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

GridLayout {
    id: options
    required property var themeData
    required property bool available
    required property bool canPractice
    signal openDisplaySettings()
    signal practiceRequested()

    visible: available
    columns: width < buttons.implicitWidth + 235 ? 1 : 2
    rowSpacing: 8
    columnSpacing: 12
    readonly property bool applied: classicColors.available && classicColors.appliedId === themeData.id
    readonly property bool running: settings.diagnostics.fcitx_running === true
    readonly property string label: qsTranslate("CandidateThemes", themeData.name)

    function refresh() {
        if (available && !confirmation.visible && !outcome.visible) classicColors.refresh()
    }

    function confirmChange(restoring) {
        const theme = themeData
        const scope = qsTr("所有共用 Fcitx 5 经典界面的输入法都会使用此配色。")
        const illustration = !restoring && theme.mascot ? qsTr("面板空间足够时会显示静态角色。") : ""
        const slots = classicColors.separateDark ? qsTr("常规和深色两套配色都会更改。") : ""
        const undo = restoring ? "" : qsTr("可以从这里还原首次应用前的配色。")
        const message = [scope, slots, illustration, undo].filter(function(line) { return line.length > 0 }).join("\n\n")
        confirmation.ask(restoring ? qsTr("还原原来的 Fcitx 配色？") : qsTr("将「%1」应用到 Fcitx？").arg(label),
                         message, restoring ? qsTr("还原配色") : qsTr("应用配色"), false, function() {
                             if (!options.available) return
                             if (restoring) classicColors.restore()
                             else classicColors.apply(theme)
                         })
    }

    function confirmExport() {
        const theme = themeData
        const contents = qsTr("为 Fcitx 5 经典界面创建独立的静态主题。")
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

    onRunningChanged: Qt.callLater(refresh)
    Connections {
        target: options.Window.window
        function onActiveChanged() {
            if (options.Window.window.active) options.refresh()
        }
    }

    onAvailableChanged: {
        if (available) Qt.callLater(refresh)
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
        text: {
            if (options.applied)
                return qsTr("Fcitx 经典界面已选用「%1」。若仍显示旧配色，请保存工作后重新打开对应应用。").arg(options.label)
            if (classicColors.available) return qsTr("选中主题查看效果，应用后才会更改 Fcitx 配色。")
            if (!options.running) return qsTr("启动 Fcitx 5 后可应用配色。现在也可以仅导出。")
            if (classicColors.busy) return qsTr("正在读取 Fcitx 经典界面配色…")
            return qsTr("当前面板无法直接切换配色。可为 Fcitx 5 经典界面导出主题。")
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        color: options.applied ? "#61d7ad" : "#c4d1e9"
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }

    RowLayout {
        id: buttons
        Layout.alignment: Qt.AlignRight
        spacing: 8
        enabled: !classicColors.writing && !settings.saving
        DarkButton {
            visible: !settings.wayland
            text: qsTr("显示方式")
            variant: "ghost"
            implicitHeight: 32
            onClicked: options.openDisplaySettings()
        }
        DarkButton {
            text: qsTr("仅导出…")
            variant: classicColors.available ? "secondary" : "primary"
            implicitHeight: 32
            onClicked: options.confirmExport()
        }
        DarkButton {
            visible: classicColors.canRestore
            text: qsTr("还原配色…")
            implicitHeight: 32
            enabled: !classicColors.busy
            onClicked: options.confirmChange(true)
        }
        DarkButton {
            visible: classicColors.available
            text: options.applied ? (options.canPractice ? qsTr("试打") : qsTr("已应用")) : qsTr("应用到 Fcitx…")
            variant: "primary"
            implicitHeight: 32
            enabled: (!options.applied || options.canPractice) && !classicColors.busy
            onClicked: {
                if (options.applied) options.practiceRequested()
                else options.confirmChange(false)
            }
        }
    }
}
