#include "language-core/opencc_converter.h"

#include <opencc.h>

#include <algorithm>
#include <memory>

namespace modernime {

OpenCCConverter::~OpenCCConverter() {
    if (converter_handle_) opencc_close(converter_handle_);
}

std::string OpenCCConverter::toTraditional(std::string_view text) const {
    if (std::all_of(text.begin(), text.end(), [](unsigned char ch) { return ch < 0x80; })) {
        return std::string(text);
    }

    std::scoped_lock lock(mutex_);
    if (!ensureInitializedLocked()) return std::string(text);
    std::unique_ptr<char, decltype(&opencc_convert_utf8_free)> converted(
        opencc_convert_utf8(converter_handle_, text.data(), text.size()), &opencc_convert_utf8_free);
    return converted ? std::string(converted.get()) : std::string(text);
}

bool OpenCCConverter::available() const {
    std::scoped_lock lock(mutex_);
    return ensureInitializedLocked();
}

bool OpenCCConverter::ensureInitializedLocked() const {
    if (!attempted_) {
        attempted_ = true;
        const auto handle = opencc_open(OPENCC_DEFAULT_CONFIG_SIMP_TO_TRAD);
        if (handle != reinterpret_cast<opencc_t>(-1)) converter_handle_ = handle;
    }
    return converter_handle_ != nullptr;
}

} // namespace modernime
