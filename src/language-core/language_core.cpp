#include "language-core/language_core.h"

#include "language-core/lexicon_store.h"

#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <unordered_set>

namespace modernime {
namespace {

constexpr size_t kLongPinyinInputLength = 12;
constexpr size_t kLeadingSentenceCandidates = 3;
constexpr size_t kPreferredSentenceCandidates = 12;
constexpr size_t kPreferredPrefixCandidates = 6;

std::string pairKey(std::string_view reading, std::string_view output) {
    std::string key;
    key.reserve(reading.size() + 1 + output.size());
    key.append(reading);
    key.push_back('\0');
    key.append(output);
    return key;
}

bool lexemeBetter(const Lexeme &left, const Lexeme &right) {
    if (left.pinned != right.pinned) return left.pinned;
    const bool leftManual = left.kind == "manual";
    const bool rightManual = right.kind == "manual";
    if (leftManual != rightManual) return leftManual;
    if (left.select_count != right.select_count) return left.select_count > right.select_count;
    if (left.last_selected_at != right.last_selected_at) return left.last_selected_at > right.last_selected_at;
    if (left.base_weight != right.base_weight) return left.base_weight > right.base_weight;
    return left.output < right.output;
}

void appendLeadingPrefixes(const std::vector<Candidate> &prefixes, const auto &append) {
    append(prefixes.front());
    const auto firstSingle = std::find_if(prefixes.begin(), prefixes.end(), [](const Candidate &candidate) {
        return fcitx::utf8::length(candidate.text) == 1;
    });
    if (firstSingle != prefixes.begin() && firstSingle != prefixes.end()) append(*firstSingle);
    else if (prefixes.size() > 1) append(prefixes[1]);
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
        dirs.push_back("/usr/share/fcitx5/pinyin/dictionaries");
    }
    return dirs;
}

int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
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
    enable_quick_expressions_ = config.enable_quick_expressions;
    enable_english_completion_ = config.enable_english_completion;
    if (pinyin_) pinyin_->configure(config.pinyin_scheme, config.fuzzy_pinyin);
}

bool LanguageCore::ready() const { return pinyin_ && pinyin_->ready() && lexicon_->healthy(); }
LexiconStore &LanguageCore::lexicon() { return *lexicon_; }
const LexiconStore &LanguageCore::lexicon() const { return *lexicon_; }

void LanguageCore::refreshUserLexicon() {
    auto entries = lexicon_->list();
    user_lexicon_index_.clear();
    blocked_pairs_.clear();

    size_t learnedCount = 0;
    for (auto &entry : entries) {
        if (entry.kind == "learned") ++learnedCount;
        if (entry.blocked) {
            blocked_pairs_.insert(pairKey(entry.reading, entry.output));
            continue;
        }
        user_lexicon_index_[entry.reading].push_back(entry);
    }
    for (auto &[reading, bucket] : user_lexicon_index_) {
        std::sort(bucket.begin(), bucket.end(), lexemeBetter);
    }

    if (last_learned_count_ > 0 && learnedCount == 0 && pinyin_) {
        // Clear libime user model when the user cleared learned history.
        pinyin_->clearUserModel();
        synced_user_dict_pairs_.clear();
    }
    last_learned_count_ = learnedCount;
    syncLexemesToPinyinEngine(entries);

    classifier_.setPreferences(lexicon_->inputPreferences());
}

void LanguageCore::learnInMemory(std::string_view reading, std::string_view fullPinyin,
                                 std::string_view output, std::string_view scope,
                                 bool literal, const std::vector<std::string> &segments) {
    if (reading.empty()) return;
    classifier_.recordPreferenceInMemory(reading, scope, literal);
    if (literal || output.empty()) return;

    blocked_pairs_.erase(pairKey(reading, output));
    auto &bucket = user_lexicon_index_[std::string(reading)];
    const auto now = nowSeconds();
    auto existing = std::find_if(bucket.begin(), bucket.end(), [&](const Lexeme &item) {
        return item.output == output;
    });
    if (existing != bucket.end()) {
        existing->select_count += 1;
        existing->last_selected_at = now;
        existing->blocked = false;
    } else {
        Lexeme added;
        added.reading = std::string(reading);
        added.output = std::string(output);
        added.kind = "learned";
        added.select_count = 1;
        added.last_selected_at = now;
        bucket.push_back(std::move(added));
        ++last_learned_count_;
    }
    std::sort(bucket.begin(), bucket.end(), lexemeBetter);

    if (pinyin_) {
        std::string resolvedPinyin(fullPinyin);
        if (resolvedPinyin.empty()) resolvedPinyin = pinyin_->inferFullPinyin(reading, output);
        pinyin_->learnWord(resolvedPinyin, output, segments);
        synced_user_dict_pairs_.insert(pairKey(reading, output));
    }
}

