#include "contracts/contracts.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace modernime {
namespace {
QString qs(const std::string &value) { return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())); }
std::string ss(const QString &value) { return value.toUtf8().toStdString(); }
QString layoutName(CandidateLayout value) { return value == CandidateLayout::Vertical ? QStringLiteral("vertical") : QStringLiteral("horizontal"); }
CandidateLayout parseLayout(const QString &value) { return value == QStringLiteral("vertical") ? CandidateLayout::Vertical : CandidateLayout::Horizontal; }
QString inputModeName(InputMode value) {
    switch (value) {
    case InputMode::Chinese: return QStringLiteral("chinese");
    case InputMode::English: return QStringLiteral("english");
    default: return QStringLiteral("auto");
    }
}
InputMode parseInputMode(const QString &value) {
    if (value == QStringLiteral("chinese")) return InputMode::Chinese;
    if (value == QStringLiteral("english")) return InputMode::English;
    return InputMode::Auto;
}
QString pinyinSchemeName(PinyinScheme value) {
    switch (value) {
    case PinyinScheme::ShuangpinXiaohe: return QStringLiteral("shuangpin_xiaohe");
    case PinyinScheme::ShuangpinZiranma: return QStringLiteral("shuangpin_ziranma");
    case PinyinScheme::ShuangpinMS: return QStringLiteral("shuangpin_ms");
    case PinyinScheme::ShuangpinZiguang: return QStringLiteral("shuangpin_ziguang");
    case PinyinScheme::ShuangpinABC: return QStringLiteral("shuangpin_abc");
    case PinyinScheme::ShuangpinZhongwenzhixing: return QStringLiteral("shuangpin_zhongwenzhixing");
    case PinyinScheme::ShuangpinPinyinJiajia: return QStringLiteral("shuangpin_pinyinjiajia");
    default: return QStringLiteral("full_pinyin");
    }
}
PinyinScheme parsePinyinScheme(const QString &value) {
    if (value == QStringLiteral("shuangpin_xiaohe")) return PinyinScheme::ShuangpinXiaohe;
    if (value == QStringLiteral("shuangpin_ziranma")) return PinyinScheme::ShuangpinZiranma;
    if (value == QStringLiteral("shuangpin_ms")) return PinyinScheme::ShuangpinMS;
    if (value == QStringLiteral("shuangpin_ziguang")) return PinyinScheme::ShuangpinZiguang;
    if (value == QStringLiteral("shuangpin_abc")) return PinyinScheme::ShuangpinABC;
    if (value == QStringLiteral("shuangpin_zhongwenzhixing")) return PinyinScheme::ShuangpinZhongwenzhixing;
    if (value == QStringLiteral("shuangpin_pinyinjiajia")) return PinyinScheme::ShuangpinPinyinJiajia;
    return PinyinScheme::FullPinyin;
}
QString punctuationModeName(PunctuationMode value) {
    switch (value) {
    case PunctuationMode::Chinese: return QStringLiteral("chinese");
    case PunctuationMode::English: return QStringLiteral("english");
    default: return QStringLiteral("smart");
    }
}
PunctuationMode parsePunctuationMode(const QString &value) {
    if (value == QStringLiteral("chinese")) return PunctuationMode::Chinese;
    if (value == QStringLiteral("english")) return PunctuationMode::English;
    return PunctuationMode::Smart;
}
QString digitPolicyName(DigitPolicy value) {
    switch (value) {
    case DigitPolicy::Select: return QStringLiteral("select");
    case DigitPolicy::Literal: return QStringLiteral("literal");
    default: return QStringLiteral("smart");
    }
}
DigitPolicy parseDigitPolicy(const QString &value) {
    if (value == QStringLiteral("select")) return DigitPolicy::Select;
    if (value == QStringLiteral("literal")) return DigitPolicy::Literal;
    return DigitPolicy::Smart;
}
QString candidateUiModeName(CandidateUiMode value) {
    switch (value) {
    case CandidateUiMode::Modern: return QStringLiteral("modern");
    case CandidateUiMode::Native: return QStringLiteral("native");
    default: return QStringLiteral("auto");
    }
}
CandidateUiMode parseCandidateUiMode(const QString &value) {
    if (value == QStringLiteral("modern")) return CandidateUiMode::Modern;
    if (value == QStringLiteral("native")) return CandidateUiMode::Native;
    return CandidateUiMode::Auto;
}
QJsonObject serializeFuzzyPinyin(const FuzzyPinyinConfig &fuzzy) {
    QJsonObject object;
    object.insert(QStringLiteral("common_typo"), fuzzy.common_typo);
    object.insert(QStringLiteral("advanced_typo"), fuzzy.advanced_typo);
    object.insert(QStringLiteral("ve_ue"), fuzzy.ve_ue);
    object.insert(QStringLiteral("v_u"), fuzzy.v_u);
    object.insert(QStringLiteral("z_zh"), fuzzy.z_zh);
    object.insert(QStringLiteral("c_ch"), fuzzy.c_ch);
    object.insert(QStringLiteral("s_sh"), fuzzy.s_sh);
    object.insert(QStringLiteral("l_n"), fuzzy.l_n);
    object.insert(QStringLiteral("f_h"), fuzzy.f_h);
    object.insert(QStringLiteral("an_ang"), fuzzy.an_ang);
    object.insert(QStringLiteral("en_eng"), fuzzy.en_eng);
    object.insert(QStringLiteral("in_ing"), fuzzy.in_ing);
    object.insert(QStringLiteral("ian_iang"), fuzzy.ian_iang);
    object.insert(QStringLiteral("uan_uang"), fuzzy.uan_uang);
    object.insert(QStringLiteral("u_ou"), fuzzy.u_ou);
    return object;
}
FuzzyPinyinConfig parseFuzzyPinyin(const QJsonObject &object) {
    FuzzyPinyinConfig result;
    if (object.isEmpty()) return result;
    result.common_typo = object.value(QStringLiteral("common_typo")).toBool(true);
    result.advanced_typo = object.value(QStringLiteral("advanced_typo")).toBool(true);
    result.ve_ue = object.value(QStringLiteral("ve_ue")).toBool(true);
    result.v_u = object.value(QStringLiteral("v_u")).toBool(false);
    result.z_zh = object.value(QStringLiteral("z_zh")).toBool(false);
    result.c_ch = object.value(QStringLiteral("c_ch")).toBool(false);
    result.s_sh = object.value(QStringLiteral("s_sh")).toBool(false);
    result.l_n = object.value(QStringLiteral("l_n")).toBool(false);
    result.f_h = object.value(QStringLiteral("f_h")).toBool(false);
    result.an_ang = object.value(QStringLiteral("an_ang")).toBool(false);
    result.en_eng = object.value(QStringLiteral("en_eng")).toBool(false);
    result.in_ing = object.value(QStringLiteral("in_ing")).toBool(false);
    result.ian_iang = object.value(QStringLiteral("ian_iang")).toBool(false);
    result.uan_uang = object.value(QStringLiteral("uan_uang")).toBool(false);
    result.u_ou = object.value(QStringLiteral("u_ou")).toBool(false);
    return result;
}
QString themeName(CandidateTheme value) {
    switch (value) {
    case CandidateTheme::Aurora: return QStringLiteral("aurora");
    case CandidateTheme::Cloud: return QStringLiteral("cloud");
    case CandidateTheme::Ink: return QStringLiteral("ink");
    case CandidateTheme::Starlight: return QStringLiteral("starlight");
    case CandidateTheme::Sakura: return QStringLiteral("sakura");
    case CandidateTheme::Matcha: return QStringLiteral("matcha");
    case CandidateTheme::Lavender: return QStringLiteral("lavender");
    case CandidateTheme::PeachSoda: return QStringLiteral("peach-soda");
    case CandidateTheme::MoonRabbit: return QStringLiteral("moon-rabbit");
    case CandidateTheme::MintCat: return QStringLiteral("mint-cat");
    case CandidateTheme::BerryBear: return QStringLiteral("berry-bear");
    case CandidateTheme::CyberNeon: return QStringLiteral("cyber-neon");
    case CandidateTheme::SunsetGlow: return QStringLiteral("sunset-glow");
    case CandidateTheme::ObsidianGold: return QStringLiteral("obsidian-gold");
    case CandidateTheme::CrystalSky: return QStringLiteral("crystal-sky");
    default: return QStringLiteral("midnight");
    }
}
CandidateTheme parseTheme(const QString &value) {
    if (value == QStringLiteral("aurora")) return CandidateTheme::Aurora;
    if (value == QStringLiteral("cloud")) return CandidateTheme::Cloud;
    if (value == QStringLiteral("ink")) return CandidateTheme::Ink;
    if (value == QStringLiteral("starlight")) return CandidateTheme::Starlight;
    if (value == QStringLiteral("sakura")) return CandidateTheme::Sakura;
    if (value == QStringLiteral("matcha")) return CandidateTheme::Matcha;
    if (value == QStringLiteral("lavender")) return CandidateTheme::Lavender;
    if (value == QStringLiteral("peach-soda")) return CandidateTheme::PeachSoda;
    if (value == QStringLiteral("moon-rabbit")) return CandidateTheme::MoonRabbit;
    if (value == QStringLiteral("mint-cat")) return CandidateTheme::MintCat;
    if (value == QStringLiteral("berry-bear")) return CandidateTheme::BerryBear;
    if (value == QStringLiteral("cyber-neon")) return CandidateTheme::CyberNeon;
    if (value == QStringLiteral("sunset-glow")) return CandidateTheme::SunsetGlow;
    if (value == QStringLiteral("obsidian-gold")) return CandidateTheme::ObsidianGold;
    if (value == QStringLiteral("crystal-sky")) return CandidateTheme::CrystalSky;
    return CandidateTheme::Midnight;
}
QString animationStyleName(AnimationStyle value) {
    switch (value) {
    case AnimationStyle::Soft: return QStringLiteral("soft");
    case AnimationStyle::Off: return QStringLiteral("off");
    default: return QStringLiteral("pop");
    }
}
AnimationStyle parseAnimationStyle(const QString &value) {
    if (value == QStringLiteral("soft")) return AnimationStyle::Soft;
    if (value == QStringLiteral("off")) return AnimationStyle::Off;
    return AnimationStyle::Pop;
}
QString triggerName(VoiceTriggerMode value) { return value == VoiceTriggerMode::Toggle ? QStringLiteral("toggle") : QStringLiteral("push_to_talk"); }
VoiceTriggerMode parseTrigger(const QString &value) { return value == QStringLiteral("toggle") ? VoiceTriggerMode::Toggle : VoiceTriggerMode::PushToTalk; }
VoiceState parseVoiceState(const QString &value) { if (value == QStringLiteral("starting")) return VoiceState::Starting; if (value == QStringLiteral("listening")) return VoiceState::Listening; if (value == QStringLiteral("finalizing")) return VoiceState::Finalizing; if (value == QStringLiteral("review")) return VoiceState::Review; if (value == QStringLiteral("committing")) return VoiceState::Committing; if (value == QStringLiteral("error")) return VoiceState::Error; return VoiceState::Idle; }
std::optional<ErrorCode> parseErrorCode(const QString &value) { if (value == QStringLiteral("AudioDeviceMissing")) return ErrorCode::AudioDeviceMissing; if (value == QStringLiteral("AudioPermissionDenied")) return ErrorCode::AudioPermissionDenied; if (value == QStringLiteral("AudioBufferOverrun")) return ErrorCode::AudioBufferOverrun; if (value == QStringLiteral("AudioStreamSilent")) return ErrorCode::AudioStreamSilent; if (value == QStringLiteral("ModelMissing")) return ErrorCode::ModelMissing; if (value == QStringLiteral("ModelCorrupt")) return ErrorCode::ModelCorrupt; if (value == QStringLiteral("ModelLoadFailed")) return ErrorCode::ModelLoadFailed; if (value == QStringLiteral("RecognizerTooSlow")) return ErrorCode::RecognizerTooSlow; if (value == QStringLiteral("FocusChanged")) return ErrorCode::FocusChanged; if (value == QStringLiteral("EmptySpeech")) return ErrorCode::EmptySpeech; if (value == QStringLiteral("RecognizerNoResult")) return ErrorCode::RecognizerNoResult; if (value == QStringLiteral("StorageFailure")) return ErrorCode::StorageFailure; if (value == QStringLiteral("InvalidRequest")) return ErrorCode::InvalidRequest; return std::nullopt; }
QJsonObject objectFrom(std::string_view value) { const auto document = QJsonDocument::fromJson(QByteArray(value.data(), static_cast<qsizetype>(value.size()))); return document.isObject() ? document.object() : QJsonObject{}; }
QString cleanVoiceTranscript(std::string_view value) {
    auto text = QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())).trimmed();
    // Punctuation restoration models occasionally leave a space before a
    // mark, especially around mixed Chinese/English output.
    static const QRegularExpression spaceBeforePunctuation(QStringLiteral(R"(\s+([，。！？；：,.!?;:]))"));
    text.replace(spaceBeforePunctuation, QStringLiteral("\\1"));
    return text;
}
}

