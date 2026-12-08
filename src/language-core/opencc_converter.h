#pragma once

#include <mutex>
#include <string>
#include <string_view>

namespace modernime {

// Converts Simplified Chinese text to Traditional Chinese using dynamically
// loaded libopencc when available on the host system.
class OpenCCConverter {
public:
    OpenCCConverter() = default;
    ~OpenCCConverter();
    OpenCCConverter(const OpenCCConverter &) = delete;
    OpenCCConverter &operator=(const OpenCCConverter &) = delete;

    // Converts UTF-8 text from Simplified to Traditional Chinese.
    // Returns the original text unchanged if OpenCC is unavailable.
    std::string toTraditional(std::string_view text) const;

    // Reports whether OpenCC library and s2t profile are usable.
    bool available() const;

private:
    bool ensureInitializedLocked() const;

    mutable std::mutex mutex_;
    mutable bool attempted_ = false;
    mutable void *library_handle_ = nullptr;
    mutable void *converter_handle_ = nullptr;
    mutable char *(*convert_fn_)(void *, const char *, size_t) = nullptr;
    mutable void (*free_fn_)(char *) = nullptr;
    mutable int (*close_fn_)(void *) = nullptr;
};

} // namespace modernime
