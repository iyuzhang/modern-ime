#include "fcitx-engine/engine.h"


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
                hideVoicePanel(context);
                clearVoiceSession(*current);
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
    if (current->voice_state == VoiceState::Finalizing || current->voice_stop_requested) {
        current->voice_followup_requested = current->voice_trigger == VoiceTriggerMode::PushToTalk;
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
    hideVoicePanel(context);
    auto session = std::move(current->voice_session_id);
    clearVoiceSession(*current);
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "CancelVoice");
    (message << session).send();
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
            if (current->voice_native_panel) showVoiceNotice(context, event.error.value_or(ErrorCode::InvalidRequest));
            clearVoiceSession(*current);
        } else if (event.state == VoiceState::Review && current->voice_state == VoiceState::Finalizing && !event.text.empty()) {
            if (current->voice_result_timeout) current->voice_result_timeout->setEnabled(false);
            current->voice_state = VoiceState::Review;
            current->voice_result = event.text;
            if (current->voice_trigger == VoiceTriggerMode::PushToTalk || current->voice_auto_commit) {
                commitVoiceResult(context);
            } else if (current->voice_native_panel) {
                showNativeProgress(context, panel_text_, config_, VoiceState::Review, event.text);
            }
        } else if (current->voice_native_panel && current->voice_state == event.state) {
            showNativeProgress(context, panel_text_, config_, event.state, event.text);
        }
        return false;
    });
}

void ModernEngine::commitVoiceResult(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_state != VoiceState::Review || !acceptsVoice(*context)) return;
    const auto text = language_.normalizeForCommit(current->voice_result);
    const bool followup = current->voice_followup_requested;
    hideVoicePanel(context);
    clearVoiceSession(*current);
    const auto generation = current->focus_generation;
    current->pending_voice_commit = instance_->eventLoop().addDeferEvent(
        [this, input = context->watch(), generation, text, followup](fcitx::EventSource *) {
            auto *target = input.get();
            if (!target || !acceptsVoice(*target) || state(target)->focus_generation != generation) return false;
            target->commitString(text);
            // Recheck focus and the physical hold after any callbacks triggered by committing.
            target = input.get();
            if (!followup || !target || !acceptsVoice(*target)) return false;
            const auto *next = state(target);
            if (next->focus_generation == generation && next->voice_pressed_key && !next->pending_voice_release &&
                next->voice_session_id.empty() && !next->hasComposition()) {
                requestVoice(target);
            }
            return false;
        });
}

} // namespace modernime
