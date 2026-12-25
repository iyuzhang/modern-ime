#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "fcitx-engine/engine_literal.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <cctype>
#include <chrono>
#include <utility>

namespace modernime {
namespace {

bool canTrackDigits(const fcitx::InputContext *context) {
    return allowsProseHints(context) && hasCaret(context);
}

std::optional<CompositionState::SpacedDigit> spacedDigit(const fcitx::InputContext *context,
                                                        const CompositionState &state, char digit) {
    // Use the confirmed Chinese candidate when the client still reports its
    // preedit at the new caret, until the next key acknowledges the commit.
    if (state.hasInlineEcho()) {
        const auto &echo = *state.inline_commit;
        if (!echo.han_ending.bytes) return std::nullopt;
        return CompositionState::SpacedDigit{echo.cursor, echo.origin.document_bytes - echo.byte_offset, digit,
                                             echo.han_ending};
    }
    const auto point = caretPosition(context);
    if (!point || !isHanChar(characterBeforeCursor(context, point))) return std::nullopt;
    const std::string_view text = context->surroundingText().text();
    return CompositionState::SpacedDigit{point->cursor, point->following_bytes, digit,
                                         CompositionState::EditFingerprint::trailing(text.substr(0, point->byte_offset))};
}

bool handleQueuedNumberKey(fcitx::InputContext *context, CompositionState &state, fcitx::KeyEvent &event,
                           const std::string &text) {
    using Ending = CompositionState::PendingText::Ending;
    auto &sent = state.pending_text;
    if (text.size() != 1 || !sent.count || sent.count == sent.edits.size()) return false;
    const bool digit = text.front() >= '0' && text.front() <= '9';
    const bool space = text == " ";
    // Qt may advertise surrounding text but send its first report only after our
    // first commit. Preserve an explicit space without guessing the caret for digits.
    const bool firstReport = space && !context->surroundingText().isValid() &&
                             context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
                             std::chrono::steady_clock::now() < sent.expires;
    if (!firstReport && !sent.awaitingReply(context)) return false;
    const bool first = sent.ending == Ending::Han || (firstReport && sent.ending == Ending::Other);
    if (first) {
        if (!digit && !space) return false;
        // Use only our own committed label and numeric keys, never a copy of the editor's text.
        if (!state.recent_chinese_words.empty() && state.recent_chinese_words.back().size() <= 48) {
            sent.number_context = state.recent_chinese_words.back();
        }
    } else if (space || sent.number_context.empty() || sent.number_context.size() >= 64) {
        return false;
    }

    // While a Han commit is in flight, the client may process a forwarded space
    // or digit after the following word. Keep the queued edits on one channel.
    const auto value = first && digit ? " " + text : text;
    sent.number_context += value;
    sent.append(context, value, Ending::Number);
    state.clearChineseContext();
    state.last_commit_was_ascii_word = false;
    state.last_commit_was_digit = digit;
    context->commitString(value);
    event.filterAndAccept();
    return true;
}

bool changesInsertionPoint(const fcitx::Key &key) {
    if (key.isCursorMove() || key.check(FcitxKey_space) || key.check(FcitxKey_Tab) ||
        key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter)) return true;
    if (!key.states().test(fcitx::KeyState::Ctrl)) return false;
    if (key.sym() == FcitxKey_BackSpace) return true;
    const auto sym = key.sym();
    return (sym == FcitxKey_a || sym == FcitxKey_A || sym == FcitxKey_x || sym == FcitxKey_X ||
            sym == FcitxKey_v || sym == FcitxKey_V || sym == FcitxKey_z || sym == FcitxKey_Z ||
            sym == FcitxKey_y || sym == FcitxKey_Y);
}

void forgetLastCharacter(CompositionState &current) {
    current.recent_chinese_ending = {};
    if (current.recent_chinese_words.empty()) return;
    auto &word = current.recent_chinese_words.back();
    const auto length = fcitx::utf8::length(word);
    if (length <= 1 || length == fcitx::utf8::INVALID_LENGTH) {
        current.recent_chinese_words.pop_back();
    } else {
        word.resize(fcitx::utf8::ncharByteLength(word.begin(), length - 1));
    }
    current.last_chinese_full_pinyin.clear();
}

} // namespace

