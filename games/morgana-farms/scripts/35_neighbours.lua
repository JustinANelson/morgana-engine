-- Morgana Farms: Cozy multiplayer FarmVille neighbours, farm visits, guestbook,
-- co-op helpers, lot expansion, daily gifts, and friendly emotes.

local HOMESTEAD_MAP = 2
local COIN_ITEM = 2
local TIMBER_ITEM = 72
local POST_KIND = "homestead_post"

local OWNER_NAME_PREFIX = "farm:owner_name:"
local FARM_NAME_PREFIX = "farm:name:"
local GUESTBOOK_PREFIX = "farm:gb:"
local WATERED_PREFIX = "nbr:watered:"
local GIFTED_PREFIX = "nbr:gifted:"
local SCORE_PREFIX = "nbr:score:"
local STAND_PREFIX = "stand:"

local HUB_WIN = "homestead_hub"
local DIR_WIN = "neighbours_dir"
local GB_WIN = "farm_guestbook"
local HELPERS_WIN = "farm_helpers"

local LOT_LEVEL_2_COINS = 1500
local LOT_LEVEL_2_TIMBER = 20
local LOT_LEVEL_1_RADIUS = 5
local LOT_LEVEL_2_RADIUS = 7
local MIN_CLAIM_SPACING = 2
local MAX_HELP_WATER = 12
local MAX_GUESTBOOK = 6

local SEASON_GIFTS = {
    Spring = { item = 23, qty = 2, label = "2 Strawberry Seeds" },
    Summer = { item = 25, qty = 2, label = "2 Blueberry Seeds" },
    Fall   = { item = 28, qty = 2, label = "2 Pumpkin Seeds" },
    Winter = { item = 128, qty = 2, label = "2 Rich Compost" },
}

local GUESTBOOK_PRESETS = {
    "Lovely garden layout!",
    "Your animals are adorable!",
    "Coziest farm on the Row!",
    "Thanks for the fresh produce!",
    "Happy harvesting, neighbour!",
}

local EMOTES = {
    wave  = { float = "*wave*",  color = "#93C5FD", msg = "waves warmly to everyone nearby." },
    heart = { float = "<3",      color = "#F472B6", msg = "sends a cozy heart!" },
    cheer = { float = "Hooray!", color = "#FACC15", msg = "cheers for a great harvest!" },
}

