#include "fcitx-engine/engine.h"

#include "contracts/xdg.h"
#include "fcitx-engine/engine_candidate.h"

#include <QFile>
#include <QUuid>

#ifdef emit
#undef emit
#endif
#ifdef foreach
#undef foreach
#endif
#ifdef Q_FOREACH
#undef Q_FOREACH
#endif

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx-utils/keysym.h>

#include <algorithm>
#include <cctype>

namespace modernime {
namespace {

constexpr uint64_t kVoiceReleaseTailUs = 180'000;
constexpr uint64_t kUserModelSaveDelayUs = 30'000'000;
constexpr uint64_t kLexiconRefreshDebounceUs = 150'000;
constexpr auto kServiceName = "org.modernime.Service1";
constexpr auto kServicePath = "/org/modernime/Service1";

bool isLiteralWordCharacter(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return key.isLAZ() || key.isUAZ() ||
           (text.size() == 1 && std::string_view("._-/@:+#>").find(text.front()) != std::string_view::npos);
}

bool isVModeExpressionChar(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::string_view("+-*/.()").find(text.front()) != std::string_view::npos;
}

bool startsLiteralPrefix(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && (text.front() == '/' || text.front() == '-' || text.front() == '@' || text.front() == '$');
}

bool isAsciiPunctuationKey(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()));
}

} // namespace

ModernEngine::ModernEngine(fcitx::Instance *instance)
    : instance_(instance),
      bus_(fcitx::dbus::BusType::Session),
      factory_([](fcitx::InputContext &) { return new CompositionState; }),
      language_(xdgPaths().data / "user.db"),
      service_watcher_(bus_) {
    producer_id_ = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    instance_->inputContextManager().registerProperty("modern-ime-state", &factory_);

    cursor_rect_watcher_ = instance_->watchEvent(
        fcitx::EventType::InputContextCursorRectChanged,
        fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event &event) {
            auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
            if (!context || !context->hasFocus() || !state(context)->hasVisibleCandidates()) return;
            publish(context, true);
        });

    bus_.attachEventLoop(&instance_->eventLoop());
    candidate_ui_watch_ = service_watcher_.watchService(CANDIDATE_UI_SERVICE, [this](const auto &, const auto &, const auto &owner) {
        candidate_ui_owner_ = owner;
        sendCandidateSnapshot();
    });
    candidate_action_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(std::string{}, CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, CANDIDATE_ACTION_SIGNAL),
        [this](fcitx::dbus::Message &message) {
            handleCandidateAction(message);
            return true;
        });
    lexicon_changed_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(std::string{}, kServicePath, kServiceName, "LexiconChanged"),
        [this](fcitx::dbus::Message &) {
            // Skip redundant full SQLite reloads triggered by our own local D-Bus writes.
            const auto elapsed = std::chrono::steady_clock::now() - last_local_commit_;
            if (pending_local_lexicon_events_ > 0 && elapsed < std::chrono::milliseconds(500)) {
                --pending_local_lexicon_events_;
                return true;
            }
            pending_local_lexicon_events_ = 0;
            scheduleLexiconRefresh();
            return true;
        });
    learned_cleared_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(std::string{}, kServicePath, kServiceName, "LearnedCleared"),
        [this](fcitx::dbus::Message &) {
            pending_local_lexicon_events_ = 0;
            language_.clearUserModel();
            scheduleLexiconRefresh();
            return true;
        });
    dictionaries_changed_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(std::string{}, kServicePath, kServiceName, "DictionariesChanged"),
        [this](fcitx::dbus::Message &) {
            language_.reloadExtraDictionaries();
            return true;
        });
    voice_updated_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(kServiceName, kServicePath, kServiceName, "VoiceUpdated"),
        [this](fcitx::dbus::Message &message) {
            std::string payload;
            if (message >> payload) {
                if (const auto event = parseVoiceEvent(payload)) handleVoiceEvent(*event);
            }
            return true;
        });
    reloadConfig();
}

ModernEngine::~ModernEngine() {
    instance_->inputContextManager().foreach([this](fcitx::InputContext *ic) {
        flushPendingCommit(ic);
        return true;
    });
    language_.saveUserModel();
}

CompositionState *ModernEngine::state(fcitx::InputContext *context) {
    return context->propertyFor(&factory_);
}

void ModernEngine::activate(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    auto *current = state(context);
    current->focus_generation++;
    current->literal_prefix = false;
    current->literal_passthrough = false;
    current->passthrough_length = 0;
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    if (config_.input_mode != InputMode::Auto) current->manual_chinese = false;
    applyConfig(current);
    installInputPanelCallback(context);
}

