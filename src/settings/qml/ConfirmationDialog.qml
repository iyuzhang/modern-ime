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
    padding: 22
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    onOpened: cancel.forceActiveFocus(Qt.TabFocusReason)
    onClosed: confirmAction = null

    Overlay.modal: Rectangle { color: "#a600050e" }

    background: Rectangle {
        radius: 14
        color: "#1b2230"
        border.color: "#425375"
    }

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            Layout.fillWidth: true
            text: dialog.heading
            textFormat: Text.PlainText
            color: "#f2f6ff"
            font.pixelSize: 18
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            text: dialog.description
            textFormat: Text.PlainText
            color: "#c4d1e9"
            font.pixelSize: 14
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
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
