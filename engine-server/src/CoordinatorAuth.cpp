#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/CharacterNames.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

bool eqIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

void MorganaWorldCoordinator::rejectLogin(ClientSession* session, const std::string& message) {
    if (!session) return;
    const int failures = ++authFailures_[session->sessionId()];
    if (failures >= CoordinatorConstants::kMaxAuthFailures) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Too many failed login attempts. Disconnecting.";
        session->send(res);
        reportAbuse(session, "repeated failed logins");
        session->close("Too many failed login attempts");
    } else {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = message;
        session->send(res);
    }
}

void MorganaWorldCoordinator::handleAuthentication(
    ClientSession* session,
    const client_pkt::Authenticate& pkt,
    const CredentialCheck* check
) {
    if (!session) return;
    std::set<std::string> caps(pkt.capabilities.begin(), pkt.capabilities.end());
    clientCapabilitiesBySession_[session->sessionId()] = caps;
    session->useBinaryFrames(caps.contains(std::string(ProtocolCapabilities::kCborFrames)));

    if (pkt.protocolVersion != kProtocolVersion) {
        const std::string theirs = (pkt.protocolVersion == 0)
            ? "no protocol version"
            : ("protocol " + std::to_string(pkt.protocolVersion));
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Protocol mismatch: this server speaks protocol " + std::to_string(kProtocolVersion) +
                      " but your client sent " + theirs + ". Please update your client.";
        res.serverProtocolVersion = kProtocolVersion;
        session->send(res);
        return;
    }
    if (session->characterId().has_value()) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Already logged in on this connection.";
        session->send(res);
        return;
    }
    if (pkt.password.size() > InputLimits::kMaxPassword) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Password must be at most " + std::to_string(InputLimits::kMaxPassword) + " characters.";
        session->send(res);
        return;
    }
    const std::string cleanUser = trim(pkt.username);
    if (cleanUser.size() < 2 || cleanUser.size() > 20) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Username must be 2\xe2\x80\x93" "20 characters.";
        session->send(res);
        return;
    }

    auto account = dataStore_.accounts.findByUsername(cleanUser);
    const bool supportsCharSelect =
        sessionConfig_.maxCharacters > 1 &&
        caps.contains(std::string(ProtocolCapabilities::kCharacterSelect));

    if (!account.has_value()) {
        if (!pkt.registerIfNew) {
            rejectLogin(session, "Account not found.");
            return;
        }
        const bool grantOwner = ownerPolicy_.grantsOwnerOnRegistration(
            cleanUser,
            dataStore_.accounts.count() == 0,
            session->isLoopback()
        );
        const access::AccessLevel initialAccess = grantOwner ? access::AccessLevel::OWNER : access::AccessLevel::PLAYER;
        const std::string newAccId = "acc-" + randomHex(8);
        const std::string passwordHash = (check && !check->storedHash.has_value() && check->freshHash.has_value())
            ? *check->freshHash
            : persistence::AccountRepository::hashPassword(pkt.password);

        if (supportsCharSelect) {
            entity::AccountDocument doc;
            doc.id = newAccId;
            doc.username = cleanUser;
            doc.passwordHash = passwordHash;
            doc.accessLevel = initialAccess;
            dataStore_.accounts.save(doc);
            account = std::move(doc);
        } else {
            const std::string newCharId = "char-" + randomHex(8);
            auto cit = sim_->classes.find(pkt.requestedClassId);
            if (cit == sim_->classes.end()) cit = sim_->classes.begin();
            if (cit == sim_->classes.end()) {
                server_pkt::AuthResult res;
                res.success = false;
                res.message = "No character classes configured on this server.";
                session->send(res);
                return;
            }
            auto newChar = buildNewCharacter(newCharId, newAccId, cleanUser, cit->second, pkt.requestedSpriteId, initialAccess);
            entity::AccountDocument doc;
            doc.id = newAccId;
            doc.username = cleanUser;
            doc.passwordHash = passwordHash;
            doc.accessLevel = initialAccess;
            doc.characterIds = {newCharId};
            dataStore_.inTransaction([&]() {
                dataStore_.accounts.save(doc);
                dataStore_.characters.save(newChar);
            });
            account = std::move(doc);
        }
    } else {
        const bool trusted = (check && check->storedHash.has_value() && *check->storedHash == account->passwordHash);
        const bool verified = trusted
            ? check->verified
            : persistence::AccountRepository::verifyPassword(pkt.password, account->passwordHash);
        if (!verified) {
            rejectLogin(session, "Invalid password.");
            return;
        }
        if (auto why = banMessage(*account); why.has_value()) {
            server_pkt::AuthResult res;
            res.success = false;
            res.message = *why;
            session->send(res);
            return;
        }
        bool changed = false;
        if (persistence::AccountRepository::passwordNeedsUpgrade(account->passwordHash)) {
            account->passwordHash = (trusted && check->freshHash.has_value())
                ? *check->freshHash
                : persistence::AccountRepository::hashPassword(pkt.password);
            changed = true;
        }
        if (account->accessLevel != access::AccessLevel::OWNER && ownerPolicy_.isConfiguredOwner(cleanUser)) {
            account->accessLevel = access::AccessLevel::OWNER;
            changed = true;
        }
        if (changed) dataStore_.accounts.save(*account);
    }

    if (supportsCharSelect) {
        authFailures_.erase(session->sessionId());
        offerCharacters(session, *account);
        return;
    }
    completeLogin(session, *account);
}