void ModernEngine::reset(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    flushPendingCommit(context);
    auto *current = state(context);
    current->raw_commit_key.reset();
    current->voice_pressed_key.reset();
    current->shift_pressed = false;
    current->shift_pressed_alone = false;
    current->manual_chinese = false;
    current->pending_voice_release.reset();
    current->pending_voice_commit.reset();
    current->punctuation.resetQuotes();
    current->recent_chinese_words.clear();
    current->last_chinese_full_pinyin.clear();
    cancelVoice(context);
    clear(context, true);
}

std::string ModernEngine::subMode(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    const auto *current = state(&context);
    const auto mode = effectiveInputMode(current);
    if (mode == InputMode::English) return "英";
    if (effectiveTraditional(current)) return mode == InputMode::Chinese ? "繁" : "智·繁";
    return mode == InputMode::Chinese ? "中" : "智";
}

std::string ModernEngine::subModeIconImpl(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    const auto *current = state(&context);
    return effectiveInputMode(current) == InputMode::English ? "input-keyboard" : "fcitx-pinyin";
}

std::string ModernEngine::subModeLabelImpl(const fcitx::InputMethodEntry &entry, fcitx::InputContext &context) {
    return subMode(entry, context);
}

void ModernEngine::reloadConfig() {
    QFile file(QString::fromStdString((xdgPaths().config / "config.json").string()));
    if (!file.open(QIODevice::ReadOnly)) return;
    if (const auto parsed = parseConfigSnapshot(file.readAll().toStdString())) {
        config_ = *parsed;
        language_.applyConfig(config_);
    }
}

void ModernEngine::applyConfig(CompositionState *current) const {
    current->voice_trigger = config_.voice_trigger;
    current->voice_auto_commit = config_.voice_auto_commit;
    current->candidate_page_size = config_.candidate_count;
    current->candidate_layout = config_.layout;
}

InputMode ModernEngine::effectiveInputMode(const CompositionState *current) const {
    if (current && current->english_override) return InputMode::English;
    if (config_.input_mode == InputMode::Auto && current && current->manual_chinese) return InputMode::Chinese;
    return config_.input_mode;
}

PunctuationMode ModernEngine::effectivePunctuationMode(const CompositionState *current) const {
    if (current && current->punctuation_chinese_override) {
        return *current->punctuation_chinese_override ? PunctuationMode::Chinese : PunctuationMode::English;
    }
    return config_.punctuation_mode;
}

bool ModernEngine::effectiveTraditional(const CompositionState *current) const {
    if (current && current->traditional_override) return *current->traditional_override;
    return config_.traditional_chinese;
}

InputContextFeatures ModernEngine::inputFeatures(fcitx::InputContext *context, const CompositionState *current) const {
    InputContextFeatures result;
    result.mode = effectiveInputMode(current);
    result.scope = context->program();
    std::transform(result.scope.begin(), result.scope.end(), result.scope.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    const auto flags = context->capabilityFlags();
    result.terminal = flags.test(fcitx::CapabilityFlag::Terminal);
    result.url = flags.test(fcitx::CapabilityFlag::Url);
    result.email = flags.test(fcitx::CapabilityFlag::Email);
    result.code_context = current && current->literal_prefix;
    return result;
}

bool ModernEngine::matchesHotkey(const fcitx::KeyEvent &event, const std::string &hotkey) const {
    if (hotkey.empty()) return false;
    const fcitx::Key configured(hotkey);
    if (!configured.isValid() || configured.isModifier()) return false;
    const auto normalized = configured.normalize();
    return event.rawKey().normalize().check(normalized) || event.key().normalize().check(normalized);
}

void ModernEngine::scheduleUserModelSave() {
    if (user_model_save_timer_ && user_model_save_timer_->isEnabled()) return;
    user_model_save_timer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kUserModelSaveDelayUs, 0,
        [this](fcitx::EventSourceTime *, uint64_t) {
            language_.saveUserModel();
            return true;
        });
    user_model_save_timer_->setOneShot();
}

void ModernEngine::scheduleLexiconRefresh() {
    if (lexicon_refresh_timer_ && lexicon_refresh_timer_->isEnabled()) return;
    lexicon_refresh_timer_ = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kLexiconRefreshDebounceUs, 0,
        [this](fcitx::EventSourceTime *, uint64_t) {
            language_.refreshUserLexicon();
            return true;
        });
    lexicon_refresh_timer_->setOneShot();
}

