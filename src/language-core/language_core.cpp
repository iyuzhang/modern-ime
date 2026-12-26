#include "language-core/language_core.h"

#include "language-core/dictionary_files.h"
#include "language-core/han.h"
#include "language-core/lexicon_store.h"
#include "language-core/quantity.h"

#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace modernime {
namespace {

constexpr size_t kLongPinyinInputLength = 8;
constexpr size_t kLeadingSentenceCandidates = 3;
constexpr size_t kMinShuangpinCompletionLength = 5;
constexpr size_t kPreferredSentenceCandidates = 12;
constexpr size_t kPreferredPrefixCandidates = 6;

int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string normalizeReading(std::string_view reading) {
    size_t start = 0;
    size_t end = reading.size();
    while (start < end && std::isspace(static_cast<unsigned char>(reading[start]))) ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(reading[end - 1]))) --end;
    std::string result(reading.substr(start, end - start));
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return result;
}

bool isEligibleLearnedOutput(std::string_view text) {
    if (!isAllHan(text)) return false;
    const size_t chars = fcitx::utf8::length(text);
    return chars >= kMinLearnedHanChars && chars <= kMaxLearnedHanChars;
}

bool isCuratedLexeme(const Lexeme &entry) {
    return entry.pinned || entry.kind == "manual" || entry.kind == "replacement";
}

bool isPreferredLexeme(const Lexeme &entry, int64_t now) {
    return !entry.blocked && (isCuratedLexeme(entry) ||
        (isEligibleLearnedOutput(entry.output) && isLearnedLexemePromoted(entry, now)));
}

std::string pairKey(std::string_view reading, std::string_view output) {
    std::string key;
    key.reserve(reading.size() + 1 + output.size());
    key.append(reading);
    key.push_back('\0');
    key.append(output);
    return key;
}

bool lexemeBetter(const Lexeme &left, const Lexeme &right, int64_t now) {
    if (left.pinned != right.pinned) return left.pinned;
    const bool leftCurated = isCuratedLexeme(left);
    const bool rightCurated = isCuratedLexeme(right);
    if (leftCurated != rightCurated) return leftCurated;
    if (!leftCurated) {
        const double leftScore = learnedLexemeEffectiveScore(left, now);
        const double rightScore = learnedLexemeEffectiveScore(right, now);
        if (std::abs(leftScore - rightScore) > 1e-6) return leftScore > rightScore;
    }
    if (left.base_weight != right.base_weight) return left.base_weight > right.base_weight;
    if (left.last_selected_at != right.last_selected_at) return left.last_selected_at > right.last_selected_at;
    return left.output < right.output;
}

void retainTechnicalAlternatives(PinyinDecodeResult &decoded, std::string_view raw, const PinyinEngine &engine) {
    // Protect abbreviations, including zero-initial syllables such as the "a" in "app".
    if (raw.find_first_of("aeiouv") == std::string_view::npos || decoded.sentences.empty()) return;
    const auto &top = decoded.sentences.front();
    if (!top.full_pinyin.empty() && engine.isCleanPinyinMatch(raw, top.text, top.full_pinyin)) return;

    // Keep the leading phrase if a complete dictionary word also supports this reading.
    const bool hasWord = std::ranges::any_of(decoded.sentences, [&](const Candidate &item) {
        return item.source == CandidateSource::Pinyin && item.consumed_input == raw.size() &&
               item.word_segments.size() == 1 && isAllHan(item.text);
    });
    std::erase_if(decoded.sentences, [&](const Candidate &item) {
        if (item.source != CandidateSource::Pinyin) return false;
        if (item.consumed_input != raw.size() || !isAllHan(item.text)) return true;
        return item.word_segments.size() != 1 && !(hasWord && item.text == decoded.top_sentence);
    });
    decoded.prefixes.clear();
    decoded.top_sentence = decoded.sentences.empty() ? std::string(raw) : decoded.sentences.front().text;
}

void appendLeadingPrefixes(const std::vector<Candidate> &prefixes, std::string_view sentence, const auto &append) {
    // A prefix scored in isolation may disagree with the best complete sentence.
    // Keep both a matching word and a single-character correction within reach.
    const auto single = [](const Candidate &candidate) { return fcitx::utf8::length(candidate.text) == 1; };
    const auto word = std::find_if(prefixes.begin(), prefixes.end(), [&](const Candidate &candidate) {
        return !single(candidate) && sentence.starts_with(candidate.text);
    });
    const auto head = word == prefixes.end() ? prefixes.begin() : word;
    append(*head);
    if (single(*head)) {
        if (prefixes.size() > 1) append(prefixes[1]);
        return;
    }
    auto first = std::find_if(prefixes.begin(), prefixes.end(), [&](const Candidate &candidate) {
        return single(candidate) && sentence.starts_with(candidate.text);
    });
    if (first == prefixes.end()) first = std::find_if(prefixes.begin(), prefixes.end(), single);
    if (first != prefixes.end()) append(*first);
}

