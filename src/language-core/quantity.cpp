#include "language-core/quantity.h"
#include "language-core/pinyin_engine.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace modernime {
namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }

bool identifiesItem(std::string_view prefix) {
    while (prefix.ends_with(' ') || prefix.ends_with(':') || prefix.ends_with("：")) {
        prefix.remove_suffix(prefix.ends_with("：") ? std::string_view("：").size() : 1);
    }
    for (std::string_view label : {"版本", "版本号", "型号", "编号", "序号", "订单号", "工号", "学号", "邮编"}) {
        if (prefix.ends_with(label)) return true;
    }
    return false;
}

bool isQuantity(std::string_view word, NumberContext context) {
    static const std::unordered_set<std::string_view> units{
        "个", "件", "项", "套", "批", "只", "条", "块", "张", "本", "册", "页", "篇", "封", "首", "句", "章",
        "笔", "段", "部", "种", "组", "对", "双", "头", "把", "根", "支", "颗", "片", "枚", "朵", "束",
        "台", "辆", "架", "艘", "站", "层", "楼", "幢", "桌", "所", "家", "栋", "座", "棵", "幅", "箱",
        "人", "名", "位", "户", "队", "次", "遍", "场", "轮", "届", "节", "门", "步", "趟", "杯", "瓶", "盒",
        "年", "月", "个月", "周", "星期", "天", "岁", "分", "秒",
        "小时", "分钟", "秒钟", "毫秒", "季度", "周年", "工作日", "钟头", "世纪", "年级",
        "元", "角", "块钱", "元钱", "美元", "欧元", "港元", "日元", "英镑", "万元", "亿元", "百", "千", "万", "亿",
        "米", "千米", "公里", "厘米", "毫米", "平方米", "平方公里", "平米", "公顷", "亩", "克", "千克",
        "公斤", "斤", "吨", "毫克", "升", "毫升", "度", "摄氏度", "瓦", "千瓦", "伏", "倍", "折", "成",
    };
    if (units.contains(word)) return true;
    if (context == NumberContext::Integer) {
        static const std::unordered_set<std::string_view> calendar{
            "号", "日", "点", "时", "点半", "点钟", "点整", "点一刻", "点三刻",
            "点零", "点一", "点二", "点三", "点四", "点五", "点六", "点七", "点八", "点九",
        };
        if (calendar.contains(word)) return true;
    }
    for (std::string_view ending : {"前", "后", "内", "半", "左右"}) {
        if (word.ends_with(ending) && units.contains(word.substr(0, word.size() - ending.size()))) return true;
    }
    return false;
}

} // namespace

NumberContext numberBeforeCaret(std::string_view text) {
    if (text.empty() || !digit(text.back())) return NumberContext::None;
    // Bound the scan even for clients that report an entire document.
    if (text.size() > 64) text.remove_prefix(text.size() - 64);
    auto result = NumberContext::Integer;
    const auto end = text.size();
    while (!text.empty()) {
        if (end - text.size() >= 32) return NumberContext::None;
        const auto prefix = text;
        const auto trailing = text.back();
        text.remove_suffix(1);
        if (digit(trailing)) continue;
        if (!text.empty() && digit(text.back())) {
            if (trailing == '.' && result == NumberContext::Integer) {
                result = NumberContext::Decimal;
                continue;
            }
            if (trailing == ',') continue;
        }
        if (std::isalnum(static_cast<unsigned char>(trailing)) ||
            std::string_view("_@#./").find(trailing) != std::string_view::npos) return NumberContext::None;
        if (identifiesItem(prefix)) return NumberContext::None;
        break;
    }
    return result;
}

std::string_view unitSymbol(std::string_view keys) {
    static const std::unordered_map<std::string_view, std::string_view> symbols{
        {"g", "g"}, {"kg", "kg"}, {"mg", "mg"}, {"t", "t"}, {"l", "L"}, {"ml", "mL"},
        {"km", "km"}, {"m", "m"}, {"cm", "cm"}, {"mm", "mm"}, {"nm", "nm"},
        {"h", "h"}, {"min", "min"}, {"s", "s"}, {"ms", "ms"}, {"ns", "ns"},
        {"hz", "Hz"}, {"khz", "kHz"}, {"mhz", "MHz"}, {"ghz", "GHz"},
        {"w", "W"}, {"kw", "kW"}, {"kwh", "kWh"}, {"wh", "Wh"}, {"mah", "mAh"},
        {"kb", "KB"}, {"mb", "MB"}, {"gb", "GB"}, {"tb", "TB"},
        {"kib", "KiB"}, {"mib", "MiB"}, {"gib", "GiB"}, {"tib", "TiB"},
        {"bps", "bps"}, {"kbps", "kbps"}, {"mbps", "Mbps"}, {"gbps", "Gbps"},
        {"px", "px"}, {"dpi", "dpi"}, {"fps", "fps"}, {"rpm", "rpm"},
    };
    const auto symbol = symbols.find(keys);
    return symbol == symbols.end() ? std::string_view{} : symbol->second;
}

void preferQuantity(PinyinDecodeResult &decoded, const PinyinEngine &engine,
                    std::string_view keys, NumberContext context) {
    auto &sentences = decoded.sentences;
    if (sentences.size() < 2 || keys.size() < 2 || context == NumberContext::None) return;
    const auto &first = sentences.front();
    if (first.literal || first.full_pinyin.empty() || first.consumed_input != keys.size()) return;
    const auto reading = first.full_pinyin;
    const auto matches = [&](const Candidate &word) {
        return word.full_pinyin == reading && word.consumed_input == keys.size() &&
               (isQuantity(word.text, context) || (reading == "hang" && word.text == "行"));
    };
    const auto found = std::find_if(sentences.begin(), sentences.end(), matches);
    if (found == sentences.end() || !engine.isCleanPinyinMatch(keys, found->text, reading)) return;
    // Keep alternatives such as 只 and 支 together, in language-model order.
    if (found != sentences.begin()) {
        found->source = CandidateSource::Quantity;
        decoded.top_sentence = found->text;
    }
    std::stable_partition(sentences.begin(), sentences.end(), matches);
}

} // namespace modernime
