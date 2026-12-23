#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <QHashFunctions>

#include <algorithm>
#include <chrono>

namespace modernime {
namespace {

constexpr size_t kMaxEndingBytes = 16;
constexpr auto kReplyTimeout = std::chrono::milliseconds(500);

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

bool CompositionState::PendingText::awaitingReply(const fcitx::InputContext *context) const {
    if (!count || std::chrono::steady_clock::now() >= expires || !hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    return surrounding.cursor() == origin.cursor && surrounding.text().size() == origin.document_bytes;
}

std::string_view CompositionState::PendingText::pendingNumber(const fcitx::InputContext *context) const {
    if (number_context.empty() || !awaitingReply(context)) return {};
    return number_context;
}

void CompositionState::PendingText::append(const fcitx::InputContext *context, std::string_view text, Ending tail) {
    if (tail != Ending::Number && tail != Ending::ForwardedNumber) number_context.clear();
    ending = tail;
    expires = std::chrono::steady_clock::now() + kReplyTimeout;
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
    if (!count) number_context.clear();
    origin = {surrounding.cursor(), document.size()};
    before = EditFingerprint::trailing(document.substr(0, point->byte_offset + added));
    return true;
}

} // namespace modernime
