#include "language-core/pinyin_engine.h"

#include "contracts/xdg.h"
#include "language-core/dictionary_files.h"
#include "language-core/han.h"
#include "language-core/pinyin_window.h"

#include <fcitx-utils/utf8.h>
#include <libime/core/historybigram.h>
#include <libime/core/languagemodel.h>
#include <libime/core/userlanguagemodel.h>
#include <libime/pinyin/pinyincontext.h>
#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinencoder.h>
#include <libime/pinyin/pinyinime.h>
#include <libime/pinyin/pinyinprediction.h>
#include <libime/pinyin/shuangpinprofile.h>

#include <QSaveFile>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>

namespace modernime {
namespace {

constexpr size_t kDefaultNBest = 32;
constexpr size_t kDefaultBeamSize = 32;
constexpr size_t kDefaultFrameSize = 500;
constexpr float kHistoryWeight = 0.05F;
constexpr auto kUserModelSchemaMarker = ".model_v2";

std::optional<libime::SentenceResult> withoutTrailingWord(const libime::SentenceResult &sentence);

std::optional<libime::ShuangpinBuiltinProfile> toBuiltinShuangpin(PinyinScheme scheme) {
    switch (scheme) {
    case PinyinScheme::ShuangpinXiaohe: return libime::ShuangpinBuiltinProfile::Xiaohe;
    case PinyinScheme::ShuangpinZiranma: return libime::ShuangpinBuiltinProfile::Ziranma;
    case PinyinScheme::ShuangpinMS: return libime::ShuangpinBuiltinProfile::MS;
    case PinyinScheme::ShuangpinZiguang: return libime::ShuangpinBuiltinProfile::Ziguang;
    case PinyinScheme::ShuangpinABC: return libime::ShuangpinBuiltinProfile::ABC;
    case PinyinScheme::ShuangpinZhongwenzhixing: return libime::ShuangpinBuiltinProfile::Zhongwenzhixing;
    case PinyinScheme::ShuangpinPinyinJiajia: return libime::ShuangpinBuiltinProfile::PinyinJiajia;
    default: return std::nullopt;
    }
}

libime::PinyinFuzzyFlags buildFuzzyFlags(const FuzzyPinyinConfig &fuzzy, bool shuangpin) {
    using libime::PinyinFuzzyFlag;
    libime::PinyinFuzzyFlags flags{
        PinyinFuzzyFlag::Inner,
        PinyinFuzzyFlag::InnerShort,
        PinyinFuzzyFlag::PartialFinal,
    };
    if (shuangpin) flags |= PinyinFuzzyFlag::PartialSp;
    if (fuzzy.common_typo) flags |= PinyinFuzzyFlag::CommonTypo;
    if (fuzzy.advanced_typo) flags |= PinyinFuzzyFlag::AdvancedTypo;
    if (fuzzy.ve_ue) flags |= PinyinFuzzyFlag::VE_UE;
    if (fuzzy.v_u) flags |= PinyinFuzzyFlag::V_U;
    if (fuzzy.z_zh) flags |= PinyinFuzzyFlag::Z_ZH;
    if (fuzzy.c_ch) flags |= PinyinFuzzyFlag::C_CH;
    if (fuzzy.s_sh) flags |= PinyinFuzzyFlag::S_SH;
    if (fuzzy.l_n) flags |= PinyinFuzzyFlag::L_N;
    if (fuzzy.f_h) flags |= PinyinFuzzyFlag::F_H;
    if (fuzzy.an_ang) flags |= PinyinFuzzyFlag::AN_ANG;
    if (fuzzy.en_eng) flags |= PinyinFuzzyFlag::EN_ENG;
    if (fuzzy.in_ing) flags |= PinyinFuzzyFlag::IN_ING;
    if (fuzzy.ian_iang) flags |= PinyinFuzzyFlag::IAN_IANG;
    if (fuzzy.uan_uang) flags |= PinyinFuzzyFlag::UAN_UANG;
    if (fuzzy.u_ou) flags |= PinyinFuzzyFlag::U_OU;
    return flags;
}

libime::PinyinFuzzyFlags buildCleanFuzzyFlags(const FuzzyPinyinConfig &fuzzy, bool shuangpin) {
    using libime::PinyinFuzzyFlag;
    auto flags = buildFuzzyFlags(fuzzy, shuangpin);
    flags &= ~libime::PinyinFuzzyFlags{
        PinyinFuzzyFlag::CommonTypo,
        PinyinFuzzyFlag::AdvancedTypo,
        PinyinFuzzyFlag::PartialFinal,
        PinyinFuzzyFlag::PartialSp,
    };
    return flags;
}

std::vector<std::string_view> splitSyllables(std::string_view fullPinyin) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (start <= fullPinyin.size()) {
        const size_t sep = fullPinyin.find('\'', start);
        if (sep == std::string_view::npos) {
            if (start < fullPinyin.size()) parts.push_back(fullPinyin.substr(start));
            break;
        }
        if (sep > start) parts.push_back(fullPinyin.substr(start, sep - start));
        start = sep + 1;
    }
    return parts;
}

bool matchesFullSyllable(const libime::MatchedPinyinSyllables &matched,
                         libime::PinyinInitial expectedInitial,
                         libime::PinyinFinal expectedFinal) {
    for (const auto &[initial, finals] : matched) {
        if (initial != expectedInitial) continue;
        for (const auto &[finalValue, isFuzzy] : finals) {
            (void)isFuzzy;
            if (finalValue == expectedFinal) return true;
        }
    }
    return false;
}

bool initialsMatchFuzzy(libime::PinyinInitial actual, libime::PinyinInitial expected,
                        libime::PinyinFuzzyFlags flags) {
    if (actual == expected) return true;
    using libime::PinyinFuzzyFlag;
    using libime::PinyinInitial;
    const auto pairMatches = [&](PinyinInitial a, PinyinInitial b, PinyinFuzzyFlag flag) {
        return flags.test(flag) && ((actual == a && expected == b) || (actual == b && expected == a));
    };
    return pairMatches(PinyinInitial::Z, PinyinInitial::ZH, PinyinFuzzyFlag::Z_ZH) ||
           pairMatches(PinyinInitial::C, PinyinInitial::CH, PinyinFuzzyFlag::C_CH) ||
           pairMatches(PinyinInitial::S, PinyinInitial::SH, PinyinFuzzyFlag::S_SH) ||
           pairMatches(PinyinInitial::L, PinyinInitial::N, PinyinFuzzyFlag::L_N) ||
           pairMatches(PinyinInitial::F, PinyinInitial::H, PinyinFuzzyFlag::F_H);
}

bool matchesInitialOnly(std::string_view segment,
                        libime::PinyinInitial expectedInitial,
                        std::string_view expectedText,
                        libime::PinyinFuzzyFlags cleanFlags) {
    if (segment.empty()) return false;
    if (expectedInitial == libime::PinyinInitial::Zero) {
        return segment.size() == 1 && !expectedText.empty() && segment.front() == expectedText.front();
    }
    const auto parsed = libime::PinyinEncoder::stringToInitial(std::string(segment));
    if (parsed == libime::PinyinInitial::Invalid || parsed == libime::PinyinInitial::Zero) return false;
    return initialsMatchFuzzy(parsed, expectedInitial, cleanFlags);
}

bool graphMatchesExpected(const libime::SegmentGraph &graph,
                          const std::vector<char> &encoded,
                          const std::vector<std::string_view> &expectedTexts,
                          const libime::ShuangpinProfile *shuangpinProfile,
                          libime::PinyinFuzzyFlags cleanFlags,
                          bool jianpinOnly) {
    const size_t totalLen = graph.size();
    const size_t syllableCount = expectedTexts.size();
    if (totalLen == 0 || syllableCount == 0 || encoded.size() != syllableCount * 2) return false;

    std::vector<std::vector<uint8_t>> reachable(totalLen + 1, std::vector<uint8_t>(syllableCount + 1, 0));
    reachable[0][0] = 1;

    for (size_t pos = 0; pos < totalLen; ++pos) {
        const auto nodes = graph.nodes(pos);
        if (nodes.empty()) continue;
        const auto &node = nodes.front();
        for (size_t syl = 0; syl <= syllableCount; ++syl) {
            if (!reachable[pos][syl]) continue;
            for (const auto &next : node.nexts()) {
                const size_t nextPos = next.index();
                const auto seg = graph.segment(pos, nextPos);
                if (seg == "'") {
                    reachable[nextPos][syl] = 1;
                    continue;
                }
                if (syl >= syllableCount) continue;
                const auto expectedInitial = static_cast<libime::PinyinInitial>(encoded[syl * 2]);
                const auto expectedFinal = static_cast<libime::PinyinFinal>(encoded[syl * 2 + 1]);
                bool ok = false;
                if (jianpinOnly) {
                    ok = matchesInitialOnly(seg, expectedInitial, expectedTexts[syl], cleanFlags);
                } else {
                    const auto matched = shuangpinProfile
                                             ? libime::PinyinEncoder::shuangpinToSyllables(seg, *shuangpinProfile, cleanFlags)
                                             : libime::PinyinEncoder::stringToSyllables(seg, cleanFlags);
                    ok = matchesFullSyllable(matched, expectedInitial, expectedFinal);
                }
                if (ok) reachable[nextPos][syl + 1] = 1;
            }
        }
    }
    return reachable[totalLen][syllableCount] != 0;
}

bool isHanWordForPrediction(std::string_view word) {
    for (const auto ch : fcitx::utf8::MakeUTF8CharRange(word)) {
        if (isHanChar(ch)) return true;
    }
    return false;
}

bool isLowerAsciiPinyin(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || ch == '\'';
    });
}

