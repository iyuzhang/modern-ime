#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>

namespace modernime {
namespace {
constexpr auto SERVICE_NAME = "org.modernime.Service1";
constexpr auto SERVICE_PATH = "/org/modernime/Service1";
constexpr uint64_t VOICE_REQUEST_TIMEOUT_US = 6'000'000;
constexpr uint64_t VOICE_NOTICE_TIMEOUT_US = 6'000'000;

bool acceptsVoice(const fcitx::InputContext &context) {
    const auto flags = context.capabilityFlags();
    return context.hasFocus() && !flags.test(fcitx::CapabilityFlag::Password) && !flags.test(fcitx::CapabilityFlag::Sensitive);
}

bool voiceRequestSucceeded(fcitx::dbus::Message &reply) {
    bool success = false;
    return reply.type() == fcitx::dbus::MessageType::Reply && (reply >> success) && success;
}

void clearVoiceSession(CompositionState &current) {
    current.voice_session_id.clear();
    current.voice_state = VoiceState::Idle;
    current.voice_native_panel = false;
    current.voice_result.clear();
    current.voice_review_page = 1;
    current.voice_stop_requested = false;
    current.voice_followup_requested = false;
    if (current.voice_result_timeout) current.voice_result_timeout->setEnabled(false);
}

std::string voiceExcerpt(std::string_view text) {
    // Bound the preview without truncating the full result or splitting a UTF-8 character.
    size_t offset = text.size();
    for (size_t count = 0; count < 24 && offset; ++count) {
        do {
            --offset;
        } while (offset && (text[offset] & 0xc0) == 0x80);
    }
    return offset ? "…" + std::string(text.substr(offset)) : std::string(text);
}

void setNativeFeedback(fcitx::InputContext *context, const std::string &title, const std::string &hint) {
    auto &panel = context->inputPanel();
    if (panel.auxUp().toString() == title && panel.auxDown().toString() == hint) return;
    // Keep dictation out of client preedit. Some clients commit preedit on blur.
    panel.setCustomInputPanelCallback({});
    // Clear all text spans. An empty string span keeps some Qt input panels active.
    panel.setAuxUp(title.empty() ? fcitx::Text{} : fcitx::Text(title));
    panel.setAuxDown(hint.empty() ? fcitx::Text{} : fcitx::Text(hint));
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void showNativeReview(fcitx::InputContext *context, const PanelText &labels, const ConfigSnapshot &config,
                      const VoiceReviewPage &review) {
    setNativeFeedback(context, labels.voiceStatus(VoiceState::Review) + "  " + review.text,
                      labels.voiceControlHint(VoiceState::Review, config, review.page, review.pages));
}

void showNativeProgress(fcitx::InputContext *context, const PanelText &labels, const ConfigSnapshot &config,
                        VoiceState state, std::string_view text = {}) {
    auto title = labels.voiceStatus(state);
    if (title.empty()) return;
    if (!text.empty()) title += "  " + voiceExcerpt(text);
    setNativeFeedback(context, title, labels.voiceControlHint(state, config));
}

} // namespace

void ModernEngine::watchVoiceService() {
    voice_service_watch_ = service_watcher_.watchService(SERVICE_NAME, [this](const auto &, const auto &oldOwner, const auto &) {
        if (oldOwner.empty()) return;
        // Drop orphaned toggle sessions without sending CancelVoice to a replacement service.
        instance_->inputContextManager().foreachFocused([this](fcitx::InputContext *context) {
            auto *current = state(context);
            if (!current->voice_session_id.empty()) {
                finishVoice(context);
            }
            return true;
        });
    });
}

void ModernEngine::requestVoice(fcitx::InputContext *context) {
    if (!acceptsVoice(*context)) return;
    auto *current = state(context);
    if (current->hasComposition()) {
        current->voice_preedit_hint = true;
        refreshInputPanel(context);
        return;
    }
    if (current->voice_state == VoiceState::Finalizing || current->voice_stop_requested || current->after_voice) {
        current->voice_followup_requested = current->voice_auto_commit && current->voice_trigger == VoiceTriggerMode::PushToTalk;
        return;
    }
    if (!current->voice_session_id.empty()) {
        // Stop active dictation. Keep a transcript awaiting confirmation intact.
        stopVoice(context);
        return;
    }
    clear(context);
    const auto generation = current->focus_generation;
    const auto session = producer_id_ + "-" + std::to_string(++next_sequence_);
    current->voice_session_id = session;
    current->voice_state = VoiceState::Starting;
    // Keep the original confirmation choice if settings change before the result arrives.
    current->voice_auto_commit = current->voice_trigger == VoiceTriggerMode::PushToTalk
                                     ? config_.voice_hold_auto_commit : config_.voice_auto_commit;
    current->voice_native_panel = !wantsModernUi(context);
    if (current->voice_native_panel) showNativeProgress(context, panel_text_, config_, VoiceState::Starting);
    const auto *method = current->voice_native_panel ? "StartVoiceForInputPanel" : "StartVoice";
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, method);
    message << session << generation;
    current->voice_start_request = message.callAsync(VOICE_REQUEST_TIMEOUT_US,
        [this, input = context->watch(), session, generation](fcitx::dbus::Message &reply) {
            auto *target = input.get();
            if (!target) return true;
            auto *latest = state(target);
            if (latest->voice_session_id != session || latest->focus_generation != generation) return true;
            if (!voiceRequestSucceeded(reply) || !acceptsVoice(*target)) {
                const bool showError = latest->voice_native_panel && acceptsVoice(*target);
                cancelVoice(target);
                if (showError) showVoiceNotice(target, ErrorCode::InvalidRequest);
                return true;
            }
            latest->voice_state = VoiceState::Listening;
            if (latest->voice_native_panel) showNativeProgress(target, panel_text_, config_, VoiceState::Listening);
            if (latest->voice_stop_requested) stopVoice(target);
            return true;
        });
    if (!current->voice_start_request) cancelVoice(context);
}

void ModernEngine::stopVoice(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_state == VoiceState::Starting) {
        current->voice_stop_requested = true;
        return;
    }
    if (current->voice_state != VoiceState::Listening) return;
    current->voice_stop_requested = false;
    current->voice_state = VoiceState::Finalizing;
    if (current->voice_native_panel) showNativeProgress(context, panel_text_, config_, VoiceState::Finalizing);
    const auto session = current->voice_session_id;
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "StopVoice");
    message << session;
    current->voice_stop_request = message.callAsync(VOICE_REQUEST_TIMEOUT_US,
        [this, input = context->watch(), session](fcitx::dbus::Message &reply) {
            auto *target = input.get();
            if (target && state(target)->voice_session_id == session && !voiceRequestSucceeded(reply)) cancelVoice(target);
            return true;
        });
    if (!current->voice_stop_request) {
        cancelVoice(context);
        return;
    }
    current->voice_result_timeout = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + VOICE_REQUEST_TIMEOUT_US, 0,
        [this, input = context->watch(), session](fcitx::EventSourceTime *, uint64_t) {
            auto *target = input.get();
            if (target && state(target)->voice_session_id == session) cancelVoice(target);
            return true;
        });
    current->voice_result_timeout->setOneShot();
}

