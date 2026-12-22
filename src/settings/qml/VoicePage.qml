import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeyNames

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)

    pageTitle: "离线听写"
    pageSubtitle: "在本机识别语音。音频只在内存中处理，听写时无需联网。"
    readonly property bool toggleMode: config.voice_trigger === "toggle"
    readonly property string voiceKey: KeyNames.format(config.voice_hotkey || "F8")
    readonly property string cancelKey: KeyNames.format(config.cancel_hotkey || "Escape")
    readonly property string commitKey: KeyNames.format(config.commit_raw_hotkey || "Return")
    readonly property var model: findModel()
    readonly property bool installed: settings.voiceModels.length > 0
    readonly property bool hasMicrophone: settings.microphones.length > 0

    onVisibleChanged: {
        if (visible) settings.refreshVoice()
        else downloadPrompt.close()
    }

    ConfirmationDialog {
        id: downloadPrompt
        detailsUrl: "https://huggingface.co/yuekai/icefall-asr-multi-zh-hans-zipformer-large"
    }

    function confirmDownload() {
        const action = page.installed ? "校验与修复" : "确认下载"
        downloadPrompt.ask(page.installed ? "校验并修复语音组件？" : "下载离线语音模型？",
            "将从 GitHub 下载并校验缺失或损坏的模型和运行时。首次约 207 MB，建议预留 600 MB。\n\n普通话模型由第三方提供，权重许可尚未核实。请先查阅上游说明，确认适用于你的用途。",
            action, false, function() { settings.installVoiceModel() })
    }

    function findModel() {
        for (const item of settings.voiceModels) {
            if (item.id === config.model_id) return item
        }
        return null
    }

    function selectedIndex(items, field, value) {
        for (let i = 0; i < items.length; ++i) {
            if (items[i][field] === value) return i
        }
        return -1
    }

    SectionCard {
        title: "麦克风"
        subtitle: "只使用你指定的输入设备。取消选择后，听写将停用。"

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            DarkComboBox {
                Layout.fillWidth: true
                Accessible.name: "输入麦克风"
                enabled: page.hasMicrophone
                model: settings.microphones
                textRole: "label"
                valueRole: "name"
                currentIndex: page.selectedIndex(settings.microphones, "name", page.config.microphone)
                displayText: currentIndex >= 0 ? currentText : (page.config.microphone ? "所选设备离线" : "未选择麦克风")
                onActivated: page.saveField("microphone", currentValue)
            }
            DarkButton {
                visible: !!page.config.microphone
                text: "取消选择"
                onClicked: page.saveField("microphone", "")
            }
            DarkButton {
                text: settings.refreshing ? "检查中…" : "刷新设备"
                enabled: !settings.refreshing
                onClicked: {
                    settings.refreshVoice()
                    settings.refresh()
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: page.hasMicrophone ? "蓝牙耳机若未出现，可在系统声音设置中切换到通话模式（HFP）。"
                  : "未检测到麦克风。请先在系统声音设置中启用设备，确认 pactl 可用后刷新。"
            color: page.hasMicrophone ? "#a2b1cc" : "#f5d79c"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: "普通话识别模型"
        subtitle: "首次从 GitHub 下载约 207 MB，包含运行时和标点模型。请预留 600 MB 空间。"

        DarkComboBox {
            Layout.fillWidth: true
            visible: page.installed
            Accessible.name: "识别模型"
            model: settings.voiceModels
            textRole: "label"
            valueRole: "id"
            currentIndex: page.selectedIndex(settings.voiceModels, "id", page.config.model_id)
            displayText: currentIndex >= 0 ? currentText : "请选择已安装的模型"
            onActivated: page.saveField("model_id", currentValue)
        }

        Text {
            visible: !!page.model
            Layout.fillWidth: true
            text: page.model ? page.model.description : ""
            textFormat: Text.PlainText
            color: "#c7d4ea"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            DarkButton {
                enabled: !settings.voiceModelInstallRunning
                variant: page.installed ? "secondary" : "primary"
                text: settings.voiceModelInstallRunning ? "正在安装…"
                      : (page.installed ? "校验与修复" : "下载离线语音模型")
                onClicked: page.confirmDownload()
            }
            Text {
                Layout.fillWidth: true
                text: "下载后校验 SHA-256。第三方普通话模型的权重许可尚未核实。"
                color: "#a2b1cc"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        InstallStatus {
            onStopRequested: settings.stopVoiceModelInstall()
            running: settings.voiceModelInstallRunning
            failed: settings.voiceModelInstallFailed
            message: settings.voiceModelInstallStatus
        }
    }

    SectionCard {
        title: "听写快捷键"
        subtitle: page.toggleMode
                  ? ("按 " + page.voiceKey + " 开始，再按一次结束。"
                     + (page.config.voice_auto_commit ? "识别后自动提交。" : "识别后按 " + page.commitKey + " 确认。")
                     + "按 " + page.cancelKey + " 取消。")
                  : "按住 " + page.voiceKey + " 说话，松开自动提交。松开前按 " + page.cancelKey + " 取消。"

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: 20
            rowSpacing: 8
            SegmentedControl {
                model: ["按住说话", "按键切换"]
                currentIndex: page.toggleMode ? 1 : 0
                onActivated: function(idx) { page.saveField("voice_trigger", idx === 1 ? "toggle" : "push_to_talk") }
            }
            DarkSwitch {
                visible: page.toggleMode
                text: "焦点未变化时自动提交"
                checked: page.config.voice_auto_commit === true
                onToggled: page.saveField("voice_auto_commit", checked)
            }
        }
    }
}
