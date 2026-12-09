#include "language-core/pinyin_engine.h"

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

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <set>

namespace modernime {
namespace {

constexpr size_t kDefaultNBest = 32;
constexpr size_t kDefaultBeamSize = 32;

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

bool isAllHan(std::string_view text) {
    if (text.empty()) return false;
    for (const auto ch : fcitx::utf8::MakeUTF8CharRange(text)) {
        const bool han = (ch >= 0x3400 && ch <= 0x9FFF) || (ch >= 0xF900 && ch <= 0xFAFF) ||
                         (ch >= 0x20000 && ch <= 0x323AF);
        if (!han) return false;
    }
    return true;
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

void writeAtomicFile(const std::filesystem::path &target, const auto &writer) {
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    const auto temp = target.string() + ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return;
    writer(out);
    out.flush();
    if (!out.good()) {
        out.close();
        std::filesystem::remove(temp, ec);
        return;
    }
    out.close();
    std::filesystem::rename(temp, target, ec);
    if (ec) std::filesystem::remove(temp, ec);
}

} // namespace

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
    ime_ = std::make_unique<libime::PinyinIME>(std::move(dictionary), std::move(model));
    ime_->setNBest(kDefaultNBest);
    ime_->setBeamSize(kDefaultBeamSize);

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

    extra_dict_start_index_ = ime_->dict()->dictSize();
    base_dictionaries_count_ = loaded_dictionaries_.size();
    loadExtraDictionaries(extra_dict_dirs_);
    loadUserModel();

    prediction_ = std::make_unique<libime::PinyinPrediction>();
    prediction_->setUserLanguageModel(ime_->model());
    prediction_->setPinyinDictionary(ime_->dict());

