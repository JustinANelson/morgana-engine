-- Morgana Farms: animals and artisan goods (F6).
--
-- Homes: a Chicken Coop (chickens, ducks) or a Barn (cows, sheep), placed on your Homestead Row lot. Use a young animal
-- item (Chick, Duckling, Calf, Lamb) standing next to your home to settle it there. Animals wander near their home (each is
-- an NPC this script spawns), and talking to one pets it once a day. At dawn every grown, fed animal may leave its product in
-- the home (a better mood, a better chance); the owner collects it, and adds hay for winter, from the home's window. Animals
-- graze from Spring to Fall and eat one hay a day in Winter. They get sad slowly when not petted, never sick.
--
-- Machines: a Preserves Jar, Cheese Press or Loom placed on your lot. Load one input; it works for a set number of game
-- hours (the sprite shows "working", then "ready", through the kind's looks) and the owner collects the artisan good.
--
-- State: a home is world text "ranch:home:<object id>" = "owner;hay;goods;a1;a2;a3;a4" (goods "86:3,88:1", an animal
-- "species|born day|mood|petted day|last product day|name"), so a home taken away with /object remove sends its animals,
-- goods and hay back to the owner by mail. A machine keeps its load on the object's data (input, output, readyAt, look, lookAt).
--
-- tools/economy_sim.py reads SPECIES, HOMES, MOOD, MACHINES and RECIPES below: keep one entry per line.

local HOMESTEAD_MAP = 2
local PEN_MAP, PEN_X, PEN_Y = 4, 31, 13          -- Millbrook Livestock, on the dirt patch east of the plaza
local LIVESTOCK_SHOP = 3
local HAY_ITEM = 81
local DAWN_PERMILLE = 250
local TICKS_PER_MINUTE = 50                       -- a 72000-tick day is 24 game hours
local HOME_KEY = "ranch:home:"
local DAY_KEY = "ranch:day"
local HOME_WINDOW, ANIMAL_WINDOW, MACHINE_WINDOW = "ranch_home", "ranch_animal", "ranch_machine"
local MAX_STORED = 24                             -- products a home holds before it is full
local MAX_HAY = 300

local SPECIES = {
    chicken = { npc = 6, item = 82, home = "coop", produce = 86, every = 1, grown = 3, name = "Chicken" },
    duck = { npc = 7, item = 83, home = "coop", produce = 87, every = 2, grown = 3, name = "Duck" },
    cow = { npc = 8, item = 84, home = "barn", produce = 88, every = 1, grown = 5, name = "Cow" },
    sheep = { npc = 9, item = 85, home = "barn", produce = 89, every = 3, grown = 5, name = "Sheep" },
}
local HOMES = {
    coop = { capacity = 4, name = "Chicken Coop" },
    barn = { capacity = 4, name = "Barn" },
}
-- Mood is 0..max. Each dawn: not petted the day before costs `unpetted`, no food costs `hungry`. A product comes with a
-- chance of base_chance + mood_chance * mood / max percent.
local MOOD = { start = 400, max = 1000, pet = 120, unpetted = -40, hungry = -120, base_chance = 60, mood_chance = 40 }
local MACHINES = {
    preserves_jar = { hours = 72, name = "Preserves Jar" },
    cheese_press = { hours = 24, name = "Cheese Press" },
    loom = { hours = 48, name = "Loom" },
}
local RECIPES = {
    { machine = "preserves_jar", input = 40, output = 100 },
    { machine = "preserves_jar", input = 41, output = 101 },
    { machine = "preserves_jar", input = 42, output = 102 },
    { machine = "preserves_jar", input = 43, output = 103 },
    { machine = "preserves_jar", input = 44, output = 104 },
    { machine = "preserves_jar", input = 45, output = 105 },
    { machine = "preserves_jar", input = 46, output = 106 },
    { machine = "preserves_jar", input = 47, output = 107 },
    { machine = "preserves_jar", input = 48, output = 108 },
    { machine = "preserves_jar", input = 49, output = 109 },
    { machine = "preserves_jar", input = 50, output = 110 },
    { machine = "preserves_jar", input = 51, output = 111 },
    { machine = "preserves_jar", input = 68, output = 112 },
    { machine = "cheese_press", input = 88, output = 94 },
    { machine = "loom", input = 89, output = 95 },
}

local NAMES = { "Clover", "Pip", "Maple", "Biscuit", "Hazelnut", "Daisy", "Pudding", "Bramble", "Juniper", "Toffee",
    "Willow", "Button", "Marigold", "Nutmeg", "Pebble", "Sorrel", "Thistle", "Plum", "Fern", "Barley" }
local SPECIES_BY_ITEM, SPECIES_BY_NPC, NPC_IDS = {}, {}, {}
for id, s in pairs(SPECIES) do
    s.id = id
    SPECIES_BY_ITEM[s.item] = s
    SPECIES_BY_NPC[s.npc] = s
    NPC_IDS[#NPC_IDS + 1] = s.npc
end
local ANIMAL_ITEMS = {}
for item_id in pairs(SPECIES_BY_ITEM) do ANIMAL_ITEMS[#ANIMAL_ITEMS + 1] = item_id end
local MACHINE_KINDS, HOME_KINDS = {}, {}
for kind in pairs(MACHINES) do MACHINE_KINDS[#MACHINE_KINDS + 1] = kind end
for kind in pairs(HOMES) do HOME_KINDS[#HOME_KINDS + 1] = kind end
local RECIPE_FOR = {}                              -- RECIPE_FOR[machine][input] = output
for _, r in ipairs(RECIPES) do
    RECIPE_FOR[r.machine] = RECIPE_FOR[r.machine] or {}
    RECIPE_FOR[r.machine][r.input] = r.output
end

-- ---------------------------------------------------------------- helpers

-- Splits on a plain separator, keeping empty fields ("a;;b" is three fields).
local function split(text, sep)
    local out, pos = {}, 1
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

local function clamp(v, lo, hi) if v < lo then return lo elseif v > hi then return hi else return v end end

local function today(world)
    local c = world.clock
    return c and c.day or 1, c and c.season or "Spring"
end

local function hash(text)
    local h = 7
    for i = 1, #text do h = (h * 31 + string.byte(text, i)) % 2147483647 end
    return h
end

local function roll100(seed)
    local s = seed % 2147483646 + 1
    s = (s * 16807) % 2147483647
    s = (s * 16807) % 2147483647
    return s % 100
end

local function item_name(world, id)
    local it = world.get_item(id)
    return it and it.name or ("item " .. id)
end

local function game_time(ticks)
    local minutes = math.floor(math.max(0, ticks) / TICKS_PER_MINUTE)
    local h, m = math.floor(minutes / 60), minutes % 60
    if h > 0 then return h .. "h " .. m .. "m" end
    return m .. "m"
end

local function mood_word(mood)
    if mood >= 800 then return "Overjoyed" elseif mood >= 600 then return "Happy" elseif mood >= 350 then return "Content"
    elseif mood >= 150 then return "Lonely" else return "Sad" end
end

-- ---------------------------------------------------------------- home state (world text)

local function load_home(world, obj_id)
    local text = world.get_world_text(HOME_KEY .. obj_id)
    if text == nil or text == "" then return nil end
    local f = split(text, ";")
    local home = { owner = f[1] or "", hay = tonumber(f[2] or "") or 0, goods = {}, animals = {} }
    for _, part in ipairs(split(f[3] or "", ",")) do
        local id, n = string.match(part, "^(%d+):(%d+)$")
        if id then home.goods[tonumber(id)] = tonumber(n) end
    end
    for slot = 1, 4 do
        local a = f[3 + slot] or ""
        if a ~= "" then
            local p = split(a, "|")
            if SPECIES[p[1]] then
                home.animals[slot] = { species = p[1], born = tonumber(p[2]) or 0, mood = tonumber(p[3]) or MOOD.start,
                    petted = tonumber(p[4]) or 0, last = tonumber(p[5]) or 0, name = p[6] or SPECIES[p[1]].name }
            end
        end
    end
    return home
end

local function save_home(world, obj_id, home)
    local goods = {}
    for id, n in pairs(home.goods) do if n > 0 then goods[#goods + 1] = id .. ":" .. n end end
    table.sort(goods)
    local f = { home.owner, tostring(home.hay), table.concat(goods, ",") }
    for slot = 1, 4 do
        local a = home.animals[slot]
        f[#f + 1] = a and table.concat({ a.species, a.born, a.mood, a.petted, a.last, a.name }, "|") or ""
    end
    world.set_world_text(HOME_KEY .. obj_id, table.concat(f, ";"))
end

local function count_animals(home)
    local n = 0
    for slot = 1, 4 do if home.animals[slot] then n = n + 1 end end
    return n
end

local function stored(home)
    local n = 0
    for _, c in pairs(home.goods) do n = n + c end
    return n
end

-- The spawn id of the animal in slot `slot` of home `obj_id`; the NPC instance is "spawn-<map>-<id>".
local function safe_id(obj_id) return (string.gsub(obj_id, "[^%w]", "")) end
local function spawn_id(obj_id, slot) return "an" .. slot .. "_" .. safe_id(obj_id) end

local function home_object_for(world, safe, map_id)
    for _, o in ipairs(world.objects_on_map(map_id)) do
        if HOMES[o.kind] and safe_id(o.id) == safe then return o end
    end
    return nil
end

local function goods_text(world, goods)
    local parts = {}
    for id, n in pairs(goods) do if n > 0 then parts[#parts + 1] = item_name(world, id) .. " x" .. n end end
    table.sort(parts)
    return table.concat(parts, ", ")
end

-- ---------------------------------------------------------------- placement

register.object_gate{
    kinds = { "coop", "barn", "preserves_jar", "cheese_press", "loom" },
    check = function(info, world)
        if info.owner_id == nil then return true end
        if info.map_id ~= HOMESTEAD_MAP then return false, "Build that on your lot on Homestead Row." end
        return true
    end,
}

-- ---------------------------------------------------------------- settling an animal

register.item_use{
    items = ANIMAL_ITEMS,
    use = function(item, player, slot, world)
        local sp = SPECIES_BY_ITEM[item.id]
        local p = world.get_player(player.id)
        if sp == nil or p == nil then return false end
        local want = HOMES[sp.home].name
        local found, full = nil, false
        for _, o in ipairs(world.objects_near(p.map_id, p.x, p.y, 2)) do
            if o.kind == sp.home and o.owner_id == player.id then
                local home = load_home(world, o.id) or { owner = player.id, hay = 0, goods = {}, animals = {} }
                if count_animals(home) < HOMES[sp.home].capacity then
                    found = { obj = o, home = home }
                    break
                end
                full = true
            end
        end
        if found == nil then
            if full then
                world.send_message(player.id, "Your " .. want .. " is full (" .. HOMES[sp.home].capacity .. " animals).", "#FBBF24")
            else
                world.send_message(player.id, "Stand next to your own " .. want .. " to settle the " .. string.lower(item.name) .. ".", "#FBBF24")
            end
            return true
        end
        local day = today(world)
        local free = 1
        while found.home.animals[free] do free = free + 1 end
        local name = NAMES[hash(found.obj.id .. ":" .. free .. ":" .. day) % #NAMES + 1]
        found.home.owner = player.id
        found.home.animals[free] = { species = sp.id, born = day, mood = MOOD.start, petted = day - 1, last = day, name = name }
        save_home(world, found.obj.id, found.home)
        world.remove_item(player.id, item.id, 1)
        world.send_message(player.id, name .. " the " .. sp.name .. " has moved into your " .. want .. "! Pet " .. name
            .. " every day; grown in " .. sp.grown .. " days.", "#A3E635")
        return true
    end,
}

-- ---------------------------------------------------------------- the home window

-- `home` is the state to show when the caller just changed it (world text written in a hook is not visible until it returns).
local function open_home(player, obj, world, home)
    home = home or load_home(world, obj.id) or { owner = obj.owner_id or "", hay = 0, goods = {}, animals = {} }
    local def = HOMES[obj.kind]
    local mine = obj.owner_id == player.id
    local can_help = mine or (obj.owner_id and obj.owner_id ~= "" and world.claim_allows(obj.owner_id, player.id))
    local day, season = today(world)
    local lines = {}
    local owner = world.get_player(obj.owner_id or "")
    if not mine then lines[#lines + 1] = "Belongs to " .. (owner and owner.name or "a neighbour") .. (can_help and " (you may help)." or ".") end
    lines[#lines + 1] = count_animals(home) .. " of " .. def.capacity .. " animals. Hay: " .. home.hay
        .. (season == "Winter" and " (winter: each animal eats 1 a day)" or " (they graze until winter)")
    local waiting = goods_text(world, home.goods)
    lines[#lines + 1] = waiting ~= "" and ("Waiting to collect: " .. waiting) or "Nothing to collect yet: products appear at dawn."
    if stored(home) >= MAX_STORED then lines[#lines + 1] = "It is full! Collect to make room." end
    local rows = {}
    for slot = 1, 4 do
        local a = home.animals[slot]
        if a then
            local sp = SPECIES[a.species]
            local age = day - a.born
            local state = mood_word(a.mood) .. (a.petted == day and ", petted today" or ", not petted today")
            if age < sp.grown then state = state .. ", grown in " .. (sp.grown - age) .. "d" end
            rows[#rows + 1] = { label = a.name .. " the " .. sp.name, value = state }
        end
    end
    if #rows == 0 then lines[#lines + 1] = "Empty. Buy young animals at Millbrook Livestock and use them next to it." end
    local hay_in_bag = world.item_count(player.id, HAY_ITEM)
    local unpetted = 0
    for slot = 1, 4 do
        local a = home.animals[slot]
        if a and a.petted ~= day then unpetted = unpetted + 1 end
    end
    world.open_window(player.id, {
        name = HOME_WINDOW, title = def.name, lines = lines, rows = rows, hook = HOME_WINDOW,
        buttons = {
            { id = "collect:" .. obj.id, label = "Collect", enabled = can_help and waiting ~= "" },
            { id = "petall:" .. obj.id, label = "Pet All (" .. unpetted .. ")", enabled = can_help and unpetted > 0 },
            { id = "hay1:" .. obj.id, label = "Add 1 hay", enabled = can_help and hay_in_bag > 0 and home.hay < MAX_HAY },
            { id = "hayfill:" .. obj.id, label = "Fill Hay", enabled = can_help and hay_in_bag > 0 and home.hay < MAX_HAY },
            { id = "close", label = "Close" },
        },
    })
end

register.object_use{ kinds = HOME_KINDS, use = function(player, obj, world) open_home(player, obj, world) end }

register.event_command(HOME_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    local act, obj_id = string.match(button, "^(%w+):(.+)$")
    local obj = obj_id and world.get_object(obj_id)
    local can_help = obj ~= nil and (obj.owner_id == player.id or (obj.owner_id and obj.owner_id ~= "" and world.claim_allows(obj.owner_id, player.id)))
    if obj == nil or not can_help or not HOMES[obj.kind] then
        world.close_window(player.id, HOME_WINDOW)
        return
    end
    local home = load_home(world, obj.id) or { owner = player.id, hay = 0, goods = {}, animals = {} }
    if act == "collect" then
        local got = goods_text(world, home.goods)
        for id, n in pairs(home.goods) do if n > 0 then world.give_item(player.id, id, n) end end
        home.goods = {}
        save_home(world, obj.id, home)
        if got ~= "" then
            world.play_sound(player.id, "harvest")
            world.send_message(player.id, "Collected " .. got .. ".", "#A3E635")
        end
    elseif act == "petall" then
        local day = today(world)
        local petted = 0
        for slot = 1, 4 do
            local a = home.animals[slot]
            if a and a.petted ~= day then
                a.petted = day
                a.mood = clamp(a.mood + MOOD.pet, 0, MOOD.max)
                petted = petted + 1
            end
        end
        if petted > 0 then
            save_home(world, obj.id, home)
            world.play_sound(player.id, "ui_confirm")
            world.send_message(player.id, "You petted " .. petted .. " happy animal(s)!", "#F9A8D4")
        end
    elseif act == "hay1" or act == "hay10" or act == "hayfill" then
        local n = act == "hay1" and 1 or (act == "hay10" and 10 or (MAX_HAY - home.hay))
        n = math.min(n, world.item_count(player.id, HAY_ITEM), MAX_HAY - home.hay)
        if n > 0 then
            world.remove_item(player.id, HAY_ITEM, n)
            home.hay = home.hay + n
            save_home(world, obj.id, home)
            world.play_sound(player.id, "ui_click")
        end
    end
    open_home(player, obj, world, home)
end)

-- ---------------------------------------------------------------- petting

register.npc_talk{
    npcs = NPC_IDS,
    talk = function(player, npc, world)
        local sp = SPECIES_BY_NPC[npc.npc_id]
        local slot, safe = string.match(npc.instance_id or "", "an(%d)_(%w+)$")
        local obj = safe and home_object_for(world, safe, npc.map_id)
        local home = obj and load_home(world, obj.id)
        local a = home and home.animals[tonumber(slot)]
        if a == nil then
            world.npc_say(npc.map_id, npc.instance_id, sp and (sp.name == "Cow" and "Moo." or sp.name == "Sheep" and "Baa!"
                or sp.name == "Duck" and "Quack!" or "Bawk!") or "...")
            world.send_message(player.id, "Young animals are sold at Millbrook Livestock, beside the market.", "#93C5FD")
            return
        end
        local day = today(world)
        local lines = {}
        if a.petted ~= day then
            a.petted = day
            a.mood = clamp(a.mood + MOOD.pet, 0, MOOD.max)
            save_home(world, obj.id, home)
            world.play_sound(player.id, "ui_confirm")
            lines[#lines + 1] = "You give " .. a.name .. " a good scratch. " .. a.name .. " looks pleased."
            if obj.owner_id ~= nil and obj.owner_id ~= "" and obj.owner_id ~= player.id then
                world.floating_text(npc.map_id, npc.x, npc.y, "Helped neighbour! ♥", "info", "#F472B6")
                if shared and shared.award_neighbour_help then
                    shared.award_neighbour_help(world, player, 15, 10, 1, "Helped pet " .. a.name .. "!")
                end
                if shared and shared.notify_farm_owner then
                    shared.notify_farm_owner(world, obj.owner_id, player.name .. " visited and petted " .. a.name .. " the " .. SPECIES[a.species].name .. "!")
                end
                lines[#lines + 1] = "Neighbourly bonus: +15 Coins & +10 XP for cheering up a friend's animal!"
            else
                world.floating_text(npc.map_id, npc.x, npc.y, "<3", "info", "#F472B6")
            end
        else
            lines[#lines + 1] = a.name .. " has already had a fuss made of them today."
        end
        local spd = SPECIES[a.species]
        local age = day - a.born
        lines[#lines + 1] = "Mood: " .. mood_word(a.mood) .. " (" .. math.floor(a.mood / 100) .. "/10)."
        if age < spd.grown then
            lines[#lines + 1] = "Still young: grown in " .. (spd.grown - age) .. " day(s)."
        else
            local every = spd.every == 1 and "every day" or ("every " .. spd.every .. " days")
            lines[#lines + 1] = "Gives " .. item_name(world, spd.produce) .. " " .. every .. ", left in the "
                .. HOMES[spd.home].name .. " at dawn. A happier animal gives more often."
        end
        local owner = world.get_player(obj.owner_id or "")
        if obj.owner_id ~= player.id then lines[#lines + 1] = "Belongs to " .. (owner and owner.name or "a neighbour") .. "." end
        world.open_window(player.id, {
            name = ANIMAL_WINDOW, title = a.name .. " the " .. spd.name, lines = lines, rows = {}, hook = ANIMAL_WINDOW,
            buttons = { { id = "close", label = "Close" } },
        })
    end,
}

register.event_command(ANIMAL_WINDOW, function(player, event_id, params, world)
    world.close_window(player.id, ANIMAL_WINDOW)
end)

-- ---------------------------------------------------------------- machines

local function open_machine(player, obj, world)
    local def = MACHINES[obj.kind]
    local rows = {}
    for _, s in ipairs(world.bag(player.id)) do
        local out = RECIPE_FOR[obj.kind][s.item_id]
        if out then
            rows[#rows + 1] = { label = item_name(world, s.item_id) .. " x" .. s.amount, value = "makes " .. item_name(world, out),
                action = "load:" .. s.item_id .. ":" .. obj.id }
        end
    end
    local lines = { "Load one and it is ready in " .. def.hours .. " game hours." }
    if #rows == 0 then
        local wants = {}
        for input in pairs(RECIPE_FOR[obj.kind]) do wants[#wants + 1] = item_name(world, input) end
        table.sort(wants)
        lines[#lines + 1] = "You carry nothing it takes. It takes: " .. table.concat(wants, ", ") .. "."
    end
    world.open_window(player.id, { name = MACHINE_WINDOW, title = def.name, lines = lines, rows = rows, hook = MACHINE_WINDOW,
        buttons = { { id = "close", label = "Close" } } })
end

register.object_use{
    kinds = MACHINE_KINDS,
    use = function(player, obj, world)
        local data = obj.data or {}
        local output = tonumber(data.output or "")
        local mine = obj.owner_id == player.id
        if output then
            local ready_at = tonumber(data.readyAt or "") or 0
            if world.tick < ready_at then
                world.send_message(player.id, item_name(world, output) .. ": ready in " .. game_time(ready_at - world.tick) .. ".", "#93C5FD")
            elseif mine then
                world.give_item(player.id, output, 1)
                world.set_object_data(obj.id, {})
                world.play_sound(player.id, "harvest")
                world.send_message(player.id, "You take out the " .. item_name(world, output) .. ".", "#A3E635")
            else
                world.send_message(player.id, item_name(world, output) .. " is ready for its owner.", "#93C5FD")
            end
            return
        end
        if not mine then
            world.send_message(player.id, "This " .. MACHINES[obj.kind].name .. " belongs to a neighbour.", "#FBBF24")
            return
        end
        open_machine(player, obj, world)
    end,
}

register.event_command(MACHINE_WINDOW, function(player, event_id, params, world)
    local button = params.button or ""
    local input, obj_id = string.match(button, "^load:(%d+):(.+)$")
    world.close_window(player.id, MACHINE_WINDOW)
    if input == nil then return end
    input = tonumber(input)
    local obj = world.get_object(obj_id)
    if obj == nil or obj.owner_id ~= player.id or not MACHINES[obj.kind] then return end
    if obj.data and obj.data.output and obj.data.output ~= "" then return end
    local output = RECIPE_FOR[obj.kind][input]
    if output == nil or world.item_count(player.id, input) < 1 then return end
    local ready_at = math.floor(world.tick + MACHINES[obj.kind].hours * 60 * TICKS_PER_MINUTE)
    world.remove_item(player.id, input, 1)
    world.set_object_data(obj.id, { input = input, output = output, readyAt = ready_at, look = "working", lookAt = ready_at .. ":ready" })
    world.send_message(player.id, item_name(world, output) .. " will be ready in " .. game_time(ready_at - world.tick) .. ".", "#A3E635")
end)

-- ---------------------------------------------------------------- Millbrook Livestock

register.object_use{ kinds = { "livestock_pen" }, use = function(player, obj, world) world.open_shop(player.id, LIVESTOCK_SHOP) end }

-- ---------------------------------------------------------------- the animals in the world

-- Every 2 seconds: animals of every home are in the world beside it; animals whose home is gone are taken away (and the
-- home's animals, goods and hay mailed back to its owner). Also places the livestock pen and its show animals once a run.
register.tick{ every = 40, run = function(world)
    if world.get_state("ranch") == nil then
        local placed = false
        for _, o in ipairs(world.objects_near(PEN_MAP, PEN_X, PEN_Y, 0)) do if o.kind == "livestock_pen" then placed = true end end
        if not placed then world.place_object("livestock_pen", PEN_MAP, PEN_X, PEN_Y) end
        world.spawn_npc(PEN_MAP, SPECIES.chicken.npc, 32, 15, { id = "pen_chicken", variant = "none" })
        world.spawn_npc(PEN_MAP, SPECIES.duck.npc, 34, 13, { id = "pen_duck", variant = "none" })
        world.spawn_npc(PEN_MAP, SPECIES.cow.npc, 33, 16, { id = "pen_cow", variant = "none" })
        world.spawn_npc(PEN_MAP, SPECIES.sheep.npc, 35, 15, { id = "pen_sheep", variant = "none" })
        world.set_state("ranch", { placed = "yes" })
    end

    local present = {}
    for _, n in ipairs(world.npcs_on_map(HOMESTEAD_MAP)) do
        if SPECIES_BY_NPC[n.npc_id] then present[n.instance_id] = n end
    end
    local wanted = {}
    for _, key in ipairs(world.world_text_keys(HOME_KEY)) do
        local obj_id = string.sub(key, #HOME_KEY + 1)
        local obj = world.get_object(obj_id)
        local home = load_home(world, obj_id)
        if obj == nil and home ~= nil then
            -- The home was taken away: send everything back to its owner and forget it.
            for slot = 1, 4 do
                local a = home.animals[slot]
                if a then world.send_mail(home.owner, "Millbrook Livestock", a.name .. " needs a new home",
                    a.name .. " the " .. SPECIES[a.species].name .. " is staying with us until you have room again. Use this beside your new home.",
                    SPECIES[a.species].item, 1) end
            end
            for id, n in pairs(home.goods) do
                if n > 0 then world.send_mail(home.owner, "Millbrook Livestock", "Left in your old home", "We gathered these up for you.", id, n) end
            end
            if home.hay > 0 then world.send_mail(home.owner, "Millbrook Livestock", "Your hay", "The hay from your old home.", HAY_ITEM, home.hay) end
            world.set_world_text(key, "")
        elseif obj ~= nil and home ~= nil then
            for slot = 1, 4 do
                local a = home.animals[slot]
                if a then
                    local sid = spawn_id(obj.id, slot)
                    wanted["spawn-" .. obj.map_id .. "-" .. sid] = true
                    if present["spawn-" .. obj.map_id .. "-" .. sid] == nil then
                        world.spawn_npc(obj.map_id, SPECIES[a.species].npc, obj.x, obj.y + 1, { id = sid, variant = "none" })
                    end
                end
            end
        end
    end
    for instance_id in pairs(present) do
        if not wanted[instance_id] and string.find(instance_id, "-an", 1, true) then world.remove_npc(HOMESTEAD_MAP, instance_id) end
    end
end }

-- Dawn: moods move, animals eat (hay in winter), and grown, fed animals may leave their product in their home.
register.tick{ every = 100, run = function(world)
    local c = world.clock
    if c == nil or c.time_of_day < DAWN_PERMILLE then return end
    local day, season = c.day, c.season
    if world.get_world_text(DAY_KEY) == tostring(day) then return end
    world.set_world_text(DAY_KEY, tostring(day))
    local news = {}                                -- news[owner] = { [item] = n }
    for _, key in ipairs(world.world_text_keys(HOME_KEY)) do
        local obj_id = string.sub(key, #HOME_KEY + 1)
        local home = load_home(world, obj_id)
        if home ~= nil and world.get_object(obj_id) ~= nil then
            for slot = 1, 4 do
                local a = home.animals[slot]
                if a then
                    local sp = SPECIES[a.species]
                    local fed = season ~= "Winter"
                    if not fed and home.hay > 0 then
                        home.hay = home.hay - 1
                        fed = true
                    end
                    if a.petted < day - 1 then a.mood = a.mood + MOOD.unpetted end
                    if not fed then a.mood = a.mood + MOOD.hungry end
                    a.mood = clamp(a.mood, 0, MOOD.max)
                    if fed and day - a.born >= sp.grown and day - a.last >= sp.every and stored(home) < MAX_STORED then
                        local chance = MOOD.base_chance + math.floor(MOOD.mood_chance * a.mood / MOOD.max)
                        if roll100(hash(obj_id .. ":" .. slot .. ":" .. day)) < chance then
                            home.goods[sp.produce] = (home.goods[sp.produce] or 0) + 1
                            a.last = day
                            news[home.owner] = news[home.owner] or {}
                            news[home.owner][sp.produce] = (news[home.owner][sp.produce] or 0) + 1
                        end
                    end
                end
            end
            save_home(world, obj_id, home)
        end
    end
    for owner, goods in pairs(news) do
        if world.get_player(owner) ~= nil then
            world.send_message(owner, "Good morning! Your animals left " .. goods_text(world, goods) .. " for you to collect.", "#A3E635")
        end
    end
end }

-- /animals: a list of your homes, animals and machines.
register.command("animals", "Your animals and machines", 0, function(player, args, world)
    local found = 0
    for _, key in ipairs(world.world_text_keys(HOME_KEY)) do
        local obj_id = string.sub(key, #HOME_KEY + 1)
        local home = load_home(world, obj_id)
        local obj = world.get_object(obj_id)
        if home and obj and home.owner == player.id then
            found = found + 1
            local names = {}
            for slot = 1, 4 do
                local a = home.animals[slot]
                if a then names[#names + 1] = a.name .. " (" .. SPECIES[a.species].name .. ", " .. mood_word(a.mood) .. ")" end
            end
            local waiting = goods_text(world, home.goods)
            world.send_message(player.id, HOMES[obj.kind].name .. " at " .. obj.x .. "," .. obj.y .. ": "
                .. (#names > 0 and table.concat(names, ", ") or "empty") .. (waiting ~= "" and ("; waiting: " .. waiting) or ""), "#93C5FD")
        end
    end
    for _, o in ipairs(world.objects_on_map(HOMESTEAD_MAP)) do
        if MACHINES[o.kind] and o.owner_id == player.id then
            found = found + 1
            local out = tonumber((o.data or {}).output or "")
            local state = "empty"
            if out then
                local left = (tonumber(o.data.readyAt or "") or 0) - world.tick
                state = item_name(world, out) .. (left > 0 and (", ready in " .. game_time(left)) or ", ready")
            end
            world.send_message(player.id, MACHINES[o.kind].name .. " at " .. o.x .. "," .. o.y .. ": " .. state, "#93C5FD")
        end
    end
    if found == 0 then world.send_message(player.id, "You have no animals or machines yet. Bram builds them.", "#93C5FD") end
end)

shared.ranch_species = SPECIES

-- /renameanimal <slot 1..4> <name> - renames an animal in your nearest coop/barn on Homestead Row.
register.command("renameanimal", "Rename an animal: /renameanimal <slot> <name>", 0, function(player, args, world)
    local slot_s, new_name = string.match(args or "", "^(%d+)%s+(.+)$")
    local slot = tonumber(slot_s)
    if slot == nil or slot < 1 or slot > 4 or new_name == nil or #new_name < 1 or #new_name > 20 then
        world.send_message(player.id, "Usage: /renameanimal <1..4> <name> (1-20 characters, stand near your coop or barn).", "#FACC15")
        return true
    end
    for _, o in ipairs(world.objects_near(player.map_id, player.x, player.y, 6)) do
        if HOMES[o.kind] and o.owner_id == player.id then
            local home = load_home(world, o.id)
            if home and home.animals[slot] then
                local clean = string.gsub(new_name, "[|;,]", "")
                local old = home.animals[slot].name
                home.animals[slot].name = clean
                save_home(world, o.id, home)
                world.send_message(player.id, old .. " is now named " .. clean .. "!", "#4ADE80")
                return true
            end
        end
    end
    world.send_message(player.id, "Stand near your coop or barn containing slot " .. slot .. ".", "#F87171")
    return true
end)

function shared.open_animals_summary(player, world)
    local lines = {}
    for _, key in ipairs(world.world_text_keys(HOME_KEY)) do
        local obj_id = string.sub(key, #HOME_KEY + 1)
        local home = load_home(world, obj_id)
        local obj = world.get_object(obj_id)
        if home and obj and home.owner == player.id then
            local names = {}
            for slot = 1, 4 do
                local a = home.animals[slot]
                if a then names[#names + 1] = "#" .. slot .. " " .. a.name .. " (" .. SPECIES[a.species].name .. ", " .. mood_word(a.mood) .. ")" end
            end
            local waiting = goods_text(world, home.goods)
            lines[#lines + 1] = HOMES[obj.kind].name .. " (" .. obj.x .. "," .. obj.y .. "): " .. (#names > 0 and table.concat(names, ", ") or "empty")
            if waiting ~= "" then lines[#lines + 1] = "  Waiting: " .. waiting end
        end
    end
    for _, o in ipairs(world.objects_on_map(HOMESTEAD_MAP)) do
        if MACHINES[o.kind] and o.owner_id == player.id then
            local out = tonumber((o.data or {}).output or "")
            local state = "empty"
            if out then
                local left = (tonumber(o.data.readyAt or "") or 0) - world.tick
                state = item_name(world, out) .. (left > 0 and (", ready in " .. game_time(left)) or ", ready!")
            end
            lines[#lines + 1] = MACHINES[o.kind].name .. " (" .. o.x .. "," .. o.y .. "): " .. state
        end
    end
    if #lines == 0 then lines[#lines + 1] = "You have no animals or artisan machines yet. Visit Bram's Workshop!" end
    world.open_window(player.id, {
        name = "ranch_summary", title = "Ranch & Animals", lines = lines, rows = {}, hook = "ranch_summary",
        buttons = { { id = "close", label = "Close" } },
    })
end

register.event_command("ranch_summary", function(player, event_id, params, world)
    world.close_window(player.id, "ranch_summary")
end)
