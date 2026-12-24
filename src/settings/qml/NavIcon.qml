import QtQuick 2.15

Canvas {
    id: icon
    property string name: "overview"
    property color strokeColor: "#8c9ab2"

    width: 16
    height: 16
    antialiasing: true
    onStrokeColorChanged: requestPaint()
    onNameChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.strokeStyle = strokeColor.toString()
        ctx.fillStyle = strokeColor.toString()
        ctx.lineWidth = 1.45
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (name === "saved") {
            ctx.lineWidth = 2
            ctx.beginPath()
            ctx.moveTo(2.5, 8); ctx.lineTo(6.2, 11.7); ctx.lineTo(13.5, 4.4)
            ctx.stroke()
        } else if (name === "pending") {
            ctx.beginPath()
            ctx.arc(8, 8, 6, 0, 2 * Math.PI)
            ctx.moveTo(8, 4.5); ctx.lineTo(8, 8); ctx.lineTo(10.5, 9.5)
            ctx.stroke()
        } else if (name === "overview") {
            ctx.strokeRect(2, 2, 5, 5)
            ctx.strokeRect(9, 2, 5, 5)
            ctx.strokeRect(2, 9, 5, 5)
            ctx.strokeRect(9, 9, 5, 5)
        } else if (name === "input") {
            ctx.strokeRect(1.5, 3.5, 13, 9)
            ctx.fillRect(3.5, 5.8, 1.6, 1.4)
            ctx.fillRect(6.2, 5.8, 1.6, 1.4)
            ctx.fillRect(8.9, 5.8, 1.6, 1.4)
            ctx.fillRect(11.4, 5.8, 1.6, 1.4)
            ctx.fillRect(4.5, 9.2, 7.0, 1.4)
        } else if (name === "lexicon") {
            ctx.strokeRect(2.5, 2, 11, 12)
            ctx.beginPath()
            ctx.moveTo(5, 5.5); ctx.lineTo(11, 5.5)
            ctx.moveTo(5, 8.2); ctx.lineTo(11, 8.2)
            ctx.moveTo(5, 10.9); ctx.lineTo(9, 10.9)
            ctx.stroke()
        } else if (name === "voice") {
            ctx.beginPath()
            ctx.roundedRect(5.5, 2, 5, 7.5, 2.5, 2.5)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(8, 8.2, 4.4, 0.15 * Math.PI, 0.85 * Math.PI)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(8, 12.6); ctx.lineTo(8, 14.5)
            ctx.moveTo(5.8, 14.5); ctx.lineTo(10.2, 14.5)
            ctx.stroke()
        } else if (name === "appearance") {
            ctx.beginPath()
            ctx.arc(8, 8, 5.8, 0, 2 * Math.PI)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(6.2, 6.2, 1.1, 0, 2 * Math.PI); ctx.fill()
            ctx.beginPath()
            ctx.arc(9.8, 6.2, 1.1, 0, 2 * Math.PI); ctx.fill()
            ctx.beginPath()
            ctx.arc(6.2, 9.8, 1.1, 0, 2 * Math.PI); ctx.fill()
        } else if (name === "hotkeys") {
            ctx.strokeRect(2, 2.5, 12, 11)
            ctx.beginPath()
            ctx.moveTo(5.2, 6); ctx.lineTo(7.4, 8.2); ctx.lineTo(5.2, 10.4)
            ctx.moveTo(8.5, 10.4); ctx.lineTo(11.2, 10.4)
            ctx.stroke()
        } else if (name === "diagnostics") {
            ctx.beginPath()
            ctx.moveTo(1.5, 8.5)
            ctx.lineTo(4.5, 8.5)
            ctx.lineTo(6.3, 3.5)
            ctx.lineTo(9.2, 12.5)
            ctx.lineTo(11.1, 8.5)
            ctx.lineTo(14.5, 8.5)
            ctx.stroke()
        }
    }
}
