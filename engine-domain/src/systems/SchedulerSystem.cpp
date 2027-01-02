#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

int64_t oneShotMillis(const game::ScheduledOneShot& shot) {
    return game::UtcScheduleCalendar::parseIso(shot.def.at).value_or(0);
}

struct DueItem {
    int64_t at = 0;
    game::ScheduleDefinition def;
    sim::ScheduleTrigger trigger;
};

void deliver(
    sim::WorldSimulation& sim,
    const game::ScheduleDefinition& def,
    const sim::ScheduleTrigger& trigger,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const std::string& tmpl = (trigger.phase == sim::SchedulePhase::WARNING) ? def.warningMessage : def.fireMessage;
    bool blank = true;
    for (char c : tmpl) {
        if (!std::isspace(static_cast<unsigned char>(c))) { blank = false; break; }
    }
    if (!blank) {
        std::string text = replaceAll(tmpl, "{name}", trigger.name);
        text = replaceAll(std::move(text), "{remaining}", game::ScheduleRules::describeDuration(trigger.secondsBefore));
        out.push_back(sim::ev::ChatEmitted{
            "GLOBAL", 0, "SYSTEM", "SYSTEM", std::nullopt,
            std::move(text), false, def.messageColorHex, "INFO"
        });
    }
    sim.notifySchedule(trigger, out);
}

void collectSchedule(
    const sim::WorldSimulation& sim,
    const game::ScheduleDefinition& def,
    bool recurring,
    const std::map<std::string, std::string>& data,
    int64_t cursor,
    int64_t now,
    std::vector<DueItem>& into
) {
    const int64_t grace = static_cast<int64_t>(def.lateGraceSeconds) * 1000LL;
    std::vector<int> warnings = def.warningsSeconds;
    std::sort(warnings.begin(), warnings.end(), std::greater<int>());
    const int64_t lookahead = warnings.empty() ? 0LL : (static_cast<int64_t>(warnings.front()) * 1000LL);
    const int64_t lower = std::max(cursor, now - grace - 1);
    int64_t lastFired = 0;
    if (auto lit = sim.scheduleLastFired.find(def.id); lit != sim.scheduleLastFired.end()) lastFired = lit->second;

    const auto& cal = sim.scheduleCalendar ? *sim.scheduleCalendar : game::UtcScheduleCalendar::instance();
    for (const int64_t occ : cal.occurrences(def, lower, now + lookahead)) {
        if (occ <= now) {
            if (occ > cursor && occ > lastFired && now - occ <= grace) {
                sim::ScheduleTrigger trig;
                trig.scheduleId = def.id;
                trig.name = def.displayName();
                trig.phase = sim::SchedulePhase::FIRE;
                trig.secondsBefore = 0;
                trig.occurrenceMillis = occ;
                trig.recurring = recurring;
                trig.data = data;
                into.push_back(DueItem{occ, def, std::move(trig)});
            }
        } else {
            int bestSeconds = -1;
            for (const int s : warnings) {
                const int64_t warnAt = occ - static_cast<int64_t>(s) * 1000LL;
                if (warnAt > cursor && warnAt <= now) {
                    if (bestSeconds < 0 || s < bestSeconds) bestSeconds = s;
                }
            }
            if (bestSeconds >= 0) {
                sim::ScheduleTrigger trig;
                trig.scheduleId = def.id;
                trig.name = def.displayName();
                trig.phase = sim::SchedulePhase::WARNING;
                trig.secondsBefore = bestSeconds;
                trig.occurrenceMillis = occ;
                trig.recurring = recurring;
                trig.data = data;
                into.push_back(DueItem{occ - static_cast<int64_t>(bestSeconds) * 1000LL, def, std::move(trig)});
            }
        }
    }
}

std::vector<DueItem> collectDue(const sim::WorldSimulation& sim, int64_t cursor, int64_t now) {
    std::vector<DueItem> found;
    for (const auto& def : sim.game.definition().schedules) {
        if (def.enabled) {
            collectSchedule(sim, def, def.kind != game::ScheduleKind::ONCE, {}, cursor, now, found);
        }
    }
    for (const auto& [_, shot] : sim.scheduleOneShots) {
        collectSchedule(sim, shot.def, false, shot.data, cursor, now, found);
    }
    std::sort(found.begin(), found.end(), [](const DueItem& a, const DueItem& b) {
        if (a.at != b.at) return a.at < b.at;
        const int pa = (a.trigger.phase == sim::SchedulePhase::WARNING) ? 0 : 1;
        const int pb = (b.trigger.phase == sim::SchedulePhase::WARNING) ? 0 : 1;
        if (pa != pb) return pa < pb;
        return a.trigger.secondsBefore > b.trigger.secondsBefore;
    });
    return found;
}

