#include "language-core/lexicon_store.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <string>

namespace modernime {
namespace {

int64_t nowSeconds() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
void bindText(sqlite3_stmt *statement, int index, std::string_view value) { const char *data = value.empty() ? "" : value.data(); sqlite3_bind_text(statement, index, data, static_cast<int>(value.size()), SQLITE_TRANSIENT); }
std::string columnText(sqlite3_stmt *statement, int index) { const auto *value = reinterpret_cast<const char *>(sqlite3_column_text(statement, index)); return value ? value : ""; }
Lexeme row(sqlite3_stmt *statement) { return {sqlite3_column_int64(statement, 0), columnText(statement, 1), columnText(statement, 2), columnText(statement, 3), columnText(statement, 4), sqlite3_column_int(statement, 5) != 0, sqlite3_column_int(statement, 6) != 0, sqlite3_column_double(statement, 7), static_cast<uint64_t>(sqlite3_column_int64(statement, 8)), sqlite3_column_int64(statement, 9)}; }
InputPreference preferenceRow(sqlite3_stmt *statement) { return {columnText(statement, 0), columnText(statement, 1), static_cast<uint64_t>(sqlite3_column_int64(statement, 2)), static_cast<uint64_t>(sqlite3_column_int64(statement, 3)), sqlite3_column_int64(statement, 4), sqlite3_column_int(statement, 5) != 0}; }
QString asQString(std::string_view value) { return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())); }
std::string asString(const QString &value) { return value.toUtf8().toStdString(); }

} // namespace

LexiconStore::LexiconStore(std::filesystem::path database) : database_(std::move(database)) {
    if (sqlite3_open_v2(database_.c_str(), &database_handle_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr) != SQLITE_OK) { setError(database_handle_ ? sqlite3_errmsg(database_handle_) : "cannot open database"); return; }
    execute("PRAGMA journal_mode=WAL"); execute("PRAGMA foreign_keys=ON"); execute("PRAGMA busy_timeout=1000"); migrate();
}

