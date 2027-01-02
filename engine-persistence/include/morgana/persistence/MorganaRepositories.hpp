#pragma once

#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/HomeRepository.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/ServerState.hpp"
#include "morgana/persistence/SqliteStorage.hpp"
#include "morgana/persistence/WorldObjectRepository.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../MorganaRepositories.kt.
class AccountRepository {
public:
    static constexpr const char* kIndexUsername = "username";

    explicit AccountRepository(std::shared_ptr<DocumentCollection<std::string, domain::entity::AccountDocument>> collection)
        : collection_(std::move(collection)) {}

    DocumentCollection<std::string, domain::entity::AccountDocument>& documents() noexcept { return *collection_; }
    const DocumentCollection<std::string, domain::entity::AccountDocument>& documents() const noexcept { return *collection_; }

    std::optional<domain::entity::AccountDocument> findById(const std::string& id) const;
    std::optional<domain::entity::AccountDocument> findByUsername(std::string_view username) const;
    std::vector<domain::entity::AccountDocument> findAll() const;
    void save(const domain::entity::AccountDocument& account);
    bool remove(const std::string& id);
    int count() const;

    static std::string hashPassword(std::string_view rawPassword);
    static bool verifyPassword(std::string_view rawPassword, std::string_view storedHash);
    static bool passwordNeedsUpgrade(std::string_view storedHash);

private:
    std::shared_ptr<DocumentCollection<std::string, domain::entity::AccountDocument>> collection_;
};

class CharacterRepository {
public:
    static constexpr const char* kIndexName = "name";
    static constexpr const char* kIndexAccountId = "account_id";

    explicit CharacterRepository(std::shared_ptr<DocumentCollection<std::string, domain::entity::CharacterState>> collection)
        : collection_(std::move(collection)) {}

    DocumentCollection<std::string, domain::entity::CharacterState>& documents() noexcept { return *collection_; }
    const DocumentCollection<std::string, domain::entity::CharacterState>& documents() const noexcept { return *collection_; }

    std::optional<domain::entity::CharacterState> findById(const std::string& id) const;
    std::optional<domain::entity::CharacterState> findByName(std::string_view name) const;
    std::vector<domain::entity::CharacterState> findByAccountId(const std::string& accountId) const;
    std::vector<domain::entity::CharacterState> findAll() const;
    void save(const domain::entity::CharacterState& character);
    bool remove(const std::string& id);

private:
    std::shared_ptr<DocumentCollection<std::string, domain::entity::CharacterState>> collection_;
};

class WorldContentRepository {
public:
    explicit WorldContentRepository(const std::filesystem::path& baseDir);

    JsonFileDocumentCollection<int, domain::map::MapDefinition> maps;
    JsonFileDocumentCollection<int, domain::content::ClassDefinition> classes;
    JsonFileDocumentCollection<int, domain::item::ItemDefinition> items;
    JsonFileDocumentCollection<int, domain::content::NpcDefinition> npcs;
    JsonFileDocumentCollection<int, domain::content::SpellDefinition> spells;
    JsonFileDocumentCollection<int, domain::content::ShopDefinition> shops;
    JsonFileDocumentCollection<int, domain::content::ResourceDefinition> resources;
    JsonFileDocumentCollection<int, domain::content::RecipeDefinition> recipes;
    JsonFileDocumentCollection<int, domain::event::QuestDefinition> quests;
    JsonFileDocumentCollection<int, domain::event::EventDefinition> events;
    JsonFileDocumentCollection<int, domain::event::CommonEventDefinition> commonEvents;
    JsonFileDocumentCollection<int, domain::content::AnimationDefinition> animations;
    JsonFileDocumentCollection<int, domain::content::ActionSkillDefinition> actionSkills;
    JsonFileDocumentCollection<int, domain::content::WeaponSetDefinition> weaponSets;
    JsonFileDocumentCollection<int, domain::map::TilesetDefinition> tilesets;

    bool isEmpty() const;
    void loadIntoSimulation(domain::sim::WorldSimulation& sim) const;
};

class SocialMarketRepository {
public:
    SocialMarketRepository(
        std::shared_ptr<DocumentCollection<std::string, domain::entity::GuildDocument>> guilds,
        std::shared_ptr<DocumentCollection<std::string, domain::entity::MailMessageDocument>> mail,
        std::shared_ptr<DocumentCollection<std::string, domain::entity::MarketListingDocument>> marketListings,
        std::shared_ptr<DocumentCollection<std::string, domain::entity::ExplorationDocument>> exploration
    );
    explicit SocialMarketRepository(const std::filesystem::path& baseDir);

    std::shared_ptr<DocumentCollection<std::string, domain::entity::GuildDocument>> guilds;
    std::shared_ptr<DocumentCollection<std::string, domain::entity::MailMessageDocument>> mail;
    std::shared_ptr<DocumentCollection<std::string, domain::entity::MarketListingDocument>> marketListings;
    std::shared_ptr<DocumentCollection<std::string, domain::entity::ExplorationDocument>> exploration;

    std::vector<domain::entity::MailMessageDocument> mailFor(const std::string& characterId) const;
};

class MorganaDataStore {
public:
    static constexpr const char* kPlayerDbFile = "player-data.db";

    explicit MorganaDataStore(const std::filesystem::path& rootDir);
    MorganaDataStore(
        const std::filesystem::path& rootDir,
        PlayerDataBackend playerDataBackend,
        const std::filesystem::path& gameDir = {}
    );
    ~MorganaDataStore();

    MorganaDataStore(const MorganaDataStore&) = delete;
    MorganaDataStore& operator=(const MorganaDataStore&) = delete;

    const std::filesystem::path& rootDir() const noexcept { return rootDir_; }
    const std::filesystem::path& gameDir() const noexcept { return gameDir_; }
    const std::filesystem::path& contentDir() const noexcept { return contentDir_; }
    PlayerDataBackend playerDataBackend() const noexcept { return backend_; }

private:
    std::filesystem::path rootDir_;
    std::filesystem::path gameDir_;
    PlayerDataBackend backend_;
    std::shared_ptr<SqliteDatabase> sqlite_;
    std::filesystem::path contentDir_;

public:
    AccountRepository accounts;
    CharacterRepository characters;
    WorldContentRepository world;
    SocialMarketRepository social;
    WorldObjectRepository worldObjects;
    HomeRepository homes;

    ServerState loadServerState() const { return ServerState::load(rootDir_); }
    void saveServerState(const ServerState& state) const { ServerState::save(rootDir_, state); }

    template <typename Fn>
    decltype(auto) inTransaction(Fn&& fn) {
        if (sqlite_) return sqlite_->transaction(std::forward<Fn>(fn));
        return fn();
    }

    void close();
};

} // namespace morgana::persistence
