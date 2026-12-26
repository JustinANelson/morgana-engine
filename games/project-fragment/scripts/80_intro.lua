-- Cold-Open Intro Sector (Map 14: Fractured Entry Sector)
local INTRO_MAP_TEMPLATE = 14
local PLAZA_MAP = shared.PLAZA_MAP
local CORRUPTED = shared.CORRUPTED
local PENDING_INTRO_EXIT = {}

local function is_intro_map(world, map_id)
    if map_id == INTRO_MAP_TEMPLATE then return true end
    local m = world.get_map(map_id)
    return m ~= nil and m.template_id == INTRO_MAP_TEMPLATE
end

local function grant_tamsin_address(player, world)
    local vars = player.variables or {}
    if (vars["member_74"] or 0) <= 0 then
        world.set_variable(player.id, "member_74", 1)
        world.set_variable(player.id, "recruit_sent_74", 1)
        local n = 0
        for id, _ in pairs(shared.RESIDENTS or {}) do
            if id == 74 or (vars["member_" .. id] or 0) > 0 then n = n + 1 end
        end
        world.set_variable(player.id, "members", math.max(1, n))
    end
end

register.on_enter_tile{ maps = { 14 }, run = function(player, tile, world)
    if not is_intro_map(world, player.map_id) then return end
    if ((player.variables or {}).intro_cleared or 0) >= 1 then
        local home, hx, hy, tname = shared.home_town_info(player)
        world.heal_player(player.id, 9999, "hp")
        world.heal_player(player.id, 9999, "mp")
        world.heal_player(player.id, 9999, "stamina")
        world.warp_player(player.id, home, hx, hy)
        world.send_message(player.id, "Extracted back to " .. tname .. ".", "#67E8F9")
        return
    end
    local key = "intro_" .. tostring(player.map_id)
    local st = world.get_state(key) or {}
    local changed = false

    if not st.entered then
        st.entered = true
        changed = true
        world.floating_text(player.map_id, player.x, player.y - 1, "SIGNAL FRACTURED", "info", "#F97316")
        world.send_message(player.id, "Login packet fractured. Push east to find an exit.", "#F97316")
    end

    if player.x >= 11 and not st.corrupted_spawned then
        st.corrupted_spawned = true
        changed = true
        world.spawn_npc(player.map_id, 20, 17, 7, { variant = CORRUPTED })
        world.skill_effect(player.map_id, "LINK_RING", 17, 7, 17, 7, 36, 12)
        world.floating_text(player.map_id, 17, 6, "CORRUPTED!", "info", "#22D3EE")
        world.send_message(player.id, "Corrupted signal ahead! Use Skills (RMB / Q / RT+Face) to open a Link, then tap REWRITE (G / D-Up) when its bar glows cyan!", "#22D3EE")
    end

    if player.x >= 21 and not st.tamsin_joined then
        st.tamsin_joined = true
        changed = true
        grant_tamsin_address(player, world)
        local comps = {}
        local has_tamsin = false
        for _, cid in ipairs(player.companions or {}) do
            comps[#comps + 1] = cid
            if cid == 84 then has_tamsin = true end
        end
        if not has_tamsin then
            comps[#comps + 1] = 84
            world.set_companions(player.id, comps)
        end
        world.heal_player(player.id, 9999, "hp")
        world.heal_player(player.id, 9999, "mp")
        world.heal_player(player.id, 9999, "stamina")
        world.spawn_npc(player.map_id, 64, 30, 7)
        world.skill_effect(player.map_id, "SCAN_WAVE", 30, 7, 30, 7, 64, 14)
        world.skill_effect(player.map_id, "LINK_RING", 30, 7, 30, 7, 40, 12)
        world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 44, 12)
        world.floating_text(player.map_id, player.x, player.y - 2, "TAMSIN JOINED!", "info", "#38BDF8")
        local t_inst = "companion-" .. player.id .. "-84"
        for _, n in ipairs(world.npcs_on_map(player.map_id)) do
            if n.instance_id == t_inst and n.is_alive then
                world.npc_say(player.map_id, n.instance_id, "Fresh login in a fractured sector? Stay behind me.", "#A5B4FC")
                break
            end
        end
        world.send_message(player.id, "Tamsin: Fresh login in a fractured sector? Hit RMB/Q during LINK OPEN for +100% DMG, and REWRITE when staggered at <=45% HP!", "#A5B4FC")
    end

    if player.x >= 32 then
        grant_tamsin_address(player, world)
        if ((player.variables or {}).intro_cleared or 0) == 0 then
            world.set_variable(player.id, "intro_cleared", 1)
        end
    end

    if changed then world.set_state(key, st) end
end }

local function complete_intro_for(killer, npc, world)
    local vars = killer.variables or {}
    local first_clear = (vars.intro_cleared or 0) == 0
    if first_clear then
        world.set_variable(killer.id, "intro_cleared", 1)
        world.give_item(killer.id, shared.GOLD_ITEM or 1, 150)
        world.give_item(killer.id, 81, 1)
        world.give_item(killer.id, 83, 1)
    end
    if npc ~= nil then
        world.skill_effect(npc.map_id, "FINISHER_BURST", npc.x, npc.y, npc.x, npc.y, 84, 14)
    end
    world.skill_effect(killer.map_id, "HEAL_PULSE", killer.x, killer.y, killer.x, killer.y, 56, 12)
    world.skill_effect(killer.map_id, "LINK_RING", 33, 7, 33, 7, 48, 14)
    world.floating_text(killer.map_id, 33, 6, "EXIT TO PLAZA", "info", "#38BDF8")
    world.floating_text(killer.map_id, killer.x, killer.y - 2, "SECTOR CLEARED!", "info", "#4ADE80")
    local t_inst = "companion-" .. killer.id .. "-84"
    for _, n in ipairs(world.npcs_on_map(killer.map_id)) do
        if n.instance_id == t_inst and n.is_alive then
            world.npc_say(killer.map_id, n.instance_id, "Clean work. Pulling us back to Nullgate Plaza.", "#4ADE80")
            break
        end
    end
    world.send_message(killer.id, "Tamsin: Clean work. Pulling us back to Nullgate Plaza (or step into the glowing exit to the east). Find me by the fountain when you're ready.", "#4ADE80")
    if PENDING_INTRO_EXIT[killer.id] == nil then
        PENDING_INTRO_EXIT[killer.id] = world.tick + 50
    end
end

register.on_kill(function(killer, xp, world)
    if killer == nil or not is_intro_map(world, killer.map_id) then return end
    local vars = killer.variables or {}
    if (vars.intro_cleared or 0) == 1 then return end
    for _, n in ipairs(world.npcs_on_map(killer.map_id)) do
        if n.npc_id == 64 and not n.is_alive then
            complete_intro_for(killer, n, world)
            return
        end
    end
end)

register.tick{ every = 10, run = function(world)
    for _, p in ipairs(world.players()) do
        if is_intro_map(world, p.map_id) then
            if ((p.variables or {}).intro_cleared or 0) >= 1 and PENDING_INTRO_EXIT[p.id] == nil then
                local home, hx, hy, tname = shared.home_town_info(p)
                world.heal_player(p.id, 9999, "hp")
                world.heal_player(p.id, 9999, "mp")
                world.heal_player(p.id, 9999, "stamina")
                world.warp_player(p.id, home, hx, hy)
                world.send_message(p.id, "Extracted back to " .. tname .. ".", "#67E8F9")
            elseif PENDING_INTRO_EXIT[p.id] == nil then
                local st = world.get_state("intro_" .. tostring(p.map_id)) or {}
                if st.tamsin_joined then
                    local warden_alive = false
                    for _, n in ipairs(world.npcs_on_map(p.map_id)) do
                        if n.npc_id == 64 and n.is_alive then warden_alive = true; break end
                    end
                    if not warden_alive then
                        complete_intro_for(p, nil, world)
                    end
                end
            end
        end
    end
    if next(PENDING_INTRO_EXIT) ~= nil then
        local due = {}
        for pid, tick_due in pairs(PENDING_INTRO_EXIT) do
            if world.tick >= tick_due then due[#due + 1] = pid end
        end
        for _, pid in ipairs(due) do
            PENDING_INTRO_EXIT[pid] = nil
            local p = world.get_player(pid)
            if p ~= nil and is_intro_map(world, p.map_id) then
                world.heal_player(pid, 9999, "hp")
                world.heal_player(pid, 9999, "mp")
                world.heal_player(pid, 9999, "stamina")
                world.warp_player(pid, PLAZA_MAP, 31, 24)
                world.floating_text(PLAZA_MAP, 31, 23, "NULLGATE PLAZA", "info", "#67E8F9")
                world.send_message(pid, "Welcome to Nullgate Plaza. Speak with Dispatcher Halle or Tamsin near the fountain.", "#67E8F9")
            end
        end
    end
end }

register.command("skipintro", "Skips the cold-open intro sector and warps to Nullgate Plaza", 0, function(player, args, world)
    if not is_intro_map(world, player.map_id) then
        world.send_message(player.id, "You are already past the intro sector.", "#94A3B8")
        return true
    end
    PENDING_INTRO_EXIT[player.id] = nil
    grant_tamsin_address(player, world)
    world.set_variable(player.id, "intro_cleared", 1)
    world.heal_player(player.id, 9999, "hp")
    world.heal_player(player.id, 9999, "mp")
    world.heal_player(player.id, 9999, "stamina")
    world.warp_player(player.id, PLAZA_MAP, 31, 24)
    world.floating_text(PLAZA_MAP, 31, 23, "NULLGATE PLAZA", "info", "#67E8F9")
    world.send_message(player.id, "Warped to Nullgate Plaza.", "#67E8F9")
    return true
end)