LexiconStore::~LexiconStore() { std::scoped_lock lock(mutex_); if (database_handle_) sqlite3_close_v2(database_handle_); }
bool LexiconStore::healthy() const { std::scoped_lock lock(mutex_); return database_handle_ != nullptr && last_error_.empty(); }
std::string LexiconStore::lastError() const { std::scoped_lock lock(mutex_); return last_error_; }
void LexiconStore::setError(std::string message) const { last_error_ = std::move(message); }
void LexiconStore::maybeCheckpointLocked() const {
    if (!database_handle_) return;
    if (++write_count_ % 100 != 0) return;
    sqlite3_wal_checkpoint_v2(database_handle_, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
}
bool LexiconStore::execute(const char *sql) const { char *error = nullptr; if (!database_handle_ || sqlite3_exec(database_handle_, sql, nullptr, nullptr, &error) != SQLITE_OK) { setError(error ? error : "sqlite execution failed"); sqlite3_free(error); return false; } return true; }

bool LexiconStore::migrate() {
    std::scoped_lock lock(mutex_);
    if (!execute("BEGIN IMMEDIATE;"
                   "CREATE TABLE IF NOT EXISTS schema_meta (schema_version INTEGER NOT NULL, created_at INTEGER NOT NULL);"
                   "INSERT INTO schema_meta (schema_version, created_at) SELECT 3, strftime('%s','now') WHERE NOT EXISTS (SELECT 1 FROM schema_meta);"
                   "CREATE TABLE IF NOT EXISTS lexeme (id INTEGER PRIMARY KEY, reading TEXT NOT NULL, output TEXT NOT NULL, language_tag TEXT NOT NULL DEFAULT 'und', kind TEXT NOT NULL CHECK(kind IN ('manual','learned','replacement')), pinned INTEGER NOT NULL DEFAULT 0, blocked INTEGER NOT NULL DEFAULT 0, base_weight REAL NOT NULL DEFAULT 0, created_at INTEGER NOT NULL, updated_at INTEGER NOT NULL, UNIQUE(reading, output));"
                   "CREATE TABLE IF NOT EXISTS selection_stat (lexeme_id INTEGER PRIMARY KEY REFERENCES lexeme(id) ON DELETE CASCADE, select_count INTEGER NOT NULL DEFAULT 0, last_selected_at INTEGER NOT NULL DEFAULT 0, negative_count INTEGER NOT NULL DEFAULT 0);"
                   "CREATE INDEX IF NOT EXISTS lexeme_reading_index ON lexeme(reading);"
                   "CREATE TABLE IF NOT EXISTS input_preference (token TEXT NOT NULL, scope TEXT NOT NULL DEFAULT '', literal_count INTEGER NOT NULL DEFAULT 0, chinese_count INTEGER NOT NULL DEFAULT 0, last_selected_at INTEGER NOT NULL DEFAULT 0, last_literal INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(token,scope)) WITHOUT ROWID;"
                   "COMMIT;")) return false;
    bool hasLastLiteral = false;
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(database_handle_, "PRAGMA table_info(input_preference)", -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return false;
    }
    while (sqlite3_step(statement) == SQLITE_ROW) {
        if (columnText(statement, 1) == "last_literal") hasLastLiteral = true;
    }
    sqlite3_finalize(statement);
    if (!hasLastLiteral && !execute("ALTER TABLE input_preference ADD COLUMN last_literal INTEGER NOT NULL DEFAULT 0")) return false;
    return execute("UPDATE schema_meta SET schema_version=3 WHERE schema_version<3");
}

std::vector<Lexeme> LexiconStore::list(std::string_view query) const {
    std::scoped_lock lock(mutex_); std::vector<Lexeme> result; if (!database_handle_) return result;
    const char *sql = "SELECT l.id,l.reading,l.output,l.language_tag,l.kind,l.pinned,l.blocked,l.base_weight,COALESCE(s.select_count,0),COALESCE(s.last_selected_at,0) FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id WHERE (?1='' OR l.reading LIKE '%' || ?1 || '%' OR l.output LIKE '%' || ?1 || '%') ORDER BY l.pinned DESC,l.updated_at DESC,l.id DESC";
    sqlite3_stmt *statement = nullptr; if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) { setError(sqlite3_errmsg(database_handle_)); return result; } bindText(statement, 1, query); while (sqlite3_step(statement) == SQLITE_ROW) result.push_back(row(statement)); sqlite3_finalize(statement); return result;
}

std::vector<Lexeme> LexiconStore::matching(std::string_view reading) const {
    std::scoped_lock lock(mutex_); std::vector<Lexeme> result; if (!database_handle_) return result;
    const char *sql = "SELECT l.id,l.reading,l.output,l.language_tag,l.kind,l.pinned,l.blocked,l.base_weight,COALESCE(s.select_count,0),COALESCE(s.last_selected_at,0) FROM lexeme l LEFT JOIN selection_stat s ON s.lexeme_id=l.id WHERE l.reading=?1 AND l.blocked=0 ORDER BY l.pinned DESC,(l.kind='manual') DESC,COALESCE(s.select_count,0) DESC,COALESCE(s.last_selected_at,0) DESC,l.base_weight DESC,l.output ASC";
    sqlite3_stmt *statement = nullptr; if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) { setError(sqlite3_errmsg(database_handle_)); return result; } bindText(statement, 1, reading); while (sqlite3_step(statement) == SQLITE_ROW) result.push_back(row(statement)); sqlite3_finalize(statement); return result;
}

std::vector<InputPreference> LexiconStore::inputPreferences() const {
    std::scoped_lock lock(mutex_);
    std::vector<InputPreference> result;
    if (!database_handle_) return result;
    sqlite3_stmt *statement = nullptr;
    const char *sql = "SELECT token,scope,literal_count,chinese_count,last_selected_at,last_literal FROM input_preference";
    if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) {
        setError(sqlite3_errmsg(database_handle_));
        return result;
    }
    while (sqlite3_step(statement) == SQLITE_ROW) result.push_back(preferenceRow(statement));
    sqlite3_finalize(statement);
    return result;
}

