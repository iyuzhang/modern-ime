import QtQuick 2.15
import QtQuick.Layouts 1.15
import "KeyNames.js" as KeyNames

PageScroll {
    id: page
    required property var config
    signal saveField(string field, var value)
    signal saveFuzzy(string flagName, bool checked)

    pageTitle: "输入"
    pageSubtitle: "配置拼音方案、标点、候选窗与模糊音纠错。"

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
        title: "核心输入方式"
        subtitle: "智能标点会保留小数点、时间与代码中的半角符号。按 " + KeyNames.format(page.config.punctuation_toggle_hotkey) + " 可切换中英文标点。"

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 3
            columnSpacing: 14
            rowSpacing: 6

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                FieldLabel { text: "输入策略" }
                DarkComboBox {
                    Accessible.name: "输入策略"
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
                    Accessible.name: "拼音方案"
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
                    Accessible.name: "标点符号"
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
                Layout.preferredWidth: page.narrow ? 138 : 200
                spacing: 6
                FieldLabel { text: "每页候选数" }
                DarkSpinBox {
                    Accessible.name: "每页候选数"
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
                    Accessible.name: "候选窗渲染方式"
                    Layout.fillWidth: true
                    model: ["自动（X11 自绘 / Wayland 原生）", "始终使用现代悬浮窗", "始终使用 Fcitx 原生面板"]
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
            columns: page.narrow ? 1 : 2
            columnSpacing: 28
            rowSpacing: 12

            ToggleRow {
                title: "单按 Shift 切换中英文"
                desc: "松开即切，Shift+字母等组合键不误触"
                field: "shift_tap_toggle"
            }
            ToggleRow {
                title: "英文单词前缀补全"
                desc: "如输入 kuber 自动提示 kubernetes"
                field: "enable_english_completion"
            }
            ToggleRow {
                title: "- / = 键快捷翻页"
                desc: "中文候选激活时生效，代码上下文自动避让"
                field: "minus_equal_page"
            }
            ToggleRow {
                title: "日期 / 时间与 v / u 特殊模式"
                desc: "支持 rq、sj、v123 算式与全拼 u 拆字/符号"
                field: "enable_quick_expressions"
            }
            ToggleRow {
                title: "[ / ] 键以词定字"
                desc: "快速选取当前高亮多字词的首字或尾字"
                field: "bracket_select_char"
            }
            ToggleRow {
                title: "拼音 Emoji 表情候选"
                desc: "如 kaixin、huojian 等自动附带表情"
                field: "enable_emoji"
            }
            ToggleRow {
                title: "中英文与数字间自动补空格"
                desc: "中英混排时自动保持清晰排版间距"
                field: "insert_spacing"
            }
            ToggleRow {
                title: "拼音分词预编辑显示"
                desc: "在候选窗与输入框内展示清晰音节切分"
                field: "show_segmented_preedit"
            }
            ToggleRow {
                title: "繁体中文输出"
                desc: "需安装 OpenCC，可按 " + KeyNames.format(page.config.traditional_toggle_hotkey) + " 切换"
                field: "traditional_chinese"
                defaultOn: false
            }
            ToggleRow {
                title: "上屏后显示联想词预测"
                desc: "提交中文词后自动预测下一常见词"
                field: "enable_prediction"
                defaultOn: false
            }
            ToggleRow {
                title: "快捷键切换临时中文"
                desc: "在智能混合模式中按 " + KeyNames.format(page.config.mode_toggle_hotkey) + " 切换"
                field: "control_mode_toggle"
            }
        }
    }

    SectionCard {
        title: "智能纠错与模糊音"
        subtitle: "可分别开启纠错，并按发音习惯选择模糊音。"

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 3
            columnSpacing: 22
            rowSpacing: 4
            FuzzyCheck { text: "常见纠错 (gn / ng)"; flag: "common_typo"; defaultOn: true }
            FuzzyCheck { text: "高级纠错 (换位 / 漏打)"; flag: "advanced_typo"; defaultOn: true }
            FuzzyCheck { text: "ue = ve (lue → 略)"; flag: "ve_ue"; defaultOn: true }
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
