#include "language-core/lexicon_store.h"

#include <QTemporaryDir>

#include <cstdio>
#include <filesystem>
#include <string>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

bool record(const std::filesystem::path &database, bool engine);
bool openTogether(const std::filesystem::path &database);

} // namespace

int main() {
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    const std::filesystem::path root(dir.path().toStdString());
    for (int trial = 0; trial < 16; ++trial) {
        const auto database = root / ("profile-" + std::to_string(trial) + ".db");
        if (!openTogether(database)) {
            std::fprintf(stderr, "Concurrent startup failed on trial %d\n", trial);
            return 1;
        }
        modernime::LexiconStore reopened(database);
        const auto first = reopened.matching("nihao");
        const auto second = reopened.matching("shijie");
        if (!reopened.healthy() || first.size() != 1 || first[0].output != "你好" || first[0].select_count != 1 ||
            second.size() != 1 || second[0].output != "世界" || second[0].select_count != 1) {
            std::fprintf(stderr, "Missing initial selection after restart\n");
            return 1;
        }
    }
}

namespace {

bool record(const std::filesystem::path &database, bool engine) {
    ::umask(engine ? 0022 : 0077);
    modernime::LexiconStore store(database);
    const auto *role = engine ? "Engine" : "Service";
    if (!store.healthy() || !store.lastError().empty()) {
        std::fprintf(stderr, "%s failed to initialize: %s\n", role, store.lastError().c_str());
        return false;
    }
    if (store.recordSelection(engine ? "nihao" : "shijie", engine ? "你好" : "世界")) return true;
    std::fprintf(stderr, "%s failed on first write: %s\n", role, store.lastError().c_str());
    return false;
}

bool openTogether(const std::filesystem::path &database) {
    int gate[2];
    if (::pipe(gate) != 0) return false;
    const auto child = ::fork();
    if (child < 0) return false;
    if (child == 0) {
        ::close(gate[0]);
        const bool ready = ::write(gate[1], "!", 1) == 1;
        ::close(gate[1]);
        ::_exit(ready && record(database, true) ? 0 : 1);
    }
    ::close(gate[1]);
    char signal;
    const bool ready = ::read(gate[0], &signal, 1) == 1;
    ::close(gate[0]);
    const bool saved = ready && record(database, false);
    int status = 0;
    return ::waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0 && saved;
}

} // namespace
