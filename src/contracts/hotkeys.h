#pragma once

#include "contracts/contracts.h"

namespace modernime {

// Restore only unsafe or conflicting bindings. Returns true if the input was
// repaired. Callers applying new edits must reject, rather than save, repairs.
bool restoreInvalidHotkeys(ConfigSnapshot &config);

std::string hotkeyLabel(std::string_view binding, std::string_view separator = "+");

} // namespace modernime
