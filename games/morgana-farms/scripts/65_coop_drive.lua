-- Morgana Farms: Daily Valley Co-op Harvest Drive (/coop).
-- A shared, deterministic daily community goal where every contributor earns
-- 120% coin value + 15 XP per item, and finishing together rewards everyone!

local WINDOW = "valley_coop_drive"
local COIN_ITEM = 2
local COMPOST_ITEM = 128
local BONUS_COINS = 150
local BONUS_COMPOST = 2
local BONUS_FRIENDSHIP = 30
local XP_PER_ITEM = 15

local COUNT_PREFIX = "coop:count:"
local DONE_PREFIX = "coop:done:"
local BY_PREFIX = "coop:by:"

local DRIVES = {
    Spring = {
        { title = "Spring Picnic Basket", flavor = "Pack fresh greens, berries, and eggs for Thistledown's meadow picnic.", goal = 12, items = { 40, 41, 43, 68, 86 } },
        { title = "Blossom Kitchen Pantry", flavor = "Restock Hazel's bakery cellar for the warm Spring weeks ahead.", goal = 10, items = { 40, 42, 43, 69, 86 } },
        { title = "Meadow Seed Exchange", flavor = "Share early harvests so every newcomer's pantry stays full.", goal = 14, items = { 40, 41, 68, 70, 86 } },
    },
    Summer = {
        { title = "Midsummer Grill", flavor = "Fresh veggies, chilled milk, and creek trout for the town bonfire.", goal = 12, items = { 44, 45, 47, 76, 88 } },
        { title = "Sunberry Jam Drive", flavor = "Help the valley jar sweet Summer berries and golden melons.", goal = 10, items = { 44, 45, 46, 88 } },
        { title = "Creekside Supper", flavor = "Fill the long tables on Millbrook Green before dusk.", goal = 14, items = { 44, 47, 75, 76, 88 } },
    },
    Fall = {
        { title = "Autumn Harvest Feast", flavor = "Gather hearty roots, pumpkins, and aged cheese for the Square.", goal = 12, items = { 48, 49, 50, 51, 94 } },
        { title = "Lantern Night Provisions", flavor = "Pumpkins and cranberries make the whole valley glow.", goal = 10, items = { 47, 48, 49, 50, 94 } },
        { title = "Orchard Preserve Drive", flavor = "Stock the inn cellar before the first frost settles in.", goal = 14, items = { 47, 49, 50, 51, 94 } },
    },
    Winter = {
        { title = "Hearth Warming Drive", flavor = "Timber, dairy, and river fish keep every cottage cozy through Winter.", goal = 12, items = { 72, 74, 75, 86, 88 } },
        { title = "Frostside Broth Pot", flavor = "Share fresh catches, eggs, and timber for the chapel supper.", goal = 10, items = { 72, 75, 76, 86, 137 } },
        { title = "Lantern & Ore Drive", flavor = "Help Bram and Hazel keep the village workshop bright and warm.", goal = 14, items = { 72, 74, 86, 88, 137 } },
    },
}