std::vector<realms::RealmClassSummary> MorganaWorldCoordinator::realmClassSummaries() const {
    std::vector<realms::RealmClassSummary> out;
    out.reserve(sim_->classes.size());
    for (const auto& [_, c] : sim_->classes) {
        realms::RealmClassSummary s;
        s.id = c.id;
        s.name = c.name;
        s.description = c.description;
        s.spriteId = c.spriteIds.empty() ? 1 : c.spriteIds.front();
        out.push_back(std::move(s));
    }
    return out;
}

entity::CharacterState MorganaWorldCoordinator::buildNewCharacter(
    const std::string& id,
    const std::string& accountId,
    const std::string& name,
    const content::ClassDefinition& classDef,
    int requestedSpriteId,
    access::AccessLevel accessLvl
) const {
    item::Inventory inv;
    inv = inv.grownTo(sim_->game.definition().inventorySlots);
    std::map<item::EquipmentSlot, item::ItemStack> equippedMap;
    for (const auto& stack : classDef.startingItems) {
        auto iit = sim_->items.find(stack.itemId);
        if (iit == sim_->items.end()) continue;
        const auto& itemDef = iit->second;
        const auto equipSlot = itemDef.equipmentSlotOrNull();
        bool canAutoEquip = classDef.autoEquipStartingItems &&
                            equipSlot.has_value() &&
                            sim_->game.definition().hasSlot(*equipSlot) &&
                            !equippedMap.contains(*equipSlot);
        if (canAutoEquip && itemDef.twoHanded && equippedMap.contains(item::EquipmentSlot{"SHIELD"})) {
            canAutoEquip = false;
        }
        if (canAutoEquip && *equipSlot == item::EquipmentSlot{"SHIELD"}) {
            if (auto wit = equippedMap.find(item::EquipmentSlot{"WEAPON"}); wit != equippedMap.end()) {
                if (auto wiit = sim_->items.find(wit->second.itemId); wiit != sim_->items.end() && wiit->second.twoHanded) {
                    canAutoEquip = false;
                }
            }
        }
        if (canAutoEquip) {
            item::ItemStack eq = stack;
            eq.amount = 1;
            equippedMap[*equipSlot] = eq;
            if (stack.amount > 1) {
                inv = inv.addItem(itemDef, stack.amount - 1).updatedInventory;
            }
        } else {
            inv = inv.addItem(itemDef, stack.amount).updatedInventory;
        }
    }

    std::map<std::string, int> baseAttrs;
    for (const auto& a : sim_->game.definition().attributes) {
        auto bit = classDef.baseAttributes.find(a.id);
        baseAttrs[a.id] = (bit != classDef.baseAttributes.end()) ? bit->second : a.base;
    }

    entity::CharacterState ch;
    ch.id = id;
    ch.accountId = accountId;
    ch.name = name;
    ch.classId = classDef.id;
    ch.spriteId = (requestedSpriteId > 0) ? requestedSpriteId : (classDef.spriteIds.empty() ? 1 : classDef.spriteIds.front());
    ch.accessLevel = accessLvl;
    ch.attributes = std::move(baseAttrs);
    ch.position = spatial::WorldPosition::fromTile(classDef.startMapId, classDef.startX, classDef.startY, spatial::Direction::DOWN);
    ch.inventory = std::move(inv);
    ch.equipment = item::EquipmentLoadout{std::move(equippedMap)};
    ch.knownSpellIds = classDef.startingSpellIds;
    ch.hotbar.clear();
    for (int i = 0; i < 10; ++i) ch.hotbar.push_back(entity::HotbarSlot{i});
    return ch.recalculateVitals(sim_->game.toCore(), sim_->items, true);
}

