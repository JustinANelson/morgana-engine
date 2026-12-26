-- Morgana Farms: The Old Mill (Millbrook Green) & Rich Compost 2-day fertilizer.

local MILL_MAP, MILL_X, MILL_Y = 4, 9, 14
local MILL_KIND = "old_mill"
local MILL_WINDOW = "old_mill"

local CORN_ITEM = 47
local FLOUR_ITEM = 127
local COMPOST_ITEM = 128
local HAY_ITEM = 81
local TICKS_PER_DAY = 72000

local COMPOST_INPUTS = { 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 68, 69, 70 }

local function compost_count(player_id, world)
    local total = 0
    for _, id in ipairs(COMPOST_INPUTS) do total = total + world.item_count(player_id, id) end
    return total
end

local function open_mill(player, world)
    local corn = world.item_count(player.id, CORN_ITEM)
    local organic = compost_count(player.id, world)
    world.open_window(player.id, {
        name = MILL_WINDOW,
        title = "The Old Mill",
        lines = {
            "The waterwheel turns steadily by the Millbrook pond.",
            "Corn in bag: " .. corn .. "  |  Crops & forage for compost: " .. organic,
        },
        rows = {},
        hook = MILL_WINDOW,
        buttons = {
            { id = "flour", label = "1 Corn -> 1 Flour", enabled = corn >= 1 },
            { id = "hay", label = "1 Corn -> 3 Hay", enabled = corn >= 1 },
            { id = "compost", label = "2 Crops/Forage -> 2 Compost", enabled = organic >= 2 },
            { id = "close", label = "Close" },
        },
    })
end

register.object_use{ kinds = { MILL_KIND }, use = function(player, obj, world) open_mill(player, world) end }

register.event_command(MILL_WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then world.close_window(player.id, MILL_WINDOW); return end
    if b == "flour" and world.item_count(player.id, CORN_ITEM) >= 1 then
        world.remove_item(player.id, CORN_ITEM, 1)
        world.give_item(player.id, FLOUR_ITEM, 1)
        world.play_sound(player.id, "ui_confirm")
        world.send_message(player.id, "Milled 1 Stone-Ground Flour!", "#4ADE80")
    elseif b == "hay" and world.item_count(player.id, CORN_ITEM) >= 1 then
        world.remove_item(player.id, CORN_ITEM, 1)
        world.give_item(player.id, HAY_ITEM, 3)
        world.play_sound(player.id, "ui_confirm")
        world.send_message(player.id, "Chopped 1 Corn into 3 Hay!", "#4ADE80")
    elseif b == "compost" and compost_count(player.id, world) >= 2 then
        local left = 2
        for _, id in ipairs(COMPOST_INPUTS) do
            if left <= 0 then break end
            local have = world.item_count(player.id, id)
            local take = math.min(left, have)
            if take > 0 then
                world.remove_item(player.id, id, take)
                left = left - take
            end
        end
        world.give_item(player.id, COMPOST_ITEM, 2)
        world.play_sound(player.id, "ui_confirm")
        world.send_message(player.id, "Pressed 2 Rich Compost (+25% growth speed & +20% Silver/Gold crop chance)!", "#4ADE80")
    end
    world.close_window(player.id, MILL_WINDOW)
end)

-- Rich Compost (item 128) is applied natively by FarmingSystem (game.json `farming.fertilizers`).

-- Place the Old Mill on Millbrook Green once per server run.
register.tick{
    every = 60,
    run = function(world)
        if world.get_state("old_mill") == nil then
            local found = false
            for _, o in ipairs(world.objects_near(MILL_MAP, MILL_X, MILL_Y, 0)) do
                if o.kind == MILL_KIND then found = true end
            end
            if not found then world.place_object(MILL_KIND, MILL_MAP, MILL_X, MILL_Y) end
            world.set_state("old_mill", { placed = "yes" })
        end
    end,
}
