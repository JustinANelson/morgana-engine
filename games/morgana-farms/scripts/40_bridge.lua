-- Morgana Farms: the first shared valley goal, rebuilding the Whisperwood Bridge over Willow Creek (F2.5).
-- Everyone on the server gives coins and crops at the Bridge Fund crate on Homestead Row. When the fund is full the bridge
-- is rebuilt for all players at once and the road east to Whisperwood opens.
--
-- The map file holds the finished bridge. Until the town rebuilds it, the world flag "whisperwood_bridge" is off and the
-- engine's worldFlags system (game.json) hides the deck and blocks the crossing; finishing the fund sets the flag. The fund
-- and each farmer's share live in world text (saved with the server), so a restart loses nothing.

local MAP = 2
local FUND_KIND = "bridge_fund"
local FUND_X, FUND_Y = 40, 18
local FLAG = "whisperwood_bridge"
local COIN_ITEM = 2
local GOAL_COINS = 2500
local GOAL_CROPS = 50                                       -- harvested crops (items a farming crop gives), not seeds
local COIN_STEPS = { 50, 250, 1000 }
local WINDOW = "bridge_fund"

local K_COINS, K_CROPS, K_BUILT, K_MILESTONE = "bridge:coins", "bridge:crops", "bridge:built", "bridge:milestone"
local K_BY = "bridge:by:"                                   -- bridge:by:<character id> = "coins|crops|name"

local function read(world, key)
    return tonumber(world.get_world_text(key) or "") or 0
end

local function built(world)
    local v = world.get_world_text(K_BUILT)
    return v ~= nil and v ~= ""
end

local function share(world, char_id)
    local text = world.get_world_text(K_BY .. char_id) or ""
    local coins, crops, name = string.match(text, "^(%d+)|(%d+)|(.*)$")
    return tonumber(coins) or 0, tonumber(crops) or 0, name or ""
end

-- Fraction of the goal reached, 0..1: coins and crops count half each.
local function progress(coins, crops)
    return (math.min(coins, GOAL_COINS) / GOAL_COINS + math.min(crops, GOAL_CROPS) / GOAL_CROPS) / 2
end

