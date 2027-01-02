#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

const game::RelationshipsDefinition* relRules(const sim::WorldSimulation& sim) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::RELATIONSHIPS))) return nullptr;
    const auto& r = sim.game.definition().relationships;
    return r.has_value() ? &(*r) : nullptr;
}

int64_t relToday(const sim::WorldSimulation& sim) {
    const auto clk = sim.clockNow();
    return clk.has_value() ? clk->day : (sim.effectiveWorldTick() / game::ClockDefinition::kDefaultDayLengthTicks);
}

std::string tasteLower(game::GiftTaste t) {
    for (const auto& e : schema::EnumTraits<game::GiftTaste>::entries()) {
        if (e.value == t) {
            std::string s(e.name);
            for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return s;
        }
    }
    return "neutral";
}

std::optional<std::string> giftLimitRefusal(
    const game::RelationshipsDefinition& r, const entity::Friendship& f, int64_t day, const std::string& name
) {
    if (r.giftsPerDay <= 0) return name + " does not take gifts.";
    if (f.giftsOn(day) >= r.giftsPerDay) return "You have already given " + name + " a gift today.";
    if (r.giftsPerWeek > 0 && f.giftsInWeek(day / 7) >= r.giftsPerWeek) {
        return "You have already given " + name + " " + std::to_string(r.giftsPerWeek) + " gifts this week.";
    }
    return std::nullopt;
}

void changePoints(
    sim::WorldSimulation& sim, const game::RelationshipsDefinition& r,
    std::string_view characterId, int npcId, int delta, entity::Friendship base,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const int before = r.heartsFor(base.points);
    const int points = static_cast<int>(std::clamp<int64_t>(static_cast<int64_t>(base.points) + delta, 0, r.maxPoints()));
    base.points = points;
    pit->second.friendships[npcId] = base;
    out.push_back(sim::ev::CharacterUpdated{pit->second});
    const int after = r.heartsFor(points);
    auto nit = sim.npcs.find(npcId);
    const std::string name = nit != sim.npcs.end() ? nit->second.name : "your neighbour";
    if (after > before) {
        out.push_back(sim.tellPlayer(pit->second, "Your friendship with " + name + " grew to " + std::to_string(after) + (after == 1 ? " heart." : " hearts."), "GOOD"));
    } else if (after < before) {
        out.push_back(sim.tellPlayer(pit->second, "Your friendship with " + name + " fell to " + std::to_string(after) + (after == 1 ? " heart." : " hearts."), "WARNING"));
    }
}

class RelationshipSystemImpl final : public sim::NpcInteraction, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::RELATIONSHIPS); }

    bool talk(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const entity::MapNpcInstance& npc, const content::NpcDefinition& def,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* r = relRules(sim);
        if (!r || !r->villager(def.id) || r->talkPoints == 0) return false;
        const int64_t day = relToday(sim);
        auto fit = player.friendships.find(def.id);
        entity::Friendship f = fit != player.friendships.end() ? fit->second : entity::Friendship{};
        if (f.talkedOn(day)) return false;
        f.talkedDay = day;
        changePoints(sim, *r, player.id, def.id, r->talkPoints, f, out);
        if (r->talkPoints > 0) {
            out.push_back(sim::ev::FloatingTextEmitted{
                npc.mapId, npc.tileX, npc.tileY, "+" + std::to_string(r->talkPoints) + " friendship", "HEAL", "#F472B6", player.id
            });
        }
        return false;
    }
};

} // namespace

std::optional<script::ScriptFriendship> relationshipView(
    const sim::WorldSimulation& sim, std::string_view characterId, int npcId
) {
    const auto* r = relRules(sim);
    if (!r) return std::nullopt;
    const auto* v = r->villager(npcId);
    if (!v) return std::nullopt;
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return std::nullopt;
    auto fit = pit->second.friendships.find(npcId);
    const entity::Friendship f = fit != pit->second.friendships.end() ? fit->second : entity::Friendship{};
    const int64_t day = relToday(sim);
    const auto clk = sim.clockNow();
    auto nit = sim.npcs.find(npcId);
    const std::string name = nit != sim.npcs.end() ? nit->second.name : "They";

    script::ScriptFriendship out;
    out.npcId = npcId;
    out.points = f.points;
    out.hearts = r->heartsFor(f.points);
    out.maxHearts = r->maxHearts;
    out.pointsPerHeart = r->pointsPerHeart;
    out.talkedToday = f.talkedOn(day);
    out.giftsToday = f.giftsOn(day);
    out.giftsThisWeek = f.giftsInWeek(day / 7);
    out.giftRefusal = giftLimitRefusal(*r, f, day, name);
    out.birthdayToday = v->isBirthday(clk.has_value() ? &(*clk) : nullptr);
    return out;
}

