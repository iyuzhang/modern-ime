import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: status
    required property bool running
    required property bool failed
    required property string message
    signal stopRequested()
    signal revealRequested(Item item)

    // Wait for the first layout pass before scrolling to a newly visible status.
    readonly property bool readyToReveal: visible && width > 0 && height > 0
    onReadyToRevealChanged: if (readyToReveal) Qt.callLater(revealProgress)

    function revealProgress() {
        if (!readyToReveal) return
        if (running) stopButton.forceActiveFocus(Qt.TabFocusReason)
        revealRequested(status)
    }

    readonly property real progress: {
        const match = message.match(/(\d{1,3})%/)
        return match ? Math.min(1, Number(match[1]) / 100) : -1
    }

    visible: message.length > 0 && (running || failed)
    Layout.fillWidth: true
    implicitHeight: row.implicitHeight + (running ? 32 : 20)
    radius: 8
    color: failed ? "#40242c" : (running ? "#16243d" : "#142a22")
    border.color: failed ? "#91454d" : (running ? "#345994" : "#2b634b")

    RowLayout {
        id: row
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 10
        spacing: 10

        Text {
            Layout.fillWidth: true
            text: status.message
            Accessible.role: status.failed ? Accessible.AlertMessage : Accessible.StaticText
            Accessible.name: text
            textFormat: Text.PlainText
            color: status.failed ? "#ffd2d6" : (status.running ? "#b6cfff" : "#7ee0b0")
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        DarkButton {
            id: stopButton
            visible: status.running
            implicitHeight: 28
            text: qsTr("停止安装")
            onClicked: status.stopRequested()
        }
    }

    Rectangle {
        id: bar
        visible: status.running && status.progress >= 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 10
        height: 4
        radius: 2
        color: "#334a6d"

        Rectangle {
            width: parent.width * Math.max(0, status.progress)
            height: parent.height
            radius: 2
            color: "#8bb6ff"
        }
    }
}