void ModernEngine::beginLiteral(fcitx::InputContext *context, std::string_view text, std::optional<CaretPosition> start) {
    // Anchor the token before committing. A client may report several edits at once,
    // and the optional space between Chinese and ASCII belongs outside the token.
    auto &token = state(context)->literal;
    token = {};
    const size_t spacing = text.starts_with(' ') ? 1 : 0;
    token.length = text.size() - spacing;
    token.leading_letters = literal::leadingLetters(text.substr(spacing));
    token.expected.append(text.substr(spacing));
    token.next_acknowledgement = token.length;
    token.colon = text.ends_with(':') ? token.length : 0;
    if (start) {
        const std::string_view document = context->surroundingText().text();
        token.before = CompositionState::EditFingerprint::trailing(document.substr(0, start->byte_offset));
        if (spacing) token.before.append(" ");
        token.noteInitialLetters(text.substr(spacing));
        start->cursor += spacing;
        start->byte_offset += spacing;
        token.start = start;
    }
}

void ModernEngine::handleStandaloneKey(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    auto *current = state(context);
    const auto key = event.key();
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    // Respect a space passed directly to the client even when it reports
    // the new caret only after the next key, as in LibreOffice Writer.
    const bool afterSpace = std::exchange(current->unconfirmed_space, key.check(FcitxKey_space));
    const auto pending = std::exchange(current->spaced_digit, std::nullopt);
    if (pending && pending->interrupted && !current->last_commit_was_digit) {
        // A reset may expose the original Han text for one more key.
        const auto point = caretPosition(context);
        const std::string_view surrounding = context->surroundingText().text();
        current->last_commit_was_digit = point && point->cursor == pending->cursor &&
            point->following_bytes == pending->following_bytes &&
            pending->before.matchesEnd(surrounding.substr(0, point->byte_offset));
    }
    // Only space the leading digit at a confirmed caret. A client can report
    // the same surrounding text for several digits in a single input batch.
    const bool digit = key.digitSelection() >= 0;
    const bool spacedNumber = pending && !pending->acknowledged && (!pending->interrupted || current->last_commit_was_digit);
    const bool plainDigit = digit && text.size() == 1 && text.front() >= '0' && text.front() <= '9' &&
                            current->voice_session_id.empty();
    const bool directDigit = plainDigit && canTrackDigits(context);
    if (plainDigit && !directDigit) {
        using Ending = CompositionState::CursorHint::Ending;
        const bool afterHan = current->cursor_hint.before == Ending::Han;
        watchCursor(context, Ending::Digit);
        if (config_.insert_spacing && afterHan && current->cursor_hint.pending == Ending::Digit) {
            current->clearChineseContext();
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = true;
            context->commitString(" " + text);
            event.filterAndAccept();
            return;
        }
    }
    const bool trackNumber = config_.insert_spacing && !spacedNumber &&
                             !current->unconfirmed_number.bytes && current->voice_session_id.empty();
    if (trackNumber && (directDigit || (key.check(FcitxKey_space) && allowsProseHints(context))) &&
        handleQueuedNumberKey(context, *current, event, text)) return;
    if (trackNumber && directDigit && !afterSpace && !current->last_commit_was_digit) {
        current->spaced_digit = spacedDigit(context, *current, text.front());
        if (current->spaced_digit) {
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = true;
            current->clearChineseContext();
            current->pending_text = {};
            context->commitString(" " + text);
            event.filterAndAccept();
            return;
        }
    }
    const bool punctuation = text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()));
    const bool pairEdit = current->punctuation.hasOpenPair() && text.size() == 1 && literal::isPairEdit(text.front());
    const auto position = punctuation || pairEdit ? caretPosition(context) : std::nullopt;
    if (punctuation) {
        const char ch = text.front();
        const bool automatic = effectiveInputMode(current) == InputMode::Auto;
        const auto previous = afterSpace ? ' ' : characterBeforeCursor(context, position);
        const bool pendingHan = !afterSpace && current->inline_commit && current->inline_commit->han_ending.bytes;
        const bool prefix = automatic && !isHanChar(previous) && !pendingHan &&
                            std::string_view("/-@$").find(ch) != std::string_view::npos;
        // Allow ./ and ~/ at a word boundary without changing punctuation after Chinese.
        const bool pathStart = automatic && (ch == '.' || ch == '~') &&
                               effectivePunctuationMode(current) == PunctuationMode::Smart &&
                               !current->last_commit_was_digit && !isPrivateInput(context) &&
                               (previous == ' ' || previous == '\n' || previous == '\t' ||
                                (previous == fcitx::utf8::INVALID_CHAR && current->recent_chinese_words.empty()));
        if (!prefix && !pathStart && handlePunctuationKey(context, event, nullptr)) return;
        if (trackNumber && current->last_commit_was_digit && PunctuationEngine::isNumberSeparator(ch) &&
            canTrackDigits(context) && handleQueuedNumberKey(context, *current, event, text)) return;
        if (prefix || pathStart || (automatic && current->last_commit_was_ascii_word &&
                       literal::kCodeSymbols.find(ch) != std::string_view::npos)) {
            beginLiteral(context, text, position ? position : caretPosition(context, kMaxLiteralScanBytes));
        }
    }
    current->pending_text = {};
    // Some clients reset on every direct digit or space. Keep just the caret
    // for this edit, with no literal bytes, so that "3个" still accepts pinyin.
    if (pairEdit && !current->literal.length) current->literal.start = position;
    current->last_commit_was_ascii_word = false;
    // Preserve the leading edit across a complete burst such as 12:30.
    const bool separator = punctuation && current->last_commit_was_digit &&
                           PunctuationEngine::isNumberSeparator(text.front());
    if (spacedNumber && (digit || separator)) current->spaced_digit = pending;
    // Match a delayed client insertion when the next composition has already started.
    auto &number = current->unconfirmed_number;
    if (!spacedNumber && (directDigit || (separator && number.bytes)) && number.bytes < 32) {
        if (afterSpace) number.append(" ");
        number.append(text);
    } else {
        number = {};
    }
    current->last_commit_was_digit = digit;
}