void LanguageCore::forgetInMemory(std::string_view reading, std::string_view fullPinyin,
                                  std::string_view output) {
    if (reading.empty() || output.empty()) return;
    const auto key = pairKey(reading, output);
    blocked_pairs_.insert(key);
    synced_user_dict_pairs_.erase(key);

    if (const auto found = user_lexicon_index_.find(std::string(reading)); found != user_lexicon_index_.end()) {
        auto &bucket = found->second;
        bucket.erase(std::remove_if(bucket.begin(), bucket.end(), [&](const Lexeme &item) {
                         return item.output == output;
                     }),
                     bucket.end());
    }

    if (pinyin_) {
        std::string resolvedPinyin(fullPinyin);
        if (resolvedPinyin.empty()) resolvedPinyin = pinyin_->inferFullPinyin(reading, output);
        pinyin_->forgetWord(resolvedPinyin, output);
    }
}

void LanguageCore::saveUserModel() const {
    if (pinyin_) pinyin_->saveUserModel();
}

std::vector<Candidate> LanguageCore::predictNext(const std::vector<std::string> &recentWords, size_t limit) const {
    if (!pinyin_) return {};
    auto predicted = pinyin_->predict(recentWords, limit);
    if (traditional_chinese_) {
        for (auto &candidate : predicted) candidate.text = opencc_.toTraditional(candidate.text);
    }
    return predicted;
}

std::vector<std::string> LanguageCore::loadedDictionaries() const {
    return pinyin_ ? pinyin_->loadedDictionaries() : std::vector<std::string>{};
}

