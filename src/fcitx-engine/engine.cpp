#include "fcitx-engine/engine.h"

#include "contracts/contracts.h"
#include "contracts/xdg.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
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

#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>

namespace modernime {
namespace {
constexpr size_t kCandidatePageCount = 5;
constexpr uint64_t kVoiceReleaseTailUs = 180'000;
constexpr auto SERVICE_NAME = "org.modernime.Service1";
constexpr auto SERVICE_PATH = "/org/modernime/Service1";

class ModernCandidate final : public fcitx::CandidateWord {
public:
    ModernCandidate(ModernEngine *engine, Candidate candidate) : CandidateWord(fcitx::Text(candidate.text)), engine_(engine), candidate_(std::move(candidate)) {}
    void select(fcitx::InputContext *context) const override { engine_->selectCandidate(context, candidate_); }
    const Candidate &candidate() const { return candidate_; }
private:
    ModernEngine *engine_;
    Candidate candidate_;
};
bool isShiftKey(const fcitx::Key &key) { return key.sym() == FcitxKey_Shift_L || key.sym() == FcitxKey_Shift_R; }
bool hasShortcutModifier(const fcitx::KeyEvent &event) {
    using fcitx::KeyState;
    constexpr fcitx::KeyStates MODIFIERS{KeyState::Ctrl, KeyState::Alt, KeyState::Super,
                                         KeyState::Super2, KeyState::Hyper, KeyState::Hyper2, KeyState::Meta};
    return (event.key().states() | event.rawKey().states() | event.origKey().states()).testAny(MODIFIERS);
}
bool samePhysicalKey(const fcitx::Key &first, const fcitx::Key &second) {
    if (first.code() && second.code()) return first.code() == second.code();
    return first.sym() == second.sym();
}
bool isRepeatedKey(const fcitx::KeyEvent &event) {
    return (event.key().states() | event.rawKey().states() | event.origKey().states()).test(fcitx::KeyState::Repeat);
}
bool isLiteralWordCharacter(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return key.isLAZ() || key.isUAZ() || (text.size() == 1 && (text.front() == '.' || text.front() == '_' || text.front() == '-' || text.front() == '/' || text.front() == '@' || text.front() == ':' || text.front() == '+' || text.front() == '#' || text.front() == '>'));
}
bool startsLiteralPrefix(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && (text.front() == '/' || text.front() == '-' || text.front() == '@' || text.front() == '$');
}
bool isAsciiPunctuation(const fcitx::Key &key) {
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()));
}
uint32_t characterBeforeCursor(const fcitx::SurroundingText &surrounding) {
    // Frontends may expose an entire document. Context classification needs
    // only one character and must stay bounded on the key-event path.
    if (!surrounding.isValid() || surrounding.cursor() == 0 || surrounding.text().size() > 16 * 1024) return fcitx::utf8::INVALID_CHAR;
    size_t index = 0;
    uint32_t previous = fcitx::utf8::INVALID_CHAR;
    for (const auto character : fcitx::utf8::MakeUTF8CharRange(surrounding.text())) {
        if (index++ >= surrounding.cursor()) break;
        previous = character;
    }
    return previous;
}
bool isHan(uint32_t character) {
    return (character >= 0x3400 && character <= 0x9FFF) || (character >= 0xF900 && character <= 0xFAFF) || (character >= 0x20000 && character <= 0x323AF);
}
std::string withContextSpacing(fcitx::InputContext *context, std::string text, bool enabled) {
    if (!enabled || text.empty()) return text;
    const auto previous = characterBeforeCursor(context->surroundingText());
    const auto first = fcitx::utf8::getChar(text);
    const bool previousAsciiWord = previous < 128 && std::isalnum(static_cast<unsigned char>(previous));
    const bool firstAsciiWord = first < 128 && std::isalnum(static_cast<unsigned char>(first));
    if ((isHan(previous) && firstAsciiWord) || (previousAsciiWord && isHan(first))) text.insert(text.begin(), ' ');
    return text;
}
void appendToBuffer(std::string *buffer, const fcitx::Key &key, bool uppercaseLetter = false) {
    auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (uppercaseLetter && text.size() == 1) text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    *buffer += text;
}

