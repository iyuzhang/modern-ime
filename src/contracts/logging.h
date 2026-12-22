#pragma once

#include <string_view>

namespace modernime {

void logInfo(std::string_view component, std::string_view message);
void logError(std::string_view component, std::string_view message);

} // namespace modernime
