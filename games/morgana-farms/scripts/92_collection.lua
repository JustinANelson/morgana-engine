-- Morgana Farms: Valley Collection Almanac (/collection) with cozy discovery milestones.

local WINDOW = "valley_collection"
local COLL_PREFIX = "coll:"
local MS_PREFIX = "coll_ms:"

local CATEGORIES = {
    {
        name = "Crops",
        items = { 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51 },
    },
    {
        name = "Forage & Fish",
        items = { 68, 69, 75, 76 },
    },
    {
        name = "Ranch & Artisan",
        items = { 86, 88, 94, 103 },
    },
    {
        name = "Kitchen & Mine",
        items = { 129, 130, 137, 140 },
    },
}

local TRACKED = {}
local STAR_TO_BASE = {
    [148] = 40, [149] = 40,
    [150] = 43, [151] = 43,
    [152] = 46, [153] = 46,
    [154] = 48, [155] = 48,
}
local TOTAL_ITEMS = 0
for _, cat in ipairs(CATEGORIES) do
    for _, id in ipairs(cat.items) do
        TRACKED[id] = true
        TOTAL_ITEMS = TOTAL_ITEMS + 1
    end
end

local MILESTONES = {
    {
        count = 5,
        key = "5",
        label = "5 Found: 300c + 3 Rich Compost",
        coins = 300,
        item_id = 128,
        item_qty = 3,
        item_name = "Rich Compost",
    },
    {
        count = 12,
        key = "12",
        label = "12 Found: 750c + Quality Sprinkler",
        coins = 750,
        item_id = 136,
        item_qty = 1,
        item_name = "Quality Sprinkler",
    },
    {
        count = 20,
        key = "20",
        label = "20 Found: 2,000c + Festival Trophy",
        coins = 2000,
        item_id = 142,
        item_qty = 1,
        item_name = "Festival Trophy",
    },
}

local function parse_set(raw)
    local set = {}
    if not raw or raw == "" then return set end
    for token in string.gmatch(raw, "[^,]+") do
        set[token] = true
    end
    return set
end

