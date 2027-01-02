#include "morgana/server/PluginStorage.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>

namespace morgana::server {

PluginStorage::PluginStorage(std::filesystem::path file) : file_(std::move(file)) {}

std::optional<std::string> PluginStorage::get(const std::string& key) {
    std::lock_guard<std::mutex> lock(mu_);
    auto& map = loadLocked();
    auto it = map.find(key);
    if (it == map.end()) return std::nullopt;
    return it->second;
}

void PluginStorage::set(const std::string& key, const std::string& value) {
    if (key.empty() || key.size() > kMaxKey) {
        throw std::invalid_argument("Storage key must be 1-" + std::to_string(kMaxKey) + " characters");
    }
    if (value.size() > kMaxValue) {
        throw std::invalid_argument("Storage value is longer than " + std::to_string(kMaxValue) + " characters");
    }
    std::lock_guard<std::mutex> lock(mu_);
    auto& map = loadLocked();
    size_t total = key.size() + value.size();
    for (const auto& [k, v] : map) {
        if (k != key) total += k.size() + v.size();
    }
    if (total > kMaxTotal) {
        throw std::invalid_argument("Plugin storage would exceed " + std::to_string(kMaxTotal) + " characters");
    }
    map[key] = value;
    saveLocked(map);
}

bool PluginStorage::remove(const std::string& key) {
    std::lock_guard<std::mutex> lock(mu_);
    auto& map = loadLocked();
    if (map.erase(key) == 0) return false;
    saveLocked(map);
    return true;
}

std::vector<std::string> PluginStorage::keys(std::string_view prefix) {
    std::lock_guard<std::mutex> lock(mu_);
    auto& map = loadLocked();
    std::vector<std::string> out;
    for (const auto& [k, _] : map) {
        if (prefix.empty() || k.rfind(prefix, 0) == 0) {
            out.push_back(k);
        }
    }
    return out; // std::map keys are already sorted.
}

std::map<std::string, std::string>& PluginStorage::loadLocked() {
    if (data_.has_value()) return *data_;
    std::map<std::string, std::string> loaded;
    std::error_code ec;
    if (std::filesystem::exists(file_, ec)) {
        try {
            const auto parsed = nlohmann::json::parse(persistence::detail::readAllText(file_));
            if (!parsed.is_object()) throw std::runtime_error("Plugin storage must be a JSON object");
            for (auto it = parsed.begin(); it != parsed.end(); ++it) {
                if (!it.value().is_string()) throw std::runtime_error("Plugin storage values must be strings");
                loaded[it.key()] = it.value().get<std::string>();
            }
        } catch (...) {
            const auto broken = file_.parent_path() / "storage.broken.json";
            std::filesystem::rename(file_, broken, ec);
            if (ec) {
                std::filesystem::remove(broken, ec);
                ec.clear();
                std::filesystem::rename(file_, broken, ec);
            }
            loaded.clear();
        }
    }
    data_ = std::move(loaded);
    return *data_;
}

void PluginStorage::saveLocked(const std::map<std::string, std::string>& map) const {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [k, v] : map) obj[k] = v;
    persistence::detail::atomicWriteText(file_, obj.dump(2));
}

} // namespace morgana::server