size_t countSyllables(std::string_view fullPinyin) {
    if (fullPinyin.empty()) return 0;
    return static_cast<size_t>(std::count(fullPinyin.begin(), fullPinyin.end(), '\'')) + 1;
}

bool modelFilesAvailable(const std::filesystem::path &directory) {
    for (const auto *name : {"user.dict", "user.history", kUserModelSchemaMarker}) {
        if (userFileState(directory / name) == UserFileState::Unavailable) return false;
    }
    return true;
}

bool writeAtomicFile(const std::filesystem::path &target, const auto &writer) {
    QSaveFile file(QString::fromStdString(target.string()));
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return false;
    std::ostringstream stream(std::ios::out | std::ios::binary);
    writer(stream);
    if (!stream.good()) return false;
    const auto data = stream.view();
    const auto size = static_cast<qint64>(data.size());
    return file.write(data.data(), size) == size && file.commit();
}

} // namespace

PinyinSession::PinyinSession() = default;
PinyinSession::~PinyinSession() = default;
void PinyinSession::reset() { context_.reset(); }

PinyinEngine::PinyinEngine(std::filesystem::path systemDictionary,
                           std::filesystem::path persistenceDir,
                           std::vector<std::filesystem::path> extraDictDirs)
    : persistence_dir_(std::move(persistenceDir)),
      extra_dict_dirs_(std::move(extraDictDirs)) {
    auto dictionary = std::make_unique<libime::PinyinDictionary>();
    if (std::filesystem::exists(systemDictionary)) {
        dictionary->load(libime::PinyinDictionary::SystemDict, systemDictionary.c_str(),
                         libime::PinyinDictFormat::Binary);
        loaded_dictionaries_.push_back(systemDictionary.filename().string());
    }

    auto model = std::make_unique<libime::UserLanguageModel>(
        libime::DefaultLanguageModelResolver::instance().languageModelFileForLanguage("zh_CN"));
    // Limit the influence of a single segmented selection on longer, unrelated
    // phrases. Repeated exact selections are ranked separately by LanguageCore.
    model->setHistoryWeight(kHistoryWeight);
    // Share the static model file. Counting the word just committed as new history would
    // suppress the gain from joining it to the next word.
    continuation_model_ = std::make_unique<libime::LanguageModel>(model->languageModelFile());
    ime_ = std::make_unique<libime::PinyinIME>(std::move(dictionary), std::move(model));
    ime_->setNBest(kDefaultNBest);
    ime_->setBeamSize(kDefaultBeamSize);
    ime_->setFrameSize(kDefaultFrameSize);

    // Load CJK Extension B when installed alongside sc.dict.
    const auto extb = systemDictionary.parent_path() / "extb.dict";
    if (std::filesystem::exists(extb)) {
        try {
            const size_t idx = ime_->dict()->dictSize();
            ime_->dict()->addEmptyDict();
            ime_->dict()->load(idx, extb.c_str(), libime::PinyinDictFormat::Binary);
            loaded_dictionaries_.push_back(extb.filename().string());
        } catch (...) {
        }
    }

    loadSupplementalVocabulary();
    extra_dict_start_index_ = ime_->dict()->dictSize();
    base_dictionaries_count_ = loaded_dictionaries_.size();
    loadExtraDictionaries(extra_dict_dirs_);
    model_loaded_ = loadUserModel();

    prediction_ = std::make_unique<libime::PinyinPrediction>();
    prediction_->setUserLanguageModel(ime_->model());
    prediction_->setPinyinDictionary(ime_->dict());

    configure(scheme_, fuzzy_);
}

