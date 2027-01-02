#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct sqlite3;

namespace morgana::persistence {

// Exact port of server-persistence/.../SqliteStorage.kt.
// Single sqlite3 connection under a recursive mutex; WAL + synchronous=FULL + busy_timeout=5000.
class SqliteDatabase {
public:
    static std::shared_ptr<SqliteDatabase> open(const std::filesystem::path& path);
    ~SqliteDatabase();

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    const std::filesystem::path& path() const noexcept { return path_; }
    void close();

    void exec(const std::string& sql);
    void upsertDoc(
        const std::string& table,
        const std::vector<std::string>& indexNames,
        const std::string& id,
        const std::string& jsonDoc,
        const std::vector<std::string>& indexValues
    );
    std::optional<std::string> selectDocById(const std::string& table, const std::string& id);
    std::vector<std::string> selectAllDocs(const std::string& table);
    std::vector<std::pair<std::string, std::string>> selectAllIdDocs(const std::string& table);
    std::vector<std::string> selectDocsByIndex(const std::string& table, const std::string& indexName, const std::string& value);
    bool deleteDocById(const std::string& table, const std::string& id);
    int countDocs(const std::string& table);

    // Ensures table exists and any newly declared ix_<name> columns exist; returns newly added column index names.
    std::vector<std::string> ensureTableAndIndexes(const std::string& table, const std::vector<std::string>& indexNames);

    template <typename Fn>
    decltype(auto) transaction(Fn&& fn) {
        std::lock_guard<std::recursive_mutex> lock(mu_);
        ensureOpen();
        if (txDepth_ > 0) {
            ++txDepth_;
            try {
                if constexpr (std::is_void_v<decltype(fn())>) {
                    fn();
                    --txDepth_;
                    return;
                } else {
                    auto result = fn();
                    --txDepth_;
                    return result;
                }
            } catch (...) {
                --txDepth_;
                throw;
            }
        }
        execLocked("BEGIN IMMEDIATE");
        txDepth_ = 1;
        try {
            if constexpr (std::is_void_v<decltype(fn())>) {
                fn();
                execLocked("COMMIT");
                txDepth_ = 0;
                return;
            } else {
                auto result = fn();
                execLocked("COMMIT");
                txDepth_ = 0;
                return result;
            }
        } catch (...) {
            try { execLocked("ROLLBACK"); } catch (...) {}
            txDepth_ = 0;
            throw;
        }
    }

    static bool isValidIdentifier(const std::string& name) noexcept;

private:
    SqliteDatabase(sqlite3* handle, std::filesystem::path path);
    void ensureOpen() const;
    void execLocked(const std::string& sql);

    sqlite3* db_ = nullptr;
    std::filesystem::path path_;
    mutable std::recursive_mutex mu_;
    int txDepth_ = 0;
    bool closed_ = false;
};

template <typename ID, typename T>
class SqliteDocumentCollection final : public IndexedDocumentCollection<ID, T> {
public:
    using IndexFn = std::function<std::string(const T&)>;
    using KeyFn = std::function<std::string(const ID&)>;

    SqliteDocumentCollection(
        std::shared_ptr<SqliteDatabase> db,
        std::string table,
        std::map<std::string, IndexFn> indexes = {},
        KeyFn idToKey = [](const ID& id) {
            if constexpr (std::is_same_v<ID, std::string>) return id;
            else return std::to_string(id);
        }
    ) : db_(std::move(db)), table_(std::move(table)), indexes_(std::move(indexes)), idToKey_(std::move(idToKey)) {
        if (!SqliteDatabase::isValidIdentifier(table_)) {
            throw std::invalid_argument("Invalid table name '" + table_ + "'");
        }
        for (const auto& [name, _] : indexes_) {
            if (!SqliteDatabase::isValidIdentifier(name)) {
                throw std::invalid_argument("Invalid index name '" + name + "'");
            }
            indexNames_.push_back(name);
        }
        const auto added = db_->ensureTableAndIndexes(table_, indexNames_);
        if (!added.empty()) {
            const auto rows = db_->selectAllIdDocs(table_);
            for (const auto& [id, raw] : rows) {
                const T doc = domain::schema::fromJson<T>(nlohmann::json::parse(raw));
                writeRow(id, doc);
            }
        }
    }

    std::optional<T> findById(const ID& id) const override {
        const auto raw = db_->selectDocById(table_, idToKey_(id));
        if (!raw.has_value()) return std::nullopt;
        return domain::schema::fromJson<T>(nlohmann::json::parse(*raw));
    }

    std::vector<T> findAll() const override {
        const auto rows = db_->selectAllDocs(table_);
        std::vector<T> out;
        out.reserve(rows.size());
        for (const auto& r : rows) out.push_back(domain::schema::fromJson<T>(nlohmann::json::parse(r)));
        return out;
    }

    std::vector<T> findByIndex(const std::string& index, const std::string& value) const override {
        if (indexes_.find(index) == indexes_.end()) {
            throw std::invalid_argument("No index '" + index + "' on " + table_);
        }
        const auto rows = db_->selectDocsByIndex(table_, index, value);
        std::vector<T> out;
        out.reserve(rows.size());
        for (const auto& r : rows) out.push_back(domain::schema::fromJson<T>(nlohmann::json::parse(r)));
        return out;
    }

    void save(const ID& id, const T& document) override {
        writeRow(idToKey_(id), document);
    }

    bool deleteById(const ID& id) override {
        return db_->deleteDocById(table_, idToKey_(id));
    }

    int count() const override {
        return db_->countDocs(table_);
    }

private:
    void writeRow(const std::string& key, const T& document) const {
        std::vector<std::string> vals;
        vals.reserve(indexNames_.size());
        for (const auto& name : indexNames_) {
            vals.push_back(indexes_.at(name)(document));
        }
        db_->upsertDoc(table_, indexNames_, key, domain::schema::toJson(document).dump(), vals);
    }

    std::shared_ptr<SqliteDatabase> db_;
    std::string table_;
    std::map<std::string, IndexFn> indexes_;
    std::vector<std::string> indexNames_;
    KeyFn idToKey_;
};

} // namespace morgana::persistence
