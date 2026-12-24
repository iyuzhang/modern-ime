import QtQuick 2.15
import QtQuick.Layouts 1.15
import "PinyinSchemes.js" as Schemes

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)
    signal saveFuzzy(string flagName, bool checked)

    pageTitle: qsTr("输入")
    pageSubtitle: qsTr("配置拼音方案、标点、候选窗与模糊音纠错。")

    function schemeIndex() {
        const idx = Schemes.ids.indexOf(config.pinyin_scheme || "full_pinyin")
        return idx >= 0 ? idx : 0
    }
    function focusDisplayMode() {
        if (!visible) return
        displayMode.forceActiveFocus(Qt.TabFocusReason)
        page.reveal(displaySettings)
    }
    function fuzzyChecked(name, fallbackValue) {
        if (!config.fuzzy_pinyin || config.fuzzy_pinyin[name] === undefined) return fallbackValue
        return config.fuzzy_pinyin[name] === true
    }

    // The page can still be laying out the narrow column on first navigation.
    Connections {
        target: page.contentItem
        function onContentHeightChanged() {
            if (displayMode.activeFocus) page.reveal(displaySettings)
        }
    }

    component FuzzyCheck: DarkCheckBox {
        required property string flag
        property bool defaultOn: false
        checked: page.fuzzyChecked(flag, defaultOn)
        onToggled: page.saveFuzzy(flag, checked)
    }

    component FieldLabel: Text {
        color: "#b7c4db"
        font.pixelSize: 12
        font.weight: Font.Medium
    }

    component ToggleRow: RowLayout {
        id: row
        required property string title
        required property string desc
        required property string field
        property bool defaultOn: true
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: row.title
                color: "#eef2fa"
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Text {
                visible: row.desc.length > 0
                Layout.fillWidth: true
                text: row.desc
                color: "#9aabc9"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        DarkSwitch {
            Accessible.name: row.title
            Accessible.description: row.desc
            checked: page.config[row.field] === undefined ? row.defaultOn : page.config[row.field] === true
            onToggled: page.saveField(row.field, checked)
        }
    }

    SectionCard {
        title: qsTr("核心输入方式")
        subtitle: page.config.punctuation_toggle_hotkey === ""
                  ? qsTr("智能标点会保留小数点、时间与代码中的半角符号。切换快捷键已停用。")
                  : page.config.punctuation_mode === "smart"
                    ? qsTr("按 %1 依次切换到英文标点、中文标点，再回到智能标点。").arg(settings.formatHotkey(page.config.punctuation_toggle_hotkey))
                    : qsTr("按 %1 可在中文和英文标点之间切换。").arg(settings.formatHotkey(page.config.punctuation_toggle_hotkey))

        GridLayout {
            Layout.fillWidth: true
            columns: page.pageWidth < 560 ? 1 : 2
            columnSpacing: 14
            rowSpacing: 6

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: qsTr("输入策略") }
                DarkComboBox {
                    Accessible.name: qsTr("输入策略")
                    Layout.fillWidth: true
                    model: [qsTr("智能混合（推荐）"), qsTr("中文优先"), qsTr("英文直输")]
                    configuredIndex: page.config.input_mode === "chinese" ? 1 : (page.config.input_mode === "english" ? 2 : 0)
                    onActivated: page.saveField("input_mode", currentIndex === 1 ? "chinese" : (currentIndex === 2 ? "english" : "auto"))
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: qsTr("拼音方案") }
                DarkComboBox {
                    Accessible.name: qsTr("拼音方案")
                    Layout.fillWidth: true
                    model: [qsTr("全拼"), qsTr("小鹤双拼"), qsTr("自然码双拼"), qsTr("微软双拼"), qsTr("紫光双拼"), qsTr("智能ABC双拼"), qsTr("中文之星双拼"), qsTr("拼音加加双拼")]
                    configuredIndex: page.schemeIndex()
                    onActivated: page.saveField("pinyin_scheme", Schemes.ids[currentIndex])
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: qsTr("标点符号") }
                DarkComboBox {
                    Accessible.name: qsTr("标点符号")
                    Layout.fillWidth: true
                    model: [qsTr("智能中英标点"), qsTr("中文全角标点"), qsTr("英文半角标点")]
                    configuredIndex: page.config.punctuation_mode === "chinese" ? 1 : (page.config.punctuation_mode === "english" ? 2 : 0)
                    onActivated: page.saveField("punctuation_mode", currentIndex === 1 ? "chinese" : (currentIndex === 2 ? "english" : "smart"))
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: qsTr("数字键用途") }
                DarkComboBox {
                    id: digitPolicy
                    Accessible.name: qsTr("数字键用途")
                    Accessible.description: popup.visible && highlightedIndex >= 0 ? textAt(highlightedIndex) : digitHint.text
                    Layout.fillWidth: true
                    enabled: page.config.input_mode === "auto"
                    model: [qsTr("智能判断（推荐）"), qsTr("优先选词"), qsTr("优先输入数字")]
                    configuredIndex: page.config.digit_policy === "select" ? 1 : (page.config.digit_policy === "literal" ? 2 : 0)
                    onActivated: page.saveField("digit_policy", ["smart", "select", "literal"][currentIndex])
                }
            }
        }

        Text {
            id: digitHint
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            color: "#aebed8"
            font.pixelSize: 13
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: {
                if (!digitPolicy.enabled) return qsTr("切换到智能混合后，可设置数字键用途。")
                if (digitPolicy.currentIndex === 1)
                    return qsTr("按编号选词。要输入 qt6，先输入 qt，按 %1 提交原文，再按 6。").arg(settings.formatHotkey(page.config.commit_raw_hotkey || "Return"))
                if (digitPolicy.currentIndex === 2)
                    return qsTr("可以连续输入 foo2、x86 等名称。需要选词时，先移动高亮，再按编号。")
                return qsTr("显示编号时，按数字选词。显示「数字直输」时，数字会接在名称后面。")
            }
        }
    }

    SectionCard {
        id: displaySettings
        title: qsTr("候选窗与显示")

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 20
            rowSpacing: 8

            ColumnLayout {
                Layout.preferredWidth: page.narrow ? 138 : 200
                spacing: 6
                FieldLabel { text: qsTr("每页候选数") }
                DarkSpinBox {
                    Accessible.name: qsTr("每页候选数")
                    from: 3
                    to: 9
                    suffix: qsTr("个")
                    configuredValue: page.config.candidate_count || 7
                    onValueModified: function(v) { page.saveField("candidate_count", v) }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                FieldLabel { text: qsTr("候选窗渲染方式") }
                DarkComboBox {
                    id: displayMode
                    Accessible.name: qsTr("候选窗渲染方式")
                    Layout.fillWidth: true
                    model: [qsTr("自动（X11 自绘 / Wayland 原生）"), qsTr("X11 强制使用现代悬浮窗"), qsTr("始终使用 Fcitx 原生面板")]
                    configuredIndex: page.config.candidate_ui_mode === "modern" ? 1 : (page.config.candidate_ui_mode === "native" ? 2 : 0)
                    onActivated: page.saveField("candidate_ui_mode", currentIndex === 1 ? "modern" : (currentIndex === 2 ? "native" : "auto"))
                }
            }
        }
    }

    SectionCard {
        title: qsTr("按键习惯与智能辅助")

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: 28
            rowSpacing: 12

            ToggleRow {
                title: qsTr("单按 Shift 切换中英文")
                desc: qsTr("若左 Shift 被 Fcitx 用来切换输入法，请用右 Shift")
                field: "shift_tap_toggle"
            }
            ToggleRow {
                title: qsTr("英文单词前缀补全")
                desc: qsTr("智能混合模式下，输入 insta 可选择 install")
                field: "enable_english_completion"
            }
            ToggleRow {
                title: qsTr("- / = 键快捷翻页")
                desc: page.config.minus_equal_page === false
                      ? qsTr("智能混合时，用等号保留小写字母参数名")
                      : qsTr("智能混合时优先保留 x=、name= 等赋值")
                field: "minus_equal_page"
            }
            ToggleRow {
                title: qsTr("日期 / 时间与 v / u 特殊模式")
                desc: qsTr("试试 rq、sj 和 v(1+2)。全拼还可用 u 拆字或查符号")
                field: "enable_quick_expressions"
            }
            ToggleRow {
                title: qsTr("[ / ] 键以词定字")
                desc: page.config.bracket_select_char === false
                      ? qsTr("当前用于候选翻页")
                      : qsTr("快速选取当前高亮多字词的首字或尾字")
                field: "bracket_select_char"
            }
            ToggleRow {
                title: qsTr("拼音 Emoji 表情候选")
                desc: qsTr("如 kaixin、huojian 等自动附带表情")
                field: "enable_emoji"
            }
            ToggleRow {
                title: qsTr("中英文与数字间自动补空格")
                desc: qsTr("例如「版本 3.14 发布」。部分应用需手动加空格")
                field: "insert_spacing"
            }
            ToggleRow {
                title: qsTr("拼音分词预编辑显示")
                desc: qsTr("在候选窗中分隔音节，输入框保留原始拼音")
                field: "show_segmented_preedit"
            }
            ToggleRow {
                title: qsTr("离开输入框时提交未确认的内容")
                desc: page.config.commit_preedit_on_focus_out
                      ? qsTr("快速切换窗口时，部分应用可能同时写入拼音和选中的词")
                      : qsTr("切换窗口或输入框时取消未完成的输入。想保留拼音，请先按 %1").arg(settings.formatHotkey(page.config.commit_raw_hotkey || "Return"))
                field: "commit_preedit_on_focus_out"
                defaultOn: false
            }
            ToggleRow {
                title: qsTr("繁体中文输出")
                desc: page.config.traditional_toggle_hotkey === ""
                      ? qsTr("使用本机 OpenCC 转换，切换快捷键已停用")
                      : qsTr("使用本机 OpenCC 转换，可按 %1 切换").arg(settings.formatHotkey(page.config.traditional_toggle_hotkey || ""))
                field: "traditional_chinese"
                defaultOn: false
            }
            ToggleRow {
                title: qsTr("上屏后显示联想词预测")
                desc: qsTr("提交中文词后自动预测下一常见词")
                field: "enable_prediction"
                defaultOn: false
            }
            ToggleRow {
                title: qsTr("快捷键切换临时中文")
                desc: qsTr("在智能混合模式中按 %1 切换").arg(settings.formatHotkey(page.config.mode_toggle_hotkey || ""))
                field: "control_mode_toggle"
            }
        }
    }

    SectionCard {
        title: qsTr("智能纠错与模糊音")
        subtitle: qsTr("可分别开启纠错，并按发音习惯选择模糊音。")

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 3
            columnSpacing: 22
            rowSpacing: 4
            FuzzyCheck { text: qsTr("常见纠错 (gn / ng)"); flag: "common_typo"; defaultOn: true }
            FuzzyCheck { text: qsTr("高级纠错 (换位 / 漏打)"); flag: "advanced_typo"; defaultOn: true }
            FuzzyCheck { text: qsTr("ue = ve (lue → 略)"); flag: "ve_ue"; defaultOn: true }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#283246" }

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 3 : 4
            columnSpacing: 16
            rowSpacing: 6

            FuzzyCheck { text: "z = zh"; flag: "z_zh" }
            FuzzyCheck { text: "c = ch"; flag: "c_ch" }
            FuzzyCheck { text: "s = sh"; flag: "s_sh" }
            FuzzyCheck { text: "l = n"; flag: "l_n" }
            FuzzyCheck { text: "f = h"; flag: "f_h" }
            FuzzyCheck { text: "an = ang"; flag: "an_ang" }
            FuzzyCheck { text: "en = eng"; flag: "en_eng" }
            FuzzyCheck { text: "in = ing"; flag: "in_ing" }
            FuzzyCheck { text: "ian = iang"; flag: "ian_iang" }
            FuzzyCheck { text: "uan = uang"; flag: "uan_uang" }
            FuzzyCheck { text: "v = u (lu ↔ lü)"; flag: "v_u" }
            FuzzyCheck { text: "u = ou"; flag: "u_ou" }
        }
    }
}
