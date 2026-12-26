#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <chrono>
#include <utility>

namespace modernime {
namespace {

using Reply = CompositionState::PairedEdit::Reply;
constexpr auto kPairTimeout = std::chrono::milliseconds(500);
constexpr unsigned kMaxPendingDigits = 6;

// Reject a stale pair when a client reports a mouse move without a reset.
bool insideMark(const fcitx::InputContext *context, char closer) {
    const auto &surrounding = context->surroundingText();
    if (!context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) || !surrounding.isValid()) return true;
    if (surrounding.cursor() != surrounding.anchor()) return false;
    const auto point = caretPosition(context);
    if (!point || surrounding.text().empty()) return true;
    const auto start = point->byte_offset > kMaxContextScanBytes ? point->byte_offset - kMaxContextScanBytes : 0;
    auto before = std::string_view(surrounding.text()).substr(start, point->byte_offset - start);
    const std::string_view left = closer == '>' ? "《" : "【";
    const std::string_view right = closer == '>' ? "》" : "】";
    size_t nested = 0;
    while (!before.empty() && before.back() != '\n' && before.back() != '\r') {
        if (before.ends_with(left)) {
            if (nested == 0) return true;
            --nested;
        } else if (before.ends_with(right)) {
            ++nested;
        }
        before.remove_suffix(1);
    }
    return false;
}

} // namespace

bool CompositionState::PairedEdit::matchesText(const fcitx::InputContext *context) const {
    const auto &surrounding = context->surroundingText();
    const std::string_view document = surrounding.text();
    if (document.size() != origin.byte_offset + inserted.bytes || surrounding.cursor() > end_cursor) return false;
    const auto start = caretPosition(context, kMaxContextScanBytes, origin.cursor);
    return start && start->byte_offset == origin.byte_offset &&
           (!before.bytes || before.matchesEnd(document.substr(0, origin.byte_offset))) &&
           inserted.matchesEnd(document);
}

bool CompositionState::PairedEdit::complete(const fcitx::InputContext *context) const {
    if (!hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    if (surrounding.cursor() == end_cursor) return matchesText(context);
    // Accept a line-local reply only at a known newline and only for the entire new line.
    return origin.starts_line && surrounding.cursor() == end_cursor - origin.cursor &&
           surrounding.text().size() == inserted.bytes && inserted.matchesEnd(surrounding.text());
}

bool CompositionState::PairedEdit::atOrigin(const fcitx::InputContext *context) const {
    const auto point = caretPosition(context);
    return point && !point->following_bytes && point->byte_offset == origin.byte_offset &&
           point->cursor == origin.cursor && (!before.bytes || before.matchesEnd(context->surroundingText().text()));
}

void CompositionState::trackPairedEdit(const fcitx::InputContext *context, std::optional<CaretPosition> point,
                                       std::string_view text) {
    auto prior = std::exchange(paired_edit, std::nullopt);
    if (text.empty() || text.size() > kMaxContextScanBytes || !allowsProseHints(context)) return;
    if (!point) {
        // Verify consecutive delimiters together when the client has not echoed either one.
        if (prior && !prior->before_closer && !context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
            prior->inserted.bytes + text.size() <= kMaxContextScanBytes) {
            prior->inserted.append(text);
            prior->end_cursor += fcitx::utf8::length(text);
            prior->accepts_digits = text.back() == '(' || text.back() == ',';
            prior->reply = Reply::Waiting;
            paired_edit = prior;
        }
        return;
    }
    const std::string_view document = context->surroundingText().text();
    if (point->following_bytes) {
        // Allow an adjacent quote when the client already shows the opening parenthesis
        // but has not moved its caret yet. Never infer a position inside unrelated text.
        if (!prior || prior->reply != Reply::PendingCaret || !prior->matchesText(context)) return;
        point = CaretPosition{prior->end_cursor, document.size(), 0, false};
    }
    auto &edit = paired_edit.emplace();
    edit.origin = *point;
    edit.before_closer = !punctuation.hasOpenPair();
    edit.end_cursor = point->cursor + fcitx::utf8::length(text);
    edit.before = EditFingerprint::trailing(document.substr(0, point->byte_offset));
    edit.inserted.append(text);
    edit.accepts_digits = text.back() == '(' || text.back() == ',';
    edit.expires = std::chrono::steady_clock::now() + kPairTimeout;
}

std::optional<CompositionState::PairedEdit> CompositionState::interruptedPair() const {
    if (!paired_edit || paired_edit->interrupted || paired_edit->reply == Reply::Confirmed ||
        !punctuation.hasOpenPair() || std::chrono::steady_clock::now() >= paired_edit->expires) return std::nullopt;
    auto edit = paired_edit;
    edit->interrupted = punctuation;
    return edit;
}

void CompositionState::observePairedEdit(const fcitx::InputContext *context) {
    if (!paired_edit) return;
    const auto &surrounding = context->surroundingText();
    auto &edit = *paired_edit;
    if (std::chrono::steady_clock::now() >= edit.expires || !allowsProseHints(context) ||
        (surrounding.isValid() && surrounding.cursor() != surrounding.anchor())) {
        paired_edit.reset();
    } else if (!context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) {
        // Defer verification until the client re-enables surrounding text.
        edit.reply = Reply::Deferred;
    } else if (edit.complete(context)) {
        edit.reply = Reply::Confirmed;
    } else if (edit.reply != Reply::Confirmed && edit.matchesText(context)) {
        edit.reply = Reply::PendingCaret;
    } else if (edit.interrupted || edit.reply == Reply::Confirmed) {
        paired_edit.reset();
    }
}

void CompositionState::checkPairedEdit(const fcitx::InputContext *context, const fcitx::Key &key, bool shortcut) {
    if (key.sym() == FcitxKey_greater || key.sym() == FcitxKey_bracketright) {
        const auto ch = static_cast<char>(key.sym());
        if (punctuation.closesChineseMark(ch) && !pending_text.awaitingReply(context) && !insideMark(context, ch)) {
            resetPairs();
        }
    }
    if (!paired_edit) return;
    auto &edit = *paired_edit;
    if (!shortcut && allowsProseHints(context) && std::chrono::steady_clock::now() < edit.expires) {
        if (edit.interrupted) {
            const bool confirmed = (edit.reply == Reply::Confirmed || edit.reply == Reply::Deferred) &&
                                   edit.complete(context);
            // Firefox can restore reporting before echoing the numeric argument.
            const bool pending = edit.reply == Reply::Waiting && edit.digits && key.check(FcitxKey_parenright) &&
                                 edit.atOrigin(context);
            if (confirmed || pending) punctuation = *edit.interrupted;
        } else if (edit.accepts_digits && edit.digits < kMaxPendingDigits &&
                   !context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) &&
                   key.sym() >= FcitxKey_0 && key.sym() <= FcitxKey_9) {
            edit.inserted.append(fcitx::Key::keySymToUTF8(key.sym()));
            ++edit.digits;
            ++edit.end_cursor;
            edit.reply = Reply::Waiting;
            return;
        } else if (key.check(FcitxKey_quotedbl) || key.check(FcitxKey_apostrophe) ||
                   key.check(FcitxKey_comma) || key.check(FcitxKey_parenleft)) {
            return;
        }
    }
    paired_edit.reset();
}

} // namespace modernime
