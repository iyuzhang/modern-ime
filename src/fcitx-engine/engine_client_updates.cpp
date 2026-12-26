#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "fcitx-engine/engine_literal.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <chrono>
#include <utility>

namespace modernime {
namespace {

using Interrupted = CompositionState::InterruptedLiteral;
using Reply = Interrupted::Reply;

constexpr size_t kMaxTokenBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);

char literalClass(char ch) {
    if (ch >= 'a' && ch <= 'z') return 'a';
    if (ch >= 'A' && ch <= 'Z') return 'A';
    if (ch >= '0' && ch <= '9') return '0';
    return ch == '.' ? '.' : '_';
}

bool confirmsWordBeforeSpace(const fcitx::InputContext *context, const CompositionState &state) {
    const auto &commit = state.inline_commit;
    if (!state.unconfirmed_space || !commit || !commit->han_ending.bytes) return false;
    const auto caret = caretPosition(context);
    if (!caret || caret->cursor != commit->cursor) return false;
    const std::string_view text = context->surroundingText().text();
    return commit->han_ending.matchesEnd(text.substr(0, caret->byte_offset));
}

bool updateInlineCommit(const fcitx::InputContext *context, CompositionState::InlineCommit &commit) {
    using Echo = CompositionState::InlineCommit::Echo;
    if (!hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    const std::string_view text = surrounding.text();
    const std::string_view preedit = commit.preedit;
    // Accept line-local coordinates only when the entire reported line is
    // our previous preedit and the caret matches the full commit.
    if (text == preedit && surrounding.cursor() == commit.cursor - commit.origin.cursor) {
        commit.cursor = surrounding.cursor();
        commit.byte_offset = 0;
        commit.origin = {};
    }
    const auto start = caretPosition(context, kMaxContextScanBytes, commit.origin.cursor);
    if (!start || start->byte_offset != commit.byte_offset) return false;
    const auto suffix = text.substr(start->byte_offset);

    // At high typing rates Firefox can echo the penultimate preedit at the
    // commit boundary, then the complete preedit with the caret at its end.
    if (commit.echo == Echo::None && surrounding.cursor() == commit.cursor && !suffix.empty() &&
        suffix.size() + 1 == preedit.size() && preedit.starts_with(suffix)) {
        commit.echo = Echo::Prefix;
        return true;
    }
    if (!suffix.starts_with(preedit)) return false;
    if (surrounding.cursor() != commit.cursor &&
        (commit.echo != Echo::Prefix || suffix != preedit ||
         surrounding.cursor() != commit.origin.cursor + fcitx::utf8::length(preedit))) return false;
    // A replaced selection or omitted line suffix can change the reported size.
    commit.origin.document_bytes = text.size() - preedit.size();
    commit.echo = Echo::Complete;
    return true;
}

void confirmSpacedDigit(const fcitx::InputContext *context, CompositionState &state) {
    if (!state.spaced_digit) return;
    const auto &surrounding = context->surroundingText();
    if (surrounding.isValid() && surrounding.cursor() != surrounding.anchor()) {
        state.spaced_digit.reset();
        state.last_commit_was_digit = false;
        return;
    }
    if (!hasCaret(context)) return;
    const auto digit = *state.spaced_digit;
    const auto point = caretPosition(context, kMaxContextScanBytes, digit.cursor);
    const std::string_view text = surrounding.text();
    const bool unchanged = point && digit.before.matchesEnd(text.substr(0, point->byte_offset));
    const auto cursor = surrounding.cursor();
    const bool inserted = unchanged && point->following_bytes == digit.following_bytes + 2 &&
                          text[point->byte_offset] == ' ' && text[point->byte_offset + 1] == digit.digit;
    if (!digit.acknowledged) {
        if (unchanged && cursor == digit.cursor && point->following_bytes == digit.following_bytes) return;
        // Allow preedit and text updates that precede the corresponding caret.
        if (!state.hasComposition() && !digit.interrupted &&
            ((state.hasInlineEcho() && cursor == digit.cursor) || (inserted && cursor < digit.cursor + 2))) return;
    }
    if (inserted && cursor == digit.cursor + 2) {
        if (!state.hasComposition()) {
            // Keep the last key available if the client briefly disables surrounding
            // text. A later caret move must still invalidate that key.
            state.spaced_digit->acknowledged = true;
            return;
        }
        state.preedit_origin = CompositionState::PreeditOrigin{cursor, text.size()};
    } else if (!state.hasComposition()) {
        state.last_commit_was_digit = false;
    }
    state.spaced_digit.reset();
}

bool matchesContinuation(const fcitx::InputContext *context, CompositionState::LiteralToken &token,
                         bool pendingCaret = false) {
    if (!token.start || !hasCaret(context) || token.length > kMaxTokenBytes) return false;
    const auto &surrounding = context->surroundingText();
    auto &start = *token.start;
    // Rebase only a token typed immediately after a newline when the client
    // switches from reporting the previous line to reporting just this token.
    if (start.starts_line && surrounding.cursor() == token.length && surrounding.text().size() == token.length) {
        start = {};
    }
    if (surrounding.cursor() <= start.cursor) return false;
    const auto length = surrounding.cursor() - start.cursor;
    // Check both offsets before inspecting only the token, even in a large document.
    const std::string_view text = surrounding.text();
    const size_t reported = length + (pendingCaret ? 1 : 0);
    const auto end = start.byte_offset + reported;
    // Some editors add a matching backtick while keeping the caret inside.
    if (token.inline_code && reported == 1 && text.size() == end + 1 + start.following_bytes && text[end] == '`') {
        ++start.following_bytes;
    }
    if (text.size() != end + start.following_bytes) return false;
    auto suffix = text.substr(start.byte_offset, reported);
    if (!token.length) {
        if (!token.expected.bytes) return reported == 1 && literal::isPairEdit(suffix.front());
        return reported == token.expected.bytes && reported <= kMaxTokenBytes && token.expected.matchesEnd(suffix) &&
               (!token.before.bytes || token.before.matchesEnd(text.substr(0, start.byte_offset)));
    }

    if (start.byte_offset && token.before.bytes && !token.before.matchesEnd(text.substr(0, start.byte_offset))) {
        return false;
    }
    if (!token.matchesEdit(suffix, pendingCaret)) return false;

    if (token.colon && suffix[std::min(token.colon, length) - 1] != ':') return false;
    if (token.isUrl()) {
        const auto slashes = reported == token.colon + 1 ? "/" : "//";
        if (suffix.substr(token.colon, 2) != slashes) return false;
    }
    if (token.inline_code) {
        if (!suffix.starts_with('`') || !std::ranges::all_of(suffix.substr(1), literal::isInlineCodeByte)) return false;
    } else {
        const bool variable = suffix.starts_with('$');
        if (variable) suffix.remove_prefix(1);
        if (!variable && !InputClassifier::hasDeveloperStructure(suffix)) return false;
        const auto valid = [&](char ch) { return literal::isTokenByte(ch, token.isUrl()); };
        if (!std::ranges::all_of(suffix, valid)) return false;
    }
    // Consecutive backspaces can remove both known endings. Once the client
    // has confirmed the corrected token, track further edits from that reply.
    if (!token.expected.bytes) token.expected.append(text.substr(start.byte_offset, reported));
    // Remember when only the original commit is confirmed after reporting resumes.
    token.awaiting_first_direct_key = !pendingCaret && length < token.length &&
                                      token.pending_prefixes.front().bytes == length;
    token.next_acknowledgement = length + 1;
    token.pending_prefixes = {};
    return true;
}

std::optional<CaretPosition> openingOnNewLine(const fcitx::InputContext *context,
                                               const CompositionState::LiteralToken &token) {
    if (token.length > 1 || !allowsProseHints(context)) return std::nullopt;
    auto point = caretPosition(context);
    if (!point || !point->byte_offset) return std::nullopt;
    const std::string_view text = context->surroundingText().text();
    auto line = text.substr(0, point->byte_offset);
    if (!line.ends_with('`')) return std::nullopt;
    line.remove_suffix(1);
    constexpr size_t kMaxIndent = 512;
    const auto tail = line.substr(line.size() - std::min(kMaxIndent, line.size()));
    const auto before = tail.find_last_not_of(" \t");
    if (before == std::string_view::npos ? tail.size() != line.size() : tail[before] != '\n') return std::nullopt;
    --point->cursor;
    --point->byte_offset;
    point->starts_line = line.ends_with('\n');
    return point;
}

bool leftInlineCode(const fcitx::InputContext *context, CompositionState::LiteralToken &token) {
    if (!token.inline_code) return false;
    const auto &surrounding = context->surroundingText();
    if (!surrounding.isValid()) return false;
    if (surrounding.cursor() != surrounding.anchor()) return true;
    if (!token.start) return false;

    const auto cursor = surrounding.cursor();
    const auto &start = *token.start;
    // GTK shortens its window across line breaks. Only move the origin for a
    // pending edit whose entire code span is confirmed at the new end.
    if (token.next_acknowledgement <= token.length && cursor >= token.length &&
        cursor < start.cursor + token.length && !start.following_bytes && token.anchorAtCaret(context)) return false;
    // For partial replies, require the delimiter at its original offset.
    if (cursor < start.cursor || cursor > start.cursor + token.length) return true;
    const auto progress = cursor - start.cursor;
    if (progress + 1 < token.next_acknowledgement) return true;
    if (!progress) return false;
    const std::string_view text = surrounding.text();
    if (text.size() < start.byte_offset + progress || text[start.byte_offset] != '`') return true;
    return progress == token.length && token.expected.bytes && token.length <= kMaxTokenBytes &&
           !token.expected.matchesEnd(text.substr(0, start.byte_offset + progress));
}

// A client can repeat the original field or the entire subscript up to (but not including) ']'.
bool repeatsSeparatorPrefix(const fcitx::InputContext *context, const CompositionState::LiteralToken &token) {
    if (token.next_acknowledgement || !hasCaret(context)) return false;
    const auto &start = *token.start;
    const auto &prefix = token.prefixes.back();
    const auto &surrounding = context->surroundingText();
    const std::string_view text = surrounding.text();
    const auto end = start.byte_offset + prefix.bytes;
    if (prefix.bytes > kMaxTokenBytes || surrounding.cursor() != start.cursor + prefix.bytes ||
        text.size() != end + start.following_bytes) return false;
    if (!end) return text.empty();
    return (!start.byte_offset || token.before.matchesEnd(text.substr(0, start.byte_offset))) &&
           (!prefix.bytes || prefix.matchesEnd(text.substr(0, end)));
}

bool leftSeparator(const fcitx::InputContext *context, CompositionState::LiteralToken &token) {
    using Syntax = CompositionState::LiteralToken::Syntax;
    if (token.length || !token.start || (!token.expected.bytes && token.syntax != Syntax::AfterReturn)) return false;
    const auto &surrounding = context->surroundingText();
    if (!context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) || !surrounding.isValid()) return false;
    if (repeatsSeparatorPrefix(context, token)) return false;
    const std::string_view text = surrounding.text();
    if (token.syntax == Syntax::AfterReturn) return true;
    // Verify the committed line at its character offset, never at a stale preedit byte offset.
    if (token.syntax == Syntax::AwaitingLineBreak) {
        const auto point = caretPosition(context, kMaxContextScanBytes, token.start->cursor);
        if (!point || !point->following_bytes || text[point->byte_offset] != '\n' ||
            !token.before.matchesEnd(text.substr(0, point->byte_offset))) return true;
        token.noteOrigin(context, {point->cursor + 1, point->byte_offset + 1, 0, true}, false);
        token.syntax = Syntax::AfterWildcard;
        if (surrounding.cursor() == token.start->cursor && text.size() == token.start->byte_offset) return false;
    }
    const auto &start = *token.start;
    if (start.starts_line && !start.following_bytes && token.syntax == Syntax::AfterWildcard &&
        hasCaret(context) && surrounding.cursor() == 1 && text == "*" && token.expected.matchesEnd(text)) {
        token.start = CaretPosition{};
        token.before = {};
        return false;
    }
    return !matchesContinuation(context, token);
}

bool oneKeyBehind(const fcitx::InputContext *context, const CompositionState::LiteralToken &token) {
    return token.start && token.length > 1 &&
           context->surroundingText().cursor() == token.start->cursor + token.length - 1;
}

bool acceptReply(const fcitx::InputContext *context, Interrupted &hint) {
    if (std::chrono::steady_clock::now() > hint.expires) return false;
    const std::string_view text = context->surroundingText().text();
    const auto &token = hint.token;
    if (hint.reply == Reply::Waiting) {
        // Firefox may briefly disable surrounding text. Check a single reply at
        // the next key, when the capability has been restored.
        hint.reply = Reply::Received;
        auto prefix = token;
        if (oneKeyBehind(context, token)) {
            // Accept a combined first reply only after reporting was suspended.
            // Require the exact final byte and a caret one position behind it.
            const bool suspended = token.pending_prefixes.front().bytes &&
                                   std::chrono::steady_clock::now() < token.pending_until;
            if (matchesContinuation(context, prefix)) hint.reply = Reply::Prefix;
            else if (suspended && matchesContinuation(context, prefix, true)) hint.reply = Reply::PendingCaret;
        }
        return true;
    }

    // Some clients report the last direct character before moving the caret.
    // Allow only that byte appended to the same prefix, then one position update.
    if (hint.reply == Reply::Received || !token.start || !hasCaret(context) ||
        text.size() != token.start->byte_offset + token.length || !token.expected.matchesEnd(text)) {
        return false;
    }
    if (context->surroundingText().cursor() == token.start->cursor + token.length) {
        hint.reply = Reply::Received;
        return true;
    }
    if (hint.reply != Reply::Prefix || !oneKeyBehind(context, token)) return false;
    hint.reply = Reply::PendingCaret;
    return true;
}

std::optional<Interrupted> splitAcknowledgement(const fcitx::InputContext *context, std::optional<Interrupted> hint) {
    if (!hint || hint->reply == Reply::Waiting || std::chrono::steady_clock::now() > hint->expires ||
        !matchesContinuation(context, hint->token, hint->reply == Reply::PendingCaret)) return std::nullopt;
    // Allow consecutive resets when both direct keys preceded the suspended commit's reply.
    const auto &token = hint->token;
    const bool twoPending = token.awaiting_first_direct_key && token.next_acknowledgement + 1 == token.length;
    if (!twoPending && !oneKeyBehind(context, token)) return std::nullopt;
    // Keep the original deadline and require progress on the next update.
    hint->reply = Reply::Waiting;
    return hint;
}

} // namespace

