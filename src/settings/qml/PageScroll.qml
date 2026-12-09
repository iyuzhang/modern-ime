import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ScrollView {
    id: scroll
    property string pageTitle: ""
    property string pageSubtitle: ""
    default property alias pageContent: contentColumn.data
    property alias pageHeaderRight: headerActionSlot.data

    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: ScrollBar {
        id: vbar
        parent: scroll
        x: scroll.width - width - 2
        y: 6
        height: scroll.height - 12
        policy: ScrollBar.AsNeeded
        contentItem: Rectangle {
            implicitWidth: 6
            radius: 3
            color: vbar.pressed ? "#6e86b2" : (vbar.hovered ? "#53678a" : "#3a465e")
            opacity: vbar.size < 1.0 ? 0.9 : 0.0
        }
        background: Item {}
    }

    ColumnLayout {
        width: Math.max(0, scroll.availableWidth - 20)
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            visible: scroll.pageTitle.length > 0

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    text: scroll.pageTitle
                    color: "#f4f7ff"
                    font.pixelSize: 24
                    font.bold: true
                }
                Text {
                    visible: scroll.pageSubtitle.length > 0
                    Layout.fillWidth: true
                    text: scroll.pageSubtitle
                    color: "#9aa7be"
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                id: headerActionSlot
                spacing: 8
                Layout.alignment: Qt.AlignVCenter
            }
        }

        ColumnLayout {
            id: contentColumn
            Layout.fillWidth: true
            spacing: 16
        }

        Item { Layout.preferredHeight: 16 }
    }
}
