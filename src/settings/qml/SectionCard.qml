import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: card
    property string title: ""
    property string subtitle: ""
    property bool compact: false
    readonly property int inset: compact ? 11 : 15
    default property alias bodyData: bodyColumn.data
    property alias headerRight: headerRightSlot.data

    Layout.fillWidth: true
    implicitHeight: cardLayout.implicitHeight + 2 * inset
    radius: 12
    color: "#1b212d"
    border.color: "#293244"
    border.width: 1

    ColumnLayout {
        id: cardLayout
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: card.inset
        spacing: card.compact ? 8 : 12

        RowLayout {
            Layout.fillWidth: true
            visible: card.title.length > 0 || card.subtitle.length > 0 || headerRightSlot.children.length > 0
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Text {
                    visible: card.title.length > 0
                    Layout.fillWidth: true
                    text: card.title
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                    color: "#eef2fa"
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    visible: card.subtitle.length > 0
                    Layout.fillWidth: true
                    text: card.subtitle
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    color: "#a2b1cc"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                id: headerRightSlot
                spacing: 8
                Layout.alignment: Qt.AlignVCenter
            }
        }

        ColumnLayout {
            id: bodyColumn
            Layout.fillWidth: true
            spacing: cardLayout.spacing
        }
    }
}