void MorganaWorldCoordinator::offerCharacters(
    ClientSession* session,
    const entity::AccountDocument& account,
    const std::string& message
) {
    if (!session) return;
    pendingAccountBySession_[session->sessionId()] = account.id;
    std::vector<CharacterSlot> slots;
    for (const auto& cid : account.characterIds) {
        auto ch = dataStore_.characters.findById(cid);
        if (!ch.has_value()) continue;
        std::string clsName = "Adventurer";
        if (auto cit = sim_->classes.find(ch->classId); cit != sim_->classes.end()) clsName = cit->second.name;
        slots.push_back(CharacterSlot{ch->id, ch->name, ch->classId, clsName, ch->level, ch->spriteId});
    }

    server_pkt::CharacterList list;
    list.characters = std::move(slots);
    list.maxCharacters = sessionConfig_.maxCharacters;
    list.classes = realmClassSummaries();
    list.message = message;
    list.appearance = sim_->game.definition().appearance;
    list.gameName = sim_->game.definition().name;
    list.sprites = sim_->game.definition().sprites;
    if (sim_->game.definition().ui.has_value()) list.uiSkin = sim_->game.definition().ui->skin;

    auto capsIt = clientCapabilitiesBySession_.find(session->sessionId());
    const bool wantsArt = (capsIt != clientCapabilitiesBySession_.end() &&
                           capsIt->second.contains(std::string(ProtocolCapabilities::kCharacterArt)));
    const bool artV2 = (capsIt != clientCapabilitiesBySession_.end() &&
                        capsIt->second.contains(std::string(ProtocolCapabilities::kArtV2)));
    if (wantsArt && assetBaseUrl_.has_value()) {
        auto m = gameAssets_->manifestFor(artV2);
        if (!m.assets.empty()) {
            list.assetManifest = std::move(m);
            list.assetBaseUrl = assetBaseUrl_;
            list.assetBatch = (assetBaseUrl_->find("{host}") != std::string::npos);
        }
    }
    session->send(list);
}