void recordPreference(fcitx::dbus::Bus &bus, const std::string &reading, const std::string &scope, bool literal) {
    auto message = bus.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "RecordInputPreference");
    (message << reading << scope << literal).send();
}

void recordSelection(fcitx::dbus::Bus &bus, const std::string &reading, const std::string &text) {
    auto message = bus.createMethodCall(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "RecordSelection");
    (message << reading << text).send();
}
}

ModernEngine::ModernEngine(fcitx::Instance *instance)
    : instance_(instance), bus_(fcitx::dbus::BusType::Session),
      factory_([](fcitx::InputContext &) { return new CompositionState; }),
      language_(xdgPaths().data / "user.db"), service_watcher_(bus_) {
    producer_id_ = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    instance_->inputContextManager().registerProperty("modern-ime-state", &factory_);
    // Cursor geometry can arrive after the key event that opened the
    // candidate list. Publish again when the frontend has supplied the fresh
    // rectangle, matching the lifecycle used by Fcitx's built-in UIs.
    cursor_rect_watcher_ = instance_->watchEvent(fcitx::EventType::InputContextCursorRectChanged, fcitx::EventWatcherPhase::Default, [this](fcitx::Event &event) {
        auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
        if (!context || !context->hasFocus() || !state(context)->hasComposition()) return;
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
        fcitx::dbus::MatchRule(std::string{}, SERVICE_PATH, SERVICE_NAME, "LexiconChanged"),
        [this](fcitx::dbus::Message &) {
            language_.refreshUserLexicon();
            return true;
        });
    voice_updated_slot_ = bus_.addMatch(
        fcitx::dbus::MatchRule(SERVICE_NAME, SERVICE_PATH, SERVICE_NAME, "VoiceUpdated"),
        [this](fcitx::dbus::Message &message) {
            std::string payload;
            if (message >> payload) {
                if (const auto event = parseVoiceEvent(payload)) handleVoiceEvent(*event);
            }
            return true;
        });
    reloadConfig();
}
CompositionState *ModernEngine::state(fcitx::InputContext *context) { return context->propertyFor(&factory_); }
void ModernEngine::activate(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) { auto *context = event.inputContext(); auto *current = state(context); current->focus_generation++; current->recent_literal.clear(); if (config_.input_mode != InputMode::Auto) current->manual_chinese = false; applyConfig(current); installInputPanelCallback(context); }
void ModernEngine::reset(const fcitx::InputMethodEntry &, fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    auto *current = state(context);
    current->raw_commit_key.reset();
    current->voice_pressed_key.reset();
    current->shift_pressed = false;
    current->manual_chinese = false;
    current->pending_voice_release.reset();
    current->pending_voice_commit.reset();
    cancelVoice(context);
    clear(context);
}
std::string ModernEngine::subMode(const fcitx::InputMethodEntry &, fcitx::InputContext &context) {
    if (effectiveInputMode(state(&context)) == InputMode::English) return "英";
    if (effectiveInputMode(state(&context)) == InputMode::Chinese) return "中";
    return "智";
}

void ModernEngine::installInputPanelCallback(fcitx::InputContext *context) {
    context->inputPanel().setCustomInputPanelCallback([this](fcitx::InputContext *input) {
        publish(input, state(input)->hasComposition());
    });
}
void ModernEngine::clear(fcitx::InputContext *context) {
    auto *current = state(context);
    current->buffer.clear();
    current->selected_text.clear();
    current->selected_reading.clear();
    current->selected_segments.clear();
    current->candidates.clear();
    current->literal_prefix = false;
    current->literal_passthrough = false;
    current->recent_literal.clear();
    context->inputPanel().reset();
    installInputPanelCallback(context);
    context->updatePreedit();
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    publish(context, false);
}
void ModernEngine::eraseComposition(fcitx::InputContext *context) {
    auto *current = state(context);
    if (!current->buffer.empty()) {
        current->buffer.pop_back();
    } else if (!current->selected_segments.empty()) {
        const auto [textSize, readingSize] = current->selected_segments.back();
        const auto readingStart = current->selected_reading.size() - readingSize;
        current->buffer = current->selected_reading.substr(readingStart);
        current->selected_reading.resize(readingStart);
        current->selected_text.resize(current->selected_text.size() - textSize);
        current->selected_segments.pop_back();
    }
    if (current->hasComposition()) update(context);
    else clear(context);
}
void ModernEngine::update(fcitx::InputContext *context, bool allowAutoCommit) {
    installInputPanelCallback(context);
    auto *current = state(context);
    if (allowAutoCommit && !current->buffer.empty() && effectiveInputMode(current) == InputMode::Auto &&
        !current->recent_literal.empty() && current->selected_text.empty() &&
        language_.knownDeveloperWord(current->recent_literal + current->buffer)) {
        const auto combined = current->recent_literal + current->buffer;
        context->commitString(current->buffer);
        clear(context);
        state(context)->recent_literal = combined;
        return;
    }
    auto features = inputFeatures(context, current);
    // After a complete lowercase developer word, treat following letters as
    // a fresh Chinese-first composition until a delimiter or code signal.
    if (!current->recent_literal.empty() && features.mode == InputMode::Auto) features.mode = InputMode::Chinese;
    current->candidates = language_.candidates(current->buffer, static_cast<size_t>(current->candidate_page_size) * kCandidatePageCount, features);
    if (allowAutoCommit && current->selected_text.empty() && language_.shouldAutoCommitLiteral(current->buffer, features, current->candidates)) {
        const auto raw = current->buffer;
        const bool continueLiteral = features.code_context || features.url || features.email ||
                                     std::any_of(raw.begin(), raw.end(), [](unsigned char character) { return !(character >= 'a' && character <= 'z'); });
        const auto text = withContextSpacing(context, language_.normalizeForCommit(current->buffer), config_.insert_spacing);
        context->commitString(text);
        clear(context);
        state(context)->literal_passthrough = continueLiteral;
        if (!continueLiteral) state(context)->recent_literal = raw;
        return;
    }
    auto list = std::make_unique<fcitx::CommonCandidateList>(); list->setPageSize(current->candidate_page_size); list->setCursorKeepInSamePage(true); list->setLayoutHint(current->candidate_layout == CandidateLayout::Vertical ? fcitx::CandidateLayoutHint::Vertical : fcitx::CandidateLayoutHint::Horizontal); for (const auto &candidate : current->candidates) list->append<ModernCandidate>(this, candidate); const auto preedit = current->selected_text + current->buffer; context->inputPanel().setPreedit(fcitx::Text(preedit)); context->inputPanel().setClientPreedit(fcitx::Text(preedit)); context->inputPanel().setCandidateList(std::move(list)); context->updatePreedit(); context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel); publish(context, true);
}
void ModernEngine::publish(fcitx::InputContext *context, bool visible) {
    auto *current = state(context);
    CandidateSnapshot snapshot;
    snapshot.producer_id = producer_id_;
    // Candidate UI is shared by every input context, so its ordering key must
    // also be global. A per-context sequence restarts at one after focus moves
    // to another application and makes the UI reject every new snapshot as
    // stale compared with the previous context.
    snapshot.sequence = ++next_sequence_;
    snapshot.preedit = current->selected_text + current->buffer;
    const auto mode = effectiveInputMode(current);
    snapshot.mode = mode == InputMode::Auto ? "智能" : mode == InputMode::English ? "英文" : current->manual_chinese ? "临时中文" : "中文";
    snapshot.layout = current->candidate_layout;
    snapshot.visible = visible;
    const auto list = context->inputPanel().candidateList();
    if (list) {
        snapshot.selected = std::max(0, list->cursorIndex());
        if (const auto *pageable = list->toPageable()) {
            snapshot.page = pageable->currentPage() + 1;
            snapshot.pages = std::max(1, pageable->totalPages());
        }
    }
    if (list) {
        // CandidateList::candidate() is page-local. Reading it directly keeps
        // the custom window in lockstep with Fcitx's actual current page.
        for (int index = 0; index < list->size(); ++index) {
            const auto global = static_cast<size_t>(std::max(0, snapshot.page - 1)) * static_cast<size_t>(current->candidate_page_size) + static_cast<size_t>(index);
            const auto annotation = global < current->candidates.size() ? current->candidates[global].annotation : std::string{};
            const auto *modern = dynamic_cast<const ModernCandidate *>(&list->candidate(index));
            snapshot.candidates.push_back({list->candidate(index).text().toString(), annotation, modern && modern->candidate().pinned, modern && modern->candidate().literal});
        }
    }
    const auto rect = context->cursorRect();
    snapshot.cursor_x = rect.left(); snapshot.cursor_y = rect.top(); snapshot.cursor_height = rect.height();
    trackCandidatePage(context, list, snapshot);
    candidate_snapshot_ = std::move(snapshot);
    if (candidate_ui_owner_.empty()) {
        if (visible) ensureCandidateUi();
        return;
    }
    // Send only the latest snapshot from each event-loop turn.
    if (candidate_ui_publish_ && candidate_ui_publish_->isEnabled()) return;
    candidate_ui_publish_ = instance_->eventLoop().addDeferEvent([this](fcitx::EventSource *) {
        sendCandidateSnapshot();
        return true;
    });
    candidate_ui_publish_->setOneShot();
}

