#pragma once

#include <mutex>
#include <string>
#include <string_view>

namespace modernime {

// Lazily opens the distribution's OpenCC Simplified-to-Traditional profile.
class OpenCCConverter {
public:
    OpenCCConverter() = default;
    ~OpenCCConverter();
    OpenCCConverter(const OpenCCConverter &) = delete;
    OpenCCConverter &operator=(const OpenCCConverter &) = delete;

    // Converts UTF-8 text from Simplified to Traditional Chinese.
    // Preserves the input if profile loading or conversion fails.
    std::string toTraditional(std::string_view text) const;

    // Reports whether OpenCC library and s2t profile are usable.
    bool available() const;

private:
    bool ensureInitializedLocked() const;

    mutable std::mutex mutex_;
    mutable bool attempted_ = false;
    mutable void *converter_handle_ = nullptr;
};

} // namespace modernime
