#pragma once

#include <string>
#include <string_view>

namespace modernime {
// Formats explicit measurements, dates and times in a completed Mandarin transcript.
std::string formatVoiceNumbers(std::string_view transcript);
} // namespace modernime
