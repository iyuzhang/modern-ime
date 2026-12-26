#pragma once

#include "contracts/contracts.h"
#include "language-core/language_core.h"
#include "shared/panel_text.h"

#include <fcitx/addonfactory.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <fcitx-utils/dbus/bus.h>
#include <fcitx-utils/dbus/servicewatcher.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/trackableobject.h>

#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fcitx {
class CandidateList;
class InputContext;
} // namespace fcitx

namespace modernime {

struct CaretPosition {
    size_t cursor;
    size_t byte_offset;
    size_t following_bytes;
    bool starts_line;
};

class CompositionState final : public fcitx::InputContextProperty {
public:
    struct PreeditOrigin {
        size_t cursor;
        size_t document_bytes;
    };
    // Compares a pending edit without retaining the surrounding text.
    struct EditFingerprint {
        size_t bytes = 0;
        size_t value = 0;

        static EditFingerprint trailing(std::string_view text);
        void append(std::string_view text);
        bool matchesEnd(std::string_view text) const;
    };
    // Tracks a short burst of commits until the editor reports their exact text and caret.
    struct PendingText {
        enum class Ending { Other, Han, Number, ChineseCloser };
        PreeditOrigin origin{};
        EditFingerprint before;
        EditFingerprint after;
        std::array<EditFingerprint, 8> edits{};
        size_t count = 0;
        Ending ending = Ending::Other;
        std::string number_context;
        SubcommandHints interrupted_command;
        bool deferred_command_reply = false;
        bool han_spacing_suspended = false;
        std::chrono::steady_clock::time_point expires{};
        std::chrono::steady_clock::time_point han_spacing_until{};

        bool atOrigin(const fcitx::InputContext *context) const;
        bool awaitingReply(const fcitx::InputContext *context) const { return count && atOrigin(context); }
        bool pendingHan(const fcitx::InputContext *context) const;
        bool pendingCloser(const fcitx::InputContext *context) const;
        std::string_view pendingNumber(const fcitx::InputContext *context) const;
        void append(const fcitx::InputContext *context, std::string_view text, Ending tail = Ending::Other);
        bool acknowledge(const fcitx::InputContext *context);
        bool repeatsCommit(const fcitx::InputContext *context) const;
    };
    // Track a commit using caret motion only when the client supplies no surrounding text.
    struct CursorHint {
        enum class Ending { None, Han, Ascii, Digit };
        Ending pending = Ending::None;
        Ending before = Ending::None;
        int left = 0;
        int top = 0;
        int height = 0;
        std::chrono::steady_clock::time_point committed_at{};
        enum class Motion { None, Advance, Confirmed };
        Motion motion = Motion::None;
        bool started_word = false;

        void observe(const fcitx::InputContext *context);
        void beginKey(bool composing, bool letter);
    };
    struct SpacedDigit {
        size_t cursor;
        size_t following_bytes;
        char digit;
        EditFingerprint before;
        bool interrupted = false;
        bool acknowledged = false;
    };
    struct InlineCommit {
        PreeditOrigin origin;
        size_t byte_offset;
        size_t cursor;
        std::string preedit;
        EditFingerprint han_ending;
        enum class Echo { None, Prefix, Complete };
        Echo echo = Echo::None;
    };
    struct RawCommitKey {
        fcitx::Key key;
        int release_time = 0;
    };
    struct LiteralToken {
        size_t length = 0;
        size_t leading_letters = 0;
        size_t colon = 0;
        enum class Syntax {
            Plain, Path, Subscript, AfterWildcard, AfterBracket, AfterBacktick, AfterReturn, AwaitingLineBreak
        };
        enum class Prefix { Other, Han, Star };
        Syntax syntax = Syntax::Plain;
        Prefix prefix = Prefix::Other;
        bool inline_code = false;
        std::optional<CaretPosition> start;
        // A delayed caret update must reach this offset within the token.
        size_t next_acknowledgement = 0;
        EditFingerprint before;
        EditFingerprint expected;
        // Classify the last few keys for punctuation without retaining their text.
        static constexpr size_t kTailLimit = 3;
        std::array<EditFingerprint, kTailLimit> prefixes{};
        std::array<char, kTailLimit> tail_classes{};
        std::chrono::steady_clock::time_point tail_expires{};
        // Retain a bounded series of prefixes only while the first commit is unconfirmed.
        std::array<EditFingerprint, 4> pending_prefixes{};
        std::chrono::steady_clock::time_point pending_until{};
        bool awaiting_first_direct_key = false;

