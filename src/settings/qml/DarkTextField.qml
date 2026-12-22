import QtQuick 2.15
import QtQuick.Controls 2.15

TextField {
    id: control
    Accessible.name: placeholderText
    implicitHeight: 36
    leftPadding: 12
    rightPadding: 12
    color: "#eef2fa"
    placeholderTextColor: "#95a5c3"
    selectionColor: "#355a9c"
    selectedTextColor: "#ffffff"
    font.pixelSize: 13
    verticalAlignment: Text.AlignVCenter

    background: Rectangle {
        radius: 8
        color: "#10141c"
        border.color: control.activeFocus ? "#6ea1ff" : (control.hovered ? "#445470" : "#323d52")
        border.width: control.activeFocus ? 1.5 : 1
    }
}
