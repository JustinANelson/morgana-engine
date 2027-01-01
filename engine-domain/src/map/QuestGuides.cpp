#include "morgana/domain/map/QuestGuides.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <optional>
#include <tuple>

namespace morgana::domain::map {

namespace {

void walkCommands(const std::vector<event::EventCommand>& cmds, EventQuestLinks& out) {
    for (const auto& cmd : cmds) {
        if (const auto* s = std::get_if<event::cmd::StartQuest>(&cmd.data)) {
            out.starts.insert(s->questId);
        } else if (const auto* c = std::get_if<event::cmd::CompleteQuest>(&cmd.data)) {
            out.completes.insert(c->questId);
        } else if (const auto* sh = std::get_if<event::cmd::OpenShop>(&cmd.data)) {
            out.shopIds.insert(sh->shopId);
        } else if (const auto* cr = std::get_if<event::cmd::OpenCrafting>(&cmd.data)) {
            out.craftingStations.insert(cr->stationType);
        } else if (const auto* dlg = std::get_if<event::cmd::ShowDialogue>(&cmd.data)) {
            for (const auto& choice : dlg->choices) walkCommands(choice.commands, out);
        } else if (const auto* cond = std::get_if<event::cmd::Conditional>(&cmd.data)) {
            walkCommands(cond->then, out);
            walkCommands(cond->otherwise, out);
        } else if (const auto* lp = std::get_if<event::cmd::Loop>(&cmd.data)) {
            walkCommands(lp->commands, out);
        }
    }
}

bool isQuestReadyToTurnIn(const event::PlayerQuestState& state, const event::QuestDefinition& def) {
    if (state.status != event::QuestStatus::IN_PROGRESS) return false;
    for (size_t i = 0; i < def.objectives.size(); ++i) {
        const int cur = (i < state.objectiveCounts.size()) ? state.objectiveCounts[i] : 0;
        if (cur < def.objectives[i].requiredCount) return false;
    }
    return true;
}

bool isQuestAvailable(const entity::CharacterState& ch, const event::QuestDefinition& def, int64_t currentTick) {
    if (ch.level < def.levelReq) return false;
    for (int preId : def.prerequisiteQuestIds) {
        auto it = ch.quests.find(preId);
        if (it == ch.quests.end() || it->second.status != event::QuestStatus::COMPLETED) return false;
    }
    auto it = ch.quests.find(def.id);
    if (it == ch.quests.end()) return true;
    if (it->second.status == event::QuestStatus::IN_PROGRESS) return false;
    return def.repeatable && (def.cooldownTicks <= 0 || (currentTick - it->second.completedAtTick) >= def.cooldownTicks);
}

std::set<int> seamlessComponent(const std::map<int, MapDefinition>& maps, const MapDefinition& origin) {
    if (!origin.worldX.has_value() || !origin.worldY.has_value()) return {origin.id};
    std::set<int> visited = {origin.id};
    std::deque<const MapDefinition*> q;
    q.push_back(&origin);
    while (!q.empty()) {
        const MapDefinition* m = q.front();
        q.pop_front();
        const int mwx = *m->worldX;
        const int mwy = *m->worldY;
        auto tryLink = [&](int nbId, int expectX, int expectY) {
            if (nbId == 0 || visited.contains(nbId)) return;
            auto it = maps.find(nbId);
            if (it == maps.end()) return;
            if (it->second.worldX == expectX && it->second.worldY == expectY) {
                visited.insert(nbId);
                q.push_back(&it->second);
            }
        };
        tryLink(m->neighbors.eastMapId, mwx + m->width, mwy);
        if (auto it = maps.find(m->neighbors.westMapId); it != maps.end()) {
            tryLink(m->neighbors.westMapId, mwx - it->second.width, mwy);
        }
        tryLink(m->neighbors.southMapId, mwx, mwy + m->height);
        if (auto it = maps.find(m->neighbors.northMapId); it != maps.end()) {
            tryLink(m->neighbors.northMapId, mwx, mwy - it->second.height);
        }
    }
    return visited;
}

std::set<int> mapNeighbours(const MapDefinition* m) {
    std::set<int> out;
    if (!m) return out;
    for (int id : {m->neighbors.northMapId, m->neighbors.southMapId, m->neighbors.eastMapId, m->neighbors.westMapId}) {
        if (id != 0) out.insert(id);
    }
    for (const auto& cell : m->cells) {
        if (const auto* w = cell.find<tile_attr::Warp>()) out.insert(w->targetMapId);
    }
    return out;
}

struct Route {
    int target = 0;
    int hop = 0;
};

std::optional<Route> firstHop(const std::map<int, MapDefinition>& maps, int from, const std::set<int>& targets) {
    std::map<int, int> hopOf;
    std::vector<int> frontier = {from};
    std::set<int> seen = {from};
    while (!frontier.empty()) {
        std::optional<int> found;
        for (int id : frontier) {
            if (targets.contains(id) && (!found.has_value() || id < *found)) found = id;
        }
        if (found.has_value()) return Route{*found, hopOf.at(*found)};
        std::set<int> nextSet;
        for (int id : frontier) {
            auto it = maps.find(id);
            const MapDefinition* m = (it == maps.end()) ? nullptr : &it->second;
            for (int nb : mapNeighbours(m)) {
                if (maps.contains(nb) && seen.insert(nb).second) {
                    hopOf[nb] = (id == from) ? nb : hopOf.at(id);
                    nextSet.insert(nb);
                }
            }
        }
        frontier.assign(nextSet.begin(), nextSet.end());
    }
    return std::nullopt;
}

std::vector<std::pair<int, int>> mapExits(const MapDefinition& map, int hop) {
    std::vector<std::pair<int, int>> tiles;
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            if (const auto* w = map.cells[static_cast<size_t>(y * map.width + x)].find<tile_attr::Warp>()) {
                if (w->targetMapId == hop) tiles.emplace_back(x, y);
            }
        }
    }
    auto open = [&](int x, int y) noexcept { return !map.cells[static_cast<size_t>(y * map.width + x)].isBlocked(); };
    if (map.neighbors.northMapId == hop) {
        for (int x = 0; x < map.width; ++x) if (open(x, 0)) tiles.emplace_back(x, 0);
    }
    if (map.neighbors.southMapId == hop) {
        for (int x = 0; x < map.width; ++x) if (open(x, map.height - 1)) tiles.emplace_back(x, map.height - 1);
    }
    if (map.neighbors.westMapId == hop) {
        for (int y = 0; y < map.height; ++y) if (open(0, y)) tiles.emplace_back(0, y);
    }
    if (map.neighbors.eastMapId == hop) {
        for (int y = 0; y < map.height; ++y) if (open(map.width - 1, y)) tiles.emplace_back(map.width - 1, y);
    }
    return tiles;
}

