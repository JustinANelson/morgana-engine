-- Directives (FF12-style Gambit automation) and /cmd Quick Action Wheel overrides.

shared = shared or {}
local OS_APPS = shared.OS_APPS
local PLAZA_MAP, LIFE, CORRUPTED = shared.PLAZA_MAP, shared.LIFE, shared.CORRUPTED

local DIR_WINDOW = "directives_window"
local OVERRIDES = {} -- [player_id] = { hold_until = ms, cmd_cd = {}, dir_cd = {}, tab = cid }

-- 10 total conditions: 4 starter + 6 rare chase-drop Directive Chips (items 110..115).
local CONDITIONS = {
    { id = 1, key = "ally_low",      label = "Ally < 50% HP",      action = "Mend",             starter = true,  cd = 6000 },
    { id = 2, key = "self_low",      label = "Self < 40% HP",      action = "Self-Repair",      starter = true,  cd = 7000 },
    { id = 3, key = "enemy_near",    label = "Enemy Nearby",       action = "Focus Strike",     starter = true,  cd = 4000 },
    { id = 4, key = "low_mp",        label = "MP < 25%",           action = "Conserve / Strike",starter = true,  cd = 5000 },
    { id = 5, key = "boss_slam",     label = "Boss Slamming",      action = "Interrupt",        chip = 110,      cd = 8000 },
    { id = 6, key = "link_active",   label = "Data Link Active",   action = "Link Burst",       chip = 111,      cd = 6000 },
    { id = 7, key = "corrupted_low", label = "Corrupted Low HP",   action = "Hold for Rewrite", chip = 112,      cd = 4000 },
    { id = 8, key = "high_static",   label = "High Static (>=60)", action = "Static Purge",     chip = 113,      cd = 9000 },
    { id = 9, key = "execute_low",   label = "Target < 25% HP",    action = "Execute",          chip = 114,      cd = 5000 },
    { id = 10, key = "leader_fallen",label = "Leader Critical",    action = "Emergency Revive", chip = 115,      cd = 15000 },
}

local CHIP_TO_COND = {}
for _, c in ipairs(CONDITIONS) do
    if c.chip then CHIP_TO_COND[c.chip] = c end
end

local ROLE_PRESETS = {
    [70] = { 3, 2, 4, 0 }, -- Kestrel_9 (Duelist)
    [71] = { 2, 3, 4, 0 }, -- Mossgrave (Breaker)
    [72] = { 1, 2, 3, 0 }, -- juno.dat (Invoker)
    [73] = { 3, 2, 4, 0 }, -- PellPell (Reaver)
    [74] = { 1, 2, 3, 0 }, -- Tamsin (Invoker)
    [75] = { 2, 3, 4, 0 }, -- HexBolt (Breaker)
    [76] = { 3, 2, 4, 0 }, -- Orrin_K (Reaver)
    [77] = { 3, 2, 4, 0 }, -- sable (Duelist)
}

local function ov_for(pid)
    local o = OVERRIDES[pid]
    if o == nil then
        o = { hold_until = 0, cmd_cd = {}, dir_cd = {}, tab = nil }
        OVERRIDES[pid] = o
    end
    return o
end

local function is_cond_unlocked(vars, cond)
    if cond.starter then return true end
    return (vars["dir_cond_" .. cond.key] or 0) > 0
end

local function manual_unlocked(player)
    local vars = player.variables or {}
    return (player.level or 1) >= 5 or (vars.quest_done_3 or 0) >= 1
end

local function get_slot(vars, cid, slot)
    local raw = vars["dir_" .. cid .. "_s" .. slot]
    local cid_idx
    if raw == nil or raw == 0 then
        local preset = ROLE_PRESETS[cid] or { 1, 2, 3, 0 }
        cid_idx = (raw == nil) and (preset[slot] or 0) or 0
    else
        cid_idx = raw
    end
    local dis = vars["dir_" .. cid .. "_d" .. slot] or 0
    return cid_idx, (dis == 0)
end

local function set_slot(world, pid, cid, slot, cond_id, enabled)
    world.set_variable(pid, "dir_" .. cid .. "_s" .. slot, cond_id)
    world.set_variable(pid, "dir_" .. cid .. "_d" .. slot, enabled and 0 or 1)
