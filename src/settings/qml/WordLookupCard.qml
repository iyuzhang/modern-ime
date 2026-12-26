import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: lookup
    required property bool nativePanel
    signal revealRequested(Item item)
    property bool initialized: false
    property bool copyPending: false
    readonly property string keys: field.text.trim()
    readonly property var choice: stage.candidates[stage.selected] || {}
    readonly property bool mixed: lookup.keys === "key" || lookup.keys === "keyi"
    readonly property var examples: [
        {label: qsTr("中英混输"), keys: "key"},
        {label: qsTr("连打词组"), keys: "dakaigithubkankan"},
        {label: qsTr("拼音"), keys: "nihao"},
        {label: qsTr("英文补全"), keys: "insta"},
        {label: qsTr("拆字"), keys: "ujinjinjin"},
        {label: qsTr("算式"), keys: "v(1+2*3)"}
    ]

    title: qsTr("无需启用，先试试")
    subtitle: nativePanel ? qsTr("全拼预览 · 不读写个人词库 · 实际输入时，原生候选窗的样式可能不同")
                          : qsTr("候选预览 · 默认全拼 · 不读写个人词库")

    function showResults() {
        if (!visible || !field.activeFocus) return
        revealRequested(lookup)
        revealRequested(field)
        revealRequested(helper)
    }

    function replaceKeys(keys) {
        field.text = keys
        field.forceActiveFocus()
        field.cursorPosition = field.text.length
        Qt.callLater(showResults)
    }

    function search() {
        if (!initialized || !visible) return
        copyPending = false
        copied.stop()
        wordLookup.query(field.text.trim())
        if (field.activeFocus) Qt.callLater(showResults)
    }

    function copySelection() {
        copyPending = wordLookup.busy
        if (!copyPending && wordLookup.copy(stage.selected)) copied.restart()
    }

    Connections {
        target: wordLookup
        function onChanged() {
            if (lookup.copyPending && !wordLookup.busy && lookup.visible && field.activeFocus)
                lookup.copySelection()
        }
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
        else if (initialized) {
            copyPending = false
            wordLookup.close()
        }
    }

    headerRight: [
        DarkButton {
            enabled: stage.candidates.length > 0
            text: copied.running ? qsTr("已复制") : qsTr("复制所选 ↵")
            Accessible.description: enabled ? qsTr("按 Enter 复制「%1」").arg(lookup.choice.text || "") : ""
            onClicked: lookup.copySelection()
            Timer { id: copied; interval: 1300 }
        }
    ]

    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: lookup.examples
            delegate: ExampleButton {
                chosen: index === 0 ? lookup.mixed : lookup.keys === modelData.keys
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
            Component.onCompleted: wordLookup.prepareEditor(field)
            placeholderText: qsTr("输入拼音、英文或算式")
            Accessible.name: qsTr("离线查词")
            Accessible.description: helper.text
            onActiveFocusChanged: {
                if (activeFocus) Qt.callLater(lookup.showResults)
                else lookup.copyPending = false
            }
            onAccepted: lookup.copySelection()
            onTextChanged: lookup.search()
            Keys.onUpPressed: lookup.move(-1)
            Keys.onDownPressed: lookup.move(1)
            Shortcut {
                sequence: "Ctrl+F"
                enabled: lookup.visible
                onActivated: {
                    field.forceActiveFocus()
                    field.selectAll()
                    Qt.callLater(lookup.showResults)
                }
            }
        }

        DarkButton {
            text: lookup.keys === "key" ? qsTr("加上 i") : (lookup.keys === "keyi" ? qsTr("删去 i") : qsTr("重置"))
            onClicked: lookup.replaceKeys(lookup.keys === "key" ? "keyi" : "key")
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
        onCandidateClicked: field.forceActiveFocus(Qt.MouseFocusReason)
        Text {
            anchors.centerIn: parent
            width: parent.width - 28
            visible: !stage.candidates.length
            text: {
                if (wordLookup.busy) return qsTr("正在查词…")
                if (wordLookup.invalid) return qsTr("请输入最多 64 个半角字母、数字或符号，中间不加空格。")
                if (wordLookup.failed) return qsTr("查词失败，请在「诊断」中检查系统拼音词典。")
                if (!lookup.keys.length) return field.placeholderText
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
            if (lookup.keys === "key")
                return field.activeFocus ? qsTr("再敲一个 i，看看首选词怎么变。按 Ctrl+F 试试自己的拼音。")
                                         : qsTr("点「加上 i」，看看首选词怎么变。按 Ctrl+F 试试自己的拼音。")
            if (lookup.keys === "dakaigithubkankan")
                return qsTr("dakai、github、kankan 连着打。启用后，按一次空格就能选中整组词。")
            if (lookup.keys === "keyi" && stage.candidates.length)
                return qsTr("首选词变成了「%1」。删去 i 试试。").arg(stage.candidates[0].text)
            return field.activeFocus ? qsTr("点击或按 ↑ ↓ 选词，按 Enter 复制。按 Ctrl+F 重新查词。")
                                     : qsTr("点击候选词，再按 Enter 复制。按 Ctrl+F 重新查词。")
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        color: "#c3d2ec"
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }
}
