import QtQuick 2.15
import QtQuick.Layouts 1.15

SectionCard {
    id: preview
    required property var config
    required property string themeName
    required property int heightLimit
    property bool mixedSample: false

    title: themeName
    subtitle: qsTr("%1 · %2 px · 圆角 %3 px · 不透明度 %4%")
              .arg(controller.vertical ? qsTr("纵向") : qsTr("横向")).arg(controller.fontSize)
              .arg(controller.cornerRadius).arg(controller.backgroundOpacity)
              + (popup.scale < 0.995 ? qsTr(" · 预览缩放 %1%").arg(Math.round(popup.scale * 100)) : "")

    headerRight: [
        DarkButton {
            text: preview.mixedSample ? qsTr("看拼音示例") : qsTr("看混输示例")
            variant: "ghost"
            onClicked: {
                preview.mixedSample = !preview.mixedSample
                controller.selected = 0
                popup.triggerKeyPulse()
            }
        },
        DarkButton {
            text: controller.animationStyle === "off" ? qsTr("切换高亮") : qsTr("预览动效")
            onClicked: {
                controller.selected = (controller.selected + 1) % controller.candidates.length
                popup.triggerPopIn()
                popup.triggerKeyPulse()
            }
        }
    ]

    // Supply local sample data to the same view used by the running input method.
    QtObject {
        id: controller
        readonly property bool visible: preview.visible
        readonly property int windowWidth: vertical ? Math.max(390, fontSize * 19)
                                                   : Math.max(420, Math.min(stage.width - 28, 720))
        readonly property string theme: preview.config.theme || "midnight"
        readonly property int fontSize: preview.config.font_size || 15
        readonly property int cornerRadius: preview.config.corner_radius === undefined ? 10 : preview.config.corner_radius
        readonly property int backgroundOpacity: preview.config.opacity || 96
        readonly property string animationStyle: preview.config.animation_style || "pop"
        readonly property bool vertical: preview.config.layout === "vertical"
        readonly property string mode: "智能"
        readonly property string digitHint: ""
        readonly property string displayPreedit: preview.mixedSample ? "git"
                                                 : (preview.config.show_segmented_preedit === false ? "keyi" : "ke yi")
        readonly property string preedit: displayPreedit
        readonly property string pageIndicator: ""
        readonly property bool previousPageAvailable: false
        readonly property bool nextPageAvailable: false
        readonly property bool voiceActive: false
        readonly property bool listening: false
        readonly property real voiceLevel: 0
        readonly property string actionToken: "preview"
        readonly property var candidates: {
            const words = preview.mixedSample ? ["git", "github", "gitlab", "gitignore"]
                                             : ["可以", "刻意", "可疑", "可依", "科仪", "可意", "可议"]
            const hints = preview.mixedSample ? ["开发词", "英文", "英文", "英文"] : []
            return words.slice(0, preview.config.candidate_count || 7).map(function(word, index) {
                return {number: String(index + 1), text: word, annotation: hints[index] || "", emoji: false}
            })
        }
        property int selected: 0
        signal changed()
        onVisibleChanged: changed()
        onThemeChanged: if (visible) Qt.callLater(popup.triggerPopIn)
        onAnimationStyleChanged: if (visible) Qt.callLater(popup.triggerPopIn)
        onCandidatesChanged: selected = 0
        function changePage() {}
        function forgetCandidate() {}
        function selectCandidate(index) { selected = index }
    }

    Rectangle {
        id: stage
        Layout.fillWidth: true
        implicitHeight: Math.ceil(popup.height * popup.scale) + 24
        radius: 10
        color: "#0c111b"
        border.color: "#2d394e"
        clip: true

        CandidateWindow {
            id: popup
            anchors.centerIn: parent
            height: preferredHeight
            scale: Math.max(0, Math.min(1, (stage.width - 28) / width, preview.heightLimit / Math.max(1, height)))
        }
    }
}
