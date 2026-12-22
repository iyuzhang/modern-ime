import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    pageTitle: "词库"
    pageSubtitle: "自定义短语、管理个人词条，或按需安装扩展词库。"

    function confirmDeletion(entryId, reading, output, blocked) {
        const detail = blocked ? "删除屏蔽记录后，输入法可再次推荐这个词。" : "将从个人词库中移除此项，系统词典不受影响。"
        dialog.ask("删除这条记录？", detail, "确认删除", true, function() { settings.deleteLexeme(entryId, reading, output) })
    }

    function addEntry() {
        if (!addButton.enabled) return
        settings.addLexeme(readingInput.text, outputInput.text, pinnedCheck.checked)
    }

    onVisibleChanged: {
        if (visible) {
            settings.searchLexemes(searchInput.text)
            settings.refreshDictionaries()
        } else {
            dialog.close()
            filterDelay.stop()
        }
    }

    ConfirmationDialog { id: dialog }

    Shortcut {
        enabled: page.visible && !dialog.visible
        sequence: "Ctrl+F"
        onActivated: {
            searchInput.forceActiveFocus()
            searchInput.selectAll()
        }
    }

    Timer {
        id: filterDelay
        interval: 160
        onTriggered: settings.searchLexemes(searchInput.text)
    }

    Connections {
        target: settings
        function onLexiconUpdated() {
            if (page.visible) filterDelay.restart()
        }
        function onLexemeAdded() {
            readingInput.clear()
            outputInput.clear()
            searchInput.clear()
            if (page.visible) readingInput.forceActiveFocus()
        }
    }

    SectionCard {
        title: "个人词库与短语"
        subtitle: "输入读音或字母缩写来触发短语。点击日期或时间变量可将它们插入输出文本。"

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 2 : 4
            columnSpacing: 8
            rowSpacing: 8
            enabled: !settings.saving

            DarkTextField {
                id: readingInput
                Layout.preferredWidth: page.narrow ? 140 : 174
                placeholderText: "读音或缩写，如 sig"
                onAccepted: outputInput.forceActiveFocus()
            }
            DarkTextField {
                id: outputInput
                Layout.fillWidth: true
                placeholderText: "输出文本，如 {date} {week}"
                onAccepted: page.addEntry()
            }
            DarkCheckBox {
                id: pinnedCheck
                text: "固定"
            }
            DarkButton {
                id: addButton
                Layout.alignment: Qt.AlignRight
                enabled: readingInput.text.trim().length > 0 && outputInput.text.trim().length > 0
                text: "添加"
                variant: "primary"
                onClicked: page.addEntry()
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: ["{date}", "{date_cn}", "{time}", "{datetime}", "{week}"]
                delegate: DarkButton {
                    implicitHeight: 28
                    leftPadding: 9
                    rightPadding: 9
                    text: modelData
                    Accessible.name: "插入变量 " + modelData
                    enabled: !settings.saving
                    onClicked: {
                        const position = outputInput.selectionStart
                        outputInput.remove(position, outputInput.selectionEnd)
                        outputInput.insert(position, modelData)
                        outputInput.cursorPosition = position + modelData.length
                        outputInput.forceActiveFocus()
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#303a4e" }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            DarkTextField {
                id: searchInput
                Layout.fillWidth: true
                placeholderText: "搜索读音或输出文本"
                onTextChanged: filterDelay.restart()
            }
            Text {
                text: settings.lexemes.length + " 条"
                color: "#a2b1cc"
                font.pixelSize: 13
            }
        }

        LexiconList {
            narrow: page.narrow
            filtering: searchInput.text.length > 0
            onConfirmDeletion: function(entryId, reading, output, blocked) {
                page.confirmDeletion(entryId, reading, output, blocked)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            enabled: !settings.saving

            DarkButton {
                text: "导出备份"
                accelerator: "Alt+E"
                onClicked: if (!dialog.visible) dialog.ask("导出个人词库？",
                    "将以明文保存所有个人词条，包括读音、短语和学习统计。文件仅限当前用户读写。导出会覆盖同名备份。\n\n" + settings.backupPath,
                    "确认导出", false, function() { settings.exportLexiconToBackup() })
            }
            DarkButton {
                text: "导入备份"
                accelerator: "Alt+I"
                onClicked: if (!dialog.visible) dialog.ask("合并备份中的词条？",
                    "只添加本地没有的词条。读音和输出都相同的记录会跳过，保留本地的固定、屏蔽和学习状态。请仅导入可信备份。\n\n" + settings.backupPath,
                    "确认合并", false, function() { settings.importLexiconFromBackup() })
            }
            Item { Layout.fillWidth: true }
            DarkButton {
                text: "清空学习"
                variant: "danger"
                onClicked: dialog.ask("清空学习记录？",
                    "将清除自动学习的词条、选词历史和中英文偏好。手动词条、固定词、短语、屏蔽项和已有备份会保留。此操作无法撤销。",
                    "确认清空", true, function() { settings.clearLearned() })
            }
        }
    }

    DictionarySection {
        narrow: page.narrow
        onRemoveDictionary: function(name) {
            dialog.ask("移除扩展词库？", "将删除词库文件「" + name + "」。个人词条不受影响。",
                       "确认移除", true, function() { settings.deleteDictionary(name) })
        }
    }
}
