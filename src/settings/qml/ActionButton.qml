import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: actionButton

    // Support Enter even on platforms where the native button accepts only Space.
    Keys.onPressed: function(event) {
        if (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) return
        if (event.modifiers & ~Qt.KeypadModifier) return
        event.accepted = true
        if (!event.isAutoRepeat && actionButton.enabled) actionButton.clicked()
    }
}
