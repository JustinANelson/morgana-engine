#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/validation/ContentCatalogs.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/TrainingPacketHandlers.hpp"

#include <algorithm>
#include <cctype>
#include <variant>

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

void MorganaWorldCoordinator::handleClientPacketOffLock(ClientSession* session, const ClientPacket& packet) {
    if (!session || !admit(session, packet)) return;
    const auto* auth = std::get_if<client_pkt::Authenticate>(&packet);
    if (!auth || auth->protocolVersion != kProtocolVersion || auth->password.size() > InputLimits::kMaxPassword) {
        handleClientPacketLocked(session, packet, nullptr);
        return;
    }
    const auto storedHash = lookupPasswordHash(trim(auth->username));
    CredentialCheck check;
    if (storedHash.has_value()) {
        check.storedHash = storedHash;
        check.verified = persistence::AccountRepository::verifyPassword(auth->password, *storedHash);
        if (check.verified && persistence::AccountRepository::passwordNeedsUpgrade(*storedHash)) {
            check.freshHash = persistence::AccountRepository::hashPassword(auth->password);
        }
    } else if (auth->registerIfNew) {
        check.freshHash = persistence::AccountRepository::hashPassword(auth->password);
    }
    handleClientPacketLocked(session, packet, &check);
}

std::optional<std::string> MorganaWorldCoordinator::lookupPasswordHash(const std::string& username) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (username.size() < 2 || username.size() > 20) return std::nullopt;
    auto acc = dataStore_.accounts.findByUsername(username);
    return acc.has_value() ? std::optional<std::string>(acc->passwordHash) : std::nullopt;
}

void MorganaWorldCoordinator::handleClientPacket(ClientSession* session, const ClientPacket& packet) {
    if (!session || !admit(session, packet)) return;
    handleClientPacketLocked(session, packet, nullptr);
}

bool MorganaWorldCoordinator::admit(ClientSession* session, const ClientPacket& packet) {
    const auto decision = limiter_.admit(session->sessionId(), session->characterId().has_value(), packet);
    if (decision.allowed()) return true;
    if (decision.notice.has_value()) sendSystemMessage(session, *decision.notice);
    if (decision.verdict == LimitVerdict::KICK) {
        reportAbuse(session, "packet flood");
        session->close("Packet flood");
    }
    return false;
}

void MorganaWorldCoordinator::handleClientPacketLocked(
    ClientSession* session,
    const ClientPacket& packet,
    const CredentialCheck* check
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    applyClientPacket(session, packet, check);
}

void MorganaWorldCoordinator::applyClientPacket(
    ClientSession* session,
    const ClientPacket& packet,
    const CredentialCheck* check
) {
    if (const auto* a = std::get_if<client_pkt::Authenticate>(&packet)) {
        handleAuthentication(session, *a, check);
    } else if (const auto* r = std::get_if<client_pkt::ResumeSession>(&packet)) {
        handleResume(session, *r);
    } else if (std::holds_alternative<client_pkt::ChooseCharacter>(packet) ||
               std::holds_alternative<client_pkt::CreateCharacter>(packet) ||
               std::holds_alternative<client_pkt::DeleteCharacter>(packet)) {
        handleCharacterRequest(session, packet);
    } else if (const auto* p = std::get_if<client_pkt::Ping>(&packet)) {
        server_pkt::Pong pong;
        pong.clientTimestampMs = p->clientTimestampMs;
        pong.serverTick = sim_->effectiveWorldTick();
        pong.healthy = lastScriptHealth_.healthy;
        if (!lastScriptHealth_.healthy) pong.degradedSystems.push_back("scripts");
        session->send(pong);
    } else if (std::holds_alternative<client_pkt::RequestMapResync>(packet)) {
        resyncMaps(session);
    } else if (std::holds_alternative<client_pkt::RequestWorldMap>(packet)) {
        sendWorldMapDetail(session);
    } else if (std::holds_alternative<client_pkt::RequestRealmInfo>(packet)) {
        session->send(server_pkt::RealmInfo{
            sim_->game.definition().id,
            sim_->game.definition().name,
            realmClassSummaries()
        });
    } else {
        const auto charId = session->characterId();
        if (!charId.has_value()) return;
        handleAuthenticatedPacket(session, *charId, packet);
    }
}

bool MorganaWorldCoordinator::messagePlayer(const std::string& characterId, const std::string& text) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto it = sessionByCharacterId_.find(characterId);
    if (it == sessionByCharacterId_.end() || !it->second) return false;
    sendSystemMessage(it->second, text);
    return true;
}

