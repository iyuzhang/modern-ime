import QtQuick 2.15
import "CandidateLabels.js" as CandidateLabels

Flickable {
    id: root
    required property color accentColor
    required property color accent2Color
    required property color selTopColor
    required property color selBottomColor
    required property color mutedColor
    required property color preeditColor
    required property color candidateColor
    required property color selectedColor
    required property color badgeTextColor
    required property bool isDarkTheme
    required property string animationStyle

    readonly property real preferredHeight: candidateFlow.implicitHeight
    readonly property int candidateRowHeight: Math.max(32, controller.fontSize + 11)
    readonly property int selectedIndex: controller.selected
    readonly property string pageKey: controller.actionToken || controller.pageIndicator + " " + controller.preedit
    readonly property bool popMode: animationStyle === "pop"
    readonly property bool motionEnabled: animationStyle !== "off"
    property Item activeCandidateItem: null
    property bool movingSelection: false

    function playEntrance() {
        if (!motionEnabled || controller.voiceActive) return
        for (let index = 0; index < entries.count; ++index) {
            const item = entries.itemAt(index)
            if (item) item.playEntrance()
        }
    }

    function highlight(opacity) {
        return Qt.rgba(accentColor.r, accentColor.g, accentColor.b, opacity)
    }

    function syncActivePill() {
        candidateFlow.forceLayout()
        const next = (!controller.voiceActive && selectedIndex >= 0 && selectedIndex < entries.count)
                     ? entries.itemAt(selectedIndex) : null
        if (next === activeCandidateItem) return
        movingSelection = activeCandidateItem !== null && next !== null
        activeCandidateItem = next
    }

    function revealSelectedCandidate() {
        syncActivePill()
        const item = activeCandidateItem
        if (!item || root.height <= 0)
            return
        const top = item.y
        const bottom = top + item.height - root.height
        const scrollRange = Math.max(0, root.contentHeight - root.height)
        const target = Math.min(top, Math.max(bottom, root.contentY))
        root.contentY = Math.max(0, Math.min(target, scrollRange))
    }

    Connections {
        target: controller
        function onCandidatesChanged() {
            root.activeCandidateItem = null
            if (controller.voiceActive) root.contentY = 0
            Qt.callLater(root.revealSelectedCandidate)
        }
    }

    clip: true
    contentWidth: width
    contentHeight: preferredHeight
    flickableDirection: Flickable.VerticalFlick
    boundsBehavior: Flickable.StopAtBounds
    onHeightChanged: Qt.callLater(root.revealSelectedCandidate)
    onWidthChanged: Qt.callLater(root.revealSelectedCandidate)
    onPageKeyChanged: Qt.callLater(root.revealSelectedCandidate)
    onSelectedIndexChanged: Qt.callLater(root.revealSelectedCandidate)

    Item {
        id: flowContainer
        width: root.width
        height: candidateFlow.implicitHeight

        // Liquid spring-animated selection capsule gliding behind the active candidate.
        Rectangle {
            id: selectionPill
            visible: root.activeCandidateItem !== null && !controller.voiceActive
            readonly property bool glide: root.motionEnabled && visible && root.movingSelection
            z: 0
            x: root.activeCandidateItem ? root.activeCandidateItem.x : 0
            y: root.activeCandidateItem ? root.activeCandidateItem.y : 0
            width: root.activeCandidateItem ? root.activeCandidateItem.width : 0
            height: root.activeCandidateItem ? root.activeCandidateItem.height : 0
            radius: 9
            border.width: 1
            border.color: root.highlight(root.isDarkTheme ? 0.58 : 0.48)
            gradient: Gradient {
                GradientStop { position: 0.0; color: root.selTopColor }
                GradientStop { position: 1.0; color: root.selBottomColor }
            }

            Behavior on x {
                enabled: selectionPill.glide
                NumberAnimation {
                    duration: root.popMode ? 150 : 95
                    easing.type: root.popMode ? Easing.OutBack : Easing.OutCubic
                    easing.overshoot: 1.1
                }
            }
            Behavior on y {
                enabled: selectionPill.glide
                NumberAnimation {
                    duration: root.popMode ? 150 : 95
                    easing.type: root.popMode ? Easing.OutBack : Easing.OutCubic
                    easing.overshoot: 1.1
                }
            }
            Behavior on width {
                enabled: selectionPill.glide
                NumberAnimation {
                    duration: root.popMode ? 150 : 95
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on height {
                enabled: selectionPill.glide
                NumberAnimation {
                    duration: root.popMode ? 150 : 95
                    easing.type: Easing.OutCubic
                }
            }

            // Inner top specular gloss line inset cleanly inside the pill's corner radius.
            Rectangle {
                anchors.top: parent.top
                anchors.topMargin: 1
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                height: 1
                radius: 0.5
                color: root.isDarkTheme ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.72)
            }

            // Glowing left accent indicator bar.
            Rectangle {
                anchors.left: parent.left
                anchors.leftMargin: 3
                anchors.verticalCenter: parent.verticalCenter
                width: 3
                height: Math.max(12, parent.height - 14)
                radius: 1.5
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.accentColor }
                    GradientStop { position: 1.0; color: root.accent2Color }
                }
            }
        }

        Flow {
            id: candidateFlow
            width: flowContainer.width
            spacing: 6
            z: 1

            Repeater {
                id: entries
                model: controller.candidates

                delegate: Rectangle {
                    id: entry
                    readonly property bool voice: controller.voiceActive
                    readonly property string hint: voice ? modelData.annotation : CandidateLabels.annotation(modelData.annotation)
                    readonly property bool selected: !voice && index === controller.selected
                    readonly property bool fullWidth: voice || controller.vertical
                    readonly property int paddingLeft: 10
                    readonly property int paddingRight: 9
                    width: fullWidth ? candidateFlow.width : Math.min(candidateFlow.width, implicitWidth)
                    implicitWidth: paddingLeft + paddingRight
                                   + (numberBadge.visible ? numberBadge.width + 6 : 0)
                                   + Math.ceil(naturalLabel.implicitWidth)
                                   + (inlineHint.visible ? inlineHint.implicitWidth + 6 : 0)
                    height: Math.max(root.candidateRowHeight, labels.implicitHeight + 10)
                    radius: 9
                    Accessible.role: voice ? Accessible.StaticText : Accessible.ListItem
                    Accessible.name: (numberBadge.visible ? modelData.number + " " : "") + modelData.text
                    Accessible.description: entry.hint
                    Accessible.selected: selected
                    color: !selected && pointer.containsMouse
                           ? root.highlight(root.isDarkTheme ? 0.16 : 0.12)
                           : "transparent"
                    Behavior on color { enabled: root.motionEnabled; ColorAnimation { duration: 75 } }

                    // Staggered spring "pop-out" entrance via transforms so layout/contentY stay deterministic.
                    transform: [
                        Scale {
                            id: entryScale
                            origin.x: entry.width * 0.5
                            origin.y: entry.height * 0.5
                            xScale: 1
                            yScale: 1
                        },
                        Translate {
                            id: entryTranslate
                            y: 0
                        }
                    ]

                    function playEntrance() { entryPopAnim.restart() }

                    SequentialAnimation {
                        id: entryPopAnim
                        PauseAnimation { duration: root.popMode ? Math.min(index, 5) * 14 : 0 }
                        ParallelAnimation {
                            NumberAnimation {
                                target: entryScale
                                property: "xScale"
                                from: root.popMode ? 0.84 : 0.96
                                to: 1.0
                                duration: root.popMode ? 170 : 105
                                easing.type: root.popMode ? Easing.OutBack : Easing.OutCubic
                                easing.overshoot: 1.75
                            }
                            NumberAnimation {
                                target: entryScale
                                property: "yScale"
                                from: root.popMode ? 0.82 : 0.95
                                to: 1.0
                                duration: root.popMode ? 170 : 105
                                easing.type: root.popMode ? Easing.OutBack : Easing.OutCubic
                                easing.overshoot: 1.75
                            }
                            NumberAnimation {
                                target: entryTranslate
                                property: "y"
                                from: root.popMode ? 8 : 3
                                to: 0
                                duration: root.popMode ? 150 : 100
                                easing.type: root.popMode ? Easing.OutBack : Easing.OutCubic
                                easing.overshoot: 1.3
                            }
                            NumberAnimation {
                                target: entry
                                property: "opacity"
                                from: 0.12
                                to: 1.0
                                duration: root.popMode ? 105 : 95
                                easing.type: Easing.OutQuad
                            }
                        }
                    }

                    // Measure the complete line including overhanging glyphs such as the y in “key”.
                    // Keep the measurement independent of the width assigned to the wrapping label.
                    Text {
                        id: naturalLabel
                        visible: false
                        font: candidateLabel.font
                        text: candidateLabel.text
                        textFormat: Text.PlainText
                    }

                    TextMetrics {
                        id: hintMetrics
                        font: inlineHintText.font
                        text: entry.hint
                    }

                    Column {
                        id: labels
                        width: Math.max(0, entry.width - entry.paddingLeft - entry.paddingRight)
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: entry.paddingLeft
                        spacing: 3

                        Row {
                            id: candidateLine
                            width: parent.width
                            spacing: 6

                            Rectangle {
                                id: numberBadge
                                visible: !entry.voice && controller.digitHint.length === 0
                                width: Math.max(18, numberLabel.implicitWidth + 8)
                                height: Math.max(18, numberLabel.implicitHeight + 4)
                                radius: 5
                                anchors.verticalCenter: candidateLabel.verticalCenter
                                color: entry.selected ? root.accentColor : root.highlight(root.isDarkTheme ? 0.14 : 0.10)
                                Behavior on color { enabled: root.motionEnabled; ColorAnimation { duration: 100 } }

                                Text {
                                    id: numberLabel
                                    anchors.centerIn: parent
                                    text: modelData.number
                                    color: entry.selected ? root.badgeTextColor : root.preeditColor
                                    font.pixelSize: Math.max(11, controller.fontSize - 3)
                                    font.weight: entry.selected ? Font.Bold : Font.DemiBold
                                }
                            }

                            Text {
                                id: candidateLabel
                                objectName: "candidateText"
                                width: Math.max(0, candidateLine.width
                                               - (numberBadge.visible ? numberBadge.width + candidateLine.spacing : 0)
                                               - (inlineHint.visible ? inlineHint.width + candidateLine.spacing : 0))
                                text: modelData.text
                                color: entry.selected ? root.selectedColor : root.candidateColor
                                font.pixelSize: controller.fontSize + 1
                                font.family: modelData.emoji ? emojiFontFamily : Qt.application.font.family
                                font.weight: entry.selected && !modelData.emoji ? Font.DemiBold : Font.Normal
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                maximumLineCount: controller.reviewing ? undefined : entry.voice ? 8 : 2
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                id: inlineHint
                                visible: !entry.voice && inlineHintText.text.length > 0
                                width: entry.fullWidth
                                       ? Math.min(implicitWidth, Math.floor(candidateLine.width * 0.38))
                                       : Math.min(implicitWidth, Math.max(64, Math.floor(candidateFlow.width * 0.28)))
                                implicitWidth: Math.ceil(hintMetrics.advanceWidth) + 10
                                implicitHeight: Math.max(18, inlineHintText.implicitHeight + 4)
                                anchors.verticalCenter: candidateLabel.verticalCenter
                                radius: 5
                                color: root.highlight(entry.selected ? 0.25 : 0.13)
                                border.width: entry.selected ? 1 : 0
                                border.color: root.highlight(0.35)

                                Text {
                                    id: inlineHintText
                                    objectName: "candidateAnnotation"
                                    anchors.centerIn: parent
                                    width: Math.max(0, parent.width - 8)
                                    horizontalAlignment: Text.AlignHCenter
                                    text: entry.hint
                                    color: entry.selected ? root.selectedColor : root.mutedColor
                                    font.pixelSize: Math.max(10, controller.fontSize - 3)
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        Text {
                            visible: entry.voice && text.length > 0
                            width: parent.width
                            text: entry.hint
                            color: root.mutedColor
                            font.pixelSize: Math.max(11, controller.fontSize - 3)
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }

                    MouseArea {
                        id: pointer
                        property string pressedToken
                        anchors.fill: parent
                        enabled: controller.actionToken.length > 0
                        hoverEnabled: enabled
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onPressed: pressedToken = controller.actionToken
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                controller.forgetCandidate(index, pressedToken)
                            } else {
                                controller.selectCandidate(index, pressedToken)
                            }
                        }
                    }
                }
            }
        }
    }
}