void CompositionState::LiteralToken::noteSyntax(std::string_view text) {
    if (inline_code || text.empty()) return;
    if (text.ends_with('[')) syntax = Syntax::Subscript;
    else if (syntax == Syntax::Plain && text.find_first_of("./\\") != std::string_view::npos) syntax = Syntax::Path;
}

void CompositionState::LiteralToken::noteInitialLetters(std::string_view text) {
    if (!before.bytes || text.empty() || text.size() > kTailLimit || leading_letters != text.size()) return;
    std::transform(text.begin(), text.end(), tail_classes.end() - text.size(), literalClass);
    tail_expires = std::chrono::steady_clock::now() + kContinuationTimeout;
}

void CompositionState::LiteralToken::suspendReporting() {
    if (!start || start->following_bytes || length < 2 || expected.bytes != length || prefixes.back().bytes ||
        next_acknowledgement != length || pending_prefixes.front().bytes) return;
    pending_prefixes.front() = expected;
    pending_until = std::chrono::steady_clock::now() + kContinuationTimeout;
}

void CompositionState::LiteralToken::appendByte(std::string_view text) {
    noteSyntax(text);
    std::shift_left(prefixes.begin(), prefixes.end(), 1);
    std::shift_left(tail_classes.begin(), tail_classes.end(), 1);
    prefixes.back() = expected;
    tail_classes.back() = literalClass(text.front());
    tail_expires = std::chrono::steady_clock::now() + kContinuationTimeout;
    if (expected.bytes) expected.append(text);
    if (leading_letters == length) leading_letters += literal::leadingLetters(text);
    ++length;
    const auto first = pending_prefixes.front().bytes;
    if (!first) return;
    if (length - first < pending_prefixes.size()) pending_prefixes[length - first] = expected;
    else if (length - first > pending_prefixes.size()) pending_prefixes = {};
}

