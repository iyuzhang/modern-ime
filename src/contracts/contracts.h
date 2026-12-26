#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace modernime {

inline constexpr uint32_t kProtocolVersion = 1;
inline constexpr auto kSmallVoiceModel = "wenetspeech-zipformer-small";
inline constexpr auto kLargeVoiceModel = "wenetspeech-zipformer-large";
inline constexpr auto kDefaultVoiceModel = kLargeVoiceModel;
inline constexpr uint32_t kLexiconFormatVersion = 1;
inline constexpr size_t kMaxConfigBytes = 64 * 1024;
inline constexpr size_t kMaxLexiconBackupBytes = 32 * 1024 * 1024;

enum class ErrorCode {
    AudioDeviceMissing,
    AudioPermissionDenied,
    AudioBufferOverrun,
    AudioStreamSilent,
    ModelMissing,
    ModelCorrupt,
    ModelLoadFailed,
    RecognizerTooSlow,
    FocusChanged,
    EmptySpeech,
    RecognizerNoResult,
    InvalidRequest,
    StorageFailure,
};

enum class VoiceState { Idle, Starting, Listening, Finalizing, Review, Committing, Error };
enum class VoiceTriggerMode { PushToTalk, Toggle };
enum class InputMode { Auto, Chinese, English };
enum class PinyinScheme {
    FullPinyin,
    ShuangpinXiaohe,
    ShuangpinZiranma,
    ShuangpinMS,
    ShuangpinZiguang,
    ShuangpinABC,
    ShuangpinZhongwenzhixing,
    ShuangpinPinyinJiajia,
};
enum class PunctuationMode { Smart, Chinese, English };
enum class DigitPolicy { Smart, Select, Literal };
enum class CandidateUiMode { Auto, Modern, Native };
enum class CandidateLayout { Horizontal, Vertical };
enum class CandidateAction : int32_t { Select = 0, PreviousPage = 1, NextPage = 2, Forget = 3 };
enum class CandidateSource {
    Pinyin,
    UserCurated,
    LearnedPromoted,
    LearnedProbation,
    Literal,
    Special,
    Prediction,
    Correction,
    Quantity,
    Continuation,
    Mixed,
};
inline constexpr auto CANDIDATE_UI_SERVICE = "org.modernime.UI1";
inline constexpr auto CANDIDATE_UI_PATH = "/org/modernime/UI1";
inline constexpr auto CANDIDATE_ACTION_SIGNAL = "CandidateAction";
enum class CandidateTheme {
    Midnight,
    Aurora,
    Cloud,
    Ink,
    Starlight,
    Sakura,
    Matcha,
    Lavender,
    PeachSoda,
    MoonRabbit,
    MintCat,
    BerryBear,
    CyberNeon,
    SunsetGlow,
    ObsidianGold,
    CrystalSky,
};
enum class AnimationStyle { Pop, Soft, Off };

struct FuzzyPinyinConfig {
    bool common_typo = true;
    bool advanced_typo = true;
    bool ve_ue = true;
    bool v_u = false;
    bool z_zh = false;
    bool c_ch = false;
    bool s_sh = false;
    bool l_n = false;
    bool f_h = false;
    bool an_ang = false;
    bool en_eng = false;
    bool in_ing = false;
    bool ian_iang = false;
    bool uan_uang = false;
    bool u_ou = false;

    bool operator==(const FuzzyPinyinConfig &) const = default;
};

struct Candidate {
    std::string text;
    std::string annotation;
    bool pinned = false;
    bool literal = false;
    // Number of bytes consumed from the current ASCII reading. This is
    // engine-local metadata and is intentionally not part of UI snapshots.
    // libime emits both whole-sentence and prefix candidates; preserving the
    // endpoint lets the engine keep the unselected suffix in composition.
    size_t consumed_input = 0;
    // Canonical quote-separated full pinyin (e.g. "ni'hao") produced by the
    // decoder. Engine-local metadata used for UserDict and HistoryBigram learning.
    std::string full_pinyin;
    // Word-level lattice segments (e.g. {"你的", "审美"}) produced by libime.
    // Engine-local metadata used for bigram learning and next-word prediction.
    std::vector<std::string> word_segments;
    // Canonical Simplified Chinese text before optional Traditional conversion.
    // Engine-local metadata used for learning, deduplication, and dictionary lookup.
    std::string canonical_text;
    // Engine-local candidate origin used for promotion, renewal, and competitive demotion.
    CandidateSource source = CandidateSource::Pinyin;

    Candidate() = default;
    Candidate(std::string textValue, std::string annotationValue = {}, bool pinnedValue = false,
              bool literalValue = false, size_t consumedValue = 0, std::string fullPinyinValue = {},
              std::vector<std::string> wordSegmentsValue = {}, std::string canonicalTextValue = {},
              CandidateSource sourceValue = CandidateSource::Pinyin)
        : text(std::move(textValue)),
          annotation(std::move(annotationValue)),
          pinned(pinnedValue),
          literal(literalValue),
          consumed_input(consumedValue),
          full_pinyin(std::move(fullPinyinValue)),
          word_segments(std::move(wordSegmentsValue)),
          canonical_text(std::move(canonicalTextValue)),
          source(sourceValue) {}

    bool operator==(const Candidate &) const = default;
};

struct CandidateSnapshot {
    uint32_t protocol_version = kProtocolVersion;
    // Monotonic sequence numbers are scoped to one engine process. The
    // producer id lets a long-running candidate UI accept sequence 1 again
    // after Fcitx restarts.
    std::string producer_id;
    uint64_t sequence = 0;
    uint64_t action_revision = 0;
    std::string preedit;
    std::string display_preedit;
    int preedit_cursor = -1;
    std::vector<Candidate> candidates;
    int selected = 0;
    int page = 1;
    int pages = 1;
    CandidateLayout layout = CandidateLayout::Horizontal;
    std::string mode = "中文";
    std::string digit_hint;
    int cursor_x = -1;
    int cursor_y = -1;
    int cursor_height = 0;
    bool visible = false;
};

