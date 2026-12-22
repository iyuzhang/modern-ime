#include "contracts/xdg.h"

#include <QDir>

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace modernime {
namespace {

std::filesystem::path baseDirectory(const char *name, const std::filesystem::path &fallback);
bool ensurePrivateDirectory(const std::filesystem::path &path);

} // namespace

XdgPaths xdgPaths() {
    const auto home = std::filesystem::path(QDir::homePath().toStdString());
    const auto cache = baseDirectory("XDG_CACHE_HOME", home / ".cache");
    return {
        baseDirectory("XDG_CONFIG_HOME", home / ".config") / "modern-ime",
        baseDirectory("XDG_DATA_HOME", home / ".local/share") / "modern-ime",
        baseDirectory("XDG_STATE_HOME", home / ".local/state") / "modern-ime",
        cache / "modern-ime",
        baseDirectory("XDG_RUNTIME_DIR", cache) / "modern-ime",
    };
}

bool ensureXdgDirectories(const XdgPaths &paths) {
    for (const auto &path : {paths.data, paths.config, paths.state, paths.cache, paths.runtime,
                             paths.data / "libime", paths.data / "models"}) {
        if (!ensurePrivateDirectory(path)) return false;
    }
    return true;
}

UserFileState userFileState(const std::filesystem::path &path) {
    struct stat info{};
    if (path.has_parent_path()) {
        if (::lstat(path.parent_path().c_str(), &info) != 0) {
            return errno == ENOENT ? UserFileState::Missing : UserFileState::Unavailable;
        }
        if (!S_ISDIR(info.st_mode)) return UserFileState::Unavailable;
    }
    if (::lstat(path.c_str(), &info) != 0) {
        return errno == ENOENT ? UserFileState::Missing : UserFileState::Unavailable;
    }
    if (!S_ISREG(info.st_mode) || info.st_uid != ::geteuid() || info.st_nlink != 1) {
        return UserFileState::Unavailable;
    }
    return UserFileState::Regular;
}

namespace {

std::filesystem::path baseDirectory(const char *name, const std::filesystem::path &fallback) {
    if (const char *value = std::getenv(name); value && value[0] == '/') return value;
    return fallback;
}

bool ensurePrivateDirectory(const std::filesystem::path &path) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec || (::mkdir(path.c_str(), 0700) != 0 && errno != EEXIST)) return false;
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat info{};
    const bool ok = ::fstat(fd, &info) == 0 && info.st_uid == ::geteuid() &&
                    ((info.st_mode & 07777) == 0700 || ::fchmod(fd, 0700) == 0);
    ::close(fd);
    return ok;
}

} // namespace
} // namespace modernime
