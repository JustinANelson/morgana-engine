#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/ScriptOps.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

std::string toLowerCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::vector<std::string> splitWhitespace(std::string_view s) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (i >= s.size()) break;
        const size_t start = i;
        while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        parts.emplace_back(s.substr(start, i - start));
    }
    return parts;
}

std::optional<int> parseStrictInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s.size() == 1) return std::nullopt; i = 1; }
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(INT_MAX) + 1) return std::nullopt;
    }
    if (s[0] == '-') val = -val;
    if (val < INT_MIN || val > INT_MAX) return std::nullopt;
    return static_cast<int>(val);
}

entity::CharacterState* findOnlineByName(WorldSimulation& sim, std::string_view name) {
    for (auto& [_, p] : sim.players) {
        if (equalsIgnoreCase(p.name, name)) return &p;
    }
    return nullptr;
}

bool hasPerm(const WorldSimulation& sim, std::string_view editorId, access::PermissionFlag flag) {
    auto it = sim.players.find(std::string(editorId));
    return it != sim.players.end() && access::hasPermission(it->second.accessLevel, flag);
}

} // namespace

std::vector<WorldSimulationEvent> executeAdminSlashCommandImpl(
    WorldSimulation& sim, std::string_view adminCharacterId, std::string_view rawCommandLine
) {
    const std::string adminId(adminCharacterId);
    auto ait = sim.players.find(adminId);
    if (ait == sim.players.end()) return {};
    const auto admin = ait->second;

    size_t start = 0;
    size_t end = rawCommandLine.size();
    while (start < end && std::isspace(static_cast<unsigned char>(rawCommandLine[start]))) ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(rawCommandLine[end - 1]))) --end;
    std::string_view trimmed = rawCommandLine.substr(start, end - start);
    if (!trimmed.empty() && trimmed.front() == '/') trimmed.remove_prefix(1);
    const auto parts = splitWhitespace(trimmed);
    if (parts.empty()) return {};
    const std::string cmd = toLowerCopy(parts[0]);
    std::vector<WorldSimulationEvent> out;

    if (sim.runChatCommand(admin, parts, out)) return out;

    if (cmd == "release") return releaseGhostImpl(sim, adminId);
    if (cmd == "revive") return selfReviveImpl(sim, adminId);
    if (cmd == "warpto") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::WARP_TO_MAP)) return {};
        if (parts.size() < 2) return {};
        auto targetMapId = parseStrictInt(parts[1]);
        if (!targetMapId.has_value()) return {};
        auto mit = sim.maps.find(*targetMapId);
        if (mit == sim.maps.end()) return {};
        const auto& destMap = mit->second;
        const int oldMap = admin.position.mapId;
        const int tx = parts.size() >= 3 ? std::clamp(parseStrictInt(parts[2]).value_or(destMap.width / 2), 0, destMap.width - 1) : (destMap.width / 2);
        const int ty = parts.size() >= 4 ? std::clamp(parseStrictInt(parts[3]).value_or(destMap.height / 2), 0, destMap.height - 1) : (destMap.height / 2);
        auto updated = admin;
        updated.position = spatial::WorldPosition::fromTile(destMap.id, tx, ty, spatial::Direction::DOWN, destMap.tileSize);
        sim.players[adminId] = updated;
        out.push_back(ev::PlayerMoved{updated, oldMap, destMap.id});
        out.push_back(ev::CharacterUpdated{updated});
    } else if (cmd == "warpmeto") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::WARP_TO_PLAYER) || parts.size() < 2) return {};
        auto* target = findOnlineByName(sim, parts[1]);
        if (!target) return {};
        const int oldMap = admin.position.mapId;
        auto updated = admin;
        updated.position = target->position;
        sim.players[adminId] = updated;
        out.push_back(ev::PlayerMoved{updated, oldMap, updated.position.mapId});
        out.push_back(ev::CharacterUpdated{updated});
    } else if (cmd == "warptome") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::SUMMON_PLAYER) || parts.size() < 2) return {};
        auto* target = findOnlineByName(sim, parts[1]);
        if (!target) return {};
        const int oldMap = target->position.mapId;
        auto updated = *target;
        updated.position = admin.position;
        sim.players[updated.id] = updated;
        out.push_back(ev::PlayerMoved{updated, oldMap, updated.position.mapId});
        out.push_back(ev::CharacterUpdated{updated});
    } else if (cmd == "item" || cmd == "spawnitem") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::SPAWN_ITEM) || parts.size() < 2) return {};
        auto itemId = parseStrictInt(parts[1]);
        if (!itemId.has_value()) return {};
        const int amount = parts.size() >= 3 ? std::max(1, parseStrictInt(parts[2]).value_or(1)) : 1;
        auto iit = sim.items.find(*itemId);
        if (iit == sim.items.end()) return {};
        auto updated = admin;
        updated.inventory = updated.inventory.addItem(iit->second, amount).updatedInventory;
        sim.players[adminId] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    } else if (cmd == "setaccess") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::SET_ACCESS) || parts.size() < 3) return {};
        auto rank = parseStrictInt(parts[2]);
        if (!rank.has_value()) return {};
        auto* target = findOnlineByName(sim, parts[1]);
        if (!target) return {};
        auto updated = *target;
        updated.accessLevel = access::accessLevelFromRank(*rank);
        sim.players[updated.id] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    } else if (cmd == "kick") {
        if (!access::hasPermission(admin.accessLevel, access::PermissionFlag::KICK_MUTE) || parts.size() < 2) return {};
        auto* target = findOnlineByName(sim, parts[1]);
        if (!target) return {};
        out.push_back(ev::PlayerModerated{target->id, "KICK", "Kicked by " + admin.name});
    } else if (cmd == "heal") {
        if (!access::hasAtLeast(admin.accessLevel, access::AccessLevel::MAPPER)) return {};
        auto updated = admin;
        for (auto& [_, v] : updated.vitals) v.cur = v.max;
        sim.players[adminId] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    } else {
        if (const auto* scriptCmd = sim.scripts->registry().getCommand(cmd);
            scriptCmd && access::accessRank(admin.accessLevel) >= scriptCmd->minAccessLevel && scriptCmd->handler) {
            auto worldView = buildScriptWorldView(sim);
            if (auto snap = worldView->getPlayer(adminId)) {
                std::vector<std::string> args(parts.begin() + 1, parts.end());
                auto result = scriptCmd->handler(*snap, args, *worldView);
                if (result.handled) {
                    if (result.feedbackMessage.has_value()) {
                        out.push_back(ev::ChatEmitted{
                            "SYSTEM", admin.position.mapId, "SYSTEM", "SYSTEM",
                            adminId, *result.feedbackMessage, false, "#E2E8F0", std::nullopt
                        });
                    }
                    for (const auto& eff : result.effects) {
                        auto sub = applyScriptEffectImpl(sim, eff);
                        out.insert(out.end(), sub.begin(), sub.end());
                    }
                }
            }
        }
    }
    return out;
}

