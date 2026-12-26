-- Morgana Scrimmage: server-side combat, bullet-hell patterns, LOS checks,
-- interactive Supply Caches / Med-Bay Consoles, and destructible barrels / crates (30 TPS).

local BOSS_TICK = 0

local function dist_tiles(ax, ay, bx, by)
    local dx = ax - bx
    local dy = ay - by
    return math.sqrt(dx * dx + dy * dy)
end

local function visible_player(world, map_id, players, nx, ny, max_dist)
    for _, p in pairs(players) do
        if dist_tiles(p.x, p.y, nx, ny) <= max_dist and world.line_of_sight(map_id, nx, ny, p.x, p.y) then
            return p
        end
    end
    return nil
end

local function spawn_dungeon_props(world, map_id, map_players, npcs)
    local key = "props_" .. tostring(map_id)
    if world.get_state(key) then return end
    world.set_state(key, { done = "1" })
    local m = world.get_map(map_id)
    -- Sectors only: a ranked arena stays symmetrical.
    if not m or m.moral ~= "INSTANCED_DUNGEON" or m.width < 12 or m.height < 12 then return end

    local placed = {}
    local function is_clear(tx, ty)
        if not world.is_walkable(map_id, tx, ty) then return false end
        for _, p in pairs(map_players) do
            if dist_tiles(p.x, p.y, tx, ty) < 3.0 then return false end
        end
        for _, n in pairs(npcs) do
            if n.is_alive and dist_tiles(n.x, n.y, tx, ty) < 2.0 then return false end
        end
        for _, pt in ipairs(placed) do
            if dist_tiles(pt.x, pt.y, tx, ty) < 2.5 then return false end
        end
        return true
    end

    local function place_kind(npc_id, target_count)
        local count = 0
        for _ = 1, 140 do
            if count >= target_count then break end
            local tx = world.random(2, m.width - 3)
            local ty = world.random(2, m.height - 3)
            if is_clear(tx, ty) then
                world.spawn_npc(map_id, npc_id, tx, ty)
                table.insert(placed, { x = tx, y = ty })
                count = count + 1
            end
        end
    end

    -- 6 Explosive Fuel Barrels (16) and 4 Smashable Salvage Crates (17)
    place_kind(16, 6)
    place_kind(17, 4)
end

local function hp_percent(npc)
    local hp = npc.vitals and npc.vitals.hp
    if not hp or hp.max <= 0 then return 100 end
    return hp.cur * 100 / hp.max
end

-- One enemy volley; its damage grows with the monster (squad size, tier, depth, variant, boss phase, enrage).
local function volley(world, npc, opts)
    opts.source_id = npc.instance_id
    opts.is_player = false
    opts.x = npc.x
    opts.y = npc.y
    opts.sprite_id = 4
    opts.hit_radius_px = 14
    opts.scale_with_source = true
    world.spawn_bullet_pattern(npc.map_id, opts)
end

