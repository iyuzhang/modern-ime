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

void confirmCommit(const fcitx::InputContext *context, CompositionState::LiteralToken &token) {
    if (!token.unconfirmed_commit || !token.start_cursor || !hasCaret(context)) return;
    if (context->surroundingText().cursor() >= *token.start_cursor + token.unconfirmed_commit) {
        token.unconfirmed_commit = 0;
        token.starts_line = false;
    }
}

bool matchesContinuation(const fcitx::InputContext *context, CompositionState::LiteralToken &token) {
    if (!token.start_cursor || !hasCaret(context)) return false;
    const auto &surrounding = context->surroundingText();
    // Rebase only a token typed immediately after a newline when the client
    // switches from reporting the previous line to reporting just this token.
    if (token.starts_line && surrounding.cursor() == token.length && surrounding.text().size() == token.length) {
        token.start_cursor = 0;
    }
    if (surrounding.cursor() <= *token.start_cursor) return false;
    const auto length = surrounding.cursor() - *token.start_cursor;
    // Allow just the first direct keystroke to overlap an unacknowledged
    // CommitString. Reject a move back into already confirmed text.
    const bool delayed = length != token.length;
    if (delayed && (length != token.unconfirmed_commit || token.length != length + 1)) return false;

    // Convert Fcitx character offsets to locate the ASCII suffix at the caret.
    const std::string_view text = surrounding.text();
    const auto end = static_cast<size_t>(fcitx::utf8::ncharByteLength(text.begin(), surrounding.cursor()));
    if (end < length || end > text.size() || (delayed && end != text.size())) return false;
    auto suffix = text.substr(end - length, length);
    if (token.colon && suffix[std::min(token.colon, length) - 1] != ':') return false;
    if (token.isUrl() && suffix.substr(token.colon, 2) != "//") return false;
    const bool variable = suffix.starts_with('$');
    if (variable) suffix.remove_prefix(1);
    return (variable || InputClassifier::hasDeveloperStructure(suffix)) &&
           std::ranges::all_of(suffix, [&](char ch) { return isTokenByte(ch, token.isUrl()); });
}

} // namespace

void ModernEngine::beginLiteral(fcitx::InputContext *context, std::string_view text) {
    // Anchor the token before committing. A client may report several edits at once,
    // and the optional space between Chinese and ASCII belongs outside the token.
    auto &token = state(context)->literal;
    token = {};
    const size_t spacing = text.starts_with(' ') ? 1 : 0;
    token.length = text.size() - spacing;
    token.colon = text.ends_with(':') ? token.length : 0;
    if (hasCaret(context)) {
        const auto &surrounding = context->surroundingText();
        token.start_cursor = surrounding.cursor() + spacing;
        token.starts_line = surrounding.text().ends_with('\n') && characterBeforeCursor(context) == '\n';
    }
}

std::optional<CompositionState::InterruptedLiteral> ModernEngine::interruptedLiteral(fcitx::InputContextEvent &event) {
    auto *context = event.inputContext();
    const auto &token = state(context)->literal;
    if (event.type() != fcitx::EventType::InputContextReset || !token.start_cursor ||
        !context->hasFocus() || isPrivateInput(context)) return std::nullopt;
    if (context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText) && !hasCaret(context)) {
        return std::nullopt;
    }
    return CompositionState::InterruptedLiteral{token, std::chrono::steady_clock::now() + kContinuationTimeout};
}

void ModernEngine::noteSurroundingTextUpdate(fcitx::InputContext *context) {
    auto *current = state(context);
    confirmCommit(context, current->literal);
    auto &hint = current->interrupted_literal;
    if (!hint) return;
    // Wait until the next key to read the text, as Firefox may briefly disable
    // surrounding text while reporting it. Reject late replies or additional edits.
    if (hint->received_update || std::chrono::steady_clock::now() > hint->expires) hint.reset();
    else hint->received_update = true;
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
            beginLiteral(context, text);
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

    if (auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->received_update && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        matchesContinuation(context, hint->token)) {
        token = hint->token;
        token.unconfirmed_commit = 0;
        token.starts_line = false;
    }
    if (!token.length) return false;

    if (!token.start_cursor && hasCaret(context) && context->surroundingText().cursor() >= token.length) {
        token.start_cursor = context->surroundingText().cursor() - token.length;
    }

    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    const bool url = token.isUrl() || context->capabilityFlags().test(fcitx::CapabilityFlag::Url);
    if (!shortcutModifier && text.size() == 1 && isTokenByte(text.front(), url)) {
        confirmCommit(context, token);
        if (token.unconfirmed_commit && (token.length != token.unconfirmed_commit || !hasCaret(context))) {
            token.unconfirmed_commit = 0;
        }
        // Recognize :// across direct key events without storing the address.
        if (!url && text.front() != '/') token.colon = text.front() == ':' ? token.length + 1 : 0;
        ++token.length;
        current->last_commit_was_ascii_word = key.isLAZ() || key.isUAZ();
        current->last_commit_was_digit = key.digitSelection() >= 0;
        return true;
    }
    if (!shortcutModifier && key.check(FcitxKey_BackSpace) && token.length > 1) {
        --token.length;
        token.unconfirmed_commit = 0;
        if (token.colon > token.length) token.colon = 0;
        return true;
    }

    // Let the client handle the delimiter or shortcut and start the next token afresh.
    token = {};
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    return true;
}

} // namespace modernime
