import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeysHelper

SectionCard {
    id: practice
    required property bool ready
    required property int editorHeight
    required property var config

    property int selected: 0
    readonly property var examples: buildExamples()
    readonly property var sample: examples[selected] || examples[0]
    readonly property bool matched: sample.target.length > 0 && scratch.text.trim().endsWith(sample.target)

    title: "试打区"
    subtitle: "试打和日常输入共用本机的学习记录。"
    headerRight: [
        DarkButton {
            text: "清空"
            variant: "ghost"
            implicitHeight: 30
            enabled: scratch.text.length > 0
            onClicked: {
                scratch.clear()
                scratch.forceActiveFocus()
            }
        }
    ]

    function buildExamples() {
        const english = config.input_mode === "english"
        const mixed = config.input_mode === "auto"
        const full = config.pinyin_scheme === "full_pinyin"
        const rawKey = KeysHelper.format(config.commit_raw_hotkey || "Return")
        const result = []
        if (!english && full) {
            result.push({label: "拼音", hint: "输入 nihao，按空格选择「你好」。", target: "你好"})
            if (mixed)
                result.push({label: "中英混输", hint: "输入 key，按 " + rawKey + " 保留英文。再输入 keyi，按空格选择「可以」。", target: "可以"})
        } else if (!english) {
            result.push({label: "双拼", hint: "使用当前双拼方案输入「你好」，按空格选择候选词。", target: "你好"})
        }
        if (mixed || english)
            result.push({label: "命令", hint: english ? "当前为英文直输。输入 git status，或在「输入」页切换到智能混合。"
                        : "输入 git，按空格。再输入 status，按 " + rawKey + " 提交原文。", target: "git status"})
        if (mixed && config.enable_english_completion)
            result.push({label: "英文补全", hint: "输入 kuber，按候选词对应的数字键选择 kubernetes。", target: "kubernetes"})
        if (!english && config.enable_quick_expressions) {
            result.push({label: "算式", hint: "输入 v1+2*3，按空格提交计算结果 7。", target: "7"})
            result.push({label: "日期", hint: "输入 rq，从候选词中选出需要的日期格式。", target: ""})
            if (full) {
                result.push({label: "拆字", hint: "「鑫」由三个「金」组成。输入 ujinjinjin，选择「鑫」。", target: "鑫"})
                result.push({label: "符号", hint: "输入 ujt 选择箭头符号，或输入 usx 选择数学符号。", target: ""})
            }
        }
        return result
    }

    function begin() {
        scratch.forceActiveFocus()
        Qt.callLater(function() {
            if (scratch.activeFocus && practice.visible && practice.ready) settings.switchForTyping()
        })
    }

    onExamplesChanged: if (selected >= examples.length) selected = 0

    Flow {
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: practice.examples
            delegate: Button {
                id: example
                readonly property bool chosen: index === practice.selected
                text: modelData.label
                implicitHeight: 30
                horizontalPadding: 11
                verticalPadding: 0
                hoverEnabled: true
                Accessible.description: modelData.hint
                Accessible.selected: chosen
                onClicked: {
                    practice.selected = index
                    scratch.forceActiveFocus()
                }

                background: Rectangle {
                    color: example.chosen ? "#294574" : (example.hovered ? "#273247" : "#151b26")
                    border.color: example.visualFocus ? "#a3c7ff" : (example.chosen ? "#4e78bc" : "#303c52")
                    radius: 7
                }

                contentItem: Text {
                    text: example.text
                    color: example.chosen ? "#edf5ff" : "#c7d4eb"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Text {
            Layout.fillWidth: true
            text: practice.sample.hint
            textFormat: Text.PlainText
            color: "#c3d2ec"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }
        Text {
            visible: practice.matched
            text: "已完成"
            color: "#72dfb1"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    ScrollView {
        id: editor
        Layout.fillWidth: true
        Layout.preferredHeight: practice.editorHeight
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        background: Rectangle {
            radius: 9
            color: "#101620"
            border.color: scratch.activeFocus ? "#80afff" : "#37455d"
            border.width: scratch.activeFocus ? 2 : 1
        }

        TextArea {
            id: scratch
            objectName: "typingPractice"
            padding: 14
            readOnly: !practice.ready
            placeholderText: practice.ready ? "在这里试打，切换示例会保留已输入的文字。"
                                             : "启用后，请先切换到 Modern 输入法。"
            Accessible.name: "试打区"
            Accessible.description: practice.sample.hint
            color: "#eef2fa"
            placeholderTextColor: "#92a3c2"
            selectionColor: "#355a9c"
            selectedTextColor: "#ffffff"
            font.pixelSize: 16
            wrapMode: TextArea.Wrap
            selectByMouse: true
            tabStopDistance: 40
            activeFocusOnTab: true
            Keys.onTabPressed: function(event) {
                if (scratch.preeditText.length === 0) scratch.nextItemInFocusChain().forceActiveFocus(Qt.TabFocusReason)
                else event.accepted = false
            }
            background: null
        }
    }
}
