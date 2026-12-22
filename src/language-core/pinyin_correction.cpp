#include "language-core/pinyin_engine.h"

#include "language-core/han.h"
#include "language-core/input_classifier.h"

#include <fcitx-utils/utf8.h>
#include <libime/pinyin/pinyincontext.h>
#include <libime/pinyin/pinyindecoder.h>
#include <libime/pinyin/pinyinime.h>
#include <libime/pinyin/pinyinmatchstate.h>

#include <algorithm>
#include <utility>

namespace modernime {
namespace {

// Avoid short English words and common abbreviations with accidental pinyin parses.
constexpr size_t kMinCorrectionKeys = 16;
// Limit the cost of a second decode before reaching the primary decoder window.
constexpr size_t kMaxCorrectionKeys = 32;

bool hasUndecodedSuffix(std::string_view raw, const Candidate &candidate) {
    return !candidate.literal && candidate.consumed_input == raw.size() && !candidate.text.empty() &&
           candidate.text.back() >= 'a' && candidate.text.back() <= 'z' &&
           isHanChar(fcitx::utf8::getChar(candidate.text)) && raw.find('\'') == std::string_view::npos;
}

std::string correctedSpelling(std::string_view raw) {
    if (InputClassifier::hasCompletePinyinReading(raw)) return {};

    // Prefer an accidental double press. Require a unique reading for transpositions.
    std::string probe(raw);
    for (size_t i = 1; i < raw.size(); ++i) {
        if (raw[i] != raw[i - 1]) continue;
        probe.erase(i, 1);
        if (InputClassifier::hasCompletePinyinReading(probe)) return probe;
        probe = raw;
    }

    std::string match;
    for (size_t i = 1; i < raw.size(); ++i) {
        std::swap(probe[i], probe[i - 1]);
        if (InputClassifier::hasCompletePinyinReading(probe)) {
            if (!match.empty()) return {};
            match = probe;
        }
        std::swap(probe[i], probe[i - 1]);
    }
    return match;
}

bool matchesSpelling(std::string_view fullPinyin, std::string_view corrected) {
    size_t i = 0;
    for (const auto ch : fullPinyin) {
        if (ch == '\'') continue;
        if (i >= corrected.size() || ch != corrected[i++]) return false;
    }
    return i == corrected.size();
}

} // namespace

void PinyinEngine::recoverIncompleteSentence(std::string_view raw, PinyinDecodeResult &decoded,
                                              size_t limit) const {
    if (!ime_ || !limit || raw.size() < kMinCorrectionKeys || raw.size() > kMaxCorrectionKeys ||
        !fuzzy_.advanced_typo || isShuangpin() || decoded.sentences.empty() ||
        !hasUndecodedSuffix(raw, decoded.sentences.front())) return;
    const auto corrected = correctedSpelling(raw);
    if (corrected.empty()) return;

    // Reuse the active model and dictionary with a smaller, sentence-only search.
    const auto graph = libime::PinyinEncoder::parseUserPinyin(corrected, libime::PinyinFuzzyFlags{});
    libime::PinyinContext context(ime_.get());
    libime::PinyinMatchState matches(&context);
    libime::Lattice lattice;
    if (!ime_->decoder()->decode(lattice, graph, limit, context.state(),
                                  ime_->maxDistance(), ime_->minPath(), libime::Decoder::beamSizeDefault,
                                  libime::Decoder::frameSizeDefault, &matches)) return;
    size_t count = 0;
    for (size_t i = 0; i < lattice.sentenceSize(); ++i) {
        const auto &entry = lattice.sentence(i);
        const auto text = entry.toString();
        if (!isAllHan(text)) continue;
        std::string reading;
        try {
            reading = context.candidateFullPinyin(entry);
        } catch (...) {
            continue;
        }
        if (!matchesSpelling(reading, corrected)) continue;
        std::vector<std::string> segments;
        for (const auto *word : entry.sentence()) segments.push_back(word->word());
        Candidate candidate{text, "纠错", false, false, raw.size(), std::move(reading), std::move(segments),
                            text, CandidateSource::Correction};
        if (!count) decoded.top_sentence = text;
        decoded.sentences.insert(decoded.sentences.begin() + count, std::move(candidate));
        if (++count == limit) break;
    }
}

} // namespace modernime
