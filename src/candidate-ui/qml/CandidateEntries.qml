import QtQuick 2.15

Flickable {
    id: root
    required property color accentColor
    required property color mutedColor
    required property color candidateColor
    required property color selectedColor
    readonly property real preferredHeight: candidateFlow.implicitHeight
    readonly property int candidateRowHeight: Math.max(30, controller.fontSize + 9)
    readonly property int selectedIndex: controller.selected
    readonly property string pageKey: controller.actionToken || controller.pageIndicator + " " + controller.preedit

    function highlight(opacity) {
        return Qt.rgba(accentColor.r, accentColor.g, accentColor.b, opacity)
    }

    function revealSelectedCandidate() {
        candidateFlow.forceLayout()
        const item = entries.itemAt(selectedIndex)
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
        function onCandidatesChanged() { Qt.callLater(root.revealSelectedCandidate) }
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

    Flow {
        id: candidateFlow
        width: root.width
        spacing: 6

        Repeater {
            id: entries
            model: controller.candidates

            delegate: Rectangle {
                id: entry
                readonly property bool voice: controller.voiceActive
                readonly property bool selected: !voice && index === controller.selected
                readonly property bool fullWidth: voice || controller.vertical
                readonly property int padding: 8
                width: fullWidth ? candidateFlow.width : Math.min(candidateFlow.width, implicitWidth)
                implicitWidth: 2 * padding + numberLabel.implicitWidth + 6 + candidateLabel.implicitWidth
                               + (inlineHint.visible ? inlineHint.implicitWidth + 6 : 0)
                height: Math.max(root.candidateRowHeight, labels.implicitHeight + 8)
                radius: 6
                color: selected || pointer.containsMouse
                       ? root.highlight(selected ? 0.22 : 0.11)
                       : "transparent"
                Behavior on color { ColorAnimation { duration: 70 } }

                Column {
                    id: labels
                    width: Math.max(0, entry.width - 2 * entry.padding)
                    anchors.centerIn: parent
                    spacing: 3

                    Row {
                        id: candidateLine
                        width: parent.width
                        spacing: 6

                        Text {
                            id: numberLabel
                            visible: !entry.voice
                            text: modelData.number
                            color: root.mutedColor
                            font.pixelSize: Math.max(11, controller.fontSize - 2)
                        }

                        Text {
                            id: candidateLabel
                            width: Math.max(0, candidateLine.width
                                           - (numberLabel.visible ? numberLabel.width + candidateLine.spacing : 0)
                                           - (inlineHint.visible ? inlineHint.width + candidateLine.spacing : 0))
                            text: modelData.text
                            color: entry.selected ? root.selectedColor : root.candidateColor
                            font.pixelSize: controller.fontSize + 1
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: entry.voice ? 8 : 2
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            id: inlineHint
                            visible: !entry.voice && inlineHintText.text.length > 0
                            width: Math.min(implicitWidth, Math.floor(candidateLine.width * 0.42))
                            implicitWidth: inlineHintText.implicitWidth + 10
                            implicitHeight: Math.max(18, inlineHintText.implicitHeight + 4)
                            anchors.verticalCenter: candidateLabel.verticalCenter
                            radius: 4
                            color: root.highlight(entry.selected ? 0.24 : 0.12)

                            Text {
                                id: inlineHintText
                                anchors.centerIn: parent
                                width: Math.max(0, parent.width - 8)
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData.annotation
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
                        text: modelData.annotation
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
