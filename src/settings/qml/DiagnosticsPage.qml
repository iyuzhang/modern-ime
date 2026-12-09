import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var diagData
    required property string rawDiagnostics
    required property bool serviceConnected
    property bool showRawJson: false
    signal notifyToast(string message)

    pageTitle: "诊断"
    pageSubtitle: "查看后台服务、Fcitx5 接入、词库与本地数据路径，支持一键复制排障信息"

    pageHeaderRight: [
        DarkButton {
            text: "复制诊断信息"
            onClicked: {
                clipboardHelper.text = page.prettyDiagnostics
                clipboardHelper.selectAll()
                clipboardHelper.copy()
                page.notifyToast("已复制格式化诊断信息到剪贴板")
            }
        },
        DarkButton {
            text: "刷新"
            variant: "primary"
            onClicked: settings.refresh()
        }
    ]

    readonly property string prettyDiagnostics: {
        if (!rawDiagnostics) return "{}"
        try {
            return JSON.stringify(JSON.parse(rawDiagnostics), null, 2)
        } catch (e) {
            return rawDiagnostics
        }
    }

    TextEdit {
        id: clipboardHelper
        visible: false
    }

    component CheckRow: Rectangle {
        property string label: ""
        property string value: ""
        property string tone: "neutral" // "ok" | "warn" | "error" | "neutral"
        Layout.fillWidth: true
        implicitHeight: 40
        radius: 8
        color: "#141923"
        border.color: "#232c3d"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            Text {
                Layout.preferredWidth: 150
                text: label
                color: "#9aa7be"
                font.pixelSize: 13
            }

            Text {
                Layout.fillWidth: true
                text: value
                color: tone === "error" ? "#ff9fa4" : (tone === "warn" ? "#f5cf86" : (tone === "ok" ? "#7ee0b0" : "#eef2fa"))
                font.pixelSize: 13
                elide: Text.ElideMiddle
            }
        }
    }

    SectionCard {
        title: "系统健康检查"

        CheckRow {
            label: "后台服务进程"
            value: page.serviceConnected ? ("运行中（PID " + (page.diagData.service_pid || "-") + "）") : "未连接"
            tone: page.serviceConnected ? "ok" : "error"
        }
        CheckRow {
            label: "Fcitx5 插件注册"
            value: !page.serviceConnected ? "未知" : (page.diagData.fcitx_registers_modernime ? "已注册 modernime" : "未检测到注册")
            tone: !page.serviceConnected ? "error" : (page.diagData.fcitx_registers_modernime ? "ok" : "error")
        }
        CheckRow {
            label: "Fcitx5 输入法组"
            value: !page.serviceConnected ? "未知" : (page.diagData.profile_contains_modernime ? "已包含 Modern IME" : "当前配置缺失 Modern IME")
            tone: !page.serviceConnected ? "error" : (page.diagData.profile_contains_modernime ? "ok" : "warn")
        }
        CheckRow {
            label: "个人词库状态"
            value: !page.serviceConnected ? "未知" : (page.diagData.lexicon_healthy ? "正常" : ("异常：" + (page.diagData.lexicon_error || "无法读取")))
            tone: !page.serviceConnected ? "error" : (page.diagData.lexicon_healthy ? "ok" : "error")
        }
        CheckRow {
            label: "离线语音模型"
            value: !page.serviceConnected ? "未知" : (page.diagData.selected_model_available ? ("已就绪 · " + (page.diagData.model_id || "")) : "未下载模型")
            tone: !page.serviceConnected ? "error" : (page.diagData.selected_model_available ? "ok" : "warn")
        }
        CheckRow {
            label: "麦克风状态"
            value: !page.serviceConnected ? "未知"
                 : (page.diagData.selected_microphone_available
                    ? ("在线 · " + (page.diagData.selected_microphone || ""))
                    : (page.diagData.selected_microphone ? ("当前离线 · " + page.diagData.selected_microphone) : "尚未选择麦克风"))
            tone: !page.serviceConnected ? "error" : (page.diagData.selected_microphone_available ? "ok" : "warn")
        }
    }

    SectionCard {
        title: "本地数据目录"

        CheckRow { label: "配置目录"; value: page.diagData.config_path || "-" }
        CheckRow { label: "数据与词库目录"; value: page.diagData.data_path || "-" }
        CheckRow { label: "运行日志目录"; value: page.diagData.state_path || "-" }
    }

    SectionCard {
        title: "原始诊断信息（JSON）"
        subtitle: "提交问题反馈时可点击右上角「复制诊断信息」附在 Issue 中"

        headerRight: [
            DarkButton {
                text: page.showRawJson ? "收起 JSON" : "展开 JSON"
                variant: "ghost"
                implicitHeight: 30
                onClicked: page.showRawJson = !page.showRawJson
            }
        ]

        TextArea {
            visible: page.showRawJson
            Layout.fillWidth: true
            Layout.preferredHeight: 260
            readOnly: true
            text: page.prettyDiagnostics
            color: "#c8d5eb"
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