void MorganaWorldCoordinator::handleAuthenticatedPacket(
    ClientSession* session,
    const std::string& charId,
    const ClientPacket& packet
) {
    if (auto v = InputLimits::violation(packet); v.has_value()) {
        sendSystemMessage(session, *v);
        return;
    }
    if (auto mod = moduleOf(packet); mod.has_value() && !sim_->modules.isEnabled(*mod)) {
        sendSystemMessage(session, std::string(sim::optionalModuleInfo(*mod).displayName) + " is switched off on this server.");
        return;
    }

    auto pit = sim_->players.find(charId);
    const entity::CharacterState* playerPtr = (pit != sim_->players.end()) ? &pit->second : nullptr;
    if (playerPtr) {
        if (const auto* sl = std::get_if<client_pkt::ShopSell>(&packet); sl && !sl->slotIndices.empty()) {
            for (int slotIdx : sl->slotIndices) {
                const auto stack = playerPtr->inventory.getSlot(slotIdx);
                const auto decision = hookRegistry_->dispatchBeforeAction(
                    *playerPtr,
                    player_action::ShopSell{sl->shopId, slotIdx, stack ? std::optional<int>(stack->itemId) : std::nullopt, stack ? stack->amount : 1},
                    *sim_
                );
                if (const auto* deny = std::get_if<HookDeny>(&decision)) {
                    if (!deny->reason.empty()) sendSystemMessage(session, deny->reason);
                    return;
                }
            }
        } else if (auto act = playerActionOf(*playerPtr, packet); act.has_value()) {
            const auto decision = hookRegistry_->dispatchBeforeAction(*playerPtr, *act, *sim_);
            if (const auto* deny = std::get_if<HookDeny>(&decision)) {
                if (!deny->reason.empty()) sendSystemMessage(session, deny->reason);
                return;
            }
        }
    }

    if (auto trainEvs = TrainingPacketHandlers::handle(*sim_, charId, packet); trainEvs.has_value()) {
        dispatchEvents(*trainEvs);
        return;
    }

    namespace cp = client_pkt;
    std::visit([&](const auto& p) {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, cp::MoveInput>) {
            auto& queue = moveQueues_[session->sessionId()];
            if (auto now = queue.offer(p, sim_->moveAllowedNow(charId, p.mode)); now.has_value()) {
                applyMove(charId, queue, *now);
            }
        } else if constexpr (std::is_same_v<T, cp::FaceDirection>) {
            if (auto it = sim_->players.find(charId); it != sim_->players.end()) {
                auto updated = it->second;
                updated.position.direction = p.direction;
                setPlayerState(updated);
                broadcastPlayerUpdate(updated);
            }
        } else if constexpr (std::is_same_v<T, cp::Attack>) {
            dispatchEvents(runInput(replay::input::Attack{charId}));
        } else if constexpr (std::is_same_v<T, cp::CastSpell>) {
            dispatchEvents(runInput(replay::input::CastSpell{charId, p.spellId, p.targetEntityId, p.targetTileX, p.targetTileY}));
        } else if constexpr (std::is_same_v<T, cp::CustomAction>) {
            dispatchEvents(runInput(replay::input::CustomAction{charId, p.actionId, p.params}));
        } else if constexpr (std::is_same_v<T, cp::UnitOrder>) {
            auto ids = p.entityIds;
            if (ids.size() > 64) ids.resize(64);
            dispatchEvents(runInput(replay::input::UnitOrder{charId, std::move(ids), p.action, p.tileX, p.tileY, p.targetEntityId}));
        } else if constexpr (std::is_same_v<T, cp::InteractFacing>) {
            dispatchEvents(runInput(replay::input::InteractFacing{charId}));
        } else if constexpr (std::is_same_v<T, cp::PickupGroundItem>) {
            dispatchEvents(runInput(replay::input::PickupGroundItem{charId}));
        } else if constexpr (std::is_same_v<T, cp::UseInventorySlot>) {
            dispatchEvents(runInput(replay::input::UseInventorySlot{charId, p.slotIndex}));
        } else if constexpr (std::is_same_v<T, cp::DropInventorySlot>) {
            dispatchEvents(runInput(replay::input::DropInventorySlot{charId, p.slotIndex, p.amount}));
        } else if constexpr (std::is_same_v<T, cp::SortInventory>) {
            dispatchEvents(runInput(replay::input::SortInventory{charId}));
        } else if constexpr (std::is_same_v<T, cp::SwapInventorySlots>) {
            if (auto it = sim_->players.find(charId); it != sim_->players.end()) {
                auto updated = it->second;
                updated.inventory = updated.inventory.swapSlots(p.fromSlot, p.toSlot);
                setPlayerState(updated);
                session->send(characterSync(updated));
            }
        } else if constexpr (std::is_same_v<T, cp::MergeGear>) {
            dispatchEvents(runInput(replay::input::MergeGear{charId, p.targetSlotIndex, p.materialSlotIndex}));
        } else if constexpr (std::is_same_v<T, cp::UnequipSlot>) {
            dispatchEvents(runInput(replay::input::UnequipSlot{charId, p.slot}));
        } else if constexpr (std::is_same_v<T, cp::AllocateStatPoint>) {
            dispatchEvents(runInput(replay::input::AllocateStatPoint{charId, p.attributeId}));
        } else if constexpr (std::is_same_v<T, cp::SetPkMode>) {
            dispatchEvents(runInput(replay::input::SetPkMode{charId, p.mode}));
        } else if constexpr (std::is_same_v<T, cp::UpdateAppearance>) {
            auto it = sim_->players.find(charId);
            if (it == sim_->players.end() || !sim_->game.definition().appearance.has_value()) return;
            auto updated = it->second;
            updated.paperdollBaseLayers = sim_->game.definition().appearance->resolveBaseLayers(p.appearance);
            setPlayerState(updated);
            broadcastPlayerUpdate(updated);
            session->send(characterSync(updated));
            server_pkt::ChatBroadcast msg;
            msg.channel = ChatChannel::BROADCAST;
            msg.senderName = "System";
            msg.message = "Appearance updated.";
            session->send(msg);
        } else if constexpr (std::is_same_v<T, cp::EquipUltimate>) {
            auto updated = sim_->equipUltimateSkill(charId, p.skillId);
            if (!updated.has_value()) return;
            setPlayerState(*updated);
            session->send(characterSync(*updated));
            std::string text = (p.skillId == 0)
                ? "Unequipped ultimate skill."
                : ("Equipped ultimate: " + (sim_->actionSkills.contains(p.skillId) ? sim_->actionSkills.at(p.skillId).name : ("#" + std::to_string(p.skillId))) + ".");
            server_pkt::ChatBroadcast msg;
            msg.channel = ChatChannel::BROADCAST;
            msg.senderName = "System";
            msg.message = std::move(text);
            session->send(msg);
        } else if constexpr (std::is_same_v<T, cp::JumpTo>) {
            dispatchEvents(runInput(replay::input::JumpTo{charId, p.targetX, p.targetY}));
        } else if constexpr (std::is_same_v<T, cp::SetHotbarSlot>) {
            auto it = sim_->players.find(charId);
            if (it == sim_->players.end() || p.hotbarIndex < 0 || p.hotbarIndex > 9) return;
            auto updated = it->second;
            if (static_cast<size_t>(p.hotbarIndex) >= updated.hotbar.size()) return;
            updated.hotbar[static_cast<size_t>(p.hotbarIndex)] = entity::HotbarSlot{p.hotbarIndex, p.type, p.targetId};
            setPlayerState(updated);
            session->send(characterSync(updated));
        } else if constexpr (std::is_same_v<T, cp::SendChat>) {
            handleChat(session, charId, p);
        } else if constexpr (std::is_same_v<T, cp::ShopBuy>) {
            dispatchEvents(runInput(replay::input::ShopBuy{charId, p.shopId, p.entryIndex, p.quantity}));
        } else if constexpr (std::is_same_v<T, cp::ShopSell>) {
            dispatchEvents(runInput(replay::input::ShopSell{charId, p.shopId, p.inventorySlotIndex, p.quantity, p.slotIndices}));
        } else if constexpr (std::is_same_v<T, cp::ShopBuyback>) {
            dispatchEvents(runInput(replay::input::ShopBuyback{charId, p.shopId, p.entryIndex}));
        } else if constexpr (std::is_same_v<T, cp::BankDeposit>) {
            dispatchEvents(runInput(replay::input::BankDeposit{charId, p.inventorySlotIndex, p.amount}));
        } else if constexpr (std::is_same_v<T, cp::BankWithdraw>) {
            dispatchEvents(runInput(replay::input::BankWithdraw{charId, p.bankSlotIndex, p.amount}));
        } else if constexpr (std::is_same_v<T, cp::GuildBankDeposit>) {
            dispatchEvents(runInput(replay::input::GuildBankDeposit{charId, p.inventorySlotIndex, p.amount, p.tab}));
        } else if constexpr (std::is_same_v<T, cp::GuildBankUpgrade>) {
            dispatchEvents(runInput(replay::input::UpgradeGuildBank{charId}));
        } else if constexpr (std::is_same_v<T, cp::GuildBankWithdraw>) {
            dispatchEvents(runInput(replay::input::GuildBankWithdraw{charId, p.bankSlotIndex, p.amount}));
        } else if constexpr (std::is_same_v<T, cp::GuildBankSetAccess>) {
            dispatchEvents(runInput(replay::input::SetGuildBankAccess{charId, p.rank}));
        } else if constexpr (std::is_same_v<T, cp::CraftRecipe>) {
            dispatchEvents(runInput(replay::input::CraftRecipe{charId, p.recipeId}));
        } else if constexpr (std::is_same_v<T, cp::SelectDialogueChoice>) {
            dispatchEvents(runInput(replay::input::SelectDialogueChoice{charId, p.eventId, p.choiceIndex}));
        } else if constexpr (std::is_same_v<T, cp::SubmitTextInput>) {
            dispatchEvents(runInput(replay::input::SubmitTextInput{charId, p.eventId, p.value, p.cancelled}));
        } else if constexpr (std::is_same_v<T, cp::PartyAction>) {
            handlePartyAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::GuildAction>) {
            handleGuildAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::SendMail>) {
            handleSendMail(charId, p);
        } else if constexpr (std::is_same_v<T, cp::FriendAction>) {
            handleFriendAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::MarketAction>) {
            handleMarketAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::IgnoreAction>) {
            handleIgnoreAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::MailAction>) {
            handleMailAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::TradeAction>) {
            handleTradeAction(charId, p);
        } else if constexpr (std::is_same_v<T, cp::AdminSlashCommand>) {
            std::string cleaned = trim(p.commandLine);
            if (!cleaned.empty() && cleaned.front() == '/') cleaned = trim(cleaned.substr(1));
            if (eqIgnoreCase(cleaned, "reload")) handleReloadCommand(session, charId);
            else if (!handleServerCommand(session, charId, p.commandLine)) {
                dispatchEvents(runInput(replay::input::AdminCommand{charId, p.commandLine}));
            }
        } else if constexpr (std::is_same_v<T, cp::RequestAdminCatalog>) {
            session->send(server_pkt::ContentCatalogUpdated{buildCatalogDto(), "Catalog loaded."});
        } else if constexpr (std::is_same_v<T, cp::SaveMapDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::MAPS, p.map.id, "Save", [&](auto cat) { cat.maps[p.map.id] = p.map; return cat; })) return;
            if (recorder_) recorder_->markGap("live Map edit");
            auto evs = sim::applyLiveMapEditImpl(*sim_, charId, p.map);
            if (!evs.empty()) {
                auto saved = sim_->maps.contains(p.map.id) ? sim_->maps.at(p.map.id) : p.map;
                dataStore_.world.maps.save(saved.id, saved);
                dispatchEvents(evs);
            }
        } else if constexpr (std::is_same_v<T, cp::SaveItemDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::ITEMS, p.item.id, "Save", [&](auto cat) { cat.items[p.item.id] = p.item; return cat; })) return;
            if (recorder_) recorder_->markGap("live Item edit");
            auto evs = sim::applyLiveItemEditImpl(*sim_, charId, p.item);
            if (!evs.empty()) { dataStore_.world.items.save(p.item.id, p.item); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveNpcDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::NPCS, p.npc.id, "Save", [&](auto cat) { cat.npcs[p.npc.id] = p.npc; return cat; })) return;
            if (recorder_) recorder_->markGap("live Npc edit");
            auto evs = sim::applyLiveNpcEditImpl(*sim_, charId, p.npc);
            if (!evs.empty()) { dataStore_.world.npcs.save(p.npc.id, p.npc); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveSpellDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::SPELLS, p.spell.id, "Save", [&](auto cat) { cat.spells[p.spell.id] = p.spell; return cat; })) return;
            if (recorder_) recorder_->markGap("live Spell edit");
            auto evs = sim::applyLiveSpellEditImpl(*sim_, charId, p.spell);
            if (!evs.empty()) { dataStore_.world.spells.save(p.spell.id, p.spell); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveShopDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::SHOPS, p.shop.id, "Save", [&](auto cat) { cat.shops[p.shop.id] = p.shop; return cat; })) return;
            if (recorder_) recorder_->markGap("live Shop edit");
            auto evs = sim::applyLiveShopEditImpl(*sim_, charId, p.shop);
            if (!evs.empty()) { dataStore_.world.shops.save(p.shop.id, p.shop); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveResourceDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::RESOURCES, p.resource.id, "Save", [&](auto cat) { cat.resources[p.resource.id] = p.resource; return cat; })) return;
            if (recorder_) recorder_->markGap("live Resource edit");
            auto evs = sim::applyLiveResourceEditImpl(*sim_, charId, p.resource);
            if (!evs.empty()) { dataStore_.world.resources.save(p.resource.id, p.resource); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveGameDefinition>) {
            handleSaveGame(session, charId, p.game);
        } else if constexpr (std::is_same_v<T, cp::SaveActionSkillDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::ACTION_SKILLS, p.skill.id, "Save", [&](auto cat) { cat.actionSkills[p.skill.id] = p.skill; return cat; })) return;
            if (recorder_) recorder_->markGap("live Action skill edit");
            auto evs = sim::applyLiveActionSkillEditImpl(*sim_, charId, p.skill);
            if (!evs.empty()) { dataStore_.world.actionSkills.save(p.skill.id, p.skill); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveWeaponSetDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::WEAPON_SETS, p.weaponSet.id, "Save", [&](auto cat) { cat.weaponSets[p.weaponSet.id] = p.weaponSet; return cat; })) return;
            if (recorder_) recorder_->markGap("live Weapon set edit");
            auto evs = sim::applyLiveWeaponSetEditImpl(*sim_, charId, p.weaponSet);
            if (!evs.empty()) { dataStore_.world.weaponSets.save(p.weaponSet.id, p.weaponSet); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SetModules>) {
            handleSetModules(session, charId, p.disabled);
        } else if constexpr (std::is_same_v<T, cp::SaveClassDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::CLASSES, p.classDefinition.id, "Save", [&](auto cat) { cat.classes[p.classDefinition.id] = p.classDefinition; return cat; })) return;
            if (recorder_) recorder_->markGap("live Class edit");
            auto evs = sim::applyLiveClassEditImpl(*sim_, charId, p.classDefinition);
            if (!evs.empty()) { dataStore_.world.classes.save(p.classDefinition.id, p.classDefinition); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveRecipeDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::RECIPES, p.recipe.id, "Save", [&](auto cat) { cat.recipes[p.recipe.id] = p.recipe; return cat; })) return;
            if (recorder_) recorder_->markGap("live Recipe edit");
            auto evs = sim::applyLiveRecipeEditImpl(*sim_, charId, p.recipe);
            if (!evs.empty()) { dataStore_.world.recipes.save(p.recipe.id, p.recipe); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveQuestDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::QUESTS, p.quest.id, "Save", [&](auto cat) { cat.quests[p.quest.id] = p.quest; return cat; })) return;
            if (recorder_) recorder_->markGap("live Quest edit");
            auto evs = sim::applyLiveQuestEditImpl(*sim_, charId, p.quest);
            if (!evs.empty()) { dataStore_.world.quests.save(p.quest.id, p.quest); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveEventDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::EVENTS, p.event.id, "Save", [&](auto cat) { cat.events[p.event.id] = p.event; return cat; })) return;
            if (recorder_) recorder_->markGap("live Event edit");
            auto evs = sim::applyLiveEventEditImpl(*sim_, charId, p.event);
            if (!evs.empty()) { dataStore_.world.events.save(p.event.id, p.event); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveCommonEventDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::COMMON_EVENTS, p.commonEvent.id, "Save", [&](auto cat) { cat.commonEvents[p.commonEvent.id] = p.commonEvent; return cat; })) return;
            if (recorder_) recorder_->markGap("live Common Event edit");
            auto evs = sim::applyLiveCommonEventEditImpl(*sim_, charId, p.commonEvent);
            if (!evs.empty()) { dataStore_.world.commonEvents.save(p.commonEvent.id, p.commonEvent); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::TestEventCommands>) {
            auto it = sim_->players.find(charId);
            if (it == sim_->players.end() || !access::hasPermission(it->second.accessLevel, access::PermissionFlag::EDIT_CONTENT)) return;
            event::EventDefinition syn;
            syn.id = std::max(1, p.eventId);
            syn.name = "Event test";
            event::EventPage page;
            page.commands = p.commands;
            syn.pages.push_back(std::move(page));
            if (!acceptEdit(session, validation::ContentCollection::EVENTS, syn.id, "Test", [&](auto cat) { cat.events[syn.id] = syn; return cat; })) return;
            if (recorder_) recorder_->markGap("live Event test");
            auto evs = sim::testEventCommandsImpl(*sim_, charId, p.eventId, p.commands);
            if (!evs.empty()) dispatchEvents(evs);
        } else if constexpr (std::is_same_v<T, cp::SaveAnimationDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::ANIMATIONS, p.animation.id, "Save", [&](auto cat) { cat.animations[p.animation.id] = p.animation; return cat; })) return;
            if (recorder_) recorder_->markGap("live Animation edit");
            auto evs = sim::applyLiveAnimationEditImpl(*sim_, charId, p.animation);
            if (!evs.empty()) { dataStore_.world.animations.save(p.animation.id, p.animation); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::SaveTilesetDefinition>) {
            if (!acceptEdit(session, validation::ContentCollection::TILESETS, p.tileset.id, "Save", [&](auto cat) { cat.tilesets[p.tileset.id] = p.tileset; return cat; })) return;
            if (recorder_) recorder_->markGap("live Tileset edit");
            auto evs = sim::applyLiveTilesetEditImpl(*sim_, charId, p.tileset);
            if (!evs.empty()) { dataStore_.world.tilesets.save(p.tileset.id, p.tileset); dispatchEvents(evs); }
        } else if constexpr (std::is_same_v<T, cp::ImportGameArt>) {
            auto it = sim_->players.find(charId);
            if (it == sim_->players.end() || !access::hasPermission(it->second.accessLevel, access::PermissionFlag::EDIT_CONTENT)) {
                sendSystemMessage(session, "Art import rejected: EDIT_CONTENT permission required.");
                return;
            }
            const auto bytes = Base64Codec::decodeOrNull(p.pngBase64);
            if (!bytes.has_value()) {
                sendSystemMessage(session, "Art import rejected: invalid PNG payload encoding.");
                return;
            }
            const auto outcome = GameAssets::importPng(
                dataStore_.gameDir(), sim_->game.definition().id, p.kind, p.assetId, *bytes,
                sim_->game.definition().sprites, sim_->game.definition().tileArtSize
            );
            if (const auto* rej = std::get_if<GameAssets::ImportRejected>(&outcome)) {
                sendSystemMessage(session, "Art import rejected: " + rej->reason);
            } else if (const auto* acc = std::get_if<GameAssets::ImportAccepted>(&outcome)) {
                gameAssets_ = acc->updated;
                if (recorder_) recorder_->markGap("live Art import " + acc->entry.path);
                for (const auto& [_, target] : sessionByCharacterId_) {
                    if (!target) continue;
                    auto cit = clientCapabilitiesBySession_.find(target->sessionId());
                    const bool artV2 = (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kArtV2)));
                    if (artV2 || acc->entry.kind == realms::AssetKind::TILESET || acc->entry.kind == realms::AssetKind::SPRITE) {
                        target->send(server_pkt::GameArtUpdated{acc->entry, acc->updated->manifestFor(artV2), p.pngBase64});
                    }
                }
                sendSystemMessage(session, "Updated art assets/" + acc->entry.path + ".");
            }
        } else if constexpr (std::is_same_v<T, cp::TipsControl>) {
            const auto text = tips_.control(charId, p.action);
            if (!text.empty()) sendSystemMessage(session, text);
        } else if constexpr (std::is_same_v<T, cp::PluginMessage>) {
            if (auto it = sim_->players.find(charId); it != sim_->players.end()) {
                hookRegistry_->dispatchPluginMessage(it->second, p.channel, p.payload, *sim_);
            }
        } else if constexpr (std::is_same_v<T, cp::PluginAction>) {
            auto pit2 = sim_->players.find(charId);
            auto wit = pluginWindows_.find(charId);
            if (pit2 == sim_->players.end() || wit == pluginWindows_.end()) return;
            auto winIt = wit->second.find(p.windowId);
            if (winIt == wit->second.end() || p.buttonId.empty()) return;
            const auto& win = winIt->second;
            bool matchDrop = false, matchCanvas = false, pressable = false;
            for (const auto& n : win.canvasNodes) {
                if (n.enabled && n.dropTarget && n.dropAction == p.buttonId) matchDrop = true;
                if (n.enabled && n.action == p.buttonId) matchCanvas = true;
            }
            for (const auto& b : win.buttons) if (b.id == p.buttonId && b.enabled) pressable = true;
            for (const auto& r : win.rows) if (r.action == p.buttonId) pressable = true;
            for (const auto& t : win.tabs) if (t.id == p.buttonId) pressable = true;
            for (const auto& c : win.cards) if (c.enabled && c.action == p.buttonId) pressable = true;
            if (!pressable && !matchCanvas && !matchDrop) return;
            std::map<std::string, std::string> values;
            for (const auto& inp : win.inputs) {
                if (auto vit = p.values.find(inp.id); vit != p.values.end()) {
                    values[inp.id] = vit->second.substr(0, std::min<size_t>(vit->second.size(), static_cast<size_t>(std::max(0, inp.maxLength))));
                }
            }
            if (matchDrop) {
                auto dIt = p.values.find("drag_id");
                auto tIt = p.values.find("drop_id");
                if (dIt == p.values.end() || tIt == p.values.end()) return;
                const PluginWindowCanvasNode* dragged = nullptr;
                const PluginWindowCanvasNode* target = nullptr;
                for (const auto& n : win.canvasNodes) {
                    if (n.id == dIt->second && n.enabled && n.draggable) dragged = &n;
                    if (n.id == tIt->second && n.enabled && n.dropTarget && n.dropAction == p.buttonId) target = &n;
                }
                if (!dragged || !target) return;
                if (!target->acceptGroup.empty() && target->acceptGroup != dragged->dragGroup) return;
                values["drag_id"] = dragged->id;
                values["drop_id"] = target->id;
                values["drag_group"] = dragged->dragGroup;
            } else if (matchCanvas) {
                if (auto nid = p.values.find("node_id"); nid != p.values.end()) {
                    for (const auto& n : win.canvasNodes) {
                        if (n.id == nid->second && n.enabled && n.action == p.buttonId) {
                            values["node_id"] = nid->second;
                            break;
                        }
                    }
                }
            }
            if (auto hit = scriptWindowHooks_.find(charId); hit != scriptWindowHooks_.end()) {
                if (auto h = hit->second.find(p.windowId); h != hit->second.end()) {
                    const std::string shortName = p.windowId.substr(CoordinatorConstants::kScriptWindowPrefix.size());
                    dispatchEvents(runInput(replay::input::ScriptWindowAction{charId, h->second, shortName, p.buttonId, values}));
                    return;
                }
            }
            hookRegistry_->dispatchPluginAction(pit2->second, p.windowId, p.buttonId, values, *sim_);
        } else if constexpr (std::is_same_v<T, cp::PluginWindowClosed>) {
            auto pit2 = sim_->players.find(charId);
            auto wit = pluginWindows_.find(charId);
            if (pit2 == sim_->players.end() || wit == pluginWindows_.end()) return;
            auto winIt = wit->second.find(p.windowId);
            if (winIt == wit->second.end() || !winIt->second.closable) return;
            wit->second.erase(winIt);
            bool wasScript = false;
            if (auto hit = scriptWindowHooks_.find(charId); hit != scriptWindowHooks_.end()) {
                wasScript = (hit->second.erase(p.windowId) > 0);
            }
            if (!wasScript) hookRegistry_->dispatchPluginWindowClosed(pit2->second, p.windowId, *sim_);
        }
    }, packet);
}

