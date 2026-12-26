-- Morgana Farms: Upgraded Area Tools (Copper 1x3 & Iron 3x2) and the Sunday Travelling Cart (/cart).

local HOMESTEAD_MAP = 2
local GREENHOUSE_MAP = 9
local COIN_ITEM = 2
local CART_MAP, CART_X, CART_Y = 4, 17, 15
local CART_WINDOW = "travelling_cart"
local CART_BOUGHT_PREFIX = "cart:bought:"

-- Area target offsets relative to player facing direction
local function target_offsets(dir, tier)
    local fx, fy = 0, 1
    if dir == "UP" then fx, fy = 0, -1
    elseif dir == "DOWN" then fx, fy = 0, 1
    elseif dir == "LEFT" then fx, fy = -1, 0
    elseif dir == "RIGHT" then fx, fy = 1, 0 end
    local sx, sy = -fy, fx
    local pts = {}
    if tier == "copper" then
        -- 1x3 line directly ahead of player
        for d = 1, 3 do
            pts[#pts + 1] = { fx * d, fy * d }
        end
    else
        -- 3x2 generous patch ahead of player
        for d = 1, 2 do
            for w = -1, 1 do
                pts[#pts + 1] = { fx * d + sx * w, fy * d + sy * w }
            end
        end
    end
    return pts
end

local function is_tillable_map(map_id)
    return map_id == HOMESTEAD_MAP or map_id == GREENHOUSE_MAP
end

local function soil_at(world, map_id, x, y)
    for _, o in ipairs(world.objects_near(map_id, x, y, 0)) do
        if o.kind == "soil" then return o end
    end
    return nil
end

local function use_area_hoe(player, world, tier)
    local p = world.get_player(player.id) or player
    if not is_tillable_map(p.map_id) then
        world.send_message(player.id, "Head east to Homestead Row (or enter the Valley Greenhouse) to till soil!", "#FDE047")
        return true
    end
    local tilled = 0
    for _, off in ipairs(target_offsets(p.direction, tier)) do
        local tx, ty = p.x + off[1], p.y + off[2]
        if world.is_walkable(p.map_id, tx, ty) and soil_at(world, p.map_id, tx, ty) == nil then
            if #world.objects_near(p.map_id, tx, ty, 0) == 0 then
                world.place_object("soil", p.map_id, tx, ty, { owner_id = player.id })
                tilled = tilled + 1
            end
        end
    end
    if tilled > 0 then
        world.play_sound(player.id, "hoe")
        world.floating_text(p.map_id, p.x, p.y, "Tilled " .. tilled .. "!", "info", "#D6A96E")
    else
        world.send_message(player.id, "No empty open soil ahead to till.", "#93C5FD")
    end
    return true
end

local function use_area_can(player, world, tier)
    local p = world.get_player(player.id) or player
    if not is_tillable_map(p.map_id) then
        world.send_message(player.id, "Use your watering can on Homestead Row or inside the Valley Greenhouse.", "#93C5FD")
        return true
    end
    local watered = 0
    for _, off in ipairs(target_offsets(p.direction, tier)) do
        local tx, ty = p.x + off[1], p.y + off[2]
        if soil_at(world, p.map_id, tx, ty) ~= nil then
            world.water_soil(p.map_id, tx, ty)
            watered = watered + 1
        end
    end
    if watered > 0 then
        world.play_sound(player.id, "water")
        world.floating_text(p.map_id, p.x, p.y, "Watered " .. watered .. "!", "info", "#60A5FA")
    else
        world.send_message(player.id, "No tilled soil ahead to water.", "#93C5FD")
    end
    return true
end

register.item_use{ items = { 144 }, use = function(item, player, slot, world) return use_area_hoe(player, world, "copper") end }
register.item_use{ items = { 145 }, use = function(item, player, slot, world) return use_area_hoe(player, world, "iron") end }
register.item_use{ items = { 146 }, use = function(item, player, slot, world) return use_area_can(player, world, "copper") end }
register.item_use{ items = { 147 }, use = function(item, player, slot, world) return use_area_can(player, world, "iron") end }

-- ---------------------------------------------------------------- Sunday Travelling Cart

local RARE_POOL = {
    { item = 23, qty = 3, price = 300, label = "3x Strawberry Seeds (Out-of-Season OK in Greenhouse!)" },
    { item = 26, qty = 3, price = 270, label = "3x Melon Seeds" },
    { item = 28, qty = 3, price = 315, label = "3x Pumpkin Seeds" },
    { item = 78, qty = 1, price = 450, label = "Golden Koi" },
    { item = 71, qty = 1, price = 240, label = "Forest Truffle" },
    { item = 128, qty = 5, price = 220, label = "5x Rich Compost" },
    { item = 141, qty = 1, price = 350, label = "Amethyst" },
    { item = 136, qty = 1, price = 520, label = "Quality Sprinkler" },
}

local function stock_for_day(day)
    local picks = {}
    local seen = {}
    for i = 0, 2 do
        local idx = ((day * 3 + i * 5) % #RARE_POOL) + 1
        while seen[idx] do idx = (idx % #RARE_POOL) + 1 end
        seen[idx] = true
        picks[#picks + 1] = RARE_POOL[idx]
    end
    -- Always stock the Homestead Puppy Collar on Sundays!
    picks[#picks + 1] = { item = 156, qty = 1, price = 600, label = "Homestead Puppy Collar (adopt a farm puppy!)" }
    return picks
end

local function open_cart(player, world)
    local c = world.clock
    local dom = (c and c.day_of_season) or 1
    local day = (c and c.day) or 1
    local is_sunday = (dom % 7 == 0)
    if not is_sunday then
        local days_left = 7 - (dom % 7)
        world.open_window(player.id, {
            name = CART_WINDOW,
            title = "Sunday Travelling Cart",
            lines = {
                "The Travelling Cart visits Millbrook Green every Sunday (Days 7, 14, 21, 28).",
                "Next visit in " .. days_left .. " day(s)! They bring rare seeds, treasures, and Puppy Collars.",
            },
            rows = {},
            hook = CART_WINDOW,
            buttons = { { id = "close", label = "Close" } },
        })
        return
    end
    local coins = world.item_count(player.id, COIN_ITEM)
    local stock = stock_for_day(day)
    local rows = {}
    for idx, offer in ipairs(stock) do
        local key = CART_BOUGHT_PREFIX .. day .. ":" .. player.id .. ":" .. idx
        local sold = world.get_world_text(key) == "yes"
        rows[#rows + 1] = {
            label = (sold and "[Bought] " or "") .. offer.label,
            value = sold and "Done" or (offer.price .. "c"),
            action = sold and nil or ("buy:" .. idx),
        }
    end
    world.open_window(player.id, {
        name = CART_WINDOW,
        title = "Sunday Travelling Cart",
        lines = {
            "Welcome, traveller! Fresh rarities every Sunday on Millbrook Green.",
            "Coins in bag: " .. coins,
        },
        rows = rows,
        hook = CART_WINDOW,
        buttons = { { id = "close", label = "Close" } },
    })
end

shared = shared or {}
shared.open_travelling_cart = open_cart

register.command("cart", "Browse the Sunday Travelling Cart (Days 7, 14, 21, 28)", 0, function(player, args, world)
    open_cart(player, world)
    return true
end)

register.event_command(CART_WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    local idx = tonumber(string.match(b, "^buy:(%d+)$"))
    if idx == nil then
        world.close_window(player.id, CART_WINDOW)
        return
    end
    local c = world.clock
    if not c or (c.day_of_season % 7 ~= 0) then
        world.close_window(player.id, CART_WINDOW)
        return
    end
    local day = c.day
    local stock = stock_for_day(day)
    local offer = stock[idx]
    if not offer then
        world.close_window(player.id, CART_WINDOW)
        return
    end
    local key = CART_BOUGHT_PREFIX .. day .. ":" .. player.id .. ":" .. idx
    if world.get_world_text(key) == "yes" then
        world.send_message(player.id, "You already bought that rare find today!", "#FDE047")
        world.close_window(player.id, CART_WINDOW)
        return
    end
    if world.item_count(player.id, COIN_ITEM) < offer.price then
        world.send_message(player.id, "You need " .. offer.price .. " Coins for that.", "#F87171")
        world.close_window(player.id, CART_WINDOW)
        return
    end
    world.remove_item(player.id, COIN_ITEM, offer.price)
    world.give_item(player.id, offer.item, offer.qty)
    world.set_world_text(key, "yes")
    world.play_sound(player.id, "coin")
    world.send_message(player.id, "Bought " .. offer.label .. " from the Travelling Cart!", "#86EFAC")
    world.close_window(player.id, CART_WINDOW)
end)

-- Optional notice each Sunday morning
register.tick{
    every = 120,
    run = function(world)
        local c = world.clock
        if c and c.day_of_season % 7 == 0 and c.time_of_day >= 250 then
            local nkey = "news:" .. c.day .. ":cart"
            if world.get_world_text(nkey) == nil then
                world.set_world_text(nkey, "Sunday Travelling Cart has arrived! Open /cart for rare seeds, treasures & Puppy Collars.")
                world.broadcast("The Sunday Travelling Cart is open today! Check /cart for rare finds & Puppy Collars.", nil, "#FDE047")
            end
        end
    end,
}
