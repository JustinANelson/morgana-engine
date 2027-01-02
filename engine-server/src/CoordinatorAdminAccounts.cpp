#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/CharacterNames.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/GameAssets.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <variant>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;
namespace fs = std::filesystem;

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool eqIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string accessEnumName(access::AccessLevel lvl) {
    switch (lvl) {
        case access::AccessLevel::PLAYER: return "PLAYER";
        case access::AccessLevel::MONITOR: return "MONITOR";
        case access::AccessLevel::MAPPER: return "MAPPER";
        case access::AccessLevel::DEVELOPER: return "DEVELOPER";
        case access::AccessLevel::OWNER: return "OWNER";
    }
    return "PLAYER";
}

std::optional<access::AccessLevel> parseAccessLevel(std::string_view name) {
    const std::string up = toUpper(name);
    if (up == "PLAYER") return access::AccessLevel::PLAYER;
    if (up == "MONITOR") return access::AccessLevel::MONITOR;
    if (up == "MAPPER") return access::AccessLevel::MAPPER;
    if (up == "DEVELOPER") return access::AccessLevel::DEVELOPER;
    if (up == "OWNER") return access::AccessLevel::OWNER;
    return std::nullopt;
}

std::string joinStrings(const std::vector<std::string>& vals, std::string_view sep) {
    std::string out;
    for (size_t i = 0; i < vals.size(); ++i) {
        if (i > 0) out += sep;
        out += vals[i];
    }
    return out;
}

} // namespace

std::optional<entity::AccountDocument> MorganaWorldCoordinator::accountByName(const std::string& name) const {
    return dataStore_.accounts.findByUsername(trim(name));
}

entity::CharacterState* MorganaWorldCoordinator::onlinePlayerByName(const std::string& name) {
    const std::string target = trim(name);
    for (auto& [id, ch] : sim_->players) {
        if (eqIgnoreCase(ch.name, target) && sessionByCharacterId_.contains(id)) {
            return &ch;
        }
    }
    return nullptr;
}

std::optional<validation::ContentCollection> MorganaWorldCoordinator::collectionNamed(
    const std::optional<std::string>& name
) {
    if (!name.has_value()) return std::nullopt;
    for (const auto& e : schema::EnumTraits<validation::ContentCollection>::entries()) {
        if (*name == validation::contentCollectionDirectory(e.value)) return e.value;
    }
    return std::nullopt;
}

fs::path MorganaWorldCoordinator::contentFile(validation::ContentCollection col, int id) const {
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(dataStore_.contentDir(), ec);
    const fs::path base = ec ? dataStore_.contentDir().lexically_normal() : root;
    const fs::path dir = base / validation::contentCollectionDirectory(col);
    const fs::path file = (dir / (validation::contentCollectionFileStem(col, id) + ".json")).lexically_normal();
    const std::string baseStr = base.generic_string();
    const std::string fileStr = file.generic_string();
    if (fileStr.size() <= baseStr.size() || fileStr.compare(0, baseStr.size(), baseStr) != 0 ||
        (fileStr[baseStr.size()] != '/' && baseStr.back() != '/')) {
        throw std::runtime_error("path escapes the content folder");
    }
    return file;
}

std::vector<admin::AdminPlayer> MorganaWorldCoordinator::adminPlayers() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<admin::AdminPlayer> out;
    for (const auto& [id, p] : sim_->players) {
        if (!sessionByCharacterId_.contains(id)) continue;
        out.push_back(admin::AdminPlayer{
            p.id, p.name, p.accountId, p.level,
            p.position.mapId, p.position.tileX, p.position.tileY,
            std::string(access::accessTitle(p.accessLevel))
        });
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return toLower(a.name) < toLower(b.name);
    });
    return out;
}

