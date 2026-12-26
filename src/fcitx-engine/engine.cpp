#include "fcitx-engine/engine.h"

#include "contracts/hotkeys.h"
#include "contracts/xdg.h"
#include "fcitx-engine/engine_candidate.h"
#include "shared/interface_language.h"

#include <fcitx-config/configuration.h>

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

constexpr uint64_t kVoiceReleaseTailUs = 120'000;
// Bound timer coalescing while the microphone is active. sd-event treats zero as its default tolerance.
constexpr uint64_t kVoiceReleaseAccuracyUs = 1'000;
constexpr uint64_t kUserModelSaveDelayUs = 30'000'000;
constexpr uint64_t kLexiconRefreshDebounceUs = 150'000;
constexpr auto kServiceName = "org.modernime.Service1";
constexpr auto kServicePath = "/org/modernime/Service1";

std::string settingsCommand() {
    const std::string path = MODERN_IME_SETTINGS_EXECUTABLE;
    return path.find_first_of(" \t") == std::string::npos ? path : '"' + path + '"';
}

FCITX_CONFIGURATION_CLASS(
    ModernImeConfig,
    fcitx::ExternalOption settings{this, "Settings", "Modern IME", settingsCommand()};)

std::filesystem::path userDatabase() {
    const auto paths = xdgPaths();
    if (!ensureXdgDirectories(paths)) return ":memory:";
    return paths.data / "user.db";
}

bool isVModeExpressionChar(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::string_view("+-*/.()").find(text.front()) != std::string_view::npos;
}

bool isAsciiPunctuationKey(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()));
}

bool isTerminalClient(std::string_view program, fcitx::CapabilityFlags flags) {
    if (flags.test(fcitx::CapabilityFlag::Terminal)) return true;
    // VTE panes can omit Terminal. Exclude ordinary entries such as terminal search boxes.
    if (flags.test(fcitx::CapabilityFlag::SurroundingText)) return false;
    static constexpr std::string_view names[]{
        "gnome-terminal", "gnome-terminal-server", "org.gnome.terminal", "kgx", "lxterminal", "mate-terminal",
        "ptyxis", "terminator", "tilix", "xfce4-terminal",
    };
    return std::ranges::find(names, program) != std::end(names);
}

} // namespace

ModernEngine::ModernEngine(fcitx::Instance *instance)
    : instance_(instance),
      bus_(fcitx::dbus::BusType::Session),
      language_(userDatabase()),
      factory_([](fcitx::InputContext &) { return new CompositionState; }),
      service_watcher_(bus_) {
    producer_id_ = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    instance_->inputContextManager().registerProperty("modern-ime-state", &factory_);

    capability_watcher_ = instance_->watchEvent(
        fcitx::EventType::InputContextCapabilityChanged, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event &event) {
            handleCapabilityChange(static_cast<fcitx::CapabilityChangedEvent &>(event));
        });
    surrounding_text_watcher_ = instance_->watchEvent(
        fcitx::EventType::InputContextSurroundingTextUpdated, fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event &event) {
            auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
            if (context && context->hasFocus()) noteSurroundingTextUpdate(context);
        });
    cursor_rect_watcher_ = instance_->watchEvent(
        fcitx::EventType::InputContextCursorRectChanged,
        fcitx::EventWatcherPhase::Default,
        [this](fcitx::Event &event) {
            auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
            if (!context || !context->hasFocus()) return;
            auto *current = state(context);
            current->cursor_hint.observe(context);
            if (current->hasVisibleCandidates()) publish(context, true);
        });

    bus_.attachEventLoop(&instance_->eventLoop());
    watchVoiceService();
    candidate_ui_watch_ = service_watcher_.watchService(CANDIDATE_UI_SERVICE, [this](const auto &, const auto &, const auto &owner) {
        handleCandidateUiOwner(owner);
    });
    candidate_action_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(std::string{}, CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, CANDIDATE_ACTION_SIGNAL),
        [this](fcitx::dbus::Message &message) {
            handleCandidateAction(message);
            return true;
        });
    commit_applied_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(kServiceName, kServicePath, kServiceName, "CommitApplied"),
        [this](fcitx::dbus::Message &message) {
            acknowledged_commit_sender_ = message.sender();
            return true;
        });
    lexicon_changed_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(kServiceName, kServicePath, kServiceName, "LexiconChanged"),
        [this](fcitx::dbus::Message &message) {
            // A failed commit never acknowledges. Edits from other clients,
            // older services and replacement owners always refresh the index.
            const auto acknowledged = std::exchange(acknowledged_commit_sender_, {});
            if (acknowledged.empty() || acknowledged != message.sender()) scheduleLexiconRefresh();
            return true;
        });
    learned_cleared_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(kServiceName, kServicePath, kServiceName, "LearnedCleared"),
        [this](fcitx::dbus::Message &) {
            handleLearningReset();
            return true;
        });
    dictionaries_changed_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(kServiceName, kServicePath, kServiceName, "DictionariesChanged"),
        [this](fcitx::dbus::Message &) {
            language_.reloadExtraDictionaries();
            refreshCompositions();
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
    current->cursor_hint = {};
    current->subcommands = {};
    current->paired_edit.reset();
    current->interrupted_literal.reset();
    current->unconfirmed_space = false;
    current->spaced_digit.reset();
    current->literal = {};
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    if (config_.input_mode != InputMode::Auto) current->manual_chinese = false;
    applyConfig(current);
}

