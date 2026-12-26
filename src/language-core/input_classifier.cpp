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

// Limit hints to exact arguments that collide with ordinary Chinese readings.
constexpr std::string_view kRun[]{"run"};
constexpr std::string_view kNpm[]{"ci", "install", "run", "uninstall"};
constexpr std::string_view kGit[]{"add", "checkout", "gui", "init", "log", "restore", "stash", "switch"};
constexpr std::string_view kPackages[]{"install", "remove", "search", "update", "upgrade"};
constexpr std::string_view kFlatpak[]{"install", "run", "uninstall", "update"};
constexpr std::string_view kPip[]{"freeze", "install", "show", "uninstall"};
constexpr std::string_view kContainer[]{"compose", "run"};
constexpr std::string_view kCompose[]{"down", "up"};
constexpr std::string_view kSudo[]{"apt", "dnf", "pip", "vim"};
constexpr std::string_view kKubectl[]{"get", "run"};
constexpr std::string_view kScripts[]{"dev"};
constexpr std::string_view kGo[]{"mod", "run"};
constexpr std::string_view kModule[]{"tidy"};
struct Command {
    std::string_view name;
    std::span<const std::string_view> arguments;
};
constexpr Command kCommands[]{
    {"apt", kPackages}, {"brew", kPackages}, {"bun", kRun}, {"cargo", kRun}, {"compose", kCompose},
    {"dnf", kPackages}, {"docker", kContainer}, {"dotnet", kRun}, {"flatpak", kFlatpak}, {"git", kGit},
    {"go", kGo}, {"kubectl", kKubectl}, {"mod", kModule}, {"npm", kNpm}, {"pip", kPip}, {"pnpm", kNpm},
    {"podman", kContainer}, {"run", kScripts}, {"sudo", kSudo}, {"uv", kRun}, {"yarn", kRun},
};

std::string preferenceKey(std::string_view token, std::string_view scope) {
    std::string result(token);
    result.push_back('\0');
    result.append(scope);
    return result;
}

bool isExplicitDeveloperPriorityWord(std::string_view value) {
    // Allow a small set of high-frequency commands whose letters happen to
    // decompose into rare complete pinyin readings to rank first as literal.
    static const std::unordered_set<std::string> kWords{
        "make", "more",
    };
    return kWords.contains(InputClassifier::normalizedToken(value));
}

bool isCompletePinyinSyllable(std::string_view syllable) {
    const auto [begin, end] = libime::getPinyinMapV2().equal_range(syllable);
    return std::any_of(begin, end, [](const libime::PinyinEntry &entry) {
        return !entry.flags() && entry.final() != libime::PinyinFinal::NG && entry.final() != libime::PinyinFinal::Zero;
    });
}

std::vector<bool> computeCompleteSyllableReachability(std::string_view input) {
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
    return reachable;
}

bool isDeveloperPinyinCollision(std::string_view input) {
    // Only guard short developer tokens (<= 5 chars, e.g. "sha", "data", "cache")
    // that collide with common 1-2 syllable Chinese words. Longer recognized
    // technical words such as "database", "gemini", "module", and "rebase"
    // accidentally decompose into 3-4 nonsensical syllables and should rank first.
    constexpr size_t kMaxShortPinyinCollisionLength = 5;
    return input.size() <= kMaxShortPinyinCollisionLength &&
           !isExplicitDeveloperPriorityWord(input) &&
           InputClassifier::hasCompletePinyinReading(input);
}

int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

SubcommandHints::SubcommandHints(std::string_view command) : directory_(command == "cd") {
    const auto found = std::ranges::find(kCommands, command, &Command::name);
    if (found != std::end(kCommands)) words_ = found->arguments;
}

bool SubcommandHints::isArgument(std::string_view token) {
    return std::ranges::any_of(kCommands, [token](const Command &command) {
        return std::ranges::find(command.arguments, token) != command.arguments.end();
    });
}

bool SubcommandHints::contains(std::string_view token) const {
    if (directory_) return InputClassifier::isDirectoryName(token);
    return std::ranges::find(words_, token) != words_.end();
}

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

bool InputClassifier::prefersLiteral(std::string_view input, const InputContextFeatures &features,
                                     bool completeShuangpin) const {
    if (features.mode == InputMode::English) return true;
    if (features.mode == InputMode::Chinese || input.empty()) return false;
    if (hasDeveloperStructure(input) || features.url || features.email || features.code_context) return true;
    const bool developerWord = isDeveloperWord(input);
    const auto rule = developerWord ? PreferenceRule::Any : PreferenceRule::RepeatedLiteral;
    if (const auto learned = learnedLiteralPreference(input, features, rule)) return *learned;
    if (completeShuangpin && !features.terminal) return false;
    if (!features.suggestedUnit(input).empty()) return true;
    return developerWord && !isDeveloperPinyinCollision(input);
}

