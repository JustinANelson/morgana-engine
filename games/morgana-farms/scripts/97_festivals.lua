-- Morgana Farms: F8 - Seasonal Festivals on Millbrook Green.

local FEST_MAP, FEST_X, FEST_Y = 4, 24, 22
local BOOTH_KIND = "festival_booth"
local WINDOW = "festival_booth"
local COIN_ITEM = 2
local TROPHY_ITEM = 142
local FEST_DAY = 14
local DONE_PREFIX = "fest:done:"
local NEWS_PREFIX = "news:"

local FESTIVALS = {
    Spring = { name = "Blossom Fair",   entry_item = 43, qty = 2, bonus_items = { 150, 151 }, note = "Bring 2 Strawberries (Silver/Gold earns +250c bonus!)." },
    Summer = { name = "Fishing Derby",  entry_item = 76, qty = 1, bonus_items = {},           note = "Bring 1 Speckled Trout to enter." },
    Fall   = { name = "Harvest Fair",   entry_item = 48, qty = 1, bonus_items = { 154, 155 }, note = "Bring 1 Pumpkin (Silver/Gold earns +250c bonus!)." },
    Winter = { name = "Hearth Feast",   entry_item = 94, qty = 1, bonus_items = {},           note = "Bring 1 Cheese to enter." },
}

local POTLUCK_PREFIX = "fest:potluck:"
local POTLUCK_USER_PREFIX = "fest:potluck_u:"
local POTLUCK_DONE_PREFIX = "fest:potluck_done:"
local POTLUCK_ITEMS = { 40, 41, 43, 44, 46, 48, 68, 69, 76, 86, 88, 94, 129, 130, 133, 134, 148, 149, 150, 151, 152, 153, 154, 155 }

local function count_potluck_item(player_id, world)
    for _, id in ipairs(POTLUCK_ITEMS) do
        if world.item_count(player_id, id) > 0 then
            return id
        end
    end
    return nil
end

local function has_entry_item(player_id, f, world)
    for _, bid in ipairs(f.bonus_items) do
        if world.item_count(player_id, bid) >= f.qty then
            return bid, true
        end
    end
    if world.item_count(player_id, f.entry_item) >= f.qty then
        return f.entry_item, false
    end
    return nil, false
end