end

local function check_unlock_mail(player, world)
    if not manual_unlocked(player) then return end
    local vars = player.variables or {}
    if (vars.dir_unlocked_mail or 0) > 0 then return end
    world.set_variable(player.id, "dir_unlocked_mail", 1)
    world.send_mail(player.id, "Dispatcher Halle", "Directives Unlocked",
        "You've proven yourself in the field (Lv 5+ or The Guardians cleared). Full manual Directive editing is now unlocked for all companions! Open Party -> Directives or type /directives to customize slot priorities, and hunt Guardians or Rogue Divers for rare Directive Chips.")
    world.send_message(player.id, "[Directives] Manual Directive editing unlocked! Type /directives to customize your party.", "#38BDF8")
end

-- Directive Chip item use (110..115) ---------------------------------------------------------------
register.item_use{
    items = { 110, 111, 112, 113, 114, 115 },
    use = function(item, player, slot, world)
        local cond = CHIP_TO_COND[item.id]
        if cond == nil then return end
        local vars = player.variables or {}
        if is_cond_unlocked(vars, cond) then
            world.send_message(player.id, "[Directives] '" .. cond.label .. " -> " .. cond.action .. "' is already unlocked.", "#FBBF24")
            return
        end
        world.remove_item(player.id, item.id, 1)
        world.set_variable(player.id, "dir_cond_" .. cond.key, 1)
        world.animation(player.map_id, player.x, player.y, 18)
        world.floating_text(player.map_id, player.x, player.y - 1, "DIRECTIVE UNLOCKED", "info", "#38BDF8")
        world.send_message(player.id, "[Directives] Unlocked condition: [" .. cond.label .. " -> " .. cond.action .. "]!", "#38BDF8")
    end,
}

-- Directives Window (/directives & OS_APPS.directives) ----------------------------------------------
local function pick_comp_id(player, ov)
    local party = shared.party_of and shared.party_of(player) or {}
    if ov.tab and shared.RESIDENTS and shared.RESIDENTS[ov.tab] then return ov.tab end
    if #party > 0 then return party[1] end
    return 74 -- Tamsin default
end