void ModernEngine::trackCandidatePage(fcitx::InputContext *context, const std::shared_ptr<fcitx::CandidateList> &list,
                                      CandidateSnapshot &snapshot) {
    if (!snapshot.visible || snapshot.candidates.empty()) {
        candidate_context_.unwatch();
        candidate_list_.reset();
        return;
    }
    // Keep clicks valid across cursor geometry and highlight updates.
    if (candidate_snapshot_ && candidate_context_.get() == context && candidate_list_.lock() == list &&
        candidate_snapshot_->page == snapshot.page) {
        snapshot.action_revision = candidate_snapshot_->action_revision;
        return;
    }
    candidate_context_ = context->watch();
    candidate_list_ = list;
    snapshot.action_revision = snapshot.sequence;
}

void ModernEngine::handleCandidateAction(fcitx::dbus::Message &message) {
    if (candidate_ui_owner_.empty() || message.sender() != candidate_ui_owner_ || !candidate_snapshot_ ||
        !candidate_snapshot_->action_revision) return;

    std::string producer;
    uint64_t revision = 0;
    int32_t action = 0;
    int32_t index = 0;
    if (!(message >> producer >> revision >> action >> index) ||
        producer != producer_id_ || revision != candidate_snapshot_->action_revision) return;

    auto *context = candidate_context_.get();
    if (!context || !context->hasFocus() || instance_->lastFocusedInputContext() != context ||
        instance_->inputMethod(context) != "modernime") return;
    auto *current = state(context);
    const auto list = candidate_list_.lock();
    if (!list || list != context->inputPanel().candidateList() || !current->hasComposition() ||
        !current->voice_session_id.empty() || effectiveInputMode(current) == InputMode::English) return;

    auto *page = list->toPageable();
    if (!page || page->currentPage() + 1 != candidate_snapshot_->page) return;
    switch (static_cast<CandidateAction>(action)) {
    case CandidateAction::Select:
        if (index >= 0 && index < list->size()) list->candidate(index).select(context);
        return;
    case CandidateAction::PreviousPage:
        if (!page->hasPrev()) return;
        page->prev();
        break;
    case CandidateAction::NextPage:
        if (!page->hasNext()) return;
        page->next();
        break;
    default:
        return;
    }
    publish(context, true);
}

