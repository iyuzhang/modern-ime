import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    property bool confirmClearOpen: false

    pageTitle: "词库与自定义短语"
    pageSubtitle: "管理个人词条、动态短语模板，并可一键安装社区开源大词库（零重启热重载）"

    function formatSize(kb) {
        if (kb >= 1024) return (kb / 1024).toFixed(1) + " MB"
        return kb + " KB"
    }
    function isDictInstalled(prefix) {
        for (let i = 0; i < settings.dictionaries.length; ++i) {
            if (settings.dictionaries[i].name.indexOf(prefix) === 0) return true
        }
        return false
    }
    function kindLabel(item) {
        if (item.blocked) return "已屏蔽"
        if (item.pinned) return "已固定"
        if (item.kind === "learned") return item.promoted ? "自动学习" : "学习中"
        if (item.kind === "replacement") return "短语"
        return "自定义"
    }
    function kindColor(item) {
        if (item.blocked) return "#ff9fa4"
        if (item.pinned) return "#8ec2ff"
        if (item.kind === "learned") return item.promoted ? "#98c4f4" : "#7b8ba6"
        return "#7be0ad"
    }

    SectionCard {
        title: "个人词库与自定义短语"
        subtitle: "输入触发词即可弹出固定词或动态短语；点击下方变量标签可快速插入日期与时间"

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            DarkTextField {
                id: readingInput
                Layout.preferredWidth: 165
                placeholderText: "读音或触发词，如 sig"
            }
            DarkTextField {
                id: outputInput
                Layout.fillWidth: true
                placeholderText: "输出文本或模板，如 {date} {week}"
            }
            DarkCheckBox {
                id: pinnedCheck
                text: "固定"
            }
            DarkButton {
                text: "添加"
                variant: "primary"
                onClicked: {
                    if (settings.addLexeme(readingInput.text, outputInput.text, pinnedCheck.checked)) {
                        readingInput.text = ""
                        outputInput.text = ""
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Text { text: "动态变量："; color: "#8190ab"; font.pixelSize: 12 }
            Repeater {
                model: ["{date}", "{date_cn}", "{time}", "{datetime}", "{week}"]
                delegate: Rectangle {
                    radius: 5
                    color: varMouse.containsMouse ? "#26334a" : "#141923"
                    border.color: "#2c384e"
                    implicitWidth: varLabel.implicitWidth + 14
                    implicitHeight: 24
                    Text {
                        id: varLabel
                        anchors.centerIn: parent
                        text: modelData
                        color: "#9bc1ff"
                        font.pixelSize: 11
                    }
                    MouseArea {
                        id: varMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: outputInput.text += modelData
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            DarkTextField {
                id: searchInput
                Layout.fillWidth: true
                placeholderText: "搜索个人词库（读音或输出文本）"
                onTextChanged: settings.searchLexemes(text)
            }
            Text {
                text: "共 " + settings.lexemes.length + " 条"
                color: "#8f9eb8"
                font.pixelSize: 12
            }
            DarkButton { text: "导出备份"; onClicked: settings.exportLexiconToBackup() }
            DarkButton { text: "导入备份"; onClicked: settings.importLexiconFromBackup() }
            DarkButton {
                text: "清空学习"
                variant: "danger"
                onClicked: page.confirmClearOpen = !page.confirmClearOpen
            }
        }

        Rectangle {
            visible: page.confirmClearOpen
            Layout.fillWidth: true
            implicitHeight: 48
            radius: 8
            color: "#2b191e"
            border.color: "#7a363e"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    text: "确认清空所有自动学习词条？手动添加的固定词、短语与已屏蔽项会被保留。"
                    color: "#ffc7cb"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                DarkButton {
                    text: "取消"
                    variant: "ghost"
                    implicitHeight: 30
                    onClicked: page.confirmClearOpen = false
                }
                DarkButton {
                    text: "确认清空"
                    variant: "danger"
                    implicitHeight: 30
                    onClicked: {
                        settings.clearLearned()
                        page.confirmClearOpen = false
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 233
            radius: 10
            color: "#121721"
            border.color: "#283246"
            clip: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    height: 32
                    color: "#171d29"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12
                        Text { Layout.preferredWidth: 160; text: "读音 / 触发词"; color: "#8190ab"; font.pixelSize: 12; font.weight: Font.Medium }
                        Text { Layout.fillWidth: true; text: "输出文本"; color: "#8190ab"; font.pixelSize: 12; font.weight: Font.Medium }
                        Text { Layout.preferredWidth: 84; text: "类型"; color: "#8190ab"; font.pixelSize: 12; font.weight: Font.Medium }
                        Text { Layout.preferredWidth: 64; text: "操作"; color: "#8190ab"; font.pixelSize: 12; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#252e40" }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: lexemeList
                        anchors.fill: parent
                        clip: true
                        model: settings.lexemes
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            contentItem: Rectangle { implicitWidth: 5; radius: 2.5; color: "#3d4c68" }
                            background: Item {}
                        }
                        delegate: Rectangle {
                            width: lexemeList.width
                            height: 40
                            color: index % 2 === 1 ? "#161c27" : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 12

                                Text {
                                    Layout.preferredWidth: 160
                                    text: modelData.reading
                                    color: "#b7c5dd"
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.output
                                    color: "#f2f6ff"
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }
                                Rectangle {
                                    Layout.preferredWidth: 84
                                    height: 22
                                    radius: 5
                                    color: "#1e2738"
                                    Text {
                                        anchors.centerIn: parent
                                        text: page.kindLabel(modelData)
                                        color: page.kindColor(modelData)
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                    }
                                }
                                DarkButton {
                                    Layout.preferredWidth: 64
                                    implicitHeight: 28
                                    leftPadding: 8
                                    rightPadding: 8
                                    text: "删除"
                                    variant: "ghost"
                                    onClicked: settings.deleteLexeme(modelData.id)
                                }
                            }
                        }
                    }

                    Text {
                        visible: settings.lexemes.length === 0
                        anchors.centerIn: parent
                        text: searchInput.text.length > 0 ? "没有匹配的词条" : "暂无个人词条，打字选词或上方添加后会显示在这里"
                        color: "#73829c"
                        font.pixelSize: 13
                    }
                }
            }
        }
    }

    SectionCard {
        title: "开源扩展词库"
        subtitle: "支持一键下载并校验 SHA-256，安装或移除后引擎即时热重载，无需重启 Fcitx5"

        headerRight: [
            BusyIndicator {
                width: 26
                height: 26
                running: settings.dictInstallRunning
                visible: running
            },
            DarkButton {
                enabled: !settings.dictInstallRunning
                text: "热重载词库"
                implicitHeight: 32
                onClicked: settings.reloadDictionaries()
            }
        ]

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 12
            rowSpacing: 12

            Repeater {
                model: [
                    { id: "zhwiki", prefix: "zhwiki", name: "中文维基百科", size: "~35 MB", desc: "百科词条、科技术语、地名与专名" },
                    { id: "web-slang", prefix: "web-slang", name: "中文网络热词", size: "~10 KB", desc: "现代互联网高频流行词与新词" },
                    { id: "moegirl", prefix: "moegirl", name: "萌娘百科词库", size: "~2.7 MB", desc: "ACG、游戏、影视与次文化词汇" }
                ]
                delegate: Rectangle {
                    readonly property bool installed: page.isDictInstalled(modelData.prefix)
                    Layout.fillWidth: true
                    implicitHeight: 112
                    radius: 10
                    color: "#141923"
                    border.color: installed ? "#2b5242" : "#283246"

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: "#eef2fa"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                text: modelData.size
                                color: "#8190ab"
                                font.pixelSize: 11
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.desc
                            color: "#9aa7be"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                        }

                        Item { Layout.fillHeight: true }

                        RowLayout {
                            Layout.fillWidth: true
                            Rectangle {
                                visible: installed
                                radius: 5
                                color: "#153024"
                                border.color: "#2b634b"
                                implicitWidth: installedText.implicitWidth + 14
                                implicitHeight: 24
                                Text {
                                    id: installedText
                                    anchors.centerIn: parent
                                    text: "✓ 已安装"
                                    color: "#5fd19d"
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }
                            }
                            Item { Layout.fillWidth: true }
                            DarkButton {
                                enabled: !settings.dictInstallRunning
                                implicitHeight: 28
                                leftPadding: 12
                                rightPadding: 12
                                variant: installed ? "ghost" : "primary"
                                text: installed ? "校验更新" : "一键安装"
                                onClicked: settings.installDictionary(modelData.id)
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: settings.dictInstallStatus.length > 0
            Layout.fillWidth: true
            implicitHeight: statusText.implicitHeight + 18
            radius: 8
            color: settings.dictInstallRunning ? "#16243d" : "#142a22"
            border.color: settings.dictInstallRunning ? "#345994" : "#2b634b"
            Text {
                id: statusText
                anchors.fill: parent
                anchors.margins: 9
                text: settings.dictInstallStatus
                color: settings.dictInstallRunning ? "#a9c7ff" : "#7ee0b0"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: settings.dictionaries
                delegate: Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 8
                    color: "#141923"
                    border.color: "#242e40"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 12

                        Text {
                            Layout.fillWidth: true
                            text: modelData.name
                            color: "#eef2fa"
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.preferredWidth: 74
                            text: page.formatSize(modelData.size_kb)
                            color: "#8f9eb8"
                            font.pixelSize: 12
                            horizontalAlignment: Text.AlignRight
                        }
                        Rectangle {
                            Layout.preferredWidth: 82
                            height: 22
                            radius: 5
                            color: "#1e2738"
                            Text {
                                anchors.centerIn: parent
                                text: modelData.source === "user" ? "用户扩展" : (modelData.source === "fcitx5" ? "Fcitx5 共享" : "系统内置")
                                color: modelData.source === "user" ? "#7be0ad" : "#8eb4ed"
                                font.pixelSize: 11
                            }
                        }
                        DarkButton {
                            visible: modelData.source === "user"
                            text: "移除"
                            variant: "danger"
                            implicitHeight: 28
                            leftPadding: 12
                            rightPadding: 12
                            onClicked: settings.deleteDictionary(modelData.name)
                        }
                        Item {
                            visible: modelData.source !== "user"
                            Layout.preferredWidth: 56
                        }
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: "#7f8ea8"
            font.pixelSize: 12
            text: "扩展词库目录：" + settings.userDictDir + "（手动放入 .dict 或 .txt 后点击「热重载词库」即可生效）"
        }
    }
}