local function crops_carried(world, player_id)
    local out, total = {}, 0
    for _, s in ipairs(world.bag(player_id)) do
        local item = world.get_item(s.item_id)
        if item ~= nil and item.harvest_of ~= nil then
            out[#out + 1] = { item = item, amount = s.amount }
            total = total + s.amount
        end
    end
    return out, total
end

local function bar(fraction)
    local filled = math.floor(fraction * 20 + 0.5)
    return string.rep("#", filled) .. string.rep("-", 20 - filled)
end

local function top_givers(world, n)
    local list = {}
    for _, key in ipairs(world.world_text_keys(K_BY)) do
        local coins, crops, name = share(world, string.sub(key, #K_BY + 1))
        list[#list + 1] = { name = name, points = coins + crops * 40, coins = coins, crops = crops }
    end
    table.sort(list, function(a, b) if a.points ~= b.points then return a.points > b.points end return a.name < b.name end)
    local out = {}
    for i = 1, math.min(n, #list) do out[i] = list[i] end
    return out
end

-- `fresh` carries totals written earlier in this hook (world text shows them only to later hooks).
local function open_fund(player, world, fresh)
    local coins = fresh and fresh.coins or read(world, K_COINS)
    local crops = fresh and fresh.crops or read(world, K_CROPS)
    local is_built = (fresh and fresh.built) or built(world)
    local lines = {}
    if is_built then
        lines[1] = "The Whisperwood Bridge stands again, thanks to everyone who gave. The road east is open."
    else
        lines[1] = "Willow Creek washed the old bridge away. Give coins and crops here and the whole valley rebuilds it together."
        local f = progress(coins, crops)
        lines[2] = "[" .. bar(f) .. "] " .. math.floor(f * 100) .. "%"
    end
    local rows = {
        { label = "Coins", value = math.min(coins, GOAL_COINS) .. " / " .. GOAL_COINS },
        { label = "Crops", value = math.min(crops, GOAL_CROPS) .. " / " .. GOAL_CROPS },
    }
    local my_coins, my_crops = share(world, player.id)
    if fresh and fresh.mine then my_coins, my_crops = fresh.mine.coins, fresh.mine.crops end
    if my_coins + my_crops > 0 then
        rows[#rows + 1] = { label = "You gave", value = my_coins .. " coins, " .. my_crops .. " crops" }
    end
    for i, g in ipairs(top_givers(world, 3)) do
        rows[#rows + 1] = { label = i .. ". " .. g.name, value = g.coins .. "c, " .. g.crops .. " crops" }
    end
    local buttons = {}
    if not is_built then
        local purse = world.item_count(player.id, COIN_ITEM) - (fresh and fresh.paid or 0)
        for _, step in ipairs(COIN_STEPS) do
            buttons[#buttons + 1] = { id = "coins:" .. step, label = "Give " .. step .. " coins",
                enabled = purse >= step and coins < GOAL_COINS }
        end
        local _, carried = crops_carried(world, player.id)
        carried = carried - (fresh and fresh.gave or 0)
        buttons[#buttons + 1] = { id = "crops", label = "Give all crops (" .. carried .. ")", enabled = carried > 0 and crops < GOAL_CROPS }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, { name = WINDOW, title = "Bridge Fund", lines = lines, rows = rows, buttons = buttons, hook = "bridge_fund" })
end

-- Adds to the player's share and returns it.
local function credit(world, player, coins, crops)
    local c, p = share(world, player.id)
    c, p = c + coins, p + crops
    world.set_world_text(K_BY .. player.id, c .. "|" .. p .. "|" .. player.name)
    return { coins = c, crops = p }
end

local function thank(world, char_id, coins, crops)
    world.send_mail(char_id, "Thistledown Town Board", "The bridge is rebuilt",
        "Thank you for giving " .. coins .. " coins and " .. crops .. " crops. Whisperwood is open: follow the road east over Willow Creek.")
end

-- `giver` is the farmer whose gift filled the fund, with their share as it is now.
local function finish(world, giver, mine)
    local day = world.clock and world.clock.day or 1
    world.set_world_text(K_BUILT, tostring(day))
    world.set_flag(FLAG)
    world.set_world_text("news:" .. day .. ":bridge", "WHISPERWOOD BRIDGE REBUILT. The valley's gifts paid for a new bridge over Willow Creek; the road east to Whisperwood is open.")
    world.broadcast("The Whisperwood Bridge is rebuilt! The road east from Homestead Row is open to everyone.", nil, "#A3E635")
    world.floating_text(MAP, 43, 16, "Bridge rebuilt!", "info", "#A3E635")
    for _, key in ipairs(world.world_text_keys(K_BY)) do
        local char_id = string.sub(key, #K_BY + 1)
        if char_id ~= giver.id then
            local coins, crops = share(world, char_id)
            thank(world, char_id, coins, crops)
        end
    end
    thank(world, giver.id, mine.coins, mine.crops)
end

-- Announces each quarter of the goal once.
local function milestone(world, coins, crops)
    local quarter = math.floor(progress(coins, crops) * 4)
    if quarter > read(world, K_MILESTONE) and quarter < 4 then
        world.set_world_text(K_MILESTONE, tostring(quarter))
        world.broadcast("The Bridge Fund is " .. (quarter * 25) .. "% full. Give at the crate by Willow Creek.", nil, "#FACC15")
    end
end

-- World text written here is only seen by later hooks, so the new totals are carried in locals.
local function give(player, world, button)
    if built(world) then return nil end
    local coins, crops = read(world, K_COINS), read(world, K_CROPS)
    local mine, paid, gave = nil, 0, 0
    local step = tonumber(string.match(button, "^coins:(%d+)$"))
    if step ~= nil then
        local room = GOAL_COINS - coins
        local amount = math.min(step, room)
        if amount <= 0 or world.item_count(player.id, COIN_ITEM) < amount then return nil end
        world.remove_item(player.id, COIN_ITEM, amount)
        coins = coins + amount
        paid = amount
        world.set_world_text(K_COINS, tostring(coins))
        mine = credit(world, player, amount, 0)
        world.send_message(player.id, "You gave " .. amount .. " coins to the Bridge Fund.", "#FACC15")
        world.floating_text(MAP, FUND_X, FUND_Y, "-" .. amount, "info", "#FACC15")
    elseif button == "crops" then
        local room = GOAL_CROPS - crops
        local given = 0
        for _, g in ipairs((crops_carried(world, player.id))) do
            if room <= 0 then break end
            local amount = math.min(g.amount, room)
            world.remove_item(player.id, g.item.id, amount)
            room = room - amount
            given = given + amount
        end
        if given == 0 then return nil end
        crops = crops + given
        gave = given
        world.set_world_text(K_CROPS, tostring(crops))
        mine = credit(world, player, 0, given)
        world.send_message(player.id, "You gave " .. given .. " crops to the Bridge Fund.", "#A3E635")
        world.floating_text(MAP, FUND_X, FUND_Y, "+" .. given .. " crops", "info", "#A3E635")
    else
        return nil
    end
    local done = coins >= GOAL_COINS and crops >= GOAL_CROPS
    if done then finish(world, player, mine) else milestone(world, coins, crops) end
    return { coins = coins, crops = crops, built = done, mine = mine, paid = paid, gave = gave }
end

register.object_use{ kinds = { FUND_KIND }, use = function(player, obj, world) open_fund(player, world) end }

register.event_command("bridge_fund", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, WINDOW)
    else
        open_fund(player, world, give(player, world, button))
    end
end)

-- Puts the crate by the creek once per server run. A bridge built before the flag existed gets its flag here.
register.tick{ every = 20, run = function(world)
    if world.get_state("bridge_fund") == nil then
        local found = false
        for _, o in ipairs(world.objects_near(MAP, FUND_X, FUND_Y, 0)) do
            if o.kind == FUND_KIND then found = true end
        end
        if not found then world.place_object(FUND_KIND, MAP, FUND_X, FUND_Y) end
        world.set_state("bridge_fund", { checked = "yes" })
    end
    if built(world) and world.flag(FLAG) == false then world.set_flag(FLAG) end
end }
