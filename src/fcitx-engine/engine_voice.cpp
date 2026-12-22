#include "fcitx-engine/engine.h"

#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>

namespace modernime {
namespace {
constexpr auto SERVICE_NAME = "org.modernime.Service1";
constexpr auto SERVICE_PATH = "/org/modernime/Service1";
constexpr auto UI_NAME = "org.modernime.UI1";
constexpr auto UI_PATH = "/org/modernime/UI1";
constexpr uint64_t VOICE_REQUEST_TIMEOUT_US = 6'000'000;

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
    current.voice_result.clear();
    current.voice_stop_requested = false;
    current.voice_commit_requested = false;
    if (current.voice_result_timeout) current.voice_result_timeout->setEnabled(false);
}

void hideVoiceSession(fcitx::dbus::Bus &bus, const std::string &session) {
    auto message = bus.createMethodCall(UI_NAME, UI_PATH, UI_NAME, "HideSession");
    (message << session).send();
}
}

void ModernEngine::watchVoiceService() {
    voice_service_watch_ = service_watcher_.watchService(SERVICE_NAME, [this](const auto &, const auto &oldOwner, const auto &) {
        if (oldOwner.empty()) return;
        // Drop orphaned toggle sessions without sending CancelVoice to a replacement service.
        instance_->inputContextManager().foreachFocused([this](fcitx::InputContext *context) {
            auto *current = state(context);
            if (!current->voice_session_id.empty()) {
                hideVoiceSession(bus_, current->voice_session_id);
                clearVoiceSession(*current);
            }
            return true;
        });
    });
}

void ModernEngine::requestVoice(fcitx::InputContext *context) {
    if (!acceptsVoice(*context)) return;
    auto *current = state(context);
    if (current->voice_state == VoiceState::Starting || current->voice_state == VoiceState::Listening) {
        stopVoice(context);
        return;
    }
    cancelVoice(context);
    clear(context);
    const auto generation = current->focus_generation;
    const auto session = producer_id_ + "-" + std::to_string(++next_sequence_);
    current->voice_session_id = session;
    current->voice_state = VoiceState::Starting;
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "StartVoice");
    message << session << generation;
    current->voice_start_request = message.callAsync(VOICE_REQUEST_TIMEOUT_US,
        [this, input = context->watch(), session, generation](fcitx::dbus::Message &reply) {
            auto *target = input.get();
            if (!target) return true;
            auto *latest = state(target);
            if (latest->voice_session_id != session || latest->focus_generation != generation) return true;
            if (!voiceRequestSucceeded(reply) || !acceptsVoice(*target)) {
                cancelVoice(target);
                return true;
            }
            latest->voice_state = VoiceState::Listening;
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
    auto session = std::move(current->voice_session_id);
    clearVoiceSession(*current);
    auto message = bus_.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "CancelVoice");
    (message << session).send();
    hideVoiceSession(bus_, session);
}

void ModernEngine::handleVoiceEvent(const VoiceEvent &event) {
    if (event.state != VoiceState::Review && event.state != VoiceState::Error) return;
    instance_->inputContextManager().foreachFocused([&](fcitx::InputContext *context) {
        auto *current = state(context);
        if (current->voice_session_id.empty() || current->voice_session_id != event.session_id ||
            current->focus_generation != event.focus_generation) return true;
        if (event.state == VoiceState::Error) {
            clearVoiceSession(*current);
        } else if (current->voice_state == VoiceState::Finalizing && acceptsVoice(*context) && !event.text.empty()) {
            if (current->voice_result_timeout) current->voice_result_timeout->setEnabled(false);
            current->voice_state = VoiceState::Review;
            current->voice_result = event.text;
            if (current->voice_commit_requested || current->voice_trigger == VoiceTriggerMode::PushToTalk || current->voice_auto_commit) {
                commitVoiceResult(context);
            }
        }
        return false;
    });
}

void ModernEngine::commitVoiceResult(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->voice_state != VoiceState::Review || !acceptsVoice(*context)) return;
    const auto text = language_.normalizeForCommit(current->voice_result);
    hideVoiceSession(bus_, current->voice_session_id);
    clearVoiceSession(*current);
    const auto generation = current->focus_generation;
    current->pending_voice_commit = instance_->eventLoop().addDeferEvent(
        [this, input = context->watch(), generation, text](fcitx::EventSource *) {
            auto *target = input.get();
            if (target && acceptsVoice(*target) && state(target)->focus_generation == generation) target->commitString(text);
            return false;
        });
}

} // namespace modernime
