#include "language-core/chinese_numbers.h"

#include <array>
#include <vector>

namespace modernime {

std::string integerToChinese(uint64_t number, bool uppercase) {
    static constexpr std::array<const char *, 10> kLowerDigits{"零", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    static constexpr std::array<const char *, 10> kUpperDigits{"零", "壹", "贰", "叁", "肆", "伍", "陆", "柒", "捌", "玖"};
    static constexpr std::array<const char *, 4> kLowerSmall{"", "十", "百", "千"};
    static constexpr std::array<const char *, 4> kUpperSmall{"", "拾", "佰", "仟"};
    static constexpr std::array<const char *, 5> kBigUnits{"", "万", "亿", "兆", "京"};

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

} // namespace modernime