void MorganaWorldCoordinator::openScriptWindow(const std::string& characterId, const script::ScriptWindow& w) {
    PluginWindowDto dto;
    dto.id = std::string(CoordinatorConstants::kScriptWindowPrefix) + w.name;
    dto.title = w.title;
    dto.lines = w.lines;
    dto.layout = w.layout;
    dto.closable = w.closable;
    dto.cardColumns = w.cardColumns;
    dto.canvasWidth = w.canvasWidth;
    dto.canvasHeight = w.canvasHeight;
    dto.backdrop = w.backdrop;
    for (const auto& r : w.rows) {
        dto.rows.push_back(PluginWindowRow{r.label, r.value, r.action, r.iconId, r.spriteId, r.barValue, r.barMax, r.barColor, r.badge, r.badgeColor, r.color});
    }
    for (const auto& b : w.buttons) dto.buttons.push_back(PluginWindowButton{b.id, b.label, b.enabled, b.color, b.iconId});
    for (const auto& i : w.inputs) dto.inputs.push_back(PluginWindowInput{i.id, i.label, i.hint, i.initial, i.maxLength});
    for (const auto& t : w.tabs) dto.tabs.push_back(PluginWindowTab{t.id, t.label, t.active});
    for (const auto& b : w.bars) dto.bars.push_back(PluginWindowBar{b.label, b.value, b.max, b.color, b.text});
    for (const auto& c : w.cards) {
        dto.cards.push_back(PluginWindowCard{c.id, c.title, c.subtitle, c.badge, c.badgeColor, c.iconId, c.spriteId, c.barValue, c.barMax, c.barColor, c.color, c.action, c.selected, c.enabled});
    }
    for (const auto& n : w.canvasNodes) {
        dto.canvasNodes.push_back(PluginWindowCanvasNode{
            n.id, n.kind, n.x, n.y, n.w, n.h, n.zIndex, n.alpha, n.rotationDeg,
            n.text, n.subtitle, n.color, n.bgColor, n.picture, n.iconId, n.spriteId,
            n.barValue, n.barMax, n.badge, n.badgeColor, n.action, n.draggable,
            n.dragGroup, n.dropTarget, n.acceptGroup, n.dropAction, n.tweenMs,
            n.easing, n.hoverScale, n.enabled, n.selected
        });
    }
    if (dto.problem().has_value()) return;
    if (openPluginWindow(characterId, dto)) {
        scriptWindowHooks_[characterId][dto.id] = w.hook;
    }
}