std::filesystem::path persistenceDirectoryFor(const std::filesystem::path &database) {
    const auto pathStr = database.string();
    if (pathStr.empty() || pathStr == ":memory:") return {};
    // Keep persistent libime files beside user.db for real installations,
    // while avoiding polluting /tmp in unit tests that pass temp db paths.
    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path(ec);
    if (!ec && !tempDir.empty()) {
        const auto parent = database.parent_path();
        if (parent == tempDir) return {};
    }
    return database.parent_path() / "libime";
}

std::vector<std::filesystem::path> resolveExtraDictDirs(const std::filesystem::path &database,
                                                        std::vector<std::filesystem::path> explicitDirs) {
    if (!explicitDirs.empty()) return explicitDirs;
    std::vector<std::filesystem::path> dirs;
    const auto persistDir = persistenceDirectoryFor(database);
    if (!persistDir.empty()) {
        dirs.push_back(persistDir.parent_path() / "dicts");
        dirs.push_back(kSharedPinyinDirectory);
    }
    return dirs;
}

} // namespace

LanguageCore::LanguageCore(std::filesystem::path database,
                           std::filesystem::path systemDictionary,
                           std::vector<std::filesystem::path> extraDictDirs)
    : pinyin_(std::make_unique<PinyinEngine>(std::move(systemDictionary),
                                             persistenceDirectoryFor(database),
                                             resolveExtraDictDirs(database, std::move(extraDictDirs)))),
      lexicon_(std::make_unique<LexiconStore>(std::move(database))) {
    refreshUserLexicon();
}

LanguageCore::~LanguageCore() = default;

void LanguageCore::applyConfig(const ConfigSnapshot &config) {
    traditional_chinese_ = config.traditional_chinese;
    enable_emoji_ = config.enable_emoji;
    digit_policy_ = config.digit_policy;
    enable_quick_expressions_ = config.enable_quick_expressions;
    enable_english_completion_ = config.enable_english_completion;
    insert_spacing_ = config.insert_spacing;
    if (pinyin_) pinyin_->configure(config.pinyin_scheme, config.fuzzy_pinyin);
}

bool LanguageCore::ready() const { return pinyin_ && pinyin_->ready() && lexicon_->healthy(); }
LexiconStore &LanguageCore::lexicon() { return *lexicon_; }
const LexiconStore &LanguageCore::lexicon() const { return *lexicon_; }

void LanguageCore::refreshUserLexicon() {
    auto snapshot = lexicon_->snapshot();
    pinyin_->setPersistenceEnabled(snapshot.has_value());
    if (!snapshot) return;
    user_lexicon_index_.clear();
    blocked_pairs_.clear();

    const int64_t now = nowSeconds();
    for (auto &entry : snapshot->entries) {
        entry.reading = normalizeReading(entry.reading);
        if (entry.blocked) {
            blocked_pairs_.insert(pairKey(entry.reading, entry.output));
            continue;
        }
        user_lexicon_index_[entry.reading].push_back(entry);
    }
    for (auto &[reading, bucket] : user_lexicon_index_) {
        std::sort(bucket.begin(), bucket.end(), [now](const Lexeme &left, const Lexeme &right) {
            return lexemeBetter(left, right, now);
        });
    }

    syncLexemesToPinyinEngine(snapshot->entries);
    classifier_.setPreferences(snapshot->preferences);
    if (pinyin_->needsMigrationSave()) pinyin_->saveUserModel();
}

void LanguageCore::learnInMemory(std::string_view reading, std::string_view fullPinyin,
                                 std::string_view output, std::string_view scope,
                                 bool literal, const std::vector<std::string> &segments,
                                 bool addToUserDict, bool recordLexeme, double baseWeight) {
    const std::string normReading = normalizeReading(reading);
    if (normReading.empty()) return;
    classifier_.recordPreferenceInMemory(normReading, scope, literal);
    if (literal || output.empty()) return;

    bool entryPromoted = false;
    if (recordLexeme && isEligibleLearnedOutput(output)) {
        const double sanitizedWeight = std::isfinite(baseWeight) ? std::clamp(baseWeight, 0.0, 100.0) : 0.0;
        blocked_pairs_.erase(pairKey(normReading, output));
        auto &bucket = user_lexicon_index_[normReading];
        const int64_t now = nowSeconds();
        auto existing = std::find_if(bucket.begin(), bucket.end(), [&](const Lexeme &item) {
            return item.output == output;
        });
        if (existing != bucket.end()) {
            existing->select_count += 1;
            if (existing->negative_count > 0) existing->negative_count -= 1;
            existing->last_selected_at = now;
            existing->blocked = false;
            if (existing->kind == "learned") {
                existing->base_weight = std::max(existing->base_weight, sanitizedWeight);
            }
            entryPromoted = isCuratedLexeme(*existing) || isLearnedLexemePromoted(*existing, now);
        } else {
            Lexeme added;
            added.reading = normReading;
            added.output = std::string(output);
            added.kind = "learned";
            added.base_weight = sanitizedWeight;
            added.select_count = 1;
            added.last_selected_at = now;
            entryPromoted = isLearnedLexemePromoted(added, now);
            bucket.push_back(std::move(added));
        }
        std::sort(bucket.begin(), bucket.end(), [now](const Lexeme &left, const Lexeme &right) {
            return lexemeBetter(left, right, now);
        });
    }

    // Hold single-word probation picks out of HistoryBigram until promoted so one-time
    // choices do not bypass probation and hijack slot #1 immediately.
    const bool feedHistory = !recordLexeme || addToUserDict || entryPromoted || segments.size() >= 2;
    if (pinyin_ && feedHistory) {
        std::string resolvedPinyin(fullPinyin);
        if (addToUserDict && resolvedPinyin.empty()) resolvedPinyin = pinyin_->inferFullPinyin(normReading, output);
        pinyin_->learnWord(resolvedPinyin, output, segments, addToUserDict);
        if (addToUserDict) synced_user_dict_pairs_.insert(pairKey(normReading, output));
    }
}

