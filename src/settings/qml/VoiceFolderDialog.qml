import QtQuick.Dialogs

FolderDialog {
    id: dialog
    property string modelId
    title: qsTr("选择准备好的语音组件文件夹")
    acceptLabel: qsTr("导入")
    rejectLabel: qsTr("取消")
    onAccepted: settings.importVoiceModel(dialog.modelId, selectedFolder)
}
