#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../DocumentStore.kt + IndexedDocumentCollection.
template <typename ID, typename T>
class DocumentCollection {
public:
    virtual ~DocumentCollection() = default;
    virtual std::optional<T> findById(const ID& id) const = 0;
    virtual std::vector<T> findAll() const = 0;
    virtual void save(const ID& id, const T& document) = 0;
    virtual bool deleteById(const ID& id) = 0;
    virtual int count() const = 0;
};

template <typename ID, typename T>
class IndexedDocumentCollection : public DocumentCollection<ID, T> {
public:
    virtual std::vector<T> findByIndex(const std::string& index, const std::string& value) const = 0;
};

namespace detail {

inline std::string sanitizeFileStem(std::string raw) {
    for (char& c : raw) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) c = '_';
    }
    return raw;
}

inline void atomicWriteText(const std::filesystem::path& target, const std::string& payload) {
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path());
    }
    const auto tmp = target.parent_path() / (target.filename().string() + ".tmp");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        ofs << payload;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(target, ec);
        ec.clear();
        std::filesystem::rename(tmp, target, ec);
    }
}

inline std::string readAllText(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

} // namespace detail

template <typename ID, typename T>
class JsonFileDocumentCollection final : public DocumentCollection<ID, T> {
public:
    using StemFn = std::function<std::string(const ID&)>;
    using EncodeFn = std::function<std::string(const T&)>;
    using DecodeFn = std::function<T(const std::string&)>;

    explicit JsonFileDocumentCollection(
        std::filesystem::path directory,
        StemFn idToFileStem = [](const ID& id) {
            if constexpr (std::is_same_v<ID, std::string>) return id;
            else return std::to_string(id);
        },
        EncodeFn encodeFn = [](const T& doc) {
            return domain::schema::toJson(doc).dump(2);
        },
        DecodeFn decodeFn = [](const std::string& text) {
            return domain::schema::fromJson<T>(nlohmann::json::parse(text));
        }
    ) : directory_(std::move(directory)),
        idToFileStem_(std::move(idToFileStem)),
        encodeFn_(std::move(encodeFn)),
        decodeFn_(std::move(decodeFn)) {
        if (!std::filesystem::exists(directory_)) {
            std::filesystem::create_directories(directory_);
        }
    }

    const std::filesystem::path& directory() const noexcept { return directory_; }

    std::optional<T> findById(const ID& id) const override {
        std::lock_guard<std::mutex> lock(mu_);
        const auto p = filePathFor(id);
        if (!std::filesystem::is_regular_file(p)) return std::nullopt;
        return decodeFn_(detail::readAllText(p));
    }

    std::vector<T> findAll() const override {
        std::lock_guard<std::mutex> lock(mu_);
        if (!std::filesystem::is_directory(directory_)) return {};
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(directory_)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<T> out;
        out.reserve(files.size());
        for (const auto& f : files) {
            out.push_back(decodeFn_(detail::readAllText(f)));
        }
        return out;
    }

    void save(const ID& id, const T& document) override {
        std::lock_guard<std::mutex> lock(mu_);
        std::filesystem::create_directories(directory_);
        detail::atomicWriteText(filePathFor(id), encodeFn_(document));
    }

    bool deleteById(const ID& id) override {
        std::lock_guard<std::mutex> lock(mu_);
        std::error_code ec;
        return std::filesystem::remove(filePathFor(id), ec);
    }

    int count() const override {
        std::lock_guard<std::mutex> lock(mu_);
        if (!std::filesystem::is_directory(directory_)) return 0;
        int n = 0;
        for (const auto& entry : std::filesystem::directory_iterator(directory_)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") ++n;
        }
        return n;
    }

private:
    std::filesystem::path filePathFor(const ID& id) const {
        return directory_ / (detail::sanitizeFileStem(idToFileStem_(id)) + ".json");
    }

    std::filesystem::path directory_;
    StemFn idToFileStem_;
    EncodeFn encodeFn_;
    DecodeFn decodeFn_;
    mutable std::mutex mu_;
};

template <typename ID, typename T>
class InMemoryDocumentCollection final : public DocumentCollection<ID, T> {
public:
    std::optional<T> findById(const ID& id) const override {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = store_.find(id);
        return (it == store_.end()) ? std::nullopt : std::optional<T>(it->second);
    }

    std::vector<T> findAll() const override {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<T> out;
        out.reserve(store_.size());
        for (const auto& [k, v] : store_) out.push_back(v);
        return out;
    }

    void save(const ID& id, const T& document) override {
        std::lock_guard<std::mutex> lock(mu_);
        store_[id] = document;
    }

    bool deleteById(const ID& id) override {
        std::lock_guard<std::mutex> lock(mu_);
        return store_.erase(id) > 0;
    }

    int count() const override {
        std::lock_guard<std::mutex> lock(mu_);
        return static_cast<int>(store_.size());
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mu_);
        store_.clear();
    }

private:
    std::map<ID, T> store_;
    mutable std::mutex mu_;
};

} // namespace morgana::persistence
