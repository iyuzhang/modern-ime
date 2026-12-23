import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: example
    required property int index
    required property var modelData
    required property bool chosen
    focusPolicy: Qt.TabFocus
    implicitHeight: 30
    horizontalPadding: 11
    verticalPadding: 0
    hoverEnabled: true
    Accessible.selected: chosen

    background: Rectangle {
        color: example.chosen ? "#294574" : (example.hovered ? "#273247" : "#151b26")
        border.color: example.visualFocus ? "#a3c7ff" : (example.chosen ? "#4e78bc" : "#303c52")
        radius: 7
    }

    contentItem: Text {
        text: example.text
        color: example.chosen ? "#edf5ff" : "#c7d4eb"
        font.pixelSize: 13
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
