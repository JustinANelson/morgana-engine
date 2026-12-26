-- Morgana Farms: the request board in Thistledown Square (F5).
-- Each in-game morning the villagers pin three requests on the board by the inn. Every farmer may fill each request once that
-- day: the goods go to the villager, who pays coins and warms to you. Requests filled by anyone count toward the town's valley
-- projects (scripts/70_millbrook.lua reads "req:total").
--
-- The day's requests are worked out from the day number alone, so every server shows the same board and nothing needs saving
-- except who filled what. World text:
--   req:today            "<day>|<npc>:<item>:<qty>:<coins>;..."  (for the Gazette)
--   req:done:<day>:<char> "1,3"   which of the day's requests that farmer filled
--   req:count:<day>      requests filled that day (all farmers)
--   req:names:<day>      "Ann,Bo"  the first few farmers who filled one that day
--   req:total            requests filled since the board went up

local MAP = 1
local BOARD_KIND = "request_board"
local BOARD_X, BOARD_Y = 22, 9
local COIN = 2
local PER_DAY = 3
local FRIENDSHIP = 60
local WINDOW = "request_board"

local NAMES = { [1] = "Maud", [2] = "Pell", [3] = "Bram", [4] = "Wren", [5] = "Hazel" }

-- Crops only in their own seasons; forage, fish and timber all year.
local CROP_SEASON = {
    [40] = "Spring", [41] = "Spring", [42] = "Spring", [43] = "Spring",
    [44] = "Summer", [45] = "Summer", [46] = "Summer", [47] = "Summer|Fall",
    [48] = "Fall", [49] = "Fall", [50] = "Fall", [51] = "Fall",
}

-- What each villager asks for, and why (shown on the board).
local POOLS = {
    [1] = { reason = "for the chapel supper", items = { 40, 42, 46, 48, 70, 71, 77 } },
    [2] = { reason = "to stock the shop", items = { 41, 44, 47, 50, 43, 49, 68, 70 } },
    [3] = { reason = "for a repair job", items = { 72, 72, 73, 69, 72 } },
    [4] = { reason = "to test a new bait", items = { 74, 75, 76, 77, 74, 68 } },
    [5] = { reason = "for tomorrow's baking", items = { 43, 45, 49, 47, 40, 68, 69, 50 } },
}

-- Park-Miller steps: small enough to stay exact in Lua numbers.
local function rng(seed)
    local s = seed % 2147483646 + 1
    return function(n)
        s = (s * 16807) % 2147483647
        return s % n + 1
    end
end

local function in_season(item_id, season)
    local s = CROP_SEASON[item_id]
    return s == nil or string.find(s, season, 1, true) ~= nil
end

