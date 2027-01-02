#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/explore/Exploration.hpp"
#include "morgana/domain/explore/WorldMapTerrain.hpp"
#include "morgana/domain/mail/MailRules.hpp"
#include "morgana/domain/market/MarketRules.hpp"
#include "morgana/domain/social/SocialRules.hpp"
#include "morgana/domain/validation/ContentCatalogs.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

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

void MorganaWorldCoordinator::sendMarket(const std::string& characterId) {
    auto sit = sessionByCharacterId_.find(characterId);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    auto open = dataStore_.social.marketListings->findAll();
    std::sort(open.begin(), open.end(), [](const auto& a, const auto& b) {
        if (a.createdAtTick != b.createdAtTick) return a.createdAtTick > b.createdAtTick;
        return a.id > b.id;
    });
    if (open.size() > static_cast<size_t>(market::MarketRules::kMaxVisible)) {
        open.resize(static_cast<size_t>(market::MarketRules::kMaxVisible));
    }
    sit->second->send(server_pkt::MarketListings{std::move(open)});
}

void MorganaWorldCoordinator::postMarketMail(
    const std::string& recipientId,
    const std::string& subject,
    const std::string& body,
    const item::ItemStack& attached
) {
    entity::MailMessageDocument msg;
    msg.id = "mail-" + randomHex(10);
    msg.senderName = "Market";
    msg.recipientCharacterId = recipientId;
    msg.subject = subject;
    msg.body = body;
    msg.attachedItem = attached;
    msg.sentAtTick = sim_->effectiveWorldTick();
    dataStore_.social.mail->save(msg.id, msg);
    if (auto sit = sessionByCharacterId_.find(recipientId); sit != sessionByCharacterId_.end() && sit->second) {
        sendSystemMessage(sit->second, subject);
        sendInbox(recipientId);
    }
}

void MorganaWorldCoordinator::postScriptMail(const sim::ev::ScriptMailRequested& ev) {
    if (!sim_->modules.isEnabled(sim::OptionalModule::MAIL)) return;
    if (!sim_->players.contains(ev.characterId) && !dataStore_.characters.findById(ev.characterId).has_value()) return;
    if (recorder_) recorder_->markGap("mail");
    entity::MailMessageDocument msg;
    msg.id = "mail-" + randomHex(10);
    msg.senderName = ev.senderName;
    msg.recipientCharacterId = ev.characterId;
    msg.subject = ev.subject;
    msg.body = ev.body;
    if (ev.itemId != 0) {
        item::ItemStack stk;
        stk.itemId = ev.itemId;
        stk.amount = ev.amount;
        msg.attachedItem = stk;
    }
    msg.sentAtTick = sim_->effectiveWorldTick();
    dataStore_.social.mail->save(msg.id, msg);
    if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
        sendSystemMessage(sit->second, "New letter from " + ev.senderName + ": " + ev.subject);
        sendInbox(ev.characterId);
    }
}

void MorganaWorldCoordinator::expireMarketListings() {
    if (!sim_->modules.isEnabled(sim::OptionalModule::MARKET)) return;
    const int64_t now = sim_->effectiveWorldTick();
    for (const auto& listing : dataStore_.social.marketListings->findAll()) {
        if (!market::MarketRules::isExpired(listing, now)) continue;
        dataStore_.social.marketListings->deleteById(listing.id);
        postMarketMail(
            listing.sellerCharacterId,
            "Your market listing expired",
            "Nobody bought it in time, so it came back to you.",
            listing.item
        );
    }
}