        void noteSyntax(std::string_view text);
        void noteInitialLetters(std::string_view text);
        void suspendReporting();
        void appendByte(std::string_view text);
        void removeByte();
        std::string pendingClasses(const fcitx::InputContext *context) const;
        bool matchesEdit(std::string_view suffix, bool pendingCaret) const;
        void noteOrigin(const fcitx::InputContext *context, CaretPosition point, bool spacing);
        void awaitAnchor();
        bool anchorAtCaret(const fcitx::InputContext *context);
        void recordProgress(const fcitx::InputContext *context);
        bool isUrl() const { return colon && length >= colon + 2; }
    };
    // Tracks a pending edit inside a smart pair across one client reset.
    struct PairedEdit {
        enum class Reply { Waiting, Deferred, PendingCaret, Confirmed };
        Reply reply = Reply::Waiting;
        CaretPosition origin{};
        size_t end_cursor = 0;
        EditFingerprint before;
        EditFingerprint inserted;
        std::chrono::steady_clock::time_point expires{};
        std::optional<PunctuationEngine> interrupted;
        bool accepts_digits = false;
        bool before_closer = false;
        unsigned digits = 0;

        bool matchesText(const fcitx::InputContext *context) const;
        bool complete(const fcitx::InputContext *context) const;
        bool atOrigin(const fcitx::InputContext *context) const;
    };
    struct InterruptedLiteral {
        LiteralToken token;
        std::chrono::steady_clock::time_point expires;
        PunctuationEngine punctuation;
        enum class Reply { Waiting, Received, Prefix, PendingCaret };
        Reply reply = Reply::Waiting;
    };

    void resetPairs() {
        punctuation.resetPairs();
        paired_edit.reset();
    }
    void trackPairedEdit(const fcitx::InputContext *context, std::optional<CaretPosition> point,
                         std::string_view text);
    void observePairedEdit(const fcitx::InputContext *context);
    std::optional<PairedEdit> interruptedPair() const;
    void checkPairedEdit(const fcitx::InputContext *context, const fcitx::Key &key, bool shortcut);

    bool hasComposition() const { return !buffer.empty() || !selected_text.empty(); }
    bool hasInlineEcho() const { return inline_commit && inline_commit->echo == InlineCommit::Echo::Complete; }
    bool hasVisibleCandidates() const { return hasComposition() || prediction_active; }
    void clearChineseContext() {
        recent_chinese_words.clear();
        recent_chinese_ending = {};
        last_chinese_full_pinyin.clear();
    }
    void discardPendingCommit() {
        pending_commit_timer.reset();
        pending_commit.reset();
    }

    std::string buffer;
    std::optional<PreeditOrigin> preedit_origin;
    PendingText pending_text;
    std::optional<PairedEdit> paired_edit;
    CursorHint cursor_hint;
    EditFingerprint unconfirmed_number;
    bool unconfirmed_space = false;
    std::optional<SpacedDigit> spaced_digit;
    std::optional<InlineCommit> inline_commit;
    PinyinSession pinyin_session;
    size_t buffer_cursor = 0;
    std::string segmented_preedit;
    std::vector<size_t> syllable_boundaries;
    std::string selected_text;
    std::string selected_canonical_text;
    std::string selected_reading;
    std::string selected_full_pinyin;
    struct SelectedSegment {
        size_t text_size = 0;
        size_t canonical_size = 0;
        size_t reading_size = 0;
        size_t word_count = 0;
        std::string full_pinyin;
        CandidateSource source = CandidateSource::Pinyin;
    };
    struct PendingCommit {
        std::string reading;
        std::string full_pinyin;
        std::string canonical_text;
        std::string scope;
        bool literal = false;
        std::vector<std::string> word_segments;
        bool add_to_user_dict = false;
        bool record_lexeme = false;
        bool history_only = false;
        double base_weight = 0.0;
        size_t han_chars = 0;
        bool was_promoted_learned = false;
        std::string rival_promoted_output;
        size_t trailing_punc_chars = 0;
        size_t backspaces_seen = 0;
        bool cancelled = false;
        bool penalized = false;
    };