void ModernEngine::reset(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    const auto interrupted = interruptedLiteral(event);
    auto *before = state(context);
    // Firefox can reset the context while reporting our last commit. Allow a
    // single reset to precede its acknowledgement, never a focus or mode change.
    const bool sameField = event.type() == fcitx::EventType::InputContextReset && context->hasFocus() &&
                           !isPrivateInput(context) && !before->hasComposition();
    const auto paired = sameField ? before->interruptedPair() : std::nullopt;
    std::optional<CompositionState::PendingText> command;
    if (sameField && before->unconfirmed_space && before->subcommands.active() && before->pending_text.count == 1) {
        command.emplace(std::move(before->pending_text));
        command->interrupted_command = before->subcommands;
    }
    auto digit = sameField ? before->spaced_digit : std::nullopt;
    if (digit && (digit->interrupted || digit->acknowledged)) digit.reset();
    if (digit) digit->interrupted = true;
    auto echo = sameField && before->pending_text.count && !before->hasInlineEcho()
                    ? std::move(before->inline_commit) : std::nullopt;
    std::string rawCommit;
    const auto *change = dynamic_cast<const fcitx::InputContextSwitchInputMethodEvent *>(&event);
    using Reason = fcitx::InputMethodSwitchedReason;
    if (change && change->reason() == Reason::CapabilityChanged) {
        state(context)->discardPendingCommit();
    } else {
        flushPendingCommit(context);
        if (change && context->hasFocus() && !isPrivateInput(context) &&
            (change->reason() == Reason::AltTrigger || change->reason() == Reason::Trigger ||
             change->reason() == Reason::Enumerate)) {
            // A global Fcitx switch (including its default left Shift binding)
            // bypasses our local tap handler. Preserve the same raw input.
            auto *current = state(context);
            if (current->after_voice) rawCommit = *current->after_voice;
            if (current->hasComposition()) rawCommit += current->selected_text + current->buffer;
            current->shift_mode_override = false;
        }
    }
    resetContext(context);
    state(context)->interrupted_literal = interrupted;
    if (command) state(context)->pending_text = std::move(*command);
    state(context)->paired_edit = paired;
    state(context)->spaced_digit = digit;
    state(context)->inline_commit = std::move(echo);
    if (!rawCommit.empty()) context->commitString(rawCommit);
}

void ModernEngine::handleCapabilityChange(const fcitx::CapabilityChangedEvent &event) {
    auto *context = event.inputContext();
    if (!context->hasFocus() || instance_->inputMethod(context) != "modernime") return;
    auto *current = state(context);
    current->cursor_hint = {};
    auto &pending = current->pending_text;
    // Wait for an exact reply when Qt briefly stops reporting text between commits.
    if ((event.oldFlags() ^ event.newFlags()) == fcitx::CapabilityFlag::SurroundingText) {
        pending.han_spacing_suspended = true;
    } else {
        pending.han_spacing_until = {};
    }
    const auto privacy = fcitx::CapabilityFlag::PasswordOrSensitive;
    if ((event.oldFlags() & privacy) != (event.newFlags() & privacy)) {
        current->discardPendingCommit();
        resetContext(context);
        return;
    }
    if (!allowsProseHints(event.newFlags())) current->resetPairs();
    if (pending.deferred_command_reply &&
        event.newFlags().test(fcitx::CapabilityFlag::SurroundingText)) {
        noteSurroundingTextUpdate(context);
    }
    if (event.oldFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
        !event.newFlags().test(fcitx::CapabilityFlag::SurroundingText)) {
        current->literal.suspendReporting();
    }
    if (event.oldFlags().test(fcitx::CapabilityFlag::ClientSideInputPanel) !=
            event.newFlags().test(fcitx::CapabilityFlag::ClientSideInputPanel) &&
        current->hasVisibleCandidates()) {
        renderCandidates(context, true);
    }
}

