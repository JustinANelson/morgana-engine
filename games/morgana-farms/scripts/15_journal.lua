-- Morgana Farms: One-tap Mobile & Desktop Journal / Almanac hub (/journal) + fast travel (/home, /square).

local WINDOW = "farm_journal"
local WARP_CD_SEC = 30
local WARP_CD_PREFIX = "warp_cd:"

local function try_fast_travel(player, target, world)
    local now = math.floor((world.now_ms or 0) / 1000)
    local last = tonumber(world.get_world_text(WARP_CD_PREFIX .. player.id) or "0") or 0
    if last > 0 and now > 0 and (now - last) < WARP_CD_SEC then
        world.send_message(player.id, "Fast travel resting (" .. (WARP_CD_SEC - (now - last)) .. "s left).", "#FDE047")
        return false
    end
    if now > 0 then
        world.set_world_text(WARP_CD_PREFIX .. player.id, tostring(now))
    end
    world.play_sound(player.id, "door")
    if target == "home" then
        local px, py = 4, 16
        if shared.player_farm_summary then
            local _, _, _, hx, hy = shared.player_farm_summary(world, player.id)
            if hx and hy then px, py = hx, hy + 1 end
        end
        world.warp_player(player.id, 2, px, py)
        world.send_message(player.id, "Returned home to Homestead Row!", "#86EFAC")
    else
        world.warp_player(player.id, 1, 20, 16)
        world.send_message(player.id, "Returned to Thistledown Square!", "#86EFAC")
    end
    return true
end

local function open_journal(player, world)
    local c = world.clock
    local when = c and (c.season .. " " .. c.day_of_season .. ", Year " .. (c.year + 1)) or "Spring 1"
    local w = world.weather(2)
    local wlabel = (w and w.type ~= "NONE") and w.type or "Clear"
    local home = world.get_home(player.id)
    local hline = home and ("House: Tier " .. home.tier .. " (" .. home.access .. ", " .. home.object_count .. "/" .. home.max_objects .. " furniture)")
        or "House: Not built yet (visit Bram's Workshop)"

    local farm_line = "My Farm: Claim a Homestead Row plot to track crops here."
    if shared.player_farm_summary then
        local growing, dry, ready = shared.player_farm_summary(world, player.id)
        if growing > 0 then
            farm_line = "My Farm: " .. growing .. " growing · " .. dry .. " dry · " .. ready .. " ready"
        end
    end

    local goal = "Claim a plot in Homestead Row and plant your first seasonal seeds!"
    if shared.starter_next_line then
        local sline = shared.starter_next_line(player.id, world)
        if sline then
            goal = sline .. " (/guide)"
        elseif shared.collection_summary then
            local _, _, cgoal = shared.collection_summary(player.id, world)
            if cgoal then goal = cgoal end
        end
    elseif shared.collection_summary then
        local _, _, cgoal = shared.collection_summary(player.id, world)
        if cgoal then goal = cgoal end
    end

    local bday = (c and shared.birthday_line) and shared.birthday_line(c.season, c.day_of_season) or nil
    local nscore = (shared.neighbour_score and shared.neighbour_score(world, player.id)) or 0
    local coop_line = "Co-op Drive: /coop"
    if shared.coop_status then
        local cs = shared.coop_status(world)
        coop_line = "Co-op Drive: " .. cs.title .. " (" .. math.min(cs.count, cs.goal) .. "/" .. cs.goal .. (cs.done and " DONE!" or ")")
    end

    local lines = {
        when .. "  |  Weather: " .. wlabel,
        farm_line .. "  |  " .. hline,
        "Good Neighbour: " .. nscore .. " pt  |  " .. coop_line,
        "Next Goal: " .. goal,
    }
    if bday then lines[#lines + 1] = bday end

    world.open_window(player.id, {
        name = WINDOW,
        title = "Thistledown Journal",
        lines = lines,
        rows = {},
        hook = WINDOW,
        buttons = {
            { id = "warp_home", label = "Warp Home" },
            { id = "warp_square", label = "Warp Square" },
            { id = "guide", label = "Starter Guide" },
            { id = "ledger", label = "Last Ledger" },
            { id = "collection", label = "Collection" },
            { id = "neighbours", label = "Neighbours" },
            { id = "coop", label = "Co-op Drive" },
            { id = "gazette", label = "Gazette" },
            { id = "requests", label = "Requests" },
            { id = "villagers", label = "Villagers" },
            { id = "animals", label = "Ranch & Animals" },
            { id = "festivals", label = "Festivals" },
            { id = "farmhand", label = "Farmhand Pip" },
            { id = "welcome", label = "Welcome Guide" },
            { id = "close", label = "Close" },
        },
    })
end

shared = shared or {}
shared.open_journal = open_journal

register.command("journal", "Open the Thistledown Journal hub", 0, function(player, args, world)
    open_journal(player, world)
    return true
end)

register.command("home", "Fast travel to your Homestead Row lot (30s cooldown)", 0, function(player, args, world)
    try_fast_travel(player, "home", world)
    return true
end)

register.command("square", "Fast travel to Thistledown Square (30s cooldown)", 0, function(player, args, world)
    try_fast_travel(player, "square", world)
    return true
end)

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    world.close_window(player.id, WINDOW)
    if b == "warp_home" then
        try_fast_travel(player, "home", world)
    elseif b == "warp_square" then
        try_fast_travel(player, "square", world)
    elseif b == "guide" and shared.open_starter_guide then
        shared.open_starter_guide(player, world)
    elseif b == "ledger" and shared.open_morning_ledger then
        shared.open_morning_ledger(player, world)
    elseif b == "neighbours" and shared.open_neighbours then
        shared.open_neighbours(player, world)
    elseif b == "coop" and shared.open_coop_drive then
        shared.open_coop_drive(player, world)
    elseif b == "collection" and shared.open_collection then
        shared.open_collection(player, world)
    elseif b == "gazette" and shared.open_gazette then
        shared.open_gazette(player, world)
    elseif b == "requests" and shared.open_requests then
        shared.open_requests(player, world)
    elseif b == "villagers" and shared.open_villagers_summary then
        shared.open_villagers_summary(player, world)
    elseif b == "animals" and shared.open_animals_summary then
        shared.open_animals_summary(player, world)
    elseif b == "festivals" and shared.open_festival_calendar then
        shared.open_festival_calendar(player, world)
    elseif b == "farmhand" and shared.open_farmhand_menu then
        shared.open_farmhand_menu(player, world)
    elseif b == "welcome" and shared.open_welcome then
        shared.open_welcome(player, world, nil)
    end
end)
