import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "PinyinSchemes.js" as Schemes

SectionCard {
    id: practice
    required property bool inputActive
    required property string dictationHint
    signal revealRequested(Item item)
    required property int editorHeight
    required property var config

    readonly property bool editorFocused: scratch.activeFocus
    readonly property bool needsSwitch: editorFocused && !inputActive
    property int selected: 0
    readonly property var examples: buildExamples()
    readonly property var sample: examples[selected] || examples[0]
    property string previousText: ""
    readonly property string attempt: scratch.text.slice(previousText.length).trim()
    readonly property bool matched: {
        if (sample.dictation) return attempt.replace(/[。！？.!?]$/, "") === sample.target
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
            focusPolicy: Qt.TabFocus
            variant: "ghost"
            implicitHeight: 30
            enabled: scratch.text.length > 0 || scratch.preeditText.length > 0
            accelerator: scratch.activeFocus ? "Ctrl+L" : ""
            onClicked: {
                practice.discardPreedit()
                scratch.clear()
                scratch.forceActiveFocus()
            }
        }
    ]

    function buildExamples() {
        const english = config.input_mode === "english"
        const mixed = config.input_mode === "auto"
        const full = config.pinyin_scheme === "full_pinyin"
        const rawKey = settings.formatHotkey(config.commit_raw_hotkey || "Return")
        const result = []
        if (!english) {
            const keys = Schemes.helloKeys[config.pinyin_scheme] || "nihao"
            result.push({label: full ? qsTr("拼音") : qsTr("双拼"),
                         hint: qsTr("输入 %1，按空格选择「你好」。").arg(keys), target: "你好"})
            if (mixed && full)
                result.push({label: qsTr("中英混输"), hint: qsTr("输入 key，按 %1 保留英文。再输入 key，接着敲 i，按空格选择「可以」。").arg(rawKey),
                             target: config.insert_spacing === false ? "key可以" : "key 可以"})
        }
        if (mixed || english)
            result.push({label: qsTr("命令"), hint: english ? qsTr("当前为英文直输。输入 git status，或在「输入」页切换到智能混合。")
                        : qsTr("输入 git，按空格。再输入 status，按 %1 提交原文。").arg(rawKey), target: "git status"})
        if (mixed && config.enable_english_completion)
            result.push({label: qsTr("英文补全"), hint: config.digit_policy === "literal"
                        ? qsTr("输入 insta，移动高亮到 install，按空格补全单词。")
                        : qsTr("输入 insta，按 install 旁的数字键补全单词。"), target: "install"})
        if (mixed && config.digit_policy === "literal")
            result.push({label: qsTr("字母与数字"), hint: qsTr("连续输入 foo2，数字会跟在字母后面。"), target: "foo2"})
        if (!english && config.enable_quick_expressions) {
            result.push({label: qsTr("算式"), hint: qsTr("输入 v(1+2*3)，按空格提交计算结果 7。"), target: "7"})
            result.push({label: qsTr("日期"), hint: qsTr("输入 rq，从候选词中选出需要的日期格式。"), date: true})
            if (full) {
                result.push({label: qsTr("拆字"), hint: qsTr("「鑫」由三个「金」组成。输入 ujinjinjin，选择「鑫」。"), target: "鑫"})
                result.push({label: qsTr("符号"), hint: qsTr("输入 ujt 选择箭头符号，或输入 usx 选择数学符号。"), symbol: true})
            }
        }
        if (dictationHint) {
            result.push({label: qsTr("听写"), dictation: true,
                         target: config.voice_format_numbers === false ? "今天跑了三点五公里" : "今天跑了3.5公里",
                         hint: qsTr("%1 试着说「今天跑了三点五公里」。").arg(dictationHint)})
        }
        return result
    }

    function beginDictation() {
        const index = examples.findIndex(item => item.dictation)
        if (index < 0) return
        selectExample(index)
    }

    function selectExample(index) {
        discardPreedit()
        selected = index
        previousText = scratch.text
        scratch.deselect()
        scratch.cursorPosition = scratch.length
        begin()
    }

    function revealEditor() {
        if (editorFocused && visible) revealRequested(editor)
    }

    function discardPreedit() {
        if (!scratch.activeFocus || !scratch.preeditText.length) return
        // Preserve the editor contents if the platform commits raw keys during reset.
        const committed = scratch.text
        const cursor = scratch.cursorPosition
        Qt.inputMethod.reset()
        if (scratch.text !== committed) {
            scratch.text = committed
            scratch.cursorPosition = cursor
        }
    }

    function begin() {
        if (!inputActive) previousText = scratch.text
        scratch.forceActiveFocus()
        Qt.callLater(function() {
            if (scratch.activeFocus && practice.visible) settings.switchForTyping()
        })
    }

    onExamplesChanged: if (selected >= examples.length) selected = 0

    Flow {
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: practice.examples
            delegate: ExampleButton {
                chosen: index === practice.selected
                text: modelData.label
                Accessible.description: modelData.hint
                onClicked: practice.selectExample(index)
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
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            color: "#c3d2ec"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }
        Text {
            visible: practice.matched
            text: qsTr("已完成")
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            color: "#72dfb1"
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    ScrollView {
        id: editor
        Layout.fillWidth: true
        Layout.preferredHeight: practice.editorHeight
        onYChanged: if (practice.editorFocused) Qt.callLater(practice.revealEditor)
        onHeightChanged: if (practice.editorFocused) Qt.callLater(practice.revealEditor)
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
            onActiveFocusChanged: if (activeFocus) Qt.callLater(function() {
                if (!scratch.activeFocus || !practice.visible) return
                practice.revealEditor()
                settings.checkInputMethod()
            })
            padding: 14
            placeholderText: practice.needsSwitch ? qsTr("按 Alt+T 切换到 Modern IME。")
                                                 : qsTr("在这里试打，切换示例会保留已输入的文字。")
            Accessible.name: qsTr("试打区")
            Accessible.description: practice.needsSwitch ? placeholderText : practice.sample.hint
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
