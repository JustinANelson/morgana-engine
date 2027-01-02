#include "morgana/domain/combat/ActionCombatModule.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace morgana::domain::combat {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::optional<double> parseAim(const std::map<std::string, std::string>& m, const std::string& key) {
    auto it = m.find(key);
    if (it == m.end() || it->second.empty()) return std::nullopt;
    char* end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    if (end != it->second.c_str() + it->second.size()) return std::nullopt;
    if (!std::isfinite(v) || std::fabs(v) >= 1.0e7) return std::nullopt;
    return v;
}

std::optional<int> parseInt(const std::map<std::string, std::string>& m, const std::string& key) {
    auto it = m.find(key);
    if (it == m.end() || it->second.empty()) return std::nullopt;
    char* end = nullptr;
    const long v = std::strtol(it->second.c_str(), &end, 10);
    if (end != it->second.c_str() + it->second.size()) return std::nullopt;
    return static_cast<int>(v);
}

sim::ev::FloatingTextEmitted makeNotice(const entity::CharacterState& p, std::string text) {
    return sim::ev::FloatingTextEmitted{p.position.mapId, p.position.tileX, p.position.tileY, std::move(text), "MISS_DODGE", "#94A3B8"};
}

bool preventsActions(const entity::CharacterState& p) {
    for (const auto& e : p.statusEffects) if (e.preventsActions()) return true;
    return false;
}

bool hasStatus(const entity::CharacterState& p, stats::StatusEffectType t) {
    for (const auto& e : p.statusEffects) if (e.type == t) return true;
    return false;
}

std::string equippedWeaponType(const sim::WorldSimulation& sim, const entity::CharacterState& p) {
    auto w = p.equipment.getEquipped(item::EquipmentSlot{"WEAPON"});
    if (!w.has_value()) return {};
    auto iit = sim.items.find(w->itemId);
    return iit != sim.items.end() ? iit->second.weaponType : std::string{};
}

} // namespace

void ActionCombatModule::tickProjectiles(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    base_->tickProjectiles(sim, out);
}

void ActionCombatModule::tickPlayers(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    base_->tickPlayers(sim, out);
    std::vector<std::string> ids;
    ids.reserve(sim.actionStates.size());
    for (const auto& [k, _] : sim.actionStates) ids.push_back(k);
    for (const auto& charId : ids) step(sim, charId, out);
}

std::vector<sim::WorldSimulationEvent> ActionCombatModule::onPlayerAttack(sim::WorldSimulation& sim, std::string_view characterId) {
    return input(sim, characterId, "LMB", std::nullopt);
}

std::vector<sim::WorldSimulationEvent> ActionCombatModule::onPlayerCastSpell(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY
) {
    return base_->onPlayerCastSpell(sim, characterId, spellId, targetEntityId, targetTileX, targetTileY);
}

CombatActionResult ActionCombatModule::handleAction(
    sim::WorldSimulation& sim,
    std::string_view characterId,
    std::string_view actionId,
    const std::map<std::string, std::string>& params
) {
    const std::string low = toLowerAscii(actionId);
    if (low == "input") {
        std::optional<std::string> token;
        if (auto it = params.find("token"); it != params.end()) token = content::InputTokens::canonical(it->second);
        const auto ax = parseAim(params, "aimX");
        const auto ay = parseAim(params, "aimY");
        const std::optional<std::pair<double, double>> aim = (ax.has_value() && ay.has_value())
            ? std::optional<std::pair<double, double>>(std::make_pair(*ax, *ay))
            : std::nullopt;
        return CombatActionResult{true, token.has_value() ? input(sim, characterId, *token, aim) : std::vector<sim::WorldSimulationEvent>{}};
    }
    if (low == "release") {
        release(sim, characterId);
        return CombatActionResult{true, {}};
    }
    if (low == "attack") {
        return CombatActionResult{true, onPlayerAttack(sim, characterId)};
    }
    if (low == "skill") {
        const int skillId = parseInt(params, "skillId").value_or(0);
        const auto ax = parseAim(params, "aimX");
        const auto ay = parseAim(params, "aimY");
        const std::optional<std::pair<double, double>> aim = (ax.has_value() && ay.has_value())
            ? std::optional<std::pair<double, double>>(std::make_pair(*ax, *ay))
            : std::nullopt;
        return CombatActionResult{true, itemSkill(sim, characterId, skillId, aim)};
    }
    return base_->handleAction(sim, characterId, actionId, params);
}

