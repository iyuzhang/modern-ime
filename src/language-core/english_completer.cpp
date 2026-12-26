#include "language-core/english_completer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <utility>

namespace modernime {
namespace {

constexpr size_t kMinPrefixLength = 3;
constexpr size_t kMaxWordLength = 28;
constexpr size_t kMaxPrefixScan = 512;
constexpr uint16_t kTechHighPriority = 220;
constexpr uint16_t kCommonHighPriority = 160;
constexpr uint16_t kSystemWordPriority = 20;

bool isAsciiAlpha(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    });
}

std::string toLowerAscii(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return out;
}

std::string applyPrefixCasing(std::string_view prefix, std::string_view word) {
    const bool allUpper = std::all_of(prefix.begin(), prefix.end(), [](unsigned char ch) {
        return std::isupper(ch) != 0;
    });
    std::string result(word);
    if (allUpper) {
        std::transform(result.begin(), result.end(), result.begin(), [](unsigned char ch) {
            return static_cast<char>(std::toupper(ch));
        });
        return result;
    }
    if (!prefix.empty() && std::isupper(static_cast<unsigned char>(prefix.front())) != 0) {
        result.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(result.front())));
    }
    return result;
}

} // namespace

EnglishCompleter::EnglishCompleter(std::filesystem::path systemWordList) {
    loadBuiltinVocabulary();
    if (!systemWordList.empty()) loadSystemWordList(systemWordList);
    finalizeIndex();
}

std::vector<Candidate> EnglishCompleter::complete(std::string_view prefix, size_t limit,
                                                   Vocabulary vocabulary) const {
    std::vector<Candidate> results;
    if (limit == 0 || prefix.size() < kMinPrefixLength || !isAsciiAlpha(prefix) || words_.empty()) {
        return results;
    }

    const uint16_t minPriority = vocabulary == Vocabulary::Technical ? kTechHighPriority
                                 : vocabulary == Vocabulary::Builtin ? kCommonHighPriority : 0;
    const std::string lower = toLowerAscii(prefix);
    auto it = std::lower_bound(words_.begin(), words_.end(), lower,
                               [](const WordEntry &entry, const std::string &target) {
                                   return entry.word < target;
                               });

    std::vector<const WordEntry *> matches;
    size_t scanned = 0;
    for (; it != words_.end() && scanned < kMaxPrefixScan; ++it, ++scanned) {
        if (it->word.size() < lower.size() || it->word.compare(0, lower.size(), lower) != 0) {
            break;
        }
        if (it->word.size() == lower.size() || it->priority < minPriority) continue;
        matches.push_back(&(*it));
    }
    if (matches.empty()) return results;

    const size_t count = std::min(limit, matches.size());
    std::partial_sort(matches.begin(), matches.begin() + static_cast<std::ptrdiff_t>(count), matches.end(),
                      [](const WordEntry *left, const WordEntry *right) {
                          if (left->priority != right->priority) return left->priority > right->priority;
                          if (left->word.size() != right->word.size()) return left->word.size() < right->word.size();
                          return left->word < right->word;
                      });

    results.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        results.push_back({applyPrefixCasing(prefix, matches[i]->word), "英文", false, true, prefix.size()});
    }
    return results;
}

size_t EnglishCompleter::wordCount() const { return words_.size(); }

bool EnglishCompleter::isLearnableWord(std::string_view token) {
    return !token.empty() && token.size() <= kMaxWordLength &&
           std::all_of(token.begin(), token.end(), [](unsigned char ch) { return ch >= 'a' && ch <= 'z'; });
}

bool EnglishCompleter::hasWord(std::string_view token) const {
    const auto it = std::ranges::lower_bound(words_, token, {}, &WordEntry::word);
    return it != words_.end() && it->word == token;
}

bool EnglishCompleter::hasBuiltinMatch(std::string_view token) const {
    if (token.size() < 2 || token.size() > kMaxWordLength || !isAsciiAlpha(token)) return false;
    const auto lower = toLowerAscii(token);
    auto it = std::lower_bound(words_.begin(), words_.end(), lower,
                               [](const WordEntry &entry, const auto &word) { return entry.word < word; });
    for (size_t i = 0; it != words_.end() && i < kMaxPrefixScan; ++it, ++i) {
        if (!it->word.starts_with(lower)) break;
        if (it->priority == kTechHighPriority && it->word == lower) return true;
        if (token.size() >= 4 && it->priority >= kCommonHighPriority) return true;
    }
    return false;
}

