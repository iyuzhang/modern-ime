import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: stage
    required property var config
    required property int heightLimit
    required property var candidates
    required property string spelling
    property int selected: 0
    signal candidateClicked()
    readonly property real previewScale: popup.scale
    readonly property string theme: config.theme || "midnight"
    readonly property int fontSize: config.font_size || 15
    readonly property int cornerRadius: config.corner_radius === undefined ? 10 : config.corner_radius
    readonly property int backgroundOpacity: config.opacity || 96
    readonly property string animationStyle: config.animation_style || "pop"
    readonly property bool vertical: config.layout === "vertical"

    Layout.fillWidth: true
    implicitHeight: Math.ceil(popup.height * popup.scale) + 24
    radius: 10
    color: "#0c111b"
    border.color: "#2d394e"
    clip: true

    function cycle() {
        selected = (selected + 1) % candidates.length
        popup.triggerPopIn()
        pulse()
    }

    function pulse() { popup.triggerKeyPulse() }

    // Keep the preview and live lookup on the same view as the desktop popup.
    QtObject {
        id: controller
        readonly property bool visible: stage.visible && candidates.length > 0
        readonly property int windowHeightLimit: stage.heightLimit
        readonly property int windowWidth: vertical ? Math.max(390, fontSize * 19)
                                                   : Math.max(420, Math.min(stage.width - 28, 720))
        readonly property string theme: stage.theme
        readonly property int fontSize: stage.fontSize
        readonly property int cornerRadius: stage.cornerRadius
        readonly property int backgroundOpacity: stage.backgroundOpacity
        readonly property string animationStyle: stage.animationStyle
        readonly property bool vertical: stage.vertical
        readonly property string mode: qsTr("智能")
        readonly property string digitHint: ""
        readonly property string displayPreedit: stage.spelling
        readonly property bool editingPreedit: false
        readonly property string preedit: displayPreedit
        readonly property string pageIndicator: ""
        readonly property bool previousPageAvailable: false
        readonly property bool nextPageAvailable: false
        readonly property bool voiceActive: false
        readonly property bool listening: false
        readonly property real voiceLevel: 0
        readonly property string actionToken: String(generation)
        readonly property var candidates: stage.candidates
        readonly property int selected: stage.selected
        property int generation: 0
        signal changed()
        onVisibleChanged: changed()
        onDisplayPreeditChanged: changed()
        onThemeChanged: if (visible) Qt.callLater(popup.triggerPopIn)
        onAnimationStyleChanged: if (visible) Qt.callLater(popup.triggerPopIn)
        onCandidatesChanged: {
            ++generation
            stage.selected = 0
        }
        function changePage() {}
        function forgetCandidate() {}
        function selectCandidate(index, token) {
            if (token !== actionToken || index < 0 || index >= candidates.length) return
            stage.selected = index
            stage.candidateClicked()
        }
    }

    CandidateWindow {
        id: popup
        visible: controller.visible
        anchors.centerIn: parent
        height: preferredHeight
        scale: Math.max(0, Math.min(1, (stage.width - 28) / width, stage.heightLimit / Math.max(1, height)))
    }
}