    configure(scheme_, fuzzy_);
}

PinyinEngine::~PinyinEngine() {
    saveUserModel();
}

void PinyinEngine::configure(PinyinScheme scheme, const FuzzyPinyinConfig &fuzzy) {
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

PinyinDecodeResult PinyinEngine::decode(std::string_view input) const {
    PinyinDecodeResult result;
    if (!ime_ || input.empty()) return result;

    libime::PinyinContext context(ime_.get());
    context.setUseShuangpin(isShuangpin());
    if (!context.type(input)) return result;

    result.segmented_preedit = context.preedit(libime::PinyinPreeditMode::Pinyin);
    result.top_sentence = context.sentence();

    for (const auto &candidate : context.candidates()) {
        const auto output = candidate.toString();
        size_t consumed = input.size();
        if (!candidate.sentence().empty()) {
            consumed = candidate.sentence().back()->to()->index();
        }
        if (output.empty() || consumed == 0 || consumed > input.size()) continue;

        std::string fullPinyin;
        try {
            fullPinyin = context.candidateFullPinyin(candidate);
        } catch (...) {
        }
        auto &bucket = (consumed == input.size()) ? result.sentences : result.prefixes;
        bucket.push_back({output, "拼音", false, false, consumed, std::move(fullPinyin)});
    }
    return result;
}

void PinyinEngine::learnWord(std::string_view fullPinyin, std::string_view output,
                             const std::vector<std::string> &segments) {
    if (!ime_ || output.empty()) return;

    if (!fullPinyin.empty() && isAllHan(output)) {
        try {
            if (countSyllables(fullPinyin) == fcitx::utf8::length(output)) {
                ime_->dict()->addWord(libime::PinyinDictionary::UserDict, fullPinyin, output);
                dirty_ = true;
            }
        } catch (...) {
        }
    }

    if (!segments.empty()) {
        ime_->model()->history().add(segments);
        dirty_ = true;
    } else if (isAllHan(output)) {
        ime_->model()->history().add(std::vector<std::string>{std::string(output)});
        dirty_ = true;
    }
}

void PinyinEngine::syncUserLexeme(std::string_view reading, std::string_view output) {
    if (!ime_ || reading.empty() || output.empty() || !isAllHan(output) || !isLowerAsciiPinyin(reading)) return;
    const auto fullPinyin = inferFullPinyin(reading, output);
    if (fullPinyin.empty()) return;
    try {
        ime_->dict()->addWord(libime::PinyinDictionary::UserDict, fullPinyin, output);
    } catch (...) {
    }
}

void PinyinEngine::forgetWord(std::string_view fullPinyin, std::string_view output) {
    if (!ime_ || output.empty()) return;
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

void PinyinEngine::clearUserModel() {
    if (!ime_) return;
    ime_->dict()->clear(libime::PinyinDictionary::UserDict);
    ime_->model()->history().clear();
    dirty_ = true;
    saveUserModel();
}

void PinyinEngine::saveUserModel() const {
    if (!ime_ || !dirty_ || persistence_dir_.empty()) return;
    writeAtomicFile(persistence_dir_ / "user.dict", [this](std::ostream &out) {
        ime_->dict()->save(libime::PinyinDictionary::UserDict, out, libime::PinyinDictFormat::Binary);
    });
    writeAtomicFile(persistence_dir_ / "user.history", [this](std::ostream &out) {
        ime_->model()->save(out);
    });
    dirty_ = false;
}

std::vector<Candidate> PinyinEngine::predict(const std::vector<std::string> &recentWords, size_t limit) const {
    std::vector<Candidate> result;
    if (!prediction_ || recentWords.empty() || limit == 0) return result;
    try {
        const auto predicted = prediction_->predict(recentWords, limit);
        result.reserve(predicted.size());
        for (const auto &word : predicted) {
            if (!word.empty()) result.push_back({word, "联想", false, false, 0, {}});
        }
    } catch (...) {
    }
    return result;
}

bool PinyinEngine::ready() const { return ime_ != nullptr; }

bool PinyinEngine::isShuangpin() const { return scheme_ != PinyinScheme::FullPinyin; }

std::vector<std::string> PinyinEngine::loadedDictionaries() const { return loaded_dictionaries_; }

void PinyinEngine::reloadExtraDictionaries() {
    if (!ime_) return;
    if (ime_->dict()->dictSize() > extra_dict_start_index_) {
        ime_->dict()->removeFrom(extra_dict_start_index_);
    }
    loaded_dictionaries_.resize(base_dictionaries_count_);
    loadExtraDictionaries(extra_dict_dirs_);
}

std::string PinyinEngine::inferFullPinyin(std::string_view reading, std::string_view output) const {
    if (!ime_ || reading.empty() || output.empty() || !isAllHan(output) || !isLowerAsciiPinyin(reading)) return {};
    const size_t expectedSyllables = fcitx::utf8::length(output);
    if (expectedSyllables == 0 || expectedSyllables > 16) return {};

    // Accept already quote-separated readings directly if valid.
    if (reading.find('\'') != std::string_view::npos && countSyllables(reading) == expectedSyllables) {
        try {
            const auto encoded = libime::PinyinEncoder::encodeFullPinyin(reading);
            if (!encoded.empty()) return std::string(reading);
        } catch (...) {
        }
    }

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

void PinyinEngine::loadExtraDictionaries(const std::vector<std::filesystem::path> &extraDictDirs) {
    std::set<std::filesystem::path> seenFiles;
    for (const auto &dir : extraDictDirs) {
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
        std::vector<std::filesystem::path> files;
        for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const auto ext = entry.path().extension().string();
            if (ext == ".dict" || ext == ".txt") files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto &file : files) {
            const auto canonical = std::filesystem::weakly_canonical(file, ec);
            if (!seenFiles.insert(canonical.empty() ? file : canonical).second) continue;
            const auto format = (file.extension() == ".txt") ? libime::PinyinDictFormat::Text
                                                             : libime::PinyinDictFormat::Binary;
            try {
                const size_t idx = ime_->dict()->dictSize();
                ime_->dict()->addEmptyDict();
                ime_->dict()->load(idx, file.c_str(), format);
                loaded_dictionaries_.push_back(file.filename().string());
            } catch (...) {
                // Remove the empty slot if loading a malformed user dictionary failed.
                if (ime_->dict()->dictSize() > libime::PinyinDictionary::UserDict + 1) {
                    ime_->dict()->removeFrom(ime_->dict()->dictSize() - 1);
                }
            }
        }
    }
}

void PinyinEngine::loadUserModel() {
    if (!ime_ || persistence_dir_.empty()) return;
    const auto userDict = persistence_dir_ / "user.dict";
    if (std::filesystem::exists(userDict)) {
        try {
            ime_->dict()->load(libime::PinyinDictionary::UserDict, userDict.c_str(),
                             libime::PinyinDictFormat::Binary);
        } catch (...) {
        }
    }
    const auto userHistory = persistence_dir_ / "user.history";
    if (std::filesystem::exists(userHistory)) {
        try {
            std::ifstream in(userHistory, std::ios::binary);
            if (in.is_open()) ime_->model()->load(in);
        } catch (...) {
        }
    }
}

} // namespace modernime