void CompositionState::LiteralToken::removeByte() {
    --length;
    leading_letters = std::min(leading_letters, length);
    pending_prefixes = {};
    awaiting_first_direct_key = false;
    expected = prefixes.back();
    prefixes = {};
    tail_classes = {};
    next_acknowledgement = length + 1;
    if (colon > length) colon = 0;
}

std::string CompositionState::LiteralToken::pendingClasses(const fcitx::InputContext *context) const {
    if (!start || length > kMaxTokenBytes || !hasCaret(context) ||
        std::chrono::steady_clock::now() >= tail_expires) return {};
    const auto &surrounding = context->surroundingText();
    if (surrounding.cursor() < start->cursor) return {};
    const size_t offset = surrounding.cursor() - start->cursor;
    if (offset >= length || length - offset > kTailLimit) return {};
    const std::string_view document = surrounding.text();
    if (document.size() != start->byte_offset + offset + start->following_bytes) return {};
    const size_t index = kTailLimit - (length - offset);
    if (before.bytes && !before.matchesEnd(document.substr(0, start->byte_offset))) return {};
    if (!offset) {
        // Use an entirely unreported acronym only at its original, unchanged insertion point.
        if (!before.bytes || !tail_classes[index]) return {};
    } else {
        const auto &prefix = prefixes[index];
        if (offset + 1 < next_acknowledgement || prefix.bytes != offset ||
            !prefix.matchesEnd(document.substr(start->byte_offset, offset))) return {};
    }
    return {tail_classes.data() + index, length - offset};
}

