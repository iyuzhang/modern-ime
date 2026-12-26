#include "language-core/lexicon_store.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <sqlite3.h>

#include <chrono>
#include <memory>
#include <set>
#include <utility>

namespace modernime {
namespace {

using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

constexpr qsizetype kMaxEntries = 100'000;

std::string encodeBackup(const std::vector<Lexeme> &rows);
QJsonObject encodeEntry(const Lexeme &entry);
std::optional<Lexeme> decodeEntry(const QJsonObject &object);
bool insertEntry(sqlite3_stmt *insert, sqlite3_stmt *stats, const Lexeme &entry, int64_t now);
Statement prepare(sqlite3 *db, const char *sql);

} // namespace

std::string LexiconStore::exportJson() const {
    const auto rows = tryList();
    return rows ? encodeBackup(*rows) : std::string{};
}

bool LexiconStore::importJson(std::string_view document, std::string *reason) {
    const auto fail = [reason](const char *message) {
        if (reason) *reason = message;
        return false;
    };
    if (document.size() > kMaxLexiconBackupBytes) return fail("lexicon backup too large");
    const auto json = QJsonDocument::fromJson(QByteArray::fromRawData(document.data(), document.size()));
    const auto root = json.object();
    const auto entries = root.value(QStringLiteral("entries"));
    if (root.value(QStringLiteral("format")) != QStringLiteral("modern-ime-lexicon") ||
        root.value(QStringLiteral("version")).toInt() != static_cast<int>(kLexiconFormatVersion) ||
        !entries.isArray()) return fail("unsupported lexicon format");
    const auto array = entries.toArray();
    if (array.size() > kMaxEntries) return fail("too many entries");

    std::vector<Lexeme> rows;
    rows.reserve(static_cast<size_t>(array.size()));
    std::set<std::pair<std::string_view, std::string_view>> keys;
    for (const auto &value : array) {
        auto entry = decodeEntry(value.toObject());
        if (!entry) return fail("invalid lexicon entry");
        rows.push_back(std::move(*entry));
        const auto &row = rows.back();
        if (!keys.emplace(row.reading, row.output).second) return fail("duplicate lexicon entry");
    }

    std::scoped_lock lock(mutex_);
    if (!initialized_) return fail("lexicon unavailable");
    clearError();
    if (!execute("BEGIN IMMEDIATE")) return fail("cannot begin lexicon import");
    const auto rollback = [&](const char *message) {
        executeQuiet("ROLLBACK");
        return fail(message);
    };
    if (!importEntriesLocked(rows)) return rollback("could not import lexicon");
    // The merged backup includes existing entries and fields omitted by older exporters.
    const auto merged = listLocked({});
    if (!merged) return rollback("cannot verify imported lexicon");
    if (encodeBackup(*merged).empty()) return rollback("merged lexicon exceeds backup limits");
    if (!execute("COMMIT")) return rollback("cannot commit lexicon import");
    return true;
}

bool LexiconStore::importEntriesLocked(const std::vector<Lexeme> &entries) {
    auto insert = prepare(database_handle_,
        "INSERT INTO lexeme(reading,output,language_tag,kind,pinned,blocked,base_weight,created_at,updated_at) "
        "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?8) ON CONFLICT(reading,output) DO NOTHING RETURNING id");
    auto stats = prepare(database_handle_,
        "INSERT INTO selection_stat(lexeme_id,select_count,last_selected_at,negative_count) VALUES(?1,?2,?3,?4)");
    if (!insert || !stats) {
        setError(sqlite3_errmsg(database_handle_));
        return false;
    }
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    for (const auto &entry : entries) {
        if (!insertEntry(insert.get(), stats.get(), entry, now)) {
            setError(sqlite3_errmsg(database_handle_));
            return false;
        }
    }
    return true;
}

namespace {

std::string encodeBackup(const std::vector<Lexeme> &rows) {
    if (rows.size() > static_cast<size_t>(kMaxEntries)) return {};
    QByteArray bytes(R"({"format":"modern-ime-lexicon","version":)");
    bytes += QByteArray::number(kLexiconFormatVersion);
    bytes += R"(,"entries":[)";
    for (const auto &entry : rows) {
        if (bytes.back() != '[') bytes += ',';
        bytes += QJsonDocument(encodeEntry(entry)).toJson(QJsonDocument::Compact);
        if (static_cast<size_t>(bytes.size()) + 2 > kMaxLexiconBackupBytes) return {};
    }
    bytes += "]}";
    return bytes.toStdString();
}

QJsonObject encodeEntry(const Lexeme &entry) {
    return {
        {QStringLiteral("reading"), QString::fromStdString(entry.reading)},
        {QStringLiteral("output"), QString::fromStdString(entry.output)},
        {QStringLiteral("language_tag"), QString::fromStdString(entry.language_tag)},
        {QStringLiteral("kind"), QString::fromStdString(entry.kind)},
        {QStringLiteral("pinned"), entry.pinned},
        {QStringLiteral("blocked"), entry.blocked},
        {QStringLiteral("base_weight"), entry.base_weight},
        {QStringLiteral("select_count"), static_cast<qint64>(entry.select_count)},
        {QStringLiteral("last_selected_at"), static_cast<qint64>(entry.last_selected_at)},
        {QStringLiteral("negative_count"), static_cast<qint64>(entry.negative_count)},
    };
}

std::optional<Lexeme> decodeEntry(const QJsonObject &object) {
    const auto get = [&object](const QString &name, QJsonValue fallback) {
        const auto value = object.value(name);
        return value.isUndefined() ? fallback : value;
    };
    Lexeme result;
    result.reading = object.value(QStringLiteral("reading")).toString().toStdString();
    result.output = object.value(QStringLiteral("output")).toString().toStdString();
    const auto tag = get(QStringLiteral("language_tag"), QStringLiteral("und"));
    result.language_tag = tag.toString().toStdString();
    result.kind = get(QStringLiteral("kind"), QStringLiteral("manual")).toString().toStdString();
    const auto pinned = get(QStringLiteral("pinned"), false);
    const auto blocked = get(QStringLiteral("blocked"), false);
    result.base_weight = get(QStringLiteral("base_weight"), 0).toDouble(-1);
    const auto count = get(QStringLiteral("select_count"), 0).toInteger(-1);
    const auto negative = get(QStringLiteral("negative_count"), 0).toInteger(-1);
    result.last_selected_at = get(QStringLiteral("last_selected_at"), 0).toInteger(-1);
    if (result.reading.empty() || result.reading.size() > 256 || result.reading.find('\0') != std::string::npos ||
        result.output.empty() || result.output.size() > 1024 || result.output.find('\0') != std::string::npos ||
        !tag.isString() || result.language_tag.size() > 64 || result.language_tag.find('\0') != std::string::npos ||
        (result.kind != "manual" && result.kind != "learned" && result.kind != "replacement") ||
        !pinned.isBool() || !blocked.isBool() || result.base_weight < 0 || result.base_weight > 100 ||
        count < 0 || negative < 0 || result.last_selected_at < 0) return std::nullopt;
    result.pinned = pinned.toBool();
    result.blocked = blocked.toBool();
    result.select_count = static_cast<uint64_t>(count);
    result.negative_count = static_cast<uint64_t>(negative);
    return result;
}

Statement prepare(sqlite3 *db, const char *sql) {
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) != SQLITE_OK) return {nullptr, sqlite3_finalize};
    return {statement, sqlite3_finalize};
}