bool MorganaWorldCoordinator::supportsPluginUi(const std::string& characterId) const {
    auto sit = sessionByCharacterId_.find(characterId);
    if (sit == sessionByCharacterId_.end() || !sit->second) return false;
    auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
    return cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kPluginUi));
}

bool MorganaWorldCoordinator::sendPluginMessage(
    const std::string& characterId,
    const std::string& channel,
    const std::map<std::string, std::string>& payload
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!supportsPluginUi(characterId)) return false;
    sessionByCharacterId_.at(characterId)->send(server_pkt::PluginMessage{channel, payload});
    return true;
}

bool MorganaWorldCoordinator::openPluginWindow(const std::string& characterId, const PluginWindowDto& window) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!supportsPluginUi(characterId)) return false;
    pluginWindows_[characterId][window.id] = window;
    sessionByCharacterId_.at(characterId)->send(server_pkt::PluginWindow{window});
    return true;
}

bool MorganaWorldCoordinator::closePluginWindow(const std::string& characterId, const std::string& windowId) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto it = pluginWindows_.find(characterId);
    if (it == pluginWindows_.end() || it->second.erase(windowId) == 0) return false;
    if (auto sit = sessionByCharacterId_.find(characterId); sit != sessionByCharacterId_.end() && sit->second) {
        sit->second->send(server_pkt::PluginWindowClose{windowId});
    }
    return true;
}

