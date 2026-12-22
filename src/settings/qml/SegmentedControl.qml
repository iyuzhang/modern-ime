import QtQuick 2.15
import QtQuick.Controls 2.15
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

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 3
        spacing: 3

        Repeater {
            model: root.model.length
            delegate: Button {
                id: segment
                readonly property bool selected: index === root.currentIndex
                Layout.fillWidth: true
                Layout.fillHeight: true
                horizontalPadding: 10
                verticalPadding: 0
                text: root.model[index]
                hoverEnabled: true
                Accessible.role: Accessible.RadioButton
                Accessible.checked: selected
                onClicked: if (!selected) root.activated(index)

                contentItem: Text {
                    text: segment.text
                    color: segment.selected ? "#ffffff" : "#b4c2db"
                    font.pixelSize: 13
                    font.weight: segment.selected ? Font.DemiBold : Font.Normal
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    radius: 6
                    color: segment.selected ? "#2b4675" : (segment.hovered ? "#1c2434" : "transparent")
                    border.width: segment.visualFocus || segment.selected ? 1 : 0
                    border.color: segment.visualFocus ? "#a3c8ff" : "#5282d4"
                    Behavior on color { ColorAnimation { duration: 90 } }
                }
            }
        }
    }
}
