#include "state/WorldState.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::state {

static float posToTileX(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelX / 32.0f) : static_cast<float>(p.tileX);
}

static float posToTileY(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelY / 32.0f) : static_cast<float>(p.tileY);
}

bool WorldState::apply(const protocol::ServerPacket& pkt, std::uint64_t nowMs) {
    bool mapChanged = false;

    std::visit([&](const auto& msg) {
        using T = std::decay_t<decltype(msg)>;
        if constexpr (std::is_same_v<T, protocol::AuthResultPacket>) {
            if (msg.success && !msg.characterId.empty()) {
                localCharacterId = msg.characterId;
            }
        } else if constexpr (std::is_same_v<T, protocol::MapStateSnapshotPacket>) {
            if (msg.activeMapId > 0 && msg.activeMapId != activeMapId) {
                activeMapId = msg.activeMapId;
                mapChanged = true;
                floatingTexts.clear();
                bossTelegraphs.clear();
                skillEffects.clear();
                activeAnimations.clear();
                healthOrbs.clear();
                seamMaps.clear();
            }
            neighborOffsets = msg.neighborOffsets;
            serverTick = msg.serverTick;
            groundItems = msg.groundItems;
            resources.clear();
            for (const auto& r : msg.resources) {
                resources[std::to_string(r.tileX) + "," + std::to_string(r.tileY)] = r;
            }
            worldObjects.clear();
            for (const auto& wo : msg.worldObjects) {
                worldObjects[wo.id] = wo;
            }
            projectiles.clear();
            for (const auto& pr : msg.projectiles) {
                projectiles[pr.projectileId] = pr;
            }
            players.clear();
            for (const auto& sp : msg.players) {
                PlayerEntity pe;
                pe.characterId = sp.characterId;
                pe.name = sp.name;
                pe.level = sp.level;
                pe.spriteId = sp.spriteId;
                pe.direction = sp.position.direction;
                pe.targetX = posToTileX(sp.position);
                pe.targetY = posToTileY(sp.position);
                pe.visX = pe.targetX;
                pe.visY = pe.targetY;
                pe.hp = sp.hp;
                pe.maxHp = sp.maxHp;
                pe.isGhost = sp.isGhost;
                pe.castingSpellId = sp.castingSpellId;
                pe.castTotalTicks = sp.castTotalTicks;
                pe.castRemainingTicks = sp.castRemainingTicks;
                pe.paperdollLayers = sp.paperdollLayers;
                players[pe.characterId] = std::move(pe);
            }
            npcs.clear();
            for (const auto& sn : msg.npcs) {
                NpcEntity ne;
                ne.instanceId = sn.instanceId;
                ne.npcId = sn.npcId;
                ne.name = sn.name;
                ne.spriteId = sn.spriteId;
                ne.direction = sn.direction;
                ne.targetX = sn.subPixel ? (sn.pixelX / 32.0f) : static_cast<float>(sn.tileX);
                ne.targetY = sn.subPixel ? (sn.pixelY / 32.0f) : static_cast<float>(sn.tileY);
                ne.visX = ne.targetX;
                ne.visY = ne.targetY;
                ne.hp = sn.hp;
                ne.maxHp = sn.maxHp;
                ne.alive = sn.alive;
                npcs[ne.instanceId] = std::move(ne);
            }
        } else if constexpr (std::is_same_v<T, protocol::CharacterSyncPacket>) {
            localCharacterId = msg.characterId;
            localBaseLayers = msg.paperdollBaseLayers;
            if (!msg.inventorySlots.empty()) {
                inventorySlots = msg.inventorySlots;
            }
            if (!msg.bankSlots.empty()) {
                bankSlots = msg.bankSlots;
            }
            lastAckMoveSeq = msg.ackMoveSeq;
            localHp = msg.hp;
            localMaxHp = msg.maxHp;
            localMp = msg.mp;
            localMaxMp = msg.maxMp;
            localStamina = msg.stamina;
            localMaxStamina = msg.maxStamina;
            localLevel = msg.level;
            localClassId = msg.classId;
            localXp = msg.xp;
            unspentStatPoints = msg.unspentStatPoints;
            attributes = msg.attributes;
            vitals = msg.vitals;
            equipped = msg.equipped;
            if (!msg.hotbar.empty()) {
                hotbar = msg.hotbar;
            }
            knownSpellIds = msg.knownSpellIds;
            quests = msg.quests;
            localIsGhost = msg.isGhost;
            localCastingSpellId = msg.castingSpellId;
            localCastTotalTicks = msg.castTotalTicks;
            localCastFinishTick = msg.castFinishTick;
            if (msg.position.mapId > 0 && msg.position.mapId != activeMapId) {
                activeMapId = msg.position.mapId;
                mapChanged = true;
            }
            auto& pe = players[msg.characterId];
            pe.characterId = msg.characterId;
            pe.name = msg.name;
            pe.level = msg.level;
            pe.spriteId = msg.spriteId;
            pe.direction = msg.position.direction;
            pe.targetX = posToTileX(msg.position);
            pe.targetY = posToTileY(msg.position);
            pe.visX = pe.targetX;
            pe.visY = pe.targetY;
            pe.hp = msg.hp;
            pe.maxHp = msg.maxHp;
            pe.isGhost = msg.isGhost;
            pe.castingSpellId = msg.castingSpellId;
            pe.castTotalTicks = msg.castTotalTicks;
            if (pe.paperdollLayers.empty() && !msg.paperdollBaseLayers.empty()) {
                pe.paperdollLayers = msg.paperdollBaseLayers;
            }
        } else if constexpr (std::is_same_v<T, protocol::PlayerUpdatedPacket>) {
            const auto& sp = msg.player;
            auto& pe = players[sp.characterId];
            const bool isNew = pe.characterId.empty();
            pe.characterId = sp.characterId;
            pe.name = sp.name;
            pe.level = sp.level;
            pe.spriteId = sp.spriteId;
            pe.direction = sp.position.direction;
            pe.targetX = posToTileX(sp.position);
            pe.targetY = posToTileY(sp.position);
            if (isNew || std::hypot(pe.targetX - pe.visX, pe.targetY - pe.visY) > 3.0f) {
                pe.visX = pe.targetX;
                pe.visY = pe.targetY;
            }
            pe.hp = sp.hp;
            pe.maxHp = sp.maxHp;
            pe.isGhost = sp.isGhost;
            pe.castingSpellId = sp.castingSpellId;
            pe.castTotalTicks = sp.castTotalTicks;
            pe.castRemainingTicks = sp.castRemainingTicks;
            pe.paperdollLayers = sp.paperdollLayers;
        } else if constexpr (std::is_same_v<T, protocol::PlayerLeftMapPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                players.erase(msg.characterId);
            }
        } else if constexpr (std::is_same_v<T, protocol::NpcUpdatedPacket>) {
            const auto& sn = msg.npc;
            auto& ne = npcs[sn.instanceId];
            const bool isNew = ne.instanceId.empty();
            const bool wasDead = !ne.alive;
            ne.instanceId = sn.instanceId;
            ne.npcId = sn.npcId;
            ne.name = sn.name;
            ne.spriteId = sn.spriteId;
            ne.direction = sn.direction;
            ne.targetX = sn.subPixel ? (sn.pixelX / 32.0f) : static_cast<float>(sn.tileX);
            ne.targetY = sn.subPixel ? (sn.pixelY / 32.0f) : static_cast<float>(sn.tileY);
            if (isNew || (wasDead && sn.alive) || !sn.alive || std::hypot(ne.targetX - ne.visX, ne.targetY - ne.visY) > 3.0f) {
                ne.visX = ne.targetX;
                ne.visY = ne.targetY;
                ne.moving = false;
            }
            ne.hp = sn.hp;
            ne.maxHp = sn.maxHp;
            ne.alive = sn.alive;
        } else if constexpr (std::is_same_v<T, protocol::NpcMovedPacket>) {
            if (auto it = npcs.find(msg.move.instanceId); it != npcs.end()) {
                it->second.direction = msg.move.direction;
                it->second.targetX = msg.move.subPixel ? (msg.move.pixelX / 32.0f) : static_cast<float>(msg.move.tileX);
                it->second.targetY = msg.move.subPixel ? (msg.move.pixelY / 32.0f) : static_cast<float>(msg.move.tileY);
                if (!it->second.alive) {
                    it->second.visX = it->second.targetX;
                    it->second.visY = it->second.targetY;
                    it->second.moving = false;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::PlayerMovedPacket>) {
            if (auto it = players.find(msg.move.characterId); it != players.end()) {
                it->second.direction = msg.move.position.direction;
                it->second.targetX = posToTileX(msg.move.position);
                it->second.targetY = posToTileY(msg.move.position);
            }
        } else if constexpr (std::is_same_v<T, protocol::EntityMovesPacket>) {
            for (const auto& nm : msg.npcs) {
                if (auto it = npcs.find(nm.instanceId); it != npcs.end()) {
                    it->second.direction = nm.direction;
                    it->second.targetX = nm.subPixel ? (nm.pixelX / 32.0f) : static_cast<float>(nm.tileX);
                    it->second.targetY = nm.subPixel ? (nm.pixelY / 32.0f) : static_cast<float>(nm.tileY);
                    if (!it->second.alive) {
                        it->second.visX = it->second.targetX;
                        it->second.visY = it->second.targetY;
                        it->second.moving = false;
                    }
                }
            }
            for (const auto& pm : msg.players) {
                if (auto it = players.find(pm.characterId); it != players.end()) {
                    it->second.direction = pm.position.direction;
                    it->second.targetX = posToTileX(pm.position);
                    it->second.targetY = posToTileY(pm.position);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::FloatingTextPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                floatingTexts.push_back(FloatingTextEntry{
                    static_cast<float>(msg.tileX),
                    static_cast<float>(msg.tileY),
                    msg.text,
                    msg.colorHex,
                    0.0f,
                    1.2f
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::GroundItemsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                groundItems = msg.items;
            }
        } else if constexpr (std::is_same_v<T, protocol::ProjectilesUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                projectiles.clear();
                for (const auto& pr : msg.projectiles) {
                    projectiles[pr.projectileId] = pr;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ProjectilesDeltaPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                for (const auto& rid : msg.removedIds) {
                    projectiles.erase(rid);
                }
                for (const auto& pr : msg.upserted) {
                    projectiles[pr.projectileId] = pr;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::OpenUiWindowPacket>) {
            if (msg.windowType == "DIALOGUE") {
                activeDialogue = msg;
                activeShopId = 0;
                activeCraftingStation.clear();
                bankOpen = false;
            } else if (msg.windowType == "SHOP") {
                activeShopId = msg.shopId;
                activeDialogue.reset();
                activeCraftingStation.clear();
                bankOpen = false;
            } else if (msg.windowType == "CRAFTING") {
                activeCraftingStation = msg.stationType.empty() ? "ANYWHERE" : msg.stationType;
                activeDialogue.reset();
                activeShopId = 0;
                bankOpen = false;
            } else if (msg.windowType == "BANK") {
                bankOpen = true;
                guildBankOpen = false;
                activeDialogue.reset();
                activeShopId = 0;
                activeCraftingStation.clear();
            } else if (msg.windowType == "GUILD_BANK") {
                guildBankOpen = true;
                bankOpen = false;
                activeDialogue.reset();
                activeShopId = 0;
                activeCraftingStation.clear();
            }
        } else if constexpr (std::is_same_v<T, protocol::MomentumPacket>) {
            momentum = msg.momentum;
            empoweredTicks = msg.empoweredTicks;
        } else if constexpr (std::is_same_v<T, protocol::HealthOrbsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                healthOrbs = msg.orbs;
            }
        } else if constexpr (std::is_same_v<T, protocol::ResourceNodeUpdatedPacket>) {
            if (msg.resource.mapId == 0 || msg.resource.mapId == activeMapId) {
                resources[std::to_string(msg.resource.tileX) + "," + std::to_string(msg.resource.tileY)] = msg.resource;
            }
        } else if constexpr (std::is_same_v<T, protocol::TipPacket>) {
            toasts.push_back(ToastEntry{msg.title, msg.text, "TIP", 0.0f, 5.5f});
            while (toasts.size() > 3) toasts.pop_front();
        } else if constexpr (std::is_same_v<T, protocol::WorldObjectsUpdatedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                for (const auto& rid : msg.removedIds) {
                    worldObjects.erase(rid);
                }
                for (const auto& wo : msg.upserted) {
                    worldObjects[wo.id] = wo;
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ShopBuybackUpdatedPacket>) {
            buybackShopId = msg.shopId;
            shopBuybacks = msg.entries;
        } else if constexpr (std::is_same_v<T, protocol::MapTilesChangedPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                pendingTileChanges.insert(pendingTileChanges.end(), msg.changes.begin(), msg.changes.end());
            }
        } else if constexpr (std::is_same_v<T, protocol::QuestGuidesPacket>) {
            questGuides = msg.guides;
        } else if constexpr (std::is_same_v<T, protocol::WorldMapDetailPacket>) {
            worldMapOverview = msg.overview;
            for (int mid : msg.exploredMapIds) exploredMapIds.insert(mid);
        } else if constexpr (std::is_same_v<T, protocol::ExplorationPacket>) {
            for (int mid : msg.exploredMapIds) exploredMapIds.insert(mid);
        } else if constexpr (std::is_same_v<T, protocol::ExplorationUpdatePacket>) {
            if (msg.mapId > 0) exploredMapIds.insert(msg.mapId);
        } else if constexpr (std::is_same_v<T, protocol::ActionSkillCooldownPacket>) {
            skillCooldownUntilMs[msg.skillId] = nowMs + static_cast<std::uint64_t>(std::max(0, msg.durationTicks)) * 50ULL;
        } else if constexpr (std::is_same_v<T, protocol::SeamViewPacket>) {
            seamMaps = msg.maps;
        } else if constexpr (std::is_same_v<T, protocol::SpellCooldownPacket>) {
            spellCooldownUntilMs[msg.spellId] = nowMs + static_cast<std::uint64_t>(std::max(0, msg.durationTicks)) * 50ULL;
        } else if constexpr (std::is_same_v<T, protocol::PlaySoundPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(msg.soundId);
        } else if constexpr (std::is_same_v<T, protocol::TriggerAnimationPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(msg.soundId);
            if ((msg.mapId == 0 || msg.mapId == activeMapId) && msg.animationId > 0) {
                activeAnimations.push_back(ActiveAnimationEntry{msg.tileX, msg.tileY, msg.animationId, 0.0f, 0.6f});
            }
        } else if constexpr (std::is_same_v<T, protocol::BossTelegraphPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                bossTelegraphs.push_back(BossTelegraphEntry{
                    msg.centerX,
                    msg.centerY,
                    std::max(0, msg.radius),
                    msg.label,
                    0.0f,
                    std::max(0.25f, static_cast<float>(msg.windUpTicks) * 0.05f)
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::SkillEffectPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                skillEffects.push_back(SkillEffectEntry{
                    msg.effect,
                    msg.fromX,
                    msg.fromY,
                    msg.toX,
                    msg.toY,
                    msg.radius,
                    0.0f,
                    std::max(0.2f, static_cast<float>(msg.spanTicks) * 0.05f)
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::ChatBroadcastPacket>) {
            lastChatLine = msg.senderName.empty() ? msg.message : (msg.senderName + ": " + msg.message);
            chatLog.push_back(ChatLogEntry{msg.senderName, msg.message, msg.colorHex, nowMs});
            while (chatLog.size() > 8) chatLog.pop_front();
            if (msg.showOverheadBubble && !msg.senderEntityId.empty() && !msg.message.empty()) {
                speechBubbles[msg.senderEntityId] = SpeechBubble{msg.message, nowMs + 4500};
            }
            if (!msg.notice.empty()) {
                toasts.push_back(ToastEntry{"", msg.message, msg.notice, 0.0f, 4.0f});
                while (toasts.size() > 3) toasts.pop_front();
            }
        } else if constexpr (std::is_same_v<T, protocol::PartyUpdatedPacket>) {
            party = msg.party;
        } else if constexpr (std::is_same_v<T, protocol::GuildUpdatedPacket>) {
            guild = msg.guild;
            if (!guild.has_value()) guildRoster.clear();
        } else if constexpr (std::is_same_v<T, protocol::GuildRosterPacket>) {
            guildRoster = msg.members;
        } else if constexpr (std::is_same_v<T, protocol::FriendListPacket>) {
            friends = msg.friends;
        } else if constexpr (std::is_same_v<T, protocol::IgnoreListPacket>) {
            ignoredNames = msg.names;
        } else if constexpr (std::is_same_v<T, protocol::MailInboxPacket>) {
            mailInbox = msg.messages;
        } else if constexpr (std::is_same_v<T, protocol::TradeUpdatedPacket>) {
            tradeSession = msg.session;
        } else if constexpr (std::is_same_v<T, protocol::MarketListingsPacket>) {
            marketListings = msg.listings;
        } else if constexpr (std::is_same_v<T, protocol::StallViewedPacket>) {
            activeStall = msg.view;
        } else if constexpr (std::is_same_v<T, protocol::TextInputPromptPacket>) {
            activeTextInput = msg;
            textInputDraft = msg.defaultValue;
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowPacket>) {
            activePluginWindow = msg.window;
            pluginInputValues.clear();
            for (const auto& inp : msg.window.inputs) {
                pluginInputValues[inp.id] = inp.initial;
            }
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowClosePacket>) {
            if (activePluginWindow.has_value() && activePluginWindow->id == msg.windowId) {
                activePluginWindow.reset();
                pluginInputValues.clear();
            }
        } else if constexpr (std::is_same_v<T, protocol::ShowPicturePacket>) {
            if (msg.pictureId.empty()) {
                activePicture.reset();
            } else {
                const float dur = msg.durationTicks > 0 ? static_cast<float>(msg.durationTicks) * 0.05f : 0.0f;
                activePicture = ActivePictureOverlay{msg.pictureId, msg.title, 0.0f, dur};
            }
        } else if constexpr (std::is_same_v<T, protocol::OfflineTrainingReportPacket>) {
            offlineTrainingReport = msg;
            const std::string tMsg = msg.focusName + " Lv." + std::to_string(msg.startLevel) + "->" + std::to_string(msg.endLevel) + " (" + std::to_string(msg.minutesTrained) + "m)";
            toasts.push_back(ToastEntry{"Offline Training", tMsg, "GOOD", 0.0f, 5.0f});
            while (toasts.size() > 3) toasts.pop_front();
        }
    }, pkt);

    return mapChanged;
}

void WorldState::stepInterpolation(float dt) {
    auto advanceLinear = [dt](float& visX, float& visY, float targetX, float targetY, bool& moving) {
        const float dx = targetX - visX;
        const float dy = targetY - visY;
        const float dist = std::hypot(dx, dy);
        moving = dist > 0.04f;
        if (dist > 3.0f) {
            visX = targetX;
            visY = targetY;
        } else if (dist > 0.001f) {
            const float speed = 5.0f + (dist > 0.35f ? (dist - 0.35f) * 8.0f : 0.0f);
            const float step = std::min(dist, speed * dt);
            visX += (dx / dist) * step;
            visY += (dy / dist) * step;
        }
    };

    for (auto& [id, pe] : players) {
        if (id == localCharacterId) continue;
        advanceLinear(pe.visX, pe.visY, pe.targetX, pe.targetY, pe.moving);
    }
    for (auto& [_, ne] : npcs) {
        advanceLinear(ne.visX, ne.visY, ne.targetX, ne.targetY, ne.moving);
    }
    for (auto& ft : floatingTexts) {
        ft.ageSec += dt;
    }
    floatingTexts.erase(
        std::remove_if(floatingTexts.begin(), floatingTexts.end(), [](const FloatingTextEntry& ft) {
            return ft.ageSec >= ft.durationSec;
        }),
        floatingTexts.end()
    );
    for (auto& bt : bossTelegraphs) {
        bt.ageSec += dt;
    }
    bossTelegraphs.erase(
        std::remove_if(bossTelegraphs.begin(), bossTelegraphs.end(), [](const BossTelegraphEntry& bt) {
            return bt.ageSec >= bt.durationSec;
        }),
        bossTelegraphs.end()
    );
    for (auto it = projectiles.begin(); it != projectiles.end();) {
        auto& pr = it->second;
        if (pr.free) {
            const float ticks = dt * 20.0f;
            pr.px += pr.vx * ticks;
            pr.py += pr.vy * ticks;
            if (pr.remainingPixels > 0.0f) {
                const float speed = std::hypot(pr.vx, pr.vy);
                pr.remainingPixels -= speed * ticks;
                if (pr.remainingPixels <= 0.0f) {
                    it = projectiles.erase(it);
                    continue;
                }
            }
        }
        ++it;
    }
    for (auto& fx : skillEffects) {
        fx.ageSec += dt;
    }
    skillEffects.erase(
        std::remove_if(skillEffects.begin(), skillEffects.end(), [](const SkillEffectEntry& fx) {
            return fx.ageSec >= fx.durationSec;
        }),
        skillEffects.end()
    );
    for (auto& aa : activeAnimations) {
        aa.ageSec += dt;
    }
    activeAnimations.erase(
        std::remove_if(activeAnimations.begin(), activeAnimations.end(), [](const ActiveAnimationEntry& aa) {
            return aa.ageSec >= aa.durationSec;
        }),
        activeAnimations.end()
    );
    for (auto& t : toasts) {
        t.ageSec += dt;
    }
    while (!toasts.empty() && toasts.front().ageSec >= toasts.front().durationSec) {
        toasts.pop_front();
    }
    if (activePicture.has_value() && activePicture->durationSec > 0.0f) {
        activePicture->ageSec += dt;
        if (activePicture->ageSec >= activePicture->durationSec) {
            activePicture.reset();
        }
    }
}

const PlayerEntity* WorldState::localPlayer() const {
    auto it = players.find(localCharacterId);
    return it == players.end() ? nullptr : &it->second;
}

PlayerEntity* WorldState::localPlayerMut() {
    auto it = players.find(localCharacterId);
    return it == players.end() ? nullptr : &it->second;
}

int WorldState::countItem(int itemId) const {
    int total = 0;
    for (const auto& slotOpt : inventorySlots) {
        if (slotOpt.has_value() && slotOpt->itemId == itemId) {
            total += slotOpt->amount;
        }
    }
    return total;
}

} // namespace morgana::state