bool InputClassifier::shouldAutoCommitLiteral(std::string_view input, const InputContextFeatures &features) const {
    // Only strong structural code signals (uppercase, digits, code punctuation,
    // URL/email/code contexts) auto-commit mid-typing. Pure-lowercase words stay
    // editable until a boundary key (Space/Enter/punctuation) so prefixes such as
    // "ll" -> "llm", "tr" -> "true", "int" -> "interface", or "key" -> "keyi"
    // are never truncated mid-word.
    if (features.mode != InputMode::Auto || input.empty()) return false;
    return hasDeveloperStructure(input) || features.url || features.email || features.code_context;
}

bool InputClassifier::hasLearnedChinesePreference(std::string_view input, const InputContextFeatures &features) const {
    const auto learned = learnedLiteralPreference(input, features);
    return learned.has_value() && !*learned;
}

bool InputClassifier::startsAddress(std::string_view input, char separator) {
    if (separator == '.') {
        static constexpr std::string_view prefixes[]{"com", "dev", "io", "net", "org", "www"};
        return std::ranges::find(prefixes, input) != std::end(prefixes);
    }
    if (separator != ':') return false;
    static constexpr std::string_view schemes[]{
        "file", "ftp", "ftps", "http", "https", "mailto", "sftp", "ssh", "ws", "wss",
    };
    return std::ranges::find(schemes, input) != std::end(schemes);
}

bool InputClassifier::isAssignmentName(std::string_view input) {
    if (input.size() == 1) return input.front() >= 'a' && input.front() <= 'z';
    // Prefer exact field names over completions. A partial match can be a Chinese abbreviation.
    static const std::unordered_set<std::string_view> fields{
        "active", "address", "alpha", "beta", "cache", "code", "color", "count", "data", "date", "debug",
        "dir", "email", "enabled", "encoding", "end", "file", "format", "group", "height", "host", "id",
        "index", "input", "key", "lang", "level", "limit", "locale", "log", "max", "min", "mode", "name",
        "offset", "ok", "order", "os", "output", "page", "path", "port", "ref", "size", "sort", "start",
        "status", "tag", "time", "timeout", "timezone", "title", "token", "type", "url", "user", "value",
        "version", "width",
    };
    return fields.contains(input);
}

bool InputClassifier::isDirectoryName(std::string_view input) {
    static const std::unordered_set<std::string_view> names{
        "app", "apps", "assets", "bin", "build", "cmake", "cmd", "config", "contrib", "data", "debian",
        "demo", "dev", "dist", "doc", "docs", "etc", "examples", "fonts", "home", "icons", "images", "img",
        "include", "lib", "local", "log", "logs", "media", "mnt", "opt", "out", "packages", "pkg", "plugins",
        "proc", "public", "res", "resources", "root", "run", "sbin", "scripts", "share", "src", "srv", "static",
        "styles", "sys", "templates", "test", "tests", "tmp", "tools", "ui", "usr", "var", "vendor", "web",
        "desktop", "documents", "downloads", "music", "pictures", "videos", "work", "workspace",
        "cpp", "css", "html", "js", "php", "py", "qml", "qt", "rs", "ts",
        "alpha", "beta", "nightly", "releases", "stable",
    };
    return names.contains(input);
}

