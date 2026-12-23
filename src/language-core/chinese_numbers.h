#pragma once

#include <cstdint>
#include <string>

namespace modernime {
// Renders an unsigned integer using common or financial Chinese numerals.
std::string integerToChinese(uint64_t number, bool uppercase);
} // namespace modernime