local function split(text, sep)
    local out = {}
    if text == nil or text == "" then return out end
    local pos = 1
    while true do
        local at = string.find(text, sep, pos, true)
        if at == nil then
            out[#out + 1] = string.sub(text, pos)
            return out
        end
        out[#out + 1] = string.sub(text, pos, at - 1)
        pos = at + #sep
    end
end

local function trim(s)
    if s == nil then return "" end
    local a = string.find(s, "%S")
    if a == nil then return "" end
    local b = #s
    while b > a and string.sub(s, b, b) == " " do b = b - 1 end
    return string.sub(s, a, b)
end

local function copy_table(src)
    local out = {}
    if src ~= nil then
        for k, v in pairs(src) do out[k] = v end
    end
    return out
end

local function today(world)
    local c = world.clock
    return (c and c.day) or 1, (c and c.season) or "Spring"
end

local function owner_display_name(world, owner_id)
    if owner_id == nil or owner_id == "" then return "Neighbour" end
    local p = world.get_player(owner_id)
    if p and p.name and p.name ~= "" then return p.name end
    local saved = world.get_world_text(OWNER_NAME_PREFIX .. owner_id)
    if saved and saved ~= "" then return saved end
    return "Neighbour"
end

local function farm_title(world, owner_id)
    local custom = world.get_world_text(FARM_NAME_PREFIX .. owner_id)
    if custom and custom ~= "" then return custom end
    return owner_display_name(world, owner_id) .. "'s Homestead"
end

local function claim_level(post)
    local lvl = tonumber((post.data and post.data.level) or "1") or 1
    return lvl >= 2 and 2 or 1
end

local function claim_radius(post)
    return claim_level(post) >= 2 and LOT_LEVEL_2_RADIUS or LOT_LEVEL_1_RADIUS
end

local function scan_farm_stats(world, post)
    local now = world.tick or 0
    local stats = { soil = 0, dry_soil = 0, crops = 0, homes = 0, stands_stocked = 0, dry_tiles = {} }
    local near = world.objects_near(HOMESTEAD_MAP, post.x, post.y, claim_radius(post))
    for _, o in ipairs(near) do
        if o.kind == "soil" then
            stats.soil = stats.soil + 1
            local has_crop = o.data and o.data.crop ~= nil and o.data.crop ~= ""
            if has_crop then stats.crops = stats.crops + 1 end
            local wuntil = tonumber((o.data and o.data.wateredUntil) or "0") or 0
            if wuntil <= now then
                stats.dry_soil = stats.dry_soil + 1
                stats.dry_tiles[#stats.dry_tiles + 1] = { x = o.x, y = o.y, crop = has_crop }
            end
        elseif o.kind == "coop" or o.kind == "barn" then
            stats.homes = stats.homes + 1
        elseif o.kind == "farm_stand" then
            local raw = world.get_world_text(STAND_PREFIX .. o.id)
            if raw ~= nil and raw ~= "" then stats.stands_stocked = stats.stands_stocked + 1 end
        end
    end
    table.sort(stats.dry_tiles, function(a, b)
        if a.crop ~= b.crop then return a.crop end
        if a.y ~= b.y then return a.y < b.y end
        return a.x < b.x
    end)
    return stats
end

local function all_posts(world)
    local out = {}
    for _, o in ipairs(world.objects_on_map(HOMESTEAD_MAP)) do
        if o.kind == POST_KIND and o.owner_id and o.owner_id ~= "" then
            out[#out + 1] = o
        end
    end
    table.sort(out, function(a, b)
        if a.y ~= b.y then return a.y < b.y end
        return a.x < b.x
    end)
    return out
end

local function find_post_for(world, owner_id)
    for _, o in ipairs(all_posts(world)) do
        if o.owner_id == owner_id then return o end
    end
    return nil
end

local function guestbook_entries(world, owner_id)
    local raw = world.get_world_text(GUESTBOOK_PREFIX .. owner_id)
    if raw == nil or raw == "" then return {} end
    local out = {}
    for _, part in ipairs(split(raw, "|")) do
        if part ~= "" then out[#out + 1] = part end
    end
    return out
end

local function save_guestbook_entry(world, owner_id, author, msg)
    local clean_author = string.gsub(author or "Friend", "[|;,\n\r]", "")
    local clean_msg = string.gsub(msg or "", "[|;,\n\r]", "")
    local list = guestbook_entries(world, owner_id)
    list[#list + 1] = clean_author .. ": " .. clean_msg
    while #list > MAX_GUESTBOOK do table.remove(list, 1) end
    world.set_world_text(GUESTBOOK_PREFIX .. owner_id, table.concat(list, "|"))
end

local function neighbour_score(world, player_id)
    return tonumber(world.get_world_text(SCORE_PREFIX .. player_id) or "0") or 0
end

local function notify_farm_owner(world, owner_id, msg)
    if owner_id == nil or owner_id == "" then return end
    if world.get_player(owner_id) ~= nil then
        world.send_message(owner_id, msg, "#F9A8D4")
    elseif shared and shared.append_away then
        shared.append_away(world, owner_id, msg)
    end
end

local function award_neighbour_help(world, visitor, coins, xp, pts, reason_text)
    local cur = neighbour_score(world, visitor.id)
    local next_score = cur + (pts or 1)
    world.set_world_text(SCORE_PREFIX .. visitor.id, tostring(next_score))
    world.set_variable(visitor.id, "neighbour_points", next_score)
    if coins and coins > 0 then world.give_item(visitor.id, COIN_ITEM, coins) end
    if xp and xp > 0 then world.award_xp(visitor.id, xp) end
    local parts = {}
    if coins and coins > 0 then parts[#parts + 1] = "+" .. coins .. "c" end
    if xp and xp > 0 then parts[#parts + 1] = "+" .. xp .. " XP" end
    if pts and pts > 0 then parts[#parts + 1] = "+" .. pts .. " Neighbour pt" end
    world.send_message(visitor.id, reason_text .. " (" .. table.concat(parts, ", ") .. ")", "#86EFAC")
end

local function top_neighbours(world, limit)
    local list = {}
    for _, key in ipairs(world.world_text_keys(SCORE_PREFIX)) do
        local cid = string.sub(key, #SCORE_PREFIX + 1)
        local score = tonumber(world.get_world_text(key) or "0") or 0
        if score > 0 then
            list[#list + 1] = { id = cid, name = owner_display_name(world, cid), score = score }
        end
    end
    table.sort(list, function(a, b)
        if a.score ~= b.score then return a.score > b.score end
        return a.name < b.name
    end)
    local out = {}
    local cap = math.min(limit or 3, #list)
    for i = 1, cap do out[i] = list[i] end
    return out
end

local function warp_to_post(player, post, world)
    local candidates = {
        { post.x, post.y + 1 },
        { post.x, post.y - 1 },
        { post.x + 1, post.y },
        { post.x - 1, post.y },
    }
    for _, c in ipairs(candidates) do
        if world.is_walkable(HOMESTEAD_MAP, c[1], c[2]) then
            world.warp_player(player.id, HOMESTEAD_MAP, c[1], c[2])
            return true
        end
    end
    world.warp_player(player.id, HOMESTEAD_MAP, post.x, post.y + 1)
    return true
end

local function do_emote(player, kind, world)
    local e = EMOTES[kind]
    if not e then return end
    local p = world.get_player(player.id) or player
    world.play_sound(p.id, "ui_confirm")
    world.floating_text(p.map_id, p.x, p.y, e.float, "info", e.color)
    for _, other in ipairs(world.players_on_map(p.map_id)) do
        world.send_message(other.id, p.name .. " " .. e.msg, e.color)
    end
end

local function can_expand_lot(world, post)
    local target = LOT_LEVEL_2_RADIUS
    for _, other in ipairs(all_posts(world)) do
        if other.id ~= post.id then
            local dist = math.max(math.abs(other.x - post.x), math.abs(other.y - post.y))
            local needed = target + claim_radius(other) + MIN_CLAIM_SPACING
            if dist <= needed then
                return false, "Too close to " .. owner_display_name(world, other.owner_id) .. "'s homestead to expand."
            end
        end
    end
    return true
end

-- ---- Windows ---------------------------------------------------------------------------------------------------------------

local function open_homestead_hub(player, obj, world)
    local owner_id = obj.owner_id or ""
    if owner_id ~= "" and player.id == owner_id then
        world.set_world_text(OWNER_NAME_PREFIX .. owner_id, player.name)
    end
    local day = today(world)
    local is_owner = (owner_id == player.id)
    local lvl = claim_level(obj)
    local size_label = (lvl >= 2) and "15x15" or "11x11"
    local stats = scan_farm_stats(world, obj)
    local title = farm_title(world, owner_id)

    local lines = {
        "Owner: " .. owner_display_name(world, owner_id) .. "  |  Lot Level " .. lvl .. " (" .. size_label .. ")",
        "Farm: " .. stats.crops .. " crop(s), " .. stats.dry_soil .. " dry plot(s), " .. stats.homes .. " coop/barn(s)"
            .. (stats.stands_stocked > 0 and ("  |  " .. stats.stands_stocked .. " stocked stand(s)") or ""),
    }
    local entries = guestbook_entries(world, owner_id)
    if #entries > 0 then
        lines[#lines + 1] = "Guestbook:"
        local start_idx = math.max(1, #entries - 2)
        for i = start_idx, #entries do
            lines[#lines + 1] = "  " .. entries[i]
        end
    else
        lines[#lines + 1] = "Guestbook: No notes yet - leave a cozy cheer!"
    end

    local buttons = {}
    if is_owner then
        lines[#lines + 1] = "Tip: /farmname <name> renames your farm. /claim allow <name> adds helpers."
        buttons[#buttons + 1] = { id = "helpers:" .. obj.id, label = "Co-op Helpers" }
        if lvl < 2 then
            local coins = world.item_count(player.id, COIN_ITEM)
            local timber = world.item_count(player.id, TIMBER_ITEM)
            buttons[#buttons + 1] = {
                id = "expand:" .. obj.id,
                label = "Expand 15x15 (1500c + 20 Timber)",
                enabled = coins >= LOT_LEVEL_2_COINS and timber >= LOT_LEVEL_2_TIMBER,
            }
        end
    else
        local wkey = WATERED_PREFIX .. day .. ":" .. player.id .. ":" .. owner_id
        local gkey = GIFTED_PREFIX .. day .. ":" .. player.id .. ":" .. owner_id
        local watered_today = world.get_world_text(wkey) == "yes"
        local gifted_today = world.get_world_text(gkey) == "yes"
        buttons[#buttons + 1] = {
            id = "help_water:" .. obj.id,
            label = watered_today and "Watered Today" or "Help Water (+25c)",
            enabled = (not watered_today) and stats.dry_soil > 0,
        }
        buttons[#buttons + 1] = {
            id = "send_gift:" .. obj.id,
            label = gifted_today and "Gift Sent Today" or "Send Gift (+10c)",
            enabled = not gifted_today,
        }
        buttons[#buttons + 1] = { id = "gb_menu:" .. obj.id, label = "Sign Guestbook" }
    end
    buttons[#buttons + 1] = { id = "open_dir", label = "All Neighbours" }
    buttons[#buttons + 1] = { id = "close", label = "Close" }

    world.open_window(player.id, {
        name = HUB_WIN,
        title = title,
        lines = lines,
        rows = {},
        hook = HUB_WIN,
        buttons = buttons,
    })
end

local function open_guestbook_menu(player, obj, world)
    local rows = {}
    for i, msg in ipairs(GUESTBOOK_PRESETS) do
        rows[#rows + 1] = { label = msg, value = "Sign", action = "sign:" .. obj.id .. ":" .. i }
    end
    world.open_window(player.id, {
        name = GB_WIN,
        title = "Sign Guestbook - " .. farm_title(world, obj.owner_id),
        lines = { "Pick a cozy message to leave on the welcome sign:" },
        rows = rows,
        hook = GB_WIN,
        buttons = { { id = "close", label = "Cancel" } },
    })
end

local function allowed_id_set(obj)
    local set = {}
    local raw = obj.data and obj.data.allow or ""
    for _, id in ipairs(split(raw, ",")) do
        if id ~= "" then set[id] = true end
    end
    return set
end

local function open_helpers_menu(player, obj, world)
    if obj.owner_id ~= player.id then
        world.send_message(player.id, "Only the farm owner can manage co-op helpers.", "#F87171")
        return
    end
    local allowed = allowed_id_set(obj)
    local rows = {}
    for id, _ in pairs(allowed) do
        rows[#rows + 1] = {
            label = "[Remove] " .. owner_display_name(world, id),
            value = "Helper",
            action = "remove:" .. obj.id .. ":" .. id,
        }
    end
    for _, p in ipairs(world.players()) do
        if p.id ~= player.id and not allowed[p.id] then
            rows[#rows + 1] = {
                label = "[Allow] " .. p.name,
                value = "Online",
                action = "add:" .. obj.id .. ":" .. p.id,
            }
        end
    end
    local lines = {
        "Co-op helpers can plant, harvest, place items, open chests & tend animals on your lot.",
    }
    if #rows == 0 then
        lines[#lines + 1] = "No helpers added and no other neighbours online right now."
        lines[#lines + 1] = "You can also type /claim allow <name> anytime."
    end
    world.open_window(player.id, {
        name = HELPERS_WIN,
        title = "Co-op Helpers",
        lines = lines,
        rows = rows,
        hook = HELPERS_WIN,
        buttons = { { id = "close", label = "Done" } },
    })
end

local function open_neighbours(player, world)
    local posts = all_posts(world)
    local my_post = nil
    local rows = {}
    local day = today(world)
    local my_score = neighbour_score(world, player.id)

    for _, post in ipairs(posts) do
        if post.owner_id == player.id then
            my_post = post
        else
            local online = world.get_player(post.owner_id) ~= nil
            local stats = scan_farm_stats(world, post)
            local tags = {}
            if stats.dry_soil > 0 then tags[#tags + 1] = stats.dry_soil .. " dry" end
            if stats.stands_stocked > 0 then tags[#tags + 1] = "Stand" end
            if world.get_world_text(WATERED_PREFIX .. day .. ":" .. player.id .. ":" .. post.owner_id) == "yes" then
                tags[#tags + 1] = "Helped"
            end
            if world.get_world_text(GIFTED_PREFIX .. day .. ":" .. player.id .. ":" .. post.owner_id) == "yes" then
                tags[#tags + 1] = "Gifted"
            end
            local badge = online and " [Online]" or ""
            rows[#rows + 1] = {
                label = farm_title(world, post.owner_id) .. badge,
                value = (#tags > 0) and table.concat(tags, " | ") or "Cozy",
                action = "visit:" .. post.id,
            }
        end
    end

    local lines = {
        "Visit neighbours to help water dry plots (+25c), send daily gifts (+10c), pet animals & sign guestbooks!",
        "Your Good Neighbour Points: " .. my_score,
    }
    if #rows == 0 then
        lines[#lines + 1] = "No neighbour homesteads claimed on Homestead Row yet - invite a friend!"
    end

    local buttons = {
        { id = "my_farm", label = "My Farm", enabled = my_post ~= nil },
        { id = "emote:wave", label = "Wave" },
        { id = "emote:heart", label = "Heart <3" },
        { id = "emote:cheer", label = "Cheer" },
        { id = "close", label = "Close" },
    }
    world.open_window(player.id, {
        name = DIR_WIN,
        title = "Thistledown Neighbours",
        lines = lines,
        rows = rows,
        hook = DIR_WIN,
        buttons = buttons,
    })
end

-- ---- Event handlers --------------------------------------------------------------------------------------------------------

register.event_command(HUB_WIN, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, HUB_WIN)
        return
    end
    if b == "open_dir" then
        world.close_window(player.id, HUB_WIN)
        open_neighbours(player, world)
        return
    end
    local sep = string.find(b, ":", 1, true)
    if not sep then world.close_window(player.id, HUB_WIN); return end
    local act = string.sub(b, 1, sep - 1)
    local obj_id = string.sub(b, sep + 1)
    local obj = world.get_object(obj_id)
    if not obj then
        world.close_window(player.id, HUB_WIN)
        return
    end
    local day, season = today(world)

    if act == "help_water" and obj.owner_id ~= player.id then
        local wkey = WATERED_PREFIX .. day .. ":" .. player.id .. ":" .. obj.owner_id
        if world.get_world_text(wkey) == "yes" then
            world.send_message(player.id, "You already helped water this farm today!", "#FACC15")
            world.close_window(player.id, HUB_WIN)
            return
        end
        local stats = scan_farm_stats(world, obj)
        local watered = 0
        for i = 1, math.min(MAX_HELP_WATER, #stats.dry_tiles) do
            local tile = stats.dry_tiles[i]
            world.water_soil(HOMESTEAD_MAP, tile.x, tile.y)
            watered = watered + 1
        end
        if watered == 0 then
            world.send_message(player.id, "All plots here are already happily watered!", "#93C5FD")
            world.close_window(player.id, HUB_WIN)
            return
        end
        world.set_world_text(wkey, "yes")
        world.play_sound(player.id, "water")
        world.floating_text(HOMESTEAD_MAP, obj.x, obj.y, "Watered " .. watered .. "!", "info", "#60A5FA")
        award_neighbour_help(world, player, 25, 15, 1, "Helped water " .. watered .. " plot(s) at " .. farm_title(world, obj.owner_id) .. "!")
        notify_farm_owner(world, obj.owner_id, player.name .. " visited your farm and watered " .. watered .. " dry plot(s)!")
        world.close_window(player.id, HUB_WIN)
    elseif act == "send_gift" and obj.owner_id ~= player.id then
        local gkey = GIFTED_PREFIX .. day .. ":" .. player.id .. ":" .. obj.owner_id
        if world.get_world_text(gkey) == "yes" then
            world.send_message(player.id, "You already sent this neighbour a care basket today!", "#FACC15")
            world.close_window(player.id, HUB_WIN)
            return
        end
        local gift = SEASON_GIFTS[season] or SEASON_GIFTS.Spring
        world.set_world_text(gkey, "yes")
        world.send_mail(
            obj.owner_id,
            player.name,
            "Daily Neighbour Gift",
            player.name .. " dropped off a cozy " .. season .. " care basket: " .. gift.label .. "!",
            gift.item,
            gift.qty
        )
        world.play_sound(player.id, "ui_confirm")
        world.floating_text(HOMESTEAD_MAP, obj.x, obj.y, "Gift Sent!", "info", "#F472B6")
        award_neighbour_help(world, player, 10, 10, 1, "Sent " .. gift.label .. " to " .. owner_display_name(world, obj.owner_id) .. "!")
        notify_farm_owner(world, obj.owner_id, player.name .. " mailed you a " .. season .. " care basket (" .. gift.label .. ")!")
        world.close_window(player.id, HUB_WIN)
    elseif act == "gb_menu" then
        world.close_window(player.id, HUB_WIN)
        open_guestbook_menu(player, obj, world)
    elseif act == "helpers" then
        world.close_window(player.id, HUB_WIN)
        open_helpers_menu(player, obj, world)
    elseif act == "expand" and obj.owner_id == player.id then
        if claim_level(obj) >= 2 then
            world.send_message(player.id, "Your homestead is already expanded to 15x15!", "#FACC15")
            world.close_window(player.id, HUB_WIN)
            return
        end
        if world.item_count(player.id, COIN_ITEM) < LOT_LEVEL_2_COINS or world.item_count(player.id, TIMBER_ITEM) < LOT_LEVEL_2_TIMBER then
            world.send_message(player.id, "Need 1,500 Coins and 20 Timber Log to expand.", "#F87171")
            world.close_window(player.id, HUB_WIN)
            return
        end
        local ok, reason = can_expand_lot(world, obj)
        if not ok then
            world.send_message(player.id, reason, "#F87171")
            world.close_window(player.id, HUB_WIN)
            return
        end
        world.remove_item(player.id, COIN_ITEM, LOT_LEVEL_2_COINS)
        world.remove_item(player.id, TIMBER_ITEM, LOT_LEVEL_2_TIMBER)
        local ndata = copy_table(obj.data)
        ndata.level = "2"
        world.set_object_data(obj.id, ndata)
        world.play_sound(player.id, "level_up")
        world.floating_text(HOMESTEAD_MAP, obj.x, obj.y, "Expanded 15x15!", "info", "#FACC15")
        world.send_message(player.id, "Your homestead lot expanded to 15x15 (220 piece cap)!", "#86EFAC")
        world.close_window(player.id, HUB_WIN)
    else
        world.close_window(player.id, HUB_WIN)
    end
end)

register.event_command(GB_WIN, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, GB_WIN)
        return
    end
    if string.sub(b, 1, 5) == "sign:" then
        local parts = split(string.sub(b, 6), ":")
        if #parts == 2 then
            local obj = world.get_object(parts[1])
            local msg = GUESTBOOK_PRESETS[tonumber(parts[2]) or 0]
            if obj and msg then
                save_guestbook_entry(world, obj.owner_id, player.name, msg)
                world.play_sound(player.id, "ui_confirm")
                world.floating_text(HOMESTEAD_MAP, obj.x, obj.y, "Signed! <3", "info", "#F472B6")
                world.send_message(player.id, "Signed " .. farm_title(world, obj.owner_id) .. "'s guestbook!", "#F9A8D4")
                notify_farm_owner(world, obj.owner_id, player.name .. " signed your guestbook: \"" .. msg .. "\"")
            end
        end
    end
    world.close_window(player.id, GB_WIN)
end)

register.event_command(HELPERS_WIN, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, HELPERS_WIN)
        return
    end
    local parts = split(b, ":")
    if #parts == 3 then
        local act, obj_id, target_id = parts[1], parts[2], parts[3]
        local obj = world.get_object(obj_id)
        if obj and obj.owner_id == player.id then
            local set = allowed_id_set(obj)
            if act == "add" then
                set[target_id] = true
                world.play_sound(player.id, "ui_confirm")
                world.send_message(player.id, "Added " .. owner_display_name(world, target_id) .. " as a co-op helper!", "#86EFAC")
                notify_farm_owner(world, target_id, player.name .. " invited you to help on " .. farm_title(world, player.id) .. "!")
            elseif act == "remove" then
                set[target_id] = nil
                world.play_sound(player.id, "ui_click")
                world.send_message(player.id, "Removed " .. owner_display_name(world, target_id) .. " from co-op helpers.", "#FACC15")
            end
            local list = {}
            for id, _ in pairs(set) do list[#list + 1] = id end
            table.sort(list)
            local ndata = copy_table(obj.data)
            if #list > 0 then
                ndata.allow = table.concat(list, ",")
            else
                ndata.allow = nil
            end
            world.set_object_data(obj.id, ndata)
        end
    end
    world.close_window(player.id, HELPERS_WIN)
end)

register.event_command(DIR_WIN, function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, DIR_WIN)
        return
    end
    if b == "my_farm" then
        local mine = find_post_for(world, player.id)
        world.close_window(player.id, DIR_WIN)
        if mine then
            world.play_sound(player.id, "door")
            warp_to_post(player, mine, world)
            world.send_message(player.id, "Welcome back to " .. farm_title(world, player.id) .. "!", "#86EFAC")
        end
        return
    end
    if string.sub(b, 1, 6) == "emote:" then
        do_emote(player, string.sub(b, 7), world)
        world.close_window(player.id, DIR_WIN)
        return
    end
    if string.sub(b, 1, 6) == "visit:" then
        local post = world.get_object(string.sub(b, 7))
        world.close_window(player.id, DIR_WIN)
        if post and post.kind == POST_KIND then
            world.play_sound(player.id, "door")
            warp_to_post(player, post, world)
            world.send_message(player.id, "Visiting " .. farm_title(world, post.owner_id) .. "! Tap the Deed Post to help water or send a gift.", "#F9A8D4")
        end
        return
    end
    world.close_window(player.id, DIR_WIN)
end)

-- ---- Commands --------------------------------------------------------------------------------------------------------------

register.command("neighbours", "Open the Thistledown Neighbours directory", 0, function(player, args, world)
    open_neighbours(player, world)
    return true
end)

register.command("neighbors", "Open the Thistledown Neighbours directory", 0, function(player, args, world)
    open_neighbours(player, world)
    return true
end)

register.command("farmname", "Name your homestead: /farmname <name>", 0, function(player, args, world)
    local raw = (type(args) == "table") and table.concat(args, " ") or tostring(args or "")
    local clean = trim(string.gsub(raw, "[|;,\n\r]", ""))
    if clean == "" then
        world.send_message(player.id, "Current name: " .. farm_title(world, player.id) .. ". Usage: /farmname <name>", "#FACC15")
        return true
    end
    if #clean > 28 then clean = string.sub(clean, 1, 28) end
    world.set_world_text(FARM_NAME_PREFIX .. player.id, clean)
    world.play_sound(player.id, "ui_confirm")
    world.send_message(player.id, "Your homestead is now named \"" .. clean .. "\"!", "#86EFAC")
    return true
end)

register.command("wave", "Wave warmly to nearby neighbours", 0, function(player, args, world)
    do_emote(player, "wave", world)
    return true
end)

register.command("heart", "Send a cozy heart emote", 0, function(player, args, world)
    do_emote(player, "heart", world)
    return true
end)

register.command("cheer", "Cheer for a great harvest", 0, function(player, args, world)
    do_emote(player, "cheer", world)
    return true
end)

-- ---- Periodic sync ---------------------------------------------------------------------------------------------------------

register.tick{
    every = 80,
    run = function(world)
        local online = {}
        for _, p in ipairs(world.players()) do
            online[p.id] = p
            world.set_variable(p.id, "neighbour_points", neighbour_score(world, p.id))
        end
        for _, post in ipairs(all_posts(world)) do
            local p = online[post.owner_id]
            if p and p.name and p.name ~= "" then
                if world.get_world_text(OWNER_NAME_PREFIX .. post.owner_id) ~= p.name then
                    world.set_world_text(OWNER_NAME_PREFIX .. post.owner_id, p.name)
                end
            end
        end
    end,
}

-- ---- Shared exports --------------------------------------------------------------------------------------------------------

shared = shared or {}
shared.open_homestead_hub = open_homestead_hub
shared.open_neighbours = open_neighbours
shared.award_neighbour_help = award_neighbour_help
shared.notify_farm_owner = notify_farm_owner
shared.neighbour_score = neighbour_score
shared.top_neighbours = top_neighbours
