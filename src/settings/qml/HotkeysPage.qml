import QtQuick 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    readonly property bool recording: capture.visible
    readonly property string switchedOff: qsTr("已在「输入」页关闭")
    onVisibleChanged: if (!visible) { capture.close(); confirmation.close() }

    pageTitle: qsTr("快捷键")
    pageSubtitle: qsTr("如果快捷键与编辑器冲突，可以更改或停用简繁、标点和语音快捷键。")

    pageHeaderRight: [
        DarkButton {
            text: qsTr("全部恢复默认")
            enabled: !settings.saving
            onClicked: confirmation.ask(qsTr("恢复默认快捷键？"), qsTr("这会替换全部自定义快捷键。"), qsTr("确认恢复"), false, page.resetAll)
        }
    ]

    HotkeyCapture { id: capture; actions: page.hotkeyItems }
    ConfirmationDialog { id: confirmation }

    function resetAll() {
        const patch = {}
        for (const item of page.hotkeyItems) patch[item.field] = item.fallback
        settings.saveConfig(patch)
    }

    readonly property var hotkeyItems: [
        { field: "mode_toggle_hotkey", title: qsTr("智能混合 / 临时中文"), hint: config.control_mode_toggle === false ? switchedOff : qsTr("仅智能混合模式生效，需包含修饰键"), fallback: "Control+Alt+space" },
        { field: "punctuation_toggle_hotkey", title: qsTr("切换标点"), fallback: "Control+period",
          hint: page.config.punctuation_mode === "smart" ? qsTr("英文标点 → 中文标点 → 智能标点")
                                                        : qsTr("在中文和英文标点之间切换") },
        { field: "traditional_toggle_hotkey", title: qsTr("切换简体 / 繁体中文"), hint: qsTr("通过本地 OpenCC 即时切换简繁输出"), fallback: "Control+Shift+F" },
        { field: "voice_hotkey", title: qsTr("语音输入"), hint: config.microphone ? qsTr("按住说话或点击切换（在语音页配置）")
                       : qsTr("未选麦克风，此快捷键留给应用使用"), fallback: "F8" },
        { field: "cancel_hotkey", title: qsTr("取消组合 / 取消语音"), hint: qsTr("清空当前拼音预编辑或放弃本次语音"), fallback: "Escape" },
        { field: "commit_raw_hotkey", title: qsTr("提交原文"), hint: qsTr("有预编辑时直接原样输出已敲字符"), fallback: "Return" },
        { field: "previous_page_hotkey", title: qsTr("上一页候选"), hint: qsTr("可在「输入」页开关 - / = 翻页"), fallback: "Page_Up" },
        { field: "next_page_hotkey", title: qsTr("下一页候选"), hint: qsTr("直接绑定 = 可让翻页优先于赋值"), fallback: "Page_Down" },
        { field: "previous_candidate_hotkey", title: qsTr("上一个候选"), hint: qsTr("在候选页内向前移动高亮"), fallback: "Left" },
        { field: "next_candidate_hotkey", title: qsTr("下一个候选"), hint: qsTr("在候选页内向后移动高亮"), fallback: "Right" }
    ]

    SectionCard {
        title: qsTr("自定义快捷键")

        Text {
            visible: settings.diagnostics.shortcuts_reset === true
            Layout.fillWidth: true
            text: qsTr("部分快捷键存在冲突或影响正常输入，已恢复为默认值。请核对下方设置。")
            color: "#f5ce83"
            font.pixelSize: 13
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: page.hotkeyItems.length
                delegate: Rectangle {
                    readonly property var binding: page.hotkeyItems[index]
                    readonly property bool recording: page.recording && capture.field === binding.field
                    readonly property string currentVal: typeof page.config[binding.field] === "string"
                                                         ? page.config[binding.field] : binding.fallback
                    readonly property bool modified: currentVal !== binding.fallback

                    Layout.fillWidth: true
                    implicitHeight: Math.max(54, details.implicitHeight + 16)
                    radius: 9
                    color: recording ? "#1e3152" : "#141923"
                    border.color: recording ? "#6ea1ff" : "#242e40"
                    border.width: recording ? 1.5 : 1

                    Column {
                        id: details
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(1, parent.width - controls.width - 38)
                        spacing: 2

                        Text {
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: binding.title
                            color: "#eef2fa"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        Text {
                            id: bindingHint
                            width: parent.width
                            text: modified ? qsTr("%1（默认 %2）").arg(binding.hint).arg(settings.formatHotkey(binding.fallback))
                                           : binding.hint
                            color: "#9aabc9"
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    RowLayout {
                        id: controls
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.rightMargin: 12
                        spacing: 12

                        DarkButton {
                            visible: modified && !recording
                            text: qsTr("恢复默认")
                            variant: "ghost"
                            implicitHeight: 30
                            enabled: !settings.saving
                            Accessible.name: qsTr("恢复%1的默认快捷键").arg(binding.title)
                            onClicked: capture.restore(binding)
                        }

                        DarkButton {
                            Layout.preferredWidth: page.narrow ? 150 : 190
                            enabled: !settings.saving
                            Accessible.name: qsTr("%1，%2").arg(binding.title).arg(text)
                            Accessible.description: bindingHint.text
                            implicitHeight: 32
                            variant: recording ? "primary" : "secondary"
                            text: recording ? qsTr("请按下新组合键…")
                                            : (currentVal ? settings.formatHotkey(currentVal) : qsTr("已停用"))
                            onClicked: capture.start(binding)
                        }
                    }
                }
            }
        }
    }

    SectionCard {
        title: qsTr("内置编辑与鼠标快捷键")
        subtitle: qsTr("可在「输入」页调整 Shift、方括号与翻页键。鼠标操作仅适用于 Modern 候选窗。")

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: 16
            rowSpacing: 10

            Repeater {
                id: builtins
                readonly property var actions: [
                    { key: qsTr("单按 Shift"), desc: page.config.shift_tap_toggle === false ? page.switchedOff : qsTr("切换中英文。左 Shift 被占用时用右 Shift") },
                    { key: "Tab", desc: qsTr("组合期间切换「单字优先」过滤") },
                    { key: "[  /  ]", desc: page.config.bracket_select_char === false
                      ? qsTr("上一页 / 下一页候选") : qsTr("以词定字（取高亮多字词首/尾字）") },
                    { key: "-  /  =", desc: page.config.minus_equal_page === false
                      ? page.switchedOff : qsTr("中文候选翻页，智能混合保留常用赋值") },
                    { key: "Ctrl + ← / →", desc: qsTr("在预编辑区按拼音音节跳转光标") },
                    { key: "Ctrl + BackSpace", desc: qsTr("按拼音音节向后删除") },
                    { key: "Home / End", desc: qsTr("预编辑光标跳至首尾") },
                    { key: "Ctrl + Delete", desc: qsTr("遗忘/屏蔽当前高亮候选词") },
                    { key: "Ctrl + Shift + 1–9", desc: qsTr("按可见编号遗忘候选词") },
                    { key: qsTr("鼠标滚轮"), desc: qsTr("悬停候选窗上下翻页") },
                    { key: qsTr("右键候选词"), desc: qsTr("直接遗忘并屏蔽误学词条") }
                ]
                model: actions.length
                delegate: RowLayout {
                    readonly property var action: builtins.actions[index]
                    Accessible.role: Accessible.StaticText
                    Accessible.name: action.key + " · " + action.desc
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
                            text: action.key
                            color: "#b7cef7"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: action.desc
                        color: "#a7b5cc"
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