void MorganaWorldCoordinator::handleCharacterRequest(ClientSession* session, const ClientPacket& packet) {
    if (!session) return;
    auto pIt = pendingAccountBySession_.find(session->sessionId());
    auto account = (pIt != pendingAccountBySession_.end()) ? dataStore_.accounts.findById(pIt->second) : std::nullopt;
    if (!account.has_value() || session->characterId().has_value()) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Sign in first.";
        session->send(res);
        return;
    }
    if (auto why = banMessage(*account); why.has_value()) {
        pendingAccountBySession_.erase(session->sessionId());
        server_pkt::AuthResult res;
        res.success = false;
        res.message = *why;
        session->send(res);
        return;
    }

    if (const auto* choose = std::get_if<client_pkt::ChooseCharacter>(&packet)) {
        const bool owned = std::find(account->characterIds.begin(), account->characterIds.end(), choose->characterId) != account->characterIds.end();
        const auto chosen = owned ? dataStore_.characters.findById(choose->characterId) : std::nullopt;
        if (!chosen.has_value()) offerCharacters(session, *account, "That character was not found.");
        else if (chosen->fallen) offerCharacters(session, *account, chosen->name + " has fallen permanently and cannot re-enter the world.");
        else completeLogin(session, *account, choose->characterId);
    } else if (const auto* create = std::get_if<client_pkt::CreateCharacter>(&packet)) {
        const std::string name = CharacterNames::clean(create->name);
        auto cit = sim_->classes.find(create->classId);
        std::optional<std::string> problem = CharacterNames::problem(name);
        if (!problem.has_value()) {
            if (static_cast<int>(account->characterIds.size()) >= sessionConfig_.maxCharacters) {
                problem = "You already have the most characters this realm allows (" + std::to_string(sessionConfig_.maxCharacters) + ").";
            } else {
                const auto existingAcc = dataStore_.accounts.findByUsername(name);
                if (dataStore_.characters.findByName(name).has_value() ||
                    (existingAcc.has_value() && existingAcc->id != account->id)) {
                    problem = "That name is taken.";
                } else if (cit == sim_->classes.end()) {
                    problem = "Pick a class.";
                }
            }
        }
        if (problem.has_value() || cit == sim_->classes.end()) {
            offerCharacters(session, *account, problem.value_or("Pick a class."));
            return;
        }
        const std::string newId = "char-" + randomHex(8);
        auto character = buildNewCharacter(newId, account->id, name, cit->second, create->spriteId, account->accessLevel);
        if (sim_->game.definition().appearance.has_value()) {
            const auto baseLayers = sim_->game.definition().appearance->resolveBaseLayers(create->appearance);
            if (!baseLayers.empty()) character.paperdollBaseLayers = baseLayers;
        }
        auto updated = *account;
        updated.characterIds.push_back(newId);
        dataStore_.inTransaction([&]() {
            dataStore_.characters.save(character);
            dataStore_.accounts.save(updated);
        });
        completeLogin(session, updated, newId);
    } else if (const auto* del = std::get_if<client_pkt::DeleteCharacter>(&packet)) {
        const bool owned = std::find(account->characterIds.begin(), account->characterIds.end(), del->characterId) != account->characterIds.end();
        const auto stored = owned ? dataStore_.characters.findById(del->characterId) : std::nullopt;
        std::optional<std::string> problem;
        if (!stored.has_value()) problem = "That character was not found.";
        else if (!eqIgnoreCase(stored->name, trim(del->confirmName))) problem = "Type the character's name to confirm.";
        else if (sessionByCharacterId_.contains(stored->id) || sim_->players.contains(stored->id)) problem = "That character is in the world right now.";
        else if (stored->guildId.has_value()) problem = "Leave the guild before deleting this character.";
        if (problem.has_value() || !stored.has_value()) {
            offerCharacters(session, *account, problem.value_or("That character was not found."));
            return;
        }
        auto updated = *account;
        updated.characterIds.erase(std::remove(updated.characterIds.begin(), updated.characterIds.end(), stored->id), updated.characterIds.end());
        persistenceWriter_.invalidateCharacter(stored->id);
        dataStore_.inTransaction([&]() {
            dataStore_.characters.remove(stored->id);
            dataStore_.social.exploration->deleteById(stored->id);
            dataStore_.accounts.save(updated);
        });
        offerCharacters(session, updated, "Deleted " + stored->name + ".");
    }
}

void MorganaWorldCoordinator::handleResume(ClientSession* session, const client_pkt::ResumeSession& pkt) {
    if (!session) return;
    std::set<std::string> caps(pkt.capabilities.begin(), pkt.capabilities.end());
    clientCapabilitiesBySession_[session->sessionId()] = caps;
    session->useBinaryFrames(caps.contains(std::string(ProtocolCapabilities::kCborFrames)));

    if (pkt.protocolVersion != kProtocolVersion) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Protocol mismatch: please update your client.";
        res.serverProtocolVersion = kProtocolVersion;
        session->send(res);
        return;
    }
    if (session->characterId().has_value()) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "Already logged in on this connection.";
        session->send(res);
        return;
    }

    auto* tickets = devTickets_.load();
    if (tickets && pkt.token.rfind(DevTickets::kPrefix, 0) == 0) {
        const auto redeemedUser = tickets->redeem(pkt.token);
        const auto acc = redeemedUser.has_value() ? dataStore_.accounts.findByUsername(*redeemedUser) : std::nullopt;
        if (!acc.has_value()) {
            rejectLogin(session, "That login ticket is invalid, expired or already used.");
            return;
        }
        if (auto why = banMessage(*acc); why.has_value()) {
            server_pkt::AuthResult res;
            res.success = false;
            res.message = *why;
            session->send(res);
            return;
        }
        tips_.quietAccount(acc->id);
        completeLogin(session, *acc, std::nullopt);
        return;
    }

    if (!sessionConfig_.resume) {
        rejectLogin(session, "Session resume is disabled on this server. Please log in again.");
        return;
    }
    const auto redeemed = resumeTokens_.redeemEntry(pkt.token);
    const auto acc = redeemed.has_value() ? dataStore_.accounts.findById(redeemed->accountId) : std::nullopt;
    if (!acc.has_value()) {
        rejectLogin(session, "Your session expired. Please log in again.");
        return;
    }
    if (auto why = banMessage(*acc); why.has_value()) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = *why;
        session->send(res);
        return;
    }
    completeLogin(session, *acc, redeemed->characterId);
}