std::string escapeJson(std::string_view value) { return ss(QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())).toHtmlEscaped()); }

std::string finalizeVoiceTranscript(std::string_view value) {
    auto text = cleanVoiceTranscript(value);
    if (text.isEmpty()) return {};
    static const QString terminal = QStringLiteral("。！？；.!?;…");
    if (terminal.contains(text.back())) return ss(text);
    bool containsHan = false;
    for (const auto character : text) {
        if (character.script() == QChar::Script_Han) {
            containsHan = true;
            break;
        }
    }
    if (text.endsWith(QLatin1Char(',')) || text.endsWith(QChar(0xFF0C))) text.chop(1);
    text += containsHan ? QChar(0x3002) : QLatin1Char('.');
    return ss(text);
}

PunctuatedTranscript applyVoicePunctuation(std::string_view original, std::string_view restored) {
    const auto source = cleanVoiceTranscript(original);
    const auto candidate = cleanVoiceTranscript(restored);
    constexpr QStringView marks = u"。！？；：，、.!?;:,…";
    qsizetype matched = 0;
    for (const auto ch : candidate) {
        if (matched < source.size() && ch == source.at(matched)) {
            ++matched;
        } else if (!marks.contains(ch)) {
            return {finalizeVoiceTranscript(original), true};
        }
    }
    if (source.isEmpty() || matched != source.size()) return {finalizeVoiceTranscript(original), true};
    return {finalizeVoiceTranscript(restored), false};
}

