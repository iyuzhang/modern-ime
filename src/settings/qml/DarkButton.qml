import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: control
    property string variant: "secondary" // "primary" | "secondary" | "danger" | "ghost"

    implicitHeight: 36
    leftPadding: variant === "ghost" ? 10 : 16
    rightPadding: variant === "ghost" ? 10 : 16
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true

    readonly property color fillColor: {
        if (!control.enabled) return "#1c222e"
        if (variant === "primary") {
            if (control.down) return "#3864b5"
            if (control.hovered) return "#5d90ea"
            return "#4f82dc"
        }
        if (variant === "danger") {
            if (control.down) return "#6b262c"
            if (control.hovered) return "#4a2228"
            return "#311a1f"
        }
        if (variant === "ghost") {
            if (control.down) return "#243044"
            if (control.hovered) return "#1e2736"
            return "transparent"
        }
        if (control.down) return "#223452"
        if (control.highlighted) return "#2b436b"
        if (control.hovered) return "#283347"
        return "#212938"
    }

    readonly property color strokeColor: {
        if (control.activeFocus) return "#8bb6ff"
        if (!control.enabled) return "#293242"
        if (variant === "primary") return "#6fa0f2"
        if (variant === "danger") return "#7a363e"
        if (variant === "ghost") return control.hovered ? "#33415a" : "transparent"
        return control.hovered ? "#485b7d" : "#334057"
    }

    readonly property color labelColor: {
        if (!control.enabled) return "#637089"
        if (variant === "primary") return "#ffffff"
        if (variant === "danger") return "#ff9fa4"
        if (variant === "ghost") return control.hovered ? "#eef2fa" : "#aebbd1"
        return "#eef2fa"
    }

    contentItem: Text {
        text: control.text
        color: control.labelColor
        font.pixelSize: 13
        font.weight: control.variant === "primary" ? Font.DemiBold : Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: 8
        color: control.fillColor
        border.color: control.strokeColor
        border.width: control.activeFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: 90 } }
    }
}
