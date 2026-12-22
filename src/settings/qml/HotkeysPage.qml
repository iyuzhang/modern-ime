import QtQuick 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeyNames

PageScroll {
    id: page
    required property var config
    readonly property bool recording: capture.visible
    signal saveField(string field, var value)
    onVisibleChanged: if (!visible) { capture.close(); confirmation.close() }

    pageTitle: "快捷键"
    pageSubtitle: "选择一个按键来更改绑定，按 Esc 取消录入。"

    pageHeaderRight: [
        DarkButton {
            text: "全部恢复默认"
            enabled: !settings.saving
            onClicked: confirmation.ask("恢复默认快捷键？", "这会替换全部自定义快捷键。", "确认恢复", false, page.resetAll)
        }
    ]

    HotkeyCapture { id: capture }
    ConfirmationDialog { id: confirmation }

    function resetAll() {
        const patch = {}
        for (const item of page.hotkeyItems) patch[item.field] = item.fallback
        settings.saveConfig(patch)
    }

    readonly property var hotkeyItems: [
        { field: "mode_toggle_hotkey", title: "智能混合 / 临时中文", hint: "仅智能混合模式生效，需包含修饰键", fallback: "Control+Alt+space" },
        { field: "punctuation_toggle_hotkey", title: "切换中英文标点", hint: "实时在全角中文标点与半角标点间切换", fallback: "Control+period" },
        { field: "traditional_toggle_hotkey", title: "切换简体 / 繁体中文", hint: "通过本地 OpenCC 即时切换简繁输出", fallback: "Control+Shift+F" },
        { field: "voice_hotkey", title: "语音输入", hint: "按住说话或点击切换（在语音页配置）", fallback: "F8" },
        { field: "cancel_hotkey", title: "取消组合 / 取消语音", hint: "清空当前拼音预编辑或放弃本次语音", fallback: "Escape" },
        { field: "commit_raw_hotkey", title: "提交原文", hint: "有预编辑时直接原样输出已敲字符", fallback: "Return" },
        { field: "previous_page_hotkey", title: "上一页候选", hint: "同时支持 - 键与候选窗滚轮上滚", fallback: "Page_Up" },
        { field: "next_page_hotkey", title: "下一页候选", hint: "同时支持 = 键与候选窗滚轮下滚", fallback: "Page_Down" },
        { field: "previous_candidate_hotkey", title: "上一个候选", hint: "在候选页内向前移动高亮", fallback: "Left" },
        { field: "next_candidate_hotkey", title: "下一个候选", hint: "在候选页内向后移动高亮", fallback: "Right" }
    ]

    SectionCard {
        title: "自定义快捷键"

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: page.hotkeyItems
                delegate: Rectangle {
                    readonly property bool recording: page.recording && capture.field === modelData.field
                    readonly property string currentVal: page.config[modelData.field] || modelData.fallback
                    readonly property bool modified: currentVal !== modelData.fallback

                    Layout.fillWidth: true
                    implicitHeight: 54
                    radius: 9
                    color: recording ? "#1e3152" : "#141923"
                    border.color: recording ? "#6ea1ff" : "#242e40"
                    border.width: recording ? 1.5 : 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 12
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: modelData.title
                                color: "#eef2fa"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.hint + "（默认 " + KeyNames.format(modelData.fallback) + "）"
                                color: "#9aabc9"
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }

                        DarkButton {
                            visible: modified && !recording
                            text: "恢复默认"
                            variant: "ghost"
                            implicitHeight: 30
                            enabled: !settings.saving
                            Accessible.name: "恢复" + modelData.title + "的默认快捷键"
                            onClicked: page.saveField(modelData.field, modelData.fallback)
                        }

                        DarkButton {
                            Layout.preferredWidth: page.narrow ? 150 : 190
                            enabled: !settings.saving
                            Accessible.name: modelData.title + "，" + text
                            implicitHeight: 32
                            variant: recording ? "primary" : "secondary"
                            text: recording ? "请按下新组合键…" : KeyNames.format(currentVal)
                            onClicked: capture.start(modelData)
                        }
                    }
                }
            }
        }
    }

    SectionCard {
        title: "内置编辑与鼠标快捷键"
        subtitle: "Shift、方括号与翻页键可在「输入」页关闭。鼠标操作仅适用于 Modern 候选窗。"

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: 16
            rowSpacing: 10

            Repeater {
                model: [
                    { key: "单按 Shift", desc: "快速切换中英文输入" },
                    { key: "Tab", desc: "组合期间切换「单字优先」过滤" },
                    { key: "[  /  ]", desc: "以词定字（取高亮多字词首/尾字）" },
                    { key: "-  /  =", desc: "中文候选翻页（代码上下文自动避让）" },
                    { key: "Ctrl + ← / →", desc: "在预编辑区按拼音音节跳转光标" },
                    { key: "Ctrl + BackSpace", desc: "按拼音音节向后删除" },
                    { key: "Home / End", desc: "预编辑光标跳至首尾" },
                    { key: "Ctrl + Delete", desc: "遗忘/屏蔽当前高亮候选词" },
                    { key: "鼠标滚轮", desc: "悬停候选窗上下翻页" },
                    { key: "右键候选词", desc: "直接遗忘并屏蔽误学词条" }
                ]
                delegate: RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 126
                        height: 26
                        radius: 6
                        color: "#141923"
                        border.color: "#2d394f"
                        Text {
                            anchors.centerIn: parent
                            text: modelData.key
                            color: "#b7cef7"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.desc
                        color: "#a7b5cc"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
