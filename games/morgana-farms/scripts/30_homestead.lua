-- Morgana Farms: Homestead Row lots, sprinklers (3x3 & 5x5 quality), rain watering, secured chests, and farmstands.

local HOMESTEAD_MAP = 2
local DAWN_PERMILLE = 250
local SPRINKLER_DAY_KEY = "sprinkler:watered_day"
local RAIN_KEY_PREFIX = "rain:watered:"
local CHEST_PREFIX = "chest:"
local CHEST_OWNER_PREFIX = "chest_owner:"
local CHEST_WINDOW = "farm_chest"
local STAND_PREFIX = "stand:"
local STAND_OWNER_PREFIX = "stand_owner:"
local STAND_WINDOW = "farm_stand"
local AWAY_PREFIX = "away:"
local POST_WINDOW = "homestead_post"
local COIN_ITEM = 2
local STAND_MAX_SLOTS = 6

local PLACEABLE_KINDS = {
    "homestead_post",
    "wood_fence",
    "farm_chest",
    "scarecrow",
    "sprinkler",
    "quality_sprinkler",
    "farm_stand",
}

register.object_gate{
    kinds = PLACEABLE_KINDS,
    check = function(info, world)
        if info.map_id ~= HOMESTEAD_MAP then
            return false, "Place homestead items on Homestead Row."
        end
        return true
    end,
}

-- Dawn sprinkler watering (3x3 for sprinkler, 5x5 for quality_sprinkler) + automatic rain watering!
register.tick{
    every = 100,
    run = function(world)
        local clock = world.clock
        if clock == nil then return end

        -- Rain waters all tilled soil on Homestead Row once per hour while raining.
        local w = world.weather(HOMESTEAD_MAP)
        if w and w.type == "RAIN" then
            local hour = math.floor(clock.time_of_day / 42)
            local rkey = RAIN_KEY_PREFIX .. clock.day .. ":" .. hour
            if world.get_world_text(rkey) == nil then
                local watered = 0
                for _, o in ipairs(world.objects_near(HOMESTEAD_MAP, 24, 18, 32)) do
                    if o.kind == "soil" then
                        world.water_soil(HOMESTEAD_MAP, o.x, o.y)
                        watered = watered + 1
                    end
                end
                world.set_world_text(rkey, "yes")
                if watered > 0 then
                    for _, p in ipairs(world.players()) do
                        if p.map_id == HOMESTEAD_MAP then
                            world.send_message(p.id, "Rain showers watered " .. watered .. " soil plot(s) on Homestead Row!", "#60A5FA")
                        end
                    end
                end
            end
        end

        if clock.time_of_day < DAWN_PERMILLE then return end
        if world.get_world_text(SPRINKLER_DAY_KEY) == tostring(clock.day) then return end
        local objs = world.objects_near(HOMESTEAD_MAP, 24, 18, 32)
        for _, o in ipairs(objs) do
            if o.kind == "sprinkler" or o.kind == "quality_sprinkler" then
                local rad = (o.kind == "quality_sprinkler") and 2 or 1
                for dx = -rad, rad do
                    for dy = -rad, rad do
                        if not (dx == 0 and dy == 0) then
                            world.water_soil(HOMESTEAD_MAP, o.x + dx, o.y + dy)
                        end
                    end
                end
            end
        end
        world.set_world_text(SPRINKLER_DAY_KEY, tostring(clock.day))
    end,
}

-- Homestead Deed Post info window (delegates to shared.open_homestead_hub when loaded)
register.object_use{
    kinds = { "homestead_post" },
    use = function(player, obj, world)
        if shared and shared.open_homestead_hub then
            shared.open_homestead_hub(player, obj, world)
            return
        end
        local owner = world.get_player(obj.owner_id or "")
        local owner_name = owner and owner.name or (obj.owner_id ~= "" and obj.owner_id or "Unknown")
        local level = (obj.data and obj.data.level) or "1"
        world.open_window(player.id, {
            name = POST_WINDOW,
            title = "Homestead Lot",
            lines = {
                "Owner: " .. owner_name .. "  (Lot Level " .. level .. ")",
                "Commands: /claim (status), /claim allow <name>, /claim deny <name>",
                "Remove your own placed pieces with /object remove while facing them.",
            },
            rows = {},
            hook = POST_WINDOW,
            buttons = { { id = "close", label = "Close" } },
        })
    end,
}