void MorganaWorldCoordinator::handleMarketAction(const std::string& charId, const client_pkt::MarketAction& pkt) {
    if (recorder_) recorder_->markGap("market");
    auto sit = sessionByCharacterId_.find(charId);
    auto pit = sim_->players.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second || pit == sim_->players.end()) return;
    auto* session = sit->second;
    const auto player = pit->second;
    const auto* currency = market::MarketRules::currencyItem(sim_->items);

    switch (pkt.action) {
        case MarketActionType::BROWSE:
            break;
        case MarketActionType::LIST: {
            if (!sim_->modules.isEnabled(sim::OptionalModule::MAIL)) {
                sendSystemMessage(session, "The market pays sellers by mail, and mail is switched off on this server.");
                sendMarket(charId);
                return;
            }
            const auto stack = player.inventory.getSlot(pkt.inventorySlotIndex);
            if (!stack.has_value()) { sendSystemMessage(session, "There is nothing in that slot."); return; }
            int mine = 0;
            for (const auto& l : dataStore_.social.marketListings->findAll()) {
                if (l.sellerCharacterId == charId) ++mine;
            }
            const item::ItemDefinition* itemDef = nullptr;
            if (auto it = sim_->items.find(stack->itemId); it != sim_->items.end()) itemDef = &it->second;
            if (auto prob = market::MarketRules::listingProblem(itemDef, currency, pkt.price, mine); prob.has_value()) {
                sendSystemMessage(session, *prob);
                return;
            }
            auto removed = player.inventory.removeFromSlot(pkt.inventorySlotIndex, pkt.amount);
            if (!removed.has_value()) { sendSystemMessage(session, "You do not have that many."); return; }
            entity::MarketListingDocument listing;
            listing.id = "mkt-" + randomHex(10);
            listing.sellerCharacterId = charId;
            listing.sellerName = player.name;
            listing.item = removed->second;
            listing.priceCurrencyAmount = pkt.price;
            listing.createdAtTick = sim_->effectiveWorldTick();
            dataStore_.social.marketListings->save(listing.id, listing);
            auto updated = player;
            updated.inventory = removed->first;
            setPlayerState(updated);
            session->send(characterSync(updated));
            const std::string itemName = itemDef ? itemDef->name : "item";
            sendSystemMessage(session, "Listed " + itemName + " x" + std::to_string(removed->second.amount) +
                " for " + std::to_string(pkt.price) + ". The market keeps " +
                std::to_string(market::MarketRules::kTaxPercent) + "% when it sells.");
            break;
        }
        case MarketActionType::BUY: {
            const auto listing = dataStore_.social.marketListings->findById(pkt.listingId);
            if (!listing.has_value() || market::MarketRules::isExpired(*listing, sim_->effectiveWorldTick())) {
                sendSystemMessage(session, "That listing is gone.");
            } else {
                const item::ItemDefinition* itemDef = nullptr;
                if (auto it = sim_->items.find(listing->item.itemId); it != sim_->items.end()) itemDef = &it->second;
                const auto result = market::MarketRules::buy(*listing, charId, player.inventory, itemDef, currency);
                if (!result.bought) {
                    sendSystemMessage(session, result.reason);
                } else {
                    dataStore_.social.marketListings->deleteById(listing->id);
                    auto updated = player;
                    updated.inventory = result.bag;
                    setPlayerState(updated);
                    session->send(characterSync(updated));
                    const std::string itemName = itemDef ? itemDef->name : "item";
                    sendSystemMessage(session, "You bought " + itemName + " x" + std::to_string(listing->item.amount) +
                        " for " + std::to_string(listing->priceCurrencyAmount) + ".");
                    const int payout = market::MarketRules::proceeds(listing->priceCurrencyAmount);
                    item::ItemStack payStack;
                    payStack.itemId = currency->id;
                    payStack.amount = payout;
                    postMarketMail(
                        listing->sellerCharacterId,
                        "Your " + itemName + " sold for " + std::to_string(listing->priceCurrencyAmount),
                        player.name + " bought it. The market kept " + std::to_string(market::MarketRules::tax(listing->priceCurrencyAmount)) + ".",
                        payStack
                    );
                }
            }
            break;
        }
        case MarketActionType::CANCEL: {
            const auto listing = dataStore_.social.marketListings->findById(pkt.listingId);
            const item::ItemDefinition* def = nullptr;
            if (listing.has_value()) {
                if (auto it = sim_->items.find(listing->item.itemId); it != sim_->items.end()) def = &it->second;
            }
            if (!listing.has_value() || listing->sellerCharacterId != charId || !def) {
                sendSystemMessage(session, "That listing is gone.");
            } else if (player.inventory.roomFor(*def) < listing->item.amount) {
                sendSystemMessage(session, "Your bag is too full to take " + def->name + " x" + std::to_string(listing->item.amount) + " back.");
            } else {
                auto updated = player;
                updated.inventory = player.inventory.addStack(*def, listing->item).updatedInventory;
                dataStore_.social.marketListings->deleteById(listing->id);
                setPlayerState(updated);
                session->send(characterSync(updated));
                sendSystemMessage(session, "You took " + def->name + " x" + std::to_string(listing->item.amount) + " off the market.");
            }
            break;
        }
    }
    sendMarket(charId);
}

