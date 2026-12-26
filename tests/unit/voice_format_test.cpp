#include "contracts/contracts.h"
#include "language-core/chinese_numbers.h"
#include "language-core/voice_format.h"

#include <catch2/catch_test_macros.hpp>

using namespace modernime;

TEST_CASE("Mandarin dictation formats explicit dates and clock times") {
    CHECK(formatVoiceNumbers("二零二六年五月一日下午三点半，徒步三点五公里。") ==
          "2026年5月1日下午3:30，徒步3.5公里。");
    CHECK(formatVoiceNumbers("二〇二四年二月二十九日，明早八点零五分。") ==
          "2024年2月29日，明早8:05。");
    CHECK(formatVoiceNumbers("一九九九年十二月，二零零一年，三月十九号。") ==
          "1999年12月，2001年，3月19号。");
    CHECK(formatVoiceNumbers("明晚九点一刻到十点半，今晚十点三刻。") ==
          "明晚9:15到十点半，今晚10:45。");
    CHECK(formatVoiceNumbers("北京时间二十三时五十九分，凌晨零点十分。") ==
          "北京时间23:59，凌晨0:10。");
    CHECK(formatVoiceNumbers("下午两点十五分见，晚上十点半到。") == "下午2:15见，晚上10:30到。");
}

TEST_CASE("Measurements and percentages use unambiguous values and preserve precision") {
    CHECK(formatVoiceNumbers("零点零五毫克，负十二点零摄氏度，三十秒。") == "0.05毫克，负12.0摄氏度，30秒。");
    CHECK(formatVoiceNumbers("减少百分之三点五，百分之二十到百分之三十的差距。") == "减少3.5%，20%到30%的差距。");
    CHECK(formatVoiceNumbers("增长百分之零点零一。百分之一百！") == "增长0.01%。100%！");
    CHECK(formatVoiceNumbers("两百平方公里，三千零五平方米，两千五百毫升。") ==
          "200平方公里，3005平方米，2500毫升。");
    CHECK(formatVoiceNumbers("🚇 十分钟到，步行十二公里。\nWait 5 min.") == "🚇 10分钟到，步行12公里。\nWait 5 min.");
}

TEST_CASE("Ambiguous, invalid and unrelated expressions survive dictation") {
    for (const auto sample : {
             "", "张三丰，一心一意，五一劳动节，万里长城。", "账号一二三四五六七八，房号三零一。",
             "一百二公里，两三米，三四十分钟，一萬六千平方公里，二十多公里。",
             "下午三点半小时，明早八点一刻钟，上午十点十分重要。", "下午三点五分钟后。清晨七点十五分钟。", "明早六点十分不便。晚上一点十分好。",
             "下午二十四点半，早晨七点六十分。", "二零二六年二月二十九日，十二月三十二日。",
             "二零二六年十三月，二月三十号，十月一日元。", "百分之百，百分之九十一样，百分之二十万。",
             "百分之三点，三分之二十公斤，三点五万元，第一百米，一百米兰。",
             "半小时，三点半，凌晨一点，今天一公里，五月一，九点十分。", "2026年12月3日，5.3公里，50%。"}) {
        CAPTURE(sample);
        CHECK(formatVoiceNumbers(sample) == sample);
    }
}

TEST_CASE("Canonical dictation measurements round trip exactly once") {
    for (int value = 10; value <= 9999; ++value) {
        const auto output = formatVoiceNumbers(integerToChinese(value, false) + "公斤");
        CAPTURE(value);
        REQUIRE(output == std::to_string(value) + "公斤");
        REQUIRE(formatVoiceNumbers(output) == output);
    }
}

TEST_CASE("Number formatting defaults to enabled and can be disabled") {
    const auto defaults = parseConfigSnapshot(R"({"protocol_version":1})");
    REQUIRE(defaults);
    CHECK(defaults->voice_format_numbers);
    ConfigSnapshot input;
    input.voice_format_numbers = false;
    const auto parsed = parseConfigSnapshot(serialize(input));
    REQUIRE(parsed);
    CHECK_FALSE(parsed->voice_format_numbers);
}
