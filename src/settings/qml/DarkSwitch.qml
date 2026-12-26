import QtQuick 2.15
import QtQuick.Controls 2.15

Switch {
    id: control
    implicitHeight: 32
    hoverEnabled: true

    contentItem: Text {
        text: control.text
        color: control.enabled ? "#eef2fa" : "#6c7a93"
        font.pixelSize: 13
        leftPadding: control.indicator.width + 10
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
        implicitWidth: 40
        implicitHeight: 22
        x: control.leftPadding
        y: (parent.height - height) / 2
        radius: height / 2
        color: control.checked ? "#4f82dc" : "#384255"
        border.color: control.activeFocus ? "#9ec0ff" : (control.checked ? "#6c9be8" : "#4b576e")
        border.width: 1
        Behavior on color { ColorAnimation { duration: 110 } }

        Rectangle {
            width: 16
            height: 16
            radius: 8
            anchors.verticalCenter: parent.verticalCenter
            x: control.checked ? parent.width - width - 3 : 3
            color: "#ffffff"
            Behavior on x { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
        }
    }
}
