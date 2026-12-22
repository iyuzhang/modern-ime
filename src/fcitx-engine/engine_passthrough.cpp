#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <utility>

namespace modernime {
namespace {

constexpr size_t kMaxSurroundingBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);
constexpr std::string_view kCodeSymbols = "._-/@:+#>=\\";
constexpr std::string_view kUrlSymbols = "?&=%~!$'()*,;[]";

bool isTokenByte(char ch, bool url) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
           kCodeSymbols.find(ch) != std::string_view::npos ||
           (url && kUrlSymbols.find(ch) != std::string_view::npos);
}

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
    const auto length = hint.token.length;
    if (surrounding.cursor() != hint.expected_cursor || surrounding.cursor() < length) return false;

    // Fcitx uses character offsets. Only inspect the ASCII suffix adjacent to the caret.
    const std::string_view text = surrounding.text();
    const auto end = static_cast<size_t>(fcitx::utf8::ncharByteLength(text.begin(), surrounding.cursor()));
    if (end < length || end > text.size()) return false;
    auto token = text.substr(end - length, length);
    const bool variable = token.starts_with('$');
    if (variable) token.remove_prefix(1);
    return (variable || InputClassifier::hasDeveloperStructure(token)) &&
           std::ranges::all_of(token, [&](char ch) { return isTokenByte(ch, hint.token.isUrl()); });
}

} // namespace

std::optional<CompositionState::InterruptedLiteral> ModernEngine::interruptedLiteral(fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    const auto *current = state(context);
    if (event.type() != fcitx::EventType::InputContextReset ||
        current->literal.length == 0 || !hasCaret(context)) return std::nullopt;

    // GTK can reset on a direct insertion or deletion before reporting the new caret.
    // Retain only offsets and token structure, never document content.
    const auto cursor = context->surroundingText().cursor();
    if (current->literal.erased && cursor == 0) return std::nullopt;
    return CompositionState::InterruptedLiteral{current->literal,
                                                 current->literal.erased ? cursor - 1 : cursor + 1,
                                                 std::chrono::steady_clock::now() + kContinuationTimeout};
}

void ModernEngine::confirmLiteralContinuation(fcitx::InputContext *context) {
    auto &hint = state(context)->interrupted_literal;
    if (!hint) return;
    // Bound the client's response time independently of the user's typing speed.
    // A second change before typing indicates another edit or a cursor move.
    if (hint->confirmed || !matchesContinuation(context, *hint)) hint.reset();
    else hint->confirmed = true;
}

void ModernEngine::handleStandaloneKey(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    auto *current = state(context);
    const auto key = event.key();
    if (key.digitSelection() >= 0) {
        // Keep decimal punctuation without forcing code mode in text such as "3个".
        current->last_commit_was_digit = true;
        current->last_commit_was_ascii_word = false;
        return;
    }
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()))) {
        const char ch = text.front();
        const bool automatic = effectiveInputMode(current) == InputMode::Auto;
        const auto previous = characterBeforeCursor(context);
        const bool prefix = automatic && !isHanChar(previous) &&
                            std::string_view("/-@$").find(ch) != std::string_view::npos;
        // Allow ./ and ~/ at a word boundary without changing punctuation after Chinese.
        const bool pathStart = automatic && (ch == '.' || ch == '~') &&
                               effectivePunctuationMode(current) == PunctuationMode::Smart &&
                               !current->last_commit_was_digit && !isPrivateInput(context) &&
                               (previous == ' ' || previous == '\n' || previous == '\t' ||
                                (previous == fcitx::utf8::INVALID_CHAR && current->recent_chinese_words.empty()));
        if (!prefix && !pathStart && handlePunctuationKey(context, event, nullptr)) return;
        if (prefix || pathStart || (automatic && current->last_commit_was_ascii_word &&
                       kCodeSymbols.find(ch) != std::string_view::npos)) {
            current->literal = {1, ch == ':' ? 1U : 0U};
        }
    }
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
}

bool ModernEngine::handleLiteralPassthrough(fcitx::InputContext *context, const fcitx::KeyEvent &event,
                                             bool shortcutModifier) {
    auto *current = state(context);
    const auto key = event.key();
    auto &token = current->literal;
    if (key.isModifier()) return token.length != 0;

    if (const auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->confirmed && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        hasCaret(context) && context->surroundingText().cursor() == hint->expected_cursor) {
        token = hint->token;
    }
    if (!token.length) return false;

    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    const bool url = token.isUrl() || context->capabilityFlags().test(fcitx::CapabilityFlag::Url);
    if (!shortcutModifier && text.size() == 1 && isTokenByte(text.front(), url)) {
        // Recognize :// across direct key events without storing the address.
        if (!url && text.front() != '/') token.colon = text.front() == ':' ? token.length + 1 : 0;
        ++token.length;
        token.erased = false;
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        return true;
    }
    if (!shortcutModifier && key.check(FcitxKey_BackSpace) && token.length > 1) {
        --token.length;
        if (token.colon > token.length) token.colon = 0;
        token.erased = true;
        return true;
    }

    // Let the client handle the delimiter or shortcut and start the next token afresh.
    token = {};
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    return true;
}

} // namespace modernime
