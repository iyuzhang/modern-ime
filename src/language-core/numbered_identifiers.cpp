#include "language-core/input_classifier.h"

#include <algorithm>

namespace modernime {
namespace {

bool isNumberedName(std::string_view input, std::span<const Candidate> candidates) {
    // A solitary, verbatim candidate has no alternatives to select.
    if (candidates.size() == 1 && candidates.front().source == CandidateSource::Literal &&
        candidates.front().text == input) return true;
    static constexpr std::string_view programs[]{
        "clang", "cpp", "gcc", "glib", "gnome", "gtk", "java", "jdk", "jre", "kde", "lib", "linux", "llvm",
        "mips", "opencv", "opengl", "openssl", "perl", "php", "pip", "riscv", "ruby", "usb", "webgl", "wifi",
    };
    if (std::ranges::find(programs, input) != std::end(programs)) return true;

    // Protect complete readings and one-word abbreviations such as libai and libcx.
    if (input.size() < 5 || !input.starts_with("lib") || input.find('\'') != std::string_view::npos ||
        InputClassifier::hasCompletePinyinReading(input)) return false;
    return !candidates.empty() && std::ranges::none_of(candidates, [input](const Candidate &candidate) {
        return !candidate.literal && candidate.consumed_input == input.size() && candidate.word_segments.size() == 1;
    });
}

} // namespace

bool InputClassifier::shouldAppendDigit(std::string_view input, const InputContextFeatures &features,
                                        bool shuangpin, std::span<const Candidate> candidates) const {
    if (features.mode != InputMode::Auto || input.empty()) return false;
    if (features.code_context || hasDeveloperStructure(input)) return true;
    const bool architecture = input == "aarch" || input == "arm";
    if (architecture || input == "md" || input == "amd" || input == "sqlite") {
        if (features.terminal || input == "sqlite" || (architecture && !shuangpin)) {
            return !hasLearnedChinesePreference(input, features);
        }
        // Require explicit English intent for common initials and ambiguous Shuangpin readings.
        return learnedLiteralPreference(input, features, PreferenceRule::RepeatedLiteral).value_or(false);
    }

    static constexpr std::string_view kVersionedPrefixes[]{
        "css", "ecma", "es", "fcitx", "gpt", "html", "http", "https", "ipv", "llama", "node",
        "npm", "python", "qt", "sha", "tls", "utf", "vue",
    };
    if (std::ranges::find(kVersionedPrefixes, input) != std::end(kVersionedPrefixes)) {
        // Keep version numbers available after a single accidental Chinese selection.
        return learnedLiteralPreference(input, features, PreferenceRule::RepeatedChinese).value_or(true);
    }
    return !shuangpin && isNumberedName(input, candidates) && !hasLearnedChinesePreference(input, features);
}

bool InputClassifier::followsVersionLabel(std::string_view before) {
    if (before.size() > 64) before.remove_prefix(before.size() - 64);
    while (before.ends_with(' ')) before.remove_suffix(1);
    if (before.ends_with(':') || before.ends_with('=') || before.ends_with("：")) {
        before.remove_suffix(before.ends_with("：") ? std::string_view("：").size() : 1);
        while (before.ends_with(' ')) before.remove_suffix(1);
    }
    static constexpr std::string_view labels[]{
        "版本", "版本号", "版本號", "发行版", "發行版", "标签", "標籤",
        "更新到", "更新至", "升级到", "升级至", "升級到", "升級至", "降级到", "降級到",
        "回退到", "回滚到", "回滾到", "切换到", "切換到", "切换至", "切換至",
    };
    for (const std::string_view suffix : {"为", "為", "是"}) {
        if (before.ends_with(suffix)) {
            before.remove_suffix(suffix.size());
            if (before.ends_with("版")) return true;
            break;
        }
    }
    if (std::ranges::any_of(labels, [before](auto label) { return before.ends_with(label); })) return true;
    const auto boundary = before.find_last_of(" \t\n");
    const auto word = normalizedToken(boundary == std::string_view::npos ? before : before.substr(boundary + 1));
    return word == "version" || word == "release" || word == "tag";
}

bool InputClassifier::startsNumberedIdentifier(std::string_view input, char digit) {
    static constexpr std::string_view identifiers[]{"x86", "x64", "arm64", "aarch64", "amd64", "md5"};
    return std::ranges::any_of(identifiers, [&](std::string_view word) {
        return word.size() > input.size() && word[input.size()] == digit && word.starts_with(input);
    });
}

} // namespace modernime