std::map<std::string, std::vector<uint8_t>> MorganaWorldCoordinator::gameWikiPages() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!wikiBuilder_) return {};
    const int64_t now = wallClockMillis_();
    if (wikiCache_.empty() || (now - wikiBuiltAtMs_) > kWikiCacheMs) {
        wikiCache_ = wikiBuilder_(*sim_, validation::toContentCatalog(*sim_));
        wikiBuiltAtMs_ = now;
    }
    return wikiCache_;
}

ExploredMapInfo MorganaWorldCoordinator::exploredInfo(
    const map::MapDefinition& map,
    const explore::ExploredMap& explored
) const {
    return ExploredMapInfo{
        map.id, map.name, map.width, map.height,
        map.neighbors.northMapId, map.neighbors.southMapId, map.neighbors.eastMapId, map.neighbors.westMapId,
        explored
    };
}

void MorganaWorldCoordinator::announceExplorationOnLogin(ClientSession* session, const entity::CharacterState& character) {
    if (!session || !sim_->modules.isEnabled(sim::OptionalModule::EXPLORATION)) return;
    auto doc = dataStore_.social.exploration->findById(character.id).value_or(entity::ExplorationDocument{character.id, {}});
    exploration_[character.id] = doc;
    std::vector<ExploredMapInfo> infos;
    for (const auto& [mapId, explored] : doc.maps) {
        if (auto mit = sim_->maps.find(mapId); mit != sim_->maps.end()) {
            infos.push_back(exploredInfo(mit->second, explored));
        }
    }
    session->send(server_pkt::Exploration{std::move(infos)});
}

void MorganaWorldCoordinator::sendWorldMapDetail(ClientSession* session) {
    if (!session) return;
    const auto charId = session->characterId();
    if (!charId.has_value()) return;
    if (!sim_->modules.isEnabled(sim::OptionalModule::EXPLORATION)) {
        session->send(server_pkt::WorldMapDetail{{}, {}});
        return;
    }
    entity::ExplorationDocument doc;
    if (auto eit = exploration_.find(*charId); eit != exploration_.end()) doc = eit->second;
    else doc = dataStore_.social.exploration->findById(*charId).value_or(entity::ExplorationDocument{*charId, {}});

    std::vector<WorldMapDetailEntry> entries;
    for (const auto& [mapId, _] : doc.maps) {
        auto mit = sim_->maps.find(mapId);
        if (mit == sim_->maps.end()) continue;
        const auto& m = mit->second;
        const auto thumb = explore::WorldMapTerrain::thumbnail(m);
        std::vector<WorldMapSpawn> spawns;
        spawns.reserve(m.npcSpawns.size());
        for (const auto& sp : m.npcSpawns) spawns.push_back(WorldMapSpawn{sp.npcId, sp.spawnX, sp.spawnY});
        entries.push_back(WorldMapDetailEntry{mapId, thumb.scale, thumb.cols, thumb.rows, thumb.cells, std::move(spawns)});
    }

    std::vector<const map::MapDefinition*> overworld;
    std::set<int> overworldIds;
    int minX = std::numeric_limits<int>::max();
    int minY = std::numeric_limits<int>::max();
    for (const auto& [_, m] : sim_->maps) {
        if (!sim_->layout.isPlaced(m.id)) continue;
        const int wx = m.worldX.value_or(-1);
        const int wy = m.worldY.value_or(-1);
        if (wx >= 0 && wx < 1000 && wy >= 0 && wy < 1000) {
            overworld.push_back(&m);
            overworldIds.insert(m.id);
            minX = std::min(minX, wx);
            minY = std::min(minY, wy);
        }
    }

    std::vector<WorldMapOverviewEntry> overview;
    if (!overworld.empty()) {
        std::map<int, std::string> hubByMap;
        if (sim_->game.definition().townGate.has_value()) {
            for (const auto& town : sim_->game.definition().townGate->towns) hubByMap[town.mapId] = town.name;
        }
        for (const auto* m : overworld) {
            int minLv = std::numeric_limits<int>::max();
            int maxLv = 0;
            for (const auto& sp : m->npcSpawns) {
                auto nit = sim_->npcs.find(sp.npcId);
                if (nit == sim_->npcs.end()) continue;
                const auto& def = nit->second;
                const bool isEnemy = (def.behavior == content::NpcBehavior::PASSIVE ||
                                      def.behavior == content::NpcBehavior::ATTACK_ON_SIGHT) && def.xpReward > 0;
                if (isEnemy) {
                    minLv = std::min(minLv, def.level);
                    maxLv = std::max(maxLv, def.level);
                }
            }
            if (minLv == std::numeric_limits<int>::max()) minLv = 0;
            std::vector<std::string> dungeons;
            std::set<std::string> seenDungeon;
            for (const auto& cell : m->cells) {
                const auto* warp = cell.find<map::tile_attr::Warp>();
                if (!warp || overworldIds.contains(warp->targetMapId)) continue;
                if (auto dit = sim_->maps.find(warp->targetMapId); dit != sim_->maps.end()) {
                    if (seenDungeon.insert(dit->second.name).second) dungeons.push_back(dit->second.name);
                }
            }
            WorldMapOverviewEntry oe;
            oe.mapId = m->id;
            oe.name = m->name;
            oe.gridX = (m->worldX.value_or(0) - minX) / std::max(1, m->width);
            oe.gridY = (m->worldY.value_or(0) - minY) / std::max(1, m->height);
            oe.minLevel = minLv;
            oe.maxLevel = maxLv;
            if (auto hit = hubByMap.find(m->id); hit != hubByMap.end()) oe.hubName = hit->second;
            oe.dungeons = std::move(dungeons);
            overview.push_back(std::move(oe));
        }
    }
    session->send(server_pkt::WorldMapDetail{std::move(entries), std::move(overview)});
}

