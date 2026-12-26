-- Dungeon Portals, Wave Spawns, Shrines, Chests, and Radar Pulse
local OS_APPS = shared.OS_APPS

local THEMES, SHAPES, DEPTHS_FLOOR, FIRST_FLOORS, BONUS_FLOOR_TIER, BOUNTY_MODS = shared.THEMES, shared.SHAPES, shared.DEPTHS_FLOOR, shared.FIRST_FLOORS, shared.BONUS_FLOOR_TIER, shared.BOUNTY_MODS
local ITEM_NAMES, CORRUPTED, LIFE, STATIC_MAX, PLAZA_MAP, EXPANSE_TEMPLATE = shared.ITEM_NAMES, shared.CORRUPTED, shared.LIFE, shared.STATIC_MAX, shared.PLAZA_MAP, shared.EXPANSE_TEMPLATE
local GOLD_ITEM = shared.GOLD_ITEM

do
-- Portals (roadmap 7.2) ---------------------------------------------------------------------------------------------
--
-- Every generated floor gets a few glowing Portals (NPC 17, placed with `world.spawn_npc` the first time someone steps on
-- that copy of the floor; `world.get_map(...).instance_tick` tells a fresh copy from an old one). Walk up to one (or tap
-- it) and it opens: most release a pack of the floor's own monsters, which may come out Corrupted as usual; the rest turn
-- out to hold treasure. A Rich area (or the event of the day) tips the odds toward treasure, and the danger tier makes the
-- packs bigger and the treasure richer.

local PORTAL_NPC = 17
local PORTALS_PER_FLOOR = 5
local PORTALS_PER_FIELD = 8          -- The Expanse is one big floor
local PORTAL_TREASURE_PERCENT = 0
local PORTAL_TREASURE_RICH_PERCENT = 0
local PORTAL_PACK_MIN, PORTAL_PACK_MAX = 2, 4
local PORTAL_MIN_GAP = 9             -- tiles between two portals, and from where the player arrives
local THEME_MONSTERS = {
    [1] = { 20, 21, 22 }, [2] = { 24, 25, 26 }, [3] = { 28, 29, 30 }, [4] = { 32, 33, 34 },
    [5] = { 36, 37, 38 }, [6] = { 40, 41, 42 }, [7] = { 44, 45, 46 }, [8] = { 48, 49, 50 },
}
local PORTAL_COLOR = "#22D3EE"
local PORTAL_TREASURE = { 13, 2, 3, 4, 20, 22, 81, 88 }
local PORTAL_FRAGMENT_PERCENT = 15
local GENERATED_TEMPLATES = { [2] = true, [3] = true, [4] = true, [5] = true, [6] = true, [7] = true, [8] = true, [9] = true, [10] = true, [11] = true }
local AMBUSH_SHOUTS = { "ambush!", "here they come!", "portal's live!", "behind you!" }

local function portal_key(map_id) return "portals_" .. map_id end

-- The portal record of a floor copy, or nil when this copy shared.has none yet.
local function portals_of(world, map_id, stamp)
    local st = world.get_state(portal_key(map_id))
    if st == nil or tostring(st.stamp) ~= stamp then return nil end
    return st
end