admin::AdminResult MorganaWorldCoordinator::adminKick(
    const std::string& name,
    const std::string& reason,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto target = findModTarget(name);
    if (!target.has_value()) return admin::AdminResult{false, "No player named " + name + "."};
    if (!target->onlineCharId.has_value()) return admin::AdminResult{false, target->name + " is not online."};
    const std::string why = trim(reason).empty() ? "no reason given" : reason;
    moderation_.audit(actor, "kick", target->name, why);
    disconnectWithReason(*target->onlineCharId, "You were kicked: " + why);
    return admin::AdminResult{true, "Kicked " + target->name + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminSanction(
    SanctionKind kind,
    const std::string& name,
    int64_t durationMillis,
    const std::string& reason,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto target = findModTarget(name);
    if (!target.has_value()) return admin::AdminResult{false, "No player named " + name + "."};
    const std::string why = trim(reason).empty() ? "no reason given" : reason;
    const auto s = moderation_.sanction(kind, target->accountId, target->name, why, actor, durationMillis);
    const std::string length = ModerationService::describeDuration(s.untilMillis, wallClockMillis_());
    if (kind == SanctionKind::BAN) {
        if (target->onlineCharId.has_value()) {
            disconnectWithReason(*target->onlineCharId, "You were banned (" + length + "): " + s.reason);
        }
        return admin::AdminResult{true, "Banned " + target->name + " (" + length + ")."};
    }
    if (target->onlineCharId.has_value()) {
        if (auto it = sessionByCharacterId_.find(*target->onlineCharId); it != sessionByCharacterId_.end() && it->second) {
            sendSystemMessage(it->second, "You have been muted (" + length + "): " + s.reason);
        }
    }
    return admin::AdminResult{true, "Muted " + target->name + " (" + length + ")."};
}

admin::AdminResult MorganaWorldCoordinator::adminLift(
    SanctionKind kind,
    const std::string& name,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto target = findModTarget(name);
    if (!target.has_value()) return admin::AdminResult{false, "No player named " + name + "."};
    if (!moderation_.lift(kind, target->accountId, target->name, actor)) {
        return admin::AdminResult{false, target->name + " is not " +
            (kind == SanctionKind::BAN ? "banned." : "muted.")};
    }
    if (kind == SanctionKind::MUTE && target->onlineCharId.has_value()) {
        if (auto it = sessionByCharacterId_.find(*target->onlineCharId); it != sessionByCharacterId_.end() && it->second) {
            sendSystemMessage(it->second, "You can chat again.");
        }
    }
    return admin::AdminResult{true, std::string(kind == SanctionKind::BAN ? "Lifted the ban on " : "Unmuted ") +
        target->name + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminBroadcast(const std::string& message, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    moderation_.audit(actor, "broadcast", "", message.substr(0, std::min<size_t>(200, message.size())));
    server_pkt::ChatBroadcast pkt;
    pkt.channel = ChatChannel::BROADCAST;
    pkt.senderEntityId = "";
    pkt.senderName = "Server";
    pkt.message = message;
    pkt.colorHex = std::string(chatChannelColorHex(ChatChannel::BROADCAST));
    broadcastToAll(pkt);
    return admin::AdminResult{true, "Sent to " + std::to_string(sessionByCharacterId_.size()) + " online player(s)."};
}

admin::AdminResult MorganaWorldCoordinator::adminReload(const std::string& actor) {
    const auto result = reloadContent();
    if (!result.applied) recordAdminError("content-reload", result.summary);
    moderation_.audit(actor, "reload", "", result.summary.substr(0, std::min<size_t>(200, result.summary.size())));
    return admin::AdminResult{result.applied, result.summary};
}

std::vector<admin::AdminAccount> MorganaWorldCoordinator::adminAccounts() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto all = dataStore_.accounts.findAll();
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) {
        return toLower(a.username) < toLower(b.username);
    });
    std::vector<admin::AdminAccount> out;
    out.reserve(all.size());
    for (const auto& a : all) {
        out.push_back(admin::AdminAccount{
            a.id, a.username, accessEnumName(a.accessLevel),
            static_cast<int>(a.characterIds.size()), a.banned
        });
    }
    return out;
}

admin::AdminResult MorganaWorldCoordinator::adminCreateAccount(
    const std::string& username,
    const std::string& password,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const std::string name = trim(username);
    if (name.size() < 2 || name.size() > 20) {
        return admin::AdminResult{false, "Username must be 2-20 characters."};
    }
    if (accountByName(name).has_value()) {
        return admin::AdminResult{false, "An account named " + name + " already exists."};
    }
    const bool blankPwd = trim(password).empty();
    const std::string secret = blankPwd ? admin::AdminToken::generate() : password;
    const auto accessLvl = ownerPolicy_.isConfiguredOwner(name)
        ? access::AccessLevel::OWNER
        : access::AccessLevel::PLAYER;
    entity::AccountDocument acc;
    acc.id = "acc-" + randomHex(8);
    acc.username = name;
    acc.passwordHash = persistence::AccountRepository::hashPassword(secret);
    acc.accessLevel = accessLvl;
    dataStore_.accounts.save(acc);
    moderation_.audit(actor, "create_account", name, accessEnumName(accessLvl));
    const std::string how = blankPwd ? " with no usable password: enter it with a dev ticket" : "";
    return admin::AdminResult{true, "Created account " + name + " (" + accessEnumName(accessLvl) + ")" + how + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminSetAccess(
    const std::string& username,
    const std::string& accessStr,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto account = accountByName(username);
    if (!account.has_value()) return admin::AdminResult{false, "No account named " + username + "."};
    const auto level = parseAccessLevel(accessStr);
    if (!level.has_value()) {
        return admin::AdminResult{false, "access must be one of: PLAYER, MONITOR, MAPPER, DEVELOPER."};
    }
    if (*level == access::AccessLevel::OWNER) {
        return admin::AdminResult{false, "Owner is granted only through the owner list (owners.txt or MORGANA_OWNERS)."};
    }
    if (account->accessLevel == access::AccessLevel::OWNER) {
        return admin::AdminResult{false, account->username + " is an Owner; edit the owner list instead."};
    }
    for (const auto& cid : account->characterIds) {
        if (sessionByCharacterId_.contains(cid)) {
            return admin::AdminResult{false, account->username + " is online; kick them first so the change applies cleanly."};
        }
    }
    dataStore_.inTransaction([&]() {
        auto accCopy = *account;
        accCopy.accessLevel = *level;
        dataStore_.accounts.save(accCopy);
        for (const auto& cid : account->characterIds) {
            if (auto ch = dataStore_.characters.findById(cid); ch.has_value()) {
                ch->accessLevel = *level;
                dataStore_.characters.save(*ch);
            }
        }
    });
    moderation_.audit(actor, "set_access", account->username, accessEnumName(*level));
    return admin::AdminResult{true, account->username + " is now " + accessEnumName(*level) + "."};
}

std::vector<admin::AdminCharacter> MorganaWorldCoordinator::adminCharacters(const std::optional<std::string>& account) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<entity::CharacterState> chars;
    if (account.has_value()) {
        auto owner = accountByName(*account);
        if (!owner.has_value()) owner = dataStore_.accounts.findById(*account);
        if (!owner.has_value()) return {};
        for (const auto& cid : owner->characterIds) {
            if (auto ch = dataStore_.characters.findById(cid); ch.has_value()) chars.push_back(*ch);
        }
    } else {
        chars = dataStore_.characters.findAll();
    }
    std::sort(chars.begin(), chars.end(), [](const auto& a, const auto& b) {
        return toLower(a.name) < toLower(b.name);
    });
    std::vector<admin::AdminCharacter> out;
    out.reserve(chars.size());
    for (const auto& c : chars) {
        auto lit = sim_->players.find(c.id);
        const auto& live = (lit != sim_->players.end()) ? lit->second : c;
        out.push_back(admin::AdminCharacter{
            c.id, c.name, c.accountId, c.classId, live.level,
            live.position.mapId, live.position.tileX, live.position.tileY,
            sessionByCharacterId_.contains(c.id)
        });
    }
    return out;
}

admin::AdminResult MorganaWorldCoordinator::adminCreateCharacter(
    const std::string& account,
    const std::string& name,
    int classId,
    int spriteId,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto acc = accountByName(account);
    if (!acc.has_value()) return admin::AdminResult{false, "No account named " + account + "."};
    const std::string clean = CharacterNames::clean(name);
    int resolvedClassId = classId;
    if (resolvedClassId <= 0 && !sim_->classes.empty()) resolvedClassId = sim_->classes.begin()->first;
    const content::ClassDefinition* classDef = nullptr;
    if (auto cit = sim_->classes.find(resolvedClassId); cit != sim_->classes.end()) classDef = &cit->second;

    std::optional<std::string> problem = CharacterNames::problem(clean);
    if (!problem.has_value()) {
        if (static_cast<int>(acc->characterIds.size()) >= sessionConfig_.maxCharacters) {
            problem = acc->username + " already has the most characters this realm allows (" +
                      std::to_string(sessionConfig_.maxCharacters) + ").";
        } else {
            const auto existingAcc = dataStore_.accounts.findByUsername(clean);
            if (dataStore_.characters.findByName(clean).has_value() ||
                (existingAcc.has_value() && existingAcc->id != acc->id)) {
                problem = "That name is taken.";
            } else if (!classDef) {
                std::vector<std::string> ids;
                for (const auto& [k, _] : sim_->classes) ids.push_back(std::to_string(k));
                problem = "No such class. Known classes: " + joinStrings(ids, ", ") + ".";
            }
        }
    }
    if (problem.has_value() || !classDef) {
        return admin::AdminResult{false, problem.value_or("No such class.")};
    }

    const std::string newId = "char-" + randomHex(8);
    const auto character = buildNewCharacter(newId, acc->id, clean, *classDef, spriteId, acc->accessLevel);
    dataStore_.inTransaction([&]() {
        dataStore_.characters.save(character);
        auto accCopy = *acc;
        accCopy.characterIds.push_back(newId);
        dataStore_.accounts.save(accCopy);
    });
    moderation_.audit(actor, "create_character", acc->username, clean + " (class " + std::to_string(classDef->id) + ")");
    return admin::AdminResult{true, "Created " + clean + " (class " + std::to_string(classDef->id) + ") on " + acc->username + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminDeleteAccount(const std::string& username, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto account = accountByName(username);
    if (!account.has_value()) return admin::AdminResult{false, "No account named " + username + "."};
    if (account->accessLevel == access::AccessLevel::OWNER) {
        return admin::AdminResult{false, account->username + " is an Owner; remove from the owner list first."};
    }
    for (const auto& cid : account->characterIds) {
        if (auto it = sessionByCharacterId_.find(cid); it != sessionByCharacterId_.end() && it->second) {
            ClientSession* sess = it->second;
            onSessionDisconnected(sess);
            sess->close("Account deleted by operator.");
        }
        exploration_.erase(cid);
        persistenceWriter_.invalidateCharacter(cid);
    }
    dataStore_.inTransaction([&]() {
        for (const auto& cid : account->characterIds) {
            dataStore_.characters.remove(cid);
            dataStore_.social.exploration->deleteById(cid);
        }
        dataStore_.accounts.remove(account->id);
    });
    moderation_.audit(actor, "delete_account", account->username, std::to_string(account->characterIds.size()) + " char(s)");
    return admin::AdminResult{true, "Deleted account " + account->username + " and " +
        std::to_string(account->characterIds.size()) + " character(s)."};
}

admin::AdminResult MorganaWorldCoordinator::adminResetPassword(
    const std::string& username,
    const std::string& newPassword,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto account = accountByName(username);
    if (!account.has_value()) return admin::AdminResult{false, "No account named " + username + "."};
    if (newPassword.size() < 4) return admin::AdminResult{false, "Password must be at least 4 characters."};
    account->passwordHash = persistence::AccountRepository::hashPassword(newPassword);
    dataStore_.accounts.save(*account);
    moderation_.audit(actor, "reset_password", account->username, "");
    return admin::AdminResult{true, "Reset password for " + account->username + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminDeleteCharacter(const std::string& name, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto stored = dataStore_.characters.findByName(trim(name));
    if (!stored.has_value()) return admin::AdminResult{false, "No character named " + name + "."};
    if (auto it = sessionByCharacterId_.find(stored->id); it != sessionByCharacterId_.end() && it->second) {
        ClientSession* sess = it->second;
        onSessionDisconnected(sess);
        sess->close("Character deleted by operator.");
    }
    exploration_.erase(stored->id);
    persistenceWriter_.invalidateCharacter(stored->id);
    dataStore_.inTransaction([&]() {
        dataStore_.characters.remove(stored->id);
        dataStore_.social.exploration->deleteById(stored->id);
        if (auto acc = dataStore_.accounts.findById(stored->accountId); acc.has_value()) {
            auto& ids = acc->characterIds;
            ids.erase(std::remove(ids.begin(), ids.end(), stored->id), ids.end());
            dataStore_.accounts.save(*acc);
        }
    });
    moderation_.audit(actor, "delete_character", stored->name, stored->id);
    return admin::AdminResult{true, "Deleted character " + stored->name + "."};
}

std::optional<admin::AdminTicket> MorganaWorldCoordinator::adminMintTicket(
    const std::string& username,
    int64_t ttlSeconds,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    DevTickets* tickets = devTickets_.load();
    if (!tickets) return std::nullopt;
    const auto account = accountByName(username);
    if (!account.has_value()) return std::nullopt;
    const std::string ticket = tickets->mint(account->username, ttlSeconds);
    moderation_.audit(actor, "mint_ticket", account->username, std::to_string(ttlSeconds) + "s");
    return admin::AdminTicket{ticket, account->username, ttlSeconds};
}

admin::AdminResult MorganaWorldCoordinator::adminWarp(
    const std::string& name,
    int mapId,
    int x,
    int y,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto* player = onlinePlayerByName(name);
    if (!player) return admin::AdminResult{false, name + " is not online."};
    auto mit = sim_->maps.find(mapId);
    if (mit == sim_->maps.end()) return admin::AdminResult{false, "No map " + std::to_string(mapId) + "."};
    const auto& map = mit->second;
    if (x < 0 || x >= map.width || y < 0 || y >= map.height) {
        return admin::AdminResult{false, "(" + std::to_string(x) + ", " + std::to_string(y) +
            ") is outside map " + std::to_string(mapId) + " (" + std::to_string(map.width) +
            " x " + std::to_string(map.height) + ")."};
    }
    if (recorder_) recorder_->markGap("admin warp");
    const std::string pName = player->name;
    const std::string pId = player->id;
    applyScriptEffect(script::effect::WarpPlayer{pId, mapId, x, y});
    moderation_.audit(actor, "warp", pName, "map " + std::to_string(mapId) + " (" + std::to_string(x) + ", " + std::to_string(y) + ")");
    return admin::AdminResult{true, "Warped " + pName + " to map " + std::to_string(mapId) + " (" + std::to_string(x) + ", " + std::to_string(y) + ")."};
}

admin::AdminResult MorganaWorldCoordinator::adminGive(
    const std::string& name,
    int itemId,
    int amount,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto* player = onlinePlayerByName(name);
    if (!player) return admin::AdminResult{false, name + " is not online."};
    auto iit = sim_->items.find(itemId);
    if (iit == sim_->items.end()) return admin::AdminResult{false, "No item " + std::to_string(itemId) + "."};
    if (recorder_) recorder_->markGap("admin give");
    const std::string pName = player->name;
    const std::string pId = player->id;
    const std::string itemName = iit->second.name;
    applyScriptEffect(script::effect::GiveItem{pId, itemId, amount});
    moderation_.audit(actor, "give", pName, std::to_string(amount) + " x item " + std::to_string(itemId));
    // Keep only account/character/ticket/player admin handlers here; content/modules/assets live in CoordinatorAdminContent.cpp.
    return admin::AdminResult{true, "Gave " + pName + " " + std::to_string(amount) + " x " + itemName + "."};
}

} // namespace morgana::server