std::vector<sim::WorldSimulationEvent> ActionCombatModule::input(
    sim::WorldSimulation& sim,
    std::string_view charId,
    std::string_view token,
    std::optional<std::pair<double, double>> aim
) {
    const std::string cid(charId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto& player = pit->second;
    if (!player.isAlive(sim.game.lifeVitalId()) || player.isGhost || preventsActions(player)) return {};
    std::vector<sim::WorldSimulationEvent> out;
    auto sit = sim.actionStates.find(cid);
    const ActionState state = sit != sim.actionStates.end() ? sit->second : ActionState{};
    if (auto next = handleInput(sim, player, state, token, aim, false, out); next.has_value()) {
        sim.actionStates[cid] = *next;
    }
    return out;
}

std::vector<sim::WorldSimulationEvent> ActionCombatModule::itemSkill(
    sim::WorldSimulation& sim,
    std::string_view charId,
    int skillId,
    std::optional<std::pair<double, double>> aim
) {
    const std::string cid(charId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto& player = pit->second;
    if (!player.isAlive(sim.game.lifeVitalId()) || player.isGhost || preventsActions(player)) return {};
    const auto granting = ActionCombatRules::itemsGrantingSkill(sim.items, player, skillId);
    const bool alreadyLearned = std::find(player.learnedItemSkillIds.begin(), player.learnedItemSkillIds.end(), skillId) != player.learnedItemSkillIds.end();
    if (granting.empty() && !alreadyLearned) return {};

    auto stIt = sim.actionStates.find(cid);
    ActionState state = stIt != sim.actionStates.end() ? stIt->second : ActionState{};
    if (state.skillId != 0) {
        if (auto skIt = sim.actionSkills.find(state.skillId); skIt != sim.actionSkills.end()) {
            if (static_cast<int>(sim.currentTick - state.start) < ActionCombatRules::cancelTick(skIt->second)) return {};
        }
    }
    if (state.setId == 0 || sim.weaponSets.count(state.setId) == 0) {
        const auto wt = equippedWeaponType(sim, player);
        const auto chosen = ActionCombatRules::chooseSet(sim.weaponSets, player.classId, player.level, wt);
        if (!chosen) return {};
        if (state.setId != chosen->id) {
            state.setId = chosen->id;
            state.skillId = 0;
            state.hit = false;
            sim.actionStates[cid] = state;
        }
    }
    std::vector<sim::WorldSimulationEvent> out;
    auto next = startSkill(sim, player, sim.actionStates.count(cid) ? sim.actionStates[cid] : state, skillId, aim, out);
    if (!next.has_value()) return out;
    sim.actionStates[cid] = *next;

    int learnAt = 0;
    for (const auto& def : granting) learnAt = std::max(learnAt, def.skillLearnUses);
    if (learnAt > 0 && !alreadyLearned) {
        auto liveIt = sim.players.find(cid);
        if (liveIt == sim.players.end()) return out;
        auto current = liveIt->second;
        const int uses = current.itemSkillUses[skillId] + 1;
        auto skIt = sim.actionSkills.find(skillId);
        const std::string name = skIt != sim.actionSkills.end() ? skIt->second.name : "skill";
        if (uses >= learnAt) {
            current.learnedItemSkillIds.push_back(skillId);
            current.itemSkillUses.erase(skillId);
            liveIt->second = current;
            out.push_back(sim::ev::CharacterUpdated{current});
            out.push_back(sim.tellPlayer(current, "Learned " + name + "! You can use it without the gear now.", "GOOD"));
            out.push_back(sim::ev::FloatingTextEmitted{
                current.position.mapId, current.position.tileX, current.position.tileY,
                "Learned: " + name, "LEVEL_UP", "#FBBF24"
            });
        } else {
            current.itemSkillUses[skillId] = uses;
            liveIt->second = current;
            if (uses == 1 || uses % 5 == 0 || uses == learnAt - 1) {
                out.push_back(sim.tellPlayer(current, "Skill mastery: " + name + " (" + std::to_string(uses) + "/" + std::to_string(learnAt) + " uses).", "INFO"));
                out.push_back(sim::ev::FloatingTextEmitted{
                    current.position.mapId, current.position.tileX, current.position.tileY,
                    name + " " + std::to_string(uses) + "/" + std::to_string(learnAt), "SCRIPT", "#67E8F9"
                });
            }
        }
    }
    return out;
}

void ActionCombatModule::release(sim::WorldSimulation& sim, std::string_view charId) {
    auto it = sim.actionStates.find(std::string(charId));
    if (it == sim.actionStates.end()) return;
    if (it->second.holdUntil > sim.currentTick) it->second.holdUntil = sim.currentTick;
}

std::optional<ActionState> ActionCombatModule::handleInput(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const ActionState& st,
    std::string_view token,
    std::optional<std::pair<double, double>> aim,
    bool fromBuffer,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const int64_t now = sim.currentTick;
    const std::string wt = equippedWeaponType(sim, player);
    const content::WeaponSetDefinition* set = nullptr;
    if (auto wsIt = sim.weaponSets.find(st.setId); wsIt != sim.weaponSets.end()) {
        const auto& w = wsIt->second;
        const bool classOk = w.classIds.empty() || std::find(w.classIds.begin(), w.classIds.end(), player.classId) != w.classIds.end();
        if (w.slot == content::WeaponSetSlot::MAIN && w.levelReq <= player.level && classOk) set = &w;
    }
    ActionState state = st;
    bool prevSkillFinished = state.skillId == 0;
    if (!prevSkillFinished) {
        if (auto skIt = sim.actionSkills.find(state.skillId); skIt != sim.actionSkills.end()) {
            prevSkillFinished = static_cast<int>(now - state.start) >= ActionCombatRules::skillLength(skIt->second);
        } else {
            prevSkillFinished = true;
        }
    }
    bool needWeaponSwitch = false;
    if (set && prevSkillFinished && !wt.empty()) {
        bool matches = false;
        for (const auto& t : set->weaponTypes) if (equalsIgnoreCase(t, wt)) { matches = true; break; }
        needWeaponSwitch = !matches;
    }
    if (!set || needWeaponSwitch) {
        const auto chosen = ActionCombatRules::chooseSet(sim.weaponSets, player.classId, player.level, wt);
        if (chosen) {
            if (state.setId != chosen->id) { state.setId = chosen->id; state.skillId = 0; state.hit = false; }
            set = &sim.weaponSets.at(chosen->id);
        } else if (!set) {
            return std::nullopt;
        }
    }
    auto bufferState = [&]() {
        ActionState b = state;
        b.bufferedToken = std::string(token);
        b.bufferedAt = now;
        b.bufferedAimX = aim.has_value() ? aim->first : 0.0;
        b.bufferedAimY = aim.has_value() ? aim->second : 0.0;
        b.bufferedAimSet = aim.has_value();
        return b;
    };

    if (state.skillId != 0) {
        if (auto skIt = sim.actionSkills.find(state.skillId); skIt != sim.actionSkills.end()) {
            const auto& skill = skIt->second;
            const int t = static_cast<int>(now - state.start);
            const int cancel = ActionCombatRules::cancelTick(skill);
            const auto edge = ActionCombatRules::findEdge(*set, state.skillId, token, state.hit);
            if (edge && t >= cancel && t <= cancel + edge->windowTicks) {
                return startSkill(sim, player, state, edge->toSkillId, aim, out);
            }
            const auto any = ActionCombatRules::findEdge(*set, state.skillId, token, std::nullopt);
            std::optional<int> queued;
            if (state.bufferedToken.has_value()) {
                if (auto qe = ActionCombatRules::findEntry(*set, *state.bufferedToken); qe != nullptr) queued = qe->skillId;
            }
            const auto tokenEntry = ActionCombatRules::findEntry(*set, token);
            const bool keepsQueued = queued.has_value() && (!tokenEntry || *queued != tokenEntry->skillId) &&
                                     (now - state.bufferedAt <= set->inputBufferTicks);
            if (any && t < cancel && cancel - t <= set->inputBufferTicks && !fromBuffer) {
                if (keepsQueued && !set->entries.empty() && equalsIgnoreCase(token, set->entries.front().input)) {
                    return !(state == st) ? std::optional<ActionState>(state) : std::nullopt;
                }
                return bufferState();
            }
            const int length = ActionCombatRules::skillLength(skill);
            if (t < length) {
                const auto* entry = !any ? tokenEntry : nullptr;
                if (entry) {
                    const bool upgraded = set->empowerSkillId != 0 && set->empoweredSkillId != 0 &&
                                          entry->skillId == set->empowerSkillId && state.empoweredUntil > now;
                    const int targetSkillId = upgraded ? set->empoweredSkillId : entry->skillId;
                    const bool isDifferent = targetSkillId != state.skillId;
                    if (isDifferent && t >= cancel) {
                        auto r = startEntry(sim, player, *set, state, *entry, aim, out);
                        return r.has_value() ? r : (!(state == st) ? std::optional<ActionState>(state) : std::nullopt);
                    }
                    const int readyTick = isDifferent ? cancel : length;
                    if (t < readyTick && readyTick - t <= set->inputBufferTicks && !fromBuffer) {
                        bool hasDiffBuf = false;
                        if (state.bufferedToken.has_value()) {
                            auto be = ActionCombatRules::findEntry(*set, *state.bufferedToken);
                            hasDiffBuf = !be || be->skillId != state.skillId;
                        }
                        if (isDifferent || !hasDiffBuf) return bufferState();
                    }
                }
                return !(state == st) ? std::optional<ActionState>(state) : std::nullopt;
            }
        }
    }
    if (const auto* entry = ActionCombatRules::findEntry(*set, token); entry != nullptr) {
        return startEntry(sim, player, *set, state, *entry, aim, out);
    }
    if ((equalsIgnoreCase(token, "F") || equalsIgnoreCase(token, "ULT")) &&
        player.equippedUltimateSkillId > 0 &&
        std::find(player.learnedUltimateSkillIds.begin(), player.learnedUltimateSkillIds.end(), player.equippedUltimateSkillId) != player.learnedUltimateSkillIds.end()) {
        return startSkill(sim, player, state, player.equippedUltimateSkillId, aim, out);
    }
    return !(state == st) ? std::optional<ActionState>(state) : std::nullopt;
}

std::optional<ActionState> ActionCombatModule::startEntry(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const content::WeaponSetDefinition& set,
    const ActionState& state,
    const content::ComboEntry& entry,
    std::optional<std::pair<double, double>> aim,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const int64_t now = sim.currentTick;
    const bool upgraded = set.empowerSkillId != 0 && set.empoweredSkillId != 0 &&
                          entry.skillId == set.empowerSkillId && state.empoweredUntil > now;
    auto started = startSkill(sim, player, state, upgraded ? set.empoweredSkillId : entry.skillId, aim, out);
    if (upgraded && set.empowerOnCrit && started.has_value()) {
        out.push_back(sim::ev::MomentumChanged{player.id, 0, 0});
        started->empoweredUntil = 0;
        started->armReadyAt = now + set.empowerCooldownTicks;
    }
    return started;
}

std::optional<ActionState> ActionCombatModule::startSkill(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const ActionState& st,
    int skillId,
    std::optional<std::pair<double, double>> aim,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto skIt = sim.actionSkills.find(skillId);
    if (skIt == sim.actionSkills.end()) return std::nullopt;
    const auto& skill = skIt->second;
    const int64_t now = sim.currentTick;
    if (skill.levelReq > player.level) return std::nullopt;
    if (skill.weaponProficiencyLevelReq > 0 && sim.game.definition().weaponProficiency.has_value() &&
        sim.game.definition().weaponProficiency->enabled) {
        const auto rules = sim.game.definition().gearRules();
        const auto w = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
        std::string wt;
        if (w.has_value()) {
            if (auto iit = sim.items.find(w->itemId); iit != sim.items.end()) wt = iit->second.weaponType;
        }
        if (wt.empty() || player.weaponProficiencyLevel(wt) < skill.weaponProficiencyLevelReq) return std::nullopt;
    }
    if (auto cdit = st.cooldowns.find(skillId); cdit != st.cooldowns.end() && now < cdit->second) {
        out.push_back(sim::ev::ActionSkillCooldownStarted{player.id, skillId, static_cast<int>(cdit->second - now)});
        return std::nullopt;
    }
    for (const auto& [vital, amount] : skill.costs) {
        auto vit = player.vitals.find(vital);
        if (vit == player.vitals.end() || vit->second.cur < amount) {
            out.push_back(makeNotice(player, "Not enough " + vital));
            return std::nullopt;
        }
    }
    auto updated = player;
    for (const auto& [vital, amount] : skill.costs) {
        auto& v = updated.vitals[vital];
        v.cur = std::max(0, v.cur - amount);
    }
    auto mit = sim.maps.find(player.position.mapId);
    const int tileSize = mit != sim.maps.end() ? mit->second.tileSize : 32;
    const double cx = player.position.pixelX + tileSize / 2.0;
    const double cy = player.position.pixelY + tileSize / 2.0;
    const auto vector = aim.has_value()
        ? ActionCombatRules::aimVector(cx, cy, aim->first, aim->second).value_or(ActionCombatRules::facingVector(player.position.direction))
        : ActionCombatRules::facingVector(player.position.direction);
    const auto facing = ActionCombatRules::nearestDirection(vector.first, vector.second);
    if (facing != updated.position.direction || !(updated == player)) {
        updated.position.direction = facing;
        sim.players[player.id] = updated;
        out.push_back(sim::ev::CharacterUpdated{updated});
    }
    if (skill.animationId > 0) {
        const content::SkillHitbox* ground = nullptr;
        for (const auto& hb : skill.hitboxes) if (hb.groundTarget) { ground = &hb; break; }
        int ax = updated.position.tileX;
        int ay = updated.position.tileY;
        if (ground) {
            double gx = (aim.has_value() ? aim->first : (cx + vector.first * ground->maxRangePixels * 0.6)) - cx;
            double gy = (aim.has_value() ? aim->second : (cy + vector.second * ground->maxRangePixels * 0.6)) - cy;
            const double dist = std::sqrt(gx * gx + gy * gy);
            if (ground->maxRangePixels > 0 && dist > ground->maxRangePixels && dist > 1e-6) {
                gx = gx / dist * ground->maxRangePixels;
                gy = gy / dist * ground->maxRangePixels;
            }
            ax = static_cast<int>((cx + gx) / tileSize);
            ay = static_cast<int>((cy + gy) / tileSize);
        }
        out.push_back(sim::ev::AnimationTriggered{updated.position.mapId, ax, ay, skill.animationId, "", "", 0});
    }
    if (!skill.effect.empty()) {
        std::istringstream iss(skill.effect);
        std::string part;
        while (std::getline(iss, part, ',')) {
            size_t b = 0, e = part.size();
            while (b < e && std::isspace(static_cast<unsigned char>(part[b]))) ++b;
            while (e > b && std::isspace(static_cast<unsigned char>(part[e - 1]))) --e;
            if (e > b) out.push_back(buildSkillEffect(sim, updated, skill, part.substr(b, e - b), cx, cy, vector, aim));
        }
    }
    const content::SkillMove* leap = nullptr;
    for (const auto& m : skill.moves) if (m.toAim) { leap = &m; break; }
    double leapX = 0.0, leapY = 0.0;
    if (leap) {
        double lx = aim.has_value() ? (aim->first - cx) : (vector.first * leap->maxPixels * 0.5);
        double ly = aim.has_value() ? (aim->second - cy) : (vector.second * leap->maxPixels * 0.5);
        const double len = std::sqrt(lx * lx + ly * ly);
        if (leap->maxPixels > 0 && len > leap->maxPixels && len > 1e-6) {
            lx = lx / len * leap->maxPixels;
            ly = ly / len * leap->maxPixels;
        } else if (len < leap->minPixels) {
            const double ux = len > 1e-6 ? lx / len : vector.first;
            const double uy = len > 1e-6 ? ly / len : vector.second;
            lx = ux * leap->minPixels;
            ly = uy * leap->minPixels;
        }
        leapX = cx + lx;
        leapY = cy + ly;
    }
    if (skill.cooldownTicks > 0) {
        out.push_back(sim::ev::ActionSkillCooldownStarted{player.id, skillId, skill.cooldownTicks});
    }
    ActionState next = st;
    next.leapX = leapX;
    next.leapY = leapY;
    next.leapSet = leap != nullptr;
    next.electrified = false;
    next.skillId = skillId;
    next.start = now;
    next.done = -1;
    next.hit = false;
    next.hits.clear();
    next.groupCounts.clear();
    next.freeze = 0;
    next.fx = vector.first;
    next.fy = vector.second;
    next.bufferedToken.reset();
    next.bufferedAt = 0;
    next.bufferedAimX = 0.0;
    next.bufferedAimY = 0.0;
    next.bufferedAimSet = false;
    next.movedTo = -1;
    next.aimX = aim.has_value() ? aim->first : 0.0;
    next.aimY = aim.has_value() ? aim->second : 0.0;
    next.aimSet = aim.has_value();
    next.holdUntil = (skill.guard.has_value() && skill.guard->maxHoldTicks > 0) ? (now + skill.startupTicks + skill.guard->maxHoldTicks) : 0;
    if (skill.cooldownTicks > 0) next.cooldowns[skillId] = now + skill.cooldownTicks;
    return next;
}

sim::ev::SkillEffect ActionCombatModule::buildSkillEffect(
    const sim::WorldSimulation&,
    const entity::CharacterState& player,
    const content::ActionSkillDefinition& skill,
    const std::string& effectName,
    double cx, double cy,
    std::pair<double, double> vector,
    std::optional<std::pair<double, double>> aim
) const {
    double toX = cx, toY = cy;
    const content::SkillHitbox* ground = nullptr;
    const content::SkillMove* leap = nullptr;
    for (const auto& hb : skill.hitboxes) if (hb.groundTarget) { ground = &hb; break; }
    for (const auto& m : skill.moves) if (m.toAim) { leap = &m; break; }
    if (ground) {
        double gx = (aim.has_value() ? aim->first : (cx + vector.first * ground->maxRangePixels * 0.6)) - cx;
        double gy = (aim.has_value() ? aim->second : (cy + vector.second * ground->maxRangePixels * 0.6)) - cy;
        const double dist = std::sqrt(gx * gx + gy * gy);
        if (ground->maxRangePixels > 0 && dist > ground->maxRangePixels && dist > 1e-6) {
            gx = gx / dist * ground->maxRangePixels;
            gy = gy / dist * ground->maxRangePixels;
        }
        toX = cx + gx; toY = cy + gy;
    } else if (leap) {
        double lx = aim.has_value() ? (aim->first - cx) : (vector.first * leap->maxPixels * 0.5);
        double ly = aim.has_value() ? (aim->second - cy) : (vector.second * leap->maxPixels * 0.5);
        const double len = std::sqrt(lx * lx + ly * ly);
        if (leap->maxPixels > 0 && len > leap->maxPixels && len > 1e-6) { lx = lx / len * leap->maxPixels; ly = ly / len * leap->maxPixels; }
        else if (len < leap->minPixels) {
            const double ux = len > 1e-6 ? lx / len : vector.first;
            const double uy = len > 1e-6 ? ly / len : vector.second;
            lx = ux * leap->minPixels; ly = uy * leap->minPixels;
        }
        toX = cx + lx; toY = cy + ly;
    } else {
        double forward = 0.0;
        for (const auto& m : skill.moves) forward += m.forwardPixels;
        toX = cx + vector.first * forward;
        toY = cy + vector.second * forward;
    }
    int first = 0, last = 0, radius = 0;
    if (!skill.hitboxes.empty()) {
        first = skill.hitboxes.front().fromTick;
        last = skill.hitboxes.front().toTick;
        radius = skill.hitboxes.front().radiusPixels;
        for (const auto& hb : skill.hitboxes) {
            first = std::min(first, hb.fromTick);
            last = std::max(last, hb.toTick);
            radius = std::max(radius, hb.radiusPixels);
        }
    }
    return sim::ev::SkillEffect{
        player.position.mapId, player.position.tileX, player.position.tileY, effectName,
        static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(toX), static_cast<float>(toY),
        static_cast<float>(radius), first, std::max(1, last - first), player.id
    };
}

void ActionCombatModule::step(sim::WorldSimulation& sim, std::string_view charId, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string cid(charId);
    const int64_t now = sim.currentTick;
    auto pit = sim.players.find(cid);
    auto sit = sim.actionStates.find(cid);
    if (pit == sim.players.end() || sit == sim.actionStates.end()) { sim.actionStates.erase(cid); return; }
    auto player = pit->second;
    ActionState st = sit->second;
    if (!player.isAlive(sim.game.lifeVitalId()) || player.isGhost) { sim.actionStates.erase(cid); return; }

    if (st.empoweredUntil != 0 && now >= st.empoweredUntil) {
        st.empoweredUntil = 0;
        auto wsIt = sim.weaponSets.find(st.setId);
        st.armReadyAt = now + (wsIt != sim.weaponSets.end() ? wsIt->second.empowerCooldownTicks : 0);
        out.push_back(sim::ev::MomentumChanged{cid, st.momentum, 0});
    }
    if (st.momentum > 0 && now >= st.momentumExpires) {
        st.momentum = 0;
        out.push_back(sim::ev::MomentumChanged{cid, 0, st.empoweredUntil > now ? static_cast<int>(st.empoweredUntil - now) : 0});
    }
    auto skIt = sim.actionSkills.find(st.skillId);
    if (st.skillId != 0 && skIt == sim.actionSkills.end()) st.skillId = 0;
    if (skIt == sim.actionSkills.end() || st.skillId == 0) { finish(sim, cid, st); return; }
    const auto& skill = skIt->second;

    const int t0 = static_cast<int>(now - st.start);
    if (hasStatus(player, stats::StatusEffectType::STUN)) {
        if (ActionCombatRules::hasArmor(skill, t0, content::SkillArmorType::SUPER_ARMOR) ||
            ActionCombatRules::hasArmor(skill, t0, content::SkillArmorType::INVULNERABLE)) {
            player.statusEffects.erase(
                std::remove_if(player.statusEffects.begin(), player.statusEffects.end(),
                    [](const stats::ActiveStatusEffect& e) {
                        return e.type == stats::StatusEffectType::STUN || e.type == stats::StatusEffectType::ROOT;
                    }),
                player.statusEffects.end()
            );
            sim.players[cid] = player;
            out.push_back(sim::ev::CharacterUpdated{player});
        } else {
            st.skillId = 0; st.bufferedToken.reset(); st.bufferedAt = 0; st.bufferedAimSet = false; st.holdUntil = 0;
            sim.actionStates[cid] = st;
            return;
        }
    } else if (hasStatus(player, stats::StatusEffectType::ROOT) &&
               (ActionCombatRules::hasArmor(skill, t0, content::SkillArmorType::SUPER_ARMOR) ||
                ActionCombatRules::hasArmor(skill, t0, content::SkillArmorType::INVULNERABLE))) {
        player.statusEffects.erase(
            std::remove_if(player.statusEffects.begin(), player.statusEffects.end(),
                [](const stats::ActiveStatusEffect& e) { return e.type == stats::StatusEffectType::ROOT; }),
            player.statusEffects.end()
        );
        sim.players[cid] = player;
        out.push_back(sim::ev::CharacterUpdated{player});
    }

    if (st.freeze > 0) {
        st.freeze -= 1;
        st.start += 1;
        sim.actionStates[cid] = st;
        return;
    }
    const bool holding = skill.guard.has_value() && st.holdUntil > now && t0 >= skill.startupTicks;
    if (holding) st.start = now - skill.startupTicks;
    const int length = ActionCombatRules::skillLength(skill);
    const int t = static_cast<int>(now - st.start);
    const int last = std::min(t, length);
    for (int u = st.done + 1; u <= last; ++u) st = evalHitboxes(sim, player, st, skill, u, out);
    st.done = std::max(st.done, last);
    applyMoves(sim, cid, st, skill, last, out);
    st.movedTo = std::max(st.movedTo, last);

    if (st.bufferedToken.has_value()) {
        const std::string buffered = *st.bufferedToken;
        auto wsIt = sim.weaponSets.find(st.setId);
        const content::WeaponSetDefinition* set = wsIt != sim.weaponSets.end() ? &wsIt->second : nullptr;
        bool sameSkillEntry = false;
        if (set && !ActionCombatRules::findEdge(*set, st.skillId, buffered, std::nullopt)) {
            auto be = ActionCombatRules::findEntry(*set, buffered);
            sameSkillEntry = be != nullptr && be->skillId == st.skillId;
        }
        const int readyTick = sameSkillEntry ? length : ActionCombatRules::cancelTick(skill);
        if (!set || now - st.bufferedAt > set->inputBufferTicks) {
            st.bufferedToken.reset(); st.bufferedAt = 0; st.bufferedAimX = 0.0; st.bufferedAimY = 0.0; st.bufferedAimSet = false;
        } else if (t >= readyTick) {
            const auto bufAim = st.bufferedAimSet
                ? std::optional<std::pair<double, double>>(std::make_pair(st.bufferedAimX, st.bufferedAimY))
                : std::nullopt;
            st.bufferedToken.reset(); st.bufferedAt = 0; st.bufferedAimX = 0.0; st.bufferedAimY = 0.0; st.bufferedAimSet = false;
            auto live = sim.players.find(cid);
            if (auto r = handleInput(sim, live != sim.players.end() ? live->second : player, st, buffered, bufAim, true, out); r.has_value()) {
                st = *r;
            }
        }
    }
    if (st.skillId == skill.id && t > length + sim.game.definition().gameplayTuning().actionComboGraceTicks) {
        st.skillId = 0;
        st.hit = false;
    }
    finish(sim, cid, st);
}

void ActionCombatModule::finish(sim::WorldSimulation& sim, std::string_view charId, const ActionState& st) const {
    const int64_t now = sim.currentTick;
    ActionState next = st;
    for (auto it = next.cooldowns.begin(); it != next.cooldowns.end();) {
        if (it->second <= now) it = next.cooldowns.erase(it);
        else ++it;
    }
    const std::string cid(charId);
    if (next.skillId == 0 && next.cooldowns.empty() && next.momentum == 0 && next.empoweredUntil <= now) {
        sim.actionStates.erase(cid);
    } else {
        sim.actionStates[cid] = std::move(next);
    }
}

} // namespace morgana::domain::combat
