import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    readonly property var diag: settings.diagnostics
    readonly property bool running: settings.connected && diag.fcitx_running !== false
    property bool showLocal: false

    pageTitle: "诊断"
    pageSubtitle: settings.connected ? "复制的摘要只包含版本、显示平台和状态，不含路径、设备名和输入内容。"
                                     : "请先在「概览」中重新连接后台服务。"
    onVisibleChanged: {
        if (!visible) showLocal = false
        else if (settings.connected && !settings.refreshing) settings.refresh()
    }

    pageHeaderRight: [
        DarkButton {
            text: "复制诊断摘要"
            enabled: settings.connected
            onClicked: settings.copyDiagnostics()
        },
        DarkButton {
            text: settings.refreshing ? "检查中…" : "刷新"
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
        title: "输入环境"

        CheckRow {
            label: "设置版本"
            value: "Modern IME " + Qt.application.version + "   ·   " + Qt.platform.pluginName
        }
        CheckRow {
            label: "本地服务"
            value: settings.connected ? ("运行中" + (page.diag.version ? "   ·   v" + page.diag.version : ""))
                  : (settings.refreshing ? "正在连接…" : "未连接")
            tone: settings.connected ? "ok" : (settings.refreshing ? "normal" : "error")
        }
        CheckRow {
            visible: settings.connected
            label: "Fcitx5 插件"
            value: !page.running ? "Fcitx5 未运行" : (page.diag.fcitx_registers_modernime ? "已加载" : "未加载，请在 Fcitx5 配置中检查附加组件")
            tone: page.running && page.diag.fcitx_registers_modernime ? "ok" : "warn"
        }
        CheckRow {
            visible: page.running
            label: "当前输入法组"
            value: page.diag.fcitx_group_available === false ? "无法读取当前分组"
                  : (page.diag.profile_contains_modernime ? "已包含 Modern IME" : "尚未添加，请在「概览」中启用")
            tone: page.diag.profile_contains_modernime ? "ok" : "warn"
        }
        CheckRow {
            visible: page.running && page.diag.profile_contains_modernime === true && page.diag.fcitx_active !== undefined
            label: "检查时的输入法"
            value: page.diag.fcitx_active ? "正在使用 Modern IME" : "其他输入法或键盘布局"
        }
        CheckRow {
            label: "设置文件"
            visible: settings.connected && page.diag.config_healthy !== undefined
            value: page.diag.config_healthy ? "可用" :
                   "config.json 已被修改、无法读取或版本不兼容。已保留原文件并暂停写入。请先备份，核对权限、内容和版本，修复后重启本地服务。"
            tone: page.diag.config_healthy ? "ok" : "error"
        }
        CheckRow {
            visible: settings.connected
            label: "个人词库"
            value: page.diag.lexicon_healthy ? "可用" : "词库异常，请先保留原文件并检查下方详细信息。"
            tone: page.diag.lexicon_healthy ? "ok" : "error"
        }
    }

    SectionCard {
        visible: settings.connected
        title: "离线听写"
        subtitle: "听写需要模型和麦克风。未配置时仍可正常使用键盘输入。"
        CheckRow {
            label: "识别模型"
            value: page.diag.selected_model_available ? "所选模型已安装" : "所选模型不可用"
        }
        CheckRow {
            label: "麦克风"
            value: !page.diag.selected_microphone ? "未选择" : (page.diag.selected_microphone_available ? "在线" : "所选设备离线")
        }
        CheckRow {
            label: "语音进程"
            value: page.diag.voice_worker_running ? "运行中" : "未运行"
        }
    }

    SectionCard {
        visible: settings.connected
        title: "本地详细信息"
        subtitle: "包含个人路径和设备标识。仅供本机排查，请勿将完整内容或截图公开。"
        headerRight: [
            DarkButton {
                text: page.showLocal ? "收起" : "查看详情"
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
            Accessible.name: "本地详细诊断信息"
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
