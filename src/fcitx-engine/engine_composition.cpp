#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>
#include <chrono>

namespace modernime {
namespace {

constexpr size_t kCandidatePageCount = 5;
constexpr size_t kMaxRecentChineseWords = 3;
constexpr auto kShiftTapMaxDuration = std::chrono::milliseconds(450);

std::string withContextSpacing(fcitx::InputContext *context, std::string text, bool enabled) {
    if (!enabled || text.empty()) return text;
    const auto previous = characterBeforeCursor(context->surroundingText());
    const auto first = fcitx::utf8::getChar(text);
    const bool previousAsciiWord = previous < 128 && std::isalnum(static_cast<unsigned char>(previous));
    const bool firstAsciiWord = first < 128 && std::isalnum(static_cast<unsigned char>(first));
    if ((isHanChar(previous) && firstAsciiWord) || (previousAsciiWord && isHanChar(first))) {
        text.insert(text.begin(), ' ');
    }
    return text;
}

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

bool isDigitChar(uint32_t ch) {
    return ch >= '0' && ch <= '9';
}

bool isAsciiAlphaChar(uint32_t ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

std::vector<size_t> syllableBoundaries(std::string_view buffer, std::string_view segmented) {
    std::vector<size_t> stops{0};
    size_t bufPos = 0;
    for (char ch : segmented) {
        if (ch == '\'' || ch == ' ') {
            if (bufPos < buffer.size() && buffer[bufPos] == '\'') ++bufPos;
            if (bufPos > stops.back() && bufPos < buffer.size()) stops.push_back(bufPos);
            continue;
        }
        if (bufPos < buffer.size()) ++bufPos;
    }
    if (stops.back() != buffer.size()) stops.push_back(buffer.size());
    return stops;
}

bool isNonLearnableAnnotation(std::string_view annotation) {
    if (annotation.empty()) return false;
    if (annotation.starts_with("拆字") || annotation.starts_with("U+")) return true;
    return annotation == "日期" || annotation == "时间" || annotation == "星期" ||
           annotation == "算式" || annotation == "等式" || annotation == "表情" ||
           annotation == "短语" || annotation == "定字" || annotation == "箭头" ||
           annotation == "数学" || annotation == "序号" || annotation == "希腊" ||
           annotation == "符号" || annotation == "单位";
}

fcitx::Text buildClientPreedit(const std::string &selectedText, const std::string &displayBuffer, int cursorByte) {
    fcitx::Text preedit;
    if (!selectedText.empty()) {
        preedit.append(selectedText, fcitx::TextFormatFlag::Underline);
    }
    if (!displayBuffer.empty()) {
        preedit.append(displayBuffer, fcitx::TextFormatFlag::Underline);
    }
    if (cursorByte >= 0) {
        preedit.setCursor(static_cast<int>(selectedText.size()) + cursorByte);
    }
    return preedit;
}

} // namespace

void ModernEngine::clear(fcitx::InputContext *context, bool resetContextMemory) {
    auto *current = state(context);
    current->buffer.clear();
    current->buffer_cursor = 0;
    current->segmented_preedit.clear();
    current->selected_text.clear();
    current->selected_reading.clear();
    current->selected_full_pinyin.clear();
    current->selected_words.clear();
    current->selected_segments.clear();
    current->candidates.clear();
    current->prediction_active = false;
    current->single_char_only = false;
    current->literal_prefix = false;
    current->literal_passthrough = false;
    current->recent_literal.clear();
    if (resetContextMemory) {
        current->last_commit_was_ascii_word = false;
        current->last_commit_was_digit = false;
    }
    context->inputPanel().reset();
    installInputPanelCallback(context);
    context->updatePreedit();
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    publish(context, false);
}

void ModernEngine::insertIntoBuffer(fcitx::InputContext *context, const fcitx::Key &key, bool uppercaseLetter) {
    auto *current = state(context);
    auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (uppercaseLetter && text.size() == 1) {
        text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    }
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();
    current->buffer.insert(current->buffer_cursor, text);
    current->buffer_cursor += text.size();
}

void ModernEngine::eraseComposition(fcitx::InputContext *context, bool wholeSyllable) {
    auto *current = state(context);
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();

    if (!current->buffer.empty() && current->buffer_cursor > 0) {
        if (wholeSyllable) {
            const auto stops = syllableBoundaries(current->buffer, current->segmented_preedit);
            size_t cut = 0;
            for (const size_t stop : stops) {
                if (stop < current->buffer_cursor) cut = stop;
            }
            current->buffer.erase(cut, current->buffer_cursor - cut);
            current->buffer_cursor = cut;
        } else {
            current->buffer.erase(current->buffer_cursor - 1, 1);
            --current->buffer_cursor;
        }
    } else if (current->buffer.empty() && !current->selected_segments.empty()) {
        const auto [textSize, readingSize] = current->selected_segments.back();
        const auto readingStart = current->selected_reading.size() - readingSize;
        current->buffer = current->selected_reading.substr(readingStart);
        current->buffer_cursor = current->buffer.size();
        current->selected_reading.resize(readingStart);
        current->selected_text.resize(current->selected_text.size() - textSize);
        current->selected_segments.pop_back();
        if (!current->selected_words.empty()) current->selected_words.pop_back();
        current->selected_full_pinyin.clear();
    }

    if (current->hasComposition()) update(context);
    else clear(context);
}

void ModernEngine::deleteForward(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->buffer_cursor >= current->buffer.size()) return;
    current->buffer.erase(current->buffer_cursor, 1);
    if (current->hasComposition()) update(context);
    else clear(context);
}

bool ModernEngine::movePreeditCursor(fcitx::InputContext *context, int delta, bool toEdge, bool bySyllable) {
    auto *current = state(context);
    if (current->buffer.empty()) return false;
    size_t target = current->buffer_cursor;
    if (toEdge) {
        target = delta < 0 ? 0 : current->buffer.size();
    } else if (bySyllable) {
        const auto stops = syllableBoundaries(current->buffer, current->segmented_preedit);
        if (delta < 0) {
            for (const size_t stop : stops) {
                if (stop < current->buffer_cursor) target = stop;
            }
        } else if (delta > 0) {
            for (const size_t stop : stops) {
                if (stop > current->buffer_cursor) {
                    target = stop;
                    break;
                }
            }
        }
    } else if (delta < 0 && target > 0) {
        --target;
    } else if (delta > 0 && target < current->buffer.size()) {
        ++target;
    }
    if (target == current->buffer_cursor) return true;
    current->buffer_cursor = target;
    update(context, false);
    return true;
}

void ModernEngine::update(fcitx::InputContext *context, bool allowAutoCommit) {
    installInputPanelCallback(context);
    auto *current = state(context);
    current->prediction_active = false;
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();

    if (allowAutoCommit && !current->buffer.empty() && effectiveInputMode(current) == InputMode::Auto &&
        !current->recent_literal.empty() && current->selected_text.empty() &&
        language_.knownDeveloperWord(current->recent_literal + current->buffer)) {
        const auto combined = current->recent_literal + current->buffer;
        context->commitString(current->buffer);
        clear(context);
        auto *after = state(context);
        after->recent_literal = combined;
        after->last_commit_was_ascii_word = true;
        after->last_commit_was_digit = false;
        return;
    }

    auto features = inputFeatures(context, current);
    if (!current->recent_literal.empty() && features.mode == InputMode::Auto) {
        features.mode = InputMode::Chinese;
    }

    const size_t limit = static_cast<size_t>(current->candidate_page_size) * kCandidatePageCount;
    auto queried = language_.query(current->buffer, limit, features, current->single_char_only);
    if (effectiveTraditional(current) != config_.traditional_chinese && effectiveTraditional(current)) {
        for (auto &candidate : queried.candidates) {
            if (!candidate.literal) candidate.text = language_.convertOutputScript(candidate.text, true);
        }
    }
    current->candidates = std::move(queried.candidates);
    current->segmented_preedit = queried.segmented_preedit.empty() ? current->buffer : std::move(queried.segmented_preedit);

    if (allowAutoCommit && current->selected_text.empty() &&
        language_.shouldAutoCommitLiteral(current->buffer, features, current->candidates)) {
        const auto raw = current->buffer;
        const bool continueLiteral = features.code_context || features.url || features.email ||
                                     std::any_of(raw.begin(), raw.end(), [](unsigned char character) {
                                         return !(character >= 'a' && character <= 'z');
                                     });
        const auto text = withContextSpacing(context, language_.normalizeForCommit(current->buffer), config_.insert_spacing);
        context->commitString(text);
        clear(context);
        auto *after = state(context);
        after->literal_passthrough = continueLiteral;
        after->last_commit_was_ascii_word = true;
        after->last_commit_was_digit = false;
        if (!continueLiteral) after->recent_literal = raw;
        return;
    }

    auto list = std::make_unique<fcitx::CommonCandidateList>();
    list->setPageSize(current->candidate_page_size);
    list->setCursorKeepInSamePage(true);
    list->setLayoutHint(current->candidate_layout == CandidateLayout::Vertical
                            ? fcitx::CandidateLayoutHint::Vertical
                            : fcitx::CandidateLayoutHint::Horizontal);
    for (const auto &candidate : current->candidates) {
        list->append<ModernCandidate>(this, candidate);
    }

    const auto &displayBuffer = config_.show_segmented_preedit ? current->segmented_preedit : current->buffer;
    const auto rawPreedit = current->selected_text + current->buffer;
    const auto displayPreedit = current->selected_text + displayBuffer;
    const int cursorPos = (current->buffer_cursor < current->buffer.size())
                              ? static_cast<int>(current->buffer_cursor)
                              : static_cast<int>(displayBuffer.size());

    context->inputPanel().setPreedit(fcitx::Text(displayPreedit));
    context->inputPanel().setClientPreedit(buildClientPreedit(current->selected_text,
                                                              current->buffer_cursor < current->buffer.size() ? current->buffer : displayBuffer,
                                                              cursorPos));
    if (!shouldUseModernUi(context)) {
        context->inputPanel().setAuxUp(fcitx::Text("[" + modeBadge(current) + "] "));
    } else {
        context->inputPanel().setAuxUp(fcitx::Text{});
    }
    context->inputPanel().setCandidateList(std::move(list));
    context->updatePreedit();
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    if (shouldUseModernUi(context)) publish(context, true);
}

void ModernEngine::selectCandidate(fcitx::InputContext *context, Candidate candidate) {
    auto *current = state(context);

    // Handle prediction selection cleanly without touching pinyin composition state.
    if (current->prediction_active && !current->hasComposition()) {
        const auto chosen = candidate.text;
        commitComposition(context, chosen, true);
        if (config_.enable_prediction) showPredictions(context);
        return;
    }

    const auto advance = advanceComposition(current->selected_text, current->buffer, candidate);
    if (!advance) return;

    const auto scope = inputFeatures(context, current).scope;
    const bool learnable = !candidate.literal && !isNonLearnableAnnotation(candidate.annotation);

    if (learnable) {
        language_.learnInMemory(advance->selected_reading, candidate.full_pinyin, candidate.text, scope, false,
                                {candidate.text});
        recordCommitToService(advance->selected_reading, candidate.text, scope, false);
        scheduleUserModelSave();
    } else if (candidate.literal) {
        // For English prefix completions (e.g. "kuber" -> "kubernetes"), record
        // preference on the completed word so the incomplete prefix never auto-commits.
        const std::string &prefToken = (candidate.annotation == "英文" && candidate.text != advance->selected_reading)
                                           ? candidate.text
                                           : advance->selected_reading;
        language_.learnInMemory(prefToken, {}, candidate.text, scope, true);
        recordCommitToService(prefToken, candidate.text, scope, true);
    }

    current->single_char_only = false;

    if (!advance->complete) {
        current->selected_segments.emplace_back(candidate.text.size(), advance->selected_reading.size());
        current->selected_text = advance->composed_text;
        current->selected_reading += advance->selected_reading;
        if (!candidate.full_pinyin.empty()) {
            if (!current->selected_full_pinyin.empty()) current->selected_full_pinyin.push_back('\'');
            current->selected_full_pinyin += candidate.full_pinyin;
        }
        current->selected_words.push_back(candidate.text);
        current->buffer = advance->remaining_input;
        current->buffer_cursor = current->buffer.size();
        update(context);
        return;
    }

    if (!current->selected_text.empty() && learnable) {
        const auto fullReading = current->selected_reading + advance->selected_reading;
        std::string fullPinyin = current->selected_full_pinyin;
        if (!candidate.full_pinyin.empty()) {
            if (!fullPinyin.empty()) fullPinyin.push_back('\'');
            fullPinyin += candidate.full_pinyin;
        }
        auto words = current->selected_words;
        words.push_back(candidate.text);
        language_.learnInMemory(fullReading, fullPinyin, advance->composed_text, scope, false, words);
        recordCommitToService(fullReading, advance->composed_text, scope, false);
        scheduleUserModelSave();
    }

    commitComposition(context, advance->composed_text, !candidate.literal);
    if (!candidate.literal && config_.enable_prediction) showPredictions(context);
}

void ModernEngine::commitComposition(fcitx::InputContext *context, std::string text, bool isChinese) {
    auto *current = state(context);
    text = language_.normalizeForCommit(text);
    // Preserve the boundary the user typed after an auto-committed word.
    if (current->recent_literal.empty()) {
        text = withContextSpacing(context, std::move(text), config_.insert_spacing);
    }
    context->commitString(text);

    if (isChinese && !text.empty()) {
        current->recent_chinese_words.push_back(text);
        while (current->recent_chinese_words.size() > kMaxRecentChineseWords) {
            current->recent_chinese_words.erase(current->recent_chinese_words.begin());
        }
    } else {
        current->recent_chinese_words.clear();
    }

    const bool endedAsciiWord = !isChinese && !text.empty() && std::isalpha(static_cast<unsigned char>(text.back()));
    const bool endedDigit = !isChinese && !text.empty() && std::isdigit(static_cast<unsigned char>(text.back()));
    clear(context);
    current->last_commit_was_ascii_word = endedAsciiWord;
    current->last_commit_was_digit = endedDigit;
}

void ModernEngine::showPredictions(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->recent_chinese_words.empty()) return;
    auto predicted = language_.predictNext(current->recent_chinese_words, static_cast<size_t>(current->candidate_page_size));
    if (predicted.empty()) return;

