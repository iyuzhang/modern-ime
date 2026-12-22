#include "language-core/u_mode_resolver.h"

#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_set>

namespace modernime {
namespace {

struct ChaiziEntry {
    const char *key;
    const char *text;
    const char *pinyin;
};

struct SymbolCategory {
    const char *key;
    const char *alias;
    const char *label;
    std::vector<const char *> symbols;
};

constexpr ChaiziEntry kChaiziTable[] = {
    // Triple and quadruple identical components (叠字)
    {"jinjinjin", "鑫", "xīn"},      {"mumumu", "森", "sēn"},         {"shuishuishui", "淼", "miǎo"},
    {"huohuohuo", "焱", "yàn"},      {"tututu", "垚", "yáo"},         {"shishishi", "磊", "lěi"},
    {"ririri", "晶", "jīng"},        {"koukoukou", "品", "pǐn"},      {"renrenren", "众", "zhòng"},
    {"niuniuniu", "犇", "bēn"},      {"mamama", "骉", "biāo"},        {"quanquanquan", "猋", "biāo"},
    {"yangyangyang", "羴", "shān"},  {"yuyuyu", "鱻", "xiān"},        {"lulu", "奤", "hǎ"},
    {"lululu", "麤", "cū"},          {"maomaomao", "毳", "cuì"},      {"shoushoushou", "掱", "pá"},
    {"er'er'er", "聶", "niè"},       {"ererer", "聂", "niè"},         {"checheche", "轟", "hōng"},
    {"zhizhizhi", "矗", "chù"},      {"longlonglong", "龘", "dá"},    {"leileilei", "靐", "bìng"},
    {"xin'xin'xin", "惢", "suǒ"},    {"xinxinxin", "惢", "suǒ"},      {"baibaibai", "皛", "xiǎo"},
    {"shishishi", "歮", "sè"},       {"youyouyou", "叒", "ruò"},      {"youyouyouyou", "叕", "zhuó"},
    {"huohuohuohuo", "燚", "yì"},    {"riririri", "朤", "lǎng"},      {"yueyueyue", "朤", "lǎng"},
    {"xiangxiangxiang", "馫", "xīn"},{"fengfengfeng", "飍", "xiū"},  {"feifeifei", "飝", "fēi"},
    {"quan'quan'quan", "厵", "yuán"},{"caocaocao", "芔", "huì"},      {"sheshshe", "舙", "huà"},
    {"yanyanyan", "譶", "tà"},       {"zizizi", "孨", "zhuǎn"},       {"doudoudou", "鬬", "dòu"},
    // Double components (双字)
    {"mumu", "林", "lín"},           {"huohuo", "炎", "yán"},         {"renren", "从", "cóng"},
    {"tutu", "圭", "guī"},           {"koukou", "吕", "lǚ"},          {"riri", "昌", "chāng"},
    {"yueyue", "朋", "péng"},        {"xixi", "多", "duō"},           {"youyou", "双", "shuāng"},
    {"jiji", "喆", "zhé"},           {"baibai", "皕", "bì"},          {"shanshu", "屾", "shēn"},
    {"shanshan", "屾", "shēn"},      {"shuishui", "沝", "zhuǐ"},      {"jinjin", "鍂", "xīn"},
    {"yuyu", "珏", "jué"},           {"wangwang", "珏", "jué"},       {"chichi", "赫", "hè"},
    {"longlong", "龖", "dá"},        {"nvnv", "奻", "nuán"},          {"nannan", "奻", "nuán"},
    {"xuxu", "昍", "xuān"},          {"daidai", "槑", "méi"},         {"shishi", "吅", "xuān"},
    // Classic compound characters (会意与高频生僻字)
    {"riyue", "明", "míng"},         {"renmu", "休", "xiū"},          {"nvzi", "好", "hǎo"},
    {"buzheng", "歪", "wāi"},        {"xiaoda", "尖", "jiān"},        {"xiaotu", "尘", "chén"},
    {"yuyang", "鲜", "xiān"},        {"tianli", "男", "nán"},         {"riyi", "旦", "dàn"},
    {"muri", "杳", "yǎo"},           {"rimu", "杲", "gǎo"},           {"mingkong", "曌", "zhào"},
    {"riyuekong", "曌", "zhào"},     {"duixin", "怼", "duì"},         {"zhixin", "怼", "duì"},
    {"shanxin", "忐", "tǎn"},        {"xiaxin", "忑", "tè"},          {"shangxin", "忐", "tǎn"},
    {"buyong", "甭", "béng"},        {"buhui", "孬", "nāo"},          {"buhao", "孬", "nāo"},
    {"dalili", "夯", "hāng"},        {"dali", "夯", "hāng"},          {"jiuri", "旮", "gā"},
    {"rijiu", "旯", "lá"},           {"shangxia", "卡", "kǎ"},        {"shoumushou", "掰", "bāi"},
    {"shoufenshou", "掰", "bāi"},    {"heshou", "拿", "ná"},          {"shoumu", "看", "kàn"},
    {"rukou", "囧", "jiǒng"},        {"baba", "囧", "jiǒng"},         {"nannvnan", "嬲", "niǎo"},
    {"nvnannv", "嫐", "nǎo"},        {"zhiyao", "嘦", "jiào"},        {"buyao", "嫑", "biáo"},
    {"kaihuo", "烎", "yín"},         {"wangba", "兲", "tiān"},        {"taren", "怹", "tān"},
    {"taxin", "怹", "tān"},          {"nixin", "您", "nín"},          {"rushui", "汆", "cuān"},
    {"renshui", "氽", "tǔn"},        {"rumi", "籴", "dí"},            {"chumi", "粜", "tiào"},
    {"longtian", "龑", "yǎn"},       {"fangtu", "堃", "kūn"},         {"shitu", "堃", "kūn"},
    {"shiwei", "祎", "yī"},          {"huoxuan", "煊", "xuān"},       {"wangjing", "璟", "jǐng"},
    {"wangyue", "玥", "yuè"},        {"wangjun", "珺", "jùn"},        {"jinwang", "钰", "yù"},
    {"ritian", "昊", "hào"},         {"riwen", "旻", "mín"},          {"rili", "昱", "yù"},
    {"richeng", "晟", "shèng"},      {"gongniao", "鸿", "hóng"},      {"jiangniao", "鸿", "hóng"},
    {"zhuyou", "笁", "zhú"},         {"shanshi", "岩", "yán"},        {"shanren", "仙", "xiān"},
    {"renshan", "仙", "xiān"},       {"renyan", "信", "xìn"},         {"shougou", "拘", "jū"},
};

const std::vector<SymbolCategory> &symbolCategories() {
    static const std::vector<SymbolCategory> kCategories{
        {"jt", "jiantou", "箭头", {"→", "←", "↑", "↓", "↔", "↕", "⇒", "⇐", "⇔", "↗", "↘", "↖", "↙"}},
        {"sx", "shuxue", "数学", {"±", "×", "÷", "≠", "≈", "≤", "≥", "∞", "√", "∑", "∫", "∂", "∈", "∉", "∩", "∪", "⊂", "∅", "∀", "∃", "∴", "∵", "°", "‰"}},
        {"xh", "xuhao", "序号", {"①", "②", "③", "④", "⑤", "⑥", "⑦", "⑧", "⑨", "⑩", "⑴", "⑵", "⑶", "⑷", "⑸", "Ⅰ", "Ⅱ", "Ⅲ", "Ⅳ", "Ⅴ"}},
        {"gk", "xila", "希腊", {"α", "β", "γ", "δ", "ε", "ζ", "η", "θ", "λ", "μ", "ν", "ξ", "π", "ρ", "σ", "τ", "φ", "χ", "ψ", "ω", "Δ", "Σ", "Π", "Ω"}},
        {"fh", "fuhao", "符号", {"【", "】", "「", "」", "『", "』", "《", "》", "—", "…", "·", "✓", "✗", "✔", "✘", "★", "☆", "♥", "♦", "♠", "♣", "©", "®", "™", "§"}},
        {"dw", "danwei", "单位", {"℃", "℉", "㎡", "㎥", "㎏", "㎞", "㎜", "㎝", "㎎", "㎖", "¥", "$", "€", "£", "¢"}},
    };
    return kCategories;
}

bool isHexString(std::string_view text) {
    return !text.empty() && text.size() <= 6 &&
           std::all_of(text.begin(), text.end(), [](unsigned char ch) {
               return std::isxdigit(ch) != 0;
           });
}

void resolveUnicodeHex(std::string_view hex, size_t consumed, std::vector<Candidate> &out) {
    if (hex.size() < 2 || !isHexString(hex)) return;
    uint32_t codepoint = 0;
    for (char ch : hex) {
        codepoint <<= 4;
        if (ch >= '0' && ch <= '9') codepoint |= static_cast<uint32_t>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') codepoint |= static_cast<uint32_t>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') codepoint |= static_cast<uint32_t>(ch - 'A' + 10);
    }
    if (codepoint < 0x20 || (codepoint >= 0x7F && codepoint < 0xA0) ||
        codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        return;
    }
    const std::string utf8 = fcitx::utf8::UCS4ToUTF8(codepoint);
    if (utf8.empty()) return;
    char label[16];
    std::snprintf(label, sizeof(label), "U+%04X", codepoint);
    out.push_back({utf8, label, false, false, consumed});
}

void resolveSymbols(std::string_view query, size_t consumed, size_t limit,
                    std::unordered_set<std::string> &seen, std::vector<Candidate> &out) {
    for (const auto &category : symbolCategories()) {
        const std::string_view key(category.key);
        const std::string_view alias(category.alias);
        const bool match = (key == query || alias == query) ||
                           (query.size() >= 2 && (key.starts_with(query) || alias.starts_with(query)));
        if (!match) continue;
        for (const char *sym : category.symbols) {
            if (out.size() >= limit) return;
            if (seen.insert(sym).second) {
                out.push_back({sym, category.label, false, false, consumed});
            }
        }
    }
}

void resolveChaizi(std::string_view query, size_t consumed, size_t limit,
                   std::unordered_set<std::string> &seen, std::vector<Candidate> &out) {
    if (query.size() < 2) return;
    // Emit exact matches first so complete decompositions always rank #1.
    for (const auto &entry : kChaiziTable) {
        if (out.size() >= limit) return;
        if (std::string_view(entry.key) == query && seen.insert(entry.text).second) {
            out.push_back({entry.text, std::string("拆字 ") + entry.pinyin, false, false, consumed});
        }
    }
    for (const auto &entry : kChaiziTable) {
        if (out.size() >= limit) return;
        const std::string_view key(entry.key);
        if (key != query && key.starts_with(query) && seen.insert(entry.text).second) {
            out.push_back({entry.text, std::string("拆字 ") + entry.pinyin, false, false, consumed});
        }
    }
}

} // namespace

bool UModeResolver::isUModeInput(std::string_view input) {
    if (input.size() < 2 || input.front() != 'u') return false;
    if (input.starts_with("ux") && isHexString(input.substr(2))) return true;
    return std::all_of(input.begin() + 1, input.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '\'';
    });
}

std::vector<Candidate> UModeResolver::resolve(std::string_view input, size_t limit) {
    std::vector<Candidate> out;
    if (!isUModeInput(input) || limit == 0) return out;

    const auto body = input.substr(1);
    const size_t consumed = input.size();
    std::unordered_set<std::string> seen;

    if (body.size() >= 3 && body.front() == 'x') {
        resolveUnicodeHex(body.substr(1), consumed, out);
        for (const auto &item : out) seen.insert(item.text);
    }

    resolveSymbols(body, consumed, limit, seen, out);
    resolveChaizi(body, consumed, limit, seen, out);
    return out;
}

} // namespace modernime
