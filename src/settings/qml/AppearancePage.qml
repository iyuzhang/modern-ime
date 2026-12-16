import QtQuick 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)

    pageTitle: "外观"
    pageSubtitle: "16 套分层琉璃主题与灵动弹出动效，所有修改即时生效"

    readonly property var candidateThemes: [
        { id: "midnight", name: "午夜蓝", subtitle: "深邃琉璃", bgTop: "#1d2434", bgBottom: "#121722", border: "#4d6386", accent: "#6ea8ff", accent2: "#a78bfa", selTop: "#2b4269", selBottom: "#203252", preedit: "#c9d6ea", text: "#ffffff", muted: "#8da0bd", badgeText: "#0b1220", isDark: true, motif: "", mascot: "" },
        { id: "aurora", name: "极光绿", subtitle: "清透极光", bgTop: "#0f2c2f", bgBottom: "#0a1c24", border: "#3d8ba8", accent: "#4ef0c0", accent2: "#52a9ff", selTop: "#17484f", selBottom: "#123742", preedit: "#c7f2e7", text: "#ffffff", muted: "#86b7ae", badgeText: "#06201c", isDark: true, motif: "", mascot: "" },
        { id: "cyber-neon", name: "赛博霓虹", subtitle: "青粉流光", bgTop: "#121329", bgBottom: "#090a18", border: "#43d6f5", accent: "#38f2ff", accent2: "#ff4fd8", selTop: "#231e4d", selBottom: "#182c4a", preedit: "#c4efff", text: "#ffffff", muted: "#8c99c4", badgeText: "#090c1a", isDark: true, motif: "⚡", mascot: "" },
        { id: "sunset-glow", name: "晚霞流光", subtitle: "暖橘暮紫", bgTop: "#2a182d", bgBottom: "#1a1021", border: "#c76b8f", accent: "#ff9a62", accent2: "#ff5e8e", selTop: "#522543", selBottom: "#3e1d36", preedit: "#fbd4cc", text: "#ffffff", muted: "#be92a4", badgeText: "#240e19", isDark: true, motif: "◐", mascot: "" },
        { id: "obsidian-gold", name: "黑金流韵", subtitle: "沉稳鎏金", bgTop: "#1a181c", bgBottom: "#0f0e11", border: "#9c7c40", accent: "#f3c969", accent2: "#d99b38", selTop: "#362c1c", selBottom: "#261f14", preedit: "#eadab8", text: "#fffaf0", muted: "#a6977d", badgeText: "#17130d", isDark: true, motif: "◆", mascot: "" },
        { id: "ink", name: "墨韵", subtitle: "温润雅致", bgTop: "#2c2421", bgBottom: "#1d1715", border: "#7d604e", accent: "#e3b36e", accent2: "#d47f57", selTop: "#49372c", selBottom: "#3a2b22", preedit: "#e7cdb0", text: "#fff9ef", muted: "#b59b84", badgeText: "#1f1612", isDark: true, motif: "", mascot: "" },
        { id: "cloud", name: "云雾白", subtitle: "明亮专注", bgTop: "#ffffff", bgBottom: "#eef4fb", border: "#bccbe0", accent: "#2563eb", accent2: "#0ea5e9", selTop: "#dbeafe", selBottom: "#cbe3ff", preedit: "#475569", text: "#0f172a", muted: "#64748b", badgeText: "#ffffff", isDark: false, motif: "", mascot: "" },
        { id: "crystal-sky", name: "晴空琉璃", subtitle: "冰蓝清透", bgTop: "#f7fcff", bgBottom: "#e3f2ff", border: "#90c8f5", accent: "#2563eb", accent2: "#06b6d4", selTop: "#d2ecff", selBottom: "#bce1ff", preedit: "#3b6587", text: "#0c2d4a", muted: "#688eae", badgeText: "#ffffff", isDark: false, motif: "◇", mascot: "" },
        { id: "sakura", name: "樱花奶霜", subtitle: "柔粉甜美", bgTop: "#fff9fb", bgBottom: "#ffebf2", border: "#f0acc3", accent: "#e05382", accent2: "#f48fb1", selTop: "#ffd9e6", selBottom: "#ffc7db", preedit: "#995770", text: "#b82d5b", muted: "#b8748d", badgeText: "#ffffff", isDark: false, motif: "✿", mascot: "" },
        { id: "matcha", name: "抹茶团子", subtitle: "清新软糯", bgTop: "#f9fcf5", bgBottom: "#e9f5dd", border: "#a5cc7f", accent: "#4d8a4b", accent2: "#7cb342", selTop: "#d6ecc2", selBottom: "#c5e2ab", preedit: "#587552", text: "#1e592d", muted: "#7e9e77", badgeText: "#ffffff", isDark: false, motif: "●●●", mascot: "" },
        { id: "lavender", name: "葡萄苏打", subtitle: "梦幻轻盈", bgTop: "#fbf9ff", bgBottom: "#efe8ff", border: "#bfa9f2", accent: "#7c5ce0", accent2: "#b076f5", selTop: "#e2d4ff", selBottom: "#d4c1ff", preedit: "#6a5c96", text: "#5232a8", muted: "#8f80b8", badgeText: "#ffffff", isDark: false, motif: "✦", mascot: "" },
        { id: "peach-soda", name: "蜜桃汽水", subtitle: "透亮元气", bgTop: "#f5fcff", bgBottom: "#e1f6ff", border: "#8cd0e8", accent: "#1d8fc2", accent2: "#ff8c7a", selTop: "#cbeeff", selBottom: "#b8e4fc", preedit: "#467085", text: "#0c5c85", muted: "#6f9db3", badgeText: "#ffffff", isDark: false, motif: "♡", mascot: "" },
        { id: "starlight", name: "星愿少女", subtitle: "动态角色·星光", bgTop: "#fffaf8", bgBottom: "#ffeef3", border: "#eb9eb6", accent: "#d94f78", accent2: "#f59e6c", selTop: "#ffdbe7", selBottom: "#ffc8da", preedit: "#764d5e", text: "#8f1943", muted: "#ad788b", badgeText: "#ffffff", isDark: false, motif: "✦", mascot: "anime-mascot.png" },
        { id: "moon-rabbit", name: "月兔少女", subtitle: "动态角色·月光", bgTop: "#fcfaff", bgBottom: "#efe8ff", border: "#cdb5f2", accent: "#7e5dc4", accent2: "#b68cf0", selTop: "#e3d6fc", selBottom: "#d5c4fa", preedit: "#6c5987", text: "#4f368f", muted: "#9685b0", badgeText: "#ffffff", isDark: false, motif: "", mascot: "lunar-rabbit-mascot.png" },
        { id: "mint-cat", name: "薄荷猫咪", subtitle: "动态角色·抹茶", bgTop: "#f5fff8", bgBottom: "#e0f7ea", border: "#8ad4ab", accent: "#2e9664", accent2: "#4bc296", selTop: "#c4f0d8", selBottom: "#ade8c8", preedit: "#3f6e56", text: "#125c39", muted: "#66997d", badgeText: "#ffffff", isDark: false, motif: "", mascot: "mint-cat-mascot.png" },
        { id: "berry-bear", name: "莓果小熊", subtitle: "动态角色·甜心", bgTop: "#fffaf7", bgBottom: "#ffece3", border: "#f0b097", accent: "#d96543", accent2: "#f08c67", selTop: "#ffdad0", selBottom: "#ffc8b8", preedit: "#8c5b4c", text: "#a63829", muted: "#b88172", badgeText: "#ffffff", isDark: false, motif: "", mascot: "strawberry-bear-mascot.png" }
    ]

    readonly property string selectedThemeId: config.theme || "midnight"
    readonly property string selectedAnimation: config.animation_style || "pop"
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
    property int previewSelected: 0

    function translucent(colorValue, alpha) {
        const c = Qt.color(colorValue)
        return Qt.rgba(c.r, c.g, c.b, alpha)
    }

    function replayPreviewPop() {
        previewSelected = (previewSelected + 1) % 3
        if (selectedAnimation !== "off") {
            previewPopAnim.restart()
        }
    }

    SectionCard {
        title: "实时效果预览"
        subtitle: "当前主题：" + page.activeTheme.name + " · " + (page.previewVertical ? "纵向" : "横向")
                  + " · " + page.previewFontSize + "px · 圆角 " + page.previewRadius + "px · 不透明度 " + page.previewOpacity + "%"

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                Layout.fillWidth: true
                text: "点击预览候选或右侧按钮，可即时体验“蹦出来”弹簧动效"
                color: "#8e9eb8"
                font.pixelSize: 12
            }
            DarkButton {
                text: "▶ 预览弹出动效"
                onClicked: page.replayPreviewPop()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: previewPopup.implicitHeight + 32
            radius: 12
            color: "#0c111b"
            border.color: "#253046"

            Rectangle {
                id: previewPopup
                anchors.centerIn: parent
                width: Math.min(parent.width - 36, page.previewVertical ? 320 : 560)
                implicitHeight: previewCol.implicitHeight + 28
                radius: page.previewRadius
                clip: true
                border.color: page.activeTheme.border
                border.width: 1
                gradient: Gradient {
                    GradientStop { position: 0.0; color: page.translucent(page.activeTheme.bgTop, page.previewOpacity / 100) }
                    GradientStop { position: 1.0; color: page.translucent(page.activeTheme.bgBottom, Math.min(1.0, page.previewOpacity / 100 + 0.06)) }
                }
                transform: [
                    Scale { id: previewScale; origin.x: previewPopup.width * 0.25; origin.y: 0; xScale: 1; yScale: 1 },
                    Translate { id: previewShift; y: 0 }
                ]

                ParallelAnimation {
                    id: previewPopAnim
                    NumberAnimation {
                        target: previewScale; property: "xScale"
                        from: page.selectedAnimation === "pop" ? 0.90 : 0.97; to: 1.0
                        duration: page.selectedAnimation === "pop" ? 185 : 120
                        easing.type: page.selectedAnimation === "pop" ? Easing.OutBack : Easing.OutCubic
                        easing.overshoot: 1.6
                    }
                    NumberAnimation {
                        target: previewScale; property: "yScale"
                        from: page.selectedAnimation === "pop" ? 0.87 : 0.96; to: 1.0
                        duration: page.selectedAnimation === "pop" ? 185 : 120
                        easing.type: page.selectedAnimation === "pop" ? Easing.OutBack : Easing.OutCubic
                        easing.overshoot: 1.6
                    }
                    NumberAnimation {
                        target: previewShift; property: "y"
                        from: page.selectedAnimation === "pop" ? 10 : 4; to: 0
                        duration: page.selectedAnimation === "pop" ? 170 : 120
                        easing.type: Easing.OutCubic
                    }
                }

                // Ambient sheen + specular glass rim + top accent strip matching live popup.
                Rectangle {
                    anchors.fill: parent; anchors.margins: 1
                    radius: Math.max(0, page.previewRadius - 1)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: page.translucent(page.activeTheme.accent, 0.09) }
                        GradientStop { position: 0.45; color: "transparent" }
                        GradientStop { position: 1.0; color: page.translucent(page.activeTheme.accent2, 0.08) }
                    }
                }
                Rectangle {
                    anchors.fill: parent; anchors.margins: 1
                    radius: Math.max(0, page.previewRadius - 1)
                    color: "transparent"; border.width: 1
                    border.color: page.activeTheme.isDark ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.78)
                }
                Rectangle {
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: Math.max(10, Math.round(page.previewRadius * 0.7))
                    anchors.rightMargin: Math.max(10, Math.round(page.previewRadius * 0.7))
                    height: 2.5; radius: 1.5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: page.translucent(page.activeTheme.accent, 0.25) }
                        GradientStop { position: 0.35; color: page.activeTheme.accent }
                        GradientStop { position: 0.70; color: page.activeTheme.accent2 }
                        GradientStop { position: 1.0; color: page.translucent(page.activeTheme.accent2, 0.25) }
                    }
                }

                ColumnLayout {
                    id: previewCol
                    anchors.fill: parent
                    anchors.margins: 13
                    anchors.rightMargin: page.activeTheme.mascot.length > 0 ? 78 : 13
                    spacing: 9

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            radius: 7
                            implicitWidth: modePillTxt.implicitWidth + 14
                            implicitHeight: 23
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: page.activeTheme.accent }
                                GradientStop { position: 1.0; color: page.activeTheme.accent2 }
                            }
                            Text {
                                id: modePillTxt
                                anchors.centerIn: parent
                                text: "智能"
                                color: page.activeTheme.badgeText
                                font.pixelSize: Math.max(11, page.previewFontSize - 2)
                                font.bold: true
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "ni de shen mei"
                            color: page.activeTheme.preedit
                            font.pixelSize: Math.max(12, page.previewFontSize - 1)
                            font.weight: Font.Medium
                        }
                        Text {
                            text: "‹ 1/3 ›"
                            color: page.activeTheme.muted
                            font.pixelSize: Math.max(11, page.previewFontSize - 3)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: page.translucent(page.activeTheme.accent, 0.20)
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { num: "1", word: "你的审美", tag: "" },
                                { num: "2", word: "你的", tag: "" },
                                { num: "3", word: "kubernetes", tag: "英文" }
                            ]
                            delegate: Rectangle {
                                readonly property bool isSel: index === page.previewSelected
                                width: page.previewVertical ? parent.width : (candRow.implicitWidth + 18)
                                height: Math.max(30, page.previewFontSize + 13)
                                radius: 9
                                border.width: isSel ? 1 : 0
                                border.color: page.translucent(page.activeTheme.accent, 0.5)
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: isSel ? page.activeTheme.selTop : "transparent" }
                                    GradientStop { position: 1.0; color: isSel ? page.activeTheme.selBottom : "transparent" }
                                }
                                Rectangle {
                                    visible: isSel
                                    anchors.left: parent.left; anchors.leftMargin: 3; anchors.verticalCenter: parent.verticalCenter
                                    width: 3; height: Math.max(12, parent.height - 14); radius: 1.5
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: page.activeTheme.accent }
                                        GradientStop { position: 1.0; color: page.activeTheme.accent2 }
                                    }
                                }
                                Row {
                                    id: candRow
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    spacing: 6
                                    Rectangle {
                                        width: 18; height: 18; radius: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: isSel ? page.activeTheme.accent : page.translucent(page.activeTheme.accent, 0.12)
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.num
                                            color: isSel ? page.activeTheme.badgeText : page.activeTheme.muted
                                            font.pixelSize: Math.max(10, page.previewFontSize - 3)
                                            font.bold: isSel
                                        }
                                    }
                                    Text {
                                        text: modelData.word
                                        color: page.activeTheme.text
                                        font.pixelSize: page.previewFontSize + 1
                                        font.weight: isSel ? Font.DemiBold : Font.Normal
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Rectangle {
                                        visible: modelData.tag.length > 0
                                        radius: 5
                                        color: page.translucent(page.activeTheme.accent, 0.16)
                                        implicitWidth: tagTxt.implicitWidth + 10
                                        implicitHeight: 18
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: tagTxt
                                            anchors.centerIn: parent
                                            text: modelData.tag
                                            color: page.activeTheme.text
                                            opacity: 0.80
                                            font.pixelSize: Math.max(10, page.previewFontSize - 3)
                                        }
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: page.previewSelected = index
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
        subtitle: "包含赛博霓虹、晚霞流光、黑金流韵、晴空琉璃与 4 款原创动态角色主题"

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
                            border.width: 1
                            border.color: themeCard.themeData.border
                            clip: true
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: themeCard.themeData.bgTop }
                                GradientStop { position: 1.0; color: themeCard.themeData.bgBottom }
                            }

                            Rectangle {
                                anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                                anchors.leftMargin: 6; anchors.rightMargin: 6
                                height: 2; radius: 1
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: themeCard.themeData.accent }
                                    GradientStop { position: 1.0; color: themeCard.themeData.accent2 }
                                }
                            }

                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.leftMargin: 7
                                spacing: 5
                                Rectangle {
                                    width: 18; height: 16; radius: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: themeCard.themeData.accent }
                                        GradientStop { position: 1.0; color: themeCard.themeData.accent2 }
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: "智"
                                        color: themeCard.themeData.badgeText
                                        font.pixelSize: 10
                                        font.bold: true
                                    }
                                }
                                Rectangle {
                                    radius: 5
                                    color: themeCard.themeData.selTop
                                    border.width: 1
                                    border.color: page.translucent(themeCard.themeData.accent, 0.45)
                                    width: miniWord.implicitWidth + 10
                                    height: 22
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text {
                                        id: miniWord
                                        anchors.centerIn: parent
                                        text: "1 你好"
                                        color: themeCard.themeData.text
                                        font.pixelSize: 11
                                        font.bold: true
                                    }
                                }
                            }

                            Text {
                                visible: themeCard.themeData.motif.length > 0 && themeCard.themeData.mascot.length === 0
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: themeCard.themeData.motif
                                color: themeCard.themeData.accent
                                opacity: 0.30
                                font.pixelSize: themeCard.themeData.id === "matcha" ? 11 : 20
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
                        onClicked: {
                            page.saveField("theme", themeCard.themeData.id)
                            page.replayPreviewPop()
                        }
                    }
                }
            }
        }
    }

    SectionCard {
        title: "布局、动效与参数微调"

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 16
            rowSpacing: 12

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
                Layout.fillWidth: true
                spacing: 6
                Text { text: "候选动效"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                SegmentedControl {
                    Layout.fillWidth: true
                    model: ["灵动弹出", "轻柔渐显", "关闭"]
                    currentIndex: page.selectedAnimation === "soft" ? 1 : (page.selectedAnimation === "off" ? 2 : 0)
                    onActivated: function(idx) {
                        const val = idx === 1 ? "soft" : (idx === 2 ? "off" : "pop")
                        page.saveField("animation_style", val)
                        if (val !== "off") page.replayPreviewPop()
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 16
            rowSpacing: 8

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