struct ConfigSnapshot {
    uint32_t protocol_version = kProtocolVersion;
    uint64_t version = 1;
    // Auto keeps Chinese conversion and literal developer tokens in one
    // composition. The legacy boolean remains on the wire for older settings
    // clients, but input_mode is authoritative when present.
    InputMode input_mode = InputMode::Auto;
    bool chinese_mode = true;
    PinyinScheme pinyin_scheme = PinyinScheme::FullPinyin;
    FuzzyPinyinConfig fuzzy_pinyin;
    PunctuationMode punctuation_mode = PunctuationMode::Smart;
    DigitPolicy digit_policy = DigitPolicy::Smart;
    bool shift_tap_toggle = true;
    bool traditional_chinese = false;
    bool bracket_select_char = true;
    bool minus_equal_page = true;
    bool learn_from_input = true;
    bool enable_prediction = false;
    bool enable_emoji = true;
    bool enable_quick_expressions = true;
    bool enable_english_completion = true;
    bool show_segmented_preedit = true;
    bool commit_preedit_on_focus_out = false;
    CandidateUiMode candidate_ui_mode = CandidateUiMode::Auto;
    // Retain the existing on/off preference when migrating older configs.
    bool control_mode_toggle = true;
    // Toggles a context-local Chinese override in Auto mode.
    std::string mode_toggle_hotkey = "Control+Alt+space";
    std::string punctuation_toggle_hotkey = "Control+period";
    std::string traditional_toggle_hotkey = "Control+Shift+F";
    bool insert_spacing = true;
    int candidate_count = 7;
    CandidateLayout layout = CandidateLayout::Horizontal;
    int font_size = 15;
    int corner_radius = 10;
    int opacity = 96;
    // Keep the established midnight appearance as the default so existing
    // installations do not change visual style when the new theme setting is
    // introduced.
    CandidateTheme theme = CandidateTheme::Midnight;
    AnimationStyle animation_style = AnimationStyle::Pop;
    VoiceTriggerMode voice_trigger = VoiceTriggerMode::PushToTalk;
    bool voice_auto_commit = false;
    bool voice_hold_auto_commit = true;
    bool voice_format_numbers = true;
    // These are portable Fcitx key names (for example "F8" or
    // "Control+Return"). Keeping them in the shared snapshot lets both the
    // settings application and the engine use exactly the same bindings.
    std::string voice_hotkey = "F8";
    std::string cancel_hotkey = "Escape";
    std::string commit_raw_hotkey = "Return";
    std::string previous_page_hotkey = "Page_Up";
    std::string next_page_hotkey = "Page_Down";
    std::string previous_candidate_hotkey = "Left";
    std::string next_candidate_hotkey = "Right";
    // Audio capture is opt-in. A machine-specific source must be selected;
    // falling back to a guessed source can silently capture the wrong device.
    std::string microphone;
    std::string model_id = kDefaultVoiceModel;
};

struct VoiceEvent {
    uint32_t protocol_version = kProtocolVersion;
    std::string session_id;
    uint64_t focus_generation = 0;
    VoiceState state = VoiceState::Idle;
    std::string text;
    float level = 0.0F;
    float stability = 0.0F;
    std::optional<ErrorCode> error;
};

struct PunctuatedTranscript {
    std::string text;
    bool fallback = false;
};

struct Lexeme {
    int64_t id = 0;
    std::string reading;
    std::string output;
    std::string language_tag = "und";
    std::string kind = "manual";
    bool pinned = false;
    bool blocked = false;
    double base_weight = 0.0;
    uint64_t select_count = 0;
    int64_t last_selected_at = 0;
    uint64_t negative_count = 0;
};

// Computes the decayed ranking score for a learned lexeme at the given epoch timestamp.
double learnedLexemeEffectiveScore(const Lexeme &lexeme, int64_t nowSeconds);

// Reports whether a learned lexeme meets the promotion threshold to rank above system decoding.
bool isLearnedLexemePromoted(const Lexeme &lexeme, int64_t nowSeconds);

// Reports whether a learned lexeme is in probation (eligible for slot #2 exposure only).
bool isLearnedLexemeProbation(const Lexeme &lexeme, int64_t nowSeconds);

struct InputPreference {
    std::string token;
    std::string scope;
    uint64_t literal_count = 0;
    uint64_t chinese_count = 0;
    int64_t last_selected_at = 0;
    bool last_literal = false;
};

std::string serialize(const CandidateSnapshot &snapshot);
std::optional<CandidateSnapshot> parseCandidateSnapshot(std::string_view value);
std::string serialize(const ConfigSnapshot &snapshot);
std::optional<ConfigSnapshot> parseConfigSnapshot(std::string_view value);
std::string serialize(const VoiceEvent &event);
std::optional<VoiceEvent> parseVoiceEvent(std::string_view value);
std::string errorCodeName(ErrorCode code);
std::string voiceStateName(VoiceState state);
std::string escapeJson(std::string_view value);
// Normalizes the final ASR result and guarantees a sentence boundary when the
// statistical punctuation model leaves a non-empty utterance unpunctuated.
std::string finalizeVoiceTranscript(std::string_view value);
// Keeps the recognized words intact if the punctuation model loses or changes any of them.
PunctuatedTranscript applyVoicePunctuation(std::string_view original, std::string_view restored);
// Normalizes a live ASR preview while removing unstable trailing punctuation.
// Internal punctuation restored by the model is retained.
std::string previewVoiceTranscript(std::string_view value);

} // namespace modernime
