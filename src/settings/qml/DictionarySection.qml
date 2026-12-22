import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: section
    required property bool narrow
    signal removeDictionary(string name)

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
    title: qsTr("扩展词库")
    subtitle: qsTr("点击安装后从 GitHub 下载并校验 SHA-256。安装或移除后会通知输入法重新加载。")

    headerRight: [
        DarkButton {
            enabled: !settings.dictInstallRunning && !settings.saving
            text: qsTr("重新加载")
            implicitHeight: 32
            onClicked: settings.reloadDictionaries()
        }
    ]

    GridLayout {
        Layout.fillWidth: true
        columns: section.narrow ? 1 : 3
        columnSpacing: 12
        rowSpacing: 12

        Repeater {
            id: packs
            readonly property var entries: [
                { id: "zhwiki", prefix: "zhwiki", name: qsTr("中文维基百科"), size: "~35 MB", desc: qsTr("百科词条、科技术语、地名与专名") },
                { id: "web-slang", prefix: "web-slang", name: qsTr("中文网络热词"), size: "~10 KB", desc: qsTr("现代互联网高频流行词与新词") },
                { id: "moegirl", prefix: "moegirl", name: qsTr("萌娘百科词库"), size: "~2.7 MB", desc: qsTr("ACG、游戏、影视与次文化词汇") }
            ]
            model: entries.length
            delegate: Rectangle {
                readonly property var pack: packs.entries[index]
                readonly property bool installed: section.isDictInstalled(pack.prefix)
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: 124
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
                            text: pack.name
                            textFormat: Text.PlainText
                            color: "#eef2fa"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            text: pack.size
                            color: "#a2b1cc"
                            font.pixelSize: 12
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: pack.desc
                        color: "#9aa7be"
                        font.pixelSize: 12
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
                                text: qsTr("✓ 已安装")
                                color: "#5fd19d"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }
                        Item { Layout.fillWidth: true }
                        DarkButton {
                            enabled: !settings.dictInstallRunning && !settings.saving
                            implicitHeight: 28
                            leftPadding: 12
                            rightPadding: 12
                            variant: installed ? "ghost" : "primary"
                            text: installed ? qsTr("校验与更新") : qsTr("安装")
                            onClicked: settings.installDictionary(pack.id)
                        }
                    }
                }
            }
        }
    }

    InstallStatus {
        onStopRequested: settings.stopDictionaryInstall()
        running: settings.dictInstallRunning
        failed: settings.dictInstallFailed
        message: settings.dictInstallStatus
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
                        textFormat: Text.PlainText
                        color: "#eef2fa"
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.preferredWidth: 74
                        text: section.formatSize(modelData.size_kb)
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
                            text: modelData.source === "user" ? qsTr("用户扩展") : (modelData.source === "fcitx5" ? qsTr("Fcitx5 共享") : qsTr("系统内置"))
                            color: modelData.source === "user" ? "#7be0ad" : "#8eb4ed"
                            font.pixelSize: 12
                        }
                    }
                    DarkButton {
                        visible: modelData.source === "user"
                        text: qsTr("移除")
                        variant: "danger"
                        implicitHeight: 28
                        leftPadding: 12
                        rightPadding: 12
                        enabled: !settings.dictInstallRunning && !settings.saving
                        onClicked: section.removeDictionary(modelData.name)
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
        color: "#a2b1cc"
        font.pixelSize: 12
        textFormat: Text.PlainText
        text: qsTr("手动将 .dict 或 .txt 放到以下目录后，点击「重新加载」。\n") + settings.userDictDir
    }
}
