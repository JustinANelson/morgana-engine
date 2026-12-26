-- Morgana Farms: First Week Starter Checklist (/guide) & friendly tool-use hints.

local WINDOW = "starter_guide"
local DONE_PREFIX = "onb:"
local SEEN_GREET_PREFIX = "onb_greet:"
local HOMESTEAD_MAP = 2
local GREENHOUSE_MAP = 9

local STEPS = {
    {
        id = "greet",
        title = "Say hello to Barnaby or Elder Maud",
        hint = "In Thistledown Square, tap Barnaby the golden farm dog or Elder Maud.",
        reward_label = "50 Coins",
        reward = { { 2, 50 } },
    },
    {
        id = "claim",
        title = "Claim a plot on Homestead Row",
        hint = "Walk east to Homestead Row and use your Homestead Deed on open ground.",
        reward_label = "5 Parsnip Seeds",
        reward = { { 20, 5 } },
    },
    {
        id = "plant",
        title = "Till soil & plant a seed",
        hint = "Follow the glowing tile highlight to till with your Hoe, then sow a seed.",
        reward_label = "6 Wooden Fences",
        reward = { { 61, 6 } },
    },
    {
        id = "water",
        title = "Water a crop or apply Rich Compost",
        hint = "Interact with planted soil while carrying your Watering Can or Rich Compost.",
        reward_label = "2 Rich Compost",
        reward = { { 128, 2 } },
    },
    {
        id = "ship_or_gh",
        title = "Ship a harvest or visit the Valley Greenhouse",
        hint = "Use the Shipping Bin (east lane) or step inside the glasshouse on Homestead Row.",
        reward_label = "100 Coins + Farm Chest",
        reward = { { 2, 100 }, { 62, 1 } },
    },
    {
        id = "community",
        title = "Help the valley (Gift, Request, or Co-op Drive)",
        hint = "Give a villager a gift, fill a Request Board note, or check /coop.",
        reward_label = "1 Garden Sprinkler",
        reward = { { 64, 1 } },
    },
}

local function parse_done(raw)
    local set = {}
    if not raw or raw == "" then return set end
    for tok in string.gmatch(raw, "[^,]+") do
        set[tok] = true
    end
    return set
end