void MorganaWorldCoordinator::evictExistingSession(const std::string& characterId, ClientSession* replacement) {
    auto it = sessionByCharacterId_.find(characterId);
    if (it == sessionByCharacterId_.end() || !it->second || it->second == replacement) return;
    ClientSession* old = it->second;
    old->send(server_pkt::SessionEnded{"Signed in from another location.", false});
    onSessionDisconnected(old);
    old->setCharacterId(std::nullopt);
    old->close("Signed in from another location");
}

void MorganaWorldCoordinator::completeLogin(
    ClientSession* session,
    const entity::AccountDocument& account,
    const std::optional<std::string>& requestedCharacterId
) {
    if (!session) return;
    authFailures_.erase(session->sessionId());
    pendingAccountBySession_.erase(session->sessionId());

    std::optional<std::string> characterId;
    if (requestedCharacterId.has_value() &&
        std::find(account.characterIds.begin(), account.characterIds.end(), *requestedCharacterId) != account.characterIds.end()) {
        characterId = *requestedCharacterId;
    } else if (!account.characterIds.empty()) {
        characterId = account.characterIds.front();
    }
    auto storedChar = characterId.has_value() ? dataStore_.characters.findById(*characterId) : std::nullopt;
    if (!storedChar.has_value()) {
        server_pkt::AuthResult res;
        res.success = false;
        res.message = "This account has no character to play. Sign in with a client that can create one.";
        session->send(res);
        return;
    }

    auto syncedChar = *storedChar;
    syncedChar.accessLevel = account.accessLevel;

    std::vector<std::string> otherOnline;
    for (const auto& [oid, _] : sessionByCharacterId_) {
        if (oid == syncedChar.id) continue;
        if (auto pit = sim_->players.find(oid); pit != sim_->players.end() && pit->second.accountId == account.id) {
            otherOnline.push_back(oid);
        }
    }
    for (const auto& oid : otherOnline) evictExistingSession(oid, session);
    evictExistingSession(syncedChar.id, session);

    session->setCharacterId(syncedChar.id);
    sessionByCharacterId_[syncedChar.id] = session;

    const bool reattached = (ghostRemoveAtTick_.erase(syncedChar.id) > 0) && sim_->players.contains(syncedChar.id);
    const auto spawnEvents = reattached ? std::vector<sim::WorldSimulationEvent>{} : runInput(replay::input::SpawnPlayer{syncedChar});
    const auto liveChar = sim_->players.contains(syncedChar.id) ? sim_->players.at(syncedChar.id) : syncedChar;

    std::vector<std::string> activeCaps;
    if (sim_->modules.isEnabled(sim::OptionalModule::SOFT_SEAMS)) activeCaps.emplace_back(ProtocolCapabilities::kSoftSeams);
    if (sessionConfig_.resume) activeCaps.emplace_back(ProtocolCapabilities::kSessionResume);
    activeCaps.emplace_back(ProtocolCapabilities::kRealmInfo);
    activeCaps.emplace_back(ProtocolCapabilities::kMapCache);
    if (sim_->modules.isEnabled(sim::OptionalModule::ROLE_PLAY_CHAT)) activeCaps.emplace_back(ProtocolCapabilities::kRpChat);
    if (assetBaseUrl_.has_value() && assetBaseUrl_->find("{host}") != std::string::npos) {
        activeCaps.emplace_back(ProtocolCapabilities::kAssetBatch);
    }

    auto capsIt = clientCapabilitiesBySession_.find(session->sessionId());
    const bool artV2 = (capsIt != clientCapabilitiesBySession_.end() &&
                        capsIt->second.contains(std::string(ProtocolCapabilities::kArtV2)));
    const auto clientManifest = gameAssets_->manifestFor(artV2);

    server_pkt::AuthResult res;
    res.success = true;
    res.message = "Welcome to Morgana ORPG, " + liveChar.name + "! (Access: " +
                  std::string(access::accessTitle(liveChar.accessLevel)) + ")" +
                  (session->isEncrypted() ? " [encrypted]" : "");
    res.character = liveChar;
    res.catalog = buildCatalogDto();
    res.gameDefinition = sim_->game.definition();
    res.disabledModules = sim_->modules.disabledKeys();
    if (assetBaseUrl_.has_value() && !clientManifest.assets.empty()) {
        res.assetManifest = clientManifest;
        res.assetBaseUrl = assetBaseUrl_;
    }
    if (sessionConfig_.resume) {
        res.resumeToken = resumeTokens_.issue(account.id, session->sessionId(), syncedChar.id);
    }
    res.serverTick = sim_->effectiveWorldTick();
    res.capabilities = std::move(activeCaps);
    session->send(res);

    sendFullMapSnapshotTo(session, liveChar.position.mapId);
    dispatchEvents(spawnEvents);
    if (reattached) {
        sendSystemMessage(session, "You returned to the world while still in a fight: your character stayed where it was.");
    }
    hookRegistry_->dispatchLogin(liveChar, *sim_);
    if (!reattached) tips_.onLogin(liveChar.id);
    announceMailOnLogin(session, liveChar.id);
    announceFriendsOnLogin(session, liveChar);
    announceGuildOnLogin(session, liveChar);
    questGuideKeys_.erase(liveChar.id);
    sendQuestGuides(liveChar);
    announceExplorationOnLogin(session, liveChar);
}

