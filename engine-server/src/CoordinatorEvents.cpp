#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/map/QuestGuides.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/TrainingPacketHandlers.hpp"

#include <algorithm>
#include <variant>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;

int64_t floorMod(int64_t a, int64_t b) noexcept {
    int64_t r = a % b;
    if (r < 0) r += b;
    return r;
}

int32_t javaHashString(const std::string& s) noexcept {
    uint32_t h = 0;
    for (unsigned char c : s) h = h * 31u + c;
    return static_cast<int32_t>(h);
}

FloatingTextCategory parseFloatCategory(std::string_view s) {
    if (s == "CRIT_DAMAGE") return FloatingTextCategory::CRIT_DAMAGE;
    if (s == "HEAL") return FloatingTextCategory::HEAL;
    if (s == "MISS_DODGE") return FloatingTextCategory::MISS_DODGE;
    if (s == "STATUS") return FloatingTextCategory::STATUS;
    if (s == "XP_GAIN") return FloatingTextCategory::XP_GAIN;
    if (s == "LEVEL_UP") return FloatingTextCategory::LEVEL_UP;
    if (s == "RESOURCE") return FloatingTextCategory::RESOURCE;
    return FloatingTextCategory::DAMAGE;
}

ChatChannel parseChatChannel(std::string_view s) {
    if (s == "MAP") return ChatChannel::MAP;
    if (s == "GLOBAL") return ChatChannel::GLOBAL;
    if (s == "PARTY") return ChatChannel::PARTY;
    if (s == "GUILD") return ChatChannel::GUILD;
    if (s == "WHISPER") return ChatChannel::WHISPER;
    if (s == "EMOTE") return ChatChannel::EMOTE;
    if (s == "BROADCAST") return ChatChannel::BROADCAST;
    return ChatChannel::SYSTEM;
}

std::optional<NoticeKind> parseNoticeKind(const std::optional<std::string>& s) {
    if (!s.has_value()) return std::nullopt;
    if (*s == "INFO") return NoticeKind::INFO;
    if (*s == "GOOD") return NoticeKind::GOOD;
    if (*s == "WARNING") return NoticeKind::WARNING;
    if (*s == "LEVEL") return NoticeKind::LEVEL;
    return std::nullopt;
}

ServerUiWindowType parseUiWindowType(std::string_view s) {
    if (s == "SHOP") return ServerUiWindowType::SHOP;
    if (s == "BANK") return ServerUiWindowType::BANK;
    if (s == "GUILD_BANK") return ServerUiWindowType::GUILD_BANK;
    if (s == "CRAFTING") return ServerUiWindowType::CRAFTING;
    if (s == "F1_ADMIN_PANEL") return ServerUiWindowType::F1_ADMIN_PANEL;
    return ServerUiWindowType::DIALOGUE;
}

int questGuideKeyFor(const entity::CharacterState& ch) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](int64_t v) {
        h ^= static_cast<uint64_t>(v);
        h *= 1099511628211ULL;
    };
    mix(ch.position.mapId);
    mix(ch.position.tileX / 6);
    mix(ch.position.tileY / 6);
    mix(ch.level);
    for (const auto& [qid, st] : ch.quests) {
        mix(qid);
        mix(static_cast<int64_t>(st.status));
        for (int c : st.objectiveCounts) mix(c);
    }
    return static_cast<int>(h & 0x7fffffffULL);
}

} // namespace

std::set<size_t> MorganaWorldCoordinator::supersededPlayerBroadcasts(
    const std::vector<sim::WorldSimulationEvent>& events
) {
    if (events.size() < 2) return {};
    std::set<std::pair<std::string, int>> laterSeen;
    std::set<size_t> skipped;
    for (size_t i = events.size(); i-- > 0;) {
        std::optional<std::pair<std::string, int>> key;
        if (const auto* cu = std::get_if<sim::ev::CharacterUpdated>(&events[i])) {
            key = {cu->character.id, cu->character.position.mapId};
        } else if (const auto* pm = std::get_if<sim::ev::PlayerMoved>(&events[i])) {
            key = {pm->character.id, pm->currentMapId};
        } else {
            continue;
        }
        if (!laterSeen.insert(*key).second) skipped.insert(i);
    }
    return skipped;
}

