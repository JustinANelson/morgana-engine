#include "morgana/domain/validation/ValidationInternal.hpp"

#include <algorithm>
#include <climits>
#include <set>
#include <string>

namespace morgana::domain::validation::detail {

namespace {

bool matchesColor6(std::string_view sv) noexcept { return matchesHexColor6(sv); }

std::string joinSlots(const game::GameDefinition& game) {
    std::string out;
    const auto slots = game.slots();
    for (size_t i = 0; i < slots.size(); ++i) {
        if (i > 0) out += ", ";
        out += slots[i].id;
    }
    return out;
}

} // namespace

void validateClass(Collector& c, const content::ClassDefinition& cls) {
    const auto col = ContentCollection::CLASSES;
    c.common(col, cls.id, cls.name, cls.schemaVersion);
    auto mit = c.cat.maps.find(cls.startMapId);
    if (mit == c.cat.maps.end()) {
        c.error(col, cls.id, "/startMapId", "missing_reference", "Start map " + std::to_string(cls.startMapId) + " does not exist");
    } else if (!mit->second.isInBounds(cls.startX, cls.startY)) {
        c.error(col, cls.id, "/startX", "out_of_bounds",
                "Start (" + std::to_string(cls.startX) + "," + std::to_string(cls.startY) + ") is outside map " + std::to_string(mit->second.id));
    }
    if (cls.spriteIds.empty()) c.error(col, cls.id, "/spriteIds", "empty_list", "A class needs at least one sprite id");
    for (size_t i = 0; i < cls.startingItems.size(); ++i) {
        c.itemRef(col, cls.id, "/startingItems/" + std::to_string(i) + "/itemId", cls.startingItems[i].itemId, false);
    }
    for (size_t i = 0; i < cls.startingSpellIds.size(); ++i) {
        const int s = cls.startingSpellIds[i];
        c.ref(col, cls.id, "/startingSpellIds/" + std::to_string(i), ContentCollection::SPELLS, s, c.cat.spells.contains(s), false);
    }
    for (const auto& [attrId, val] : cls.baseAttributes) {
        (void)val;
        if (!c.hasAttribute(attrId)) c.error(col, cls.id, "/baseAttributes/" + attrId, "unknown_attribute", "Unknown attribute '" + attrId + "'");
    }
}

void validateItem(Collector& c, const item::ItemDefinition& d) {
    const auto col = ContentCollection::ITEMS;
    c.common(col, d.id, d.name, d.schemaVersion);
    if (d.maxStack < 1) c.error(col, d.id, "/maxStack", "out_of_range", "maxStack must be >= 1");
    if (d.stackable && d.maxStack < 2) c.warn(col, d.id, "/maxStack", "suspicious_stack", "stackable item has maxStack " + std::to_string(d.maxStack));
    if (d.price < 0) c.error(col, d.id, "/price", "out_of_range", "price must be >= 0");
    if (d.mountSpeedPercent != 0 && (d.mountSpeedPercent < 101 || d.mountSpeedPercent > 200)) {
        c.error(col, d.id, "/mountSpeedPercent", "out_of_range", "mountSpeedPercent must be 0 (not a mount) or 101 to 200");
    }
    if (d.levelReq < 1) c.error(col, d.id, "/levelReq", "out_of_range", "levelReq must be >= 1");
    const auto slot = d.equipmentSlotOrNull();
    if (slot.has_value()) {
        if (!isBlank(d.equipSlot) && !matchesSlotId(d.equipSlot)) {
            c.error(col, d.id, "/equipSlot", "invalid_slot", "equipSlot must be upper-case letters, digits and underscores (got \"" + d.equipSlot + "\")");
        } else if (!c.game.hasSlot(*slot)) {
            c.error(col, d.id, "/equipSlot", "unknown_slot",
                    "this game has no equipment slot \"" + slot->id + "\" (slots: " + joinSlots(c.game) + ")");
        }
    }
    c.ref(col, d.id, "/teachSpellId", ContentCollection::SPELLS, d.teachSpellId, c.cat.spells.contains(d.teachSpellId));
    for (size_t i = 0; i < d.grantedActionSkillIds.size(); ++i) {
        const int sid = d.grantedActionSkillIds[i];
        c.ref(col, d.id, "/grantedActionSkillIds/" + std::to_string(i), ContentCollection::ACTION_SKILLS, sid, c.cat.actionSkills.contains(sid), false);
    }
    if (!d.grantedActionSkillIds.empty() && !slot.has_value()) {
        c.error(col, d.id, "/grantedActionSkillIds", "not_gear", "only gear that can be worn may grant action skills");
    }
    if (d.skillLearnUses < 0 || d.skillLearnUses > 100'000) {
        c.error(col, d.id, "/skillLearnUses", "out_of_range", "skillLearnUses must be 0..100000 (got " + std::to_string(d.skillLearnUses) + ")");
    }
    if (d.skillLearnUses > 0 && d.grantedActionSkillIds.empty()) {
        c.warn(col, d.id, "/skillLearnUses", "learn_uses_without_skills", "skillLearnUses does nothing without grantedActionSkillIds");
    }
    if (d.adoptPetNpcId > 0) {
        auto nit = c.cat.npcs.find(d.adoptPetNpcId);
        c.ref(col, d.id, "/adoptPetNpcId", ContentCollection::NPCS, d.adoptPetNpcId, nit != c.cat.npcs.end());
        if (nit != c.cat.npcs.end() && !nit->second.pet.has_value()) {
            c.error(col, d.id, "/adoptPetNpcId", "not_a_pet", "NPC " + std::to_string(d.adoptPetNpcId) + " has no pet section, so it cannot be adopted");
        }
    }
    if (d.warpMapId > 0) {
        auto mit = c.cat.maps.find(d.warpMapId);
        if (mit == c.cat.maps.end()) c.mapLink(col, d.id, "/warpMapId", d.warpMapId, "Warp item");
        else if (!mit->second.isInBounds(d.warpX, d.warpY)) {
            c.error(col, d.id, "/warpX", "out_of_bounds", "Warp target outside map " + std::to_string(mit->second.id));
        }
    }
    c.itemRef(col, d.id, "/requiredAmmoItemId", d.requiredAmmoItemId);
    if (d.nextTierItemId > 0) {
        auto nit = c.cat.items.find(d.nextTierItemId);
        if (nit == c.cat.items.end()) {
            c.itemRef(col, d.id, "/nextTierItemId", d.nextTierItemId, false);
        } else {
            const auto nextSlot = nit->second.equipmentSlotOrNull();
            if (!nextSlot.has_value() || nextSlot != slot) {
                c.error(col, d.id, "/nextTierItemId", "wrong_slot", "nextTierItemId must be gear for the same equipment slot");
            } else if (nit->second.id == d.id) {
                c.error(col, d.id, "/nextTierItemId", "self_reference", "an item cannot be its own next tier");
            }
        }
    }
    if (d.upgradeCost.has_value()) {
        const auto& cost = *d.upgradeCost;
        if (d.nextTierItemId <= 0) c.warn(col, d.id, "/upgradeCost", "upgrade_cost_without_next", "an upgrade cost needs nextTierItemId");
        if (cost.gold < 0) c.error(col, d.id, "/upgradeCost/gold", "out_of_range", "gold must be 0 or more");
        for (const auto& [matId, amt] : cost.materials) {
            c.itemRef(col, d.id, "/upgradeCost/materials/" + std::to_string(matId), matId, false);
            if (amt < 1) c.error(col, d.id, "/upgradeCost/materials/" + std::to_string(matId), "out_of_range", "amount must be 1 or more");
        }
    }
    if (d.sockets < 0 || d.sockets > item::ItemStack::kMaxSockets) {
        c.error(col, d.id, "/sockets", "out_of_range", "sockets must be 0 to " + std::to_string(item::ItemStack::kMaxSockets));
    }
    if (d.gem.has_value()) {
        const auto& gem = *d.gem;
        for (const auto& [attrId, v] : gem.attributeBonuses) {
            (void)v;
            if (!c.hasAttribute(attrId)) c.error(col, d.id, "/gem/attributeBonuses/" + attrId, "unknown_attribute", "Unknown attribute '" + attrId + "'");
        }
        if (gem.isEmpty()) c.warn(col, d.id, "/gem", "empty_gem", "gem adds nothing");
        if (!d.isEffectivelyStackable()) c.warn(col, d.id, "/gem", "gem_not_stackable", "a gem should be a stackable MATERIAL so it can sit in the bag");
    }
    c.ref(col, d.id, "/animationId", ContentCollection::ANIMATIONS, d.animationId, c.cat.animations.contains(d.animationId));
    if (d.paperdollTintHex.has_value() && !matchesColor6(*d.paperdollTintHex)) {
        c.error(col, d.id, "/paperdollTintHex", "invalid_color", "paperdollTintHex must look like #rrggbb");
    }
    for (const auto& [classId, hex] : d.paperdollClassTints) {
        c.ref(col, d.id, "/paperdollClassTints", ContentCollection::CLASSES, classId, c.cat.classes.contains(classId), false);
        if (!matchesColor6(hex)) c.error(col, d.id, "/paperdollClassTints/" + std::to_string(classId), "invalid_color", "paperdollClassTints colours must look like #rrggbb");
    }
    for (int cid : d.classReqIds) c.ref(col, d.id, "/classReqIds", ContentCollection::CLASSES, cid, c.cat.classes.contains(cid), false);
    for (const auto& [attrId, v] : d.attributeReq) { (void)v; if (!c.hasAttribute(attrId)) c.error(col, d.id, "/attributeReq/" + attrId, "unknown_attribute", "Unknown attribute '" + attrId + "'"); }
    for (const auto& [attrId, v] : d.attributeBonuses) { (void)v; if (!c.hasAttribute(attrId)) c.error(col, d.id, "/attributeBonuses/" + attrId, "unknown_attribute", "Unknown attribute '" + attrId + "'"); }
    for (const auto& [vitalId, v] : d.vitalMaxBonuses) { (void)v; if (!c.hasVital(vitalId)) c.error(col, d.id, "/vitalMaxBonuses/" + vitalId, "unknown_vital", "Unknown vital '" + vitalId + "'"); }
    for (const auto& [vitalId, v] : d.restore) { (void)v; if (!c.hasVital(vitalId)) c.error(col, d.id, "/restore/" + vitalId, "unknown_vital", "Unknown vital '" + vitalId + "'"); }
}

void validateNpc(Collector& c, const content::NpcDefinition& n) {
    const auto col = ContentCollection::NPCS;
    c.common(col, n.id, n.name, n.schemaVersion);
    const auto* life = c.lifeVital();
    const int64_t lifeHp = (life && n.vitals.contains(life->id)) ? n.vitals.at(life->id) : 0;
    if (lifeHp < 1) c.error(col, n.id, std::string("/vitals/") + (life ? life->id : std::string("hp")), "out_of_range", "Life vital must be >= 1");
    if (n.level < 1) c.error(col, n.id, "/level", "out_of_range", "level must be >= 1");
    if (n.footprintWidth < 1 || n.footprintWidth > 8) c.error(col, n.id, "/footprintWidth", "out_of_range", "footprintWidth must be 1 to 8");
    if (n.footprintHeight < 1 || n.footprintHeight > 8) c.error(col, n.id, "/footprintHeight", "out_of_range", "footprintHeight must be 1 to 8");
    c.ref(col, n.id, "/shopId", ContentCollection::SHOPS, n.shopId, c.cat.shops.contains(n.shopId));
    c.ref(col, n.id, "/eventId", ContentCollection::EVENTS, n.eventId, c.cat.events.contains(n.eventId));
    c.ref(col, n.id, "/animationId", ContentCollection::ANIMATIONS, n.animationId, c.cat.animations.contains(n.animationId));
    if (n.behavior == content::NpcBehavior::SHOPKEEPER && n.shopId == 0) c.error(col, n.id, "/shopId", "missing_required", "SHOPKEEPER NPC needs a shopId");
    if (n.behavior == content::NpcBehavior::QUEST_GIVER && n.eventId == 0) c.warn(col, n.id, "/eventId", "missing_required", "QUEST_GIVER NPC has no eventId");
    if (!n.guildWarRole.empty() && !game::GuildWarDefinition::isValidRole(n.guildWarRole)) {
        c.error(col, n.id, "/guildWarRole", "invalid_value", "guildWarRole must be blank, POLE or GATE");
    }
    for (size_t i = 0; i < n.spellIds.size(); ++i) {
        c.ref(col, n.id, "/spellIds/" + std::to_string(i), ContentCollection::SPELLS, n.spellIds[i], c.cat.spells.contains(n.spellIds[i]), false);
    }
    if (n.pet.has_value()) {
        const auto& p = *n.pet;
        if (n.behavior != content::NpcBehavior::FRIENDLY_ROAM) c.error(col, n.id, "/behavior", "pet_not_friendly", "A pet NPC must have behavior FRIENDLY_ROAM so nothing attacks it");
        if (p.maxLevel < 1 || p.maxLevel > 99) c.error(col, n.id, "/pet/maxLevel", "out_of_range", "maxLevel must be 1 to 99");
        if (p.xpPerLevel < 1 || p.xpPerLevel > 1'000'000) c.error(col, n.id, "/pet/xpPerLevel", "out_of_range", "xpPerLevel must be 1 to 1000000");
        if (p.xpSharePercent < 0 || p.xpSharePercent > 1000) c.error(col, n.id, "/pet/xpSharePercent", "out_of_range", "xpSharePercent must be 0 to 1000");
        if (p.damagePerLevelPercent < 0 || p.damagePerLevelPercent > 1000) c.error(col, n.id, "/pet/damagePerLevelPercent", "out_of_range", "damagePerLevelPercent must be 0 to 1000");
        if (p.followDistance < 1 || p.followDistance > 10) c.error(col, n.id, "/pet/followDistance", "out_of_range", "followDistance must be 1 to 10");
    }
    if (n.aura.has_value()) {
        using A = content::NpcAura;
        const auto& a = *n.aura;
        if (a.style != A::kStyleGlyphRings && a.style != A::kStyleHalo && a.style != A::kStylePortalGate) {
            c.error(col, n.id, "/aura/style", "unknown_style", "style must be one of glyph_rings, halo, portal_gate");
        }
        if (!matchesColor6(a.colorHex)) c.error(col, n.id, "/aura/colorHex", "invalid_color", "Expected #RRGGBB, got '" + a.colorHex + "'");
        if (a.radiusPixels < A::kMinRadius || a.radiusPixels > A::kMaxRadius) c.error(col, n.id, "/aura/radiusPixels", "out_of_range", "radiusPixels must be 8 to 256");
        if (a.rings < A::kMinRings || a.rings > A::kMaxRings) c.error(col, n.id, "/aura/rings", "out_of_range", "rings must be 1 to 4");
        if (a.glyphsPerRing < A::kMinGlyphs || a.glyphsPerRing > A::kMaxGlyphs) c.error(col, n.id, "/aura/glyphsPerRing", "out_of_range", "glyphsPerRing must be 3 to 48");
        if (a.turnMillis < A::kMinTurnMillis || a.turnMillis > A::kMaxTurnMillis) c.error(col, n.id, "/aura/turnMillis", "out_of_range", "turnMillis must be 500 to 120000");
    }
    if (n.companion.has_value()) {
        const auto& cp = *n.companion;
        if (n.behavior != content::NpcBehavior::FRIENDLY_ROAM) c.error(col, n.id, "/behavior", "companion_not_friendly", "A companion NPC must have behavior FRIENDLY_ROAM so nothing attacks it");
        if (n.pet.has_value()) c.error(col, n.id, "/companion", "pet_and_companion", "An NPC cannot be both a pet and a companion");
        if (cp.followDistance < 1 || cp.followDistance > 10) c.error(col, n.id, "/companion/followDistance", "out_of_range", "followDistance must be 1 to 10");
        if (cp.engageRangeTiles < 0 || cp.engageRangeTiles > 16) c.error(col, n.id, "/companion/engageRangeTiles", "out_of_range", "engageRangeTiles must be 0 to 16");
        if (cp.attackRangeTiles < 1 || cp.attackRangeTiles > 10) c.error(col, n.id, "/companion/attackRangeTiles", "out_of_range", "attackRangeTiles must be 1 to 10");
        if (cp.damagePerOwnerLevelPercent < 0 || cp.damagePerOwnerLevelPercent > 1000) c.error(col, n.id, "/companion/damagePerOwnerLevelPercent", "out_of_range", "damagePerOwnerLevelPercent must be 0 to 1000");
        if (cp.regroupTiles < 4 || cp.regroupTiles > 40) c.error(col, n.id, "/companion/regroupTiles", "out_of_range", "regroupTiles must be 4 to 40");
        if (cp.attackAnimationId != 0) c.ref(col, n.id, "/companion/attackAnimationId", ContentCollection::ANIMATIONS, cp.attackAnimationId, c.cat.animations.contains(cp.attackAnimationId));
    }
    if (n.encounter.has_value()) {
        const auto& enc = *n.encounter;
        if (enc.phases.empty()) c.error(col, n.id, "/encounter/phases", "missing_required", "A boss encounter needs at least one phase");
        if (enc.lockoutTicks < 0) c.error(col, n.id, "/encounter/lockoutTicks", "out_of_range", "lockoutTicks must be 0 or more");
        if (enc.enrageAfterTicks < 0 || enc.enrageAfterTicks > 720000) c.error(col, n.id, "/encounter/enrageAfterTicks", "out_of_range", "enrageAfterTicks must be 0 (never) to 720000 (ten hours)");
        if (enc.enrageAttackPercent < 10 || enc.enrageAttackPercent > 1000) c.error(col, n.id, "/encounter/enrageAttackPercent", "out_of_range", "enrageAttackPercent must be 10 to 1000");
        if (enc.enrageMoveSpeedPercent < 10 || enc.enrageMoveSpeedPercent > 1000) c.error(col, n.id, "/encounter/enrageMoveSpeedPercent", "out_of_range", "enrageMoveSpeedPercent must be 10 to 1000");
        int previous = INT_MAX;
        for (size_t pi = 0; pi < enc.phases.size(); ++pi) {
            const auto& ph = enc.phases[pi];
            const std::string p = "/encounter/phases/" + std::to_string(pi);
            if (ph.fromLifePercent < 1 || ph.fromLifePercent > 100) c.error(col, n.id, p + "/fromLifePercent", "out_of_range", "fromLifePercent must be 1 to 100");
            if (ph.fromLifePercent >= previous) c.error(col, n.id, p + "/fromLifePercent", "phase_order", "Phases must go down in life percent (each lower than the one before)");
            previous = ph.fromLifePercent;
            if (ph.attackPercent < 10 || ph.attackPercent > 1000) c.error(col, n.id, p + "/attackPercent", "out_of_range", "attackPercent must be 10 to 1000");
            if (ph.moveSpeedPercent < 10 || ph.moveSpeedPercent > 1000) c.error(col, n.id, p + "/moveSpeedPercent", "out_of_range", "moveSpeedPercent must be 10 to 1000");
            for (size_t si = 0; si < ph.summonNpcIds.size(); ++si) {
                const int sid = ph.summonNpcIds[si];
                c.ref(col, n.id, p + "/summonNpcIds/" + std::to_string(si), ContentCollection::NPCS, sid, c.cat.npcs.contains(sid), false);
            }
            for (size_t ai = 0; ai < ph.abilities.size(); ++ai) {
                const auto& ab = ph.abilities[ai];
                const std::string ap = p + "/abilities/" + std::to_string(ai);
                c.ref(col, n.id, ap + "/spellId", ContentCollection::SPELLS, ab.spellId, c.cat.spells.contains(ab.spellId), false);
                if (ab.radiusTiles < 0 || ab.radiusTiles > 20) c.error(col, n.id, ap + "/radiusTiles", "out_of_range", "radiusTiles must be 0 to 20");
                if (ab.windUpTicks < 1 || ab.windUpTicks > 2000) c.error(col, n.id, ap + "/windUpTicks", "out_of_range", "windUpTicks must be 1 to 2000");
                if (ab.cooldownTicks < 1 || ab.cooldownTicks > 100000) c.error(col, n.id, ap + "/cooldownTicks", "out_of_range", "cooldownTicks must be 1 to 100000");
            }
        }
    }
    for (size_t i = 0; i < n.drops.size(); ++i) {
        const auto& d = n.drops[i];
        c.itemRef(col, n.id, "/drops/" + std::to_string(i) + "/itemId", d.itemId, false);
        if (d.chancePerMillion < 0 || d.chancePerMillion > 1'000'000) c.error(col, n.id, "/drops/" + std::to_string(i) + "/chancePerMillion", "out_of_range", "chancePerMillion must be 0..1000000");
        if (d.chanceBasisPoints < 0 || d.chanceBasisPoints > 10000) c.error(col, n.id, "/drops/" + std::to_string(i) + "/chanceBasisPoints", "out_of_range", "chanceBasisPoints must be 0..10000");
        if (d.minAmount < 1 || d.maxAmount < d.minAmount) c.error(col, n.id, "/drops/" + std::to_string(i), "out_of_range", "Require 1 <= minAmount <= maxAmount");
    }
    for (const auto& [attrId, v] : n.attributes) { (void)v; if (!c.hasAttribute(attrId)) c.error(col, n.id, "/attributes/" + attrId, "unknown_attribute", "Unknown attribute '" + attrId + "'"); }
    for (const auto& [vitalId, v] : n.vitals) { (void)v; if (!c.hasVital(vitalId)) c.error(col, n.id, "/vitals/" + vitalId, "unknown_vital", "Unknown vital '" + vitalId + "'"); }
}

void validateSpell(Collector& c, const content::SpellDefinition& s) {
    const auto col = ContentCollection::SPELLS;
    c.common(col, s.id, s.name, s.schemaVersion);
    const auto* life = c.lifeVital();
    for (const auto& [vitalId, cost] : s.costs) {
        if (!c.hasVital(vitalId)) c.error(col, s.id, "/costs/" + vitalId, "unknown_vital", "Unknown vital '" + vitalId + "'");
        if (cost < 0) c.error(col, s.id, "/costs/" + vitalId, "out_of_range", "Cost must be >= 0");
        if (life && vitalId == life->id) c.error(col, s.id, "/costs/" + vitalId, "invalid_cost", "Spell costs may not name the life vital");
    }
    if (s.cooldownTicks < 0 || s.castTimeTicks < 0) c.error(col, s.id, "/cooldownTicks", "out_of_range", "Timings must be >= 0");
    if (s.targetType == content::SpellTargetType::WARP) {
        auto mit = c.cat.maps.find(s.warpMapId);
        if (mit == c.cat.maps.end()) c.mapLink(col, s.id, "/warpMapId", s.warpMapId, "Warp spell");
        else if (!mit->second.isInBounds(s.warpX, s.warpY)) c.error(col, s.id, "/warpX", "out_of_bounds", "Warp target outside map " + std::to_string(mit->second.id));
    }
    if ((s.targetType == content::SpellTargetType::AOE_SELF_CENTERED ||
         s.targetType == content::SpellTargetType::AOE_TARGET_CENTERED ||
         s.targetType == content::SpellTargetType::GROUND_AOE) && s.aoeRadiusTiles < 1) {
        c.warn(col, s.id, "/aoeRadiusTiles", "suspicious_value", "AoE spell has radius " + std::to_string(s.aoeRadiusTiles));
    }
    if (s.groupTarget && s.targetType != content::SpellTargetType::SELF) c.error(col, s.id, "/groupTarget", "invalid_value", "groupTarget only works on SELF spells");
    if (s.cleanses && s.targetType != content::SpellTargetType::SELF) c.error(col, s.id, "/cleanses", "invalid_value", "cleanses only works on SELF spells");
    c.ref(col, s.id, "/animationId", ContentCollection::ANIMATIONS, s.animationId, c.cat.animations.contains(s.animationId));
    for (int cid : s.classReqIds) c.ref(col, s.id, "/classReqIds", ContentCollection::CLASSES, cid, c.cat.classes.contains(cid), false);
}

void validateShop(Collector& c, const content::ShopDefinition& s) {
    const auto col = ContentCollection::SHOPS;
    c.common(col, s.id, s.name, s.schemaVersion);
    if (s.buyRatePercent < 0 || s.sellRatePercent < 0) c.error(col, s.id, "/buyRatePercent", "out_of_range", "Rates must be >= 0");
    c.itemRef(col, s.id, "/currencyItemId", s.currencyItemId, false);
    for (size_t i = 0; i < s.entries.size(); ++i) {
        const auto& e = s.entries[i];
        c.itemRef(col, s.id, "/entries/" + std::to_string(i) + "/itemId", e.itemId, false);
        c.itemRef(col, s.id, "/entries/" + std::to_string(i) + "/currencyItemId", e.currencyItemId, false);
        if (e.amount < 1) c.error(col, s.id, "/entries/" + std::to_string(i) + "/amount", "out_of_range", "amount must be >= 1");
    }
}

void validateResource(Collector& c, const content::ResourceDefinition& r) {
    const auto col = ContentCollection::RESOURCES;
    c.common(col, r.id, r.name, r.schemaVersion);
    c.itemRef(col, r.id, "/rewardItemId", r.rewardItemId, false);
    if (r.minYield < 1 || r.maxYield < r.minYield) c.error(col, r.id, "/maxYield", "out_of_range", "Require 1 <= minYield <= maxYield");
    if (r.maxHealth < 1) c.error(col, r.id, "/maxHealth", "out_of_range", "maxHealth must be >= 1");
    c.ref(col, r.id, "/animationId", ContentCollection::ANIMATIONS, r.animationId, c.cat.animations.contains(r.animationId));
}

void validateRecipe(Collector& c, const content::RecipeDefinition& r) {
    const auto col = ContentCollection::RECIPES;
    c.common(col, r.id, r.name, r.schemaVersion);
    c.itemRef(col, r.id, "/outputItemId", r.outputItemId, false);
    if (r.outputAmount < 1) c.error(col, r.id, "/outputAmount", "out_of_range", "outputAmount must be >= 1");
    if (r.ingredients.empty()) c.warn(col, r.id, "/ingredients", "empty_list", "Recipe has no ingredients");
    for (size_t i = 0; i < r.ingredients.size(); ++i) {
        c.itemRef(col, r.id, "/ingredients/" + std::to_string(i) + "/itemId", r.ingredients[i].itemId, false);
        if (r.ingredients[i].amount < 1) c.error(col, r.id, "/ingredients/" + std::to_string(i) + "/amount", "out_of_range", "amount must be >= 1");
    }
}

void validateQuest(Collector& c, const event::QuestDefinition& q) {
    const auto col = ContentCollection::QUESTS;
    c.common(col, q.id, q.name, q.schemaVersion);
    if (q.objectives.empty()) c.warn(col, q.id, "/objectives", "empty_list", "Quest has no objectives");
    if (q.cooldownTicks < 0) c.error(col, q.id, "/cooldownTicks", "out_of_range", "cooldownTicks must be >= 0");
    if (q.cooldownTicks > 0 && !q.repeatable) c.error(col, q.id, "/cooldownTicks", "needs_repeatable", "cooldownTicks only applies to a repeatable quest");
    for (int pid : q.prerequisiteQuestIds) {
        if (pid == q.id) c.error(col, q.id, "/prerequisiteQuestIds", "self_reference", "Quest cannot require itself");
        else c.ref(col, q.id, "/prerequisiteQuestIds", ContentCollection::QUESTS, pid, c.cat.quests.contains(pid), false);
    }
    for (size_t i = 0; i < q.objectives.size(); ++i) {
        const auto& o = q.objectives[i];
        const std::string p = "/objectives/" + std::to_string(i) + "/targetId";
        if (o.requiredCount < 1) c.error(col, q.id, "/objectives/" + std::to_string(i) + "/requiredCount", "out_of_range", "requiredCount must be >= 1");
        switch (o.type) {
            case event::QuestObjectiveType::KILL_NPC:
            case event::QuestObjectiveType::TALK_TO_NPC:
                c.ref(col, q.id, p, ContentCollection::NPCS, o.targetId, c.cat.npcs.contains(o.targetId), false);
                break;
            case event::QuestObjectiveType::COLLECT_ITEM:
                c.itemRef(col, q.id, p, o.targetId, false);
                break;
            case event::QuestObjectiveType::HARVEST_RESOURCE:
                c.ref(col, q.id, p, ContentCollection::RESOURCES, o.targetId, c.cat.resources.contains(o.targetId), false);
                break;
            case event::QuestObjectiveType::CRAFT_RECIPE:
                c.ref(col, q.id, p, ContentCollection::RECIPES, o.targetId, c.cat.recipes.contains(o.targetId), false);
                break;
            case event::QuestObjectiveType::VISIT_MAP:
                c.ref(col, q.id, p, ContentCollection::MAPS, o.targetId, c.cat.maps.contains(o.targetId), false);
                break;
        }
    }
    for (size_t i = 0; i < q.reward.items.size(); ++i) {
        c.itemRef(col, q.id, "/reward/items/" + std::to_string(i) + "/itemId", q.reward.items[i].itemId, false);
    }
    c.ref(col, q.id, "/reward/teachSpellId", ContentCollection::SPELLS, q.reward.teachSpellId, c.cat.spells.contains(q.reward.teachSpellId));
}

void validateAnimation(Collector& c, const content::AnimationDefinition& a) {
    const auto col = ContentCollection::ANIMATIONS;
    c.common(col, a.id, a.name, a.schemaVersion);
    if (a.frameCount < 1) c.error(col, a.id, "/frameCount", "out_of_range", "frameCount must be >= 1");
    if (a.frameDurationMs < 1) c.error(col, a.id, "/frameDurationMs", "out_of_range", "frameDurationMs must be >= 1");
}

void validateTileset(Collector& c, const map::TilesetDefinition& t) {
    const auto col = ContentCollection::TILESETS;
    c.common(col, t.id, t.name, t.schemaVersion);
    constexpr int maxSpan = map::TilesetDefinition::kMaxSpan;
    if (!t.defaultMaterial.empty() && !matchesTileName(t.defaultMaterial)) {
        c.error(col, t.id, "/defaultMaterial", "invalid_name", "defaultMaterial must be lowercase letters, digits and _ (1..32), got '" + t.defaultMaterial + "'");
    }
    for (size_t i = 0; i < t.tiles.size(); ++i) {
        const auto& p = t.tiles[i];
        const std::string at = "/tiles/" + std::to_string(i);
        if (p.x < 0 || p.y < 0) c.error(col, t.id, at + "/x", "out_of_range", "x and y must be >= 0 (got " + std::to_string(p.x) + ", " + std::to_string(p.y) + ")");
        if (p.width < 1 || p.width > maxSpan || p.height < 1 || p.height > maxSpan) {
            c.error(col, t.id, at + "/width", "out_of_range", "width and height must be 1.." + std::to_string(maxSpan) + " (got " + std::to_string(p.width) + "x" + std::to_string(p.height) + ")");
        }
        if (p.material.has_value() && !matchesTileName(*p.material)) {
            c.error(col, t.id, at + "/material", "invalid_name", "material must be lowercase letters, digits and _ (1..32), got '" + *p.material + "'");
        }
        for (size_t j = 0; j < p.tags.size(); ++j) {
            if (!matchesTileName(p.tags[j])) {
                c.error(col, t.id, at + "/tags/" + std::to_string(j), "invalid_name", "tag must be lowercase letters, digits and _ (1..32), got '" + p.tags[j] + "'");
            }
        }
        if (p.animationFrames.has_value() && (*p.animationFrames < 1 || *p.animationFrames > map::TileAnimation::kMaxFrames)) {
            c.error(col, t.id, at + "/animationFrames", "out_of_range", "animationFrames must be 1.." + std::to_string(map::TileAnimation::kMaxFrames));
        }
        if (p.animationSpeedMs.has_value() && (*p.animationSpeedMs < map::TileAnimation::kMinSpeedMs || *p.animationSpeedMs > map::TileAnimation::kMaxSpeedMs)) {
            c.error(col, t.id, at + "/animationSpeedMs", "out_of_range", "animationSpeedMs must be " + std::to_string(map::TileAnimation::kMinSpeedMs) + ".." + std::to_string(map::TileAnimation::kMaxSpeedMs));
        }
        if (p.animationFrameStep.has_value() && (*p.animationFrameStep < 1 || *p.animationFrameStep > map::TileAnimation::kMaxFrameStep)) {
            c.error(col, t.id, at + "/animationFrameStep", "out_of_range", "animationFrameStep must be 1.." + std::to_string(map::TileAnimation::kMaxFrameStep));
        }
        if (p.moveCost.has_value() && (*p.moveCost < 1 || *p.moveCost > 16)) {
            c.error(col, t.id, at + "/moveCost", "out_of_range", "moveCost must be 1..16");
        }
        constexpr int maxBase = map::TileProperties::kMaxStandeeBasePx;
        if (p.standeeBasePx.has_value() && (*p.standeeBasePx < 0 || *p.standeeBasePx > maxBase)) {
            c.error(col, t.id, at + "/standeeBasePx", "out_of_range", "standeeBasePx must be 0.." + std::to_string(maxBase));
        }
        const bool moves = p.animationFrames.value_or(1) > 1;
        if (p.standeeBasePx.has_value() && moves && p.animationFrameStep.value_or(p.width) < p.width) {
            c.error(col, t.id, at + "/animationFrameStep", "overlapping_frames", "The frames of a standee " + std::to_string(p.width) + " tiles wide must be at least that far apart");
        }
        if (p.animationSpread && (!p.standeeBasePx.has_value() || !moves)) {
            c.warn(col, t.id, at + "/animationSpread", "no_effect", "animationSpread needs standeeBasePx and animationFrames above 1 on the same entry");
        }
        if (!p.standeeTurns.empty()) {
            constexpr int maxTurns = map::TileProperties::kMaxStandeeTurns;
            if (!p.standeeBasePx.has_value()) c.error(col, t.id, at + "/standeeTurns", "not_a_standee", "standeeTurns needs standeeBasePx on the same entry");
            if (static_cast<int>(p.standeeTurns.size()) > maxTurns) c.error(col, t.id, at + "/standeeTurns", "out_of_range", "standeeTurns holds at most " + std::to_string(maxTurns) + " views");
            for (size_t j = 0; j < p.standeeTurns.size(); ++j) {
                const auto& v = p.standeeTurns[j];
                bool found = false;
                auto tsIt = c.cat.tilesets.find(v.tilesetId);
                if (tsIt != c.cat.tilesets.end()) {
                    for (const auto& tp : tsIt->second.tiles) {
                        if (tp.x == v.x && tp.y == v.y && tp.standeeBasePx.has_value()) { found = true; break; }
                    }
                }
                if (!found) {
                    c.error(col, t.id, at + "/standeeTurns/" + std::to_string(j), "missing_reference",
                            "Tileset " + std::to_string(v.tilesetId) + " has no standee entry at (" + std::to_string(v.x) + ", " + std::to_string(v.y) + ")");
                }
            }
        }
        if (!p.blocks.has_value() && !p.material.has_value() && !p.flat.has_value() &&
            !p.animationFrames.has_value() && !p.animationSpeedMs.has_value() && !p.animationFrameStep.has_value() &&
            p.tags.empty() && !p.moveCost.has_value() && !p.standeeBasePx.has_value()) {
            c.warn(col, t.id, at, "empty_entry", "This entry sets no property");
        }
    }
    std::set<std::string> autotileNames;
    for (size_t i = 0; i < t.autotiles.size(); ++i) {
        const auto& a = t.autotiles[i];
        for (const auto& [field, msg] : map::Autotiler::problems(a)) {
            c.error(col, t.id, "/autotiles/" + std::to_string(i) + "/" + field, "invalid_autotile", msg);
        }
        if (!autotileNames.insert(a.name).second) {
            c.error(col, t.id, "/autotiles/" + std::to_string(i) + "/name", "duplicate_autotile", "Two autotiles in this tileset are named '" + a.name + "'");
        }
    }
}

} // namespace morgana::domain::validation::detail
