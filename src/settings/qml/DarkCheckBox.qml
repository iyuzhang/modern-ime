import QtQuick 2.15
import QtQuick.Controls 2.15

CheckBox {
    id: control
    implicitHeight: 30
    hoverEnabled: true

    contentItem: Text {
        text: control.text
        color: control.enabled ? "#e4ebf7" : "#6c7a93"
        font.pixelSize: 13
        leftPadding: control.indicator.width + 8
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: 6
        color: "transparent"
        border.color: "#93baff"
        border.width: control.visualFocus ? 2 : 0
    }

    indicator: Rectangle {
        implicitWidth: 18
        implicitHeight: 18
        x: control.leftPadding
        y: (parent.height - height) / 2
        radius: 5
        color: control.checked ? "#4f82dc" : "#10141c"
        border.color: control.activeFocus ? "#8bb6ff" : (control.checked ? "#6ea1ff" : (control.hovered ? "#586a8c" : "#3d4a63"))
        border.width: 1
        Behavior on color { ColorAnimation { duration: 90 } }

        Text {
            anchors.centerIn: parent
            text: control.checked ? "✓" : ""
            color: "#ffffff"
            font.pixelSize: 12
            font.bold: true
        }
    }
}
