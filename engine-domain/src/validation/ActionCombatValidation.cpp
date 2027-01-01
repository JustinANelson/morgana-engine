#include "morgana/domain/validation/ValidationInternal.hpp"

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::domain::validation::detail {

namespace {

using L = content::ActionCombatLimits;

void checkCosts(Collector& c, ContentCollection col, int id, const std::string& pointer, const std::map<std::string, int>& costs) {
    const auto* life = c.lifeVital();
    for (const auto& [vital, amount] : costs) {
        if (!c.hasVital(vital)) c.error(col, id, pointer + "/" + vital, "unknown_vital", "Unknown vital '" + vital + "'");
        else if (life && vital == life->id) c.error(col, id, pointer + "/" + vital, "invalid_cost", "A cost may not name the life vital");
        if (amount < 0) c.error(col, id, pointer + "/" + vital, "out_of_range", "Cost must be >= 0 (got " + std::to_string(amount) + ")");
    }
}

bool checkRange(Collector& c, ContentCollection col, int id, const std::string& pointer, int value, int lo, int hi) {
    if (value >= lo && value <= hi) return true;
    const size_t slash = pointer.rfind('/');
    const std::string field = (slash == std::string::npos) ? pointer : pointer.substr(slash + 1);
    c.error(col, id, pointer, "out_of_range", field + " must be " + std::to_string(lo) + ".." + std::to_string(hi) + " (got " + std::to_string(value) + ")");
    return false;
}

void checkWindows(Collector& c, ContentCollection col, int id, const std::string& pointer,
                  const std::vector<std::pair<int, int>>& spans, int lo, int hi, const char* phase) {
    if (static_cast<int>(spans.size()) > L::kMaxWindows) {
        c.error(col, id, pointer, "too_many", "At most " + std::to_string(L::kMaxWindows) + " entries (got " + std::to_string(spans.size()) + ")");
    }
    struct Indexed { size_t idx; int from; int to; };
    std::vector<Indexed> valid;
    for (size_t i = 0; i < spans.size(); ++i) {
        const int from = spans[i].first;
        const int to = spans[i].second;
        if (from > to) c.error(col, id, pointer + "/" + std::to_string(i) + "/toTick", "inverted_window", "toTick " + std::to_string(to) + " is before fromTick " + std::to_string(from));
        else if (from < lo || to > hi) c.error(col, id, pointer + "/" + std::to_string(i) + "/fromTick", "outside_skill", "Ticks " + std::to_string(from) + ".." + std::to_string(to) + " are outside " + phase);
        if (from <= to) valid.push_back(Indexed{i, from, to});
    }
    std::stable_sort(valid.begin(), valid.end(), [](const Indexed& a, const Indexed& b) { return a.from < b.from; });
    for (size_t i = 1; i < valid.size(); ++i) {
        if (valid[i].from <= valid[i - 1].to) {
            c.error(col, id, pointer + "/" + std::to_string(valid[i].idx) + "/fromTick", "overlapping_windows",
                    "Ticks " + std::to_string(valid[i].from) + ".." + std::to_string(valid[i].to) + " overlap entry " + std::to_string(valid[i - 1].idx));
        }
    }
}

void checkHitbox(Collector& c, ContentCollection col, int id, const std::string& p, const content::SkillHitbox& h) {
    checkRange(c, col, id, p + "/forwardPixels", h.forwardPixels, -L::kMaxReachPixels, L::kMaxReachPixels);
    checkRange(c, col, id, p + "/sidePixels", h.sidePixels, -L::kMaxReachPixels, L::kMaxReachPixels);
    checkRange(c, col, id, p + "/hitGroup", h.hitGroup, 0, L::kMaxHitGroup);
    checkRange(c, col, id, p + "/maxTargets", h.maxTargets, 0, L::kMaxTargets);
    auto unused = [&](const char* field, int value) {
        if (value != 0) c.warn(col, id, p + "/" + field, "unused_field", std::string(field) + " is ignored by this hitbox shape");
    };
    switch (h.shape) {
        case content::HitboxShape::CIRCLE:
            checkRange(c, col, id, p + "/radiusPixels", h.radiusPixels, 1, L::kMaxReachPixels);
            unused("arcDegrees", h.arcDegrees);
            unused("lengthPixels", h.lengthPixels);
            unused("widthPixels", h.widthPixels);
            break;
        case content::HitboxShape::ARC:
            checkRange(c, col, id, p + "/radiusPixels", h.radiusPixels, 1, L::kMaxReachPixels);
            checkRange(c, col, id, p + "/arcDegrees", h.arcDegrees, 1, 360);
            unused("lengthPixels", h.lengthPixels);
            unused("widthPixels", h.widthPixels);
            break;
        case content::HitboxShape::RECT:
            checkRange(c, col, id, p + "/lengthPixels", h.lengthPixels, 1, L::kMaxReachPixels);
            checkRange(c, col, id, p + "/widthPixels", h.widthPixels, 1, L::kMaxReachPixels);
            unused("radiusPixels", h.radiusPixels);
            unused("arcDegrees", h.arcDegrees);
            break;
    }
    const auto& hit = h.hit;
    checkRange(c, col, id, p + "/hit/damagePercent", hit.damagePercent, 0, L::kMaxDamagePercent);
    checkRange(c, col, id, p + "/hit/knockbackPixels", hit.knockbackPixels, 0, L::kMaxKnockbackPixels);
    checkRange(c, col, id, p + "/hit/hitStopTicks", hit.hitStopTicks, 0, L::kMaxHitStopTicks);
    if (hit.reaction == content::HitReaction::NONE) {
        if (hit.reactionTicks != 0) c.warn(col, id, p + "/hit/reactionTicks", "unused_field", "reactionTicks is ignored when reaction is NONE");
    } else {
        checkRange(c, col, id, p + "/hit/reactionTicks", hit.reactionTicks, 1, L::kMaxReactionTicks);
    }
    if (!hit.statusEffectType.has_value()) {
        if (hit.statusMagnitude != 0 || hit.statusDurationTicks != 0) {
            c.warn(col, id, p + "/hit/statusEffectType", "unused_field", "statusMagnitude and statusDurationTicks are ignored without a statusEffectType");
        }
    } else if (hit.statusDurationTicks < 1) {
        c.error(col, id, p + "/hit/statusDurationTicks", "out_of_range", "A status effect needs statusDurationTicks >= 1");
    }
    if (hit.damagePercent == 0 && hit.reaction == content::HitReaction::NONE && !hit.statusEffectType.has_value() && hit.knockbackPixels == 0) {
        c.warn(col, id, p + "/hit", "no_effect", "The hit does no damage and applies no reaction, status or knockback");
    }
    if (h.projectile.has_value()) {
        const auto& pr = *h.projectile;
        if (h.shape != content::HitboxShape::CIRCLE) c.error(col, id, p + "/shape", "invalid_projectile", "A projectile hitbox must be a CIRCLE");
        if (h.fromTick != h.toTick) c.warn(col, id, p + "/toTick", "unused_field", "A projectile spawns on fromTick; toTick is ignored");
        checkRange(c, col, id, p + "/projectile/speedPixelsPerTick", pr.speedPixelsPerTick, 1, L::kMaxProjectileSpeed);
        checkRange(c, col, id, p + "/projectile/rangePixels", pr.rangePixels, 1, L::kMaxProjectileRange);
        if (pr.spriteId < 0) c.error(col, id, p + "/projectile/spriteId", "out_of_range", "spriteId must be >= 0");
    }
}

void checkFreeCycles(Collector& c, const content::WeaponSetDefinition& w, const std::map<int, std::vector<size_t>>& out) {
    std::set<int> freeSet;
    for (int sid : w.skillIds) {
        auto it = c.cat.actionSkills.find(sid);
        if (it != c.cat.actionSkills.end() && it->second.isFree()) freeSet.insert(sid);
    }

    int counter = 0;
    std::map<int, int> index;
    std::map<int, int> low;
    std::vector<int> stack;
    std::set<int> onStack;
    std::map<int, int> component;

    std::function<void(int)> visit = [&](int v) {
        index[v] = counter;
        low[v] = counter;
        ++counter;
        stack.push_back(v);
        onStack.insert(v);
        if (auto oit = out.find(v); oit != out.end()) {
            for (size_t eIdx : oit->second) {
                const int t = w.edges[eIdx].toSkillId;
                if (!freeSet.contains(t)) continue;
                if (!index.contains(t)) {
                    visit(t);
                    low[v] = std::min(low[v], low[t]);
                } else if (onStack.contains(t)) {
                    low[v] = std::min(low[v], index[t]);
                }
            }
        }
        if (low[v] == index[v]) {
            while (true) {
                const int x = stack.back();
                stack.pop_back();
                onStack.erase(x);
                component[x] = v;
                if (x == v) break;
            }
        }
    };

    for (int v : w.skillIds) {
        if (freeSet.contains(v) && !index.contains(v)) visit(v);
    }

    std::set<int> reported;
    for (size_t i = 0; i < w.edges.size(); ++i) {
        const auto& e = w.edges[i];
        auto cit = component.find(e.fromSkillId);
        if (cit == component.end()) continue;
        const int compA = cit->second;
        if (!freeSet.contains(e.toSkillId)) continue;
        auto cit2 = component.find(e.toSkillId);
        if (cit2 == component.end() || cit2->second != compA) continue;
        if (!reported.insert(compA).second) continue;
        std::string names;
        std::set<int> seenIds;
        for (int sid : w.skillIds) {
            if (!seenIds.insert(sid).second) continue;
            auto sc = component.find(sid);
            if (sc == component.end() || sc->second != compA) continue;
            if (!names.empty()) names += ", ";
            auto sit = c.cat.actionSkills.find(sid);
            names += (sit != c.cat.actionSkills.end()) ? sit->second.name : std::to_string(sid);
        }
        c.error(ContentCollection::WEAPON_SETS, w.id, "/edges/" + std::to_string(i), "free_cycle",
                "These skills chain into each other forever with no cooldown and no cost: " + names +
                ". Give one of them a cooldown or a cost, or remove an edge");
    }
}

} // namespace

void validateActionSkill(Collector& c, const content::ActionSkillDefinition& s) {
    const auto col = ContentCollection::ACTION_SKILLS;
    c.common(col, s.id, s.name, s.schemaVersion);
    const int id = s.id;
    checkRange(c, col, id, "/levelReq", s.levelReq, 1, c.game.progression.maxLevel);
    if (s.shortName.size() > static_cast<size_t>(L::kMaxShortName)) {
        c.error(col, id, "/shortName", "too_long", "shortName must be at most " + std::to_string(L::kMaxShortName) + " characters");
    }
    const int maxWpLv = c.game.weaponProficiency.has_value() ? c.game.weaponProficiency->maxLevel : 99;
    checkRange(c, col, id, "/weaponProficiencyLevelReq", s.weaponProficiencyLevelReq, 0, maxWpLv);
    if (s.ultimateStyle != "" && s.ultimateStyle != "MELEE" && s.ultimateStyle != "RANGED" && s.ultimateStyle != "MAGIC") {
        c.error(col, id, "/ultimateStyle", "invalid_enum", "ultimateStyle must be '', 'MELEE', 'RANGED', or 'MAGIC'");
    }
    const bool p1 = checkRange(c, col, id, "/startupTicks", s.startupTicks, 0, L::kMaxPhaseTicks);
    const bool p2 = checkRange(c, col, id, "/activeTicks", s.activeTicks, 0, L::kMaxPhaseTicks);
    const bool p3 = checkRange(c, col, id, "/recoveryTicks", s.recoveryTicks, 0, L::kMaxPhaseTicks);
    checkRange(c, col, id, "/cooldownTicks", s.cooldownTicks, 0, L::kMaxCooldownTicks);
    checkCosts(c, col, id, "/costs", s.costs);
    if (s.animationId != 0 && !c.cat.animations.contains(s.animationId)) {
        c.error(col, id, "/animationId", "missing_reference", "References animations id " + std::to_string(s.animationId) + " which does not exist");
    }
    if (!(p1 && p2 && p3)) return;
    const int total = s.totalTicks();
    if (total < 1) {
        c.error(col, id, "/activeTicks", "empty_skill", "A skill must last at least one tick (startup + active + recovery is 0)");
        return;
    }
    if (total > L::kMaxSkillTicks) c.error(col, id, "/recoveryTicks", "out_of_range", "A skill may last at most " + std::to_string(L::kMaxSkillTicks) + " ticks (got " + std::to_string(total) + ")");
    if (s.cancelFromTick.has_value()) checkRange(c, col, id, "/cancelFromTick", *s.cancelFromTick, 0, total);
    if (static_cast<int>(s.hitboxes.size()) > L::kMaxHitboxes) {
        c.error(col, id, "/hitboxes", "too_many", "At most " + std::to_string(L::kMaxHitboxes) + " hitboxes (got " + std::to_string(s.hitboxes.size()) + ")");
    }
    const int activeLast = s.recoveryFromTick() - 1;
    for (size_t i = 0; i < s.hitboxes.size(); ++i) {
        const auto& h = s.hitboxes[i];
        const std::string p = "/hitboxes/" + std::to_string(i);
        if (h.fromTick > h.toTick) c.error(col, id, p + "/toTick", "inverted_window", "toTick " + std::to_string(h.toTick) + " is before fromTick " + std::to_string(h.fromTick));
        else if (s.activeTicks == 0) c.error(col, id, p + "/fromTick", "outside_active_window", "The skill has no active ticks, so a hitbox can never be live");
        else if (h.fromTick < s.activeFromTick() || h.toTick > activeLast) c.error(col, id, p + "/fromTick", "outside_active_window", "Ticks are outside the active window");
        checkHitbox(c, col, id, p, h);
    }
    std::vector<std::pair<int, int>> armorSpans, moveSpans;
    for (const auto& a : s.armor) armorSpans.push_back({a.fromTick, a.toTick});
    for (const auto& m : s.moves) moveSpans.push_back({m.fromTick, m.toTick});
    checkWindows(c, col, id, "/armor", armorSpans, 0, total - 1, "the skill");
    checkWindows(c, col, id, "/moves", moveSpans, 0, total - 1, "the skill");
    for (size_t i = 0; i < s.moves.size(); ++i) {
        checkRange(c, col, id, "/moves/" + std::to_string(i) + "/forwardPixels", s.moves[i].forwardPixels, -L::kMaxReachPixels, L::kMaxReachPixels);
        checkRange(c, col, id, "/moves/" + std::to_string(i) + "/sidePixels", s.moves[i].sidePixels, -L::kMaxReachPixels, L::kMaxReachPixels);
    }
    if (s.guard.has_value()) {
        const auto& g = *s.guard;
        checkRange(c, col, id, "/guard/arcDegrees", g.arcDegrees, 1, 360);
        checkRange(c, col, id, "/guard/maxHoldTicks", g.maxHoldTicks, 0, L::kMaxGuardHoldTicks);
        checkRange(c, col, id, "/guard/damageReductionPercent", g.damageReductionPercent, 1, 100);
        checkCosts(c, col, id, "/guard/blockCosts", g.blockCosts);
    }
    if (s.hitboxes.empty() && s.armor.empty() && s.moves.empty() && !s.guard.has_value()) {
        c.warn(col, id, "/hitboxes", "no_effect", "The skill has no hitbox, armor, movement or guard, so using it does nothing");
    }
}

void validateWeaponSet(Collector& c, const content::WeaponSetDefinition& w) {
    const auto col = ContentCollection::WEAPON_SETS;
    c.common(col, w.id, w.name, w.schemaVersion);
    const int id = w.id;
    checkRange(c, col, id, "/levelReq", w.levelReq, 1, c.game.progression.maxLevel);
    checkRange(c, col, id, "/inputBufferTicks", w.inputBufferTicks, 0, L::kMaxInputBufferTicks);
    for (int cid : w.classIds) {
        if (!c.cat.classes.contains(cid)) c.error(col, id, "/classIds", "missing_reference", "References classes id " + std::to_string(cid) + " which does not exist");
    }
    if (w.skillIds.empty()) c.error(col, id, "/skillIds", "empty_set", "A weapon set needs at least one skill");
    if (static_cast<int>(w.skillIds.size()) > L::kMaxSetSkills) c.error(col, id, "/skillIds", "too_many", "At most " + std::to_string(L::kMaxSetSkills) + " skills");
    std::set<int> nodes;
    for (size_t i = 0; i < w.skillIds.size(); ++i) {
        const int sid = w.skillIds[i];
        if (!nodes.insert(sid).second) c.error(col, id, "/skillIds/" + std::to_string(i), "duplicate_skill", "Skill " + std::to_string(sid) + " is listed twice");
        else if (!c.cat.actionSkills.contains(sid)) c.error(col, id, "/skillIds/" + std::to_string(i), "missing_reference", "References action_skills id " + std::to_string(sid) + " which does not exist");
    }
    auto checkInput = [&](const std::string& pointer, const std::string& text) {
        if (content::InputTokens::isValid(text)) return;
        const auto fix = content::InputTokens::canonical(text);
        c.error(col, id, pointer, "invalid_input",
                fix.has_value() ? ("Input '" + text + "' must be written '" + *fix + "'") : ("Input '" + text + "' is not a token"));
    };
    auto checkMember = [&](const std::string& pointer, int skillId) {
        if (nodes.contains(skillId)) return true;
        c.error(col, id, pointer, "not_in_set", "Skill " + std::to_string(skillId) + " is not one of this set's skillIds");
        return false;
    };
    if (w.entries.empty() && !w.skillIds.empty()) c.error(col, id, "/entries", "no_entry", "No input starts a skill from neutral, so the set can never be used");
    std::map<std::string, size_t> entryInputs;
    for (size_t i = 0; i < w.entries.size(); ++i) {
        const auto& e = w.entries[i];
        checkInput("/entries/" + std::to_string(i) + "/input", e.input);
        checkMember("/entries/" + std::to_string(i) + "/skillId", e.skillId);
        auto [it, inserted] = entryInputs.emplace(e.input, i);
        if (!inserted) c.error(col, id, "/entries/" + std::to_string(i) + "/input", "ambiguous_input", "Input '" + e.input + "' already starts a skill in entry " + std::to_string(it->second));
    }
    if (static_cast<int>(w.edges.size()) > L::kMaxEdges) c.error(col, id, "/edges", "too_many", "At most " + std::to_string(L::kMaxEdges) + " edges");
    std::map<std::tuple<int, std::string, bool>, size_t> edgeKeys;
    std::map<int, std::vector<size_t>> out;
    const int grace = c.game.gameplayTuning().actionComboGraceTicks;
    for (size_t i = 0; i < w.edges.size(); ++i) {
        const auto& e = w.edges[i];
        const std::string p = "/edges/" + std::to_string(i);
        checkInput(p + "/input", e.input);
        const bool m1 = checkMember(p + "/fromSkillId", e.fromSkillId);
        const bool m2 = checkMember(p + "/toSkillId", e.toSkillId);
        const bool known = m1 && m2;
        auto [it, inserted] = edgeKeys.emplace(std::make_tuple(e.fromSkillId, e.input, e.requiresHit), i);
        if (!inserted) c.error(col, id, p + "/input", "ambiguous_input", "Skill " + std::to_string(e.fromSkillId) + " already chains on '" + e.input + "' in edge " + std::to_string(it->second));
        auto fit = c.cat.actionSkills.find(e.fromSkillId);
        const content::ActionSkillDefinition* from = (fit == c.cat.actionSkills.end()) ? nullptr : &fit->second;
        if (e.windowTicks < 1) {
            c.error(col, id, p + "/windowTicks", "out_of_range", "windowTicks must be >= 1 (got " + std::to_string(e.windowTicks) + ")");
        } else if (from) {
            const int longest = std::max(0, from->totalTicks() - from->effectiveCancelFromTick()) + grace;
            if (e.windowTicks > longest) {
                c.error(col, id, p + "/windowTicks", "window_too_long",
                        "'" + from->name + "' window may be at most " + std::to_string(longest) + " ticks (got " + std::to_string(e.windowTicks) + ")");
            }
        }
        if (e.requiresHit && from && from->hitboxes.empty()) {
            c.error(col, id, p + "/requiresHit", "never_hits", "'" + from->name + "' has no hitbox, so an edge that requires a hit can never be taken");
        }
        if (known) out[e.fromSkillId].push_back(i);
    }
    if (w.empowerSkillId != 0 && w.empoweredSkillId != 0) {
        bool hasEntry = false;
        for (const auto& e : w.entries) if (e.skillId == w.empowerSkillId) hasEntry = true;
        if (!hasEntry) c.error(col, id, "/empowerSkillId", "unknown_reference", "empowerSkillId " + std::to_string(w.empowerSkillId) + " is not the skill of any entry");
        if (!c.cat.actionSkills.contains(w.empoweredSkillId)) c.error(col, id, "/empoweredSkillId", "missing_reference", "empoweredSkillId " + std::to_string(w.empoweredSkillId) + " is not an action skill");
    }
    std::set<int> reached;
    std::deque<int> q;
    for (const auto& e : w.entries) if (nodes.contains(e.skillId)) q.push_back(e.skillId);
    if (w.empowerSkillId != 0 && nodes.contains(w.empoweredSkillId)) q.push_back(w.empoweredSkillId);
    while (!q.empty()) {
        const int sid = q.front();
        q.pop_front();
        if (!reached.insert(sid).second) continue;
        if (auto oit = out.find(sid); oit != out.end()) {
            for (size_t eIdx : oit->second) q.push_back(w.edges[eIdx].toSkillId);
        }
    }
    std::set<int> seenFirst;
    for (size_t i = 0; i < w.skillIds.size(); ++i) {
        const int sid = w.skillIds[i];
        if (!seenFirst.insert(sid).second) continue;
        if (nodes.contains(sid) && !reached.contains(sid)) {
            c.error(col, id, "/skillIds/" + std::to_string(i), "unreachable_skill",
                    "No entry or chain of edges leads to skill " + std::to_string(sid));
        }
    }
    checkFreeCycles(c, w, out);
}

} // namespace morgana::domain::validation::detail
