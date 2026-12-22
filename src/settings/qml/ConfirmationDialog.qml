import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Popup {
    id: dialog
    property string heading
    property string description
    property string actionLabel
    property string cancelLabel: qsTr("取消")
    property bool danger
    property var confirmAction
    property string detailsUrl: ""

    function ask(title, message, action, destructive, callback, sourceUrl = "") {
        if (visible) return
        heading = title
        description = message
        actionLabel = action
        danger = destructive
        confirmAction = callback
        detailsUrl = sourceUrl
        open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(464, parent ? parent.width - 36 : 464)
    height: Math.min(implicitHeight, parent ? parent.height - 24 : implicitHeight)
    padding: 22
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    onOpened: {
        body.contentY = 0
        cancel.forceActiveFocus(Qt.TabFocusReason)
    }
    onClosed: confirmAction = null

    Overlay.modal: Rectangle { color: "#a600050e" }

    background: Rectangle {
        radius: 14
        color: "#1b2230"
        border.color: "#425375"
    }

    contentItem: ColumnLayout {
        spacing: 14
        Keys.onPressed: function(event) {
            if (!body.interactive || event.modifiers !== Qt.NoModifier) return
            const limit = body.contentHeight - body.height
            const page = Math.max(20, body.height - 20)
            let offset = body.contentY
            switch (event.key) {
            case Qt.Key_Up: offset -= 20; break
            case Qt.Key_Down: offset += 20; break
            case Qt.Key_PageUp: offset -= page; break
            case Qt.Key_PageDown: offset += page; break
            case Qt.Key_Home: offset = 0; break
            case Qt.Key_End: offset = limit; break
            default: return
            }
            body.contentY = Math.max(0, Math.min(offset, limit))
            event.accepted = true
        }

        Text {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            text: dialog.heading
            textFormat: Text.PlainText
            Accessible.role: Accessible.Heading
            color: "#f2f6ff"
            font.pixelSize: 18
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Flickable {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 0
            Layout.preferredHeight: message.implicitHeight
            contentWidth: width
            contentHeight: message.implicitHeight
            interactive: contentHeight > height + 0.5
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Text {
                id: message
                width: Math.max(0, body.width - 10)
                text: dialog.description
                textFormat: Text.PlainText
                color: "#c4d1e9"
                font.pixelSize: 14
                wrapMode: Text.Wrap
            }
            ScrollBar.vertical: ScrollBar {
                id: scrollBar
                visible: body.interactive
                activeFocusOnTab: false
                policy: ScrollBar.AsNeeded
                padding: 0
                contentItem: Rectangle {
                    implicitWidth: 5
                    radius: 3
                    color: scrollBar.pressed ? "#94b4f5" : "#617ba6"
                }
                background: Item {}
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            Layout.topMargin: 4
            spacing: 10

            DarkButton {
                visible: dialog.detailsUrl.length > 0
                text: qsTr("查看来源 ↗")
                variant: "ghost"
                onClicked: Qt.openUrlExternally(dialog.detailsUrl)
            }
            Item { Layout.fillWidth: true }
            DarkButton {
                id: cancel
                text: dialog.cancelLabel
                onClicked: dialog.close()
            }
            DarkButton {
                visible: dialog.actionLabel.length > 0
                text: dialog.actionLabel
                variant: dialog.danger ? "danger" : "primary"
                onClicked: {
                    const callback = dialog.confirmAction
                    dialog.close()
                    if (callback) callback()
                }
            }
        }
    }
}
