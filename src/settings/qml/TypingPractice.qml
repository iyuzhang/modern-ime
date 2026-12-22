import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeysHelper
import "PinyinSchemes.js" as Schemes

SectionCard {
    id: practice
    required property bool ready
    required property bool inputActive
    required property int editorHeight
    required property var config

    readonly property bool needsSwitch: ready && !inputActive
    property int selected: 0
    readonly property var examples: buildExamples()
    readonly property var sample: examples[selected] || examples[0]
    property string previousText: ""
    readonly property string attempt: scratch.text.slice(previousText.length).trim()
    readonly property bool matched: {
        if (sample.date) {
            const today = new Date()
            return ["yyyy年M月d日", "yyyy-MM-dd", "yyyy/MM/dd"].some(function(format) {
                return Qt.formatDate(today, format) === attempt
            })
        }
        if (sample.symbol) return /^[→←↑↓↔↕⇒⇐⇔↗↘↖↙±×÷≠≈≤≥∞√∑∫∂∈∉∩∪⊂∅∀∃∴∵°‰]$/.test(attempt)
        return attempt === sample.target
    }
    onSelectedChanged: previousText = scratch.text

    title: qsTr("试打区")
    subtitle: config.learn_from_input === false ? qsTr("自动学习已关闭，试打不会记住新词或中英文选择。")
                                               : qsTr("试打和日常输入共用本机的学习记录。")
    headerRight: [
        DarkButton {
            text: qsTr("清空")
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
        if (!english) {
            const keys = Schemes.helloKeys[config.pinyin_scheme] || "nihao"
            result.push({label: full ? qsTr("拼音") : qsTr("双拼"),
                         hint: qsTr("输入 %1，按空格选择「你好」。").arg(keys), target: "你好"})
            if (mixed && full)
                result.push({label: qsTr("中英混输"), hint: qsTr("输入 key，按 %1 保留英文。再输入 keyi，按空格选择「可以」。").arg(rawKey),
                             target: config.insert_spacing === false ? "key可以" : "key 可以"})
        }
        if (mixed || english)
            result.push({label: qsTr("命令"), hint: english ? qsTr("当前为英文直输。输入 git status，或在「输入」页切换到智能混合。")
                        : qsTr("输入 git，按空格。再输入 status，按 %1 提交原文。").arg(rawKey), target: "git status"})
        if (mixed && config.enable_english_completion)
            result.push({label: qsTr("英文补全"), hint: qsTr("输入 kuber，按候选词对应的数字键选择 kubernetes。"), target: "kubernetes"})
        if (!english && config.enable_quick_expressions) {
            result.push({label: qsTr("算式"), hint: qsTr("输入 v(1+2*3)，按空格提交计算结果 7。"), target: "7"})
            result.push({label: qsTr("日期"), hint: qsTr("输入 rq，从候选词中选出需要的日期格式。"), date: true})
            if (full) {
                result.push({label: qsTr("拆字"), hint: qsTr("「鑫」由三个「金」组成。输入 ujinjinjin，选择「鑫」。"), target: "鑫"})
                result.push({label: qsTr("符号"), hint: qsTr("输入 ujt 选择箭头符号，或输入 usx 选择数学符号。"), symbol: true})
            }
        }
        return result
    }

    function begin() {
        if (needsSwitch) previousText = scratch.text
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

    StackLayout {
        Layout.fillWidth: true
        currentIndex: practice.needsSwitch ? 1 : 0
        RowLayout {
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
                text: qsTr("已完成")
                color: "#72dfb1"
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
        }
        RowLayout {
            spacing: 12
            Text {
                id: switchHint
                Layout.fillWidth: true
                text: qsTr("当前使用的是其他输入法或键盘布局。")
                color: "#f5ce83"
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
            DarkButton {
                implicitHeight: 30
                text: qsTr("切换到 Modern IME")
                variant: "primary"
                Accessible.description: switchHint.text + " (Alt+T)"
                onClicked: practice.begin()
            }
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
            onTextChanged: if (!text.startsWith(practice.previousText)) practice.previousText = ""
            onActiveFocusChanged: if (activeFocus && practice.ready && practice.visible) settings.checkInputMethod()
            padding: 14
            readOnly: !practice.ready
            placeholderText: !practice.ready ? qsTr("启用后，请先切换到 Modern 输入法。")
                             : practice.needsSwitch ? qsTr("按 Alt+T 切换。已输入的文字会保留。")
                             : qsTr("在这里试打，切换示例会保留已输入的文字。")
            Accessible.name: qsTr("试打区")
            Accessible.description: practice.needsSwitch ? switchHint.text + " " + placeholderText : practice.sample.hint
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
