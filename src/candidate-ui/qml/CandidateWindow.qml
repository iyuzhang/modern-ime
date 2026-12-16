import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: root
    width: controller.windowWidth
    height: Math.min(controller.windowHeightLimit, preferredHeight)
    readonly property real preferredHeight: mascotTopInset + 26 + header.height
                                            + (candidateViewport.preferredHeight > 0 ? 11 + candidateViewport.preferredHeight : 0)

    readonly property bool popAnimation: controller.animationStyle === "pop"
    readonly property bool softAnimation: controller.animationStyle === "soft"
    readonly property bool motionEnabled: controller.animationStyle !== "off"

    function mascotSourceFor(theme) {
        if (theme === "starlight") return "qrc:/themes/anime-mascot.png"
        if (theme === "moon-rabbit") return "qrc:/themes/lunar-rabbit-mascot.png"
        if (theme === "mint-cat") return "qrc:/themes/mint-cat-mascot.png"
        if (theme === "berry-bear") return "qrc:/themes/strawberry-bear-mascot.png"
        return ""
    }
    function usesClassicSway(theme) {
        return theme === "starlight" || theme === "moon-rabbit" || theme === "berry-bear"
    }
    readonly property string mascotSource: mascotSourceFor(controller.theme)
    readonly property rect mascotClipRect: controller.theme === "starlight"
                                             ? Qt.rect(300, 70, 650, 1100)
                                             : Qt.rect(0, 0, 1254, 1254)
    readonly property bool showMascot: mascotSource.length > 0
    readonly property real mascotAspectRatio: controller.theme === "starlight" ? 650 / 1100 : 1
    readonly property int mascotTopInset: showMascot ? 66 : 0

    function paletteFor(theme) {
        const palettes = {
            midnight: {
                bgTop: "#1d2434", bgBottom: "#121722", border: "#4d6386",
                accent: "#6ea8ff", accent2: "#a78bfa",
                selTop: "#2b4269", selBottom: "#203252",
                preedit: "#c9d6ea", muted: "#8da0bd", candidate: "#dde6f5", selected: "#ffffff", badgeText: "#0b1220",
                isDark: true
            },
            aurora: {
                bgTop: "#0f2c2f", bgBottom: "#0a1c24", border: "#3d8ba8",
                accent: "#4ef0c0", accent2: "#52a9ff",
                selTop: "#17484f", selBottom: "#123742",
                preedit: "#c7f2e7", muted: "#86b7ae", candidate: "#e0faf2", selected: "#ffffff", badgeText: "#06201c",
                isDark: true
            },
            cloud: {
                bgTop: "#ffffff", bgBottom: "#eef4fb", border: "#bccbe0",
                accent: "#2563eb", accent2: "#0ea5e9",
                selTop: "#dbeafe", selBottom: "#cbe3ff",
                preedit: "#475569", muted: "#64748b", candidate: "#1e293b", selected: "#0f172a", badgeText: "#ffffff",
                isDark: false
            },
            ink: {
                bgTop: "#2c2421", bgBottom: "#1d1715", border: "#7d604e",
                accent: "#e3b36e", accent2: "#d47f57",
                selTop: "#49372c", selBottom: "#3a2b22",
                preedit: "#e7cdb0", muted: "#b59b84", candidate: "#f0e1cf", selected: "#fff9ef", badgeText: "#1f1612",
                isDark: true
            },
            "cyber-neon": {
                bgTop: "#121329", bgBottom: "#090a18", border: "#43d6f5",
                accent: "#38f2ff", accent2: "#ff4fd8",
                selTop: "#231e4d", selBottom: "#182c4a",
                preedit: "#c4efff", muted: "#8c99c4", candidate: "#e6f4ff", selected: "#ffffff", badgeText: "#090c1a",
                isDark: true
            },
            "sunset-glow": {
                bgTop: "#2a182d", bgBottom: "#1a1021", border: "#c76b8f",
                accent: "#ff9a62", accent2: "#ff5e8e",
                selTop: "#522543", selBottom: "#3e1d36",
                preedit: "#fbd4cc", muted: "#be92a4", candidate: "#fcebe7", selected: "#ffffff", badgeText: "#240e19",
                isDark: true
            },
            "obsidian-gold": {
                bgTop: "#1a181c", bgBottom: "#0f0e11", border: "#9c7c40",
                accent: "#f3c969", accent2: "#d99b38",
                selTop: "#362c1c", selBottom: "#261f14",
                preedit: "#eadab8", muted: "#a6977d", candidate: "#f4ebd7", selected: "#fffaf0", badgeText: "#17130d",
                isDark: true
            },
            "crystal-sky": {
                bgTop: "#f7fcff", bgBottom: "#e3f2ff", border: "#90c8f5",
                accent: "#2563eb", accent2: "#06b6d4",
                selTop: "#d2ecff", selBottom: "#bce1ff",
                preedit: "#3b6587", muted: "#688eae", candidate: "#173c5c", selected: "#0c2d4a", badgeText: "#ffffff",
                isDark: false
            },
            starlight: {
                bgTop: "#fffaf8", bgBottom: "#ffeef3", border: "#eb9eb6",
                accent: "#d94f78", accent2: "#f59e6c",
                selTop: "#ffdbe7", selBottom: "#ffc8da",
                preedit: "#764d5e", muted: "#ad788b", candidate: "#472c38", selected: "#8f1943", badgeText: "#ffffff",
                isDark: false
            },
            sakura: {
                bgTop: "#fff9fb", bgBottom: "#ffebf2", border: "#f0acc3",
                accent: "#e05382", accent2: "#f48fb1",
                selTop: "#ffd9e6", selBottom: "#ffc7db",
                preedit: "#995770", muted: "#b8748d", candidate: "#542c3d", selected: "#b82d5b", badgeText: "#ffffff",
                isDark: false
            },
            matcha: {
                bgTop: "#f9fcf5", bgBottom: "#e9f5dd", border: "#a5cc7f",
                accent: "#4d8a4b", accent2: "#7cb342",
                selTop: "#d6ecc2", selBottom: "#c5e2ab",
                preedit: "#587552", muted: "#7e9e77", candidate: "#26492e", selected: "#1e592d", badgeText: "#ffffff",
                isDark: false
            },
            lavender: {
                bgTop: "#fbf9ff", bgBottom: "#efe8ff", border: "#bfa9f2",
                accent: "#7c5ce0", accent2: "#b076f5",
                selTop: "#e2d4ff", selBottom: "#d4c1ff",
                preedit: "#6a5c96", muted: "#8f80b8", candidate: "#342961", selected: "#5232a8", badgeText: "#ffffff",
                isDark: false
            },
            "peach-soda": {
                bgTop: "#f5fcff", bgBottom: "#e1f6ff", border: "#8cd0e8",
                accent: "#1d8fc2", accent2: "#ff8c7a",
                selTop: "#cbeeff", selBottom: "#b8e4fc",
                preedit: "#467085", muted: "#6f9db3", candidate: "#21495c", selected: "#0c5c85", badgeText: "#ffffff",
                isDark: false
            },
            "moon-rabbit": {
                bgTop: "#fcfaff", bgBottom: "#efe8ff", border: "#cdb5f2",
                accent: "#7e5dc4", accent2: "#b68cf0",
                selTop: "#e3d6fc", selBottom: "#d5c4fa",
                preedit: "#6c5987", muted: "#9685b0", candidate: "#382d54", selected: "#4f368f", badgeText: "#ffffff",
                isDark: false
            },
            "mint-cat": {
                bgTop: "#f5fff8", bgBottom: "#e0f7ea", border: "#8ad4ab",
                accent: "#2e9664", accent2: "#4bc296",
                selTop: "#c4f0d8", selBottom: "#ade8c8",
                preedit: "#3f6e56", muted: "#66997d", candidate: "#1c4a35", selected: "#125c39", badgeText: "#ffffff",
                isDark: false
            },
            "berry-bear": {
                bgTop: "#fffaf7", bgBottom: "#ffece3", border: "#f0b097",
                accent: "#d96543", accent2: "#f08c67",
                selTop: "#ffdad0", selBottom: "#ffc8b8",
                preedit: "#8c5b4c", muted: "#b88172", candidate: "#57322a", selected: "#a63829", badgeText: "#ffffff",
                isDark: false
            }
        }
        return palettes[theme] || palettes.midnight
    }
    function motifFor(theme) {
        if (theme === "sakura") return "✿"
        if (theme === "matcha") return "● ● ●"
        if (theme === "lavender") return "✦"
        if (theme === "peach-soda") return "♡"
        if (theme === "cyber-neon") return "⚡"
        if (theme === "sunset-glow") return "◐"
        if (theme === "obsidian-gold") return "◆"
        if (theme === "crystal-sky") return "◇"
        return ""
    }
    function translucent(color, opacity) {
        const source = Qt.color(color)
        return Qt.rgba(source.r, source.g, source.b, opacity)
    }

    readonly property var palette: paletteFor(controller.theme)
    readonly property string motif: motifFor(controller.theme)
    readonly property real baseOpacity: Math.max(0.65, Math.min(1.0, controller.backgroundOpacity / 100))
    readonly property real bottomOpacity: Math.min(1.0, baseOpacity + (palette.isDark ? 0.05 : 0.09))
    readonly property color bgTopColor: palette.bgTop
    readonly property color bgBottomColor: palette.bgBottom
    readonly property color borderColor: palette.border
    readonly property color accentColor: palette.accent
    readonly property color accent2Color: palette.accent2
    readonly property color selTopColor: palette.selTop
    readonly property color selBottomColor: palette.selBottom
    readonly property color preeditColor: palette.preedit
    readonly property color mutedColor: palette.muted
    readonly property color candidateColor: palette.candidate
    readonly property color selectedColor: palette.selected
    readonly property color badgeTextColor: palette.badgeText
    readonly property bool isDarkTheme: palette.isDark

    function triggerPopIn() {
        if (!motionEnabled) {
            cardScale.xScale = 1
            cardScale.yScale = 1
            cardTranslate.y = 0
            candidateSurface.opacity = 1
            return
        }
        popupEnterAnim.restart()
    }

    function triggerKeyPulse() {
        if (!motionEnabled) return
        accentBarPulse.restart()
        if (popAnimation) {
            preeditPopAnim.restart()
            if (root.showMascot && !mascot.listening) mascotHopAnim.restart()
        }
    }

    Connections {
        target: controller
        function onChanged() {
            if (controller.visible && !root._wasVisible) {
                root.triggerPopIn()
            }
            root._wasVisible = controller.visible
            if (controller.displayPreedit !== root._lastPreedit) {
                root._lastPreedit = controller.displayPreedit
                if (controller.visible && root._lastPreedit.length > 0) {
                    root.triggerKeyPulse()
                }
            }
        }
    }
    property bool _wasVisible: false
    property string _lastPreedit: ""

    Rectangle {
        id: candidateSurface
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.max(1, root.height - root.mascotTopInset)
        clip: true
        radius: controller.cornerRadius
        border.width: 1
        border.color: root.translucent(root.borderColor, root.isDarkTheme ? 0.85 : 0.92)
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.translucent(root.bgTopColor, root.baseOpacity) }
            GradientStop { position: 1.0; color: root.translucent(root.bgBottomColor, root.bottomOpacity) }
        }
        transform: [
            Scale {
                id: cardScale
                origin.x: candidateSurface.width * 0.25
                origin.y: 0
                xScale: 1
                yScale: 1
            },
            Translate {
                id: cardTranslate
                y: 0
            }
        ]

        ParallelAnimation {
            id: popupEnterAnim
            NumberAnimation {
                target: cardScale
                property: "xScale"
                from: root.popAnimation ? 0.91 : 0.97
                to: 1.0
                duration: root.popAnimation ? 175 : 120
                easing.type: root.popAnimation ? Easing.OutBack : Easing.OutCubic
                easing.overshoot: 1.45
            }
            NumberAnimation {
                target: cardScale
                property: "yScale"
                from: root.popAnimation ? 0.88 : 0.96
                to: 1.0
                duration: root.popAnimation ? 175 : 120
                easing.type: root.popAnimation ? Easing.OutBack : Easing.OutCubic
                easing.overshoot: 1.55
            }
            NumberAnimation {
                target: cardTranslate
                property: "y"
                from: root.popAnimation ? 10 : 4
                to: 0
                duration: root.popAnimation ? 165 : 115
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: candidateSurface
                property: "opacity"
                from: 0.0
                to: 1.0
                duration: root.popAnimation ? 115 : 100
                easing.type: Easing.OutQuad
            }
        }

        // Subtle atmospheric diagonal sheen strictly aligned to the card's rounded corners.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, controller.cornerRadius - 1)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: root.translucent(root.accentColor, root.isDarkTheme ? 0.10 : 0.08) }
                GradientStop { position: 0.45; color: "transparent" }
                GradientStop { position: 1.0; color: root.translucent(root.accent2Color, root.isDarkTheme ? 0.09 : 0.07) }
            }
            z: 0
        }

        // Specular 1px inner glass bevel rim.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, controller.cornerRadius - 1)
            color: "transparent"
            border.width: 1
            border.color: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(1, 1, 1, 0.78)
            z: 2
        }

        // Luminous gradient accent strip along the top edge.
        Rectangle {
            id: topAccentBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Math.max(10, Math.round(controller.cornerRadius * 0.7))
            anchors.rightMargin: Math.max(10, Math.round(controller.cornerRadius * 0.7))
            height: 2.5
            radius: 1.5
            opacity: 0.86
            z: 3
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: root.translucent(root.accentColor, 0.25) }
                GradientStop { position: 0.35; color: root.accentColor }
                GradientStop { position: 0.68; color: root.accent2Color }
                GradientStop { position: 1.0; color: root.translucent(root.accent2Color, 0.25) }
            }
            SequentialAnimation {
                id: accentBarPulse
                NumberAnimation { target: topAccentBar; property: "opacity"; to: 1.0; duration: 60 }
                NumberAnimation { target: topAccentBar; property: "opacity"; to: 0.86; duration: 180; easing.type: Easing.OutQuad }
            }
        }

        WheelHandler {
            enabled: controller.actionToken.length > 0 && (controller.previousPageAvailable || controller.nextPageAvailable)
            onWheel: function(event) {
                if (event.angleDelta.y < 0 && controller.nextPageAvailable) {
                    controller.changePage(true, controller.actionToken)
                    event.accepted = true
                } else if (event.angleDelta.y > 0 && controller.previousPageAvailable) {
                    controller.changePage(false, controller.actionToken)
                    event.accepted = true
                }
            }
        }

        Text {
            id: motifLabel
            visible: root.motif.length > 0
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: root.motif
            color: root.translucent(root.accentColor, root.isDarkTheme ? 0.16 : 0.14)
            font.pixelSize: controller.theme === "matcha" ? 14 : 34
            font.bold: true
            z: 0

            SequentialAnimation {
                running: motifLabel.visible && root.motionEnabled && controller.visible
                loops: Animation.Infinite
                NumberAnimation { target: motifLabel; property: "opacity"; from: 0.75; to: 1.0; duration: 1500; easing.type: Easing.InOutSine }
                NumberAnimation { target: motifLabel; property: "opacity"; from: 1.0; to: 0.75; duration: 1500; easing.type: Easing.InOutSine }
            }
        }

        Item {
            id: contents
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.topMargin: 12
            anchors.bottomMargin: 12
            anchors.rightMargin: root.showMascot ? mascotSlot.width + 8 : 12
            z: 1

            RowLayout {
                id: header
                width: parent.width
                height: Math.max(26, implicitHeight)
                spacing: 8

                Rectangle {
                    id: modePill
                    radius: 7
                    implicitWidth: modeRow.implicitWidth + 14
                    implicitHeight: Math.max(23, modeRow.implicitHeight + 5)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: root.accentColor }
                        GradientStop { position: 1.0; color: root.accent2Color }
                    }

                    Row {
                        id: modeRow
                        anchors.centerIn: parent
                        spacing: 5

                        // Animated equalizer bars while voice is actively listening.
                        Row {
                            visible: controller.mode.indexOf("聆听") !== -1
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Repeater {
                                model: 3
                                delegate: Rectangle {
                                    id: eqBar
                                    width: 2.5
                                    height: 6
                                    radius: 1.5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: root.badgeTextColor
                                    SequentialAnimation on height {
                                        running: controller.visible && controller.mode.indexOf("聆听") !== -1
                                        loops: Animation.Infinite
                                        PauseAnimation { duration: index * 110 }
                                        NumberAnimation { to: 12; duration: 240; easing.type: Easing.InOutSine }
                                        NumberAnimation { to: 4; duration: 240; easing.type: Easing.InOutSine }
                                    }
                                }
                            }
                        }

                        Text {
                            id: modeLabel
                            text: controller.mode
                            color: root.badgeTextColor
                            font.pixelSize: Math.max(11, controller.fontSize - 2)
                            font.bold: true
                            textFormat: Text.PlainText
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    implicitHeight: preeditRow.implicitHeight

                    Row {
                        id: preeditRow
                        width: parent.width
                        spacing: 3
                        transform: Scale {
                            id: preeditScale
                            origin.x: 0
                            origin.y: preeditRow.height / 2
                            xScale: 1
                            yScale: 1
                        }

                        Text {
                            id: preeditText
                            width: Math.min(implicitWidth, Math.max(0, preeditRow.width - 8))
                            text: controller.displayPreedit
                            color: root.preeditColor
                            font.pixelSize: Math.max(12, controller.fontSize - 1)
                            font.weight: Font.Medium
                            elide: Text.ElideLeft
                            textFormat: Text.PlainText
                        }

                        // Subtle live caret indicator when composing.
                        Rectangle {
                            visible: controller.displayPreedit.length > 0 && !controller.voiceActive
                            width: 2
                            height: Math.max(12, controller.fontSize - 2)
                            radius: 1
                            anchors.verticalCenter: preeditText.verticalCenter
                            color: root.accentColor
                            SequentialAnimation on opacity {
                                running: visible && controller.visible
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.25; duration: 480; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 0.95; duration: 480; easing.type: Easing.InOutSine }
                            }
                        }
                    }

                    SequentialAnimation {
                        id: preeditPopAnim
                        NumberAnimation { target: preeditScale; property: "xScale"; from: 0.96; to: 1.02; duration: 60; easing.type: Easing.OutQuad }
                        NumberAnimation { target: preeditScale; property: "xScale"; to: 1.0; duration: 90; easing.type: Easing.OutBack }
                    }
                }

                Row {
                    spacing: 4
                    visible: controller.pageIndicator.length > 0

                    PageButton {
                        text: "‹"
                        Accessible.name: "上一页"
                        enabled: controller.previousPageAvailable
                        onClicked: controller.changePage(false, pressedToken)
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: controller.pageIndicator
                        color: root.mutedColor
                        font.pixelSize: Math.max(11, controller.fontSize - 3)
                        font.weight: Font.Medium
                    }

                    PageButton {
                        text: "›"
                        Accessible.name: "下一页"
                        enabled: controller.nextPageAvailable
                        onClicked: controller.changePage(true, pressedToken)
                    }
                }
            }

            // Hairline separator between preedit header and candidates.
            Rectangle {
                id: headerDivider
                visible: candidateViewport.preferredHeight > 0
                anchors.top: header.bottom
                anchors.topMargin: 5
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: root.translucent(root.accentColor, 0.22) }
                    GradientStop { position: 0.6; color: root.translucent(root.borderColor, 0.28) }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }

            CandidateEntries {
                id: candidateViewport
                objectName: "candidateEntries"
                anchors.top: headerDivider.bottom
                anchors.topMargin: 5
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                accentColor: root.accentColor
                accent2Color: root.accent2Color
                selTopColor: root.selTopColor
                selBottomColor: root.selBottomColor
                mutedColor: root.mutedColor
                candidateColor: root.candidateColor
                selectedColor: root.selectedColor
                badgeTextColor: root.badgeTextColor
                isDarkTheme: root.isDarkTheme
                animationStyle: controller.animationStyle
            }
        }
    }

    component PageButton: ToolButton {
        property string pressedToken
        width: 28
        height: 26
        focusPolicy: Qt.NoFocus
        font.pixelSize: 20
        onPressed: pressedToken = controller.actionToken
        contentItem: Text {
            text: parent.text
            font: parent.font
            color: parent.enabled ? root.accentColor : root.mutedColor
            opacity: parent.enabled ? 1 : 0.42
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: parent.down || parent.hovered ? root.translucent(root.accentColor, 0.20) : "transparent"
        }
    }

    Item {
        id: mascotSlot
        visible: root.showMascot
        width: Math.min(112, root.width / 3)
        height: parent.height
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        z: 3

        Image {
            id: mascot
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: height * root.mascotAspectRatio
            height: Math.max(0, Math.min(parent.height - 4, 126))
            source: root.mascotSource
            sourceClipRect: root.mascotClipRect
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
            transformOrigin: Item.Bottom
            property real idleOffsetX: 0
            property real idleOffsetY: 0
            property real typingHopY: 0
            property real typingScale: 1
            property string animationTheme: controller.theme
            property bool listening: controller.mode.indexOf("聆听") !== -1
            property bool idle: mascot.visible && !mascot.listening
            transform: [
                Scale {
                    origin.x: mascot.width / 2
                    origin.y: mascot.height
                    xScale: mascot.typingScale
                    yScale: mascot.typingScale
                },
                Translate { x: mascot.idleOffsetX; y: mascot.idleOffsetY + mascot.typingHopY }
            ]

            ParallelAnimation {
                id: mascotHopAnim
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "typingHopY"; to: -6; duration: 75; easing.type: Easing.OutQuad }
                    NumberAnimation { target: mascot; property: "typingHopY"; to: 0; duration: 155; easing.type: Easing.OutBack; easing.overshoot: 1.8 }
                }
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "typingScale"; to: 1.055; duration: 75; easing.type: Easing.OutQuad }
                    NumberAnimation { target: mascot; property: "typingScale"; to: 1.0; duration: 155; easing.type: Easing.OutBack }
                }
            }

            ParallelAnimation {
                running: mascot.idle && root.motionEnabled && root.usesClassicSway(mascot.animationTheme)
                loops: Animation.Infinite
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "idleOffsetY"; from: 0; to: -4; duration: 1200; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mascot; property: "idleOffsetY"; from: -4; to: 0; duration: 1200; easing.type: Easing.InOutSine }
                }
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "rotation"; from: -2; to: 2; duration: 1600; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mascot; property: "rotation"; from: 2; to: -2; duration: 1600; easing.type: Easing.InOutSine }
                }
            }

            ParallelAnimation {
                running: mascot.idle && root.motionEnabled && mascot.animationTheme === "mint-cat"
                loops: Animation.Infinite
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "idleOffsetX"; from: 0; to: -4; duration: 520; easing.type: Easing.InOutSine }
                    PauseAnimation { duration: 260 }
                    NumberAnimation { target: mascot; property: "idleOffsetX"; from: -4; to: 3; duration: 650; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mascot; property: "idleOffsetX"; from: 3; to: 0; duration: 420; easing.type: Easing.InOutSine }
                    PauseAnimation { duration: 520 }
                }
                SequentialAnimation {
                    NumberAnimation { target: mascot; property: "rotation"; from: 0; to: -4; duration: 520; easing.type: Easing.InOutSine }
                    PauseAnimation { duration: 260 }
                    NumberAnimation { target: mascot; property: "rotation"; from: -4; to: 3; duration: 650; easing.type: Easing.InOutSine }
                    NumberAnimation { target: mascot; property: "rotation"; from: 3; to: 0; duration: 420; easing.type: Easing.InOutSine }
                    PauseAnimation { duration: 520 }
                }
            }

            SequentialAnimation {
                running: mascot.visible && mascot.listening
                loops: Animation.Infinite
                NumberAnimation { target: mascot; property: "scale"; from: 1; to: 1.06; duration: 680; easing.type: Easing.InOutSine }
                NumberAnimation { target: mascot; property: "scale"; from: 1.06; to: 1; duration: 680; easing.type: Easing.InOutSine }
            }
            function resetIdlePose() {
                idleOffsetX = 0
                idleOffsetY = 0
                typingHopY = 0
                typingScale = 1
                rotation = 0
                scale = 1
            }
            onVisibleChanged: {
                if (!visible) resetIdlePose()
            }
            onAnimationThemeChanged: resetIdlePose()
            onListeningChanged: resetIdlePose()
        }
    }
}