void ModernEngine::recordCommitToService(const std::string &reading, const std::string &text,
                                         const std::string &scope, bool literal,
                                         bool recordLexeme, double baseWeight) {
    last_local_commit_ = std::chrono::steady_clock::now();
    ++pending_local_lexicon_events_;
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "RecordCommitV2");
    (message << reading << text << scope << literal << recordLexeme << baseWeight).send();
}

void ModernEngine::recordPenalizeToService(const std::string &reading, const std::string &text) {
    last_local_commit_ = std::chrono::steady_clock::now();
    ++pending_local_lexicon_events_;
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "PenalizeLexeme");
    (message << reading << text).send();
}

void ModernEngine::recordForgetToService(const std::string &reading, const std::string &text) {
    last_local_commit_ = std::chrono::steady_clock::now();
    ++pending_local_lexicon_events_;
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "ForgetCandidate");
    (message << reading << text).send();
}

void ModernEngine::keyEvent(const fcitx::InputMethodEntry &, fcitx::KeyEvent &event) {
    auto *context = event.inputContext();
    auto *current = state(context);
    const auto key = event.key();
    applyConfig(current);

    // Absorb synthetic release/repeat edges from the key that just committed raw text.
    if (auto &commitKey = current->raw_commit_key; commitKey && samePhysicalKey(commitKey->key, event.origKey())) {
        if (event.isRelease()) {
            commitKey->release_time = event.time();
            event.filterAndAccept();
            return;
        }
        const bool followsRepeatRelease = event.time() != 0 && event.time() == commitKey->release_time;
        if (isRepeatedKey(event) || followsRepeatRelease) {
            commitKey->release_time = 0;
            event.filterAndAccept();
            return;
        }
        commitKey.reset();
    }

    // Track Shift state and optional single-tap Shift toggle.
    if (handleShiftTapKey(context, event)) return;
    if (!event.isRelease()) current->shift_pressed_alone = false;

    // Handle mode, punctuation, and Traditional Chinese toggles.
    if (handleModeToggles(context, event)) return;

    // Handle voice input hotkey (press/release with X11 repeat debounce).
    const bool matchesPressedVoiceKey = current->voice_pressed_key && samePhysicalKey(*current->voice_pressed_key, event.origKey());
    if (matchesPressedVoiceKey || (!event.isRelease() && matchesHotkey(event, config_.voice_hotkey))) {
        if (isRepeatedKey(event)) {
            current->pending_voice_release.reset();
            event.filterAndAccept();
            return;
        }
        if (event.isRelease()) {
            current->pending_voice_release.reset();
            if (matchesPressedVoiceKey && current->voice_trigger == VoiceTriggerMode::PushToTalk) {
                const auto generation = current->focus_generation;
                auto release = instance_->eventLoop().addTimeEvent(
                    CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kVoiceReleaseTailUs, 0,
                    [this, context, generation](fcitx::EventSourceTime *, uint64_t) {
                        auto *latest = state(context);
                        if (latest->focus_generation == generation && latest->voice_pressed_key) {
                            latest->voice_pressed_key.reset();
                            stopVoice(context);
                        }
                        return true;
                    });
                release->setOneShot();
                current->pending_voice_release = std::move(release);
            } else {
                current->voice_pressed_key.reset();
            }
        } else {
            current->pending_voice_release.reset();
            if (!current->voice_pressed_key) {
                current->voice_pressed_key = event.origKey();
                requestVoice(context);
            }
        }
        event.filterAndAccept();
        return;
    }

    if (event.isRelease()) return;

    const bool shortcutModifier = hasShortcutModifier(event);
    handlePendingCommitKey(context, event, shortcutModifier);
    const bool shiftedLetter = (current->shift_pressed || event.rawKey().states().test(fcitx::KeyState::Shift) ||
                                event.origKey().states().test(fcitx::KeyState::Shift) || key.isUAZ()) &&
                               (key.isLAZ() || key.isUAZ());

    if (current->literal_passthrough) {
        if (shortcutModifier && !key.isModifier()) {
            // Terminal or editor shortcuts (e.g. Ctrl+C, Ctrl+U, Alt+T) end the
            // active code-token passthrough so subsequent input starts fresh.
            current->literal_passthrough = false;
            current->passthrough_length = 0;
            current->literal_prefix = false;
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
            return;
        }
        if (!shortcutModifier && !key.isModifier()) {
            if (key.check(FcitxKey_BackSpace)) {
                if (current->passthrough_length > 0) --current->passthrough_length;
                if (current->passthrough_length == 0) {
                    current->literal_passthrough = false;
                    current->literal_prefix = false;
                    current->last_commit_was_ascii_word = false;
                    current->last_commit_was_digit = false;
                }
                return;
            }
            const auto text = fcitx::Key::keySymToUTF8(key.sym());
            const bool wordCharacter = key.isLAZ() || key.isUAZ() || key.digitSelection() >= 0 ||
                                       (text.size() == 1 && std::string_view("._-/@:+#>\\").find(text.front()) != std::string_view::npos);
            if (!wordCharacter) {
                current->literal_passthrough = false;
                current->passthrough_length = 0;
                current->literal_prefix = false;
                current->last_commit_was_ascii_word = false;
                current->last_commit_was_digit = false;
            } else {
                ++current->passthrough_length;
                current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
                current->last_commit_was_digit = key.digitSelection() >= 0;
            }
        }
        return;
    }

    if (matchesHotkey(event, config_.cancel_hotkey)) {
        if (current->hasVisibleCandidates() || !current->voice_session_id.empty()) {
            cancelVoice(context);
            clear(context);
            event.filterAndAccept();
        } else {
            current->literal_prefix = false;
        }
        return;
    }

    if (matchesHotkey(event, config_.commit_raw_hotkey)) {
        if (current->prediction_active && !current->hasComposition()) {
            dismissPredictions(context);
            return;
        }
        if (current->hasComposition()) {
            std::optional<CompositionState::PendingCommit> deferred;
            if (!current->buffer.empty()) {
                CompositionState::PendingCommit pending;
                pending.reading = current->buffer;
                pending.canonical_text = current->buffer;
                pending.scope = inputFeatures(context, current).scope;
                pending.literal = true;
                pending.han_chars = fcitx::utf8::length(current->buffer);
                deferred = std::move(pending);
            }
            const auto text = language_.normalizeForCommit(current->selected_text + current->buffer);
            commitComposition(context, text, false);
            if (deferred) queuePendingCommit(context, std::move(*deferred));
            current->raw_commit_key = CompositionState::RawCommitKey{event.origKey()};
            event.filterAndAccept();
            return;
        }
        if (!current->voice_session_id.empty()) {
            if (current->voice_state == VoiceState::Finalizing || current->voice_stop_requested) {
                current->voice_commit_requested = true;
            } else {
                commitVoiceResult(context);
            }
            event.filterAndAccept();
        } else {
            current->literal_prefix = false;
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
        }
        return;
    }

    auto candidateList = context->inputPanel().candidateList();

    // Handle forgetting an unwanted candidate via Ctrl+Delete or Ctrl+Shift+1..9.
    if (handleForgetCandidateKey(context, event, candidateList)) return;

    // Handle preedit cursor movement and deletion (Ctrl+Left/Right, Home/End, Delete, Ctrl+BackSpace).
    if (handleCompositionEditKeys(context, event)) return;

    // Handle candidate navigation (PageUp/PageDown/Left/Right/Up/Down).
    if (candidateList && candidateList->size() && !current->prediction_active && navigateCandidates(event, *candidateList)) {
        publish(context, true);
        event.filterAndAccept();
        return;
    }

    if (shortcutModifier || key.isModifier()) {
        if (shortcutModifier && !key.isModifier()) {
            current->literal_prefix = false;
            current->literal_passthrough = false;
            current->passthrough_length = 0;
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
        }
        return;
    }

    if (effectiveInputMode(current) == InputMode::English) {
        if (current->hasVisibleCandidates()) clear(context);
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        return;
    }

    // Handle active next-word predictions (1..9 picks a prediction; other keys dismiss seamlessly).
    if (current->prediction_active && !current->hasComposition()) {
        const int selection = key.digitSelection();
        if (selection >= 0 && candidateList && selection < candidateList->size()) {
            candidateList->candidate(selection).select(context);
            event.filterAndAccept();
            return;
        }
        dismissPredictions(context);
    }

    if (key.check(FcitxKey_Tab) && current->hasComposition() && !current->buffer.empty()) {
        current->single_char_only = !current->single_char_only;
        update(context, false);
        event.filterAndAccept();
        return;
    }

    if (key.check(FcitxKey_BackSpace) && current->hasComposition()) {
        eraseComposition(context, false);
        event.filterAndAccept();
        return;
    }

    if (current->buffer.empty() && !current->selected_text.empty()) {
        if (key.check(FcitxKey_space)) {
            commitComposition(context, current->selected_text, true);
            event.filterAndAccept();
            return;
        }
        if (isAsciiPunctuationKey(key)) {
            commitComposition(context, current->selected_text, true);
            if (handlePunctuationKey(context, event, nullptr)) return;
            return;
        }
    }

    // Handle v-mode arithmetic/date punctuation (e.g. "v1+2*3", "v2026.12.8").
    if (!current->buffer.empty() && language_.isSpecialInput(current->buffer) && isVModeExpressionChar(key)) {
        insertIntoBuffer(context, key);
        update(context, false);
        event.filterAndAccept();
        return;
    }

    // Handle "-" / "=" smart paging when Chinese candidates are active.
    if (handleMinusEqualPaging(context, event, candidateList)) return;

    // Handle "[" / "]" character selection from highlighted multi-character candidate.
    if (handleBracketCharSelection(context, event, candidateList)) return;

    // Letters join the current token; developer punctuation joins only in literal contexts.
    if (isLiteralWordCharacter(key)) {
        const bool letter = key.isLAZ() || key.isUAZ();
        if (current->buffer.empty() && !letter) {
            const bool afterHan = isHanChar(characterBeforeCursor(context->surroundingText()));
            const bool literalStart = effectiveInputMode(current) == InputMode::Auto &&
                                      !afterHan && startsLiteralPrefix(key);
            if (literalStart) {
                current->literal_prefix = true;
                current->last_commit_was_ascii_word = false;
                current->last_commit_was_digit = false;
                return;
            }
            if (handlePunctuationKey(context, event, nullptr)) return;
            // Keep code-token passthrough active across operators like "::", "://", or "."
            // following an English word or code prefix, but never after standalone digits.
            if (effectiveInputMode(current) == InputMode::Auto &&
                (current->last_commit_was_ascii_word || current->literal_prefix)) {
                current->literal_passthrough = true;
                current->passthrough_length = 1;
                current->literal_prefix = false;
            } else {
                current->last_commit_was_ascii_word = false;
                current->last_commit_was_digit = false;
            }
            return;
        }
        const auto text = fcitx::Key::keySymToUTF8(key.sym());
        const auto *recommended = candidateDataAt(candidateList, 0);
        const bool strongJoin = text.size() == 1 && std::string_view("_@+#>").find(text.front()) != std::string_view::npos;
        const bool joinsToken = letter || strongJoin || (recommended && recommended->literal);
        if (joinsToken) {
            if (!current->voice_session_id.empty()) cancelVoice(context);
            insertIntoBuffer(context, key, shiftedLetter);
            update(context, true);
            event.filterAndAccept();
            return;
        }
    }

    if (current->buffer.empty()) {
        if (key.digitSelection() >= 0) {
            // Standalone digits keep decimal-point punctuation context without locking
            // subsequent Chinese input (e.g. "3个", "2026年", "1.一些") into code mode.
            current->literal_prefix = false;
            current->last_commit_was_digit = true;
            current->last_commit_was_ascii_word = false;
            return;
        }
        const bool afterHan = isHanChar(characterBeforeCursor(context->surroundingText()));
        if (effectiveInputMode(current) == InputMode::Auto && !afterHan && startsLiteralPrefix(key)) {
            current->literal_prefix = true;
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
            return;
        }
        if (isAsciiPunctuationKey(key) && handlePunctuationKey(context, event, nullptr)) return;
        current->literal_prefix = false;
        current->last_commit_was_ascii_word = false;
        current->last_commit_was_digit = false;
        return;
    }

    if (key.check(FcitxKey_space) && candidateList && candidateList->size()) {
        const int selected = std::max(0, candidateList->cursorIndex());
        const auto *choice = candidateDataAt(candidateList, selected);
        const bool literal = choice && choice->literal;
        candidateList->candidate(selected).select(context);
        if (literal && effectiveInputMode(current) == InputMode::Auto) {
            context->commitString(" ");
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
        }
        event.filterAndAccept();
        return;
    }

    const int selection = key.digitSelection();
    if (selection >= 0 && language_.shouldAppendDigit(current->buffer, inputFeatures(context, current))) {
        insertIntoBuffer(context, key);
        update(context, true);
        event.filterAndAccept();
        return;
    }
    if (selection >= 0 && candidateList && selection < candidateList->size()) {
        candidateList->candidate(selection).select(context);
        event.filterAndAccept();
        return;
    }

    if (key.check(FcitxKey_apostrophe)) {
        insertIntoBuffer(context, key);
        update(context, true);
        event.filterAndAccept();
        return;
    }

    if (isAsciiPunctuationKey(key) && candidateList && candidateList->size()) {
        handlePunctuationKey(context, event, candidateList);
        return;
    }
}

} // namespace modernime