std::optional<Lexeme> LexiconStore::upsert(Lexeme lexeme) {
    if (lexeme.reading.empty() || lexeme.output.empty() || lexeme.reading.size() > 256 || lexeme.output.size() > 1024) return std::nullopt;
    std::scoped_lock lock(mutex_); if (!database_handle_) return std::nullopt; const int64_t now = nowSeconds();
    const char *sql = "INSERT INTO lexeme(reading,output,language_tag,kind,pinned,blocked,base_weight,created_at,updated_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?8) ON CONFLICT(reading,output) DO UPDATE SET language_tag=excluded.language_tag,kind=excluded.kind,pinned=excluded.pinned,blocked=excluded.blocked,base_weight=excluded.base_weight,updated_at=excluded.updated_at RETURNING id,reading,output,language_tag,kind,pinned,blocked,base_weight,0,0";
    sqlite3_stmt *statement = nullptr; if (sqlite3_prepare_v2(database_handle_, sql, -1, &statement, nullptr) != SQLITE_OK) { setError(sqlite3_errmsg(database_handle_)); return std::nullopt; } bindText(statement, 1, lexeme.reading); bindText(statement, 2, lexeme.output); bindText(statement, 3, lexeme.language_tag); bindText(statement, 4, lexeme.kind); sqlite3_bind_int(statement, 5, lexeme.pinned); sqlite3_bind_int(statement, 6, lexeme.blocked); sqlite3_bind_double(statement, 7, lexeme.base_weight); sqlite3_bind_int64(statement, 8, now); std::optional<Lexeme> result; if (sqlite3_step(statement) == SQLITE_ROW) result = row(statement); else setError(sqlite3_errmsg(database_handle_)); sqlite3_finalize(statement); return result;
}

bool LexiconStore::remove(int64_t id) { std::scoped_lock lock(mutex_); sqlite3_stmt *statement = nullptr; if (!database_handle_ || sqlite3_prepare_v2(database_handle_, "DELETE FROM lexeme WHERE id=?1", -1, &statement, nullptr) != SQLITE_OK) return false; sqlite3_bind_int64(statement, 1, id); const bool result = sqlite3_step(statement) == SQLITE_DONE; sqlite3_finalize(statement); return result; }
bool LexiconStore::clearLearned() { std::scoped_lock lock(mutex_); return execute("BEGIN IMMEDIATE;DELETE FROM lexeme WHERE kind='learned';DELETE FROM input_preference;COMMIT;"); }
bool LexiconStore::recordSelection(std::string_view reading, std::string_view output) {
    if (reading.empty() || output.empty() || reading.size() > 256 || output.size() > 1024) return false;
    std::scoped_lock lock(mutex_);
    if (!database_handle_ || !execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        execute("ROLLBACK");
        return false;
    };
    const int64_t now = nowSeconds();
    sqlite3_stmt *statement = nullptr;
    const char *upsert = "INSERT INTO lexeme(reading,output,language_tag,kind,created_at,updated_at) VALUES(?1,?2,'und','learned',?3,?3) ON CONFLICT(reading,output) DO UPDATE SET updated_at=excluded.updated_at";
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

    const char *increment = "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at) SELECT id,1,?3 FROM lexeme WHERE reading=?1 AND output=?2 ON CONFLICT(lexeme_id) DO UPDATE SET select_count=select_count+1,last_selected_at=excluded.last_selected_at";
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
    maybeCheckpointLocked();
    return true;
}