bool MorganaWorldCoordinator::capAllows(const entity::CharacterState& viewer, const std::string& otherId) const {
    if (viewer.id == otherId) return true;
    auto it = visiblePlayers_.find(viewer.id);
    return it == visiblePlayers_.end() || it->second.contains(otherId);
}

void MorganaWorldCoordinator::refreshVisiblePlayers() {
    if (!areaOfInterest_.has_value() || areaOfInterest_->maxVisiblePlayers() <= 0) return;
    const auto& aoi = *areaOfInterest_;
    const int64_t slot = sim_->currentTick % kVisibleRefreshTicks;

    std::map<int, std::vector<const entity::CharacterState*>> byMap;
    for (const auto& [_, p] : sim_->players) {
        byMap[p.position.mapId].push_back(&p);
    }
    for (auto& [mapId, onMap] : byMap) {
        if (static_cast<int>(onMap.size()) <= aoi.maxVisiblePlayers() + 1 && visiblePlayers_.empty()) continue;
        std::sort(onMap.begin(), onMap.end(), [](const auto* a, const auto* b) { return a->id < b->id; });
        for (const auto* viewer : onMap) {
            if (floorMod(javaHashString(viewer->id), kVisibleRefreshTicks) != slot) continue;
            auto sit = sessionByCharacterId_.find(viewer->id);
            if (sit == sessionByCharacterId_.end() || !sit->second) continue;
            const int vx = viewer->position.tileX;
            const int vy = viewer->position.tileY;
            std::vector<const entity::CharacterState*> inArea;
            std::vector<AreaOfInterest::Candidate> cands;
            for (const auto* other : onMap) {
                if (other->id == viewer->id) continue;
                if (!aoi.sees(vx, vy, other->position.tileX, other->position.tileY)) continue;
                inArea.push_back(other);
                const bool companion = (viewer->partyId.has_value() && other->partyId == viewer->partyId) ||
                                       (viewer->guildId.has_value() && other->guildId == viewer->guildId);
                cands.push_back(AreaOfInterest::Candidate{other->id, other->position.tileX, other->position.tileY, companion});
            }
            const auto beforeIt = visiblePlayers_.find(viewer->id);
            const std::optional<std::set<std::string>> before = (beforeIt != visiblePlayers_.end())
                ? std::optional<std::set<std::string>>(beforeIt->second) : std::nullopt;
            const auto picked = aoi.pickVisible(vx, vy, cands, before.value_or(std::set<std::string>{}));
            if (!picked.has_value()) visiblePlayers_.erase(viewer->id);
            else visiblePlayers_[viewer->id] = *picked;
            if (before == picked) continue;
            for (const auto* other : inArea) {
                const bool wasSent = !before.has_value() || before->contains(other->id);
                const bool isSent = !picked.has_value() || picked->contains(other->id);
                if (isSent && !wasSent) sit->second->send(server_pkt::PlayerUpdated{toPublicSnapshot(*other)});
                else if (wasSent && !isSent) sit->second->send(server_pkt::PlayerLeftMap{other->id, mapId});
            }
        }
    }
}

void MorganaWorldCoordinator::queueMove(const std::string& viewerId, const ServerPacket& compact) {
    if (const auto* nm = std::get_if<server_pkt::NpcMoved>(&compact)) {
        pendingMoves_[viewerId]["n:" + nm->instanceId] = compact;
    } else if (const auto* pm = std::get_if<server_pkt::PlayerMoved>(&compact)) {
        pendingMoves_[viewerId]["p:" + pm->characterId] = compact;
    } else if (auto sit = sessionByCharacterId_.find(viewerId); sit != sessionByCharacterId_.end() && sit->second) {
        sit->second->send(compact);
    }
}

void MorganaWorldCoordinator::flushMoves() {
    if (pendingMoves_.empty() || sim_->currentTick % CoordinatorConstants::kMoveBatchTicks != 0) return;
    for (const auto& [viewerId, moves] : pendingMoves_) {
        auto sit = sessionByCharacterId_.find(viewerId);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        server_pkt::EntityMoves batch;
        for (const auto& [_, pkt] : moves) {
            if (const auto* nm = std::get_if<server_pkt::NpcMoved>(&pkt)) batch.npcs.push_back(*nm);
            else if (const auto* pm = std::get_if<server_pkt::PlayerMoved>(&pkt)) batch.players.push_back(*pm);
        }
        sit->second->send(batch);
    }
    pendingMoves_.clear();
}

