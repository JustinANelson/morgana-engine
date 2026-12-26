-- Floor Protocols & Mid-Run Fragment Boons (maps 2..11)
local PLAZA_MAP = shared.PLAZA_MAP
local CORRUPTED = shared.CORRUPTED
local STATIC_MAX = shared.STATIC_MAX

local PROTOCOLS = {
    [1] = { id = 1, name = "OVERCLOCK",     color = "#F59E0B", desc = "+50% Link gain on this floor!" },
    [2] = { id = 2, name = "STATIC STORM",  color = "#22D3EE", desc = "Static builds over time; Rewrite grants +1 Fragment & purges 10 Static!" },
    [3] = { id = 3, name = "ROGUE HUNT",    color = "#F43F5E", desc = "A Rogue Diver stalks this floor!" },
    [4] = { id = 4, name = "DATA SURGE",    color = "#A855F7", desc = "Extra Data Chest and Supply Crates detected!" },
    [5] = { id = 5, name = "GUARDIAN ECHO", color = "#38BDF8", desc = "+25% Link gain & +1 bonus Clean Fragment on Guardian Rewrite!" },
}
shared.PROTOCOLS = PROTOCOLS

local BOON_CATALOG = {
    { id = "overclock_blade",  name = "Honed Edge",        desc = "+6 Attack Damage and +3% Crit Chance for this run." },
    { id = "aegis_kernel",     name = "Iron Kernel",       desc = "+8 Armor Defense and +3 VIT for this run." },
    { id = "vampiric_siphon",  name = "Leech Thread",      desc = "+6% Life Leech and +3 Attack Damage for this run." },
    { id = "precision_thread", name = "Deadeye Loop",      desc = "+6% Crit Chance and +3 AGI for this run." },
    { id = "arcane_capacitor", name = "Spell Capacitor",   desc = "+4 Attack Damage and +5 INT for this run." },
    { id = "link_catalyst",    name = "Link Catalyst",     desc = "+2 STR, +2 AGI, and +35% Link gain per stack." },
    { id = "rewrite_mend",     name = "Mending Rewrite",   desc = "+3 VIT, and Rewrite restores 25% Max HP per stack." },
    { id = "combo_shockwave",  name = "Breaker Shockwave", desc = "+4 STR, and combo finishers emit an AoE shockwave." },
    { id = "interrupt_surge",  name = "Counter Surge",     desc = "+4% Crit Chance, and slam interrupts heal 15% HP & +15 Link." },
    { id = "phase_nova",       name = "Phase Nova",        desc = "+3 INT, +3 VIT, and Phase Shift blasts nearby foes." },
}

local BOON_BY_ID = {}
for _, b in ipairs(BOON_CATALOG) do BOON_BY_ID[b.id] = b end

local ALL_DUNGEON_TEMPLATES = { [2] = true, [3] = true, [4] = true, [5] = true, [6] = true, [7] = true, [8] = true, [9] = true, [10] = true, [11] = true }
local DEEPER_TEMPLATES = { [6] = true, [7] = true, [8] = true, [9] = true, [10] = true, [11] = true }

local function pick_walkable_away(world, map, px, py, min_d, max_d, roll)
    for _ = 1, 80 do
        local x = roll(2, map.width - 3)
        local y = roll(2, map.height - 3)
        if world.is_walkable(map.id, x, y) then
            local d = math.max(math.abs(x - px), math.abs(y - py))
            if d >= min_d and d <= max_d then return x, y end
        end
    end
    return nil, nil
end

local function clear_run_boons_and_protocol(player, world)
    local vars = player.variables or {}
    if (vars.floor_protocol or 0) ~= 0 then
        world.set_variable(player.id, "floor_protocol", 0)
    end
    for _, b in ipairs(BOON_CATALOG) do
        local k = "boon:" .. b.id
        if (vars[k] or 0) ~= 0 then
            world.set_variable(player.id, k, 0)
        end
    end
    local pending = world.get_state("boon_choices_" .. player.id)
    if pending and pending.c1 and pending.c1 ~= "" then
        world.set_state("boon_choices_" .. player.id, {})
    end
end

