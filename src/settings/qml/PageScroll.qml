import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

ScrollView {
    id: scroll
    property string pageTitle: ""
    property string pageSubtitle: ""
    default property alias pageContent: contentColumn.data
    property alias pageHeaderRight: headerActionSlot.data
    // Keep hidden pages at their viewport width while translating long labels.
    readonly property real pageWidth: visible || !parent ? availableWidth
                                        : Math.max(0, parent.width - leftPadding - rightPadding)
    readonly property bool narrow: pageWidth < 665

    clip: true
    contentWidth: pageWidth
    activeFocusOnTab: false
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: ScrollBar {
        id: vbar
        parent: scroll
        x: scroll.width - width - 2
        y: 4
        height: scroll.height - 8
        policy: ScrollBar.AsNeeded
        contentItem: Rectangle {
            implicitWidth: 6
            radius: 3
            color: vbar.pressed ? "#86a3d6" : (vbar.hovered ? "#617ba6" : "#3d4a63")
            opacity: vbar.size < 1.0 ? 0.9 : 0.0
        }
        background: Item {}
    }

    function reveal(item) {
        if (!item || !visible) return
        let ancestor = item
        while (ancestor && ancestor !== content) ancestor = ancestor.parent
        if (!ancestor) return
        const y = item.mapToItem(content, 0, 0).y
        const bottom = y + item.height
        const viewport = scroll.contentItem
        if (y < viewport.contentY + 6) viewport.contentY = Math.max(0, y - 8)
        else if (bottom > viewport.contentY + scroll.height - 6)
            viewport.contentY = Math.max(0, Math.min(bottom + 8 - scroll.height, viewport.contentHeight - scroll.height))
    }

    function revealFocus() {
        const window = scroll.Window.window
        if (window) reveal(window.activeFocusItem)
    }

    // Restore the focus position after a resize or a configuration warning changes the viewport.
    onHeightChanged: if (visible) Qt.callLater(revealFocus)
    onWidthChanged: if (visible) Qt.callLater(revealFocus)

    Connections {
        target: scroll.Window.window
        function onActiveFocusItemChanged() {
            if (scroll.visible && target) scroll.reveal(target.activeFocusItem)
        }
    }

    Column {
        id: content
        width: Math.max(0, scroll.pageWidth - 16)
        spacing: scroll.height < 510 ? 12 : 18

        Item {
            width: parent.width
            implicitHeight: Math.max(titleColumn.implicitHeight, headerActionSlot.implicitHeight)
            visible: scroll.pageTitle.length > 0

            Column {
                id: titleColumn
                width: Math.max(0, parent.width - headerActionSlot.width - 12)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Text {
                    width: parent.width
                    text: scroll.pageTitle
                    color: "#f4f7ff"
                    font.pixelSize: scroll.height < 510 ? 21 : 24
                    font.weight: Font.DemiBold
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    visible: scroll.pageSubtitle.length > 0
                    width: parent.width
                    text: scroll.pageSubtitle
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    color: "#a2b1cc"
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }

            RowLayout {
                id: headerActionSlot
                spacing: 8
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        ColumnLayout {
            id: contentColumn
            width: parent.width
            spacing: scroll.height < 510 ? 12 : 16
        }
    }
}
