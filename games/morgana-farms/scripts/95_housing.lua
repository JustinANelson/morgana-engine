-- Morgana Farms: F7 - Farmhouses, persisted interiors, access policies, decorating, Bed Rest, Kitchen Stove, & safety.

local HOMESTEAD_MAP = 2
local COIN_ITEM = 2
local TIMBER_ITEM = 72
local HEARTWOOD_ITEM = 73
local KIT_ITEM = 113
local SHELL_PREFIX = "house:shell:"
local REST_DAY_PREFIX = "house:rest_day:"

local DOOR_WINDOW = "farmhouse_door"
local FURN_WINDOW = "furniture_piece"
local STOVE_WINDOW = "kitchen_stove"
local BRAM_WINDOW = "bram_housing"

local TIERS = {
    [1] = { name = "Starter Cabin", cap = 20, coins = 1500, timber = 20, heartwood = 0 },
    [2] = { name = "Expanded Farmhouse", cap = 40, coins = 4000, timber = 40, heartwood = 5, look = "tier2" },
    [3] = { name = "Grand Homestead", cap = 70, coins = 10000, timber = 60, heartwood = 15, look = "tier3" },
}

local FURNITURE_ITEMS = {
    furn_bed        = { item = 114, name = "Oak Bed",         line = "A sturdy oak bed with a warm quilt." },
    furn_table      = { item = 115, name = "Farmhouse Table", line = "A broad timber table for meals and letters." },
    furn_chair      = { item = 116, name = "Wooden Chair",    line = "A hand-turned wooden chair." },
    furn_rug        = { item = 117, name = "Woven Rug",       line = "A warm red-and-gold woven rug." },
    furn_lamp       = { item = 118, name = "Brass Lamp",      line = "A standing brass lamp that casts a gentle glow." },
    furn_plant      = { item = 119, name = "Potted Fern",     line = "A Whisperwood fern in a clay pot." },
    furn_bookshelf  = { item = 120, name = "Oak Bookshelf",   line = "A tall shelf lined with almanacs and field guides." },
    furn_hearth_rug = { item = 121, name = "Hearth Rug",      line = "A cool blue woven rug." },
    furn_clock      = { item = 122, name = "Wall Clock",      line = "A pendulum clock tuned to Thistledown's bells." },
    furn_vase       = { item = 123, name = "Flower Vase",     line = "A glazed stoneware vase with fresh valley blooms." },
    furn_stove      = { item = 124, name = "Kitchen Stove",   line = "A warm cast-iron stove ready for farm cooking." },
    furn_trophy     = { item = 142, name = "Festival Trophy", line = "A gleaming trophy won at a Millbrook Green festival." },
}

local COOK_RECIPES = {
    { id = "parsnip_soup",  out = 129, name = "Parsnip Soup",  inputs = { { 40, 1 }, { 69, 1 } } },
    { id = "berry_tart",    out = 130, name = "Berry Tart",    inputs = { { 68, 2 }, { 127, 1 } } },
    { id = "farm_omelette", out = 131, name = "Farm Omelette", inputs = { { 86, 1 }, { 88, 1 } } },
    { id = "grilled_trout", out = 132, name = "Grilled Trout", inputs = { { 76, 1 }, { 70, 1 } } },
    { id = "pumpkin_pie",   out = 133, name = "Pumpkin Pie",   inputs = { { 48, 1 }, { 127, 1 }, { 86, 1 } } },
    { id = "hearth_stew",   out = 134, name = "Hearth Stew",   inputs = { { 41, 1 }, { 40, 1 }, { 88, 1 } } },
}