std::string previewVoiceTranscript(std::string_view value) {
    auto text = cleanVoiceTranscript(value);
    // A partial hypothesis frequently changes its last clause. Suppressing
    // only the trailing marks prevents a period/comma from jumping through
    // the sentence while retaining stable punctuation inside the preview.
    static const QString trailing = QStringLiteral("，。！？；：,.!?;:…");
    while (!text.isEmpty() && trailing.contains(text.back())) text.chop(1);
    return ss(text.trimmed());
}

std::string serialize(const CandidateSnapshot &snapshot) {
    QJsonObject object;
    object.insert(QStringLiteral("protocol_version"), static_cast<int>(snapshot.protocol_version));
    object.insert(QStringLiteral("producer_id"), qs(snapshot.producer_id));
    object.insert(QStringLiteral("sequence"), static_cast<qint64>(snapshot.sequence));
    object.insert(QStringLiteral("action_revision"), static_cast<qint64>(snapshot.action_revision));
    object.insert(QStringLiteral("preedit"), qs(snapshot.preedit));
    if (!snapshot.display_preedit.empty()) {
        object.insert(QStringLiteral("display_preedit"), qs(snapshot.display_preedit));
    }
    object.insert(QStringLiteral("preedit_cursor"), snapshot.preedit_cursor);
    object.insert(QStringLiteral("selected"), snapshot.selected);
    object.insert(QStringLiteral("page"), snapshot.page);
    object.insert(QStringLiteral("pages"), snapshot.pages);
    object.insert(QStringLiteral("layout"), layoutName(snapshot.layout));
    object.insert(QStringLiteral("mode"), qs(snapshot.mode));
    if (!snapshot.digit_hint.empty()) object.insert(QStringLiteral("digit_hint"), qs(snapshot.digit_hint));
    object.insert(QStringLiteral("cursor_x"), snapshot.cursor_x);
    object.insert(QStringLiteral("cursor_y"), snapshot.cursor_y);
    object.insert(QStringLiteral("cursor_height"), snapshot.cursor_height);
    object.insert(QStringLiteral("visible"), snapshot.visible);

    QJsonArray candidates;
    for (const auto &candidate : snapshot.candidates) {
        QJsonObject item;
        item.insert(QStringLiteral("text"), qs(candidate.text));
        item.insert(QStringLiteral("annotation"), qs(candidate.annotation));
        item.insert(QStringLiteral("pinned"), candidate.pinned);
        item.insert(QStringLiteral("literal"), candidate.literal);
        candidates.append(item);
    }
    object.insert(QStringLiteral("candidates"), candidates);
    return QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString();
}

