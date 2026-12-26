#pragma once

#include <SDL3/SDL_stdinc.h>

#include <cstddef>
#include <string>
#include <vector>

#include "world/MapData.hpp"

struct AppContext;

/** What an item, attribute or spell is called and what it is for, in the player's words. Drawn from the game's own data only. */
namespace itemtext {

struct RarityStyle {
    std::string label;
    /** A plain item: shown without a quality line or a coloured frame. */
    bool plain = true;
    Uint8 r = 229, g = 231, b = 235;
};

/** The game's own name and colour of a quality level; the classic colours for a level its `loot.rarities` does not list. */
RarityStyle rarityStyle(const AppContext& ctx, const std::string& rarityId);

std::string attributeName(const AppContext& ctx, const std::string& id);
std::string vitalName(const AppContext& ctx, const std::string& id);

/** "Weapon", "Consumable", "Material"... */
std::string kindLabel(const morgana::world::ItemSummary& def);

/** What the player can do with it: where it is worn, who can wear it, what it restores, what it makes. One entry a line. */
std::vector<std::string> useHints(const AppContext& ctx, const morgana::world::ItemSummary& def);

/** The shortest useful fact for a list row: "ATK +12", "Restores 75 HP", or the kind. */
std::string shortFact(const AppContext& ctx, const morgana::world::ItemSummary& def, const morgana::protocol::InventorySlot* stack = nullptr);

/** What a piece's `+` levels add, already counted in its totals ("Upgrade +4 gives DEF +4"); empty when it has none. */
std::string plusLine(const morgana::world::GearTotals& totals, int plus);

/** "Equip" or "Use"; empty when pressing the button would do nothing. */
std::string actionLabel(const morgana::world::ItemSummary& def);

/** What a cast spends: "16 EN"; empty when it is free. */
std::string spellCost(const AppContext& ctx, const morgana::world::SpellSummary& spell);

/** Breaks text at spaces into lines of at most `maxChars`. */
std::vector<std::string> wrap(const std::string& text, std::size_t maxChars, std::size_t maxLines);

} // namespace itemtext