PinyinEngine::~PinyinEngine() {
    saveUserModel();
}

void PinyinEngine::configure(PinyinScheme scheme, const FuzzyPinyinConfig &fuzzy) {
    if (revision_ && scheme_ == scheme && fuzzy_ == fuzzy) return;
    ++revision_;
    scheme_ = scheme;
    fuzzy_ = fuzzy;
    if (!ime_) return;

    const auto shuangpin = toBuiltinShuangpin(scheme_);
    if (shuangpin) {
        ime_->setShuangpinProfile(std::make_shared<libime::ShuangpinProfile>(*shuangpin));
    } else {
        ime_->setShuangpinProfile(nullptr);
    }
    ime_->setFuzzyFlags(buildFuzzyFlags(fuzzy_, shuangpin.has_value()));
}

PinyinDecodeResult PinyinEngine::decode(std::string_view raw, PinyinSession *session,
                                        std::string_view previousWord) const {
    PinyinDecodeResult result;
    if (!ime_ || raw.empty()) return result;

    PinyinSession temporary;
    auto &active = session ? *session : temporary;
    if (!active.context_ || active.context_->ime() != ime_.get() || active.revision_ != revision_) {
        active.context_ = std::make_unique<libime::PinyinContext>(ime_.get());
        active.context_->setUseShuangpin(isShuangpin());
        active.revision_ = revision_;
    }

    const auto input = pinyinWindow(raw, ime_->fuzzyFlags(), ime_->shuangpinProfile().get());
    auto &context = *active.context_;
    const auto &previous = context.userInput();
    if (previous.starts_with(input)) {
        if (previous.size() > input.size()) context.erase(input.size(), previous.size());
    } else {
        if (!input.starts_with(previous)) context.clear();
        if (!context.type(input.substr(context.size()))) {
            active.reset();
            return result;
        }
    }
    if (context.userInput() != input) {
        active.reset();
        return result;
    }

    result.segmented_preedit = context.preedit(libime::PinyinPreeditMode::Pinyin);
    if (input.size() < raw.size()) {
        if (!result.segmented_preedit.empty()) result.segmented_preedit += ' ';
        result.segmented_preedit += raw.substr(input.size());
    }
    result.top_sentence = context.sentence();

    // Keep raw key offsets, since two Shuangpin keys may display as a much longer syllable.
    if (!context.candidates().empty()) {
        auto &boundaries = result.syllable_boundaries;
        boundaries.push_back(0);
        for (const auto *word : context.candidates().front().sentence()) {
            for (const auto *point : word->path()) {
                const auto offset = point->index();
                if (offset > boundaries.back() && offset < input.size() && input[offset] != '\'') {
                    boundaries.push_back(offset);
                }
            }
        }
        boundaries.push_back(input.size());
        if (isShuangpin() && input.size() < raw.size()) appendShuangpinBoundaries(raw, boundaries);
    }

    std::array<const libime::SentenceResult *, kDefaultNBest> sources{};
    const bool carryLastWord = input.size() < raw.size() && !isShuangpin();
    for (const auto &decoded : context.candidates()) {
        const bool whole = decoded.sentence().empty() || decoded.sentence().back()->to()->index() == input.size();
        const auto prefix = carryLastWord && whole ? withoutTrailingWord(decoded) : std::nullopt;
        const auto &candidate = prefix ? *prefix : decoded;
        const auto output = candidate.toString();
        size_t consumed = input.size();
        if (!candidate.sentence().empty()) {
            consumed = candidate.sentence().back()->to()->index();
        }
        if (output.empty() || consumed == 0 || consumed > input.size()) continue;
        if (consumed == raw.size() && output == raw) {
            // libime can echo an undecodable token such as "up". Preserve literal spacing and learning.
            result.sentences.push_back({output, "原文", false, true, consumed, {}, {}, output, CandidateSource::Literal});
            continue;
        }

        std::string fullPinyin;
        try {
            fullPinyin = context.candidateFullPinyin(candidate);
        } catch (...) {
        }
        std::vector<std::string> wordSegments;
        wordSegments.reserve(candidate.sentence().size());
        for (const auto *node : candidate.sentence()) {
            if (node && !node->word().empty()) {
                wordSegments.emplace_back(node->word());
            }
        }
        if (prefix && result.sentences.empty()) result.top_sentence = output;
        if (whole && !previousWord.empty() && result.sentences.size() < sources.size()) {
            sources[result.sentences.size()] = &decoded;
        }
        auto &bucket = whole ? result.sentences : result.prefixes;
        bucket.push_back({output, "拼音", false, false, consumed, std::move(fullPinyin),
                          std::move(wordSegments), output, CandidateSource::Pinyin});
    }
    if (!previousWord.empty() && input.size() == raw.size()) {
        rankContinuation(raw, previousWord, sources, result);
    }
    return result;
}