std::vector<std::pair<int, int>> localTiles(const MapDefinition& map, event::QuestObjectiveType type, int targetId) {
    std::vector<std::pair<int, int>> out;
    if (type == event::QuestObjectiveType::KILL_NPC || type == event::QuestObjectiveType::TALK_TO_NPC) {
        for (const auto& sp : map.npcSpawns) {
            if (sp.npcId == targetId) out.emplace_back(sp.spawnX, sp.spawnY);
        }
    } else if (type == event::QuestObjectiveType::HARVEST_RESOURCE) {
        for (int y = 0; y < map.height; ++y) {
            for (int x = 0; x < map.width; ++x) {
                if (const auto* r = map.cells[static_cast<size_t>(y * map.width + x)].find<tile_attr::ResourceNode>()) {
                    if (r->resourceId == targetId) out.emplace_back(x, y);
                }
            }
        }
    }
    return out;
}

} // namespace

std::map<int, EventQuestLinks> QuestGuides::extractEventQuestLinks(const std::map<int, event::EventDefinition>& events) {
    std::map<int, EventQuestLinks> out;
    for (const auto& [id, ev] : events) {
        EventQuestLinks links;
        for (const auto& page : ev.pages) walkCommands(page.commands, links);
        out.emplace(id, std::move(links));
    }
    return out;
}

