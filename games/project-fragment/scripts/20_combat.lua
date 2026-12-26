-- Corruption, Rewrite, Static, and Link Attacks
local OS_APPS = shared.OS_APPS

local THEME_ELEMENTS, ITEM_NAMES, CORRUPTED, LIFE, REWRITE_RANGE, STATIC_PER_REWRITE = shared.THEME_ELEMENTS, shared.ITEM_NAMES, shared.CORRUPTED, shared.LIFE, shared.REWRITE_RANGE, shared.STATIC_PER_REWRITE
local STATIC_MAX, STATIC_BACKLASH_FROM, STATIC_DRAIN, PLAZA_MAP, VOLATILE_EXTRA_STATIC, LINK_MAX = shared.STATIC_MAX, shared.STATIC_BACKLASH_FROM, shared.STATIC_DRAIN, shared.PLAZA_MAP, shared.VOLATILE_EXTRA_STATIC, shared.LINK_MAX
local LINK_COLOR, CLASS_ANIMATION = shared.LINK_COLOR, shared.CLASS_ANIMATION
local CLEAN_FRAGMENT, VIRUS_CORE = shared.CLEAN_FRAGMENT, shared.VIRUS_CORE


do
    shared.update_rewrite_ready = function(player, world)
        local vars = player.variables or {}
        if shared.is_town(player.map_id) then
            if (vars.rewrite_ready or 0) ~= 0 then world.set_variable(player.id, "rewrite_ready", 0) end
            return
        end
        local ready = 0
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.is_alive and (npc.variant == CORRUPTED or (npc.npc_id >= 60 and npc.npc_id <= 64)) then
                if math.abs(npc.x - player.x) <= REWRITE_RANGE + 2 and math.abs(npc.y - player.y) <= REWRITE_RANGE + 2 then
                    if shared.life_percent(npc) <= shared.rewrite_threshold(npc) then ready = 1; break end
                end
            end
        end
        if (vars.rewrite_ready or 0) ~= ready then world.set_variable(player.id, "rewrite_ready", ready) end
    end
end

local function is_guardian(npc_id)
    return npc_id >= 60 and npc_id <= 64
end

local OVERDRIVE_CD = {}
local BOSS_STAGGERED = {}
local BOSS_PHASE50 = {}
local ACTIVE_LINKS = {} -- [player_id] = { open_until = tick, max_ticks = ticks }

local function clear_link_hud(world, player_id)
    ACTIVE_LINKS[player_id] = nil
    world.set_variable(player_id, "link_open", 0)
    world.set_variable(player_id, "link_timer", 0)
end
shared.clear_link_hud = clear_link_hud

local function prune_combat_caches(world)
    local live_players = {}
    for _, p in ipairs(world.players()) do live_players[p.id] = true end
    for pid, _ in pairs(ACTIVE_LINKS) do
        if not live_players[pid] then ACTIVE_LINKS[pid] = nil end
    end
    for id, exp in pairs(OVERDRIVE_CD) do
        if world.tick >= exp then OVERDRIVE_CD[id] = nil end
    end
    local boss_count = 0
    for _ in pairs(BOSS_STAGGERED) do boss_count = boss_count + 1 end
    if boss_count > 128 then
        local keep = {}
        for _, p in ipairs(world.players()) do
            if not shared.is_town(p.map_id) then
                for _, npc in ipairs(world.npcs_on_map(p.map_id)) do
                    if npc.is_alive and BOSS_STAGGERED[npc.instance_id] then
                        keep[npc.instance_id] = true
                    end
                end
            end
        end
        BOSS_STAGGERED = keep
    end
    local p50_count = 0
    for _ in pairs(BOSS_PHASE50) do p50_count = p50_count + 1 end
    if p50_count > 128 then
        local keep50 = {}
        for _, p in ipairs(world.players()) do
            if not shared.is_town(p.map_id) then
                for _, npc in ipairs(world.npcs_on_map(p.map_id)) do
                    if npc.is_alive and BOSS_PHASE50[npc.instance_id] then
                        keep50[npc.instance_id] = true
                    end
                end
            end
        end
        BOSS_PHASE50 = keep50
    end
end

local function maybe_boss_phase50(npc, player, world)
    if npc == nil or not npc.is_alive or not is_guardian(npc.npc_id) then return end
    if BOSS_PHASE50[npc.instance_id] then return end
    if shared.life_percent(npc) > 50 then return end
    BOSS_PHASE50[npc.instance_id] = true
    local id = npc.npc_id
    if id == 60 then
        local bmax = (npc.vitals and npc.vitals[LIFE] and npc.vitals[LIFE].max) or 920
        world.heal_npc(npc.map_id, npc.instance_id, math.floor(bmax * 0.05), LIFE)
        world.skill_effect(npc.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 64, 14)
        world.floating_text(npc.map_id, npc.x, npc.y - 2, "AEGIS PROTOCOL!", "info", "#FACC15")
        if player then world.send_message(player.id, "[Hall Sentinel] Aegis Protocol activated — armor hardened (+5% HP)!", "#FACC15") end
    elseif id == 61 then
        local bmax = (npc.vitals and npc.vitals[LIFE] and npc.vitals[LIFE].max) or 840
        world.heal_npc(npc.map_id, npc.instance_id, math.floor(bmax * 0.06), LIFE)
        if player then
            local pmax = player.max_hp or (player.vitals and player.vitals[LIFE] and player.vitals[LIFE].max) or 200
            local drain = math.max(8, math.floor(pmax * 0.08))
            world.damage_player(player.id, drain, LIFE)
            world.skill_effect(npc.map_id, "TETHER", npc.x, npc.y, player.x, player.y, 28, 12)
            world.send_message(player.id, "[Burrowmother] Brood Siphon drained " .. drain .. " HP!", "#F43F5E")
        end
        world.floating_text(npc.map_id, npc.x, npc.y - 2, "BROOD SIPHON!", "info", "#F43F5E")
    elseif id == 62 then
        world.skill_effect(npc.map_id, "SCAN_WAVE", npc.x, npc.y, npc.x, npc.y, 76, 14)
        world.floating_text(npc.map_id, npc.x, npc.y - 2, "STATIC TIDE!", "info", "#22D3EE")
        if player then
            local after_s = math.min(STATIC_MAX, shared.static_of(player.variables) + 8)
            world.set_variable(player.id, "static", after_s)
            world.send_message(player.id, "[Undertow Drake] Static Tide surged (+8 Static)!", "#22D3EE")
        end
    elseif id == 63 then
        world.skill_effect(npc.map_id, "SHOCK", npc.x, npc.y, npc.x, npc.y, 68, 14)
        world.floating_text(npc.map_id, npc.x, npc.y - 2, "PHANTOM WAIL!", "info", "#E879F9")
        if player then
            world.damage_player(player.id, 15, "stamina")
            world.damage_player(player.id, 15, "mp")
            world.send_message(player.id, "[Field Mourner] Phantom Wail drained 15 MP & Stamina!", "#E879F9")
        end
    end