std::optional<CandidateSnapshot> parseCandidateSnapshot(std::string_view value) {
    const auto object = objectFrom(value);
    if (object.isEmpty() || object.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) {
        return std::nullopt;
    }

    CandidateSnapshot result;
    result.producer_id = ss(object.value(QStringLiteral("producer_id")).toString());
    result.sequence = object.value(QStringLiteral("sequence")).toInteger();
    result.action_revision = std::max<qint64>(0, object.value(QStringLiteral("action_revision")).toInteger());
    result.preedit = ss(object.value(QStringLiteral("preedit")).toString());
    result.display_preedit = ss(object.value(QStringLiteral("display_preedit")).toString());
    result.preedit_cursor = object.value(QStringLiteral("preedit_cursor")).toInt(-1);
    result.selected = object.value(QStringLiteral("selected")).toInt();
    result.page = object.value(QStringLiteral("page")).toInt(1);
    result.pages = object.value(QStringLiteral("pages")).toInt(1);
    result.layout = parseLayout(object.value(QStringLiteral("layout")).toString());
    result.mode = ss(object.value(QStringLiteral("mode")).toString(QStringLiteral("中文")));
    result.digit_hint = ss(object.value(QStringLiteral("digit_hint")).toString());
    result.cursor_x = object.value(QStringLiteral("cursor_x")).toInt(-1);
    result.cursor_y = object.value(QStringLiteral("cursor_y")).toInt(-1);
    result.cursor_height = object.value(QStringLiteral("cursor_height")).toInt();
    result.visible = object.value(QStringLiteral("visible")).toBool();
    for (const auto item : object.value(QStringLiteral("candidates")).toArray()) {
        const auto candidate = item.toObject();
        result.candidates.push_back({
            ss(candidate.value(QStringLiteral("text")).toString()),
            ss(candidate.value(QStringLiteral("annotation")).toString()),
            candidate.value(QStringLiteral("pinned")).toBool(),
            candidate.value(QStringLiteral("literal")).toBool(),
        });
    }
    return result;
}