script::ScriptGiftPreview relationshipPreviewGift(
    const sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId
) {
    script::ScriptGiftPreview res;
    res.taste = "neutral";
    const auto* r = relRules(sim);
    if (!r) { res.reason = "Nobody here takes gifts."; return res; }
    auto nit = sim.npcs.find(npcId);
    const std::string name = nit != sim.npcs.end() ? nit->second.name : "They";
    const auto* v = r->villager(npcId);
    if (!v) { res.reason = name + " does not take gifts."; return res; }
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) { res.reason = "You are not here."; return res; }
    auto iit = sim.items.find(itemId);
    if (iit == sim.items.end()) { res.reason = "There is no such item."; return res; }
    if (pit->second.inventory.totalCountOf(itemId) <= 0) {
        res.reason = "You are not carrying " + iit->second.name + ".";
        return res;
    }
    auto fit = pit->second.friendships.find(npcId);
    const entity::Friendship f = fit != pit->second.friendships.end() ? fit->second : entity::Friendship{};
    const int64_t day = relToday(sim);
    if (auto ref = giftLimitRefusal(*r, f, day, name); ref.has_value()) {
        res.reason = *ref;
        return res;
    }
    const auto taste = v->tasteOf(itemId);
    const auto clk = sim.clockNow();
    const bool birthday = v->isBirthday(clk.has_value() ? &(*clk) : nullptr);
    const int base = r->tastePoints.of(taste);
    const int points = birthday ? static_cast<int>(static_cast<int64_t>(base) * r->birthdayPercent / 100LL) : base;
    const int before = r->heartsFor(f.points);
    const int after = r->heartsFor(std::clamp(f.points + points, 0, r->maxPoints()));
    res.allowed = true;
    res.taste = tasteLower(taste);
    res.points = points;
    res.birthday = birthday;
    res.heartsBefore = before;
    res.heartsAfter = after;
    return res;
}

bool relationshipGiveGift(
    sim::WorldSimulation& sim, std::string_view characterId, int npcId, int itemId,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto preview = relationshipPreviewGift(sim, characterId, npcId, itemId);
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return false;
    if (!preview.allowed) {
        out.push_back(sim.tellPlayer(pit->second, preview.reason, "WARNING"));
        return false;
    }
    const auto* r = relRules(sim);
    if (!r) return false;
    auto rem = pit->second.inventory.removeByItemId(itemId, 1);
    if (!rem.has_value()) return false;
    pit->second.inventory = std::move(*rem);
    const int64_t day = relToday(sim);
    const int64_t wk = day / 7;
    auto fit = pit->second.friendships.find(npcId);
    entity::Friendship f = fit != pit->second.friendships.end() ? fit->second : entity::Friendship{};
    f.giftDay = day;
    f.giftsToday = f.giftsOn(day) + 1;
    f.giftWeek = wk;
    f.giftsThisWeek = f.giftsInWeek(wk) + 1;
    out.push_back(sim::ev::CharacterUpdated{pit->second});
    changePoints(sim, *r, cid, npcId, preview.points, f, out);
    return true;
}

bool relationshipAddPoints(
    sim::WorldSimulation& sim, std::string_view characterId, int npcId, int delta,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* r = relRules(sim);
    if (!r || !r->villager(npcId)) return false;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return false;
    auto fit = pit->second.friendships.find(npcId);
    const entity::Friendship f = fit != pit->second.friendships.end() ? fit->second : entity::Friendship{};
    changePoints(sim, *r, cid, npcId, delta, f, out);
    return true;
}

std::shared_ptr<sim::SystemObject> makeRelationshipSystem() {
    static auto inst = std::make_shared<RelationshipSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