local FURNITURE_KINDS = {}
for k, _ in pairs(FURNITURE_ITEMS) do
    FURNITURE_KINDS[#FURNITURE_KINDS + 1] = k
end

local function find_farmhouse(owner_id, world)
    local objs = world.objects_near(HOMESTEAD_MAP, 24, 18, 40)
    for _, o in ipairs(objs) do
        if o.kind == "farmhouse" and o.owner_id == owner_id then
            return o
        end
    end
    return nil
end

local function recipe_desc(r, world)
    local parts = {}
    for _, inp in ipairs(r.inputs) do
        local it = world.get_item(inp[1])
        parts[#parts + 1] = inp[2] .. " " .. (it and it.name or ("#" .. inp[1]))
    end
    return table.concat(parts, " + ")
end

local function can_cook(player_id, r, world)
    for _, inp in ipairs(r.inputs) do
        if world.item_count(player_id, inp[1]) < inp[2] then return false end
    end
    return true
end

-- Only allow placing a Farmhouse on Homestead Row, and at most one per farmer.
register.object_gate{
    kinds = { "farmhouse" },
    check = function(info, world)
        if info.map_id ~= HOMESTEAD_MAP then
            return false, "Build your farmhouse on Homestead Row."
        end
        if info.owner_id and find_farmhouse(info.owner_id, world) ~= nil then
            return false, "You already have a farmhouse on Homestead Row."
        end
        return true
    end,
}

-- Farmhouse door interaction
register.object_use{
    kinds = { "farmhouse" },
    use = function(player, obj, world)
        local owner_id = obj.owner_id or ""
        if owner_id == "" then return end
        world.set_world_text(SHELL_PREFIX .. obj.id, owner_id)
        world.ensure_home(owner_id, 1)
        local home = world.get_home(owner_id)
        local tier_num = (home and home.tier) or tonumber((obj.data and obj.data.tier) or "1") or 1
        local tinfo = TIERS[tier_num] or TIERS[1]
        local owner = world.get_player(owner_id)
        local owner_name = (owner and owner.name) or owner_id
        local access = (home and home.access) or "FRIENDS"
        local count = (home and home.object_count) or 0
        local cap = (home and home.max_objects) or tinfo.cap

        local lines = {
            owner_name .. "'s " .. tinfo.name .. " (Tier " .. tier_num .. ")",
            "Access: " .. access .. "  |  Furniture: " .. count .. "/" .. cap,
        }
        local buttons = {
            { id = "enter:" .. owner_id, label = "Enter House" },
        }
        if player.id == owner_id then
            lines[#lines + 1] = "Tip: /house invite <name> | /house access <owner|friends|public>"
            buttons[#buttons + 1] = { id = "access:OWNER_ONLY", label = "Lock (Owner Only)" }
            buttons[#buttons + 1] = { id = "access:FRIENDS", label = "Friends Only" }
            buttons[#buttons + 1] = { id = "access:PUBLIC", label = "Open to All" }
        end
        buttons[#buttons + 1] = { id = "close", label = "Close" }

        world.open_window(player.id, {
            name = DOOR_WINDOW,
            title = "Farmhouse",
            lines = lines,
            rows = {},
            hook = DOOR_WINDOW,
            buttons = buttons,
        })
    end,
}

register.event_command(DOOR_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, DOOR_WINDOW)
        return
    end
    local owner_id = string.match(button, "^enter:(.+)$")
    if owner_id then
        world.close_window(player.id, DOOR_WINDOW)
        world.play_sound(player.id, "door")
        world.enter_home(player.id, owner_id)
        return
    end
    local policy = string.match(button, "^access:(.+)$")
    if policy then
        world.set_home_access(player.id, policy)
        world.send_message(player.id, "House access set to " .. policy .. ".", "#4ADE80")
        world.close_window(player.id, DOOR_WINDOW)
    end
end)

-- Doormat exit
register.object_use{
    kinds = { "home_exit" },
    use = function(player, obj, world)
        world.play_sound(player.id, "door")
        world.leave_home(player.id)
    end,
}

-- Indoor furniture inspection, Bed Rest, Kitchen Stove cooking & owner pickup
register.object_use{
    kinds = FURNITURE_KINDS,
    use = function(player, obj, world)
        local info = FURNITURE_ITEMS[obj.kind]
        if info == nil then return end
        local owner_id = world.home_owner(obj.map_id)
        if obj.kind == "furn_stove" then
            local lines = { "Cook warm meals using crops, forage, fish, flour, and ranch goods." }
            local rows = {}
            for _, r in ipairs(COOK_RECIPES) do
                local ok = can_cook(player.id, r, world)
                rows[#rows + 1] = {
                    label = r.name .. (ok and " [Ready]" or ""),
                    value = recipe_desc(r, world),
                    action = ok and ("cook:" .. r.id) or nil,
                }
            end
            local buttons = {}
            if owner_id == player.id then
                buttons[#buttons + 1] = { id = "pickup:" .. obj.id .. ":" .. obj.kind, label = "Pick Up Stove" }
            end
            buttons[#buttons + 1] = { id = "close", label = "Close" }
            world.open_window(player.id, {
                name = STOVE_WINDOW, title = "Kitchen Stove", lines = lines, rows = rows, hook = STOVE_WINDOW, buttons = buttons,
            })
            return
        end
        if owner_id ~= player.id then
            world.send_message(player.id, info.name .. " - " .. info.line, "#E2E8F0")
            return
        end
        local buttons = {}
        if obj.kind == "furn_bed" then
            buttons[#buttons + 1] = { id = "rest", label = "Rest (Heal + XP)" }
        end
        buttons[#buttons + 1] = { id = "pickup:" .. obj.id .. ":" .. obj.kind, label = "Pick Up" }
        buttons[#buttons + 1] = { id = "close", label = "Close" }
        world.open_window(player.id, {
            name = FURN_WINDOW,
            title = info.name,
            lines = { info.line, "Pick it up to move it or store it in your bag." },
            rows = {},
            hook = FURN_WINDOW,
            buttons = buttons,
        })
    end,
}

register.event_command(STOVE_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then world.close_window(player.id, STOVE_WINDOW); return end
    local rid = string.match(button, "^cook:(.+)$")
    if rid then
        for _, r in ipairs(COOK_RECIPES) do
            if r.id == rid then
                if not can_cook(player.id, r, world) then
                    world.send_message(player.id, "You need " .. recipe_desc(r, world) .. ".", "#F87171")
                else
                    for _, inp in ipairs(r.inputs) do world.remove_item(player.id, inp[1], inp[2]) end
                    world.give_item(player.id, r.out, 1)
                    world.award_xp(player.id, 30)
                    world.play_sound(player.id, "ui_confirm")
                    world.send_message(player.id, "Cooked " .. r.name .. "! (+30 XP)", "#4ADE80")
                end
                break
            end
        end
        world.close_window(player.id, STOVE_WINDOW)
        return
    end
    local sep = string.find(button, ":", 8, true)
    if string.sub(button, 1, 7) == "pickup:" and sep then
        local obj_id = string.sub(button, 8, sep - 1)
        local kind = string.sub(button, sep + 1)
        local info = FURNITURE_ITEMS[kind]
        local obj = world.get_object(obj_id)
        if obj and info and world.home_owner(obj.map_id) == player.id then
            world.remove_object(obj_id, "picked_up")
            world.give_item(player.id, info.item, 1)
            world.send_message(player.id, "Picked up " .. info.name .. ".", "#4ADE80")
        end
        world.close_window(player.id, STOVE_WINDOW)
    end
end)

register.event_command(FURN_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, FURN_WINDOW)
        return
    end
    if button == "rest" then
        local day = world.clock and world.clock.day or 1
        local rkey = REST_DAY_PREFIX .. player.id
        if world.get_world_text(rkey) == tostring(day) then
            world.send_message(player.id, "You already rested today. Come back tomorrow!", "#FACC15")
        else
            world.set_world_text(rkey, tostring(day))
            world.heal_player(player.id, 500)
            world.award_xp(player.id, 50)
            world.play_sound(player.id, "ui_confirm")
            world.send_message(player.id, "You feel refreshed after a cozy nap! (+HP, +50 XP)", "#4ADE80")
        end
        world.close_window(player.id, FURN_WINDOW)
        return
    end
    local sep = string.find(button, ":", 8, true)
    if string.sub(button, 1, 7) == "pickup:" and sep then
        local obj_id = string.sub(button, 8, sep - 1)
        local kind = string.sub(button, sep + 1)
        local info = FURNITURE_ITEMS[kind]
        local obj = world.get_object(obj_id)
        local owner_id = obj and world.home_owner(obj.map_id)
        if obj and info and owner_id == player.id then
            world.remove_object(obj_id, "picked_up")
            world.give_item(player.id, info.item, 1)
            world.send_message(player.id, "Picked up " .. info.name .. ".", "#4ADE80")
        end
        world.close_window(player.id, FURN_WINDOW)
    end
end)

-- Bram's House & Upgrades menu (+ Forge: Quality Sprinkler & Copper Blade)
shared = shared or {}
function shared.open_bram_housing(player, world)
    local house = find_farmhouse(player.id, world)
    local home = world.get_home(player.id)
    local coins = world.item_count(player.id, COIN_ITEM)
    local timber = world.item_count(player.id, TIMBER_ITEM)
    local heartwood = world.item_count(player.id, HEARTWOOD_ITEM)
    local copper = world.item_count(player.id, 137)
    local iron = world.item_count(player.id, 138)

    local lines = {
        "Bram: \"Every farmer deserves four solid walls and sturdy tools.\"",
        "Bag: " .. coins .. "c | " .. timber .. " Timber | " .. heartwood .. " Heartwood | " .. copper .. " Copper Ore | " .. iron .. " Iron Ore",
    }
    local buttons = {}

    if house == nil then
        local t1 = TIERS[1]
        lines[#lines + 1] = "Starter Cabin (Tier 1, 20 slots): " .. t1.coins .. "c + " .. t1.timber .. " Timber."
        if world.item_count(player.id, KIT_ITEM) > 0 then
            lines[#lines + 1] = "You already carry a Farmhouse Kit - place it on Homestead Row!"
        else
            buttons[#buttons + 1] = { id = "build:1", label = "Buy Farmhouse Kit (" .. t1.coins .. "c)" }
        end
    else
        local cur_tier = (home and home.tier) or tonumber((house.data and house.data.tier) or "1") or 1
        local cur = TIERS[cur_tier] or TIERS[1]
        lines[#lines + 1] = "Current house: " .. cur.name .. " (Tier " .. cur_tier .. ", " .. cur.cap .. " slots)."
        local next_tier = cur_tier + 1
        local nxt = TIERS[next_tier]
        if nxt then
            lines[#lines + 1] = "Next: " .. nxt.name .. " (" .. nxt.cap .. " slots) - " .. nxt.coins .. "c, " .. nxt.timber .. " Timber, " .. nxt.heartwood .. " Heartwood."
            buttons[#buttons + 1] = { id = "upgrade:" .. next_tier, label = "Upgrade: " .. nxt.name }
        else
            lines[#lines + 1] = "Your Grand Homestead is the finest on the row!"
        end
    end
    lines[#lines + 1] = "Forge: Quality Sprinkler (300c + 5 Iron + 2 Quartz) | Copper Blade (250c + 5 Copper)"
    lines[#lines + 1] = "Tools: Copper Hoe/Can (250c + 4 Copper -> 1x3) | Iron Hoe/Can (500c + 5 Iron -> 3x2)"
    buttons[#buttons + 1] = { id = "forge:cu_hoe", label = "Copper Hoe (1x3)" }
    buttons[#buttons + 1] = { id = "forge:cu_can", label = "Copper Can (1x3)" }
    buttons[#buttons + 1] = { id = "forge:fe_hoe", label = "Iron Hoe (3x2)" }
    buttons[#buttons + 1] = { id = "forge:fe_can", label = "Iron Can (3x2)" }
    buttons[#buttons + 1] = { id = "forge:sprinkler", label = "Forge Quality Sprinkler" }
    buttons[#buttons + 1] = { id = "forge:blade", label = "Forge Copper Blade" }
    buttons[#buttons + 1] = { id = "close", label = "Close" }

    world.open_window(player.id, {
        name = BRAM_WINDOW,
        title = "Bram's Carpentry & Forge",
        lines = lines,
        rows = {},
        hook = BRAM_WINDOW,
        buttons = buttons,
    })
end

register.event_command(BRAM_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, BRAM_WINDOW)
        return
    end
    local tool_recipes = {
        ["forge:cu_hoe"] = { out = 144, name = "Copper Hoe (1x3)", coins = 250, ore = 137, qty = 4, ore_name = "Copper Ore" },
        ["forge:cu_can"] = { out = 146, name = "Copper Watering Can (1x3)", coins = 250, ore = 137, qty = 4, ore_name = "Copper Ore" },
        ["forge:fe_hoe"] = { out = 145, name = "Iron Hoe (3x2)", coins = 500, ore = 138, qty = 5, ore_name = "Iron Ore" },
        ["forge:fe_can"] = { out = 147, name = "Iron Watering Can (3x2)", coins = 500, ore = 138, qty = 5, ore_name = "Iron Ore" },
    }
    local tr = tool_recipes[button]
    if tr then
        if world.item_count(player.id, COIN_ITEM) < tr.coins or world.item_count(player.id, tr.ore) < tr.qty then
            world.send_message(player.id, "Need " .. tr.coins .. " Coins and " .. tr.qty .. " " .. tr.ore_name .. ".", "#F87171")
            return
        end
        world.remove_item(player.id, COIN_ITEM, tr.coins)
        world.remove_item(player.id, tr.ore, tr.qty)
        world.give_item(player.id, tr.out, 1)
        world.play_sound(player.id, "level_up")
        world.send_message(player.id, "Bram forged your " .. tr.name .. "!", "#4ADE80")
        world.close_window(player.id, BRAM_WINDOW)
        return
    end
    if button == "forge:sprinkler" then
        if world.item_count(player.id, COIN_ITEM) < 300 or world.item_count(player.id, 138) < 5 or world.item_count(player.id, 140) < 2 then
            world.send_message(player.id, "Need 300 Coins, 5 Iron Ore, and 2 Quartz Crystal.", "#F87171")
            return
        end
        world.remove_item(player.id, COIN_ITEM, 300)
        world.remove_item(player.id, 138, 5)
        world.remove_item(player.id, 140, 2)
        world.give_item(player.id, 136, 1)
        world.send_message(player.id, "Bram forged a Quality Sprinkler (waters 5x5)!", "#4ADE80")
        world.close_window(player.id, BRAM_WINDOW)
        return
    end
    if button == "forge:blade" then
        if world.item_count(player.id, COIN_ITEM) < 250 or world.item_count(player.id, 137) < 5 then
            world.send_message(player.id, "Need 250 Coins and 5 Copper Ore.", "#F87171")
            return
        end
        world.remove_item(player.id, COIN_ITEM, 250)
        world.remove_item(player.id, 137, 5)
        world.give_item(player.id, 143, 1)
        world.send_message(player.id, "Bram forged a Copper Blade for the Old Mine!", "#4ADE80")
        world.close_window(player.id, BRAM_WINDOW)
        return
    end
    if button == "build:1" then
        local t1 = TIERS[1]
        if world.item_count(player.id, KIT_ITEM) > 0 or find_farmhouse(player.id, world) ~= nil then
            world.send_message(player.id, "You already have a farmhouse or kit.", "#F87171")
            world.close_window(player.id, BRAM_WINDOW)
            return
        end
        if world.item_count(player.id, COIN_ITEM) < t1.coins or world.item_count(player.id, TIMBER_ITEM) < t1.timber then
            world.send_message(player.id, "Need " .. t1.coins .. " Coins and " .. t1.timber .. " Timber Log.", "#F87171")
            return
        end
        world.remove_item(player.id, COIN_ITEM, t1.coins)
        world.remove_item(player.id, TIMBER_ITEM, t1.timber)
        world.give_item(player.id, KIT_ITEM, 1)
        world.ensure_home(player.id, 1)
        world.send_message(player.id, "Bram hands you a Farmhouse Kit! Place it on Homestead Row.", "#4ADE80")
        world.close_window(player.id, BRAM_WINDOW)
        return
    end
    local tier_str = string.match(button, "^upgrade:(%d+)$")
    if tier_str then
        local next_tier = tonumber(tier_str)
        local nxt = next_tier and TIERS[next_tier]
        local house = find_farmhouse(player.id, world)
        if nxt == nil or house == nil then
            world.close_window(player.id, BRAM_WINDOW)
            return
        end
        if world.item_count(player.id, COIN_ITEM) < nxt.coins
            or world.item_count(player.id, TIMBER_ITEM) < nxt.timber
            or world.item_count(player.id, HEARTWOOD_ITEM) < nxt.heartwood then
            world.send_message(player.id, "Need " .. nxt.coins .. " Coins, " .. nxt.timber .. " Timber Log, and " .. nxt.heartwood .. " Heartwood.", "#F87171")
            return
        end
        world.remove_item(player.id, COIN_ITEM, nxt.coins)
        world.remove_item(player.id, TIMBER_ITEM, nxt.timber)
        if nxt.heartwood > 0 then
            world.remove_item(player.id, HEARTWOOD_ITEM, nxt.heartwood)
        end
        world.ensure_home(player.id, 1)
        world.upgrade_home(player.id, next_tier)
        local data = house.data or {}
        data.tier = tostring(next_tier)
        if nxt.look then data.look = nxt.look end
        world.set_object_data(house.id, data)
        world.play_sound(player.id, "level_up")
        world.send_message(player.id, "Bram upgraded your house to " .. nxt.name .. "!", "#4ADE80")
        world.close_window(player.id, BRAM_WINDOW)
    end
end)

-- Track placed farmhouses and mail back the Farmhouse Kit if a shell is taken down with /object remove.
register.tick{
    every = 60,
    run = function(world)
        for _, o in ipairs(world.objects_on_map(HOMESTEAD_MAP)) do
            if o.kind == "farmhouse" and o.owner_id and o.owner_id ~= "" then
                local skey = SHELL_PREFIX .. o.id
                if world.get_world_text(skey) ~= o.owner_id then
                    world.set_world_text(skey, o.owner_id)
                end
            end
        end
        for _, key in ipairs(world.world_text_keys(SHELL_PREFIX)) do
            local obj_id = string.sub(key, #SHELL_PREFIX + 1)
            local owner = world.get_world_text(key)
            if owner and owner ~= "" and world.get_object(obj_id) == nil then
                world.send_mail(owner, "Bram's Carpentry", "Your Farmhouse Kit",
                    "You took down your farmhouse shell. Your interior and furniture are safe - place this kit on Homestead Row to reconnect your door.",
                    KIT_ITEM, 1)
                world.set_world_text(key, nil)
            end
        end
    end,
}
