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
    readonly property string entered: scratch.text.slice(previousText.length).replace(/^\s+/, "")
    readonly property string attempt: entered.trim()
    readonly property var mixedParts: ["可以", "用", " apt", " install", " git"]
    readonly property int mixedStep: {
        if (!sample.mixed) return 0
        let prefix = ""
        for (let i = 0; i < mixedParts.length; ++i) {
            prefix += mixedParts[i]
            if (!entered.startsWith(prefix)) return i
        }
        return mixedParts.length
    }
    readonly property string guidance: sample.mixed ? mixedHint() : sample.hint
    readonly property bool matched: {
        if (scratch.preeditText.length) return false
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

    // Derive each prompt from the editor so backspacing or typing the full command works too.
    function mixedHint() {
        if (matched) return qsTr("在其他应用里，如果 apt 前没有空格，选完「用」后再按一次空格。")
        if (entered === "key") return qsTr("退格删掉 key，再连续输入 keyi，按空格。")
        if (entered.startsWith("可以用apt")) return qsTr("在「用」和 apt 之间补一个空格。")
        if (!sample.target.startsWith(entered))
            return qsTr("可以直接改字。再点「中英混输」能保留文字，重新练习。")
        const pending = scratch.preeditText.toLowerCase()
        switch (mixedStep) {
        case 0:
            if (pending === "key") return qsTr("现在接着敲 i，看看首选有什么变化。")
            if (pending === "keyi") return qsTr("选择「可以」。如果它排在第一位，按空格即可。")
            return sample.hint
        case 1:
            return qsTr("输入 yong，按空格选「用」。")
        case 2:
            if (config.insert_spacing === false && entered === "可以用")
                return qsTr("先按空格，再输入 apt，按空格确认。")
            return qsTr("直接输入 apt，按空格确认。")
        case 3:
            if (entered.endsWith("apt")) return qsTr("在 apt 后按一次空格。")
            if (!config.enable_english_completion || config.digit_policy === "literal" || pending === "install")
                return qsTr("输入完整的 install，按空格确认。")
            return qsTr("输入 insta，按 install 旁的编号。也可以打完整个单词。")
        default:
            if (entered.endsWith("install")) return qsTr("在 install 后按一次空格。")
            return qsTr("最后输入 git，按 %1 提交原文。").arg(settings.formatHotkey(config.commit_raw_hotkey || "Return"))
        }
    }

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
                result.push({label: qsTr("中英混输"), mixed: true, target: mixedParts.join(""),
                             hint: qsTr("先输入 key，暂时不要选词。")})
        }
        if (mixed && full && config.enable_english_completion) {
            const open = config.traditional_chinese ? "打開" : "打开"
            const phrase = [open, "GitHub", "看看"].join(config.insert_spacing === false ? "" : " ")
            result.push({label: qsTr("连打词组"), target: phrase,
                         hint: qsTr("连续输入 dakaigithubkankan，按一次空格，打出「%1」。").arg(phrase)})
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

    Row {
        visible: practice.sample.mixed === true
        spacing: 12
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("试着输入 %1").arg(practice.sample.target || "")
        Text {
            text: qsTr("目标")
            color: "#a9bbd6"
            font.pixelSize: 15
            Accessible.ignored: true
        }
        Row {
            Repeater {
                model: practice.mixedParts
                delegate: Text {
                    required property string modelData
                    required property int index
                    text: modelData
                    color: index < practice.mixedStep ? "#72dfb1" : (index === practice.mixedStep ? "#a3c7ff" : "#c3d2ec")
                    font.underline: index === practice.mixedStep
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    Accessible.ignored: true
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Text {
            Layout.fillWidth: true
            text: practice.guidance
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
            Accessible.description: practice.needsSwitch ? placeholderText : practice.guidance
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
