import QtQuick 2.15
import QtQuick.Layouts 1.15
import "CandidateThemes.js" as CandidateThemes

SectionCard {
    id: preview
    required property var config
    required property var themeData
    required property int heightLimit
    readonly property bool vertical: config.layout === "vertical"
    readonly property bool illustrated: !!themeData.mascot
    readonly property var words: CandidateThemes.previewWords(config.candidate_count)

    title: qsTr("经典界面预览 · %1").arg(qsTranslate("CandidateThemes", themeData.name))
    subtitle: qsTr("实际字体和间距取决于 Fcitx 和应用。")

    Rectangle {
        id: stage
        Layout.fillWidth: true
        implicitHeight: Math.ceil(panel.height * panel.scale) + 24
        radius: 10
        color: "#0c111b"
        border.color: "#2d394e"
        clip: true

        Rectangle {
            id: panel
            anchors.centerIn: parent
            width: Math.max(composition.implicitWidth + 18, row.width) + 12 + (preview.illustrated ? 56 : 0)
            height: 12 + 31 + row.height
            scale: Math.max(0, Math.min(1, (stage.width - 24) / width, preview.heightLimit / height))
            radius: 10
            border.color: preview.themeData.border
            gradient: Gradient {
                GradientStop { position: 0; color: preview.themeData.bgTop }
                GradientStop { position: 1; color: preview.themeData.bgBottom }
            }

            Text {
                id: composition
                x: 15
                y: 6
                height: 31
                verticalAlignment: Text.AlignVCenter
                text: "[" + qsTr("智能") + "] " + (preview.config.show_segmented_preedit === false ? "keyi" : "ke yi")
                color: preview.themeData.candidate
                font.pixelSize: 14

                Rectangle {
                    width: 1
                    height: 19
                    anchors.left: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    color: parent.color
                }
            }

            Item {
                id: row
                x: 6
                y: 37
                width: choices.implicitWidth + (preview.vertical ? 0 : paging.width)
                height: choices.implicitHeight

                Grid {
                    id: choices
                    columns: preview.vertical ? 1 : preview.words.length
                    Repeater {
                        model: preview.words
                        delegate: Rectangle {
                            width: preview.vertical ? 138 : Math.ceil(label.implicitWidth) + 16
                            height: 32
                            color: index === 0 ? preview.themeData.selTop : "transparent"
                            border.color: index === 0 ? preview.themeData.accent : "transparent"
                            radius: 6
                            Text {
                                id: label
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: (index + 1) + ". " + modelData
                                color: index === 0 ? preview.themeData.selected : preview.themeData.candidate
                                font.pixelSize: 14
                            }
                        }
                    }
                }
                Row {
                    id: paging
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    Repeater {
                        model: ["‹", "›"]
                        delegate: Text {
                            width: 24
                            height: 32
                            text: modelData
                            font.pixelSize: 23
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            color: preview.themeData.accent
                            opacity: index === 0 ? 0.4 : 1
                        }
                    }
                }
            }

            Image {
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: 3
                width: 56
                height: 56
                source: preview.illustrated ? "qrc:/themes/" + preview.themeData.mascot : ""
                sourceSize: Qt.size(56, 56)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }
        }
    }
}
