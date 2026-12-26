#include "fcitx-engine/engine.h"

#include "fcitx-engine/engine_candidate.h"
#include "language-core/english_completer.h"

#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>

namespace modernime {
namespace {

constexpr uint64_t kPendingCommitFlushDelayUs = 1'500'000;

bool excludesLearning(CandidateSource source) {
    return source == CandidateSource::Special || source == CandidateSource::Quantity ||
           source == CandidateSource::Correction;
}

bool isNonLearnableAnnotation(std::string_view annotation) {
    if (annotation.empty()) return false;
    if (annotation.starts_with("拆字") || annotation.starts_with("U+")) return true;
    return annotation == "日期" || annotation == "时间" || annotation == "星期" ||
           annotation == "算式" || annotation == "等式" || annotation == "表情" ||
           annotation == "短语" || annotation == "定字" || annotation == "箭头" ||
           annotation == "数学" || annotation == "序号" || annotation == "希腊" ||
           annotation == "符号" || annotation == "单位";
}

} // namespace

bool ModernEngine::canLearn(const fcitx::InputContext *context) const {
    return config_.learn_from_input && !isPrivateInput(context) &&
           !context->capabilityFlags().testAny(fcitx::CapabilityFlags{
               fcitx::CapabilityFlag::Email, fcitx::CapabilityFlag::Url});
}

std::optional<CompositionState::PendingCommit> ModernEngine::literalLearning(
    fcitx::InputContext *context, std::string_view word) {
    if (!canLearn(context) || !EnglishCompleter::isLearnableWord(word)) return std::nullopt;
    const auto *current = state(context);
    // Avoid learning a fragment of a mixed composition or an argument such as "npm run".
    if (!current->selected_text.empty() || current->literal.length || current->subcommands.contains(word) ||
        (!current->candidates.empty() && current->candidates.front().source == CandidateSource::Quantity)) {
        return std::nullopt;
    }

    CompositionState::PendingCommit pending;
    pending.scope = inputFeatures(context, current).scope;
    pending.reading = word;
    pending.canonical_text = word;
    pending.literal = true;
    return pending;
}

std::optional<CompositionState::PendingCommit> ModernEngine::candidateLearning(
    fcitx::InputContext *context, const Candidate &candidate, size_t globalIndex,
    const CompositionAdvance &advance, const std::vector<std::string> &segments) {
    // Do not teach a continuation as an isolated word. A selected prefix belongs to the
    // same reading and can still be learned unless a correction, unit or shortcut was used.
    const auto *current = state(context);
    if ((candidate.source == CandidateSource::Continuation && current->selected_text.empty()) ||
        excludesLearning(candidate.source) ||
        std::ranges::any_of(current->selected_segments, excludesLearning, &CompositionState::SelectedSegment::source)) {
        return std::nullopt;
    }
    // Record a completed word instead of its unfinished English prefix.
    if (candidate.literal) return literalLearning(context, candidate.text);
    if (!canLearn(context) || isNonLearnableAnnotation(candidate.annotation)) return std::nullopt;
    CompositionState::PendingCommit pending;
    pending.scope = inputFeatures(context, current).scope;
    pending.reading = current->selected_reading + advance.selected_reading;
    if (InputClassifier::hasDeveloperStructure(pending.reading)) return std::nullopt;
    pending.canonical_text = current->selected_canonical_text + canonicalTextOf(candidate);
    pending.full_pinyin = current->selected_full_pinyin;
    if (!candidate.full_pinyin.empty()) {
        if (!pending.full_pinyin.empty()) pending.full_pinyin.push_back('\'');
        pending.full_pinyin += candidate.full_pinyin;
    }
    pending.word_segments = segments;
    pending.han_chars = fcitx::utf8::length(pending.canonical_text);
    const bool eligible = pending.han_chars >= kMinLearnedHanChars && pending.han_chars <= kMaxLearnedHanChars &&
                          isAllHan(pending.canonical_text);
    const bool clean = eligible && language_.isCleanPinyinMatch(pending.reading, pending.canonical_text,
                                                                pending.full_pinyin);
    if (!current->selected_text.empty()) {
        pending.record_lexeme = clean;
        pending.base_weight = clean ? 1.0 : 0.0;
        pending.add_to_user_dict = clean && pending.han_chars <= kMaxAutoUserDictChars;
        return pending;
    }

    pending.was_promoted_learned = candidate.source == CandidateSource::LearnedPromoted;
    const bool tracked = pending.was_promoted_learned || candidate.source == CandidateSource::LearnedProbation ||
                         language_.hasLearnedLexeme(pending.reading, pending.canonical_text);
    pending.record_lexeme = eligible && (tracked || (globalIndex > 0 && clean));
    // Accepting 润 as the normal first choice must not teach the engine to write "go 润".
    pending.history_only = globalIndex == 0 && !pending.record_lexeme && candidate.source == CandidateSource::Pinyin &&
                           effectiveInputMode(current) == InputMode::Auto && !current->single_char_only &&
                           !current->subcommands.contains(pending.reading) && SubcommandHints::isArgument(pending.reading);
    if (globalIndex > 0 && !current->candidates.empty() &&
        current->candidates.front().source == CandidateSource::LearnedPromoted) {
        const auto &top = canonicalTextOf(current->candidates.front());
        if (top != pending.canonical_text) pending.rival_promoted_output = top;
    }
    return pending;
}

void ModernEngine::queuePendingCommit(fcitx::InputContext *context, CompositionState::PendingCommit commit) {
    flushPendingCommit(context);
    if (!canLearn(context)) return;
    auto *current = state(context);
    // A pending selection can still be edited or discarded on a focus change.
    if (current->after_voice) return;
    current->pending_commit = std::move(commit);
    auto contextRef = context->watch();
    current->pending_commit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + kPendingCommitFlushDelayUs, 0,
        [this, contextRef](fcitx::EventSourceTime *, uint64_t) {
            if (auto *live = contextRef.get()) flushPendingCommit(live);
            return true;
        });
    current->pending_commit_timer->setOneShot();
}

