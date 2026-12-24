#include "language-core/quantity.h"
#include "language-core/pinyin_engine.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

namespace modernime {
namespace {

bool digit(char c);
std::string_view labelBefore(std::string_view prefix);
bool identifiesItem(std::string_view prefix);
bool identifiesRoom(std::string_view prefix);
std::string_view collocation(std::string_view before, std::string_view after);
bool startsWithAny(std::string_view text, std::initializer_list<std::string_view> words);

} // namespace

QuantityHints::QuantityHints(std::string_view before, std::string_view after) {
    if (before.empty() || !digit(before.back())) return;
    // Bound the scan even for clients that report an entire document.
    if (before.size() > 64) before.remove_prefix(before.size() - 64);
    const auto original = before;
    const auto end = before.size();
    bool decimal = false;
    while (!before.empty()) {
        if (end - before.size() >= 32) return;
        const auto trailing = before.back();
        if (!digit(trailing)) {
            const bool betweenDigits = before.size() > 1 && digit(before[before.size() - 2]);
            if (betweenDigits && trailing == '.' && !decimal) {
                decimal = true;
            } else if (!betweenDigits || trailing != ',') {
                if (std::isalnum(static_cast<unsigned char>(trailing)) ||
                    std::string_view("_@#./").find(trailing) != std::string_view::npos ||
                    (betweenDigits && trailing == ':')) return;
                break;
            }
        }
        before.remove_suffix(1);
    }
    const auto length = end - before.size();
    const auto label = labelBefore(before);
    if (identifiesItem(label)) return;
    if (length >= 4 && (label.ends_with("用户") || label.ends_with("用戶"))) return;
    kind_ = decimal ? Kind::Decimal : before.ends_with("第") ? Kind::Ordinal
                    : length > 2 ? Kind::LargeInteger : Kind::Integer;
    preferred_ = collocation(label, after);
    if (preferred_.empty() && kind_ == Kind::LargeInteger && length <= 5 &&
        std::ranges::all_of(original.substr(before.size()), digit) && identifiesRoom(label)) {
        preferred_ = "室";
    }
}

QuantityHints QuantityHints::afterDigit() {
    // Avoid inferring an ordinal, magnitude or label from the final keystroke.
    QuantityHints hint;
    hint.kind_ = Kind::Unspecified;
    return hint;
}

std::string_view QuantityHints::unitSymbol(std::string_view keys) const {
    if (!active() || kind_ == Kind::Ordinal) return {};
    static const std::unordered_map<std::string_view, std::string_view> symbols{
        {"g", "g"}, {"kg", "kg"}, {"mg", "mg"}, {"t", "t"}, {"l", "L"}, {"ml", "mL"},
        {"km", "km"}, {"m", "m"}, {"cm", "cm"}, {"mm", "mm"}, {"nm", "nm"},
        {"h", "h"}, {"min", "min"}, {"s", "s"}, {"ms", "ms"}, {"ns", "ns"},
        {"hz", "Hz"}, {"khz", "kHz"}, {"mhz", "MHz"}, {"ghz", "GHz"},
        {"w", "W"}, {"kw", "kW"}, {"kwh", "kWh"}, {"wh", "Wh"}, {"mah", "mAh"},
        {"kb", "kB"}, {"mb", "MB"}, {"gb", "GB"}, {"tb", "TB"},
        {"kib", "KiB"}, {"mib", "MiB"}, {"gib", "GiB"}, {"tib", "TiB"},
        {"bps", "bps"}, {"kbps", "kbps"}, {"mbps", "Mbps"}, {"gbps", "Gbps"},
        {"px", "px"}, {"pt", "pt"}, {"dpi", "dpi"}, {"fps", "fps"}, {"rpm", "rpm"},
        {"db", "dB"}, {"pa", "Pa"}, {"kpa", "kPa"}, {"mpa", "MPa"},
    };
    const auto symbol = symbols.find(keys);
    return symbol == symbols.end() ? std::string_view{} : symbol->second;
}

void QuantityHints::rank(PinyinDecodeResult &decoded, const PinyinEngine &engine, std::string_view keys) const {
    auto &sentences = decoded.sentences;
    if (!active() || sentences.size() < 2 || keys.size() < 2) return;
    const auto &first = sentences.front();
    if (first.literal || first.full_pinyin.empty() || first.consumed_input != keys.size()) return;

    const auto reading = first.full_pinyin;
    const auto sameReading = [&](const Candidate &word) {
        return word.full_pinyin == reading && word.consumed_input == keys.size();
    };
    const auto unit = [&](const Candidate &word) {
        return sameReading(word) && isUnit(word.text, reading);
    };
    const auto findCharacter = [&](std::string_view characters) {
        if (characters.empty()) return sentences.end();
        return std::find_if(sentences.begin(), sentences.end(), [&](const Candidate &word) {
            return word.text.size() == 3 && characters.find(word.text) != std::string_view::npos && sameReading(word);
        });
    };

    // Resolve collisions using an existing noun before falling back to a general counter.
    auto best = findCharacter(preferred_);
    if (best == sentences.end()) best = findCharacter(usualCounter(reading));
    if (best == sentences.end()) best = std::find_if(sentences.begin(), sentences.end(), unit);
    if (best == sentences.end() || !engine.isCleanPinyinMatch(keys, best->text, reading)) return;
    if (best != sentences.begin()) {
        best->source = CandidateSource::Quantity;
        decoded.top_sentence = best->text;
        std::rotate(sentences.begin(), best, std::next(best));
    }
    // Keep alternatives such as 只 and 支 together, in language-model order.
    std::stable_partition(std::next(sentences.begin()), sentences.end(), unit);
}

std::string_view QuantityHints::usualCounter(std::string_view reading) const {
    if (kind_ == Kind::Ordinal) {
        if (reading == "ke") return "课";
        if (reading == "dai") return "代";
        if (reading == "ji") return "集";
        if (reading == "zhang") return "章";
        if (reading == "ren") return "任";
        if (reading == "jie") return "届";
    }
    if (kind_ == Kind::LargeInteger && reading == "bu") return "步";
    if (reading == "duo") return "多";
    if (reading == "li") return "里";
    if (reading == "ji") return "级";
    if (reading == "jian") return "件";
    if (reading == "sheng") return "升";
    return {};
}

bool QuantityHints::isUnit(std::string_view word, std::string_view reading) const {
    // Limit polyphones to their readings as counters or units.
    if (word == "时") return kind_ == Kind::Integer;
    if (word == "行") return reading == "hang";
    if (word == "折") return reading == "zhe" && kind_ != Kind::LargeInteger;
    if (word == "角") return reading == "jiao";
    if (word == "单") return reading == "dan";
    static const std::unordered_set<std::string_view> units{
        "个", "件", "项", "套", "批", "只", "条", "块", "张", "本", "册", "页", "篇", "封", "首", "句", "章",
        "笔", "段", "部", "餐", "粒", "种", "组", "对", "双", "头", "把", "根", "支", "颗", "片", "枚", "朵", "束",
        "份", "袋", "道", "级", "集", "帧", "间", "枝", "碗", "顿", "维", "声", "局", "次方",
        "台", "辆", "架", "艘", "列", "班", "回", "站", "层", "楼", "幢", "桌", "所", "家", "栋", "座", "棵", "幅", "箱",
        "人", "名", "位", "户", "队", "次", "遍", "场", "轮", "届", "节", "门", "步", "趟", "杯", "瓶", "盒",
        "年", "月", "个月", "周", "星期", "天", "岁", "分", "秒",
        "小时", "个半小时", "个半月", "分钟", "秒钟", "毫秒", "微秒", "纳秒", "季度", "周年", "工作日", "钟头", "世纪", "年级",
        "元", "镑", "块钱", "元钱", "美元", "欧元", "港元", "日元", "英镑", "万元", "亿元", "百", "千", "万", "亿",
        "米", "千米", "公里", "厘米", "毫米", "平方米", "平方公里", "平米", "公顷", "亩", "尺", "英尺", "英寸", "英里", "克", "千克",
        "公斤", "斤", "吨", "毫克", "升", "毫升", "度", "摄氏度", "瓦", "千瓦", "伏", "倍", "成",
        "伏特", "安培", "毫安", "毫安时", "瓦特", "赫兹", "千赫兹", "兆赫兹", "吉赫兹", "像素", "字节",
    };
    if (units.contains(word)) return true;
    if (kind_ != Kind::Decimal) {
        static const std::unordered_set<std::string_view> calendar{
            "号", "日", "点", "点半", "点钟", "点整", "点一刻", "点三刻",
            "点零", "点一", "点二", "点三", "点四", "点五", "点六", "点七", "点八", "点九",
        };
        if (calendar.contains(word)) return true;
    }
    if (word.ends_with("左右")) return units.contains(word.substr(0, word.size() - std::string_view("左右").size()));
    // Restrict temporal endings to intervals. In particular, do not turn 之后 into 只后.
    static const std::unordered_set<std::string_view> intervals{
        "年", "月", "个月", "周", "星期", "天", "小时", "分钟", "秒", "秒钟", "毫秒", "工作日", "季度",
    };
    if (word == "个半") return true;
    for (std::string_view ending : {"前", "后", "内", "半"}) {
        if (word.ends_with(ending)) return intervals.contains(word.substr(0, word.size() - ending.size()));
    }
    return false;
}

namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }

