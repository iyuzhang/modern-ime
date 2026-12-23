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
void startPractice(fcitx::Instance &instance, const std::string &program);

} // namespace

void ModernEngine::setSubConfig(const std::string &path, const fcitx::RawConfig &request) {
    if (path == fcitxsetup::kPractice) {
        startPractice(*instance_, request.value());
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
    if (protectLayout) {
        // Verify the daemon's own configuration directory before changing the group.
        if (!preservesInputSources(fcitxWaylandConfig())) return;
        instance.reloadAddonConfig("wayland");
    }
    items.emplace_back("modernime");
    manager.setGroup(std::move(group));
    manager.save();
}

void startPractice(fcitx::Instance &instance, const std::string &program) {
    auto *context = instance.mostRecentInputContext();
    if (!context || !context->hasFocus() || program != "modern-ime-settings" || context->program() != program) return;
    // Switch only this input context, leaving the user's default unchanged.
    instance.setCurrentInputMethod(context, "modernime", true);
}

} // namespace
} // namespace modernime
