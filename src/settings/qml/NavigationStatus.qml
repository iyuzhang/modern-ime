import QtQuick 2.15

Item {
    id: status
    required property bool compact
    implicitHeight: 22
    property bool working: false
    readonly property bool online: settings.connected
    readonly property bool saved: online && !settings.saving && savedTimer.running
    readonly property string label: !online ? (settings.refreshing ? qsTr("正在连接…") : qsTr("服务未连接"))
                                           : working ? qsTr("正在处理…")
                                           : saved ? qsTr("设置已保存") : qsTr("本地服务在线")
    readonly property color accent: !online ? (settings.refreshing ? "#8cb7ff" : "#ff929a")
                                            : working ? "#8cb7ff" : "#5cdca8"
    Accessible.role: Accessible.StatusBar
    Accessible.name: label

    Timer {
        id: busyTimer
        interval: 320
        onTriggered: status.working = settings.saving && status.online
    }
    // Announce a quick series of edits once, after the last response.
    Timer {
        id: confirmTimer
        interval: 140
        onTriggered: if (status.online && !settings.saving) savedTimer.restart()
    }
    Timer {
        id: savedTimer
        interval: 2400
    }
    Connections {
        target: settings
        function onSavingChanged() {
            if (settings.saving) {
                confirmTimer.stop()
                savedTimer.stop()
                busyTimer.restart()
            } else {
                busyTimer.stop()
                Qt.callLater(function() {
                    if (!settings.saving) status.working = false
                })
            }
        }
        function onConfigSaved(success) {
            if (!success || !settings.connected) return
            if (status.working) savedTimer.restart()
            else confirmTimer.restart()
        }
        function onStatusChanged() {
            if (settings.connected) return
            busyTimer.stop()
            confirmTimer.stop()
            savedTimer.stop()
            status.working = false
        }
    }

    Item {
        visible: !status.compact || !status.saved
        anchors.verticalCenter: parent.verticalCenter
        x: status.compact ? (parent.width - width) / 2 : 0
        width: 16
        height: 16

        Rectangle {
            visible: !status.saved && !status.working
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 4
            color: status.accent
        }
        NavIcon {
            visible: status.saved || status.working
            name: status.working ? "pending" : "saved"
            strokeColor: status.accent
        }
    }

    Text {
        visible: !status.compact || status.saved
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: status.compact ? 0 : 21
        anchors.right: parent.right
        text: status.compact ? qsTr("已保存") : status.label
        color: status.saved ? "#8deac3" : (status.online ? "#b2c2dc" : status.accent)
        font.pixelSize: 12
        font.weight: status.saved ? Font.Medium : Font.Normal
        horizontalAlignment: status.compact ? Text.AlignHCenter : Text.AlignLeft
        elide: Text.ElideRight
        Accessible.ignored: true
    }

    HoverHandler { id: hover }
    DarkToolTip {
        visible: status.compact && hover.hovered
        text: status.label
        delay: 350
    }
}