local function serialize_id_set(set)
    local ids = {}
    for k, v in pairs(set) do
        if v then ids[#ids + 1] = tonumber(k) or 0 end
    end
    table.sort(ids)
    local out = {}
    for i = 1, #ids do out[i] = tostring(ids[i]) end
    return table.concat(out, ",")
end

local function serialize_key_set(set)
    local keys = {}
    for k, v in pairs(set) do
        if v then keys[#keys + 1] = tostring(k) end
    end
    table.sort(keys)
    return table.concat(keys, ",")
end

local function count_set(set)
    local n = 0
    for _, v in pairs(set) do
        if v then n = n + 1 end
    end
    return n
end

local function load_found(player_id, world)
    return parse_set(world.get_world_text(COLL_PREFIX .. player_id))
end

local function load_claimed(player_id, world)
    return parse_set(world.get_world_text(MS_PREFIX .. player_id))
end

local function scan_player(player, world)
    local found = load_found(player.id, world)
    local before = count_set(found)
    local newly = {}
    for _, slot in ipairs(world.bag(player.id)) do
        local id = STAR_TO_BASE[slot.item_id] or slot.item_id
        local key = tostring(id)
        if TRACKED[id] and not found[key] then
            found[key] = true
            local item = world.get_item(id)
            local name = (item and item.name) or ("Item #" .. id)
            newly[#newly + 1] = name
        end
    end
    local after = count_set(found)
    if after > before then
        world.set_world_text(COLL_PREFIX .. player.id, serialize_id_set(found))
        world.play_sound(player.id, "ui_confirm")
        world.floating_text(player.map_id, player.x, player.y, "New Discovery!", "info", "#FDE047")
        world.send_message(
            player.id,
            "Valley Collection (" .. after .. "/" .. TOTAL_ITEMS .. "): discovered " .. table.concat(newly, ", ") .. "!",
            "#FDE047"
        )
    end
    world.set_variable(player.id, "collection_count", after)
    return found, after
end

local function open_collection(player, world)
    local found, total = scan_player(player, world)
    local claimed = load_claimed(player.id, world)
    local lines = {
        "Discovered: " .. total .. " / " .. TOTAL_ITEMS .. " iconic valley items",
        "Carry newly grown, foraged, crafted, or cooked items in your bag to log them.",
    }
    for _, cat in ipairs(CATEGORIES) do
        local have, names = 0, {}
        for _, id in ipairs(cat.items) do
            if found[tostring(id)] then
                have = have + 1
                local item = world.get_item(id)
                names[#names + 1] = (item and item.name) or ("#" .. id)
            else
                names[#names + 1] = "???"
            end
        end
        lines[#lines + 1] = ""
        lines[#lines + 1] = cat.name .. " (" .. have .. "/" .. #cat.items .. "): " .. table.concat(names, ", ")
    end

    local buttons = {}
    for _, ms in ipairs(MILESTONES) do
        if not claimed[ms.key] then
            if total >= ms.count then
                buttons[#buttons + 1] = { id = "claim_" .. ms.key, label = "Claim: " .. ms.label }
            end
        end
    end
    lines[#lines + 1] = ""
    local ms_status = {}
    for _, ms in ipairs(MILESTONES) do
        local tag = claimed[ms.key] and "[Claimed]" or (total >= ms.count and "[Ready!]" or ("[" .. total .. "/" .. ms.count .. "]"))
        ms_status[#ms_status + 1] = ms.label .. " " .. tag
    end
    lines[#lines + 1] = "Milestones: " .. table.concat(ms_status, "  |  ")
    buttons[#buttons + 1] = { id = "close", label = "Close" }

    world.open_window(player.id, {
        name = WINDOW,
        title = "Valley Collection",
        lines = lines,
        rows = {},
        hook = WINDOW,
        buttons = buttons,
    })
end

local function collection_summary(player_id, world)
    local found = load_found(player_id, world)
    local claimed = load_claimed(player_id, world)
    local count = count_set(found)
    local next_goal = nil
    for _, ms in ipairs(MILESTONES) do
        if not claimed[ms.key] then
            if count >= ms.count then
                next_goal = "Claim your " .. ms.count .. "-item Collection reward in /collection!"
            else
                next_goal = "Discover " .. (ms.count - count) .. " more valley items for " .. ms.item_name .. " (" .. count .. "/" .. ms.count .. ")"
            end
            break
        end
    end
    if not next_goal then
        next_goal = "Collection milestones complete! (" .. count .. "/" .. TOTAL_ITEMS .. " found)"
    end
    return count, TOTAL_ITEMS, next_goal
end

shared = shared or {}
shared.open_collection = open_collection
shared.collection_summary = collection_summary

register.command("collection", "Open your Valley Collection almanac", 0, function(player, args, world)
    open_collection(player, world)
    return true
end)

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, WINDOW)
        return
    end
    for _, ms in ipairs(MILESTONES) do
        if b == "claim_" .. ms.key then
            local _, total = scan_player(player, world)
            local claimed = load_claimed(player.id, world)
            if claimed[ms.key] then
                world.send_message(player.id, "You already claimed that milestone reward.", "#FCA5A5")
            elseif total < ms.count then
                world.send_message(player.id, "Discover " .. (ms.count - total) .. " more items first.", "#FCA5A5")
            else
                claimed[ms.key] = true
                world.set_world_text(MS_PREFIX .. player.id, serialize_key_set(claimed))
                world.give_item(player.id, 2, ms.coins)
                world.give_item(player.id, ms.item_id, ms.item_qty)
                world.play_sound(player.id, "level_up")
                world.floating_text(player.map_id, player.x, player.y, "Milestone Reward!", "info", "#86EFAC")
                world.send_message(
                    player.id,
                    "Collection Milestone (" .. ms.count .. "): received " .. ms.coins .. " coins and " .. ms.item_qty .. "x " .. ms.item_name .. "!",
                    "#86EFAC"
                )
            end
            open_collection(player, world)
            return
        end
    end
    world.close_window(player.id, WINDOW)
end)

register.tick{
    every = 60,
    run = function(world)
        for _, p in ipairs(world.players()) do
            scan_player(p, world)
        end
    end,
}
