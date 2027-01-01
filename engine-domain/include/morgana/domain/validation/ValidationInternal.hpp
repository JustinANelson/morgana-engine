#pragma once

#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::validation::detail {

inline constexpr int kContentSchemaCurrentVersion = 2;

bool isBlank(std::string_view sv) noexcept;
bool matchesHexColor6(std::string_view sv) noexcept;
bool matchesHexColor6Or8(std::string_view sv) noexcept;
bool matchesTrackId(std::string_view sv) noexcept;
bool matchesTileName(std::string_view sv) noexcept;
bool matchesSlotId(std::string_view sv) noexcept;

class Collector {
public:
    Collector(const ContentCatalog& catalog, const game::GameDefinition& gameDef)
        : cat(catalog), game(gameDef) {}

    const ContentCatalog& cat;
    const game::GameDefinition& game;
    std::vector<ContentIssue> issues;

    const map::WorldLayout& worldLayout();

    void error(ContentCollection col, int id, const std::string& pointer, const std::string& code, const std::string& msg);
    void warn(ContentCollection col, int id, const std::string& pointer, const std::string& code, const std::string& msg);

    void ref(ContentCollection col, int id, const std::string& pointer,
             ContentCollection target, int targetId, bool exists, bool optional = true);
    void mapLink(ContentCollection col, int id, const std::string& pointer,
                 int targetMapId, const std::string& what);
    void itemRef(ContentCollection col, int id, const std::string& pointer,
                 int itemId, bool optional = true);
    void common(ContentCollection col, int id, const std::string& name, int schemaVersion);

    bool hasAttribute(std::string_view attrId) const noexcept;
    bool hasVital(std::string_view vitalId) const noexcept;
    const game::VitalDefinition* lifeVital() const noexcept;

private:
    std::optional<map::WorldLayout> worldLayout_;
};

void validateMap(Collector& c, const map::MapDefinition& m);
void validateClass(Collector& c, const content::ClassDefinition& cls);
void validateItem(Collector& c, const item::ItemDefinition& item);
void validateNpc(Collector& c, const content::NpcDefinition& npc);
void validateSpell(Collector& c, const content::SpellDefinition& spell);
void validateShop(Collector& c, const content::ShopDefinition& shop);
void validateResource(Collector& c, const content::ResourceDefinition& resource);
void validateRecipe(Collector& c, const content::RecipeDefinition& recipe);
void validateQuest(Collector& c, const event::QuestDefinition& quest);
void validateEvent(Collector& c, const event::EventDefinition& ev);
void validateCommonEvent(Collector& c, const event::CommonEventDefinition& ce);
void validateAnimation(Collector& c, const content::AnimationDefinition& anim);
void validateActionSkill(Collector& c, const content::ActionSkillDefinition& skill);
void validateWeaponSet(Collector& c, const content::WeaponSetDefinition& set);
void validateTileset(Collector& c, const map::TilesetDefinition& tileset);

} // namespace morgana::domain::validation::detail
