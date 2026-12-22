#include "language-core/dictionary_files.h"

#include <fcitx-utils/utf8.h>

#include <algorithm>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace modernime {
namespace {

bool isDictionaryName(const std::string &name) {
    return !name.empty() && name.front() != '.' && name.find_first_of("/\\") == std::string::npos &&
           name.find('\0') == std::string::npos && (name.ends_with(".dict") || name.ends_with(".txt")) &&
           fcitx::utf8::validate(name);
}

std::string fileId(const struct stat &info) {
    return std::to_string(info.st_dev) + "-" + std::to_string(info.st_ino) + "-" +
           std::to_string(info.st_size) + "-" + std::to_string(info.st_ctim.tv_sec) + "-" +
           std::to_string(info.st_ctim.tv_nsec);
}

} // namespace

std::vector<DictionaryFile> dictionaryFiles(const std::filesystem::path &directory) {
    std::vector<DictionaryFile> files;
    std::error_code error;
    const bool shared = directory == kSharedPinyinDirectory;
    if (!shared && std::filesystem::is_symlink(directory, error)) return files;

    std::filesystem::directory_iterator entry(directory, error), end;
    for (; !error && entry != end; entry.increment(error)) {
        const auto &path = entry->path();
        if (!isDictionaryName(path.filename().string())) continue;
        struct stat info{};
        if (::fstatat(AT_FDCWD, path.c_str(), &info, shared ? 0 : AT_SYMLINK_NOFOLLOW) != 0 ||
            !S_ISREG(info.st_mode)) continue;
        files.push_back({path, static_cast<std::uintmax_t>(info.st_size), fileId(info)});
    }
    std::sort(files.begin(), files.end(), [](const auto &left, const auto &right) { return left.path < right.path; });
    return files;
}

bool removeDictionaryFile(const std::filesystem::path &directory, const std::string &name,
                          std::optional<std::string_view> expectedId) {
    if (directory == kSharedPinyinDirectory || !isDictionaryName(name)) return false;
    const int fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    // Share the installer's lock and compare with the file shown when the user opened the dialog.
    struct stat info{};
    const bool removed = ::flock(fd, LOCK_EX | LOCK_NB) == 0 &&
                         ::fstatat(fd, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) == 0 &&
                         S_ISREG(info.st_mode) && (!expectedId || *expectedId == fileId(info)) &&
                         ::unlinkat(fd, name.c_str(), 0) == 0;
    ::close(fd);
    return removed;
}

} // namespace modernime
