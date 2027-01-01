#pragma once

#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptWorldView.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace morgana::domain::script {

struct ScriptPluginManifest {
    std::string moduleId;
    std::string id;
    std::string name;
    std::string version;
    std::string description;
    std::set<std::string> requiresModules;
    std::set<std::string> replaces;
};

struct ScriptRequirementSubject {
    std::string kind;
    int id = 0;
    std::string name;
    int levelReq = 0;
};

struct ScriptRequirementHook {
    std::string moduleId;
    std::function<std::optional<std::string>(const ScriptRequirementSubject&, const ScriptPlayerSnapshot&, ScriptWorldView&)> check;
};

struct ScriptFightHook {
    std::string moduleId;
    std::function<std::optional<bool>(const ScriptPlayerSnapshot&, const ScriptPlayerSnapshot&, ScriptWorldView&)> check;
};

struct ScriptVariantMultipliers {
    int attackPercent = 100;
    int moveSpeedPercent = 100;
};

struct ScriptMonsterHook {
    std::string moduleId;
    std::set<int> npcIds;
    std::function<bool(const ScriptNpcSnapshot&, ScriptWorldView&)> holdsStill;
    std::function<std::optional<ScriptVariantMultipliers>(const ScriptNpcSnapshot&, ScriptWorldView&)> variant;
    std::function<std::optional<std::string>(const ScriptNpcSnapshot&, ScriptWorldView&)> retarget;
    std::function<std::vector<ScriptEffect>(const ScriptNpcSnapshot&, ScriptWorldView&)> step;
    std::function<bool(int, ScriptWorldView&)> mayBeElite;
    std::function<std::optional<int64_t>(int, ScriptWorldView&)> killLockoutTicks;

    bool covers(int npcId) const noexcept { return npcIds.empty() || npcIds.contains(npcId); }
};

struct ScriptTickStage {
    static constexpr std::string_view kAfterNpcs = "after_npcs";
    static constexpr std::string_view kAfterEvents = "after_events";
    static bool isValid(std::string_view s) noexcept { return s == kAfterNpcs || s == kAfterEvents; }
};

struct ScriptTickHook {
    std::string moduleId;
    std::string stage;
    int everyTicks = 1;
    std::function<std::vector<ScriptEffect>(ScriptWorldView&)> run;
};

struct ScriptItemSubject {
    int id = 0;
    std::string name;
    std::string type;
    int levelReq = 0;
};

struct ScriptItemUseResult {
    bool handled = false;
    std::vector<ScriptEffect> effects;
};

struct ScriptItemUseHook {
    std::string moduleId;
    std::set<int> itemIds;
    std::function<ScriptItemUseResult(const ScriptItemSubject&, const ScriptPlayerSnapshot&, int, ScriptWorldView&)> use;

    bool covers(int itemId) const noexcept { return itemIds.empty() || itemIds.contains(itemId); }
};

struct ScriptActivity {
    static bool isValid(std::string_view s) noexcept {
        return s == "move" || s == "attack" || s == "cast" || s == "use_item" || s == "trade";
    }
};

struct ScriptActionGateHook {
    std::string moduleId;
    std::set<std::string> activities;
    std::function<bool(const ScriptPlayerSnapshot&, std::string_view, ScriptWorldView&)> blocks;

    bool covers(std::string_view activity) const {
        return activities.empty() || activities.contains(std::string(activity));
    }
};

struct ScriptInterruptHook {
    std::string moduleId;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, ScriptWorldView&)> run;
};

struct ScriptSkillHit {
    int skillId = 0;
    std::string reaction;
    int mapId = 0;
    std::string instanceId;
    int npcId = 0;
    int tileX = 0;
    int tileY = 0;
    int damage = 0;
    bool crit = false;
    bool killed = false;
};

struct ScriptCombatObserverHook {
    std::string moduleId;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, ScriptWorldView&)> afterAttack;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, ScriptWorldView&)> afterStruck;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, const ScriptSkillHit&, ScriptWorldView&)> afterSkillHit;
};

struct ScriptScheduleTrigger {
    std::string scheduleId;
    std::string name;
    std::string phase;
    int secondsBefore = 0;
    int64_t occurrenceMillis = 0;
    bool recurring = false;
    std::map<std::string, std::string> data;
};

