#include "contracts/hotkeys.h"

#include <fcitx-utils/key.h>
#include <QChar>

#include <array>
#include <map>

namespace modernime {
namespace {

enum class Scope { ModeToggle, Global, Composition };
using Field = std::string ConfigSnapshot::*;
struct Binding {
    Field value;
    Scope scope;
};

constexpr std::array bindings{
    Binding{&ConfigSnapshot::mode_toggle_hotkey, Scope::ModeToggle},
    Binding{&ConfigSnapshot::punctuation_toggle_hotkey, Scope::Global},
    Binding{&ConfigSnapshot::traditional_toggle_hotkey, Scope::Global},
    Binding{&ConfigSnapshot::voice_hotkey, Scope::Global},
    Binding{&ConfigSnapshot::cancel_hotkey, Scope::Composition},
    Binding{&ConfigSnapshot::commit_raw_hotkey, Scope::Composition},
    Binding{&ConfigSnapshot::previous_page_hotkey, Scope::Composition},
    Binding{&ConfigSnapshot::next_page_hotkey, Scope::Composition},
    Binding{&ConfigSnapshot::previous_candidate_hotkey, Scope::Composition},
    Binding{&ConfigSnapshot::next_candidate_hotkey, Scope::Composition},
};

std::string_view keyLabel(std::string_view token) {
    struct Label { std::string_view name; std::string_view label; };
    static constexpr Label names[] = {
        {"Control", "Ctrl"}, {"space", "Space"}, {"Return", "Enter"}, {"KP_Enter", "NumEnter"},
        {"Escape", "Esc"}, {"BackSpace", "Backspace"}, {"Left", "←"}, {"Right", "→"},
        {"Up", "↑"}, {"Down", "↓"}, {"Page_Up", "PgUp"}, {"Page_Down", "PgDn"},
        {"bracketleft", "["}, {"bracketright", "]"}, {"period", "."}, {"comma", ","},
        {"minus", "-"}, {"equal", "="},
    };
    for (const auto &[name, label] : names) {
        if (token == name) return label;
    }
    return token;
}

bool safeBinding(const std::string &value, Scope scope) {
    if (value.empty()) return scope == Scope::Global;
    if (value.size() > 128 || value.find('\0') != std::string::npos) return false;
    const fcitx::Key key(value);
    if (!key.isValid() || key.isModifier() || key.code()) return false;
    const auto states = key.states();
    if (states.test(fcitx::KeyState::Ctrl) || states.test(fcitx::KeyState::Alt) ||
        states.test(fcitx::KeyState::Super)) return true;
    if (scope == Scope::ModeToggle && !states.test(fcitx::KeyState::Shift)) return false;
    // A global shortcut must never intercept a normal character or editing key.
    if (scope != Scope::Composition) return key.sym() >= FcitxKey_F1 && key.sym() <= FcitxKey_F35;
    const auto character = fcitx::Key::keySymToUnicode(key.sym());
    return !QChar::isLetterOrNumber(character) && !(QChar::isPrint(character) && QChar::isSpace(character));
}

} // namespace

bool restoreInvalidHotkeys(ConfigSnapshot &config) {
    const ConfigSnapshot defaults;
    bool repaired = false;
    for (const auto &[field, scope] : bindings) {
        if (safeBinding(config.*field, scope)) continue;
        config.*field = defaults.*field;
        repaired = true;
    }

    // Repairing one binding may reclaim a key assigned to another action.
    // Each pass restores at least one custom binding to its unique default.
    for (size_t pass = 0; pass < bindings.size(); ++pass) {
        std::map<std::string, Field> seen;
        bool conflict = false;
        for (const auto &binding : bindings) {
            const Field field = binding.value;
            if ((config.*field).empty()) continue;
            const auto key = fcitx::Key(config.*field).normalize().toString();
            auto [position, inserted] = seen.emplace(key, field);
            if (inserted) continue;
            const Field other = position->second;
            config.*field = defaults.*field;
            config.*other = defaults.*other;
            conflict = true;
            repaired = true;
            break;
        }
        if (!conflict) break;
    }
    return repaired;
}

std::string hotkeyLabel(std::string_view binding, std::string_view separator) {
    std::string result;
    while (!binding.empty()) {
        const auto next = binding.find('+');
        const auto part = binding.substr(0, next);
        if (!result.empty()) result += separator;
        if (part.size() == 1 && part.front() >= 'a' && part.front() <= 'z') {
            result += static_cast<char>(part.front() - 'a' + 'A');
        } else {
            result += keyLabel(part);
        }
        if (next == std::string_view::npos) break;
        binding.remove_prefix(next + 1);
    }
    return result;
}

} // namespace modernime
