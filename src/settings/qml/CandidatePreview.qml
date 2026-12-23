import QtQuick 2.15
import QtQuick.Layouts 1.15
import "CandidateThemes.js" as CandidateThemes

SectionCard {
    id: preview
    required property var config
    required property string themeName
    required property int heightLimit
    property bool mixedSample: false

    title: themeName
    subtitle: qsTr("%1 · %2 px · 圆角 %3 px · 不透明度 %4%")
              .arg(stage.vertical ? qsTr("纵向") : qsTr("横向")).arg(stage.fontSize)
              .arg(stage.cornerRadius).arg(stage.backgroundOpacity)
              + (stage.previewScale < 0.995 ? qsTr(" · 预览缩放 %1%").arg(Math.round(stage.previewScale * 100)) : "")

    headerRight: [
        DarkButton {
            text: preview.mixedSample ? qsTr("看拼音示例") : qsTr("看混输示例")
            variant: "ghost"
            onClicked: {
                preview.mixedSample = !preview.mixedSample
                stage.pulse()
            }
        },
        DarkButton {
            text: stage.animationStyle === "off" ? qsTr("切换高亮") : qsTr("预览动效")
            onClicked: stage.cycle()
        }
    ]

    CandidateStage {
        id: stage
        config: preview.config
        heightLimit: preview.heightLimit
        spelling: preview.mixedSample ? "git" : (config.show_segmented_preedit === false ? "keyi" : "ke yi")
        candidates: {
            const count = preview.config.candidate_count || 7
            const words = preview.mixedSample ? ["git", "github", "gitlab", "gitignore"].slice(0, count)
                                              : CandidateThemes.previewWords(count)
            const hints = preview.mixedSample ? ["开发词", "英文", "英文", "英文"] : []
            return words.map(function(word, index) {
                return {number: String(index + 1), text: word, annotation: hints[index] || "", emoji: false}
            })
        }
    }
}
