#pragma once

#include "contracts/contracts.h"

namespace fcitx {
class Key;
} // namespace fcitx

namespace modernime {

enum class EditingShortcut { None, Forget, MoveSyllable, DeleteSyllable, MoveBoundary, DeleteForward };

int shiftedDigitIndex(const fcitx::Key &raw);
EditingShortcut editingShortcut(const std::string &binding);
std::string hotkeyIdentity(const std::string &binding);

// Repairs unsafe or conflicting bindings on load. Reject new edits that would require a repair.
bool restoreInvalidHotkeys(ConfigSnapshot &config);

std::string hotkeyLabel(std::string_view binding, std::string_view separator = "+");

} // namespace modernime