local function split(text, sep)
    local out = {}
    if text == nil or text == "" then return out end
    local pos = 1
    while true do
        local at = string.find(text, sep, pos, true)
        if at == nil then
            out[#out + 1] = string.sub(text, pos)
            return out
        end
        out[#out + 1] = string.sub(text, pos, at - 1)
        pos = at + #sep
    end
end

local function today(world)
    local c = world.clock
    return (c and c.day) or 1, (c and c.season) or "Spring"
end

local function drive_for(day, season)
    local pool = DRIVES[season] or DRIVES.Spring
    return pool[(day % #pool) + 1]
end

local function read_num(world, key)
    return tonumber(world.get_world_text(key) or "0") or 0
end

local function bar(count, goal)
    local frac = (goal > 0) and math.min(1, count / goal) or 0
    local filled = math.floor(frac * 20 + 0.5)
    return string.rep("#", filled) .. string.rep("-", 20 - filled), math.floor(frac * 100)
end

local function accepted_set(drive)
    local set = {}
    for _, id in ipairs(drive.items) do set[id] = true end
    return set
end

local function contributors_for(world, day, fresh_player, fresh_qty)
    local list = {}
    local seen = {}
    local prefix = BY_PREFIX .. day .. ":"
    for _, key in ipairs(world.world_text_keys(prefix)) do
        local cid = string.sub(key, #prefix + 1)
        local parts = split(world.get_world_text(key) or "", "|")
        local qty = tonumber(parts[1] or "0") or 0
        local name = parts[2] or "Neighbour"
        if fresh_player and cid == fresh_player.id then
            qty = fresh_qty
            name = fresh_player.name
            seen[cid] = true
        end
        if qty > 0 then list[#list + 1] = { id = cid, name = name, qty = qty } end
    end
    if fresh_player and not seen[fresh_player.id] and fresh_qty > 0 then
        list[#list + 1] = { id = fresh_player.id, name = fresh_player.name, qty = fresh_qty }
    end
    table.sort(list, function(a, b)
        if a.qty ~= b.qty then return a.qty > b.qty end
        return a.name < b.name
    end)
    return list
end

local function coop_status(world)
    local day, season = today(world)
    local d = drive_for(day, season)
    local count = read_num(world, COUNT_PREFIX .. day)
    local done = (world.get_world_text(DONE_PREFIX .. day) == "yes") or (count >= d.goal)
    return { title = d.title, count = count, goal = d.goal, done = done, day = day, season = season }
end

local function open_coop_drive(player, world, fresh)
    local day, season = today(world)
    local d = drive_for(day, season)
    local count = (fresh and fresh.count) or read_num(world, COUNT_PREFIX .. day)
    local done = (fresh and fresh.done) or (world.get_world_text(DONE_PREFIX .. day) == "yes") or (count >= d.goal)
    local btext, pct = bar(count, d.goal)

    local accepted_names = {}
    for _, id in ipairs(d.items) do
        local it = world.get_item(id)
        if it then accepted_names[#accepted_names + 1] = it.name end
    end

    local lines = {
        d.flavor,
        "[" .. btext .. "] " .. pct .. "% (" .. math.min(count, d.goal) .. "/" .. d.goal .. ")" .. (done and " - COMPLETE!" or ""),
        "Accepts: " .. table.concat(accepted_names, ", "),
        "Pays 120% coins + " .. XP_PER_ITEM .. " XP/item. Goal bonus: +" .. BONUS_COINS .. "c, +" .. BONUS_COMPOST .. " Rich Compost & +30 villager friendship!",
    }

    local contribs = contributors_for(world, day, fresh and fresh.player or nil, fresh and fresh.my_qty or 0)
    if #contribs > 0 then
        local cnames = {}
        for i = 1, math.min(5, #contribs) do
            cnames[#cnames + 1] = contribs[i].name .. " (" .. contribs[i].qty .. ")"
        end
        lines[#lines + 1] = "Contributors: " .. table.concat(cnames, ", ")
    end

    local rows = {}
    if not done then
        local acc = accepted_set(d)
        local remaining = math.max(0, d.goal - count)
        for _, s in ipairs(world.bag(player.id)) do
            if acc[s.item_id] and s.amount > 0 then
                local it = world.get_item(s.item_id)
                local take = math.min(s.amount, remaining)
                if it and take > 0 then
                    local pay = math.floor((it.price or 0) * 120 / 100) * take
                    rows[#rows + 1] = {
                        label = "[Contribute] " .. it.name .. " x" .. take,
                        value = "+" .. pay .. "c, +" .. (XP_PER_ITEM * take) .. " XP",
                        action = "give:" .. s.item_id,
                    }
                end
            end
        end
        if #rows == 0 then
            lines[#lines + 1] = "Bring any accepted item from your bag to help today's drive!"
        end
    else
        lines[#lines + 1] = "The whole valley hit today's goal! Check back tomorrow for a fresh drive."
    end

    world.open_window(player.id, {
        name = WINDOW,
        title = "Valley Co-op Drive: " .. d.title,
        lines = lines,
        rows = rows,
        hook = WINDOW,
        buttons = { { id = "close", label = "Close" } },
    })
end

local function reward_all_contributors(world, day, drive, finisher, finisher_qty)
    local contribs = contributors_for(world, day, finisher, finisher_qty)
    for _, c in ipairs(contribs) do
        for npc_id = 1, 5 do
            world.add_friendship(c.id, npc_id, BONUS_FRIENDSHIP)
        end
        if world.get_player(c.id) ~= nil then
            world.give_item(c.id, COIN_ITEM, BONUS_COINS)
            world.give_item(c.id, COMPOST_ITEM, BONUS_COMPOST)
            world.play_sound(c.id, "level_up")
            world.send_message(
                c.id,
                "Co-op Drive Bonus (" .. drive.title .. "): +" .. BONUS_COINS .. "c, +" .. BONUS_COMPOST .. " Rich Compost & +" .. BONUS_FRIENDSHIP .. " villager friendship!",
                "#FACC15"
            )
        else
            world.send_mail(
                c.id,
                "Thistledown Co-op",
                "Co-op Drive Complete!",
                "Thanks for pitching in " .. c.qty .. " item(s) for " .. drive.title .. "! Enjoy your bonus coins and compost.",
                COIN_ITEM,
                BONUS_COINS
            )
            world.send_mail(
                c.id,
                "Thistledown Co-op",
                "Compost Bonus",
                "A gift from The Old Mill for completing " .. drive.title .. " with the valley!",
                COMPOST_ITEM,
                BONUS_COMPOST
            )
        end
    end
end

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, WINDOW)
        return
    end
    local item_id = tonumber(string.match(b, "^give:(%d+)$"))
    if not item_id then
        world.close_window(player.id, WINDOW)
        return
    end
    local day, season = today(world)
    local d = drive_for(day, season)
    if world.get_world_text(DONE_PREFIX .. day) == "yes" then
        world.send_message(player.id, "Today's Co-op Drive is already complete!", "#FACC15")
        open_coop_drive(player, world)
        return
    end
    if not accepted_set(d)[item_id] then
        world.send_message(player.id, "That item isn't part of today's drive.", "#F87171")
        world.close_window(player.id, WINDOW)
        return
    end
    local count = read_num(world, COUNT_PREFIX .. day)
    local room = math.max(0, d.goal - count)
    local have = world.item_count(player.id, item_id)
    local take = math.min(have, room)
    if take <= 0 then
        world.close_window(player.id, WINDOW)
        return
    end
    local it = world.get_item(item_id)
    local pay = math.floor(((it and it.price) or 10) * 120 / 100) * take
    world.remove_item(player.id, item_id, take)
    world.give_item(player.id, COIN_ITEM, pay)
    world.award_xp(player.id, XP_PER_ITEM * take)
    world.play_sound(player.id, "coin")

    local new_count = count + take
    world.set_world_text(COUNT_PREFIX .. day, tostring(new_count))

    local by_key = BY_PREFIX .. day .. ":" .. player.id
    local prev_parts = split(world.get_world_text(by_key) or "", "|")
    local my_qty = (tonumber(prev_parts[1] or "0") or 0) + take
    world.set_world_text(by_key, my_qty .. "|" .. player.name)

    world.send_message(
        player.id,
        "Contributed " .. take .. "x " .. ((it and it.name) or "goods") .. " to " .. d.title .. "! (+" .. pay .. "c, +" .. (XP_PER_ITEM * take) .. " XP)",
        "#86EFAC"
    )

    local done = (new_count >= d.goal)
    if done then
        world.set_world_text(DONE_PREFIX .. day, "yes")
        world.broadcast("Valley Co-op Drive COMPLETE (" .. d.title .. ")! Bonus rewards sent to every contributor!", nil, "#FACC15")
        world.set_world_text("news:" .. day .. ":coop", "VALLEY CO-OP SUCCESS! Farmers finished " .. d.title .. " together and earned harvest bonuses.")
        reward_all_contributors(world, day, d, player, my_qty)
    end
    world.close_window(player.id, WINDOW)
end)

register.command("coop", "Open the daily Valley Co-op Harvest Drive", 0, function(player, args, world)
    open_coop_drive(player, world)
    return true
end)

register.tick{
    every = 200,
    run = function(world)
        local day = today(world)
        for _, prefix in ipairs({ COUNT_PREFIX, DONE_PREFIX, BY_PREFIX }) do
            for _, key in ipairs(world.world_text_keys(prefix)) do
                local d = tonumber(string.match(key, "^" .. prefix .. "(%d+)"))
                if d ~= nil and d < day - 2 then world.set_world_text(key, nil) end
            end
        end
    end,
}

shared = shared or {}
shared.open_coop_drive = open_coop_drive
shared.coop_status = coop_status
