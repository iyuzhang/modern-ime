import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15

Popup {
    required property string accessibleTitle
    required property string accessibleMessage
    property Item returnFocusItem
    parent: Overlay.overlay
    anchors.centerIn: parent
    padding: 22
    modal: true
    focus: true
    onAboutToShow: {
        returnFocusItem = parent.Window.window.activeFocusItem
        // Expose the Qt Quick popup item, since Popup itself is not an Item.
        contentItem.parent.Accessible.name = accessibleTitle
        contentItem.parent.Accessible.description = accessibleMessage
    }
    onClosed: {
        const item = returnFocusItem
        returnFocusItem = null
        if (item && item.enabled && item.visible) item.forceActiveFocus(Qt.TabFocusReason)
    }

    Overlay.modal: Rectangle { color: "#a600050e" }

    background: Rectangle {
        radius: 14
        color: "#1b2230"
        border.color: "#425375"
    }
}
