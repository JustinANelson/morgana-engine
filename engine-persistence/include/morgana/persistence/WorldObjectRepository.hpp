#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::persistence {

struct WorldObjectsDocument {
    static constexpr int kCurrentSchemaVersion = 1;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.WorldObjectsDocument"; }
    int schemaVersion = kCurrentSchemaVersion;
    int mapId = 0;
    std::vector<domain::entity::WorldObject> objects;
    bool operator==(const WorldObjectsDocument&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("schemaVersion", &WorldObjectsDocument::schemaVersion),
            domain::schema::field("mapId", &WorldObjectsDocument::mapId),
            domain::schema::field("objects", &WorldObjectsDocument::objects)
        );
    }
};

// Exact port of server-persistence/.../WorldObjectRepository.kt.
class WorldObjectRepository {
public:
    explicit WorldObjectRepository(std::filesystem::path dir) : dir_(std::move(dir)) {}

    std::vector<domain::entity::WorldObject> loadAll(const std::function<void(const std::string&)>& onProblem = {}) const;
    void save(int mapId, const std::vector<domain::entity::WorldObject>& objects) const;

private:
    std::filesystem::path fileFor(int mapId) const { return dir_ / ("map_" + std::to_string(mapId) + ".json"); }
    std::filesystem::path dir_;
};

} // namespace morgana::persistence