void ModernEngine::flushPendingCommit(fcitx::InputContext *context) {
    auto *current = state(context);
    current->pending_commit_timer.reset();
    if (!current->pending_commit) return;
    auto pending = std::move(*current->pending_commit);
    current->pending_commit.reset();
    if (pending.cancelled || !canLearn(context)) return;

    if (pending.history_only) {
        language_.learnHistory(pending.full_pinyin, pending.canonical_text, pending.word_segments);
        scheduleUserModelSave();
        return;
    }
    if (!pending.rival_promoted_output.empty()) {
        language_.penalizeInMemory(pending.reading, pending.rival_promoted_output);
        recordPenalizeToService(pending.reading, pending.rival_promoted_output);
    }
    language_.learnInMemory(pending.reading, pending.full_pinyin, pending.canonical_text, pending.scope,
                            pending.literal, pending.word_segments, pending.add_to_user_dict,
                            pending.record_lexeme, pending.base_weight);
    recordCommitToService(pending.reading, pending.canonical_text, pending.scope, pending.literal,
                          pending.record_lexeme, pending.base_weight);
    if (!pending.literal) scheduleUserModelSave();
}

void ModernEngine::handlePendingCommitKey(fcitx::InputContext *context, const fcitx::KeyEvent &event,
                                          bool shortcutModifier) {
    auto *current = state(context);
    if (!current->pending_commit) return;
    if (!canLearn(context)) {
        current->discardPendingCommit();
        return;
    }
    if (current->hasComposition()) return;
    const auto key = event.key();
    if (key.isModifier()) return;

    if (!shortcutModifier && key.check(FcitxKey_BackSpace)) {
        auto &pending = *current->pending_commit;
        ++pending.backspaces_seen;
        if (pending.backspaces_seen > pending.trailing_punc_chars) {
            pending.cancelled = true;
            current->pending_commit_timer.reset();
        }
        if (pending.was_promoted_learned && !pending.penalized && pending.han_chars > 0 &&
            pending.backspaces_seen >= pending.trailing_punc_chars + pending.han_chars) {
            language_.penalizeInMemory(pending.reading, pending.canonical_text);
            recordPenalizeToService(pending.reading, pending.canonical_text);
            pending.penalized = true;
            current->pending_commit.reset();
        }
        return;
    }

    const bool undoShortcut = shortcutModifier && (key.sym() == FcitxKey_BackSpace || key.sym() == FcitxKey_z || key.sym() == FcitxKey_Z);
    if (undoShortcut) {
        current->discardPendingCommit();
        return;
    }

    // Allow immediate trailing punctuation right after a commit without prematurely flushing.
    const auto utf8 = fcitx::Key::keySymToUTF8(key.sym());
    const bool isStandalonePunctuation = !shortcutModifier && utf8.size() == 1 &&
                                         std::ispunct(static_cast<unsigned char>(utf8.front()));
    if (isStandalonePunctuation && current->pending_commit->trailing_punc_chars < 2) {
        ++current->pending_commit->trailing_punc_chars;
        return;
    }

    flushPendingCommit(context);
}

bool ModernEngine::forgetCandidateAt(fcitx::InputContext *context,
                                     const std::shared_ptr<fcitx::CandidateList> &list,
                                     int index) {
    auto *current = state(context);
    if (isPrivateInput(context) || !list || index < 0 || index >= list->size() || current->buffer.empty()) return false;
    const auto *candidate = candidateDataAt(list, index);
    if (!candidate || candidate->literal || candidate->source == CandidateSource::Special ||
        candidate->source == CandidateSource::Correction) return false;

    const std::string canonical = canonicalTextOf(*candidate);
    const auto reading = current->buffer.substr(0, candidate->consumed_input);
    language_.forgetInMemory(reading, candidate->full_pinyin, canonical);
    recordForgetToService(reading, canonical);
    scheduleUserModelSave();
    update(context, current->selecting_prefix ? UpdateReason::SelectPrefix : UpdateReason::Edit);
    return true;
}

} // namespace modernime
