-- Morgana Farms: F8 - The Old Mine entrance (Whisperwood) & hireable Farmhand Pip (CompanionSystem).

local MINE_GATE_MAP, MINE_GATE_X, MINE_GATE_Y = 3, 35, 6
local MINE_MAP = 8
local MINE_KIND = "mine_gate"
local HOMESTEAD_MAP = 2
local PIP_NPC = 13
local PIP_SQUARE_MAP, PIP_X, PIP_Y = 1, 16, 15
local PIP_COST = 200
local COIN_ITEM = 2
local HIRED_PREFIX = "farmhand:pip:"
local WINDOW = "farmhand_menu"

-- Mine entrance gate in Whisperwood
register.object_use{
    kinds = { MINE_KIND },
    use = function(player, obj, world)
        world.send_message(player.id, "Descending into The Old Mine! Bring a Copper Blade and cooked food.", "#FACC15")
        world.warp_player(player.id, MINE_MAP, 5, 5)
    end,
}

-- Farmhand Pip hire / dismiss menu (works on Homestead Row auto-watering + combat ally in The Old Mine!)
local function open_farmhand(player, world)
    local hired = world.get_world_text(HIRED_PREFIX .. player.id) == "yes"
    local coins = world.item_count(player.id, COIN_ITEM)
    local lines = {
        hired and "Farmhand Pip is currently working beside you!"
            or "Hire Farmhand Pip (200 Coins) to follow you, auto-water nearby crops on Homestead Row, and fight beside you in The Old Mine!",
        "Coins in bag: " .. coins,
    }
    local buttons = {}
    if hired then
        buttons[#buttons + 1] = { id = "dismiss", label = "Dismiss Pip" }
    else
        buttons[#buttons + 1] = { id = "hire", label = "Hire Pip (200c)", enabled = coins >= PIP_COST }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, {
        name = WINDOW, title = "Farmhand Pip", lines = lines, rows = {}, hook = WINDOW, buttons = buttons,
    })
end

shared = shared or {}
shared.open_farmhand_menu = open_farmhand

register.npc_talk{
    npcs = { PIP_NPC },
    talk = function(player, npc, world)
        open_farmhand(player, world)
    end,
}

register.command("farmhand", "Hire or dismiss Farmhand Pip", 0, function(player, args, world)
    open_farmhand(player, world)
    return true
end)

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "hire" then
        if world.get_world_text(HIRED_PREFIX .. player.id) == "yes" then
            world.close_window(player.id, WINDOW)
            return
        end
        if world.item_count(player.id, COIN_ITEM) < PIP_COST then
            world.send_message(player.id, "You need 200 Coins to hire Farmhand Pip.", "#F87171")
        else
            world.remove_item(player.id, COIN_ITEM, PIP_COST)
            world.set_world_text(HIRED_PREFIX .. player.id, "yes")
            world.set_companions(player.id, { PIP_NPC })
            world.send_message(player.id, "Farmhand Pip joined you! Pip will water nearby crops on Homestead Row and help in The Old Mine.", "#4ADE80")
        end
    elseif b == "dismiss" then
        world.set_world_text(HIRED_PREFIX .. player.id, nil)
        world.set_companions(player.id, {})
        world.send_message(player.id, "Farmhand Pip heads back to the inn. Hire anytime with /farmhand.", "#93C5FD")
    end
    world.close_window(player.id, WINDOW)
end)

-- Place the mine gate & Farmhand Pip once per server run; while Pip is hired on Homestead Row, auto-water nearby soil.
register.tick{
    every = 20,
    run = function(world)
        if world.get_state("mine_gate") == nil then
            local found = false
            for _, o in ipairs(world.objects_near(MINE_GATE_MAP, MINE_GATE_X, MINE_GATE_Y, 0)) do
                if o.kind == MINE_KIND then found = true end
            end
            if not found then world.place_object(MINE_KIND, MINE_GATE_MAP, MINE_GATE_X, MINE_GATE_Y) end
            world.spawn_npc(PIP_SQUARE_MAP, PIP_NPC, PIP_X, PIP_Y, { id = "square_pip", variant = "none" })
            world.set_state("mine_gate", { placed = "yes" })
        end
        if world.tick % 100 ~= 0 then return end
        for _, p in ipairs(world.players()) do
            if p.map_id == HOMESTEAD_MAP and world.get_world_text(HIRED_PREFIX .. p.id) == "yes" then
                local now = world.tick
                for _, o in ipairs(world.objects_near(HOMESTEAD_MAP, p.x, p.y, 2)) do
                    if o.kind == "soil" then
                        local wuntil = tonumber((o.data and o.data.wateredUntil) or "0") or 0
                        if wuntil <= now then
                            world.water_soil(HOMESTEAD_MAP, o.x, o.y)
                            world.floating_text(HOMESTEAD_MAP, o.x, o.y, "Pip watered!", "info", "#60A5FA")
                        end
                    end
                end
            end
        end
    end,
}
