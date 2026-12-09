import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)

    pageTitle: "语音"
    pageSubtitle: "全本地离线语音输入，音频仅在内存中处理，绝不上传云端"

    function microphoneIndex() {
        const selected = config.microphone || ""
        for (let i = 0; i < settings.microphones.length; ++i) {
            if (settings.microphones[i].name === selected) return i
        }
        return -1
    }
    function voiceModelIndex() {
        const selected = config.model_id || ""
        for (let i = 0; i < settings.voiceModels.length; ++i) {
            if (settings.voiceModels[i].id === selected) return i
        }
        return -1
    }
    function currentModelDescription() {
        const idx = voiceModelIndex()
        if (idx < 0 || idx >= settings.voiceModels.length) {
            return "尚未安装本地语音模型，点击下方按钮即可下载并自动校验。"
        }
        const rawDesc = settings.voiceModels[idx].description || "本地离线语音模型"
        return rawDesc.replace(/；权重许可待发布审查/g, "")
    }

    SectionCard {
        title: "麦克风设备"
        subtitle: "系统会自动过滤输出监听通道，仅列出真实可用的语音输入设备"

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text { text: "输入麦克风"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                DarkComboBox {
                    id: micCombo
                    Layout.fillWidth: true
                    model: settings.microphones
                    textRole: "label"
                    valueRole: "name"
                    currentIndex: page.microphoneIndex()
                    displayText: currentIndex >= 0 ? currentText : "未选择麦克风"
                    onActivated: page.saveField("microphone", currentValue)
                }

                DarkButton {
                    text: "刷新设备"
                    onClicked: settings.refresh()
                }
            }
        }

        Rectangle {
            visible: settings.microphones.length === 0
            Layout.fillWidth: true
            implicitHeight: noMicRow.implicitHeight + 20
            radius: 8
            color: "#2b2016"
            border.color: "#735329"

            RowLayout {
                id: noMicRow
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 3
                    Layout.fillHeight: true
                    radius: 1.5
                    color: "#e5a93c"
                }

                Text {
                    Layout.fillWidth: true
                    text: "未检测到可用麦克风。请在系统“声音”设置中启用设备；蓝牙耳机需先切换为“通话模式（HFP）”后再刷新。"
                    color: "#f5d79c"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            visible: settings.microphones.length > 0
            Layout.fillWidth: true
            text: "提示：蓝牙耳机需在系统声音设置中切换为“通话模式（HFP）”，才能作为语音输入麦克风使用。"
            color: "#8190ab"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: "本地离线语音模型"
        subtitle: "首次下载需要联网，下载并通过 SHA-256 校验后即可完全离线使用"

        headerRight: [
            Rectangle {
                radius: 5
                color: settings.voiceModels.length > 0 ? "#153024" : "#2b2416"
                border.color: settings.voiceModels.length > 0 ? "#2b634b" : "#6b5326"
                implicitWidth: modelBadgeText.implicitWidth + 14
                implicitHeight: 24
                Text {
                    id: modelBadgeText
                    anchors.centerIn: parent
                    text: settings.voiceModels.length > 0 ? "✓ 已就绪" : "未安装"
                    color: settings.voiceModels.length > 0 ? "#5fd19d" : "#f0c36d"
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }
            }
        ]

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text { text: "识别模型"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }

            DarkComboBox {
                id: modelCombo
                Layout.fillWidth: true
                model: settings.voiceModels
                textRole: "label"
                valueRole: "id"
                currentIndex: page.voiceModelIndex()
                displayText: currentIndex >= 0 ? currentText : "没有已安装的语音模型"
                onActivated: page.saveField("model_id", currentValue)
            }

            Text {
                Layout.fillWidth: true
                text: page.currentModelDescription()
                color: "#8f9eb8"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            DarkButton {
                enabled: !settings.voiceModelInstallRunning
                variant: settings.voiceModels.length > 0 ? "secondary" : "primary"
                text: settings.voiceModelInstallRunning
                      ? "正在下载与校验…"
                      : (settings.voiceModels.length > 0 ? "校验或更新语音模型" : "下载离线语音模型")
                onClicked: settings.installVoiceModel()
            }

            BusyIndicator {
                width: 28
                height: 28
                running: settings.voiceModelInstallRunning
                visible: running
            }
        }

        Rectangle {
            visible: settings.voiceModelInstallStatus.length > 0
            Layout.fillWidth: true
            implicitHeight: installStatusLabel.implicitHeight + 18
            radius: 8
            color: settings.voiceModelInstallRunning ? "#16243d" : "#142a22"
            border.color: settings.voiceModelInstallRunning ? "#345994" : "#2b634b"
            Text {
                id: installStatusLabel
                anchors.fill: parent
                anchors.margins: 9
                text: settings.voiceModelInstallStatus
                color: settings.voiceModelInstallRunning ? "#a9c7ff" : "#7ee0b0"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }

    SectionCard {
        title: "语音输入交互"

        RowLayout {
            Layout.fillWidth: true
            spacing: 24

            ColumnLayout {
                spacing: 6
                Text { text: "触发方式（默认按键 F8）"; color: "#b7c4db"; font.pixelSize: 12; font.weight: Font.Medium }
                SegmentedControl {
                    model: ["按住说话", "点击切换"]
                    currentIndex: page.config.voice_trigger === "toggle" ? 1 : 0
                    onActivated: function(idx) {
                        page.saveField("voice_trigger", idx === 1 ? "toggle" : "push_to_talk")
                    }
                }
            }

            Item { Layout.fillWidth: true }

            DarkSwitch {
                text: "焦点未变化时自动提交"
                checked: page.config.voice_auto_commit === true
                onToggled: page.saveField("voice_auto_commit", checked)
            }
        }
    }
}
