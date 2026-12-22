import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: page
    required property bool narrow
    required property bool filtering
    signal confirmDeletion(var entryId, string reading, string output, bool blocked)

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

    Layout.fillWidth: true
    Layout.preferredHeight: settings.lexemes.length > 0 ? 233 : 94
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
                Text { Layout.preferredWidth: page.narrow ? 104 : 160; text: "读音 / 触发词"; color: "#a2b1cc"; font.pixelSize: 12; font.weight: Font.Medium }
                Text { Layout.fillWidth: true; text: "输出文本"; color: "#a2b1cc"; font.pixelSize: 12; font.weight: Font.Medium }
                Text { Layout.preferredWidth: page.narrow ? 68 : 84; text: "类型"; color: "#a2b1cc"; font.pixelSize: 12; font.weight: Font.Medium }
                Text { Layout.preferredWidth: 64; text: "操作"; color: "#a2b1cc"; font.pixelSize: 12; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter }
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
                    visible: size < 1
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
                            Layout.preferredWidth: page.narrow ? 104 : 160
                            text: modelData.reading
                            textFormat: Text.PlainText
                            color: "#b7c5dd"
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.output
                            textFormat: Text.PlainText
                            color: "#f2f6ff"
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            Layout.preferredWidth: page.narrow ? 68 : 84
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
                            enabled: !settings.saving
                            Accessible.name: "删除第 " + (index + 1) + " 条词条"
                            onClicked: page.confirmDeletion(modelData.id, modelData.reading, modelData.output, modelData.blocked)
                        }
                    }
                }
            }

            Text {
                visible: settings.lexemes.length === 0
                anchors.centerIn: parent
                text: page.filtering ? "没有匹配的词条" : "在上方添加词条，或继续打字让输入法学习。"
                color: "#a2b1cc"
                font.pixelSize: 13
            }
        }
    }
}
