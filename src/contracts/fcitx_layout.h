#pragma once

#include <QVariantMap>

#include <filesystem>

namespace modernime {

bool gnomeWaylandSession();
std::filesystem::path fcitxWaylandConfig();
bool matchesClassicColors(const QVariantMap &selection, bool allowMissing);
bool preservesInputSources(const std::filesystem::path &file);

// Disables Fcitx's layout override after the user approves the persistent change.
bool preserveInputSources(const std::filesystem::path &file);
bool canUndoInputSourceProtection(const std::filesystem::path &file);
bool undoInputSourceProtection(const std::filesystem::path &file);

} // namespace modernime
