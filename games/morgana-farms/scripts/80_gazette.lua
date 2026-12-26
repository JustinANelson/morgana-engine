-- Morgana Farms: The Thistledown Gazette, the valley's daily paper (F5).
-- Read at the request board in Thistledown Square or anywhere with /gazette. Each morning everyone online is told it is out.
-- It is written from what the other scripts keep: the day's requests (req:today), yesterday's filled requests
-- (req:count:<day>, req:names:<day>), headlines any script posts as news:<day>:<topic>, the valley projects, and the
-- Millbrook Market's goods. Headlines older than a week are cleared.

local WINDOW = "gazette"
local MORNING = 250                    -- 06:00
local NAMES = { [1] = "Maud", [2] = "Pell", [3] = "Bram", [4] = "Wren", [5] = "Hazel" }
local BIRTHDAYS = { { 2, "Spring", 12 }, { 5, "Spring", 25 }, { 3, "Summer", 20 }, { 4, "Fall", 8 }, { 1, "Winter", 3 } }
local IN_SEASON = {
    Spring = "Parsnip, Potato, Cauliflower, Strawberry",
    Summer = "Tomato, Blueberry, Melon, Corn",
    Fall = "Corn, Pumpkin, Cranberry, Yam, Eggplant",
    Winter = "no crops grow; fish, forage and timber still pay",
}
local GOSSIP = {
    "Wren swears the Golden Koi only bite when nobody is watching.",
    "Hazel is testing a blackberry tart. Volunteers welcome, she says.",
    "Bram says a good fence is half the farm. Pell says the other half is seeds.",
    "Maud reminds everyone that the chapel bell is not a dinner bell.",
    "Pell has started saving the best seed packets for regulars. Nobody admits to being one.",
    "Someone left a Truffle on the inn's doorstep. The innkeeper is still smiling.",
    "Bram has been seen measuring the old mill on Millbrook Green.",
    "Hazel's bread sells out by noon. Hazel's advice: wake up earlier.",
    "Wren is teaching the Square's children to skip stones. Results are mixed.",
    "Maud keeps a list of every farmer who has helped the town. It is a long list.",
    "The shipping office says the bin pays at dawn, not a minute before.",
    "Pell insists Cauliflower is a gift for anyone. Opinions differ.",
    "A heron has taken up residence by the Whisperwood pond. Wren is jealous.",
    "Bram's sawdust has been spotted as far as Homestead Row.",
}