bool CompositionState::LiteralToken::matchesEdit(std::string_view suffix, bool pendingCaret) const {
    const auto exact = [&](const EditFingerprint &edit) {
        return edit.bytes == suffix.size() && edit.matchesEnd(suffix);
    };
    if (suffix.empty()) return false;
    const size_t offset = suffix.size() - (pendingCaret ? 1 : 0);
    if (offset == length) return !pendingCaret && (!expected.bytes || exact(expected));
    // Require forward progress at the end of the document for a late single key.
    if (offset > length || !start || start->following_bytes) return false;
    if (offset + 1 == length && offset >= next_acknowledgement) {
        return exact(pendingCaret ? expected : prefixes.back());
    }
    if (pendingCaret || std::chrono::steady_clock::now() >= pending_until) return false;
    // Accept the first direct key even if two more keys have overtaken its reply.
    // Require one step of progress, its exact prefix and the original deadline.
    if (awaiting_first_direct_key && offset == next_acknowledgement && length - offset == 2) {
        return exact(prefixes[kTailLimit - 2]);
    }
    const auto first = pending_prefixes.front().bytes;
    if (!first || offset < first || offset - first >= pending_prefixes.size()) return false;
    return exact(pending_prefixes[offset - first]);
}

void CompositionState::LiteralToken::noteOrigin(const fcitx::InputContext *context, CaretPosition point, bool spacing) {
    const std::string_view document = context->surroundingText().text();
    before = EditFingerprint::trailing(document.substr(0, point.byte_offset));
    start = point;
    if (spacing) {
        before.append(" ");
        ++start->cursor;
        ++start->byte_offset;
    }

    // Classify the prefix identically for immediate and delayed client replies.
    auto previous = characterBeforeCursor(context, point);
    if (previous == ' ') {
        --point.byte_offset;
        previous = characterBeforeCursor(context, point);
    }
    if (isHanChar(previous)) prefix = Prefix::Han;
    else if (previous == '*') prefix = Prefix::Star;
    else prefix = Prefix::Other;
}

