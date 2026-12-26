import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    readonly property var diag: settings.diagnostics
    readonly property bool running: settings.connected && diag.fcitx_running !== false
    property bool showLocal: false

    pageTitle: qsTr("诊断")
    pageSubtitle: settings.connected ? qsTr("复制的摘要只包含版本、显示平台和状态，不含路径、设备名和输入内容。")
                                     : qsTr("请先在「概览」中重新连接后台服务。")
    onVisibleChanged: {
        if (!visible) showLocal = false
        else if (settings.connected && !settings.refreshing) settings.refresh()
    }

    pageHeaderRight: [
        DarkButton {
            text: qsTr("复制诊断摘要")
            enabled: settings.connected
            onClicked: settings.copyDiagnostics()
        },
        DarkButton {
            text: settings.refreshing ? qsTr("检查中…") : qsTr("刷新")
            enabled: !settings.refreshing
            variant: "primary"
            onClicked: settings.refresh()
        }
    ]

    component CheckRow: RowLayout {
        id: row
        required property string label
        required property string value
        property string tone: "normal"
        Accessible.role: Accessible.StaticText
        Accessible.name: label + " · " + value

        Layout.fillWidth: true
        spacing: 12
        Text {
            Layout.preferredWidth: page.narrow ? 108 : 156
            text: row.label
            font.pixelSize: 13
            color: "#a3b4cf"
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            text: row.value
            textFormat: Text.PlainText
            font.pixelSize: 13
            color: row.tone === "error" ? "#ffadb7" : (row.tone === "warn" ? "#f5ce83"
                  : (row.tone === "ok" ? "#75dfb0" : "#eef4ff"))
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: qsTr("输入环境")

        CheckRow {
            label: qsTr("设置版本")
            value: "Modern IME " + Qt.application.version + "   ·   " + Qt.platform.pluginName
        }
        CheckRow {
            label: qsTr("本地服务")
            value: settings.connected ? (qsTr("运行中") + (page.diag.version ? "   ·   v" + page.diag.version : ""))
                  : (settings.refreshing ? qsTr("正在连接…") : qsTr("未连接"))
            tone: settings.connected ? "ok" : (settings.refreshing ? "normal" : "error")
        }
        CheckRow {
            visible: settings.connected
            label: qsTr("Fcitx5 插件")
            value: !page.running ? qsTr("Fcitx5 未运行") : (page.diag.fcitx_registers_modernime ? qsTr("已加载") : qsTr("未加载，请在 Fcitx5 配置中检查附加组件"))
            tone: page.running && page.diag.fcitx_registers_modernime ? "ok" : "warn"
        }
        CheckRow {
            visible: page.running
            label: qsTr("当前输入法组")
            value: page.diag.fcitx_group_available === false ? qsTr("无法读取当前分组")
                  : (page.diag.profile_contains_modernime ? qsTr("已包含 Modern IME") : qsTr("尚未添加，请在「概览」中启用"))
            tone: page.diag.profile_contains_modernime ? "ok" : "warn"
        }
        CheckRow {
            visible: page.running && page.diag.profile_contains_modernime === true && page.diag.fcitx_active !== undefined
            label: qsTr("检查时的输入法")
            value: page.diag.fcitx_active ? qsTr("正在使用 Modern IME") : qsTr("其他输入法或键盘布局")
        }
        CheckRow {
            label: qsTr("设置文件")
            visible: settings.connected && page.diag.config_healthy !== undefined
            value: page.diag.config_healthy ? qsTr("可用") :
                   qsTr("已暂停保存。请先备份 config.json，确认它是本人拥有的普通文件，未使用链接。检查权限、内容和版本后重启本地服务。")
            tone: page.diag.config_healthy ? "ok" : "error"
        }
        CheckRow {
            visible: settings.connected
            label: qsTr("个人词库")
            value: page.diag.lexicon_healthy ? qsTr("可用") : qsTr("无法打开个人词库。请保留原文件，检查 user.db 及其辅助文件的权限和链接。")
            tone: page.diag.lexicon_healthy ? "ok" : "error"
        }
    }

    DesktopSetup {
        showUndo: true
        visible: settings.connected || gnomeLogin || canUndo
    }

    SectionCard {
        visible: settings.connected
        title: qsTr("离线听写")
        subtitle: qsTr("听写需要模型和麦克风。未配置时仍可正常使用键盘输入。")
        CheckRow {
            label: qsTr("识别模型")
            value: page.diag.selected_model_available ? qsTr("所选模型已安装") : qsTr("所选模型不可用")
        }
        CheckRow {
            label: qsTr("语音运行库")
            value: page.diag.voice_runtime_available ? qsTr("已安装") : qsTr("未安装或文件不完整")
        }
        CheckRow {
            label: qsTr("麦克风")
            value: !page.diag.selected_microphone ? qsTr("未选择") : (page.diag.selected_microphone_available ? qsTr("在线") : qsTr("所选设备离线"))
        }
        CheckRow {
            label: qsTr("语音进程")
            value: page.diag.voice_worker_running ? qsTr("运行中") : qsTr("未运行")
        }
    }

    SectionCard {
        visible: settings.connected
        title: qsTr("本地详细信息")
        subtitle: qsTr("包含个人路径和设备标识。仅供本机排查，请勿将完整内容或截图公开。")
        headerRight: [
            DarkButton {
                text: page.showLocal ? qsTr("收起") : qsTr("查看详情")
                onClicked: page.showLocal = !page.showLocal
            }
        ]

        TextArea {
            visible: page.showLocal
            Layout.fillWidth: true
            readOnly: true
            selectByMouse: true
            text: page.showLocal ? JSON.stringify(page.diag, null, 2) : ""
            textFormat: TextEdit.PlainText
            Accessible.name: qsTr("本地详细诊断信息")
            color: "#d0ddf4"
            selectionColor: "#355a9c"
            selectedTextColor: "#ffffff"
            font.family: "monospace"
            font.pixelSize: 12
            wrapMode: TextArea.Wrap
            padding: 12
            background: Rectangle {
                radius: 8
                color: "#10141c"
                border.color: "#283246"
            }
        }
    }
}