local function split(text, sep)
    local out = {}
    for part in string.gmatch(text, "[^" .. sep .. "]+") do out[#out + 1] = part end
    return out
end

local function clock(world)
    local c = world.clock
    if c == nil then return 1, "Spring", 1, 1, 0 end
    return c.day, c.season, c.day_of_season, c.year + 1, c.time_of_day          -- the engine counts years from 0
end

local function birthday_line(season, dom)
    for _, b in ipairs(BIRTHDAYS) do
        if b[2] == season and b[3] == dom then return "Today is " .. NAMES[b[1]] .. "'s birthday! A gift today gives bonus friendship." end
    end
    for _, b in ipairs(BIRTHDAYS) do
        if b[2] == season and b[3] == dom + 1 then return "Tomorrow is " .. NAMES[b[1]] .. "'s birthday!" end
        if b[2] == season and b[3] == dom + 2 then return "In 2 days: " .. NAMES[b[1]] .. "'s birthday (" .. b[2] .. " " .. b[3] .. ")." end
    end
    return nil
end

shared = shared or {}
shared.birthday_line = birthday_line

local function headlines(world, day)
    local out = {}
    for d = day, day - 1, -1 do
        for _, key in ipairs(world.world_text_keys("news:" .. d .. ":")) do
            local text = world.get_world_text(key)
            if text and text ~= "" then out[#out + 1] = (d == day and "" or "Yesterday: ") .. text end
        end
    end
    return out
end

local function project_lines(world)
    local out = {}
    if world.flag("whisperwood_bridge") == false then
        out[#out + 1] = "Bridge Fund: Willow Creek still waits for its bridge. Give at the crate on Homestead Row."
    end
    if world.flag("millbrook_road") == false and shared.road_progress then
        local f = shared.road_progress(world)
        out[#out + 1] = "Millbrook Road Fund: " .. math.floor(f * 100) .. "% of the way. Coins, timber, forage and filled requests all count; the crate is on the south road."
    end
    return out
end

local function request_lines(world, day)
    local out = {}
    local text = world.get_world_text("req:today") or ""
    local posted, list = string.match(text, "^(%d+)|(.*)$")
    if tonumber(posted) ~= day then return out end
    for _, entry in ipairs(split(list, ";")) do
        local f = split(entry, ":")
        local it = world.get_item(tonumber(f[2]) or 0)
        out[#out + 1] = (NAMES[tonumber(f[1])] or "A villager") .. " wants " .. (f[3] or "some") .. " " .. (it and it.name or "goods")
    end
    return out
end

local function open_gazette(player, world)
    local day, season, dom, year = clock(world)
    local lines = {}
    local news = headlines(world, day)
    if #news == 0 then news = { "A quiet day in the valley." } end
    for _, n in ipairs(news) do lines[#lines + 1] = n end
    for _, p in ipairs(project_lines(world)) do lines[#lines + 1] = p end

    local reqs = request_lines(world, day)
    if #reqs > 0 then lines[#lines + 1] = "On the request board: " .. table.concat(reqs, "; ") .. "." end
    if shared.coop_status then
        local cs = shared.coop_status(world)
        lines[#lines + 1] = "Valley Co-op Drive: " .. cs.title .. " (" .. math.min(cs.count, cs.goal) .. "/" .. cs.goal .. (cs.done and " - COMPLETE!)" or ") - join with /coop.")
    end
    if shared.top_neighbours then
        local top = shared.top_neighbours(world, 3)
        if #top > 0 then
            local names = {}
            for i = 1, #top do names[#names + 1] = top[i].name .. " (" .. top[i].score .. " pt)" end
            lines[#lines + 1] = "Good Neighbours: " .. table.concat(names, ", ") .. "."
        end
    end
    local filled = tonumber(world.get_world_text("req:count:" .. (day - 1)) or "") or 0
    if filled > 0 then
        local names = (world.get_world_text("req:names:" .. (day - 1)) or ""):gsub(",", ", ")
        lines[#lines + 1] = "Yesterday " .. filled .. (filled == 1 and " request was" or " requests were") .. " filled. With thanks to " .. names .. "."
    end
    local bday = birthday_line(season, dom)
    if bday then lines[#lines + 1] = bday end
    lines[#lines + 1] = "In season: " .. IN_SEASON[season] .. " (grow anything year-round in the Valley Greenhouse!)."
    if dom % 7 == 0 then
        lines[#lines + 1] = "Sunday Travelling Cart is open on Millbrook Green! (/cart)"
    end
    if world.flag("millbrook_road") == true and shared.market_goods then
        local names = {}
        for _, id in ipairs(shared.market_goods(world, day, season)) do
            local it = world.get_item(id)
            names[#names + 1] = it and it.name or tostring(id)
        end
        lines[#lines + 1] = "Millbrook Market buys today: " .. table.concat(names, ", ") .. ", at half again the price."
    end
    lines[#lines + 1] = "Overheard: " .. GOSSIP[(day % #GOSSIP) + 1]
    world.open_window(player.id, {
        name = WINDOW, title = "The Thistledown Gazette, " .. season .. " " .. dom .. ", Year " .. year,
        lines = lines, buttons = { { id = "close", label = "Fold the paper" } }, hook = "gazette",
    })
end

shared.open_gazette = open_gazette

register.event_command("gazette", function(player, event_id, params, world)
    world.close_window(player.id, WINDOW)
end)

register.command("gazette", "Read today's Thistledown Gazette", 0, function(player, args, world)
    open_gazette(player, world)
    return true
end)

-- Tells each farmer once a day that the paper is out, and clears week-old headlines.
register.tick{ every = 100, run = function(world)
    local day, _, _, _, time = clock(world)
    if time < MORNING then return end
    for _, p in ipairs(world.players()) do
        local key = "gazette:told:" .. p.id
        if world.get_world_text(key) ~= tostring(day) then
            world.set_world_text(key, tostring(day))
            world.send_message(p.id, "The morning Gazette is out: read it at the request board by the inn, or type /gazette.", "#93C5FD")
        end
    end
    for _, key in ipairs(world.world_text_keys("news:")) do
        local d = tonumber(string.match(key, "^news:(%d+):"))
        if d ~= nil and d < day - 7 then world.set_world_text(key, nil) end
    end
end }