std::string serialize(const ConfigSnapshot &snapshot) {
    QJsonObject object;
    object.insert(QStringLiteral("protocol_version"), static_cast<int>(snapshot.protocol_version));
    object.insert(QStringLiteral("version"), static_cast<qint64>(snapshot.version));
    object.insert(QStringLiteral("input_mode"), inputModeName(snapshot.input_mode));
    object.insert(QStringLiteral("chinese_mode"), snapshot.input_mode != InputMode::English);
    object.insert(QStringLiteral("pinyin_scheme"), pinyinSchemeName(snapshot.pinyin_scheme));
    object.insert(QStringLiteral("fuzzy_pinyin"), serializeFuzzyPinyin(snapshot.fuzzy_pinyin));
    object.insert(QStringLiteral("punctuation_mode"), punctuationModeName(snapshot.punctuation_mode));
    object.insert(QStringLiteral("digit_policy"), digitPolicyName(snapshot.digit_policy));
    object.insert(QStringLiteral("shift_tap_toggle"), snapshot.shift_tap_toggle);
    object.insert(QStringLiteral("traditional_chinese"), snapshot.traditional_chinese);
    object.insert(QStringLiteral("bracket_select_char"), snapshot.bracket_select_char);
    object.insert(QStringLiteral("minus_equal_page"), snapshot.minus_equal_page);
    object.insert(QStringLiteral("learn_from_input"), snapshot.learn_from_input);
    object.insert(QStringLiteral("enable_prediction"), snapshot.enable_prediction);
    object.insert(QStringLiteral("enable_emoji"), snapshot.enable_emoji);
    object.insert(QStringLiteral("enable_quick_expressions"), snapshot.enable_quick_expressions);
    object.insert(QStringLiteral("enable_english_completion"), snapshot.enable_english_completion);
    object.insert(QStringLiteral("show_segmented_preedit"), snapshot.show_segmented_preedit);
    object.insert(QStringLiteral("commit_preedit_on_focus_out"), snapshot.commit_preedit_on_focus_out);
    object.insert(QStringLiteral("candidate_ui_mode"), candidateUiModeName(snapshot.candidate_ui_mode));
    object.insert(QStringLiteral("control_mode_toggle"), snapshot.control_mode_toggle);
    object.insert(QStringLiteral("mode_toggle_hotkey"), qs(snapshot.mode_toggle_hotkey));
    object.insert(QStringLiteral("punctuation_toggle_hotkey"), qs(snapshot.punctuation_toggle_hotkey));
    object.insert(QStringLiteral("traditional_toggle_hotkey"), qs(snapshot.traditional_toggle_hotkey));
    object.insert(QStringLiteral("insert_spacing"), snapshot.insert_spacing);
    object.insert(QStringLiteral("candidate_count"), snapshot.candidate_count);
    object.insert(QStringLiteral("layout"), layoutName(snapshot.layout));
    object.insert(QStringLiteral("font_size"), snapshot.font_size);
    object.insert(QStringLiteral("corner_radius"), snapshot.corner_radius);
    object.insert(QStringLiteral("opacity"), snapshot.opacity);
    object.insert(QStringLiteral("theme"), themeName(snapshot.theme));
    object.insert(QStringLiteral("animation_style"), animationStyleName(snapshot.animation_style));
    object.insert(QStringLiteral("voice_trigger"), triggerName(snapshot.voice_trigger));
    object.insert(QStringLiteral("voice_auto_commit"), snapshot.voice_auto_commit);
    object.insert(QStringLiteral("voice_hold_auto_commit"), snapshot.voice_hold_auto_commit);
    object.insert(QStringLiteral("voice_format_numbers"), snapshot.voice_format_numbers);
    object.insert(QStringLiteral("voice_hotkey"), qs(snapshot.voice_hotkey));
    object.insert(QStringLiteral("cancel_hotkey"), qs(snapshot.cancel_hotkey));
    object.insert(QStringLiteral("commit_raw_hotkey"), qs(snapshot.commit_raw_hotkey));
    object.insert(QStringLiteral("previous_page_hotkey"), qs(snapshot.previous_page_hotkey));
    object.insert(QStringLiteral("next_page_hotkey"), qs(snapshot.next_page_hotkey));
    object.insert(QStringLiteral("previous_candidate_hotkey"), qs(snapshot.previous_candidate_hotkey));
    object.insert(QStringLiteral("next_candidate_hotkey"), qs(snapshot.next_candidate_hotkey));
    object.insert(QStringLiteral("microphone"), qs(snapshot.microphone));
    object.insert(QStringLiteral("model_id"), qs(snapshot.model_id));
    return QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString();
}