    std::vector<std::string> selected_words;
    std::vector<SelectedSegment> selected_segments;
    std::vector<Candidate> candidates;
    std::optional<PendingCommit> pending_commit;
    std::unique_ptr<fcitx::EventSourceTime> pending_commit_timer;
    bool prediction_active = false;
    bool single_char_only = false;
    bool selecting_prefix = false;
    DigitAction digit_action = DigitAction::Select;
    std::vector<std::string> recent_chinese_words;
    EditFingerprint recent_chinese_ending;
    std::string last_chinese_full_pinyin;
    std::optional<RawCommitKey> raw_commit_key;
    uint64_t focus_generation = 0;
    std::string voice_session_id;
    VoiceState voice_state = VoiceState::Idle;
    std::string voice_result;
    uint32_t voice_review_page = 1;
    // Hold confirmed text only while the preceding automatic transcript is in flight.
    std::optional<std::string> after_voice;
    bool voice_native_panel = false;
    bool voice_stop_requested = false;
    bool voice_followup_requested = false;
    bool voice_preedit_hint = false;
    std::optional<fcitx::Key> voice_pressed_key;
    bool shift_pressed = false;
    bool shift_pressed_alone = false;
    std::chrono::steady_clock::time_point shift_press_time{};
    bool manual_chinese = false;
    bool shift_mode_override = false;
    std::optional<PunctuationMode> punctuation_override;
    std::optional<bool> traditional_override;
    LiteralToken literal;
    std::optional<InterruptedLiteral> interrupted_literal;
    bool last_commit_was_ascii_word = false;
    bool last_commit_was_digit = false;
    SubcommandHints subcommands;
    PunctuationEngine punctuation;
    std::unique_ptr<fcitx::EventSource> pending_voice_release;
    std::unique_ptr<fcitx::EventSource> pending_voice_commit;
    std::unique_ptr<fcitx::EventSourceTime> voice_result_timeout;
    std::unique_ptr<fcitx::EventSourceTime> voice_notice_timeout;
    std::unique_ptr<fcitx::dbus::Slot> voice_start_request;
    std::unique_ptr<fcitx::dbus::Slot> voice_stop_request;
    VoiceTriggerMode voice_trigger = VoiceTriggerMode::PushToTalk;
    bool voice_auto_commit = false;
    int candidate_page_size = 7;
    CandidateLayout candidate_layout = CandidateLayout::Horizontal;
};

class ModernEngine final : public fcitx::InputMethodEngineV2 {
public:
    explicit ModernEngine(fcitx::Instance *instance);
    ~ModernEngine() override;

