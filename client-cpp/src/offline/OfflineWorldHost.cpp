#include "offline/OfflineWorldHost.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/item/PaperdollComposition.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/script/ScriptRuntime.hpp"
#include "morgana/domain/sim/RandomSource.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/ServerPackets.hpp"
#include "morgana/script/LuaScriptRuntime.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <variant>

namespace morgana::offline {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;

std::string readTextFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Cannot open file: " + path.string());
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::vector<std::filesystem::path> sortedFilesWithExt(
    const std::filesystem::path& dir,
    std::string_view ext,
    bool recursive
) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return out;
    if (recursive) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ext) {
                out.push_back(entry.path());
            }
        }
    } else {
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ext) {
                out.push_back(entry.path());
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

template <typename T, typename Fn>
void loadJsonDir(const std::filesystem::path& dir, Fn&& insert) {
    for (const auto& file : sortedFilesWithExt(dir, ".json", false)) {
        const auto doc = nlohmann::json::parse(readTextFile(file));
        insert(schema::fromJson<T>(doc));
    }
}

FloatingTextCategory parseFloatCategory(std::string_view s) noexcept {
    if (s == "CRIT_DAMAGE") return FloatingTextCategory::CRIT_DAMAGE;
    if (s == "HEAL") return FloatingTextCategory::HEAL;
    if (s == "MISS_DODGE") return FloatingTextCategory::MISS_DODGE;
    if (s == "STATUS") return FloatingTextCategory::STATUS;
    if (s == "XP_GAIN") return FloatingTextCategory::XP_GAIN;
    if (s == "LEVEL_UP") return FloatingTextCategory::LEVEL_UP;
    if (s == "RESOURCE") return FloatingTextCategory::RESOURCE;
    return FloatingTextCategory::DAMAGE;
}

ChatChannel parseChatChannel(std::string_view s) noexcept {
    if (s == "MAP") return ChatChannel::MAP;
    if (s == "GLOBAL") return ChatChannel::GLOBAL;
    if (s == "PARTY") return ChatChannel::PARTY;
    if (s == "GUILD") return ChatChannel::GUILD;
    if (s == "WHISPER") return ChatChannel::WHISPER;
    if (s == "EMOTE") return ChatChannel::EMOTE;
    if (s == "BROADCAST") return ChatChannel::BROADCAST;
    return ChatChannel::SYSTEM;
}

std::optional<NoticeKind> parseNoticeKind(const std::optional<std::string>& s) noexcept {
    if (!s.has_value()) return std::nullopt;
    if (*s == "INFO") return NoticeKind::INFO;
    if (*s == "GOOD") return NoticeKind::GOOD;
    if (*s == "WARNING") return NoticeKind::WARNING;
    if (*s == "LEVEL") return NoticeKind::LEVEL;
    return std::nullopt;
}

ServerUiWindowType parseUiWindowType(std::string_view s) noexcept {
    if (s == "SHOP") return ServerUiWindowType::SHOP;
    if (s == "BANK") return ServerUiWindowType::BANK;
    if (s == "GUILD_BANK") return ServerUiWindowType::GUILD_BANK;
    if (s == "CRAFTING") return ServerUiWindowType::CRAFTING;
    if (s == "F1_ADMIN_PANEL") return ServerUiWindowType::F1_ADMIN_PANEL;
    return ServerUiWindowType::DIALOGUE;
}

PublicPlayerSnapshot toPublicSnapshot(const sim::WorldSimulation& sim, const entity::CharacterState& player) {
    PublicPlayerSnapshot snap;
    snap.characterId = player.id;
    snap.name = player.name;
    snap.level = player.level;
    snap.spriteId = player.spriteId;
    snap.accessRank = access::accessRank(player.accessLevel);
    snap.nameplateColorHex = std::string(access::accessNameplateColorHex(player.accessLevel));
    snap.isRoguePk = player.isRoguePk;
    snap.isGhost = player.isGhost;
    snap.isAfkTraining = player.trainingState.afkActive;
    snap.pkPoints = player.pkPoints;
    snap.vitals = player.vitals;
    snap.position = player.position;
    const auto& sprites = sim.game.definition().sprites;
    const bool bakedGear = sprites.has_value() && sprites->hasBakedGear(player.spriteId);
    if (!bakedGear) {
        snap.paperdollSpriteIds = player.equipment.paperdollLayers(sim.items);
    }
    if (sprites.has_value() && sprites->paperdollingV2) {
        const auto emptyEq = item::EquipmentLoadout{};
        const auto& eq = bakedGear ? emptyEq : player.equipment;
        const std::optional<std::string> topRarity = sim.game.definition().loot.has_value()
            ? sim.game.definition().loot->topRarityId()
            : std::nullopt;
        snap.paperdollLayers = item::resolveCharacterLayers(
            player.paperdollBaseLayers, eq, sim.items, player.position.direction, player.classId, topRarity
        );
    }
    snap.castingSpellId = player.castingSpellId;
    snap.castFinishTick = player.castFinishTick;
    snap.castTotalTicks = player.castTotalTicks;
    snap.castRemainingTicks = player.isCasting()
        ? static_cast<int>(std::max<int64_t>(0, player.castFinishTick - sim.currentTick))
        : 0;
    return snap;
}

WorldContentCatalogDto buildCatalogDto(const sim::WorldSimulation& sim) {
    WorldContentCatalogDto dto;
    for (const auto& [_, v] : sim.classes) dto.classes.push_back(v);
    for (const auto& [_, v] : sim.items) dto.items.push_back(v);
    for (const auto& [_, v] : sim.npcs) dto.npcs.push_back(v);
    for (const auto& [_, v] : sim.spells) dto.spells.push_back(v);
    for (const auto& [_, v] : sim.shops) dto.shops.push_back(v);
    for (const auto& [_, v] : sim.resources) dto.resources.push_back(v);
    for (const auto& [_, v] : sim.recipes) dto.recipes.push_back(v);
    for (const auto& [_, v] : sim.quests) dto.quests.push_back(v);
    for (const auto& [_, v] : sim.events) dto.events.push_back(v);
    for (const auto& [_, v] : sim.commonEvents) dto.commonEvents.push_back(v);
    for (const auto& [_, v] : sim.animations) dto.animations.push_back(v);
    for (const auto& [_, v] : sim.actionSkills) dto.actionSkills.push_back(v);
    for (const auto& [_, v] : sim.weaponSets) dto.weaponSets.push_back(v);
    for (const auto& [_, v] : sim.tilesets) dto.tilesets.push_back(v);
    for (const auto& [_, m] : sim.contentMaps()) {
        dto.maps.push_back(MapSummary{m.id, m.name, m.width, m.height, m.revision});
    }
    return dto;
}

} // namespace