bool LexiconStore::recordCommit(std::string_view reading, std::string_view output,
                                std::string_view scope, bool literal) {
    if (reading.empty() || reading.size() > 256 || scope.size() > 128) return false;
    if (!literal && (output.empty() || output.size() > 1024)) return false;
    std::scoped_lock lock(mutex_);
    if (!database_handle_ || !execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        execute("ROLLBACK");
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

    if (!literal) {
        sqlite3_stmt *statement = nullptr;
        const char *upsertSql = "INSERT INTO lexeme(reading,output,language_tag,kind,created_at,updated_at) "
                                "VALUES(?1,?2,'und','learned',?3,?3) ON CONFLICT(reading,output) DO UPDATE SET "
                                "blocked=0,updated_at=excluded.updated_at";
        if (sqlite3_prepare_v2(database_handle_, upsertSql, -1, &statement, nullptr) != SQLITE_OK) {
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

        const char *incSql = "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at) "
                             "SELECT id,1,?3 FROM lexeme WHERE reading=?1 AND output=?2 "
                             "ON CONFLICT(lexeme_id) DO UPDATE SET select_count=select_count+1,last_selected_at=excluded.last_selected_at";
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
    maybeCheckpointLocked();
    return true;
}

bool LexiconStore::blockEntry(std::string_view reading, std::string_view output) {
    if (reading.empty() || output.empty() || reading.size() > 256 || output.size() > 1024) return false;
    std::scoped_lock lock(mutex_);
    if (!database_handle_) return false;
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
    if (ok) maybeCheckpointLocked();
    return ok;
}

bool LexiconStore::recordInputPreference(std::string_view token, std::string_view scope, bool literal) {
    if (token.empty() || token.size() > 256 || scope.size() > 128) return false;
    std::scoped_lock lock(mutex_);
    if (!database_handle_ || !execute("BEGIN IMMEDIATE")) return false;
    const auto rollback = [this] {
        execute("ROLLBACK");
        return false;
    };
    const int64_t now = nowSeconds();
    const char *sql = "INSERT INTO input_preference(token,scope,literal_count,chinese_count,last_selected_at,last_literal) VALUES(?1,?2,?3,?4,?5,?6) ON CONFLICT(token,scope) DO UPDATE SET literal_count=literal_count+excluded.literal_count,chinese_count=chinese_count+excluded.chinese_count,last_selected_at=excluded.last_selected_at,last_literal=excluded.last_literal";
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
    maybeCheckpointLocked();
    return true;
}

std::string LexiconStore::exportJson() const { QJsonArray entries; for (const auto &item : list()) entries.append(QJsonObject{{QStringLiteral("reading"), asQString(item.reading)}, {QStringLiteral("output"), asQString(item.output)}, {QStringLiteral("language_tag"), asQString(item.language_tag)}, {QStringLiteral("kind"), asQString(item.kind)}, {QStringLiteral("pinned"), item.pinned}, {QStringLiteral("blocked"), item.blocked}, {QStringLiteral("base_weight"), item.base_weight}}); return QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("modern-ime-lexicon")}, {QStringLiteral("version"), static_cast<int>(kLexiconFormatVersion)}, {QStringLiteral("entries"), entries}}).toJson(QJsonDocument::Compact).toStdString(); }

bool LexiconStore::importJson(std::string_view document, std::string *reason) {
    const auto parsed = QJsonDocument::fromJson(QByteArray(document.data(), static_cast<qsizetype>(document.size()))); if (!parsed.isObject() || parsed.object().value(QStringLiteral("format")) != QStringLiteral("modern-ime-lexicon") || parsed.object().value(QStringLiteral("version")).toInt() != static_cast<int>(kLexiconFormatVersion)) { if (reason) *reason = "unsupported lexicon format"; return false; }
    const auto entries = parsed.object().value(QStringLiteral("entries")).toArray(); if (entries.size() > 100000) { if (reason) *reason = "too many entries"; return false; }
    std::vector<Lexeme> parsed_entries; for (const auto value : entries) { const auto entry = value.toObject(); Lexeme lexeme; lexeme.reading = asString(entry.value(QStringLiteral("reading")).toString()); lexeme.output = asString(entry.value(QStringLiteral("output")).toString()); lexeme.language_tag = asString(entry.value(QStringLiteral("language_tag")).toString(QStringLiteral("und"))); lexeme.kind = asString(entry.value(QStringLiteral("kind")).toString(QStringLiteral("manual"))); lexeme.pinned = entry.value(QStringLiteral("pinned")).toBool(); lexeme.blocked = entry.value(QStringLiteral("blocked")).toBool(); lexeme.base_weight = entry.value(QStringLiteral("base_weight")).toDouble(); if (lexeme.reading.empty() || lexeme.output.empty() || (lexeme.kind != "manual" && lexeme.kind != "learned" && lexeme.kind != "replacement")) { if (reason) *reason = "invalid entry"; return false; } parsed_entries.push_back(std::move(lexeme)); }
    for (auto &entry : parsed_entries) {
        if (!upsert(std::move(entry))) {
            if (reason) *reason = lastError();
            return false;
        }
    }
    return true;
}

} // namespace modernime
