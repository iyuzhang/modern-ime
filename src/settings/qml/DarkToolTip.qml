import QtQuick 2.15
import QtQuick.Controls 2.15

ToolTip {
    id: hint
    padding: 10
    margins: 8
    x: parent ? (parent.width - width) / 2 : 0
    y: -height - 7
    implicitWidth: Math.min(348, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    contentItem: Text {
        text: hint.text
        textFormat: Text.PlainText
        font.pixelSize: 12
        wrapMode: Text.Wrap
        color: "#eef4ff"
    }

    background: Rectangle {
        radius: 7
        color: "#243147"
        border.color: "#516685"
    }
}