register.event_command(POST_WINDOW, function(player, event_id, params, world)
    world.close_window(player.id, POST_WINDOW)
end)

shared = shared or {}
function shared.player_farm_summary(world, player_id)
    local now = world.tick or 0
    local growing, dry, ready = 0, 0, 0
    local post_x, post_y = nil, nil
    for _, mid in ipairs({ HOMESTEAD_MAP, 9 }) do
        for _, o in ipairs(world.objects_on_map(mid)) do
            if o.owner_id == player_id then
                if mid == HOMESTEAD_MAP and o.kind == "homestead_post" then
                    post_x, post_y = o.x, o.y
                elseif o.kind == "soil" and o.data and o.data.crop and o.data.crop ~= "" then
                    growing = growing + 1
                    local wu = tonumber(o.data.wateredUntil or "0") or 0
                    if wu <= now then dry = dry + 1 end
                    local stages = o.data.stages or ""
                    local last_tick = nil
                    for num in string.gmatch(stages, "(%d+)") do
                        last_tick = tonumber(num)
                    end
                    if last_tick and now >= last_tick then
                        ready = ready + 1
                    end
                end
            end
        end
    end
    return growing, dry, ready, post_x, post_y
end

-- Scarecrow crop & sprinkler report
register.object_use{
    kinds = { "scarecrow" },
    use = function(player, obj, world)
        local near = world.objects_near(obj.map_id, obj.x, obj.y, 6)
        local soil_count, crop_count, sprinkler_count = 0, 0, 0
        for _, o in ipairs(near) do
            if o.kind == "soil" then
                soil_count = soil_count + 1
                if o.data and o.data.crop ~= nil and o.data.crop ~= "" then
                    crop_count = crop_count + 1
                end
            elseif o.kind == "sprinkler" or o.kind == "quality_sprinkler" then
                sprinkler_count = sprinkler_count + 1
            end
        end
        world.send_message(
            player.id,
            "Scarecrow watch (6-tile radius): " .. crop_count .. " crop(s) in " .. soil_count .. " tilled plot(s), " .. sprinkler_count .. " sprinkler(s).",
            "#FACC15"
        )
    end,
}