std::optional<ConfigSnapshot> parseConfigSnapshot(std::string_view value) {
    const auto object = objectFrom(value);
    if (object.isEmpty() || object.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) {
        return std::nullopt;
    }
    ConfigSnapshot result;
    if (object.contains(QStringLiteral("version"))) {
        const auto version = object.value(QStringLiteral("version")).toInteger(-1);
        if (version < 0) return std::nullopt;
        result.version = static_cast<uint64_t>(version);
    }
    result.chinese_mode = object.value(QStringLiteral("chinese_mode")).toBool(true);
    if (object.contains(QStringLiteral("input_mode"))) {
        result.input_mode = parseInputMode(object.value(QStringLiteral("input_mode")).toString());
    } else if (object.contains(QStringLiteral("chinese_mode")) && !result.chinese_mode) {
        result.input_mode = InputMode::English;
    }
    result.chinese_mode = result.input_mode != InputMode::English;
    if (object.contains(QStringLiteral("pinyin_scheme"))) {
        result.pinyin_scheme = parsePinyinScheme(object.value(QStringLiteral("pinyin_scheme")).toString());
    }
    if (object.contains(QStringLiteral("fuzzy_pinyin"))) {
        result.fuzzy_pinyin = parseFuzzyPinyin(object.value(QStringLiteral("fuzzy_pinyin")).toObject());
    }
    result.digit_policy = parseDigitPolicy(object.value(QStringLiteral("digit_policy")).toString());
    if (object.contains(QStringLiteral("punctuation_mode"))) {
        result.punctuation_mode = parsePunctuationMode(object.value(QStringLiteral("punctuation_mode")).toString());
    }
    result.shift_tap_toggle = object.value(QStringLiteral("shift_tap_toggle")).toBool(true);
    result.traditional_chinese = object.value(QStringLiteral("traditional_chinese")).toBool(false);
    result.bracket_select_char = object.value(QStringLiteral("bracket_select_char")).toBool(true);
    result.minus_equal_page = object.value(QStringLiteral("minus_equal_page")).toBool(true);
    result.learn_from_input = !object.contains(QStringLiteral("learn_from_input")) ||
                              object.value(QStringLiteral("learn_from_input")).toBool(false);
    result.enable_prediction = object.value(QStringLiteral("enable_prediction")).toBool(false);
    result.enable_emoji = object.value(QStringLiteral("enable_emoji")).toBool(true);
    result.enable_quick_expressions = object.value(QStringLiteral("enable_quick_expressions")).toBool(true);
    result.enable_english_completion = object.value(QStringLiteral("enable_english_completion")).toBool(true);
    result.show_segmented_preedit = object.value(QStringLiteral("show_segmented_preedit")).toBool(true);
    result.commit_preedit_on_focus_out = object.value(QStringLiteral("commit_preedit_on_focus_out")).toBool(false);
    if (object.contains(QStringLiteral("candidate_ui_mode"))) {
        result.candidate_ui_mode = parseCandidateUiMode(object.value(QStringLiteral("candidate_ui_mode")).toString());
    }
    result.control_mode_toggle = object.contains(QStringLiteral("control_mode_toggle"))
        ? object.value(QStringLiteral("control_mode_toggle")).toBool(true)
        : object.value(QStringLiteral("shift_mode_toggle")).toBool(true);
    if (object.contains(QStringLiteral("mode_toggle_hotkey"))) {
        result.mode_toggle_hotkey = ss(object.value(QStringLiteral("mode_toggle_hotkey")).toString());
    }
    if (object.contains(QStringLiteral("punctuation_toggle_hotkey"))) {
        result.punctuation_toggle_hotkey = ss(object.value(QStringLiteral("punctuation_toggle_hotkey")).toString(qs(result.punctuation_toggle_hotkey)));
    }
    if (object.contains(QStringLiteral("traditional_toggle_hotkey"))) {
        result.traditional_toggle_hotkey = ss(object.value(QStringLiteral("traditional_toggle_hotkey")).toString(qs(result.traditional_toggle_hotkey)));
    }
    result.insert_spacing = object.value(QStringLiteral("insert_spacing")).toBool(true);
    result.candidate_count = std::clamp(object.value(QStringLiteral("candidate_count")).toInt(7), 3, 9);
    result.layout = parseLayout(object.value(QStringLiteral("layout")).toString());
    result.font_size = std::clamp(object.value(QStringLiteral("font_size")).toInt(15), 12, 32);
    result.corner_radius = std::clamp(object.value(QStringLiteral("corner_radius")).toInt(10), 0, 32);
    result.opacity = std::clamp(object.value(QStringLiteral("opacity")).toInt(96), 65, 100);
    if (object.contains(QStringLiteral("theme"))) {
        result.theme = parseTheme(object.value(QStringLiteral("theme")).toString());
    }
    if (object.contains(QStringLiteral("animation_style"))) {
        result.animation_style = parseAnimationStyle(object.value(QStringLiteral("animation_style")).toString());
    }
    result.voice_trigger = parseTrigger(object.value(QStringLiteral("voice_trigger")).toString());
    result.voice_auto_commit = object.value(QStringLiteral("voice_auto_commit")).toBool();
    result.voice_hold_auto_commit = object.value(QStringLiteral("voice_hold_auto_commit")).toBool(true);
    result.voice_format_numbers = object.value(QStringLiteral("voice_format_numbers")).toBool(true);
    if (object.contains(QStringLiteral("voice_hotkey"))) result.voice_hotkey = ss(object.value(QStringLiteral("voice_hotkey")).toString(qs(result.voice_hotkey)));
    if (object.contains(QStringLiteral("cancel_hotkey"))) result.cancel_hotkey = ss(object.value(QStringLiteral("cancel_hotkey")).toString());
    if (object.contains(QStringLiteral("commit_raw_hotkey"))) result.commit_raw_hotkey = ss(object.value(QStringLiteral("commit_raw_hotkey")).toString());
    if (object.contains(QStringLiteral("previous_page_hotkey"))) result.previous_page_hotkey = ss(object.value(QStringLiteral("previous_page_hotkey")).toString());
    if (object.contains(QStringLiteral("next_page_hotkey"))) result.next_page_hotkey = ss(object.value(QStringLiteral("next_page_hotkey")).toString());
    if (object.contains(QStringLiteral("previous_candidate_hotkey"))) result.previous_candidate_hotkey = ss(object.value(QStringLiteral("previous_candidate_hotkey")).toString());
    if (object.contains(QStringLiteral("next_candidate_hotkey"))) result.next_candidate_hotkey = ss(object.value(QStringLiteral("next_candidate_hotkey")).toString());
    if (object.contains(QStringLiteral("microphone"))) result.microphone = ss(object.value(QStringLiteral("microphone")).toString());
    if (object.contains(QStringLiteral("model_id"))) result.model_id = ss(object.value(QStringLiteral("model_id")).toString());
    return result;
}

