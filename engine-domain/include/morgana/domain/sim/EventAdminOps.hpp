#pragma once

#include "morgana/domain/sim/WorldSimulation.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::sim {

inline constexpr int kMaxEventSteps = 2000;
inline constexpr int kScriptEventId = 0;

// EventSystem.cpp
bool readSwitch(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& key, event::VariableScope scope);
void writeSwitch(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, bool value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
);
int readVariable(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& key, event::VariableScope scope);
void writeVariable(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, int value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
);
void writeStringVariable(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const std::string& key, const std::string& value, event::VariableScope scope, std::vector<WorldSimulationEvent>& out
);
std::string formatEventText(const WorldSimulation& sim, const entity::CharacterState& player, const std::string& raw);
std::pair<std::string, event::VariableScope> selfKey(
    const WorldSimulation& sim, const entity::CharacterState& player, const event::EventDefinition& ev, const std::string& key
);
const event::EventPage* resolveActiveEventPageImpl(
    WorldSimulation& sim, const entity::CharacterState& player, const event::EventDefinition& ev
);
void tickEventWaits(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
void moveNpcByEvent(
    WorldSimulation& sim, const entity::CharacterState& player, const event::cmd::MoveNpc& cmd, std::vector<WorldSimulationEvent>& out
);
bool eventConditionHolds(WorldSimulation& sim, const entity::CharacterState& player, const event::EventCondition& cond);
void finishPendingEventsOnDisconnect(WorldSimulation& sim, std::string_view characterId, std::vector<WorldSimulationEvent>& out);
std::vector<WorldSimulationEvent> selectDialogueChoiceImpl(WorldSimulation& sim, std::string_view characterId, int eventId, int choiceIndex);
std::vector<WorldSimulationEvent> submitTextInputImpl(
    WorldSimulation& sim, std::string_view characterId, int eventId, std::string_view value = "", bool cancelled = false
);

// EventCommands.cpp
void executeEventCommandsImpl(
    WorldSimulation& sim, std::string_view characterId, int eventId,
    const std::vector<event::EventCommand>& commands, std::vector<WorldSimulationEvent>& out
);
std::vector<WorldSimulationEvent> testEventCommandsImpl(
    WorldSimulation& sim, std::string_view editorCharacterId, int eventId,
    const std::vector<event::EventCommand>& commands
);
void runEventSteps(
    WorldSimulation& sim, std::string_view characterId, int eventId,
    const std::vector<std::vector<event::EventCommand>>& lists,
    std::vector<WorldSimulationEvent>& out,
    const std::vector<event::EventCommand>& root = {},
    bool disconnectDrain = false
);
void executeExtraEventCommand(
    WorldSimulation& sim, std::string_view characterId, const entity::CharacterState& player,
    const event::EventCommand& cmd, std::vector<WorldSimulationEvent>& out
);

// EventQuestAndTriggers.cpp
void checkQuestVisitMap(WorldSimulation& sim, const entity::CharacterState& player, int mapId, std::vector<WorldSimulationEvent>& out);
void advanceQuestProgress(
    WorldSimulation& sim, std::string_view characterId, event::QuestObjectiveType objectiveType,
    int targetId, int delta, std::vector<WorldSimulationEvent>& out
);
int effectiveObjectiveCount(
    const WorldSimulation& sim, const entity::CharacterState& player,
    const event::PlayerQuestState& state, const event::QuestDefinition& def, size_t index
);
void completeQuestIfEligible(WorldSimulation& sim, std::string_view characterId, int questId, std::vector<WorldSimulationEvent>& out);
void fireMapEntryEvents(WorldSimulation& sim, std::string_view characterId, std::vector<WorldSimulationEvent>& out);
void fireCommonEvents(
    WorldSimulation& sim, std::string_view characterId, event::CommonEventTrigger trigger,
    std::vector<WorldSimulationEvent>& out,
    const std::function<bool(std::string_view)>& filterMatch = {}
);
void tickTimedCommonEvents(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
void fireRegionEvents(
    WorldSimulation& sim, std::string_view characterId, int mapId,
    int oldX, int oldY, int newX, int newY, std::vector<WorldSimulationEvent>& out
);
void tickExtendedMapEvents(WorldSimulation& sim, std::vector<WorldSimulationEvent>& out);
void fireTriggerEvents(
    WorldSimulation& sim, int mapId, std::string_view playerId, event::EventTriggerType trigger,
    int matchId = 0, std::string_view matchTag = "", std::vector<WorldSimulationEvent>* out = nullptr
);
bool questReady(const WorldSimulation& sim, const event::QuestDefinition* def, const event::PlayerQuestState& state);

// AdminSystem.cpp
std::vector<WorldSimulationEvent> executeAdminSlashCommandImpl(
    WorldSimulation& sim, std::string_view adminCharacterId, std::string_view rawCommandLine
);
std::vector<WorldSimulationEvent> applyLiveMapEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const map::MapDefinition& updatedMap);
std::vector<WorldSimulationEvent> applyLiveItemEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const item::ItemDefinition& item);
std::vector<WorldSimulationEvent> applyLiveNpcEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::NpcDefinition& npc);
std::vector<WorldSimulationEvent> applyLiveSpellEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::SpellDefinition& spell);
std::vector<WorldSimulationEvent> applyLiveShopEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ShopDefinition& shop);
std::vector<WorldSimulationEvent> applyLiveResourceEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ResourceDefinition& resource);
std::vector<WorldSimulationEvent> applyLiveActionSkillEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ActionSkillDefinition& skill);
std::vector<WorldSimulationEvent> applyLiveWeaponSetEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::WeaponSetDefinition& weaponSet);
std::vector<WorldSimulationEvent> applyLiveClassEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::ClassDefinition& classDef);
std::vector<WorldSimulationEvent> applyLiveRecipeEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::RecipeDefinition& recipe);
std::vector<WorldSimulationEvent> applyLiveQuestEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::QuestDefinition& quest);
std::vector<WorldSimulationEvent> applyLiveEventEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::EventDefinition& ev);
std::vector<WorldSimulationEvent> applyLiveCommonEventEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const event::CommonEventDefinition& commonEv);
std::vector<WorldSimulationEvent> applyLiveTilesetEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const map::TilesetDefinition& tileset);
std::vector<WorldSimulationEvent> applyLiveAnimationEditImpl(WorldSimulation& sim, std::string_view editorCharacterId, const content::AnimationDefinition& animation);

} // namespace morgana::domain::sim
