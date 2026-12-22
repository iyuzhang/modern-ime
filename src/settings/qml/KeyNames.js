.pragma library

function format(value) {
    if (!value) return qsTr("未设置")
    const labels = {
        "Control": "Ctrl", "space": "Space", "Return": "Enter", "KP_Enter": "NumEnter",
        "Escape": "Esc", "Left": "←", "Right": "→", "Up": "↑", "Down": "↓",
        "Page_Up": "PgUp", "Page_Down": "PgDn", "bracketleft": "[", "bracketright": "]",
        "period": ".", "comma": ",", "minus": "-", "equal": "="
    }
    return value.split("+").map(function(p) {
        if (/^[a-z]$/.test(p)) return p.toUpperCase()
        return labels[p] || p
    }).join(" + ")
}

function capture(event) {
    if (event.isAutoRepeat || [Qt.Key_Control, Qt.Key_Alt, Qt.Key_Shift, Qt.Key_Meta, Qt.Key_AltGr].indexOf(event.key) !== -1)
        return null
    const name = keyName(event)
    if (!name) return ""
    const modifiers = []
    if (event.modifiers & Qt.ControlModifier) modifiers.push("Control")
    if (event.modifiers & Qt.AltModifier) modifiers.push("Alt")
    if (event.modifiers & Qt.MetaModifier) modifiers.push("Super")
    if (event.modifiers & Qt.ShiftModifier) modifiers.push("Shift")
    return modifiers.concat([name]).join("+")
}

function keyName(event) {
    if (event.key >= Qt.Key_F1 && event.key <= Qt.Key_F35) return "F" + (event.key - Qt.Key_F1 + 1)
    if (event.key >= Qt.Key_A && event.key <= Qt.Key_Z) {
        const letter = String.fromCharCode(event.key)
        return (event.modifiers & Qt.ShiftModifier) ? letter : letter.toLowerCase()
    }
    if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9) return String.fromCharCode(event.key)

    const names = {}
    names[Qt.Key_Escape] = "Escape"
    names[Qt.Key_Return] = "Return"
    names[Qt.Key_Enter] = "KP_Enter"
    names[Qt.Key_Space] = "space"
    names[Qt.Key_Left] = "Left"
    names[Qt.Key_Right] = "Right"
    names[Qt.Key_Up] = "Up"
    names[Qt.Key_Down] = "Down"
    names[Qt.Key_PageUp] = "Page_Up"
    names[Qt.Key_PageDown] = "Page_Down"
    names[Qt.Key_Home] = "Home"
    names[Qt.Key_End] = "End"
    names[Qt.Key_Backspace] = "BackSpace"
    names[Qt.Key_Delete] = "Delete"
    names[Qt.Key_Tab] = "Tab"
    names[Qt.Key_Backtab] = "Tab"
    names[Qt.Key_BracketLeft] = "bracketleft"
    names[Qt.Key_BracketRight] = "bracketright"
    names[Qt.Key_Period] = "period"
    names[Qt.Key_Comma] = "comma"
    names[Qt.Key_Minus] = "minus"
    names[Qt.Key_Equal] = "equal"
    return names[event.key] || ""
}