bool InputClassifier::isDeveloperWord(std::string_view value) {
    static const std::unordered_set<std::string> kWords{
        // Shell commands and common aliases that do not form useful complete
        // pinyin readings. Ambiguous commands such as "su" and "du" stay out
        // of this direct set so normal Chinese input remains reachable.
        "alias", "apt", "awk", "bash", "bg", "brew", "cat", "cd", "chmod", "chown", "clear", "cmake", "code", "cp",
        "curl", "cut", "df", "dig", "docker", "dotnet", "egrep", "env", "exit", "export", "fg", "fgrep", "find", "flatpak",
        "free", "gcc", "gdb", "git", "grep", "gunzip", "gzip", "head", "history", "htop", "jobs", "journalctl",
        "kill", "kubectl", "less", "ll", "ln", "ls", "lsblk", "lsof", "mkdir", "more", "mv", "nano", "netstat", "ninja", "nohup",
        "npm", "nvim", "pacman", "pgrep", "pip", "pkill", "pnpm", "podman", "printenv", "ps", "psql", "pwd", "rg", "rm", "rmdir",
        "rsync", "scp", "screen", "sed", "snap", "sort", "source", "ssh", "stat", "sudo", "systemctl", "tail", "tar",
        "tee", "tmux", "top", "touch", "tr", "unalias", "uniq", "unzip", "vim", "wc", "wget", "whereis", "which",
        "xargs", "yarn", "zip", "zsh",
        // Languages, tools, APIs, code vocabulary, and established project names.
        "agent", "angular", "api", "async", "await", "backend", "bool", "branch", "build", "cache", "cargo", "cdk", "cdn",
        "chrome", "class", "claude", "cli", "client", "clone", "cmake", "codex", "commit", "config", "const", "context",
        "cpp", "cpu", "css", "data", "database", "debug", "deploy", "diff", "double", "enum", "error", "fcitx", "fetch",
        "firefox", "float", "frontend", "from", "function", "gemini", "gitgui", "github", "gitlab", "golang", "gpu",
        "gradle", "graphql", "helm", "html", "http", "https", "ide", "import", "int", "java", "javascript", "json",
        "kafka", "key", "kotlin", "kubernetes", "lambda", "linux", "llama", "lldb", "llm", "llvm", "localhost", "lsp",
        "main", "make", "maven", "mcp", "merge", "model", "module", "mysql", "nginx", "node", "npu", "null", "onnx",
        "openai", "package", "plugin", "postgres", "private", "prompt", "protobuf", "public", "pull", "push", "python",
        "rag", "react", "rebase", "redis", "refactor", "release", "request", "response", "return", "rgb", "rgba", "rust",
        "sdk", "self", "server", "sha", "shell", "sql", "sqlite", "state", "status", "std", "string", "struct", "swift",
        "systemd", "terraform", "test", "this", "token", "true", "typescript", "ubuntu", "utf", "variable", "vector",
        "void", "vscode", "vue", "wayland", "webpack", "xml", "yaml",
    };
    return kWords.contains(normalizedToken(value));
}

bool InputClassifier::hasDeveloperStructure(std::string_view value) {
    return std::any_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isupper(character) || std::isdigit(character) || character == '.' || character == '_' ||
               character == '-' || character == '/' || character == '@' || character == ':' || character == '+' ||
               character == '#' || character == '>' || character == '=' || character == '[';
    });
}

bool InputClassifier::looksLikeLatinOrNumber(std::string_view value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return std::isalnum(character) || character == '.' || character == '_' || character == '-' ||
               character == '/' || character == '@' || character == ':' || character == '+' || character == '#' ||
               character == '>' || character == '=' || character == '[';
    });
}

bool InputClassifier::isPinyinInput(std::string_view value) {
    return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char character) {
        return (character >= 'a' && character <= 'z') || character == '\'';
    });
}

bool InputClassifier::hasCompletePinyinReading(std::string_view value) {
    return !value.empty() && isPinyinInput(value) && computeCompleteSyllableReachability(value).back();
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
                                                              PreferenceRule rule) const {
    const auto token = normalizedToken(input);
    uint64_t literal = 0;
    uint64_t chinese = 0;
    uint64_t literalSelections = 0;
    uint64_t chineseSelections = 0;
    std::optional<bool> lastLiteral;
    const auto include = [&](std::string_view scope, uint64_t weight) {
        const auto found = input_preferences_.find(preferenceKey(token, scope));
        if (found == input_preferences_.end()) return;
        literal += found->second.literal_count * weight;
        chinese += found->second.chinese_count * weight;
        literalSelections = std::max(literalSelections, found->second.literal_count);
        chineseSelections = std::max(chineseSelections, found->second.chinese_count);
        if (!lastLiteral || !scope.empty()) lastLiteral = found->second.last_literal;
    };
    include({}, 1);
    if (!features.scope.empty()) include(features.scope, 3);
    std::optional<bool> learned;
    if (literal != chinese) learned = literal > chinese;
    else if (lastLiteral && literal + chinese > 0) learned = *lastLiteral;
    if (learned && *learned && rule == PreferenceRule::RepeatedLiteral && literalSelections < 2) return std::nullopt;
    if (learned && !*learned && rule == PreferenceRule::RepeatedChinese && chineseSelections < 2) return std::nullopt;
    if (learned) return learned;
    return std::nullopt;
}

} // namespace modernime
