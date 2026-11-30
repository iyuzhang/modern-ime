#pragma once

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace modernime {

inline constexpr uint32_t kProtocolVersion = 1;
inline constexpr uint32_t kLexiconFormatVersion = 1;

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
enum class CandidateLayout { Horizontal, Vertical };
enum class CandidateAction : int32_t { Select = 0, PreviousPage = 1, NextPage = 2 };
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
    std::vector<Candidate> candidates;
    int selected = 0;
    int page = 1;
    int pages = 1;
    CandidateLayout layout = CandidateLayout::Horizontal;
    std::string mode = "中文";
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
    // Retain the existing on/off preference when migrating older configs.
    bool control_mode_toggle = true;
    // Toggles a context-local Chinese override in Auto mode.
    std::string mode_toggle_hotkey = "Control+Alt+space";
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
    VoiceTriggerMode voice_trigger = VoiceTriggerMode::PushToTalk;
    bool voice_auto_commit = false;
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
    std::string model_id = "sherpa-onnx-streaming-zipformer-zh-int8-2025-06-30";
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
};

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
// Normalizes a live ASR preview while removing unstable trailing punctuation.
// Internal punctuation restored by the model is retained.
std::string previewVoiceTranscript(std::string_view value);

} // namespace modernime