-- The requests pinned on [day] in [season]: a list of { npc, item, qty, coins, reason }.
local function requests_for(world, day, season)
    local roll = rng(day * 7919 + 13)
    local npcs = { 1, 2, 3, 4, 5 }
    for i = #npcs, 2, -1 do                                  -- shuffle, take the first three
        local j = roll(i)
        npcs[i], npcs[j] = npcs[j], npcs[i]
    end
    local out = {}
    for k = 1, PER_DAY do
        local npc = npcs[k]
        local options = {}
        for _, id in ipairs(POOLS[npc].items) do
            if in_season(id, season) then options[#options + 1] = id end
        end
        local item_id = options[roll(#options)]
        local item = world.get_item(item_id)
        local price = (item and item.price) or 30
        local qty = math.max(1, math.min(10, math.floor(320 / price)))
        if qty > 2 then qty = qty - roll(2) + 1 end
        out[k] = { npc = npc, item = item_id, name = item and item.name or ("item " .. item_id), qty = qty,
            coins = math.floor(price * qty * 1.6 / 5 + 0.5) * 5 + 40, reason = POOLS[npc].reason }
    end
    return out
end

local function today(world)
    local c = world.clock
    if c == nil then return 1, "Spring", "Day 1" end
    return c.day, c.season, c.season .. " " .. c.day_of_season
end

local function done_set(world, day, char_id)
    local set = {}
    for i in string.gmatch(world.get_world_text("req:done:" .. day .. ":" .. char_id) or "", "%d+") do set[tonumber(i)] = true end
    return set
end

local function num(world, key)
    return tonumber(world.get_world_text(key) or "") or 0
end

-- `fresh` carries what this hook just did (world text written here shows only to later hooks).
local function open_board(player, world, fresh)
    local day, season, label = today(world)
    local reqs = requests_for(world, day, season)
    local done = done_set(world, day, player.id)
    if fresh and fresh.index then done[fresh.index] = true end
    local filled_today = num(world, "req:count:" .. day) + ((fresh and fresh.index) and 1 or 0)
    local lines = {
        "Requests for " .. label .. ". Each can be filled once by every farmer; the villager pays and remembers it.",
        filled_today == 1 and "1 request filled by the town today." or (filled_today .. " requests filled by the town today."),
    }
    local rows, buttons = {}, {}
    for i, r in ipairs(reqs) do
        local have = world.item_count(player.id, r.item)
        local state
        if done[i] then state = "done, thank you"
        else state = r.coins .. " coins, have " .. math.min(have, r.qty) .. "/" .. r.qty end
        rows[#rows + 1] = { label = NAMES[r.npc] .. ": " .. r.qty .. " " .. r.name, value = state }
        rows[#rows + 1] = { label = "  " .. r.reason, value = "" }
        if not done[i] then
            buttons[#buttons + 1] = { id = "fill:" .. i, label = "Give " .. NAMES[r.npc] .. " " .. r.qty .. " " .. r.name, enabled = have >= r.qty }
        end
    end
    buttons[#buttons + 1] = { id = "coop", label = "Co-op Drive" }
    buttons[#buttons + 1] = { id = "gazette", label = "Read the Gazette" }
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, { name = WINDOW, title = "Request Board", lines = lines, rows = rows, buttons = buttons, hook = "request_board" })
end

local function add_name(world, day, name)
    local key = "req:names:" .. day
    local text = world.get_world_text(key) or ""
    for n in string.gmatch(text, "[^,]+") do if n == name then return end end
    local count = select(2, string.gsub(text, ",", "")) + (text == "" and 0 or 1)
    if count >= 5 then return end
    world.set_world_text(key, text == "" and name or (text .. "," .. name))
end

local function fill(player, world, index)
    local day, season = today(world)
    local r = requests_for(world, day, season)[index]
    if r == nil then return nil end
    local done = done_set(world, day, player.id)
    if done[index] or world.item_count(player.id, r.item) < r.qty then return nil end
    world.remove_item(player.id, r.item, r.qty)
    world.give_item(player.id, COIN, r.coins)
    world.add_friendship(player.id, r.npc, FRIENDSHIP)
    done[index] = true
    local list = {}
    for i = 1, PER_DAY do if done[i] then list[#list + 1] = tostring(i) end end
    world.set_world_text("req:done:" .. day .. ":" .. player.id, table.concat(list, ","))
    world.set_world_text("req:count:" .. day, tostring(num(world, "req:count:" .. day) + 1))
    world.set_world_text("req:total", tostring(num(world, "req:total") + 1))
    add_name(world, day, player.name)
    world.send_message(player.id, NAMES[r.npc] .. " thanks you for the " .. r.name .. ": +" .. r.coins .. " coins.", "#FACC15")
    world.floating_text(MAP, BOARD_X, BOARD_Y, "+" .. r.coins, "info", "#FACC15")
    return { index = index }
end

shared.requests_for = requests_for
shared.villager_names = NAMES
shared.open_requests = open_board

register.object_use{ kinds = { BOARD_KIND }, use = function(player, obj, world) open_board(player, world) end }

register.event_command("request_board", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, WINDOW)
    elseif button == "coop" then
        if shared.open_coop_drive then shared.open_coop_drive(player, world) end
    elseif button == "gazette" then
        if shared.open_gazette then shared.open_gazette(player, world) end
    else
        local i = tonumber(string.match(button, "^fill:(%d+)$"))
        open_board(player, world, i and fill(player, world, i) or nil)
    end
end)

-- /requests: today's board, from anywhere.
register.command("requests", "Today's villager requests on the board in Thistledown Square", 0, function(player, args, world)
    local day, season, label = today(world)
    local done = done_set(world, day, player.id)
    world.send_message(player.id, "Requests for " .. label .. " (board by the inn):", "#FACC15")
    for i, r in ipairs(requests_for(world, day, season)) do
        world.send_message(player.id, "- " .. NAMES[r.npc] .. ": " .. r.qty .. " " .. r.name .. " for " .. r.coins .. " coins" .. (done[i] and " (done)" or ""), "#FDE68A")
    end
    return true
end)

-- Puts the board up once per server run, writes the day's requests for the Gazette and clears old records.
register.tick{ every = 20, run = function(world)
    if world.get_state("request_board") == nil then
        local found = false
        for _, o in ipairs(world.objects_near(MAP, BOARD_X, BOARD_Y, 0)) do
            if o.kind == BOARD_KIND then found = true end
        end
        if not found then world.place_object(BOARD_KIND, MAP, BOARD_X, BOARD_Y) end
        world.set_state("request_board", { placed = "yes" })
    end
    local day, season = today(world)
    local posted = world.get_world_text("req:today") or ""
    if string.match(posted, "^(%d+)|") ~= tostring(day) then
        local parts = {}
        for _, r in ipairs(requests_for(world, day, season)) do
            parts[#parts + 1] = r.npc .. ":" .. r.item .. ":" .. r.qty .. ":" .. r.coins
        end
        world.set_world_text("req:today", day .. "|" .. table.concat(parts, ";"))
        for _, prefix in ipairs({ "req:done:", "req:count:", "req:names:" }) do
            for _, key in ipairs(world.world_text_keys(prefix)) do
                local d = tonumber(string.match(key, "^" .. prefix .. "(%d+)"))
                if d ~= nil and d < day - 1 then world.set_world_text(key, nil) end
            end
        end
    end
end }