bool insertEntry(sqlite3_stmt *insert, sqlite3_stmt *stats, const Lexeme &entry, int64_t now) {
    sqlite3_reset(insert);
    const auto bind = [insert](int index, const std::string &text) {
        return sqlite3_bind_text(insert, index, text.c_str(), -1, SQLITE_TRANSIENT) == SQLITE_OK;
    };
    if (!bind(1, entry.reading) || !bind(2, entry.output) || !bind(3, entry.language_tag) || !bind(4, entry.kind) ||
        sqlite3_bind_int(insert, 5, entry.pinned) != SQLITE_OK || sqlite3_bind_int(insert, 6, entry.blocked) != SQLITE_OK ||
        sqlite3_bind_double(insert, 7, entry.base_weight) != SQLITE_OK ||
        sqlite3_bind_int64(insert, 8, now) != SQLITE_OK) return false;

    const auto status = sqlite3_step(insert);
    if (status == SQLITE_DONE) return true;
    if (status != SQLITE_ROW) return false;
    const auto id = sqlite3_column_int64(insert, 0);
    if (sqlite3_step(insert) != SQLITE_DONE) return false;
    if (!entry.select_count && !entry.negative_count && !entry.last_selected_at) return true;

    sqlite3_reset(stats);
    return sqlite3_bind_int64(stats, 1, id) == SQLITE_OK &&
           sqlite3_bind_int64(stats, 2, static_cast<int64_t>(entry.select_count)) == SQLITE_OK &&
           sqlite3_bind_int64(stats, 3, entry.last_selected_at) == SQLITE_OK &&
           sqlite3_bind_int64(stats, 4, static_cast<int64_t>(entry.negative_count)) == SQLITE_OK &&
           sqlite3_step(stats) == SQLITE_DONE;
}

} // namespace
} // namespace modernime
