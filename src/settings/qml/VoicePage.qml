import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeyNames

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)

    pageTitle: qsTr("离线听写")
    pageSubtitle: qsTr("在本机识别语音。音频只在内存中处理，听写时无需联网。")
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

    ConfirmationDialog { id: downloadPrompt }

    function confirmDownload() {
        const action = page.installed ? qsTr("校验与修复") : qsTr("确认下载")
        downloadPrompt.ask(page.installed ? qsTr("校验并修复语音组件？") : qsTr("下载离线语音模型？"),
            qsTr("将从 GitHub 下载并校验缺失或损坏的模型和运行时。首次约 210 MB，建议预留 600 MB。\n\n普通话模型由第三方提供，权重许可尚未核实。请先查阅上游说明，确认适用于你的用途。"),
            action, false, function() { settings.installVoiceModel() },
            "https://huggingface.co/yuekai/icefall-asr-multi-zh-hans-zipformer-large")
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
        title: qsTr("麦克风")
        subtitle: qsTr("只使用你指定的输入设备。取消选择后，听写将停用。")

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            DarkComboBox {
                Layout.fillWidth: true
                Accessible.name: qsTr("输入麦克风")
                enabled: page.hasMicrophone
                model: settings.microphones
                textRole: "label"
                valueRole: "name"
                currentIndex: page.selectedIndex(settings.microphones, "name", page.config.microphone)
                displayText: currentIndex >= 0 ? currentText : (page.config.microphone ? qsTr("所选设备离线") : qsTr("未选择麦克风"))
                onActivated: page.saveField("microphone", currentValue)
            }
            DarkButton {
                visible: !!page.config.microphone
                text: qsTr("取消选择")
                onClicked: page.saveField("microphone", "")
            }
            DarkButton {
                text: settings.refreshing ? qsTr("检查中…") : qsTr("刷新设备")
                enabled: !settings.refreshing
                onClicked: {
                    settings.refreshVoice()
                    settings.refresh()
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: page.hasMicrophone ? qsTr("蓝牙耳机若未出现，可在系统声音设置中切换到通话模式（HFP）。")
                  : qsTr("未检测到麦克风。请先在系统声音设置中启用设备，确认 pactl 可用后刷新。")
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            color: page.hasMicrophone ? "#a2b1cc" : "#f5d79c"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: qsTr("普通话识别模型")
        subtitle: qsTr("首次从 GitHub 下载约 210 MB，包含运行时和标点模型。请预留 600 MB 空间。")

        DarkComboBox {
            Layout.fillWidth: true
            visible: page.installed
            Accessible.name: qsTr("识别模型")
            model: settings.voiceModels
            textRole: "label"
            valueRole: "id"
            currentIndex: page.selectedIndex(settings.voiceModels, "id", page.config.model_id)
            displayText: currentIndex >= 0 ? currentText : qsTr("请选择已安装的模型")
            onActivated: page.saveField("model_id", currentValue)
        }

        Text {
            visible: !!page.model
            Layout.fillWidth: true
            text: page.model ? page.model.description : ""
            Accessible.role: Accessible.StaticText
            Accessible.name: text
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
                text: settings.voiceModelInstallRunning ? qsTr("正在安装…")
                      : (page.installed ? qsTr("校验与修复") : qsTr("下载离线语音模型"))
                onClicked: page.confirmDownload()
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("下载后校验 SHA-256。第三方普通话模型的权重许可尚未核实。")
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                color: "#a2b1cc"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        InstallStatus {
            onStopRequested: settings.stopVoiceModelInstall()
            onRevealRequested: function(item) { page.reveal(item) }
            running: settings.voiceModelInstallRunning
            failed: settings.voiceModelInstallFailed
            message: settings.voiceModelInstallStatus
        }
    }

    SectionCard {
        title: qsTr("听写快捷键")
        subtitle: page.config.voice_hotkey === ""
                  ? qsTr("语音快捷键已停用。请在「快捷键」页重新绑定后再听写。")
                  : page.toggleMode
                  ? (page.config.voice_auto_commit
                     ? qsTr("按 %1 开始，再按一次结束。识别后自动提交。按 %2 取消。").arg(page.voiceKey).arg(page.cancelKey)
                     : qsTr("按 %1 开始，再按一次结束。识别后按 %2 确认。按 %3 取消。").arg(page.voiceKey).arg(page.commitKey).arg(page.cancelKey))
                  : qsTr("按住 %1 说话，松开自动提交。松开前按 %2 取消。").arg(page.voiceKey).arg(page.cancelKey)

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: 20
            rowSpacing: 8
            SegmentedControl {
                model: [qsTr("按住说话"), qsTr("按键切换")]
                currentIndex: page.toggleMode ? 1 : 0
                onActivated: function(idx) { page.saveField("voice_trigger", idx === 1 ? "toggle" : "push_to_talk") }
            }
            DarkSwitch {
                visible: page.toggleMode
                text: qsTr("焦点未变化时自动提交")
                checked: page.config.voice_auto_commit === true
                onToggled: page.saveField("voice_auto_commit", checked)
            }
        }
    }
}