struct OfflineWorldHost::Impl {
    std::unique_ptr<sim::WorldSimulation> sim;
    std::string charId;
    std::vector<std::string> outbox;

    void enqueue(const ServerPacket& pkt) {
        outbox.push_back(PacketCodec::encodeServerJson(pkt));
    }

    void enqueueCharacterSync(const entity::CharacterState& ch, int ackMoveSeq = 0) {
        server_pkt::CharacterSync sync;
        sync.character = ch;
        sync.ackMoveSeq = ackMoveSeq;
        sync.xpToNext = sim->game.xpToNext(ch);
        enqueue(sync);
    }

    void enqueueMapSnapshot(int mapId) {
        auto mit = sim->maps.find(mapId);
        if (mit == sim->maps.end()) return;
        const auto& map = mit->second;

        server_pkt::MapStateSnapshot snap;
        snap.activeMap = map;
        snap.mapRefs.push_back(MapRef{map.id, map.revision});

        if (sim->layout.isPlaced(mapId)) {
            const int margin = sim->game.definition().worldLayout.has_value()
                ? sim->game.definition().worldLayout->neighborMarginTiles
                : map::WorldLayoutDefinition::kDefaultMargin;
            for (const auto& [other, offset] : sim->layout.around(mapId, margin)) {
                snap.neighborMaps[other->id] = *other;
                snap.neighborOffsets[other->id] = offset;
                snap.mapRefs.push_back(MapRef{other->id, other->revision});
            }
        } else {
            for (int nId : {map.neighbors.northMapId, map.neighbors.southMapId, map.neighbors.eastMapId, map.neighbors.westMapId}) {
                if (nId <= 0) continue;
                if (auto nit = sim->maps.find(nId); nit != sim->maps.end()) {
                    snap.neighborMaps[nId] = nit->second;
                    snap.mapRefs.push_back(MapRef{nId, nit->second.revision});
                }
            }
        }

        for (const auto& [_, p] : sim->players) {
            if (p.position.mapId == mapId) {
                snap.players.push_back(toPublicSnapshot(*sim, p));
            }
        }
        if (auto nit = sim->mapNpcs.find(mapId); nit != sim->mapNpcs.end()) {
            snap.npcs = nit->second;
        }
        if (auto git = sim->mapGroundItems.find(mapId); git != sim->mapGroundItems.end()) {
            snap.groundItems = git->second;
        }
        if (auto prit = sim->mapProjectiles.find(mapId); prit != sim->mapProjectiles.end()) {
            snap.projectiles = prit->second;
        }
        if (auto rit = sim->mapResources.find(mapId); rit != sim->mapResources.end()) {
            for (const auto& [_, r] : rit->second) snap.resources.push_back(r);
        }
        auto objs = sim->worldObjectsOn(mapId);
        std::sort(objs.begin(), objs.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
        snap.worldObjects = std::move(objs);
        snap.serverTick = sim->effectiveWorldTick();
        enqueue(snap);
    }

    int currentMapId() const {
        if (!sim) return 0;
        auto it = sim->players.find(charId);
        return it != sim->players.end() ? it->second.position.mapId : 0;
    }

    void emitEvents(const std::vector<sim::WorldSimulationEvent>& events) {
        const int activeMapId = currentMapId();
        for (const auto& ev : events) {
            if (const auto* cu = std::get_if<sim::ev::CharacterUpdated>(&ev)) {
                if (cu->character.id == charId) {
                    enqueueCharacterSync(cu->character);
                } else if (cu->character.position.mapId == activeMapId) {
                    enqueue(server_pkt::PlayerUpdated{toPublicSnapshot(*sim, cu->character)});
                }
            } else if (const auto* pm = std::get_if<sim::ev::PlayerMoved>(&ev)) {
                if (pm->character.id == charId) {
                    if (pm->previousMapId != pm->currentMapId) {
                        enqueueMapSnapshot(pm->currentMapId);
                    } else {
                        enqueue(server_pkt::PlayerMoved{pm->character.id, pm->character.position, pm->currentMapId});
                    }
                    enqueueCharacterSync(pm->character);
                } else if (pm->currentMapId == activeMapId) {
                    enqueue(server_pkt::PlayerMoved{pm->character.id, pm->character.position, pm->currentMapId});
                }
            } else if (const auto* nu = std::get_if<sim::ev::NpcUpdated>(&ev)) {
                if (nu->npc.mapId == activeMapId) enqueue(server_pkt::NpcUpdated{nu->npc});
            } else if (const auto* tc = std::get_if<sim::ev::TilesChanged>(&ev)) {
                if (tc->mapId == activeMapId && !tc->changes.empty()) {
                    enqueue(server_pkt::MapTilesChanged{tc->mapId, tc->changes});
                }
            } else if (const auto* gi = std::get_if<sim::ev::GroundItemsChanged>(&ev)) {
                if (gi->mapId == activeMapId) enqueue(server_pkt::GroundItemsUpdated{gi->mapId, gi->items});
            } else if (const auto* pr = std::get_if<sim::ev::ProjectilesChanged>(&ev)) {
                if (pr->mapId == activeMapId) enqueue(server_pkt::ProjectilesUpdated{pr->mapId, pr->projectiles});
            } else if (const auto* rn = std::get_if<sim::ev::ResourceNodeChanged>(&ev)) {
                if (rn->resource.mapId == activeMapId) enqueue(server_pkt::ResourceNodeUpdated{rn->resource});
            } else if (const auto* ft = std::get_if<sim::ev::FloatingTextEmitted>(&ev)) {
                if ((!ft->targetCharacterId.has_value() && ft->mapId == activeMapId) || ft->targetCharacterId == charId) {
                    enqueue(server_pkt::FloatingText{
                        ft->mapId, ft->tileX, ft->tileY, ft->text, parseFloatCategory(ft->category), ft->colorHex
                    });
                }
            } else if (const auto* ch = std::get_if<sim::ev::ChatEmitted>(&ev)) {
                if (!ch->targetCharacterId.has_value() || *ch->targetCharacterId == charId) {
                    enqueue(server_pkt::ChatBroadcast{
                        parseChatChannel(ch->channel),
                        ch->senderId,
                        ch->senderName,
                        ch->message,
                        ch->showOverheadBubble,
                        ch->colorHex,
                        chat::ChatStyle::NORMAL,
                        parseNoticeKind(ch->notice)
                    });
                }
            } else if (const auto* wo = std::get_if<sim::ev::WorldObjectsChanged>(&ev)) {
                if (wo->mapId == activeMapId) {
                    enqueue(server_pkt::WorldObjectsUpdated{wo->mapId, wo->upserted, wo->removedIds});
                }
            } else if (const auto* ui = std::get_if<sim::ev::OpenUiRequested>(&ev)) {
                if (ui->characterId == charId) {
                    enqueue(server_pkt::OpenUiWindow{
                        parseUiWindowType(ui->windowType),
                        ui->shopId,
                        ui->stationType,
                        ui->eventId,
                        ui->speakerName,
                        ui->dialogueText,
                        ui->choiceLabels
                    });
                }
            } else if (const auto* sn = std::get_if<sim::ev::SoundPlayed>(&ev)) {
                if (sn->characterId == charId || (sn->characterId.empty() && sn->mapId == activeMapId)) {
                    enqueue(server_pkt::PlaySound{sn->soundId});
                }
            } else if (const auto* mu = std::get_if<sim::ev::MusicChanged>(&ev)) {
                if (mu->characterId == charId || (mu->characterId.empty() && mu->mapId == activeMapId)) {
                    enqueue(server_pkt::PlayMusic{mu->trackId, mu->fadeMs, mu->restoreDefault});
                }
            } else if (const auto* am = std::get_if<sim::ev::AmbientChanged>(&ev)) {
                if (am->characterId == charId || (am->characterId.empty() && am->mapId == activeMapId)) {
                    enqueue(server_pkt::PlayAmbient{am->trackId, am->fadeMs, am->restoreDefault});
                }
            } else if (const auto* an = std::get_if<sim::ev::AnimationTriggered>(&ev)) {
                if (an->mapId == activeMapId) {
                    enqueue(server_pkt::TriggerAnimation{
                        an->mapId, an->tileX, an->tileY, an->animationId, an->soundId, an->casterEntityId, an->spellId
                    });
                }
            } else if (const auto* fx = std::get_if<sim::ev::SkillEffect>(&ev)) {
                if (fx->mapId == activeMapId) {
                    enqueue(server_pkt::SkillEffect{
                        fx->mapId, fx->effect, fx->fromX, fx->fromY, fx->toX, fx->toY,
                        fx->radius, fx->delayTicks, fx->spanTicks, fx->sourceId
                    });
                }
            } else if (const auto* mo = std::get_if<sim::ev::MomentumChanged>(&ev)) {
                if (mo->characterId == charId) enqueue(server_pkt::Momentum{mo->momentum, mo->empoweredTicks});
            } else if (const auto* ob = std::get_if<sim::ev::OrbsChanged>(&ev)) {
                if (ob->mapId == activeMapId) enqueue(server_pkt::HealthOrbsUpdated{ob->mapId, ob->orbs});
            } else if (const auto* ti = std::get_if<sim::ev::TextInputRequested>(&ev)) {
                if (ti->characterId == charId) {
                    enqueue(server_pkt::TextInputPrompt{ti->eventId, ti->prompt, ti->isNumeric, ti->defaultValue, ti->maxLength});
                }
            } else if (const auto* sc = std::get_if<sim::ev::SpellCooldownStarted>(&ev)) {
                if (sc->characterId == charId) enqueue(server_pkt::SpellCooldown{sc->spellId, sc->durationTicks});
            } else if (const auto* ac = std::get_if<sim::ev::ActionSkillCooldownStarted>(&ev)) {
                if (ac->characterId == charId) enqueue(server_pkt::ActionSkillCooldown{ac->skillId, ac->durationTicks});
            } else if (const auto* ts = std::get_if<sim::ev::TurnStateChanged>(&ev)) {
                if (ts->mapId == activeMapId) {
                    if (ts->state.has_value()) {
                        enqueue(server_pkt::TurnStateUpdate{
                            ts->mapId, true, ts->state->round, ts->state->phase,
                            ts->state->activeParticipantId, ts->state->ticksRemaining
                        });
                    } else {
                        enqueue(server_pkt::TurnStateUpdate{ts->mapId, false, 1, "", "", 0});
                    }
                }
            } else if (const auto* th = std::get_if<sim::ev::TileHighlightsChanged>(&ev)) {
                if (th->characterId == charId) enqueue(server_pkt::TileHighlights{th->mapId, th->group, th->tiles});
            } else if (const auto* se = std::get_if<sim::ev::ScreenEffectTriggered>(&ev)) {
                if (se->characterId == charId || (se->characterId.empty() && se->mapId == activeMapId)) {
                    enqueue(server_pkt::ScreenEffect{se->kind, se->colorHex, se->alpha, se->durationTicks, se->intensity, se->hold});
                }
            } else if (const auto* cc = std::get_if<sim::ev::CameraCommandIssued>(&ev)) {
                if (cc->characterId == charId || (cc->characterId.empty() && cc->mapId == activeMapId)) {
                    enqueue(server_pkt::CameraCommand{
                        cc->mode, cc->tileX, cc->tileY, cc->targetEntityId, cc->zoom, cc->durationTicks, cc->rail
                    });
                }
            }
        }
    }

    entity::CharacterState buildHero(std::string_view playerName, int requestedClassId) const {
        entity::CharacterState hero;
        hero.id = "offline-hero-1";
        hero.accountId = "offline";
        hero.name = playerName.empty() ? "Hero" : std::string(playerName);
        hero.accessLevel = access::AccessLevel::OWNER;
        hero.level = 1;

        const content::ClassDefinition* cls = nullptr;
        if (requestedClassId > 0) {
            if (auto it = sim->classes.find(requestedClassId); it != sim->classes.end()) cls = &it->second;
        }
        if (!cls && !sim->classes.empty()) cls = &sim->classes.begin()->second;

        if (cls) {
            hero.classId = cls->id;
            hero.spriteId = cls->spriteIds.empty() ? 1 : cls->spriteIds.front();
            hero.attributes = cls->baseAttributes;
            hero.knownSpellIds = cls->startingSpellIds;
        }

        const auto& def = sim->game.definition();
        for (const auto& attr : def.attributes) {
            if (!hero.attributes.contains(attr.id)) hero.attributes[attr.id] = attr.base;
        }
        hero.inventory = item::Inventory(std::max(1, def.inventorySlots));
        for (const auto& vitalId : sim->game.vitalIds()) {
            const int maxVal = static_cast<int>(std::max<int64_t>(1, sim->game.vitalMax(vitalId, hero.level, hero.attributes)));
            hero.vitals[vitalId] = stats::VitalState{maxVal, maxVal};
        }

        int startMapId = cls ? cls->startMapId : 1;
        int startX = cls ? cls->startX : 1;
        int startY = cls ? cls->startY : 1;
        if (!sim->maps.contains(startMapId) && !sim->maps.empty()) {
            const auto& firstMap = sim->maps.begin()->second;
            startMapId = firstMap.id;
            startX = std::clamp(startX, 0, std::max(0, firstMap.width - 1));
            startY = std::clamp(startY, 0, std::max(0, firstMap.height - 1));
        }
        hero.position = spatial::WorldPosition::fromTile(startMapId, startX, startY, spatial::Direction::DOWN);
        hero.lastMoveTick = -1000;
        hero.lastAttackTick = -1000;
        return hero;
    }
};

OfflineWorldHost::OfflineWorldHost() : impl_(std::make_unique<Impl>()) {}
OfflineWorldHost::~OfflineWorldHost() = default;

OfflineLoadResult OfflineWorldHost::loadGameDir(
    const std::filesystem::path& gameDir,
    std::string_view playerName,
    int classId,
    int64_t seed
) {
    OfflineLoadResult res;
    try {
        game::GameDefinition gameDef = game::BlankGame::definition();
        const auto gameJsonPath = gameDir / "game.json";
        std::error_code ec;
        if (std::filesystem::is_regular_file(gameJsonPath, ec)) {
            gameDef = schema::fromJson<game::GameDefinition>(nlohmann::json::parse(readTextFile(gameJsonPath)));
        }
        auto compiled = game::CompiledGame::compile(gameDef);
        auto lua = std::make_unique<morgana::script::LuaScriptRuntime>();
        auto sim = std::make_unique<sim::WorldSimulation>(
            std::make_unique<sim::SeededRandomSource>(seed),
            std::move(compiled),
            std::move(lua)
        );

        const auto dataDir = gameDir / "data";
        loadJsonDir<map::MapDefinition>(dataDir / "maps", [&](const auto& m) { sim->registerMap(m); });
        loadJsonDir<content::ClassDefinition>(dataDir / "classes", [&](const auto& v) { sim->classes[v.id] = v; });
        loadJsonDir<item::ItemDefinition>(dataDir / "items", [&](const auto& v) { sim->items[v.id] = v; });
        loadJsonDir<content::NpcDefinition>(dataDir / "npcs", [&](const auto& v) { sim->npcs[v.id] = v; });
        loadJsonDir<content::SpellDefinition>(dataDir / "spells", [&](const auto& v) { sim->spells[v.id] = v; });
        loadJsonDir<content::ShopDefinition>(dataDir / "shops", [&](const auto& v) { sim->shops[v.id] = v; });
        loadJsonDir<content::ResourceDefinition>(dataDir / "resources", [&](const auto& v) { sim->resources[v.id] = v; });
        loadJsonDir<content::RecipeDefinition>(dataDir / "recipes", [&](const auto& v) { sim->recipes[v.id] = v; });
        loadJsonDir<event::QuestDefinition>(dataDir / "quests", [&](const auto& v) { sim->quests[v.id] = v; });
        loadJsonDir<event::EventDefinition>(dataDir / "events", [&](const auto& v) { sim->events[v.id] = v; });
        loadJsonDir<event::CommonEventDefinition>(dataDir / "common_events", [&](const auto& v) { sim->commonEvents[v.id] = v; });
        loadJsonDir<content::AnimationDefinition>(dataDir / "animations", [&](const auto& v) { sim->animations[v.id] = v; });
        loadJsonDir<content::ActionSkillDefinition>(dataDir / "action_skills", [&](const auto& v) { sim->actionSkills[v.id] = v; });
        loadJsonDir<content::WeaponSetDefinition>(dataDir / "weapon_sets", [&](const auto& v) { sim->weaponSets[v.id] = v; });
        loadJsonDir<map::TilesetDefinition>(dataDir / "tilesets", [&](const auto& v) { sim->tilesets[v.id] = v; });
        sim->relinkWorld();

        int loadedScripts = 0;
        const auto scriptsDir = gameDir / "scripts";
        if (sim->scripts && sim->delegates.makeScriptWorldView) {
            auto worldView = sim->delegates.makeScriptWorldView(*sim);
            for (const auto& file : sortedFilesWithExt(scriptsDir, ".lua", true)) {
                const std::string rel = file.lexically_relative(scriptsDir).generic_string();
                const auto compiledScript = sim->scripts->loadModule(rel, readTextFile(file), *worldView);
                if (const auto* err = std::get_if<domain::script::ScriptCompileError>(&compiledScript)) {
                    res.error = "Script '" + err->moduleId + "': " + err->message;
                    return res;
                }
                ++loadedScripts;
            }
        }

        impl_->sim = std::move(sim);
        impl_->outbox.clear();

        auto hero = impl_->buildHero(playerName, classId);
        impl_->charId = hero.id;
        auto spawnEvents = impl_->sim->spawnOrUpdatePlayer(hero);

        server_pkt::AuthResult auth;
        auth.success = true;
        auth.message = "Offline session started.";
        auth.character = impl_->sim->players.at(impl_->charId);
        auth.catalog = buildCatalogDto(*impl_->sim);
        auth.gameDefinition = impl_->sim->game.definition();
        auth.serverProtocolVersion = kProtocolVersion;
        auth.serverTick = impl_->sim->effectiveWorldTick();
        impl_->enqueue(auth);

        const int startMapId = auth.character->position.mapId;
        impl_->enqueueMapSnapshot(startMapId);
        impl_->enqueueCharacterSync(*auth.character);
        impl_->emitEvents(spawnEvents);

        res.ok = true;
        res.characterId = impl_->charId;
        res.startMapId = startMapId;
        res.loadedScripts = loadedScripts;
        return res;
    } catch (const std::exception& ex) {
        res.error = ex.what();
        return res;
    }
}

bool OfflineWorldHost::isLoaded() const noexcept {
    return impl_ && impl_->sim != nullptr;
}

int64_t OfflineWorldHost::currentTick() const noexcept {
    return isLoaded() ? impl_->sim->currentTick : 0;
}

int64_t OfflineWorldHost::effectiveWorldTick() const noexcept {
    return isLoaded() ? impl_->sim->effectiveWorldTick() : 0;
}

std::string OfflineWorldHost::characterId() const {
    return impl_ ? impl_->charId : std::string{};
}

std::string OfflineWorldHost::stateHash() const {
    return isLoaded() ? replay::StateHasher::hash(*impl_->sim) : std::string{};
}

bool OfflineWorldHost::scriptsHealthy() const noexcept {
    if (!isLoaded() || !impl_->sim->scripts) return true;
    return impl_->sim->scripts->probeHealth().healthy;
}

bool OfflineWorldHost::sendClientJson(std::string_view jsonPayload) {
    if (!isLoaded()) return false;
    ClientPacket pkt;
    try {
        pkt = PacketCodec::decodeClientJson(jsonPayload);
    } catch (const std::exception&) {
        return false;
    }
    auto& sim = *impl_->sim;
    const auto& cid = impl_->charId;

    if (const auto* p = std::get_if<client_pkt::Ping>(&pkt)) {
        const bool healthy = scriptsHealthy();
        server_pkt::Pong pong;
        pong.clientTimestampMs = p->clientTimestampMs;
        pong.serverTick = sim.effectiveWorldTick();
        pong.healthy = healthy;
        if (!healthy) pong.degradedSystems.push_back("scripts");
        impl_->enqueue(pong);
        return true;
    }
    if (std::holds_alternative<client_pkt::RequestMapResync>(pkt)) {
        impl_->enqueueMapSnapshot(impl_->currentMapId());
        return true;
    }
    if (const auto* m = std::get_if<client_pkt::MoveInput>(&pkt)) {
        auto evs = replay::applySimInput(sim, replay::input::Move{cid, m->direction, m->mode, m->deltaPixelsX, m->deltaPixelsY});
        impl_->emitEvents(evs);
        if (auto it = sim.players.find(cid); it != sim.players.end()) {
            impl_->enqueueCharacterSync(it->second, m->seq);
        }
        return true;
    }
    if (const auto* f = std::get_if<client_pkt::FaceDirection>(&pkt)) {
        if (auto it = sim.players.find(cid); it != sim.players.end()) {
            it->second.position.direction = f->direction;
            impl_->enqueueCharacterSync(it->second);
        }
        return true;
    }
    if (std::holds_alternative<client_pkt::Attack>(pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::Attack{cid}));
        return true;
    }
    if (std::holds_alternative<client_pkt::InteractFacing>(pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::InteractFacing{cid}));
        return true;
    }
    if (std::holds_alternative<client_pkt::PickupGroundItem>(pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::PickupGroundItem{cid}));
        return true;
    }
    if (const auto* cs = std::get_if<client_pkt::CastSpell>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::CastSpell{cid, cs->spellId, cs->targetEntityId, cs->targetTileX, cs->targetTileY}));
        return true;
    }
    if (const auto* us = std::get_if<client_pkt::UseInventorySlot>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::UseInventorySlot{cid, us->slotIndex}));
        return true;
    }
    if (const auto* dc = std::get_if<client_pkt::SelectDialogueChoice>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::SelectDialogueChoice{cid, dc->eventId, dc->choiceIndex}));
        return true;
    }
    if (const auto* ca = std::get_if<client_pkt::CustomAction>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::CustomAction{cid, ca->actionId, ca->params}));
        return true;
    }
    if (const auto* d = std::get_if<client_pkt::DropInventorySlot>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::DropInventorySlot{cid, d->slotIndex, d->amount}));
        return true;
    }
    if (std::holds_alternative<client_pkt::SortInventory>(pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::SortInventory{cid}));
        return true;
    }
    if (const auto* u = std::get_if<client_pkt::UnequipSlot>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::UnequipSlot{cid, u->slot}));
        return true;
    }
    if (const auto* a = std::get_if<client_pkt::AllocateStatPoint>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::AllocateStatPoint{cid, a->attributeId}));
        return true;
    }
    if (const auto* j = std::get_if<client_pkt::JumpTo>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::JumpTo{cid, j->targetX, j->targetY}));
        return true;
    }
    if (const auto* pk = std::get_if<client_pkt::SetPkMode>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::SetPkMode{cid, pk->mode}));
        return true;
    }
    if (const auto* uo = std::get_if<client_pkt::UnitOrder>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::UnitOrder{cid, uo->entityIds, uo->action, uo->tileX, uo->tileY, uo->targetEntityId}));
        return true;
    }
    if (const auto* sb = std::get_if<client_pkt::ShopBuy>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::ShopBuy{cid, sb->shopId, sb->entryIndex, sb->quantity}));
        return true;
    }
    if (const auto* ss = std::get_if<client_pkt::ShopSell>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::ShopSell{cid, ss->shopId, ss->inventorySlotIndex, ss->quantity, ss->slotIndices}));
        return true;
    }
    if (const auto* sbb = std::get_if<client_pkt::ShopBuyback>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::ShopBuyback{cid, sbb->shopId, sbb->entryIndex}));
        return true;
    }
    if (const auto* cr = std::get_if<client_pkt::CraftRecipe>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::CraftRecipe{cid, cr->recipeId}));
        return true;
    }
    if (const auto* mg = std::get_if<client_pkt::MergeGear>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::MergeGear{cid, mg->targetSlotIndex, mg->materialSlotIndex}));
        return true;
    }
    if (const auto* ti = std::get_if<client_pkt::SubmitTextInput>(&pkt)) {
        impl_->emitEvents(replay::applySimInput(sim, replay::input::SubmitTextInput{cid, ti->eventId, ti->value, ti->cancelled}));
        return true;
    }
    if (const auto* hb = std::get_if<client_pkt::SetHotbarSlot>(&pkt)) {
        if (auto it = sim.players.find(cid); it != sim.players.end() &&
            hb->hotbarIndex >= 0 && static_cast<size_t>(hb->hotbarIndex) < it->second.hotbar.size()) {
            auto& slot = it->second.hotbar[static_cast<size_t>(hb->hotbarIndex)];
            slot.type = hb->type;
            slot.targetId = hb->targetId;
            impl_->enqueueCharacterSync(it->second);
            return true;
        }
        return false;
    }
    if (const auto* sw = std::get_if<client_pkt::SwapInventorySlots>(&pkt)) {
        if (auto it = sim.players.find(cid); it != sim.players.end() &&
            sw->fromSlot >= 0 && sw->toSlot >= 0 &&
            static_cast<size_t>(sw->fromSlot) < it->second.inventory.slots.size() &&
            static_cast<size_t>(sw->toSlot) < it->second.inventory.slots.size()) {
            std::swap(it->second.inventory.slots[static_cast<size_t>(sw->fromSlot)],
                      it->second.inventory.slots[static_cast<size_t>(sw->toSlot)]);
            impl_->enqueueCharacterSync(it->second);
            return true;
        }
        return false;
    }
    if (const auto* ch = std::get_if<client_pkt::SendChat>(&pkt)) {
        if (!ch->message.empty() && ch->message.front() == '/') {
            impl_->emitEvents(replay::applySimInput(sim, replay::input::AdminCommand{cid, ch->message}));
        } else {
            auto it = sim.players.find(cid);
            const std::string senderName = it != sim.players.end() ? it->second.name : "Hero";
            impl_->enqueue(server_pkt::ChatBroadcast{
                ch->channel, cid, senderName, ch->message, true, std::string(chatChannelColorHex(ch->channel))
            });
        }
        return true;
    }
    return false;
}

void OfflineWorldHost::step(int deltaMs) {
    if (!isLoaded()) return;
    impl_->emitEvents(impl_->sim->stepTick(deltaMs));
}

std::vector<std::string> OfflineWorldHost::drainServerJson() {
    if (!impl_) return {};
    std::vector<std::string> out;
    out.swap(impl_->outbox);
    return out;
}

} // namespace morgana::offline
