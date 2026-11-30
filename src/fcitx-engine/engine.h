#pragma once

#include "contracts/contracts.h"
#include "language-core/language_core.h"

#include <fcitx/inputcontextproperty.h>
#include <fcitx/addonfactory.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <fcitx-utils/dbus/bus.h>
#include <fcitx-utils/dbus/servicewatcher.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/trackableobject.h>

#include <memory>
#include <chrono>
#include <optional>
#include <utility>
#include <vector>

namespace fcitx { class CandidateList; class InputContext; }
namespace modernime {

class CompositionState final : public fcitx::InputContextProperty {
public:
    struct RawCommitKey {
        fcitx::Key key;
        int release_time = 0;
    };

    bool hasComposition() const { return !buffer.empty() || !selected_text.empty(); }

    std::string buffer;
    std::string selected_text;
    std::string selected_reading;
    std::vector<std::pair<size_t, size_t>> selected_segments;
    std::vector<Candidate> candidates;
    std::optional<RawCommitKey> raw_commit_key;
    uint64_t focus_generation = 0;
    std::string voice_session_id;
    VoiceState voice_state = VoiceState::Idle;
    std::string voice_result;
    bool voice_stop_requested = false;
    bool voice_commit_requested = false;
    std::optional<fcitx::Key> voice_pressed_key;
    bool shift_pressed = false;
    bool manual_chinese = false;
    bool literal_prefix = false;
    bool literal_passthrough = false;
    std::string recent_literal;
    std::unique_ptr<fcitx::EventSource> pending_voice_release;
    std::unique_ptr<fcitx::EventSource> pending_voice_commit;
    std::unique_ptr<fcitx::EventSourceTime> voice_result_timeout;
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
    void keyEvent(const fcitx::InputMethodEntry &entry, fcitx::KeyEvent &event) override;
    void activate(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reset(const fcitx::InputMethodEntry &entry, fcitx::InputContextEvent &event) override;
    void reloadConfig() override;
    std::string subMode(const fcitx::InputMethodEntry &entry, fcitx::InputContext &context) override;
    void selectCandidate(fcitx::InputContext *context, Candidate candidate);
private:
    void installInputPanelCallback(fcitx::InputContext *context);
    void update(fcitx::InputContext *context, bool allowAutoCommit = false);
    void clear(fcitx::InputContext *context);
    void eraseComposition(fcitx::InputContext *context);
    void commitComposition(fcitx::InputContext *context, std::string text);
    bool navigateCandidates(const fcitx::KeyEvent &event, fcitx::CandidateList &list);
    void publish(fcitx::InputContext *context, bool visible);
    void trackCandidatePage(fcitx::InputContext *context, const std::shared_ptr<fcitx::CandidateList> &list,
                            CandidateSnapshot &snapshot);
    void handleCandidateAction(fcitx::dbus::Message &message);
    void sendCandidateSnapshot();
    void requestVoice(fcitx::InputContext *context);
    void stopVoice(fcitx::InputContext *context);
    void cancelVoice(fcitx::InputContext *context);
    void commitVoiceResult(fcitx::InputContext *context);
    void handleVoiceEvent(const VoiceEvent &event);
    void applyConfig(CompositionState *current) const;
    InputMode effectiveInputMode(const CompositionState *current) const;
    InputContextFeatures inputFeatures(fcitx::InputContext *context, const CompositionState *current) const;
    bool matchesHotkey(const fcitx::KeyEvent &event, const std::string &hotkey) const;
    void ensureCandidateUi();
    CompositionState *state(fcitx::InputContext *context);
    fcitx::Instance *instance_;
    fcitx::dbus::Bus bus_;
    fcitx::FactoryFor<CompositionState> factory_;
    LanguageCore language_;
    fcitx::dbus::ServiceWatcher service_watcher_;
    std::unique_ptr<fcitx::dbus::Slot> lexicon_changed_slot_;
    std::unique_ptr<fcitx::dbus::Slot> voice_updated_slot_;
    std::unique_ptr<fcitx::dbus::Slot> candidate_action_slot_;
    std::unique_ptr<fcitx::dbus::ServiceWatcherEntry> candidate_ui_watch_;
    std::string candidate_ui_owner_;
    std::optional<CandidateSnapshot> candidate_snapshot_;
    fcitx::TrackableObjectReference<fcitx::InputContext> candidate_context_;
    std::weak_ptr<fcitx::CandidateList> candidate_list_;
    std::unique_ptr<fcitx::EventSource> candidate_ui_publish_;
    ConfigSnapshot config_;
    std::string producer_id_;
    uint64_t next_sequence_ = 0;
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> cursor_rect_watcher_;
    std::chrono::steady_clock::time_point last_candidate_ui_start_{};
};

class ModernEngineFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override;
};

} // namespace modernime
