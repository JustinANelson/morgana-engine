-- Morgana Farms: Homestead mascot dog (Barnaby) and Millbrook pen pig.
-- Spawns Barnaby beside Thistledown Square's arrival spot and a plump pink pig in Millbrook Livestock's pen.

local PIG_NPC = 14
local DOG_NPC = 15
local SQUARE_MAP, DOG_X, DOG_Y = 1, 22, 16
local PEN_MAP, PIG_X, PIG_Y = 4, 32, 14
local HOMESTEAD_MAP = 2
local COLLAR_ITEM = 156
local PUPPY_PREFIX = "pet:puppy:"
local PUPPY_GIFT_PREFIX = "pet:puppy_gift:"
local COIN_ITEM = 2

local SEASON_TIPS = {
    Spring = "Parsnips and Strawberries love Spring rain!",
    Summer = "Try Tomatoes or juicy Melons in Summer sun!",
    Fall   = "Pumpkins and hardy Parsnips thrive all Fall!",
    Winter = "Stay cozy - try the Valley Greenhouse, fish ponds, or visit the Old Mine!",
}

local PUPPY_GIFTS = {
    { item = 20, qty = 2, label = "2 Parsnip Seeds" },
    { item = 70, qty = 1, label = "Sweet Clover" },
    { item = 68, qty = 2, label = "2 Wild Blackberries" },
    { item = 2,  qty = 45, label = "45 Coins" },
    { item = 128, qty = 1, label = "Rich Compost" },
}

register.item_use{
    items = { COLLAR_ITEM },
    use = function(item, player, slot, world)
        local p = world.get_player(player.id) or player
        if p.map_id ~= HOMESTEAD_MAP then
            world.send_message(player.id, "Head to Homestead Row to adopt your farm puppy!", "#FDE047")
            return true
        end
        local key = PUPPY_PREFIX .. player.id
        if world.get_world_text(key) ~= nil then
            world.send_message(player.id, "You already adopted a loyal farm puppy on Homestead Row!", "#FDE047")
            return true
        end
        world.remove_item(player.id, COLLAR_ITEM, 1)
        world.set_world_text(key, p.x .. "," .. p.y)
        world.spawn_npc(HOMESTEAD_MAP, DOG_NPC, p.x, p.y, { id = "puppy_" .. player.id, variant = "none" })
        world.play_sound(player.id, "level_up")
        world.floating_text(HOMESTEAD_MAP, p.x, p.y, "Arf! ♥", "info", "#FACC15")
        world.send_message(player.id, "You adopted a playful Homestead Puppy! Pet it once a day for a dug-up cozy gift!", "#86EFAC")
        return true
    end,
}

register.npc_talk{
    npcs = { DOG_NPC },
    talk = function(player, npc, world)
        local clock = world.clock
        local season = (clock and clock.season) or "Spring"
        local day = (clock and clock.day) or 1
        local tip = SEASON_TIPS[season] or SEASON_TIPS.Spring
        world.play_sound(player.id, "ui_confirm")
        world.floating_text(npc.map_id, npc.x, npc.y, "Woof! ♥", "info", "#FACC15")
        if npc.map_id == HOMESTEAD_MAP then
            local gkey = PUPPY_GIFT_PREFIX .. player.id
            if world.get_world_text(gkey) ~= tostring(day) then
                world.set_world_text(gkey, tostring(day))
                local gift = PUPPY_GIFTS[((day + (player.x or 0)) % #PUPPY_GIFTS) + 1]
                world.give_item(player.id, gift.item, gift.qty)
                world.npc_say(npc.map_id, npc.instance_id, "Arf! *drops a treasure at your feet*")
                world.send_message(player.id, "Your puppy wags happily and dug up " .. gift.label .. "!", "#86EFAC")
                return
            end
            world.npc_say(npc.map_id, npc.instance_id, "Arf! *rolls over for belly rubs*")
            world.send_message(player.id, "Your puppy loves the attention! Check back tomorrow for another gift.", "#FDE047")
            return
        end
        world.npc_say(npc.map_id, npc.instance_id, "Woof! *wags tail happily*")
        world.send_message(player.id, "Barnaby leans in for a belly rub! Tip: " .. tip, "#FDE047")
    end,
}

register.npc_talk{
    npcs = { PIG_NPC },
    talk = function(player, npc, world)
        world.play_sound(player.id, "ui_confirm")
        world.floating_text(npc.map_id, npc.x, npc.y, "Oink! ♥", "info", "#F9A8D4")
        world.npc_say(npc.map_id, npc.instance_id, "Oink! *happy snort*")
        world.send_message(player.id, "The plump pink pig snorts happily in the sunshine!", "#FBCFE8")
    end,
}

register.tick{
    every = 20,
    run = function(world)
        if world.get_state("homestead_pets") ~= nil then return end
        world.spawn_npc(SQUARE_MAP, DOG_NPC, DOG_X, DOG_Y, { id = "square_barnaby", variant = "none" })
        world.spawn_npc(PEN_MAP, PIG_NPC, PIG_X, PIG_Y, { id = "pen_pig", variant = "none" })
        for _, key in ipairs(world.world_text_keys(PUPPY_PREFIX)) do
            local char_id = string.sub(key, #PUPPY_PREFIX + 1)
            local pos = world.get_world_text(key) or ""
            local xs, ys = string.match(pos, "^(%d+),(%d+)$")
            if xs and ys then
                world.spawn_npc(HOMESTEAD_MAP, DOG_NPC, tonumber(xs), tonumber(ys), { id = "puppy_" .. char_id, variant = "none" })
            end
        end
        world.set_state("homestead_pets", { spawned = "yes" })
    end,
}
