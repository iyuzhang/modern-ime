import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    required property bool inputAdded
    signal practiceRequested()
    signal saveField(string field, var value)

    pageTitle: qsTr("离线听写")
    pageSubtitle: qsTr("在本机识别语音。音频只在内存中处理，听写时无需联网。")
    pageHeaderRight: [
        DarkButton {
            visible: page.configured
            enabled: !settings.refreshing && !settings.voiceModelInstallRunning
            text: page.inputAdded ? qsTr("去试打区听写") : qsTr("去启用输入法")
            Accessible.description: page.inputAdded ? qsTr("切换到 Modern IME 并打开示例。按听写快捷键才会使用麦克风。") : ""
            variant: "primary"
            onClicked: page.practiceRequested()
        }
    ]

    readonly property bool configured: !!config.voice_hotkey && !!config.microphone
                                       && config.microphone === settings.diagnostics.selected_microphone
                                       && settings.diagnostics.selected_microphone_available === true
                                       && config.model_id === settings.diagnostics.model_id
                                       && settings.diagnostics.selected_model_available === true
                                       && settings.diagnostics.voice_runtime_available === true
    readonly property bool toggleMode: config.voice_trigger === "toggle"
    readonly property bool autoCommit: toggleMode ? config.voice_auto_commit === true : config.voice_hold_auto_commit !== false
    readonly property string voiceKey: settings.formatHotkey(config.voice_hotkey || "F8")
    readonly property string cancelKey: settings.formatHotkey(config.cancel_hotkey || "Escape")
    readonly property string commitKey: settings.formatHotkey(config.commit_raw_hotkey || "Return")
    readonly property string shortcutHint: config.voice_hotkey === ""
                  ? qsTr("语音快捷键已停用。请在「快捷键」页重新绑定后再听写。")
                  : !config.microphone
                  ? qsTr("选好麦克风后才能用 %1 听写。当前按键会交给应用。").arg(voiceKey)
                  : toggleMode
                  ? (autoCommit
                     ? qsTr("按 %1 开始，再按一次结束。识别后自动提交。按 %2 取消。").arg(voiceKey).arg(cancelKey)
                     : qsTr("按 %1 开始，再按一次结束。校对后按 %2 提交，按 %3 取消。").arg(voiceKey).arg(commitKey).arg(cancelKey))
                  : autoCommit
                  ? qsTr("按住 %1 说话，松开自动提交。松开前按 %2 取消。").arg(voiceKey).arg(cancelKey)
                  : qsTr("按住 %1 说话，松开后校对。按 %2 提交，按 %3 取消。").arg(voiceKey).arg(commitKey).arg(cancelKey)
    property string previewId: ""
    readonly property var models: settings.voiceModels
    readonly property var active: findModel(config.model_id)
    readonly property var choice: findModel(previewId) || active || models[0] || null
    readonly property bool missingRuntime: !!active && active.installed && !settings.diagnostics.voice_runtime_available
    readonly property bool canSwitch: !!choice && choice.installed && choice.id !== config.model_id
    readonly property bool hasMicrophone: settings.microphones.length > 0

    onVisibleChanged: {
        if (visible) settings.refreshVoice()
        else {
            downloadPrompt.close()
            if (folderPicker.item) folderPicker.item.close()
            if (!settings.voiceModelInstallRunning) previewId = ""
        }
    }

    ConfirmationDialog { id: downloadPrompt }

    Loader {
        id: folderPicker
        active: false
        source: "VoiceFolderDialog.qml"
    }

    function confirmImport() {
        const item = choice
        if (!item || !item.sourceUrl) return
        const heading = qsTr("导入%1？").arg(item.name)
        const hint = qsTr("请选择安装脚本通过 --prepare 生成的文件夹。导入时只校验和复制匹配的语音组件，不会联网下载。")
        downloadPrompt.ask(heading, hint, qsTr("选择文件夹"), false, function() {
            folderPicker.active = true
            if (folderPicker.status !== Loader.Ready) return
            folderPicker.item.modelId = item.id
            folderPicker.item.open()
        })
    }

    function confirmDownload() {
        const item = choice
        if (!item || !item.sourceUrl) return
        const heading = item.installed ? qsTr("校验并修复%1？").arg(item.name) : qsTr("下载%1？").arg(item.name)
        const action = item.installed ? qsTr("校验与修复") : qsTr("确认下载")
        const size = qsTr("首次约 %1 MB，建议预留 500 MB。仅从 Hugging Face 和 GitHub 下载缺失或损坏的文件，逐一校验 SHA-256。").arg(item.downloadMb)
        const terms = qsTr("识别模型由 k2-fsa 发布，模型卡标注 Apache-2.0。运行库、语音检测和标点模型另有许可。")
        const next = item.id === config.model_id ? qsTr("安装后可使用所选麦克风在本机听写。")
                                                 : qsTr("安装后点击「使用此模型」即可切换。")
        downloadPrompt.ask(heading, size + "\n\n" + terms + "\n\n" + next, action, false,
                           function() { settings.installVoiceModel(item.id) }, item.sourceUrl)
    }

    function findModel(id) {
        for (const item of models) {
            if (item.id === id) return item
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
        subtitle: qsTr("仅在听写时连接所选麦克风。取消选择即可停用听写。")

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
                configuredIndex: page.selectedIndex(settings.microphones, "name", page.config.microphone)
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
                  : qsTr("未检测到麦克风。请在系统声音设置中启用输入设备，然后刷新。")
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            color: page.hasMicrophone ? "#a2b1cc" : "#f5d79c"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    SectionCard {
        title: qsTr("识别模型")
        subtitle: !settings.voiceDownloadsEnabled
                  ? (!settings.downloadsEnabled
                     ? qsTr("此版本不提供下载。听写需要本地模型和配套的语音运行库。")
                     : qsTr("此架构不提供下载。听写需要本地模型和配套的语音运行库。"))
                  : page.missingRuntime ? qsTr("缺少语音运行库。下载或修复任一普通话模型即可补齐。")
                  : page.active && page.active.installed ? qsTr("当前选择了%1。").arg(page.active.name)
                  : qsTr("任选一个版本开始听写。两个版本共用运行库、语音检测和标点模型。")

        DarkComboBox {
            Layout.fillWidth: true
            Accessible.name: qsTr("识别模型")
            enabled: page.models.length > 0 && !settings.voiceModelInstallRunning
            displayText: currentIndex >= 0 ? currentText : qsTr("未安装识别模型")
            model: page.models
            textRole: "label"
            valueRole: "id"
            configuredIndex: page.choice ? page.selectedIndex(page.models, "id", page.choice.id) : -1
            onActivated: page.previewId = currentValue
        }

        GridLayout {
            Layout.fillWidth: true
            visible: !!page.choice
            columns: page.narrow ? 1 : 2
            columnSpacing: 12
            rowSpacing: 8
            Text {
                Layout.fillWidth: true
                text: page.choice ? page.choice.description : ""
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                textFormat: Text.PlainText
                color: "#c7d4ea"
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
            RowLayout {
                spacing: 8
                DarkButton {
                    visible: page.canSwitch
                    enabled: !settings.voiceModelInstallRunning
                    variant: "primary"
                    text: qsTr("使用此模型")
                    onClicked: page.saveField("model_id", page.choice.id)
                }
                DarkButton {
                    visible: !!page.choice && !!page.choice.sourceUrl
                    enabled: !settings.voiceModelInstallRunning
                    variant: page.choice && page.choice.installed ? "secondary" : "primary"
                    text: settings.voiceModelInstallRunning ? qsTr("正在安装…")
                          : (page.choice && page.choice.installed ? qsTr("校验与修复") : qsTr("下载模型"))
                    onClicked: page.confirmDownload()
                }
                DarkButton {
                    visible: !!page.choice && !!page.choice.sourceUrl
                    enabled: !settings.voiceModelInstallRunning
                    text: qsTr("离线导入")
                    onClicked: page.confirmImport()
                }
            }
        }

        Text {
            visible: folderPicker.status === Loader.Error
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("无法打开文件夹选择器。请安装 Qt Quick Dialogs，或在终端使用 --from-dir 导入。")
            color: "#f5d79c"
            font.pixelSize: 12
            Accessible.role: Accessible.StaticText
            Accessible.name: text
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
        subtitle: page.shortcutHint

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
                text: qsTr("自动提交听写结果")
                checked: page.autoCommit
                onToggled: page.saveField(page.toggleMode ? "voice_auto_commit" : "voice_hold_auto_commit", checked)
            }
        }
    }

    SectionCard {
        id: numberSection
        title: qsTr("日期与数字")
        subtitle: qsTr("听写结束后，用阿拉伯数字表示日期、时间、百分比和带单位的数值。")
        headerRight: DarkSwitch {
            id: formatNumbers
            text: qsTr("自动整理")
            Accessible.name: qsTr("自动整理日期与数字")
            checked: page.config.voice_format_numbers !== false
            onVisualFocusChanged: if (visualFocus) page.reveal(numberSection)
            onToggled: page.saveField("voice_format_numbers", checked)
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("示例　%1").arg(formatNumbers.checked
                                    ? "5月1日下午3:30，徒步3.5公里。"
                                    : "五月一日下午三点半，徒步三点五公里。")
            textFormat: Text.PlainText
            color: "#c8dbfb"
            font.pixelSize: 14
            wrapMode: Text.Wrap
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
}