class SchedulerSystemImpl final
    : public sim::WallClockListener,
      public sim::ChatCommandHandler,
      public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::SCHEDULER);
    }

    void onWallClock(sim::WorldSimulation& sim, int64_t nowMillis, std::vector<sim::WorldSimulationEvent>& out) override {
        const int64_t cursor = sim.scheduleCursorMillis;
        if (cursor <= 0) {
            sim.scheduleCursorMillis = nowMillis;
            return;
        }
        if (nowMillis <= cursor) return;

        auto due = collectDue(sim, cursor, nowMillis);
        sim.scheduleCursorMillis = nowMillis;
        for (const auto& item : due) {
            if (item.trigger.phase == sim::SchedulePhase::FIRE) {
                sim.scheduleLastFired[item.trigger.scheduleId] = item.trigger.occurrenceMillis;
            }
            deliver(sim, item.def, item.trigger, out);
        }
        std::vector<std::string> finished;
        for (const auto& [id, shot] : sim.scheduleOneShots) {
            if (oneShotMillis(shot) <= nowMillis) finished.push_back(id);
        }
        for (const auto& id : finished) {
            sim.scheduleOneShots.erase(id);
            sim.scheduleLastFired.erase(id);
        }
    }

    bool handle(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::vector<std::string>& parts,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "schedule") return false;
        const std::string sub = parts.size() > 1 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "list" || sub == "next") {
            const int64_t now = sim.wallClockMillis;
            std::vector<game::ScheduleDefinition> defs;
            for (const auto& d : sim.game.definition().schedules) {
                if (d.enabled) defs.push_back(d);
            }
            for (const auto& [_, shot] : sim.scheduleOneShots) defs.push_back(shot.def);
            if (defs.empty()) {
                out.push_back(sim.tellPlayer(player, "Nothing is scheduled.", "INFO"));
                return true;
            }
            if (now <= 0) {
                out.push_back(sim.tellPlayer(player, "The schedule clock has not started yet.", "INFO"));
                return true;
            }
            out.push_back(sim.tellPlayer(player, "Upcoming:", "INFO"));
            const auto& cal = sim.scheduleCalendar ? *sim.scheduleCalendar : game::UtcScheduleCalendar::instance();
            for (const auto& def : defs) {
                const auto nxt = cal.next(def, now);
                const std::string line = !nxt.has_value()
                    ? (def.displayName() + ": nothing coming up")
                    : (def.displayName() + ": in " + game::ScheduleRules::describeDuration((*nxt - now) / 1000) +
                       " (" + cal.describeLocal(def, *nxt) + ")");
                out.push_back(sim.tellPlayer(player, line, "INFO"));
            }
        } else if (sub == "fire") {
            if (!access::hasPermission(player.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) return true;
            const std::string id = parts.size() > 2 ? parts[2] : "";
            const game::ScheduleDefinition* found = nullptr;
            std::map<std::string, std::string> shotData;
            for (const auto& d : sim.game.definition().schedules) {
                if (d.id == id) { found = &d; break; }
            }
            if (!found) {
                auto it = sim.scheduleOneShots.find(id);
                if (it != sim.scheduleOneShots.end()) {
                    found = &it->second.def;
                    shotData = it->second.data;
                }
            }
            if (id.empty() || !found) {
                std::string known;
                for (size_t i = 0; i < sim.game.definition().schedules.size(); ++i) {
                    if (i > 0) known += ", ";
                    known += sim.game.definition().schedules[i].id;
                }
                out.push_back(sim.tellPlayer(player, "Usage: /schedule fire <id>. Known ids: " + known, "WARN"));
                return true;
            }
            sim::ScheduleTrigger trig;
            trig.scheduleId = found->id;
            trig.name = found->displayName();
            trig.phase = sim::SchedulePhase::FIRE;
            trig.secondsBefore = 0;
            trig.occurrenceMillis = sim.wallClockMillis;
            trig.recurring = found->kind != game::ScheduleKind::ONCE;
            trig.data = std::move(shotData);
            deliver(sim, *found, trig, out);
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /schedule [list]  \xc2\xb7  /schedule fire <id> (staff)", "WARN"));
        }
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeSchedulerSystem() {
    static auto inst = std::make_shared<SchedulerSystemImpl>();
    return inst;
}

bool schedulerScheduleOnce(
    sim::WorldSimulation& sim,
    std::string_view id,
    int64_t atMillis,
    std::string_view name,
    const std::vector<int>& warningsSeconds,
    const std::map<std::string, std::string>& data,
    std::string_view warningMessage,
    std::string_view fireMessage
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::SCHEDULER))) return false;
    for (const auto& d : sim.game.definition().schedules) {
        if (d.id == id) return false;
    }
    if (sim.wallClockMillis <= 0 || atMillis <= sim.wallClockMillis) return false;
    game::ScheduleDefinition def;
    def.id = std::string(id);
    def.name = std::string(name);
    def.kind = game::ScheduleKind::ONCE;
    def.timezone = "UTC";
    def.at = game::UtcScheduleCalendar::formatIso(atMillis);
    def.warningsSeconds = warningsSeconds;
    std::sort(def.warningsSeconds.begin(), def.warningsSeconds.end(), std::greater<int>());
    def.warningsSeconds.erase(std::unique(def.warningsSeconds.begin(), def.warningsSeconds.end()), def.warningsSeconds.end());
    def.warningMessage = std::string(warningMessage);
    def.fireMessage = std::string(fireMessage);
    const auto& cal = sim.scheduleCalendar ? *sim.scheduleCalendar : game::UtcScheduleCalendar::instance();
    if (!game::ScheduleRules::structureProblems(def).empty() ||
        !cal.problems(def).empty()) {
        return false;
    }
    sim.scheduleOneShots[def.id] = game::ScheduledOneShot{std::move(def), data};
    return true;
}

} // namespace morgana::domain::systems
