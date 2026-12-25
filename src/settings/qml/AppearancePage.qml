import QtQuick 2.15
import QtQuick.Layouts 1.15
import "CandidateThemes.js" as CandidateThemes

Item {
    id: page
    required property var config
    required property bool nativePanel
    required property bool canPractice
    signal saveField(string field, var value)
    signal openDisplaySettings()
    signal practiceRequested()

    property string pendingTheme: ""
    readonly property string displayTheme: config.theme || "midnight"
    readonly property string selectedTheme: nativePanel ? (pendingTheme || classicColors.appliedId || displayTheme) : displayTheme
    readonly property var activeTheme: CandidateThemes.paletteFor(selectedTheme)
    readonly property string themeLabel: qsTranslate("CandidateThemes", activeTheme.name)
    readonly property bool pinPreview: height >= 520
    property int panel: 0
    onPanelChanged: options.contentItem.contentY = 0
    onVisibleChanged: if (!visible) pendingTheme = ""
    onNativePanelChanged: {
        pendingTheme = ""
        panel = 0
    }

    // Keep keyboard traversal in visual order when the preview moves out of the scroll area.
    Item {
        id: pinnedHeader
        visible: page.pinPreview
        width: page.width - 16
        implicitHeight: header.implicitHeight
    }

    Column {
        id: header
        parent: page.pinPreview ? pinnedHeader : scrollHeader
        width: parent.width
        spacing: 13

        RowLayout {
            width: header.width
            Text {
                Layout.fillWidth: true
                text: qsTr("外观")
                color: "#f4f7ff"
                font.pixelSize: 24
                font.weight: Font.DemiBold
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            SegmentedControl {
                model: page.nativePanel ? [qsTr("横排优先"), qsTr("纵向候选")] : [qsTr("候选窗主题"), qsTr("布局与动效")]
                currentIndex: page.nativePanel ? (page.config.layout === "vertical" ? 1 : 0) : page.panel
                onActivated: function(index) {
                    if (page.nativePanel) page.saveField("layout", index === 1 ? "vertical" : "horizontal")
                    else page.panel = index
                }
            }
        }

        NativePanelOptions {
            width: header.width
            available: page.visible && page.nativePanel
            themeData: page.activeTheme
            canPractice: page.canPractice
            onOpenDisplaySettings: page.openDisplaySettings()
            onPracticeRequested: page.practiceRequested()
        }

        ClassicPreview {
            width: header.width
            visible: page.nativePanel
            config: page.config
            themeData: page.activeTheme
            heightLimit: page.pinPreview ? Math.floor(page.height * 0.36) : 300
        }

        CandidatePreview {
            width: header.width
            visible: !page.nativePanel
            config: page.config
            themeName: page.themeLabel
            heightLimit: page.pinPreview ? Math.floor(page.height * 0.42) : 300
        }
    }

    PageScroll {
        id: options
        anchors.fill: parent
        anchors.topMargin: page.pinPreview ? header.implicitHeight + 14 : 0

        Item {
            id: scrollHeader
            visible: !page.pinPreview
            Layout.fillWidth: true
            implicitHeight: header.implicitHeight
        }

        ThemePicker {
            visible: page.panel === 0
            selectedTheme: page.activeTheme.id
            nativePanel: page.nativePanel
            onSelect: function(themeId) {
                if (page.nativePanel) page.pendingTheme = themeId
                else page.saveField("theme", themeId)
            }
        }

        SectionCard {
            title: qsTr("布局与动效")
            visible: page.panel === 1

            GridLayout {
                Layout.fillWidth: true
                columns: options.narrow ? 1 : 2
                columnSpacing: 16
                rowSpacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text { text: qsTr("排列方向"); color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [qsTr("横向候选"), qsTr("纵向候选")]
                        currentIndex: page.config.layout === "vertical" ? 1 : 0
                        onActivated: function(idx) { page.saveField("layout", idx === 1 ? "vertical" : "horizontal") }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text { text: qsTr("候选动效"); color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                    SegmentedControl {
                        Layout.fillWidth: true
                        model: [qsTr("灵动弹出"), qsTr("轻柔渐显"), qsTr("关闭")]
                        currentIndex: page.config.animation_style === "soft" ? 1 : (page.config.animation_style === "off" ? 2 : 0)
                        onActivated: function(idx) {
                            const val = idx === 1 ? "soft" : (idx === 2 ? "off" : "pop")
                            page.saveField("animation_style", val)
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
                    Text { text: qsTr("候选字号"); color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                    DarkSpinBox {
                        Accessible.name: qsTr("候选字号")
                        from: 12
                        to: 32
                        suffix: "px"
                        configuredValue: page.config.font_size || 15
                        onValueModified: function(v) { page.saveField("font_size", v) }
                    }
                }

                ColumnLayout {
                    spacing: 6
                    Text { text: qsTr("窗口圆角"); color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                    DarkSpinBox {
                        Accessible.name: qsTr("窗口圆角")
                        from: 0
                        to: 32
                        suffix: "px"
                        configuredValue: page.config.corner_radius || 0
                        onValueModified: function(v) { page.saveField("corner_radius", v) }
                    }
                }

                ColumnLayout {
                    spacing: 6
                    Text { text: qsTr("背景不透明度"); color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                    DarkSpinBox {
                        Accessible.name: qsTr("背景不透明度")
                        from: 65
                        to: 100
                        suffix: "%"
                        configuredValue: page.config.opacity || 96
                        onValueModified: function(v) { page.saveField("opacity", v) }
                    }
                }
            }
        }
    }
}
