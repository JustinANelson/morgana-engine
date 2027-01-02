#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/MapFileFormat.hpp"
#include "morgana/persistence/PasswordHasher.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;

std::string toLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string pad3(const char* prefix, int id) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s_%03d", prefix, id);
    return std::string(buf);
}

std::filesystem::path resolveContentDir(const std::filesystem::path& gameDir, const std::filesystem::path& rootDir) {
    if (gameDir != rootDir) {
        const auto gd = gameDir / "data";
        if (std::filesystem::is_directory(gd)) return gd;
        const auto gw = gameDir / "world";
        if (std::filesystem::is_directory(gw)) return gw;
        return gd;
    }
    const auto rd = rootDir / "data";
    if (std::filesystem::is_directory(rd)) return rd;
    return rootDir / "world";
}

template <typename T>
std::shared_ptr<DocumentCollection<std::string, T>> makePlayerCol(
    const std::shared_ptr<SqliteDatabase>& sqlite,
    const std::string& table,
    const std::filesystem::path& jsonDir,
    std::map<std::string, std::function<std::string(const T&)>> indexes = {}
) {
    if (sqlite) {
        return std::make_shared<SqliteDocumentCollection<std::string, T>>(sqlite, table, std::move(indexes));
    }
    return std::make_shared<JsonFileDocumentCollection<std::string, T>>(jsonDir);
}

} // namespace

// --- AccountRepository ---

std::optional<entity::AccountDocument> AccountRepository::findById(const std::string& id) const {
    return collection_->findById(id);
}

std::optional<entity::AccountDocument> AccountRepository::findByUsername(std::string_view username) const {
    if (auto* idx = dynamic_cast<IndexedDocumentCollection<std::string, entity::AccountDocument>*>(collection_.get())) {
        const auto matches = idx->findByIndex(kIndexUsername, toLowerAscii(username));
        return matches.empty() ? std::nullopt : std::optional<entity::AccountDocument>(matches.front());
    }
    for (const auto& a : collection_->findAll()) {
        if (equalsIgnoreCase(a.username, username)) return a;
    }
    return std::nullopt;
}

std::vector<entity::AccountDocument> AccountRepository::findAll() const { return collection_->findAll(); }
void AccountRepository::save(const entity::AccountDocument& account) { collection_->save(account.id, account); }
bool AccountRepository::remove(const std::string& id) { return collection_->deleteById(id); }
int AccountRepository::count() const { return collection_->count(); }

std::string AccountRepository::hashPassword(std::string_view rawPassword) { return PasswordHasher::hash(rawPassword); }
bool AccountRepository::verifyPassword(std::string_view rawPassword, std::string_view storedHash) { return PasswordHasher::verify(rawPassword, storedHash); }
bool AccountRepository::passwordNeedsUpgrade(std::string_view storedHash) { return PasswordHasher::needsUpgrade(storedHash); }

// --- CharacterRepository ---

std::optional<entity::CharacterState> CharacterRepository::findById(const std::string& id) const {
    return collection_->findById(id);
}

std::optional<entity::CharacterState> CharacterRepository::findByName(std::string_view name) const {
    if (auto* idx = dynamic_cast<IndexedDocumentCollection<std::string, entity::CharacterState>*>(collection_.get())) {
        const auto matches = idx->findByIndex(kIndexName, toLowerAscii(name));
        return matches.empty() ? std::nullopt : std::optional<entity::CharacterState>(matches.front());
    }
    for (const auto& c : collection_->findAll()) {
        if (equalsIgnoreCase(c.name, name)) return c;
    }
    return std::nullopt;
}

std::vector<entity::CharacterState> CharacterRepository::findByAccountId(const std::string& accountId) const {
    if (auto* idx = dynamic_cast<IndexedDocumentCollection<std::string, entity::CharacterState>*>(collection_.get())) {
        return idx->findByIndex(kIndexAccountId, accountId);
    }
    std::vector<entity::CharacterState> out;
    for (const auto& c : collection_->findAll()) {
        if (c.accountId == accountId) out.push_back(c);
    }
    return out;
}

std::vector<entity::CharacterState> CharacterRepository::findAll() const { return collection_->findAll(); }
void CharacterRepository::save(const entity::CharacterState& character) { collection_->save(character.id, character); }
bool CharacterRepository::remove(const std::string& id) { return collection_->deleteById(id); }

// --- WorldContentRepository ---

WorldContentRepository::WorldContentRepository(const std::filesystem::path& baseDir)
    : maps(
          baseDir / "maps",
          [](int id) { return pad3("map", id); },
          [](const map::MapDefinition& m) { return MapFileSerializer::encode(m, 2); },
          [](const std::string& text) { return MapFileSerializer::decode(text, false); }
      ),
      classes(baseDir / "classes", [](int id) { return pad3("class", id); }),
      items(baseDir / "items", [](int id) { return pad3("item", id); }),
      npcs(baseDir / "npcs", [](int id) { return pad3("npc", id); }),
      spells(baseDir / "spells", [](int id) { return pad3("spell", id); }),
      shops(baseDir / "shops", [](int id) { return pad3("shop", id); }),
      resources(baseDir / "resources", [](int id) { return pad3("resource", id); }),
      recipes(baseDir / "recipes", [](int id) { return pad3("recipe", id); }),
      quests(baseDir / "quests", [](int id) { return pad3("quest", id); }),
      events(baseDir / "events", [](int id) { return pad3("event", id); }),
      commonEvents(baseDir / "common_events", [](int id) { return pad3("common_event", id); }),
      animations(baseDir / "animations", [](int id) { return pad3("anim", id); }),
      actionSkills(baseDir / "action_skills", [](int id) { return pad3("action_skill", id); }),
      weaponSets(baseDir / "weapon_sets", [](int id) { return pad3("weapon_set", id); }),
      tilesets(baseDir / "tilesets", [](int id) { return pad3("tileset", id); }) {}