-- Bullet patterns by NPC id: range (tiles) at which a visible player sets them off, and what a beat (one second) fires.
-- Boss thresholds match the phases of their "encounter" in data/npcs.
local PATTERNS = {
    -- Defense Turret: aimed 3-shot spread
    [12] = { range = 12, fire = function(world, npc, beat)
        if beat % 2 == 0 then
            volley(world, npc, { pattern = "aimed", count = 3, spread_deg = 28, speed = 6.5, range_px = 340, damage = 9 })
        end
    end },
    -- Lancer Drone: a sight line for a second, then one fast bolt
    [18] = { range = 10, fire = function(world, npc, beat, target)
        if beat % 3 == 1 then
            world.skill_effect(npc.map_id, "telegraph_line", npc.x, npc.y, target.x, target.y, 6, 28)
        elseif beat % 3 == 2 then
            volley(world, npc, { pattern = "aimed", count = 1, speed = 13, range_px = 420, damage = 20 })
        end
    end },
    -- Hangar Warden Mech (Sector 1 boss): aimed fans and radial rings, denser each phase
    [14] = { range = 16, fire = function(world, npc, beat)
        local hp = hp_percent(npc)
        local phase = hp <= 30 and 3 or hp <= 65 and 2 or 1
        if beat % (phase == 3 and 2 or 3) == 0 then
            volley(world, npc, { pattern = "radial", count = 8 + phase * 3, angle_deg = (beat * 18) % 360, speed = 5.0, range_px = 380, damage = 11 })
        elseif phase == 3 or beat % 2 == 0 then
            volley(world, npc, { pattern = "aimed", count = 3 + phase * 2, spread_deg = 40 + phase * 12, speed = 7.0, range_px = 420, damage = 10 })
        end
    end },
    -- Overlord Mech Prime (Sector 2 boss): spirals and aimed fans, plus closing rings at the end
    [15] = { range = 18, fire = function(world, npc, beat)
        local hp = hp_percent(npc)
        local phase = hp <= 35 and 3 or hp <= 70 and 2 or 1
        if beat % 2 == 0 then
            volley(world, npc, { pattern = "spiral", count = 9 + phase * 3, arms = 2 + phase, spiral_step_deg = 24, angle_deg = (beat * 30) % 360,
                speed = 5.5, speed_step = 0.35, range_px = 440, damage = 13 })
        elseif phase == 3 and beat % 4 == 1 then
            volley(world, npc, { pattern = "radial", count = 18, angle_deg = (beat * 7) % 360, speed = 4.2, range_px = 440, damage = 12 })
        else
            volley(world, npc, { pattern = "aimed", count = 5, spread_deg = 44, speed = 7.8, range_px = 440, damage = 12 })
        end
    end },
}

-- What happens once a sector's boss is down (defined with the run upgrades below)
local sector_cleared, show_offer, drop_stale_offer
local BOSSES = { [14] = true, [15] = true }

register.tick({
    every = 30,
    run = function(world)
        BOSS_TICK = BOSS_TICK + 1
        local seen_maps = {}
        local players = world.players()
        if not players then return end

        local threats = {}
        for _, p in pairs(players) do
            local map_id = p.map_id
            drop_stale_offer(world, p)
            if map_id then
                -- "threat_here" is what the HUD shows: 0 in the hub, the sector's own threat + 1 in a run (the threat of whoever
                -- opened it, not always this player's), -1 in the arena, which has none.
                if not threats[map_id] then
                    local m = world.get_map(map_id)
                    local moral = m and m.moral or ""
                    threats[map_id] = moral == "INSTANCED_DUNGEON" and (m.tier or 0) + 1 or moral == "ARENA" and -1 or 0
                end
                if (p.variables and p.variables["threat_here"] or 0) ~= threats[map_id] then
                    world.set_variable(p.id, "threat_here", threats[map_id])
                end
            end
            if map_id and not seen_maps[map_id] then
                seen_maps[map_id] = true
                local map_players = world.players_on_map(map_id)
                local npcs = world.npcs_on_map(map_id)
                if npcs and map_players then
                    if map_id >= 1000000 then
                        spawn_dungeon_props(world, map_id, map_players, npcs)
                    end
                    for _, npc in pairs(npcs) do
                        local pattern = npc.is_alive and PATTERNS[npc.npc_id]
                        if pattern then
                            local target = visible_player(world, map_id, map_players, npc.x, npc.y, pattern.range)
                            if target then pattern.fire(world, npc, BOSS_TICK, target) end
                        elseif BOSSES[npc.npc_id] and not npc.is_alive then
                            sector_cleared(world, npc, map_players)
                        end
                    end
                end
            end
        end
    end
})

