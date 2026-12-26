#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "fcitx-engine/engine_literal.h"
#include "language-core/quantity.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>

namespace modernime {
namespace {

constexpr size_t kCandidatePageCount = 5;
constexpr size_t kMaxRecentChineseWords = 3;
constexpr size_t kMaxInlineEchoBytes = 128;

std::string joinFullPinyin(const std::vector<CompositionState::SelectedSegment> &segments) {
    std::string result;
    for (const auto &segment : segments) {
        if (segment.full_pinyin.empty()) continue;
        if (!result.empty()) result.push_back('\'');
        result += segment.full_pinyin;
    }
    return result;
}

bool selectPrefix(const LanguageCore &language, const CompositionState &current,
                  const InputContextFeatures &features, size_t limit, CompositionQuery &query) {
    const auto end = current.buffer_cursor;
    if (!end || end >= current.buffer.size() || current.single_char_only || features.terminal ||
        features.code_context || features.mode == InputMode::English || query.special_mode ||
        query.candidates.empty() || query.candidates.front().literal ||
        !std::ranges::binary_search(query.syllable_boundaries, end)) return false;

    // Keep the complete reading and its boundaries in the active decoder. The
    // apostrophe in xi'an belongs to undo, but is not part of the lookup for xi.
    auto reading = std::string_view(current.buffer).substr(0, end);
    while (reading.ends_with('\'')) reading.remove_suffix(1);
    if (reading.empty()) return false;
    auto prefix = language.query(reading, limit, features);
    if (prefix.special_mode) return false;
    std::erase_if(prefix.candidates, [&](const Candidate &item) {
        return item.consumed_input != reading.size() || item.literal || !isAllHan(item.text) ||
               item.source == CandidateSource::Correction || item.source == CandidateSource::Special;
    });
    if (prefix.candidates.empty()) return false;
    query.candidates = std::move(prefix.candidates);
    return true;
}

std::optional<CompositionState::InlineCommit> pendingInlineCommit(
    fcitx::InputContext *context, const CompositionState &current, std::string_view text) {
    // Remember only a short, non-private preedit until the next edit. Some clients
    // report the new cursor against this string before acknowledging the committed text.
    if (!current.preedit_origin || current.recent_chinese_words.empty() ||
        current.selected_text.size() + current.buffer.size() > kMaxInlineEchoBytes) {
        return std::nullopt;
    }
    auto preedit = context->inputPanel().clientPreedit().toString();
    if (preedit.empty()) return std::nullopt;
    // Use the latest position here. A line change or punctuation before the first
    // key can arrive while typing, separate from the original spacing decision.
    const auto start = caretPosition(context);
    if (!start) return std::nullopt;
    const CompositionState::PreeditOrigin origin{start->cursor, context->surroundingText().text().size()};
    return CompositionState::InlineCommit{origin, start->byte_offset, start->cursor + fcitx::utf8::length(text),
                                           std::move(preedit), current.recent_chinese_ending};
}

std::optional<CaretPosition> insertionPoint(fcitx::InputContext *context, const CompositionState &current,
                                            size_t scanLimit = kMaxContextScanBytes) {
    if (!current.hasComposition()) return caretPosition(context, scanLimit);
    if (!hasCaret(context) || (!current.preedit_origin && !current.pending_text.count)) return std::nullopt;

    // A client may report text for the first time after the first commit.
    // In that case require the entire reported text to match our output.
    const auto origin = current.preedit_origin.value_or(CompositionState::PreeditOrigin{});
    const auto &surrounding = context->surroundingText();
    const std::string_view text = surrounding.text();
    if (text.size() < origin.document_bytes) return std::nullopt;
    const auto added = text.size() - origin.document_bytes;
    if (!added && (current.pending_text.count || surrounding.cursor() != origin.cursor)) return std::nullopt;
    auto point = caretPosition(context, scanLimit, origin.cursor);
    if (!point || !added) return point;
    if (added > kMaxContextScanBytes || added > point->following_bytes) return std::nullopt;
    const auto inserted = text.substr(point->byte_offset, added);
    const auto length = fcitx::utf8::lengthValidated(inserted);
    if (length == fcitx::utf8::INVALID_LENGTH || surrounding.cursor() > origin.cursor + length) return std::nullopt;
    point->following_bytes -= added;
    // Exclude the inline preedit when a client reports it as document text.
    if (context->inputPanel().clientPreedit().toString().starts_with(inserted)) return point;

    // Require both the exact edit and the final caret before using a late acknowledgement.
    if (surrounding.cursor() != origin.cursor + length) return std::nullopt;
    const bool digits = added == current.unconfirmed_number.bytes && current.unconfirmed_number.matchesEnd(inserted);
    if (!digits) return std::nullopt;
    point->cursor = surrounding.cursor();
    point->byte_offset += added;
    point->starts_line = false;
    return point;
}

using CursorEnding = CompositionState::CursorHint::Ending;

std::string withContextSpacing(const fcitx::InputContext *context, const CompositionState &current,
                               const std::optional<CaretPosition> &point, std::string text) {
    if (text.empty()) return text;
    // During recognition, the caret still describes the text before dictation.
    const auto previous = current.after_voice ? fcitx::utf8::getLastChar(*current.after_voice)
                                              : characterBeforeCursor(context, point);
    const auto first = fcitx::utf8::getChar(text);
    auto fallback = current.cursor_hint.before;
    if (current.after_voice) {
        fallback = CursorEnding::None;
    } else if (!point && first < 128 && std::isalpha(static_cast<unsigned char>(first)) &&
        current.pending_text.pendingHan(context)) {
        fallback = CursorEnding::Han;
    } else if (!point && current.last_commit_was_digit && !current.pending_text.pendingNumber(context).empty()) {
        fallback = CursorEnding::Digit;
    }
    const bool previousAsciiWord = fallback == CursorEnding::Ascii || fallback == CursorEnding::Digit ||
                                   (previous < 128 && std::isalnum(static_cast<unsigned char>(previous)));
    const bool previousHan = fallback == CursorEnding::Han || isHanChar(previous);
    const bool firstAsciiWord = first < 128 && std::isalnum(static_cast<unsigned char>(first));
    if ((previousHan && firstAsciiWord) || (previousAsciiWord && isHanChar(first))) {
        text.insert(text.begin(), ' ');
    }
    return text;
}

bool isDigitChar(uint32_t ch) {
    return ch >= '0' && ch <= '9';
}

bool isChineseCloser(std::string_view text) {
    return text == "”" || text == "）" || text == "】" || text == "》";
}

bool isAsciiAlphaChar(uint32_t ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

std::string trailingWordFullPinyin(std::string_view fullPinyin, std::string_view tailWord) {
    if (fullPinyin.empty() || tailWord.empty()) return {};
    const size_t tailSyllables = fcitx::utf8::length(tailWord);
    if (tailSyllables == 0) return {};
    size_t count = 1;
    size_t pos = fullPinyin.size();
    while (pos > 0) {
        const size_t sep = fullPinyin.rfind('\'', pos - 1);
        if (count == tailSyllables) {
            return std::string(sep == std::string_view::npos ? fullPinyin : fullPinyin.substr(sep + 1));
        }
        if (sep == std::string_view::npos) break;
        ++count;
        pos = sep;
    }
    return count == tailSyllables ? std::string(fullPinyin) : std::string{};
}

} // namespace

void ModernEngine::clear(fcitx::InputContext *context, bool resetContextMemory) {
    auto *current = state(context);
    current->voice_notice_timeout.reset();
    current->voice_preedit_hint = false;
    current->buffer.clear();
    current->preedit_origin.reset();
    current->unconfirmed_space = false;
    current->spaced_digit.reset();
    current->inline_commit.reset();
    current->pending_text = {};
    current->paired_edit.reset();
    current->cursor_hint = {};
    current->unconfirmed_number = {};
    current->pinyin_session.reset();
    current->buffer_cursor = 0;
    current->segmented_preedit.clear();
    current->syllable_boundaries.clear();
    current->selected_text.clear();
    current->selected_canonical_text.clear();
    current->selected_reading.clear();
    current->selected_full_pinyin.clear();
    current->selected_words.clear();
    current->selected_segments.clear();
    current->candidates.clear();
    current->prediction_active = false;
    current->single_char_only = false;
    current->selecting_prefix = false;
    current->digit_action = DigitAction::Select;
    current->subcommands = {};
    current->literal = {};
    current->interrupted_literal.reset();
    if (resetContextMemory) {
        current->last_commit_was_ascii_word = false;
        current->last_commit_was_digit = false;
    }
    context->inputPanel().reset();
    context->updatePreedit();
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    publish(context, false);
}

bool ModernEngine::prepareTokenJoin(fcitx::InputContext *context, const fcitx::Key &key,
                                    const std::shared_ptr<fcitx::CandidateList> &list) {
    if (key.isLAZ() || key.isUAZ()) return true;
    const auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (text.size() != 1 || std::string_view("._-/@:+#>").find(text.front()) == std::string_view::npos) return false;

    auto *current = state(context);
    const auto *choice = list && list->size() ? dynamic_cast<const ModernCandidate *>(
        &list->candidate(std::max(0, list->cursorIndex()))) : nullptr;
    if (current->punctuation.closesChineseMark(text.front())) return false;
    if (text == "." && effectivePunctuationMode(current) == PunctuationMode::Chinese &&
        literal::leadingLetters(current->buffer) == current->buffer.size() &&
        allowsProseHints(context)) return false;
    const bool atEnd = current->selected_text.empty() && current->buffer_cursor == current->buffer.size();
    if (choice && choice->globalIndex() > 0) {
        // Expand an explicitly highlighted completion before appending path punctuation.
        const auto &candidate = choice->candidate();
        if (!atEnd || !candidate.literal || candidate.consumed_input != current->buffer.size() ||
            effectiveInputMode(current) != InputMode::Auto) return false;
        current->buffer = candidate.text;
        current->buffer_cursor = current->buffer.size();
        return true;
    }
    if (std::string_view("_@+#>").find(text.front()) != std::string_view::npos) return true;
    if (choice && choice->candidate().literal) return true;
    if (!atEnd || current->single_char_only || isPrivateInput(context)) return false;
    if (choice && choice->candidate().source == CandidateSource::Mixed) return text == "/";
    if (choice && choice->candidate().source != CandidateSource::Pinyin &&
        choice->candidate().source != CandidateSource::Continuation) return false;
    if (effectiveInputMode(current) == InputMode::Auto && InputClassifier::startsAddress(current->buffer, text.front())) {
        return true;
    }
    return text == "/" && language_.startsRelativePath(current->buffer, inputFeatures(context, current));
}

void ModernEngine::insertIntoBuffer(fcitx::InputContext *context, const fcitx::Key &key, bool uppercaseLetter) {
    auto *current = state(context);
    if (!current->hasComposition() && !current->unconfirmed_space && hasCaret(context)) {
        const auto &surrounding = context->surroundingText();
        current->preedit_origin = current->hasInlineEcho() ? current->inline_commit->origin
            : CompositionState::PreeditOrigin{surrounding.cursor(), surrounding.text().size()};
    }
    current->inline_commit.reset();
    current->unconfirmed_space = false;
    auto text = fcitx::Key::keySymToUTF8(key.sym());
    if (uppercaseLetter && text.size() == 1) {
        text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    }
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();
    current->buffer.insert(current->buffer_cursor, text);
    current->buffer_cursor += text.size();
}

void ModernEngine::eraseComposition(fcitx::InputContext *context, bool wholeSyllable) {
    auto *current = state(context);
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();

    if (!current->buffer.empty() && current->buffer_cursor > 0) {
        if (wholeSyllable) {
            size_t cut = 0;
            for (const size_t stop : current->syllable_boundaries) {
                if (stop < current->buffer_cursor) cut = stop;
            }
            if (!current->syllable_boundaries.empty() && current->buffer_cursor > current->syllable_boundaries.back()) {
                cut = current->buffer_cursor - 1;
            }
            current->buffer.erase(cut, current->buffer_cursor - cut);
            current->buffer_cursor = cut;
        } else {
            current->buffer.erase(current->buffer_cursor - 1, 1);
            --current->buffer_cursor;
        }
    } else if (!current->selected_segments.empty()) {
        const auto segment = current->selected_segments.back();
        const auto readingStart = current->selected_reading.size() - segment.reading_size;
        current->buffer.insert(0, current->selected_reading, readingStart, segment.reading_size);
        current->buffer_cursor = segment.reading_size;
        current->selected_reading.resize(readingStart);
        current->selected_text.resize(current->selected_text.size() - segment.text_size);
        current->selected_canonical_text.resize(current->selected_canonical_text.size() - segment.canonical_size);
        current->selected_segments.pop_back();
        const size_t popCount = std::min(segment.word_count, current->selected_words.size());
        current->selected_words.resize(current->selected_words.size() - popCount);
        current->selected_full_pinyin = joinFullPinyin(current->selected_segments);
    }

    if (current->hasComposition()) update(context);
    else clear(context);
}

void ModernEngine::deleteForward(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->buffer_cursor >= current->buffer.size()) return;
    current->buffer.erase(current->buffer_cursor, 1);
    if (current->hasComposition()) update(context);
    else clear(context);
}

bool ModernEngine::movePreeditCursor(fcitx::InputContext *context, int delta, bool toEdge, bool bySyllable) {
    auto *current = state(context);
    if (current->buffer.empty()) return false;
    size_t target = current->buffer_cursor;
    if (toEdge) {
        target = delta < 0 ? 0 : current->buffer.size();
    } else if (bySyllable) {
        const auto &stops = current->syllable_boundaries;
        target = delta < 0 ? 0 : current->buffer.size();
        if (!stops.empty() && current->buffer_cursor > stops.back()) {
            target = delta < 0 ? current->buffer_cursor - 1 : std::min(current->buffer_cursor + 1, current->buffer.size());
        } else if (delta > 0 && !stops.empty() && current->buffer_cursor == stops.back()) {
            target = std::min(current->buffer_cursor + 1, current->buffer.size());
        } else if (delta < 0) {
            for (const size_t stop : stops) {
                if (stop < current->buffer_cursor) target = stop;
            }
        } else if (delta > 0) {
            for (const size_t stop : stops) {
                if (stop > current->buffer_cursor) {
                    target = stop;
                    break;
                }
            }
        }
    } else if (delta < 0 && target > 0) {
        --target;
    } else if (delta > 0 && target < current->buffer.size()) {
        ++target;
    }
    if (target == current->buffer_cursor) return true;
    current->buffer_cursor = target;
    update(context, bySyllable ? UpdateReason::SelectPrefix : UpdateReason::Edit);
    return true;
}

void ModernEngine::update(fcitx::InputContext *context, UpdateReason reason) {
    auto *current = state(context);
    current->prediction_active = false;
    if (current->buffer_cursor > current->buffer.size()) current->buffer_cursor = current->buffer.size();

    auto features = inputFeatures(context, current);
    if (current->selected_text.empty() && !current->unconfirmed_space && current->preedit_origin) {
        if (const auto point = insertionPoint(context, *current)) {
            const std::string_view text = context->surroundingText().text();
            const auto before = text.substr(0, point->byte_offset);
            features.quantity = QuantityHints(before, text.substr(text.size() - point->following_bytes));
            // Require an acknowledged, adjacent word from this input context. Never copy client text.
            if (allowsProseHints(context) && !current->pending_text.count && !current->recent_chinese_words.empty() &&
                current->recent_chinese_ending.matchesEnd(before)) {
                features.previous_chinese_word = current->recent_chinese_words.back();
            }
            features.after_version_label = current->buffer.starts_with('v') && InputClassifier::followsVersionLabel(before);
        } else if (const auto number = current->pending_text.pendingNumber(context); !number.empty()) {
            features.quantity = QuantityHints(number);
        }
    } else if (current->selected_text.empty() && current->cursor_hint.before == CursorEnding::Digit) {
        features.quantity = QuantityHints::afterDigit();
    }

    const size_t limit = static_cast<size_t>(current->candidate_page_size) * kCandidatePageCount;
    auto queried = language_.query(current->buffer, limit, features, current->single_char_only,
                                    &current->pinyin_session);
    const bool requestPrefix = reason == UpdateReason::SelectPrefix ||
                               (reason == UpdateReason::Refresh && current->selecting_prefix);
    current->selecting_prefix = requestPrefix && allowsProseHints(context) &&
                                selectPrefix(language_, *current, features, limit, queried);
    // Preserve navigation across unrelated refreshes, including a deliberate
    // return to the first candidate. A changed ranking needs fresh shortcuts.
    const bool keepSelection = reason == UpdateReason::Refresh && current->digit_action == DigitAction::Select &&
                               current->candidates == queried.candidates;
    current->syllable_boundaries = std::move(queried.syllable_boundaries);
    current->candidates = std::move(queried.candidates);
    current->segmented_preedit = queried.segmented_preedit.empty() ? current->buffer : std::move(queried.segmented_preedit);

    if (reason == UpdateReason::Typing && current->selected_text.empty() && !current->after_voice &&
        language_.shouldAutoCommitLiteral(current->buffer, features, current->candidates)) {
        const auto start = insertionPoint(context, *current, kMaxLiteralScanBytes);
        auto text = language_.normalizeForCommit(current->buffer);
        if (config_.insert_spacing) {
            text = withContextSpacing(context, *current, start, std::move(text));
        }
        clear(context);
        beginLiteral(context, text, start);
        current->last_commit_was_ascii_word = true;
        current->last_commit_was_digit = false;
        context->commitString(text);
        return;
    }

    current->digit_action = language_.digitAction(current->buffer, features, current->candidates);
    const bool editing = current->buffer_cursor < current->buffer.size() || !current->selected_text.empty();
    if (keepSelection || current->single_char_only || current->selecting_prefix ||
        (editing && current->digit_action == DigitAction::AppendLiteral)) {
        current->digit_action = DigitAction::Select;
    }
    renderCandidates(context, keepSelection);
}

void ModernEngine::selectCandidate(fcitx::InputContext *context, Candidate candidate, size_t globalIndex) {
    if (applyCandidate(context, candidate, globalIndex) && state(context)->hasComposition()) update(context);
}

void ModernEngine::selectWithSpace(fcitx::InputContext *context, const fcitx::CandidateList &list) {
    auto *current = state(context);
    const auto &selected = list.candidate(std::max(0, list.cursorIndex()));
    const auto *choice = dynamic_cast<const ModernCandidate *>(&selected);
    // Confirm units like Chinese candidates, without adding an English word separator.
    if (!choice || !choice->candidate().literal || choice->candidate().source == CandidateSource::Quantity ||
        effectiveInputMode(current) != InputMode::Auto) {
        selected.select(context);
        return;
    }

    const auto generation = current->focus_generation;
    if (!applyCandidate(context, choice->candidate(), choice->globalIndex(), ' ')) return;
    if (current->focus_generation == generation && current->hasComposition()) update(context);
}

bool ModernEngine::applyCandidate(fcitx::InputContext *context, const Candidate &candidate, size_t globalIndex,
                                  std::optional<char> separator) {
    auto *current = state(context);

    // Handle prediction selection cleanly without touching pinyin composition state.
    if (current->prediction_active && !current->hasComposition()) {
        flushPendingCommit(context);
        const auto chosen = candidate.text;
        commitComposition(context, chosen, true);
        if (config_.enable_prediction) showPredictions(context);
        return true;
    }

    const auto advance = advanceComposition(current->selected_text, current->buffer, candidate);
    if (!advance) return false;

    const auto &canonicalCandidate = canonicalTextOf(candidate);
    const std::vector<std::string> candidateSegments =
        candidate.word_segments.empty() ? std::vector<std::string>{canonicalCandidate} : candidate.word_segments;

    current->single_char_only = false;
    current->selecting_prefix = false;

    if (!advance->complete) {
        // Defer all persistence until the full composition completes so Escape or
        // BackSpace during multi-segment editing never pollutes learned history.
        current->selected_segments.push_back({
            candidate.text.size(),
            canonicalCandidate.size(),
            advance->selected_reading.size(),
            candidateSegments.size(),
            candidate.full_pinyin,
            candidate.source,
        });
        current->selected_text = advance->composed_text;
        current->selected_canonical_text += canonicalCandidate;
        current->selected_reading += advance->selected_reading;
        current->selected_full_pinyin = joinFullPinyin(current->selected_segments);
        for (const auto &segment : candidateSegments) current->selected_words.push_back(segment);
        current->buffer = advance->remaining_input;
        current->buffer_cursor = current->buffer.size();
        return true;
    }

    const bool mixed = candidate.source == CandidateSource::Mixed;
    std::vector<std::string> committedSegments;
    if (mixed) {
        current->clearChineseContext();
        committedSegments = candidate.word_segments;
    } else {
        committedSegments = current->selected_words;
        committedSegments.insert(committedSegments.end(), candidateSegments.begin(), candidateSegments.end());
    }

    auto deferred = candidateLearning(context, candidate, globalIndex, *advance, committedSegments);
    const std::string lastWordPinyin =
        (!candidate.literal && !committedSegments.empty())
            ? trailingWordFullPinyin(candidate.full_pinyin, committedSegments.back())
            : std::string{};
    const bool asciiTail = candidate.literal || (mixed && committedSegments.empty());
    const bool chineseWord = !asciiTail && candidate.source != CandidateSource::Special;
    // Keep Chinese sentence marks even when the final term is English.
    const auto suffix = commitSuffix(context, separator, candidate.literal, advance->composed_text);
    commitComposition(context, advance->composed_text, chineseWord, committedSegments, lastWordPinyin, suffix);
    if (deferred) {
        deferred->trailing_punc_chars = fcitx::utf8::length(suffix);
        queuePendingCommit(context, std::move(*deferred));
    }
    if (chineseWord && !separator && config_.enable_prediction) showPredictions(context);
    return true;
}

void ModernEngine::commitComposition(fcitx::InputContext *context, std::string text, bool isChinese,
                                     const std::vector<std::string> &wordSegments,
                                     std::string lastFullPinyin, std::string_view suffix) {
    auto *current = state(context);
    const auto next = suffix == " " && !isChinese && current->selected_text.empty() && !isPrivateInput(context)
        ? SubcommandHints(text) : SubcommandHints{};
    // A Unicode lookup for ux20 explicitly requests a space.
    if (text != " ") text = language_.normalizeForCommit(text);
    const bool paired = current->punctuation.hasOpenPair();
    const bool closingWord = !paired && !isChinese && isChineseCloser(suffix);
    const auto point = (config_.insert_spacing || paired || closingWord) ? insertionPoint(context, *current)
                                                                        : std::nullopt;
    if (config_.insert_spacing) {
        text = withContextSpacing(context, *current, point, std::move(text));
    }

    if (isChinese && !text.empty() && !isPrivateInput(context)) {
        if (!wordSegments.empty()) {
            for (const auto &segment : wordSegments) {
                if (!segment.empty()) current->recent_chinese_words.push_back(segment);
            }
        } else {
            current->recent_chinese_words.push_back(text);
        }
        while (current->recent_chinese_words.size() > kMaxRecentChineseWords) {
            current->recent_chinese_words.erase(current->recent_chinese_words.begin());
        }
        current->last_chinese_full_pinyin = std::move(lastFullPinyin);
    } else {
        current->clearChineseContext();
    }

    const bool endedAsciiWord = !isChinese && !text.empty() && std::isalpha(static_cast<unsigned char>(text.back()));
    const bool endedDigit = !isChinese && !text.empty() && std::isdigit(static_cast<unsigned char>(text.back()));
    const bool trackChinese = suffix.empty() && !current->recent_chinese_words.empty();
    // The client sees the converted text. The language model still needs the canonical word.
    current->recent_chinese_ending = trackChinese && isAllHan(current->recent_chinese_words.back())
        ? CompositionState::EditFingerprint::trailing(text) : CompositionState::EditFingerprint{};
    auto pending = trackChinese ? pendingInlineCommit(context, *current, text) : std::nullopt;
    if (isChinese && isChineseCloser(suffix)) {
        // A client can report the new cursor (including the closer) against the Latin preedit.
        pending = pendingInlineCommit(context, *current, text + std::string(suffix));
    }
    auto sent = current->pending_text;
    const bool previousPending = suffix == " " && sent.awaitingReply(context);
    const bool trackSeparator = previousPending || next.active();
    if (trackChinese) {
        using Ending = CompositionState::PendingText::Ending;
        // Qt may first report the document when it acknowledges this word.
        // Keep its type so the next letter cannot overtake a manually typed space.
        const bool firstReport = !context->surroundingText().isValid() &&
                                 context->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
        const bool han = current->recent_chinese_ending.bytes && (pending || firstReport);
        sent.append(context, text, han ? Ending::Han : Ending::Other);
    } else if (trackSeparator) {
        // A client may reset before echoing this command, or acknowledge a previous word first.
        if (!previousPending) sent = {};
        sent.append(context, text + " ");
    }
    // Clear the client preedit before a GTK commit handler can move focus and submit it again.
    clear(context);
    if (trackChinese || trackSeparator) current->pending_text = std::move(sent);
    if (trackChinese && isAllHan(current->recent_chinese_words.back())) watchCursor(context, CursorEnding::Han);
    current->inline_commit = std::move(pending);
    current->unconfirmed_space = suffix == " ";
    current->subcommands = next;
    // Keep an immediate command argument such as the dot in "git add ." ASCII.
    current->last_commit_was_ascii_word = (suffix.empty() && endedAsciiWord) || suffix == " ";
    current->last_commit_was_digit = suffix.empty() && endedDigit;
    // Send a single commit to Wayland clients that retain only the final string per transaction.
    // Keep the suffix out of normalization, spacing and language history.
    // Recognize a client echo of the word before its closing delimiter.
    if (closingWord) current->trackPairedEdit(context, point, text);
    text.append(suffix);
    if (paired) current->trackPairedEdit(context, point, text);
    commitTypedText(context, text);
}

void ModernEngine::showPredictions(fcitx::InputContext *context) {
    auto *current = state(context);
    if (current->recent_chinese_words.empty() || isPrivateInput(context)) return;
    auto predicted = language_.predictNext(current->recent_chinese_words,
                                           static_cast<size_t>(current->candidate_page_size),
                                           current->last_chinese_full_pinyin, effectiveTraditional(current));
    if (predicted.empty()) return;

    current->prediction_active = true;
    current->candidates = std::move(predicted);
    renderCandidates(context);
}

void ModernEngine::dismissPredictions(fcitx::InputContext *context) {
    auto *current = state(context);
    if (!current->prediction_active) return;
    current->prediction_active = false;
    current->candidates.clear();
    context->inputPanel().reset();
    context->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
    publish(context, false);
}

PunctuationContext ModernEngine::buildPunctuationContext(fcitx::InputContext *context,
                                                         const CompositionState *current, char separator,
                                                         std::string_view pending) const {
    const auto features = inputFeatures(context, current);

    PunctuationContext pctx;
    pctx.mode = effectivePunctuationMode(current);
    pctx.input_mode = features.mode;
    pctx.terminal = features.terminal;
    pctx.url = features.url;
    pctx.email = features.email;
    pctx.code_context = features.code_context;
    const auto &edit = current->paired_edit;
    const bool closingEcho = (edit && edit->before_closer && edit->complete(context)) ||
                             current->pending_text.pendingCloser(context);
    const auto prevChar = current->hasInlineEcho() || closingEcho ? fcitx::utf8::INVALID_CHAR
                                                                 : characterBeforeCursor(context);
    pctx.after_ascii_word = current->last_commit_was_ascii_word || isAsciiAlphaChar(prevChar);
    pctx.after_chinese_word = isHanChar(prevChar) ||
                              (current->hasInlineEcho() && current->inline_commit->han_ending.bytes) ||
                              (prevChar == fcitx::utf8::INVALID_CHAR && !current->recent_chinese_words.empty());
    pctx.after_digit = current->last_commit_was_digit || isDigitChar(prevChar);
    using fcitx::CapabilityFlag;
    static constexpr fcitx::CapabilityFlags numeric{CapabilityFlag::Digit, CapabilityFlag::Number, CapabilityFlag::Dialable};
    const bool clause = PunctuationEngine::isClauseMark(separator);
    const bool syntax = separator == '(' || separator == ';' || separator == '"' || separator == '\'';
    if ((clause || syntax) && pctx.mode == PunctuationMode::Smart && pctx.input_mode == InputMode::Auto &&
        !pctx.terminal && !pctx.url && !pctx.email && !pctx.code_context && !current->hasInlineEcho() &&
        !context->capabilityFlags().testAny(numeric)) {
        const auto number = current->pending_text.pendingNumber(context);
        if (clause && pending.empty() && !number.empty()) {
            pctx.after_mixed_term = PunctuationEngine::followsMixedTerm(number);
        } else if (const auto point = insertionPoint(context, *current)) {
            const std::string_view text = context->surroundingText().text();
            const auto before = text.substr(0, point->byte_offset);
            if (clause) pctx.after_mixed_term = PunctuationEngine::followsMixedTerm(before, pending);
            if (syntax && pending.empty()) pctx.ascii_syntax = PunctuationEngine::followsAsciiSyntax(separator, before);
        }
    }
    return pctx;
}

std::string ModernEngine::commitSuffix(fcitx::InputContext *context, std::optional<char> separator,
                                       bool literal, std::string_view word) {
    if (!separator) return {};
    if (*separator == ' ') return " ";
    auto *current = state(context);
    auto pctx = buildPunctuationContext(context, current, *separator, word);
    // Prefer the current candidate to stale surrounding text from the client.
    pctx.after_ascii_word = literal;
    pctx.after_chinese_word = !literal;
    pctx.after_digit = literal && !word.empty() && isDigitChar(word.back());
    return current->punctuation.map(*separator, pctx).value_or(std::string(1, *separator));
}

void ModernEngine::commitBeforePunctuation(fcitx::InputContext *context,
                                           const std::shared_ptr<fcitx::CandidateList> &list, char punctuation) {
    auto *current = state(context);
    const auto *choice = list && list->size() ? dynamic_cast<const ModernCandidate *>(
        &list->candidate(std::max(0, list->cursorIndex()))) : nullptr;
    bool advanced = choice && applyCandidate(context, choice->candidate(), choice->globalIndex(), punctuation);

    // Finish a selected prefix and any further decoder windows before punctuation.
    // Each successful step consumes input. Do not publish intermediate preedits.
    while (advanced && current->hasComposition()) {
        const auto next = language_.query(current->buffer, 1, inputFeatures(context, current),
                                          false, &current->pinyin_session);
        if (next.candidates.empty()) break;
        advanced = applyCandidate(context, next.candidates.front(), 0, punctuation);
    }
    if (current->hasComposition()) {
        const bool literal = !current->buffer.empty();
        auto text = current->selected_text + current->buffer;
        const auto suffix = commitSuffix(context, punctuation, literal, text);
        commitComposition(context, std::move(text), !literal, {}, {}, suffix);
    }
}

bool ModernEngine::handlePunctuationKey(fcitx::InputContext *context, fcitx::KeyEvent &event,
                                        const std::shared_ptr<fcitx::CandidateList> &list, std::string_view pending) {
    auto *current = state(context);
    const auto utf8 = fcitx::Key::keySymToUTF8(event.key().sym());
    if (utf8.size() != 1) return false;
    const char ascii = utf8.front();

    if (current->hasComposition()) {
        commitBeforePunctuation(context, list, ascii);
        event.filterAndAccept();
        return true;
    }

    const auto pctx = buildPunctuationContext(context, current, ascii, pending);
    if (const auto mapped = current->punctuation.map(ascii, pctx)) {
        using Ending = CompositionState::PendingText::Ending;
        current->pending_text.append(context, *mapped, isChineseCloser(*mapped) ? Ending::ChineseCloser : Ending::Other);
        if (current->punctuation.hasOpenPair()) current->trackPairedEdit(context, caretPosition(context), *mapped);
        commitTypedText(context, *mapped);
        current->last_commit_was_ascii_word = false;
        current->last_commit_was_digit = false;
        event.filterAndAccept();
        return true;
    }
    return false;
}

} // namespace modernime
