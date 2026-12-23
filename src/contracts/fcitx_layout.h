#pragma once

#include <filesystem>

namespace modernime {

bool gnomeWaylandSession();
std::filesystem::path fcitxWaylandConfig();
bool preservesInputSources(const std::filesystem::path &file);

// Disables Fcitx's layout override after the user approves the persistent change.
bool preserveInputSources(const std::filesystem::path &file);

} // namespace modernime
