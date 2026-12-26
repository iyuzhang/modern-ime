#include "language-core/pinyin_engine.h"

#include "language-core/han.h"

#include <libime/core/historybigram.h>
#include <libime/core/lattice.h>
#include <libime/core/languagemodel.h>
#include <libime/core/userlanguagemodel.h>
#include <libime/pinyin/pinyinime.h>

#include <algorithm>

namespace modernime {
namespace {

using Sentence = libime::SentenceResult::Sentence;
using Model = libime::LanguageModelBase;

// Require a tenfold advantage in the model's log10 scores. Keep the decoder's
// spelling costs and limit how much one preceding word can offset them.
constexpr float kMinimumLead = 1.0F;
constexpr float kMaxGain = 4.0F;
constexpr size_t kMaxCandidates = 16;
constexpr size_t kMaxCompoundBytes = 18;

float advance(const Model &model, libime::State &state, const libime::WordNode &word) {
    libime::State next{};
    const float score = model.score(state, word, next);
    state = next;
    return score;
}

float scoreWords(const Model &model, libime::State state, std::span<const libime::LatticeNode *const> words) {
    float score = 0;
    for (const auto *word : words) score += advance(model, state, *word);
    return score;
}

float contextGain(const Model &model, const libime::WordNode &previous, const Sentence &sentence) {
    // Keep the nodes alive while scoring. Some libime versions store the last node in the state.
    auto state = model.beginState();
    const auto prior = advance(model, state, previous);
    const auto base = scoreWords(model, model.beginState(), sentence);
    auto score = scoreWords(model, state, sentence);

    // A selection can split a word. Try 突发 + 事件 as 突发事件, but also 我 + 想把 as 我想 + 把.
    const std::string_view first = sentence.front()->word();
    for (size_t end = 0; end < first.size();) {
        end += fcitx::utf8::ncharByteLength(first.begin() + end, 1);
        if (previous.word().size() + end > kMaxCompoundBytes) break;
        auto compound = previous.word();
        compound.append(first.substr(0, end));
        const auto index = model.index(compound);
        if (index == model.unknown()) continue;
        const auto tail = first.substr(end);
        const auto tailIndex = tail.empty() ? model.unknown() : model.index(tail);
        if (!tail.empty() && tailIndex == model.unknown()) continue;

        const libime::WordNode joined(compound, index);
        const libime::WordNode remainder(tail, tailIndex);
        state = model.beginState();
        auto combined = advance(model, state, joined) - prior;
        if (!tail.empty()) combined += advance(model, state, remainder);
        score = std::max(score, combined + scoreWords(model, state, std::span(sentence).subspan(1)));
    }
    return score - base;
}

struct ContinuationScore {
    float decoded;
    float gain;

    float leadOver(const ContinuationScore &initial) const {
        const auto advantage = gain - initial.gain;
        // Require evidence from the prefix, even if removing history changes the order.
        if (advantage <= kMinimumLead) return 0.0F;
        return decoded - initial.decoded + std::min(kMaxGain, advantage);
    }
};

// Replaces the history boost for a word at the start of a sentence with the
// score after the actual prefix. Keep spelling costs and learned pairs like 反复 + 联系.
ContinuationScore wordScore(const Model &model, const libime::UserLanguageModel &personal,
                            const libime::WordNode &previous, const libime::WordNode &word, ContinuationScore score) {
    if (personal.history().isUnknown(word.word())) return score;
    auto state = model.nullState();
    const auto neutral = advance(model, state, word);
    state = personal.nullState();
    score.decoded -= advance(personal, state, word) - neutral;
    state = personal.beginState();
    advance(personal, state, previous);
    score.gain = std::max(score.gain, advance(personal, state, word) - neutral);
    return score;
}

} // namespace

void PinyinEngine::rankContinuation(std::string_view raw, std::string_view previousWord,
                                     std::span<const libime::SentenceResult *const> sources,
                                     PinyinDecodeResult &result) const {
    auto &candidates = result.sentences;
    const auto count = std::min({candidates.size(), sources.size(), kMaxCandidates});
    if (count < 2 || !sources.front() || sources.front()->sentence().empty() ||
        previousWord.size() >= kMaxCompoundBytes || !isAllHan(previousWord)) return;
    const auto &first = candidates.front();
    if (first.full_pinyin.empty() || !isCleanPinyinMatch(raw, first.text, first.full_pinyin)) return;

    const auto &model = *continuation_model_;
    const auto index = model.index(previousWord);
    if (index == model.unknown()) return;
    const libime::WordNode previous(previousWord, index);
    const auto &personal = *ime_->model();
    const auto &head = sources.front()->sentence();
    const ContinuationScore initial{sources.front()->score(), contextGain(model, previous, head)};
    // Compare whole words only. Single-character picks cannot promote a personal
    // lexeme, and rescoring a phrase would also discount the pairs inside it.
    const bool wholeWord = head.size() == 1 && fcitx::utf8::length(first.text) >= kMinLearnedHanChars;
    const auto initialWord = wholeWord ? wordScore(model, personal, previous, *head.front(), initial) : initial;
    float best = kMinimumLead;
    size_t selected = 0;
    for (size_t i = 1; i < count; ++i) {
        const auto &choice = candidates[i];
        if (!sources[i] || sources[i]->sentence().empty() || choice.full_pinyin != first.full_pinyin ||
            choice.consumed_input != raw.size() || !isAllHan(choice.text) ||
            fcitx::utf8::getChar(choice.text) == fcitx::utf8::getChar(first.text) ||
            sources[i]->score() + kMaxGain <= initialWord.decoded + best) continue;
        const auto &words = sources[i]->sentence();
        const ContinuationScore next{sources[i]->score(), contextGain(model, previous, words)};
        const auto lead = wholeWord && words.size() == 1
            ? wordScore(model, personal, previous, *words.front(), next).leadOver(initialWord)
            : next.leadOver(initial);
        if (lead > best) {
            best = lead;
            selected = i;
        }
    }
    if (!selected) return;
    candidates[selected].source = CandidateSource::Continuation;
    result.top_sentence = candidates[selected].text;
    std::rotate(candidates.begin(), candidates.begin() + selected, candidates.begin() + selected + 1);
}

} // namespace modernime
