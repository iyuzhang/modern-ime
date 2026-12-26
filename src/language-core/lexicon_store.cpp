#include "language-core/lexicon_store.h"

#include "contracts/xdg.h"

#include <sqlite3.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>

#include <fcntl.h>
#include <unistd.h>

namespace modernime {
namespace {

constexpr int kPruneBatchLimit = 500;
constexpr uint64_t kPruneWriteInterval = 200;
constexpr uint64_t kCheckpointWriteInterval = 100;

bool prepareDatabase(std::filesystem::path &database);

int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void bindText(sqlite3_stmt *statement, int index, std::string_view value) {
    const char *data = value.empty() ? "" : value.data();
    sqlite3_bind_text(statement, index, data, static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

std::string columnText(sqlite3_stmt *statement, int index) {
    const auto *value = reinterpret_cast<const char *>(sqlite3_column_text(statement, index));
    return value ? value : "";
}

Lexeme row(sqlite3_stmt *statement) {
    return {
        sqlite3_column_int64(statement, 0),
        columnText(statement, 1),
        columnText(statement, 2),
        columnText(statement, 3),
        columnText(statement, 4),
        sqlite3_column_int(statement, 5) != 0,
        sqlite3_column_int(statement, 6) != 0,
        sqlite3_column_double(statement, 7),
        static_cast<uint64_t>(std::max<int64_t>(0, sqlite3_column_int64(statement, 8))),
        sqlite3_column_int64(statement, 9),
        static_cast<uint64_t>(std::max<int64_t>(0, sqlite3_column_int64(statement, 10))),
    };
}

InputPreference preferenceRow(sqlite3_stmt *statement) {
    return {
        columnText(statement, 0),
        columnText(statement, 1),
        static_cast<uint64_t>(std::max<int64_t>(0, sqlite3_column_int64(statement, 2))),
        static_cast<uint64_t>(std::max<int64_t>(0, sqlite3_column_int64(statement, 3))),
        sqlite3_column_int64(statement, 4),
        sqlite3_column_int(statement, 5) != 0,
    };
}

double sanitizeBaseWeight(double value) {
    if (!std::isfinite(value)) return 0.0;
    return std::clamp(value, 0.0, 100.0);
}

} // namespace

LexiconStore::LexiconStore(std::filesystem::path database) {
    int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX;
    if (database.empty() || database == ":memory:") {
        flags |= SQLITE_OPEN_CREATE;
    } else {
        if (!prepareDatabase(database)) {
            setError("cannot prepare private database file");
            return;
        }
        flags |= SQLITE_OPEN_NOFOLLOW;
    }
    if (sqlite3_open_v2(database.c_str(), &database_handle_, flags, nullptr) != SQLITE_OK) {
        setError(database_handle_ ? sqlite3_errmsg(database_handle_) : "cannot open database");
    } else if (enableWriteAheadLogging() && execute("PRAGMA busy_timeout=1000") &&
               execute("PRAGMA foreign_keys=ON") && migrate()) {
        initialized_ = true;
        return;
    }
    if (database_handle_) sqlite3_close_v2(std::exchange(database_handle_, nullptr));
}

LexiconStore::~LexiconStore() {
    std::scoped_lock lock(mutex_);
    if (database_handle_) sqlite3_close_v2(database_handle_);
}

bool LexiconStore::healthy() const {
    std::scoped_lock lock(mutex_);
    return database_handle_ != nullptr && initialized_;
}

std::string LexiconStore::lastError() const {
    std::scoped_lock lock(mutex_);
    return last_error_;
}

void LexiconStore::setError(std::string message) const { last_error_ = std::move(message); }
void LexiconStore::clearError() const { last_error_.clear(); }

bool LexiconStore::execute(const char *sql) const {
    char *error = nullptr;
    if (!database_handle_ || sqlite3_exec(database_handle_, sql, nullptr, nullptr, &error) != SQLITE_OK) {
        setError(error ? error : "sqlite execution failed");
        sqlite3_free(error);
        return false;
    }
    return true;
}

bool LexiconStore::executeQuiet(const char *sql) const {
    char *error = nullptr;
    const bool ok = database_handle_ != nullptr && sqlite3_exec(database_handle_, sql, nullptr, nullptr, &error) == SQLITE_OK;
    sqlite3_free(error);
    return ok;
}

bool LexiconStore::enableWriteAheadLogging() {
    // Let the writer with the RESERVED lock wait for the other reader to exit.
    // The reader may get BUSY without a callback, so it must retry the pragma.
    // Both paths share one deadline and neither replays a migration or a write.
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(1);
    const auto remainingMs = [deadline] {
        return static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count());
    };
    int delayMs = 1;
    for (;;) {
        if (sqlite3_busy_timeout(database_handle_, std::max(1, remainingMs())) != SQLITE_OK) {
            setError(sqlite3_errmsg(database_handle_));
            return false;
        }
        if (execute("PRAGMA journal_mode=WAL")) {
            clearError();
            return true;
        }
        if (sqlite3_errcode(database_handle_) != SQLITE_BUSY) return false;
        const int remaining = remainingMs();
        if (remaining <= 0) return false;
        sqlite3_sleep(std::min(delayMs, remaining));
        if (Clock::now() >= deadline) return false;
        delayMs = std::min(delayMs * 2, 16);
    }
}

bool LexiconStore::migrate() {
    std::scoped_lock lock(mutex_);
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    const char *statements[] = {
        "CREATE TABLE IF NOT EXISTS schema_meta (schema_version INTEGER NOT NULL, created_at INTEGER NOT NULL)",
        "INSERT INTO schema_meta (schema_version, created_at) SELECT 3, strftime('%s','now') WHERE NOT EXISTS (SELECT 1 FROM schema_meta)",
        "CREATE TABLE IF NOT EXISTS lexeme (id INTEGER PRIMARY KEY, reading TEXT NOT NULL, output TEXT NOT NULL, language_tag TEXT NOT NULL DEFAULT 'und', kind TEXT NOT NULL CHECK(kind IN ('manual','learned','replacement')), pinned INTEGER NOT NULL DEFAULT 0, blocked INTEGER NOT NULL DEFAULT 0, base_weight REAL NOT NULL DEFAULT 0, created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL, UNIQUE(reading, output))",
        "CREATE TABLE IF NOT EXISTS selection_stat (lexeme_id INTEGER PRIMARY KEY REFERENCES lexeme(id) ON DELETE CASCADE, select_count INTEGER NOT NULL DEFAULT 0, last_selected_at INTEGER NOT NULL DEFAULT 0, negative_count INTEGER NOT NULL DEFAULT 0)",
        "CREATE INDEX IF NOT EXISTS lexeme_reading_index ON lexeme(reading)",
        "CREATE TABLE IF NOT EXISTS input_preference (token TEXT NOT NULL, scope TEXT NOT NULL DEFAULT '', literal_count INTEGER NOT NULL DEFAULT 0, chinese_count INTEGER NOT NULL DEFAULT 0, last_selected_at INTEGER NOT NULL DEFAULT 0, last_literal INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(token,scope)) WITHOUT ROWID",
    };
    for (const char *sql : statements) {
        if (!execute(sql)) return rollback();
    }
    bool hasLastLiteral = false;
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, "PRAGMA table_info(input_preference)", -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    int status;
    while ((status = sqlite3_step(statement)) == SQLITE_ROW) {
        if (columnText(statement, 1) == "last_literal") hasLastLiteral = true;
    }
    sqlite3_finalize(statement);
    if (status != SQLITE_DONE) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    if (!hasLastLiteral && !execute("ALTER TABLE input_preference ADD COLUMN last_literal INTEGER NOT NULL DEFAULT 0")) {
        return rollback();
    }
    if (!execute("UPDATE schema_meta SET schema_version=3 WHERE schema_version<3")) return rollback();
    if (!execute("COMMIT")) return rollback();
    return true;
}

void LexiconStore::maybeMaintainLocked() {
    if (!initialized_) return;
    ++write_count_;
    if (write_count_ % kPruneWriteInterval == 0) {
        pruneLearnedLocked(5000, 90 * 86400, true);
    }
    if (write_count_ % kCheckpointWriteInterval == 0) {
        sqlite3_wal_checkpoint_v2(database_handle_, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
    }
}

std::optional<LexiconSnapshot> LexiconStore::snapshot() const {
    std::scoped_lock lock(mutex_);
    if (!initialized_ || !execute("BEGIN")) return std::nullopt;
    auto entries = listLocked({});
    auto preferences = entries ? inputPreferencesLocked() : std::nullopt;
    if (!entries || !preferences || !execute("COMMIT")) {
        executeQuiet("ROLLBACK");
        return std::nullopt;
    }
    return LexiconSnapshot{std::move(*entries), std::move(*preferences)};
}

std::vector<Lexeme> LexiconStore::list(std::string_view query) const {
    return tryList(query).value_or(std::vector<Lexeme>{});
}

std::optional<std::vector<Lexeme>> LexiconStore::tryList(std::string_view query) const {
    std::scoped_lock lock(mutex_);
    return listLocked(query);
}

std::optional<std::vector<Lexeme>> LexiconStore::listLocked(std::string_view query) const {
    std::vector<Lexeme> result;
    if (!initialized_) return std::nullopt;
    clearError();
    const char *sql = "SELECT l.id,l.reading,l.output,l.language_tag,l.kind,l.pinned,l.blocked,l.base_weight,"
                      "COALESCE(s.select_count,0),COALESCE(s.last_selected_at,0),COALESCE(s.negative_count,0) "
                      "FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id "
                      "WHERE (?1='' OR l.reading LIKE '%' || ?1 || '%' OR l.output LIKE '%' || ?1 || '%') "
                      "ORDER BY l.pinned DESC,l.updated_at DESC,l.id DESC";
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return std::nullopt;
    }
    bindText(statement, 1, query);
    int status;
    while ((status = sqlite3_step(statement)) == SQLITE_ROW) result.push_back(row(statement));
    sqlite3_finalize(statement);
    if (status != SQLITE_DONE) {
        setError(sqlite3_errmsg(database_handle_));
        return std::nullopt;
    }
    return result;
}

std::vector<Lexeme> LexiconStore::matching(std::string_view reading) const {
    std::scoped_lock lock(mutex_);
    std::vector<Lexeme> result;
    if (!initialized_) return result;
    clearError();
    const char *sql = "SELECT l.id,l.reading,l.output,l.language_tag,l.kind,l.pinned,l.blocked,l.base_weight,"
                      "COALESCE(s.select_count,0),COALESCE(s.last_selected_at,0),COALESCE(s.negative_count,0) "
                      "FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id "
                      "WHERE l.reading=?1 AND l.blocked=0 "
                      "ORDER BY l.pinned DESC,(l.kind='manual') DESC,COALESCE(s.select_count,0) DESC,"
                      "COALESCE(s.last_selected_at,0) DESC,l.base_weight DESC,l.output ASC";
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return result;
    }
    bindText(statement, 1, reading);
    int status;
    while ((status = sqlite3_step(statement)) == SQLITE_ROW) result.push_back(row(statement));
    sqlite3_finalize(statement);
    if (status != SQLITE_DONE) {
        setError(sqlite3_errmsg(database_handle_));
        return {};
    }
    return result;
}

std::vector<InputPreference> LexiconStore::inputPreferences() const {
    std::scoped_lock lock(mutex_);
    return inputPreferencesLocked().value_or(std::vector<InputPreference>{});
}

std::optional<std::vector<InputPreference>> LexiconStore::inputPreferencesLocked() const {
    std::vector<InputPreference> result;
    if (!initialized_) return std::nullopt;
    clearError();
    sqlite3_stmt *statement = nullptr;
    const char *sql = "SELECT token,scope,literal_count,chinese_count,last_selected_at,last_literal FROM input_preference";
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return std::nullopt;
    }
    int status;
    while ((status = sqlite3_step(statement)) == SQLITE_ROW) result.push_back(preferenceRow(statement));
    sqlite3_finalize(statement);
    if (status != SQLITE_DONE) {
        setError(sqlite3_errmsg(database_handle_));
        return std::nullopt;
    }
    return result;
}