std::vector<WorldSimulationEvent> applyLiveMapEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const map::MapDefinition& updatedMap) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_MAP)) return {};
    auto bumped = updatedMap;
    auto mit = sim.maps.find(updatedMap.id);
    const int nextRev = (mit != sim.maps.end() ? mit->second.revision : 0) + 1;
    bumped.revision = std::max(updatedMap.revision, nextRev);
    sim.registerMap(bumped);
    return {ev::MapHotSwapped{bumped}};
}

std::vector<WorldSimulationEvent> applyLiveItemEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const item::ItemDefinition& item) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.items[item.id] = item;
    return {ev::ContentCatalogHotSwapped{"Saved Item #" + std::to_string(item.id) + ": " + item.name}};
}

std::vector<WorldSimulationEvent> applyLiveNpcEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::NpcDefinition& npc) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.npcs[npc.id] = npc;
    return {ev::ContentCatalogHotSwapped{"Saved NPC #" + std::to_string(npc.id) + ": " + npc.name}};
}

std::vector<WorldSimulationEvent> applyLiveSpellEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::SpellDefinition& spell) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.spells[spell.id] = spell;
    return {ev::ContentCatalogHotSwapped{"Saved Spell #" + std::to_string(spell.id) + ": " + spell.name}};
}

std::vector<WorldSimulationEvent> applyLiveShopEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ShopDefinition& shop) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.shops[shop.id] = shop;
    return {ev::ContentCatalogHotSwapped{"Saved Shop #" + std::to_string(shop.id) + ": " + shop.name}};
}