void EnglishCompleter::loadBuiltinVocabulary() {
    static constexpr const char *kCommandWords[] = {
        "add", "app", "bar", "baz", "checkout", "echo", "flask", "foo", "freeze", "go", "init", "log",
        "pods", "printf", "pytest", "requirements", "restore", "stash", "tool", "uninstall",
    };
    static constexpr const char *kTechWords[] = {
        "abstract", "access", "account", "action", "adapter", "address", "admin", "agent", "algorithm", "alias",
        "allocate", "android", "angular", "annotation", "ansible", "anthropic", "apache", "application", "architecture", "archive",
        "argument", "array", "artifact", "assert", "async", "atomic", "attribute", "audio", "auth", "authenticate",
        "authorization", "auto", "automation", "available", "await", "backend", "backup", "balance", "bandwidth", "baseline",
        "batch", "benchmark", "binary", "binding", "bitmap", "block", "boolean", "bootstrap", "branch", "breakpoint",
        "bridge", "browser", "buffer", "build", "builder", "bundle", "button", "bypass", "cache", "callback",
        "cancel", "candidate", "canvas", "capacity", "capture", "cargo", "catalog", "category", "certificate", "channel",
        "character", "checkbox", "checkpoint", "checksum", "chrome", "chromium", "circuit", "class", "claude", "cleanup",
        "client", "clipboard", "clone", "cloud", "cluster", "cmake", "codec", "codex", "collection", "column",
        "command", "commit", "compact", "compare", "compatible", "compile", "compiler", "complete", "component", "compose",
        "compress", "compute", "concurrency", "concurrent", "condition", "config", "configuration", "configure", "conflict", "connect",
        "connection", "console", "constant", "constraint", "constructor", "container", "content", "context", "continue", "contract",
        "control", "controller", "convert", "cookie", "coordinate", "coordinator", "copilot", "core", "coroutine", "counter",
        "coverage", "create", "credential", "critical", "cron", "crypto", "cursor", "custom", "customer", "daemon",
        "dashboard", "data", "database", "dataset", "datetime", "deadlock", "debian", "debounce", "debug", "debugger",
        "decode", "decoder", "decorator", "default", "defer", "define", "delegate", "delete", "delivery", "delta",
        "dependency", "deploy", "deployment", "deprecated", "describe", "descriptor", "design", "desktop", "destructor", "detail",
        "detect", "developer", "development", "device", "diagnostic", "diagnostics", "dialog", "dictionary", "diff", "digest",
        "digital", "dimension", "direct", "directory", "disable", "disconnect", "discover", "discovery", "dispatch", "display",
        "distributed", "docker", "dockerfile", "document", "documentation", "domain", "download", "draft", "driver", "dropdown",
        "duplicate", "duration", "dynamic", "editor", "effect", "element", "embedding", "emit", "empty", "enable",
        "encode", "encoder", "encrypt", "encryption", "endpoint", "engine", "engineer", "engineering", "ensure", "entity",
        "entry", "enum", "environment", "error", "escape", "evaluate", "event", "example", "exception", "execute",
        "execution", "executor", "exists", "expand", "expect", "experiment", "expire", "export", "expression", "extension",
    };
    static constexpr const char *kTechWordsPart2[] = {
        "external", "extract", "factory", "fallback", "feature", "feedback", "fetch", "field", "file", "filename",
        "filesystem", "filter", "final", "finalize", "find", "firefox", "firewall", "firmware", "fixture", "flag",
        "flatpak", "float", "flow", "flush", "focus", "folder", "font", "footer", "foreach", "foreground",
        "format", "formatter", "forward", "framework", "frontend", "function", "future", "gateway", "gemini", "generate",
        "generator", "generic", "geometry", "github", "gitignore", "gitlab", "global", "golang", "google", "gradle", "grafana",
        "graph", "graphql", "grep", "grid", "group", "guard", "guide", "handle", "handler", "hardware",
        "hash", "hashmap", "header", "health", "heap", "height", "helm", "helper", "hidden", "hierarchy",
        "highlight", "history", "hook", "horizontal", "host", "hostname", "hotkey", "hover", "html", "http",
        "https", "icon", "identity", "ignore", "image", "immutable", "implement", "implementation", "import", "include",
        "index", "indicator", "inference", "infinite", "info", "inherit", "init", "initial", "initialize", "inject",
        "inline", "input", "insert", "inspect", "install", "installer", "instance", "integer", "integration", "intent",
        "interactive", "interface", "internal", "interval", "invalid", "invoke", "isolation", "issue", "item", "iterate",
        "iterator", "java", "javascript", "journal", "journalctl", "json", "kafka", "kernel", "keyboard", "keymap",
        "keyword", "kotlin", "kubectl", "kubernetes", "label", "lambda", "language", "latency", "launch", "launcher",
        "layer", "layout", "legacy", "length", "level", "lexicon", "library", "license", "lifecycle", "limit",
        "line", "linear", "link", "linker", "linux", "list", "listen", "listener", "literal", "llama", "lldb", "llvm", "load",
        "loader", "local", "locale", "localhost", "location", "lock", "logger", "logging", "logic", "login",
        "logout", "lookup", "loop", "lsof", "machine", "macro", "macos", "magic", "mail", "main", "maintain",
        "manager", "manifest", "manual", "mapping", "margin", "markdown", "marker", "mask", "master", "match",
        "matcher", "matrix", "maven", "maximum", "media", "memory", "menu", "merge", "message", "metadata",
        "method", "metric", "metrics", "microphone", "microservice", "middleware", "migrate", "migration", "minimum", "mirror",
        "missing", "mock", "modal", "mode", "model", "modifier", "modify", "module", "monitor", "mount",
        "mouse", "mutex", "mysql", "name", "namespace", "native", "navigate", "navigation", "neovim", "nested",
        "network", "neural", "next", "nginx", "ninja", "node", "nodejs", "normal", "normalize", "notification",
        "notify", "null", "nullable", "number", "numeric", "object", "observe", "observer", "offline", "offset",
    };
    static constexpr const char *kTechWordsPart3[] = {
        "ollama", "onnx", "opacity", "openai", "opencc", "opengl", "openssl", "operate", "operation", "operator",
        "optimize", "option", "optional", "oracle", "orchestrate", "order", "origin", "output", "overflow", "overlay",
        "override", "owner", "package", "packet", "padding", "page", "pagination", "panel", "parallel", "param",
        "parameter", "parent", "parse", "parser", "partial", "partition", "password", "patch", "path", "pattern",
        "pause", "payload", "pending", "percent", "performance", "permission", "persist", "persistence", "persistent", "phase",
        "pinyin", "pipe", "pipeline", "pipewire", "pixel", "placeholder", "plan", "plasma", "platform", "play", "player",
        "plugin", "pointer", "policy", "poll", "polling", "polygon", "pool", "popup", "port", "portable",
        "position", "postgres", "postgresql", "post", "power", "prefix", "preload", "prepare", "preview", "previous",
        "primary", "print", "priority", "privacy", "private", "probe", "problem", "process", "processor", "producer",
        "product", "production", "profile", "profiler", "program", "progress", "project", "prometheus", "promise", "prompt",
        "property", "protocol", "protobuf", "prototype", "provider", "proxy", "psql", "public", "publish", "pull", "pulse",
        "punctuation", "push", "python", "pytorch", "query", "queue", "quick", "quiet", "quota", "quote",
        "race", "radius", "random", "range", "rank", "ranking", "rate", "ratio", "react", "reactive",
        "read", "reader", "readme", "readonly", "ready", "realtime", "rebase", "rebuild", "receive", "receiver",
        "recent", "recognize", "recognizer", "recommend", "reconnect", "record", "recover", "recovery", "recursive", "redirect",
        "redis", "reduce", "refactor", "reference", "refresh", "regex", "region", "register", "registry", "regression",
        "reject", "relation", "relative", "release", "reload", "remote", "remove", "rename", "render", "renderer",
        "repair", "repeat", "replace", "replacement", "replica", "reply", "report", "repository", "request", "require",
        "reset", "resize", "resolve", "resolver", "resource", "response", "restart", "restore", "result", "resume",
        "retry", "return", "reverse", "review", "revision", "rewrite", "rollback", "root", "rotate", "route",
        "router", "routing", "rule", "runner", "runtime", "rust", "rustup", "sandbox", "sanitize", "save",
        "scale", "scan", "scanner", "scene", "schedule", "scheduler", "schema", "scheme", "scope", "score",
    };
    static constexpr const char *kTechWordsPart4[] = {
        "screen", "screenshot", "script", "scroll", "search", "secret", "section", "secure", "security", "seed",
        "segment", "select", "selection", "selector", "semantic", "semaphore", "send", "sender", "sensor", "sentence",
        "separate", "separator", "sequence", "serial", "serialize", "serializer", "server", "service", "session", "setting",
        "settings", "setup", "shader", "shadow", "share", "shared", "sheet", "shell", "sherpa", "shift",
        "shortcut", "show", "shutdown", "sidebar", "signal", "signature", "silent", "simple", "simulate", "single",
        "singleton", "size", "skip", "slice", "slider", "slot", "slug", "smart", "smoke", "smooth",
        "snap", "snapshot", "snippet", "socket", "software", "solid", "solution", "sort", "source", "space",
        "spacing", "span", "spec", "special", "specification", "speech", "speed", "spell", "spin", "split",
        "spring", "sqlite", "stable", "stack", "stage", "staging", "standard", "start", "startup", "stash",
        "state", "statement", "static", "statistics", "status", "stderr", "stdin", "stdout", "step", "sticky",
        "stop", "storage", "store", "strategy", "stream", "streaming", "strict", "string", "strip", "struct",
        "structure", "style", "stylesheet", "subagent", "submit", "subscribe", "subscriber", "subset", "substring", "success",
        "suffix", "suggest", "suggestion", "summary", "super", "support", "suppress", "surface", "suspend", "swap",
        "swift", "switch", "symbol", "symlink", "sync", "synchronize", "syntax", "system", "systemd", "table",
        "tablet", "target", "task", "template", "temporary", "tensor", "terminal", "terminate", "terraform", "test",
        "testing", "text", "textarea", "theme", "thread", "threshold", "throttle", "throw", "thumb", "ticket",
        "tile", "time", "timeout", "timer", "timestamp", "title", "toast", "toggle", "token", "tokenizer",
        "toolbar", "tooltip", "topic", "total", "touch", "trace", "track", "tracker", "traffic", "trailing",
        "train", "training", "transaction", "transcript", "transfer", "transform", "transition", "translate", "translation", "transport",
        "tree", "trigger", "trim", "true", "truncate", "trust", "tunnel", "tuple", "type", "typedef", "typescript",
    };
    static constexpr const char *kCommonWords[] = {
        "apple", "hello", "home", "world",
        "about", "above", "accept", "actually", "after", "again", "against", "agree", "ahead", "allow",
        "almost", "already", "always", "amount", "analysis", "another", "answer", "anyone", "anything", "appear",
        "apply", "approach", "around", "article", "assume", "attach", "attempt", "attention", "author", "avoid",
        "awesome", "background", "basic", "because", "become", "before", "begin", "behavior", "behind", "believe",
        "below", "benefit", "better", "between", "beyond", "board", "bottom", "break", "brief", "bring",
        "brother", "budget", "business", "calendar", "camera", "cannot", "careful", "carry", "center", "certain",
        "challenge", "chance", "change", "chapter", "charge", "check", "choice", "choose", "circle", "clean",
        "clear", "click", "close", "coffee", "collect", "color", "combine", "comment", "common", "community",
        "company", "complex", "computer", "concept", "concern", "confirm", "consider", "contact", "contain", "control",
        "correct", "count", "country", "couple", "course", "cover", "current", "daily", "damage", "danger",
        "ubuntu", "unicode", "unique", "unit", "unity", "universal", "unix", "unknown", "unlink", "unlock",
    };
    static constexpr const char *kTailTechWords[] = {
        "unmount", "unpack", "unpin", "unread", "unsafe", "unset", "unsigned", "unstable", "unsubscribe", "until",
        "untracked", "unused", "unwrap", "update", "upgrade", "upload", "upstream", "usage", "user", "username",
        "utility", "utils", "uuid", "valid", "validate", "validation", "validator", "value", "variable", "variant",
        "vector", "vendor", "verbose", "verify", "version", "vertical", "video", "view", "viewport", "virtual",
        "visible", "visual", "voice", "void", "volume", "vscode", "vulkan", "wait", "wakeup", "warning",
        "watch", "watcher", "wayland", "weather", "webhook", "webpack", "website", "websocket", "weekday", "weight",
        "welcome", "wezterm", "wheel", "where", "while", "whisper", "white", "widget", "width", "wifi",
        "window", "windows", "wireless", "wizard", "word", "worker", "workflow", "workspace", "wrapper", "write",
        "writer", "wrong", "xhtml", "xorg", "xpath", "yaml", "yarn", "yield", "youtube", "zero",
        "zhwiki", "zipformer", "zone", "zoom", "zstd",
    };

    words_.reserve(1'200);
    const auto addRange = [&](const auto &list, uint16_t priority) {
        for (const char *word : list) words_.push_back({word, priority});
    };
    addRange(kCommandWords, kTechHighPriority);
    addRange(kTechWords, kTechHighPriority);
    addRange(kTechWordsPart2, kTechHighPriority);
    addRange(kTechWordsPart3, kTechHighPriority);
    addRange(kTechWordsPart4, kTechHighPriority);
    addRange(kTailTechWords, kTechHighPriority);
    addRange(kCommonWords, kCommonHighPriority);
}

void EnglishCompleter::loadSystemWordList(const std::filesystem::path &path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) return;
    std::ifstream in(path);
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 4 || !isLearnableWord(line)) continue;
        words_.push_back({std::move(line), kSystemWordPriority});
    }
}

void EnglishCompleter::finalizeIndex() {
    std::sort(words_.begin(), words_.end(), [](const WordEntry &left, const WordEntry &right) {
        if (left.word != right.word) return left.word < right.word;
        return left.priority > right.priority;
    });
    words_.erase(std::unique(words_.begin(), words_.end(), [](const WordEntry &left, const WordEntry &right) {
                     return left.word == right.word;
                 }),
                 words_.end());
    words_.shrink_to_fit();
}

} // namespace modernime