void ModernEngine::resetContext(fcitx::InputContext *context) {
    auto *current = state(context);
    ++current->focus_generation;
    current->raw_commit_key.reset();
    current->voice_pressed_key.reset();
    current->shift_pressed = false;
    current->shift_pressed_alone = false;
    current->manual_chinese = false;
    current->pending_voice_release.reset();
    current->pending_voice_commit.reset();
    current->after_voice.reset();
    current->resetPairs();
    current->clearChineseContext();
    cancelVoice(context);
    clear(context, true);
}

void ModernEngine::handleLearningReset() {
    acknowledged_commit_sender_.clear();
    user_model_save_timer_.reset();
    language_.clearUserModel();
    language_.refreshUserLexicon();
    instance_->inputContextManager().foreach([this](fcitx::InputContext *context) {
        auto *current = state(context);
        current->discardPendingCommit();
        current->pinyin_session.reset();
        current->subcommands = {};
        current->clearChineseContext();
        if (current->prediction_active) dismissPredictions(context);
        if (current->hasComposition() && context->hasFocus()) update(context, UpdateReason::Refresh);
        return true;
    });
}

std::string ModernEngine::subMode(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    return modeBadge(state(&context), true);
}

std::string ModernEngine::subModeIconImpl(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    const auto *current = state(&context);
    return effectiveInputMode(current) == InputMode::English ? "input-keyboard" : "fcitx-pinyin";
}

std::string ModernEngine::subModeLabelImpl(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    const auto *current = state(&context);
    const auto mode = effectiveInputMode(current);
    if (mode == InputMode::English) return "英";
    std::string label = mode == InputMode::Chinese ? "中" : "智";
    if (effectiveTraditional(current)) label = mode == InputMode::Chinese ? "繁" : "智·繁";
    const auto punctuation = effectivePunctuationMode(current);
    if (punctuation == PunctuationMode::Chinese) label += "。";
    if (punctuation == PunctuationMode::English) label += ".";
    return label;
}

const fcitx::Configuration *ModernEngine::getConfig() const {
    static const ModernImeConfig config;
    return &config;
}

void ModernEngine::reloadConfig() {
    const bool languageChanged = panel_text_.setEnglish(prefersEnglishInterface());
    const auto path = xdgPaths().config / "config.json";
    const auto fileState = userFileState(path);
    if (fileState == UserFileState::Missing) {
        if (languageChanged) refreshCompositions(UpdateReason::Refresh);
        return;
    }
    QFile file(QString::fromStdString(path.string()));
    std::optional<ConfigSnapshot> parsed;
    if (fileState == UserFileState::Regular && file.open(QIODevice::ReadOnly) &&
        file.size() <= static_cast<qint64>(kMaxConfigBytes)) {
        parsed = parseConfigSnapshot(file.readAll().toStdString());
    }
    const auto previous = config_;
    if (parsed) {
        config_ = *parsed;
        restoreInvalidHotkeys(config_);
    } else {
        config_.learn_from_input = false;
    }
    language_.applyConfig(config_);
    instance_->inputContextManager().foreach([this, &previous](fcitx::InputContext *context) {
        auto *current = state(context);
        if (!config_.learn_from_input) current->discardPendingCommit();
        const bool bindingChanged = previous.voice_hotkey != config_.voice_hotkey ||
                                    previous.voice_trigger != config_.voice_trigger;
        if (bindingChanged) {
            current->voice_pressed_key.reset();
            current->pending_voice_release.reset();
        }
        if (bindingChanged || previous.microphone != config_.microphone || previous.model_id != config_.model_id) {
            current->pending_voice_commit.reset();
            current->after_voice.reset();
            cancelVoice(context);
        }
        if (previous.input_mode != config_.input_mode || !config_.shift_tap_toggle) {
            current->shift_mode_override = false;
        }
        if (previous.input_mode != config_.input_mode || !config_.control_mode_toggle) {
            current->manual_chinese = false;
        }
        const bool resetPunctuation = previous.punctuation_mode != config_.punctuation_mode ||
                                      previous.punctuation_toggle_hotkey != config_.punctuation_toggle_hotkey;
        if (resetPunctuation) current->punctuation_override.reset();
        if (previous.input_mode != config_.input_mode || resetPunctuation) {
            current->resetPairs();
            current->interrupted_literal.reset();
        }
        if (previous.input_mode != config_.input_mode || previous.insert_spacing != config_.insert_spacing) {
            current->cursor_hint = {};
        }
        if (previous.input_mode != config_.input_mode) current->literal = {};
        if (previous.traditional_chinese != config_.traditional_chinese ||
            previous.traditional_toggle_hotkey != config_.traditional_toggle_hotkey) {
            current->traditional_override.reset();
        }
        applyConfig(current);
        return true;
    });
    const bool sameInput = previous.input_mode == config_.input_mode &&
                           previous.pinyin_scheme == config_.pinyin_scheme &&
                           previous.control_mode_toggle == config_.control_mode_toggle &&
                           previous.shift_tap_toggle == config_.shift_tap_toggle &&
                           previous.enable_quick_expressions == config_.enable_quick_expressions &&
                           previous.digit_policy == config_.digit_policy &&
                           previous.candidate_count == config_.candidate_count;
    refreshCompositions(sameInput ? UpdateReason::Refresh : UpdateReason::Edit);
}