std::set<std::string> MorganaWorldCoordinator::openPluginWindowIds(const std::string& characterId) const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::set<std::string> out;
    if (auto it = pluginWindows_.find(characterId); it != pluginWindows_.end()) {
        for (const auto& [k, _] : it->second) out.insert(k);
    }
    return out;
}

bool MorganaWorldCoordinator::acceptEdit(
    ClientSession* session,
    validation::ContentCollection collection,
    int id,
    std::string_view action,
    const std::function<validation::ContentCatalog(validation::ContentCatalog)>& withCandidate
) {
    const auto report = validation::ContentValidator::validate(
        withCandidate(validation::toContentCatalog(*sim_)),
        sim_->game.definition()
    ).forDocument(collection, id);
    if (report.isValid()) return true;
    const auto errs = report.errors();
    std::string shown;
    const size_t cap = std::min<size_t>(3, errs.size());
    for (size_t i = 0; i < cap; ++i) {
        if (i) shown += "; ";
        shown += (errs[i].pointer.empty() ? "/" : errs[i].pointer) + ": " + errs[i].message;
    }
    if (errs.size() > 3) shown += " (+" + std::to_string(errs.size() - 3) + " more)";
    sendSystemMessage(session, std::string(action) + " rejected for " +
        std::string(validation::contentCollectionDirectory(collection)) + " #" + std::to_string(id) + ": " + shown);
    return false;
}

} // namespace morgana::server