local function place_portals(player, world, map, stamp)
    local roll = shared.rng(world.random(1, 2147483646) + map.id * 31)
    local vars = player.variables or {}
    local tmod = shared.theme_mod_of(vars)
    local smod = (SHAPES[vars.gate_shape or 0] or {}).mod
    local dtrait = shared.trait_of(vars)
    local count = map.template_id == EXPANSE_TEMPLATE and PORTALS_PER_FIELD or PORTALS_PER_FLOOR
    if tmod == "savage" then count = count + 1 end
    if smod == "swarm" then count = count + 2 end
    if dtrait == "frenzied" then count = count + 2 end
    count = math.min(15, count)
    local st = { stamp = stamp, n = 0 }
    local placed = { { player.x, player.y } }
    local tries = 0
    while st.n < count and tries < 600 do
        tries = tries + 1
        local x, y = roll(2, map.width - 3), roll(2, map.height - 3)
        local ok = world.is_walkable(map.id, x, y) and world.is_walkable(map.id, x, y - 1)
        if ok and tries <= 380 then
            ok = world.is_walkable(map.id, x - 1, y) and world.is_walkable(map.id, x + 1, y)
        end
        if ok then
            for _, p in ipairs(placed) do
                if math.max(math.abs(p[1] - x), math.abs(p[2] - y)) < PORTAL_MIN_GAP then ok = false end
            end
        end
        if ok then
            st.n = st.n + 1
            local ptype = 1
            local tier = vars.dungeon_tier or 0
            local ambush_pct = dtrait == "haunted" and 45 or ((tier >= 1 or dtrait == "volatile") and 25 or 0)
            local surge_pct = (smod == "swarm" or tier >= 1 or dtrait == "brutal" or dtrait == "frenzied") and 35 or 0
            local r_pt = roll(1, 100)
            if r_pt <= ambush_pct then
                ptype = 3
            elseif r_pt <= ambush_pct + surge_pct then
                ptype = 2
            end
            local npc_kind = ptype == 3 and 99 or (ptype == 2 and 98 or PORTAL_NPC)
            world.spawn_npc(map.id, npc_kind, x, y, { id = "portal-" .. stamp .. "-" .. st.n, variant = "none" })
            st["p" .. st.n] = x .. "," .. y
            st["t" .. st.n] = ptype
            placed[#placed + 1] = { x, y }
        end
    end
    local is_expanse = (map.template_id == EXPANSE_TEMPLATE)
    local stray_spawned = false
    local stray_chance = (is_expanse or smod == "sanctuary") and 100 or 40
    if roll(1, 100) <= stray_chance then
        for _ = 1, 60 do
            local sx, sy = roll(1, map.width - 2), roll(1, map.height - 2)
            if world.is_walkable(map.id, sx, sy) then
                world.spawn_npc(map.id, 94, sx, sy, { id = "stray-" .. stamp, variant = "none" })
                placed[#placed + 1] = { sx, sy }
                stray_spawned = true
                break
            end
        end
    end
    local nodes_spawned = 0
    local altar_spawned = false
    if is_expanse then
        for _ = 1, 80 do
            local ax, ay = roll(2, map.width - 3), roll(2, map.height - 3)
            if world.is_walkable(map.id, ax, ay) and world.is_walkable(map.id, ax, ay - 1) then
                local ok = true
                for _, p in ipairs(placed) do
                    if math.max(math.abs(p[1] - ax), math.abs(p[2] - ay)) < 8 then ok = false break end
                end
                if ok then
                    world.spawn_npc(map.id, 7, ax, ay, { id = "altar-" .. stamp, variant = "none" })
                    placed[#placed + 1] = { ax, ay }
                    altar_spawned = true
                    break
                end
            end
        end
        for _ = 1, 180 do
            if nodes_spawned >= 4 then break end
            local nx, ny = roll(2, map.width - 3), roll(2, map.height - 3)
            if world.is_walkable(map.id, nx, ny) and world.is_walkable(map.id, nx, ny - 1) then
                local ok = true
                for _, p in ipairs(placed) do
                    if math.max(math.abs(p[1] - nx), math.abs(p[2] - ny)) < 8 then ok = false break end
                end
                if ok then
                    nodes_spawned = nodes_spawned + 1
                    world.spawn_npc(map.id, 101, nx, ny, { id = "node-" .. stamp .. "-" .. nodes_spawned, variant = "none" })
                    placed[#placed + 1] = { nx, ny }
                end
            end
        end
        world.send_message(player.id, "[Expanse Field] Detected " .. nodes_spawned .. " Signal Node(s)" .. (altar_spawned and ", a Data Altar" or "") .. (stray_spawned and ", and a Stray Signal" or "") .. "!", "#4ADE80")
    elseif stray_spawned then
        world.send_message(player.id, "[Floor Signal] A Stray Signal was detected on this floor!", "#4ADE80")
    end
    local chest_target = map.template_id == EXPANSE_TEMPLATE and 3 or 2
    if tmod == "plentiful" then chest_target = chest_target + 2 end
    if smod == "treasury" then chest_target = chest_target + 2 end
    if dtrait == "bountiful" then chest_target = chest_target + 2 end
    local chest_n = 0
    for _ = 1, 200 do
        if chest_n >= chest_target then break end
        local cx, cy = roll(2, map.width - 3), roll(2, map.height - 3)
        if world.is_walkable(map.id, cx, cy) and world.is_walkable(map.id, cx, cy - 1) then
            local ok = true
            for _, p in ipairs(placed) do
                if math.max(math.abs(p[1] - cx), math.abs(p[2] - cy)) < 7 then ok = false break end
            end
            if ok then
                chest_n = chest_n + 1
                world.spawn_npc(map.id, 95, cx, cy, { id = "chest-" .. stamp .. "-" .. chest_n, variant = "none" })
                placed[#placed + 1] = { cx, cy }
            end
        end
    end
    local break_target = map.template_id == EXPANSE_TEMPLATE and roll(6, 8) or roll(4, 6)
    if tmod == "plentiful" then break_target = break_target + 3 end
    if smod == "stockpile" then break_target = break_target + 5 end
    if dtrait == "bountiful" then break_target = break_target + 4 end
    if dtrait == "gilded" then break_target = break_target + 3 end
    local break_n = 0
    for _ = 1, 260 do
        if break_n >= break_target then break end
        local bx, by = roll(2, map.width - 3), roll(2, map.height - 3)
        if world.is_walkable(map.id, bx, by) and world.is_walkable(map.id, bx, by - 1) then
            local ok = true
            for _, p in ipairs(placed) do
                if math.max(math.abs(p[1] - bx), math.abs(p[2] - by)) < 3 then ok = false break end
            end
            if ok then
                break_n = break_n + 1
                local kind = (dtrait == "gilded" and roll(1, 3) <= 2) and 96 or (roll(1, 2) == 1 and 96 or 97)
                world.spawn_npc(map.id, kind, bx, by, { id = "break-" .. stamp .. "-" .. break_n, variant = "none" })
                placed[#placed + 1] = { bx, by }
            end
        end
    end
    world.set_state(portal_key(map.id), st)
end

-- The floor's own monsters, to fill a pack: kinds standing on the map or matching the gate theme.
local function floor_monster_kinds(world, map_id, theme_idx)
    local kinds, seen = {}, {}
    for _, n in ipairs(world.npcs_on_map(map_id)) do
        if n.npc_id >= 20 and n.npc_id < 60 and not seen[n.npc_id] then
            seen[n.npc_id] = true
            kinds[#kinds + 1] = n.npc_id
        end
    end
    if #kinds == 0 and THEME_MONSTERS[theme_idx] ~= nil then
        return THEME_MONSTERS[theme_idx]
    end
    return kinds
end

local function pick_ring_tile(world, map, cx, cy, px, py, min_r, max_r, roll)
    local mw = (map and map.width) or 64
    local mh = (map and map.height) or 48
    local best_x, best_y = cx, cy
    for _ = 1, 16 do
        local ang = roll(0, 628) / 100.0
        local r = roll(min_r, max_r)
        local tx = math.max(2, math.min(mw - 3, cx + math.floor(math.cos(ang) * r + 0.5)))
        local ty = math.max(2, math.min(mh - 3, cy + math.floor(math.sin(ang) * r + 0.5)))
        if map == nil or world.is_walkable(map.id, tx, ty) then
            best_x, best_y = tx, ty
            if math.max(math.abs(tx - px), math.abs(ty - py)) >= 2 then
                return tx, ty
            end
        end
    end
    if map ~= nil and not world.is_walkable(map.id, best_x, best_y) then
        if world.is_walkable(map.id, cx, cy) then return cx, cy end
        return px, py
    end
    return best_x, best_y
end

local function open_portal(player, world, st, k)
    local x, y = string.match(st["p" .. k] or "", "(%d+),(%d+)")
    x, y = tonumber(x), tonumber(y)
    if x == nil then return end
    st["used" .. k] = 1
    world.set_state(portal_key(player.map_id), st)
    world.remove_npc(player.map_id, "spawn-" .. player.map_id .. "-portal-" .. st.stamp .. "-" .. k)

    local map = world.get_map(player.map_id)
    local vars = player.variables or {}
    local tier = vars.dungeon_tier or 0
    local ptype = tonumber(st["t" .. k]) or 1
    local roll = shared.rng(world.random(1, 2147483646) + x * 131 + y)
    local kinds = floor_monster_kinds(world, player.map_id, vars.gate_theme or 1)
    if #kinds == 0 then kinds = THEME_MONSTERS[1] end
    local size = roll(PORTAL_PACK_MIN, PORTAL_PACK_MAX) + math.min(2, tier) + (shared.trait_of(vars) == "brutal" and 1 or 0) + (ptype == 2 and 1 or 0)
    local wave1 = math.max(2, math.ceil(size / 2))
    local wave2 = math.max(0, size - wave1)
    local make_corrupted = (tier >= 1) or (roll(1, 2) == 1)
    for i = 1, wave1 do
        local kind = kinds[roll(1, #kinds)]
        local is_caster = (kind >= 20 and kind <= 50 and (kind % 4) == 1)
        local sx, sy = pick_ring_tile(world, map, x, y, player.x, player.y, is_caster and 3 or 2, is_caster and 4 or 3, roll)
        if i == 1 and make_corrupted then
            world.spawn_npc(player.map_id, kind, sx, sy, { variant = CORRUPTED })
            world.skill_effect(player.map_id, "LINK_RING", sx, sy, sx, sy, 32, 12)
        else
            world.spawn_npc(player.map_id, kind, sx, sy)
        end
    end
    local dtrait = shared.trait_of(vars)
    local ambush = (ptype == 3) or (ptype == 1 and ((dtrait == "haunted" and roll(1, 2) == 1) or ((tier >= 1 or dtrait == "volatile") and roll(1, 4) == 1)))
    if wave2 > 0 or ambush then
        shared.PENDING_WAVES[player.map_id .. ":" .. k .. ":" .. world.tick] = {
            map_id = player.map_id,
            player_id = player.id,
            x = x,
            y = y,
            px = player.x,
            py = player.y,
            due_tick = world.tick + 50,
            count = wave2,
            ambush = ambush,
            ptype = ptype,
            kinds = kinds,
            verbose = (vars.a11y_verbose_cues or 0) == 1,
        }
        world.skill_effect(player.map_id, "SCAN_WAVE", x, y, x, y, 64, 16)
        world.floating_text(player.map_id, x, y - 2, "INCOMING WAVE!", "info", "#38BDF8")
    end
    if ambush then
        local verbose = (vars.a11y_verbose_cues or 0) == 1
        world.animation(player.map_id, x, y, 5)
        world.skill_effect(player.map_id, "TRAP_BLAST", x, y, x, y, 68, 14)
        world.floating_text(player.map_id, x, y - 1, verbose and "[AMBUSH] ROGUE DIVER!" or "ROGUE DIVER AMBUSH!", "info", "#F43F5E")
        world.send_message(player.id, "[Fragment] Rogue Diver intrusion incoming! Wave 1 materialized (" .. wave1 .. " foes).", "#F43F5E")
    elseif ptype == 2 then
        if roll(1, 4) == 1 then world.give_item(player.id, 3, 1) end
        world.animation(player.map_id, x, y, 16)
        world.skill_effect(player.map_id, "TRAP_BLAST", x, y, x, y, 56, 12)
        world.floating_text(player.map_id, x, y - 1, ((vars.a11y_verbose_cues or 0) == 1) and "[VOLATILE] PORTAL SURGE!" or "VOLATILE SURGE!", "info", "#F59E0B")
        world.send_message(player.id, "[Fragment] A Volatile Portal tore open: " .. size .. " monsters incoming in 2 waves!", "#F59E0B")
    else
        world.animation(player.map_id, x, y, 18)
        world.skill_effect(player.map_id, "SHATTER", x, y, x, y, 44, 10)
        world.floating_text(player.map_id, x, y - 1, ((vars.a11y_verbose_cues or 0) == 1) and "[NORMAL] PORTAL SURGE!" or "PORTAL SURGE!", "info", PORTAL_COLOR)
        world.send_message(player.id, "[Fragment] A portal tore open: " .. size .. " monsters incoming in 2 waves!", PORTAL_COLOR)
    end
    local here = shared.party_here(world, player)
    if #here > 0 and roll(1, 2) == 1 then
        shared.party_say(world, player, here[roll(1, #here)].id, AMBUSH_SHOUTS[roll(1, #AMBUSH_SHOUTS)])
    end
end

-- Staggered Wave 2 portal spawns
register.tick{ every = 10, run = function(world)
    if next(shared.PENDING_WAVES) == nil then return end
    local due = {}
    for wkey, w in pairs(shared.PENDING_WAVES) do
        if world.tick >= (tonumber(w.due_tick) or 0) then
            due[#due + 1] = wkey
        end
    end
    for _, wkey in ipairs(due) do
        local w = shared.PENDING_WAVES[wkey]
        shared.PENDING_WAVES[wkey] = nil
        if w ~= nil then
            local map = world.get_map(w.map_id)
            if map ~= nil then
                local r = shared.rng(world.random(1, 2147483646) + w.x * 97 + w.y)
                local kinds = w.kinds or THEME_MONSTERS[1]
                for _ = 1, (tonumber(w.count) or 0) do
                    local kind = kinds[r(1, #kinds)]
                    local is_caster = (kind >= 20 and kind <= 50 and (kind % 4) == 1)
                    local sx, sy = pick_ring_tile(world, map, w.x, w.y, w.px, w.py, is_caster and 3 or 2, is_caster and 4 or 3, r)
                    world.spawn_npc(w.map_id, kind, sx, sy)
                end
                if w.ambush then
                    local rogues = { 90, 91, 92, 93 }
                    local taunts = {
                        "Hand over your drops and nobody gets de-rezzed.",
                        "Another Gate tourist? Let's test your build.",
                        "Signal Watcher Lyre's paying for my tag? Come take it.",
                        "No witnesses in this sector!",
                    }
                    local sx, sy = pick_ring_tile(world, map, w.x, w.y, w.px, w.py, 2, 3, r)
                    local rid = world.spawn_npc(w.map_id, rogues[r(1, #rogues)], sx, sy, { variant = "none" })
                    world.npc_say(w.map_id, rid, taunts[r(1, #taunts)], "#F43F5E")
                    world.skill_effect(w.map_id, "TRAP_BLAST", sx, sy, sx, sy, 56, 12)
                else
                    world.skill_effect(w.map_id, "SHATTER", w.x, w.y, w.x, w.y, 44, 10)
                end
            end
        end
    end
end }

-- Telegraphed Slams: Bruisers, Corrupted elites, Rogue Divers, and Guardians (interrupt with STAGGER / KNOCKDOWN / AIRBORNE to open a Link!)
register.tick{ every = 35, run = function(world)
    for id, exp in pairs(shared.BRUISER_CD) do
        if world.tick >= exp then shared.BRUISER_CD[id] = nil end
    end
    local players_by_map = {}
    for _, p in ipairs(world.players()) do
        if not shared.is_town(p.map_id) then
            local list = players_by_map[p.map_id]
            if list == nil then
                list = {}
                players_by_map[p.map_id] = list
            end
            list[#list + 1] = p
        end
    end
    for map_id, plist in pairs(players_by_map) do
        local started = 0
        for _, npc in ipairs(world.npcs_on_map(map_id)) do
            local is_boss = (npc.npc_id >= 60 and npc.npc_id <= 64)
            local is_bruiser = (npc.npc_id >= 20 and npc.npc_id <= 50 and (npc.npc_id % 4) == 2)
            local is_rogue = (npc.npc_id >= 90 and npc.npc_id <= 93)
            local is_corrupted = (npc.variant == CORRUPTED)
            if npc.is_alive and (is_boss or is_bruiser or is_rogue or is_corrupted) then
                local exp = shared.BRUISER_CD[npc.instance_id]
                if (exp == nil or world.tick >= exp) and not shared.PENDING_SLAMS[npc.instance_id] then
                    local target_player = nil
                    for _, p in ipairs(plist) do
                        if math.max(math.abs(npc.x - p.x), math.abs(npc.y - p.y)) <= 4 then
                            target_player = p
                            break
                        end
                    end
                    if target_player ~= nil then
                        local tier = (target_player.variables or {}).dungeon_tier or 0
                        shared.BRUISER_CD[npc.instance_id] = world.tick + (is_boss and 100 or 120)
                        shared.PENDING_SLAMS[npc.instance_id] = {
                            map_id = map_id,
                            x = npc.x,
                            y = npc.y,
                            until_tick = world.tick + 28,
                            tier = tier,
                            level = target_player.level or 1,
                            is_boss = is_boss,
                        }
                        world.skill_effect(map_id, "TELEGRAPH_CIRCLE", npc.x, npc.y, npc.x, npc.y, is_boss and 80 or 56, 28)
                        world.floating_text(map_id, npc.x, npc.y - 1, is_boss and "GUARDIAN SLAM! INTERRUPT!" or "SLAM! INTERRUPT!", "info", "#F97316")
                        started = started + 1
                        if started >= 2 then break end
                    end
                end
            end
        end
    end
end }

register.tick{ every = 4, run = function(world)
    if next(shared.PENDING_SLAMS) == nil then return end
    local due = {}
    for inst_id, s in pairs(shared.PENDING_SLAMS) do
        if world.tick >= (tonumber(s.until_tick) or 0) then
            due[#due + 1] = inst_id
        end
    end
    for _, inst_id in ipairs(due) do
        local s = shared.PENDING_SLAMS[inst_id]
        shared.PENDING_SLAMS[inst_id] = nil
        if s ~= nil then
            local alive = false
            local sx, sy = s.x, s.y
            for _, npc in ipairs(world.npcs_on_map(s.map_id)) do
                if npc.instance_id == inst_id and npc.is_alive then
                    alive = true
                    sx, sy = npc.x, npc.y
                    break
                end
            end
            if alive then
                local tier = tonumber(s.tier) or 0
                local lvl = tonumber(s.level) or 1
                local is_boss = s.is_boss == true
                local blast_rad = is_boss and 84 or 60
                local tile_rad = is_boss and 3 or 2
                local dmg = is_boss and math.floor(38 + tier * 24 + lvl * 6) or math.floor(24 + tier * 16 + lvl * 4)
                world.skill_effect(s.map_id, "TRAP_BLAST", sx, sy, sx, sy, blast_rad, 12)
                world.animation(s.map_id, sx, sy, 6)
                for _, pl in ipairs(world.players_on_map(s.map_id)) do
                    if math.max(math.abs(pl.x - sx), math.abs(pl.y - sy)) <= tile_rad then
                        world.damage_player(pl.id, dmg, LIFE)
                    end
                end
            end
        end
    end
end }

-- Each step on a generated floor: place its portals on the first step of a fresh copy, and open any portal walked up to.
local ENFORCER_CHECKED = {}
local ENFORCER_CHECKED_N = 0
register.on_enter_tile{ maps = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, run = function(player, tile, world)
    local map = world.get_map(player.map_id)
    if map == nil or not GENERATED_TEMPLATES[map.template_id] then return end
    local stamp = string.format("%d", map.instance_tick)
    local st = portals_of(world, map.id, stamp)
    if st == nil then
        place_portals(player, world, map, stamp)
        return
    end
    for k = 1, tonumber(st.n) or 0 do
        if st["used" .. k] == nil then
            local x, y = string.match(st["p" .. k] or "", "(%d+),(%d+)")
            if x ~= nil and math.max(math.abs(tonumber(x) - player.x), math.abs(tonumber(y) - player.y)) <= 2 then
                open_portal(player, world, st, k)
                return
            end
        end
    end
    local vars = player.variables or {}
    shared.update_rewrite_ready(player, world)
    if shared.static_of(vars) >= 80 then
        local runs = vars.gate_runs or 0
        local ekey = "enforcer:" .. player.id .. ":" .. runs .. ":" .. map.id
        if not ENFORCER_CHECKED[ekey] then
            if ENFORCER_CHECKED_N > 256 then
                ENFORCER_CHECKED = {}
                ENFORCER_CHECKED_N = 0
            end
            ENFORCER_CHECKED[ekey] = true
            ENFORCER_CHECKED_N = ENFORCER_CHECKED_N + 1
            if world.random(1, 10) == 1 then
                local rogues = { 90, 91, 92, 93 }
                local eid = world.spawn_npc(map.id, rogues[world.random(1, #rogues)], player.x, player.y, { variant = "champion" })
                world.animation(map.id, player.x, player.y, 5)
                world.skill_effect(map.id, "TRAP_BLAST", player.x, player.y, player.x, player.y, 64, 14)
                world.npc_say(map.id, eid, "Abnormal Static signature detected. Purging host.", "#F43F5E")
                world.floating_text(map.id, player.x, player.y - 1, "SYSTEM ENFORCER!", "info", "#F43F5E")
                world.send_message(player.id, "[Static] High Static drew a System Enforcer!", "#F43F5E")
            end
        end
    end
end }

-- Nightmare depth: the first floor's stairs lead to the shape's Depths, whose stairs lead on to the guardian.
register.warp(function(player, warp, world)
    local bonus = DEPTHS_FLOOR[warp.map_id]
    if bonus == nil then return nil end
    local here = world.get_map(player.map_id)
    if here == nil or not FIRST_FLOORS[here.template_id] then return nil end
    local vars = player.variables or {}
    if shared.tier_for_level(vars.dungeon_tier or 0, player.level) < BONUS_FLOOR_TIER then return nil end
    return bonus
end)

-- Tapping a portal opens it too (from up to two tiles away).
register.event_command("open_portal", function(player, event_id, params, world)
    local map = world.get_map(player.map_id)
    if map == nil then return end
    local st = portals_of(world, map.id, string.format("%d", map.instance_tick))
    if st == nil then return end
    local best, best_d = nil, 99
    for k = 1, tonumber(st.n) or 0 do
        local x, y = string.match(st["p" .. k] or "", "(%d+),(%d+)")
        if x ~= nil and st["used" .. k] == nil then
            local d = math.max(math.abs(tonumber(x) - player.x), math.abs(tonumber(y) - player.y))
            if d < best_d then best, best_d = k, d end
        end
    end
    if best == nil or best_d > 2 then
        world.send_message(player.id, "Step closer to the portal.", "#94A3B8")
        return
    end
    open_portal(player, world, st, best)
end)
end


-- Data Altar shrine hooks & Signal Watcher Lyre daily bounties (Phase 4)
do
    local function do_shrine_purge(player, world)
        if world.item_count(player.id, GOLD_ITEM) < 40 then
            world.floating_text(player.map_id, player.x, player.y - 1, "NEED 40 GOLD", "info", "#F87171")
            world.send_message(player.id, "You need 40 Gold to purge Static at the altar.", "#F87171")
            return false
        end
        if shared.static_of(player.variables) <= 0 then
            world.send_message(player.id, "[Data Altar] Your Static is already at 0/" .. STATIC_MAX .. ".", "#94A3B8")
            return false
        end
        world.remove_item(player.id, GOLD_ITEM, 40)
        world.set_variable(player.id, "static", 0)
        world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 48, 12)
        world.animation(player.map_id, player.x, player.y, 2)
        world.floating_text(player.map_id, player.x, player.y - 1, "STATIC PURGED", "info", "#22D3EE")
        world.send_message(player.id, "[Data Altar] Static reset to 0/" .. STATIC_MAX .. ".", "#22D3EE")
        return true
    end
    register.event_command("shrine_purge", function(player, event_id, params, world)
        do_shrine_purge(player, world)
    end)

    local function do_shrine_restore(player, world)
        if world.item_count(player.id, GOLD_ITEM) < 40 then
            world.floating_text(player.map_id, player.x, player.y - 1, "NEED 40 GOLD", "info", "#F87171")
            world.send_message(player.id, "You need 40 Gold to restore your party at the altar.", "#F87171")
            return false
        end
        world.remove_item(player.id, GOLD_ITEM, 40)
        world.heal_player(player.id, 9999, LIFE)
        world.heal_player(player.id, 9999, "mp")
        world.heal_player(player.id, 9999, "stamina")
        local here = shared.party_here(world, player)
        for _, m in ipairs(here) do
            world.heal_npc(m.npc.map_id, m.npc.instance_id, 9999, LIFE)
            world.skill_effect(m.npc.map_id, "HEAL_PULSE", m.npc.x, m.npc.y, m.npc.x, m.npc.y, 36, 12)
        end
        world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 56, 12)
        world.animation(player.map_id, player.x, player.y, 2)
        world.floating_text(player.map_id, player.x, player.y - 1, "PARTY RESTORED!", "info", "#4ADE80")
        world.send_message(player.id, "[Data Altar] Full HP/MP/Stamina restored for you" .. (#here > 0 and (" and " .. #here .. " companion(s)") or "") .. ".", "#4ADE80")
        return true
    end

    local SHRINE_THEME_MONSTERS = {
        [1] = { 20, 21, 22 }, [2] = { 24, 25, 26 }, [3] = { 28, 29, 30 }, [4] = { 32, 33, 34 },
        [5] = { 36, 37, 38 }, [6] = { 40, 41, 42 }, [7] = { 44, 45, 46 }, [8] = { 48, 49, 50 },
    }
    local function shrine_monster_kinds(world, map_id, theme_idx)
        local kinds, seen = {}, {}
        for _, n in ipairs(world.npcs_on_map(map_id)) do
            if n.npc_id >= 20 and n.npc_id < 60 and not seen[n.npc_id] then
                seen[n.npc_id] = true
                kinds[#kinds + 1] = n.npc_id
            end
        end
        if #kinds == 0 then return SHRINE_THEME_MONSTERS[theme_idx] or SHRINE_THEME_MONSTERS[1] end
        return kinds
    end

    local function do_shrine_overclock(player, world)
        local vars = player.variables or {}
        local runs = vars.gate_runs or 0
        local key = "overclock:" .. player.id .. ":" .. runs .. ":" .. player.map_id
        if world.get_state(key) ~= nil then
            world.floating_text(player.map_id, player.x, player.y - 1, "ALREADY OVERCLOCKED", "info", "#94A3B8")
            world.send_message(player.id, "This Data Altar has already been overclocked on this floor.", "#94A3B8")
            return false
        end
        local kinds = shrine_monster_kinds(world, player.map_id, vars.gate_theme or 1)
        if #kinds == 0 then
            world.send_message(player.id, "No hostile signals remain on this floor to overclock.", "#94A3B8")
            return false
        end
        world.set_state(key, { used = true })
        local roll = shared.rng(world.random(1, 2147483646) + player.x * 97 + player.y)
        for _ = 1, 3 do
            local sx, sy = player.x, player.y
            for _ = 1, 12 do
                local tx, ty = player.x + roll(-2, 2), player.y + roll(-2, 2)
                if world.is_walkable(player.map_id, tx, ty) then sx, sy = tx, ty; break end
            end
            world.spawn_npc(player.map_id, kinds[roll(1, #kinds)], sx, sy)
        end
        world.give_item(player.id, 4, 1)
        world.give_item(player.id, GOLD_ITEM, 100)
        world.skill_effect(player.map_id, "TRAP_BLAST", player.x, player.y, player.x, player.y, 64, 14)
        world.animation(player.map_id, player.x, player.y, 16)
        world.floating_text(player.map_id, player.x, player.y - 1, "SECTOR OVERCLOCKED!", "info", "#F97316")
        world.send_message(player.id, "[Data Altar] Sector overclocked! 3 hostiles materialized (+1 Hollow Shard, +100 Gold).", "#F97316")
        return true
    end
    register.event_command("shrine_overclock", function(player, event_id, params, world)
        do_shrine_overclock(player, world)
    end)

    local function open_data_altar(player, world, gold_override, static_override, overclock_override)
        local fresh = world.get_player(player.id) or player
        local vars = fresh.variables or {}
        local gold = gold_override ~= nil and gold_override or world.item_count(fresh.id, GOLD_ITEM)
        local static = static_override ~= nil and static_override or shared.static_of(vars)
        local runs = vars.gate_runs or 0
        local oc_key = "overclock:" .. fresh.id .. ":" .. runs .. ":" .. fresh.map_id
        local oc_used = overclock_override ~= nil and overclock_override or (world.get_state(oc_key) ~= nil)
        local party_n = #shared.party_here(world, fresh)
        world.open_window(fresh.id, {
            name = "data_altar", hook = "data_altar_window", title = "Data Altar",
            lines = {
                "Gold: " .. gold .. "g  |  Static: " .. static .. "/" .. STATIC_MAX .. "  |  Party Here: " .. (1 + party_n),
                "Overclock: " .. (oc_used and "Used on this floor" or "Ready (+1 Hollow Shard, +100g, 3 foes)"),
            },
            buttons = {
                { id = "restore", label = "Restore Party (40g)", enabled = gold >= 40 },
                { id = "purge", label = "Purge Static (40g)", enabled = (gold >= 40 and static > 0) },
                { id = "overclock", label = oc_used and "Overclocked" or "Overclock Sector", enabled = not oc_used },
                { id = "close", label = "Close" },
            },
        })
    end
    register.event_command("data_altar_open", function(player, event_id, params, world)
        open_data_altar(player, world)
    end)
    register.event_command("data_altar_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "data_altar")
            return
        elseif b == "restore" then
            local g = world.item_count(player.id, GOLD_ITEM)
            if do_shrine_restore(player, world) then
                open_data_altar(player, world, g - 40, nil, nil)
            end
        elseif b == "purge" then
            local g = world.item_count(player.id, GOLD_ITEM)
            if do_shrine_purge(player, world) then
                open_data_altar(player, world, g - 40, 0, nil)
            end
        elseif b == "overclock" then
            world.close_window(player.id, "data_altar")
            do_shrine_overclock(player, world)
        end
    end)

    register.event_command("harvest_signal_node", function(player, event_id, params, world)
        local best, best_d = nil, nil
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.is_alive and npc.npc_id == 101 then
                local d = math.max(math.abs(npc.x - player.x), math.abs(npc.y - player.y))
                if d <= 2 and (best == nil or d < best_d) then best, best_d = npc, d end
            end
        end
        if best == nil then return end
        world.remove_npc(player.map_id, best.instance_id)
        local vars = player.variables or {}
        local tier = vars.dungeon_tier or 0
        local roll = shared.rng(world.random(1, 2147483646) + best.x * 73 + best.y * 41)
        local scrap = roll(2, 3)
        local shard_id = (tier >= 1 or roll(1, 2) == 1) and 4 or 3
        world.give_item(player.id, 2, scrap)
        world.give_item(player.id, shard_id, 1)
        if shared.link_gain then shared.link_gain(world, player, 10) end
        local bonus_txt = ""
        if roll(1, 4) == 1 then
            local unk = {}
            for _, w in ipairs(shared.all_words()) do if not shared.knows(vars, w) then unk[#unk + 1] = w end end
            if #unk > 0 and roll(1, 2) == 1 then
                local nw = unk[roll(1, #unk)]
                world.set_variable(player.id, "word_" .. nw, 1)
                bonus_txt = " & decoded \"" .. nw .. "\"!"
            else
                world.give_item(player.id, 80, 1)
                bonus_txt = " & +1 Signal Treat!"
            end
        end
        world.skill_effect(player.map_id, "SCAN_WAVE", best.x, best.y, best.x, best.y, 44, 12)
        world.animation(player.map_id, best.x, best.y, 15)
        world.floating_text(player.map_id, best.x, best.y - 1, "SIGNAL HARVESTED!", "info", "#4ADE80")
        world.send_message(player.id, "[Signal Node] +" .. scrap .. " Data Scrap, +1 " .. (ITEM_NAMES[shard_id] or "Shard") .. ", +10 Link" .. bonus_txt, "#4ADE80")
    end)

    local function show_bounty(player, world)
        local day, bt, bs = shared.daily_bounty(world)
        local vars = player.variables or {}
        local done = (vars.bounty_day or -1) == day
        local tags = world.item_count(player.id, 79)
        local target_theme = shared.capitalize(THEMES[bt] or "ashen")
        local target_shape = shared.capitalize((SHAPES[bs] and SHAPES[bs].word) or "labyrinth")
        local known_t = shared.knows(vars, THEMES[bt])
        local known_s = shared.knows(vars, SHAPES[bs] and SHAPES[bs].word or "")
        world.open_window(player.id, {
            name = "bounty", hook = "bounty_window", title = "Signal Watcher Lyre — Gate Bounties",
            lines = {
                "Daily Signal Bounty (any Danger word):",
                "Target: " .. target_theme .. " " .. target_shape .. (not (known_t and known_s) and " (check /gates or caches for words)" or ""),
                done and "Status: COMPLETE for today. Return tomorrow for a new signal." or "Status: ACTIVE — clear the floor's Archive Monument to claim automatically.",
                "Rogue Diver Blacklist: trade Rogue Tags dropped by Rogue Divers for Gold & Mods."
            },
            rows = {
                { label = "Target Theme", value = target_theme },
                { label = "Target Shape", value = target_shape },
                { label = "Bounty Reward", value = "250 Gold + 1x Customization Mod" },
                { label = "Today's Status", value = done and "Claimed" or "Active" },
                { label = "Rogue Tags Held", value = tostring(tags) },
            },
            buttons = {
                { id = "turnin_1", label = "Trade 1 Tag (200g + Mod)", enabled = tags >= 1 },
                { id = "turnin_3", label = "Trade 3 Tags (500g + Tier-2 Mod)", enabled = tags >= 3 },
                { id = "close", label = "Close" }
            }
        })
    end
    OS_APPS.bounty = show_bounty
    register.event_command("bounty_open", function(player, event_id, params, world)
        show_bounty(player, world)
    end)

    register.event_command("bounty_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "bounty")
            return
        end
        local roll = shared.rng(world.random(1, 2147483646) + #player.id * 71)
        if b == "turnin_1" and world.item_count(player.id, 79) >= 1 then
            world.remove_item(player.id, 79, 1)
            local mod_id = BOUNTY_MODS[roll(1, #BOUNTY_MODS)]
            world.give_item(player.id, GOLD_ITEM, 200)
            world.give_item(player.id, mod_id, 1)
            world.send_message(player.id, "[Blacklist] Traded 1 Rogue Tag: +200 Gold & +1 " .. (ITEM_NAMES[mod_id] or "Customization Mod") .. "!", "#4ADE80")
        elseif b == "turnin_3" and world.item_count(player.id, 79) >= 3 then
            local t2 = { 75, 76, 77, 78 }
            world.remove_item(player.id, 79, 3)
            local mod_id = t2[roll(1, #t2)]
            world.give_item(player.id, GOLD_ITEM, 500)
            world.give_item(player.id, mod_id, 1)
            world.send_message(player.id, "[Blacklist] Traded 3 Rogue Tags: +500 Gold & +1 " .. (ITEM_NAMES[mod_id] or "Tier-2 Mod") .. "!", "#FDE047")
        end
        show_bounty(player, world)
    end)

    register.command("bounty", "Shows today's Signal Watcher Lyre Gate Bounty", 0, function(player, args, world)
        show_bounty(player, world)
        return true
    end)
end


-- Trapped Data Chests (Bypass Wire) & Radar Pulse Sector Scan
do
    local CHEST_CONSUMABLES = { 13, 16, 17, 81, 82, 83, 88 }

    register.event_command("open_chest", function(player, event_id, params, world)
        local best, best_d = nil, nil
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.is_alive and npc.npc_id == 95 then
                local d = math.max(math.abs(npc.x - player.x), math.abs(npc.y - player.y))
                if d <= 2 and (best == nil or d < best_d) then best, best_d = npc, d end
            end
        end
        if best == nil then return end
        world.remove_npc(player.map_id, best.instance_id)

        local vars = player.variables or {}
        local tier = vars.dungeon_tier or 0
        local rich = shared.trait_of(vars) == "rich" or vars.gate_event == 1
        local roll = shared.rng(world.random(1, 2147483646) + best.x * 137 + best.y * 53)
        local gold = roll(12, 28) * (tier + 1) * (rich and 2 or 1)
        if shared.trait_of(vars) == "gilded" then gold = math.floor(gold * 16 / 10) end

        if world.item_count(player.id, 81) >= 1 then
            world.remove_item(player.id, 81, 1)
            world.give_item(player.id, GOLD_ITEM, gold)
            local tpool = shared.THEME_CACHE_LOOT[vars.gate_theme or 0]
            local loot = nil
            if roll(1, 100) <= 35 then
                loot = (tpool and roll(1, 2) == 1) and tpool[roll(1, #tpool)] or shared.CACHE_GEAR[roll(1, #shared.CACHE_GEAR)]
            else
                loot = roll(1, 2) == 1 and 3 or 4
            end
            local extra = CHEST_CONSUMABLES[roll(1, #CHEST_CONSUMABLES)]
            world.give_item(player.id, loot, 1)
            world.give_item(player.id, extra, 1)
            if roll(1, 4) == 1 then
                local unk = {}
                for _, w in ipairs(shared.all_words()) do if not shared.knows(vars, w) then unk[#unk + 1] = w end end
                if #unk > 0 then
                    local nw = unk[roll(1, #unk)]
                    world.set_variable(player.id, "word_" .. nw, 1)
                    world.send_message(player.id, "[Data Chest] Decoded a Gate keyword: \"" .. nw .. "\"!", "#67E8F9")
                end
            end
            world.skill_effect(player.map_id, "HEAL_PULSE", best.x, best.y, best.x, best.y, 36, 10)
            world.animation(player.map_id, best.x, best.y, 15)
            world.floating_text(player.map_id, best.x, best.y - 1, "BYPASS WIRE: SAFE!", "info", "#4ADE80")
            world.send_message(player.id, "[Data Chest] Bypass Wire disarmed the lock: +" .. gold .. "g, +" .. (ITEM_NAMES[loot] or "1x item") .. " & +" .. (ITEM_NAMES[extra] or "1x item") .. ".", "#4ADE80")
        elseif roll(1, 100) <= 65 then
            local trap_roll = roll(1, 100)
            local max_hp = player.max_hp or 120
            local gentle = (vars.a11y_gentle_hazards or 0) > 0
            if trap_roll <= 40 then
                local dmg = math.max(35, math.floor(max_hp * 0.35)) + tier * 15
                if gentle then dmg = math.max(1, math.floor(dmg / 2)) end
                local sg = gentle and 10 or 20
                world.damage_player(player.id, dmg, LIFE)
                local next_static = math.min(STATIC_MAX, shared.static_of(vars) + sg)
                world.set_variable(player.id, "static", next_static)
                for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
                    if npc.is_alive and npc.instance_id and string.find(npc.instance_id, "companion-" .. player.id .. "-", 1, true) == 1 then
                        local cmax_hp = (npc.vitals and npc.vitals[LIFE] and npc.vitals[LIFE].max) or 100
                        local cdmg = math.max(20, math.floor(cmax_hp * 0.30))
                        if gentle then cdmg = math.max(1, math.floor(cdmg / 2)) end
                        world.damage_npc(player.map_id, npc.instance_id, cdmg, LIFE, player.id)
                    end
                end
                world.animation(player.map_id, best.x, best.y, 1)
                world.skill_effect(player.map_id, "TRAP_BLAST", best.x, best.y, best.x, best.y, 96, 16)
                world.floating_text(player.map_id, best.x, best.y - 1, "BLAST TRAP!", "info", "#F43F5E")
                world.send_message(player.id, "[Data Chest] BLAST TRAP! Took " .. dmg .. " damage, party took splash damage, and +" .. sg .. " Static (cache destroyed). Use a Bypass Wire!", "#F43F5E")
            elseif trap_roll <= 75 then
                local dmg = math.max(20, math.floor(max_hp * 0.20)) + tier * 8
                if gentle then dmg = math.max(1, math.floor(dmg / 2)) end
                local sg = gentle and 8 or 15
                world.damage_player(player.id, dmg, LIFE)
                local next_static = math.min(STATIC_MAX, shared.static_of(vars) + sg)
                world.set_variable(player.id, "static", next_static)
                local theme_idx = math.max(1, math.min(8, vars.gate_theme or 1))
                local base_npc = 20 + (theme_idx - 1) * 4
                world.spawn_npc(player.map_id, base_npc + 1, best.x, best.y, { id = "chest-ambush-a-" .. world.tick .. "-" .. best.x, variant = "none" })
                world.spawn_npc(player.map_id, base_npc + 2, best.x, best.y, { id = "chest-ambush-b-" .. world.tick .. "-" .. best.y, variant = CORRUPTED })
                world.animation(player.map_id, best.x, best.y, 5)
                world.skill_effect(player.map_id, "TRAP_BLAST", best.x, best.y, best.x, best.y, 56, 12)
                world.floating_text(player.map_id, best.x, best.y - 1, "AMBUSH TRAP!", "info", "#F43F5E")
                world.send_message(player.id, "[Data Chest] AMBUSH TRAP! Took " .. dmg .. " damage, +" .. sg .. " Static, and triggered Corrupted guards (cache destroyed)!", "#F43F5E")
            else
                local dmg = math.max(25, math.floor(max_hp * 0.25)) + tier * 10
                if gentle then dmg = math.max(1, math.floor(dmg / 2)) end
                local sg = gentle and 15 or 30
                world.damage_player(player.id, dmg, LIFE)
                local cur_mp = player.mp or 0
                if cur_mp > 0 then
                    local mp_loss = math.max(10, math.floor(cur_mp * (gentle and 0.25 or 0.50)))
                    world.damage_player(player.id, mp_loss, "mp")
                end
                local next_static = math.min(STATIC_MAX, shared.static_of(vars) + sg)
                world.set_variable(player.id, "static", next_static)
                world.animation(player.map_id, best.x, best.y, 18)
                world.skill_effect(player.map_id, "SHOCK", best.x, best.y, player.x, player.y, 48, 12)
                world.skill_effect(player.map_id, "PULSE_RING", best.x, best.y, best.x, best.y, 72, 16)
                world.floating_text(player.map_id, best.x, best.y - 1, "STATIC SURGE TRAP!", "info", "#F43F5E")
                world.send_message(player.id, "[Data Chest] STATIC SURGE TRAP! Took " .. dmg .. " damage, lost " .. (gentle and "25%" or "50%") .. " MP, and +" .. sg .. " Static (cache destroyed). Use a Bypass Wire!", "#F43F5E")
            end
        else
            world.skill_effect(player.map_id, "PULSE_RING", best.x, best.y, best.x, best.y, 32, 10)
            world.animation(player.map_id, best.x, best.y, 15)
            world.give_item(player.id, GOLD_ITEM, gold)
            local item = roll(1, 6) == 1 and shared.CACHE_GEAR[roll(1, #shared.CACHE_GEAR)] or CHEST_CONSUMABLES[roll(1, #CHEST_CONSUMABLES)]
            world.give_item(player.id, item, 1)
            world.floating_text(player.map_id, best.x, best.y - 1, "DATA CHEST!", "info", "#FACC15")
            world.send_message(player.id, "[Data Chest] Opened safely: +" .. gold .. "g & +" .. (ITEM_NAMES[item] or "1x item") .. ".", "#FACC15")
        end
    end)

    local function do_radar_pulse(player, world)
        if shared.is_town(player.map_id) then
            world.send_message(player.id, "[Radar Pulse] Use Radar Pulse inside a Gate area.", "#94A3B8")
            return false
        end
        if world.item_count(player.id, 82) < 1 then
            world.send_message(player.id, "[Radar Pulse] You don't have a Radar Pulse. Stock up at Lyra's or /restock.", "#F87171")
            return false
        end
        world.remove_item(player.id, 82, 1)
        world.set_variable(player.id, "radar_map_id", player.map_id)
        world.skill_effect(player.map_id, "SCAN_WAVE", player.x, player.y, player.x, player.y, 180, 18)
        world.animation(player.map_id, player.x, player.y, 15)
        world.floating_text(player.map_id, player.x, player.y - 1, "SECTOR SCANNED!", "info", "#22D3EE")
        local portals, chests, guardians, foes, altars, strays, peddlers, nodes = 0, 0, 0, 0, 0, 0, 0, 0
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.is_alive then
                if npc.npc_id == 17 or npc.npc_id == 98 or npc.npc_id == 99 then
                    portals = portals + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 32, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, npc.npc_id == 99 and "GLITCHED PORTAL" or (npc.npc_id == 98 and "VOLATILE PORTAL" or "PORTAL"), "info", npc.npc_id == 99 and "#F43F5E" or (npc.npc_id == 98 and "#F59E0B" or "#A855F7"))
                elseif npc.npc_id == 95 then
                    chests = chests + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 32, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "CHEST", "info", "#FACC15")
                elseif npc.npc_id == 7 then
                    altars = altars + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 36, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "DATA ALTAR", "info", "#22D3EE")
                elseif npc.npc_id == 8 then
                    peddlers = peddlers + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 32, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "PEDDLER", "info", "#FDE047")
                elseif npc.npc_id == 94 then
                    strays = strays + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 36, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "STRAY SIGNAL!", "info", "#4ADE80")
                elseif npc.npc_id == 101 then
                    nodes = nodes + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 28, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "SIGNAL NODE", "info", "#38BDF8")
                elseif npc.npc_id >= 60 and npc.npc_id <= 63 then
                    guardians = guardians + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 40, 16)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "GUARDIAN", "info", "#F43F5E")
                elseif shared.is_monster(npc) then
                    foes = foes + 1
                    world.skill_effect(player.map_id, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 24, 14)
                    world.floating_text(player.map_id, npc.x, npc.y - 1, "FOE", "info", "#FB923C")
                end
            end
        end
        local extras = {}
        if altars > 0 then extras[#extras + 1] = altars .. " Altar(s)" end
        if nodes > 0 then extras[#extras + 1] = nodes .. " Node(s)" end
        if strays > 0 then extras[#extras + 1] = strays .. " Stray Signal(s)" end
        if peddlers > 0 then extras[#extras + 1] = peddlers .. " Peddler(s)" end
        local extra_str = #extras > 0 and (", " .. table.concat(extras, ", ")) or ""
        world.send_message(player.id, string.format("[Radar Pulse] Floor revealed! %d Portal(s), %d Chest(s), %d Guardian(s), %d Foe(s)%s.", portals, chests, guardians, foes, extra_str), "#22D3EE")
        return true
    end

    register.item_use{
        items = { 82 },
        use = function(item, player, slot, world)
            do_radar_pulse(player, world)
            return true
        end
    }
    register.command("radar", "Uses a Radar Pulse to reveal the current floor", 0, function(player, args, world)
        do_radar_pulse(player, world)
        return true
    end)

    register.item_use{
        items = { 83 },
        use = function(item, player, slot, world)
            if shared.is_town(player.map_id) then
                world.send_message(player.id, "You are already in Nullgate Plaza.", "#94A3B8")
                return true
            end
            world.remove_item(player.id, 83, 1)
            local home, hx, hy, tname = shared.home_town_info(player)
            world.heal_player(player.id, 9999, "hp")
            world.heal_player(player.id, 9999, "mp")
            world.heal_player(player.id, 9999, "stamina")
            local ns = math.max(0, shared.static_of(player.variables) - 15)
            world.set_variable(player.id, "static", ns)
            world.animation(player.map_id, player.x, player.y, 18)
            world.floating_text(player.map_id, player.x, player.y - 1, "RETURN SIGIL!", "info", "#67E8F9")
            world.send_message(player.id, "[Return Sigil] Extracted to " .. tname .. " (Full HP/MP/STM & -15 Static).", "#67E8F9")
            world.warp_player(player.id, home, hx, hy)
            return true
        end
    }

    register.item_use{
        items = { 88 },
        use = function(item, player, slot, world)
            local comps = player.companions or {}
            if #comps == 0 then
                world.send_message(player.id, "[Revive Shard] You have no party companions with you.", "#94A3B8")
                return true
            end
            local is_mine = {}
            for _, cid in ipairs(comps) do
                is_mine["companion-" .. player.id .. "-" .. cid] = true
            end
            local fallen = {}
            local injured = {}
            for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
                if npc.instance_id and is_mine[npc.instance_id] then
                    local lv = npc.vitals and npc.vitals[LIFE]
                    local cur_hp = lv and lv.cur or 0
                    local max_hp = lv and lv.max or 1
                    if not npc.is_alive then
                        fallen[#fallen + 1] = npc
                    elseif cur_hp < max_hp then
                        injured[#injured + 1] = npc
                    end
                end
            end
            if #fallen > 0 then
                for _, npc in ipairs(fallen) do
                    world.remove_npc(player.map_id, npc.instance_id)
                end
                world.remove_item(player.id, 88, 1)
                world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 56, 14)
                world.animation(player.map_id, player.x, player.y, 4)
                world.floating_text(player.map_id, player.x, player.y - 1, "REVIVED!", "info", "#4ADE80")
                world.send_message(player.id, "[Revive Shard] Reconstructed " .. #fallen .. " fallen party companion(s) at full HP!", "#4ADE80")
                return true
            elseif #injured > 0 then
                for _, npc in ipairs(injured) do
                    local max_hp = (npc.vitals and npc.vitals[LIFE] and npc.vitals[LIFE].max) or 100
                    local amt = math.max(25, math.floor(max_hp * 0.6))
                    world.heal_npc(player.map_id, npc.instance_id, amt, LIFE)
                end
                world.remove_item(player.id, 88, 1)
                world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 56, 14)
                world.animation(player.map_id, player.x, player.y, 4)
                world.floating_text(player.map_id, player.x, player.y - 1, "PARTY HEAL!", "info", "#4ADE80")
                world.send_message(player.id, "[Revive Shard] Restored 60% HP to " .. #injured .. " injured party companion(s).", "#4ADE80")
                return true
            end
            world.send_message(player.id, "[Revive Shard] All party companions are already alive and at full HP.", "#94A3B8")
            return true
        end
    }
end

-- Guardian 50%-HP signature phases (npc 60..63)
do
    local function spawn_near(world, map_id, npc_id, x, y, opts)
        for _, d in ipairs({ {1,0}, {-1,0}, {0,1}, {0,-1}, {0,0} }) do
            local nx, ny = x + d[1], y + d[2]
            if world.is_walkable(map_id, nx, ny) then
                world.spawn_npc(map_id, npc_id, nx, ny, opts)
                return
            end
        end
    end

    register.tick{ every = 10, run = function(world)
        local seen_maps = {}
        for _, p in ipairs(world.players()) do
            local mid = p.map_id
            if mid and not seen_maps[mid] and not shared.is_town(mid) then
                seen_maps[mid] = true
                local m = world.get_map(mid)
                if m ~= nil and m.template_id >= 2 and m.template_id <= 11 then
                    local pkey = "gphase_" .. tostring(mid)
                    local st = world.get_state(pkey) or {}
                    local stamp = tostring(m.instance_tick or 0)
                    if st.stamp ~= stamp then st = { stamp = stamp } end
                    for _, npc in ipairs(world.npcs_on_map(mid)) do
                        if npc.is_alive and npc.npc_id >= 60 and npc.npc_id <= 63 then
                            local lv = npc.vitals and npc.vitals[LIFE]
                            local cur = lv and lv.cur or 1
                            local mx = lv and lv.max or 1
                            local key = "p_" .. tostring(npc.instance_id)
                            if mx > 0 and (cur / mx) <= 0.50 and st[key] ~= 1 then
                                st[key] = 1
                                world.set_state(pkey, st)
                                local theme = math.max(1, math.min(8, (p.variables or {}).gate_theme or 1))
                                local base_mob = 20 + (theme - 1) * 4
                                if npc.npc_id == 60 then
                                    world.floating_text(mid, npc.x, npc.y - 1, "AEGIS PROTOCOL!", "info", "#F59E0B")
                                    world.skill_effect(mid, "PULSE_RING", npc.x, npc.y, npc.x, npc.y, 72, 14)
                                    spawn_near(world, mid, base_mob, npc.x, npc.y, { variant = CORRUPTED })
                                elseif npc.npc_id == 61 then
                                    world.floating_text(mid, npc.x, npc.y - 1, "BROOD SURGE!", "info", "#4ADE80")
                                    world.skill_effect(mid, "SCAN_WAVE", npc.x, npc.y, npc.x, npc.y, 64, 14)
                                    spawn_near(world, mid, base_mob + 1, npc.x + 1, npc.y, { variant = "none" })
                                    spawn_near(world, mid, base_mob + 1, npc.x - 1, npc.y, { variant = "none" })
                                elseif npc.npc_id == 62 then
                                    world.floating_text(mid, npc.x, npc.y - 1, "TIDAL MAELSTROM!", "info", "#22D3EE")
                                    world.skill_effect(mid, "SCAN_WAVE", npc.x, npc.y, npc.x, npc.y, 88, 16)
                                    for _, tp in ipairs(world.players_on_map(mid)) do
                                        if tp.is_alive ~= false and math.max(math.abs(tp.x - npc.x), math.abs(tp.y - npc.y)) <= 5 then
                                            local lhp = tp.vitals and tp.vitals[LIFE]
                                            local max_hp = (lhp and lhp.max and lhp.max > 0) and lhp.max or 100
                                            local dmg = math.max(8, math.floor(max_hp * 0.08))
                                            world.damage_player(tp.id, dmg, LIFE)
                                            local cur_s = shared.static_of(tp.variables)
                                            world.set_variable(tp.id, "static", math.min(STATIC_MAX, cur_s + 8))
                                        end
                                    end
                                elseif npc.npc_id == 63 then
                                    world.floating_text(mid, npc.x, npc.y - 1, "ECHO LAMENT!", "info", "#F43F5E")
                                    world.skill_effect(mid, "FINISHER_BURST", npc.x, npc.y, npc.x, npc.y, 76, 14)
                                    spawn_near(world, mid, base_mob + 2, npc.x, npc.y, { variant = CORRUPTED })
                                end
                            end
                        end
                    end
                end
            end
        end
    end }
end
