import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: rail
    required property int currentPage
    required property bool compact
    required property bool shortcutsEnabled
    signal navigate(int index, bool keyboard)

    color: "#181e2a"
    readonly property bool shortWindow: height < 490
    readonly property var entries: [
        { icon: "overview", label: qsTr("概览") },
        { icon: "input", label: qsTr("输入") },
        { icon: "lexicon", label: qsTr("词库") },
        { icon: "voice", label: qsTr("语音") },
        { icon: "appearance", label: qsTr("外观") },
        { icon: "hotkeys", label: qsTr("快捷键") },
        { icon: "diagnostics", label: qsTr("诊断") }
    ]

    function focusCurrent(keyboard) {
        const tab = tabs.itemAt(currentPage)
        if (tab) tab.forceActiveFocus(keyboard ? Qt.TabFocusReason : Qt.MouseFocusReason)
    }

    function step(direction) {
        let index = currentPage
        do {
            index = (index + direction + tabs.count) % tabs.count
        } while (!tabs.itemAt(index).enabled)
        navigate(index, true)
    }

    Shortcut {
        sequence: "Ctrl+Tab"
        enabled: rail.shortcutsEnabled
        onActivated: rail.step(1)
    }

    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        enabled: rail.shortcutsEnabled
        onActivated: rail.step(-1)
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: "#293244"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: rail.compact || rail.shortWindow ? 10 : 14
        spacing: rail.shortWindow ? 3 : 6

        RowLayout {
            Layout.alignment: rail.compact ? Qt.AlignHCenter : Qt.AlignLeft
            Layout.leftMargin: rail.compact ? 0 : 3
            Layout.topMargin: rail.shortWindow ? 0 : 9
            Layout.bottomMargin: rail.shortWindow ? 7 : 18
            spacing: 9
            Image {
                Layout.preferredWidth: rail.width < 180 || rail.shortWindow ? 32 : 40
                Layout.preferredHeight: Layout.preferredWidth
                source: "qrc:/icons/modern-ime.svg"
                smooth: true
            }

            ColumnLayout {
                visible: !rail.compact
                spacing: 1
                Text {
                    text: "Modern IME"
                    font.pixelSize: rail.width < 180 ? 14 : 18
                    font.weight: Font.DemiBold
                    color: "#f4f7ff"
                }
                Text {
                    text: "v" + Qt.application.version
                    color: "#a1b0ca"
                    font.pixelSize: 12
                }
            }
        }

        Repeater {
            id: tabs
            model: rail.entries.length
            delegate: Button {
                id: tab
                readonly property bool current: index === rail.currentPage
                Layout.fillWidth: true
                implicitHeight: rail.shortWindow ? 34 : 42
                padding: 0
                hoverEnabled: true
                enabled: settings.connected || index === 0 || index === 6
                opacity: enabled ? 1 : 0.54
                activeFocusOnTab: current || activeFocus
                text: rail.entries[index].label
                Accessible.role: Accessible.PageTab
                Accessible.name: text
                Accessible.selected: current
                DarkToolTip {
                    visible: tab.hovered && rail.compact
                    text: tab.text + "  Alt+" + (index + 1)
                    delay: 300
                }
                onClicked: rail.navigate(index, visualFocus)
                Keys.onUpPressed: rail.step(-1)
                Keys.onDownPressed: rail.step(1)
                Keys.onReturnPressed: rail.navigate(index, true)

                Shortcut {
                    sequence: "Alt+" + (index + 1)
                    enabled: rail.shortcutsEnabled && tab.enabled
                    onActivated: rail.navigate(index, true)
                }

                background: Rectangle {
                    radius: 8
                    color: tab.current ? "#273c61" : (tab.hovered ? "#222c3e" : "transparent")
                    border.color: tab.visualFocus ? "#93baff" : "transparent"
                    border.width: 1
                    Behavior on color { ColorAnimation { duration: 80 } }
                }

                contentItem: RowLayout {
                    spacing: 12
                    Item { Layout.preferredWidth: 2; visible: !rail.compact }
                    NavIcon {
                        Layout.alignment: Qt.AlignCenter
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        name: rail.entries[index].icon
                        strokeColor: tab.current ? "#9dc6ff" : "#a1b1cb"
                    }
                    Text {
                        visible: !rail.compact
                        Layout.fillWidth: true
                        text: tab.text
                        color: tab.current ? "#ffffff" : "#cbd7eb"
                        font.pixelSize: 14
                        font.weight: tab.current ? Font.DemiBold : Font.Normal
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            visible: !rail.compact && (!rail.shortWindow || rail.height > 385)
            Layout.leftMargin: 12
            Layout.bottomMargin: 6
            spacing: 9

            Rectangle {
                implicitWidth: 8
                implicitHeight: 8
                radius: 4
                color: settings.connected ? "#5cdca8" : (settings.refreshing ? "#8cb7ff" : "#ff929a")
            }
            Text {
                text: settings.connected ? qsTr("本地服务在线") : (settings.refreshing ? qsTr("正在连接…") : qsTr("服务未连接"))
                color: settings.connected || settings.refreshing ? "#b2c2dc" : "#ffb4ab"
                font.pixelSize: 12
            }
        }
    }
}