void MorganaWorldCoordinator::sendQuestGuides(const entity::CharacterState& character, bool force) {
    auto sit = sessionByCharacterId_.find(character.id);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    const int key = questGuideKeyFor(character);
    if (!force) {
        if (auto kit = questGuideKeys_.find(character.id); kit != questGuideKeys_.end() && kit->second == key) {
            return;
        }
    }
    questGuideKeys_[character.id] = key;

    std::map<int, event::PlayerQuestState> active;
    for (const auto& [qid, st] : character.quests) {
        if (st.status == event::QuestStatus::IN_PROGRESS) active[qid] = st;
    }
    const auto fixed = sim_->contentMaps();
    const auto guides = map::QuestGuides::compute(
        fixed,
        character.position.mapId,
        character.position.tileX,
        character.position.tileY,
        active,
        sim_->quests,
        sim_->events,
        sim_->npcs,
        sim_->resources,
        sim_->recipes,
        sim_->shops,
        [this](int mid, event::QuestObjectiveType type, int targetId) -> std::vector<std::pair<int, int>> {
            std::vector<std::pair<int, int>> out;
            if (type == event::QuestObjectiveType::KILL_NPC || type == event::QuestObjectiveType::TALK_TO_NPC) {
                if (auto nit = sim_->mapNpcs.find(mid); nit != sim_->mapNpcs.end()) {
                    for (const auto& n : nit->second) {
                        if (n.isAlive(sim_->game.lifeVitalId()) && n.npcId == targetId) {
                            out.emplace_back(n.tileX, n.tileY);
                        }
                    }
                }
            } else if (type == event::QuestObjectiveType::HARVEST_RESOURCE) {
                if (auto rit = sim_->mapResources.find(mid); rit != sim_->mapResources.end()) {
                    for (const auto& [coord, r] : rit->second) {
                        if (!r.depleted && r.resourceId == targetId) out.emplace_back(coord.x, coord.y);
                    }
                }
            }
            return out;
        }
    );
    const auto markers = map::QuestGuides::computeNpcMarkers(
        character, fixed, sim_->npcs, sim_->events, sim_->quests, sim_->currentTick
    );
    sit->second->send(server_pkt::QuestGuides{guides, markers});
}