std::string_view labelBefore(std::string_view prefix) {
    while (prefix.ends_with(' ') || prefix.ends_with(':') || prefix.ends_with("：")) {
        prefix.remove_suffix(prefix.ends_with("：") ? std::string_view("：").size() : 1);
    }
    return prefix;
}

bool identifiesRoom(std::string_view prefix) {
    static constexpr std::string_view locations[]{
        "地址", "房号", "房號", "房间", "房間", "单元", "單元", "大厦", "大廈", "栋", "棟", "幢", "楼", "樓",
    };
    return std::ranges::any_of(locations, [prefix](std::string_view location) { return prefix.ends_with(location); });
}

bool identifiesItem(std::string_view prefix) {
    // Treat a number naming a specific item as part of the label.
    static constexpr std::string_view labels[]{
        "版本", "版本号", "型号", "编号", "序号", "订单号", "工号", "学号", "邮编", "账号", "帐号",
        "错误码", "返回码", "状态码", "验证码", "商品码", "条码", "单号", "订单", "工单", "包裹",
        "图", "表格", "选项", "方案", "套餐", "项目", "路线", "线路", "频道", "工位", "设备",
    };
    for (const auto label : labels) {
        if (prefix.ends_with(label)) return true;
    }
    return false;
}

std::string_view collocation(std::string_view before, std::string_view after) {
    // Return only constants. Never retain the surrounding text or a view into the client buffer.
    if (!after.empty()) {
        if (digit(after.front())) return "到至比加减乘除和";
        if (startsWithAny(after, {"前", "后", "内", "外"})) return "之以";
        if (startsWithAny(after, {"来", "上", "下"})) return "以";
        if (startsWithAny(after, {"多少", "什么", "谁", "不是", "否", "哪个"})) return "是";
        if (after.starts_with("班")) return "航";
        if (startsWithAny(after, {"元", "圆", "币", "金"})) return "美欧日港澳加韩";
        if (startsWithAny(after, {"方米", "方公里", "方千米"})) return "平立";
        if (after.starts_with("氏度")) return "摄华";
        if (after.starts_with("纪")) return "世";
        if (after.starts_with("间")) return "房餐";
        if (startsWithAny(after, {"面包", "吐司", "叶子", "药片", "芝士", "纸片"})) return "片";
        if (startsWithAny(after, {"米饭", "面条", "粥", "汤", "拉面", "米粉"})) return "碗";
        if (after.starts_with("里")) return "公英海";
        if (after.starts_with("斤")) return "公";
        if (startsWithAny(after, {"寸", "尺"})) return "英";
        if (startsWithAny(after, {"米", "升", "克"})) return "毫厘分千公微纳";
        if (startsWithAny(after, {"个", "种"})) return "多是";
        if (startsWithAny(after, {"年", "次", "名", "天", "岁"})) return "多";
        if (startsWithAny(after, {"客房", "房", "卧室", "教室", "单人房", "双人房", "办公室"})) return "间";
        if (startsWithAny(after, {"树", "松树", "果树", "小树", "幼苗", "白菜", "植物", "草"})) return "棵";
        if (startsWithAny(after, {"蛋", "鸡蛋", "星", "糖", "钻石", "心", "牙", "种子", "石子"})) return "颗";
        if (startsWithAny(after, {"饭", "午饭", "晚饭", "早餐", "午餐", "晚餐", "大餐"})) return "顿";
        if (startsWithAny(after, {"沙", "药", "花生", "花椒", "豆子", "子弹"})) return "粒";
        if (startsWithAny(after, {"面", "牛肉面", "馄饨"})) return "碗";
        if (startsWithAny(after, {"空间", "数组", "向量", "坐标", "图形", "模型", "动画"})) return "维";
        if (startsWithAny(after, {"电影", "手机", "小说", "影片", "作品", "电视剧"})) return "部";
        if (startsWithAny(after, {"水", "矿泉水", "啤酒", "饮料", "牛奶", "苹果", "水果"})) return "箱";
        if (startsWithAny(after, {"茶叶", "白酒", "肉", "黄金", "银子"})) return "两";
        if (startsWithAny(after, {"资料", "简历", "报告", "文件", "合同", "礼物"})) return "份";
        // Skip a single color adjective, as in 蓝色钢笔.
        if (after.size() > 6 && static_cast<unsigned char>(after.front()) >= 0xe4 &&
            static_cast<unsigned char>(after.front()) <= 0xe9 && after.substr(3).starts_with("色")) {
            after.remove_prefix(6);
        }
        if (startsWithAny(after, {"花", "鲜花", "玫瑰", "百合", "郁金香", "菊花"})) return "枝朵束";
        if (startsWithAny(after, {"云", "蘑菇", "白云"})) return "朵";
        if (startsWithAny(after, {"笔", "铅笔", "毛笔", "钢笔", "圆珠笔", "签字笔", "蜡笔", "队伍"})) return "支";
    }
    if (before.ends_with("天") && before.size() > 3 && digit(before[before.size() - 4])) return "夜";
    if (before.ends_with("打印") || before.ends_with("复印") || before.ends_with("备份")) return "份";
    if (before.ends_with("喊了") || before.ends_with("叫了") || before.ends_with("响了")) return "声";
    if (before.ends_with("满")) return "减";
    if (before.ends_with("增加") || before.ends_with("增长") || before.ends_with("翻了")) return "倍";
    return {};
}

bool startsWithAny(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [text](std::string_view word) { return text.starts_with(word); });
}

} // namespace
} // namespace modernime
