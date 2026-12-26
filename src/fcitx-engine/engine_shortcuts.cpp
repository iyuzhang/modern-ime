#include "fcitx-engine/engine.h"

#include "contracts/hotkeys.h"
#include "fcitx-engine/engine_candidate.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <chrono>

namespace modernime {
namespace {

constexpr auto kShiftTapMaxDuration = std::chrono::milliseconds(300);

std::string firstUtf8Char(std::string_view text) {
    for (const auto ch : fcitx::utf8::MakeUTF8CharRange(text)) {
        return fcitx::utf8::UCS4ToUTF8(ch);
    }
    return {};
}

std::string lastUtf8Char(std::string_view text) {
    uint32_t last = 0;
    bool found = false;
    for (const auto ch : fcitx::utf8::MakeUTF8CharRange(text)) {
        last = ch;
        found = true;
    }
    return found ? fcitx::utf8::UCS4ToUTF8(last) : std::string{};
}

const Candidate *editableIdentifier(const CompositionState &state, const std::shared_ptr<fcitx::CandidateList> &list) {
    if (state.single_char_only || !state.selected_text.empty() || state.buffer_cursor != state.buffer.size()) return nullptr;
    const auto *pages = list->toPageable();
    if (!pages || pages->currentPage() != 0 || list->cursorIndex() != 0) return nullptr;
    const auto *first = candidateDataAt(list, 0);
    if (!first || first->source == CandidateSource::UserCurated || first->source == CandidateSource::LearnedPromoted) {
        return nullptr;
    }
    return first;
}

bool canExtendIdentifier(const CompositionState &state, const std::shared_ptr<fcitx::CandidateList> &list,
                         const fcitx::Key &key) {
    const auto *first = editableIdentifier(state, list);
    if (!first) return false;
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (text.size() != 1) return false;
    if (first->source == CandidateSource::Mixed) return true;
    if (first->source == CandidateSource::Literal && first->text == state.buffer) return true;
    return InputClassifier::startsNumberedIdentifier(state.buffer, text.front());
}

} // namespace

bool ModernEngine::handleShiftTapKey(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    if (!isShiftKey(event.rawKey()) && !isShiftKey(event.key())) return false;
    auto *current = state(context);
    if (!event.isRelease()) {
        current->shift_pressed = true;
        if (!hasShortcutModifier(event) && !isRepeatedKey(event)) {
            current->shift_pressed_alone = true;
            current->shift_press_time = std::chrono::steady_clock::now();
        } else {
            current->shift_pressed_alone = false;
        }
        return true;
    }

    current->shift_pressed = false;
    const bool validTap = current->shift_pressed_alone && config_.shift_tap_toggle &&
                          (std::chrono::steady_clock::now() - current->shift_press_time <= kShiftTapMaxDuration);
    current->shift_pressed_alone = false;
    if (!validTap) return true;

    if (current->hasComposition()) {
        const auto text = language_.normalizeForCommit(current->selected_text + current->buffer);
        commitComposition(context, text, false);
    } else if (current->prediction_active) {
        dismissPredictions(context);
    }
    current->shift_mode_override = !current->shift_mode_override;
    current->resetPairs();
    current->interrupted_literal.reset();
    current->manual_chinese = false;
    current->literal = {};
    notifyModeChange(context);
    return true;
}

void ModernEngine::notifyModeChange(fcitx::InputContext *context) {
    context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
    const auto *current = state(context);
    // Keep Fcitx's transient label from replacing candidate hints or dictation feedback.
    if (!current->hasVisibleCandidates() && current->voice_session_id.empty() && !isPrivateInput(context)) {
        instance_->showInputMethodInformation(context);
    }
}

bool ModernEngine::handleModeToggles(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    if (event.isRelease()) return false;
    auto *current = state(context);

    // Toggle Auto vs Temporary Chinese override.
    if (config_.control_mode_toggle && config_.input_mode == InputMode::Auto &&
        matchesHotkey(event, config_.mode_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            current->shift_mode_override = false;
            current->manual_chinese = !current->manual_chinese;
            current->resetPairs();
            current->literal = {};
            if (!current->voice_session_id.empty()) cancelVoice(context);
            // Keep pending client acknowledgements across a mode change.
            if (current->hasComposition()) update(context);
            else dismissPredictions(context);
            notifyModeChange(context);
        }
        event.filterAndAccept();
        return true;
    }

    if (effectiveInputMode(current) == InputMode::English) return false;

    // Return to Smart after both overrides. Fixed punctuation has just two states.
    if (matchesHotkey(event, config_.punctuation_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            auto &punctuation = current->punctuation_override;
            if (!punctuation) {
                punctuation = config_.punctuation_mode == PunctuationMode::English
                                  ? PunctuationMode::Chinese : PunctuationMode::English;
            } else if (config_.punctuation_mode == PunctuationMode::Smart && *punctuation == PunctuationMode::English) {
                punctuation = PunctuationMode::Chinese;
            } else {
                punctuation.reset();
            }
            current->resetPairs();
            current->interrupted_literal.reset();
            if (current->hasVisibleCandidates()) refreshInputPanel(context);
            notifyModeChange(context);
        }
        event.filterAndAccept();
        return true;
    }

    // Toggle Simplified / Traditional Chinese (default Ctrl+Shift+F).
    if (matchesHotkey(event, config_.traditional_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            current->traditional_override = !effectiveTraditional(current);
            if (current->hasComposition()) update(context, UpdateReason::Refresh);
            else dismissPredictions(context);
            notifyModeChange(context);
        }
        event.filterAndAccept();
        return true;
    }

    return false;
}

bool ModernEngine::handleCompositionEditKeys(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    auto *current = state(context);
    if (!current->hasComposition()) return false;

    const auto key = event.key();
    const auto states = (key.states() | event.rawKey().states() | event.origKey().states()) &
                        fcitx::KeyState::SimpleMask;
    const bool ctrlOnly = states == fcitx::KeyState::Ctrl;

    if (ctrlOnly && key.sym() == FcitxKey_Left) {
        movePreeditCursor(context, -1, false, true);
        event.filterAndAccept();
        return true;
    }
    if (ctrlOnly && key.sym() == FcitxKey_Right) {
        movePreeditCursor(context, 1, false, true);
        event.filterAndAccept();
        return true;
    }
    if (ctrlOnly && key.sym() == FcitxKey_BackSpace) {
        eraseComposition(context, true);
        event.filterAndAccept();
        return true;
    }
    if (!hasShortcutModifier(event) && key.check(FcitxKey_Home)) {
        movePreeditCursor(context, -1, true);
        event.filterAndAccept();
        return true;
    }
    if (!hasShortcutModifier(event) && key.check(FcitxKey_End)) {
        movePreeditCursor(context, 1, true);
        event.filterAndAccept();
        return true;
    }
    if (!hasShortcutModifier(event) && key.check(FcitxKey_Delete)) {
        deleteForward(context);
        event.filterAndAccept();
        return true;
    }
    return false;
}

bool ModernEngine::handleForgetCandidateKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                            const std::shared_ptr<fcitx::CandidateList> &list) {
    auto *current = state(context);
    if (!list || list->size() == 0 || current->buffer.empty() || isPrivateInput(context)) return false;

    const auto states = (event.key().states() | event.rawKey().states() | event.origKey().states()) &
                        fcitx::KeyState::SimpleMask;
    int targetIndex = -1;
    if (states == fcitx::KeyState::Ctrl && event.key().sym() == FcitxKey_Delete) {
        targetIndex = std::max(0, list->cursorIndex());
    } else if (states == fcitx::KeyState::Ctrl_Shift && current->digit_action == DigitAction::Select) {
        targetIndex = shiftedDigitIndex(event.rawKey());
    }
    if (targetIndex < 0 || targetIndex >= list->size()) return false;
    if (!isRepeatedKey(event) && !forgetCandidateAt(context, list, targetIndex)) return false;

    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleDigitKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                  const std::shared_ptr<fcitx::CandidateList> &list) {
    const auto key = event.key();
    const int index = key.digitSelection();
    if (index < 0) return false;
    const auto *current = state(context);
    const bool select = current->digit_action == DigitAction::Select;
    if (select && (!list || !list->size())) return false;
    if (select && index < list->size()) {
        list->candidate(index).select(context);
    } else if (!select || (config_.digit_policy != DigitPolicy::Select && effectiveInputMode(current) == InputMode::Auto &&
                           canExtendIdentifier(*current, list, key))) {
        // Extend a literal or numbered identifier only after checking the visible shortcuts.
        insertIntoBuffer(context, key);
        update(context, UpdateReason::Typing);
    }
    // Keep other out-of-range digits from reaching the document ahead of the preedit.
    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleShuangpinFinalKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                           const std::shared_ptr<fcitx::CandidateList> &list) {
    if (!event.key().check(FcitxKey_semicolon)) return false;
    const auto *current = state(context);
    const auto prefix = std::string_view(current->buffer).substr(0, current->buffer_cursor);
    if (current->candidates.empty() || !language_.acceptsShuangpinFinal(prefix, ';')) return false;

    if (current->candidates.front().literal) {
        // Keep commands and explicit selections intact. In prose, a technical
        // prefix such as vim can still become a complete word like 知名.
        const auto *first = list ? editableIdentifier(*current, list) : nullptr;
        if (!first || first->source != CandidateSource::Literal || !allowsProseHints(context) ||
            current->subcommands.contains(current->buffer) || current->literal.length ||
            inputFeatures(context, current).terminal) {
            return false;
        }
        const auto reading = current->buffer + ';';
        const auto matches = [&](const Candidate &item) {
            const auto &text = canonicalTextOf(item);
            return item.word_segments.size() == 1 && item.consumed_input == prefix.size() &&
                   fcitx::utf8::length(text) * 2 == reading.size() &&
                   language_.isCleanPinyinMatch(reading, text, item.full_pinyin);
        };
        if (std::ranges::none_of(current->candidates, matches)) return false;
    }

    insertIntoBuffer(context, event.key());
    update(context);
    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleBracketKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                    const std::shared_ptr<fcitx::CandidateList> &list) {
    if (hasShortcutModifier(event)) return false;
    auto *current = state(context);
    if (current->buffer.empty() || !list || list->size() == 0) return false;

    const auto key = event.key();
    const bool selectFirst = key.check(FcitxKey_bracketleft);
    const bool selectLast = key.check(FcitxKey_bracketright);
    if (!selectFirst && !selectLast) return false;
    if (selectLast && current->punctuation.closesChineseMark(']')) return false;

    // Respect explicit user hotkey bindings if they mapped brackets to paging.
    if (matchesHotkey(event, config_.previous_page_hotkey) || matchesHotkey(event, config_.next_page_hotkey)) {
        return false;
    }

    const int selected = std::max(0, list->cursorIndex());
    const auto *choice = candidateDataAt(list, selected);
    if (!choice) return false;
    if (choice->literal || fcitx::utf8::length(choice->text) < 2) {
        // A subscript may start only when there is no character to extract.
        if (!selectFirst || isPrivateInput(context) || effectivePunctuationMode(current) != PunctuationMode::Smart ||
            (!choice->literal && current->buffer.size() != 1)) return false;
        const auto *first = editableIdentifier(*current, list);
        if (!first || !language_.startsCodeIdentifier(current->buffer, inputFeatures(context, current), *first, true)) {
            return false;
        }
        insertIntoBuffer(context, key);
        update(context, UpdateReason::Typing);
        event.filterAndAccept();
        return true;
    }
    if (!config_.bracket_select_char) return false;

    const auto extract = selectFirst ? firstUtf8Char : lastUtf8Char;
    Candidate singleChar;
    singleChar.text = extract(choice->text);
    singleChar.canonical_text = extract(canonicalTextOf(*choice));
    singleChar.consumed_input = choice->consumed_input;
    singleChar.annotation = "定字";
    singleChar.source = CandidateSource::Special;
    selectCandidate(context, std::move(singleChar), static_cast<size_t>(selected));
    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleMinusEqualKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                       const std::shared_ptr<fcitx::CandidateList> &list) {
    const auto key = event.key();
    const bool isPrev = key.check(FcitxKey_minus);
    const bool isNext = key.check(FcitxKey_equal);
    if ((!isPrev && !isNext) || hasShortcutModifier(event)) return false;
    auto *current = state(context);
    if (!list || !list->size() || current->buffer.empty() || language_.isSpecialInput(current->buffer)) return false;

    const auto *first = isNext && !isPrivateInput(context) ? editableIdentifier(*current, list) : nullptr;
    if (first && language_.startsCodeIdentifier(current->buffer, inputFeatures(context, current),
                                                *first, config_.minus_equal_page)) {
        insertIntoBuffer(context, key);
        update(context, UpdateReason::Typing);
        event.filterAndAccept();
        return true;
    }
    if (!config_.minus_equal_page || current->literal.length) return false;
    const auto *recommended = candidateDataAt(list, 0);
    if (recommended && recommended->literal) return false;

    if (auto *pageable = list->toPageable()) {
        if (isPrev) pageable->prev();
        else pageable->next();
        refreshAfterNavigation(context);
        event.filterAndAccept();
        return true;
    }
    return false;
}

void ModernEngine::refreshAfterNavigation(fcitx::InputContext *context) {
    state(context)->digit_action = DigitAction::Select;
    refreshInputPanel(context);
}

bool ModernEngine::navigateCandidates(const fcitx::KeyEvent &event, fcitx::CandidateList &list) {
    const auto key = event.key();
    bool previousPage = matchesHotkey(event, config_.previous_page_hotkey);
    bool nextPage = matchesHotkey(event, config_.next_page_hotkey);
    bool previousCandidate = matchesHotkey(event, config_.previous_candidate_hotkey);
    bool nextCandidate = matchesHotkey(event, config_.next_candidate_hotkey);
    if (!previousPage && !nextPage && !previousCandidate && !nextCandidate && !hasShortcutModifier(event)) {
        previousPage = key.check(FcitxKey_Page_Up) || key.check(FcitxKey_Up) ||
                       (!config_.bracket_select_char && key.check(FcitxKey_bracketleft));
        nextPage = key.check(FcitxKey_Page_Down) || key.check(FcitxKey_Down) ||
                   (!config_.bracket_select_char && key.check(FcitxKey_bracketright) &&
                    !state(event.inputContext())->punctuation.closesChineseMark(']'));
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

} // namespace modernime
