#include "morgana/persistence/SqliteStorage.hpp"

#include <sqlite3.h>

#include <set>
#include <stdexcept>
#include <string>

namespace morgana::persistence {

bool SqliteDatabase::isValidIdentifier(const std::string& name) noexcept {
    if (name.empty()) return false;
    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || c == '_')) return false;
    }
    return true;
}

std::shared_ptr<SqliteDatabase> SqliteDatabase::open(const std::filesystem::path& path) {
    const auto abs = std::filesystem::absolute(path);
    if (abs.has_parent_path()) {
        std::filesystem::create_directories(abs.parent_path());
    }
    sqlite3* handle = nullptr;
    const int rc = sqlite3_open(abs.string().c_str(), &handle);
    if (rc != SQLITE_OK) {
        const std::string err = handle ? sqlite3_errmsg(handle) : "sqlite3_open failed";
        if (handle) sqlite3_close(handle);
        throw std::runtime_error("Failed to open SQLite database " + abs.string() + ": " + err);
    }
    std::shared_ptr<SqliteDatabase> db(new SqliteDatabase(handle, abs));
    db->exec("PRAGMA journal_mode=WAL");
    db->exec("PRAGMA synchronous=FULL");
    db->exec("PRAGMA busy_timeout=5000");
    return db;
}

SqliteDatabase::SqliteDatabase(sqlite3* handle, std::filesystem::path path)
    : db_(handle), path_(std::move(path)) {}

SqliteDatabase::~SqliteDatabase() {
    close();
}

void SqliteDatabase::ensureOpen() const {
    if (closed_ || !db_) {
        throw std::runtime_error("Database " + path_.string() + " is closed");
    }
}

void SqliteDatabase::close() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!closed_) {
        closed_ = true;
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
    }
}

void SqliteDatabase::execLocked(const std::string& sql) {
    ensureOpen();
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : sqlite3_errmsg(db_);
        if (errMsg) sqlite3_free(errMsg);
        throw std::runtime_error("SQLite error executing '" + sql + "': " + msg);
    }
}

void SqliteDatabase::exec(const std::string& sql) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    execLocked(sql);
}

std::vector<std::string> SqliteDatabase::ensureTableAndIndexes(
    const std::string& table,
    const std::vector<std::string>& indexNames
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    execLocked("CREATE TABLE IF NOT EXISTS \"" + table + "\" (id TEXT PRIMARY KEY, doc TEXT NOT NULL)");

    std::set<std::string> existing;
    {
        sqlite3_stmt* stmt = nullptr;
        const std::string q = "PRAGMA table_info(\"" + table + "\")";
        if (sqlite3_prepare_v2(db_, q.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("SQLite error: ") + sqlite3_errmsg(db_));
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* colName = sqlite3_column_text(stmt, 1);
            if (colName) existing.insert(reinterpret_cast<const char*>(colName));
        }
        sqlite3_finalize(stmt);
    }

    std::vector<std::string> added;
    for (const auto& name : indexNames) {
        const std::string col = "ix_" + name;
        if (existing.find(col) == existing.end()) {
            execLocked("ALTER TABLE \"" + table + "\" ADD COLUMN \"" + col + "\" TEXT");
            added.push_back(name);
        }
    }
    for (const auto& name : indexNames) {
        const std::string col = "ix_" + name;
        execLocked("CREATE INDEX IF NOT EXISTS \"ix_" + table + "_" + name + "\" ON \"" + table + "\"(\"" + col + "\")");
    }
    return added;
}

