import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

Rectangle {
    id: root
    color: "#11151e"
    focus: true

    property int page: 0
    property bool closingConfirmed: false
    property bool closeAfterSave: false
    property bool closeAfterColors: false
    readonly property bool small: width < 860
    readonly property bool canEdit: settings.connected && !settings.saving
    readonly property bool canAdjust: canEdit || settings.adjusting

    function navigate(index, keyboard = true) {
        if (!settings.connected && index !== 0 && index !== 6) index = 0
        page = index
        nav.focusCurrent(keyboard)
    }

    function saveField(field, value, preview = false) {
        const patch = {}
        patch[field] = value
        if (preview) settings.adjustConfig(patch)
        else settings.saveConfig(patch)
    }

    function saveFuzzyFlag(name, checked) {
        const fuzzy = Object.assign({}, settings.previewConfig.fuzzy_pinyin || {})
        fuzzy[name] = checked
        settings.adjustConfig({fuzzy_pinyin: fuzzy})
    }

    function notify(message, error, belowHeader = false) {
        const focusItem = root.Window.window && root.Window.window.activeFocusItem
        toast.above = !belowHeader && !!focusItem
                      && focusItem.mapToItem(root, 0, focusItem.height).y > root.height - 80
        toast.configError = false
        toast.label = message
        toast.error = error
        toastTimer.restart()
    }

    Connections {
        target: uiLanguage
        function onSaveFailed(message) { root.notify(message, true) }
        function onChanged() { toastTimer.stop() }
    }

    // Fcitx 5.1 can change the current input method without notifying clients.
    Timer {
        interval: 900
        repeat: true
        triggeredOnStart: true
        running: root.visible && !!root.Window.window && root.Window.window.visible && root.Window.window.active
                 && (root.page === 0 || root.page === 6) && overview.added
        onTriggered: settings.checkInputMethod()
    }

    Connections {
        target: classicColors
        function onFinished(success, message) {
            root.notify(message, !success, true)
            if (!root.closeAfterColors) return
            root.closeAfterColors = false
            if (success) Qt.callLater(function() { root.Window.window.close() })
        }
    }

    Connections {
        target: settings
        function onStatusChanged() {
            if (!settings.connected) {
                root.closeAfterSave = false
                if (root.page !== 6) root.page = 0
            }
        }
        function onConfigSaved(success, error) {
            if (toast.configError) toastTimer.stop()
            if (error && !configAlert.visible) {
                root.notify(error, true)
                toast.configError = true
            }
            if (!root.closeAfterSave) return
            root.closeAfterSave = false
            if (success) Qt.callLater(function() { root.Window.window.close() })
        }
        function onVoiceModelInstallChanged() {
            if (root.page === 3 && settings.voiceModelInstallRunning) toastTimer.stop()
        }
        function onDictInstallChanged() {
            if (root.page === 2 && settings.dictInstallRunning) toastTimer.stop()
        }
        function onInstallationFailed(voice, message) {
            if (root.page === (voice ? 3 : 2)) toastTimer.stop()
            else root.notify(message, true)
        }
        function onNotification(message, error) { root.notify(message, error) }
    }

    ConfirmationDialog {
        id: closePrompt
        cancelLabel: qsTr("继续安装")
    }
    Connections {
        target: root.Window.window
        function onClosing(event) {
            if (classicColors.writing) {
                event.accepted = false
                root.closeAfterColors = true
                root.notify(qsTr("正在保存配色，完成后将自动关闭。"), false)
                return
            }
            if (settings.adjusting) {
                event.accepted = false
                root.closeAfterSave = true
                root.notify(qsTr("正在保存，完成后将自动关闭。"), false)
                return
            }
            if (root.closingConfirmed || (!settings.voiceModelInstallRunning && !settings.dictInstallRunning)) return
            event.accepted = false
            if (closePrompt.visible) return
            closePrompt.ask(qsTr("安装尚未完成"), qsTr("关闭窗口会中断当前安装。稍后可以重新下载或导入。"),
                            qsTr("中断并关闭"), true, function() {
                                root.closingConfirmed = true
                                root.Window.window.close()
                            })
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Navigation {
            id: nav
            Layout.fillHeight: true
            Layout.preferredWidth: root.width < 760 ? 68 : (root.width < 970 ? 164 : 214)
            currentPage: root.page
            compact: root.width < 760
            shortcutsEnabled: !hotkeys.recording && !closePrompt.visible
            onNavigate: function(index, keyboard) { root.navigate(index, keyboard) }
        }

        Item {
            Layout.fillHeight: true
            Layout.fillWidth: true

            StackLayout {
                anchors.fill: parent
                anchors.topMargin: configAlert.visible ? configAlert.height + 20 : (root.height < 520 ? 14 : 24)
                anchors.leftMargin: root.small ? 16 : 28
                anchors.rightMargin: root.small ? 4 : 12
                anchors.bottomMargin: 8
                currentIndex: root.page

                OverviewPage {
                    id: overview
                    dictationHint: voicePage.configured ? voicePage.shortcutHint : ""
                    themeName: qsTranslate("CandidateThemes", appearance.activeTheme.name)
                    onNavigate: function(index) { root.navigate(index) }
                }

                InputPage {
                    id: inputPage
                    enabled: root.canAdjust
                    config: settings.previewConfig
                    onSaveField: function(field, value) { root.saveField(field, value, true) }
                    onSaveFuzzy: function(flagName, checked) { root.saveFuzzyFlag(flagName, checked) }
                }

                LexiconPage {}

                VoicePage {
                    id: voicePage
                    enabled: root.canEdit
                    config: settings.config
                    inputAdded: overview.added
                    onPracticeRequested: {
                        root.navigate(0)
                        Qt.callLater(overview.tryDictation)
                    }
                    onSaveField: function(field, value) { root.saveField(field, value) }
                }

                AppearancePage {
                    id: appearance
                    nativePanel: overview.nativePanel
                    canPractice: overview.added
                    onPracticeRequested: {
                        root.navigate(0)
                        Qt.callLater(overview.tryTyping)
                    }
                    enabled: root.canAdjust
                    config: settings.previewConfig
                    onOpenDisplaySettings: {
                        root.navigate(1)
                        Qt.callLater(inputPage.focusDisplayMode)
                    }
                    onSaveField: function(field, value) { root.saveField(field, value, true) }
                }

                HotkeysPage {
                    id: hotkeys
                    config: settings.config
                }

                DiagnosticsPage {}
            }

            DarkButton {
                id: configAlert
                visible: settings.connected && settings.diagnostics.config_healthy === false && root.page !== 6
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: root.small ? 16 : 28
                anchors.rightMargin: root.small ? 20 : 28
                anchors.topMargin: 10
                variant: "danger"
                text: qsTr("设置文件不可用，已暂停保存。点击查看诊断")
                onVisibleChanged: if (visible && toast.configError) toastTimer.stop()
                onClicked: root.navigate(6)
            }

            Rectangle {
                id: toast
                property string label: ""
                property bool error: false
                property bool above: false
                property bool configError: false
                visible: toastTimer.running
                anchors.horizontalCenter: parent.horizontalCenter
                y: above ? (configAlert.visible ? configAlert.y + configAlert.height + 8 : 16)
                         : parent.height - height - 16
                width: Math.min(parent.width - 40, Math.ceil(toastMeasure.advanceWidth) + 36)
                height: toastLabel.implicitHeight + 20
                radius: 9
                color: error ? "#40242c" : "#15382f"
                border.color: error ? "#b65363" : "#33876d"

                TextMetrics {
                    id: toastMeasure
                    text: toast.label
                    font: toastLabel.font
                }
                Text {
                    id: toastLabel
                    anchors.centerIn: parent
                    width: parent.width - 32
                    text: toast.label
                    textFormat: Text.PlainText
                    color: toast.error ? "#ffd2d6" : "#d7f7e7"
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    Accessible.role: Accessible.AlertMessage
                    Accessible.name: text
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: toastTimer.stop()
                }
                Timer {
                    id: toastTimer
                    interval: toast.error ? 5200 : 2400
                }
            }
        }
    }
}
