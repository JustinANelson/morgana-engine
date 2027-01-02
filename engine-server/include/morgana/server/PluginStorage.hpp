#pragma once

#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../plugins/PluginStorage.kt.
class PluginStorage {
public:
    static constexpr size_t kMaxKey = 128;
    static constexpr size_t kMaxValue = 65'536;
    static constexpr size_t kMaxTotal = 4'000'000;

    explicit PluginStorage(std::filesystem::path file);

    std::optional<std::string> get(const std::string& key);
    void set(const std::string& key, const std::string& value);
    bool remove(const std::string& key);
    std::vector<std::string> keys(std::string_view prefix = "");

private:
    std::map<std::string, std::string>& loadLocked();
    void saveLocked(const std::map<std::string, std::string>& map) const;

    std::filesystem::path file_;
    std::mutex mu_;
    std::optional<std::map<std::string, std::string>> data_;
};

} // namespace morgana::server