std::map<int, std::string> QuestGuides::computeNpcMarkers(
    const entity::CharacterState& character,
    const std::map<int, MapDefinition>& maps,
    const std::map<int, content::NpcDefinition>& npcs,
    const std::map<int, event::EventDefinition>& events,
    const std::map<int, event::QuestDefinition>& quests,
    int64_t currentTick) {
    if (events.empty() || quests.empty() || npcs.empty()) return {};
    const auto links = extractEventQuestLinks(events);

    std::map<std::tuple<int, int, int>, std::vector<int>> eventsByPos;
    for (const auto& [id, ev] : events) {
        eventsByPos[{ev.mapId, ev.tileX, ev.tileY}].push_back(id);
    }

    std::map<int, std::set<int>> npcEventIds;
    for (const auto& [id, npc] : npcs) {
        if (npc.eventId > 0) npcEventIds[id].insert(npc.eventId);
    }
    for (const auto& [mid, m] : maps) {
        for (const auto& sp : m.npcSpawns) {
            auto it = eventsByPos.find({mid, sp.spawnX, sp.spawnY});
            if (it != eventsByPos.end()) {
                for (int evId : it->second) npcEventIds[sp.npcId].insert(evId);
            }
        }
    }

    std::map<int, std::string> markers;
    for (const auto& [npcId, evIds] : npcEventIds) {
        bool hasTurnIn = false;
        bool hasAvailable = false;
        bool hasInProgress = false;
        for (int evId : evIds) {
            auto lit = links.find(evId);
            if (lit == links.end()) continue;
            for (int qid : lit->second.completes) {
                auto qdef = quests.find(qid);
                auto qst = character.quests.find(qid);
                if (qdef == quests.end() || qst == character.quests.end()) continue;
                if (qst->second.status == event::QuestStatus::IN_PROGRESS) {
                    if (isQuestReadyToTurnIn(qst->second, qdef->second)) hasTurnIn = true;
                    else hasInProgress = true;
                }
            }
            for (int qid : lit->second.starts) {
                auto qdef = quests.find(qid);
                if (qdef != quests.end() && isQuestAvailable(character, qdef->second, currentTick)) {
                    hasAvailable = true;
                }
            }
        }
        if (hasTurnIn) markers[npcId] = "TURN_IN";
        else if (hasAvailable) markers[npcId] = "AVAILABLE";
        else if (hasInProgress) markers[npcId] = "IN_PROGRESS";
    }
    return markers;
}

std::set<int> QuestGuides::mapsHolding(const std::map<int, MapDefinition>& maps,
                                       event::QuestObjectiveType type,
                                       int targetId) {
    std::set<int> out;
    if (type == event::QuestObjectiveType::KILL_NPC || type == event::QuestObjectiveType::TALK_TO_NPC) {
        for (const auto& [mid, m] : maps) {
            for (const auto& sp : m.npcSpawns) {
                if (sp.npcId == targetId) {
                    out.insert(mid);
                    break;
                }
            }
        }
    } else if (type == event::QuestObjectiveType::HARVEST_RESOURCE) {
        for (const auto& [mid, m] : maps) {
            for (const auto& cell : m.cells) {
                if (const auto* r = cell.find<tile_attr::ResourceNode>()) {
                    if (r->resourceId == targetId) {
                        out.insert(mid);
                        break;
                    }
                }
            }
        }
    } else if (type == event::QuestObjectiveType::VISIT_MAP) {
        if (maps.contains(targetId)) out.insert(targetId);
    }
    return out;
}