local function open_festival(player, world)
    local c = world.clock
    local season = c and c.season or "Spring"
    local dom = c and c.day_of_season or 1
    local year = c and c.year or 0
    local f = FESTIVALS[season] or FESTIVALS.Spring
    local active = (dom == FEST_DAY)
    local done_key = DONE_PREFIX .. year .. ":" .. season .. ":" .. player.id
    local already = world.get_world_text(done_key) == "yes"
    local it = world.get_item(f.entry_item)
    local entry_id, is_star = has_entry_item(player.id, f, world)
    local pkey = POTLUCK_PREFIX .. year .. ":" .. season
    local pcount = tonumber(world.get_world_text(pkey) or "0") or 0
    local pl_item = count_potluck_item(player.id, world)
    local pl_user = world.get_world_text(POTLUCK_USER_PREFIX .. year .. ":" .. season .. ":" .. player.id) == "yes"

    local lines = {
        "Millbrook Green hosts a festival on Day " .. FEST_DAY .. " of every season.",
        "This season: " .. f.name .. " - " .. f.note,
    }
    if active then
        lines[#lines + 1] = already and "You already won a prize in today's festival!" or ("TODAY IS THE " .. string.upper(f.name) .. "! " .. (is_star and "Star-quality entry ready (+250c bonus)!" or ("Bring " .. f.qty .. " " .. (it and it.name or "item") .. ".")))
        lines[#lines + 1] = "Community Potluck Cauldron: " .. pcount .. "/10 ingredients (Tiers at 3, 6 & 10 grant a valley-wide blessing!)."
    else
        lines[#lines + 1] = "Calendar: Spring 14 Blossom Fair | Summer 14 Fishing Derby | Fall 14 Harvest Fair | Winter 14 Hearth Feast."
    end
    local buttons = {}
    if active and not already then
        buttons[#buttons + 1] = { id = "enter", label = is_star and ("Enter Star " .. f.name) or ("Enter " .. f.name), enabled = entry_id ~= nil }
    end
    if active and not pl_user then
        buttons[#buttons + 1] = { id = "potluck", label = "Add to Community Potluck", enabled = pl_item ~= nil }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }

    world.open_window(player.id, {
        name = WINDOW, title = "Millbrook Festival Booth", lines = lines, rows = {}, hook = WINDOW, buttons = buttons,
    })
end

shared = shared or {}
shared.open_festival_calendar = open_festival

register.object_use{ kinds = { BOOTH_KIND }, use = function(player, obj, world) open_festival(player, world) end }

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, WINDOW)
        return
    end
    local c = world.clock
    if c == nil or c.day_of_season ~= FEST_DAY then
        world.close_window(player.id, WINDOW)
        return
    end
    local season, year = c.season, c.year
    if b == "potluck" then
        local ukey = POTLUCK_USER_PREFIX .. year .. ":" .. season .. ":" .. player.id
        if world.get_world_text(ukey) == "yes" then
            world.send_message(player.id, "You already tossed an ingredient into today's potluck!", "#FDE047")
            world.close_window(player.id, WINDOW)
            return
        end
        local pid = count_potluck_item(player.id, world)
        if not pid then
            world.send_message(player.id, "Carry a crop, forage item, fish, ranch good, or dish for the Potluck.", "#F87171")
            world.close_window(player.id, WINDOW)
            return
        end
        local it = world.get_item(pid)
        world.remove_item(player.id, pid, 1)
        world.set_world_text(ukey, "yes")
        local pkey = POTLUCK_PREFIX .. year .. ":" .. season
        local count = (tonumber(world.get_world_text(pkey) or "0") or 0) + 1
        world.set_world_text(pkey, tostring(count))
        world.play_sound(player.id, "ui_confirm")
        world.broadcast(player.name .. " added " .. (it and it.name or "a treat") .. " to the Community Potluck! (" .. count .. "/10)", nil, "#86EFAC")
        for _, tier in ipairs({ 3, 6, 10 }) do
            local dkey = POTLUCK_DONE_PREFIX .. year .. ":" .. season .. ":" .. tier
            if count >= tier and world.get_world_text(dkey) == nil then
                world.set_world_text(dkey, "yes")
                local bonus = tier == 3 and 150 or (tier == 6 and 300 or 600)
                for _, pl in ipairs(world.players()) do
                    world.give_item(pl.id, COIN_ITEM, bonus)
                    for npc_id = 1, 5 do world.add_friendship(pl.id, npc_id, 50) end
                end
                for _, o in ipairs(world.objects_on_map(2)) do
                    if o.kind == "soil" then world.water_soil(2, o.x, o.y) end
                end
                world.broadcast("Community Potluck Tier " .. tier .. " reached! Every online farmer receives " .. bonus .. "c, +50 friendship & watered fields!", nil, "#FACC15")
            end
        end
        world.close_window(player.id, WINDOW)
        return
    end
    if b ~= "enter" then
        world.close_window(player.id, WINDOW)
        return
    end
    local f = FESTIVALS[season] or FESTIVALS.Spring
    local done_key = DONE_PREFIX .. year .. ":" .. season .. ":" .. player.id
    if world.get_world_text(done_key) == "yes" then
        world.send_message(player.id, "You already entered today's festival!", "#FACC15")
        world.close_window(player.id, WINDOW)
        return
    end
    local entry_id, is_star = has_entry_item(player.id, f, world)
    if not entry_id then
        world.send_message(player.id, f.note, "#F87171")
        world.close_window(player.id, WINDOW)
        return
    end
    world.remove_item(player.id, entry_id, f.qty)
    local prize = 500 + (is_star and 250 or 0)
    world.give_item(player.id, COIN_ITEM, prize)
    world.give_item(player.id, TROPHY_ITEM, 1)
    for npc_id = 1, 5 do world.add_friendship(player.id, npc_id, 100) end
    world.set_world_text(done_key, "yes")
    world.broadcast(player.name .. " won a prize at the " .. f.name .. (is_star and " with a Star-quality entry!" or " on Millbrook Green!"), nil, "#FACC15")
    world.send_message(player.id, "Prize awarded: " .. prize .. " Coins, Festival Trophy, and +100 friendship with every villager!", "#4ADE80")
    world.close_window(player.id, WINDOW)
end)

register.tick{
    every = 100,
    run = function(world)
        if world.get_state("festival_booth") == nil then
            local found = false
            for _, o in ipairs(world.objects_near(FEST_MAP, FEST_X, FEST_Y, 0)) do
                if o.kind == BOOTH_KIND then found = true end
            end
            if not found then world.place_object(BOOTH_KIND, FEST_MAP, FEST_X, FEST_Y) end
            world.set_state("festival_booth", { placed = "yes" })
        end
        local c = world.clock
        if c and c.day_of_season == FEST_DAY then
            local nkey = NEWS_PREFIX .. c.day .. ":festival"
            if world.get_world_text(nkey) == nil then
                local f = FESTIVALS[c.season] or FESTIVALS.Spring
                world.set_world_text(nkey, "Festival Day! The " .. f.name .. " is open on Millbrook Green! " .. f.note)
                world.broadcast("Today is the " .. f.name .. " on Millbrook Green! Visit the Festival Booth to enter.", nil, "#FACC15")
            end
        end
    end,
}