void ModernEngine::cancelVoice(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_session_id.empty()) return;
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "CancelVoice");
    (message << current->voice_session_id).send();
    finishVoice(context);
}

void ModernEngine::hideVoicePanel(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_native_panel) {
        setNativeFeedback(context, {}, {});
        return;
    }
    auto message = bus_.createMethodCall(CANDIDATE_UI_SERVICE, CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, "HideSession");
    (message << current->voice_session_id).send();
}

void ModernEngine::showVoiceNotice(fcitx::InputContext *context, ErrorCode error) {
    setNativeFeedback(context, panel_text_.voiceErrorText(error), panel_text_.voiceErrorHint(error));
    auto *current = state(context);
    current->voice_notice_timeout = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + VOICE_NOTICE_TIMEOUT_US, 0,
        [input = context->watch()](fcitx::EventSourceTime *, uint64_t) {
            if (auto *target = input.get()) setNativeFeedback(target, {}, {});
            return true;
        });
    current->voice_notice_timeout->setOneShot();
}

void ModernEngine::handleVoiceEvent(const VoiceEvent &event) {
    instance_->inputContextManager().foreachFocused([&](fcitx::InputContext *context) {
        auto *current = state(context);
        if (current->voice_session_id.empty() || current->voice_session_id != event.session_id ||
            current->focus_generation != event.focus_generation) return true;
        if (!acceptsVoice(*context)) {
            cancelVoice(context);
        } else if (event.state == VoiceState::Error) {
            const bool notice = current->voice_native_panel && !current->hasVisibleCandidates();
            if (current->after_voice) finishVoice(context);
            else clearVoiceSession(*current);
            if (notice) showVoiceNotice(context, event.error.value_or(ErrorCode::InvalidRequest));
        } else if (event.state == VoiceState::Review && current->voice_state == VoiceState::Finalizing && !event.text.empty()) {
            if (current->voice_result_timeout) current->voice_result_timeout->setEnabled(false);
            current->voice_state = VoiceState::Review;
            current->voice_result = event.text;
            if (current->voice_auto_commit) {
                commitVoiceResult(context);
            } else if (current->voice_native_panel) {
                showNativeReview(context, panel_text_, config_, voiceReviewPage(event.text, 1, true));
            }
        } else if (event.state != VoiceState::Review && current->voice_native_panel && !current->after_voice &&
                   current->voice_state == event.state) {
            showNativeProgress(context, panel_text_, config_, event.state, event.text);
        }
        return false;
    });
}