void ModernEngine::refreshCompositions(UpdateReason reason) {
    instance_->inputContextManager().foreach([this, reason](fcitx::InputContext *context) {
        if (!context->hasFocus()) return true;
        const auto *current = state(context);
        if (current->hasComposition()) update(context, reason);
        else if (current->prediction_active) dismissPredictions(context);
        return true;
    });
}

void ModernEngine::applyConfig(CompositionState *current) const {
    current->voice_trigger = config_.voice_trigger;
    current->candidate_page_size = config_.candidate_count;
    current->candidate_layout = config_.layout;
}

InputMode ModernEngine::effectiveInputMode(const CompositionState *current) const {
    if (current && current->shift_mode_override) {
        return config_.input_mode == InputMode::English ? InputMode::Chinese : InputMode::English;
    }
    if (config_.input_mode == InputMode::Auto && current && current->manual_chinese) return InputMode::Chinese;
    return config_.input_mode;
}

PunctuationMode ModernEngine::effectivePunctuationMode(const CompositionState *current) const {
    return current ? current->punctuation_override.value_or(config_.punctuation_mode) : config_.punctuation_mode;
}

bool ModernEngine::effectiveTraditional(const CompositionState *current) const {
    if (current && current->traditional_override) return *current->traditional_override;
    return config_.traditional_chinese;
}

InputContextFeatures ModernEngine::inputFeatures(fcitx::InputContext *context, const CompositionState *current) const {
    InputContextFeatures result;
    result.mode = effectiveInputMode(current);
    result.traditional_chinese = effectiveTraditional(current);
    result.scope = context->program();
    std::transform(result.scope.begin(), result.scope.end(), result.scope.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    const auto flags = context->capabilityFlags();
    result.terminal = isTerminalClient(result.scope, flags);
    result.url = flags.test(fcitx::CapabilityFlag::Url);
    result.email = flags.test(fcitx::CapabilityFlag::Email);
    result.code_context = current && current->literal.length;
    if (current && current->selected_text.empty()) result.subcommands = current->subcommands;
    if (current && !current->selected_words.empty() && allowsProseHints(context)) {
        result.previous_chinese_word = current->selected_words.back();
    }
    return result;
}

bool ModernEngine::matchesHotkey(const fcitx::KeyEvent &event, const std::string &hotkey) const {
    if (hotkey.empty()) return false;
    const fcitx::Key configured(hotkey);
    if (!configured.isValid() || configured.isModifier()) return false;
    // Preserve Shift on number keys and Tab even when Fcitx normalizes it away.
    const auto states = event.rawKey().states() | event.origKey().states();
    if (states.test(fcitx::KeyState::Shift) != configured.states().test(fcitx::KeyState::Shift)) return false;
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
            scheduleUserModelSave();
            refreshCompositions();
            return true;
        });
    lexicon_refresh_timer_->setOneShot();
}

