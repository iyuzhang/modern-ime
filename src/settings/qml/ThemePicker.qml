import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "CandidateThemes.js" as CandidateThemes

GridLayout {
    id: picker
    required property string selectedTheme
    required property bool nativePanel
    signal select(string theme)
    Layout.fillWidth: true
    columns: width < 546 ? 2 : (width < 735 ? 3 : 4)
    columnSpacing: 10
    rowSpacing: 8

    Repeater {
        model: CandidateThemes.themes

        delegate: Button {
            id: button
            readonly property var themeData: modelData
            readonly property bool selected: picker.selectedTheme === themeData.id
            readonly property bool applied: picker.nativePanel && classicColors.appliedId === themeData.id
            readonly property string selectionLabel: applied ? qsTr("已应用") : (picker.nativePanel ? qsTr("预览") : qsTr("✓ 已选"))
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            implicitHeight: 80
            padding: 9
            hoverEnabled: true
            text: qsTranslate("CandidateThemes", themeData.name)
            Accessible.role: Accessible.RadioButton
            Accessible.checked: selected
            Accessible.description: qsTranslate("CandidateThemes", themeData.subtitle)
                                    + (selected || applied ? " · " + selectionLabel : "")
            DarkToolTip {
                visible: button.hovered
                text: button.Accessible.description
                delay: 750
            }
            onClicked: if (!selected) picker.select(themeData.id)

            background: Rectangle {
                radius: 10
                color: button.selected ? "#243a61" : (button.hovered ? "#253047" : "#1b2230")
                border.width: button.selected || button.visualFocus ? 2 : 1
                border.color: button.visualFocus ? "#afceff" : (button.selected ? "#729ff4" : (button.hovered ? "#465b80" : "#2e394e"))
                Behavior on color { ColorAnimation { duration: 90 } }
            }

            contentItem: ColumnLayout {
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        text: button.text
                        color: "#f1f6ff"
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: button.selected || button.applied
                        text: button.selectionLabel
                        font.pixelSize: 12
                        color: button.applied ? "#61d7ad" : "#aaceff"
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 6
                    border.color: button.themeData.border
                    gradient: Gradient {
                        GradientStop { position: 0; color: button.themeData.bgTop }
                        GradientStop { position: 1; color: button.themeData.bgBottom }
                    }

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        Rectangle {
                            radius: 5
                            visible: !picker.nativePanel
                            width: 18
                            height: 18
                            anchors.verticalCenter: parent.verticalCenter
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: button.themeData.accent }
                                GradientStop { position: 1; color: button.themeData.accent2 }
                            }
                            Text {
                                anchors.centerIn: parent
                                text: "智"
                                color: button.themeData.badgeText
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                        Rectangle {
                            radius: 5
                            color: button.themeData.selTop
                            border.color: picker.nativePanel ? button.themeData.accent : "transparent"
                            width: miniWord.implicitWidth + 12
                            height: 23
                            Text {
                                id: miniWord
                                anchors.centerIn: parent
                                text: picker.nativePanel ? "1. 可以" : "1 你好"
                                color: button.themeData.selected
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                        Text {
                            visible: picker.nativePanel
                            anchors.verticalCenter: parent.verticalCenter
                            text: "2. 刻意"
                            font.pixelSize: 12
                            color: button.themeData.candidate
                        }
                    }

                    Text {
                        visible: !picker.nativePanel && !!button.themeData.motif && !button.themeData.mascot
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: button.themeData.motif
                        color: button.themeData.accent
                        opacity: 0.6
                        font.pixelSize: button.themeData.id === "matcha" ? 11 : 18
                    }

                    Image {
                        visible: !!button.themeData.mascot
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.bottom: parent.bottom
                        width: 34
                        height: 38
                        source: visible ? "qrc:/themes/" + button.themeData.mascot : ""
                        sourceSize: Qt.size(64, 64)
                        sourceClipRect: button.themeData.id === "starlight" ? Qt.rect(15, 4, 33, 56) : Qt.rect(0, 0, 0, 0)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                    }
                }
            }
        }
    }
}