std::string voiceStateName(VoiceState state) { switch (state) { case VoiceState::Starting: return "starting"; case VoiceState::Listening: return "listening"; case VoiceState::Finalizing: return "finalizing"; case VoiceState::Review: return "review"; case VoiceState::Committing: return "committing"; case VoiceState::Error: return "error"; default: return "idle"; } }
std::string errorCodeName(ErrorCode code) { switch (code) { case ErrorCode::AudioDeviceMissing: return "AudioDeviceMissing"; case ErrorCode::AudioPermissionDenied: return "AudioPermissionDenied"; case ErrorCode::AudioBufferOverrun: return "AudioBufferOverrun"; case ErrorCode::AudioStreamSilent: return "AudioStreamSilent"; case ErrorCode::ModelMissing: return "ModelMissing"; case ErrorCode::ModelCorrupt: return "ModelCorrupt"; case ErrorCode::ModelLoadFailed: return "ModelLoadFailed"; case ErrorCode::RecognizerTooSlow: return "RecognizerTooSlow"; case ErrorCode::FocusChanged: return "FocusChanged"; case ErrorCode::EmptySpeech: return "EmptySpeech"; case ErrorCode::RecognizerNoResult: return "RecognizerNoResult"; case ErrorCode::StorageFailure: return "StorageFailure"; default: return "InvalidRequest"; } }
std::string serialize(const VoiceEvent &event) { QJsonObject object; object.insert(QStringLiteral("protocol_version"), static_cast<int>(event.protocol_version)); object.insert(QStringLiteral("session_id"), qs(event.session_id)); object.insert(QStringLiteral("focus_generation"), static_cast<qint64>(event.focus_generation)); object.insert(QStringLiteral("state"), qs(voiceStateName(event.state))); object.insert(QStringLiteral("text"), qs(event.text)); object.insert(QStringLiteral("level"), event.level); object.insert(QStringLiteral("stability"), event.stability); if (event.error) object.insert(QStringLiteral("error"), qs(errorCodeName(*event.error))); return QJsonDocument(object).toJson(QJsonDocument::Compact).toStdString(); }
std::optional<VoiceEvent> parseVoiceEvent(std::string_view value) { const auto object = objectFrom(value); if (object.isEmpty() || object.value(QStringLiteral("protocol_version")).toInt() != static_cast<int>(kProtocolVersion)) return std::nullopt; VoiceEvent result; result.session_id = ss(object.value(QStringLiteral("session_id")).toString()); result.focus_generation = object.value(QStringLiteral("focus_generation")).toInteger(); result.state = parseVoiceState(object.value(QStringLiteral("state")).toString()); result.text = ss(object.value(QStringLiteral("text")).toString()); result.level = static_cast<float>(object.value(QStringLiteral("level")).toDouble()); result.stability = static_cast<float>(object.value(QStringLiteral("stability")).toDouble()); result.error = parseErrorCode(object.value(QStringLiteral("error")).toString()); return result; }