void MorganaWorldCoordinator::updateExploration() {
    if (!sim_->modules.isEnabled(sim::OptionalModule::EXPLORATION)) return;
    for (const auto& [pid, player] : sim_->players) {
        auto sit = sessionByCharacterId_.find(pid);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        const int mapId = player.position.mapId;
        if (sim::MapInstances::isInstanceId(mapId)) continue;
        auto mit = sim_->maps.find(mapId);
        if (mit == sim_->maps.end()) continue;
        auto eit = exploration_.find(pid);
        if (eit == exploration_.end()) continue;
        auto& doc = eit->second;
        const auto& map = mit->second;
        const int radius = (sim_->game.definition().exploration.has_value() && sim_->game.definition().exploration->lineOfSightFog)
            ? sim_->game.definition().exploration->visionRadiusTiles
            : explore::Exploration::kVisionRadius;

        std::vector<std::tuple<const map::MapDefinition*, int, int>> seen;
        seen.emplace_back(&map, player.position.tileX, player.position.tileY);
        if (sim_->layout.isPlaced(mapId)) {
            for (const auto& [other, offset] : sim_->layout.around(mapId, radius)) {
                auto oit = sim_->maps.find(other->id);
                if (oit != sim_->maps.end()) {
                    seen.emplace_back(&oit->second, player.position.tileX - offset.x, player.position.tileY - offset.y);
                }
            }
        }
        for (const auto& [m, tx, ty] : seen) {
            const explore::ExploredMap* existing = nullptr;
            if (auto it = doc.maps.find(m->id); it != doc.maps.end()) existing = &it->second;
            if (auto revealed = explore::Exploration::reveal(existing, m->width, m->height, tx, ty, radius); revealed.has_value()) {
                doc.maps[m->id] = *revealed;
                persistenceWriter_.enqueueExploration(doc);
                sit->second->send(server_pkt::ExplorationUpdate{exploredInfo(*m, *revealed)});
            }
        }
        if (sim_->game.definition().exploration.has_value()) {
            for (const auto& area : sim_->game.definition().exploration->revealAreas) {
                if (!area.contains(mapId, player.position.tileX, player.position.tileY)) continue;
                const explore::ExploredMap* existing = nullptr;
                if (auto it = doc.maps.find(map.id); it != doc.maps.end()) existing = &it->second;
                if (auto revealed = explore::Exploration::revealRect(existing, map.width, map.height, area.x, area.y, area.width, area.height); revealed.has_value()) {
                    doc.maps[map.id] = *revealed;
                    persistenceWriter_.enqueueExploration(doc);
                    sit->second->send(server_pkt::ExplorationUpdate{exploredInfo(map, *revealed)});
                    sendSystemMessage(sit->second, "You arrive at " + area.name + ". It is added to your map; open Menu > Services to find its shops and trainers.");
                }
            }
        }
    }
}

