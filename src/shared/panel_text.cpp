#include "shared/panel_text.h"

#include "contracts/hotkeys.h"

#include <QTextBoundaryFinder>
#include <QTranslator>

#include <algorithm>

namespace modernime {

VoiceReviewPage voiceReviewPage(std::string_view transcript, uint32_t page, bool nativePanel) {
    if (transcript.empty()) return {};
    const auto text = QString::fromUtf8(transcript.data(), static_cast<qsizetype>(transcript.size()));
    const size_t width = nativePanel ? 24 : 48;
    QTextBoundaryFinder graphemes(QTextBoundaryFinder::Grapheme, text);
    QTextBoundaryFinder lines(QTextBoundaryFinder::Line, text);
    std::vector<qsizetype> boundaries{0};
    for (auto end = graphemes.toNextBoundary(); end >= 0; end = graphemes.toNextBoundary()) {
        boundaries.push_back(end);
    }

    // Prefer a natural break near the end. Even long unbroken strings must fit the panel.
    std::vector<qsizetype> offsets{0};
    for (size_t begin = 0; begin + width < boundaries.size() - 1;) {
        size_t end = begin + width;
        lines.setPosition(boundaries[end]);
        if (!lines.isAtBoundary()) {
            const auto previous = lines.toPreviousBoundary();
            while (end > begin + 3 * width / 4 && boundaries[end] > previous) --end;
            if (boundaries[end] != previous) end = begin + width;
        }
        offsets.push_back(boundaries[end]);
        begin = end;
    }
    const auto pages = static_cast<uint32_t>(offsets.size());
    offsets.push_back(text.size());
    page = std::clamp(page, 1U, pages);
    const auto start = offsets[page - 1];
    return {text.mid(start, offsets[page] - start).toStdString(), page, pages};
}

PanelText::PanelText() = default;
PanelText::~PanelText() = default;

bool PanelText::setEnglish(bool english) {
    if (english == english_) return false;
    if (english && !translator_) {
        translator_ = std::make_unique<QTranslator>();
        (void)translator_->load(QStringLiteral(":/i18n/modern-ime_en.qm"));
    }
    if (english && translator_->isEmpty()) return false;
    english_ = english;
    return true;
}

QTranslator *PanelText::translator() const {
    return english_ ? translator_.get() : nullptr;
}

std::string PanelText::modeBadge(const PanelMode &mode, bool showSmartPunctuation) const {
    if (mode.mode == InputMode::English) return label(QT_TRANSLATE_NOOP("Panel", "英文"));
    std::string result;
    if (mode.prediction) {
        result = label(QT_TRANSLATE_NOOP("Panel", "联想"));
    } else {
        result = mode.mode == InputMode::Auto ? label(QT_TRANSLATE_NOOP("Panel", "智能"))
               : mode.temporary ? label(QT_TRANSLATE_NOOP("Panel", "临时中文"))
                                : label(QT_TRANSLATE_NOOP("Panel", "中文"));
        const auto scheme = schemeName(mode.scheme);
        if (!scheme.empty()) result += "·" + scheme;
        if (mode.traditional) result += label(QT_TRANSLATE_NOOP("Panel", "·繁"));
        if (mode.single_character) result += label(QT_TRANSLATE_NOOP("Panel", "·单字"));
        if (mode.selecting_prefix) result += label(QT_TRANSLATE_NOOP("Panel", "·选段"));
    }
    if (mode.punctuation == PunctuationMode::English) result += label(QT_TRANSLATE_NOOP("Panel", "·英文标点"));
    else if (mode.punctuation == PunctuationMode::Chinese) result += label(QT_TRANSLATE_NOOP("Panel", "·中文标点"));
    else if (showSmartPunctuation) result += label(QT_TRANSLATE_NOOP("Panel", "·自动标点"));
    return result;
}

std::string PanelText::digitHint(bool literal, bool canChoose, const ConfigSnapshot &config) const {
    auto result = literal ? label(QT_TRANSLATE_NOOP("Panel", "数字直输"))
                          : label(QT_TRANSLATE_NOOP("Panel", "数字续写"));
    if (!canChoose) return result;
    const auto &previous = config.previous_candidate_hotkey;
    const auto &next = config.next_candidate_hotkey;
    const auto keys = previous == "Left" && next == "Right" ? "←→" : hotkeyLabel(previous) + " / " + hotkeyLabel(next);
    result += localized(QT_TRANSLATE_NOOP("Panel", " · %1 选词")).arg(QString::fromStdString(keys)).toStdString();
    return result;
}

std::string PanelText::correctionLabel() const {
    return annotation(QStringLiteral("纠错")).toStdString();
}

QString PanelText::annotation(const QString &tag) const {
    if (!english_ || tag.isEmpty()) return tag;
    const bool components = tag.startsWith(QStringLiteral("拆字 "));
    const auto text = translator_->translate("CandidateLabels", components ? "拆字 %1" : tag.toUtf8().constData());
    if (text.isEmpty()) return tag;
    return components ? text.arg(tag.mid(3)) : text;
}

std::string PanelText::finishTypingHint() const {
    return label(QT_TRANSLATE_NOOP("Panel", "选词后听写"));
}

std::string PanelText::voiceStatus(VoiceState state) const {
    switch (state) {
    case VoiceState::Starting: return label(QT_TRANSLATE_NOOP("Panel", "↻ 正在连接麦克风"));
    case VoiceState::Listening: return label(QT_TRANSLATE_NOOP("Panel", "聆听中"));
    case VoiceState::Finalizing: return label(QT_TRANSLATE_NOOP("Panel", "正在整理"));
    case VoiceState::Review: return label(QT_TRANSLATE_NOOP("Panel", "识别完成"));
    case VoiceState::Error: return label(QT_TRANSLATE_NOOP("Panel", "! 语音错误"));
    default: return {};
    }
}

std::string PanelText::voiceControlHint(VoiceState state, const ConfigSnapshot &config,
                                        uint32_t page, uint32_t pages) const {
    const auto cancel = QString::fromStdString(hotkeyLabel(config.cancel_hotkey));
    if (state == VoiceState::Review) {
        const auto commit = QString::fromStdString(hotkeyLabel(config.commit_raw_hotkey));
        if (pages > 1) {
            return localized(QT_TRANSLATE_NOOP("Panel", "%1/%2  %3/%4 翻页  %5 提交  %6 取消"))
                .arg(page).arg(pages)
                .arg(QString::fromStdString(hotkeyLabel(config.previous_page_hotkey)),
                     QString::fromStdString(hotkeyLabel(config.next_page_hotkey)), commit, cancel).toStdString();
        }
        return localized(QT_TRANSLATE_NOOP("Panel", "%1 提交  %2 取消")).arg(commit, cancel).toStdString();
    }
    if (state == VoiceState::Listening && !config.voice_hotkey.empty()) {
        const auto *pattern = config.voice_trigger == VoiceTriggerMode::Toggle
                                  ? QT_TRANSLATE_NOOP("Panel", "再按 %1 结束  %2 取消")
                                  : QT_TRANSLATE_NOOP("Panel", "松开 %1 结束  %2 取消");
        return localized(pattern).arg(QString::fromStdString(hotkeyLabel(config.voice_hotkey)), cancel).toStdString();
    }
    return localized(QT_TRANSLATE_NOOP("Panel", "%1 取消")).arg(cancel).toStdString();
}

std::string PanelText::voiceErrorText(ErrorCode error) const {
    switch (error) {
    case ErrorCode::AudioDeviceMissing: return label(QT_TRANSLATE_NOOP("Panel", "未找到可用麦克风"));
    case ErrorCode::AudioPermissionDenied: return label(QT_TRANSLATE_NOOP("Panel", "麦克风权限被拒绝"));
    case ErrorCode::AudioBufferOverrun: return label(QT_TRANSLATE_NOOP("Panel", "录音缓冲区溢出"));
    case ErrorCode::AudioStreamSilent: return label(QT_TRANSLATE_NOOP("Panel", "麦克风没有传入声音"));
    case ErrorCode::ModelMissing: return label(QT_TRANSLATE_NOOP("Panel", "语音模型未安装"));
    case ErrorCode::ModelCorrupt: return label(QT_TRANSLATE_NOOP("Panel", "语音模型已损坏"));
    case ErrorCode::ModelLoadFailed: return label(QT_TRANSLATE_NOOP("Panel", "语音模型无法加载"));
    case ErrorCode::RecognizerTooSlow: return label(QT_TRANSLATE_NOOP("Panel", "语音识别速度过慢"));
    case ErrorCode::FocusChanged: return label(QT_TRANSLATE_NOOP("Panel", "输入焦点已改变"));
    case ErrorCode::EmptySpeech: return label(QT_TRANSLATE_NOOP("Panel", "未检测到语音"));
    case ErrorCode::RecognizerNoResult: return label(QT_TRANSLATE_NOOP("Panel", "听到了语音，但未识别出文字"));
    case ErrorCode::StorageFailure: return label(QT_TRANSLATE_NOOP("Panel", "语音配置无法保存"));
    default: return label(QT_TRANSLATE_NOOP("Panel", "语音请求未完成"));
    }
}

std::string PanelText::voiceErrorHint(ErrorCode error) const {
    switch (error) {
    case ErrorCode::AudioDeviceMissing: return label(QT_TRANSLATE_NOOP("Panel", "请在设置的「语音」页选择麦克风"));
    case ErrorCode::AudioStreamSilent: return label(QT_TRANSLATE_NOOP("Panel", "请检查静音开关，或重连麦克风"));
    case ErrorCode::EmptySpeech: return label(QT_TRANSLATE_NOOP("Panel", "靠近麦克风说话，或检查输入音量"));
    case ErrorCode::ModelMissing:
    case ErrorCode::ModelCorrupt:
    case ErrorCode::ModelLoadFailed: return label(QT_TRANSLATE_NOOP("Panel", "在设置的「语音」页安装或修复模型"));
    case ErrorCode::RecognizerNoResult: return label(QT_TRANSLATE_NOOP("Panel", "短词或专名可加入个人词库后重试"));
    default: return label(QT_TRANSLATE_NOOP("Panel", "请稍后重试"));
    }
}

std::string PanelText::listeningPrompt() const {
    return label(QT_TRANSLATE_NOOP("Panel", "请说话…"));
}

QString PanelText::localized(const char *source) const {
    if (english_) {
        const auto translated = translator_->translate("Panel", source);
        if (!translated.isEmpty()) return translated;
    }
    return QString::fromUtf8(source);
}

std::string PanelText::label(const char *source) const {
    return english_ ? localized(source).toStdString() : std::string(source);
}

std::string PanelText::schemeName(PinyinScheme scheme) const {
    switch (scheme) {
    case PinyinScheme::ShuangpinXiaohe: return label(QT_TRANSLATE_NOOP("Panel", "小鹤"));
    case PinyinScheme::ShuangpinZiranma: return label(QT_TRANSLATE_NOOP("Panel", "自然码"));
    case PinyinScheme::ShuangpinMS: return label(QT_TRANSLATE_NOOP("Panel", "微软"));
    case PinyinScheme::ShuangpinZiguang: return label(QT_TRANSLATE_NOOP("Panel", "紫光"));
    case PinyinScheme::ShuangpinABC: return "ABC";
    case PinyinScheme::ShuangpinZhongwenzhixing: return label(QT_TRANSLATE_NOOP("Panel", "中星"));
    case PinyinScheme::ShuangpinPinyinJiajia: return label(QT_TRANSLATE_NOOP("Panel", "加加"));
    default: return {};
    }
}

} // namespace modernime
