.pragma library

var themes = [
    {
        id: "midnight", name: QT_TRANSLATE_NOOP("CandidateThemes", "午夜蓝"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "深邃琉璃"), isDark: true,
        bgTop: "#1d2434", bgBottom: "#121722", border: "#4d6386",
        accent: "#6ea8ff", accent2: "#a78bfa", selTop: "#2b4269", selBottom: "#203252",
        preedit: "#c9d6ea", muted: "#90a3bf", candidate: "#dde6f5", selected: "#ffffff",
        badgeText: "#0b1220", motif: "", mascot: ""
    },
    {
        id: "aurora", name: QT_TRANSLATE_NOOP("CandidateThemes", "极光绿"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "清透极光"), isDark: true,
        bgTop: "#0f2c2f", bgBottom: "#0a1c24", border: "#3d8ba8",
        accent: "#4ef0c0", accent2: "#52a9ff", selTop: "#17484f", selBottom: "#123742",
        preedit: "#c7f2e7", muted: "#86b7ae", candidate: "#e0faf2", selected: "#ffffff",
        badgeText: "#06201c", motif: "", mascot: ""
    },
    {
        id: "cyber-neon", name: QT_TRANSLATE_NOOP("CandidateThemes", "赛博霓虹"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "青粉流光"), isDark: true,
        bgTop: "#121329", bgBottom: "#090a18", border: "#43d6f5",
        accent: "#38f2ff", accent2: "#ff4fd8", selTop: "#231e4d", selBottom: "#182c4a",
        preedit: "#c4efff", muted: "#8c99c4", candidate: "#e6f4ff", selected: "#ffffff",
        badgeText: "#090c1a", motif: "⚡", mascot: ""
    },
    {
        id: "sunset-glow", name: QT_TRANSLATE_NOOP("CandidateThemes", "晚霞流光"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "暖橘暮紫"), isDark: true,
        bgTop: "#2a182d", bgBottom: "#1a1021", border: "#c76b8f",
        accent: "#ff9a62", accent2: "#ff5e8e", selTop: "#522543", selBottom: "#3e1d36",
        preedit: "#fbd4cc", muted: "#be92a4", candidate: "#fcebe7", selected: "#ffffff",
        badgeText: "#240e19", motif: "◐", mascot: ""
    },
    {
        id: "obsidian-gold", name: QT_TRANSLATE_NOOP("CandidateThemes", "黑金流韵"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "沉稳鎏金"), isDark: true,
        bgTop: "#1a181c", bgBottom: "#0f0e11", border: "#9c7c40",
        accent: "#f3c969", accent2: "#d99b38", selTop: "#362c1c", selBottom: "#261f14",
        preedit: "#eadab8", muted: "#a6977d", candidate: "#f4ebd7", selected: "#fffaf0",
        badgeText: "#17130d", motif: "◆", mascot: ""
    },
    {
        id: "ink", name: QT_TRANSLATE_NOOP("CandidateThemes", "墨韵"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "温润雅致"), isDark: true,
        bgTop: "#2c2421", bgBottom: "#1d1715", border: "#7d604e",
        accent: "#e3b36e", accent2: "#d47f57", selTop: "#49372c", selBottom: "#3a2b22",
        preedit: "#e7cdb0", muted: "#b89f89", candidate: "#f0e1cf", selected: "#fff9ef",
        badgeText: "#1f1612", motif: "", mascot: ""
    },
    {
        id: "cloud", name: QT_TRANSLATE_NOOP("CandidateThemes", "云雾白"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "明亮专注"), isDark: false,
        bgTop: "#ffffff", bgBottom: "#eef4fb", border: "#bccbe0",
        accent: "#2563eb", accent2: "#0a78aa", selTop: "#dbeafe", selBottom: "#cbe3ff",
        preedit: "#475569", muted: "#505d6f", candidate: "#1e293b", selected: "#0f172a",
        badgeText: "#ffffff", motif: "", mascot: ""
    },
    {
        id: "crystal-sky", name: QT_TRANSLATE_NOOP("CandidateThemes", "晴空琉璃"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "冰蓝清透"), isDark: false,
        bgTop: "#f7fcff", bgBottom: "#e3f2ff", border: "#90c8f5",
        accent: "#2563eb", accent2: "#047c90", selTop: "#d2ecff", selBottom: "#bce1ff",
        preedit: "#3b6587", muted: "#445c71", candidate: "#173c5c", selected: "#0c2d4a",
        badgeText: "#ffffff", motif: "◇", mascot: ""
    },
    {
        id: "sakura", name: QT_TRANSLATE_NOOP("CandidateThemes", "樱花奶霜"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "柔粉甜美"), isDark: false,
        bgTop: "#fff9fb", bgBottom: "#ffebf2", border: "#f0acc3",
        accent: "#be476e", accent2: "#a15e75", selTop: "#ffd9e6", selBottom: "#ffc7db",
        preedit: "#91536a", muted: "#794d5d", candidate: "#542c3d", selected: "#9e274e",
        badgeText: "#ffffff", motif: "✿", mascot: ""
    },
    {
        id: "matcha", name: QT_TRANSLATE_NOOP("CandidateThemes", "抹茶团子"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "清新软糯"), isDark: false,
        bgTop: "#f9fcf5", bgBottom: "#e9f5dd", border: "#a5cc7f",
        accent: "#467e44", accent2: "#567c2e", selTop: "#d6ecc2", selBottom: "#c5e2ab",
        preedit: "#536e4d", muted: "#4d6049", candidate: "#26492e", selected: "#1e592d",
        badgeText: "#ffffff", motif: "●●●", mascot: ""
    },
    {
        id: "lavender", name: QT_TRANSLATE_NOOP("CandidateThemes", "葡萄苏打"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "梦幻轻盈"), isDark: false,
        bgTop: "#fbf9ff", bgBottom: "#efe8ff", border: "#bfa9f2",
        accent: "#7a5adc", accent2: "#895cbf", selTop: "#e2d4ff", selBottom: "#d4c1ff",
        preedit: "#695b94", muted: "#5c5276", candidate: "#342961", selected: "#5232a8",
        badgeText: "#ffffff", motif: "✦", mascot: ""
    },
    {
        id: "peach-soda", name: QT_TRANSLATE_NOOP("CandidateThemes", "蜜桃汽水"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "透亮元气"), isDark: false,
        bgTop: "#f5fcff", bgBottom: "#e1f6ff", border: "#8cd0e8",
        accent: "#197aa5", accent2: "#a85c51", selTop: "#cbeeff", selBottom: "#b8e4fc",
        preedit: "#446d81", muted: "#435e6b", candidate: "#21495c", selected: "#0c5c85",
        badgeText: "#ffffff", motif: "♡", mascot: ""
    },
    {
        id: "starlight", name: QT_TRANSLATE_NOOP("CandidateThemes", "星愿少女"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "动态角色·星光"), isDark: false,
        bgTop: "#fffaf8", bgBottom: "#ffeef3", border: "#eb9eb6",
        accent: "#c1466b", accent2: "#9a6444", selTop: "#ffdbe7", selBottom: "#ffc8da",
        preedit: "#764d5e", muted: "#74505d", candidate: "#472c38", selected: "#8f1943",
        badgeText: "#ffffff", motif: "✦", mascot: "anime-mascot.png"
    },
    {
        id: "moon-rabbit", name: QT_TRANSLATE_NOOP("CandidateThemes", "月兔少女"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "动态角色·月光"), isDark: false,
        bgTop: "#fcfaff", bgBottom: "#efe8ff", border: "#cdb5f2",
        accent: "#7e5dc4", accent2: "#8163aa", selTop: "#e3d6fc", selBottom: "#d5c4fa",
        preedit: "#6c5987", muted: "#5d526d", candidate: "#382d54", selected: "#4f368f",
        badgeText: "#ffffff", motif: "", mascot: "lunar-rabbit-mascot.png"
    },
    {
        id: "mint-cat", name: QT_TRANSLATE_NOOP("CandidateThemes", "薄荷猫咪"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "动态角色·抹茶"), isDark: false,
        bgTop: "#f5fff8", bgBottom: "#e0f7ea", border: "#8ad4ab",
        accent: "#288156", accent2: "#317e62", selTop: "#c4f0d8", selBottom: "#ade8c8",
        preedit: "#3f6e56", muted: "#416250", candidate: "#1c4a35", selected: "#125c39",
        badgeText: "#ffffff", motif: "", mascot: "mint-cat-mascot.png"
    },
    {
        id: "berry-bear", name: QT_TRANSLATE_NOOP("CandidateThemes", "莓果小熊"), subtitle: QT_TRANSLATE_NOOP("CandidateThemes", "动态角色·甜心"), isDark: false,
        bgTop: "#fffaf7", bgBottom: "#ffece3", border: "#f0b097",
        accent: "#b65538", accent2: "#a35f46", selTop: "#ffdad0", selBottom: "#ffc8b8",
        preedit: "#8b5a4b", muted: "#745148", candidate: "#57322a", selected: "#973325",
        badgeText: "#ffffff", motif: "", mascot: "strawberry-bear-mascot.png"
    }
]

function previewWords(count) {
    return ["可以", "刻意", "可疑", "可依", "科仪", "可意", "可议", "克意", "可一"].slice(0, count || 7)
}

function paletteFor(id) {
    return themes.find(function(item) { return item.id === id }) || themes[0]
}