bool ModernEngine::navigateVoiceReview(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    auto *current = state(context);
    bool previous = matchesHotkey(event, config_.previous_page_hotkey);
    if (!previous && !matchesHotkey(event, config_.next_page_hotkey)) {
        if (hasShortcutModifier(event)) return false;
        previous = event.key().check(FcitxKey_Page_Up);
        if (!previous && !event.key().check(FcitxKey_Page_Down)) return false;
    }
    const auto requested = previous ? current->voice_review_page - 1 : current->voice_review_page + 1;
    const auto review = voiceReviewPage(current->voice_result, requested, current->voice_native_panel);
    if (review.pages == 1) return false;
    event.filterAndAccept();
    if (review.page == current->voice_review_page) return true;
    current->voice_review_page = review.page;
    if (current->voice_native_panel) {
        showNativeReview(context, panel_text_, config_, review);
    } else {
        auto message = bus_.createMethodCall(CANDIDATE_UI_SERVICE, CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, "ShowVoicePage");
        (message << current->voice_session_id << review.page).send();
    }
    return true;
}

bool ModernEngine::handleVoiceTyping(fcitx::InputContext *context, fcitx::KeyEvent &event, bool shiftedLetter) {
    auto *current = state(context);
    const auto key = event.key();
    if (current->hasComposition() || key.isModifier()) return false;
    if (current->voice_state == VoiceState::Review) return navigateVoiceReview(context, event);
    auto &selected = current->after_voice;
    if (selected && (key.check(FcitxKey_BackSpace) || key.check(FcitxKey_BackSpace, fcitx::KeyState::Ctrl))) {
        // The editor still contains the text preceding dictation. Do not delete it.
        if (key.states().test(fcitx::KeyState::Ctrl)) selected->clear();
        else if (!selected->empty()) {
            const auto count = fcitx::utf8::length(*selected);
            selected->resize(fcitx::utf8::ncharByteLength(selected->begin(), count - 1));
        }
        current->clearChineseContext();
        clear(context, true);
        showNativeProgress(context, panel_text_, config_, VoiceState::Finalizing, *selected);
        event.filterAndAccept();
        return true;
    }
    if (hasShortcutModifier(event) || current->prediction_active) return false;
    if (selected && !selected->empty() && key.isCursorMove() && !key.states()) {
        // Keep the insertion point fixed until the pending selection reaches the editor.
        event.filterAndAccept();
        return true;
    }
    auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (text.size() != 1 || text.front() < ' ' || text.front() > '~') return false;
    if (!selected) {
        const bool hold = current->voice_trigger == VoiceTriggerMode::PushToTalk;
        if (hold && current->voice_state == VoiceState::Listening && current->pending_voice_release) {
            // A letter after key-up ends the X11 repeat guard early.
            current->pending_voice_release.reset();
            current->voice_pressed_key.reset();
            stopVoice(context);
        }
        if (current->voice_state != VoiceState::Finalizing || !current->voice_auto_commit) return false;
        current->voice_followup_requested = false;
        hideVoicePanel(context);
        selected.emplace();
    }
    if (effectiveInputMode(current) != InputMode::English) {
        if (key.isLAZ() || key.isUAZ()) {
            setNativeFeedback(context, {}, {});
            return false;
        }
        if (std::ispunct(static_cast<unsigned char>(text.front())) &&
            handlePunctuationKey(context, event, nullptr)) return true;
    }
    if (shiftedLetter) {
        text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    }
    commitTypedText(context, text);
    event.filterAndAccept();
    return true;
}

