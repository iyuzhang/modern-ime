function previousPage() { return qsTranslate("CandidateLabels", "上一页") }
function nextPage() { return qsTranslate("CandidateLabels", "下一页") }

// Translates display hints without changing the candidate or its learning metadata.
function annotation(tag) {
    switch (tag) {
    case "定字": return qsTranslate("CandidateLabels", "定字")
    case "英文": return qsTranslate("CandidateLabels", "英文")
    case "开发词": return qsTranslate("CandidateLabels", "开发词")
    case "原文": return qsTranslate("CandidateLabels", "原文")
    case "代码": return qsTranslate("CandidateLabels", "代码")
    case "个人英文": return qsTranslate("CandidateLabels", "个人英文")
    case "终端原文": return qsTranslate("CandidateLabels", "终端原文")
    case "混输": return qsTranslate("CandidateLabels", "混输")
    case "纠错": return qsTranslate("CandidateLabels", "纠错")
    case "算式": return qsTranslate("CandidateLabels", "算式")
    case "等式": return qsTranslate("CandidateLabels", "等式")
    case "数字": return qsTranslate("CandidateLabels", "数字")
    case "大写": return qsTranslate("CandidateLabels", "大写")
    case "金额": return qsTranslate("CandidateLabels", "金额")
    case "日期": return qsTranslate("CandidateLabels", "日期")
    case "中文日期": return qsTranslate("CandidateLabels", "中文日期")
    case "时间": return qsTranslate("CandidateLabels", "时间")
    case "星期": return qsTranslate("CandidateLabels", "星期")
    case "单位": return qsTranslate("CandidateLabels", "单位")
    case "箭头": return qsTranslate("CandidateLabels", "箭头")
    case "数学": return qsTranslate("CandidateLabels", "数学")
    case "序号": return qsTranslate("CandidateLabels", "序号")
    case "希腊": return qsTranslate("CandidateLabels", "希腊")
    case "符号": return qsTranslate("CandidateLabels", "符号")
    case "固定词": return qsTranslate("CandidateLabels", "固定词")
    case "短语": return qsTranslate("CandidateLabels", "短语")
    case "个人词库": return qsTranslate("CandidateLabels", "个人词库")
    case "联想": return qsTranslate("CandidateLabels", "联想")
    case "拼音": return qsTranslate("CandidateLabels", "拼音")
    case "表情": return qsTranslate("CandidateLabels", "表情")
    }
    if (tag && tag.indexOf("拆字 ") === 0)
        return qsTranslate("CandidateLabels", "拆字 %1").arg(tag.substring(3))
    return tag
}
