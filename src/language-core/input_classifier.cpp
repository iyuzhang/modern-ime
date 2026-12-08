#include "language-core/input_classifier.h"

#include <libime/pinyin/pinyindata.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <unordered_set>

namespace modernime {
namespace {

constexpr size_t kMinCompleteSyllableLength = 2;
constexpr size_t kMaxPinyinSyllableLength = 6;

std::string preferenceKey(std::string_view token, std::string_view scope) {
    std::string result(token);
    result.push_back('\0');
    result.append(scope);
    return result;
}

bool isAmbiguousDeveloperWord(std::string_view value) {
    // Keep tokens that are valid pinyin or prefixes of longer pinyin editable
    // until the user explicitly selects the literal candidate once.
    static const std::unordered_set<std::string> kWords{
        "bash", "cat", "main", "make", "more", "sed", "sudo", "tail", "touch", "zip",
    };
    return kWords.contains(InputClassifier::normalizedToken(value));
}

bool isCompletePinyinSyllable(std::string_view syllable) {
    const auto [begin, end] = libime::getPinyinMapV2().equal_range(syllable);
    return std::any_of(begin, end, [](const libime::PinyinEntry &entry) {
        return !entry.flags() && entry.final() != libime::PinyinFinal::NG && entry.final() != libime::PinyinFinal::Zero;
    });
}

bool hasCompletePinyinReading(std::string_view input) {
    // Require full syllables without treating single vowels or initials as strong evidence.
    std::vector<bool> reachable(input.size() + 1, false);
    reachable.front() = true;
    for (size_t end = kMinCompleteSyllableLength; end <= input.size(); ++end) {
        const auto maxLength = std::min(end, kMaxPinyinSyllableLength);
        for (size_t length = kMinCompleteSyllableLength; length <= maxLength; ++length) {
            const auto start = end - length;
            if (reachable[start] && isCompletePinyinSyllable(input.substr(start, length))) {
                reachable[end] = true;
                break;
            }
        }
    }
    return reachable.back();
}

bool isDeveloperPinyinCollision(std::string_view input) {
    return !isAmbiguousDeveloperWord(input) && hasCompletePinyinReading(input);
}

int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

void InputClassifier::setPreferences(const std::vector<InputPreference> &preferences) {
    input_preferences_.clear();
    input_preferences_.reserve(preferences.size());
    for (auto preference : preferences) {
        preference.token = normalizedToken(preference.token);
        input_preferences_.insert_or_assign(preferenceKey(preference.token, preference.scope), std::move(preference));
    }
}

void InputClassifier::recordPreferenceInMemory(std::string_view token, std::string_view scope, bool literal) {
    const auto normToken = normalizedToken(token);
    const auto normScope = normalizedToken(scope);
    if (normToken.empty()) return;
    const auto now = nowSeconds();
    const auto apply = [&](std::string_view targetScope) {
        auto &entry = input_preferences_[preferenceKey(normToken, targetScope)];
        entry.token = normToken;
        entry.scope = std::string(targetScope);
        if (literal) entry.literal_count += 1;
        else entry.chinese_count += 1;
        entry.last_selected_at = now;
        entry.last_literal = literal;
    };
    apply({});
    if (!normScope.empty()) apply(normScope);
}

bool InputClassifier::prefersLiteral(std::string_view input, const InputContextFeatures &features) const {
    if (features.mode == InputMode::English) return true;
    if (features.mode == InputMode::Chinese || input.empty()) return false;
    if (hasDeveloperStructure(input) || features.url || features.email || features.code_context) return true;
    const bool developerWord = isDeveloperWord(input);
    if (const auto learned = learnedLiteralPreference(input, features, !developerWord)) return *learned;
    return developerWord && !isDeveloperPinyinCollision(input);
}

bool InputClassifier::shouldAutoCommitLiteral(std::string_view input, const InputContextFeatures &features) const {
    if (features.mode != InputMode::Auto || input.empty()) return false;
    if (hasDeveloperStructure(input) || features.url || features.email || features.code_context) return true;
    const bool developerWord = isDeveloperWord(input);
    if (developerWord && isDeveloperPinyinCollision(input)) return false;
    if (!developerWord && input.size() <= 2 && isPinyinInput(input)) return false;
    if (const auto learned = learnedLiteralPreference(input, features, !developerWord)) return *learned;
    if (!developerWord) return false;
    return !isAmbiguousDeveloperWord(input);
}

bool InputClassifier::shouldAppendDigit(std::string_view input, const InputContextFeatures &features) const {
    if (features.mode != InputMode::Auto || input.empty()) return false;
    if (features.code_context || hasDeveloperStructure(input)) return true;
    static const std::unordered_set<std::string> kVersionedPrefixes{
        "css", "ecma", "es", "gpt", "html", "http", "https", "ipv", "llama", "node",
        "npm", "python", "qt", "sha", "tls", "utf", "vue",
    };
    return kVersionedPrefixes.contains(normalizedToken(input));
}

bool InputClassifier::isDeveloperWord(std::string_view value) {
    static const std::unordered_set<std::string> kWords{
        // Shell commands and common aliases that do not form useful complete
        // pinyin readings. Ambiguous commands such as "su" and "du" stay out
        // of this direct set so normal Chinese input remains reachable.
        "alias", "apt", "awk", "bash", "bg", "brew", "cat", "cd", "chmod", "chown", "clear", "cmake", "code", "cp",
        "curl", "cut", "df", "dig", "docker", "egrep", "env", "exit", "export", "fg", "fgrep", "find", "flatpak",
        "free", "gcc", "gdb", "git", "grep", "gunzip", "gzip", "head", "history", "htop", "jobs", "journalctl",
        "kill", "kubectl", "less", "ll", "ln", "ls", "mkdir", "more", "mv", "nano", "netstat", "ninja", "nohup",
        "npm", "nvim", "pacman", "pgrep", "pip", "pkill", "pnpm", "printenv", "ps", "pwd", "rg", "rm", "rmdir",
        "rsync", "scp", "screen", "sed", "snap", "sort", "source", "ssh", "stat", "sudo", "systemctl", "tail", "tar",
        "tee", "tmux", "top", "touch", "tr", "unalias", "uniq", "unzip", "vim", "wc", "wget", "whereis", "which",
        "xargs", "yarn", "zip", "zsh",
        // Languages, tools, APIs, code vocabulary, and established project names.
        "agent", "angular", "api", "async", "await", "backend", "bool", "branch", "build", "cache", "cargo", "chrome",
        "class", "claude", "client", "clone", "cmake", "codex", "commit", "config", "const", "context", "css", "data",
        "database", "debug", "deploy", "diff", "double", "enum", "error", "fcitx", "fetch", "firefox", "float",
        "frontend", "from", "function", "gemini", "gitgui", "github", "gitlab", "golang", "gradle", "graphql", "helm",
        "html", "http", "https", "import", "int", "java", "javascript", "json", "kafka", "kotlin", "kubernetes",
        "lambda", "linux", "localhost", "main", "make", "maven", "merge", "model", "module", "mysql", "nginx", "node",
        "null", "onnx", "openai", "package", "plugin", "postgres", "private", "prompt", "protobuf", "public", "pull",
        "push", "python", "react", "rebase", "redis", "refactor", "release", "request", "response", "return", "rust",
        "self", "server", "sha", "shell", "sql", "sqlite", "state", "status", "std", "string", "struct", "swift",
        "systemd", "terraform", "test", "this", "token", "true", "typescript", "ubuntu", "utf", "variable", "vector",
        "void", "vscode", "vue", "wayland", "webpack", "xml", "yaml",
    };
    return kWords.contains(normalizedToken(value));
}

bool InputClassifier::hasDeveloperStructure(std::string_view value) {
    return std::any_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isupper(character) || std::isdigit(character) || character == '.' || character == '_' ||
               character == '-' || character == '/' || character == '@' || character == ':' || character == '+' ||
               character == '#' || character == '>';
    });
}