void PinyinEngine::learnWord(std::string_view fullPinyin, std::string_view output,
                             const std::vector<std::string> &segments,
                             bool addToUserDict) {
    if (!ime_ || output.empty()) return;
    ++revision_;

    if (addToUserDict && !fullPinyin.empty() && isAllHan(output)) {
        const size_t charCount = fcitx::utf8::length(output);
        if (charCount >= kMinLearnedHanChars && charCount <= kMaxAutoUserDictChars &&
            countSyllables(fullPinyin) == charCount && !isKnownWord(fullPinyin, output)) {
            try {
                ime_->dict()->addWord(libime::PinyinDictionary::UserDict, fullPinyin, output);
                dirty_ = true;
            } catch (...) {
            }
        }
    }

    std::vector<std::string> cleanSegments;
    cleanSegments.reserve(segments.size());
    for (const auto &segment : segments) {
        if (!segment.empty() && isAllHan(segment)) {
            cleanSegments.push_back(segment);
        }
    }
    if (!cleanSegments.empty()) {
        ime_->model()->history().add(cleanSegments);
        dirty_ = true;
    } else if (isAllHan(output)) {
        ime_->model()->history().add(std::vector<std::string>{std::string(output)});
        dirty_ = true;
    }
}

bool PinyinEngine::isCleanPinyinMatch(std::string_view reading, std::string_view output,
                                      std::string_view fullPinyin) const {
    if (!ime_ || output.empty() || !isAllHan(output) || !acceptsInput(reading)) {
        return false;
    }
    const size_t charCount = fcitx::utf8::length(output);
    if (charCount == 0 || charCount > 16) return false;

    std::string resolved(fullPinyin);
    if (resolved.empty()) resolved = inferFullPinyin(reading, output);
    if (resolved.empty()) return false;

    const auto expectedTexts = splitSyllables(resolved);
    if (expectedTexts.size() != charCount) return false;

    try {
        const auto encoded = libime::PinyinEncoder::encodeFullPinyin(resolved);
        if (encoded.size() != charCount * 2) return false;

        const bool shuangpin = isShuangpin() && ime_->shuangpinProfile() != nullptr;
        const auto cleanFlags = buildCleanFuzzyFlags(fuzzy_, shuangpin);
        if (shuangpin) {
            const auto &profile = *ime_->shuangpinProfile();
            const auto graph = libime::PinyinEncoder::parseUserShuangpin(std::string(reading), profile, cleanFlags);
            return graphMatchesExpected(graph, encoded, expectedTexts, &profile, cleanFlags, false);
        }

        const auto graph = libime::PinyinEncoder::parseUserPinyin(std::string(reading), cleanFlags);
        if (graphMatchesExpected(graph, encoded, expectedTexts, nullptr, cleanFlags, false)) return true;
        return graphMatchesExpected(graph, encoded, expectedTexts, nullptr, cleanFlags, true);
    } catch (...) {
        return false;
    }
}

