#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <QHashFunctions>

#include <algorithm>
#include <chrono>
#include <utility>

namespace modernime {
namespace {

constexpr size_t kMaxEndingBytes = 16;
constexpr auto kReplyTimeout = std::chrono::milliseconds(500);
constexpr auto kInlineReplacement = std::chrono::milliseconds(90);

} // namespace

void ModernEngine::watchCursor(fcitx::InputContext *context, CompositionState::CursorHint::Ending ending) {
    using fcitx::CapabilityFlag;
    const auto flags = context->capabilityFlags();
    if (!config_.insert_spacing && ending != CompositionState::CursorHint::Ending::Digit) return;
    if (flags.test(CapabilityFlag::SurroundingText) ||
        !flags.test(CapabilityFlag::Preedit) || !allowsProseHints(context) ||
        context->surroundingText().isValid() || !context->hasFocus()) return;
    const auto &rect = context->cursorRect();
    if (rect.height() <= 0 || rect.width() < 0 || rect.width() > 1) return;
    auto *current = state(context);
    if (!current->voice_session_id.empty() || inputFeatures(context, current).terminal) return;
    current->cursor_hint = {ending, {}, rect.left(), rect.top(), rect.height(), std::chrono::steady_clock::now()};
}

void CompositionState::CursorHint::observe(const fcitx::InputContext *context) {
    if (pending == Ending::None) return;
    const auto &rect = context->cursorRect();
    const auto movement = static_cast<long long>(rect.left()) - left;
    if (rect.top() != top || rect.height() != height || rect.width() < 0 || rect.width() > 1) {
        *this = {};
        return;
    }
    const bool step = movement > 0 && movement <= height;
    if (!started_word && motion == Motion::None) {
        if (!movement || (pending != Ending::Han && !step)) *this = {};
        else motion = step ? Motion::Advance : Motion::Confirmed;
        return;
    }

    // A client may paint the last Pinyin letter and then replace it with shorter Han text,
    // even after the next word starts. A forward step alone could be that new word.
    if (pending != Ending::Han || std::chrono::steady_clock::now() >= committed_at + kInlineReplacement) {
        *this = {};
    } else if (motion == Motion::None && step) {
        motion = Motion::Advance;
    } else if (motion != Motion::Confirmed && movement >= -2LL * height &&
               (movement < 0 || (!movement && motion == Motion::Advance))) {
        if (started_word) {
            pending = Ending::None;
            before = Ending::Han;
        } else {
            motion = Motion::Confirmed;
        }
    } else {
        *this = {};
    }
}

void CompositionState::CursorHint::beginKey(bool composing, bool letter) {
    if (composing) {
        if (!letter) pending = Ending::None;
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    before = motion != Motion::None && !started_word && now < committed_at + kReplyTimeout ? pending : Ending::None;
    if (letter && pending == Ending::Han && !started_word && motion == Motion::None &&
        now < committed_at + kInlineReplacement) {
        started_word = true;
    } else {
        pending = Ending::None;
    }
}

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

bool CompositionState::PendingText::atOrigin(const fcitx::InputContext *context) const {
    if (std::chrono::steady_clock::now() >= expires || !hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    return surrounding.cursor() == origin.cursor && surrounding.text().size() == origin.document_bytes;
}

bool CompositionState::PendingText::pendingHan(const fcitx::InputContext *context) const {
    return !han_spacing_suspended && std::chrono::steady_clock::now() < han_spacing_until &&
           allowsProseHints(context) && awaitingReply(context);
}

bool CompositionState::PendingText::pendingCloser(const fcitx::InputContext *context) const {
    // Some clients only refresh the word inside a closed pair at the next key.
    // Match both sides of the caret even if the user paused between keystrokes.
    if (!count || ending != Ending::ChineseCloser || !allowsProseHints(context)) return false;
    const auto point = caretPosition(context);
    if (!point || point->cursor != origin.cursor) return false;
    const std::string_view text = context->surroundingText().text();
    return text.size() == origin.document_bytes && before.matchesEnd(text.substr(0, point->byte_offset)) &&
           (!point->following_bytes || after.matchesEnd(text.substr(point->byte_offset, after.bytes)));
}

std::string_view CompositionState::PendingText::pendingNumber(const fcitx::InputContext *context) const {
    if (number_context.empty() || !awaitingReply(context)) return {};
    return number_context;
}

void CompositionState::PendingText::append(const fcitx::InputContext *context, std::string_view text, Ending tail) {
    if (tail != Ending::Number) number_context.clear();
    ending = tail;
    const auto now = std::chrono::steady_clock::now();
    expires = now + kReplyTimeout;
    // A second word can already be queued when the client receives the first commit.
    han_spacing_suspended = false;
    han_spacing_until = tail == Ending::Han && allowsProseHints(context) && hasCaret(context)
                            ? now + kInlineReplacement : std::chrono::steady_clock::time_point{};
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

bool CompositionState::PendingText::repeatsCommit(const fcitx::InputContext *context) const {
    if (count || !before.bytes) return false;
    const auto point = caretPosition(context);
    if (!point || point->cursor != origin.cursor) return false;
    const std::string_view document = context->surroundingText().text();
    return document.size() == origin.document_bytes && before.matchesEnd(document.substr(0, point->byte_offset));
}

bool CompositionState::PendingText::acknowledge(const fcitx::InputContext *context) {
    // Keep the original window only if the reply confirms a strict prefix of our edits.
    const auto deadline = std::exchange(han_spacing_until, {});
    han_spacing_suspended = false;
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
    if (count) han_spacing_until = deadline;
    else number_context.clear();
    origin = {surrounding.cursor(), document.size()};
    before = EditFingerprint::trailing(document.substr(0, point->byte_offset + added));
    return true;
}

} // namespace modernime