bool WorldContentRepository::isEmpty() const { return maps.count() == 0; }

void WorldContentRepository::loadIntoSimulation(sim::WorldSimulation& sim) const {
    auto loadMap = [](const auto& col, auto& dest) {
        auto all = col.findAll();
        std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        for (auto& d : all) dest[d.id] = std::move(d);
    };
    loadMap(classes, sim.classes);
    loadMap(items, sim.items);
    loadMap(npcs, sim.npcs);
    loadMap(spells, sim.spells);
    loadMap(shops, sim.shops);
    loadMap(resources, sim.resources);
    loadMap(recipes, sim.recipes);
    loadMap(quests, sim.quests);
    loadMap(events, sim.events);
    loadMap(commonEvents, sim.commonEvents);
    loadMap(animations, sim.animations);
    loadMap(actionSkills, sim.actionSkills);
    loadMap(weaponSets, sim.weaponSets);
    loadMap(tilesets, sim.tilesets);

    auto allMaps = maps.findAll();
    std::sort(allMaps.begin(), allMaps.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    for (const auto& m : allMaps) sim.registerMap(m);
}

// --- SocialMarketRepository ---

SocialMarketRepository::SocialMarketRepository(
    std::shared_ptr<DocumentCollection<std::string, entity::GuildDocument>> g,
    std::shared_ptr<DocumentCollection<std::string, entity::MailMessageDocument>> m,
    std::shared_ptr<DocumentCollection<std::string, entity::MarketListingDocument>> mk,
    std::shared_ptr<DocumentCollection<std::string, entity::ExplorationDocument>> ex
) : guilds(std::move(g)), mail(std::move(m)), marketListings(std::move(mk)), exploration(std::move(ex)) {}

SocialMarketRepository::SocialMarketRepository(const std::filesystem::path& baseDir)
    : guilds(std::make_shared<JsonFileDocumentCollection<std::string, entity::GuildDocument>>(baseDir / "guilds")),
      mail(std::make_shared<JsonFileDocumentCollection<std::string, entity::MailMessageDocument>>(baseDir / "mail")),
      marketListings(std::make_shared<JsonFileDocumentCollection<std::string, entity::MarketListingDocument>>(baseDir / "market")),
      exploration(std::make_shared<JsonFileDocumentCollection<std::string, entity::ExplorationDocument>>(baseDir / "exploration")) {}

std::vector<entity::MailMessageDocument> SocialMarketRepository::mailFor(const std::string& characterId) const {
    std::vector<entity::MailMessageDocument> out;
    for (auto& msg : mail->findAll()) {
        if (msg.recipientCharacterId == characterId) out.push_back(std::move(msg));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.sentAtTick != b.sentAtTick) return a.sentAtTick > b.sentAtTick;
        return a.id > b.id;
    });
    return out;
}

// --- MorganaDataStore ---

MorganaDataStore::MorganaDataStore(const std::filesystem::path& rootDir)
    : MorganaDataStore(rootDir, ServerConfig::load(rootDir).playerDataBackend(), rootDir) {}

MorganaDataStore::MorganaDataStore(
    const std::filesystem::path& rootDir,
    PlayerDataBackend playerDataBackend,
    const std::filesystem::path& gameDirIn
) : rootDir_(rootDir),
    gameDir_(gameDirIn.empty() ? rootDir : gameDirIn),
    backend_(playerDataBackend),
    sqlite_(playerDataBackend == PlayerDataBackend::SQLITE ? SqliteDatabase::open(rootDir / kPlayerDbFile) : nullptr),
    contentDir_(resolveContentDir(gameDir_, rootDir_)),
    accounts(makePlayerCol<entity::AccountDocument>(
        sqlite_, "accounts", rootDir_ / "accounts",
        {{AccountRepository::kIndexUsername, [](const entity::AccountDocument& a) { return toLowerAscii(a.username); }}}
    )),
    characters(makePlayerCol<entity::CharacterState>(
        sqlite_, "characters", rootDir_ / "characters",
        {
            {CharacterRepository::kIndexName, [](const entity::CharacterState& c) { return toLowerAscii(c.name); }},
            {CharacterRepository::kIndexAccountId, [](const entity::CharacterState& c) { return c.accountId; }},
        }
    )),
    world(contentDir_),
    social(
        makePlayerCol<entity::GuildDocument>(sqlite_, "guilds", rootDir_ / "social/guilds"),
        makePlayerCol<entity::MailMessageDocument>(sqlite_, "mail", rootDir_ / "social/mail"),
        makePlayerCol<entity::MarketListingDocument>(sqlite_, "market", rootDir_ / "social/market"),
        makePlayerCol<entity::ExplorationDocument>(sqlite_, "exploration", rootDir_ / "social/exploration")
    ),
    worldObjects(rootDir_ / "world-objects"),
    homes(rootDir_ / "homes") {}

MorganaDataStore::~MorganaDataStore() {
    close();
}

void MorganaDataStore::close() {
    if (sqlite_) sqlite_->close();
}

} // namespace morgana::persistence