void CompositionState::LiteralToken::awaitAnchor() {
    start.reset();
    pending_until = std::chrono::steady_clock::now() + kContinuationTimeout;
}

bool CompositionState::LiteralToken::anchorAtCaret(const fcitx::InputContext *context) {
    auto caret = caretPosition(context);
    if (!caret || !length || (start && caret->following_bytes)) return false;
    const std::string_view document = context->surroundingText().text();
    const bool matches = caret->cursor >= length && caret->byte_offset >= length &&
                         expected.bytes == length && length <= kMaxTokenBytes &&
                         expected.matchesEnd(document.substr(0, caret->byte_offset));
    if (!matches) {
        // A coalesced reply can already show the whole span with the caret elsewhere.
        // Allow partial echoes briefly, without keeping the user in verbatim mode.
        if (!start && inline_code && (std::chrono::steady_clock::now() >= pending_until ||
            (caret->following_bytes && length <= kMaxTokenBytes && expected.matchesEnd(document)))) {
            *this = {};
        }
        return false;
    }
    caret->cursor -= length;
    caret->byte_offset -= length;
    caret->starts_line = false;
    noteOrigin(context, *caret, false);
    next_acknowledgement = length + 1;
    return true;
}

void CompositionState::LiteralToken::recordProgress(const fcitx::InputContext *context) {
    if (!start && inline_code) anchorAtCaret(context);
    if (!start || !hasCaret(context)) return;
    const auto cursor = context->surroundingText().cursor();
    if (cursor <= start->cursor) return;
    const auto offset = cursor - start->cursor;
    if (!length && offset < expected.bytes) return;
    // Never reconstruct a word when the caret returns after the client has acknowledged it.
    if (length && length <= kTailLimit) tail_classes[kTailLimit - length] = 0;
    if (pending_prefixes.front().bytes && offset >= pending_prefixes.front().bytes) pending_prefixes = {};
    if (length && !expected.bytes && offset == length) matchesContinuation(context, *this);
    next_acknowledgement = std::max(next_acknowledgement, std::min(length, offset) + 1);
    if (offset >= length) start->starts_line = false;
}