    void keyEvent(const fcitx::InputMethodEntry &entry, fcitx::KeyEvent &event) override;
    void activate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reset(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    const fcitx::Configuration *getConfig() const override;
    void reloadConfig() override;
    void setSubConfig(const std::string &path, const fcitx::RawConfig &request) override;
    std::string subMode(const fcitx::InputMethodEntry &entry, fcitx::InputContext &context) override;
    std::string subModeIconImpl(const fcitx::InputMethodEntry &entry, fcitx::InputContext &context) override;
    std::string subModeLabelImpl(const fcitx::InputMethodEntry &entry, fcitx::InputContext &context) override;
    void selectCandidate(fcitx::InputContext *context, Candidate candidate, size_t globalIndex = 0);

private:
    // Composition and editing helpers (engine_composition.cpp)
    enum class UpdateReason { Edit, Typing, Refresh, SelectPrefix };
    void update(fcitx::InputContext *context, UpdateReason reason = UpdateReason::Edit);
    void clear(fcitx::InputContext *context, bool resetContextMemory = false);
    void eraseComposition(fcitx::InputContext *context, bool wholeSyllable = false);
    void deleteForward(fcitx::InputContext *context);
    bool movePreeditCursor(fcitx::InputContext *context, int delta, bool toEdge = false, bool bySyllable = false);
    void selectWithSpace(fcitx::InputContext *context, const fcitx::CandidateList &list);
    bool applyCandidate(fcitx::InputContext *context, const Candidate &candidate, size_t globalIndex,
                        std::optional<char> separator = {});
    bool prepareTokenJoin(fcitx::InputContext *context, const fcitx::Key &key,
                          const std::shared_ptr<fcitx::CandidateList> &list);
    void insertIntoBuffer(fcitx::InputContext *context, const fcitx::Key &key, bool uppercaseLetter = false);
    void commitComposition(fcitx::InputContext *context, std::string text, bool isChinese = true,
                           const std::vector<std::string> &wordSegments = {},
                           std::string lastFullPinyin = {}, std::string_view suffix = {});
    void showPredictions(fcitx::InputContext *context);
    void dismissPredictions(fcitx::InputContext *context);

    // Tracks deferred learning and explicit forget operations (engine_learning.cpp).
    bool canLearn(const fcitx::InputContext *context) const;
    std::optional<CompositionState::PendingCommit> literalLearning(
        fcitx::InputContext *context, std::string_view word);
    std::optional<CompositionState::PendingCommit> candidateLearning(
        fcitx::InputContext *context, const Candidate &candidate, size_t globalIndex,
        const CompositionAdvance &advance, const std::vector<std::string> &segments);
    void queuePendingCommit(fcitx::InputContext *context, CompositionState::PendingCommit commit);
    void flushPendingCommit(fcitx::InputContext *context);
    void handlePendingCommitKey(fcitx::InputContext *context, const fcitx::KeyEvent &event, bool shortcutModifier);
    bool forgetCandidateAt(fcitx::InputContext *context,
                           const std::shared_ptr<fcitx::CandidateList> &list,
                           int index);

    // Tracks direct typing and client updates (engine_passthrough.cpp and engine_client_updates.cpp).
    void beginLiteral(fcitx::InputContext *context, std::string_view text, std::optional<CaretPosition> start);
    std::optional<CompositionState::InterruptedLiteral> interruptedLiteral(fcitx::InputContextEvent &event);
    void noteSurroundingTextUpdate(fcitx::InputContext *context);
    void applyClientUpdates(fcitx::InputContext *context, CompositionState *current, bool shortcutModifier);
    void handleStandaloneKey(fcitx::InputContext *context, fcitx::KeyEvent &event);
    bool handleLiteralPassthrough(fcitx::InputContext *context, fcitx::KeyEvent &event, bool shortcutModifier);

    // Handles editing and candidate navigation shortcuts (engine_shortcuts.cpp).
    bool handleShiftTapKey(fcitx::InputContext *context, fcitx::KeyEvent &event);
    void notifyModeChange(fcitx::InputContext *context);
    bool handleModeToggles(fcitx::InputContext *context, fcitx::KeyEvent &event);
    bool handleCompositionEditKeys(fcitx::InputContext *context, fcitx::KeyEvent &event);
    bool handleForgetCandidateKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                  const std::shared_ptr<fcitx::CandidateList> &list);
    bool handleDigitKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                        const std::shared_ptr<fcitx::CandidateList> &list);
    bool handleShuangpinFinalKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                 const std::shared_ptr<fcitx::CandidateList> &list);
    bool handleBracketKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                          const std::shared_ptr<fcitx::CandidateList> &list);
    bool handleMinusEqualKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                             const std::shared_ptr<fcitx::CandidateList> &list);
    void commitBeforePunctuation(fcitx::InputContext *context, const std::shared_ptr<fcitx::CandidateList> &list,
                                 char punctuation);
    std::string commitSuffix(fcitx::InputContext *context, std::optional<char> separator,
                             bool literal, std::string_view word);
    bool handlePunctuationKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                              const std::shared_ptr<fcitx::CandidateList> &list, std::string_view pending = {});
    bool navigateCandidates(const fcitx::KeyEvent &event, fcitx::CandidateList &list);
    PunctuationContext buildPunctuationContext(fcitx::InputContext *context, const CompositionState *current,
                                               char separator, std::string_view pending = {}) const;

    // UI bridge and Wayland/X11 publishing helpers (engine_ui.cpp)
    bool wantsModernUi(fcitx::InputContext *context) const;
    bool shouldUseModernUi(fcitx::InputContext *context) const;
    void installInputPanelCallback(fcitx::InputContext *context);
    void renderCandidates(fcitx::InputContext *context, bool preservePosition = false);
    void refreshInputPanel(fcitx::InputContext *context);
    void refreshAfterNavigation(fcitx::InputContext *context);
    void handleCandidateUiOwner(const std::string &owner);
    void publish(fcitx::InputContext *context, bool visible);
    void trackCandidatePage(fcitx::InputContext *context,
                            const std::shared_ptr<fcitx::CandidateList> &list,
                            CandidateSnapshot &snapshot);
    void handleCandidateAction(fcitx::dbus::Message &message);
    void sendCandidateSnapshot();
    void ensureCandidateUi();
    std::string digitHint(const CompositionState *current) const;
    std::string modeBadge(const CompositionState *current, bool showSmartPunctuation = false) const;

    // Voice session helpers (engine_voice.cpp)
    void watchVoiceService();
    void requestVoice(fcitx::InputContext *context);
    void stopVoice(fcitx::InputContext *context);
    void cancelVoice(fcitx::InputContext *context);
    bool navigateVoiceReview(fcitx::InputContext *context, fcitx::KeyEvent &event);
    bool handleVoiceTyping(fcitx::InputContext *context, fcitx::KeyEvent &event, bool shiftedLetter);
    void commitTypedText(fcitx::InputContext *context, const std::string &text);
    void commitVoiceResult(fcitx::InputContext *context);
    void finishVoice(fcitx::InputContext *context, std::string transcript = {});
    void handleVoiceEvent(const VoiceEvent &event);
    void hideVoicePanel(fcitx::InputContext *context);
    void showVoiceNotice(fcitx::InputContext *context, ErrorCode error);

    // State, config, and persistence helpers (engine.cpp)
    void resetContext(fcitx::InputContext *context);
    void watchCursor(fcitx::InputContext *context, CompositionState::CursorHint::Ending ending);
    void handleCapabilityChange(const fcitx::CapabilityChangedEvent &event);
    void handleLearningReset();
    void refreshCompositions(UpdateReason reason = UpdateReason::Refresh);
    void applyConfig(CompositionState *current) const;
    InputMode effectiveInputMode(const CompositionState *current) const;
    PunctuationMode effectivePunctuationMode(const CompositionState *current) const;
    bool effectiveTraditional(const CompositionState *current) const;
    InputContextFeatures inputFeatures(fcitx::InputContext *context, const CompositionState *current) const;
    bool matchesHotkey(const fcitx::KeyEvent &event, const std::string &hotkey) const;
    void scheduleUserModelSave();
    void scheduleLexiconRefresh();
    void recordCommitToService(const std::string &reading, const std::string &text,
                               const std::string &scope, bool literal,
                               bool recordLexeme = true, double baseWeight = 0.0);
    void recordPenalizeToService(const std::string &reading, const std::string &text);
    void recordForgetToService(const std::string &reading, const std::string &text);
    CompositionState *state(fcitx::InputContext *context);

    fcitx::Instance *instance_;
    fcitx::dbus::Bus bus_;
    LanguageCore language_;
    PanelText panel_text_;
    fcitx::FactoryFor<CompositionState> factory_;
    fcitx::dbus::ServiceWatcher service_watcher_;
    std::unique_ptr<fcitx::dbus::Slot> commit_applied_slot_;
    std::unique_ptr<fcitx::dbus::Slot> lexicon_changed_slot_;
    std::unique_ptr<fcitx::dbus::Slot> learned_cleared_slot_;
    std::unique_ptr<fcitx::dbus::Slot> dictionaries_changed_slot_;
    std::unique_ptr<fcitx::dbus::Slot> voice_updated_slot_;
    std::unique_ptr<fcitx::dbus::ServiceWatcherEntry> voice_service_watch_;
    std::unique_ptr<fcitx::dbus::Slot> candidate_action_slot_;
    std::unique_ptr<fcitx::dbus::ServiceWatcherEntry> candidate_ui_watch_;
    std::string candidate_ui_owner_;
    std::optional<CandidateSnapshot> candidate_snapshot_;
    fcitx::TrackableObjectReference<fcitx::InputContext> candidate_context_;
    std::weak_ptr<fcitx::CandidateList> candidate_list_;
    std::unique_ptr<fcitx::EventSource> candidate_ui_publish_;
    std::unique_ptr<fcitx::EventSourceTime> user_model_save_timer_;
    std::unique_ptr<fcitx::EventSourceTime> lexicon_refresh_timer_;
    ConfigSnapshot config_;
    std::string producer_id_;
    uint64_t next_sequence_ = 0;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> cursor_rect_watcher_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> capability_watcher_;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> surrounding_text_watcher_;
    std::chrono::steady_clock::time_point last_candidate_ui_start_{};
    std::string acknowledged_commit_sender_;
};

class ModernEngineFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override;
};

} // namespace modernime
