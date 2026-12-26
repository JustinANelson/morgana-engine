-- Morgana Farms: the second valley project, reopening the Millbrook Road (F5), and the market on Millbrook Green.
--
-- A fence closes the south road out of Thistledown Square. The whole server fills the Road Fund crate beside it with coins,
-- timber and forage, and every villager request filled at the board counts too. When all four goals are met the world flag
-- "millbrook_road" is set: the engine's worldFlags system takes the fence down and opens the warp to Millbrook Green (map 4)
-- for everyone at once, and it stays open across restarts.
--
-- On the green the Millbrook Market counter buys three goods a day for half again their price, paid on the spot.
--
-- World text: road:coins, road:timber, road:forage, road:milestone, road:by:<char> = "coins|timber|forage|name",
-- market:sold:<day>:<char> = items sold that day, news:<day>:<topic> = a Gazette headline.

local FLAG = "millbrook_road"
local MAP = 1
local FUND_KIND = "road_fund"
local FUND_X, FUND_Y = 21, 26
local COIN = 2
local COIN_STEPS = { 50, 250, 1000 }
local WINDOW = "road_fund"

local GOALS = { coins = 1500, timber = 40, forage = 30, requests = 12 }
local TIMBER = { [72] = 1, [73] = 3 }                     -- heartwood counts three
local FORAGE = { [68] = true, [69] = true, [70] = true, [71] = true }

local MARKET_MAP = 4
local COUNTER_KIND = "market_counter"
local COUNTER_X, COUNTER_Y = 15, 12
local MARKET_WINDOW = "millbrook_market"
local MARKET_PERCENT = 150
local MARKET_DAILY_CAP = 30
local CROP_SEASON = {
    [40] = "Spring", [41] = "Spring", [42] = "Spring", [43] = "Spring",
    [44] = "Summer", [45] = "Summer", [46] = "Summer", [47] = "Summer|Fall",
    [48] = "Fall", [49] = "Fall", [50] = "Fall", [51] = "Fall",
}
local MARKET_GOODS = { 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 68, 69, 70, 71, 74, 75, 76, 77, 78, 72, 73, 86, 88, 94, 95 }