void MorganaWorldCoordinator::dispatchEvents(const std::vector<sim::WorldSimulationEvent>& events) {
    const auto superseded = supersededPlayerBroadcasts(events);
    for (size_t i = 0; i < events.size(); ++i) {
        const bool isSuperseded = superseded.contains(i);
        std::visit([this, isSuperseded](const auto& ev) {
            using T = std::decay_t<decltype(ev)>;
            if constexpr (std::is_same_v<T, sim::ev::CharacterUpdated>) {
                if (auto sit = sessionByCharacterId_.find(ev.character.id); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(characterSync(ev.character));
                    if (spectating_.contains(ev.character.id) &&
                        ev.character.isAlive(sim_->game.lifeVitalId()) && !ev.character.isGhost) {
                        spectating_.erase(ev.character.id);
                        sit->second->send(server_pkt::SpectateTarget{std::nullopt});
                    }
                }
                sendQuestGuides(ev.character);
                if (!isSuperseded) broadcastPlayerUpdate(ev.character);
                syncViewerArea(ev.character);
                syncConditionalNpcsForViewer(ev.character);
                tips_.onCharacterUpdated(ev.character.id);
            } else if constexpr (std::is_same_v<T, sim::ev::PlayerMoved>) {
                const bool changedMap = (ev.previousMapId != ev.currentMapId);
                if (changedMap) {
                    broadcastToMap(ev.previousMapId, server_pkt::PlayerLeftMap{ev.character.id, ev.previousMapId});
                    lastEntityTile_.erase("p:" + ev.character.id);
                    lastPlayerSent_.erase(ev.character.id);
                    if (auto sit = sessionByCharacterId_.find(ev.character.id); sit != sessionByCharacterId_.end() && sit->second) {
                        sendFullMapSnapshotTo(sit->second, ev.currentMapId);
                    }
                    viewerAreas_[ev.character.id] = {ev.currentMapId, ev.character.position.tileX, ev.character.position.tileY};
                    visiblePlayers_.erase(ev.character.id);
                }
                sendQuestGuides(ev.character, changedMap);
                if (!isSuperseded) broadcastPlayerUpdate(ev.character);
                syncViewerArea(ev.character);
                syncLosEntitiesForViewer(ev.character);
            } else if constexpr (std::is_same_v<T, sim::ev::ScheduleTriggered>) {
                // Handled by scheduler's ChatEmitted announcement.
            } else if constexpr (std::is_same_v<T, sim::ev::MapRuntimeReset>) {
                for (const auto& [id, p] : sim_->players) {
                    if (p.position.mapId == ev.mapId) {
                        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
                            sendFullMapSnapshotTo(sit->second, ev.mapId);
                        }
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::TilesChanged>) {
                broadcastTileChanges(ev.mapId, ev.changes);
            } else if constexpr (std::is_same_v<T, sim::ev::WorldObjectsChanged>) {
                broadcastWorldObjects(ev.mapId, server_pkt::WorldObjectsUpdated{ev.mapId, ev.upserted, ev.removedIds});
            } else if constexpr (std::is_same_v<T, sim::ev::BossTelegraph>) {
                broadcastNear(ev.mapId, ev.centerX, ev.centerY,
                    server_pkt::BossTelegraph{ev.mapId, ev.centerX, ev.centerY, ev.radius, ev.windUpTicks, ev.label},
                    ev.centerX, ev.centerY);
            } else if constexpr (std::is_same_v<T, sim::ev::NpcUpdated>) {
                broadcastNpcUpdate(ev.npc);
            } else if constexpr (std::is_same_v<T, sim::ev::GroundItemsChanged>) {
                broadcastToMap(ev.mapId, server_pkt::GroundItemsUpdated{ev.mapId, ev.items});
            } else if constexpr (std::is_same_v<T, sim::ev::OrbsChanged>) {
                broadcastToMap(ev.mapId, server_pkt::HealthOrbsUpdated{ev.mapId, ev.orbs});
            } else if constexpr (std::is_same_v<T, sim::ev::ProjectilesChanged>) {
                auto pit = lastProjectilesSent_.find(ev.mapId);
                if (pit == lastProjectilesSent_.end()) {
                    lastProjectilesSent_[ev.mapId] = ev.projectiles;
                    broadcastToMap(ev.mapId, server_pkt::ProjectilesUpdated{ev.mapId, ev.projectiles});
                } else {
                    std::map<std::string, const entity::MapProjectile*> prevById;
                    for (const auto& pr : pit->second) prevById[pr.projectileId] = &pr;
                    std::set<std::string> nowIds;
                    std::vector<entity::MapProjectile> upserted;
                    for (const auto& b : ev.projectiles) {
                        nowIds.insert(b.projectileId);
                        auto it = prevById.find(b.projectileId);
                        if (it == prevById.end() || (!(*it->second == b) && !freeFlightAdvanced(*it->second, b))) {
                            upserted.push_back(b);
                        }
                    }
                    std::vector<std::string> removed;
                    for (const auto& pr : pit->second) {
                        if (!nowIds.contains(pr.projectileId)) removed.push_back(pr.projectileId);
                    }
                    if (!removed.empty() || !upserted.empty()) {
                        pit->second = ev.projectiles;
                        broadcastToMap(ev.mapId, server_pkt::ProjectilesDelta{ev.mapId, std::move(upserted), std::move(removed)});
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ResourceNodeChanged>) {
                broadcastNear(ev.resource.mapId, ev.resource.tileX, ev.resource.tileY,
                    server_pkt::ResourceNodeUpdated{ev.resource}, ev.resource.tileX, ev.resource.tileY);
            } else if constexpr (std::is_same_v<T, sim::ev::FloatingTextEmitted>) {
                const server_pkt::FloatingText pkt{
                    ev.mapId, ev.tileX, ev.tileY, ev.text, parseFloatCategory(ev.category), ev.colorHex
                };
                if (ev.targetCharacterId.has_value() && !ev.targetCharacterId->empty()) {
                    if (auto sit = sessionByCharacterId_.find(*ev.targetCharacterId); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(pkt);
                    }
                } else {
                    broadcastNear(ev.mapId, ev.tileX, ev.tileY, pkt, ev.tileX, ev.tileY);
                    crossBorderSend(ev.mapId, ev.tileX, ev.tileY, pkt);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::MomentumChanged>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::Momentum{ev.momentum, ev.empoweredTicks});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SkillEffect>) {
                const server_pkt::SkillEffect fx{
                    ev.mapId, ev.effect, ev.fromX, ev.fromY, ev.toX, ev.toY,
                    ev.radius, ev.delayTicks, ev.spanTicks, ev.sourceId
                };
                broadcastNear(ev.mapId, ev.tileX, ev.tileY, fx, ev.tileX, ev.tileY);
                crossBorderSend(ev.mapId, ev.tileX, ev.tileY, fx);
            } else if constexpr (std::is_same_v<T, sim::ev::AnimationTriggered>) {
                broadcastNear(ev.mapId, ev.tileX, ev.tileY,
                    server_pkt::TriggerAnimation{ev.mapId, ev.tileX, ev.tileY, ev.animationId, ev.soundId, ev.casterEntityId, ev.spellId},
                    ev.tileX, ev.tileY);
            } else if constexpr (std::is_same_v<T, sim::ev::SoundPlayed>) {
                const server_pkt::PlaySound pkt{ev.soundId};
                if (!ev.characterId.empty()) {
                    if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) sit->second->send(pkt);
                } else if (ev.mapId > 0) broadcastToMap(ev.mapId, pkt);
            } else if constexpr (std::is_same_v<T, sim::ev::MusicChanged>) {
                const server_pkt::PlayMusic pkt{ev.trackId, ev.fadeMs, ev.restoreDefault};
                if (!ev.characterId.empty()) {
                    if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) sit->second->send(pkt);
                } else if (ev.mapId > 0) broadcastToMap(ev.mapId, pkt);
            } else if constexpr (std::is_same_v<T, sim::ev::AmbientChanged>) {
                const server_pkt::PlayAmbient pkt{ev.trackId, ev.fadeMs, ev.restoreDefault};
                if (!ev.characterId.empty()) {
                    if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) sit->second->send(pkt);
                } else if (ev.mapId > 0) broadcastToMap(ev.mapId, pkt);
            } else if constexpr (std::is_same_v<T, sim::ev::PictureShown>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::ShowPicture{ev.pictureId, ev.title, ev.durationTicks});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ScriptWindowOpened>) {
                openScriptWindow(ev.characterId, ev.window);
            } else if constexpr (std::is_same_v<T, sim::ev::ScriptWindowClosed>) {
                const std::string id = std::string(CoordinatorConstants::kScriptWindowPrefix) + ev.name;
                if (closePluginWindow(ev.characterId, id)) {
                    if (auto it = scriptWindowHooks_.find(ev.characterId); it != scriptWindowHooks_.end()) it->second.erase(id);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ChatEmitted>) {
                const ChatChannel ch = parseChatChannel(ev.channel);
                server_pkt::ChatBroadcast pkt;
                pkt.channel = ch;
                pkt.senderEntityId = ev.senderId;
                pkt.senderName = ev.senderName;
                pkt.message = ev.message;
                pkt.showOverheadBubble = ev.showOverheadBubble;
                pkt.colorHex = ev.colorHex;
                pkt.notice = parseNoticeKind(ev.notice);
                if (ev.targetCharacterId.has_value()) {
                    if (auto sit = sessionByCharacterId_.find(*ev.targetCharacterId); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(pkt);
                    }
                } else if (ev.mapId <= 0) {
                    broadcastToAll(pkt);
                } else {
                    broadcastToMap(ev.mapId, pkt);
                    if (ch == ChatChannel::MAP) {
                        if (auto pit = sim_->players.find(ev.senderId); pit != sim_->players.end() && pit->second.position.mapId == ev.mapId) {
                            crossBorderSend(ev.mapId, pit->second.position.tileX, pit->second.position.tileY, pkt);
                        }
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::GuildBankChanged>) {
                if (auto git = sim_->guilds.find(ev.guildId); git != sim_->guilds.end()) {
                    dataStore_.social.guilds->save(git->second.id, git->second);
                    for (const auto& [mid, _] : git->second.memberRanks.entries) {
                        if (auto sit = sessionByCharacterId_.find(mid); sit != sessionByCharacterId_.end() && sit->second) {
                            sit->second->send(server_pkt::GuildUpdated{git->second});
                        }
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::OpenUiRequested>) {
                const ServerUiWindowType winType = parseUiWindowType(ev.windowType);
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::OpenUiWindow{
                        winType, ev.shopId, ev.stationType, ev.eventId, ev.speakerName, ev.dialogueText, ev.choiceLabels
                    });
                }
                if (winType == ServerUiWindowType::DIALOGUE && ev.choiceLabels.empty()) {
                    auto pdit = sim_->pendingDialogues.find(ev.characterId);
                    if (pdit != sim_->pendingDialogues.end() && pdit->second.eventId == ev.eventId) {
                        bool waits = false;
                        if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                            auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
                            waits = (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kDialogueFlow)));
                        }
                        if (!waits) dispatchEvents(runInput(replay::input::SelectDialogueChoice{ev.characterId, ev.eventId, -1}));
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::TextInputRequested>) {
                auto sit = sessionByCharacterId_.find(ev.characterId);
                bool waits = false;
                if (sit != sessionByCharacterId_.end() && sit->second) {
                    auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
                    waits = (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kDialogueFlow)));
                }
                if (waits) {
                    sit->second->send(server_pkt::TextInputPrompt{ev.eventId, ev.prompt, ev.isNumeric, ev.defaultValue, ev.maxLength});
                } else {
                    dispatchEvents(runInput(replay::input::SubmitTextInput{ev.characterId, ev.eventId, ev.defaultValue, false}));
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ShopBuybackChanged>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::ShopBuyback{ev.shopId, ev.entries});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::TradeUpdated>) {
                for (const auto& pid : ev.participantIds) {
                    if (auto sit = sessionByCharacterId_.find(pid); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(server_pkt::TradeUpdated{ev.session});
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::StallViewed>) {
                if (auto sit = sessionByCharacterId_.find(ev.viewerId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::StallViewed{ev.view});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::PartyUpdated>) {
                for (const auto& pid : ev.memberIds) {
                    if (auto sit = sessionByCharacterId_.find(pid); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(server_pkt::PartyUpdated{ev.party});
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::GuildWarResult>) {
                for (const auto& g : ev.guilds) { saveGuild(g); pushGuild(g); }
            } else if constexpr (std::is_same_v<T, sim::ev::GuildUpdated>) {
                for (const auto& pid : ev.memberIds) {
                    if (auto sit = sessionByCharacterId_.find(pid); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(server_pkt::GuildUpdated{ev.guild});
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::PlayerModerated>) {
                if (auto sit = sessionByCharacterId_.find(ev.targetCharacterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->close(ev.reason);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::MapHotSwapped>) {
                broadcastToAll(server_pkt::MapDefinitionUpdated{ev.map});
                for (auto& [_, revs] : mapRevisionsSent_) revs[ev.map.id] = ev.map.revision;
                for (const auto& [id, p] : sim_->players) {
                    if (p.position.mapId == ev.map.id) {
                        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
                            sendFullMapSnapshotTo(sit->second, ev.map.id);
                        }
                    }
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ScriptMailRequested>) {
                postScriptMail(ev);
            } else if constexpr (std::is_same_v<T, sim::ev::CustomHookRequested>) {
                if (auto pit = sim_->players.find(ev.characterId); pit != sim_->players.end()) {
                    hookRegistry_->dispatchCustomHook(pit->second, ev.hookId, ev.payload, *sim_);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ItemUsed>) {
                if (auto pit = sim_->players.find(ev.characterId); pit != sim_->players.end()) {
                    hookRegistry_->dispatchItemUsed(pit->second, ev.itemId, *sim_);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SpellCast>) {
                if (auto pit = sim_->players.find(ev.characterId); pit != sim_->players.end()) {
                    hookRegistry_->dispatchSpellCast(pit->second, ev.spellId, *sim_);
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SpellCooldownStarted>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::SpellCooldown{ev.spellId, ev.durationTicks});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ActionSkillCooldownStarted>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::ActionSkillCooldown{ev.skillId, ev.durationTicks});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::OfflineTrainingCompleted>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(TrainingPacketHandlers::toPacket(ev));
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SpellCastStarted> || std::is_same_v<T, sim::ev::SpellCastInterrupted> ||
                                 std::is_same_v<T, sim::ev::InstanceClosed> || std::is_same_v<T, sim::ev::RunEnded>) {
                // Already reflected via CharacterUpdated / ChatEmitted.
            } else if constexpr (std::is_same_v<T, sim::ev::NpcKilled>) {
                const entity::CharacterState* killer = nullptr;
                if (ev.killerCharacterId.has_value()) {
                    if (auto pit = sim_->players.find(*ev.killerCharacterId); pit != sim_->players.end()) killer = &pit->second;
                }
                hookRegistry_->dispatchNpcKilled(ev.npcInstanceId, ev.npcId, ev.mapId, killer, *sim_);
            } else if constexpr (std::is_same_v<T, sim::ev::PlayerDied>) {
                if (auto pit = sim_->players.find(ev.characterId); pit != sim_->players.end()) {
                    hookRegistry_->dispatchPlayerDeath(pit->second, *sim_);
                }
                tips_.onDeath(ev.characterId);
            } else if constexpr (std::is_same_v<T, sim::ev::ContentCatalogHotSwapped>) {
                broadcastToAll(server_pkt::ContentCatalogUpdated{buildCatalogDto(), ev.summary});
            } else if constexpr (std::is_same_v<T, sim::ev::CharacterPermadeath>) {
                std::optional<entity::CharacterState> fallen;
                if (auto pit = sim_->players.find(ev.characterId); pit != sim_->players.end()) {
                    fallen = std::move(pit->second);
                    sim_->players.erase(pit);
                }
                ClientSession* session = nullptr;
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end()) {
                    session = sit->second;
                    sessionByCharacterId_.erase(sit);
                    if (session) session->setCharacterId(std::nullopt);
                }
                if (ev.mode == game::PermadeathMode::DELETE) {
                    persistenceWriter_.invalidateCharacter(ev.characterId);
                    dataStore_.inTransaction([&]() {
                        dataStore_.characters.remove(ev.characterId);
                        dataStore_.social.exploration->deleteById(ev.characterId);
                        if (fallen.has_value()) {
                            if (auto acc = dataStore_.accounts.findById(fallen->accountId); acc.has_value()) {
                                auto& ids = acc->characterIds;
                                ids.erase(std::remove(ids.begin(), ids.end(), ev.characterId), ids.end());
                                dataStore_.accounts.save(*acc);
                            }
                        }
                    });
                } else if (fallen.has_value()) {
                    persistenceWriter_.saveCharacterNow(*fallen);
                }
                if (session) {
                    const std::string reason = (ev.mode == game::PermadeathMode::DELETE)
                        ? (ev.characterName + " has fallen permanently and been erased.")
                        : (ev.characterName + " has fallen permanently and entered the Hall of the Fallen.");
                    session->send(server_pkt::SessionEnded{reason, false});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SpectateChanged>) {
                if (!ev.targetId.has_value()) spectating_.erase(ev.viewerId);
                else spectating_[ev.viewerId] = *ev.targetId;
                if (auto sit = sessionByCharacterId_.find(ev.viewerId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::SpectateTarget{ev.targetId});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::ScreenEffectTriggered>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::ScreenEffect{ev.kind, ev.colorHex, ev.alpha, ev.durationTicks, ev.intensity, ev.hold});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::CameraCommandIssued>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::CameraCommand{ev.mode, ev.tileX, ev.tileY, ev.targetEntityId, ev.zoom, ev.durationTicks, ev.rail});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::TurnStateChanged>) {
                if (ev.state.has_value()) {
                    broadcastToMap(ev.mapId, server_pkt::TurnStateUpdate{
                        ev.mapId, true, ev.state->round, ev.state->phase, ev.state->activeParticipantId, ev.state->ticksRemaining
                    });
                } else {
                    broadcastToMap(ev.mapId, server_pkt::TurnStateUpdate{ev.mapId, false, 1, "", "", 0});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::TileHighlightsChanged>) {
                if (auto sit = sessionByCharacterId_.find(ev.characterId); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::TileHighlights{ev.mapId, ev.group, ev.tiles});
                }
            } else if constexpr (std::is_same_v<T, sim::ev::SwarmSnapshotChanged>) {
                server_pkt::SwarmSnapshotPacket swp;
                swp.mapId = ev.mapId;
                swp.entities.reserve(ev.entities.size());
                for (const auto& e : ev.entities) {
                    swp.entities.push_back(server_pkt::SwarmEntityDto{
                        e.id, e.kind, e.spriteId, e.x, e.y, e.hp, e.maxHp, e.radiusTiles
                    });
                }
                broadcastToMap(ev.mapId, swp);
            }
        }, events[i]);
    }
}

} // namespace morgana::server