struct ScriptScheduleHook {
    std::string moduleId;
    std::set<std::string> scheduleIds;
    std::function<std::vector<ScriptEffect>(const ScriptScheduleTrigger&, ScriptWorldView&)> onWarning;
    std::function<std::vector<ScriptEffect>(const ScriptScheduleTrigger&, ScriptWorldView&)> onFire;

    bool covers(std::string_view id) const {
        return scheduleIds.empty() || scheduleIds.contains(std::string(id));
    }
};

struct ScriptObjectRequest {
    std::string kind;
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::optional<std::string> ownerId = std::nullopt;
};

struct ScriptObjectGateHook {
    std::string moduleId;
    std::set<std::string> kinds;
    std::function<std::optional<std::string>(const ScriptObjectRequest&, ScriptWorldView&)> check;

    bool covers(std::string_view kind) const {
        return kinds.empty() || kinds.contains(std::string(kind));
    }
};

struct ScriptObjectUseHook {
    std::string moduleId;
    std::set<std::string> kinds;
    std::function<std::optional<std::string>(const ScriptPlayerSnapshot&, const ScriptObjectSnapshot&, ScriptWorldView&)> gate;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, const ScriptObjectSnapshot&, ScriptWorldView&)> use;

    bool covers(std::string_view kind) const {
        return kinds.empty() || kinds.contains(std::string(kind));
    }
};

struct ScriptObjectTickHook {
    std::string moduleId;
    std::set<std::string> kinds;
    int intervalTicks = 20;
    std::function<std::vector<ScriptEffect>(const ScriptObjectSnapshot&, ScriptWorldView&)> onTick;

    bool covers(std::string_view kind) const {
        return kinds.empty() || kinds.contains(std::string(kind));
    }
};

struct ScriptNpcTalkHook {
    std::string moduleId;
    std::set<int> npcIds;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, const ScriptNpcSnapshot&, ScriptWorldView&)> talk;

    bool covers(int npcId) const noexcept { return npcIds.empty() || npcIds.contains(npcId); }
};

struct ScriptBossHook {
    std::string moduleId;
    std::set<int> npcIds;
    std::function<std::vector<ScriptEffect>(const ScriptNpcSnapshot&, int, ScriptWorldView&)> onPhase;
    std::function<std::vector<ScriptEffect>(const ScriptNpcSnapshot&, ScriptWorldView&)> onEnrage;

    bool covers(int npcId) const noexcept { return npcIds.empty() || npcIds.contains(npcId); }
};

struct ScriptKillHook {
    std::string moduleId;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, int64_t, ScriptWorldView&)> run;
};

struct ScriptWarpRequest {
    int mapId = 0;
    std::string mapName;
    int x = 0;
    int y = 0;
    bool instanced = false;
};

struct ScriptWarpRulingRefuse {
    std::optional<std::string> message = std::nullopt;
};

struct ScriptWarpRulingRedirect {
    int mapId = 0;
};

using ScriptWarpRuling = std::variant<ScriptWarpRulingRefuse, ScriptWarpRulingRedirect>;

struct ScriptWarpHook {
    std::string moduleId;
    std::function<std::optional<ScriptWarpRuling>(const ScriptPlayerSnapshot&, const ScriptWarpRequest&, ScriptWorldView&)> check;
};

struct ScriptEnterTileHook {
    std::string moduleId;
    std::set<int> mapIds;
    std::set<std::string> tags;
    std::function<std::vector<ScriptEffect>(const ScriptPlayerSnapshot&, const ScriptTileSnapshot&, ScriptWorldView&)> run;

    bool coversMap(int mapId, int contentMapId) const noexcept {
        return mapIds.empty() || mapIds.contains(mapId) || mapIds.contains(contentMapId);
    }

    bool coversTags(const std::set<std::string>& tileTags) const {
        if (tags.empty()) return true;
        for (const auto& t : tileTags) {
            if (tags.contains(t)) return true;
        }
        return false;
    }
};

struct ScriptUnitOrderHook {
    std::string moduleId;
    std::function<std::vector<ScriptEffect>(
        const ScriptPlayerSnapshot&,
        const std::vector<std::string>&,
        std::string_view,
        int,
        int,
        std::string_view,
        ScriptWorldView&
    )> onOrder;
};

} // namespace morgana::domain::script