local function encode_done(set)
    local keys = {}
    for _, s in ipairs(STEPS) do
        if set[s.id] then keys[#keys + 1] = s.id end
    end
    return table.concat(keys, ",")
end

local function count_done(set)
    local n = 0
    for _, s in ipairs(STEPS) do
        if set[s.id] then n = n + 1 end
    end
    return n
end

local function award_step(player, step_id, world)
    local key = DONE_PREFIX .. player.id
    local set = parse_done(world.get_world_text(key))
    if set[step_id] then return false end
    local def = nil
    for _, s in ipairs(STEPS) do
        if s.id == step_id then def = s; break end
    end
    if def == nil then return false end
    set[step_id] = true
    world.set_world_text(key, encode_done(set))
    for _, pair in ipairs(def.reward) do
        world.give_item(player.id, pair[1], pair[2])
    end
    local n = count_done(set)
    world.set_variable(player.id, "starter_step", n)
    world.play_sound(player.id, "level_up")
    world.floating_text(player.map_id, player.x, player.y, "Goal Done!", "info", "#86EFAC")
    world.send_message(
        player.id,
        "Starter Guide (" .. n .. "/" .. #STEPS .. "): \"" .. def.title .. "\" complete! Reward: " .. def.reward_label .. ".",
        "#86EFAC"
    )
    if n == #STEPS then
        world.send_message(player.id, "You completed the First Week Starter Checklist! Enjoy Thistledown Valley!", "#FDE047")
    end
    return true
end

local function starter_next_line(player_id, world)
    local set = parse_done(world.get_world_text(DONE_PREFIX .. player_id))
    local n = count_done(set)
    if n >= #STEPS then return nil end
    for i, s in ipairs(STEPS) do
        if not set[s.id] then
            return "Starter " .. i .. "/" .. #STEPS .. ": " .. s.title
        end
    end
    return nil
end

local function open_starter_guide(player, world)
    local set = parse_done(world.get_world_text(DONE_PREFIX .. player.id))
    local n = count_done(set)
    local lines = {
        "Progress: " .. n .. " / " .. #STEPS .. " starter goals completed.",
        "Complete each cozy milestone for bonus coins, tools, and farm gear!",
    }
    local rows = {}
    for i, s in ipairs(STEPS) do
        local done = set[s.id] == true
        rows[#rows + 1] = {
            label = (done and "[Done] " or ("[Step " .. i .. "] ")) .. s.title,
            value = done and "Claimed" or s.reward_label,
        }
        if not done and #lines < 3 then
            lines[#lines + 1] = "Tip: " .. s.hint
        end
    end
    world.open_window(player.id, {
        name = WINDOW,
        title = "First Week Starter Guide",
        lines = lines,
        rows = rows,
        hook = WINDOW,
        buttons = {
            { id = "journal", label = "Open Journal" },
            { id = "close", label = "Close" },
        },
    })
end

shared = shared or {}
shared.open_starter_guide = open_starter_guide
shared.starter_next_line = starter_next_line
shared.mark_starter_step = award_step

register.command("guide", "Open the First Week Starter Checklist", 0, function(player, args, world)
    open_starter_guide(player, world)
    return true
end)

register.event_command(WINDOW, function(player, event_id, params, world)
    local b = params.button or ""
    world.close_window(player.id, WINDOW)
    if b == "journal" and shared.open_journal then
        shared.open_journal(player, world)
    end
end)

-- Detect greetings with Barnaby (15) or Elder Maud (1)
register.npc_talk{
    npcs = { 1, 15 },
    talk = function(player, npc, world)
        world.set_world_text(SEEN_GREET_PREFIX .. player.id, "yes")
        award_step(player, "greet", world)
    end,
}

-- Friendly hint if a newcomer tries using the basic Hoe outside tillable maps
register.item_use{
    items = { 10 },
    use = function(item, player, slot, world)
        if player.map_id ~= HOMESTEAD_MAP and player.map_id ~= GREENHOUSE_MAP then
            world.send_message(player.id, "Head east to Homestead Row (or enter the Valley Greenhouse) to till soil!", "#FDE047")
            return true
        end
        return false
    end,
}

-- Auto-detect organic world progress every 40 ticks
register.tick{
    every = 40,
    run = function(world)
        local objs = world.objects_on_map(HOMESTEAD_MAP)
        local gh_objs = world.objects_on_map(GREENHOUSE_MAP)
        for _, p in ipairs(world.players()) do
            local set = parse_done(world.get_world_text(DONE_PREFIX .. p.id))
            local n = count_done(set)
            world.set_variable(p.id, "starter_step", n)
            if n >= #STEPS then goto next_player end

            if not set["greet"] and world.get_world_text(SEEN_GREET_PREFIX .. p.id) == "yes" then
                award_step(p, "greet", world)
            end

            if not set["claim"] or not set["plant"] or not set["water"] then
                local has_claim, has_crop, has_water = false, false, false
                for _, o in ipairs(objs) do
                    if o.owner_id == p.id then
                        if o.kind == "homestead_post" then has_claim = true end
                        if o.kind == "soil" and o.data then
                            if o.data.crop and o.data.crop ~= "" then has_crop = true end
                            local wu = tonumber(o.data.wateredUntil or "0") or 0
                            if wu > 0 or (o.data.fertilizer and o.data.fertilizer ~= "") then has_water = true end
                        end
                    end
                end
                for _, o in ipairs(gh_objs) do
                    if o.owner_id == p.id and o.kind == "soil" and o.data then
                        if o.data.crop and o.data.crop ~= "" then has_crop = true end
                        local wu = tonumber(o.data.wateredUntil or "0") or 0
                        if wu > 0 or (o.data.fertilizer and o.data.fertilizer ~= "") then has_water = true end
                    end
                end
                if not set["claim"] and has_claim then award_step(p, "claim", world) end
                if not set["plant"] and has_crop then award_step(p, "plant", world) end
                if not set["water"] and has_water then award_step(p, "water", world) end
            end

            if not set["ship_or_gh"] then
                local shipped = world.get_world_text("ship:due:" .. p.id)
                local ledger = world.get_world_text("ship:ledger:" .. p.id)
                local gh = world.get_world_text("gh:visited:" .. p.id)
                if (shipped and shipped ~= "") or (ledger and ledger ~= "") or gh == "yes" or p.map_id == GREENHOUSE_MAP then
                    award_step(p, "ship_or_gh", world)
                end
            end

            if not set["community"] then
                local helped = false
                for npc_id = 1, 5 do
                    local f = world.friendship(p.id, npc_id)
                    if f and f.points and f.points >= 45 then helped = true; break end
                end
                if not helped and shared.neighbour_score and shared.neighbour_score(world, p.id) > 0 then
                    helped = true
                end
                if helped then award_step(p, "community", world) end
            end

            ::next_player::
        end
    end,
}