std::vector<event::QuestGuide> QuestGuides::compute(
    const std::map<int, MapDefinition>& maps,
    int mapId,
    int tileX,
    int tileY,
    const std::map<int, event::PlayerQuestState>& quests,
    const std::map<int, event::QuestDefinition>& definitions,
    const std::map<int, event::EventDefinition>& events,
    const std::map<int, content::NpcDefinition>& npcs,
    const std::map<int, content::ResourceDefinition>& resources,
    const std::map<int, content::RecipeDefinition>& recipes,
    const std::map<int, content::ShopDefinition>& shops,
    const LiveTargetFn& liveTargets) {
    auto hereIt = maps.find(mapId);
    if (hereIt == maps.end()) return {};
    const MapDefinition& here = hereIt->second;
    const auto seamless = seamlessComponent(maps, here);
    const int hereWX = here.worldX.value_or(0);
    const int hereWY = here.worldY.value_or(0);
    const int playerWX = hereWX + tileX;
    const int playerWY = hereWY + tileY;
    const auto links = events.empty() ? std::map<int, EventQuestLinks>{} : extractEventQuestLinks(events);
    std::vector<event::QuestGuide> out;

    auto pickNearest = [](const std::vector<std::pair<int, int>>& cands, int rx, int ry) -> std::optional<std::pair<int, int>> {
        if (cands.empty()) return std::nullopt;
        std::optional<std::pair<int, int>> best;
        std::tuple<int, int, int> bestKey{};
        for (const auto& pt : cands) {
            const auto key = std::make_tuple(std::abs(pt.first - rx) + std::abs(pt.second - ry), pt.second, pt.first);
            if (!best.has_value() || key < bestKey) {
                best = pt;
                bestKey = key;
            }
        }
        return best;
    };

    auto emitGuide = [&](int questId, int objIdx, const std::set<int>& targets, const std::string& kind, const std::string& label,
                         std::optional<event::QuestObjectiveType> liveType, int liveTargetId,
                         auto&& tileFinder) -> bool {
        if (targets.empty()) return false;
        std::vector<int> seamlessTargets;
        for (int tid : targets) {
            if (seamless.contains(tid)) seamlessTargets.push_back(tid);
        }
        if (!seamlessTargets.empty() && seamless.size() > 1) {
            auto pickBestSeamless = [&](bool useLive) -> std::optional<std::tuple<const MapDefinition*, int, int>> {
                bool found = false;
                std::tuple<int, int, int, int> bestKey{};
                const MapDefinition* bestMap = nullptr;
                int bestRelX = 0, bestRelY = 0;
                for (int tid : seamlessTargets) {
                    const auto& m = maps.at(tid);
                    if (!m.worldX.has_value() || !m.worldY.has_value()) continue;
                    const auto pts = (useLive && liveTargets && liveType.has_value())
                        ? liveTargets(tid, *liveType, liveTargetId)
                        : tileFinder(m);
                    for (const auto& [tx, ty] : pts) {
                        const int wx = *m.worldX + tx;
                        const int wy = *m.worldY + ty;
                        const int rx = wx - hereWX;
                        const int ry = wy - hereWY;
                        const auto key = std::make_tuple(std::abs(wx - playerWX) + std::abs(wy - playerWY), tid, ry, rx);
                        if (!found || key < bestKey) {
                            found = true;
                            bestKey = key;
                            bestMap = &m;
                            bestRelX = rx;
                            bestRelY = ry;
                        }
                    }
                }
                if (!found) return std::nullopt;
                return std::make_tuple(bestMap, bestRelX, bestRelY);
            };
            auto best = (liveTargets && liveType.has_value()) ? pickBestSeamless(true) : std::nullopt;
            if (!best.has_value()) best = pickBestSeamless(false);
            if (best.has_value()) {
                const auto* targetMap = std::get<0>(*best);
                out.push_back(event::QuestGuide{questId, objIdx, mapId, std::get<1>(*best), std::get<2>(*best),
                                                targetMap->name, targetMap->name, kind, label});
                return true;
            }
        }

        if (targets.contains(mapId)) {
            std::vector<std::pair<int, int>> cands;
            if (liveTargets && liveType.has_value()) cands = liveTargets(mapId, *liveType, liveTargetId);
            if (cands.empty()) cands = tileFinder(here);
            const auto local = pickNearest(cands, tileX, tileY);
            if (!local.has_value()) return false;
            out.push_back(event::QuestGuide{questId, objIdx, mapId, local->first, local->second, here.name, here.name, kind, label});
            return true;
        }

        if (seamless.size() > 1) {
            bool found = false;
            int bestDist = 0, bestRelX = 0, bestRelY = 0, bestTarget = 0, bestVia = 0;
            for (int mid : seamless) {
                auto mit = maps.find(mid);
                if (mit == maps.end() || !mit->second.worldX.has_value() || !mit->second.worldY.has_value()) continue;
                const auto& m = mit->second;
                for (int y = 0; y < m.height; ++y) {
                    for (int x = 0; x < m.width; ++x) {
                        const auto* warp = m.cells[static_cast<size_t>(y * m.width + x)].find<tile_attr::Warp>();
                        if (!warp || seamless.contains(warp->targetMapId)) continue;
                        int reached = 0;
                        if (targets.contains(warp->targetMapId)) reached = warp->targetMapId;
                        else if (auto r = firstHop(maps, warp->targetMapId, targets)) reached = r->target;
                        if (reached != 0) {
                            const int wx = *m.worldX + x;
                            const int wy = *m.worldY + y;
                            const int dist = std::abs(wx - playerWX) + std::abs(wy - playerWY);
                            if (!found || dist < bestDist) {
                                found = true;
                                bestDist = dist;
                                bestRelX = wx - hereWX;
                                bestRelY = wy - hereWY;
                                bestTarget = reached;
                                bestVia = warp->targetMapId;
                            }
                        }
                    }
                }
            }
            if (found) {
                out.push_back(event::QuestGuide{questId, objIdx, mapId, bestRelX, bestRelY,
                                                maps.at(bestTarget).name, maps.at(bestVia).name, kind, label});
                return true;
            }
        }

        const auto route = firstHop(maps, mapId, targets);
        if (!route.has_value()) return false;
        const auto exitTile = pickNearest(mapExits(here, route->hop), tileX, tileY);
        if (!exitTile.has_value()) return false;
        out.push_back(event::QuestGuide{questId, objIdx, mapId, exitTile->first, exitTile->second,
                                        maps.at(route->target).name, maps.at(route->hop).name, kind, label});
        return true;
    };

    for (const auto& [qid, state] : quests) {
        if (static_cast<int>(out.size()) >= kMaxGuides) break;
        if (state.status != event::QuestStatus::IN_PROGRESS) continue;
        auto dit = definitions.find(qid);
        if (dit == definitions.end()) continue;
        const auto& def = dit->second;

        if (isQuestReadyToTurnIn(state, def) && !events.empty()) {
            std::set<int> turnInEventIds;
            for (const auto& [evId, lk] : links) {
                if (lk.completes.contains(qid)) turnInEventIds.insert(evId);
            }
            std::set<int> turnInNpcIds;
            for (const auto& [nid, npc] : npcs) {
                if (turnInEventIds.contains(npc.eventId)) turnInNpcIds.insert(nid);
            }
            std::set<int> turnInMapIds;
            std::map<int, std::vector<std::pair<int, int>>> tilesByMap;
            std::string label = "Turn in: " + def.name;
            const std::string prefix = "Turn in: " + def.name;
            for (int evId : turnInEventIds) {
                auto eit = events.find(evId);
                if (eit == events.end() || !maps.contains(eit->second.mapId)) continue;
                turnInMapIds.insert(eit->second.mapId);
                tilesByMap[eit->second.mapId].emplace_back(eit->second.tileX, eit->second.tileY);
                if (label.rfind(prefix, 0) == 0) label = "Turn in: " + eit->second.name;
            }
            for (const auto& [mid, m] : maps) {
                for (const auto& sp : m.npcSpawns) {
                    if (turnInNpcIds.contains(sp.npcId)) {
                        turnInMapIds.insert(mid);
                        tilesByMap[mid].emplace_back(sp.spawnX, sp.spawnY);
                        if (auto nit = npcs.find(sp.npcId); nit != npcs.end()) {
                            label = "Turn in: " + nit->second.name;
                        }
                    }
                }
            }
            if (!turnInMapIds.empty()) {
                emitGuide(qid, -1, turnInMapIds, "TURN_IN", label, std::nullopt, 0,
                          [&](const MapDefinition& m) -> std::vector<std::pair<int, int>> {
                              auto it = tilesByMap.find(m.id);
                              return it == tilesByMap.end() ? std::vector<std::pair<int, int>>{} : it->second;
                          });
            }
            continue;
        }

        for (size_t index = 0; index < def.objectives.size(); ++index) {
            if (static_cast<int>(out.size()) >= kMaxGuides) break;
            const auto& obj = def.objectives[index];
            const int cur = (index < state.objectiveCounts.size()) ? state.objectiveCounts[index] : 0;
            if (cur >= obj.requiredCount) continue;

            if (obj.type == event::QuestObjectiveType::COLLECT_ITEM) {
                std::set<int> dropNpcIds, resIds, shopIds, shopNpcIds, shopEventIds;
                for (const auto& [nid, n] : npcs) {
                    for (const auto& d : n.drops) if (d.itemId == obj.targetId) { dropNpcIds.insert(nid); break; }
                }
                for (const auto& [rid, r] : resources) if (r.rewardItemId == obj.targetId) resIds.insert(rid);
                for (const auto& [sid, s] : shops) {
                    for (const auto& e : s.entries) if (e.itemId == obj.targetId) { shopIds.insert(sid); break; }
                }
                for (const auto& [nid, n] : npcs) if (shopIds.contains(n.shopId)) shopNpcIds.insert(nid);
                for (const auto& [evId, lk] : links) {
                    for (int sid : lk.shopIds) if (shopIds.contains(sid)) { shopEventIds.insert(evId); break; }
                }
                std::set<int> targetMaps;
                std::map<int, std::vector<std::pair<int, int>>> tilesByMap;
                for (const auto& [mid, m] : maps) {
                    for (const auto& sp : m.npcSpawns) {
                        if (dropNpcIds.contains(sp.npcId) || shopNpcIds.contains(sp.npcId)) {
                            targetMaps.insert(mid);
                            tilesByMap[mid].emplace_back(sp.spawnX, sp.spawnY);
                        }
                    }
                    if (!resIds.empty() || !shopIds.empty()) {
                        for (int y = 0; y < m.height; ++y) {
                            for (int x = 0; x < m.width; ++x) {
                                const auto& cell = m.cells[static_cast<size_t>(y * m.width + x)];
                                const auto* rn = cell.find<tile_attr::ResourceNode>();
                                const auto* st = cell.find<tile_attr::ShopTile>();
                                if ((rn && resIds.contains(rn->resourceId)) || (st && shopIds.contains(st->shopId))) {
                                    targetMaps.insert(mid);
                                    tilesByMap[mid].emplace_back(x, y);
                                }
                            }
                        }
                    }
                }
                for (int evId : shopEventIds) {
                    auto eit = events.find(evId);
                    if (eit != events.end() && maps.contains(eit->second.mapId)) {
                        targetMaps.insert(eit->second.mapId);
                        tilesByMap[eit->second.mapId].emplace_back(eit->second.tileX, eit->second.tileY);
                    }
                }
                const std::string lbl = obj.description.empty() ? def.name : obj.description;
                emitGuide(qid, static_cast<int>(index), targetMaps, "OBJECTIVE", lbl, std::nullopt, 0,
                          [&](const MapDefinition& m) -> std::vector<std::pair<int, int>> {
                              auto it = tilesByMap.find(m.id);
                              return it == tilesByMap.end() ? std::vector<std::pair<int, int>>{} : it->second;
                          });
            } else if (obj.type == event::QuestObjectiveType::CRAFT_RECIPE) {
                auto rit = recipes.find(obj.targetId);
                if (rit != recipes.end() && rit->second.stationType != content::CraftingStationType::ANYWHERE) {
                    std::set<int> targetMaps;
                    std::map<int, std::vector<std::pair<int, int>>> tilesByMap;
                    for (const auto& [evId, lk] : links) {
                        if (!lk.craftingStations.contains(rit->second.stationType)) continue;
                        auto eit = events.find(evId);
                        if (eit != events.end() && maps.contains(eit->second.mapId)) {
                            targetMaps.insert(eit->second.mapId);
                            tilesByMap[eit->second.mapId].emplace_back(eit->second.tileX, eit->second.tileY);
                        }
                    }
                    const std::string lbl = obj.description.empty() ? ("Craft: " + rit->second.name) : obj.description;
                    emitGuide(qid, static_cast<int>(index), targetMaps, "OBJECTIVE", lbl, std::nullopt, 0,
                              [&](const MapDefinition& m) -> std::vector<std::pair<int, int>> {
                                  auto it = tilesByMap.find(m.id);
                                  return it == tilesByMap.end() ? std::vector<std::pair<int, int>>{} : it->second;
                              });
                }
            } else {
                const auto targets = mapsHolding(maps, obj.type, obj.targetId);
                const std::string lbl = obj.description.empty() ? def.name : obj.description;
                emitGuide(qid, static_cast<int>(index), targets, "OBJECTIVE", lbl, obj.type, obj.targetId,
                          [&](const MapDefinition& m) -> std::vector<std::pair<int, int>> {
                              if (obj.type == event::QuestObjectiveType::VISIT_MAP) {
                                  if (m.id == mapId) return {};
                                  return {{m.width / 2, m.height / 2}};
                              }
                              return localTiles(m, obj.type, obj.targetId);
                          });
            }
        }
    }
    return out;
}

} // namespace morgana::domain::map
