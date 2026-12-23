#include "language-core/voice_format.h"
#include "language-core/chinese_numbers.h"

#include <QDate>
#include <QRegularExpression>
#include <QString>

#include <optional>

namespace modernime {
namespace {

constexpr QStringView kDigits = u"零一二三四五六七八九";

QString digits(QStringView text) {
    QString output;
    for (const auto ch : text) {
        const auto digit = ch == u'〇' ? 0 : kDigits.indexOf(ch);
        if (digit < 0) return {};
        output.append(QChar::fromLatin1(static_cast<char>('0' + digit)));
    }
    return output;
}

// Accepts only values that read back unambiguously, including internal zeros.
std::optional<int> integer(QStringView text) {
    if (text.isEmpty()) return std::nullopt;
    QString cleaned = text.toString();
    if (cleaned == u"两") return 2;
    cleaned.replace(QStringLiteral("两千"), QStringLiteral("二千"));
    cleaned.replace(QStringLiteral("两百"), QStringLiteral("二百"));
    int value = 0;
    int digit = 0;
    for (QChar ch : cleaned) {
        const int scale = ch == u'十' ? 10 : ch == u'百' ? 100 : ch == u'千' ? 1000 : 0;
        if (scale) {
            value += (digit ? digit : 1) * scale;
            digit = 0;
        } else {
            digit = static_cast<int>(kDigits.indexOf(ch));
            if (digit < 0) return std::nullopt;
        }
    }
    value += digit;
    if (value > 9999 || QString::fromStdString(integerToChinese(value, false)) != cleaned) return std::nullopt;
    return value;
}

QString decimal(QStringView text) {
    const auto dot = text.indexOf(u'点');
    const auto whole = integer(dot < 0 ? text : text.first(dot));
    if (!whole) return {};
    QString result = QString::number(*whole);
    if (dot < 0) return result;
    const auto fraction = digits(text.sliced(dot + 1));
    return fraction.isEmpty() ? QString{} : result + u'.' + fraction;
}

QString formatDate(const QRegularExpressionMatch &match) {
    const auto year = digits(match.capturedView(u"year"));
    const auto month = integer(match.capturedView(u"month"));
    const auto day = integer(match.capturedView(u"day"));
    if (!month || !day || !QDate::isValid(year.isEmpty() ? 2000 : year.toInt(), *month, *day)) return {};
    auto output = year.isEmpty() ? QString{} : year + u'年';
    return output + QString::number(*month) + u'月' + QString::number(*day) + match.captured(u"end");
}

QString formatTime(const QRegularExpressionMatch &match) {
    const auto hour = integer(match.capturedView(u"hour"));
    if (!hour || *hour > 23 || match.capturedLength(u"duration")) return {};
    auto minute = match.capturedView(u"minute");
    int offset = 0;
    if (minute == u"半") offset = 30;
    else if (minute == u"一刻") offset = 15;
    else if (minute == u"三刻") offset = 45;
    else {
        minute.chop(1);
        if (minute.size() == 2 && minute.startsWith(u'零')) minute = minute.sliced(1);
        const auto parsed = integer(minute);
        if (!parsed || *parsed > 59) return {};
        offset = *parsed;
    }
    return match.captured(u"period") + QString::number(*hour) + u':' + QString::number(offset).rightJustified(2, u'0');
}

QString render(const QRegularExpressionMatch &match) {
    if (match.capturedLength(u"period")) return formatTime(match);
    if (match.capturedLength(u"month")) return formatDate(match);
    if (match.capturedLength(u"yearOnly")) {
        auto year = digits(match.capturedView(u"yearOnly")) + u'年';
        if (!match.capturedLength(u"yearMonth")) return year;
        const auto month = integer(match.capturedView(u"yearMonth"));
        return month && *month >= 1 && *month <= 12 ? year + QString::number(*month) + u'月' : QString{};
    }
    if (match.capturedLength(u"percent")) {
        const auto value = decimal(match.capturedView(u"percent"));
        return value.isEmpty() ? QString{} : value + u'%';
    }
    const auto amount = match.capturedView(u"amount");
    if (amount.size() < 2 && amount != u"十") return {};
    const auto value = decimal(amount);
    return value.isEmpty() ? QString{} : value + match.captured(u"unit");
}

} // namespace

std::string formatVoiceNumbers(std::string_view transcript) {
    // Consume ambiguous durations with the clock time so they cannot match again as decimals.
    static const QRegularExpression pattern(
        QStringLiteral(R"(
            (?<period>早上|清晨|早晨|上午|中午|下午|傍晚|晚上|凌晨|今晚|明早|今早|明晚|北京时间)
            (?<hour>[零一二三四五六七八九十两]{1,3})[点时]
            (?!十分(?=\p{L})(?!到|见|开|出发|左右|之前|以后|前|后|至|集合|结束|在))
            (?<minute>半|一刻|三刻|[零一二三四五六七八九十]{1,3}分)(?<duration>钟|小时|时)?
          | (?<![0-9〇零一二三四五六七八九十百千万萬亿億兆两兩点點第之几幾])
            (?:
                (?:(?<year>[一二][〇零一二三四五六七八九]{3})年)?
                (?<month>[一二三四五六七八九十]{1,3})月
                (?<day>[一二三四五六七八九十]{1,3})(?<end>日|号)(?!元|线)
              | (?<yearOnly>[一二][〇零一二三四五六七八九]{3})年(?:(?<yearMonth>[一二三四五六七八九十]{1,3})月)?
              | 百分之(?<percent>[零一二三四五六七八九十百千两]{1,9}(?:点[零一二三四五六七八九]{1,6})?)
                (?=$|[\s，。；、：！？…）”’」,.!:;?)]|的|左右|以上|以下|以内|上下|是|为|到百分之|至百分之)
              | (?<amount>[零一二三四五六七八九十百千两]{1,9}?(?:点[零一二三四五六七八九]{1,6})?)
                (?<unit>平方公里|平方米|立方米|公里|千米|厘米|毫米|米(?!饭|粉|色|兰|线)|公斤|千克|毫克|毫升|摄氏度|华氏度|千瓦|毫秒|分钟|小时|秒)
            )
        )"), QRegularExpression::ExtendedPatternSyntaxOption);
    const auto text = QString::fromUtf8(transcript.data(), static_cast<qsizetype>(transcript.size()));
    auto matches = pattern.globalMatch(text);
    QString result;
    qsizetype offset = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        const auto formatted = render(match);
        if (formatted.isEmpty()) continue;
        result.append(QStringView(text).sliced(offset, match.capturedStart() - offset));
        result.append(formatted);
        offset = match.capturedEnd();
    }
    result.append(QStringView(text).sliced(offset));
    return result.toStdString();
}
} // namespace modernime
