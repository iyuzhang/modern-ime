import QtQuick 2.15
import QtQuick.Layouts 1.15

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)
    signal saveFuzzy(string flagName, bool checked)

    pageTitle: "输入"
    pageSubtitle: "配置拼音方案、标点行为、辅助功能与模糊音纠错"

    readonly property var schemeIds: [
        "full_pinyin", "shuangpin_xiaohe", "shuangpin_ziranma", "shuangpin_ms",
        "shuangpin_ziguang", "shuangpin_abc", "shuangpin_zhongwenzhixing", "shuangpin_pinyinjiajia"
    ]

    function schemeIndex() {
        const idx = schemeIds.indexOf(config.pinyin_scheme || "full_pinyin")
        return idx >= 0 ? idx : 0
    }
    function fuzzyChecked(name, fallbackValue) {
        if (!config.fuzzy_pinyin || config.fuzzy_pinyin[name] === undefined) return fallbackValue
        return config.fuzzy_pinyin[name] === true
    }

    component FieldLabel: Text {
        color: "#b7c4db"
        font.pixelSize: 12
        font.weight: Font.Medium
    }

    component ToggleRow: RowLayout {
        property string title: ""
        property string desc: ""
        property bool checked: false
        signal toggled(bool value)
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: title
                color: "#eef2fa"
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Text {
                visible: desc.length > 0
                Layout.fillWidth: true
                text: desc
                color: "#8190ab"
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
        }

        DarkSwitch {
            checked: parent.checked
            onToggled: parent.toggled(checked)
        }
    }

    SectionCard {
        title: "核心输入方式"
        subtitle: "智能标点在写中文时输出全角标点与成对引号，在小数点、时间、英文词和代码上下文自动保持半角（Ctrl+. 可随时切换）"

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 14
            rowSpacing: 6

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: "输入策略" }
                DarkComboBox {
                    Layout.fillWidth: true
                    model: ["智能混合（推荐）", "中文优先", "英文直输"]
                    currentIndex: page.config.input_mode === "chinese" ? 1 : (page.config.input_mode === "english" ? 2 : 0)
                    onActivated: page.saveField("input_mode", currentIndex === 1 ? "chinese" : (currentIndex === 2 ? "english" : "auto"))
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: "拼音方案" }
                DarkComboBox {
                    Layout.fillWidth: true
                    model: ["全拼", "小鹤双拼", "自然码双拼", "微软双拼", "紫光双拼", "智能ABC双拼", "中文之星双拼", "拼音加加双拼"]
                    currentIndex: page.schemeIndex()
                    onActivated: page.saveField("pinyin_scheme", page.schemeIds[currentIndex])
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: "标点符号" }
                DarkComboBox {
                    Layout.fillWidth: true
                    model: ["智能中英标点", "中文全角标点", "英文半角标点"]
                    currentIndex: page.config.punctuation_mode === "chinese" ? 1 : (page.config.punctuation_mode === "english" ? 2 : 0)
                    onActivated: page.saveField("punctuation_mode", currentIndex === 1 ? "chinese" : (currentIndex === 2 ? "english" : "smart"))
                }
            }
        }
    }

    SectionCard {
        title: "候选窗与显示"

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 20
            rowSpacing: 8

            ColumnLayout {
                Layout.preferredWidth: 200
                spacing: 6
                FieldLabel { text: "每页候选数" }
                DarkSpinBox {
                    from: 3
                    to: 9
                    suffix: "个"
                    value: page.config.candidate_count || 7
                    onValueModified: function(v) { page.saveField("candidate_count", v) }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                FieldLabel { text: "候选窗渲染方式" }
                DarkComboBox {
                    Layout.fillWidth: true
                    model: ["自动推荐（X11 现代悬浮窗 / Wayland 原生）", "始终使用现代悬浮窗", "始终使用 Fcitx 原生面板"]
                    currentIndex: page.config.candidate_ui_mode === "modern" ? 1 : (page.config.candidate_ui_mode === "native" ? 2 : 0)
                    onActivated: page.saveField("candidate_ui_mode", currentIndex === 1 ? "modern" : (currentIndex === 2 ? "native" : "auto"))
                }
            }
        }
    }

    SectionCard {
        title: "按键习惯与智能辅助"

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 28
            rowSpacing: 12

            ToggleRow {
                title: "单按 Shift 切换中英文"
                desc: "松开即切，Shift+字母等组合键不误触"
                checked: page.config.shift_tap_toggle !== false
                onToggled: function(v) { page.saveField("shift_tap_toggle", v) }
            }
            ToggleRow {
                title: "英文单词前缀补全"
                desc: "如输入 kuber 自动提示 kubernetes"
                checked: page.config.enable_english_completion !== false
                onToggled: function(v) { page.saveField("enable_english_completion", v) }
            }
            ToggleRow {
                title: "- / = 键快捷翻页"
                desc: "中文候选激活时生效，代码上下文自动避让"
                checked: page.config.minus_equal_page !== false
                onToggled: function(v) { page.saveField("minus_equal_page", v) }
            }
            ToggleRow {
                title: "日期 / 时间与 v / u 特殊模式"
                desc: "支持 rq、sj、v123 算式与全拼 u 拆字/符号"
                checked: page.config.enable_quick_expressions !== false
                onToggled: function(v) { page.saveField("enable_quick_expressions", v) }
            }
            ToggleRow {
                title: "[ / ] 键以词定字"
                desc: "快速选取当前高亮多字词的首字或尾字"
                checked: page.config.bracket_select_char !== false
                onToggled: function(v) { page.saveField("bracket_select_char", v) }
            }
            ToggleRow {
                title: "拼音 Emoji 表情候选"
                desc: "如 kaixin、huojian 等自动附带表情"
                checked: page.config.enable_emoji !== false
                onToggled: function(v) { page.saveField("enable_emoji", v) }
            }
            ToggleRow {
                title: "中英文与数字间自动补空格"
                desc: "中英混排时自动保持清晰排版间距"
                checked: page.config.insert_spacing !== false
                onToggled: function(v) { page.saveField("insert_spacing", v) }
            }
            ToggleRow {
                title: "拼音分词预编辑显示"
                desc: "在候选窗与输入框内展示清晰音节切分"
                checked: page.config.show_segmented_preedit !== false
                onToggled: function(v) { page.saveField("show_segmented_preedit", v) }
            }
            ToggleRow {
                title: "繁体中文输出"
                desc: "按 Ctrl+Shift+F 可在输入时随时切换"
                checked: page.config.traditional_chinese === true
                onToggled: function(v) { page.saveField("traditional_chinese", v) }
            }
            ToggleRow {
                title: "上屏后显示联想词预测"
                desc: "提交中文词后自动预测下一常见词"
                checked: page.config.enable_prediction === true
                onToggled: function(v) { page.saveField("enable_prediction", v) }
            }
            ToggleRow {
                title: "快捷键切换临时中文"
                desc: "智能混合模式下可用快捷键临时锁中文"
                checked: page.config.control_mode_toggle !== false
                onToggled: function(v) { page.saveField("control_mode_toggle", v) }
            }
        }
    }

    SectionCard {
        title: "智能纠错与模糊音"
        subtitle: "智能纠错推荐保持开启；模糊音按个人发音习惯按需勾选"

        RowLayout {
            Layout.fillWidth: true
            spacing: 24
            DarkCheckBox { text: "常见纠错 (gn / ng)"; checked: page.fuzzyChecked("common_typo", true); onToggled: page.saveFuzzy("common_typo", checked) }
            DarkCheckBox { text: "高级纠错 (换位 / 漏打)"; checked: page.fuzzyChecked("advanced_typo", true); onToggled: page.saveFuzzy("advanced_typo", checked) }
            DarkCheckBox { text: "ue = ve (lue → 略)"; checked: page.fuzzyChecked("ve_ue", true); onToggled: page.saveFuzzy("ve_ue", checked) }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#283246" }

        GridLayout {
            Layout.fillWidth: true
            columns: 4
            columnSpacing: 16
            rowSpacing: 6

            DarkCheckBox { text: "z = zh"; checked: page.fuzzyChecked("z_zh", false); onToggled: page.saveFuzzy("z_zh", checked) }
            DarkCheckBox { text: "c = ch"; checked: page.fuzzyChecked("c_ch", false); onToggled: page.saveFuzzy("c_ch", checked) }
            DarkCheckBox { text: "s = sh"; checked: page.fuzzyChecked("s_sh", false); onToggled: page.saveFuzzy("s_sh", checked) }
            DarkCheckBox { text: "l = n"; checked: page.fuzzyChecked("l_n", false); onToggled: page.saveFuzzy("l_n", checked) }
            DarkCheckBox { text: "f = h"; checked: page.fuzzyChecked("f_h", false); onToggled: page.saveFuzzy("f_h", checked) }
            DarkCheckBox { text: "an = ang"; checked: page.fuzzyChecked("an_ang", false); onToggled: page.saveFuzzy("an_ang", checked) }
            DarkCheckBox { text: "en = eng"; checked: page.fuzzyChecked("en_eng", false); onToggled: page.saveFuzzy("en_eng", checked) }
            DarkCheckBox { text: "in = ing"; checked: page.fuzzyChecked("in_ing", false); onToggled: page.saveFuzzy("in_ing", checked) }
            DarkCheckBox { text: "ian = iang"; checked: page.fuzzyChecked("ian_iang", false); onToggled: page.saveFuzzy("ian_iang", checked) }
            DarkCheckBox { text: "uan = uang"; checked: page.fuzzyChecked("uan_uang", false); onToggled: page.saveFuzzy("uan_uang", checked) }
            DarkCheckBox { text: "v = u (lu ↔ lü)"; checked: page.fuzzyChecked("v_u", false); onToggled: page.saveFuzzy("v_u", checked) }
            DarkCheckBox { text: "u = ou"; checked: page.fuzzyChecked("u_ou", false); onToggled: page.saveFuzzy("u_ou", checked) }
        }
    }
}