-- Upgrade Bench (NPC 20, Aegis Hub): makes worn gear stronger for Salvage Cores and Credits, with no chance of failure.
-- The cores, levels and rarities are "gearUpgrade" in game.json (keep both in step); the Credits are charged here.
local BENCH = 20
local PLUS_CORES = { 2, 4, 6, 9, 12 }
local PLUS_CREDITS = { 100, 250, 500, 900, 1500 }
local RARITIES = {
    { id = "standard", name = "Standard", color = "#94A3B8" },
    { id = "modded", name = "Modded", color = "#38BDF8", cores = 5, credits = 300 },
    { id = "prototype", name = "Prototype", color = "#C084FC", cores = 12, credits = 1000 },
    { id = "mythic", name = "Mythic", color = "#FBBF24", cores = 30, credits = 3000 },
}
local BENCH_SLOTS = { "WEAPON", "HELMET", "ARMOR", "BOOTS" }

local function rarity_index(id)
    for i, r in ipairs(RARITIES) do
        if r.id == id then return i end
    end
    return 1
end

-- What the next step on a worn piece costs, or nil when it is at its best. kind: "plus" or "rarity".
local function bench_step(gear, kind)
    if kind == "plus" then
        local n = gear.plus + 1
        if not PLUS_CORES[n] then return nil end
        return { cores = PLUS_CORES[n], credits = PLUS_CREDITS[n], effect = "ENHANCE", name = "+" .. n }
    end
    local r = RARITIES[rarity_index(gear.rarity) + 1]
    if not r then return nil end
    return { cores = r.cores, credits = r.credits, effect = "UPGRADE_QUALITY", name = r.name }
end

-- gear, cores and credits are passed in after an upgrade, because the new values are not readable until the script returns.
local function show_bench(world, player, gear, cores, credits)
    gear = gear or world.equipped_gear(player.id)
    cores = cores or world.item_count(player.id, 2)
    credits = credits or world.item_count(player.id, 1)
    local cards = {}
    for _, slot in ipairs(BENCH_SLOTS) do
        local g = gear[slot]
        if g then
            local gain = slot == "WEAPON" and "+2 damage" or "+1 defense"
            if g.plus > 0 then gain = gain .. " (" .. (slot == "WEAPON" and "+" .. g.plus * 2 or "+" .. g.plus) .. " so far)" end
            for _, kind in ipairs({ "plus", "rarity" }) do
                local step = bench_step(g, kind)
                local title = g.name .. (g.plus > 0 and " +" .. g.plus or "")
                if step then
                    local what = kind == "plus" and (step.name .. ": " .. gain) or (step.name .. ": new random bonuses")
                    cards[#cards + 1] = { id = kind .. ":" .. slot, action = kind .. ":" .. slot, title = title, icon_id = g.item_id,
                        subtitle = what, badge = step.cores .. " cores, " .. step.credits .. " cr",
                        color = kind == "plus" and "#38BDF8" or "#C084FC", enabled = cores >= step.cores and credits >= step.credits }
                else
                    cards[#cards + 1] = { id = kind .. ":" .. slot, title = title, icon_id = g.item_id, color = "#94A3B8", enabled = false,
                        subtitle = kind == "plus" and "Highest level reached" or "Best rarity reached", badge = "MAX" }
                end
            end
        end
    end
    local lines = { "You have " .. cores .. " Salvage Cores and " .. credits .. " Credits. Upgrades never fail.", "Damage adds to every shot and skill. Each point of Defense makes your Hull last about 3% longer against machines." }
    if #cards == 0 then lines[#lines + 1] = "Wear a weapon or armor first (Menu > Items), then come back." end
    world.open_window(player.id, {
        name = "bench", layout = "compact", title = "Upgrade Bench: worn gear", hook = "bench_window",
        lines = lines, card_columns = 2, cards = cards, buttons = { { id = "salvage", label = "Salvage spare gear", color = "#F97316" } }
    })
end

-- Salvage: breaks spare gear in the bag down into Salvage Cores, at the Upgrade Bench or an Extraction Beacon. Worn gear is never
-- listed. A piece gives 1 core, more for its rarity, and half of the cores its + levels cost (never all, so it cannot be farmed).
local SALVAGE_RARITY = { 0, 2, 5, 14 }
local SALVAGE_PAGE = 8

