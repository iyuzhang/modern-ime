import QtQuick 2.15
import QtQuick.Controls 2.15

ComboBox {
    id: control
    required property int configuredIndex

    // Restore the configured choice when translation replaces the model without changing its size.
    currentIndex: model && configuredIndex >= 0 && configuredIndex < count ? configuredIndex : -1
    implicitHeight: 36
    hoverEnabled: true
    Accessible.description: popup.visible && highlightedIndex >= 0 ? textAt(highlightedIndex) : displayText
    DarkToolTip {
        visible: control.hovered && control.contentItem.truncated
        text: control.displayText
        delay: 600
    }

    contentItem: Text {
        leftPadding: 12
        rightPadding: 28
        text: control.displayText
        textFormat: Text.PlainText
        color: control.enabled ? "#eef2fa" : "#6c7a93"
        font.pixelSize: 13
        minimumPixelSize: 11
        fontSizeMode: Text.HorizontalFit
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    indicator: Text {
        x: control.width - width - 10
        y: (control.height - height) / 2
        text: "▾"
        color: control.enabled ? (control.hovered || control.popup.visible ? "#eef2fa" : "#9fb0cb") : "#59657c"
        font.pixelSize: 13
    }

    background: Rectangle {
        radius: 8
        color: control.pressed ? "#151c29" : (control.hovered ? "#151b26" : "#10141c")
        border.color: control.activeFocus || control.popup.visible ? "#6ea1ff" : (control.hovered ? "#445470" : "#323d52")
        border.width: control.activeFocus || control.popup.visible ? 1.5 : 1
    }

    delegate: ItemDelegate {
        id: option
        width: control.popup.width - 12
        height: 34
        highlighted: control.highlightedIndex === index
        text: control.textRole && modelData[control.textRole] !== undefined ? modelData[control.textRole] : modelData
        Accessible.name: text
        Accessible.selected: highlighted
        contentItem: Text {
            text: option.text
            textFormat: Text.PlainText
            color: parent.highlighted ? "#ffffff" : "#dde5f4"
            font.pixelSize: 13
            minimumPixelSize: 11
            fontSizeMode: Text.HorizontalFit
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: parent.highlighted ? "#2d4b7a" : (parent.hovered ? "#232c3d" : "transparent")
        }
    }

    popup: Popup {
        onAboutToShow: contentItem.parent.Accessible.name = control.Accessible.name
        y: control.height + 4
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight + 12, 260)
        padding: 6
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle { implicitWidth: 5; radius: 2.5; color: "#4b5a78" }
                background: Item {}
            }
        }
        background: Rectangle {
            radius: 10
            color: "#1b212d"
            border.color: "#3a4863"
            border.width: 1
        }
    }
}
