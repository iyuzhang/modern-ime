import QtQuick 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)

    pageTitle: "外观"
    pageSubtitle: "选择候选窗配色主题并调整布局与视觉参数，所有修改即时生效"

    readonly property var candidateThemes: [
        { id: "midnight", name: "午夜蓝", subtitle: "经典、深邃", background: "#1a1f29", border: "#51627b", accent: "#8ab4f8", preedit: "#b8c2d1", text: "#ffffff", muted: "#91a4ba", motif: "", mascot: "" },
        { id: "aurora", name: "极光绿", subtitle: "清透、低调", background: "#102728", border: "#5c9ee8", accent: "#78e7c0", preedit: "#c7eee1", text: "#ffffff", muted: "#93bdb1", motif: "", mascot: "" },
        { id: "cloud", name: "云雾白", subtitle: "明亮、专注", background: "#f7f9fc", border: "#cbd5e1", accent: "#2563a9", preedit: "#475569", text: "#0f172a", muted: "#64748b", motif: "", mascot: "" },
        { id: "ink", name: "墨韵", subtitle: "温暖、沉静", background: "#261f1d", border: "#73594d", accent: "#d9aa6c", preedit: "#e2c7a7", text: "#fff8ed", muted: "#b49b86", motif: "", mascot: "" },
        { id: "starlight", name: "星愿少女", subtitle: "原创动态角色", background: "#fff7f4", border: "#e8a0b3", accent: "#c65373", preedit: "#765161", text: "#961f49", muted: "#ad7d8c", motif: "✦", mascot: "anime-mascot.png" },
        { id: "sakura", name: "樱花奶霜", subtitle: "柔粉、甜美", background: "#fff5f8", border: "#efb6c8", accent: "#d85e83", preedit: "#9f6277", text: "#c83f68", muted: "#b87b92", motif: "✿", mascot: "" },
        { id: "matcha", name: "抹茶团子", subtitle: "清新、软糯", background: "#f4f9ed", border: "#b8d597", accent: "#5f9258", preedit: "#668060", text: "#356a45", muted: "#8ca984", motif: "●●●", mascot: "" },
        { id: "lavender", name: "葡萄苏打", subtitle: "梦幻、轻盈", background: "#f8f5ff", border: "#cbbcf3", accent: "#8169d1", preedit: "#766b9d", text: "#6047aa", muted: "#998cbe", motif: "✦", mascot: "" },
        { id: "peach-soda", name: "蜜桃汽水", subtitle: "透亮、元气", background: "#f1fbff", border: "#a9ddeb", accent: "#319bc6", preedit: "#537d91", text: "#176f99", muted: "#79a6b9", motif: "♡", mascot: "" },
        { id: "moon-rabbit", name: "月兔少女", subtitle: "大图标·月光", background: "#f9f6ff", border: "#d9c8f5", accent: "#8d6fca", preedit: "#76658e", text: "#5e4798", muted: "#a398b7", motif: "", mascot: "lunar-rabbit-mascot.png" },
        { id: "mint-cat", name: "薄荷猫咪", subtitle: "大图标·抹茶", background: "#f2fcf5", border: "#b5e1c4", accent: "#4d9d72", preedit: "#5d806c", text: "#256d49", muted: "#7eae8f", motif: "", mascot: "mint-cat-mascot.png" },
        { id: "berry-bear", name: "莓果小熊", subtitle: "大图标·甜心", background: "#fff5f1", border: "#f2bda8", accent: "#db7757", preedit: "#966759", text: "#b94d40", muted: "#be8b7e", motif: "", mascot: "strawberry-bear-mascot.png" }
    ]

    readonly property string selectedThemeId: config.theme || "midnight"
    readonly property var activeTheme: {
        for (let i = 0; i < candidateThemes.length; ++i) {
            if (candidateThemes[i].id === selectedThemeId) return candidateThemes[i]
        }
        return candidateThemes[0]
    }
    readonly property int previewFontSize: config.font_size || 15
    readonly property int previewRadius: config.corner_radius === undefined ? 10 : config.corner_radius
    readonly property int previewOpacity: config.opacity || 96
    readonly property bool previewVertical: config.layout === "vertical"

    function translucent(colorValue, alpha) {
        const c = Qt.color(colorValue)
        return Qt.rgba(c.r, c.g, c.b, alpha)
    }

    SectionCard {
        title: "实时效果预览"
        subtitle: "当前主题：" + page.activeTheme.name + " · " + (page.previewVertical ? "纵向" : "横向")
                  + " · " + page.previewFontSize + "px · 圆角 " + page.previewRadius + "px · 不透明度 " + page.previewOpacity + "%"

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: previewPopup.implicitHeight + 24
            radius: 10
            color: "#0f141e"
            border.color: "#252f42"

            Rectangle {
                id: previewPopup
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, page.previewVertical ? 320 : 540)
                implicitHeight: previewCol.implicitHeight + 24
                radius: page.previewRadius
                color: page.translucent(page.activeTheme.background, page.previewOpacity / 100)
                border.color: page.activeTheme.border
                border.width: 1

                ColumnLayout {
                    id: previewCol
                    anchors.fill: parent
                    anchors.margins: 12
                    anchors.rightMargin: page.activeTheme.mascot.length > 0 ? 78 : 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            radius: 5
                            color: page.translucent(page.activeTheme.accent, 0.16)
                            implicitWidth: modePillTxt.implicitWidth + 10
                            implicitHeight: 22
                            Text {
                                id: modePillTxt
                                anchors.centerIn: parent
                                text: "智能"
                                color: page.activeTheme.accent
                                font.pixelSize: Math.max(11, page.previewFontSize - 2)
                                font.bold: true
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "ni'hao'shi'jie"
                            color: page.activeTheme.preedit
                            font.pixelSize: Math.max(12, page.previewFontSize - 1)
                        }
                        Text {
                            text: "‹ 1/3 ›"
                            color: page.activeTheme.muted
                            font.pixelSize: Math.max(11, page.previewFontSize - 3)
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { num: "1", word: "你好世界", tag: "" },
                                { num: "2", word: "你好", tag: "" },
                                { num: "3", word: "kubernetes", tag: "英文" }
                            ]
                            delegate: Rectangle {
                                width: page.previewVertical ? parent.width : (candRow.implicitWidth + 14)
                                height: Math.max(28, page.previewFontSize + 13)
                                radius: 6
                                color: index === 0 ? page.translucent(page.activeTheme.accent, 0.20) : "transparent"
                                Row {
                                    id: candRow
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 7
                                    spacing: 5
                                    Text {
                                        text: modelData.num
                                        color: index === 0 ? page.activeTheme.accent : page.activeTheme.muted
                                        font.pixelSize: Math.max(11, page.previewFontSize - 2)
                                        font.bold: index === 0
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text { text: modelData.word; color: page.activeTheme.text; font.pixelSize: page.previewFontSize + 1; font.weight: index === 0 ? Font.DemiBold : Font.Normal; anchors.verticalCenter: parent.verticalCenter }
                                    Rectangle {
                                        visible: modelData.tag.length > 0
                                        radius: 4
                                        color: page.translucent(page.activeTheme.accent, 0.16)
                                        implicitWidth: tagTxt.implicitWidth + 8
                                        implicitHeight: 18
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: tagTxt
                                            anchors.centerIn: parent
                                            text: modelData.tag
                                            color: page.activeTheme.text
                                            opacity: 0.78
                                            font.pixelSize: Math.max(10, page.previewFontSize - 3)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Image {
                    visible: page.activeTheme.mascot.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    width: 58
                    height: 68
                    source: page.activeTheme.mascot.length > 0 ? "qrc:/themes/" + page.activeTheme.mascot : ""
                    sourceClipRect: page.activeTheme.id === "starlight" ? Qt.rect(300, 70, 650, 1100) : Qt.rect(0, 0, 1254, 1254)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }
            }
        }
    }

    SectionCard {
        title: "候选窗主题"
        subtitle: "月兔、薄荷猫咪、莓果小熊与星愿少女包含原创动态角色"

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 12
            rowSpacing: 12

            Repeater {
                model: page.candidateThemes
                delegate: Rectangle {
                    id: themeCard
                    readonly property var themeData: modelData
                    readonly property bool selected: page.selectedThemeId === themeData.id
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: 112
                    radius: 10
                    color: selected ? "#223454" : (cardMouse.containsMouse ? "#202838" : "#151a24")
                    border.width: selected ? 2 : 1
                    border.color: selected ? "#6ea1ff" : (cardMouse.containsMouse ? "#455675" : "#2a3448")
                    Behavior on color { ColorAnimation { duration: 90 } }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 5

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: 20

                            Text {
                                anchors.left: parent.left
                                anchors.right: chosenBadge.visible ? chosenBadge.left : parent.right
                                anchors.rightMargin: chosenBadge.visible ? 6 : 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: themeCard.themeData.name
                                color: "#f4f7ff"
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Rectangle {
                                id: chosenBadge
                                visible: themeCard.selected
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                radius: 4
                                color: "#365ea3"
                                width: chosenTxt.implicitWidth + 10
                                height: 18
                                Text {
                                    id: chosenTxt
                                    anchors.centerIn: parent
                                    text: "✓ 已选"
                                    color: "#ffffff"
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: themeCard.themeData.subtitle
                            color: "#98a6bf"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 42
                            radius: 7
                            color: themeCard.themeData.background
                            border.width: 1
                            border.color: themeCard.themeData.border
                            clip: true

                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                spacing: 5
                                Text { text: "智"; color: themeCard.themeData.accent; font.pixelSize: 11; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: "nihao"; color: themeCard.themeData.preedit; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: "1"; color: themeCard.themeData.muted; font.pixelSize: 10; anchors.verticalCenter: parent.verticalCenter }
                                Text { text: "你好"; color: themeCard.themeData.text; font.pixelSize: 13; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                            }

                            Text {
                                visible: themeCard.themeData.motif.length > 0 && themeCard.themeData.mascot.length === 0
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: themeCard.themeData.motif
                                color: themeCard.themeData.accent
                                opacity: 0.25
                                font.pixelSize: themeCard.themeData.id === "matcha" ? 11 : 22
                                font.bold: true
                            }

                            Image {
                                visible: themeCard.themeData.mascot.length > 0
                                anchors.right: parent.right
                                anchors.rightMargin: 6
                                anchors.bottom: parent.bottom
                                width: 32
                                height: 40
                                source: themeCard.themeData.mascot.length > 0 ? "qrc:/themes/" + themeCard.themeData.mascot : ""
                                sourceClipRect: themeCard.themeData.id === "starlight" ? Qt.rect(300, 70, 650, 1100) : Qt.rect(0, 0, 1254, 1254)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                        }
                    }

                    MouseArea {
                        id: cardMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.saveField("theme", themeCard.themeData.id)
                    }
                }
            }
        }
    }

    SectionCard {
        title: "布局与参数微调"

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 16
            rowSpacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Text { text: "排列方向"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                SegmentedControl {
                    Layout.fillWidth: true
                    model: ["横向候选", "纵向候选"]
                    currentIndex: page.previewVertical ? 1 : 0
                    onActivated: function(idx) { page.saveField("layout", idx === 1 ? "vertical" : "horizontal") }
                }
            }

            ColumnLayout {
                spacing: 6
                Text { text: "候选字号"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                DarkSpinBox {
                    from: 12
                    to: 32
                    suffix: "px"
                    value: page.previewFontSize
                    onValueModified: function(v) { page.saveField("font_size", v) }
                }
            }

            ColumnLayout {
                spacing: 6
                Text { text: "窗口圆角"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                DarkSpinBox {
                    from: 0
                    to: 32
                    suffix: "px"
                    value: page.previewRadius
                    onValueModified: function(v) { page.saveField("corner_radius", v) }
                }
            }

            ColumnLayout {
                spacing: 6
                Text { text: "背景不透明度"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                DarkSpinBox {
                    from: 65
                    to: 100
                    suffix: "%"
                    value: page.previewOpacity
                    onValueModified: function(v) { page.saveField("opacity", v) }
                }
            }
        }
    }
}
