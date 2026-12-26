-- Morgana Farms Main Script
-- Morgana ORPG Engine API Version: 1
-- Warm welcome & seasonal starter basket for newcomers to Thistledown Valley.

local WELCOME_PREFIX = "onboard:welcomed:"
local WELCOME_WIN = "thistledown_welcome"

local SEASON_BASKET = {
    Spring = { label = "5 Strawberry Seeds", items = { { 23, 5 } }, tip = "Spring is prime growing weather! Parsnips and Strawberries love this sun." },
    Summer = { label = "10 Tomato Seeds", items = { { 24, 10 } }, tip = "Warm Summer days are perfect for Parsnips, Tomatoes, and Melons!" },
    Fall   = { label = "10 Pumpkin Seeds", items = { { 28, 10 } }, tip = "Crisp Fall weather is ideal for hardy Parsnips and big golden Pumpkins!" },
    Winter = { label = "Hatchet, Fishing Rod, Soup & 150 Coins", items = { { 66, 1 }, { 67, 1 }, { 129, 2 }, { 2, 150 } }, tip = "Fields rest in Winter - forage in Whisperwood, fish the ponds, or raise cozy animals!" },
}

local function open_welcome(player, world, gifted_label)
    local clock = world.clock
    local season = (clock and clock.season) or "Spring"
    local day = (clock and clock.day_of_season) or 1
    local w = world.weather(player.map_id)
    local weather_name = (w and w.type == "RAIN") and "Rainy (free crop watering!)"
        or ((w and w.type == "FOG") and "Misty morning" or "Sunny & mild")
    local basket = SEASON_BASKET[season] or SEASON_BASKET.Spring
    local lines = {
        "Welcome home, " .. (player.name or "neighbour") .. "! Today is " .. season .. " " .. day .. " - " .. weather_name .. ".",
        "",
        "Elder Maud & Barnaby left you a cozy starter guide:",
        "  1. Say hello to Barnaby the golden farm dog & Elder Maud in the Square.",
        "  2. Walk east to Homestead Row and use your Deed to claim a farm plot.",
        "  3. Follow the glowing tile highlight to till, plant, water & harvest!",
        "",
        basket.tip,
    }
    if gifted_label then
        lines[#lines + 1] = ""
        lines[#lines + 1] = "Welcome Basket added to your bag: " .. gifted_label .. "!"
    end
    world.open_window(player.id, {
        name = WELCOME_WIN,
        title = "Welcome to Thistledown Valley!",
        lines = lines,
        rows = {},
        hook = WELCOME_WIN,
        buttons = { { id = "close", label = "Let's Farm!" } },
    })
end

register.event_command(WELCOME_WIN, function(player, event_id, params, world)
    world.close_window(player.id, WELCOME_WIN)
end)

register.command("welcome", "Open the Thistledown Valley welcome guide", 0, function(player, args, world)
    open_welcome(player, world, nil)
    return true
end)

shared = shared or {}
shared.open_welcome = open_welcome

register.tick{
    every = 40,
    run = function(world)
        local clock = world.clock
        local season = (clock and clock.season) or "Spring"
        local basket = SEASON_BASKET[season] or SEASON_BASKET.Spring
        for _, p in ipairs(world.players()) do
            local key = WELCOME_PREFIX .. p.id
            if world.get_world_text(key) == nil then
                world.set_world_text(key, "yes")
                for _, pair in ipairs(basket.items) do
                    world.give_item(p.id, pair[1], pair[2])
                end
                world.send_message(p.id, "Welcome to Thistledown Valley! Gift added: " .. basket.label .. ". (/welcome anytime)", "#86EFAC")
                world.play_sound(p.id, "level_up")
                open_welcome(p, world, basket.label)
            end
        end
    end,
}
