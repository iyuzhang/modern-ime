import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: control
    property string variant: "secondary" // "primary" | "secondary" | "danger" | "ghost"

    property string accelerator: ""
    DarkToolTip {
        visible: control.accelerator.length > 0 && control.hovered
        text: control.accelerator
        delay: 500
    }
    Shortcut {
        sequence: control.accelerator
        enabled: control.accelerator.length > 0 && control.visible && control.enabled
        onActivated: control.clicked()
    }

    implicitHeight: 36
    leftPadding: variant === "ghost" ? 10 : 16
    rightPadding: variant === "ghost" ? 10 : 16
    topPadding: 0
    bottomPadding: 0
    hoverEnabled: true

    readonly property color fillColor: {
        if (!control.enabled) return "#1c222e"
        if (variant === "primary") {
            if (control.down) return "#1d4292"
            if (control.hovered) return "#3769cc"
            return "#315fc0"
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
        if (control.visualFocus) return "#8bb6ff"
        if (!control.enabled) return "#293242"
        if (variant === "primary") return "#6fa0f2"
        if (variant === "danger") return "#7a363e"
        if (variant === "ghost") return control.hovered ? "#33415a" : "transparent"
        return control.hovered ? "#485b7d" : "#334057"
    }

    readonly property color labelColor: {
        if (!control.enabled) return "#8190ab"
        if (variant === "primary") return "#ffffff"
        if (variant === "danger") return "#ff9fa4"
        if (variant === "ghost") return control.hovered ? "#eef2fa" : "#aebbd1"
        return "#eef2fa"
    }

    contentItem: Text {
        text: control.text
        textFormat: Text.PlainText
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
        border.width: control.visualFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: 90 } }
    }
}