double learnedLexemeEffectiveScore(const Lexeme &lexeme, int64_t nowSeconds) {
    if (lexeme.blocked || lexeme.kind != "learned") return 0.0;
    size_t codePoints = 0;
    for (unsigned char byte : lexeme.output) {
        if ((byte & 0xC0) != 0x80) ++codePoints;
    }
    if (codePoints < 2) return 0.0;
    constexpr double kMaxEffectiveSelectCount = 8.0;
    constexpr double kNegativePenaltyWeight = 2.0;
    constexpr double kHalfLifeSeconds = 30.0 * 86400.0;
    constexpr double kFreshComposeSeconds = 72.0 * 3600.0;
    constexpr double kFreshComposeBoost = 0.8;

    const double positive = std::min<double>(static_cast<double>(lexeme.select_count), kMaxEffectiveSelectCount);
    const double negative = static_cast<double>(lexeme.negative_count);
    const double net = std::max(0.0, positive - kNegativePenaltyWeight * negative);

    const double idleSeconds = (lexeme.last_selected_at > 0 && nowSeconds > lexeme.last_selected_at)
                                   ? static_cast<double>(nowSeconds - lexeme.last_selected_at)
                                   : 0.0;
    double score = net * std::pow(0.5, idleSeconds / kHalfLifeSeconds);
    if (lexeme.base_weight >= 0.5 && lexeme.negative_count == 0 && lexeme.select_count > 0 &&
        idleSeconds < kFreshComposeSeconds) {
        score += kFreshComposeBoost * (1.0 - idleSeconds / kFreshComposeSeconds);
    }
    return score;
}

bool isLearnedLexemePromoted(const Lexeme &lexeme, int64_t nowSeconds) {
    constexpr double kPromoteThreshold = 1.5;
    return learnedLexemeEffectiveScore(lexeme, nowSeconds) >= kPromoteThreshold;
}

bool isLearnedLexemeProbation(const Lexeme &lexeme, int64_t nowSeconds) {
    constexpr double kProbationThreshold = 0.5;
    constexpr double kPromoteThreshold = 1.5;
    const double score = learnedLexemeEffectiveScore(lexeme, nowSeconds);
    return score >= kProbationThreshold && score < kPromoteThreshold;
}

} // namespace modernime
