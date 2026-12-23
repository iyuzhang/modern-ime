#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "fcitx-engine/engine_literal.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <QHashFunctions>

#include <algorithm>
#include <chrono>
#include <utility>

namespace modernime {
namespace {

using Interrupted = CompositionState::InterruptedLiteral;
using Reply = Interrupted::Reply;

constexpr size_t kMaxEndingBytes = 16;
constexpr size_t kMaxTokenBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);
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
    if (text.size() != start.byte_offset + reported + start.following_bytes) return false;
    auto suffix = text.substr(start.byte_offset, reported);
    if (!token.length) return length == 1 && literal::isPairEdit(suffix.front());

    // Firefox can be one key behind throughout a burst on a long line.
    // Require forward progress at the end of the document on each delayed reply.
    if (length != token.length &&
        (length < token.next_acknowledgement || token.length != length + 1 || start.following_bytes)) {
        return false;
    }

    if (token.colon && suffix[std::min(token.colon, length) - 1] != ':') return false;
    if (token.isUrl()) {
        const auto slashes = reported == token.colon + 1 ? "/" : "//";
        if (suffix.substr(token.colon, 2) != slashes) return false;
    }
    const auto &expected = reported == token.length ? token.expected : token.previous;
    if (expected.bytes) {
        if (expected.bytes != reported || !expected.matchesEnd(suffix)) return false;
    } else if (reported != token.length) {
        return false;
    }
    const bool variable = suffix.starts_with('$');
    if (variable) suffix.remove_prefix(1);
    if (!variable && !InputClassifier::hasDeveloperStructure(suffix)) return false;
    if (!std::ranges::all_of(suffix, [&](char ch) { return literal::isTokenByte(ch, token.isUrl()); })) return false;
    // Consecutive backspaces can remove both known endings. Once the client
    // has confirmed the corrected token, track further edits from that reply.
    if (!token.expected.bytes) token.expected.append(text.substr(start.byte_offset, reported));
    token.next_acknowledgement = length + 1;
    return true;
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
        if (oneKeyBehind(context, token) && matchesContinuation(context, prefix)) hint.reply = Reply::Prefix;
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
        !oneKeyBehind(context, hint->token) ||
        !matchesContinuation(context, hint->token, hint->reply == Reply::PendingCaret)) return std::nullopt;
    // Keep the original deadline and require the missing character on the next update.
    hint->reply = Reply::Waiting;
    return hint;
}

} // namespace

CompositionState::EditFingerprint CompositionState::EditFingerprint::trailing(std::string_view text) {
    EditFingerprint ending;
    ending.append(text.substr(text.size() - std::min(text.size(), kMaxEndingBytes)));
    return ending;
}

void CompositionState::EditFingerprint::append(std::string_view text) {
    value = qHashRange(text.begin(), text.end(), value);
    bytes += text.size();
}

bool CompositionState::EditFingerprint::matchesEnd(std::string_view text) const {
    if (!bytes || text.size() < bytes) return false;
    const auto suffix = text.substr(text.size() - bytes);
    return value == qHashRange(suffix.begin(), suffix.end());
}

void CompositionState::PendingText::append(const fcitx::InputContext *context, std::string_view text) {
    if (text.empty() || text.size() > kMaxContextScanBytes || isPrivateInput(context)) {
        count = 0;
        return;
    }
    if (count == edits.size()) count = 0;
    if (!count) {
        // A client that first reports its text after a commit must match the whole field.
        origin = {};
        before = {};
        after = {};
        if (const auto point = caretPosition(context)) {
            const std::string_view document = context->surroundingText().text();
            origin = {point->cursor, document.size()};
            before = EditFingerprint::trailing(document.substr(0, point->byte_offset));
            after.append(document.substr(point->byte_offset, kMaxEndingBytes));
        }
    }
    auto &edit = edits[count++];
    edit = {};
    edit.append(text);
}

bool CompositionState::PendingText::acknowledge(const fcitx::InputContext *context) {
    if (!count || !hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    const std::string_view document = surrounding.text();
    if (document.size() <= origin.document_bytes) return false;
    const auto added = document.size() - origin.document_bytes;
    if (added > kMaxContextScanBytes) return false;
    const auto point = caretPosition(context, kMaxContextScanBytes, origin.cursor);
    if (!point || added > point->following_bytes ||
        (before.bytes && !before.matchesEnd(document.substr(0, point->byte_offset))) ||
        (after.bytes && !after.matchesEnd(document.substr(point->byte_offset + added, after.bytes)))) return false;

    // Match whole commits, whether the editor reports one or several at once.
    auto pending = document.substr(point->byte_offset, added);
    const auto length = fcitx::utf8::lengthValidated(pending);
    if (length == fcitx::utf8::INVALID_LENGTH || origin.cursor + length != surrounding.cursor()) return false;
    size_t consumed = 0;
    while (!pending.empty()) {
        if (consumed == count) return false;
        const auto &edit = edits[consumed++];
        if (edit.bytes > pending.size() || !edit.matchesEnd(pending.substr(0, edit.bytes))) return false;
        pending.remove_prefix(edit.bytes);
    }
    std::move(edits.begin() + consumed, edits.begin() + count, edits.begin());
    count -= consumed;
    origin = {surrounding.cursor(), document.size()};
    before = EditFingerprint::trailing(document.substr(0, point->byte_offset + added));
    return true;
}

void CompositionState::LiteralToken::recordProgress(const fcitx::InputContext *context) {
    if (!start || !hasCaret(context)) return;
    const auto cursor = context->surroundingText().cursor();
    if (cursor <= start->cursor) return;
    const auto offset = cursor - start->cursor;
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
    if (context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) && !hasCaret(context)) {
        return std::nullopt;
    }
    return CompositionState::InterruptedLiteral{token, std::chrono::steady_clock::now() + kContinuationTimeout,
                                                 current->punctuation};
}

void ModernEngine::noteSurroundingTextUpdate(fcitx::InputContext *context) {
    auto *current = state(context);
    const bool acknowledged = current->pending_text.acknowledge(context);
    if (acknowledged && current->hasComposition()) current->preedit_origin = current->pending_text.origin;
    if (!current->hasComposition()) {
        // An earlier Chinese commit can arrive before a space already passed to the client.
        current->unconfirmed_space = confirmsWordBeforeSpace(context, *current);
        current->unconfirmed_number = {};
        const auto &surrounding = context->surroundingText();
        if (surrounding.isValid() && surrounding.cursor() != surrounding.anchor()) current->clearChineseContext();
        if (auto &commit = current->inline_commit; !commit || !updateInlineCommit(context, *commit)) {
            commit.reset();
            if (!acknowledged) current->pending_text = {};
        } else if (current->pending_text.count == 1) {
            // Firefox may switch from whole-document to line-local offsets.
            current->pending_text.origin = commit->origin;
            if (!commit->origin.cursor) current->pending_text.before = {};
            current->pending_text.after = {};
        }
    }
    confirmSpacedDigit(context, *current);
    current->literal.recordProgress(context);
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
