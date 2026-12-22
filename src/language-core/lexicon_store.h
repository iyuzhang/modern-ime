#pragma once

#include "contracts/contracts.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace modernime {

struct LexemeIdentity {
    std::string_view reading;
    std::string_view output;
};

struct LexiconSnapshot {
    std::vector<Lexeme> entries;
    std::vector<InputPreference> preferences;
};

// Persists personal lexemes, selection statistics, and mixed-input preferences in SQLite.
class LexiconStore {
public:
    explicit LexiconStore(std::filesystem::path database);
    ~LexiconStore();
    LexiconStore(const LexiconStore &) = delete;
    LexiconStore &operator=(const LexiconStore &) = delete;

    // Reports whether the database opened and completed schema migration cleanly.
    bool healthy() const;
    std::string lastError() const;

    // Reads both parts of the index from one SQLite snapshot, or neither on failure.
    std::optional<LexiconSnapshot> snapshot() const;

    // Lists all lexemes matching an optional reading/output substring filter.
    std::vector<Lexeme> list(std::string_view query = {}) const;
    std::optional<std::vector<Lexeme>> tryList(std::string_view query = {}) const;

    // Lists unblocked lexemes matching the exact reading.
    std::vector<Lexeme> matching(std::string_view reading) const;

    // Lists all persisted Chinese/English input preference counters.
    std::vector<InputPreference> inputPreferences() const;

    // Inserts or updates a lexeme and returns the stored row including statistics.
    std::optional<Lexeme> upsert(Lexeme lexeme);

    // Match the displayed text too when a confirmation can outlive the original row.
    bool remove(int64_t id, std::optional<LexemeIdentity> expected = std::nullopt);

    // Preserves curated and blocked words while clearing learned words, statistics and preferences.
    bool clearLearned();

    // Records a learned selection, incrementing select_count and forgiving negative_count.
    bool recordSelection(std::string_view reading, std::string_view output);

    // Records a literal or Chinese preference increment globally and per scope.
    bool recordInputPreference(std::string_view token, std::string_view scope, bool literal);

    // Records a commit preference and optionally upserts a learned lexeme in one transaction.
    bool recordCommit(std::string_view reading, std::string_view output, std::string_view scope,
                      bool literal, bool recordLexeme = true, double baseWeight = 0.0);

    // Increments negative_count for an unpinned, unblocked learned lexeme without refreshing recency.
    bool penalizeEntry(std::string_view reading, std::string_view output);

    // Marks a reading/output pair as blocked.
    bool blockEntry(std::string_view reading, std::string_view output);

    // Prunes stale, heavily penalized, or over-capacity learned rows in bounded batches.
    bool pruneLearned(size_t maxLearned = 5000, int64_t staleSeconds = 90 * 86400);

    std::string exportJson() const;
    bool importJson(std::string_view document, std::string *reason = nullptr);

private:
    std::optional<std::vector<Lexeme>> listLocked(std::string_view query) const;
    std::optional<std::vector<InputPreference>> inputPreferencesLocked() const;
    bool importEntriesLocked(const std::vector<Lexeme> &entries);
    bool execute(const char *sql) const;
    bool executeQuiet(const char *sql) const;
    bool migrate();
    bool pruneLearnedLocked(size_t maxLearned, int64_t staleSeconds, bool quiet);
    void maybeMaintainLocked();
    void setError(std::string message) const;
    void clearError() const;

    std::filesystem::path database_;
    mutable std::mutex mutex_;
    mutable sqlite3 *database_handle_ = nullptr;
    bool initialized_ = false;
    mutable std::string last_error_;
    uint64_t write_count_ = 0;
};

} // namespace modernime
