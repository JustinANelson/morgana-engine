#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::persistence {

struct HomeDocument {
    static constexpr int kCurrentSchemaVersion = 1;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.HomeDocument"; }
    int schemaVersion = kCurrentSchemaVersion;
    domain::entity::OwnedHome home;
    bool operator==(const HomeDocument&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("schemaVersion", &HomeDocument::schemaVersion),
            domain::schema::field("home", &HomeDocument::home)
        );
    }
};

// Exact port of server-persistence/.../HomeRepository.kt.
class HomeRepository {
public:
    explicit HomeRepository(std::filesystem::path dir) : dir_(std::move(dir)) {}

    std::vector<domain::entity::OwnedHome> loadAll(const std::function<void(const std::string&)>& onProblem = {}) const;
    void save(const domain::entity::OwnedHome& home) const;

private:
    std::filesystem::path fileFor(const std::string& ownerId) const;
    std::filesystem::path dir_;
};

} // namespace morgana::persistence