void ModernEngine::sendCandidateSnapshot() {
    if (candidate_ui_owner_.empty() || !candidate_snapshot_) return;
    auto message = bus_.createMethodCall(candidate_ui_owner_.c_str(), CANDIDATE_UI_PATH, CANDIDATE_UI_SERVICE, "ShowSnapshot");
    (message << serialize(*candidate_snapshot_)).send();
}
void ModernEngine::selectCandidate(fcitx::InputContext *context, Candidate candidate) {
    auto *current = state(context);
    const auto advance = advanceComposition(current->selected_text, current->buffer, candidate);
    if (!advance) return;
    recordPreference(bus_, advance->selected_reading, inputFeatures(context, current).scope, candidate.literal);
    if (!candidate.literal) recordSelection(bus_, advance->selected_reading, candidate.text);
    if (!advance->complete) {
        current->selected_segments.emplace_back(candidate.text.size(), advance->selected_reading.size());
        current->selected_text = advance->composed_text;
        current->selected_reading += advance->selected_reading;
        current->buffer = advance->remaining_input;
        update(context);
        return;
    }
    if (!current->selected_text.empty()) {
        recordSelection(bus_, current->selected_reading + advance->selected_reading, advance->composed_text);
    }
    commitComposition(context, advance->composed_text);
}
void ModernEngine::commitComposition(fcitx::InputContext *context, std::string text) {
    text = language_.normalizeForCommit(text);
    // Preserve the boundary the user typed after an auto-committed word.
    // A typed separator clears recent_literal and keeps normal spacing rules.
    if (state(context)->recent_literal.empty()) text = withContextSpacing(context, std::move(text), config_.insert_spacing);
    context->commitString(text);
    clear(context);
}
void ModernEngine::reloadConfig() {
    QFile file(QString::fromStdString((xdgPaths().config / "config.json").string()));
    if (!file.open(QIODevice::ReadOnly)) return;
    if (const auto parsed = parseConfigSnapshot(file.readAll().toStdString())) config_ = *parsed;
}
void ModernEngine::applyConfig(CompositionState *current) const {
    current->voice_trigger = config_.voice_trigger;
    current->voice_auto_commit = config_.voice_auto_commit;
    current->candidate_page_size = config_.candidate_count;
    current->candidate_layout = config_.layout;
}
InputMode ModernEngine::effectiveInputMode(const CompositionState *current) const {
    return config_.input_mode == InputMode::Auto && current && current->manual_chinese ? InputMode::Chinese : config_.input_mode;
}
InputContextFeatures ModernEngine::inputFeatures(fcitx::InputContext *context, const CompositionState *current) const {
    InputContextFeatures result;
    result.mode = effectiveInputMode(current);
    result.scope = context->program();
    std::transform(result.scope.begin(), result.scope.end(), result.scope.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    const auto flags = context->capabilityFlags();
    result.terminal = flags.test(fcitx::CapabilityFlag::Terminal);
    result.url = flags.test(fcitx::CapabilityFlag::Url);
    result.email = flags.test(fcitx::CapabilityFlag::Email);
    result.code_context = current && current->literal_prefix;
    return result;
}
bool ModernEngine::matchesHotkey(const fcitx::KeyEvent &event, const std::string &hotkey) const {
    const fcitx::Key configured(hotkey);
    if (!configured.isValid() || configured.isModifier()) return false;
    const auto normalized = configured.normalize();
    return event.rawKey().normalize().check(normalized) || event.key().normalize().check(normalized);
}
bool ModernEngine::navigateCandidates(const fcitx::KeyEvent &event, fcitx::CandidateList &list) {
    const auto key = event.key();
    bool previousPage = matchesHotkey(event, config_.previous_page_hotkey);
    bool nextPage = matchesHotkey(event, config_.next_page_hotkey);
    bool previousCandidate = matchesHotkey(event, config_.previous_candidate_hotkey);
    bool nextCandidate = matchesHotkey(event, config_.next_candidate_hotkey);
    if (!previousPage && !nextPage && !previousCandidate && !nextCandidate && !hasShortcutModifier(event)) {
        previousPage = key.check(FcitxKey_Page_Up) || key.check(FcitxKey_bracketleft) || key.check(FcitxKey_Up);
        nextPage = key.check(FcitxKey_Page_Down) || key.check(FcitxKey_bracketright) || key.check(FcitxKey_Down);
        previousCandidate = key.check(FcitxKey_Left);
        nextCandidate = key.check(FcitxKey_Right);
    }
    if (auto *pageable = list.toPageable(); pageable && (previousPage || nextPage)) {
        if (previousPage) pageable->prev();
        else pageable->next();
        return true;
    }
    if (auto *movable = list.toCursorMovable(); movable && (previousCandidate || nextCandidate)) {
        if (previousCandidate) movable->prevCandidate();
        else movable->nextCandidate();
        return true;
    }
    return false;
}
void ModernEngine::ensureCandidateUi() {
    const auto now = std::chrono::steady_clock::now();
    if (last_candidate_ui_start_.time_since_epoch().count() != 0 && now - last_candidate_ui_start_ < std::chrono::seconds(2)) return;
    last_candidate_ui_start_ = now;
    auto command = QStandardPaths::findExecutable(QStringLiteral("modern-ime-candidate-ui"));
    if (command.isEmpty()) {
        const auto userInstall = QDir::homePath() + QStringLiteral("/.local/bin/modern-ime-candidate-ui");
        if (QFileInfo(userInstall).isExecutable()) command = userInstall;
    }
    QProcess::startDetached(command.isEmpty() ? QStringLiteral("modern-ime-candidate-ui") : command);
}
void ModernEngine::keyEvent(const fcitx::InputMethodEntry &, fcitx::KeyEvent &event) {
    auto *context = event.inputContext(); auto *current = state(context); const auto key = event.key();
    applyConfig(current);
    if (auto &commitKey = current->raw_commit_key; commitKey && samePhysicalKey(commitKey->key, event.origKey())) {
        if (event.isRelease()) {
            commitKey->release_time = event.time();
            event.filterAndAccept();
            return;
        }
        // Recognize X11 auto-repeat pairs when the frontend omits the Repeat flag.
        const bool followsRepeatRelease = event.time() != 0 && event.time() == commitKey->release_time;
        if (isRepeatedKey(event) || followsRepeatRelease) {
            commitKey->release_time = 0;
            event.filterAndAccept();
            return;
        }
        commitKey.reset();
    }
    if (isShiftKey(event.rawKey()) || isShiftKey(key)) {
        current->shift_pressed = !event.isRelease();
        return;
    }
    if (!event.isRelease() && config_.control_mode_toggle && config_.input_mode == InputMode::Auto &&
        matchesHotkey(event, config_.mode_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            current->manual_chinese = !current->manual_chinese;
            current->literal_passthrough = false;
            current->recent_literal.clear();
            if (!current->voice_session_id.empty()) cancelVoice(context);
            if (current->hasComposition()) update(context);
            else clear(context);
            context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        }
        event.filterAndAccept();
        return;
    }
    const bool matchesPressedVoiceKey = current->voice_pressed_key && samePhysicalKey(*current->voice_pressed_key, event.origKey());
    if (matchesPressedVoiceKey || (!event.isRelease() && matchesHotkey(event, config_.voice_hotkey))) {
        if (isRepeatedKey(event)) {
            // Qt/X11 generates synthetic release/press pairs while a key is
            // held and marks both halves as Repeat. Neither half is a physical
            // edge. In particular, stopping on the synthetic release used to
            // create hundreds of ~20 ms recordings and EmptySpeech flashes.
            current->pending_voice_release.reset();
            event.filterAndAccept();
            return;
        }
        if (event.isRelease()) {
            current->pending_voice_release.reset();
            if (matchesPressedVoiceKey && current->voice_trigger == VoiceTriggerMode::PushToTalk) {
                // Some X11 frontends do not preserve KeyState::Repeat. Delay a
                // release briefly so an immediately following synthetic press
                // can cancel it. A real release has no matching press and
                // stops recording after this small debounce interval.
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
        event.filterAndAccept(); return;
    }
    if (event.isRelease()) return;
    const bool shortcutModifier = hasShortcutModifier(event);
    const bool shiftedLetter = (current->shift_pressed || event.rawKey().states().test(fcitx::KeyState::Shift) || event.origKey().states().test(fcitx::KeyState::Shift) || key.isUAZ()) && (key.isLAZ() || key.isUAZ());
    if (!shortcutModifier && !key.isModifier() && current->buffer.empty() && (!key.isLAZ() || shiftedLetter)) {
        current->recent_literal.clear();
    }
    if (current->literal_passthrough) {
        if (!shortcutModifier && !key.isModifier()) {
            const auto text = fcitx::Key::keySymToUTF8(key.sym());
            const bool wordCharacter = key.isLAZ() || key.isUAZ() || key.digitSelection() >= 0 || key.check(FcitxKey_BackSpace) ||
                                       (text.size() == 1 && std::string_view("._-/@:+#>\\").find(text.front()) != std::string_view::npos);
            if (!wordCharacter) current->literal_passthrough = false;
        }
        return;
    }
    if (matchesHotkey(event, config_.cancel_hotkey)) {
        if (current->hasComposition() || !current->voice_session_id.empty()) {
            cancelVoice(context);
            clear(context);
            event.filterAndAccept();
        } else current->literal_prefix = false;
        return;
    }
    if (matchesHotkey(event, config_.commit_raw_hotkey)) {
        if (current->hasComposition()) {
            if (!current->buffer.empty()) recordPreference(bus_, current->buffer, inputFeatures(context, current).scope, true);
            const auto text = language_.normalizeForCommit(current->selected_text + current->buffer);
            context->commitString(withContextSpacing(context, text, config_.insert_spacing));
            clear(context);
            current->raw_commit_key = CompositionState::RawCommitKey{event.origKey()};
            event.filterAndAccept();
            return;
        }
        if (!current->voice_session_id.empty()) {
            if (current->voice_state == VoiceState::Finalizing || current->voice_stop_requested) current->voice_commit_requested = true;
            else commitVoiceResult(context);
            event.filterAndAccept();
        } else current->literal_prefix = false;
        return;
    }
    auto candidateList = context->inputPanel().candidateList();
    if (candidateList && candidateList->size() && navigateCandidates(event, *candidateList)) {
        publish(context, true);
        event.filterAndAccept();
        return;
    }
    if (shortcutModifier || key.isModifier()) return;
    if (effectiveInputMode(current) == InputMode::English) {
        if (current->hasComposition()) clear(context);
        return;
    }
    if (key.check(FcitxKey_BackSpace) && current->hasComposition()) {
        eraseComposition(context);
        event.filterAndAccept();
        return;
    }
    if (current->buffer.empty() && !current->selected_text.empty()) {
        if (key.check(FcitxKey_space)) {
            commitComposition(context, current->selected_text);
            event.filterAndAccept();
            return;
        }
        if (isAsciiPunctuation(key)) {
            commitComposition(context, current->selected_text);
            return;
        }
    }
    const auto candidateData = [](const std::shared_ptr<fcitx::CandidateList> &list, int index) -> const Candidate * {
        if (!list || index < 0 || index >= list->size()) return nullptr;
        const auto *candidate = dynamic_cast<const ModernCandidate *>(&list->candidate(index));
        return candidate ? &candidate->candidate() : nullptr;
    };
    // Letters always join the current token. Developer punctuation joins only
    // after a token has started; a leading path/option marker is forwarded to
    // the application and makes the next token literal.
    if (isLiteralWordCharacter(key)) {
        const bool letter = key.isLAZ() || key.isUAZ();
        if (current->buffer.empty() && !letter) {
            current->literal_prefix = effectiveInputMode(current) == InputMode::Auto && startsLiteralPrefix(key);
            return;
        }
        const auto text = fcitx::Key::keySymToUTF8(key.sym());
        const auto *recommended = candidateData(candidateList, 0);
        const bool strongJoin = text.size() == 1 && std::string_view("_@+#>").find(text.front()) != std::string_view::npos;
        const bool joinsToken = letter || strongJoin || (recommended && recommended->literal);
        if (joinsToken) {
            if (!current->voice_session_id.empty()) cancelVoice(context);
            appendToBuffer(&current->buffer, key, shiftedLetter);
            update(context, true);
            event.filterAndAccept();
            return;
        }
    }
    if (current->buffer.empty()) {
        current->literal_prefix = effectiveInputMode(current) == InputMode::Auto &&
                                  (key.digitSelection() >= 0 || startsLiteralPrefix(key));
        return;
    }
    if (key.check(FcitxKey_space) && candidateList && candidateList->size()) {
        const int selected = std::max(0, candidateList->cursorIndex());
        const auto *choice = candidateData(candidateList, selected);
        const bool literal = choice && choice->literal;
        candidateList->candidate(selected).select(context);
        if (literal && effectiveInputMode(current) == InputMode::Auto) context->commitString(" ");
        event.filterAndAccept();
        return;
    }
    const int selection = key.digitSelection();
    if (selection >= 0 && language_.shouldAppendDigit(current->buffer, inputFeatures(context, current))) {
        appendToBuffer(&current->buffer, key);
        update(context, true);
        event.filterAndAccept();
        return;
    }
    if (selection >= 0 && candidateList && selection < candidateList->size()) { candidateList->candidate(selection).select(context); event.filterAndAccept(); return; }
    if (key.check(FcitxKey_apostrophe)) { appendToBuffer(&current->buffer, key); update(context, true); event.filterAndAccept(); return; }
    if (isAsciiPunctuation(key) && candidateList && candidateList->size()) {
        const int selected = std::max(0, candidateList->cursorIndex());
        candidateList->candidate(selected).select(context);
        context->forwardKey(event.rawKey(), false, event.time());
        event.filterAndAccept();
        return;
    }
}
} // namespace modernime