local function open_boon_window(player, world, choices)
    local rows = {}
    local buttons = {}
    for idx, b in ipairs(choices) do
        local cur = (player.variables or {})["boon:" .. b.id] or 0
        local stack_lbl = cur > 0 and (" [Rank " .. (cur + 1) .. "]") or ""
        rows[#rows + 1] = { label = b.name .. stack_lbl, value = b.desc }
        buttons[#buttons + 1] = { id = "pick:" .. idx, label = tostring(idx) .. ". " .. b.name }
    end
    buttons[#buttons + 1] = { id = "close", label = "Decide Later (/boons)" }
    world.open_window(player.id, {
        name = "fragment_boon",
        hook = "fragment_boon_window",
        title = "Fragment Boon",
        lines = { "Select one run-only upgrade for the remainder of this Gate:" },
        rows = rows,
        buttons = buttons,
    })
end

register.on_enter_tile{ maps = { 1 }, run = function(player, tile, world)
    clear_run_boons_and_protocol(player, world)
end }

register.on_enter_tile{ maps = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, run = function(player, tile, world)
    local map = world.get_map(player.map_id)
    if map == nil or not ALL_DUNGEON_TEMPLATES[map.template_id] then return end
    local stamp = string.format("%d", map.instance_tick or 0)
    local pkey = "proto_" .. tostring(map.id)
    local pst = world.get_state(pkey)
    local proto_id
    if pst == nil or tostring(pst.stamp) ~= stamp then
        local roll = shared.rng(world.random(1, 2147483646) + map.id * 17)
        local max_p = DEEPER_TEMPLATES[map.template_id] and 5 or 4
        local prev = (player.variables or {}).floor_protocol or 0
        proto_id = roll(1, max_p)
        if proto_id == prev then proto_id = (proto_id % max_p) + 1 end
        world.set_state(pkey, { stamp = stamp, id = proto_id })
        if proto_id == 3 then
            local rx, ry = pick_walkable_away(world, map, player.x, player.y, 6, 14, roll)
            if rx ~= nil then
                local rogues = { 90, 91, 92, 93 }
                world.spawn_npc(map.id, rogues[roll(1, #rogues)], rx, ry, { variant = "none" })
                world.floating_text(map.id, player.x, player.y - 2, "ROGUE HUNTER DETECTED!", "info", "#F43F5E")
            end
        elseif proto_id == 4 then
            local cx, cy = pick_walkable_away(world, map, player.x, player.y, 5, 16, roll)
            if cx ~= nil then world.spawn_npc(map.id, 95, cx, cy, { variant = "none" }) end
            for _ = 1, 2 do
                local bx, by = pick_walkable_away(world, map, player.x, player.y, 4, 14, roll)
                if bx ~= nil then world.spawn_npc(map.id, 96, bx, by, { variant = "none" }) end
            end
        end
    else
        proto_id = tonumber(pst.id) or 1
    end

    local vars = player.variables or {}
    if (vars.floor_protocol or 0) ~= proto_id or (world.get_state("proto_seen_" .. map.id .. "_" .. player.id) or {}).stamp ~= stamp then
        world.set_state("proto_seen_" .. map.id .. "_" .. player.id, { stamp = stamp })
        world.set_variable(player.id, "floor_protocol", proto_id)
        local info = PROTOCOLS[proto_id] or PROTOCOLS[1]
        world.floating_text(map.id, player.x, player.y - 1, "PROTOCOL: " .. info.name, "info", info.color)
        world.send_message(player.id, "Floor Protocol: " .. info.name .. " (" .. info.desc .. ")", info.color)
    end

    if DEEPER_TEMPLATES[map.template_id] then
        local bkey = "boon_offered_" .. tostring(map.id) .. "_" .. tostring(player.id)
        local bst = world.get_state(bkey)
        if bst == nil or tostring(bst.stamp) ~= stamp then
            world.set_state(bkey, { stamp = stamp })
            local roll = shared.rng(math.abs((tonumber(map.instance_tick) or 1) + player.x * 31 + player.y * 17) + 7)
            local pool = {}
            local vars_now = player.variables or {}
            for _, b in ipairs(BOON_CATALOG) do
                if (vars_now["boon:" .. b.id] or 0) < 3 then
                    pool[#pool + 1] = b
                end
            end
            if #pool == 0 then
                world.send_message(player.id, "All Fragment Boons are already at max rank (3/3).", "#38BDF8")
                return
            end
            local choices = {}
            for _ = 1, 3 do
                if #pool == 0 then break end
                local idx = roll(1, #pool)
                choices[#choices + 1] = pool[idx]
                table.remove(pool, idx)
            end
            world.set_state("boon_choices_" .. player.id, {
                stamp = stamp,
                map_id = map.id,
                c1 = choices[1] and choices[1].id or "",
                c2 = choices[2] and choices[2].id or "",
                c3 = choices[3] and choices[3].id or "",
            })
            open_boon_window(player, world, choices)
        end
    end
end }

register.event_command("fragment_boon_window", function(player, event_id, params, world)
    local btn = params and params.button or ""
    if btn == "close" or btn == "" then
        world.close_window(player.id, "fragment_boon")
        return true
    end
    local idx = tonumber(string.match(btn, "^pick:(%d+)$"))
    if idx == nil then return true end
    local st = world.get_state("boon_choices_" .. player.id)
    local bid = st and st["c" .. tostring(idx)] or nil
    local chosen = bid and BOON_BY_ID[bid] or nil
    if chosen == nil then
        world.close_window(player.id, "fragment_boon")
        return true
    end
    local key = "boon:" .. chosen.id
    local cur = (player.variables or {})[key] or 0
    local nxt = math.min(3, cur + 1)
    world.set_variable(player.id, key, nxt)
    world.set_state("boon_choices_" .. player.id, {})
    world.close_window(player.id, "fragment_boon")
    world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 44, 12)
    world.floating_text(player.map_id, player.x, player.y - 2, "BOON: " .. string.upper(chosen.name) .. "!", "info", "#38BDF8")
    world.send_message(player.id, "Boon active: " .. chosen.name .. " (Rank " .. nxt .. ").", "#38BDF8")
    return true
end)

register.event_command("boons_status_window", function(player, event_id, params, world)
    world.close_window(player.id, "boons_status")
end)

register.command("boons", "Shows active Fragment Boons & Floor Protocol, or re-opens a pending Boon choice", 0, function(player, args, world)
    local pending = world.get_state("boon_choices_" .. player.id)
    if pending and pending.c1 and pending.c1 ~= "" and not shared.is_town(player.map_id) then
        local choices = {}
        for _, k in ipairs({ "c1", "c2", "c3" }) do
            local b = pending[k] and BOON_BY_ID[pending[k]] or nil
            if b then choices[#choices + 1] = b end
        end
        if #choices > 0 then
            open_boon_window(player, world, choices)
            return true
        end
    end
    local vars = player.variables or {}
    local proto = PROTOCOLS[vars.floor_protocol or 0]
    local s = shared.static_of and shared.static_of(vars) or (vars.static or 0)
    local static_note = s >= 60 and s < STATIC_MAX
        and ("Static " .. s .. "/100 [OVERCHARGED: +15% Skill DMG, +25% Link, Distortion!]")
        or ("Static " .. s .. "/100 (Push to 60+ for +15% Skill DMG & +25% Link)")
    local rows = {
        { label = "Floor Protocol", value = proto and (proto.name .. " — " .. proto.desc) or "None (Nullgate Plaza / Entry)" },
    }
    local active_count = 0
    for _, b in ipairs(BOON_CATALOG) do
        local stk = vars["boon:" .. b.id] or 0
        if stk > 0 then
            active_count = active_count + 1
            rows[#rows + 1] = { label = b.name .. " (Rank " .. stk .. "/3)", value = b.desc }
        end
    end
    if active_count == 0 then
        rows[#rows + 1] = { label = "Active Boons", value = "None yet — offered when descending to deeper floors." }
    end
    world.open_window(player.id, {
        name = "boons_status",
        hook = "boons_status_window",
        title = "Floor Protocol & Active Boons",
        lines = {
            static_note,
            "Active Fragment Boons: " .. active_count .. " (reset on returning to Nullgate Plaza)",
        },
        rows = rows,
        buttons = { { id = "close", label = "Close" } },
    })
    return true
end)

register.tick{ every = 120, run = function(world)
    for _, p in ipairs(world.players()) do
        if shared.is_town and shared.is_town(p.map_id) or p.map_id == PLAZA_MAP then
            clear_run_boons_and_protocol(p, world)
        elseif ((p.variables or {}).floor_protocol or 0) == 2 and p.is_alive ~= false then
            local has_corrupted = false
            for _, n in ipairs(world.npcs_on_map(p.map_id)) do
                if n.is_alive and n.variant == CORRUPTED then has_corrupted = true; break end
            end
            if has_corrupted then
                local before = shared.static_of(p.variables)
                local after = math.min(STATIC_MAX, before + 3)
                if after ~= before then
                    world.set_variable(p.id, "static", after)
                    world.skill_effect(p.map_id, "SCAN_WAVE", p.x, p.y, p.x, p.y, 44, 10)
                    world.floating_text(p.map_id, p.x, p.y - 1, "STATIC STORM +3", "info", "#22D3EE")
                end
            end
        end
    end
end }
