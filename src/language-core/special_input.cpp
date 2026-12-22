#include "language-core/special_input.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <unordered_map>

namespace modernime {
namespace {

std::tm currentLocalTime(std::optional<std::tm> nowOverride) {
    if (nowOverride) return *nowOverride;
    const auto now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    return local;
}

std::string formatTwoDigits(int value) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%02d", value);
    return buffer;
}

std::string integerToChinese(uint64_t number, bool uppercase) {
    static constexpr std::array<const char *, 10> kLowerDigits{"零", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    static constexpr std::array<const char *, 10> kUpperDigits{"零", "壹", "贰", "叁", "肆", "伍", "陆", "柒", "捌", "玖"};
    static constexpr std::array<const char *, 4> kLowerSmall{"", "十", "百", "千"};
    static constexpr std::array<const char *, 4> kUpperSmall{"", "拾", "佰", "仟"};
    static constexpr std::array<const char *, 4> kBigUnits{"", "万", "亿", "兆"};

    const auto &digits = uppercase ? kUpperDigits : kLowerDigits;
    const auto &smallUnits = uppercase ? kUpperSmall : kLowerSmall;
    if (number == 0) return digits[0];

    std::vector<uint32_t> sections;
    while (number > 0) {
        sections.push_back(static_cast<uint32_t>(number % 10'000));
        number /= 10'000;
    }

    std::string result;
    bool needZero = false;
    for (size_t idx = sections.size(); idx-- > 0;) {
        const uint32_t section = sections[idx];
        if (section == 0) {
            if (!result.empty()) needZero = true;
            continue;
        }
        if (needZero || (!result.empty() && section < 1'000)) {
            result += digits[0];
            needZero = false;
        }

        std::array<uint32_t, 4> d{
            (section / 1000) % 10,
            (section / 100) % 10,
            (section / 10) % 10,
            section % 10,
        };
        const auto sectionStart = result.size();
        bool sectionZero = false;
        for (size_t pos = 0; pos < 4; ++pos) {
            if (d[pos] == 0) {
                if (result.size() > sectionStart) sectionZero = true;
                continue;
            }
            if (sectionZero) {
                result += digits[0];
                sectionZero = false;
            }
            const bool omitLeadingOneTen = !uppercase && idx == sections.size() - 1 && pos == 2 && d[0] == 0 && d[1] == 0 && d[2] == 1;
            if (!omitLeadingOneTen) result += digits[d[pos]];
            result += smallUnits[3 - pos];
        }
        if (idx < kBigUnits.size()) result += kBigUnits[idx];
    }
    return result;
}

std::string formatDecimalChinese(std::string_view intPart, std::string_view fracPart, bool uppercase) {
    static constexpr std::array<const char *, 10> kLowerDigits{"零", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    static constexpr std::array<const char *, 10> kUpperDigits{"零", "壹", "贰", "叁", "肆", "伍", "陆", "柒", "捌", "玖"};
    const auto &digits = uppercase ? kUpperDigits : kLowerDigits;

    uint64_t integerVal = 0;
    for (char ch : intPart) {
        if (integerVal > 999'999'999'999ULL) return {};
        integerVal = integerVal * 10 + static_cast<uint64_t>(ch - '0');
    }
    std::string result = integerToChinese(integerVal, uppercase);
    if (!fracPart.empty()) {
        result += "点";
        for (char ch : fracPart) result += digits[static_cast<size_t>(ch - '0')];
    }
    return result;
}

std::string formatCurrencyChinese(std::string_view intPart, std::string_view fracPart) {
    static constexpr std::array<const char *, 10> kUpperDigits{"零", "壹", "贰", "叁", "肆", "伍", "陆", "柒", "捌", "玖"};
    uint64_t integerVal = 0;
    for (char ch : intPart) {
        if (integerVal > 999'999'999'999ULL) return {};
        integerVal = integerVal * 10 + static_cast<uint64_t>(ch - '0');
    }
    std::string result = integerToChinese(integerVal, true) + "元";
    if (fracPart.empty()) {
        result += "整";
        return result;
    }
    const int jiao = fracPart.size() >= 1 ? (fracPart[0] - '0') : 0;
    const int fen = fracPart.size() >= 2 ? (fracPart[1] - '0') : 0;
    if (jiao == 0 && fen == 0) {
        result += "整";
        return result;
    }
    if (jiao > 0) {
        result += kUpperDigits[static_cast<size_t>(jiao)];
        result += "角";
    } else {
        result += "零";
    }
    if (fen > 0) {
        result += kUpperDigits[static_cast<size_t>(fen)];
        result += "分";
    }
    return result;
}

std::string yearToChinese(int year) {
    static constexpr std::array<const char *, 10> kYearDigits{"〇", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    std::string raw = std::to_string(year);
    std::string result;
    for (char ch : raw) result += kYearDigits[static_cast<size_t>(ch - '0')];
    return result;
}

std::optional<std::vector<Candidate>> tryParseVDate(std::string_view expr, size_t consumed) {
    if (expr.size() < 8 || expr.size() > 10 || expr.find_first_of(".-/") != 4) return std::nullopt;
    const auto separator = expr.find(expr[4], 5);
    if (separator != 6 && separator != 7) return std::nullopt;
    if (expr.size() - separator > 3) return std::nullopt;

    const auto parseField = [](std::string_view field) {
        unsigned value = 0;
        const auto end = field.data() + field.size();
        auto [ptr, error] = std::from_chars(field.data(), end, value);
        return error == std::errc{} && ptr == end ? value : 0U;
    };
    const int year = static_cast<int>(parseField(expr.substr(0, 4)));
    const auto month = parseField(expr.substr(5, separator - 5));
    const auto day = parseField(expr.substr(separator + 1));
    if (year < 1000 || !(std::chrono::year(year) / month / day).ok()) return std::nullopt;

    std::vector<Candidate> result;
    result.push_back({std::to_string(year) + "年" + std::to_string(month) + "月" + std::to_string(day) + "日", "日期", false, false, consumed});
    result.push_back({yearToChinese(year) + "年" + integerToChinese(static_cast<uint64_t>(month), false) + "月" +
                          integerToChinese(static_cast<uint64_t>(day), false) + "日",
                      "中文日期", false, false, consumed});
    return result;
}

class ArithmeticParser {
public:
    explicit ArithmeticParser(std::string_view input) : input_(input) {}

    std::optional<double> parse() {
        // Bound recursive nesting of parentheses and unary minus in untrusted input.
        std::optional<double> result;
        if (input_.size() <= 512) {
            const auto value = parseExpression();
            if (value && pos_ == input_.size() && std::isfinite(*value)) result = *value;
        }
        return result;
    }

private:
    std::optional<double> parseExpression() {
        auto left = parseTerm();
        if (!left) return std::nullopt;
        while (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
            const char op = input_[pos_++];
            auto right = parseTerm();
            if (!right) return std::nullopt;
            left = (op == '+') ? (*left + *right) : (*left - *right);
        }
        return left;
    }

    std::optional<double> parseTerm() {
        auto left = parseFactor();
        if (!left) return std::nullopt;
        while (pos_ < input_.size() && (input_[pos_] == '*' || input_[pos_] == '/')) {
            const char op = input_[pos_++];
            auto right = parseFactor();
            if (!right) return std::nullopt;
            if (op == '/') {
                if (*right == 0) return std::nullopt;
                left = *left / *right;
            } else {
                left = *left * *right;
            }
        }
        return left;
    }

    std::optional<double> parseFactor() {
        if (pos_ >= input_.size()) return std::nullopt;
        if (input_[pos_] == '(') {
            ++pos_;
            auto inner = parseExpression();
            if (!inner || pos_ >= input_.size() || input_[pos_] != ')') return std::nullopt;
            ++pos_;
            return inner;
        }
        if (input_[pos_] == '-') {
            ++pos_;
            auto inner = parseFactor();
            return inner ? std::optional<double>(-*inner) : std::nullopt;
        }
        return parseNumber();
    }

    std::optional<double> parseNumber() {
        double value = 0;
        const auto [ptr, error] = std::from_chars(input_.data() + pos_, input_.data() + input_.size(),
                                                   value, std::chars_format::fixed);
        if (error != std::errc{} || !std::isfinite(value)) return std::nullopt;
        pos_ = static_cast<size_t>(ptr - input_.data());
        return value;
    }

    std::string_view input_;
    size_t pos_ = 0;
};

std::string formatDouble(double value) {
    if (std::trunc(value) == value && std::abs(value) < (1ULL << std::numeric_limits<double>::digits)) {
        return std::to_string(static_cast<int64_t>(value));
    }
    std::array<char, 64> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                      std::chars_format::general, std::numeric_limits<double>::digits10);
    return std::string(buffer.data(), result.ptr);
}

const std::unordered_map<std::string_view, std::vector<std::string_view>> &emojiTable() {
    static const std::unordered_map<std::string_view, std::vector<std::string_view>> kTable{
        {"kaixin", {"😊", "😄"}},     {"gaoxing", {"😄", "😊"}},   {"haha", {"😄", "😂"}},
        {"xiao", {"😂", "😊"}},       {"daxiao", {"😂", "🤣"}},    {"ku", {"😭", "😢"}},
        {"shangxin", {"😢", "😔"}},   {"shengqi", {"😠", "😡"}},   {"jingya", {"😮", "😲"}},
        {"haixiu", {"😳", "😊"}},     {"wuyu", {"😑", "🙄"}},      {"sikao", {"🤔"}},
        {"kun", {"😴", "😪"}},        {"shuijiao", {"😴"}},        {"ai", {"❤️", "🥰"}},
        {"aixin", {"❤️", "💖"}},      {"xin", {"❤️", "💙"}},       {"xihuan", {"😍", "❤️"}},
        {"zan", {"👍", "👏"}},        {"dianzan", {"👍"}},         {"bang", {"👍", "🎉"}},
        {"lihai", {"👍", "🔥"}},      {"ok", {"👌"}},              {"haode", {"👌", "👍"}},
        {"xiexie", {"🙏", "💐"}},     {"ganxie", {"🙏"}},          {"jiayou", {"💪", "🔥"}},
        {"guzhang", {"👏"}},          {"woshou", {"🤝"}},          {"qingzhu", {"🎉", "🥳"}},
        {"shengri", {"🎂", "🎉"}},    {"liwu", {"🎁"}},            {"huo", {"🔥"}},
        {"shandian", {"⚡"}},          {"taiyang", {"☀️"}},         {"yueliang", {"🌙"}},
        {"xingxing", {"⭐", "✨"}},   {"caihong", {"🌈"}},         {"xiayu", {"🌧️"}},
        {"xiaxue", {"❄️"}},           {"hua", {"🌸", "🌹"}},       {"meigui", {"🌹"}},
        {"yinghua", {"🌸"}},          {"mao", {"🐱"}},             {"maomi", {"🐱"}},
        {"gou", {"🐶"}},              {"gougou", {"🐶"}},          {"xiongmao", {"🐼"}},
        {"tuzi", {"🐰"}},             {"xiong", {"🐻"}},           {"long", {"🐉"}},
        {"kafei", {"☕"}},             {"naicha", {"🧋"}},          {"cha", {"🍵"}},
        {"pijiu", {"🍺"}},            {"ganbei", {"🍻"}},          {"dangao", {"🍰"}},
        {"pingguo", {"🍎"}},          {"xigua", {"🍉"}},           {"miantiao", {"🍜"}},
        {"huoguo", {"🍲"}},           {"chenggong", {"✅"}},       {"wancheng", {"✅"}},
        {"shibai", {"❌"}},           {"cuowu", {"❌"}},           {"jinggao", {"⚠️"}},
        {"zhuyi", {"⚠️"}},            {"tishi", {"💡"}},           {"linggan", {"💡"}},
        {"huojian", {"🚀"}},          {"feiji", {"✈️"}},           {"qiche", {"🚗"}},
        {"diannao", {"💻"}},          {"shouji", {"📱"}},          {"jianpan", {"⌨️"}},
        {"wenjian", {"📄", "📁"}},    {"wenjianjia", {"📁"}},      {"suo", {"🔒"}},
        {"yaoshi", {"🔑"}},           {"shijian", {"⏰"}},         {"rili", {"📅"}},
        {"youjian", {"📧"}},          {"dianhua", {"📞"}},         {"yinyue", {"🎵"}},
        {"shu", {"📖", "📚"}},        {"qian", {"💰"}},            {"hongbao", {"🧧"}},
        {"jiangbei", {"🏆"}},         {"jinpai", {"🥇"}},          {"mubiao", {"🎯"}},
        {"bug", {"🐛"}},              {"daima", {"💻"}},           {"shezhi", {"⚙️"}},
    };
    return kTable;
}

} // namespace

bool SpecialInputResolver::isVModeInput(std::string_view input) {
    if (input.size() < 2 || input.front() != 'v') return false;
    const unsigned char second = static_cast<unsigned char>(input[1]);
    if (!std::isdigit(second) && second != '(') return false;
    // Let identifiers such as v2ray leave the numeric expression as soon as a letter is typed.
    return input.find_first_not_of("0123456789+-*/.()", 2) == std::string_view::npos;
}

std::vector<Candidate> SpecialInputResolver::resolveVMode(std::string_view input) {
    if (!isVModeInput(input)) return {};
    const auto expr = input.substr(1);
    const size_t consumed = input.size();
    std::vector<Candidate> result;

    if (const auto dateCandidates = tryParseVDate(expr, consumed)) {
        result.insert(result.end(), dateCandidates->begin(), dateCandidates->end());
    }

    const bool hasOperator = expr.find_first_of("+-*/()") != std::string_view::npos;
    if (hasOperator) {
        ArithmeticParser parser(expr);
        if (const auto evaluated = parser.parse()) {
            const auto valueText = formatDouble(*evaluated);
            result.push_back({valueText, "算式", false, false, consumed});
            result.push_back({std::string(expr) + "=" + valueText, "等式", false, false, consumed});
        }
    }

    // Check plain non-negative number (integer or decimal).
    const size_t dotPos = expr.find('.');
    const bool validNumber = !expr.empty() && expr.find('.', dotPos == std::string_view::npos ? expr.size() : dotPos + 1) == std::string_view::npos &&
                             std::all_of(expr.begin(), expr.end(), [](unsigned char ch) { return std::isdigit(ch) || ch == '.'; }) &&
                             expr.front() != '.' && expr.back() != '.';
    if (validNumber) {
        const auto intPart = dotPos == std::string_view::npos ? expr : expr.substr(0, dotPos);
        const auto fracPart = dotPos == std::string_view::npos ? std::string_view{} : expr.substr(dotPos + 1);
        if (const auto lower = formatDecimalChinese(intPart, fracPart, false); !lower.empty()) {
            result.push_back({lower, "数字", false, false, consumed});
        }
        if (const auto upper = formatDecimalChinese(intPart, fracPart, true); !upper.empty()) {
            result.push_back({upper, "大写", false, false, consumed});
        }
        if (fracPart.size() <= 2) {
            if (const auto currency = formatCurrencyChinese(intPart, fracPart); !currency.empty()) {
                result.push_back({currency, "金额", false, false, consumed});
            }
        }
    }

    return result;
}

std::vector<Candidate> SpecialInputResolver::resolveQuickExpressions(std::string_view input,
                                                                     std::optional<std::tm> nowOverride) {
    const size_t consumed = input.size();
    if (input == "rq" || input == "riqi" || input == "date") {
        const auto local = currentLocalTime(nowOverride);
        const int year = local.tm_year + 1900;
        const int month = local.tm_mon + 1;
        const int day = local.tm_mday;
        return {
            {std::to_string(year) + "年" + std::to_string(month) + "月" + std::to_string(day) + "日", "日期", false, false, consumed},
            {std::to_string(year) + "-" + formatTwoDigits(month) + "-" + formatTwoDigits(day), "日期", false, false, consumed},
            {std::to_string(year) + "/" + formatTwoDigits(month) + "/" + formatTwoDigits(day), "日期", false, false, consumed},
        };
    }
    if (input == "sj" || input == "shijian" || input == "time") {
        const auto local = currentLocalTime(nowOverride);
        const auto hh = formatTwoDigits(local.tm_hour);
        const auto mm = formatTwoDigits(local.tm_min);
        const auto ss = formatTwoDigits(local.tm_sec);
        return {
            {hh + ":" + mm, "时间", false, false, consumed},
            {hh + ":" + mm + ":" + ss, "时间", false, false, consumed},
        };
    }
    if (input == "xq" || input == "xingqi" || input == "week") {
        static constexpr std::array<const char *, 7> kWeekdayFull{"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
        static constexpr std::array<const char *, 7> kWeekdayShort{"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
        const auto local = currentLocalTime(nowOverride);
        const size_t wday = (local.tm_wday >= 0 && local.tm_wday < 7) ? static_cast<size_t>(local.tm_wday) : 0;
        return {
            {kWeekdayFull[wday], "星期", false, false, consumed},
            {kWeekdayShort[wday], "星期", false, false, consumed},
        };
    }
    return {};
}

std::vector<Candidate> SpecialInputResolver::resolveEmoji(std::string_view input) {
    const auto &table = emojiTable();
    const auto found = table.find(input);
    if (found == table.end()) return {};
    std::vector<Candidate> result;
    result.reserve(found->second.size());
    for (const auto emoji : found->second) {
        result.push_back({std::string(emoji), "表情", false, false, input.size()});
    }
    return result;
}

std::string SpecialInputResolver::expandPhraseMacros(std::string_view text,
                                                     std::optional<std::tm> nowOverride) {
    if (text.find('{') == std::string_view::npos) return std::string(text);
    const auto local = currentLocalTime(nowOverride);
    const int year = local.tm_year + 1900;
    const int month = local.tm_mon + 1;
    const int day = local.tm_mday;
    const auto dateIso = std::to_string(year) + "-" + formatTwoDigits(month) + "-" + formatTwoDigits(day);
    const auto dateCn = std::to_string(year) + "年" + std::to_string(month) + "月" + std::to_string(day) + "日";
    const auto timeHm = formatTwoDigits(local.tm_hour) + ":" + formatTwoDigits(local.tm_min);
    const auto dateTime = dateIso + " " + timeHm;
    static constexpr std::array<const char *, 7> kWeekdayFull{
        "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
    const size_t wday = (local.tm_wday >= 0 && local.tm_wday < 7) ? static_cast<size_t>(local.tm_wday) : 0;

    std::string result(text);
    const auto replaceAll = [&result](std::string_view token, std::string_view replacement) {
        size_t pos = 0;
        while ((pos = result.find(token, pos)) != std::string::npos) {
            result.replace(pos, token.size(), replacement);
            pos += replacement.size();
        }
    };
    replaceAll("{datetime}", dateTime);
    replaceAll("{date_cn}", dateCn);
    replaceAll("{date}", dateIso);
    replaceAll("{time}", timeHm);
    replaceAll("{week}", kWeekdayFull[wday]);
    return result;
}

} // namespace modernime