void MorganaWorldCoordinator::sendInbox(const std::string& characterId) {
    if (auto sit = sessionByCharacterId_.find(characterId); sit != sessionByCharacterId_.end() && sit->second) {
        sit->second->send(server_pkt::MailInbox{dataStore_.social.mailFor(characterId)});
    }
}

void MorganaWorldCoordinator::announceMailOnLogin(ClientSession* session, const std::string& characterId) {
    if (!session || !sim_->modules.isEnabled(sim::OptionalModule::MAIL)) return;
    const auto box = dataStore_.social.mailFor(characterId);
    if (box.empty()) return;
    session->send(server_pkt::MailInbox{box});
    int unread = 0;
    for (const auto& m : box) if (!m.read) ++unread;
    if (unread > 0) {
        sendSystemMessage(session, "You have " + std::to_string(unread) + " unread letter" + (unread == 1 ? "." : "s."));
    }
}

void MorganaWorldCoordinator::handleSendMail(const std::string& charId, const client_pkt::SendMail& pkt) {
    if (recorder_) recorder_->markGap("mail");
    auto sit = sessionByCharacterId_.find(charId);
    auto pit = sim_->players.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second || pit == sim_->players.end()) return;
    auto* session = sit->second;
    const auto sender = pit->second;
    const std::string recipientName = trim(pkt.recipientName);
    const std::string subject = trim(pkt.subject);
    if (auto prob = mail::MailRules::textProblem(subject, pkt.body); prob.has_value()) {
        sendSystemMessage(session, *prob);
        return;
    }
    std::optional<entity::CharacterState> recipient;
    for (const auto& [_, p] : sim_->players) {
        if (eqIgnoreCase(p.name, recipientName)) { recipient = p; break; }
    }
    if (!recipient.has_value()) recipient = dataStore_.characters.findByName(recipientName);
    if (!recipient.has_value()) { sendSystemMessage(session, "No character named \"" + recipientName + "\" exists."); return; }
    if (recipient->id == charId) { sendSystemMessage(session, "You cannot mail yourself."); return; }
    if (sim_->modules.isEnabled(sim::OptionalModule::IGNORE) && access::accessRank(sender.accessLevel) == 0 &&
        social::IgnoreRules::contains(recipient->ignoredNames, sender.name)) {
        sendSystemMessage(session, recipient->name + " is not accepting letters from you.");
        return;
    }
    if (!mail::MailRules::hasRoom(dataStore_.social.mailFor(recipient->id), sim_->game.definition().gameplayTuning().maxMailboxSize)) {
        sendSystemMessage(session, recipient->name + "'s mailbox is full.");
        return;
    }

    std::optional<item::ItemStack> attached;
    auto senderAfter = sender;
    if (pkt.inventorySlotIndex >= 0) {
        const auto stack = sender.inventory.getSlot(pkt.inventorySlotIndex);
        if (!stack.has_value()) { sendSystemMessage(session, "There is nothing in that slot."); return; }
        const item::ItemDefinition* itemDef = nullptr;
        if (auto it = sim_->items.find(stack->itemId); it != sim_->items.end()) itemDef = &it->second;
        if (auto prob = mail::MailRules::attachmentProblem(itemDef); prob.has_value()) {
            sendSystemMessage(session, *prob);
            return;
        }
        auto taken = mail::MailRules::takeAttachment(sender.inventory, pkt.inventorySlotIndex, pkt.amount);
        if (!taken.has_value()) { sendSystemMessage(session, "You do not have that many."); return; }
        attached = taken->second;
        senderAfter.inventory = taken->first;
    }

    entity::MailMessageDocument msg;
    msg.id = "mail-" + randomHex(10);
    msg.senderName = sender.name;
    msg.recipientCharacterId = recipient->id;
    msg.subject = subject;
    msg.body = pkt.body;
    msg.attachedItem = attached;
    msg.sentAtTick = sim_->effectiveWorldTick();
    dataStore_.social.mail->save(msg.id, msg);
    if (attached.has_value()) {
        setPlayerState(senderAfter);
        session->send(characterSync(senderAfter));
    }
    sendSystemMessage(session, "Letter sent to " + recipient->name + ".");
    if (auto tsit = sessionByCharacterId_.find(recipient->id); tsit != sessionByCharacterId_.end() && tsit->second) {
        sendSystemMessage(tsit->second, "New letter from " + sender.name + ": " + msg.subject);
        sendInbox(recipient->id);
    }
}