end

local function maybe_stagger_boss(npc, player, world)
    if npc == nil or not npc.is_alive or not is_guardian(npc.npc_id) then return end
    if BOSS_STAGGERED[npc.instance_id] then return end
    if shared.life_percent(npc) > 30 then return end
    BOSS_STAGGERED[npc.instance_id] = true
    OVERDRIVE_CD[npc.instance_id] = world.tick + 75
    world.stun_npc(npc.map_id, npc.instance_id, 55)
    world.skill_effect(npc.map_id, "LINK_RING", npc.x, npc.y, npc.x, npc.y, 52, 16)
    world.skill_effect(npc.map_id, "SCAN_WAVE", npc.x, npc.y, npc.x, npc.y, 72, 14)
    world.floating_text(npc.map_id, npc.x, npc.y - 2, "STAGGERED! REWRITE NOW!", "info", "#22D3EE")
    if player ~= nil then
        world.send_message(player.id, "[Boss Staggered!] Core exposed — press D-Pad Up / [G] to REWRITE now!", "#22D3EE")
    end
end

register.tick{ every = 5, run = function(world)
    if next(ACTIVE_LINKS) == nil then return end
    local now = world.tick
    local expired = {}
    for pid, st in pairs(ACTIVE_LINKS) do
        if now >= st.open_until then
            expired[#expired + 1] = pid
        else
            local pct = math.max(0, math.min(100, math.floor((st.open_until - now) * 100 / math.max(1, st.max_ticks))))
            world.set_variable(pid, "link_timer", pct)
        end
    end
    for _, pid in ipairs(expired) do
        clear_link_hud(world, pid)
    end
end }

register.tick{ every = 20, run = function(world)
    prune_combat_caches(world)
    local players_by_map = {}
    for _, p in ipairs(world.players()) do
        if not shared.is_town(p.map_id) and p.is_alive ~= false then
            local list = players_by_map[p.map_id]
            if list == nil then
                list = {}
                players_by_map[p.map_id] = list
            end
            list[#list + 1] = p
        end
    end
    for map_id, plist in pairs(players_by_map) do
        local npcs = world.npcs_on_map(map_id)
        local ready_players = {}
        for _, npc in ipairs(npcs) do
            if not npc.is_alive then
                BOSS_STAGGERED[npc.instance_id] = nil
                BOSS_PHASE50[npc.instance_id] = nil
            elseif (npc.variant == CORRUPTED or is_guardian(npc.npc_id)) and shared.life_percent(npc) <= shared.rewrite_threshold(npc) then
                if is_guardian(npc.npc_id) and not BOSS_STAGGERED[npc.instance_id] and shared.life_percent(npc) <= 30 then
                    maybe_stagger_boss(npc, plist[1], world)
                end
                local near_any = false
                for _, p in ipairs(plist) do
                    if math.abs(npc.x - p.x) <= REWRITE_RANGE + 2 and math.abs(npc.y - p.y) <= REWRITE_RANGE + 2 then
                        ready_players[p.id] = true
                        near_any = true
                    end
                end
                if near_any then
                    world.skill_effect(map_id, "LINK_RING", npc.x, npc.y, npc.x, npc.y, is_guardian(npc.npc_id) and 48 or 30, 14)
                end
                if (OVERDRIVE_CD[npc.instance_id] or 0) <= world.tick then
                    local in_range = {}
                    for _, p in ipairs(plist) do
                        if math.max(math.abs(npc.x - p.x), math.abs(npc.y - p.y)) <= 3 then
                            in_range[#in_range + 1] = p
                        end
                    end
                    if #in_range > 0 then
                        OVERDRIVE_CD[npc.instance_id] = world.tick + 60
                        world.skill_effect(map_id, "TRAP_BLAST", npc.x, npc.y, npc.x, npc.y, 44, 10)
                        world.floating_text(map_id, npc.x, npc.y - 2, "OVERDRIVE! REWRITE [G]!", "info", "#F43F5E")
                        for _, p in ipairs(in_range) do
                            local pv = p.variables or {}
                            local tier = pv.dungeon_tier or 0
                            local dmg = math.floor(14 + tier * 10 + (p.level or 1) * 3)
                            world.damage_player(p.id, dmg, LIFE)
                            local after_s = math.min(STATIC_MAX, shared.static_of(pv) + 4)
                            world.set_variable(p.id, "static", after_s)
                        end
                    end
                end
            end
        end
        for _, p in ipairs(plist) do
            local want = ready_players[p.id] and 1 or 0
            if ((p.variables or {}).rewrite_ready or 0) ~= want then
                world.set_variable(p.id, "rewrite_ready", want)
            end
        end
    end
end }

function shared.perform_rewrite(player, world, silent_no_target)
    local vars = player.variables or {}
    local static = shared.static_of(vars)
    if static >= STATIC_MAX then
        if not silent_no_target then
            world.floating_text(player.map_id, player.x, player.y - 1, "STATIC FULL!", "info", "#F87171")
            world.send_message(player.id, "Too much Static: your data will not hold another Rewrite. Rest in the plaza.", "#F87171")
        end
        return false
    end

    local best, best_dist, too_strong = nil, nil, nil
    for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
        if npc.is_alive and (npc.variant == CORRUPTED or is_guardian(npc.npc_id)) then
            local dx, dy = math.abs(npc.x - player.x), math.abs(npc.y - player.y)
            if dx <= REWRITE_RANGE and dy <= REWRITE_RANGE then
                if shared.life_percent(npc) <= shared.rewrite_threshold(npc) then
                    local d = dx + dy
                    if best == nil or d < best_dist then best, best_dist = npc, d end
                else
                    too_strong = shared.rewrite_threshold(npc)
                end
            end
        end
    end
    if best == nil then
        if not silent_no_target then
            if too_strong then
                world.floating_text(player.map_id, player.x, player.y - 1, "WEAKEN TO " .. too_strong .. "%", "info", "#FBBF24")
                world.send_message(player.id, "Its data still holds. Weaken it to " .. too_strong .. "% of its life first.", "#FBBF24")
            else
                world.floating_text(player.map_id, player.x, player.y - 1, "NO TARGET NEAR", "info", "#94A3B8")
                world.send_message(player.id, "No Corrupted monster or weakened Guardian close enough to rewrite.", "#94A3B8")
            end
        end
        return false
    end

    local tier = vars.dungeon_tier or 0
    local boss_target = is_guardian(best.npc_id)
    world.damage_npc(best.map_id, best.instance_id, best.vitals[LIFE].cur, LIFE, player.id)
    world.animation(best.map_id, best.x, best.y, 18)
    world.skill_effect(best.map_id, "TETHER", player.x, player.y, best.x, best.y, 24, 9)
    world.skill_effect(best.map_id, "LINK_RING", best.x, best.y, best.x, best.y, boss_target and 48 or 32, 12)
    world.skill_effect(best.map_id, "FINISHER_BURST", best.x, best.y, best.x, best.y, boss_target and 72 or 48, 12)
    world.floating_text(best.map_id, best.x, best.y, boss_target and "GUARDIAN REWRITTEN!" or "REWRITE EXECUTE!", "info", "#22D3EE")
    -- 2-tile Rewrite Shockwave damages surrounding monsters
    local sw_dmg = math.floor((player.level or 1) * 6 + 24)
    for _, near_npc in ipairs(world.npcs_on_map(best.map_id)) do
        if shared.is_monster(near_npc) and near_npc.instance_id ~= best.instance_id
            and math.max(math.abs(near_npc.x - best.x), math.abs(near_npc.y - best.y)) <= 2 then
            world.damage_npc(best.map_id, near_npc.instance_id, sw_dmg, LIFE, player.id)
        end
    end
    local next_link = math.min(100, (vars.link or 0) + 35)
    world.set_variable(player.id, "link", next_link)
    world.heal_player(player.id, math.max(20, math.floor((player.max_hp or 250) * 0.20)), LIFE)
    world.heal_player(player.id, math.max(18, math.floor((player.max_mp or 80) * 0.25)), "mp")
    world.heal_player(player.id, math.max(22, math.floor((player.max_stamina or 100) * 0.35)), "stamina")
    world.floating_text(player.map_id, player.x, player.y - 2, "REWRITE EXECUTE! +35 LINK", "info", "#E879F9")
    local volatile = shared.trait_of(vars) == "volatile"
    local storm_bonus = ((vars.floor_protocol or 0) == 2) and 1 or 0
    local echo_bonus = (boss_target and (vars.floor_protocol or 0) == 5) and 1 or 0
    world.give_item(player.id, CLEAN_FRAGMENT, 1 + tier + (volatile and 1 or 0) + storm_bonus + echo_bonus)
    local mend_stacks = math.min(3, vars["boon:rewrite_mend"] or 0)
    if mend_stacks > 0 then
        world.heal_player(player.id, math.max(15, math.floor((player.max_hp or 250) * 0.25 * mend_stacks)), "hp")
        world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 40, 10)
    end
    local got_core = false
    if boss_target then
        local core_chance = (tier >= 1 or volatile) and 75 or 50
        got_core = world.random(1, 100) <= core_chance
        if got_core then
            world.give_item(player.id, VIRUS_CORE, 1)
            world.floating_text(best.map_id, best.x, best.y - 1, "+1 VIRUS CORE!", "info", "#FDE047")
            world.send_message(player.id, "[Rewrite] Extracted a Virus Core from the Guardian!", "#FDE047")
        else
            world.send_message(player.id, "[Rewrite] Guardian data rewritten (+Clean Fragments), but no Virus Core stabilized.", "#67E8F9")
        end
    else
        got_core = ((vars.story or 0) >= 4 or tier >= 2 or volatile)
        if got_core then
            world.give_item(player.id, VIRUS_CORE, 1)
        end
    end
    if static >= 80 then
        world.give_item(player.id, VIRUS_CORE, 1)
        world.floating_text(best.map_id, best.x, best.y - 1, "HIGH STATIC SURGE (+CORE)!", "info", "#F43F5E")
    end
    world.set_variable(player.id, "rewrites", (vars.rewrites or 0) + 1)
    shared.story_event("rewrite", player, world, {
        rewrites = (vars.rewrites or 0) + 1,
        cores = world.item_count(player.id, VIRUS_CORE) + (got_core and 1 or 0),
    })
    if shared.check_recruits then shared.check_recruits(player, world) end
    shared.plaza_gossip("rewrite", world, { who = player.name })
    shared.party_react(world, player, "rewrite")
    shared.forum_event("rewrite", world, { who = player.name, vars = vars, n = (vars.rewrites or 0) + 1 })

    local static_gain = (shared.trait_of(vars) == "purified") and math.max(5, math.floor(STATIC_PER_REWRITE / 2)) or STATIC_PER_REWRITE
    if (vars.floor_protocol or 0) == 2 then static_gain = static_gain - 10 end
    local after = math.max(0, math.min(STATIC_MAX, static + static_gain + (volatile and VOLATILE_EXTRA_STATIC or 0)))
    world.set_variable(player.id, "static", after)
    if OS_APPS.infection_stage then
        local old_stg = OS_APPS.infection_stage(static)
        local new_stg, stg_name, stg_col, stg_desc = OS_APPS.infection_stage(after)
        if new_stg > old_stg then
            world.floating_text(player.map_id, player.x, player.y - 2, "INFECTION: " .. string.upper(stg_name) .. "!", "info", stg_col)
            world.send_message(player.id, "[Infection Stage " .. new_stg .. ": " .. stg_name .. "] " .. stg_desc, stg_col)
        end
    end
    if static >= STATIC_BACKLASH_FROM then
        world.damage_player(player.id, math.floor(after / 4), LIFE)
        world.send_message(player.id, "Static bites back as the data settles. (" .. after .. "/" .. STATIC_MAX .. ")", "#F87171")
    else
        world.send_message(player.id, best.name .. " rewritten. Static " .. after .. "/" .. STATIC_MAX .. ".", "#67E8F9")
    end
    shared.update_rewrite_ready(player, world)
    return true
end

register.command("rewrite", "Rewrites a weakened Corrupted monster or Guardian next to you", 0, function(player, args, world)
    shared.perform_rewrite(player, world, false)
    return true
end)

register.command("static", "Shows your Static and Infection Stage", 0, function(player, args, world)
    local vars = player.variables or {}
    local s = shared.static_of(vars)
    if OS_APPS.infection_stage then
        local stg, stg_name, stg_col, stg_desc = OS_APPS.infection_stage(s)
        world.send_message(player.id, "Static " .. s .. "/" .. STATIC_MAX .. " [Stage " .. stg .. ": " .. stg_name .. "] - " .. stg_desc .. " (Rewrites: " .. (vars.rewrites or 0) .. ")", stg_col)
    else
        world.send_message(player.id, "Static " .. s .. "/" .. STATIC_MAX .. ", rewrites " .. (vars.rewrites or 0) .. ".", "#67E8F9")
    end
    return true
end)

-- Static drains in Root Towns, every 10 seconds.
register.tick{ every = 200, run = function(world)
    for tmap, _ in pairs(shared.TOWN_MAPS or { [PLAZA_MAP] = true }) do
        for _, p in ipairs(world.players_on_map(tmap)) do
            local s = shared.static_of(p.variables)
            if s > 0 then world.set_variable(p.id, "static", math.max(0, s - STATIC_DRAIN)) end
        end
    end
end }


-- Link attacks (roadmap 6.5) ----------------------------------------------------------------------------------------
--
-- A skill that knocks a monster down or launches it (engine hit reaction KNOCKDOWN or AIRBORNE, heard through
-- `register.combat_observer`'s `after_skill_hit`) opens a Link window. Party members close enough strike the opening
-- at once (LINK_PARTY_PERCENT of the opening hit each), and the next different skill you land on anything within the
-- window deals LINK_BONUS_PERCENT more; a follow-up that is itself an opener keeps the chain going. All of it fills the
-- Link gauge (player variable `link`, a HUD bar). A full gauge pays for a Finisher (/finisher, the HUD button, key X):
-- every monster around you takes LINK_FINISHER_PERCENT of your strongest Link hit, plus LINK_FINISHER_PARTY_PERCENT for
-- each party member with you.

local BASIC_LMB_SKILLS = { [1] = true, [2] = true, [11] = true, [21] = true, [41] = true, [42] = true }
local LINK_OPENERS = { KNOCKDOWN = true, AIRBORNE = true }
local LINK_WINDOW_TICKS = 50            -- 2.5 seconds to follow up
local LINK_BONUS_PERCENT = 100          -- extra damage on a skill follow-up
local LINK_BASIC_BONUS_PERCENT = 30     -- smaller bonus on basic LMB (keeps Link open for a real skill)
local LINK_PARTY_PERCENT = 60           -- each party member's strike on the opening
local LINK_PARTY_RANGE = 6              -- tiles from the opened monster a party member may be to join in

local LINK_GAIN_OPEN = 25
local LINK_GAIN_PARTY = 15
local LINK_GAIN_FOLLOW = 30
local LINK_FINISHER_PERCENT = 300       -- of the strongest Link hit since the gauge was last spent
local LINK_FINISHER_PARTY_PERCENT = 100 -- more for each party member taking part
local LINK_FINISHER_RANGE = 4

local LINK_SHOUTS = { "Link's open - chain it!", "Now! Follow up!", "Got it - hit it again!", "Combo window open!", "On your mark!" }
local FINISHER_SHOUTS = { "all together!", "finish it!", "now, everyone!", "that's the one!" }

function shared.link_gain(world, player, amount)
    local before = (player.variables or {}).link or 0
    local after = math.min(LINK_MAX, before + amount)
    if after ~= before then world.set_variable(player.id, "link", after) end
    if before < LINK_MAX and after >= LINK_MAX then
        world.floating_text(player.map_id, player.x, player.y - 1, "FINISHER [X] / SHIFT [V]!", "info", LINK_COLOR)
        world.send_message(player.id, "[Fragment] Link gauge full! Finisher (/finisher, X) or Phase Shift (/phaseshift, V) ready.", LINK_COLOR)
        if ((player.variables or {}).explained_link100 or 0) == 0 then
            world.set_variable(player.id, "explained_link100", 1)
            world.send_message(player.id, "[Tip] Finisher [X]: Spends 100% Link for a massive party-shaped AoE burst against nearby foes.", "#F472B6")
            world.send_message(player.id, "[Tip] Shift (Phase Shift) [V]: Spends 100% Link to fully restore HP/MP/Stamina, heal your party, and clear 25 Static.", "#38BDF8")
        end
    end
end

register.combat_observer{ after_skill_hit = function(player, hit, world)
    local is_dummy = (hit.npc_id == 100)
    if is_dummy then
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "+1 Skill! (" .. tostring(hit.damage or 0) .. ")", "info", "#FDE047")
        world.skill_effect(hit.map_id, "SPARK_RING", hit.x, hit.y, hit.x, hit.y, 24, 6)
    elseif shared.is_town(player.map_id) then
        return
    end
    if not is_dummy and not hit.killed and is_guardian(hit.npc_id) then
        local boss_npc = world.get_npc(hit.map_id, hit.instance_id)
        if boss_npc ~= nil then
            maybe_boss_phase50(boss_npc, player, world)
            maybe_stagger_boss(boss_npc, player, world)
        end
    end
    local sid_fin = tonumber(hit.skill_id) or 0
    local is_basic_lmb = BASIC_LMB_SKILLS[sid_fin] == true
    if is_basic_lmb then
        if sid_fin == 21 then
            world.heal_player(player.id, 5, "mp")
        else
            world.heal_player(player.id, 4, "stamina")
        end
    end
    local is_finisher = sid_fin == 3 or sid_fin == 12 or sid_fin == 43
    if is_finisher then
        world.heal_player(player.id, 14, "stamina")
        world.heal_player(player.id, 8, "mp")
    elseif sid_fin == 22 then
        world.heal_player(player.id, 10, "mp")
    elseif sid_fin == 46 then
        local heal_amt = math.max(8, math.floor((player.max_hp or 160) * 0.08))
        world.heal_player(player.id, heal_amt, LIFE)
        world.floating_text(player.map_id, player.x, player.y - 1, "+" .. heal_amt .. " HP", "heal", "#4ADE80")
    end
    if is_finisher or sid_fin == 22 then
        local shock_stacks = math.min(3, (player.variables or {})["boon:combo_shockwave"] or 0)
        if shock_stacks > 0 then
            local sdmg = math.max(12, math.floor((hit.damage or 20) * 0.45 * shock_stacks))
            world.skill_effect(hit.map_id, "PULSE_RING", hit.x, hit.y, hit.x, hit.y, 56, 10)
            for _, npc in ipairs(world.npcs_on_map(hit.map_id)) do
                if shared.is_monster(npc) and npc.instance_id ~= hit.instance_id and math.max(math.abs(npc.x - hit.x), math.abs(npc.y - hit.y)) <= 3 then
                    world.damage_npc(hit.map_id, npc.instance_id, sdmg, LIFE, player.id)
                end
            end
        end
    end
    local key = "link_" .. player.id
    local st = world.get_state(key) or {}
    local now = world.tick
    local old_peak = tonumber(st.peak) or 0
    local peak = math.max(old_peak, hit.damage)
    local chain = tonumber(st.chain) or 0
    local window_open = (tonumber(st.open_until) or 0) >= now
    local follow_up_any = window_open and tonumber(st.skill) ~= hit.skill_id
    local follow_up = follow_up_any and not is_basic_lmb
    local follow_up_basic = follow_up_any and is_basic_lmb
    local opener = LINK_OPENERS[hit.reaction] == true
    local gain = 0

    if not hit.killed and (hit.reaction == "STAGGER" or hit.reaction == "KNOCKDOWN" or hit.reaction == "AIRBORNE") then
        local slam = shared.PENDING_SLAMS[hit.instance_id]
        if slam and (tonumber(slam.until_tick) or 0) >= now then
            shared.PENDING_SLAMS[hit.instance_id] = nil
            opener = true
            gain = gain + 25
            if ((player.variables or {})["boon:interrupt_surge"] or 0) > 0 then
                world.heal_player(player.id, math.max(15, math.floor((player.max_hp or 250) * 0.15)), "hp")
                gain = gain + 15
            end
            world.skill_effect(hit.map_id, "LINK_RING", hit.x, hit.y, hit.x, hit.y, 40, 12)
            world.floating_text(hit.map_id, hit.x, hit.y - 2, "INTERRUPTED! LINK OPEN!", "info", "#38BDF8")
        end
    end

    if follow_up then
        -- A real skill follow-up inside the window: huge +100% burst + resource refund!
        chain = chain + 1
        local bonus = math.floor(hit.damage * LINK_BONUS_PERCENT / 100)
        if not is_dummy and not hit.killed and bonus > 0 then world.damage_npc(hit.map_id, hit.instance_id, bonus, LIFE, player.id) end
        peak = math.max(peak, hit.damage + bonus)
        world.heal_player(player.id, 12, "stamina")
        world.heal_player(player.id, 10, "mp")
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "LINK CHAIN x" .. chain .. "! +" .. LINK_BONUS_PERCENT .. "%!", "info", LINK_COLOR)
        world.skill_effect(hit.map_id, "PULSE_RING", hit.x, hit.y, hit.x, hit.y, 34, 8)
        gain = gain + LINK_GAIN_FOLLOW
    elseif follow_up_basic then
        -- Basic LMB hits deal a smaller bonus and keep the Link window open for a real skill cash-in.
        local bonus = math.floor(hit.damage * LINK_BASIC_BONUS_PERCENT / 100)
        if not is_dummy and not hit.killed and bonus > 0 then world.damage_npc(hit.map_id, hit.instance_id, bonus, LIFE, player.id) end
        peak = math.max(peak, hit.damage + bonus)
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "LINK +" .. LINK_BASIC_BONUS_PERCENT .. "% (USE SKILL!)", "info", "#C084FC")
    end

    -- An opener opens (or, after a follow-up, reopens) the window; another target of the same opening skill does not.
    if opener and (follow_up or not window_open) then
        if not follow_up then
            chain = 1
            world.floating_text(hit.map_id, hit.x, hit.y - 1, "LINK OPEN!", "info", LINK_COLOR)
            world.skill_effect(hit.map_id, "PULSE_RING", hit.x, hit.y, hit.x, hit.y, 36, 14)
            if ((player.variables or {}).a11y_verbose_cues or 0) == 1 then
                world.send_message(player.id, "[Assist] LINK OPEN — use a skill (RMB / Q) for +" .. LINK_BONUS_PERCENT .. "% DMG!", LINK_COLOR)
            end
        end
        gain = gain + LINK_GAIN_OPEN
        -- Party members close to the opening strike it at once.
        local roll = shared.rng(world.random(1, 2147483646))
        local shouted = false
        for _, m in ipairs(shared.party_here(world, player)) do
            if math.max(math.abs(m.npc.x - hit.x), math.abs(m.npc.y - hit.y)) <= LINK_PARTY_RANGE then
                local aff = (player.variables or {})["aff_" .. m.id] or 0
                local strike = math.floor(hit.damage * (LINK_PARTY_PERCENT + (aff >= 2 and 20 or 0)) / 100)
                if not hit.killed and strike > 0 then
                    world.damage_npc(hit.map_id, hit.instance_id, strike, LIFE, player.id)
                    world.skill_effect(hit.map_id, "TETHER", m.npc.x, m.npc.y, hit.x, hit.y, 24, 9)
                    world.animation(hit.map_id, hit.x, hit.y, CLASS_ANIMATION[shared.RESIDENTS[m.id].class] or 7)
                end
                gain = gain + LINK_GAIN_PARTY
                if not shouted or roll(1, 2) == 1 then
                    shared.party_say(world, player, m.id, LINK_SHOUTS[roll(1, #LINK_SHOUTS)])
                    shouted = true
                end
            end
        end
        local win_ticks = (((player.variables or {}).a11y_link_window or 0) == 1) and (LINK_WINDOW_TICKS * 2) or LINK_WINDOW_TICKS
        local open_until = now + win_ticks
        world.set_state(key, { open_until = open_until, chain = chain, skill = hit.skill_id, peak = peak })
        ACTIVE_LINKS[player.id] = { open_until = open_until, max_ticks = win_ticks }
        world.set_variable(player.id, "link_open", 1)
        world.set_variable(player.id, "link_timer", 100)
    elseif follow_up then
        world.set_state(key, { open_until = 0, chain = 0, skill = 0, peak = peak })
        clear_link_hud(world, player.id)
    elseif peak ~= old_peak and window_open then
        world.set_state(key, { open_until = tonumber(st.open_until) or 0, chain = chain, skill = tonumber(st.skill) or 0, peak = peak })
    end
    if gain > 0 then
        local pv = player.variables or {}
        if not is_dummy then
            if shared.trait_of(pv) == "overcharged" then gain = math.max(gain + 1, math.floor(gain * 14 / 10)) end
            local lc = math.min(3, pv["boon:link_catalyst"] or 0)
            if lc > 0 then gain = math.floor(gain * (100 + 35 * lc) / 100) end
            if (pv.floor_protocol or 0) == 1 then gain = math.floor(gain * 150 / 100) end
            if (pv.floor_protocol or 0) == 5 then gain = math.floor(gain * 125 / 100) end
            local st_cur = shared.static_of(pv)
            if st_cur >= 60 and st_cur < STATIC_MAX then
                gain = math.floor(gain * 125 / 100)
            end
        end
        shared.link_gain(world, player, gain)
    end
    if is_dummy then return end
    if not hit.killed and not is_basic_lmb then
        local st_cur = shared.static_of(player.variables)
        if st_cur >= 60 and st_cur < STATIC_MAX then
            local ov_dmg = math.max(1, math.floor((hit.damage or 0) * 15 / 100))
            world.damage_npc(hit.map_id, hit.instance_id, ov_dmg, LIFE, player.id)
            if follow_up or world.random(1, 3) == 1 then
                world.floating_text(hit.map_id, hit.x, hit.y - 2, "OVERCHARGE +" .. ov_dmg, "info", "#22D3EE")
            end
        end
    end
    if hit.killed and (hit.npc_id == 96 or hit.npc_id == 97) then
        world.skill_effect(hit.map_id, "SHATTER", hit.x, hit.y, hit.x, hit.y, 34, 9)
        world.animation(hit.map_id, hit.x, hit.y, 16)
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "SMASH!", "info", "#FBBF24")
    elseif hit.killed and hit.npc_id == 94 then
        world.heal_player(player.id, 9999, "hp")
        world.heal_player(player.id, 9999, "mp")
        local next_static = math.max(0, shared.static_of(player.variables) - 15)
        world.set_variable(player.id, "static", next_static)
        world.skill_effect(hit.map_id, "HEAL_PULSE", hit.x, hit.y, hit.x, hit.y, 48, 12)
        world.animation(hit.map_id, hit.x, hit.y, 2)
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "LUCKY SIGNAL!", "info", "#FDE047")
        world.send_message(player.id, "[Lucky Signal] Caught a Stray Signal! HP/MP restored and Static -15.", "#FDE047")
    elseif hit.killed and shared.static_of(player.variables) >= 60 and world.random(1, 5) == 1 then
        local d_item = world.random(1, 3) == 1 and 4 or 2
        world.give_item(player.id, d_item, 1)
        world.skill_effect(hit.map_id, "LINK_RING", hit.x, hit.y, hit.x, hit.y, 28, 10)
        world.floating_text(hit.map_id, hit.x, hit.y - 1, "DATA DISTORTION!", "info", "#22D3EE")
        world.send_message(player.id, "[Static] Data Distortion yielded 1x " .. (ITEM_NAMES[d_item] or "Data Scrap") .. ".", "#22D3EE")
    end
    if not hit.killed then
        local sid = tonumber(hit.skill_id) or 0
        if sid >= 51 or (sid >= 21 and sid <= 30) or sid == 35 or sid == 36 then
            local elem = THEME_ELEMENTS[(player.variables or {}).gate_theme or 0]
            if elem ~= nil then
                local res_pct = shared.theme_mod_of(player.variables) == "resonant" and 30 or 15
                local r_dmg = math.max(1, math.floor(hit.damage * res_pct / 100))
                world.damage_npc(hit.map_id, hit.instance_id, r_dmg, LIFE, player.id)
                if follow_up or world.random(1, 3) == 1 then
                    world.skill_effect(hit.map_id, "PULSE_RING", hit.x, hit.y, hit.x, hit.y, 18, 5)
                    world.floating_text(hit.map_id, hit.x, hit.y - 2, elem.name .. " +" .. r_dmg, "info", elem.color)
                end
            end
        end
        for _, npc in ipairs(world.npcs_on_map(hit.map_id)) do
            if npc.instance_id == hit.instance_id and npc.is_alive and (npc.variant == CORRUPTED or (npc.npc_id >= 60 and npc.npc_id <= 64)) and shared.life_percent(npc) <= shared.rewrite_threshold(npc) then
                local av = player.variables or {}
                if (av.a11y_auto_rewrite or 0) == 1 and shared.static_of(av) < 95 then
                    shared.perform_rewrite(player, world, true)
                else
                    world.floating_text(hit.map_id, hit.x, hit.y - 1, "REWRITE [G]!", "info", "#22D3EE")
                    if (av.a11y_verbose_cues or 0) == 1 then
                        world.send_message(player.id, "[Assist] REWRITE READY on " .. (npc.name or "target") .. " — press [G]!", "#22D3EE")
                    end
                end
                break
            end
        end
    end
    shared.update_rewrite_ready(player, world)
end }

local function link_finisher(player, world)
    local gauge = (player.variables or {}).link or 0
    if gauge < LINK_MAX then
        world.floating_text(player.map_id, player.x, player.y - 1, "LINK NOT FULL (" .. gauge .. "%)", "info", "#94A3B8")
        world.send_message(player.id, "Link gauge " .. gauge .. "/" .. LINK_MAX .. ". Knock down or launch a monster, then follow up with another skill.", "#94A3B8")
        return
    end
    local in_town = shared.is_town(player.map_id)
    local targets = {}
    for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
        local valid = in_town and (npc.is_alive and npc.npc_id == 100) or shared.is_monster(npc)
        if valid and math.abs(npc.x - player.x) <= LINK_FINISHER_RANGE and math.abs(npc.y - player.y) <= LINK_FINISHER_RANGE then
            targets[#targets + 1] = npc
        end
    end
    if #targets == 0 then
        if in_town then
            world.send_message(player.id, "Save it for a gate (or step next to a Training Dummy to practice).", "#94A3B8")
        else
            world.floating_text(player.map_id, player.x, player.y - 1, "NO FOES NEAR", "info", "#94A3B8")
            world.send_message(player.id, "Nothing close enough to finish. The gauge keeps.", "#94A3B8")
        end
        return
    end
    local key = "link_" .. player.id
    local st = world.get_state(key) or {}
    local here = shared.party_here(world, player)
    local peak = math.max(tonumber(st.peak) or 0, 10 + (player.level or 1) * 4)
    local has_invoker, has_heavy, has_duelist = false, false, false
    for _, m in ipairs(here) do
        local cls = shared.RESIDENTS[m.id] and shared.RESIDENTS[m.id].class or ""
        if cls == "Invoker" then has_invoker = true
        elseif cls == "Breaker" or cls == "Reaver" then has_heavy = true
        elseif cls == "Duelist" then has_duelist = true end
    end
    local f_title, f_color, mult_bonus, refund = "FINISHER", LINK_COLOR, 0, 0
    if has_invoker then
        f_title, f_color, mult_bonus = "AETHER CONVERGENCE!", "#38BDF8", 15
        world.heal_player(player.id, 999, "mp")
    elseif has_heavy then
        f_title, f_color, mult_bonus = "CRIMSON IMPACT!", "#FB7185", 30
    elseif has_duelist then
        f_title, f_color, refund = "PHANTOM RUSH!", "#E879F9", 25
        world.heal_player(player.id, 999, "stamina")
    elseif #here > 0 then
        f_title = "PARTY FINISHER"
    end
    local damage = math.floor(peak * (LINK_FINISHER_PERCENT + #here * LINK_FINISHER_PARTY_PERCENT + mult_bonus) / 100)
    for _, m in ipairs(here) do
        world.skill_effect(player.map_id, "TETHER", m.npc.x, m.npc.y, player.x, player.y, 24, 10)
    end
    for i, npc in ipairs(targets) do
        local deal = damage
        if npc.npc_id == 100 then
            local cur = (npc.vitals and npc.vitals[LIFE] and npc.vitals[LIFE].cur) or 1
            deal = math.max(0, math.min(damage, cur - 1))
            world.floating_text(npc.map_id, npc.x, npc.y - 1, "PRACTICE FINISHER (" .. damage .. ")", "info", f_color)
        end
        if deal > 0 then world.damage_npc(npc.map_id, npc.instance_id, deal, LIFE, player.id) end
        local m = here[((i - 1) % math.max(1, #here)) + 1]
        world.animation(npc.map_id, npc.x, npc.y, m and (CLASS_ANIMATION[shared.RESIDENTS[m.id].class] or 13) or 13)
    end
    world.floating_text(player.map_id, player.x, player.y - 1, f_title, "info", f_color)
    world.skill_effect(player.map_id, "FINISHER_BURST", player.x, player.y, player.x, player.y, 104, 14)
    if #here > 0 then
        local roll = shared.rng(world.random(1, 2147483646))
        local m = here[roll(1, #here)]
        shared.party_say(world, player, m.id, FINISHER_SHOUTS[roll(1, #FINISHER_SHOUTS)])
    end
    world.set_variable(player.id, "link", refund)
    world.set_state(key, { open_until = 0, chain = 0, skill = 0, peak = 0 })
    clear_link_hud(world, player.id)
end

register.command("finisher", "Spends a full Link gauge on a Finisher against every monster around you (stronger with your party)", 0, function(player, args, world)
    link_finisher(player, world)
    return true
end)

register.command("link", "Shows your Link gauge and how Links work", 0, function(player, args, world)
    local vars = player.variables or {}
    local gauge = vars.link or 0
    local win_secs = ((vars.a11y_link_window or 0) == 1) and ((LINK_WINDOW_TICKS * 2) / 20) or (LINK_WINDOW_TICKS / 20)
    world.send_message(player.id, "Link gauge " .. gauge .. "/" .. LINK_MAX .. ". Knock a monster down or launch it to open a Link: your party strikes too, and your next other skill within "
        .. win_secs .. "s hits " .. LINK_BONUS_PERCENT .. "% harder. A full gauge pays for /finisher or /phaseshift.", LINK_COLOR)
    return true
end)

do
    register.command("phaseshift", "Spends a full Link gauge to restore vitals, heal your party, and purge 25 Static", 0, function(player, args, world)
        local vars = player.variables or {}
        local gauge = vars.link or 0
        if gauge < LINK_MAX then
            world.floating_text(player.map_id, player.x, player.y - 1, "LINK NOT FULL (" .. gauge .. "%)", "info", "#94A3B8")
            world.send_message(player.id, "Link gauge " .. gauge .. "/" .. LINK_MAX .. ". Reach 100% Link to trigger Phase Shift.", "#94A3B8")
            return true
        end
        if shared.is_town(player.map_id) then
            world.send_message(player.id, "Save Phase Shift for a gate.", "#94A3B8")
            return true
        end
        world.heal_player(player.id, 9999, "hp")
        world.heal_player(player.id, 9999, "mp")
        world.heal_player(player.id, 9999, "stamina")
        local here = shared.party_here(world, player)
        for _, m in ipairs(here) do
            world.heal_npc(m.npc.map_id, m.npc.instance_id, 9999, "hp")
            world.skill_effect(m.npc.map_id, "HEAL_PULSE", m.npc.x, m.npc.y, m.npc.x, m.npc.y, 36, 12)
        end
        local next_static = math.max(0, shared.static_of(vars) - 25)
        world.set_variable(player.id, "static", next_static)
        world.set_variable(player.id, "link", 0)
        world.set_state("link_" .. player.id, { open_until = 0, chain = 0, skill = 0, peak = 0 })
        clear_link_hud(world, player.id)
        world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 96, 14)
        local nova_stacks = math.min(3, vars["boon:phase_nova"] or 0)
        if nova_stacks > 0 then
            local ndmg = math.floor((40 + (player.level or 1) * 14) * nova_stacks)
            world.skill_effect(player.map_id, "FINISHER_BURST", player.x, player.y, player.x, player.y, 96, 14)
            for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
                if shared.is_monster(npc) and math.max(math.abs(npc.x - player.x), math.abs(npc.y - player.y)) <= 4 then
                    world.damage_npc(player.map_id, npc.instance_id, ndmg, LIFE, player.id)
                end
            end
        end
        world.animation(player.map_id, player.x, player.y, 4)
        world.floating_text(player.map_id, player.x, player.y - 1, "PHASE SHIFT!", "info", "#38BDF8")
        world.send_message(player.id, "[Fragment] Phase Shift: vitals restored, party healed, Static reduced to " .. next_static .. "/" .. STATIC_MAX .. ".", "#38BDF8")
        return true
    end)
end
