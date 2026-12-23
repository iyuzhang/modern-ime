import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: lookup
    signal revealRequested(Item item)
    property bool initialized: false
    readonly property var choice: stage.candidates[stage.selected] || {}
    readonly property bool mixed: field.text === "key" || field.text === "keyi"
    readonly property var examples: [
        {label: qsTr("中英混输"), keys: "key"},
        {label: qsTr("拼音"), keys: "nihao"},
        {label: qsTr("英文补全"), keys: "insta"},
        {label: qsTr("拆字"), keys: "ujinjinjin"},
        {label: qsTr("算式"), keys: "v(1+2*3)"}
    ]

    title: qsTr("无需启用，先试试")
    subtitle: qsTr("默认全拼 · 智能混合 · 不读写个人词库")

    function showResults() {
        if (visible && field.activeFocus) revealRequested(helper)
    }

    function replaceKeys(keys) {
        field.text = keys
        field.forceActiveFocus()
        field.cursorPosition = field.text.length
    }

    function search() {
        if (!initialized || !visible) return
        copied.stop()
        wordLookup.query(field.text)
    }

    function move(delta) {
        const count = stage.candidates.length
        if (count) stage.selected = (stage.selected + delta + count) % count
    }

    Component.onCompleted: {
        initialized = true
        search()
    }
    onVisibleChanged: {
        if (visible) search()
        else if (initialized) wordLookup.close()
    }

    headerRight: [
        DarkButton {
            enabled: stage.candidates.length > 0
            text: copied.running ? qsTr("已复制") : qsTr("复制所选")
            Accessible.description: lookup.choice.text || ""
            onClicked: if (wordLookup.copy(stage.selected)) copied.restart()
            Timer { id: copied; interval: 1300 }
        }
    ]

    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: lookup.examples
            delegate: ExampleButton {
                chosen: index === 0 ? lookup.mixed : field.text === modelData.keys
                text: modelData.label
                Accessible.description: modelData.keys
                onClicked: lookup.replaceKeys(modelData.keys)
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        DarkTextField {
            id: field
            Layout.fillWidth: true
            Layout.minimumWidth: 80
            text: "key"
            font.pixelSize: 16
            selectByMouse: true
            inputMethodHints: Qt.ImhLatinOnly | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            maximumLength: 64
            validator: RegularExpressionValidator { regularExpression: /[!-~]*/ }
            placeholderText: qsTr("输入拼音、英文或算式")
            Accessible.name: qsTr("离线查词")
            Accessible.description: helper.text
            onActiveFocusChanged: if (activeFocus) Qt.callLater(lookup.showResults)
            onTextChanged: lookup.search()
            Keys.onUpPressed: lookup.move(-1)
            Keys.onDownPressed: lookup.move(1)
            Shortcut {
                sequence: "Ctrl+F"
                enabled: lookup.visible
                onActivated: {
                    field.forceActiveFocus()
                    field.selectAll()
                }
            }
        }

        DarkButton {
            text: field.text === "key" ? qsTr("加上 i") : (field.text === "keyi" ? qsTr("删去 i") : qsTr("重置"))
            onClicked: lookup.replaceKeys(field.text === "key" ? "keyi" : "key")
        }
    }

    CandidateStage {
        id: stage
        config: ({ theme: settings.config.theme, animation_style: settings.config.animation_style })
        candidates: lookup.compact && width < 630 ? wordLookup.candidates.slice(0, 3) : wordLookup.candidates
        spelling: wordLookup.spelling
        heightLimit: lookup.compact ? 122 : 178
        Layout.minimumHeight: 120
        onHeightChanged: if (lookup.initialized && field.activeFocus) Qt.callLater(lookup.showResults)
        onSelectedChanged: copied.stop()
        Text {
            anchors.centerIn: parent
            width: parent.width - 28
            visible: !stage.candidates.length
            text: {
                if (wordLookup.busy) return qsTr("正在查词…")
                if (wordLookup.failed) return qsTr("查词失败，请在「诊断」中检查系统拼音词典。")
                if (!field.text.length) return field.placeholderText
                return qsTr("没有候选词，请换个拼法。")
            }
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            font.pixelSize: 14
            color: "#c3d2ec"
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
    }

    Text {
        id: helper
        onHeightChanged: if (lookup.initialized && field.activeFocus) Qt.callLater(lookup.showResults)
        textFormat: Text.PlainText
        Layout.fillWidth: true
        text: {
            if (field.text === "key") return qsTr("再敲一个 i，看看首选词怎么变。按 Ctrl+F 试试自己的拼音。")
            if (field.text === "keyi" && stage.candidates.length)
                return qsTr("首选词变成了「%1」。删去 i 试试。").arg(stage.candidates[0].text)
            return qsTr("点击候选词，或在输入框中按 ↑ ↓ 选择。按 Ctrl+F 重新查词。")
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        color: "#c3d2ec"
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }
}