void LanguageCore::learnHistory(std::string_view fullPinyin, std::string_view output,
                                const std::vector<std::string> &segments) {
    if (pinyin_) pinyin_->learnWord(fullPinyin, output, segments, false);
}

void LanguageCore::penalizeInMemory(std::string_view reading, std::string_view output) {
    const std::string normReading = normalizeReading(reading);
    if (normReading.empty() || output.empty()) return;
    const auto found = user_lexicon_index_.find(normReading);
    if (found == user_lexicon_index_.end()) return;
    auto &bucket = found->second;
    bool updated = false;
    for (auto &item : bucket) {
        if (item.output == output && item.kind == "learned" && !item.pinned && !item.blocked) {
            item.negative_count += 1;
            updated = true;
            break;
        }
    }
    if (updated) {
        const int64_t now = nowSeconds();
        std::sort(bucket.begin(), bucket.end(), [now](const Lexeme &left, const Lexeme &right) {
            return lexemeBetter(left, right, now);
        });
    }
}

void LanguageCore::forgetInMemory(std::string_view reading, std::string_view fullPinyin,
                                  std::string_view output) {
    const std::string normReading = normalizeReading(reading);
    if (normReading.empty() || output.empty()) return;
    const auto key = pairKey(normReading, output);
    blocked_pairs_.insert(key);
    synced_user_dict_pairs_.erase(key);
    user_dictionary_checked_ = false;

    if (const auto found = user_lexicon_index_.find(normReading); found != user_lexicon_index_.end()) {
        auto &bucket = found->second;
        bucket.erase(std::remove_if(bucket.begin(), bucket.end(), [&](const Lexeme &item) {
                         return item.output == output;
                     }),
                     bucket.end());
    }

    if (pinyin_) {
        std::string resolvedPinyin(fullPinyin);
        if (resolvedPinyin.empty()) resolvedPinyin = pinyin_->inferFullPinyin(normReading, output);
        pinyin_->forgetWord(resolvedPinyin, output);
    }
}

void LanguageCore::clearUserModel() {
    if (pinyin_) pinyin_->clearUserModel();
    synced_user_dict_pairs_.clear();
}

void LanguageCore::saveUserModel() const {
    if (pinyin_) pinyin_->saveUserModel();
}

bool LanguageCore::isCleanPinyinMatch(std::string_view reading, std::string_view output,
                                      std::string_view fullPinyin) const {
    if (!pinyin_) return false;
    return pinyin_->isCleanPinyinMatch(normalizeReading(reading), output, fullPinyin);
}

bool LanguageCore::hasLearnedLexeme(std::string_view reading, std::string_view output) const {
    const std::string normReading = normalizeReading(reading);
    const auto found = user_lexicon_index_.find(normReading);
    if (found == user_lexicon_index_.end()) return false;
    return std::any_of(found->second.begin(), found->second.end(), [&](const Lexeme &item) {
        return item.output == output && item.kind == "learned" && !item.blocked;
    });
}

bool LanguageCore::hasPromotedUserLexeme(std::string_view reading) const {
    const std::string normReading = normalizeReading(reading);
    const auto found = user_lexicon_index_.find(normReading);
    if (found == user_lexicon_index_.end()) return false;
    const int64_t now = nowSeconds();
    return std::any_of(found->second.begin(), found->second.end(), [now](const Lexeme &item) {
        return isPreferredLexeme(item, now);
    });
}

std::vector<Candidate> LanguageCore::predictNext(const std::vector<std::string> &recentWords, size_t limit,
                                                 std::string_view lastFullPinyin,
                                                 std::optional<bool> traditional) const {
    if (!pinyin_) return {};
    auto predicted = pinyin_->predict(recentWords, lastFullPinyin, limit);
    if (traditional.value_or(traditional_chinese_)) {
        for (auto &candidate : predicted) {
            if (candidate.canonical_text.empty()) candidate.canonical_text = candidate.text;
            candidate.text = opencc_.toTraditional(candidate.canonical_text);
        }
    }
    return predicted;
}

std::vector<std::string> LanguageCore::loadedDictionaries() const {
    return pinyin_ ? pinyin_->loadedDictionaries() : std::vector<std::string>{};
}

bool LanguageCore::isShuangpin() const { return pinyin_ && pinyin_->isShuangpin(); }

bool LanguageCore::acceptsShuangpinFinal(std::string_view prefix, char key) const {
    if (!isShuangpin() || prefix.empty()) return false;
    const auto separator = prefix.rfind('\'');
    if (separator != std::string_view::npos) prefix.remove_prefix(separator + 1);
    return prefix.size() % 2 == 1 && pinyin_->acceptsShuangpinFinal(prefix.back(), key);
}