void MorganaWorldCoordinator::handleMailAction(const std::string& charId, const client_pkt::MailAction& pkt) {
    if (recorder_) recorder_->markGap("mail");
    auto sit = sessionByCharacterId_.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    auto* session = sit->second;
    if (pkt.action == MailActionType::REFRESH) { sendInbox(charId); return; }
    const auto msg = dataStore_.social.mail->findById(pkt.mailId);
    if (!msg.has_value() || msg->recipientCharacterId != charId) {
        sendSystemMessage(session, "That letter is gone.");
        sendInbox(charId);
        return;
    }
    switch (pkt.action) {
        case MailActionType::READ:
            if (!msg->read) {
                auto copy = *msg;
                copy.read = true;
                dataStore_.social.mail->save(copy.id, copy);
            }
            break;
        case MailActionType::DELETE:
            if (!mail::MailRules::canDelete(*msg)) {
                sendSystemMessage(session, "Take the attachment before deleting this letter.");
            } else {
                dataStore_.social.mail->deleteById(msg->id);
            }
            break;
        case MailActionType::CLAIM: {
            auto pit = sim_->players.find(charId);
            if (pit == sim_->players.end()) return;
            const item::ItemDefinition* itemDef = nullptr;
            if (msg->attachedItem.has_value()) {
                if (auto it = sim_->items.find(msg->attachedItem->itemId); it != sim_->items.end()) itemDef = &it->second;
            }
            const auto res = mail::MailRules::claim(*msg, pit->second.inventory, itemDef);
            if (!res.taken) {
                sendSystemMessage(session, res.reason);
            } else {
                auto updated = pit->second;
                updated.inventory = res.bag;
                setPlayerState(updated);
                dataStore_.social.mail->save(msg->id, res.message);
                session->send(characterSync(updated));
                sendSystemMessage(session, "You took " + (itemDef ? itemDef->name : std::string("the item")) + " from the letter.");
            }
            break;
        }
        case MailActionType::REFRESH:
            break;
    }
    sendInbox(charId);
}

void MorganaWorldCoordinator::handleTradeAction(const std::string& charId, const client_pkt::TradeAction& pkt) {
    switch (pkt.action) {
        case TradeActionType::REQUEST:
            for (const auto& [tid, p] : sim_->players) {
                if (eqIgnoreCase(p.name, pkt.targetPlayerName)) {
                    dispatchEvents(runInput(replay::input::InitiateTrade{charId, tid}));
                    return;
                }
            }
            break;
        case TradeActionType::ADD_ITEM:
            dispatchEvents(runInput(replay::input::AddTradeOfferItem{charId, pkt.inventorySlotIndex, pkt.amount}));
            break;
        case TradeActionType::LOCK:
            dispatchEvents(runInput(replay::input::ConfirmTrade{charId, false}));
            break;
        case TradeActionType::CONFIRM:
            dispatchEvents(runInput(replay::input::ConfirmTrade{charId, true}));
            break;
        case TradeActionType::CANCEL: {
            for (auto it = sim_->tradeSessions.begin(); it != sim_->tradeSessions.end(); ++it) {
                if (it->second.initiatorId == charId || it->second.partnerId == charId) {
                    const std::vector<std::string> parts = {it->second.initiatorId, it->second.partnerId};
                    sim_->tradeSessions.erase(it);
                    dispatchEvents({sim::ev::TradeUpdated{parts, std::nullopt}});
                    return;
                }
            }
            break;
        }
    }
}

} // namespace morgana::server
