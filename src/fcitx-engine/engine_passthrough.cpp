#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <chrono>
#include <utility>

namespace modernime {
namespace {

constexpr size_t kMaxSurroundingBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);

bool hasCaret(const fcitx::InputContext *context) {
    if (!context->hasFocus() || isPrivateInput(context) ||
        !context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) return false;
    const auto &surrounding = context->surroundingText();
    return surrounding.isValid() && surrounding.cursor() == surrounding.anchor() &&
           surrounding.text().size() <= kMaxSurroundingBytes;
}

bool matchesContinuation(const fcitx::InputContext *context, const CompositionState::InterruptedLiteral &hint) {
    if (std::chrono::steady_clock::now() > hint.expires || !hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    if (surrounding.cursor() != hint.expected_cursor || surrounding.cursor() < hint.length) return false;

    // Fcitx uses character offsets. Only inspect the ASCII suffix adjacent to the caret.
    const std::string_view text = surrounding.text();
    const auto end = static_cast<size_t>(fcitx::utf8::ncharByteLength(text.begin(), surrounding.cursor()));
    if (end < hint.length || end > text.size()) return false;
    const auto token = text.substr(end - hint.length, hint.length);
    return InputClassifier::looksLikeLatinOrNumber(token) && InputClassifier::hasDeveloperStructure(token);
}

bool isPassthroughKey(const fcitx::Key &key) {
    if (key.isLAZ() || key.isUAZ() || key.digitSelection() >= 0) return true;
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    return text.size() == 1 && std::string_view("._-/@:+#>\\").find(text.front()) != std::string_view::npos;
}

} // namespace

std::optional<CompositionState::InterruptedLiteral> ModernEngine::interruptedLiteral(fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    const auto *current = state(context);
    if (event.type() != fcitx::EventType::InputContextReset || !current->literal_passthrough ||
        current->passthrough_length == 0 || !hasCaret(context)) return std::nullopt;

    // Firefox resets GTK after the first directly typed character, then reports its new caret.
    // Retain only offsets for one keystroke, never the document or the typed token.
    return CompositionState::InterruptedLiteral{current->passthrough_length,
                                                 context->surroundingText().cursor() + 1,
                                                 std::chrono::steady_clock::now() + kContinuationTimeout};
}

void ModernEngine::confirmLiteralContinuation(fcitx::InputContext *context) {
    auto &hint = state(context)->interrupted_literal;
    if (!hint) return;
    // Time the client's acknowledgement, not the user's next keystroke.
    // A second change before typing indicates another edit or a cursor move.
    if (hint->confirmed || !matchesContinuation(context, *hint)) hint.reset();
    else hint->confirmed = true;
}

bool ModernEngine::handleLiteralPassthrough(fcitx::InputContext *context, const fcitx::KeyEvent &event,
                                             bool shortcutModifier) {
    auto *current = state(context);
    const auto key = event.key();
    if (key.isModifier()) return current->literal_passthrough;

    if (const auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->confirmed && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        hasCaret(context) && context->surroundingText().cursor() == hint->expected_cursor) {
        current->literal_passthrough = true;
        current->passthrough_length = hint->length;
    }
    if (!current->literal_passthrough) return false;

    if (!shortcutModifier && isPassthroughKey(key)) {
        ++current->passthrough_length;
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        return true;
    }
    if (!shortcutModifier && key.check(FcitxKey_BackSpace) && current->passthrough_length > 1) {
        --current->passthrough_length;
        return true;
    }

    // Let the client handle the delimiter or shortcut and start the next token afresh.
    current->literal_passthrough = false;
    current->passthrough_length = 0;
    current->literal_prefix = false;
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    return true;
}

} // namespace modernime