    current->prediction_active = true;
    current->candidates = std::move(predicted);
    auto list = std::make_unique<fcitx::CommonCandidateList>();
    list->setPageSize(current->candidate_page_size);
    list->setCursorKeepInSamePage(true);
    list->setLayoutHint(current->candidate_layout == CandidateLayout::Vertical
                            ? fcitx::CandidateLayoutHint::Vertical
                            : fcitx::CandidateLayoutHint::Horizontal);
    for (const auto &candidate : current->candidates) {
        list->append<ModernCandidate>(this, candidate);
    }
    context->inputPanel().setPreedit(fcitx::Text{});
    context->inputPanel().setClientPreedit(fcitx::Text{});
    context->inputPanel().setCandidateList(std::move(list));
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    if (shouldUseModernUi(context)) publish(context, true);
}

void ModernEngine::dismissPredictions(fcitx::InputContext *context) {
    auto *current = state(context);
    if (!current->prediction_active) return;
    current->prediction_active = false;
    current->candidates.clear();
    context->inputPanel().reset();
    installInputPanelCallback(context);
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    publish(context, false);
}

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
    current->english_override = !current->english_override;
    current->manual_chinese = false;
    current->literal_passthrough = false;
    current->recent_literal.clear();
    context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
    return true;
}

bool ModernEngine::handleModeToggles(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    if (event.isRelease()) return false;
    auto *current = state(context);

    // Toggle Auto vs Temporary Chinese override.
    if (config_.control_mode_toggle && config_.input_mode == InputMode::Auto &&
        matchesHotkey(event, config_.mode_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            current->english_override = false;
            current->manual_chinese = !current->manual_chinese;
            current->literal_passthrough = false;
            current->recent_literal.clear();
            if (!current->voice_session_id.empty()) cancelVoice(context);
            if (current->hasComposition()) update(context);
            else clear(context);
            context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        }
        event.filterAndAccept();
        return true;
    }

    // Toggle Chinese / ASCII punctuation (default Ctrl+.).
    if (matchesHotkey(event, config_.punctuation_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            const bool currentlyChinese = effectivePunctuationMode(current) != PunctuationMode::English;
            current->punctuation_chinese_override = !currentlyChinese;
            if (current->hasComposition()) publish(context, true);
            context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        }
        event.filterAndAccept();
        return true;
    }

    // Toggle Simplified / Traditional Chinese (default Ctrl+Shift+F).
    if (matchesHotkey(event, config_.traditional_toggle_hotkey)) {
        if (!isRepeatedKey(event)) {
            current->traditional_override = !effectiveTraditional(current);
            if (current->hasComposition()) update(context, false);
            context->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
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
    const bool ctrlOnly = event.key().states() == fcitx::KeyState::Ctrl ||
                          event.rawKey().states() == fcitx::KeyState::Ctrl;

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

bool ModernEngine::forgetCandidateAt(fcitx::InputContext *context,
                                     const std::shared_ptr<fcitx::CandidateList> &list,
                                     int index) {
    auto *current = state(context);
    if (!list || index < 0 || index >= list->size() || current->buffer.empty()) return false;
    const auto *candidate = candidateDataAt(list, index);
    if (!candidate || candidate->literal) return false;

    language_.forgetInMemory(current->buffer, candidate->full_pinyin, candidate->text);
    recordForgetToService(current->buffer, candidate->text);
    scheduleUserModelSave();
    update(context, false);
    return true;
}

bool ModernEngine::handleForgetCandidateKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                            const std::shared_ptr<fcitx::CandidateList> &list) {
    auto *current = state(context);
    if (!list || list->size() == 0 || current->buffer.empty()) return false;

    const auto states = event.key().states() | event.rawKey().states();
    int targetIndex = -1;
    if (states.test(fcitx::KeyState::Ctrl) && event.key().sym() == FcitxKey_Delete) {
        targetIndex = std::max(0, list->cursorIndex());
    } else if (states.test(fcitx::KeyState::Ctrl) && states.test(fcitx::KeyState::Shift)) {
        const int digit = event.rawKey().digitSelection();
        if (digit >= 0 && digit < list->size()) targetIndex = digit;
    }
    if (targetIndex < 0) return false;
    if (!forgetCandidateAt(context, list, targetIndex)) return false;

    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleBracketCharSelection(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                              const std::shared_ptr<fcitx::CandidateList> &list) {
    if (!config_.bracket_select_char || hasShortcutModifier(event)) return false;
    auto *current = state(context);
    if (current->buffer.empty() || !list || list->size() == 0) return false;

    const auto key = event.key();
    const bool selectFirst = key.check(FcitxKey_bracketleft);
    const bool selectLast = key.check(FcitxKey_bracketright);
    if (!selectFirst && !selectLast) return false;

    // Respect explicit user hotkey bindings if they mapped brackets to paging.
    if (matchesHotkey(event, config_.previous_page_hotkey) || matchesHotkey(event, config_.next_page_hotkey)) {
        return false;
    }

    const int selected = std::max(0, list->cursorIndex());
    const auto *choice = candidateDataAt(list, selected);
    if (!choice || choice->literal || fcitx::utf8::length(choice->text) < 2) return false;

    Candidate singleChar = *choice;
    singleChar.text = selectFirst ? firstUtf8Char(choice->text) : lastUtf8Char(choice->text);
    singleChar.full_pinyin.clear();
    singleChar.annotation = "定字";
    selectCandidate(context, std::move(singleChar));
    event.filterAndAccept();
    return true;
}

bool ModernEngine::handleMinusEqualPaging(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                          const std::shared_ptr<fcitx::CandidateList> &list) {
    if (!config_.minus_equal_page || hasShortcutModifier(event)) return false;
    auto *current = state(context);
    if (current->buffer.empty() || !list || list->size() == 0) return false;

    const auto key = event.key();
    const bool isPrev = key.check(FcitxKey_minus);
    const bool isNext = key.check(FcitxKey_equal);
    if (!isPrev && !isNext) return false;

    if (language_.isSpecialInput(current->buffer)) return false;
    const auto features = inputFeatures(context, current);
    if (features.code_context) return false;
    const auto *recommended = candidateDataAt(list, 0);
    if (recommended && recommended->literal) return false;

    if (auto *pageable = list->toPageable()) {
        if (isPrev) pageable->prev();
        else pageable->next();
        publish(context, true);
        event.filterAndAccept();
        return true;
    }
    return false;
}

PunctuationContext ModernEngine::buildPunctuationContext(fcitx::InputContext *context,
                                                         const CompositionState *current,
                                                         bool forceAfterAsciiWord) const {
    const auto features = inputFeatures(context, current);
    const auto prevChar = characterBeforeCursor(context->surroundingText());

    PunctuationContext pctx;
    pctx.mode = effectivePunctuationMode(current);
    pctx.input_mode = features.mode;
    pctx.terminal = features.terminal;
    pctx.url = features.url;
    pctx.email = features.email;
    pctx.code_context = features.code_context;
    pctx.after_ascii_word = forceAfterAsciiWord || !current->recent_literal.empty() ||
                            current->last_commit_was_ascii_word || isAsciiAlphaChar(prevChar);
    pctx.after_digit = current->last_commit_was_digit || isDigitChar(prevChar);
    return pctx;
}

bool ModernEngine::handlePunctuationKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                        const std::shared_ptr<fcitx::CandidateList> &list) {
    auto *current = state(context);
    const auto utf8 = fcitx::Key::keySymToUTF8(event.key().sym());
    if (utf8.size() != 1) return false;
    const char ascii = utf8.front();

    if (list && list->size() > 0 && !current->buffer.empty()) {
        const int selected = std::max(0, list->cursorIndex());
        const auto *choice = candidateDataAt(list, selected);
        const bool wasLiteral = choice && choice->literal;
        list->candidate(selected).select(context);

        const auto pctx = buildPunctuationContext(context, current, wasLiteral);
        if (const auto mapped = current->punctuation.map(ascii, pctx)) {
            context->commitString(*mapped);
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = false;
        } else {
            context->forwardKey(event.rawKey(), false, event.time());
        }
        event.filterAndAccept();
        return true;
    }

    const auto pctx = buildPunctuationContext(context, current, false);
    if (const auto mapped = current->punctuation.map(ascii, pctx)) {
        context->commitString(*mapped);
        current->last_commit_was_ascii_word = false;
        current->last_commit_was_digit = false;
        current->recent_literal.clear();
        event.filterAndAccept();
        return true;
    }
    return false;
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
                   (!config_.bracket_select_char && key.check(FcitxKey_bracketright));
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