bool InputClassifier::looksLikeLatinOrNumber(std::string_view value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isalnum(character) || character == '.' || character == '_' || character == '-' ||
               character == '/' || character == '@' || character == ':' || character == '+' || character == '#' ||
               character == '>';
    });
}

bool InputClassifier::isPinyinInput(std::string_view value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return (character >= 'a' && character <= 'z') || character == '\'';
    });
}

std::string InputClassifier::normalizedToken(std::string_view value) {
    std::string result(value);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return result;
}

std::optional<bool> InputClassifier::learnedLiteralPreference(std::string_view input,
                                                              const InputContextFeatures &features,
                                                              bool requireRepeatedLiteral) const {
    const auto token = normalizedToken(input);
    uint64_t literal = 0;
    uint64_t chinese = 0;
    uint64_t literalSelections = 0;
    std::optional<bool> lastLiteral;
    const auto include = [&](std::string_view scope, uint64_t weight) {
        const auto found = input_preferences_.find(preferenceKey(token, scope));
        if (found == input_preferences_.end()) return;
        literal += found->second.literal_count * weight;
        chinese += found->second.chinese_count * weight;
        literalSelections = std::max(literalSelections, found->second.literal_count);
        if (!lastLiteral || !scope.empty()) lastLiteral = found->second.last_literal;
    };
    include({}, 1);
    if (!features.scope.empty()) include(features.scope, 3);
    std::optional<bool> learned;
    if (literal != chinese) learned = literal > chinese;
    else if (lastLiteral && literal + chinese > 0) learned = *lastLiteral;
    if (learned && *learned && requireRepeatedLiteral && literalSelections < 2) return std::nullopt;
    if (learned) return learned;
    return std::nullopt;
}

} // namespace modernime