local function split(text, sep)
    local out = {}
    for part in string.gmatch(text, "[^" .. sep .. "]+") do out[#out + 1] = part end
    return out
end

local function num(world, key) return tonumber(world.get_world_text(key) or "") or 0 end
local function road_open(world) return world.flag(FLAG) == true end

local function day_of(world)
    local c = world.clock
    return c and c.day or 1, c and c.season or "Spring"
end

local function totals(world)
    return { coins = num(world, "road:coins"), timber = num(world, "road:timber"), forage = num(world, "road:forage"),
        requests = num(world, "req:total") }
end

local function progress(t)
    local sum = 0
    for k, goal in pairs(GOALS) do sum = sum + math.min(t[k], goal) / goal end
    return sum / 4
end

local function complete(t)
    for k, goal in pairs(GOALS) do if t[k] < goal then return false end end
    return true
end

local function share(world, char_id)
    local p = split(world.get_world_text("road:by:" .. char_id) or "", "|")
    return { coins = tonumber(p[1]) or 0, timber = tonumber(p[2]) or 0, forage = tonumber(p[3]) or 0, name = p[4] or "" }
end

local function carried(world, player_id, kind)
    local list, total = {}, 0
    for _, s in ipairs(world.bag(player_id)) do
        local worth = kind == "timber" and TIMBER[s.item_id] or (FORAGE[s.item_id] and 1 or nil)
        if worth then
            list[#list + 1] = { item_id = s.item_id, amount = s.amount, worth = worth }
            total = total + s.amount * worth
        end
    end
    return list, total
end

local function bar(f)
    local n = math.floor(f * 20 + 0.5)
    return string.rep("#", n) .. string.rep("-", 20 - n)
end

local function top_givers(world, n)
    local list = {}
    for _, key in ipairs(world.world_text_keys("road:by:")) do
        local s = share(world, string.sub(key, 9))
        list[#list + 1] = { name = s.name, points = s.coins + s.timber * 30 + s.forage * 40, s = s }
    end
    table.sort(list, function(a, b) if a.points ~= b.points then return a.points > b.points end return a.name < b.name end)
    local out = {}
    for i = 1, math.min(n, #list) do out[i] = list[i] end
    return out
end

local function open_fund(player, world, fresh)
    local t = (fresh and fresh.totals) or totals(world)
    local is_open = (fresh and fresh.opened) or road_open(world)
    local lines = {}
    if is_open then
        lines[1] = "The Millbrook Road is open again. Follow it south to Millbrook Green and its market."
    else
        lines[1] = "A fallen fence and a washed-out road keep Thistledown from Millbrook Green. Coins, timber, forage and the town's filled requests will reopen it for everyone."
        local f = progress(t)
        lines[2] = "[" .. bar(f) .. "] " .. math.floor(f * 100) .. "%"
    end
    local rows = {
        { label = "Coins", value = math.min(t.coins, GOALS.coins) .. " / " .. GOALS.coins },
        { label = "Timber (Heartwood counts 3)", value = math.min(t.timber, GOALS.timber) .. " / " .. GOALS.timber },
        { label = "Forage", value = math.min(t.forage, GOALS.forage) .. " / " .. GOALS.forage },
        { label = "Requests filled at the board", value = math.min(t.requests, GOALS.requests) .. " / " .. GOALS.requests },
    }
    local mine = (fresh and fresh.mine) or share(world, player.id)
    if mine.coins + mine.timber + mine.forage > 0 then
        rows[#rows + 1] = { label = "You gave", value = mine.coins .. "c, " .. mine.timber .. " timber, " .. mine.forage .. " forage" }
    end
    for i, g in ipairs(top_givers(world, 3)) do
        if g.name == player.name then g.s = mine end            -- this gift is not in world text yet
        rows[#rows + 1] = { label = i .. ". " .. g.name, value = g.s.coins .. "c, " .. g.s.timber .. " timber, " .. g.s.forage .. " forage" }
    end
    local buttons = {}
    if not is_open then
        local purse = world.item_count(player.id, COIN) - (fresh and fresh.paid or 0)
        for _, step in ipairs(COIN_STEPS) do
            buttons[#buttons + 1] = { id = "coins:" .. step, label = "Give " .. step .. " coins", enabled = purse >= step and t.coins < GOALS.coins }
        end
        local _, wood = carried(world, player.id, "timber")
        local _, food = carried(world, player.id, "forage")
        if fresh and fresh.gave == "timber" then wood = 0 end
        if fresh and fresh.gave == "forage" then food = 0 end
        buttons[#buttons + 1] = { id = "timber", label = "Give all timber (" .. wood .. ")", enabled = wood > 0 and t.timber < GOALS.timber }
        buttons[#buttons + 1] = { id = "forage", label = "Give all forage (" .. food .. ")", enabled = food > 0 and t.forage < GOALS.forage }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, { name = WINDOW, title = "Millbrook Road Fund", lines = lines, rows = rows, buttons = buttons, hook = "road_fund" })
end

local function credit(world, player, coins, timber, forage)
    local s = share(world, player.id)
    s.coins, s.timber, s.forage = s.coins + coins, s.timber + timber, s.forage + forage
    world.set_world_text("road:by:" .. player.id, s.coins .. "|" .. s.timber .. "|" .. s.forage .. "|" .. player.name)
    return s
end

local function post_news(world, topic, text)
    local day = day_of(world)
    world.set_world_text("news:" .. day .. ":" .. topic, text)
end

local function finish(world, giver)
    world.set_flag(FLAG)
    world.broadcast("The Millbrook Road is open! Follow it south from Thistledown Square to Millbrook Green.", nil, "#A3E635")
    world.floating_text(MAP, 19, 27, "Road reopened!", "info", "#A3E635")
    for _, key in ipairs(world.world_text_keys("news:")) do      -- the fund's progress notes are old news now
        if string.sub(key, -15) == ":road_milestone" then world.set_world_text(key, nil) end
    end
    post_news(world, "road", "MILLBROOK ROAD REOPENS. Thanks to the whole valley, the south road is clear and Millbrook Green's market is open for trade.")
    for _, key in ipairs(world.world_text_keys("road:by:")) do
        local id = string.sub(key, 9)
        local s = (id == giver.id and giver.share) or share(world, id)
        world.send_mail(id, "Thistledown Town Board", "The Millbrook Road is open",
            "Thank you for giving " .. s.coins .. " coins, " .. s.timber .. " timber and " .. s.forage .. " forage. Millbrook Green is open: take the road south from the square.")
    end
end

local function milestone(world, t)
    local quarter = math.floor(progress(t) * 4)
    if quarter > num(world, "road:milestone") and quarter < 4 then
        world.set_world_text("road:milestone", tostring(quarter))
        world.broadcast("The Millbrook Road Fund is " .. (quarter * 25) .. "% of the way. Give at the crate on the south road.", nil, "#FACC15")
        post_news(world, "road_milestone", "Road Fund at " .. (quarter * 25) .. "%: the fence on the south road will come down when the fund is full.")
    end
end

local function give(player, world, button)
    if road_open(world) then return nil end
    local t = totals(world)
    local fresh = { paid = 0 }
    local step = tonumber(string.match(button, "^coins:(%d+)$"))
    if step ~= nil then
        local amount = math.min(step, GOALS.coins - t.coins)
        if amount <= 0 or world.item_count(player.id, COIN) < amount then return nil end
        world.remove_item(player.id, COIN, amount)
        t.coins = t.coins + amount
        fresh.paid = amount
        world.set_world_text("road:coins", tostring(t.coins))
        fresh.mine = credit(world, player, amount, 0, 0)
        world.send_message(player.id, "You gave " .. amount .. " coins to the Road Fund.", "#FACC15")
    elseif button == "timber" or button == "forage" then
        local room = GOALS[button] - t[button]
        local given = 0
        for _, g in ipairs((carried(world, player.id, button))) do
            if room <= 0 then break end
            local n = math.min(g.amount, math.ceil(room / g.worth))
            world.remove_item(player.id, g.item_id, n)
            room = room - n * g.worth
            given = given + n * g.worth
        end
        if given == 0 then return nil end
        t[button] = t[button] + given
        world.set_world_text("road:" .. button, tostring(t[button]))
        fresh.mine = credit(world, player, 0, button == "timber" and given or 0, button == "forage" and given or 0)
        fresh.gave = button
        world.send_message(player.id, "You gave " .. given .. " " .. button .. " to the Road Fund.", "#A3E635")
    else
        return nil
    end
    world.floating_text(MAP, FUND_X, FUND_Y, "Thank you!", "info", "#FACC15")
    fresh.totals = t
    if complete(t) then
        finish(world, { id = player.id, share = fresh.mine })
        fresh.opened = true
    else
        milestone(world, t)
    end
    return fresh
end

register.object_use{ kinds = { FUND_KIND }, use = function(player, obj, world) open_fund(player, world) end }

register.event_command("road_fund", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then world.close_window(player.id, WINDOW) else open_fund(player, world, give(player, world, button)) end
end)

-- Millbrook Market ---------------------------------------------------------------------------------------------------

local function rng(seed)
    local s = seed % 2147483646 + 1
    return function(n)
        s = (s * 16807) % 2147483647
        return s % n + 1
    end
end

-- The three goods the market wants on [day]: crops only in season.
local function market_goods(world, day, season)
    local options = {}
    for _, id in ipairs(MARKET_GOODS) do
        local s = CROP_SEASON[id]
        if s == nil or string.find(s, season, 1, true) then options[#options + 1] = id end
    end
    local roll = rng(day * 4993 + 7)
    local out = {}
    for _ = 1, 3 do
        local i = roll(#options)
        out[#out + 1] = table.remove(options, i)
    end
    return out
end

local function open_market(player, world, sold_now, sold_id)
    local day, season = day_of(world)
    local sold = num(world, "market:sold:" .. day .. ":" .. player.id) + (sold_now or 0)
    local left = math.max(0, MARKET_DAILY_CAP - sold)
    local lines = {
        "The Millbrook Market pays half again the usual price for today's three goods, in coins on the spot.",
        "You can sell " .. left .. " more today.",
    }
    local rows, buttons = {}, {}
    for _, id in ipairs(market_goods(world, day, season)) do
        local item = world.get_item(id)
        if item then
            local pay = math.floor((item.price or 0) * MARKET_PERCENT / 100)
            local have = world.item_count(player.id, id)
            if id == sold_id then have = have - (sold_now or 0) end
            rows[#rows + 1] = { label = item.name, value = pay .. " coins each, you have " .. have }
            buttons[#buttons + 1] = { id = "sell:" .. id, label = "Sell " .. item.name .. " (" .. math.min(have, left) .. ")", enabled = have > 0 and left > 0 }
        end
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, { name = MARKET_WINDOW, title = "Millbrook Market", lines = lines, rows = rows, buttons = buttons, hook = "millbrook_market" })
end

local function sell(player, world, item_id)
    local day, season = day_of(world)
    local wanted = false
    for _, id in ipairs(market_goods(world, day, season)) do if id == item_id then wanted = true end end
    if not wanted then return 0 end
    local key = "market:sold:" .. day .. ":" .. player.id
    local left = MARKET_DAILY_CAP - num(world, key)
    local n = math.min(world.item_count(player.id, item_id), left)
    local item = world.get_item(item_id)
    if n <= 0 or item == nil then return 0 end
    local pay = math.floor((item.price or 0) * MARKET_PERCENT / 100) * n
    world.remove_item(player.id, item_id, n)
    world.give_item(player.id, COIN, pay)
    world.set_world_text(key, tostring(num(world, key) + n))
    world.send_message(player.id, "Sold " .. n .. " " .. item.name .. " for " .. pay .. " coins.", "#FACC15")
    world.floating_text(MARKET_MAP, COUNTER_X, COUNTER_Y, "+" .. pay, "info", "#FACC15")
    return n
end

register.object_use{ kinds = { COUNTER_KIND }, use = function(player, obj, world) open_market(player, world) end }

register.event_command("millbrook_market", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then world.close_window(player.id, MARKET_WINDOW); return end
    local id = tonumber(string.match(button, "^sell:(%d+)$"))
    open_market(player, world, id and sell(player, world, id) or 0, id)
end)

shared.market_goods = market_goods
shared.road_progress = function(world) local t = totals(world) return progress(t), t, GOALS end

-- Places the crate and the counter once per server run, and clears old market records.
register.tick{ every = 20, run = function(world)
    if world.get_state("millbrook") == nil then
        local function ensure(kind, map, x, y)
            for _, o in ipairs(world.objects_near(map, x, y, 0)) do if o.kind == kind then return end end
            world.place_object(kind, map, x, y)
        end
        ensure(FUND_KIND, MAP, FUND_X, FUND_Y)
        ensure(COUNTER_KIND, MARKET_MAP, COUNTER_X, COUNTER_Y)
        world.set_state("millbrook", { placed = "yes" })
    end
    local day = day_of(world)
    for _, key in ipairs(world.world_text_keys("market:sold:")) do
        local d = tonumber(string.match(key, "^market:sold:(%d+):"))
        if d ~= nil and d < day then world.set_world_text(key, nil) end
    end
end }