std::optional<sim::OptionalModule> MorganaWorldCoordinator::moduleOf(const ClientPacket& packet) {
    if (std::holds_alternative<client_pkt::PartyAction>(packet)) return sim::OptionalModule::PARTIES;
    if (std::holds_alternative<client_pkt::GuildAction>(packet)) return sim::OptionalModule::GUILDS;
    if (std::holds_alternative<client_pkt::SendMail>(packet) || std::holds_alternative<client_pkt::MailAction>(packet)) return sim::OptionalModule::MAIL;
    if (std::holds_alternative<client_pkt::FriendAction>(packet)) return sim::OptionalModule::FRIENDS;
    if (std::holds_alternative<client_pkt::MarketAction>(packet)) return sim::OptionalModule::MARKET;
    if (std::holds_alternative<client_pkt::IgnoreAction>(packet)) return sim::OptionalModule::IGNORE;
    if (std::holds_alternative<client_pkt::TradeAction>(packet)) return sim::OptionalModule::TRADING;
    if (std::holds_alternative<client_pkt::CraftRecipe>(packet)) return sim::OptionalModule::CRAFTING;
    if (const auto* chat = std::get_if<client_pkt::SendChat>(&packet)) {
        if (chat->channel == ChatChannel::PARTY) return sim::OptionalModule::PARTIES;
        if (chat->channel == ChatChannel::GUILD) return sim::OptionalModule::GUILDS;
    }
    return std::nullopt;
}

std::optional<PlayerAction> MorganaWorldCoordinator::playerActionOf(
    const entity::CharacterState& player,
    const ClientPacket& packet
) {
    auto itemIn = [&player](int slot) -> std::optional<int> {
        if (auto st = player.inventory.getSlot(slot); st.has_value()) return st->itemId;
        return std::nullopt;
    };
    if (const auto* c = std::get_if<client_pkt::SendChat>(&packet)) {
        const std::string t = trim(c->message);
        if (t.empty() || t.front() == '/') return std::nullopt;
        return player_action::Chat{c->channel, t};
    }
    if (const auto* u = std::get_if<client_pkt::UseInventorySlot>(&packet)) return player_action::UseItem{u->slotIndex, itemIn(u->slotIndex)};
    if (const auto* d = std::get_if<client_pkt::DropInventorySlot>(&packet)) return player_action::DropItem{d->slotIndex, itemIn(d->slotIndex), d->amount};
    if (const auto* s = std::get_if<client_pkt::CastSpell>(&packet)) return player_action::CastSpell{s->spellId};
    if (std::holds_alternative<client_pkt::Attack>(packet)) return player_action::Attack{};
    if (const auto* b = std::get_if<client_pkt::ShopBuy>(&packet)) return player_action::ShopBuy{b->shopId, b->entryIndex, b->quantity};
    if (const auto* sl = std::get_if<client_pkt::ShopSell>(&packet)) return player_action::ShopSell{sl->shopId, sl->inventorySlotIndex, itemIn(sl->inventorySlotIndex), sl->quantity};
    if (const auto* cr = std::get_if<client_pkt::CraftRecipe>(&packet)) return player_action::Craft{cr->recipeId};
    if (const auto* cu = std::get_if<client_pkt::CustomAction>(&packet)) return player_action::Custom{cu->actionId, cu->params};
    return std::nullopt;
}

} // namespace morgana::server
