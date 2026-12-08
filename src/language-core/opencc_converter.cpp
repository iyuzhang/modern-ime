#include "language-core/opencc_converter.h"

#include <dlfcn.h>

#include <algorithm>
#include <array>

namespace modernime {
namespace {

bool isAsciiOnly(std::string_view text) {
    return std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return ch < 0x80;
    });
}

} // namespace

OpenCCConverter::~OpenCCConverter() {
    std::scoped_lock lock(mutex_);
    if (converter_handle_ && close_fn_) {
        close_fn_(converter_handle_);
        converter_handle_ = nullptr;
    }
    if (library_handle_) {
        dlclose(library_handle_);
        library_handle_ = nullptr;
    }
}

std::string OpenCCConverter::toTraditional(std::string_view text) const {
    if (text.empty() || isAsciiOnly(text)) return std::string(text);

    std::scoped_lock lock(mutex_);
    if (!ensureInitializedLocked()) return std::string(text);

    char *converted = convert_fn_(converter_handle_, text.data(), text.size());
    if (!converted) return std::string(text);
    std::string result(converted);
    free_fn_(converted);
    return result;
}

bool OpenCCConverter::available() const {
    std::scoped_lock lock(mutex_);
    return ensureInitializedLocked();
}

bool OpenCCConverter::ensureInitializedLocked() const {
    if (attempted_) return converter_handle_ != nullptr;
    attempted_ = true;

    // Probe common SONAMEs shipped on Ubuntu/Debian and other Linux distros.
    constexpr std::array<const char *, 4> kLibraryCandidates{
        "libopencc.so.1.1",
        "libopencc.so.1",
        "libopencc.so.2",
        "libopencc.so",
    };
    for (const char *name : kLibraryCandidates) {
        library_handle_ = dlopen(name, RTLD_LAZY | RTLD_LOCAL);
        if (library_handle_) break;
    }
    if (!library_handle_) return false;

    using OpenFn = void *(*)(const char *);
    auto open_fn = reinterpret_cast<OpenFn>(dlsym(library_handle_, "opencc_open"));
    convert_fn_ = reinterpret_cast<char *(*)(void *, const char *, size_t)>(
        dlsym(library_handle_, "opencc_convert_utf8"));
    free_fn_ = reinterpret_cast<void (*)(char *)>(
        dlsym(library_handle_, "opencc_convert_utf8_free"));
    close_fn_ = reinterpret_cast<int (*)(void *)>(
        dlsym(library_handle_, "opencc_close"));
    if (!open_fn || !convert_fn_ || !free_fn_ || !close_fn_) {
        dlclose(library_handle_);
        library_handle_ = nullptr;
        return false;
    }

    constexpr std::array<const char *, 2> kConfigCandidates{
        "s2t.json",
        "/usr/share/opencc/s2t.json",
    };
    for (const char *config : kConfigCandidates) {
        void *handle = open_fn(config);
        // opencc_open returns reinterpret_cast<opencc_t>(-1) on failure.
        if (handle && handle != reinterpret_cast<void *>(-1)) {
            converter_handle_ = handle;
            return true;
        }
    }

    dlclose(library_handle_);
    library_handle_ = nullptr;
    return false;
}

} // namespace modernime