void ModernEngine::recordCommitToService(const std::string &reading, const std::string &text,
                                         const std::string &scope, bool literal,
                                         bool recordLexeme, double baseWeight) {
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "RecordCommitV2");
    (message << reading << text << scope << literal << recordLexeme << baseWeight).send();
}

void ModernEngine::recordPenalizeToService(const std::string &reading, const std::string &text) {
    // Unlike a normal commit, a penalty can demote a word out of the user dictionary.
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "PenalizeLexeme");
    (message << reading << text).send();
}

void ModernEngine::recordForgetToService(const std::string &reading, const std::string &text) {
    auto message = bus_.createMethodCall(kServiceName, kServicePath, kServiceName, "ForgetCandidate");
    (message << reading << text).send();
}

void ModernEngine::keyEvent(const fcitx::InputMethodEntry &, fcitx::KeyEvent &event) {
    auto *context = event.inputContext();
    if (context->capabilityFlags().testAny(fcitx::CapabilityFlags{
            fcitx::CapabilityFlag::Password, fcitx::CapabilityFlag::Disable})) return;
    auto *current = state(context);
    const auto key = event.key();
    applyConfig(current);
    // Distinguish a repeat from a virtual keyboard reusing the released keycode for a new symbol.
    const bool matchesPressedVoiceKey = current->voice_pressed_key &&
        samePhysicalKey(*current->voice_pressed_key, event.origKey()) &&
        (!current->pending_voice_release || current->voice_pressed_key->sym() == event.origKey().sym());
    if (!event.isRelease() && !key.isModifier() && current->voice_notice_timeout &&
        current->voice_notice_timeout->isEnabled() && !matchesPressedVoiceKey &&
        !(isRepeatedKey(event) && matchesHotkey(event, config_.voice_hotkey))) {
        clear(context);
        if (matchesHotkey(event, config_.cancel_hotkey)) {
            event.filterAndAccept();
            return;
        }
    }
    if (!event.isRelease() && current->interrupted_literal && hasShortcutModifier(event)) {
        current->interrupted_literal.reset();
    }
    if (!event.isRelease() && !current->hasComposition()) {
        const bool nextWord = key.isLAZ() && !hasShortcutModifier(event);
        if (!nextWord) current->subcommands = {};
        if (auto &sent = current->pending_text; sent.interrupted_command.active()) {
            // Resume once, only after the editor confirmed the exact insertion and caret.
            if (nextWord && !sent.count && sent.atOrigin(context)) current->subcommands = sent.interrupted_command;
            sent = {};
        }
    }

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
    const bool voicePress = !config_.microphone.empty() && !event.isRelease() && matchesHotkey(event, config_.voice_hotkey);
    if (!isPrivateInput(context) && (matchesPressedVoiceKey || voicePress)) {
        if (isRepeatedKey(event)) {
            current->pending_voice_release.reset();
            event.filterAndAccept();
            return;
        }
        if (event.isRelease()) {
            current->pending_voice_release.reset();
            // Debounce only a release that can end recording. A key used during review must
            // not suppress the next press after the user cancels and immediately retries.
            if (matchesPressedVoiceKey && current->voice_trigger == VoiceTriggerMode::PushToTalk &&
                (current->voice_state == VoiceState::Starting || current->voice_state == VoiceState::Listening)) {
                const auto generation = current->focus_generation;
                auto release = instance_->eventLoop().addTimeEvent(
                    CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kVoiceReleaseTailUs, kVoiceReleaseAccuracyUs,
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
    if (current->voice_preedit_hint && !key.isModifier()) {
        current->voice_preedit_hint = false;
        refreshInputPanel(context);
    }

    const bool shortcutModifier = hasShortcutModifier(event);
    if (!key.isModifier()) current->cursor_hint.beginKey(current->hasComposition(), !shortcutModifier && key.isLAZ());
    handlePendingCommitKey(context, event, shortcutModifier);
    const bool shiftedLetter = (current->shift_pressed || event.rawKey().states().test(fcitx::KeyState::Shift) ||
                                event.origKey().states().test(fcitx::KeyState::Shift) || key.isUAZ()) &&
                               (key.isLAZ() || key.isUAZ());

    if (handleLiteralPassthrough(context, event, shortcutModifier)) return;

    if (matchesHotkey(event, config_.cancel_hotkey)) {
        if (current->hasVisibleCandidates() || !current->voice_session_id.empty()) {
            cancelVoice(context);
            clear(context);
            event.filterAndAccept();
        }
        return;
    }

    if (matchesHotkey(event, config_.commit_raw_hotkey)) {
        if (current->prediction_active && !current->hasComposition()) {
            dismissPredictions(context);
            return;
        }
        if (current->hasComposition()) {
            auto deferred = literalLearning(context, current->buffer);
            const auto text = language_.normalizeForCommit(current->selected_text + current->buffer);
            commitComposition(context, text, false);
            if (deferred) queuePendingCommit(context, std::move(*deferred));
            current->raw_commit_key = CompositionState::RawCommitKey{event.origKey()};
            event.filterAndAccept();
            return;
        }
        if (!current->voice_session_id.empty()) {
            // Require a visible result before accepting manual confirmation.
            commitVoiceResult(context);
            event.filterAndAccept();
        } else {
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
    if ((!current->voice_session_id.empty() || current->after_voice) &&
        handleVoiceTyping(context, event, shiftedLetter)) return;

    // Handle candidate navigation (PageUp/PageDown/Left/Right/Up/Down).
    if (candidateList && candidateList->size() && !current->prediction_active && navigateCandidates(event, *candidateList)) {
        refreshAfterNavigation(context);
        event.filterAndAccept();
        return;
    }

    if (shortcutModifier || key.isModifier()) {
        if (shortcutModifier && !key.isModifier()) {
            current->literal = {};
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
        }
        return;
    }

    if (effectiveInputMode(current) == InputMode::English) {
        if (current->hasComposition()) commitComposition(context, current->selected_text + current->buffer, false);
        else if (current->prediction_active) dismissPredictions(context);
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        if (current->shift_mode_override && (current->last_commit_was_ascii_word || current->last_commit_was_digit)) {
            watchCursor(context, CompositionState::CursorHint::Ending::Ascii);
        }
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
        update(context);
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
            handlePunctuationKey(context, event, nullptr);
            return;
        }
    }

    if (handleShuangpinFinalKey(context, event, candidateList)) return;

    // Handle v-mode arithmetic/date punctuation (e.g. "v1+2*3", "v2026.12.8").
    if ((current->buffer == "v" && key.check(FcitxKey_parenleft) && language_.isSpecialInput("v(")) ||
        (language_.isSpecialInput(current->buffer) && isVModeExpressionChar(key))) {
        insertIntoBuffer(context, key);
        update(context);
        event.filterAndAccept();
        return;
    }

    // Resolve assignments and optional paging before committing punctuation.
    if (handleMinusEqualKey(context, event, candidateList)) return;

    // Resolve character selection before treating a bracket as code or punctuation.
    if (handleBracketKey(context, event, candidateList)) return;

    if (current->buffer.empty() && !key.isLAZ() && !key.isUAZ()) {
        handleStandaloneKey(context, event);
        if (!current->spaced_digit && !current->unconfirmed_space) current->inline_commit.reset();
        return;
    }

    if (prepareTokenJoin(context, key, candidateList)) {
        if (!current->voice_session_id.empty() && !current->after_voice) cancelVoice(context);
        insertIntoBuffer(context, key, shiftedLetter);
        update(context, UpdateReason::Typing);
        event.filterAndAccept();
        return;
    }

    if (key.check(FcitxKey_space) && candidateList && candidateList->size()) {
        selectWithSpace(context, *candidateList);
        event.filterAndAccept();
        return;
    }

    if (handleDigitKey(context, event, candidateList)) return;

    if (key.check(FcitxKey_apostrophe)) {
        // Close print('hello') like a double-quoted string. Keep xi'an editable in a Pinyin candidate.
        if (current->punctuation.inSingleQuotedArgument() && current->buffer_cursor == current->buffer.size() &&
            candidateList && candidateList->size()) {
            const auto &selected = candidateList->candidate(std::max(0, candidateList->cursorIndex()));
            if (const auto *choice = dynamic_cast<const ModernCandidate *>(&selected); choice && choice->candidate().literal) {
                handlePunctuationKey(context, event, candidateList);
                return;
            }
        }
        insertIntoBuffer(context, key);
        update(context, UpdateReason::Typing);
        event.filterAndAccept();
        return;
    }

    if (isAsciiPunctuationKey(key) && candidateList && candidateList->size()) {
        handlePunctuationKey(context, event, candidateList);
        return;
    }
}

} // namespace modernime
