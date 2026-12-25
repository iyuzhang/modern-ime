#include "language-core/pinyin_engine.h"

#include "language-core/han.h"

#include <libime/core/lattice.h>
#include <libime/core/languagemodel.h>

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
    const auto initialGain = contextGain(model, previous, sources.front()->sentence());
    const auto initialScore = sources.front()->score();
    float best = initialScore + kMinimumLead;
    size_t selected = 0;
    for (size_t i = 1; i < count; ++i) {
        const auto &choice = candidates[i];
        if (!sources[i] || sources[i]->sentence().empty() || choice.full_pinyin != first.full_pinyin ||
            choice.consumed_input != raw.size() || !isAllHan(choice.text) ||
            fcitx::utf8::getChar(choice.text) == fcitx::utf8::getChar(first.text) ||
            sources[i]->score() + kMaxGain <= best) continue;
        const auto gain = contextGain(model, previous, sources[i]->sentence());
        const auto score = sources[i]->score() + std::min(kMaxGain, gain - initialGain);
        if (score > best) {
            best = score;
            selected = i;
        }
    }
    if (!selected) return;
    candidates[selected].source = CandidateSource::Continuation;
    result.top_sentence = candidates[selected].text;
    std::rotate(candidates.begin(), candidates.begin() + selected, candidates.begin() + selected + 1);
}

} // namespace modernime
