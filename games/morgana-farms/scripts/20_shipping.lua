-- Morgana Farms: the shipping bin.
-- Put sellable goods in the bin on Homestead Row; they are paid for at the next dawn, at full price, in coins.
-- Protects tools, seeds, deeds, kits, placeables, furniture, hay, and young animals from accidental shipping.
-- Players can "Take Back All" before dawn to undo shipments cleanly.

local BIN_KIND = "shipping_bin"
local BIN_MAP, BIN_X, BIN_Y = 2, 10, 18
local COIN_ITEM = 2
local PAYOUT_PERMILLE = 250            -- 06:00, in-game dawn
local WINDOW = "shipping_bin"
local DUE = "ship:due:"                -- ship:due:<character id> = "coins|Parsnip x5, Potato x2"
local ITEMS = "ship:items:"            -- ship:items:<character id> = "40:5,41:2"
local CATS = "ship:cats:"              -- ship:cats:<character id> = "Crops=100,Ranch=40,..."
local LEDGER = "ship:ledger:"          -- ship:ledger:<character id> = "day|total|Crops=100,...|listed"
local LEDGER_WINDOW = "morning_ledger"
local LAST_DAY = "ship:paid_day"       -- the last in-game day the bin paid out

-- Items that should NEVER be swept up by "Ship everything" (or shipped at all)
local PROTECTED = {
    [1] = true, [2] = true, [10] = true, [11] = true, [66] = true, [67] = true, [135] = true, [143] = true,
    [144] = true, [145] = true, [146] = true, [147] = true, [156] = true,
    [60] = true, [61] = true, [62] = true, [63] = true, [64] = true, [65] = true,
    [79] = true, [80] = true, [81] = true, [82] = true, [83] = true, [84] = true, [85] = true,
    [90] = true, [91] = true, [92] = true,
    [113] = true, [114] = true, [115] = true, [116] = true, [117] = true, [118] = true,
    [119] = true, [120] = true, [121] = true, [122] = true, [123] = true, [124] = true,
    [125] = true, [126] = true, [128] = true, [136] = true, [142] = true,
}
for id = 20, 31 do PROTECTED[id] = true end -- seeds

local function category_for(item_id)
    if (item_id >= 40 and item_id <= 51) or (item_id >= 148 and item_id <= 155) then return "Crops" end
    if item_id >= 68 and item_id <= 78 then return "Forage & Fish" end
    if (item_id >= 86 and item_id <= 112) then return "Ranch & Artisan" end
    if (item_id >= 127 and item_id <= 141) then return "Kitchen & Mine" end
    return "Other"
end

local function parse_cats(raw)
    local m = {}
    if not raw or raw == "" then return m end
    for k, v in string.gmatch(raw, "([^,=]+)=(%d+)") do
        m[k] = tonumber(v) or 0
    end
    return m
end

