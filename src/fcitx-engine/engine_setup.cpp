#include "fcitx-engine/engine.h"

#include "contracts/fcitx_layout.h"
#include "contracts/fcitx_setup.h"

#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx-config/rawconfig.h>

#include <algorithm>

namespace modernime {
namespace {

void joinGroup(fcitx::Instance &instance, const std::string &name, bool protectLayout);
void changePreference(fcitx::Instance &instance, const fcitx::RawConfig &request, bool protectLayout);
bool prepareLayout(fcitx::Instance &instance, bool protectLayout);
bool selectable(const fcitx::InputMethodGroup &group, const std::string &name);
void startPractice(fcitx::Instance &instance, const std::string &program);

} // namespace

void ModernEngine::setSubConfig(const std::string &path, const fcitx::RawConfig &request) {
    if (path == fcitxsetup::kPractice) {
        startPractice(*instance_, request.value());
    } else if (path == fcitxsetup::kPreference || path == fcitxsetup::kPreferenceProtected) {
        changePreference(*instance_, request, path == fcitxsetup::kPreferenceProtected || gnomeWaylandSession());
    } else if (path == fcitxsetup::kJoinGroup || path == fcitxsetup::kJoinGroupProtected) {
        joinGroup(*instance_, request.value(), path == fcitxsetup::kJoinGroupProtected || gnomeWaylandSession());
    }
}

namespace {

void joinGroup(fcitx::Instance &instance, const std::string &name, bool protectLayout) {
    // Append to the live group. SetInputMethodGroupInfo on older Fcitx versions
    // resets the default input method to the second item in the group.
    auto &manager = instance.inputMethodManager();
    auto group = manager.currentGroup();
    if (name.empty() || name != group.name() || group.defaultLayout().empty() || !manager.entry("modernime")) return;
    auto &items = group.inputMethodList();
    if (items.empty() || std::ranges::any_of(items, [](const auto &item) { return item.name() == "modernime"; })) return;
    if (!prepareLayout(instance, protectLayout)) return;
    items.emplace_back("modernime");
    manager.setGroup(std::move(group));
    manager.save();
}

void changePreference(fcitx::Instance &instance, const fcitx::RawConfig &request, bool protectLayout) {
    const auto *name = request.valueByPath("Group");
    const auto *before = request.valueByPath("Method");
    const auto *after = request.valueByPath("Target");
    if (!name || !before || !after) return;
    if ((*before == "modernime") == (*after == "modernime")) return;

    auto &manager = instance.inputMethodManager();
    const auto &group = manager.currentGroup();
    if (group.name() != *name || group.defaultInputMethod() != *before || !selectable(group, *after) ||
        !manager.entry(*after) || !prepareLayout(instance, protectLayout)) return;

    // Pass no input context so a local trial in Settings cannot mask the global change.
    instance.setCurrentInputMethod(nullptr, *after, false);
    if (manager.currentGroup().defaultInputMethod() == *after) manager.save();
}

bool prepareLayout(fcitx::Instance &instance, bool protectLayout) {
    if (!protectLayout) return true;
    // Verify the daemon's own configuration directory before changing the group.
    if (!preservesInputSources(fcitxWaylandConfig())) return false;
    instance.reloadAddonConfig("wayland");
    return true;
}

bool selectable(const fcitx::InputMethodGroup &group, const std::string &name) {
    // Keep the first entry reserved for the inactive keyboard layout.
    const auto &items = group.inputMethodList();
    return !items.empty() && std::any_of(items.begin() + 1, items.end(),
                                         [&](const auto &item) { return item.name() == name; });
}

void startPractice(fcitx::Instance &instance, const std::string &program) {
    auto *context = instance.mostRecentInputContext();
    if (!context || !context->hasFocus() || program != "modern-ime-settings" || context->program() != program) return;
    // Switch only this input context, leaving the user's default unchanged.
    instance.setCurrentInputMethod(context, "modernime", true);
}

} // namespace
} // namespace modernime