std::optional<CompositionState::InterruptedLiteral> ModernEngine::interruptedLiteral(fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    const auto *current = state(context);
    const auto &token = current->literal;
    if (event.type() != fcitx::EventType::InputContextReset ||
        !context->hasFocus() || isPrivateInput(context)) return std::nullopt;
    if (!token.start) return splitAcknowledgement(context, current->interrupted_literal);
    using Syntax = CompositionState::LiteralToken::Syntax;
    if (token.syntax == Syntax::AfterReturn || token.syntax == Syntax::AwaitingLineBreak) return std::nullopt;
    if (context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) && !hasCaret(context)) {
        return std::nullopt;
    }
    return CompositionState::InterruptedLiteral{token, std::chrono::steady_clock::now() + kContinuationTimeout,
                                                 current->punctuation};
}

void ModernEngine::noteSurroundingTextUpdate(fcitx::InputContext *context) {
    auto *current = state(context);
    current->cursor_hint = {};
    current->literal.awaiting_first_direct_key = false;
    current->observePairedEdit(context);
    auto &sent = current->pending_text;
    const bool command = current->subcommands.active() || sent.interrupted_command.active();
    // Firefox may send the commit while surrounding text is temporarily disabled.
    sent.deferred_command_reply = command && !current->hasComposition() && !isPrivateInput(context) &&
                                  !context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
    if (sent.deferred_command_reply) return;
    const bool acknowledged = sent.acknowledge(context) || (command && sent.repeatsCommit(context));
    if (!acknowledged && !sent.number_context.empty()) sent = {};
    if (acknowledged && current->hasComposition()) current->preedit_origin = sent.origin;
    if (!current->hasComposition()) {
        if (!acknowledged) current->subcommands = {};
        // An earlier Chinese commit can arrive before a space already passed to the client.
        const bool partial = acknowledged && sent.count > 0;
        current->unconfirmed_space = (partial && current->unconfirmed_space) || confirmsWordBeforeSpace(context, *current);
        current->unconfirmed_number = {};
        const auto &surrounding = context->surroundingText();
        if (surrounding.isValid() && surrounding.cursor() != surrounding.anchor()) current->clearChineseContext();
        if (auto &commit = current->inline_commit; !commit || !updateInlineCommit(context, *commit)) {
            commit.reset();
            // A repeated snapshot before the closing mark is not an edit to the word inside it.
            if (!acknowledged && !sent.pendingCloser(context)) sent = {};
        } else if (sent.count == 1) {
            // Firefox may switch from whole-document to line-local offsets.
            sent.origin = commit->origin;
            if (!commit->origin.cursor) sent.before = {};
            sent.after = {};
        }
    }
    confirmSpacedDigit(context, *current);
    auto &token = current->literal;
    if (token.syntax == CompositionState::LiteralToken::Syntax::AfterBacktick) {
        token.syntax = CompositionState::LiteralToken::Syntax::Plain;
        // Require the opening delimiter at the start of the reported line.
        // A Return key alone might simply have been consumed by a web form.
        if (const auto point = openingOnNewLine(context, token)) {
            beginLiteral(context, "`", point);
            token.inline_code = true;
        }
    }
    if (leftSeparator(context, token) || leftInlineCode(context, token)) token = {};
    else token.recordProgress(context);
    auto &hint = current->interrupted_literal;
    if (hint && !acceptReply(context, *hint)) hint.reset();
}

void ModernEngine::applyClientUpdates(fcitx::InputContext *context, CompositionState *current, bool shortcutModifier) {
    // A client may report the digit with the surrounding-text capability
    // temporarily disabled. Recheck at the next key once the caret is readable.
    if (current->spaced_digit && hasCaret(context)) confirmSpacedDigit(context, *current);
    if (auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->reply != Reply::Waiting && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        matchesContinuation(context, hint->token, hint->reply == Reply::PendingCaret)) {
        current->literal = hint->token;
        current->literal.start->starts_line = false;
        current->punctuation = hint->punctuation;
    }
}

} // namespace modernime