function shared.directives_window(player, world)
    local fresh = world.get_player(player.id) or player
    check_unlock_mail(fresh, world)
    local vars = fresh.variables or {}
    local ov = ov_for(fresh.id)
    local cid = pick_comp_id(fresh, ov)
    ov.tab = cid
    local res = (shared.RESIDENTS or {})[cid]
    local cname = res and res.name or ("Companion #" .. cid)
    local unlocked = manual_unlocked(fresh)

    local unlocked_count = 0
    for _, c in ipairs(CONDITIONS) do
        if is_cond_unlocked(vars, c) then unlocked_count = unlocked_count + 1 end
    end

    local lines = {
        "Companion: " .. cname .. (res and res.class and (" (" .. res.class .. ")") or ""),
        unlocked and ("Manual Editing: UNLOCKED | Conditions: " .. unlocked_count .. "/10")
                 or ("Manual Editing: LOCKED (Req: Lv 5 or The Guardians) | Chips: " .. unlocked_count .. "/10"),
        unlocked and "Tap a slot row to cycle its condition, or use Toggle / Up below."
                 or "Default role Directives are active. Use /cmd (or the CMD wheel) for manual overrides.",
    }

    local rows = {}
    for s = 1, 4 do
        local cidx, on = get_slot(vars, cid, s)
        local cond = CONDITIONS[cidx]
        local txt = cond and (cond.label .. " -> " .. cond.action) or "(Empty)"
        local status = cond and (on and "[ON]" or "[OFF]") or "[--]"
        rows[#rows + 1] = {
            label = "Slot " .. s .. " " .. status,
            value = txt,
            action = unlocked and ("slot:" .. s) or nil,
        }
    end

    local buttons = {}
    local party = shared.party_of and shared.party_of(fresh) or {}
    if #party == 0 then
        for _, rid in ipairs(shared.RESIDENT_ORDER or { 74 }) do
            if (vars["member_" .. rid] or 0) > 0 then party[#party + 1] = rid end
        end
        if #party == 0 then party = { 74 } end
    end
    for _, pid_c in ipairs(party) do
        local r = (shared.RESIDENTS or {})[pid_c]
        if r then
            buttons[#buttons + 1] = {
                id = "comp:" .. pid_c,
                label = (pid_c == cid and "> " or "") .. r.name,
            }
        end
    end
    if unlocked then
        for s = 1, 4 do
            buttons[#buttons + 1] = { id = "tgl:" .. s, label = "Toggle " .. s }
        end
        buttons[#buttons + 1] = { id = "up:2", label = "Promote 2" }
        buttons[#buttons + 1] = { id = "up:3", label = "Promote 3" }
        buttons[#buttons + 1] = { id = "up:4", label = "Promote 4" }
        buttons[#buttons + 1] = { id = "reset", label = "Reset Defaults" }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }

    world.open_window(fresh.id, {
        name = DIR_WINDOW,
        hook = DIR_WINDOW,
        title = "Party Directives",
        lines = lines,
        rows = rows,
        buttons = buttons,
    })
end

OS_APPS.directives = shared.directives_window

register.event_command(DIR_WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, DIR_WINDOW)
        return
    end
    local fresh = world.get_player(player.id) or player
    local vars = fresh.variables or {}
    local ov = ov_for(fresh.id)
    local cid = pick_comp_id(fresh, ov)

    local kind, rest = b:match("^([^:]+):(.*)$")
    if kind == "comp" then
        ov.tab = tonumber(rest) or cid
        shared.directives_window(fresh, world)
        return
    end

    if not manual_unlocked(fresh) then
        world.send_message(fresh.id, "[Directives] Manual editing unlocks at Lv 15 after completing 'Hold the Line'.", "#FBBF24")
        shared.directives_window(fresh, world)
        return
    end

    if kind == "slot" then
        local s = tonumber(rest) or 1
        local cur, on = get_slot(vars, cid, s)
        local nxt = cur
        for _ = 1, #CONDITIONS + 1 do
            nxt = (nxt + 1) % (#CONDITIONS + 1)
            if nxt == 0 or is_cond_unlocked(vars, CONDITIONS[nxt]) then break end
        end
        set_slot(world, fresh.id, cid, s, nxt, on)
    elseif kind == "tgl" then
        local s = tonumber(rest) or 1
        local cur, on = get_slot(vars, cid, s)
        set_slot(world, fresh.id, cid, s, cur, not on)
    elseif kind == "up" then
        local s = tonumber(rest) or 2
        if s >= 2 and s <= 4 then
            local c1, o1 = get_slot(vars, cid, s - 1)
            local c2, o2 = get_slot(vars, cid, s)
            set_slot(world, fresh.id, cid, s - 1, c2, o2)
            set_slot(world, fresh.id, cid, s, c1, o1)
        end
    elseif b == "reset" then
        local preset = ROLE_PRESETS[cid] or { 1, 2, 3, 0 }
        for s = 1, 4 do
            set_slot(world, fresh.id, cid, s, preset[s] or 0, true)
        end
        world.send_message(fresh.id, "[Directives] Reset companion slots to role defaults.", "#86EFAC")
    end
    shared.directives_window(fresh, world)
end)

register.command("directives", "Open the Party Directives editor", 0, function(player, args, world)
    shared.directives_window(player, world)
end)

-- Directive Tick Evaluator (every 20 ticks = 1s) ---------------------------------------------------
local function nearest_hostile(world, map_id, x, y, max_dist, npcs_cache)
    local best, best_d = nil, (max_dist or 8) + 1
    for _, npc in ipairs(npcs_cache or world.npcs_on_map(map_id) or {}) do
        local life = npc.vitals and npc.vitals[LIFE]
        if shared.is_monster and shared.is_monster(npc) and life and life.cur > 0 then
            local d = math.abs(npc.x - x) + math.abs(npc.y - y)
            if d < best_d then best, best_d = npc, d end
        end
    end
    return best, best_d
end

local function eval_condition(world, p, vars, m, cond, ov, now, npcs_cache, link_open)
    local npc = m.npc
    local key = cond.key
    local php = p.vitals and p.vitals[LIFE]
    local nhp = npc.vitals and npc.vitals[LIFE]

    if key == "ally_low" then
        if php and php.max > 0 and php.cur > 0 and (php.cur / php.max) < 0.50 then
            local amt = math.max(25, math.floor(php.max * 0.22))
            world.heal_player(p.id, amt, LIFE)
            world.animation(p.map_id, p.x, p.y, 12)
            world.floating_text(p.map_id, p.x, p.y - 1, "+" .. amt .. " HP", "heal", "#4ADE80")
            return true
        end
    elseif key == "self_low" then
        if nhp and nhp.max > 0 and nhp.cur > 0 and (nhp.cur / nhp.max) < 0.40 then
            local amt = math.max(20, math.floor(nhp.max * 0.28))
            world.heal_npc(npc.map_id, npc.instance_id, amt, LIFE)
            world.floating_text(npc.map_id, npc.x, npc.y - 1, "+" .. amt, "heal", "#4ADE80")
            return true
        end
    elseif key == "leader_fallen" then
        if php and php.max > 0 and php.cur > 0 and (php.cur / php.max) < 0.18 then
            local amt = math.max(60, math.floor(php.max * 0.45))
            world.heal_player(p.id, amt, LIFE)
            world.animation(p.map_id, p.x, p.y, 18)
            if shared.party_say then shared.party_say(world, p, m.id, "Emergency reboot — stay with me!") end
            return true
        end
    elseif key == "high_static" then
        if shared.static_of and shared.static_of(vars) >= 60 then
            world.set_variable(p.id, "static", math.max(0, shared.static_of(vars) - 15))
            world.floating_text(p.map_id, p.x, p.y - 1, "STATIC PURGED", "info", "#22D3EE")
            return true
        end
    end

    -- Offensive / target-based Directives respect Hold Fire!
    if now < (ov.hold_until or 0) then return false end

    local tgt = nearest_hostile(world, p.map_id, npc.x, npc.y, 7, npcs_cache)
    if tgt == nil then return false end

    if key == "corrupted_low" then
        local is_cor = (tgt.variant == CORRUPTED) or (tgt.npc_id >= 60 and tgt.npc_id <= 64)
        local thr = shared.rewrite_threshold and shared.rewrite_threshold(tgt) or 35
        if is_cor and shared.life_percent and shared.life_percent(tgt) <= thr then
            ov.hold_until = math.max(ov.hold_until or 0, now + 3500)
            world.set_variable(p.id, "party_hold_until_tick", world.tick + 70)
            if shared.party_say then shared.party_say(world, p, m.id, "Holding fire — Rewrite window open!") end
            return true
        end
    elseif key == "boss_slam" then
        local slam = shared.PENDING_SLAMS and shared.PENDING_SLAMS[tgt.instance_id]
        if slam and slam.map_id == p.map_id then
            shared.PENDING_SLAMS[tgt.instance_id] = nil
            local dmg = math.max(18, math.floor((p.level or 1) * 4 + 14))
            world.damage_npc(p.map_id, tgt.instance_id, dmg, LIFE, p.id)
            world.floating_text(p.map_id, tgt.x, tgt.y - 1, "INTERRUPT!", "crit", "#FACC15")
            return true
        end
    elseif key == "execute_low" then
        local tlife = tgt.vitals and tgt.vitals[LIFE]
        if tlife and tlife.max > 0 and (tlife.cur / tlife.max) < 0.25 then
            local dmg = math.max(22, math.floor((p.level or 1) * 5 + 18))
            world.damage_npc(p.map_id, tgt.instance_id, dmg, LIFE, p.id)
            world.floating_text(p.map_id, tgt.x, tgt.y - 1, "EXECUTE " .. dmg, "crit", "#F87171")
            return true
        end
    elseif key == "link_active" then
        if link_open or (vars.party_order or 0) == 1 then
            local dmg = math.max(16, math.floor((p.level or 1) * 4 + 10))
            world.damage_npc(p.map_id, tgt.instance_id, dmg, LIFE, p.id)
            world.floating_text(p.map_id, tgt.x, tgt.y - 1, "LINK BURST " .. dmg, "info", "#38BDF8")
            return true
        end
    elseif key == "enemy_near" then
        local dmg = math.max(10, math.floor((p.level or 1) * 3 + 6))
        world.damage_npc(p.map_id, tgt.instance_id, dmg, LIFE, p.id)
        return true
    elseif key == "low_mp" then
        local pmp = p.vitals and p.vitals["mp"]
        if pmp and pmp.max > 0 and (pmp.cur / pmp.max) < 0.25 then
            local dmg = math.max(10, math.floor((p.level or 1) * 3 + 5))
            world.damage_npc(p.map_id, tgt.instance_id, dmg, LIFE, p.id)
            return true
        end
    end
    return false
end

register.tick{
    every = 20,
    run = function(world)
        local now = world.now_ms
        local live_players = {}
        local map_npcs = {}
        for _, p in ipairs(world.players() or {}) do
            live_players[p.id] = true
            check_unlock_mail(p, world)
            if not shared.is_town(p.map_id) then
                local here = shared.party_here and shared.party_here(world, p) or {}
                if #here > 0 then
                    local vars = p.variables or {}
                    local ov = ov_for(p.id)
                    local npcs = map_npcs[p.map_id]
                    if npcs == nil then
                        npcs = world.npcs_on_map(p.map_id) or {}
                        map_npcs[p.map_id] = npcs
                    end
                    local lst = world.get_state("link_" .. p.id)
                    local link_open = lst ~= nil and (tonumber(lst.open_until) or 0) > world.tick
                    for _, m in ipairs(here) do
                        for s = 1, 4 do
                            local cidx, on = get_slot(vars, m.id, s)
                            local cond = on and CONDITIONS[cidx] or nil
                            if cond and is_cond_unlocked(vars, cond) then
                                local cdk = m.id .. "_" .. cond.key
                                if now >= (ov.dir_cd[cdk] or 0) then
                                    if eval_condition(world, p, vars, m, cond, ov, now, npcs, link_open) then
                                        ov.dir_cd[cdk] = now + (cond.cd or 5000)
                                        break
                                    end
                                end
                            end
                        end
                    end
                end
            end
        end
        for pid, _ in pairs(OVERRIDES) do
            if not live_players[pid] then OVERRIDES[pid] = nil end
        end
    end,
}

-- /cmd Quick Action Wheel Manual Overrides ---------------------------------------------------------
register.command("cmd", "Quick Action Wheel command: heal, attack, revive, hold, escape", 0, function(player, args, world)
    local sub = string.lower((args[1] or ""):gsub("^%s+", ""):gsub("%s+$", ""))
    local now = world.now_ms
    local ov = ov_for(player.id)
    local here = shared.party_here and shared.party_here(world, player) or {}

    local function cd_ok(key, ms)
        local rem = (ov.cmd_cd[key] or 0) - now
        if rem > 0 then
            world.send_message(player.id, "[CMD] " .. key .. " cooling down (" .. math.ceil(rem / 1000) .. "s).", "#94A3B8")
            return false
        end
        ov.cmd_cd[key] = now + ms
        return true
    end

    if sub == "heal" then
        if #here == 0 then
            world.send_message(player.id, "[CMD] Summon a companion first (/companions).", "#94A3B8")
            return
        end
        if not cd_ok("heal", 8000) then return end
        local php = player.vitals and player.vitals[LIFE]
        local amt = math.max(35, math.floor((php and php.max or 120) * 0.30))
        world.heal_player(player.id, amt, LIFE)
        for _, m in ipairs(here) do
            world.heal_npc(m.npc.map_id, m.npc.instance_id, amt, LIFE)
        end
        world.animation(player.map_id, player.x, player.y, 12)
        world.floating_text(player.map_id, player.x, player.y - 1, "CMD: HEAL +" .. amt, "heal", "#4ADE80")
        if shared.party_say then shared.party_say(world, player, here[1].id, "On it — patching everyone up!") end
    elseif sub == "attack" then
        if #here == 0 then
            world.send_message(player.id, "[CMD] Summon a companion first (/companions).", "#94A3B8")
            return
        end
        if not cd_ok("attack", 6000) then return end
        ov.hold_until = 0
        world.set_variable(player.id, "party_hold_until_tick", 0)
        local tgt = nearest_hostile(world, player.map_id, player.x, player.y, 8)
        if tgt == nil then
            world.send_message(player.id, "[CMD] No hostile targets in range.", "#94A3B8")
            return
        end
        local mult = math.max(1, #here)
        local dmg = math.max(20, math.floor(((player.level or 1) * 5 + 14) * mult))
        world.damage_npc(player.map_id, tgt.instance_id, dmg, LIFE, player.id)
        world.animation(player.map_id, tgt.x, tgt.y, 14)
        world.floating_text(player.map_id, tgt.x, tgt.y - 1, "FOCUS -" .. dmg, "crit", "#F87171")
        if shared.party_say then shared.party_say(world, player, here[1].id, "Focusing " .. (tgt.name or "target") .. "!") end
    elseif sub == "revive" then
        local comps = player.companions or {}
        if #comps == 0 then
            world.send_message(player.id, "[CMD] Summon a companion first (/companions).", "#94A3B8")
            return
        end
        local is_mine = {}
        for _, cid in ipairs(comps) do
            is_mine["companion-" .. player.id .. "-" .. cid] = true
        end
        local fallen = {}
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.instance_id and is_mine[npc.instance_id] and not npc.is_alive then
                fallen[#fallen + 1] = npc
            end
        end
        if #fallen > 0 then
            if world.item_count(player.id, 88) < 1 then
                world.send_message(player.id, "[CMD] Need a Revive Shard to reconstruct fallen companions!", "#F87171")
                return
            end
            if not cd_ok("revive", 18000) then return end
            world.remove_item(player.id, 88, 1)
            for _, npc in ipairs(fallen) do
                world.remove_npc(player.map_id, npc.instance_id)
            end
            world.animation(player.map_id, player.x, player.y, 18)
            world.floating_text(player.map_id, player.x, player.y - 1, "CMD: REVIVED " .. #fallen .. "!", "info", "#4ADE80")
            world.send_message(player.id, "[CMD] Reconstructed " .. #fallen .. " fallen companion(s)!", "#4ADE80")
        else
            if not cd_ok("revive", 18000) then return end
            local php = player.vitals and player.vitals[LIFE]
            local amt = math.max(60, math.floor((php and php.max or 120) * 0.50))
            world.heal_player(player.id, amt, LIFE)
            world.heal_player(player.id, 60, "mp")
            for _, m in ipairs(here) do
                world.heal_npc(m.npc.map_id, m.npc.instance_id, amt, LIFE)
            end
            world.animation(player.map_id, player.x, player.y, 18)
            world.floating_text(player.map_id, player.x, player.y - 1, "CMD: RALLY!", "info", "#38BDF8")
            if #here > 0 and shared.party_say then shared.party_say(world, player, here[1].id, "Stabilizing vitals — back in the fight!") end
        end
    elseif sub == "hold" then
        if not cd_ok("hold", 3000) then return end
        ov.hold_until = now + 8000
        world.set_variable(player.id, "party_hold_until_tick", world.tick + 160)
        world.floating_text(player.map_id, player.x, player.y - 1, "HOLD FIRE (8s)", "info", "#FACC15")
        world.send_message(player.id, "[CMD] Companions holding fire for 8s — Rewrite [G] ready!", "#FACC15")
        if #here > 0 and shared.party_say then shared.party_say(world, player, here[1].id, "Holding fire — take the Rewrite!") end
    elseif sub == "escape" then
        if shared.is_town(player.map_id) then
            world.send_message(player.id, "You are already in Nullgate Plaza.", "#94A3B8")
            return
        end
        if not cd_ok("escape", 15000) then return end
        local home, hx, hy, tname = shared.home_town_info(player)
        world.animation(player.map_id, player.x, player.y, 18)
        world.warp_player(player.id, home, hx, hy)
        world.send_message(player.id, "[CMD] Emergency extract to " .. tname .. "!", "#38BDF8")
    else
        world.send_message(player.id, "Usage: /cmd <heal|attack|revive|hold|escape>", "#94A3B8")
    end
end)