bool LanguageCore::isSpecialInput(std::string_view input) const {
    return enable_quick_expressions_ && SpecialInputResolver::isVModeInput(input);
}

bool LanguageCore::isUModeCandidate(std::string_view input) const {
    return enable_quick_expressions_ && !isShuangpin() && UModeResolver::isUModeInput(input);
}

void LanguageCore::reloadExtraDictionaries() {
    if (pinyin_) pinyin_->reloadExtraDictionaries();
}

bool LanguageCore::prefersLiteral(std::string_view input, const InputContextFeatures &features) const {
    if (isSpecialInput(input)) return false;
    if (features.mode == InputMode::Auto && !InputClassifier::hasDeveloperStructure(input) &&
        hasPromotedUserLexeme(input)) return false;
    if (isUModeCandidate(input) && input.size() >= 3 && input[1] == 'x' &&
        std::all_of(input.begin() + 2, input.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
        return false;
    }
    return classifier_.prefersLiteral(input, features, isCompleteShuangpinSyllable(input));
}

bool LanguageCore::shouldAutoCommitLiteral(std::string_view input,
                                           const InputContextFeatures &features,
                                           const std::vector<Candidate> &) const {
    if (isSpecialInput(input)) return false;
    if (isUModeCandidate(input) && input.size() >= 2 && input[1] == 'x' &&
        std::all_of(input.begin() + 2, input.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
        return false;
    }
    return classifier_.shouldAutoCommitLiteral(input, features);
}

bool LanguageCore::startsRelativePath(std::string_view input, const InputContextFeatures &features) const {
    return features.mode == InputMode::Auto && InputClassifier::isDirectoryName(input) &&
           !isCompleteShuangpinSyllable(input) && !hasPromotedUserLexeme(input) &&
           !classifier_.hasLearnedChinesePreference(input, features);
}

bool LanguageCore::startsCodeIdentifier(std::string_view input, const InputContextFeatures &features,
                                        const Candidate &first, bool preserveShortcuts) const {
    if (features.mode != InputMode::Auto || input.empty()) return false;
    if (first.source == CandidateSource::Mixed) return true;
    if (first.literal) return first.text == input;
    if ((first.source != CandidateSource::Pinyin && first.source != CandidateSource::Continuation) ||
        hasPromotedUserLexeme(input) ||
        input.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos) return false;
    if (!preserveShortcuts || features.terminal) return true;
    return !isShuangpin() && InputClassifier::isAssignmentName(input) &&
           !classifier_.hasLearnedChinesePreference(input, features);
}

bool LanguageCore::shouldAppendDigit(std::string_view input, const InputContextFeatures &features) const {
    return digitAction(input, features, {}) != DigitAction::Select;
}

DigitAction LanguageCore::digitAction(std::string_view input, const InputContextFeatures &features,
                                      std::span<const Candidate> candidates) const {
    const auto *recommended = candidates.empty() ? nullptr : &candidates.front();
    if (recommended && (recommended->source == CandidateSource::UserCurated ||
                        recommended->source == CandidateSource::LearnedPromoted)) return DigitAction::Select;

    if (enable_quick_expressions_) {
        if (input == "v" && isShuangpin() && recommended && !recommended->literal && recommended->text != input) {
            return DigitAction::Select;
        }
        if (input == "v" || SpecialInputResolver::isVModeInput(input)) return DigitAction::AppendExpression;
        if (!isShuangpin() && input.starts_with("ux") &&
            std::all_of(input.begin() + 2, input.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
            return DigitAction::AppendExpression;
        }
    }
    // Keep expression keys, explicit word choices and Pinyin separators unambiguous.
    if (digit_policy_ != DigitPolicy::Smart && features.mode == InputMode::Auto && !input.empty() &&
        input.find_first_not_of("abcdefghijklmnopqrstuvwxyz") == std::string_view::npos) {
        if (digit_policy_ == DigitPolicy::Select || (recommended && recommended->source == CandidateSource::Special) ||
            (!recommended && hasPromotedUserLexeme(input))) return DigitAction::Select;
        return DigitAction::AppendLiteral;
    }
    if (!enable_quick_expressions_ && input == "v" && !isShuangpin() && features.mode == InputMode::Auto &&
        (recommended ? recommended->literal : !hasPromotedUserLexeme(input))) return DigitAction::AppendLiteral;
    if (!classifier_.shouldAppendDigit(input, features, isShuangpin(), candidates)) return DigitAction::Select;
    if (!recommended && hasPromotedUserLexeme(input)) return DigitAction::Select;
    if (!features.terminal && !features.code_context && (!recommended || !recommended->literal) &&
        isCompleteShuangpinSyllable(input)) return DigitAction::Select;
    return DigitAction::AppendLiteral;
}

CompositionQuery LanguageCore::query(std::string_view input, size_t limit,
                                     const InputContextFeatures &features,
                                     bool singleCharOnly, PinyinSession *session) const {
    CompositionQuery response;
    if (input.empty() || limit == 0) return response;

    const std::string raw(input);
    const std::string normRaw = normalizeReading(raw);
    const bool traditional = features.traditional_chinese.value_or(traditional_chinese_);
    response.segmented_preedit = raw;

    std::unordered_set<std::string> seen;
    const bool includeLiteral = InputClassifier::looksLikeLatinOrNumber(raw);

    // Handle v-mode (Chinese numbers, currency, dates, arithmetic) before pinyin.
    if (features.mode != InputMode::English && isSpecialInput(raw)) {
        response.special_mode = true;
        const auto appendRaw = [&] {
            if (response.candidates.size() < limit && seen.insert(raw).second) {
                response.candidates.push_back({raw, "原文", false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
            }
        };
        // Keep v-mode editable after a label. A subsequent operator still starts a calculation.
        if (features.mode == InputMode::Auto && features.after_version_label &&
            raw.find_first_not_of("0123456789.", 1) == std::string::npos) {
            appendRaw();
        }
        auto special = SpecialInputResolver::resolveVMode(raw);
        for (auto &candidate : special) {
            if (response.candidates.size() >= limit) break;
            candidate.canonical_text = candidate.text;
            candidate.source = CandidateSource::Special;
            if (seen.insert(candidate.canonical_text).second) response.candidates.push_back(std::move(candidate));
        }
        appendRaw();
        if (!response.candidates.empty()) response.top_sentence = response.candidates.front().text;
        return response;
    }

    // Handle full-pinyin u-mode (chaizi decomposition, Unicode hex, symbols) without
    // interfering with developer/English tokens such as "ubuntu" or "utils".
    const bool isUnicodeHex = isUModeCandidate(raw) && raw.size() >= 4 && raw[1] == 'x' &&
                              std::all_of(raw.begin() + 2, raw.end(), [](unsigned char ch) {
                                  return std::isxdigit(ch) != 0;
                              });
    if (features.mode != InputMode::English && isUModeCandidate(raw) &&
        (isUnicodeHex || !classifier_.prefersLiteral(raw, features))) {
        auto uCandidates = UModeResolver::resolve(raw, limit);
        if (!uCandidates.empty()) {
            response.special_mode = true;
            for (auto &candidate : uCandidates) {
                if (response.candidates.size() >= limit) break;
                candidate.canonical_text = candidate.text;
                candidate.source = CandidateSource::Special;
                if (seen.insert(candidate.canonical_text).second) response.candidates.push_back(std::move(candidate));
            }
            if (response.candidates.size() < limit && seen.insert(raw).second) {
                response.candidates.push_back({raw, "原文", false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
            }
            if (!response.candidates.empty()) response.top_sentence = response.candidates.front().text;
            return response;
        }
    }

    bool preferLiteral = includeLiteral && prefersLiteral(raw, features);
    const auto symbol = preferLiteral ? features.suggestedUnit(raw) : std::string_view{};
    const size_t convertedLimit = includeLiteral && !preferLiteral && limit > 1 ? limit - 1 : limit;

    // Decode pinyin first so user lexicon entries inherit full_pinyin and word_segments.
    const bool pinyinEligible = pinyin_ && pinyin_->ready() && pinyin_->acceptsInput(raw);
    const bool technicalMatch = pinyinEligible && symbol.empty() && features.mode == InputMode::Auto && !singleCharOnly &&
                                !isShuangpin() && ((preferLiteral && InputClassifier::isDeveloperWord(raw)) ||
                                                   (enable_english_completion_ && english_.hasBuiltinMatch(raw))) &&
                                !InputClassifier::hasCompletePinyinReading(raw);
    const int64_t now = nowSeconds();
    bool pinyinMatchedSentence = false;
    PinyinDecodeResult decoded;
    std::unordered_map<std::string, const Candidate *> decodedByText;
    if (pinyinEligible) {
        const auto entries = user_lexicon_index_.find(normRaw);
        const bool unlearned = entries == user_lexicon_index_.end();
        const bool ordinaryProse = !preferLiteral && features.mode != InputMode::English && !features.terminal &&
                                   !features.email && !features.url && !features.code_context;
        // A single past selection still belongs at #2. Respect stronger preferences and rejections.
        const bool canContinue = !features.previous_chinese_word.empty() && ordinaryProse && !singleCharOnly &&
            !features.quantity.active() && !technicalMatch &&
            (unlearned || std::ranges::none_of(entries->second, [now](const Lexeme &item) {
                return item.negative_count > 0 || isPreferredLexeme(item, now);
            }));
        decoded = pinyin_->decode(raw, session, canContinue ? features.previous_chinese_word : std::string_view{});
        if (ordinaryProse && unlearned && !singleCharOnly) {
            const bool mixed = features.mode == InputMode::Auto && enable_english_completion_ &&
                !isShuangpin() && !features.quantity.active() && !technicalMatch &&
                !classifier_.hasLearnedChinesePreference(raw, features) && offerMixedPinyin(raw, decoded);
            if (!mixed) pinyin_->recoverIncompleteSentence(raw, decoded, kLeadingSentenceCandidates);
        }
        pinyinMatchedSentence = !decoded.sentences.empty();
        if (technicalMatch && unlearned &&
            !classifier_.hasLearnedChinesePreference(raw, features)) {
            retainTechnicalAlternatives(decoded, raw, *pinyin_);
        }
        if (features.quantity.active() && ordinaryProse && unlearned) {
            features.quantity.rank(decoded, *pinyin_, raw);
        }
        response.syllable_boundaries = std::move(decoded.syllable_boundaries);
        if (!decoded.top_sentence.empty() &&
            (blocked_pairs_.empty() || !isBlocked(normRaw, decoded.top_sentence))) {
            response.top_sentence = traditional ? opencc_.toTraditional(decoded.top_sentence)
                                                : std::move(decoded.top_sentence);
        }
        decodedByText.reserve(decoded.sentences.size());
        for (const auto &sentence : decoded.sentences) {
            if (sentence.consumed_input != raw.size()) continue;
            const std::string &canonical = sentence.canonical_text.empty() ? sentence.text : sentence.canonical_text;
            decodedByText.try_emplace(canonical, &sentence);
        }
    }

    auto matchedUser = collectUserLexemes(raw, singleCharOnly, decodedByText, now);
    if (!matchedUser.demoted_outputs.empty() && !decoded.sentences.empty()) {
        // Sink reading-specific penalized candidates below normal decoded sentences
        // without destructively wiping their global HistoryBigram statistics.
        std::stable_partition(decoded.sentences.begin(), decoded.sentences.end(), [&](const Candidate &item) {
            const std::string &canonical = item.canonical_text.empty() ? item.text : item.canonical_text;
            return !matchedUser.demoted_outputs.contains(canonical);
        });
        response.top_sentence.clear();
    }

    const auto append = [&](Candidate candidate) {
        if (response.candidates.size() >= convertedLimit) return false;
        const std::string canonical = candidate.canonical_text.empty() ? candidate.text : candidate.canonical_text;
        if (!candidate.literal && !blocked_pairs_.empty() &&
            isBlocked(std::string_view(normRaw).substr(0, candidate.consumed_input), canonical)) return false;
        if (!seen.insert(canonical).second) return false;
        candidate.canonical_text = canonical;
        if (!candidate.literal && traditional) {
            candidate.text = opencc_.toTraditional(canonical);
        }
        response.candidates.push_back(std::move(candidate));
        return true;
    };

    using Vocabulary = EnglishCompleter::Vocabulary;
    const auto appendEnglishCompletions = [&](size_t maxCompletions, Vocabulary vocabulary = Vocabulary::All) {
        if (!enable_english_completion_ || singleCharOnly || raw.size() < 3) return;
        for (auto &item : english_.complete(raw, maxCompletions, vocabulary)) {
            item.canonical_text = item.text;
            item.source = CandidateSource::Literal;
            append(std::move(item));
        }
    };

    if (!symbol.empty()) {
        // Preserve typed case. For example, let the user choose GB without silently changing gb.
        append({raw, "单位", false, true, raw.size(), {}, {}, raw, CandidateSource::Quantity});
        if (symbol != raw) {
            append({std::string(symbol), "单位", false, true, raw.size(), {}, {}, {}, CandidateSource::Quantity});
        }
        response.top_sentence = raw;
    } else if (preferLiteral) {
        const char *tag = InputClassifier::hasDeveloperStructure(raw) ? "代码"
                        : InputClassifier::isDeveloperWord(raw)       ? "开发词"
                                                                      : "个人英文";
        append({raw, tag, false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
        appendEnglishCompletions(3);
    }

    for (auto &curated : matchedUser.curated) append(std::move(curated));
    for (auto &promoted : matchedUser.promoted_learned) append(std::move(promoted));

    if (pinyinEligible) {
        const bool strongEnglishMatch = !preferLiteral && features.mode == InputMode::Auto &&
                                        enable_english_completion_ && !singleCharOnly &&
                                        (features.subcommands.contains(raw) || technicalMatch) &&
                                        !hasPromotedUserLexeme(raw) &&
                                        !classifier_.hasLearnedChinesePreference(raw, features);

        if (!preferLiteral && features.mode == InputMode::Auto && includeLiteral &&
            (!pinyinMatchedSentence || strongEnglishMatch)) {
            preferLiteral = true;
            append({raw, features.terminal ? "终端原文" : "原文", false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
            appendEnglishCompletions(4, pinyinMatchedSentence ? Vocabulary::Builtin : Vocabulary::All);
        }

        if (singleCharOnly) {
            for (const auto &sentence : decoded.sentences) {
                const std::string_view canonical = sentence.canonical_text.empty() ? sentence.text : sentence.canonical_text;
                if (fcitx::utf8::length(canonical) == 1) append(sentence);
            }
            for (const auto &prefix : decoded.prefixes) {
                const std::string_view canonical = prefix.canonical_text.empty() ? prefix.text : prefix.canonical_text;
                if (fcitx::utf8::length(canonical) == 1) append(prefix);
            }
        } else {
            const auto quickExpressions = enable_quick_expressions_ && !preferLiteral
                ? SpecialInputResolver::resolveQuickExpressions(raw)
                : std::vector<Candidate>{};
            const auto emojis = enable_emoji_ && !preferLiteral
                ? SpecialInputResolver::resolveEmoji(raw)
                : std::vector<Candidate>{};

            const auto preferredSentences = std::min(kPreferredSentenceCandidates, decoded.sentences.size());
            const auto preferredPrefixes = std::min(kPreferredPrefixCandidates, decoded.prefixes.size());

            // A technical prefix can also be a valid Shuangpin reading. Keep
            // both leading Chinese choices and offer at most one completion.
            const bool suggestTechnicalWord = features.mode == InputMode::Auto && !preferLiteral &&
                enable_english_completion_ && raw.size() >= kMinShuangpinCompletionLength &&
                includeLiteral && isShuangpin() && response.candidates.empty() &&
                !classifier_.hasLearnedChinesePreference(raw, features);
            size_t appended = 0;
            const auto appendSentences = [&](size_t stop) {
                while (appended < stop) {
                    append(decoded.sentences[appended++]);
                    if (suggestTechnicalWord && appended == 2 && response.candidates.size() == 2) {
                        appendEnglishCompletions(1, Vocabulary::Technical);
                    }
                }
            };
            if (raw.size() >= kLongPinyinInputLength && !decoded.prefixes.empty()) {
                // Keep the strongest whole sentences before first-segment correction prefixes.
                appendSentences(std::min(kLeadingSentenceCandidates, preferredSentences));
                const std::string_view top = decoded.sentences.empty() ? std::string_view{} : decoded.sentences.front().text;
                appendLeadingPrefixes(decoded.prefixes, top, append);
            } else if (!quickExpressions.empty() || !emojis.empty()) {
                // Keep top 3 single-character homophones before emojis (e.g. hua -> 花/画/话/🌸/🌹),
                // while surfacing quick expressions and multi-character emojis right after #1.
                const bool singleCharEmojiOnly = quickExpressions.empty() && !emojis.empty() &&
                                                 preferredSentences > 0 &&
                                                 fcitx::utf8::length(decoded.sentences.front().canonical_text.empty()
                                                                         ? decoded.sentences.front().text
                                                                         : decoded.sentences.front().canonical_text) == 1;
                appendSentences(std::min<size_t>(singleCharEmojiOnly ? 3 : 1, preferredSentences));
                for (auto expr : quickExpressions) {
                    expr.canonical_text = expr.text;
                    expr.source = CandidateSource::Special;
                    append(std::move(expr));
                }
                for (auto emoji : emojis) {
                    emoji.canonical_text = emoji.text;
                    emoji.source = CandidateSource::Special;
                    append(std::move(emoji));
                }
            }

            appendSentences(preferredSentences);
            for (size_t index = 0; index < preferredPrefixes; ++index) append(decoded.prefixes[index]);
            appendSentences(decoded.sentences.size());
            for (size_t index = preferredPrefixes; index < decoded.prefixes.size(); ++index) append(decoded.prefixes[index]);
        }
    } else if (enable_quick_expressions_ && !preferLiteral) {
        for (auto expr : SpecialInputResolver::resolveQuickExpressions(raw)) {
            expr.canonical_text = expr.text;
            expr.source = CandidateSource::Special;
            append(std::move(expr));
        }
    }

    // Surface at most one probation learned entry at slot #2 without hijacking slot #1.
    if (!preferLiteral && !singleCharOnly && matchedUser.probation_learned && convertedLimit >= 2) {
        auto probation = std::move(*matchedUser.probation_learned);
        const std::string canonical = probation.canonical_text.empty() ? probation.text : probation.canonical_text;
        if (!isBlocked(normRaw, canonical)) {
            const auto existing = std::find_if(response.candidates.begin(), response.candidates.end(),
                                               [&](const Candidate &item) { return item.canonical_text == canonical; });
            if (existing != response.candidates.end()) {
                const size_t pos = static_cast<size_t>(std::distance(response.candidates.begin(), existing));
                if (pos >= 2) {
                    Candidate moved = std::move(*existing);
                    moved.source = CandidateSource::LearnedProbation;
                    response.candidates.erase(existing);
                    response.candidates.insert(response.candidates.begin() + 1, std::move(moved));
                } else if (pos == 1) {
                    existing->source = CandidateSource::LearnedProbation;
                }
            } else if (!response.candidates.empty()) {
                probation.canonical_text = canonical;
                if (traditional) probation.text = opencc_.toTraditional(canonical);
                if (response.candidates.size() >= convertedLimit) response.candidates.pop_back();
                response.candidates.insert(response.candidates.begin() + 1, std::move(probation));
                seen.insert(canonical);
            }
        }
    }

    if (!preferLiteral && !pinyinMatchedSentence && includeLiteral) {
        appendEnglishCompletions(4);
    }

    if (includeLiteral && seen.insert(raw).second && response.candidates.size() < limit) {
        response.candidates.push_back({raw, preferLiteral ? "代码" : "原文", false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
    }
    if (response.candidates.empty()) {
        response.candidates.push_back({raw, "原文", false, true, raw.size(), {}, {}, raw, CandidateSource::Literal});
    }
    if (response.top_sentence.empty() && pinyinMatchedSentence) {
        response.top_sentence = response.candidates.front().text;
    }
    if (!response.candidates.front().literal && !decoded.segmented_preedit.empty()) {
        response.segmented_preedit = std::move(decoded.segmented_preedit);
    }
    return response;
}

std::vector<Candidate> LanguageCore::candidates(std::string_view input, size_t limit,
                                                const InputContextFeatures &features) const {
    return query(input, limit, features).candidates;
}

std::optional<CompositionAdvance> advanceComposition(std::string_view composedText,
                                                     std::string_view input,
                                                     const Candidate &candidate) {
    if (candidate.consumed_input == 0 || candidate.consumed_input > input.size()) return std::nullopt;
    if (candidate.literal && candidate.consumed_input != input.size()) return std::nullopt;
    CompositionAdvance result;
    result.composed_text = std::string(composedText) + candidate.text;
    // Keep explicit separators with the selected reading so undo recovers them.
    const auto remainder = input.find_first_not_of('\'', candidate.consumed_input);
    result.selected_reading = std::string(input.substr(0, remainder));
    if (remainder != std::string_view::npos) result.remaining_input = input.substr(remainder);
    result.complete = result.remaining_input.empty();
    return result;
}

std::string LanguageCore::normalizeForCommit(std::string_view text) const {
    std::string result;
    result.reserve(text.size());
    bool previousSpace = false;
    for (unsigned char character : text) {
        if (std::isspace(character)) {
            if (!previousSpace && !result.empty()) result.push_back(' ');
            previousSpace = true;
        } else {
            result.push_back(static_cast<char>(character));
            previousSpace = false;
        }
    }
    while (!result.empty() && result.back() == ' ') result.pop_back();
    return result;
}

bool LanguageCore::isBlocked(std::string_view reading, std::string_view output) const {
    return blocked_pairs_.contains(pairKey(reading, output));
}

LanguageCore::MatchedUserLexemes LanguageCore::collectUserLexemes(
    std::string_view raw, bool singleCharOnly,
    const std::unordered_map<std::string, const Candidate *> &decodedByText,
    int64_t now) const {
    MatchedUserLexemes result;
    const auto found = user_lexicon_index_.find(normalizeReading(raw));
    if (found == user_lexicon_index_.end()) return result;

    double bestProbationScore = 0.0;
    for (const auto &entry : found->second) {
        if (entry.blocked) continue;
        const bool curated = isCuratedLexeme(entry);
        const bool isPhraseKind = entry.kind == "manual" || entry.kind == "replacement";
        const std::string output = isPhraseKind ? SpecialInputResolver::expandPhraseMacros(entry.output)
                                                : entry.output;
        if (singleCharOnly && fcitx::utf8::length(output) != 1) continue;

        const bool isDynamicPhrase = isPhraseKind && output != entry.output;
        const bool isLiteralEntry = output == raw;

        std::string fullPinyin;
        std::vector<std::string> wordSegments;
        if (const auto it = decodedByText.find(output); it != decodedByText.end()) {
            fullPinyin = it->second->full_pinyin;
            wordSegments = it->second->word_segments;
        }

        if (curated) {
            const char *tag = isDynamicPhrase            ? "短语"
                            : entry.kind == "replacement" ? "短语"
                            : isLiteralEntry             ? "个人英文"
                            : entry.pinned               ? "固定词"
                                                         : "个人词库";
            result.curated.push_back({output, tag, entry.pinned, isLiteralEntry, raw.size(),
                                      std::move(fullPinyin), std::move(wordSegments), output,
                                      CandidateSource::UserCurated});
            continue;
        }

        if (!isEligibleLearnedOutput(output)) continue;
        const double score = learnedLexemeEffectiveScore(entry, now);
        if (isLearnedLexemePromoted(entry, now)) {
            result.promoted_learned.push_back({output, "个人词库", false, false, raw.size(),
                                               std::move(fullPinyin), std::move(wordSegments), output,
                                               CandidateSource::LearnedPromoted});
        } else if (isLearnedLexemeProbation(entry, now) && score > bestProbationScore) {
            bestProbationScore = score;
            result.probation_learned = Candidate{output, "个人词库", false, false, raw.size(),
                                                 std::move(fullPinyin), std::move(wordSegments), output,
                                                 CandidateSource::LearnedProbation};
        } else if (entry.negative_count > 0) {
            result.demoted_outputs.insert(output);
        }
    }
    return result;
}

bool LanguageCore::isCompleteShuangpinSyllable(std::string_view input) const {
    return input.size() == 2 && pinyin_ && pinyin_->acceptsShuangpinFinal(input[0], input[1]);
}

void LanguageCore::syncLexemesToPinyinEngine(const std::vector<Lexeme> &entries) {
    const int64_t now = nowSeconds();
    std::unordered_set<std::string> eligible;
    std::vector<PinyinUserWord> words;
    for (const auto &entry : entries) {
        if (entry.blocked || entry.output == entry.reading) continue;
        const bool curated = isCuratedLexeme(entry);
        if (!curated && (!isEligibleLearnedOutput(entry.output) || !isLearnedLexemePromoted(entry, now))) continue;
        words.push_back({entry.reading, entry.output, curated});
        eligible.insert(pairKey(entry.reading, entry.output));
    }
    if (user_dictionary_checked_ && eligible == synced_user_dict_pairs_) return;
    pinyin_->reconcileUserDictionary(words);
    user_dictionary_checked_ = true;
    synced_user_dict_pairs_ = std::move(eligible);
}

} // namespace modernime