std::vector<WorldSimulationEvent> applyLiveResourceEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ResourceDefinition& resource) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.resources[resource.id] = resource;
    return {ev::ContentCatalogHotSwapped{"Saved Resource #" + std::to_string(resource.id) + ": " + resource.name}};
}

std::vector<WorldSimulationEvent> applyLiveActionSkillEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ActionSkillDefinition& skill) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.actionSkills[skill.id] = skill;
    return {ev::ContentCatalogHotSwapped{"Saved Action skill #" + std::to_string(skill.id) + ": " + skill.name}};
}

std::vector<WorldSimulationEvent> applyLiveWeaponSetEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::WeaponSetDefinition& weaponSet) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.weaponSets[weaponSet.id] = weaponSet;
    return {ev::ContentCatalogHotSwapped{"Saved Weapon set #" + std::to_string(weaponSet.id) + ": " + weaponSet.name}};
}

std::vector<WorldSimulationEvent> applyLiveClassEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ClassDefinition& classDef) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.classes[classDef.id] = classDef;
    return {ev::ContentCatalogHotSwapped{"Saved Class #" + std::to_string(classDef.id) + ": " + classDef.name}};
}

std::vector<WorldSimulationEvent> applyLiveRecipeEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::RecipeDefinition& recipe) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.recipes[recipe.id] = recipe;
    return {ev::ContentCatalogHotSwapped{"Saved Recipe #" + std::to_string(recipe.id) + ": " + recipe.name}};
}

std::vector<WorldSimulationEvent> applyLiveQuestEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::QuestDefinition& quest) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.quests[quest.id] = quest;
    return {ev::ContentCatalogHotSwapped{"Saved Quest #" + std::to_string(quest.id) + ": " + quest.name}};
}

std::vector<WorldSimulationEvent> applyLiveEventEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::EventDefinition& ev) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.events[ev.id] = ev;
    return {ev::ContentCatalogHotSwapped{"Saved Event #" + std::to_string(ev.id) + ": " + ev.name}};
}

std::vector<WorldSimulationEvent> applyLiveCommonEventEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::CommonEventDefinition& commonEv) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.commonEvents[commonEv.id] = commonEv;
    return {ev::ContentCatalogHotSwapped{"Saved Common Event #" + std::to_string(commonEv.id) + ": " + commonEv.name}};
}

std::vector<WorldSimulationEvent> applyLiveTilesetEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const map::TilesetDefinition& tileset) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.tilesets[tileset.id] = tileset;
    return {ev::ContentCatalogHotSwapped{"Saved Tileset #" + std::to_string(tileset.id) + ": " + tileset.name}};
}

std::vector<WorldSimulationEvent> applyLiveAnimationEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::AnimationDefinition& animation) {
    if (!hasPerm(sim, editorCharacterId, access::PermissionFlag::EDIT_CONTENT)) return {};
    sim.animations[animation.id] = animation;
    return {ev::ContentCatalogHotSwapped{"Saved Animation #" + std::to_string(animation.id) + ": " + animation.name}};
}

} // namespace morgana::domain::sim
