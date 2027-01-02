#pragma once

#include "morgana/domain/sim/OptionalModules.hpp"

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../worlds/RealmBlueprint.kt.
struct RealmTemplate {
    std::string id;
    std::string title;
    std::string description;
    std::optional<std::string> gameFolder = std::nullopt;

    bool operator==(const RealmTemplate&) const = default;
    bool operator<(const RealmTemplate& other) const noexcept {
        if (id != other.id) return id < other.id;
        return gameFolder < other.gameFolder;
    }

    static const RealmTemplate& blank();
    static const RealmTemplate& pack();
    static const std::vector<RealmTemplate>& entries();
    static std::optional<RealmTemplate> fromId(
        std::string_view id,
        const std::vector<RealmTemplate>& extra = {}
    );
};

struct RealmBlueprint {
    static constexpr size_t kMaxName = 40;

    std::string name;
    RealmTemplate tmpl = RealmTemplate::blank();
    std::set<domain::sim::OptionalModule> disabledModules;
    std::optional<std::filesystem::path> pack = std::nullopt;
    bool noCombat = false;
    bool modernSprites = false;
    std::set<domain::sim::OptionalModule> enabledModules;
    std::optional<std::string> uiLayout = std::nullopt;

    std::vector<std::string> problems() const;
};

} // namespace morgana::server