std::optional<Lexeme> LexiconStore::upsert(Lexeme lexeme) {
    if (lexeme.reading.empty() || lexeme.output.empty() || lexeme.reading.size() > 256 || lexeme.output.size() > 1024 ||
        lexeme.reading.find('\0') != std::string::npos || lexeme.output.find('\0') != std::string::npos ||
        lexeme.language_tag.size() > 64 || lexeme.language_tag.find('\0') != std::string::npos) {
        return std::nullopt;
    }
    std::scoped_lock lock(mutex_);
    if (!initialized_) return std::nullopt;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return std::nullopt;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return std::optional<Lexeme>{};
    };

    const int64_t now = nowSeconds();
    const double weight = sanitizeBaseWeight(lexeme.base_weight);
    const char *upsertSql = "INSERT INTO lexeme(reading,output,language_tag,kind,pinned,blocked,base_weight,created_at,updated_at) "
                            "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?8) "
                            "ON CONFLICT(reading,output) DO UPDATE SET "
                            "language_tag=excluded.language_tag,kind=excluded.kind,pinned=excluded.pinned,"
                            "blocked=excluded.blocked,base_weight=excluded.base_weight,updated_at=excluded.updated_at "
                            "RETURNING id";
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, upsertSql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    bindText(statement, 1, lexeme.reading);
    bindText(statement, 2, lexeme.output);
    bindText(statement, 3, lexeme.language_tag);
    bindText(statement, 4, lexeme.kind);
    sqlite3_bind_int(statement, 5, lexeme.pinned);
    sqlite3_bind_int(statement, 6, lexeme.blocked);
    sqlite3_bind_double(statement, 7, weight);
    sqlite3_bind_int64(statement, 8, now);

    int64_t lexemeId = 0;
    const bool inserted = sqlite3_step(statement) == SQLITE_ROW;
    if (inserted) lexemeId = sqlite3_column_int64(statement, 0);
    else setError(sqlite3_errmsg(database_handle_));
    sqlite3_finalize(statement);
    if (!inserted) return rollback();

    const char *fetchSql = "SELECT l.id,l.reading,l.output,l.language_tag,l.kind,l.pinned,l.blocked,l.base_weight,"
                           "COALESCE(s.select_count,0),COALESCE(s.last_selected_at,0),COALESCE(s.negative_count,0) "
                           "FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id WHERE l.id=?1";
    if (sqlite3_prepare_v2(database_handle_, fetchSql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    sqlite3_bind_int64(statement, 1, lexemeId);
    std::optional<Lexeme> result;
    if (sqlite3_step(statement) == SQLITE_ROW) result = row(statement);
    else setError(sqlite3_errmsg(database_handle_));
    sqlite3_finalize(statement);
    if (!result || !execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return result;
}

bool LexiconStore::remove(int64_t id, std::optional<LexemeIdentity> expected) {
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    sqlite3_stmt *statement = nullptr;
    const char *sql = expected ? "DELETE FROM lexeme WHERE id=?1 AND reading=?2 AND output=?3"
                               : "DELETE FROM lexeme WHERE id=?1";
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return false;
    }
    sqlite3_bind_int64(statement, 1, id);
    if (expected) {
        bindText(statement, 2, expected->reading);
        bindText(statement, 3, expected->output);
    }
    const bool done = sqlite3_step(statement) == SQLITE_DONE;
    const bool removed = done && sqlite3_changes(database_handle_) == 1;
    if (!done) setError(sqlite3_errmsg(database_handle_));
    sqlite3_finalize(statement);
    if (removed) maybeMaintainLocked();
    return removed;
}

bool LexiconStore::clearLearned() {
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    if (!execute("DELETE FROM lexeme WHERE kind='learned' AND pinned=0 AND blocked=0")) return rollback();
    if (!execute("DELETE FROM selection_stat")) return rollback();
    if (!execute("DELETE FROM input_preference")) return rollback();
    if (!execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return true;
}

bool LexiconStore::recordSelection(std::string_view reading, std::string_view output) {
    if (reading.empty() || output.empty() || reading.size() > 256 || output.size() > 1024) return false;
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    const int64_t now = nowSeconds();
    sqlite3_stmt *statement = nullptr;
    const char *upsert = "INSERT INTO lexeme(reading,output,language_tag,kind,created_at,updated_at) "
                         "VALUES(?1,?2,'und','learned',?3,?3) "
                         "ON CONFLICT(reading,output) DO UPDATE SET updated_at=excluded.updated_at";
    if (sqlite3_prepare_v2(database_handle_, upsert, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    bindText(statement, 1, reading);
    bindText(statement, 2, output);
    sqlite3_bind_int64(statement, 3, now);
    const bool upserted = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!upserted) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }

    const char *increment = "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at,negative_count) "
                            "SELECT id,1,?3,0 FROM lexeme WHERE reading=?1 AND output=?2 "
                            "ON CONFLICT(lexeme_id) DO UPDATE SET "
                            "select_count=select_count+1,last_selected_at=excluded.last_selected_at,"
                            "negative_count=MAX(0,negative_count-1)";
    if (sqlite3_prepare_v2(database_handle_, increment, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    bindText(statement, 1, reading);
    bindText(statement, 2, output);
    sqlite3_bind_int64(statement, 3, now);
    const bool incremented = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!incremented) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    if (!execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return true;
}

bool LexiconStore::recordCommit(std::string_view reading, std::string_view output,
                                std::string_view scope, bool literal,
                                bool recordLexeme, double baseWeight) {
    if (reading.empty() || reading.size() > 256 || scope.size() > 128) return false;
    if (!literal && recordLexeme && (output.empty() || output.size() > 1024)) return false;
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    const int64_t now = nowSeconds();
    const char *prefSql = "INSERT INTO input_preference(token,scope,literal_count,chinese_count,last_selected_at,last_literal) "
                          "VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(token,scope) DO UPDATE SET "
                          "literal_count=literal_count+excluded.literal_count,"
                          "chinese_count=chinese_count+excluded.chinese_count,"
                          "last_selected_at=excluded.last_selected_at,last_literal=excluded.last_literal";
    const auto updatePreference = [&](std::string_view preferenceScope) {
        sqlite3_stmt *statement = nullptr;
        if (sqlite3_prepare_v2(database_handle_, prefSql, -1, &statement, nullptr) != SQLITE_OK) {
            setError(sqlite3_errmsg(database_handle_));
            return false;
        }
        bindText(statement, 1, reading);
        bindText(statement, 2, preferenceScope);
        sqlite3_bind_int(statement, 3, literal ? 1 : 0);
        sqlite3_bind_int(statement, 4, literal ? 0 : 1);
        sqlite3_bind_int64(statement, 5, now);
        sqlite3_bind_int(statement, 6, literal);
        const bool ok = sqlite3_step(statement) == SQLITE_DONE;
        if (!ok) setError(sqlite3_errmsg(database_handle_));
        sqlite3_finalize(statement);
        return ok;
    };
    if (!updatePreference({}) || (!scope.empty() && !updatePreference(scope))) return rollback();

    if (!literal && recordLexeme) {
        const double weight = sanitizeBaseWeight(baseWeight);
        sqlite3_stmt *statement = nullptr;
        const char *upsertSql = "INSERT INTO lexeme(reading,output,language_tag,kind,base_weight,created_at,updated_at) "
                                "VALUES(?1,?2,'und','learned',?3,?4,?4) ON CONFLICT(reading,output) DO UPDATE SET "
                                "blocked=0,"
                                "base_weight=CASE WHEN kind='learned' THEN MAX(base_weight,excluded.base_weight) ELSE base_weight END,"
                                "updated_at=excluded.updated_at";
        if (sqlite3_prepare_v2(database_handle_, upsertSql, -1, &statement, nullptr) != SQLITE_OK) {
            setError(sqlite3_errmsg(database_handle_));
            return rollback();
        }
        bindText(statement, 1, reading);
        bindText(statement, 2, output);
        sqlite3_bind_double(statement, 3, weight);
        sqlite3_bind_int64(statement, 4, now);
        const bool upserted = sqlite3_step(statement) == SQLITE_DONE;
        sqlite3_finalize(statement);
        if (!upserted) {
            setError(sqlite3_errmsg(database_handle_));
            return rollback();
        }

        const char *incSql = "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at,negative_count) "
                             "SELECT id,1,?3,0 FROM lexeme WHERE reading=?1 AND output=?2 "
                             "ON CONFLICT(lexeme_id) DO UPDATE SET "
                             "select_count=select_count+1,last_selected_at=excluded.last_selected_at,"
                             "negative_count=MAX(0,negative_count-1)";
        if (sqlite3_prepare_v2(database_handle_, incSql, -1, &statement, nullptr) != SQLITE_OK) {
            setError(sqlite3_errmsg(database_handle_));
            return rollback();
        }
        bindText(statement, 1, reading);
        bindText(statement, 2, output);
        sqlite3_bind_int64(statement, 3, now);
        const bool incremented = sqlite3_step(statement) == SQLITE_DONE;
        sqlite3_finalize(statement);
        if (!incremented) {
            setError(sqlite3_errmsg(database_handle_));
            return rollback();
        }
    }
    if (!execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return true;
}

bool LexiconStore::penalizeEntry(std::string_view reading, std::string_view output) {
    if (reading.empty() || output.empty() || reading.size() > 256 || output.size() > 1024) return false;
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    // Upsert selection_stat so learned entries created via upsert/importJson are penalized too,
    // without refreshing last_selected_at or lexeme.updated_at.
    const char *sql = "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at,negative_count) "
                      "SELECT id,0,updated_at,1 FROM lexeme "
                      "WHERE reading=?1 AND output=?2 AND kind='learned' AND pinned=0 AND blocked=0 "
                      "ON CONFLICT(lexeme_id) DO UPDATE SET negative_count=negative_count+1";
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return rollback();
    }
    bindText(statement, 1, reading);
    bindText(statement, 2, output);
    const bool ok = sqlite3_step(statement) == SQLITE_DONE;
    if (!ok) setError(sqlite3_errmsg(database_handle_));
    sqlite3_finalize(statement);
    if (!ok || !execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return true;
}

bool LexiconStore::blockEntry(std::string_view reading, std::string_view output) {
    if (reading.empty() || output.empty() || reading.size() > 256 || output.size() > 1024) return false;
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    const int64_t now = nowSeconds();
    const char *sql = "INSERT INTO lexeme(reading,output,language_tag,kind,pinned,blocked,created_at,updated_at) "
                      "VALUES(?1,?2,'und','learned',0,1,?3,?3) ON CONFLICT(reading,output) DO UPDATE SET "
                      "pinned=0,blocked=1,updated_at=excluded.updated_at";
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return false;
    }
    bindText(statement, 1, reading);
    bindText(statement, 2, output);
    sqlite3_bind_int64(statement, 3, now);
    const bool ok = sqlite3_step(statement) == SQLITE_DONE;
    if (!ok) setError(sqlite3_errmsg(database_handle_));
    sqlite3_finalize(statement);
    if (ok) maybeMaintainLocked();
    return ok;
}

bool LexiconStore::pruneLearned(size_t maxLearned, int64_t staleSeconds) {
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    return pruneLearnedLocked(maxLearned, staleSeconds, false);
}

bool LexiconStore::pruneLearnedLocked(size_t maxLearned, int64_t staleSeconds, bool quiet) {
    if (!initialized_) return false;
    const auto beginOk = quiet ? executeQuiet("BEGIN IMMEDIATE") : execute("BEGIN IMMEDIATE");
    if (!beginOk) return false;
    const auto fail = [this, quiet](const char *errorMessage) {
        if (!quiet && errorMessage) setError(errorMessage);
        executeQuiet("ROLLBACK");
        return false;
    };

    const int64_t cutoff = nowSeconds() - std::max<int64_t>(0, staleSeconds);
    sqlite3_stmt *statement = nullptr;

    // Remove stale low-score or heavily penalized learned rows in a bounded batch.
    const char *staleSql =
        "DELETE FROM lexeme WHERE id IN ("
        "SELECT l.id FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id "
        "WHERE l.kind='learned' AND l.pinned=0 AND l.blocked=0 AND ("
        "  (COALESCE(NULLIF(s.last_selected_at,0),l.updated_at) < ?1 "
        "   AND (MIN(COALESCE(s.select_count,0),8) - 2 * COALESCE(s.negative_count,0)) <= 1) "
        "  OR (COALESCE(s.negative_count,0) >= 3 "
        "   AND (MIN(COALESCE(s.select_count,0),8) - 2 * COALESCE(s.negative_count,0)) <= 0)"
        ") ORDER BY COALESCE(NULLIF(s.last_selected_at,0),l.updated_at) ASC, l.id ASC LIMIT ?2)";
    if (sqlite3_prepare_v2(database_handle_, staleSql, -1, &statement, nullptr) != SQLITE_OK) {
        return fail(sqlite3_errmsg(database_handle_));
    }
    sqlite3_bind_int64(statement, 1, cutoff);
    sqlite3_bind_int(statement, 2, kPruneBatchLimit);
    const bool staleOk = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!staleOk) return fail(sqlite3_errmsg(database_handle_));

    // Enforce learned capacity by evicting lowest-value, oldest rows in bounded batches.
    int64_t remainingLearned = 0;
    const char *countSql = "SELECT COUNT(*) FROM lexeme WHERE kind='learned' AND pinned=0 AND blocked=0";
    if (sqlite3_prepare_v2(database_handle_, countSql, -1, &statement, nullptr) != SQLITE_OK) {
        return fail(sqlite3_errmsg(database_handle_));
    }
    if (sqlite3_step(statement) == SQLITE_ROW) remainingLearned = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);

    if (remainingLearned > static_cast<int64_t>(maxLearned)) {
        const int64_t excess = std::min<int64_t>(remainingLearned - static_cast<int64_t>(maxLearned), kPruneBatchLimit);
        const char *capSql =
            "DELETE FROM lexeme WHERE id IN ("
            "SELECT l.id FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id "
            "WHERE l.kind='learned' AND l.pinned=0 AND l.blocked=0 "
            "ORDER BY (MIN(COALESCE(s.select_count,0),8) - 2 * COALESCE(s.negative_count,0)) ASC, "
            "COALESCE(s.negative_count,0) DESC, "
            "COALESCE(NULLIF(s.last_selected_at,0),l.updated_at) ASC, l.id ASC LIMIT ?1)";
        if (sqlite3_prepare_v2(database_handle_, capSql, -1, &statement, nullptr) != SQLITE_OK) {
            return fail(sqlite3_errmsg(database_handle_));
        }
        sqlite3_bind_int64(statement, 1, excess);
        const bool capOk = sqlite3_step(statement) == SQLITE_DONE;
        sqlite3_finalize(statement);
        if (!capOk) return fail(sqlite3_errmsg(database_handle_));
    }

    // Keep input_preference bounded so startup loading remains fast.
    int64_t prefCount = 0;
    if (sqlite3_prepare_v2(database_handle_, "SELECT COUNT(*) FROM input_preference", -1, &statement, nullptr) != SQLITE_OK) {
        return fail(sqlite3_errmsg(database_handle_));
    }
    if (sqlite3_step(statement) == SQLITE_ROW) prefCount = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);

    if (prefCount > static_cast<int64_t>(maxLearned)) {
        const int64_t excess = std::min<int64_t>(prefCount - static_cast<int64_t>(maxLearned), kPruneBatchLimit);
        const char *prefCapSql =
            "DELETE FROM input_preference WHERE (token, scope) IN ("
            "SELECT token, scope FROM input_preference ORDER BY last_selected_at ASC, token ASC, scope ASC LIMIT ?1)";
        if (sqlite3_prepare_v2(database_handle_, prefCapSql, -1, &statement, nullptr) != SQLITE_OK) {
            return fail(sqlite3_errmsg(database_handle_));
        }
        sqlite3_bind_int64(statement, 1, excess);
        const bool prefOk = sqlite3_step(statement) == SQLITE_DONE;
        sqlite3_finalize(statement);
        if (!prefOk) return fail(sqlite3_errmsg(database_handle_));
    }

    const bool commitOk = quiet ? executeQuiet("COMMIT") : execute("COMMIT");
    if (!commitOk) {
        executeQuiet("ROLLBACK");
        return false;
    }
    return true;
}

bool LexiconStore::recordInputPreference(std::string_view token, std::string_view scope, bool literal) {
    if (token.empty() || token.size() > 256 || scope.size() > 128) return false;
    std::scoped_lock lock(mutex_);
    if (!initialized_) return false;
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        executeQuiet("ROLLBACK");
        return false;
    };
    const int64_t now = nowSeconds();
    const char *sql = "INSERT INTO input_preference(token,scope,literal_count,chinese_count,last_selected_at,last_literal) "
                      "VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(token,scope) DO UPDATE SET "
                      "literal_count=literal_count+excluded.literal_count,"
                      "chinese_count=chinese_count+excluded.chinese_count,"
                      "last_selected_at=excluded.last_selected_at,last_literal=excluded.last_literal";
    const auto update = [&](std::string_view preferenceScope) {
        sqlite3_stmt *statement = nullptr;
        if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
            setError(sqlite3_errmsg(database_handle_));
            return false;
        }
        bindText(statement, 1, token);
        bindText(statement, 2, preferenceScope);
        sqlite3_bind_int(statement, 3, literal ? 1 : 0);
        sqlite3_bind_int(statement, 4, literal ? 0 : 1);
        sqlite3_bind_int64(statement, 5, now);
        sqlite3_bind_int(statement, 6, literal);
        const bool updated = sqlite3_step(statement) == SQLITE_DONE;
        if (!updated) setError(sqlite3_errmsg(database_handle_));
        sqlite3_finalize(statement);
        return updated;
    };
    if (!update({}) || (!scope.empty() && !update(scope))) return rollback();
    if (!execute("COMMIT")) return rollback();
    maybeMaintainLocked();
    return true;
}

namespace {

bool prepareDatabase(std::filesystem::path &database) {
    // Resolve user-selected XDG roots, but never a link in place of the database.
    std::error_code ec;
    const auto parent = std::filesystem::canonical(database.has_parent_path() ? database.parent_path() : ".", ec);
    if (ec) return false;
    database = parent / database.filename();

    // Closing a second descriptor on an open database can drop SQLite's POSIX locks.
    // Serialize first creation and never open an existing database outside SQLite.
    static std::mutex creation;
    std::scoped_lock lock(creation);
    for (const auto *suffix : {"-wal", "-shm", "-journal"}) {
        if (userFileState(database.string() + suffix) == UserFileState::Unavailable) return false;
    }
    const auto state = userFileState(database);
    if (state != UserFileState::Missing) return state == UserFileState::Regular;
    const int fd = ::open(database.c_str(), O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd >= 0) return ::close(fd) == 0;
    return errno == EEXIST && userFileState(database) == UserFileState::Regular;
}

} // namespace
} // namespace modernime
