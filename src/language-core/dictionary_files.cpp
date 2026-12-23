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

std::string dictionaryPack(std::string_view filename) {
    if (!filename.ends_with(".dict")) return {};
    filename.remove_suffix(5);
    if (filename.size() > 9 && filename[filename.size() - 9] == '-' &&
        filename.substr(filename.size() - 8).find_first_not_of("0123456789") == std::string_view::npos) {
        filename.remove_suffix(9);
    }
    if (filename == "zhwiki" || filename == "web-slang" || filename == "moegirl") return std::string(filename);
    return {};
}

bool dictionaryOrder(const DictionaryFile &left, const DictionaryFile &right) {
    if (left.pack != right.pack) return left.pack < right.pack;
    if (left.pack.empty()) return left.path < right.path;
    // Prefer dated copies, newest first, before the unversioned distribution name.
    if (left.path.native().size() != right.path.native().size()) {
        return left.path.native().size() > right.path.native().size();
    }
    return left.path > right.path;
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
        const auto filename = path.filename().string();
        if (!isDictionaryName(filename)) continue;
        struct stat info{};
        if (::fstatat(AT_FDCWD, path.c_str(), &info, shared ? 0 : AT_SYMLINK_NOFOLLOW) != 0 ||
            !S_ISREG(info.st_mode)) continue;
        files.push_back({path, static_cast<std::uintmax_t>(info.st_size), fileId(info), dictionaryPack(filename)});
    }
    std::sort(files.begin(), files.end(), dictionaryOrder);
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
