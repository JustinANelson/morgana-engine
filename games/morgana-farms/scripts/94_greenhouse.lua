-- Morgana Farms: Valley Greenhouse entrance on Homestead Row.
-- Inside map 9 ("Valley Greenhouse"), crops grow year-round regardless of season (greenhouseMapIds = [9]).

local DOOR_KIND = "greenhouse_door"
local DOOR_MAP, DOOR_X, DOOR_Y = 2, 14, 13
local GH_MAP, GH_X, GH_Y = 9, 8, 9
local VISIT_PREFIX = "gh:visited:"

register.object_use{
    kinds = { DOOR_KIND },
    use = function(player, obj, world)
        local key = VISIT_PREFIX .. player.id
        if world.get_world_text(key) == nil then
            world.set_world_text(key, "yes")
            world.send_message(player.id, "Welcome to the Valley Greenhouse! Crops planted inside grow year-round, even in Winter.", "#86EFAC")
        else
            world.send_message(player.id, "Stepping into the warm Valley Greenhouse.", "#86EFAC")
        end
        world.play_sound(player.id, "door")
        world.warp_player(player.id, GH_MAP, GH_X, GH_Y)
    end,
}

register.tick{
    every = 40,
    run = function(world)
        if world.get_state("valley_greenhouse") ~= nil then return end
        local found = false
        for _, o in ipairs(world.objects_near(DOOR_MAP, DOOR_X, DOOR_Y, 0)) do
            if o.kind == DOOR_KIND then found = true; break end
        end
        if not found then
            world.place_object(DOOR_KIND, DOOR_MAP, DOOR_X, DOOR_Y)
        end
        world.set_state("valley_greenhouse", { placed = "yes" })
    end,
}