void SqliteDatabase::upsertDoc(
    const std::string& table,
    const std::vector<std::string>& indexNames,
    const std::string& id,
    const std::string& jsonDoc,
    const std::vector<std::string>& indexValues
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    std::string cols, marks, updates;
    for (const auto& name : indexNames) {
        const std::string col = "ix_" + name;
        cols += ",\"" + col + "\"";
        marks += ",?";
        updates += ",\"" + col + "\"=excluded.\"" + col + "\"";
    }
    const std::string sql = "INSERT INTO \"" + table + "\"(id,doc" + cols + ") VALUES(?,?" + marks +
                            ") ON CONFLICT(id) DO UPDATE SET doc=excluded.doc" + updates;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    sqlite3_bind_text(stmt, 1, id.c_str(), static_cast<int>(id.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, jsonDoc.c_str(), static_cast<int>(jsonDoc.size()), SQLITE_TRANSIENT);
    for (size_t i = 0; i < indexValues.size(); ++i) {
        const auto& v = indexValues[i];
        sqlite3_bind_text(stmt, static_cast<int>(3 + i), v.c_str(), static_cast<int>(v.size()), SQLITE_TRANSIENT);
    }
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SQLite upsert error: ") + sqlite3_errmsg(db_));
    }
}

std::optional<std::string> SqliteDatabase::selectDocById(const std::string& table, const std::string& id) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "SELECT doc FROM \"" + table + "\" WHERE id=?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    sqlite3_bind_text(stmt, 1, id.c_str(), static_cast<int>(id.size()), SQLITE_TRANSIENT);
    std::optional<std::string> out;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* txt = sqlite3_column_text(stmt, 0);
        const int bytes = sqlite3_column_bytes(stmt, 0);
        if (txt) out = std::string(reinterpret_cast<const char*>(txt), static_cast<size_t>(bytes));
    }
    sqlite3_finalize(stmt);
    return out;
}

std::vector<std::string> SqliteDatabase::selectAllDocs(const std::string& table) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "SELECT doc FROM \"" + table + "\" ORDER BY id";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    std::vector<std::string> out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* txt = sqlite3_column_text(stmt, 0);
        const int bytes = sqlite3_column_bytes(stmt, 0);
        if (txt) out.emplace_back(reinterpret_cast<const char*>(txt), static_cast<size_t>(bytes));
    }
    sqlite3_finalize(stmt);
    return out;
}

std::vector<std::pair<std::string, std::string>> SqliteDatabase::selectAllIdDocs(const std::string& table) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "SELECT id, doc FROM \"" + table + "\" ORDER BY id";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    std::vector<std::pair<std::string, std::string>> out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* idTxt = sqlite3_column_text(stmt, 0);
        const int idLen = sqlite3_column_bytes(stmt, 0);
        const unsigned char* docTxt = sqlite3_column_text(stmt, 1);
        const int docLen = sqlite3_column_bytes(stmt, 1);
        if (idTxt && docTxt) {
            out.emplace_back(
                std::string(reinterpret_cast<const char*>(idTxt), static_cast<size_t>(idLen)),
                std::string(reinterpret_cast<const char*>(docTxt), static_cast<size_t>(docLen))
            );
        }
    }
    sqlite3_finalize(stmt);
    return out;
}

std::vector<std::string> SqliteDatabase::selectDocsByIndex(
    const std::string& table,
    const std::string& indexName,
    const std::string& value
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "SELECT doc FROM \"" + table + "\" WHERE \"ix_" + indexName + "\"=? ORDER BY id";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    sqlite3_bind_text(stmt, 1, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    std::vector<std::string> out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* txt = sqlite3_column_text(stmt, 0);
        const int bytes = sqlite3_column_bytes(stmt, 0);
        if (txt) out.emplace_back(reinterpret_cast<const char*>(txt), static_cast<size_t>(bytes));
    }
    sqlite3_finalize(stmt);
    return out;
}

bool SqliteDatabase::deleteDocById(const std::string& table, const std::string& id) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "DELETE FROM \"" + table + "\" WHERE id=?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    sqlite3_bind_text(stmt, 1, id.c_str(), static_cast<int>(id.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SQLite delete error: ") + sqlite3_errmsg(db_));
    }
    return sqlite3_changes(db_) > 0;
}

int SqliteDatabase::countDocs(const std::string& table) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    ensureOpen();
    const std::string sql = "SELECT COUNT(*) FROM \"" + table + "\"";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
    int count = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
}

} // namespace morgana::persistence