void PinyinEngine::forgetWord(std::string_view fullPinyin, std::string_view output) {
    if (!ime_ || output.empty()) return;
    ++revision_;
    if (!fullPinyin.empty()) {
        try {
            if (ime_->dict()->removeWord(libime::PinyinDictionary::UserDict, fullPinyin, output)) {
                dirty_ = true;
            }
        } catch (...) {
        }
    }
    ime_->model()->history().forget(output);
    dirty_ = true;
}

void PinyinEngine::setPersistenceEnabled(bool enabled) { persistence_enabled_ = enabled; }

void PinyinEngine::clearUserModel() {
    if (!ime_) return;
    ++revision_;
    ime_->dict()->clear(libime::PinyinDictionary::UserDict);
    ime_->model()->history().clear();
    model_loaded_ = true;
    dirty_ = true;
    saveUserModel();
}

void PinyinEngine::saveUserModel() const {
    // Restoring a temporarily inaccessible profile must not overwrite it with a partial session.
    if (!ime_ || !persistence_enabled_ || !model_loaded_ || !dirty_ || persistence_dir_.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(persistence_dir_, ec);
    if (ec || !modelFilesAvailable(persistence_dir_)) return;
    try {
        const bool dictionary = writeAtomicFile(persistence_dir_ / "user.dict", [this](std::ostream &out) {
            ime_->dict()->save(libime::PinyinDictionary::UserDict, out, libime::PinyinDictFormat::Binary);
        });
        const bool history = dictionary && writeAtomicFile(persistence_dir_ / "user.history", [this](std::ostream &out) {
            ime_->model()->save(out);
        });
        const bool committed = history && writeAtomicFile(persistence_dir_ / kUserModelSchemaMarker, [](std::ostream &out) {
            out << "2\n";
        });
        if (committed) {
            dirty_ = false;
            migrated_from_legacy_ = false;
        }
    } catch (const std::exception &) {
        // Keep the dirty state for the next deferred save, including on shutdown.
    }
}

std::vector<Candidate> PinyinEngine::predict(const std::vector<std::string> &recentWords,
                                             std::string_view lastFullPinyin,
                                             size_t limit) const {
    std::vector<Candidate> result;
    if (!prediction_ || recentWords.empty() || limit == 0) return result;
    const size_t queryLimit = std::max<size_t>(limit * 3, 12);
    const auto appendWord = [&](const std::string &word) {
        if (result.size() >= limit || !isHanWordForPrediction(word)) return;
        for (const auto &existing : result) {
            if (existing.text == word) return;
        }
        result.push_back({word, "联想", false, false, 0, {}, {}, word, CandidateSource::Prediction});
    };

    try {
        if (!lastFullPinyin.empty()) {
            const auto encoded = libime::PinyinEncoder::encodeFullPinyin(lastFullPinyin);
            if (!encoded.empty()) {
                const std::string_view encodedView(encoded.data(), encoded.size());
                const auto predicted = prediction_->predict(ime_->model()->beginState(), recentWords, encodedView, queryLimit);
                for (const auto &[word, source] : predicted) {
                    (void)source;
                    appendWord(word);
                }
            }
        }
        if (result.size() < limit) {
            const auto predicted = prediction_->predict(recentWords, queryLimit);
            for (const auto &word : predicted) {
                appendWord(word);
            }
        }
    } catch (...) {
    }
    return result;
}

bool PinyinEngine::needsMigrationSave() const { return migrated_from_legacy_; }

bool PinyinEngine::ready() const { return ime_ != nullptr; }

bool PinyinEngine::isShuangpin() const { return scheme_ != PinyinScheme::FullPinyin; }

bool PinyinEngine::acceptsInput(std::string_view input) const {
    if (isLowerAsciiPinyin(input)) return true;
    if (input.empty() || !ime_ || !isShuangpin()) return false;
    const auto profile = ime_->shuangpinProfile();
    return profile && std::all_of(input.begin(), input.end(), [&](char key) {
        return key == '\'' || profile->validInput().contains(key);
    });
}

bool PinyinEngine::acceptsShuangpinFinal(char initial, char key) const {
    if (!ime_ || !isShuangpin()) return false;
    const auto profile = ime_->shuangpinProfile();
    if (!profile) return false;
    const auto &table = profile->table();
    const auto found = table.find(std::string{initial, key});
    if (found == table.end()) return false;
    // Exclude fuzzy-only pairs when deciding whether two keys form a complete syllable.
    return std::ranges::any_of(found->second, [](const auto &entry) {
        const auto &[syllable, flags] = entry;
        return !flags && syllable.final() != libime::PinyinFinal::Zero && syllable.final() != libime::PinyinFinal::NG;
    });
}

std::vector<std::string> PinyinEngine::loadedDictionaries() const { return loaded_dictionaries_; }

void PinyinEngine::reloadExtraDictionaries() {
    if (!ime_) return;
    ++revision_;
    if (ime_->dict()->dictSize() > extra_dict_start_index_) {
        ime_->dict()->removeFrom(extra_dict_start_index_);
    }
    loaded_dictionaries_.resize(base_dictionaries_count_);
    loadExtraDictionaries(extra_dict_dirs_);
}

std::string PinyinEngine::inferFullPinyin(std::string_view reading, std::string_view output) const {
    if (!ime_ || reading.empty() || output.empty() || !isAllHan(output) || !isLowerAsciiPinyin(reading)) return {};
    const size_t expectedSyllables = fcitx::utf8::length(output);
    if (expectedSyllables == 0 || expectedSyllables > 16 ||
        reading.size() > expectedSyllables * (kMaxPinyinSyllableKeys + 1)) return {};

    // Accept already quote-separated readings directly if valid.
    if (reading.find('\'') != std::string_view::npos && countSyllables(reading) == expectedSyllables) {
        try {
            const auto encoded = libime::PinyinEncoder::encodeFullPinyin(reading);
            if (!encoded.empty()) return std::string(reading);
        } catch (...) {
        }
    }

    if (pinyinWindow(reading, ime_->fuzzyFlags()).size() != reading.size()) return {};
    // Use a temporary full-pinyin context to extract a clean syllable segmentation.
    libime::PinyinContext context(ime_.get());
    context.setUseShuangpin(false);
    if (!context.type(reading)) return {};
    for (const auto &candidate : context.candidates()) {
        if (candidate.sentence().empty() || candidate.sentence().back()->to()->index() != reading.size()) continue;
        try {
            const auto full = context.candidateFullPinyin(candidate);
            if (countSyllables(full) == expectedSyllables) return full;
        } catch (...) {
        }
    }
    return {};
}

// Extends editing stops past the decoded window without requesting more candidates.
void PinyinEngine::appendShuangpinBoundaries(std::string_view raw, std::vector<size_t> &boundaries) const {
    while (boundaries.back() < raw.size()) {
        const auto start = boundaries.back();
        if (raw[start] == '\'') {
            ++boundaries.back();
        } else if (start + 1 < raw.size() && acceptsShuangpinFinal(raw[start], raw[start + 1])) {
            boundaries.push_back(start + 2);
        } else {
            break;
        }
    }
}

bool PinyinEngine::isKnownWord(std::string_view fullPinyin, std::string_view output) const {
    if (!ime_ || fullPinyin.empty() || output.empty()) return false;
    try {
        const auto encoded = libime::PinyinEncoder::encodeFullPinyin(fullPinyin);
        if (encoded.empty()) return false;
        bool found = false;
        ime_->dict()->matchWords(encoded.data(), encoded.size(),
                                 [&](std::string_view, std::string_view hanzi, float) {
                                     if (hanzi == output) {
                                         found = true;
                                         return false;
                                     }
                                     return true;
                                 });
        return found;
    } catch (...) {
        return false;
    }
}

void PinyinEngine::loadExtraDictionaries(const std::vector<std::filesystem::path> &extraDictDirs) {
    std::set<std::string> seenFiles;
    std::set<std::string> loadedPacks;
    for (const auto &dir : extraDictDirs) {
        for (const auto &file : dictionaryFiles(dir)) {
            if (!file.bytes || seenFiles.contains(file.id) || loadedPacks.contains(file.pack)) continue;
            const auto format = file.path.extension() == ".txt" ? libime::PinyinDictFormat::Text
                                                                 : libime::PinyinDictFormat::Binary;
            const auto index = ime_->dict()->dictSize();
            try {
                ime_->dict()->addEmptyDict();
                ime_->dict()->load(index, file.path.c_str(), format);
                // Fall back to another version or the system copy if this file cannot load.
                seenFiles.insert(file.id);
                if (!file.pack.empty()) loadedPacks.insert(file.pack);
                loaded_dictionaries_.push_back(file.path.filename().string());
            } catch (const std::exception &) {
                if (ime_->dict()->dictSize() > index) ime_->dict()->removeFrom(index);
            }
        }
    }
}

bool PinyinEngine::loadUserModel() {
    if (!ime_ || persistence_dir_.empty() || !modelFilesAvailable(persistence_dir_)) return false;
    const auto marker = persistence_dir_ / kUserModelSchemaMarker;
    const auto userDict = persistence_dir_ / "user.dict";
    const auto userHistory = persistence_dir_ / "user.history";
    if (userFileState(marker) == UserFileState::Missing) {
        // Legacy models stored unsegmented sentences. Rebuild from the lexicon snapshot.
        if (userFileState(userDict) == UserFileState::Regular || userFileState(userHistory) == UserFileState::Regular) {
            dirty_ = true;
            migrated_from_legacy_ = true;
        }
        return true;
    }
    try {
        std::ifstream in(userHistory, std::ios::binary);
        if (!in.is_open()) return false;
        ime_->dict()->load(libime::PinyinDictionary::UserDict, userDict.c_str(), libime::PinyinDictFormat::Binary);
        ime_->model()->load(in);
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

namespace {

// Leaves the last word for the next window, where more context can complete it.
std::optional<libime::SentenceResult> withoutTrailingWord(const libime::SentenceResult &sentence) {
    const auto &words = sentence.sentence();
    if (words.size() < 2 || words.back()->word().empty()) return std::nullopt;
    return libime::SentenceResult({words.begin(), words.end() - 1}, sentence.score());
}

} // namespace
} // namespace modernime
