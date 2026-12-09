import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    property var model: []
    property int currentIndex: 0
    signal activated(int index)

    implicitWidth: Math.max(180, row.implicitWidth + 8)
    implicitHeight: 36
    radius: 8
    color: "#10141c"
    border.color: "#323d52"
    border.width: 1

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 3
        spacing: 3

        Repeater {
            model: root.model
            delegate: Rectangle {
                readonly property bool selected: index === root.currentIndex
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitWidth: label.implicitWidth + 24
                radius: 6
                color: selected ? "#2b4675" : (itemMouse.containsMouse ? "#1c2434" : "transparent")
                border.width: selected ? 1 : 0
                border.color: "#5282d4"
                Behavior on color { ColorAnimation { duration: 90 } }

                Text {
                    id: label
                    anchors.centerIn: parent
                    text: modelData
                    color: selected ? "#ffffff" : "#a8b6ce"
                    font.pixelSize: 13
                    font.weight: selected ? Font.DemiBold : Font.Normal
                }

                MouseArea {
                    id: itemMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.currentIndex !== index) {
                            root.currentIndex = index
                            root.activated(index)
                        }
                    }
                }
            }
        }
    }
}
