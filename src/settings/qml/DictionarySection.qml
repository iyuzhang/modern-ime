import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: section
    required property bool narrow
    required property ConfirmationDialog confirmation
    signal removeDictionary(string name, string fileId)
    signal revealRequested(Item item)

    function formatSize(kb) {
        const bytes = kb * 1024
        if (bytes >= 1000000) return (bytes / 1000000).toFixed(1) + " MB"
        return Math.round(bytes / 1000) + " KB"
    }

    // Escape control characters only for display. The service uses the original name.
    function displayFilename(name) {
        return name.replace(/[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028-\u202e\u2066-\u2069]/g, function(c) {
            if (c === "\n") return "\\n"
            if (c === "\r") return "\\r"
            if (c === "\t") return "\\t"
            return "\\u" + ("0000" + c.charCodeAt(0).toString(16)).slice(-4)
        })
    }

    function dictionarySource(pack) {
        let source = ""
        for (const file of settings.dictionaries) {
            // Repair only the exact file managed by our downloader.
            if (file.source === "user" && file.name === pack.filename) return "user"
            if (!file.size_kb || (file.pack !== pack.id && file.name !== pack.filename)) continue
            if (file.source === "user") source = "custom"
            else if (!source) source = "system"
        }
        return source
    }

    function confirmInstall(pack, local) {
        const title = local ? qsTr("校验并修复「%1」？") : qsTr("下载「%1」？")
        const action = local ? qsTr("校验与修复") : qsTr("确认下载")
        const transfer = local
            ? qsTr("先在本机校验 %1。仅当 SHA-256 不匹配时，才从 GitHub 下载 %2。下载校验通过后，原文件会先备份到 dicts/backups/ 再替换。")
            : qsTr("将从 GitHub 下载 %1（%2），校验 SHA-256 后安装。")
        const license = pack.id === "moegirl"
            ? qsTr("萌娘百科词条采用 CC BY-NC-SA 许可，仅限非商业用途。分享前请核对署名和相同方式共享等要求。")
            : qsTr("上游 fcitx5-pinyin-zhwiki 生成的词库遵循 Wikimedia 数据许可。请查看来源，确认适用于你的用途。")
        confirmation.ask(title.arg(pack.name), transfer.arg(pack.filename).arg(pack.size) + "\n\n" + license,
                         action, false, function() { settings.installDictionary(pack.id) }, pack.sourceUrl)
    }

    title: qsTr("扩展词库")
    subtitle: settings.downloadsEnabled ? qsTr("确认来源和许可后才会下载。安装或移除后会通知输入法重新加载。")
                                        : qsTr("此版本不提供下载。可使用系统词库或从本地添加词库。")

    headerRight: [
        DarkButton {
            enabled: !settings.dictInstallRunning && !settings.saving
            text: qsTr("重新加载")
            implicitHeight: 32
            onClicked: settings.reloadDictionaries()
        }
    ]

    GridLayout {
        visible: settings.downloadsEnabled
        Layout.fillWidth: true
        columns: section.narrow ? 1 : 3
        columnSpacing: 12
        rowSpacing: 12

        Repeater {
            id: packs
            readonly property string wikiSource: "https://github.com/felixonmars/fcitx5-pinyin-zhwiki/blob/0.3.1/README"
            readonly property var entries: [
                { id: "zhwiki", filename: "zhwiki-20261018.dict", sourceUrl: wikiSource,
                  name: qsTr("中文维基百科"), size: "~36 MB", desc: qsTr("百科词条、科技术语、地名与专名") },
                { id: "web-slang", filename: "web-slang-20261018.dict", sourceUrl: wikiSource,
                  name: qsTr("中文网络热词"), size: "~10 KB", desc: qsTr("现代互联网高频流行词与新词") },
                { id: "moegirl", filename: "moegirl.dict",
                  sourceUrl: "https://github.com/outloudvi/mw2fcitx/blob/20261024/README.md",
                  name: qsTr("萌娘百科词库"), size: "~2.8 MB", desc: qsTr("ACG、游戏、影视与次文化词汇") }
            ]
            model: settings.downloadsEnabled ? entries.length : 0
            delegate: Rectangle {
                readonly property var pack: packs.entries[index]
                readonly property string source: section.dictionarySource(pack)
                readonly property bool local: source === "user"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                implicitHeight: 124
                radius: 10
                color: "#141923"
                border.color: source ? "#2b5242" : "#283246"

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
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 12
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

                    Item {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        Rectangle {
                            visible: source.length > 0
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 5
                            color: "#153024"
                            border.color: "#2b634b"
                            implicitWidth: installedText.implicitWidth + 14
                            implicitHeight: 24
                            Text {
                                id: installedText
                                anchors.centerIn: parent
                                text: source === "system" ? qsTr("系统已有") : qsTr("本地已有")
                                Accessible.role: Accessible.StaticText
                                Accessible.name: pack.name + " · " + text
                                color: "#5fd19d"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }
                        DarkButton {
                            visible: !source || local
                            anchors.right: parent.right
                            enabled: !settings.dictInstallRunning && !settings.saving
                            implicitHeight: 28
                            leftPadding: local ? 8 : 12
                            rightPadding: leftPadding
                            variant: local ? "ghost" : "primary"
                            text: local ? qsTr("校验与修复") : qsTr("安装")
                            Accessible.name: qsTr("%1 · %2").arg(text).arg(pack.name)
                            Accessible.description: pack.desc + " · " + pack.size
                            onClicked: section.confirmInstall(pack, local)
                        }
                    }
                }
            }
        }
    }

    InstallStatus {
        onStopRequested: settings.stopDictionaryInstall()
        onRevealRequested: function(item) { section.revealRequested(item) }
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
                        text: section.displayFilename(modelData.name)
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
                            Accessible.role: Accessible.StaticText
                            Accessible.name: section.displayFilename(modelData.name) + " · " + text + " · " + section.formatSize(modelData.size_kb)
                            color: modelData.source === "user" ? "#7be0ad" : "#8eb4ed"
                            font.pixelSize: 12
                        }
                    }
                    DarkButton {
                        visible: modelData.source === "user"
                        text: qsTr("移除")
                        Accessible.name: qsTr("移除词库 %1").arg(section.displayFilename(modelData.name))
                        variant: "danger"
                        implicitHeight: 28
                        leftPadding: 12
                        rightPadding: 12
                        enabled: !!modelData.file_id && !settings.dictInstallRunning && !settings.saving
                        onClicked: section.removeDictionary(modelData.name, modelData.file_id)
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
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
}
