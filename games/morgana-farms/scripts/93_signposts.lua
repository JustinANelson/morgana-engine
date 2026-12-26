-- Morgana Farms: Cozy directional wooden signposts at key valley crossroads.
-- Coordinates sit just beside main roads so they never block travel.

local KIND = "signpost"
local WINDOW = "valley_signpost"

local SIGNS = {
    {
        map = 1, x = 37, y = 13,
        title = "East Crossroads - Homestead Row",
        lines = {
            "-> East: Homestead Row",
            "   Claim a sunny plot with your Homestead Deed.",
            "   Till soil, plant seeds, water daily, and ship your harvest!",
            "",
            "<- West: Thistledown Square & Seed Shop",
        },
        hint = "East: Homestead Row - claim your plot with your Deed!",
    },
    {
        map = 1, x = 18, y = 27,
        title = "South Crossroads - Millbrook Road",
        lines = {
            "v  South: Millbrook Market",
            "   Visit the Livestock Pen, Old Mill, Festival Booth & shops.",
            "   Help rebuild the road with the Road Fund just across the path!",
            "",
            "^  North: Thistledown Square, Elder Maud & Request Board",
        },
        hint = "South: Millbrook Market - Ranch, Old Mill & Festivals!",
    },
    {
        map = 2, x = 3, y = 15,
        title = "Homestead Entrance",
        lines = {
            "<- West: Thistledown Square",
            "   Seed Shop, Request Board, Elder Maud & Barnaby the farm dog.",
            "",
            "-> East: Your farm plots, Shipping Bin & Whisperwood Bridge",
            "   Tip: Open /journal anytime to track goals & collections.",
        },
        hint = "West: Thistledown Square | East: Homestead plots & Bridge",
    },
    {
        map = 2, x = 41, y = 15,
        title = "Bridge Crossing - Whisperwood",
        lines = {
            "-> East: Whisperwood & The Old Mine",
            "   Forage wild berries & mushrooms, fish the creek, and chop timber.",
            "   Bring a Copper Pickaxe & snacks before entering The Old Mine!",
            "",
            "<- West: Homestead Row & Thistledown Square",
        },
        hint = "East: Whisperwood & The Old Mine - forage, fish & explore!",
    },
}

local function find_sign(map_id, x, y)
    for _, s in ipairs(SIGNS) do
        if s.map == map_id and s.x == x and s.y == y then
            return s
        end
    end
    return nil
end

register.object_use{
    kinds = { KIND },
    use = function(player, obj, world)
        local s = find_sign(obj.map_id, obj.x, obj.y)
        if not s then
            world.send_message(player.id, "A weathered wooden signpost points down the lane.", "#FDE68A")
            return
        end
        world.send_message(player.id, s.hint, "#FDE68A")
        world.open_window(player.id, {
            name = WINDOW,
            title = s.title,
            lines = s.lines,
            rows = {},
            hook = WINDOW,
            buttons = { { id = "close", label = "Got It" } },
        })
    end,
}

register.event_command(WINDOW, function(player, event_id, params, world)
    world.close_window(player.id, WINDOW)
end)

register.tick{
    every = 40,
    run = function(world)
        local st = world.get_state("valley_signposts")
        if st and st.placed == "yes" then return end
        for _, s in ipairs(SIGNS) do
            local found = false
            for _, o in ipairs(world.objects_near(s.map, s.x, s.y, 0)) do
                if o.kind == KIND then
                    found = true
                    break
                end
            end
            if not found then
                world.place_object(KIND, s.map, s.x, s.y)
            end
        end
        world.set_state("valley_signposts", { placed = "yes" })
    end,
}