bool LanguageCore::isShuangpin() const { return pinyin_ && pinyin_->isShuangpin(); }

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
    if (isUModeCandidate(input) && input.size() >= 3 && input[1] == 'x' &&
        std::all_of(input.begin() + 2, input.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
        return false;
    }
    return classifier_.prefersLiteral(input, features);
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

bool LanguageCore::knownDeveloperWord(std::string_view input) const {
    return InputClassifier::isDeveloperWord(input);
}

bool LanguageCore::shouldAppendDigit(std::string_view input, const InputContextFeatures &features) const {
    if (enable_quick_expressions_ && (input == "v" || SpecialInputResolver::isVModeInput(input))) return true;
    if (enable_quick_expressions_ && !isShuangpin() && input.size() >= 2 && input[0] == 'u' && input[1] == 'x' &&
        std::all_of(input.begin() + 2, input.end(), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
        return true;
    }
    return classifier_.shouldAppendDigit(input, features);
}

CompositionQuery LanguageCore::query(std::string_view input, size_t limit,
                                     const InputContextFeatures &features,
                                     bool singleCharOnly) const {
    CompositionQuery response;
    if (input.empty() || limit == 0) return response;

    const std::string raw(input);
    response.segmented_preedit = raw;

    std::unordered_set<std::string> seen;
    const bool includeLiteral = InputClassifier::looksLikeLatinOrNumber(raw);

    // Handle v-mode (Chinese numbers, currency, dates, arithmetic) before pinyin.
    if (features.mode != InputMode::English && isSpecialInput(raw)) {
        response.special_mode = true;
        auto special = SpecialInputResolver::resolveVMode(raw);
        for (auto &candidate : special) {
            if (response.candidates.size() >= limit) break;
            if (seen.insert(candidate.text).second) response.candidates.push_back(std::move(candidate));
        }
        if (response.candidates.size() < limit && seen.insert(raw).second) {
            response.candidates.push_back({raw, "原文", false, true, raw.size()});
        }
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
                if (seen.insert(candidate.text).second) response.candidates.push_back(std::move(candidate));
            }
            if (response.candidates.size() < limit && seen.insert(raw).second) {
                response.candidates.push_back({raw, "原文", false, true, raw.size()});
            }
            if (!response.candidates.empty()) response.top_sentence = response.candidates.front().text;
            return response;
        }
    }

    bool preferLiteral = includeLiteral && prefersLiteral(raw, features);
    const size_t convertedLimit = includeLiteral && !preferLiteral && limit > 1 ? limit - 1 : limit;

    const auto append = [&](Candidate candidate) {
        if (response.candidates.size() >= convertedLimit) return false;
        if (!candidate.literal && isBlocked(raw, candidate.text)) return false;
        if (!candidate.literal && traditional_chinese_) {
            candidate.text = opencc_.toTraditional(candidate.text);
        }
        if (!seen.insert(candidate.text).second) return false;
        response.candidates.push_back(std::move(candidate));
        return true;
    };

    const auto appendEnglishCompletions = [&](size_t maxCompletions, uint16_t minPriority = 0) {
        if (!enable_english_completion_ || singleCharOnly || raw.size() < 3) return;
        for (auto &item : english_.complete(raw, maxCompletions, minPriority)) {
            append(std::move(item));
        }
    };

    if (preferLiteral) {
        const char *tag = InputClassifier::hasDeveloperStructure(raw) ? "代码"
                        : InputClassifier::isDeveloperWord(raw)       ? "开发词"
                                                                      : "个人英文";
        append({raw, tag, false, true, raw.size()});
        appendEnglishCompletions(3);
    }

    appendUserLexiconMatches(raw, singleCharOnly, append);

    const bool pinyinEligible = InputClassifier::isPinyinInput(raw) && pinyin_ && pinyin_->ready();
    bool pinyinMatchedSentence = false;
    if (pinyinEligible) {
        auto decoded = pinyin_->decode(raw);
        pinyinMatchedSentence = !decoded.sentences.empty();
        if (!decoded.segmented_preedit.empty()) response.segmented_preedit = std::move(decoded.segmented_preedit);
        if (!decoded.top_sentence.empty()) {
            response.top_sentence = traditional_chinese_ ? opencc_.toTraditional(decoded.top_sentence)
                                                         : std::move(decoded.top_sentence);
        }

        const bool strongEnglishPrefix = !preferLiteral && features.mode == InputMode::Auto &&
                                         enable_english_completion_ && !singleCharOnly && raw.size() >= 4 &&
                                         !user_lexicon_index_.contains(raw) &&
                                         !classifier_.hasLearnedChinesePreference(raw, features) &&
                                         !InputClassifier::hasCompletePinyinReading(raw) &&
                                         !english_.complete(raw, 1, 160).empty();

        if (!preferLiteral && features.mode == InputMode::Auto && includeLiteral &&
            (decoded.sentences.empty() || strongEnglishPrefix)) {
            preferLiteral = true;
            append({raw, features.terminal ? "终端原文" : "原文", false, true, raw.size()});
            appendEnglishCompletions(4, decoded.sentences.empty() ? 0 : 160);
        }

        if (singleCharOnly) {
            for (const auto &sentence : decoded.sentences) {
                if (fcitx::utf8::length(sentence.text) == 1) append(sentence);
            }
            for (const auto &prefix : decoded.prefixes) {
                if (fcitx::utf8::length(prefix.text) == 1) append(prefix);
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

            size_t leadingSentences = 0;
            if (raw.size() >= kLongPinyinInputLength && !decoded.prefixes.empty()) {
                // Keep the strongest whole sentences before first-segment correction prefixes.
                leadingSentences = std::min(kLeadingSentenceCandidates, preferredSentences);
                for (size_t index = 0; index < leadingSentences; ++index) append(decoded.sentences[index]);
                appendLeadingPrefixes(decoded.prefixes, append);
            } else if (!quickExpressions.empty() || !emojis.empty()) {
                // Keep the primary pinyin match first, then surface dynamic expressions or emojis on page 1.
                leadingSentences = std::min<size_t>(1, preferredSentences);
                for (size_t index = 0; index < leadingSentences; ++index) append(decoded.sentences[index]);
                for (const auto &expr : quickExpressions) append(expr);
                for (const auto &emoji : emojis) append(emoji);
            }

            for (size_t index = leadingSentences; index < preferredSentences; ++index) append(decoded.sentences[index]);
            for (size_t index = 0; index < preferredPrefixes; ++index) append(decoded.prefixes[index]);
            for (size_t index = preferredSentences; index < decoded.sentences.size(); ++index) append(decoded.sentences[index]);
            for (size_t index = preferredPrefixes; index < decoded.prefixes.size(); ++index) append(decoded.prefixes[index]);
        }
    } else if (enable_quick_expressions_ && !preferLiteral) {
        for (const auto &expr : SpecialInputResolver::resolveQuickExpressions(raw)) append(expr);
    }

    if (!preferLiteral && !pinyinMatchedSentence && includeLiteral) {
        appendEnglishCompletions(4);
    }

    if (includeLiteral && seen.insert(raw).second && response.candidates.size() < limit) {
        response.candidates.push_back({raw, preferLiteral ? "代码" : "原文", false, true, raw.size()});
    }
    if (response.candidates.empty()) {
        response.candidates.push_back({raw, "原文", false, true, raw.size()});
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
    CompositionAdvance result;
    result.composed_text = std::string(composedText) + candidate.text;
    result.selected_reading = std::string(input.substr(0, candidate.consumed_input));
    result.remaining_input = input.substr(candidate.consumed_input);
    while (!result.remaining_input.empty() && result.remaining_input.front() == '\'') {
        // Keep explicit syllable separators in the learned full reading even
        // though the next candidate round must not start with one.
        result.selected_reading.push_back('\'');
        result.remaining_input.erase(0, 1);
    }
    result.complete = candidate.literal || result.remaining_input.empty();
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

std::string LanguageCore::convertOutputScript(std::string_view text, bool forceTraditional) const {
    if (!forceTraditional && !traditional_chinese_) return std::string(text);
    return opencc_.toTraditional(text);
}

bool LanguageCore::isBlocked(std::string_view reading, std::string_view output) const {
    return blocked_pairs_.contains(pairKey(reading, output));
}

void LanguageCore::appendUserLexiconMatches(std::string_view raw, bool singleCharOnly, const auto &append) const {
    const auto found = user_lexicon_index_.find(std::string(raw));
    if (found == user_lexicon_index_.end()) return;
    for (const auto &entry : found->second) {
        const bool isPhraseKind = entry.kind == "manual" || entry.kind == "replacement";
        const std::string output = isPhraseKind ? SpecialInputResolver::expandPhraseMacros(entry.output)
                                                : entry.output;
        if (singleCharOnly && fcitx::utf8::length(output) != 1) continue;
        const bool isDynamicPhrase = isPhraseKind && output != entry.output;
        const bool isLiteralEntry = output == raw;
        const char *tag = isDynamicPhrase            ? "短语"
                        : entry.kind == "replacement" ? "短语"
                        : isLiteralEntry             ? "个人英文"
                        : entry.pinned               ? "固定词"
                                                     : "个人词库";
        append({output, tag, entry.pinned, isLiteralEntry, raw.size()});
    }
}

void LanguageCore::syncLexemesToPinyinEngine(const std::vector<Lexeme> &entries) {
    if (!pinyin_) return;
    for (const auto &entry : entries) {
        const auto key = pairKey(entry.reading, entry.output);
        if (entry.blocked) {
            if (synced_user_dict_pairs_.erase(key) > 0) {
                pinyin_->forgetWord(pinyin_->inferFullPinyin(entry.reading, entry.output), entry.output);
            }
            continue;
        }
        if (entry.output == entry.reading) continue;
        if (!synced_user_dict_pairs_.insert(key).second) continue;
        pinyin_->syncUserLexeme(entry.reading, entry.output);
    }
}

} // namespace modernime
