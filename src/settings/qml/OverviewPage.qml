import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15

PageScroll {
    id: page
    required property string themeName
    required property string dictationHint
    signal navigate(int index)

    pageTitle: qsTr("概览")
    onVisibleChanged: if (visible && settings.connected && !settings.refreshing) settings.refresh()
    pageHeaderRight: [
        DarkButton {
            id: refresh
            visible: settings.connected
            KeyNavigation.right: languageButton.visible ? languageButton : null
            text: settings.refreshing ? qsTr("正在检查…") : qsTr("刷新状态")
            enabled: !settings.refreshing && !settings.saving
            variant: "ghost"
            onClicked: settings.refresh()
        },
        DarkButton {
            id: languageButton
            visible: uiLanguage.available
            activeFocusOnTab: !settings.connected
            KeyNavigation.left: refresh.visible ? refresh : null
            text: uiLanguage.english ? "中文" : "English"
            Accessible.name: text
            Accessible.description: qsTr("切换界面语言") + " (Alt+L)"
            accelerator: "Alt+L"
            onClicked: uiLanguage.toggle()
        }
    ]

    readonly property var diag: settings.diagnostics
    readonly property bool waiting: !settings.connected && settings.refreshing
    readonly property bool running: settings.connected && diag.fcitx_running !== false
    readonly property bool normalState: canEnable || waiting || (settings.connected && !running && !startFailed)
    readonly property bool plasma: settings.desktopSetup === "plasma-wayland"
    readonly property bool registered: running && diag.fcitx_registers_modernime === true
    readonly property bool canEnable: registered && diag.fcitx_group_available !== false
    readonly property bool added: canEnable && diag.profile_contains_modernime === true
    readonly property var preference: settings.fcitxChoice
    readonly property bool canChoose: added && !!preference.target
    readonly property bool active: added && diag.fcitx_active === true
    readonly property bool lexiconIssue: settings.connected && diag.lexicon_healthy === false
    readonly property bool nativePanel: settings.wayland || settings.config.candidate_ui_mode === "native"

    readonly property bool foreground: visible && !!page.Window.window && page.Window.window.active
    property bool startFailed: false
    property bool temporaryLaunch: false
    property bool tryAfterAdding: false

    onForegroundChanged: if (!foreground) tryAfterAdding = false

    function tryTyping() {
        if (foreground && added) practice.begin()
    }

    function tryDictation() {
        if (foreground && added && dictationHint) practice.beginDictation()
    }

    function finishSetup() {
        if (!tryAfterAdding || settings.refreshing || settings.saving) return
        tryAfterAdding = false
        if (foreground && added) practice.begin()
    }

    Connections {
        target: settings
        function onStatusChanged() {
            if (page.tryAfterAdding) Qt.callLater(page.finishSetup)
        }
    }

    onRunningChanged: {
        if (!running) return
        startup.stop()
        startFailed = false
    }

    Timer {
        id: startup
        interval: 7000
        onTriggered: {
            page.startFailed = !page.running
            settings.refresh()
        }
    }
    SourceProtectionDialog { id: confirmation }

    function requestStart() {
        const impact = qsTr("请先完成其他窗口中的输入。启动后，Fcitx 5 可能接管本次会话的输入。此操作不会更改登录启动设置。")
        confirmation.request(qsTr("启动 Fcitx 5？"), impact, qsTr("启动"), qsTr("保留输入源并启动"), function() {
            if (!page.running && settings.startFcitx()) {
                page.startFailed = false
                page.temporaryLaunch = true
                startup.start()
            }
        })
    }

    function requestAdd(tryInput) {
        confirmation.request(qsTr("将 Modern IME 加入当前组？"), "", "", qsTr("保留输入源并添加"), function() {
            page.tryAfterAdding = tryInput
            settings.repairFcitx()
        })
    }

    function requestPreference() {
        const choice = preference
        const restore = choice.restore
        const title = restore ? qsTr("还原首选输入法？") : qsTr("将 Modern IME 设为首选？")
        const message = restore
            ? qsTr("将当前 Fcitx 5 分组的首选输入法还原为「%1」。其他分组、布局和排序保持不变。").arg(choice.label)
            : qsTr("在当前 Fcitx 5 分组中，切换键将优先启用 Modern IME，取代「%1」。其他分组、布局和排序保持不变。关闭设置窗口前可在此还原，以后可在 Fcitx 5 菜单改回。").arg(choice.label)
        confirmation.request(title, message, restore ? qsTr("还原首选") : qsTr("设为首选"),
                             restore ? qsTr("保留输入源并还原") : qsTr("保留输入源并设为首选"),
                             function() { settings.applyFcitxChoice(choice) })
    }

    readonly property string headline: {
        if (waiting) return qsTr("正在连接本地服务…")
        if (!settings.connected) return qsTr("未连接到 Modern IME 服务")
        if (!running && startup.running) return qsTr("正在启动 Fcitx 5…")
        if (!running && startFailed) return qsTr("Fcitx 5 尚未运行")
        if (!running) return qsTr("在应用中使用 Modern IME")
        if (!registered) return qsTr("Fcitx5 尚未加载 Modern IME")
        if (!canEnable) return qsTr("无法读取当前输入法组")
        if (!added) return qsTr("将 Modern IME 加入 Fcitx 5")
        if (!practice.editorFocused) return qsTr("Modern IME 已启用")
        return active ? qsTr("正在使用 Modern IME") : qsTr("切换到 Modern IME")
    }

    readonly property string hint: {
        if (waiting) return qsTr("正在检查 Fcitx5、个人词库和语音配置。")
        if (!settings.connected) return qsTr("请先重新连接。若仍无法使用，可按下方步骤检查服务。")
        if (!running && plasma) return qsTr("请先在 Plasma 的虚拟键盘设置中启用 Fcitx 5，然后回到这里。")
        if (!running && startFailed) return qsTr("尚未连接到 Fcitx 5。请刷新状态，或按下方步骤设置登录启动。")
        if (!running) return qsTr("先启动 Fcitx 5，再添加 Modern IME。下方可以直接查词。")
        if (!registered && settings.sourceProtectionNeeded)
            return qsTr("请先在「诊断」中保留 GNOME 输入源，再注销并重新登录以加载插件。")
        if (!registered) return qsTr("初次安装或升级后，请注销并重新登录，让 Fcitx5 加载新插件。")
        if (!canEnable) return qsTr("请在 Fcitx5 配置中确认当前输入法组，然后刷新状态。")
        if (!added) return qsTr("保留已有输入法和排列顺序。试打时会切换到 Modern IME。")
        if (practice.needsSwitch)
            return qsTr("按 Alt+T 在这里切换。若仍无法输入，请在 Fcitx 5 菜单中选择「Modern 输入法」。")
        if (canChoose && !preference.restore)
            return qsTr("当前组的首选仍是「%1」。试打不会更改首选，其他窗口可通过 Fcitx 5 菜单切换。").arg(preference.label)
        if (!practice.editorFocused) return qsTr("按 Alt+T 开始试打。其他窗口可用 Fcitx 5 切换键，通常为 Ctrl+Space。")
        return qsTr("试试下方示例。其他窗口可用 Fcitx 5 切换键，通常为 Ctrl+Space。")
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: setup.implicitHeight + 36
        radius: 12
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: page.normalState ? "#1d3254" : "#332b26" }
            GradientStop { position: 1; color: page.normalState ? "#1a263d" : "#29262a" }
        }
        border.color: page.normalState ? "#344e77" : "#624b37"

        RowLayout {
            id: setup
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 18
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5
                Text {
                    Layout.fillWidth: true
                    text: page.headline
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                    font.weight: Font.DemiBold
                    font.pixelSize: page.narrow ? 17 : 19
                    color: "#f4f7ff"
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: page.hint
                    textFormat: Text.PlainText
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    color: page.normalState ? "#c3d5f2" : "#efd9c5"
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }

            DarkButton {
                id: action
                objectName: "setupAction"
                Accessible.description: page.headline + "\n" + page.hint
                Layout.minimumWidth: page.added ? Math.max(116, implicitWidth) : implicitWidth
                accelerator: page.canEnable ? "Alt+T" : ""
                focusPolicy: Qt.TabFocus
                enabled: !settings.refreshing && !settings.saving && !startup.running
                text: {
                    if (!settings.connected) return qsTr("重新连接")
                    if (!page.running) return page.plasma ? qsTr("虚拟键盘设置") : qsTr("启动 Fcitx 5")
                    if (!page.canEnable) return qsTr("查看诊断")
                    if (!page.added) return settings.saving ? qsTr("启用中…") : qsTr("启用并试打")
                    return practice.needsSwitch ? qsTr("切换并试打") : qsTr("开始试打")
                }
                variant: "primary"
                onClicked: {
                    if (!settings.connected) settings.refresh()
                    else if (!page.running && page.plasma) settings.openDesktopSetup()
                    else if (!page.running) page.requestStart()
                    else if (!page.canEnable) page.navigate(6)
                    else if (!page.added) page.requestAdd(true)
                    else practice.begin()
                }
            }

            DarkButton {
                objectName: "preferenceAction"
                visible: page.canChoose
                enabled: action.enabled
                text: page.preference.restore ? qsTr("还原首选…") : qsTr("设为首选…")
                Accessible.description: page.hint
                onClicked: page.requestPreference()
            }

            DarkButton {
                visible: page.canEnable && !page.added
                enabled: action.enabled
                variant: "ghost"
                text: qsTr("仅添加")
                Accessible.description: qsTr("加入当前输入法组，保持原来的输入法。")
                onClicked: page.requestAdd(false)
            }
        }
    }

    WordLookupCard {
        nativePanel: page.nativePanel
        visible: settings.connected && !page.added
        compact: page.height < 410
        onRevealRequested: function(item) { page.reveal(item) }
    }

    DesktopSetup {
        visible: settings.connected && !page.running
        showAction: !page.plasma
    }

    SectionCard {
        title: settings.connected ? qsTr("检查输入法环境") : qsTr("重新连接本地服务")
        visible: !page.waiting && !page.canEnable && (!settings.connected || page.running)

        Text {
            Layout.fillWidth: true
            text: {
                if (!settings.connected)
                    return qsTr("在终端中执行下方命令，再点击「重新连接」。若服务无法启动，请确认安装已完成，并检查用户会话是否支持 systemd。")
                if (!page.registered)
                    return qsTr("打开 Fcitx5 配置，在「附加组件」中确认已启用 Modern IME。若列表中找不到它，请检查安装包和 Fcitx5 的版本。")
                return qsTr("系统暂时无法读取输入法组。为保护已有配置，Modern IME 会等待当前组可用后再启用。")
            }
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            color: "#bccbe4"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        TextArea {
            visible: !settings.connected
            Layout.fillWidth: true
            text: "systemctl --user start modern-ime-service.service"
            Accessible.name: qsTr("启动本地服务的命令")
            color: "#d7e6ff"
            font.family: "monospace"
            font.pixelSize: 13
            wrapMode: TextEdit.Wrap
            readOnly: true
            selectByMouse: true
            padding: 12
            background: Rectangle {
                color: "#101620"
                radius: 8
                border.color: parent.activeFocus ? "#86b3ff" : "#334259"
            }
        }
    }

    DarkButton {
        visible: page.lexiconIssue
        Layout.fillWidth: true
        variant: "danger"
        text: qsTr("个人词库异常，点击查看诊断")
        onClicked: page.navigate(6)
    }

    TypingPractice {
        id: practice
        visible: page.added
        inputActive: page.active
        dictationHint: page.dictationHint
        onRevealRequested: function(item) { page.reveal(item) }
        editorHeight: Math.min(200, Math.max(118, page.height - 482))
        config: settings.config
    }

    GridLayout {
        Layout.fillWidth: true
        visible: page.canEnable
        columns: 3
        columnSpacing: page.narrow ? 8 : 12

        QuickLink {
            iconName: "input"
            label: qsTr("输入方式")
            value: settings.config.input_mode === "chinese" ? qsTr("中文优先")
                  : (settings.config.input_mode === "english" ? qsTr("英文直输") : qsTr("智能混合"))
            onClicked: page.navigate(1)
        }
        QuickLink {
            iconName: "appearance"
            label: page.nativePanel ? qsTr("原生候选窗") : qsTr("候选窗")
            value: page.nativePanel ? qsTr("预览配色") : page.themeName
            onClicked: page.navigate(4)
        }
        QuickLink {
            iconName: "voice"
            label: qsTr("离线听写")
            value: !page.diag.selected_model_available
                   ? (settings.voiceDownloadsEnabled ? qsTr("选装模型") : qsTr("缺少模型"))
                 : !page.diag.voice_runtime_available
                   ? (settings.voiceDownloadsEnabled ? qsTr("修复运行库") : qsTr("缺少运行库"))
                 : !settings.config.voice_hotkey ? qsTr("快捷键已停用")
                 : !settings.config.microphone ? qsTr("选择麦克风")
                 : (!page.diag.selected_microphone_available ? qsTr("检查麦克风") : qsTr("已配置"))
            onClicked: page.navigate(3)
        }
    }

    DesktopSetup {
        visible: page.running && page.temporaryLaunch
    }

    component QuickLink: Button {
        id: link
        required property string iconName
        required property string label
        required property string value

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 72
        horizontalPadding: page.narrow ? 10 : 16
        hoverEnabled: true
        Accessible.name: qsTr("%1，%2").arg(label).arg(value)

        background: Rectangle {
            radius: 10
            color: link.hovered ? "#222c3e" : "#181e2a"
            border.color: link.visualFocus ? "#8bb6ff" : (link.hovered ? "#415881" : "#293244")
        }

        contentItem: RowLayout {
            spacing: 12
            NavIcon {
                visible: !page.narrow
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                name: link.iconName
                strokeColor: "#93baff"
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    text: link.label
                    font.pixelSize: 12
                    color: "#a2b1cc"
                }
                Text {
                    text: link.value
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: "#eef3ff"
                }
            }
            Text {
                text: "›"
                font.pixelSize: 20
                color: "#92a7c9"
            }
        }
    }
}