void ModernEngine::commitTypedText(fcitx::InputContext *context, const std::string &text) {
    auto *current = state(context);
    if (!current->after_voice) {
        context->commitString(text);
        return;
    }
    current->after_voice->append(text);
    showNativeProgress(context, panel_text_, config_, VoiceState::Finalizing, *current->after_voice);
}

void ModernEngine::commitVoiceResult(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_state != VoiceState::Review || !acceptsVoice(*context)) return;
    finishVoice(context, language_.normalizeForCommit(current->voice_result));
}

void ModernEngine::finishVoice(fcitx::InputContext *context, std::string transcript) {
    auto *current = state(context);
    const bool followup = !transcript.empty() && current->voice_followup_requested;
    if (!current->after_voice) hideVoicePanel(context);
    else if (!current->hasVisibleCandidates()) setNativeFeedback(context, {}, {});
    clearVoiceSession(*current);
    if (transcript.empty() && (!current->after_voice || current->after_voice->empty())) {
        current->after_voice.reset();
        if (current->hasVisibleCandidates()) refreshInputPanel(context);
        return;
    }
    // Include selections made between receiving the result and the deferred commit.
    if (!current->after_voice) current->after_voice.emplace();
    const auto generation = current->focus_generation;
    current->pending_voice_commit = instance_->eventLoop().addDeferEvent(
        [this, input = context->watch(), generation, text = std::move(transcript), followup](fcitx::EventSource *) mutable {
            auto *target = input.get();
            if (!target || state(target)->focus_generation != generation) return false;
            auto suffix = std::exchange(state(target)->after_voice, std::nullopt);
            if (!suffix || !acceptsVoice(*target)) return false;
            // Send one Wayland commit. Withdraw only the client preedit so a GTK commit
            // handler cannot submit it too, keeping the current page and composition.
            if (state(target)->hasComposition()) {
                target->inputPanel().setClientPreedit(fcitx::Text{});
                target->updatePreedit();
                target = input.get();
                if (!target || !acceptsVoice(*target) || state(target)->focus_generation != generation) return false;
            }
            text.append(*suffix);
            target->commitString(text);
            target = input.get();
            if (!target || !acceptsVoice(*target) || state(target)->focus_generation != generation) return false;
            const auto *next = state(target);
            if (next->hasVisibleCandidates()) {
                renderCandidates(target, true);
            } else if (followup && next->voice_pressed_key && !next->pending_voice_release && next->voice_session_id.empty()) {
                requestVoice(target);
            }
            return false;
        });
}

} // namespace modernime