local function salvage_cores(piece)
    local spent = 0
    for n = 1, piece.plus do spent = spent + (PLUS_CORES[n] or 0) end
    return 1 + SALVAGE_RARITY[rarity_index(piece.rarity)] + math.floor(spent / 2)
end

-- The gear in the bag, best salvage first; plain pieces (Standard, no + levels) are what "All plain gear" takes.
local function salvage_list(world, player)
    local list = {}
    for _, s in ipairs(world.bag(player.id) or {}) do
        local def = world.get_item(s.item_id)
        if def and (def.type == "WEAPON" or def.type == "ARMOR" or def.type == "HELMET" or def.type == "BOOTS") then
            local piece = { slot = s.slot, item_id = s.item_id, plus = s.plus, rarity = s.rarity, name = def.name .. (s.plus > 0 and " +" .. s.plus or "") }
            piece.cores = salvage_cores(piece)
            piece.plain = s.plus == 0 and rarity_index(s.rarity) == 1
            -- Names the exact piece, so a tap on an old window never takes something else that moved into its slot.
            piece.key = s.slot .. "-" .. s.item_id .. "-" .. s.plus .. "-" .. rarity_index(s.rarity)
            list[#list + 1] = piece
        end
    end
    table.sort(list, function(a, b)
        if a.cores ~= b.cores then return a.cores > b.cores end
        return a.slot < b.slot
    end)
    return list
end

local function near_salvage(world, player)
    for _, n in pairs(world.npcs_on_map(player.map_id) or {}) do
        if (n.npc_id == BENCH or n.npc_id == 19) and dist_tiles(n.x, n.y, player.x, player.y) <= 4 then return true end
    end
    return false
end

-- list and cores are passed in after a salvage, because the new bag is not readable until the script returns.
local function show_salvage(world, player, page, list, cores)
    list = list or salvage_list(world, player)
    cores = cores or world.item_count(player.id, 2)
    local pages = math.max(1, math.ceil(#list / SALVAGE_PAGE))
    page = math.max(1, math.min(page or 1, pages))
    local cards, plain, plain_cores = {}, 0, 0
    for i, p in ipairs(list) do
        if p.plain then plain, plain_cores = plain + 1, plain_cores + p.cores end
        if i > (page - 1) * SALVAGE_PAGE and i <= page * SALVAGE_PAGE then
            local r = RARITIES[rarity_index(p.rarity)]
            cards[#cards + 1] = { id = "one:" .. p.key, action = "one:" .. p.key, title = p.name, icon_id = p.item_id,
                subtitle = r.name, badge = "+" .. p.cores .. (p.cores == 1 and " core" or " cores"), color = r.color, enabled = true }
        end
    end
    local lines = { "Tap a piece to break it down into Salvage Cores. You have " .. cores .. ". Gear you wear is not listed." }
    if #list == 0 then lines[#lines + 1] = "No spare gear in your bag. Machines and bosses drop it." end
    local buttons = {}
    if plain > 0 then buttons[#buttons + 1] = { id = "plain", label = "All plain gear (" .. plain .. "): +" .. plain_cores, color = "#F97316" } end
    if page > 1 then buttons[#buttons + 1] = { id = "page:" .. (page - 1), label = "Previous" } end
    if page < pages then buttons[#buttons + 1] = { id = "page:" .. (page + 1), label = "More gear" } end
    buttons[#buttons + 1] = { id = "close", label = "Done" }
    world.open_window(player.id, {
        name = "salvage", layout = "compact", title = "Salvage gear", hook = "salvage_window",
        lines = lines, card_columns = 2, cards = cards, buttons = buttons
    })
end

local function confirm_salvage(world, player, yes, text)
    world.open_window(player.id, {
        name = "salvage", layout = "compact", title = "Salvage gear", hook = "salvage_window", lines = { text, "This cannot be undone." },
        buttons = { { id = yes, label = "Salvage", color = "#F97316" }, { id = "page:1", label = "Keep" } }
    })
end

register.event_command("salvage_window", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, "salvage")
        return
    end
    if not near_salvage(world, player) then
        world.close_window(player.id, "salvage")
        world.send_message(player.id, "Salvage gear at the Upgrade Bench or an Extraction Beacon.", "#94A3B8")
        return
    end
    local list = salvage_list(world, player)
    local kind, key = string.match(button, "^(%a+):?(.*)$")
    if kind == "page" then
        show_salvage(world, player, tonumber(key), list)
        return
    end
    local taken, kept, cores = {}, {}, 0
    for _, p in ipairs(list) do
        if ((kind == "one" or kind == "sure") and p.key == key) or ((kind == "plain" or kind == "allsure") and p.plain) then
            taken[#taken + 1] = p
            cores = cores + p.cores
        else
            kept[#kept + 1] = p
        end
    end
    if #taken == 0 then
        show_salvage(world, player, 1, list)
        return
    end
    if kind == "one" and not taken[1].plain then
        confirm_salvage(world, player, "sure:" .. key, "Break down " .. RARITIES[rarity_index(taken[1].rarity)].name .. " " .. taken[1].name .. " for " .. cores .. " Salvage Cores?")
        return
    elseif kind == "plain" then
        local names = {}
        for i, p in ipairs(taken) do if i <= 6 then names[#names + 1] = p.name end end
        local more = #taken > 6 and " and " .. (#taken - 6) .. " more" or ""
        confirm_salvage(world, player, "allsure", "Break down " .. table.concat(names, ", ") .. more .. " for " .. cores .. (cores == 1 and " Salvage Core?" or " Salvage Cores?"))
        return
    end
    for _, p in ipairs(taken) do world.remove_item(player.id, p.item_id, 1, p.slot) end
    world.give_item(player.id, 2, cores)
    world.play_sound(player.id, "ui_confirm")
    world.send_message(player.id, "Salvaged " .. (#taken == 1 and taken[1].name or #taken .. " pieces") .. ": +" .. cores .. (cores == 1 and " Salvage Core." or " Salvage Cores."), "#38BDF8")
    show_salvage(world, player, 1, kept, world.item_count(player.id, 2) + cores)
end)

register.event_command("bench_window", function(player, event_id, params, world)
    if params.button == "salvage" then
        world.close_window(player.id, "bench")
        show_salvage(world, player)
        return
    end
    local kind, slot = string.match(params.button or "", "^(%a+):(%u+)$")
    if kind ~= "plus" and kind ~= "rarity" then return end
    local near = false
    for _, n in pairs(world.npcs_on_map(player.map_id) or {}) do
        if n.npc_id == BENCH and dist_tiles(n.x, n.y, player.x, player.y) <= 4 then near = true end
    end
    if not near then
        world.close_window(player.id, "bench")
        world.send_message(player.id, "Stand next to the Upgrade Bench to use it.", "#94A3B8")
        return
    end
    local gear = world.equipped_gear(player.id)
    local g = gear[slot]
    local step = g and bench_step(g, kind)
    if not step then return end
    local cores, credits = world.item_count(player.id, 2), world.item_count(player.id, 1)
    if cores < step.cores or credits < step.credits then
        world.send_message(player.id, "You need " .. step.cores .. " Salvage Cores and " .. step.credits .. " Credits for that.", "#F87171")
        return
    end
    world.remove_item(player.id, 1, step.credits)
    world.upgrade_gear(player.id, step.effect, slot)
    world.play_sound(player.id, "ui_confirm")
    if kind == "plus" then g.plus = g.plus + 1 else g.rarity = RARITIES[rarity_index(g.rarity) + 1].id end
    show_bench(world, player, gear, cores - step.cores, credits - step.credits)
end)

register.npc_talk({
    npcs = { 7, 8, 19, BENCH },
    talk = function(player, npc, world)
        if npc.npc_id == 19 then
            if show_offer(world, player) then return end
            world.open_window(player.id, {
                name = "extract", layout = "compact", title = "Extraction Beacon", hook = "extract_window",
                lines = { "Return to Aegis Hub with everything you found? Run upgrades are lost. The stairs lead deeper, where threat keeps rising." },
                buttons = { { id = "extract", label = "Extract", color = "#38BDF8" }, { id = "salvage", label = "Salvage gear", color = "#F97316" }, { id = "stay", label = "Stay" } }
            })
        elseif npc.npc_id == BENCH then
            show_bench(world, player)
        elseif npc.npc_id == 8 then
            -- Supply Cache: crisp one-time loot burst + remove cache
            world.give_item(player.id, 3, 1)  -- Med-Stim
            world.give_item(player.id, 4, 1)  -- Energy Cell
            world.give_item(player.id, 1, 45) -- Credits
            local extra = ""
            if world.random(1, 100) <= 35 then
                world.give_item(player.id, 2, 1) -- Salvage Core
                extra = " +Core"
            end
            world.play_sound(player.id, "ui_confirm")
            world.animation(npc.map_id, npc.x, npc.y, 1)
            world.floating_text(npc.map_id, npc.x, npc.y, "+Med +EN +45Cr" .. extra, "LOOT", "#FACC15")
            world.send_message(player.id, "Supply Cache opened: +1 Med-Stim, +1 Energy Cell, +45 Credits" .. (extra ~= "" and ", +1 Salvage Core" or "") .. "!", "#FACC15")
            world.remove_npc(npc.map_id, npc.instance_id)
        elseif npc.npc_id == 7 then
            -- Med-Bay Console: restores Hull, Energy & Thruster with 10s cooldown
            local key = "mb_" .. tostring(npc.instance_id)
            local st = world.get_state(key)
            local ready_at = st and tonumber(st.ready) or 0
            if BOSS_TICK < ready_at then
                world.play_sound(player.id, "ui_cancel")
                world.floating_text(npc.map_id, npc.x, npc.y, "RECHARGING...", "INFO", "#94A3B8")
                return
            end
            world.set_state(key, { ready = tostring(BOSS_TICK + 10) })
            world.heal_player(player.id, 9999, "hp")
            world.heal_player(player.id, 9999, "en")
            world.heal_player(player.id, 9999, "thr")
            world.play_sound(player.id, "shield")
            world.animation(npc.map_id, npc.x, npc.y, 3)
            world.floating_text(npc.map_id, npc.x, npc.y, "HULL & EN RESTORED!", "HEAL", "#4ADE80")
            world.send_message(player.id, "Med-Bay nanites restored Hull, Energy, and Thruster!", "#4ADE80")
        end
    end
})

-- Smashable Salvage Crate: credits and a chance of supplies for whoever broke it
local function crate_loot(world, player_id, map_id, x, y)
    local cr = world.random(20, 40)
    world.give_item(player_id, 1, cr)
    local roll = world.random(1, 100)
    local bonus = ""
    if roll <= 35 then
        world.give_item(player_id, 3, 1)
        bonus = " +Med"
    elseif roll <= 70 then
        world.give_item(player_id, 4, 1)
        bonus = " +EN"
    elseif roll <= 85 then
        world.give_item(player_id, 2, 1)
        bonus = " +Core"
    end
    world.play_sound(player_id, "ui_confirm")
    world.animation(map_id, x, y, 1)
    world.floating_text(map_id, x, y, "+" .. tostring(cr) .. "Cr" .. bonus, "LOOT", "#FACC15")
end

local BARREL_TILES = 3.5
local BARREL_DAMAGE = 85         -- to machines, crates and other barrels
local BARREL_PLAYER_DAMAGE = 40  -- to each player in reach, once per chain

-- Explosive Fuel Barrel: blasts everything near it, setting off other barrels
local function explode_barrel(world, attacker_id, hit)
    local map_id = hit.map_id
    local npcs = world.npcs_on_map(map_id) or {}
    local players = world.players_on_map(map_id) or {}
    local blasted = { [hit.instance_id] = true }
    local queue = { { x = hit.x, y = hit.y } }
    local head = 1
    world.play_sound(attacker_id, "explosion")
    while head <= #queue and head <= 8 do
        local b = queue[head]
        head = head + 1
        world.animation(map_id, b.x, b.y, 2)
        world.skill_effect(map_id, "trap_blast", b.x, b.y, b.x, b.y, 3, 12)
        world.floating_text(map_id, b.x, b.y, "BOOM!", "CRIT", "#FF5E1A")
        for _, other in pairs(npcs) do
            if other.is_alive and other.npc_id >= 10 and other.npc_id ~= 19 and not blasted[other.instance_id]
                and dist_tiles(b.x, b.y, other.x, other.y) <= BARREL_TILES then
                blasted[other.instance_id] = true
                world.damage_npc(map_id, other.instance_id, BARREL_DAMAGE, "hp", attacker_id)
                if other.npc_id == 16 then
                    table.insert(queue, { x = other.x, y = other.y })
                elseif other.npc_id == 17 then
                    crate_loot(world, attacker_id, map_id, other.x, other.y)
                end
            end
        end
        for _, p in pairs(players) do
            local hp = p.vitals and p.vitals.hp
            if hp and hp.cur > 0 and not blasted[p.id] and dist_tiles(b.x, b.y, p.x, p.y) <= BARREL_TILES then
                blasted[p.id] = true
                world.damage_player(p.id, BARREL_PLAYER_DAMAGE, "hp", hit.instance_id)
            end
        end
    end
end

register.combat_observer({
    after_skill_hit = function(attacker, hit, world)
        if not hit or not hit.killed or not attacker or not attacker.id then return end
        if hit.npc_id == 16 then
            explode_barrel(world, attacker.id, hit)
        elseif hit.npc_id == 17 then
            crate_loot(world, attacker.id, hit.map_id, hit.x, hit.y)
        end
    end
})

-- Upgrades come only from bosses, so the engine's own "/boon offer" command (free for anyone) is switched off.
register.plugin({ id = "run-upgrades", replaces = { "boons" } })

-- Run upgrades: after a boss every squad member picks one of three. The effects live in "boons" in game.json (same ids and
-- stack limits); the engine keeps the stacks in the player variable "boon:<id>" and clears them when the run ends.
local UPGRADES = {
    { id = "coils", icon = 18, name = "Overcharged Coils", text = "+5 weapon damage", max = 10, color = "#F97316" },
    { id = "servos", icon = 19, name = "Heavy Servos", text = "+4 Firepower", max = 10, color = "#EF4444" },
    { id = "flux", icon = 2, name = "Flux Capacitor", text = "+5 Tech (+40 Energy)", max = 10, color = "#A78BFA" },
    { id = "reflex", icon = 16, name = "Reflex Weave", text = "+5 Reflex", max = 10, color = "#FACC15" },
    { id = "plating", icon = 20, name = "Reactive Plating", text = "+4 Plating (+40 Hull)", max = 10, color = "#94A3B8" },
    { id = "targeting", icon = 17, name = "Targeting Link", text = "+6% critical chance", max = 5, color = "#38BDF8" },
    { id = "siphon", icon = 3, name = "Nanite Siphon", text = "Heal 1% of damage dealt", max = 3, color = "#4ADE80" },
}
local function stacks_of(player, id)
    return (player.variables or {})["boon:" .. id] or 0
end

local function in_sector(world, player)
    local m = world.get_map(player.map_id)
    return m ~= nil and m.moral == "INSTANCED_DUNGEON"
end

-- Shows the player's open offer; false when there is none. The window can be closed (a dropped connection would
-- otherwise leave one that never goes away), and the beacon shows the same choices again.
-- A new offer is passed in, because set_state is not readable until the script returns.
function show_offer(world, player, new_offer)
    local offer = new_offer or world.get_state("offer_" .. player.id)
    if not offer or not in_sector(world, player) then return false end
    local cards = {}
    for _, u in ipairs(UPGRADES) do
        if offer[u.id] then
            cards[#cards + 1] = { id = u.id, title = u.name, subtitle = u.text, action = u.id, color = u.color, icon_id = u.icon,
                badge = tostring(stacks_of(player, u.id)) .. "/" .. tostring(u.max) }
        end
    end
    world.open_window(player.id, {
        name = "upgrade", layout = "compact", title = "Sector cleared: pick an upgrade", hook = "upgrade_window",
        lines = { "Lasts until this run ends. To choose later, use the Extraction Beacon." }, card_columns = 3, cards = cards
    })
    return true
end

-- An offer ends when its owner leaves the sectors.
function drop_stale_offer(world, player)
    local key = "offer_" .. player.id
    if world.get_state(key) and not in_sector(world, player) then
        world.set_state(key, nil)
        world.close_window(player.id, "upgrade")
    end
end

local function offer_upgrade(world, player)
    local pool = {}
    for _, u in ipairs(UPGRADES) do
        if stacks_of(player, u.id) < u.max then pool[#pool + 1] = u end
    end
    if #pool == 0 then
        world.set_state("offer_" .. player.id, nil)
        return
    end
    local offer = {}
    for _ = 1, math.min(3, #pool) do
        offer[table.remove(pool, world.random(1, #pool)).id] = "1"
    end
    world.set_state("offer_" .. player.id, offer)
    show_offer(world, player, offer)
end

-- Checked on the tick rather than in on_kill, which runs before the boss counts as dead.
function sector_cleared(world, boss, map_players)
    local key = "cleared_" .. tostring(boss.map_id) .. "_" .. boss.instance_id
    if world.get_state(key) then return end
    world.set_state(key, { done = "1" })
    world.spawn_npc(boss.map_id, 19, boss.x, boss.y)
    for _, p in pairs(map_players) do offer_upgrade(world, p) end
end

register.event_command("upgrade_window", function(player, event_id, params, world)
    local key = "offer_" .. player.id
    local offer = world.get_state(key)
    local choice = params.button or ""
    if offer and not offer[choice] and in_sector(world, player) then return end
    world.close_window(player.id, "upgrade")
    world.set_state(key, nil)
    -- An offer is good only inside the run that earned it, so no upgrade leaks into the hub or the arena.
    if not offer or not in_sector(world, player) then return end
    for _, u in ipairs(UPGRADES) do
        if u.id == choice and stacks_of(player, u.id) < u.max then
            world.set_variable(player.id, "boon:" .. u.id, stacks_of(player, u.id) + 1)
            world.play_sound(player.id, "ui_confirm")
            world.send_message(player.id, u.name .. " installed. Take the stairs deeper, or use the Extraction Beacon.", "#4ADE80")
        end
    end
end)

register.event_command("extract_window", function(player, event_id, params, world)
    world.close_window(player.id, "extract")
    if params.button == "salvage" then
        show_salvage(world, player)
        return
    end
    if params.button ~= "extract" or not in_sector(world, player) then return end
    for _, n in pairs(world.npcs_on_map(player.map_id) or {}) do
        if n.npc_id == 19 and dist_tiles(n.x, n.y, player.x, player.y) <= 4 then
            world.warp_player(player.id, 1, 17, 6)
            return
        end
    end
end)

register.on_kill(function(killer, xp, world)
    if killer and killer.id and xp >= 150 then
        world.send_message(killer.id, "High-value target neutralized! (+" .. tostring(xp) .. " XP)", "#38BDF8")
    end
end)
