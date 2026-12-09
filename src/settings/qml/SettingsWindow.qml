import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    color: "#0e1117"
    focus: true

    property int page: 0
    property var config: ({})
    property var diagData: ({})
    property string captureField: ""
    property string captureBanner: ""
    property bool captureError: false
    property string toastText: ""
    property string toastTone: "info" // "info" | "success" | "warn"

    readonly property bool serviceConnected: settings.diagnostics.length > 0

    readonly property var navItems: [
        { icon: "overview", label: "概览" },
        { icon: "input", label: "输入" },
        { icon: "lexicon", label: "词库" },
        { icon: "voice", label: "语音" },
        { icon: "appearance", label: "外观" },
        { icon: "hotkeys", label: "快捷键" },
        { icon: "diagnostics", label: "诊断" }
    ]

    function showToast(message, tone) {
        if (!message || message.length === 0) return
        toastText = message
        toastTone = tone || (message.indexOf("失败") !== -1 || message.indexOf("未保存") !== -1 ? "warn" : "success")
        toastTimer.restart()
    }

    function parseDiagnosticsSafe() {
        if (!settings.diagnostics) {
            diagData = ({})
            return
        }
        try {
            diagData = JSON.parse(settings.diagnostics)
        } catch (e) {
            diagData = ({})
        }
    }

    function saveField(field, value) {
        const next = JSON.parse(JSON.stringify(config))
        next[field] = value
        if (settings.saveConfig(JSON.stringify(next))) {
            config = next
        }
    }

    function saveFuzzyFlag(name, checked) {
        const next = JSON.parse(JSON.stringify(config))
        if (!next.fuzzy_pinyin) next.fuzzy_pinyin = {}
        next.fuzzy_pinyin[name] = checked
        if (settings.saveConfig(JSON.stringify(next))) {
            config = next
        }
    }

    function capturedKey(event) {
        if (event.key >= Qt.Key_F1 && event.key <= Qt.Key_F35) return "F" + (event.key - Qt.Key_F1 + 1)
        const names = {}
        names[Qt.Key_Escape] = "Escape"; names[Qt.Key_Return] = "Return"; names[Qt.Key_Enter] = "KP_Enter"; names[Qt.Key_Space] = "space"
        names[Qt.Key_Left] = "Left"; names[Qt.Key_Right] = "Right"; names[Qt.Key_Up] = "Up"; names[Qt.Key_Down] = "Down"
        names[Qt.Key_PageUp] = "Page_Up"; names[Qt.Key_PageDown] = "Page_Down"; names[Qt.Key_Home] = "Home"; names[Qt.Key_End] = "End"
        names[Qt.Key_Backspace] = "BackSpace"; names[Qt.Key_Delete] = "Delete"; names[Qt.Key_Tab] = "Tab"
        names[Qt.Key_BracketLeft] = "bracketleft"; names[Qt.Key_BracketRight] = "bracketright"
        names[Qt.Key_Period] = "period"; names[Qt.Key_Comma] = "comma"; names[Qt.Key_Minus] = "minus"; names[Qt.Key_Equal] = "equal"
        if (names[event.key]) return names[event.key]
        if (event.text && /^[a-zA-Z0-9]$/.test(event.text)) {
            return (event.modifiers & Qt.ShiftModifier) ? event.text.toUpperCase() : event.text.toLowerCase()
        }
        return ""
    }

    function handleCapturedKey(event) {
        if (!captureField) return
        const name = capturedKey(event)
        if (!name || event.key === Qt.Key_Control || event.key === Qt.Key_Alt || event.key === Qt.Key_Shift || event.key === Qt.Key_Meta) {
            captureError = true
            captureBanner = "请按下至少一个非修饰键，例如 F8、Ctrl+Enter 或 PgUp。"
            event.accepted = true
            return
        }
        const modifiers = []
        if (event.modifiers & Qt.ControlModifier) modifiers.push("Control")
        if (event.modifiers & Qt.AltModifier) modifiers.push("Alt")
        if (event.modifiers & Qt.MetaModifier) modifiers.push("Super")
        if ((event.modifiers & Qt.ShiftModifier) && !/^[a-z]$/.test(name)) modifiers.push("Shift")
        const binding = modifiers.concat([name]).join("+")
        const next = JSON.parse(JSON.stringify(config))
        next[captureField] = binding
        if (settings.saveConfig(JSON.stringify(next))) {
            config = next
            captureError = false
            captureBanner = ""
            captureField = ""
            showToast("快捷键已更新并生效", "success")
        } else {
            captureError = true
            captureBanner = "未保存：快捷键无效、缺少修饰键，或与其他操作冲突。"
        }
        event.accepted = true
    }

    function resetAllHotkeys() {
        const next = JSON.parse(JSON.stringify(config))
        next.mode_toggle_hotkey = "Control+Alt+space"
        next.punctuation_toggle_hotkey = "Control+period"
        next.traditional_toggle_hotkey = "Control+Shift+F"
        next.voice_hotkey = "F8"
        next.cancel_hotkey = "Escape"
        next.commit_raw_hotkey = "Return"
        next.previous_page_hotkey = "Page_Up"
        next.next_page_hotkey = "Page_Down"
        next.previous_candidate_hotkey = "Left"
        next.next_candidate_hotkey = "Right"
        if (settings.saveConfig(JSON.stringify(next))) {
            config = next
            captureField = ""
            captureBanner = ""
            captureError = false
            showToast("全部快捷键已恢复为默认设置", "success")
        }
    }

    Keys.onPressed: function(event) { root.handleCapturedKey(event) }

    onPageChanged: {
        if (page !== 5) {
            captureField = ""
            captureBanner = ""
            captureError = false
        }
    }

    Timer {
        id: toastTimer
        interval: 3400
        onTriggered: root.toastText = ""
    }

    Component.onCompleted: {
        try { config = JSON.parse(settings.configJson || "{}") } catch (e) { config = ({}) }
        parseDiagnosticsSafe()
        settings.refresh()
    }

    Connections {
        target: settings
        function onChanged() {
            try { root.config = JSON.parse(settings.configJson || "{}") } catch (e) {}
            root.parseDiagnosticsSafe()
        }
        function onNotification(message) {
            root.showToast(message)
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        // Sidebar navigation rail
        Rectangle {
            Layout.preferredWidth: 218
            Layout.fillHeight: true
            radius: 14
            color: "#151922"
            border.color: "#232a38"
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 6

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 10
                    Layout.leftMargin: 6
                    spacing: 4
                    Text {
                        text: "Modern IME"
                        color: "#f4f7ff"
                        font.pixelSize: 21
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "本地智能中英与语音输入"
                        color: "#8190ab"
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }

                Repeater {
                    model: root.navItems
                    delegate: Rectangle {
                        readonly property bool active: index === root.page
                        Layout.fillWidth: true
                        implicitHeight: 38
                        radius: 8
                        color: active ? "#213250" : (navMouse.containsMouse ? "#1c2331" : "transparent")
                        Behavior on color { ColorAnimation { duration: 90 } }

                        Rectangle {
                            visible: active
                            width: 3
                            height: 18
                            radius: 1.5
                            anchors.left: parent.left
                            anchors.leftMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#6ea1ff"
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 12
                            spacing: 10

                            NavIcon {
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                name: modelData.icon
                                strokeColor: active ? "#8bb6ff" : (navMouse.containsMouse ? "#c6d1e3" : "#7e8ea8")
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.label
                                color: active ? "#ffffff" : "#c6d1e3"
                                font.pixelSize: 14
                                font.weight: active ? Font.DemiBold : Font.Normal
                            }
                        }

                        MouseArea {
                            id: navMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.page = index
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 9
                    color: "#11151e"
                    border.color: "#242d3e"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8

                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: root.serviceConnected ? "#4cc38a" : "#e56b6f"
                        }

                        Text {
                            Layout.fillWidth: true
                            text: root.serviceConnected ? "服务在线" : "服务未连接"
                            color: root.serviceConnected ? "#b7e8cf" : "#ffb4ab"
                            font.pixelSize: 12
                        }

                        Text {
                            text: "v0.3.0"
                            color: "#6c7a93"
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        // Main content area
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 14
            color: "#151922"
            border.color: "#232a38"
            border.width: 1
            clip: true

            StackLayout {
                anchors.fill: parent
                anchors.margins: 26
                anchors.rightMargin: 14
                currentIndex: root.page

                OverviewPage {
                    diagData: root.diagData
                    serviceConnected: root.serviceConnected
                }

                InputPage {
                    config: root.config
                    onSaveField: function(field, value) { root.saveField(field, value) }
                    onSaveFuzzy: function(flagName, checked) { root.saveFuzzyFlag(flagName, checked) }
                }

                LexiconPage {}

                VoicePage {
                    config: root.config
                    onSaveField: function(field, value) { root.saveField(field, value) }
                }

                AppearancePage {
                    config: root.config
                    onSaveField: function(field, value) { root.saveField(field, value) }
                }

                HotkeysPage {
                    config: root.config
                    captureField: root.captureField
                    captureBanner: root.captureBanner
                    captureError: root.captureError
                    onStartCapture: function(field, title) {
                        root.captureField = field
                        root.captureError = false
                        root.captureBanner = "正在录入「" + title + "」，请直接按下新组合键（按 Esc 也会被录制，如需退出请点击右侧取消录入）。"
                        root.forceActiveFocus()
                    }
                    onCancelCapture: {
                        root.captureField = ""
                        root.captureError = false
                        root.captureBanner = ""
                    }
                    onResetSingleHotkey: function(field, defaultBinding) {
                        root.saveField(field, defaultBinding)
                    }
                    onResetAllHotkeys: root.resetAllHotkeys()
                }

                DiagnosticsPage {
                    diagData: root.diagData
                    rawDiagnostics: settings.diagnostics
                    serviceConnected: root.serviceConnected
                    onNotifyToast: function(msg) { root.showToast(msg, "success") }
                }
            }

            // Floating global toast banner
            Rectangle {
                id: toast
                visible: root.toastText.length > 0
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 24
                anchors.bottomMargin: 20
                width: Math.min(parent.width - 48, toastLabel.implicitWidth + 36)
                height: 38
                radius: 9
                color: root.toastTone === "warn" ? "#3b2326" : "#183329"
                border.color: root.toastTone === "warn" ? "#91454d" : "#2f7859"
                border.width: 1
                z: 10

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 8
                    Rectangle {
                        width: 7
                        height: 7
                        radius: 3.5
                        color: root.toastTone === "warn" ? "#ff8b94" : "#4cc38a"
                    }
                    Text {
                        id: toastLabel
                        Layout.fillWidth: true
                        text: root.toastText
                        color: root.toastTone === "warn" ? "#ffd2d6" : "#d7f7e7"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