local function encode_cats(m)
    local keys = { "Crops", "Forage & Fish", "Ranch & Artisan", "Kitchen & Mine", "Other" }
    local parts = {}
    for _, k in ipairs(keys) do
        if m[k] and m[k] > 0 then parts[#parts + 1] = k .. "=" .. m[k] end
    end
    return table.concat(parts, ",")
end

local function is_shippable(item)
    if item == nil or item.price <= 0 or PROTECTED[item.id] then return false end
    return item.type == "MATERIAL" or item.type == "CONSUMABLE"
end

local function owed(world, char_id)
    local text = world.get_world_text(DUE .. char_id)
    if text == nil or text == "" then return 0, "" end
    local coins, goods = string.match(text, "^(%d+)|(.*)$")
    return tonumber(coins) or 0, goods or ""
end

local function parse_stacks(raw)
    local map = {}
    if raw == nil or raw == "" then return map end
    for id_s, amt_s in string.gmatch(raw, "(%d+):(%d+)") do
        local id, amt = tonumber(id_s), tonumber(amt_s)
        if id and amt and amt > 0 then map[id] = (map[id] or 0) + amt end
    end
    return map
end

local function encode_stacks(map)
    local parts = {}
    for id, amt in pairs(map) do
        if amt > 0 then parts[#parts + 1] = id .. ":" .. amt end
    end
    table.sort(parts)
    return table.concat(parts, ",")
end

-- What the player carries that the bin takes, one entry per bag slot.
local function shippable(world, player_id)
    local out = {}
    for _, s in ipairs(world.bag(player_id)) do
        local item = world.get_item(s.item_id)
        if is_shippable(item) then
            out[#out + 1] = { slot = s.slot, item = item, amount = s.amount, value = item.price * s.amount }
        end
    end
    return out
end

local function open_bin(player, world)
    local goods = shippable(world, player.id)
    local coins, listed = owed(world, player.id)
    local stacks = parse_stacks(world.get_world_text(ITEMS .. player.id))
    local has_undo = next(stacks) ~= nil
    local lines = {
        "Goods put in the bin are paid for at dawn (06:00), at full price.",
        "Tools, seeds, deeds, furniture, animals, and hay are protected.",
    }
    if coins > 0 then
        lines[#lines + 1] = "Waiting for dawn: " .. listed .. " (" .. coins .. " coins)."
    end
    local rows = {}
    for _, g in ipairs(goods) do
        rows[#rows + 1] = { label = g.item.name .. " x" .. g.amount, value = g.value .. " coins", action = "slot:" .. g.slot }
    end
    if #rows == 0 then lines[#lines + 1] = "You carry no sellable crops, forage, fish, ranch, cooked, or mine goods." end
    local buttons = {
        { id = "all", label = "Ship everything", enabled = #rows > 0 },
    }
    if has_undo then
        buttons[#buttons + 1] = { id = "undo", label = "Take Back All" }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, {
        name = WINDOW, title = "Shipping Bin", lines = lines, rows = rows, hook = "shipping_bin",
        buttons = buttons,
    })
end

-- Moves the given entries into the bin: takes the items now, adds their value to what is owed at dawn.
local function ship(player, world, entries)
    if #entries == 0 then return end
    local coins, listed = owed(world, player.id)
    local stacks = parse_stacks(world.get_world_text(ITEMS .. player.id))
    local cats = parse_cats(world.get_world_text(CATS .. player.id))
    local added = 0
    for _, g in ipairs(entries) do
        local have = world.item_count(player.id, g.item.id)
        local take = math.min(g.amount, have)
        if take > 0 then
            world.remove_item(player.id, g.item.id, take)
            stacks[g.item.id] = (stacks[g.item.id] or 0) + take
            local val = g.item.price * take
            added = added + val
            local cat = category_for(g.item.id)
            cats[cat] = (cats[cat] or 0) + val
            local part = g.item.name .. " x" .. take
            listed = listed == "" and part or (listed .. ", " .. part)
        end
    end
    if added <= 0 then return end
    if #listed > 1800 then listed = string.sub(listed, 1, 1800) .. "..." end
    world.set_world_text(DUE .. player.id, (coins + added) .. "|" .. listed)
    world.set_world_text(ITEMS .. player.id, encode_stacks(stacks))
    world.set_world_text(CATS .. player.id, encode_cats(cats))
    world.send_message(player.id, "Shipped for " .. added .. " coins, paid at dawn (reopen bin to Take Back).", "#FACC15")
    world.floating_text(BIN_MAP, BIN_X, BIN_Y, "+" .. added, "info", "#FACC15")
end

local function open_morning_ledger(player, world)
    local raw = world.get_world_text(LEDGER .. player.id)
    if not raw or raw == "" then
        world.open_window(player.id, {
            name = LEDGER_WINDOW,
            title = "Morning Farm Ledger",
            lines = { "No shipping payouts yet! Put crops, fish, forage, or artisan goods in the Shipping Bin on Homestead Row." },
            rows = {},
            hook = LEDGER_WINDOW,
            buttons = { { id = "close", label = "Close" } },
        })
        return
    end
    local p1 = string.find(raw, "|", 1, true)
    local p2 = p1 and string.find(raw, "|", p1 + 1, true) or nil
    local p3 = p2 and string.find(raw, "|", p2 + 1, true) or nil
    local day_s = p1 and string.sub(raw, 1, p1 - 1) or "?"
    local total_s = (p1 and p2) and string.sub(raw, p1 + 1, p2 - 1) or "0"
    local cats_s = (p2 and p3) and string.sub(raw, p2 + 1, p3 - 1) or ""
    local listed = p3 and string.sub(raw, p3 + 1) or ""
    local cats = parse_cats(cats_s)
    local rows = {}
    for _, k in ipairs({ "Crops", "Forage & Fish", "Ranch & Artisan", "Kitchen & Mine", "Other" }) do
        if cats[k] and cats[k] > 0 then
            rows[#rows + 1] = { label = k, value = cats[k] .. " coins" }
        end
    end
    local w = world.weather(BIN_MAP)
    local wlabel = (w and w.type == "RAIN") and "Rainy (free crop watering!)" or ((w and w.type == "FOG") and "Misty" or "Sunny & clear")
    local lines = {
        "Day " .. (day_s or "?") .. " Overnight Earnings: " .. (total_s or "0") .. " Coins",
        "Today's Weather: " .. wlabel,
        "Items: " .. (listed or ""),
    }
    world.open_window(player.id, {
        name = LEDGER_WINDOW,
        title = "Morning Farm Ledger",
        lines = lines,
        rows = rows,
        hook = LEDGER_WINDOW,
        buttons = { { id = "close", label = "Good Morning!" } },
    })
end

shared = shared or {}
shared.open_morning_ledger = open_morning_ledger

register.command("ledger", "View your last Morning Farm Ledger shipping receipt", 0, function(player, args, world)
    open_morning_ledger(player, world)
    return true
end)

register.event_command(LEDGER_WINDOW, function(player, event_id, params, world)
    world.close_window(player.id, LEDGER_WINDOW)
end)

register.object_use{ kinds = { BIN_KIND }, use = function(player, obj, world) open_bin(player, world) end }

register.event_command("shipping_bin", function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, WINDOW)
        return
    end
    if button == "undo" then
        local stacks = parse_stacks(world.get_world_text(ITEMS .. player.id))
        local returned = 0
        for id, amt in pairs(stacks) do
            world.give_item(player.id, id, amt)
            returned = returned + amt
        end
        world.set_world_text(ITEMS .. player.id, nil)
        world.set_world_text(DUE .. player.id, nil)
        world.set_world_text(CATS .. player.id, nil)
        if returned > 0 then
            world.send_message(player.id, "Took back " .. returned .. " item(s) from the shipping bin.", "#4ADE80")
        end
        world.close_window(player.id, WINDOW)
        return
    end
    local goods = shippable(world, player.id)
    if button == "all" then
        ship(player, world, goods)
    else
        local slot = tonumber(string.match(button, "^slot:(%d+)$"))
        for _, g in ipairs(goods) do
            if g.slot == slot then ship(player, world, { g }) end
        end
    end
    world.close_window(player.id, WINDOW)
end)

-- Pays everything owed, once per in-game day, at or after dawn.
local function pay_out(world)
    local clock = world.clock
    if clock == nil or clock.time_of_day < PAYOUT_PERMILLE then return end
    if world.get_world_text(LAST_DAY) == tostring(clock.day) then return end
    for _, key in ipairs(world.world_text_keys(DUE)) do
        local char_id = string.sub(key, #DUE + 1)
        local coins, listed = owed(world, char_id)
        if coins > 0 then
            local cats_raw = world.get_world_text(CATS .. char_id) or ""
            world.set_world_text(LEDGER .. char_id, clock.day .. "|" .. coins .. "|" .. cats_raw .. "|" .. listed)
            local pl = world.get_player(char_id)
            if pl ~= nil then
                world.give_item(char_id, COIN_ITEM, coins)
                world.play_sound(char_id, "coin")
                world.send_message(char_id, "The shipping bin paid " .. coins .. " coins for " .. listed .. ". (/ledger)", "#FACC15")
                open_morning_ledger(pl, world)
            else
                world.send_mail(char_id, "Thistledown Shipping", "Shipping receipt",
                    "Paid at dawn for: " .. listed .. ".", COIN_ITEM, coins)
            end
        end
        world.set_world_text(key, nil)
        world.set_world_text(ITEMS .. char_id, nil)
        world.set_world_text(CATS .. char_id, nil)
    end
    world.set_world_text(LAST_DAY, tostring(clock.day))
end

-- Puts the bin on Homestead Row if it is not there (checked once per server run), then pays out at dawn.
register.tick{ every = 100, run = function(world)
    if world.get_state("shipping_bin") == nil then
        local found = false
        for _, o in ipairs(world.objects_near(BIN_MAP, BIN_X, BIN_Y, 0)) do
            if o.kind == BIN_KIND then found = true end
        end
        if not found then world.place_object(BIN_KIND, BIN_MAP, BIN_X, BIN_Y) end
        world.set_state("shipping_bin", { checked = "yes" })
    end
    pay_out(world)
end }