bool ModernEngine::handleLiteralPassthrough(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                             bool shortcutModifier) {
    auto *current = state(context);
    const auto key = event.key();
    auto &token = current->literal;
    if (key.isModifier()) return token.length != 0;
    if (shortcutModifier) current->inline_commit.reset();
    // Do not carry an inferred sentence across edits in a client without
    // surrounding text. Keep punctuation after the remaining part of a word.
    if (!current->hasComposition() && current->voice_session_id.empty()) {
        if (changesInsertionPoint(key)) current->clearChineseContext();
        else if (!token.length && key.check(FcitxKey_BackSpace)) forgetLastCharacter(*current);
    }
    if (shortcutModifier) current->pending_text = {};

    current->checkPairedEdit(context, key, shortcutModifier);
    applyClientUpdates(context, current, shortcutModifier);
    if (!current->hasComposition() &&
        (shortcutModifier || key.isCursorMove() || key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter) ||
         key.check(FcitxKey_Tab) || key.check(FcitxKey_Escape) || key.check(FcitxKey_Delete) ||
         (!token.length && key.check(FcitxKey_BackSpace)))) {
        current->resetPairs();
        current->inline_commit.reset();
        current->unconfirmed_space = false;
        current->unconfirmed_number = {};
        current->pending_text = {};
        current->spaced_digit.reset();
    }
    if (!token.length) {
        token.start.reset();
        return false;
    }

    if (!token.start) {
        if (auto caret = caretPosition(context); caret && caret->cursor >= token.length) {
            caret->cursor -= token.length;
            caret->byte_offset -= token.length;
            caret->starts_line = false;
            token.start = caret;
            token.next_acknowledgement = token.length + 1;
        }
    }

    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    const bool url = token.isUrl() || context->capabilityFlags().test(fcitx::CapabilityFlag::Url);
    const bool canMap = !shortcutModifier && !url && text.size() == 1 &&
                        !context->capabilityFlags().test(fcitx::CapabilityFlag::Email);
    const auto mode = effectivePunctuationMode(current);
    // Let a fixed Chinese period end an ASCII word, without splitting numbers, paths or email addresses.
    const bool wordPeriod = canMap && text == "." && mode == PunctuationMode::Chinese &&
                            token.leading_letters == token.length && allowsProseHints(context);
    if (!wordPeriod && !shortcutModifier && text.size() == 1 && literal::isTokenByte(text.front(), url)) {
        if (hasCaret(context)) token.recordProgress(context);
        else token.next_acknowledgement = token.length + 1;
        // Recognize :// across direct key events without storing the address.
        if (!url && text.front() != '/') token.colon = text.front() == ':' ? token.length + 1 : 0;
        token.appendByte(text);
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        return true;
    }
    if (!shortcutModifier && key.check(FcitxKey_BackSpace) && token.length > 1) {
        token.removeByte();
        return true;
    }

    const char ch = canMap ? text.front() : '\0';
    const bool smart = canMap && mode == PunctuationMode::Smart && effectiveInputMode(current) == InputMode::Auto;
    const bool clause = smart && PunctuationEngine::isClauseMark(ch);
    const bool pair = smart && std::string_view("()\"'").find(ch) != std::string_view::npos;
    const auto pending = clause ? token.pendingClasses(context) : std::string{};
    token = {};
    current->unconfirmed_space = !shortcutModifier && key.check(FcitxKey_space);
    current->last_commit_was_digit = false;
    if (clause || pair || (mode == PunctuationMode::Chinese && PunctuationEngine::isMappable(ch))) {
        current->last_commit_was_ascii_word = true;
        handlePunctuationKey(context, event, nullptr, pending);
    }
    current->last_commit_was_ascii_word = false;
    return true;
}

} // namespace modernime
