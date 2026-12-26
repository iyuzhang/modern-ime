import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeyNames

ModalPopup {
    id: popup
    accessibleTitle: title
    accessibleMessage: help.text
    required property var actions
    property string title: ""
    property string field: ""
    property string message: ""
    readonly property bool optionalBinding: ["punctuation_toggle_hotkey", "traditional_toggle_hotkey",
                                              "voice_hotkey"].indexOf(field) >= 0

    function start(action) {
        title = action.title
        field = action.field
        message = ""
        open()
    }

    function restore(action) {
        saveBinding(action.fallback, action)
    }

    function saveBinding(key, restoring = null) {
        const target = restoring ? restoring.field : field
        const names = {}
        for (const action of actions) names[action.field] = action.title
        const conflict = settings.hotkeyConflict(target, key, names)
        if (conflict) {
            if (restoring) start(restoring)
            message = qsTr("%1 已用于「%2」。请换一个组合键。").arg(settings.formatHotkey(key)).arg(conflict)
            return
        }
        const update = {}
        update[target] = key
        settings.saveConfig(update)
    }

    function record(event) {
        event.accepted = true
        if (settings.saving) return
        if (event.key === Qt.Key_Escape && event.modifiers === Qt.NoModifier) {
            close()
            return
        }
        if (optionalBinding && event.key === Qt.Key_Backspace && event.modifiers === Qt.NoModifier) {
            if (!event.isAutoRepeat) saveBinding("")
            return
        }
        if (optionalBinding && (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab)
                && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            event.accepted = false
            return
        }
        const binding = KeyNames.capture(event)
        if (binding === null) return
        if (!binding) {
            message = qsTr("这个按键暂不支持，请换一个组合键。")
            return
        }
        const modifier = event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)
        const typingKey = event.key === Qt.Key_Space || (event.key >= Qt.Key_A && event.key <= Qt.Key_Z)
                          || (event.key >= Qt.Key_0 && event.key <= Qt.Key_9)
        const functionKey = event.key >= Qt.Key_F1 && event.key <= Qt.Key_F35
        if ((optionalBinding || field === "mode_toggle_hotkey") && !modifier && !functionKey) {
            message = qsTr("为避免打字时误触，请使用 F1 至 F35，或搭配 Ctrl、Alt 或 Super。")
            return
        }
        if (!modifier && typingKey) {
            message = qsTr("为避免打字时误触，请搭配 Ctrl、Alt 或 Super 使用。")
            return
        }
        if (field === "mode_toggle_hotkey" && binding.indexOf("+") === -1) {
            message = qsTr("切换临时中文需要搭配 Ctrl、Shift、Alt 或 Super。")
            return
        }
        saveBinding(binding)
    }

    width: Math.min(440, parent ? parent.width - 36 : 440)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onOpened: prompt.forceActiveFocus()

    Connections {
        target: settings
        enabled: popup.visible
        function onConfigSaved(success) {
            if (success) popup.close()
            else popup.message = qsTr("未能保存，请检查快捷键冲突或配置文件权限。")
        }
    }

    contentItem: ColumnLayout {
        id: prompt
        spacing: 14
        Keys.onPressed: function(event) { popup.record(event) }

        Text {
            Layout.fillWidth: true
            text: popup.title
            Accessible.role: Accessible.Heading
            Accessible.name: text
            color: "#f2f6ff"
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            id: help
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            text: popup.optionalBinding
                  ? qsTr("按下新组合键即可保存。按退格键停用此快捷键，按 Esc 取消。")
                  : qsTr("直接按下新组合键即可保存。按 Esc 取消录入。")
            color: "#c4d1e9"
            font.pixelSize: 14
            wrapMode: Text.Wrap
        }
        Text {
            visible: popup.message.length > 0
            Layout.fillWidth: true
            text: popup.message
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
            color: "#ffa3ad"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            DarkButton {
                visible: popup.optionalBinding
                enabled: !settings.saving
                variant: "ghost"
                text: qsTr("停用快捷键")
                onClicked: popup.saveBinding("")
            }
            Item { Layout.fillWidth: true }
            DarkButton {
                text: qsTr("取消录入")
                onClicked: popup.close()
            }
        }
    }
}
