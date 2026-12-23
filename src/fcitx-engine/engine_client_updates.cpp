#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "fcitx-engine/engine_literal.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <utility>

namespace modernime {
namespace {

using Interrupted = CompositionState::InterruptedLiteral;
using Reply = Interrupted::Reply;

constexpr size_t kMaxTokenBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);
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
    if (!state.unconfirmed_digit || !hasCaret(context)) return;
    const auto digit = *state.unconfirmed_digit;
    const auto &surrounding = context->surroundingText();
    if (!state.hasComposition() && surrounding.cursor() == digit.cursor) return;
    state.unconfirmed_digit.reset();
    if (!state.hasComposition() || surrounding.cursor() != digit.cursor + 2) return;

    // Rebase a new preedit only when the client acknowledges the exact space
    // and digit we just committed, at the same position and with the same tail.
    const auto point = caretPosition(context, kMaxContextScanBytes, digit.cursor);
    if (!point || point->following_bytes != digit.following_bytes + 2 ||
        !isHanChar(characterBeforeCursor(context, point))) return;
    const std::string_view text = surrounding.text();
    if (text[point->byte_offset] == ' ' && text[point->byte_offset + 1] == digit.digit) {
        state.preedit_origin = CompositionState::PreeditOrigin{surrounding.cursor(), text.size()};
    }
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
    const bool variable = suffix.starts_with('$');
    if (variable) suffix.remove_prefix(1);
    if (!variable && !InputClassifier::hasDeveloperStructure(suffix)) return false;
    if (!std::ranges::all_of(suffix, [&](char ch) { return literal::isTokenByte(ch, token.isUrl()); })) return false;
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
        if (token.pending_key && oneKeyBehind(context, token) && matchesContinuation(context, prefix)) {
            hint.reply = Reply::Prefix;
            hint.prefix_hash = std::hash<std::string_view>{}(text.substr(token.start->byte_offset));
        }
        return true;
    }

    // Some clients report the last direct character before moving the caret.
    // Allow only that byte appended to the same prefix, then one position update.
    if (hint.reply == Reply::Received || !token.start || !hasCaret(context) ||
        text.size() != token.start->byte_offset + token.length || text.back() != token.pending_key ||
        std::hash<std::string_view>{}(text.substr(token.start->byte_offset, token.length - 1)) != hint.prefix_hash) {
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
        !oneKeyBehind(context, hint->token) || !matchesContinuation(context, hint->token)) return std::nullopt;
    // Keep the original deadline and require the missing character on the next update.
    hint->reply = Reply::Waiting;
    return hint;
}

} // namespace

void CompositionState::LiteralToken::recordProgress(const fcitx::InputContext *context) {
    if (!start || !hasCaret(context)) return;
    const auto cursor = context->surroundingText().cursor();
    if (cursor <= start->cursor) return;
    const auto offset = cursor - start->cursor;
    next_acknowledgement = std::max(next_acknowledgement, std::min(length, offset) + 1);
    if (offset >= length) {
        start->starts_line = false;
        pending_key = 0;
    }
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
    if (!current->hasComposition()) {
        current->unconfirmed_space = false;
        const auto &surrounding = context->surroundingText();
        if (surrounding.isValid() && surrounding.cursor() != surrounding.anchor()) current->clearChineseContext();
        if (auto &commit = current->inline_commit; !commit || !updateInlineCommit(context, *commit)) {
            commit.reset();
            current->unconfirmed_chinese_bytes = 0;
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
    if (current->unconfirmed_digit && current->hasComposition() && hasCaret(context) &&
        context->surroundingText().cursor() != current->unconfirmed_digit->cursor) {
        confirmSpacedDigit(context, *current);
    }
    if (auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->reply != Reply::Waiting && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        matchesContinuation(context, hint->token, hint->reply == Reply::PendingCaret)) {
        current->literal = hint->token;
        current->literal.start->starts_line = false;
        current->punctuation = hint->punctuation;
    }
}

} // namespace modernime
