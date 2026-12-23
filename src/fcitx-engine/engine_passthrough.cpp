#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"

#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <functional>
#include <utility>

namespace modernime {
namespace {

using Interrupted = CompositionState::InterruptedLiteral;
using Reply = Interrupted::Reply;

constexpr size_t kMaxTokenBytes = 16 * 1024;
constexpr auto kContinuationTimeout = std::chrono::milliseconds(500);
constexpr std::string_view kCodeSymbols = "._-/@:+#>=\\";
constexpr std::string_view kUrlSymbols = "?&=%~!$'()*,;[]";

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

std::optional<CompositionState::SpacedDigit> spacedDigit(const fcitx::InputContext *context,
                                                        const CompositionState &state, char digit) {
    using fcitx::CapabilityFlag;
    static constexpr fcitx::CapabilityFlags restricted{
        CapabilityFlag::Terminal, CapabilityFlag::Email, CapabilityFlag::Url, CapabilityFlag::Digit,
        CapabilityFlag::Number, CapabilityFlag::Dialable, CapabilityFlag::PasswordOrSensitive,
    };
    if (context->capabilityFlags().testAny(restricted) || !hasCaret(context)) return std::nullopt;
    // Use the confirmed Chinese candidate when the client still reports its
    // preedit at the new caret, until the next key acknowledges the commit.
    if (state.hasInlineEcho()) {
        if (state.recent_chinese_words.empty() || !isAllHan(state.recent_chinese_words.back())) return std::nullopt;
        const auto &echo = *state.inline_commit;
        return CompositionState::SpacedDigit{echo.cursor, echo.origin.document_bytes - echo.byte_offset, digit};
    }
    const auto point = caretPosition(context);
    if (!point || !isHanChar(characterBeforeCursor(context, point))) return std::nullopt;
    return CompositionState::SpacedDigit{point->cursor, point->following_bytes, digit};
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

bool isPairEdit(char ch) {
    return (ch >= '0' && ch <= '9') || std::string_view(" .,:").find(ch) != std::string_view::npos;
}

bool isTokenByte(char ch, bool url) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
           kCodeSymbols.find(ch) != std::string_view::npos ||
           (url && kUrlSymbols.find(ch) != std::string_view::npos);
}

void recordProgress(const fcitx::InputContext *context, CompositionState::LiteralToken &token) {
    if (!token.start || !hasCaret(context)) return;
    const auto cursor = context->surroundingText().cursor();
    if (cursor <= token.start->cursor) return;
    const auto length = cursor - token.start->cursor;
    token.next_acknowledgement = std::max(token.next_acknowledgement, std::min(token.length, length) + 1);
    if (length >= token.length) {
        token.start->starts_line = false;
        token.pending_key = 0;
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
    if (!token.length) return length == 1 && isPairEdit(suffix.front());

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
    if (!std::ranges::all_of(suffix, [&](char ch) { return isTokenByte(ch, token.isUrl()); })) return false;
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

void ModernEngine::beginLiteral(fcitx::InputContext *context, std::string_view text, std::optional<CaretPosition> start) {
    // Anchor the token before committing. A client may report several edits at once,
    // and the optional space between Chinese and ASCII belongs outside the token.
    auto &token = state(context)->literal;
    token = {};
    const size_t spacing = text.starts_with(' ') ? 1 : 0;
    token.length = text.size() - spacing;
    token.next_acknowledgement = token.length;
    token.colon = text.ends_with(':') ? token.length : 0;
    if (start) {
        start->cursor += spacing;
        start->byte_offset += spacing;
        token.start = start;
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
    recordProgress(context, current->literal);
    auto &hint = current->interrupted_literal;
    if (hint && !acceptReply(context, *hint)) hint.reset();
}

void ModernEngine::handleStandaloneKey(fcitx::InputContext *context, fcitx::KeyEvent &event) {
    auto *current = state(context);
    const auto key = event.key();
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    // Respect a space passed directly to the client even when it reports
    // the new caret only after the next key, as in LibreOffice Writer.
    const bool afterSpace = std::exchange(current->unconfirmed_space, key.check(FcitxKey_space));
    const auto pending = std::exchange(current->unconfirmed_digit, std::nullopt);
    // Only space the leading digit at a confirmed caret. A client can report
    // the same surrounding text for several digits in a single input batch.
    const bool digit = key.digitSelection() >= 0;
    if (digit && !afterSpace && !current->last_commit_was_digit && config_.insert_spacing &&
        current->voice_session_id.empty() && text.size() == 1 && text.front() >= '0' && text.front() <= '9') {
        current->unconfirmed_digit = spacedDigit(context, *current, text.front());
        if (current->unconfirmed_digit && pending && current->unconfirmed_digit->cursor == pending->cursor &&
            current->unconfirmed_digit->following_bytes == pending->following_bytes) {
            current->unconfirmed_digit.reset();
        }
        if (current->unconfirmed_digit) {
            current->last_commit_was_ascii_word = false;
            current->last_commit_was_digit = true;
            current->clearChineseContext();
            context->commitString(" " + text);
            event.filterAndAccept();
            return;
        }
    }
    const bool punctuation = text.size() == 1 && std::ispunct(static_cast<unsigned char>(text.front()));
    const bool pairEdit = current->punctuation.hasOpenPair() && text.size() == 1 && isPairEdit(text.front());
    const auto position = punctuation || pairEdit ? caretPosition(context) : std::nullopt;
    if (punctuation) {
        const char ch = text.front();
        const bool automatic = effectiveInputMode(current) == InputMode::Auto;
        const auto previous = afterSpace ? ' ' : characterBeforeCursor(context, position);
        const bool prefix = automatic && !isHanChar(previous) && !current->hasInlineEcho() &&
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
            beginLiteral(context, text, position ? position : caretPosition(context, kMaxLiteralScanBytes));
        }
    }
    // Some clients reset on every direct digit or space. Keep just the caret
    // for this edit, with no literal bytes, so that "3个" still accepts pinyin.
    if (pairEdit && !current->literal.length) current->literal.start = position;
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = digit;
}

bool ModernEngine::handleLiteralPassthrough(fcitx::InputContext *context, const fcitx::KeyEvent &event,
                                             bool shortcutModifier) {
    auto *current = state(context);
    const auto key = event.key();
    auto &token = current->literal;
    if (key.isModifier()) return token.length != 0;
    // A client may report the digit with the surrounding-text capability
    // temporarily disabled. Recheck at the next key once the caret is readable.
    if (current->unconfirmed_digit && current->hasComposition() && hasCaret(context) &&
        context->surroundingText().cursor() != current->unconfirmed_digit->cursor) {
        confirmSpacedDigit(context, *current);
    }
    if (shortcutModifier) current->inline_commit.reset();
    // Do not carry an inferred sentence across edits in a client without
    // surrounding text. Keep punctuation after the remaining part of a word.
    if (!current->hasComposition() && current->voice_session_id.empty()) {
        if (changesInsertionPoint(key)) current->clearChineseContext();
        else if (!token.length && key.check(FcitxKey_BackSpace)) forgetLastCharacter(*current);
    }
    if (shortcutModifier || (!current->hasComposition() && !key.isLAZ() && !key.isUAZ())) {
        current->unconfirmed_chinese_bytes = 0;
    }

    if (auto hint = std::exchange(current->interrupted_literal, std::nullopt);
        hint && hint->reply != Reply::Waiting && !shortcutModifier && effectiveInputMode(current) == InputMode::Auto &&
        matchesContinuation(context, hint->token, hint->reply == Reply::PendingCaret)) {
        token = hint->token;
        token.start->starts_line = false;
        current->punctuation = hint->punctuation;
    }
    if (!current->hasComposition() &&
        (shortcutModifier || key.isCursorMove() || key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter) ||
         key.check(FcitxKey_Tab) || key.check(FcitxKey_Escape) || key.check(FcitxKey_Delete) ||
         (!token.length && key.check(FcitxKey_BackSpace)))) {
        current->punctuation.resetPairs();
        current->inline_commit.reset();
        current->unconfirmed_space = false;
        current->unconfirmed_digit.reset();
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
    if (!shortcutModifier && text.size() == 1 && isTokenByte(text.front(), url)) {
        if (hasCaret(context)) {
            recordProgress(context, token);
            token.pending_key = text.front();
        } else {
            token.next_acknowledgement = token.length + 1;
            token.pending_key = 0;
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
        token.pending_key = 0;
        token.next_acknowledgement = token.length + 1;
        if (token.colon > token.length) token.colon = 0;
        return true;
    }

    // Route paired delimiters back through smart punctuation after a literal.
    token = {};
    current->unconfirmed_space = !shortcutModifier && key.check(FcitxKey_space);
    if (!shortcutModifier && !url && text.size() == 1 &&
        std::string_view("()\"").find(text.front()) != std::string_view::npos &&
        effectivePunctuationMode(current) == PunctuationMode::Smart && effectiveInputMode(current) == InputMode::Auto) {
        current->last_commit_was_ascii_word = true;
        current->last_commit_was_digit = false;
        return false;
    }
    current->last_commit_was_ascii_word = false;
    current->last_commit_was_digit = false;
    return true;
}

} // namespace modernime
