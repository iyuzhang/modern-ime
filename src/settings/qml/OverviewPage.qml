import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var diagData
    required property bool serviceConnected

    pageTitle: "概览"
    pageSubtitle: "查看运行状态、一键接入 Fcitx5，并直接试打体验"

    readonly property bool fcitxReady: serviceConnected && diagData.fcitx_registers_modernime === true && diagData.profile_contains_modernime === true
    readonly property bool lexiconReady: serviceConnected && diagData.lexicon_healthy === true
    readonly property bool voiceModelReady: serviceConnected && diagData.selected_model_available === true
    readonly property bool micReady: serviceConnected && diagData.selected_microphone_available === true

    component StatusTile: Rectangle {
        property string label: ""
        property string value: ""
        property string tone: "ok" // "ok" | "warn" | "error"
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 68
        radius: 10
        color: "#141923"
        border.color: tone === "error" ? "#5a2b31" : (tone === "warn" ? "#544323" : "#263144")
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 6
            RowLayout {
                spacing: 6
                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    color: tone === "error" ? "#e56b6f" : (tone === "warn" ? "#e5a93c" : "#4cc38a")
                }
                Text {
                    text: label
                    color: "#9aa7be"
                    font.pixelSize: 12
                }
            }
            Text {
                Layout.fillWidth: true
                text: value
                color: tone === "error" ? "#ffb4ab" : (tone === "warn" ? "#f5cf86" : "#eef2fa")
                font.pixelSize: 14
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
        }
    }

    SectionCard {
        title: "运行状态"
        subtitle: page.serviceConnected
                  ? "本地输入服务运行正常，所有数据均在本地处理。"
                  : "未连接到 Modern IME 后台服务，请运行 systemctl --user start modern-ime-service。"

        headerRight: [
            DarkButton {
                text: page.fcitxReady ? "检查 Fcitx5 接入" : "启用 Modern IME"
                variant: page.fcitxReady ? "secondary" : "primary"
                onClicked: settings.repairFcitx()
            }
        ]

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 10
            rowSpacing: 10

            StatusTile {
                label: "后台服务"
                value: page.serviceConnected ? "运行中" : "未连接"
                tone: page.serviceConnected ? "ok" : "error"
            }
            StatusTile {
                label: "Fcitx5 接入"
                value: !page.serviceConnected ? "未知" : (page.fcitxReady ? "已就绪" : "待启用")
                tone: !page.serviceConnected ? "error" : (page.fcitxReady ? "ok" : "warn")
            }
            StatusTile {
                label: "词库引擎"
                value: !page.serviceConnected ? "未知" : (page.lexiconReady ? "健康" : "异常")
                tone: !page.serviceConnected ? "error" : (page.lexiconReady ? "ok" : "error")
            }
            StatusTile {
                label: "离线语音"
                value: !page.serviceConnected ? "未知"
                     : (!page.voiceModelReady ? "未下载模型" : (page.micReady ? "已就绪" : "麦克风未就绪"))
                tone: !page.serviceConnected ? "error" : (page.voiceModelReady && page.micReady ? "ok" : "warn")
            }
        }

        Text {
            visible: !page.fcitxReady
            Layout.fillWidth: true
            text: "点击「启用 Modern IME」只会在当前输入法组缺失时补回 Modern IME，不会重置、删除或重排你已有的其他输入法。"
            color: "#9aa7be"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: "快速试打"
        subtitle: "切换到 Modern IME 后可在此直接体验中英混输、英文补全、拆字与特殊模式"

        headerRight: [
            DarkButton {
                text: "清空"
                variant: "ghost"
                implicitHeight: 30
                onClicked: scratchArea.text = ""
            }
        ]

        Flow {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: [
                    { hint: "nihao → 你好", prompt: "现在直接敲 nihao + 空格，体验基础中文输入…" },
                    { hint: "kuber → kubernetes", prompt: "现在直接敲 kuber，按数字 2 选择英文补全 kubernetes…" },
                    { hint: "rq → 当前日期", prompt: "现在直接敲 rq，在候选中选择今日日期格式…" },
                    { hint: "v1+2*3 → 算式", prompt: "现在直接敲 v1+2*3 或 v123.45，体验 v 模式算式与金额…" },
                    { hint: "ujinjinjin → 鑫", prompt: "现在直接敲 ujinjinjin，体验全拼部首拆字反查…" },
                    { hint: "ujt → 箭头符号", prompt: "现在直接敲 ujt（箭头）或 usx（数学符号）…" }
                ]
                delegate: Rectangle {
                    radius: 6
                    color: chipMouse.containsMouse ? "#1f2a3d" : "#151c29"
                    implicitWidth: chipText.implicitWidth + 16
                    implicitHeight: 26
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: modelData.hint
                        color: chipMouse.containsMouse ? "#dbe8ff" : "#9db0d1"
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: chipMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            scratchArea.placeholderText = modelData.prompt
                            scratchArea.forceActiveFocus()
                        }
                    }
                }
            }
        }

        TextArea {
            id: scratchArea
            Layout.fillWidth: true
            Layout.preferredHeight: 170
            padding: 12
            placeholderText: "点击这里开始试打：试试输入 nihao、git status、kuber 或按住 F8 说话…"
            color: "#eef2fa"
            placeholderTextColor: "#6c7a93"
            selectionColor: "#355a9c"
            selectedTextColor: "#ffffff"
            font.pixelSize: 14
            wrapMode: TextArea.Wrap
            background: Rectangle {
                radius: 10
                color: "#10141c"
                border.color: scratchArea.activeFocus ? "#6ea1ff" : "#323d52"
                border.width: scratchArea.activeFocus ? 1.5 : 1
            }
        }
    }
}