-- Shared Farm Chest (secured by owner + /claim allow, verified item counts, mail return on removal)
local function parse_chest(raw)
    local entries = {}
    if raw == nil or raw == "" then return entries end
    for id_s, amt_s in string.gmatch(raw, "(%d+):(%d+)") do
        local id, amt = tonumber(id_s), tonumber(amt_s)
        if id and amt and amt > 0 then
            entries[#entries + 1] = { id = id, amount = amt }
        end
    end
    return entries
end

local function encode_chest(entries)
    local parts = {}
    for _, e in ipairs(entries) do
        if e.amount > 0 then
            parts[#parts + 1] = e.id .. ":" .. e.amount
        end
    end
    return table.concat(parts, ",")
end

local function can_access_chest(obj, player_id, world)
    if obj == nil then return false end
    local owner = obj.owner_id or ""
    if owner == "" then return true end
    return world.claim_allows(owner, player_id)
end

local function open_chest(player, obj, world)
    if not can_access_chest(obj, player.id, world) then
        world.send_message(player.id, "That farm chest belongs to someone else.", "#F87171")
        return
    end
    if obj.owner_id and obj.owner_id ~= "" then
        world.set_world_text(CHEST_OWNER_PREFIX .. obj.id, obj.owner_id)
    end
    local entries = parse_chest(world.get_world_text(CHEST_PREFIX .. obj.id))
    local lines = { "Farm Chest - owner and /claim allow farmhands can store or take items." }
    local rows = {}
    for _, e in ipairs(entries) do
        local item = world.get_item(e.id)
        local name = item and item.name or ("Item #" .. e.id)
        rows[#rows + 1] = {
            label = "[Take] " .. name .. " x" .. e.amount,
            value = "Stored",
            action = "take:" .. obj.id .. ":" .. e.id,
        }
    end
    for _, s in ipairs(world.bag(player.id)) do
        local item = world.get_item(s.item_id)
        if item ~= nil and s.amount > 0 then
            rows[#rows + 1] = {
                label = "[Store] " .. item.name .. " x" .. s.amount,
                value = "In bag",
                action = "put:" .. obj.id .. ":" .. s.item_id .. ":" .. s.amount,
            }
        end
    end
    if #rows == 0 then
        lines[#lines + 1] = "Both the chest and your bag are empty."
    end
    local buttons = {}
    if #entries > 0 then
        buttons[#buttons + 1] = { id = "qstack:" .. obj.id, label = "Quick-Stack Matching" }
    end
    buttons[#buttons + 1] = { id = "close", label = "Close" }
    world.open_window(player.id, {
        name = CHEST_WINDOW,
        title = "Farm Chest",
        lines = lines,
        rows = rows,
        hook = CHEST_WINDOW,
        buttons = buttons,
    })
end

register.object_use{
    kinds = { "farm_chest" },
    use = function(player, obj, world)
        open_chest(player, obj, world)
    end,
}

register.event_command(CHEST_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, CHEST_WINDOW)
        return
    end
    local qstack_id = string.match(button, "^qstack:([^:]+)$")
    if qstack_id then
        local obj = world.get_object(qstack_id)
        if not can_access_chest(obj, player.id, world) then
            world.send_message(player.id, "You do not have access to that chest.", "#F87171")
            world.close_window(player.id, CHEST_WINDOW)
            return
        end
        local entries = parse_chest(world.get_world_text(CHEST_PREFIX .. qstack_id))
        local index = {}
        for _, e in ipairs(entries) do index[e.id] = e end
        local moved_total, moved_kinds = 0, 0
        for _, s in ipairs(world.bag(player.id)) do
            local target = index[s.item_id]
            if target and s.amount > 0 then
                local have = world.item_count(player.id, s.item_id)
                local take = math.min(s.amount, have)
                if take > 0 then
                    world.remove_item(player.id, s.item_id, take)
                    target.amount = target.amount + take
                    moved_total = moved_total + take
                    moved_kinds = moved_kinds + 1
                end
            end
        end
        if moved_total > 0 then
            world.set_world_text(CHEST_PREFIX .. qstack_id, encode_chest(entries))
            world.play_sound(player.id, "ui_confirm")
            world.send_message(player.id, "Quick-stacked " .. moved_total .. " item(s) across " .. moved_kinds .. " matching stack(s)!", "#86EFAC")
        else
            world.send_message(player.id, "No matching items in your bag to quick-stack.", "#93C5FD")
        end
        world.close_window(player.id, CHEST_WINDOW)
        return
    end
    local take_id, take_item = string.match(button, "^take:([^:]+):(%d+)$")
    if take_id and take_item then
        local obj = world.get_object(take_id)
        if not can_access_chest(obj, player.id, world) then
            world.send_message(player.id, "You do not have access to that chest.", "#F87171")
            world.close_window(player.id, CHEST_WINDOW)
            return
        end
        local item_id = tonumber(take_item)
        local entries = parse_chest(world.get_world_text(CHEST_PREFIX .. take_id))
        local updated = {}
        for _, e in ipairs(entries) do
            if e.id == item_id then
                world.give_item(player.id, e.id, e.amount)
            else
                updated[#updated + 1] = e
            end
        end
        world.set_world_text(CHEST_PREFIX .. take_id, encode_chest(updated))
        world.close_window(player.id, CHEST_WINDOW)
        return
    end
    local put_id, put_item, put_amt = string.match(button, "^put:([^:]+):(%d+):(%d+)$")
    if put_id and put_item and put_amt then
        local obj = world.get_object(put_id)
        if not can_access_chest(obj, player.id, world) then
            world.send_message(player.id, "You do not have access to that chest.", "#F87171")
            world.close_window(player.id, CHEST_WINDOW)
            return
        end
        local item_id, amt = tonumber(put_item), tonumber(put_amt)
        local have = item_id and world.item_count(player.id, item_id) or 0
        local store_amt = (amt and amt > 0) and math.min(amt, have) or 0
        if item_id and store_amt > 0 then
            world.remove_item(player.id, item_id, store_amt)
            if obj and obj.owner_id and obj.owner_id ~= "" then
                world.set_world_text(CHEST_OWNER_PREFIX .. put_id, obj.owner_id)
            end
            local entries = parse_chest(world.get_world_text(CHEST_PREFIX .. put_id))
            local merged = false
            for _, e in ipairs(entries) do
                if e.id == item_id then
                    e.amount = e.amount + store_amt
                    merged = true
                    break
                end
            end
            if not merged then
                entries[#entries + 1] = { id = item_id, amount = store_amt }
            end
            world.set_world_text(CHEST_PREFIX .. put_id, encode_chest(entries))
        end
        world.close_window(player.id, CHEST_WINDOW)
        return
    end
    world.close_window(player.id, CHEST_WINDOW)
end)

-- Roadside Farmstand (owner-verified take/put, verified item counts, mail return on removal)
local function parse_stand(raw)
    local entries = {}
    if raw == nil or raw == "" then return entries end
    for id_s, amt_s, price_s in string.gmatch(raw, "(%d+):(%d+):(%d+)") do
        local id, amt, price = tonumber(id_s), tonumber(amt_s), tonumber(price_s)
        if id and amt and price and amt > 0 and price > 0 then
            entries[#entries + 1] = { id = id, amount = amt, price = price }
        end
    end
    return entries
end

local function encode_stand(entries)
    local parts = {}
    for _, e in ipairs(entries) do
        if e.amount > 0 and e.price > 0 then
            parts[#parts + 1] = e.id .. ":" .. e.amount .. ":" .. e.price
        end
    end
    return table.concat(parts, ",")
end

local function append_away(world, char_id, note)
    local cur = world.get_world_text(AWAY_PREFIX .. char_id)
    local next_val = (cur == nil or cur == "") and note or (cur .. " • " .. note)
    if #next_val > 1800 then next_val = string.sub(next_val, 1, 1800) .. "..." end
    world.set_world_text(AWAY_PREFIX .. char_id, next_val)
end

shared = shared or {}
shared.append_away = append_away

local function open_stand(player, obj, world)
    local is_owner = (obj.owner_id == player.id)
    if obj.owner_id and obj.owner_id ~= "" then
        world.set_world_text(STAND_OWNER_PREFIX .. obj.id, obj.owner_id)
    end
    local entries = parse_stand(world.get_world_text(STAND_PREFIX .. obj.id))
    local lines = {
        is_owner
            and "Your Roadside Farmstand - stock up to 6 stacks for neighbours to buy."
            or "Roadside Farmstand - buy fresh produce directly from your neighbour.",
    }
    local rows = {}
    for idx, e in ipairs(entries) do
        local item = world.get_item(e.id)
        local name = item and item.name or ("Item #" .. e.id)
        local total = e.amount * e.price
        if is_owner then
            rows[#rows + 1] = {
                label = "[Take Back] " .. name .. " x" .. e.amount,
                value = total .. " coins",
                action = "take:" .. obj.id .. ":" .. idx,
            }
        else
            rows[#rows + 1] = {
                label = "[Buy] " .. name .. " x" .. e.amount,
                value = total .. " coins",
                action = "buy:" .. obj.id .. ":" .. idx,
            }
        end
    end
    if is_owner and #entries < STAND_MAX_SLOTS then
        for _, s in ipairs(world.bag(player.id)) do
            local item = world.get_item(s.item_id)
            if item ~= nil and (item.type == "MATERIAL" or item.type == "CONSUMABLE") and item.price > 0 and s.amount > 0 then
                rows[#rows + 1] = {
                    label = "[List] " .. item.name .. " x" .. s.amount,
                    value = item.price .. "c each",
                    action = "put:" .. obj.id .. ":" .. s.item_id .. ":" .. s.amount .. ":" .. item.price,
                }
            end
        end
    end
    if #rows == 0 then
        lines[#lines + 1] = is_owner and "Nothing stocked and no sellable goods in your bag." or "This stand is currently sold out."
    end
    world.open_window(player.id, {
        name = STAND_WINDOW,
        title = "Roadside Farmstand",
        lines = lines,
        rows = rows,
        hook = STAND_WINDOW,
        buttons = { { id = "close", label = "Close" } },
    })
end

register.object_use{
    kinds = { "farm_stand" },
    use = function(player, obj, world)
        open_stand(player, obj, world)
    end,
}

register.event_command(STAND_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, STAND_WINDOW)
        return
    end
    local take_id, take_idx = string.match(button, "^take:([^:]+):(%d+)$")
    if take_id and take_idx then
        local obj = world.get_object(take_id)
        if obj == nil or obj.owner_id ~= player.id then
            world.send_message(player.id, "Only the stand owner can take items back.", "#F87171")
            world.close_window(player.id, STAND_WINDOW)
            return
        end
        local idx = tonumber(take_idx)
        local entries = parse_stand(world.get_world_text(STAND_PREFIX .. take_id))
        local target = entries[idx]
        if target ~= nil then
            world.give_item(player.id, target.id, target.amount)
            table.remove(entries, idx)
            world.set_world_text(STAND_PREFIX .. take_id, encode_stand(entries))
        end
        world.close_window(player.id, STAND_WINDOW)
        return
    end
    local buy_id, buy_idx = string.match(button, "^buy:([^:]+):(%d+)$")
    if buy_id and buy_idx then
        local idx = tonumber(buy_idx)
        local obj = world.get_object(buy_id)
        local entries = parse_stand(world.get_world_text(STAND_PREFIX .. buy_id))
        local target = entries[idx]
        if obj ~= nil and target ~= nil then
            local total = target.amount * target.price
            if world.item_count(player.id, COIN_ITEM) < total then
                world.send_message(player.id, "You need " .. total .. " coins to buy that.", "#F87171")
            else
                world.remove_item(player.id, COIN_ITEM, total)
                world.give_item(player.id, target.id, target.amount)
                table.remove(entries, idx)
                world.set_world_text(STAND_PREFIX .. buy_id, encode_stand(entries))
                local item = world.get_item(target.id)
                local item_name = item and item.name or ("Item #" .. target.id)
                local sale_note = player.name .. " bought " .. item_name .. " x" .. target.amount .. " for " .. total .. " coins"
                if obj.owner_id ~= nil and obj.owner_id ~= "" then
                    if world.get_player(obj.owner_id) ~= nil then
                        world.give_item(obj.owner_id, COIN_ITEM, total)
                        world.play_sound(obj.owner_id, "coin")
                        world.send_message(obj.owner_id, "Farmstand sale: " .. sale_note .. ".", "#FACC15")
                    else
                        world.send_mail(obj.owner_id, "Thistledown Market", "Farmstand sale", sale_note .. ".", COIN_ITEM, total)
                        append_away(world, obj.owner_id, sale_note)
                    end
                end
                world.play_sound(player.id, "coin")
                world.send_message(player.id, "Bought " .. item_name .. " x" .. target.amount .. " for " .. total .. " coins.", "#A3E635")
            end
        end
        world.close_window(player.id, STAND_WINDOW)
        return
    end
    local put_id, put_rest = string.match(button, "^put:([^:]+):(.*)$")
    local put_item, put_amt, put_price
    if put_rest then
        local parts = {}
        for part in string.gmatch(put_rest, "[^:]+") do parts[#parts + 1] = part end
        if #parts == 3 then put_item, put_amt, put_price = parts[1], parts[2], parts[3] end
    end
    if put_id and put_item and put_amt and put_price then
        local obj = world.get_object(put_id)
        if obj == nil or obj.owner_id ~= player.id then
            world.send_message(player.id, "Only the stand owner can stock this stand.", "#F87171")
            world.close_window(player.id, STAND_WINDOW)
            return
        end
        local item_id, amt, price = tonumber(put_item), tonumber(put_amt), tonumber(put_price)
        local item_def = item_id and world.get_item(item_id)
        local have = item_id and world.item_count(player.id, item_id) or 0
        local list_amt = (amt and amt > 0) and math.min(amt, have) or 0
        local unit_price = (item_def and item_def.price > 0) and item_def.price or price
        local entries = parse_stand(world.get_world_text(STAND_PREFIX .. put_id))
        if item_id and list_amt > 0 and unit_price and unit_price > 0 and #entries < STAND_MAX_SLOTS then
            world.remove_item(player.id, item_id, list_amt)
            world.set_world_text(STAND_OWNER_PREFIX .. put_id, player.id)
            entries[#entries + 1] = { id = item_id, amount = list_amt, price = unit_price }
            world.set_world_text(STAND_PREFIX .. put_id, encode_stand(entries))
        end
        world.close_window(player.id, STAND_WINDOW)
        return
    end
    world.close_window(player.id, STAND_WINDOW)
end)

-- Deliver "While You Were Away" summaries + return items from any removed chests/farmstands by mail
register.tick{
    every = 40,
    run = function(world)
        for _, p in ipairs(world.players()) do
            local note = world.get_world_text(AWAY_PREFIX .. p.id)
            if note ~= nil and note ~= "" then
                world.send_message(p.id, "While you were away: " .. note, "#FACC15")
                world.set_world_text(AWAY_PREFIX .. p.id, nil)
            end
        end
        -- Removed chest recovery
        for _, key in ipairs(world.world_text_keys(CHEST_PREFIX)) do
            local obj_id = string.sub(key, #CHEST_PREFIX + 1)
            local raw = world.get_world_text(key)
            if raw ~= nil and raw ~= "" and world.get_object(obj_id) == nil then
                local owner = world.get_world_text(CHEST_OWNER_PREFIX .. obj_id)
                if owner and owner ~= "" then
                    for _, e in ipairs(parse_chest(raw)) do
                        world.send_mail(owner, "Homestead Lost & Found", "From your removed Farm Chest", "Returned when your chest was taken down.", e.id, e.amount)
                    end
                end
                world.set_world_text(key, nil)
                world.set_world_text(CHEST_OWNER_PREFIX .. obj_id, nil)
            end
        end
        -- Removed farmstand recovery
        for _, key in ipairs(world.world_text_keys(STAND_PREFIX)) do
            local obj_id = string.sub(key, #STAND_PREFIX + 1)
            local raw = world.get_world_text(key)
            if raw ~= nil and raw ~= "" and world.get_object(obj_id) == nil then
                local owner = world.get_world_text(STAND_OWNER_PREFIX .. obj_id)
                if owner and owner ~= "" then
                    for _, e in ipairs(parse_stand(raw)) do
                        world.send_mail(owner, "Thistledown Market", "From your removed Farmstand", "Returned when your farmstand was taken down.", e.id, e.amount)
                    end
                end
                world.set_world_text(key, nil)
                world.set_world_text(STAND_OWNER_PREFIX .. obj_id, nil)
            end
        end
    end,
}
