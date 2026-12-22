import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: root
    property int from: 0
    property int to: 100
    property int stepSize: 1
    property int value: 0
    property string suffix: ""
    signal valueModified(int newValue)

    implicitWidth: 132
    implicitHeight: 36
    radius: 8
    color: "#10141c"
    activeFocusOnTab: true
    Accessible.role: Accessible.SpinBox
    Accessible.description: value + " " + suffix
    Accessible.onIncreaseAction: adjust(stepSize)
    Accessible.onDecreaseAction: adjust(-stepSize)
    Keys.onUpPressed: adjust(stepSize)
    Keys.onDownPressed: adjust(-stepSize)
    Keys.onRightPressed: adjust(stepSize)
    Keys.onLeftPressed: adjust(-stepSize)
    border.color: activeFocus ? "#91baff" : "#323d52"
    border.width: 1

    function adjust(delta) {
        const next = Math.max(from, Math.min(to, value + delta))
        if (next !== value) {
            valueModified(next)
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 2
        spacing: 2

        Rectangle {
            Layout.preferredWidth: 30
            Layout.fillHeight: true
            radius: 6
            color: minusArea.pressed ? "#263754" : (minusArea.containsMouse ? "#202a3b" : "transparent")
            Text {
                anchors.centerIn: parent
                text: "−"
                color: root.value > root.from ? "#dbe4f5" : "#515d73"
                font.pixelSize: 15
                font.bold: true
            }
            MouseArea {
                id: minusArea
                anchors.fill: parent
                hoverEnabled: true
                enabled: root.value > root.from
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.adjust(-root.stepSize)
            }
        }

        Text {
            Layout.fillWidth: true
            text: root.value + (root.suffix.length > 0 ? " " + root.suffix : "")
            color: "#eef2fa"
            font.pixelSize: 13
            font.weight: Font.Medium
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        Rectangle {
            Layout.preferredWidth: 30
            Layout.fillHeight: true
            radius: 6
            color: plusArea.pressed ? "#263754" : (plusArea.containsMouse ? "#202a3b" : "transparent")
            Text {
                anchors.centerIn: parent
                text: "+"
                color: root.value < root.to ? "#dbe4f5" : "#515d73"
                font.pixelSize: 15
                font.bold: true
            }
            MouseArea {
                id: plusArea
                anchors.fill: parent
                hoverEnabled: true
                enabled: root.value < root.to
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.adjust(root.stepSize)
            }
        }
    }
}
