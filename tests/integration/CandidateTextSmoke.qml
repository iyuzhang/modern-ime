import QtQuick 2.15

Item {
    width: 1500
    height: 500
    property alias fontSize: controller.fontSize
    property alias selected: controller.selected
    readonly property int wordCount: controller.candidates.length
    readonly property string emojiFontFamily: Qt.application.font.family

    QtObject {
        id: controller

        property int selected: 0
        property int fontSize: 12
        readonly property string actionToken: "test"
        readonly property string digitHint: ""
        readonly property bool vertical: false
        readonly property bool voiceActive: false
        readonly property string pageIndicator: ""
        readonly property string preedit: "key"
        readonly property var candidates: ["key", "keymap", "keyword", "keyboard", "可以", "gy", "wj", "Tj"].map(
            (word, index) => ({number: String(index + 1), text: word, annotation: "Tech", emoji: false}))
    }

    CandidateEntries {
        anchors.fill: parent
        accentColor: "navy"
        accent2Color: "blue"
        selTopColor: "white"
        selBottomColor: "white"
        mutedColor: "gray"
        preeditColor: "black"
        candidateColor: "black"
        selectedColor: "black"
        badgeTextColor: "white"
        isDarkTheme: false
        animationStyle: "off"
    }
}
