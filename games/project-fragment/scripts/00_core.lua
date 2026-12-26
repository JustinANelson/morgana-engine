-- Project Fragment: shared core constants, helpers, and cross-module hooks.

shared = shared or {}

shared.OS_APPS = shared.OS_APPS or {}
local OS_APPS = shared.OS_APPS



local THEMES = {
    "ashen", "drowned", "hollow", "gilded", "static", "verdant", "frozen", "silent",
    "scorching", "abyssal", "spectral", "radiant", "voltaic", "blooming", "glacial", "muted",
    "volcanic", "tempest", "cursed", "crackling", "opulent", "overgrown", "crystalline", "forgotten",
}
local THEME_META = {
    [1] = { biome = 1 }, [2] = { biome = 2 }, [3] = { biome = 3 }, [4] = { biome = 4 },
    [5] = { biome = 5 }, [6] = { biome = 6 }, [7] = { biome = 7 }, [8] = { biome = 8 },
    [9] = { biome = 1, mod = "resonant" }, [10] = { biome = 2, mod = "resonant" },
    [11] = { biome = 3, mod = "resonant" }, [12] = { biome = 4, mod = "resonant" },
    [13] = { biome = 5, mod = "resonant" }, [14] = { biome = 6, mod = "resonant" },
    [15] = { biome = 7, mod = "resonant" }, [16] = { biome = 8, mod = "resonant" },
    [17] = { biome = 1, mod = "savage" }, [18] = { biome = 2, mod = "savage" },
    [19] = { biome = 3, mod = "savage" }, [20] = { biome = 5, mod = "savage" },
    [21] = { biome = 4, mod = "plentiful" }, [22] = { biome = 6, mod = "plentiful" },
    [23] = { biome = 7, mod = "plentiful" }, [24] = { biome = 8, mod = "plentiful" },
}
local function theme_biome(t) return (THEME_META[t] and THEME_META[t].biome) or t end
local function theme_mod_of(vars)
    local m = THEME_META[(vars or {}).gate_theme_word or 0]
    return m and m.mod or nil
end
local THEME_ELEMENTS = {
    [1] = { name = "Ember", color = "#F97316" },
    [2] = { name = "Tide",  color = "#38BDF8" },
    [3] = { name = "Void",  color = "#A855F7" },
    [4] = { name = "Solar", color = "#FACC15" },
    [5] = { name = "Volt",  color = "#22D3EE" },
    [6] = { name = "Gale",  color = "#4ADE80" },
    [7] = { name = "Frost", color = "#93C5FD" },
    [8] = { name = "Null",  color = "#E2E8F0" },
}


local SHAPES = {
    { word = "labyrinth", map = 2 },
    { word = "warren",    map = 3 },
    { word = "grotto",    map = 4 },
    { word = "expanse",   map = 5 },
    { word = "treasury",  map = 2, mod = "treasury" },
    { word = "crypt",     map = 3, mod = "treasury" },
    { word = "hoard",     map = 4, mod = "treasury" },
    { word = "basin",     map = 5, mod = "treasury" },
    { word = "citadel",   map = 2, mod = "stockpile" },
    { word = "bastion",   map = 3, mod = "stockpile" },
    { word = "quarry",    map = 4, mod = "stockpile" },
    { word = "ruin",      map = 5, mod = "stockpile" },
    { word = "catacomb",  map = 2, mod = "swarm" },
    { word = "hive",      map = 3, mod = "swarm" },
    { word = "den",       map = 4, mod = "swarm" },
    { word = "wastes",    map = 5, mod = "swarm" },
    { word = "spire",     map = 2, mod = "sanctuary" },
    { word = "cloister",  map = 3, mod = "sanctuary" },
    { word = "alcove",    map = 4, mod = "sanctuary" },
    { word = "meadow",    map = 5, mod = "sanctuary" },
}

-- Tier matches the floors' scaling.tiers: 0 Normal, 1 Hard, 2 Nightmare. Each danger word also carries a trait (see
-- TRAITS below), so two words of one tier still play differently. Append new words at the end: the index is saved in
-- gate_danger and the story checks it (OBLIVION_DANGER).
local DANGERS = {
    { word = "cradle",    tier = 0 },
    { word = "threshold", tier = 0, trait = "rich" },
    { word = "fracture",  tier = 1 },
    { word = "rift",      tier = 1, trait = "volatile" },
    { word = "abyss",     tier = 2, trait = "brutal" },
    { word = "oblivion",  tier = 2, trait = "volatile" },
    { word = "hushed",    tier = 0, trait = "calm" },
    { word = "splinter",  tier = 1, trait = "swift" },
    { word = "eclipse",   tier = 2, trait = "learned" },
    { word = "zero",      tier = 2, trait = "volatile" },
    { word = "haven",     tier = 0, trait = "purified" },
    { word = "glint",     tier = 0, trait = "gilded" },
    { word = "glade",     tier = 0, trait = "bountiful" },
    { word = "spark",     tier = 0, trait = "overcharged" },
    { word = "chronicle", tier = 0, trait = "learned" },
    { word = "surge",     tier = 1, trait = "overcharged" },
    { word = "bullion",   tier = 1, trait = "gilded" },
    { word = "specter",   tier = 1, trait = "haunted" },
    { word = "trove",     tier = 1, trait = "bountiful" },
    { word = "clarity",   tier = 1, trait = "purified" },
    { word = "frenzy",    tier = 1, trait = "frenzied" },
    { word = "maelstrom", tier = 2, trait = "frenzied" },
    { word = "wraith",    tier = 2, trait = "haunted" },
    { word = "zenith",    tier = 2, trait = "rich" },
}
local TIER_NAMES = { [0] = "Normal", [1] = "Hard", [2] = "Nightmare" }

-- Secret addresses (roadmap 7.5): these exact triples open a hand-built area (maps 12 and 13, drawn by
-- tools/secret_areas.py) instead of the shape's generated floor. The Board hints at them.
local SECRET_ADDRESSES = {
    ["silent expanse rift"] = { map = 12, x = 40, y = 35, name = "The Ruined Plaza" },
    ["gilded labyrinth eclipse"] = { map = 13, x = 8, y = 9, name = "The Archivist's Room" },
}

-- Danger sets the depth (roadmap 7.1) and the area level (7.7). The floors' scaling.tiers only let a player into a tier
-- from its minLevel (the engine drops to the highest tier their level allows), so the depth follows the tier they get.
-- A Nightmare dungeon has a bonus floor before its guardian: the stairs of the first floor lead to the shape's Depths
-- (maps 9-11, which lead on to the guardian floor), routed by register.warp below. The Expanse is always one floor.
local TIER_MIN_LEVEL = { [0] = 1, [1] = 3, [2] = 6 }
local DEPTHS_FLOOR = { [6] = 9, [7] = 10, [8] = 11 }  -- guardian floor -> the bonus floor before it
local FIRST_FLOORS = { [2] = true, [3] = true, [4] = true }
local BONUS_FLOOR_TIER = 2

-- The tier a player of [level] gets when they ask for [tier].
local function tier_for_level(tier, level)
    while tier > 0 and (level or 1) < TIER_MIN_LEVEL[tier] do tier = tier - 1 end
    return tier
end

local function floors_for(shape, tier)
    local map_id = type(shape) == "table" and shape.map or nil
    if map_id == 5 or shape == "expanse" then return 1 end
    return tier >= BONUS_FLOOR_TIER and 3 or 2
end

-- The Gate window's line for the area's depth and level, for [player] picking [shape] and [danger].
local function area_line(player, shape, danger)
    local level = player.level or 1
    local got = tier_for_level(danger.tier, level)
    local floors = floors_for(shape, got)
    local text = "Depth: " .. floors .. (floors == 1 and " floor" or " floors") .. ". Area level " .. TIER_MIN_LEVEL[danger.tier] .. "+"
    if got < danger.tier then
        return text .. ". At level " .. level .. " it opens as " .. TIER_NAMES[got] .. " (" .. TIER_NAMES[danger.tier] .. " from level " .. TIER_MIN_LEVEL[danger.tier] .. ")."
    end
    return text .. " (you: " .. level .. "). Monsters grow with your party's level."
end

-- Area traits: what a danger word (or today's event address) does to the area besides its tier. Stored as the player
-- variable gate_trait (the index in TRAIT_ORDER, 0 = none) when a gate opens, and read by the cache, Rewrite, kill
-- and monster hooks below.
local TRAITS = {
    rich        = { name = "Rich",        text = "Archive Monuments hold half again the gold and a second piece of gear." },
    volatile    = { name = "Volatile",    text = "Rewrites give one more Clean Fragment, but add more Static." },
    brutal      = { name = "Brutal",      text = "Monsters hit a quarter harder. +15% experience." },
    calm        = { name = "Calm",        text = "Monsters move and hit softer. A quiet place to try a new word." },
    swift       = { name = "Swift",       text = "Monsters move a third faster. +15% experience." },
    learned     = { name = "Learned",     text = "Every Archive Monument teaches a second word." },
    gilded      = { name = "Gilded",      text = "+60% Gold from Archive Monuments & Data Chests, plus +3 Supply Crates." },
    overcharged = { name = "Overcharged", text = "+40% faster Link Gauge gain on skill hits and Link chains." },
    haunted     = { name = "Haunted",     text = "Higher Rogue Diver ambush chance (50%). +20% experience." },
    bountiful   = { name = "Bountiful",   text = "+2 extra Data Chests, +4 extra Breakables, and loose floor drops on every floor." },
    purified    = { name = "Purified",    text = "Static gain from Rewrites is halved (minimum 5)." },
    frenzied    = { name = "Frenzied",    text = "+2 extra Portals per floor; foes hit & move 15% faster. +20% experience." },
}
local TRAIT_ORDER = { "rich", "volatile", "brutal", "calm", "swift", "learned", "gilded", "overcharged", "haunted", "bountiful", "purified", "frenzied" }

local function trait_index(key)
    for i, k in ipairs(TRAIT_ORDER) do if k == key then return i end end
    return 0
end

-- The trait of the area a player is in now (nil in the plaza or before any gate).
local function trait_of(vars)
    return TRAIT_ORDER[(vars or {}).gate_trait or 0]
end

-- What each theme and shape means, for the gate window's address preview.
local THEME_INFO = {
    ashen       = "embers and soot (Ember): Ashtail, Cinder Wisp, Slag Brute",
    drowned     = "flooded halls (Tide): Tide Serpent, Brine Lantern, Brine Harpy",
    hollow      = "bone and dust (Void): Bone Gnawer, Husk Imp, Hollow Reaper",
    gilded      = "looted treasury (Solar): Gilt Raider, Gilt Lantern, Treasure Burrower",
    static      = "broken signal (Volt): Signal Raptor, Glitch Wisp, Static Ape",
    verdant     = "overgrowth (Gale): Briar Hen, Thicket Sprite, Mossfur",
    frozen      = "ice and wind (Frost): Frostfinch, Rime Lantern, Frost Hulk",
    silent      = "dead air (Null): Hush Scrambler, Mute Imp, Hush Reaper",
    scorching   = "Ember [Resonant]: +30% Elemental Resonance damage",
    abyssal     = "Tide [Resonant]: +30% Elemental Resonance damage",
    spectral    = "Void [Resonant]: +30% Elemental Resonance damage",
    radiant     = "Solar [Resonant]: +30% Elemental Resonance damage",
    voltaic     = "Volt [Resonant]: +30% Elemental Resonance damage",
    blooming    = "Gale [Resonant]: +30% Elemental Resonance damage",
    glacial     = "Frost [Resonant]: +30% Elemental Resonance damage",
    muted       = "Null [Resonant]: +30% Elemental Resonance damage",
    volcanic    = "Ember [Savage]: +1 Portal per floor & +10% XP",
    tempest     = "Tide [Savage]: +1 Portal per floor & +10% XP",
    cursed      = "Void [Savage]: +1 Portal per floor & +10% XP",
    crackling   = "Volt [Savage]: +1 Portal per floor & +10% XP",
    opulent     = "Solar [Plentiful]: +2 Data Chests, +3 Breakables & loose floor drops",
    overgrown   = "Gale [Plentiful]: +2 Data Chests, +3 Breakables & loose floor drops",
    crystalline = "Frost [Plentiful]: +2 Data Chests, +3 Breakables & loose floor drops",
    forgotten   = "Null [Plentiful]: +2 Data Chests, +3 Breakables & loose floor drops",
}
local SHAPE_INFO = {
    labyrinth = "catacombs, 2-3 floors; guardian: the Hall Sentinel (Breaker drops)",
    warren    = "rooms and tunnels, 2-3 floors; guardian: the Burrowmother (Reaver drops)",
    grotto    = "winding caves, 2-3 floors; guardian: the Undertow Drake (Invoker drops)",
    expanse   = "open field, 1 floor + 4 Signal Nodes, Data Altar & Stray Signal; Field Mourner (Duelist drops)",
    treasury  = "catacombs [Treasury]: +2 extra Data Chests & loose floor drops",
    crypt     = "tunnels [Treasury]: +2 extra Data Chests & loose floor drops",
    hoard     = "caves [Treasury]: +2 extra Data Chests & loose floor drops",
    basin     = "open field [Treasury]: +2 extra Data Chests & loose floor drops",
    citadel   = "catacombs [Stockpile]: +5 extra Breakables per floor",
    bastion   = "tunnels [Stockpile]: +5 extra Breakables per floor",
    quarry    = "caves [Stockpile]: +5 extra Breakables per floor",
    ruin      = "open field [Stockpile]: +5 extra Breakables",
    catacomb  = "catacombs [Swarm]: +2 extra Portals per floor",
    hive      = "tunnels [Swarm]: +2 extra Portals per floor",
    den       = "caves [Swarm]: +2 extra Portals per floor",
    wastes    = "open field [Swarm]: +2 extra Portals",
    spire     = "catacombs [Sanctuary]: guaranteed Stray Signal & +30% Monument Gold",
    cloister  = "tunnels [Sanctuary]: guaranteed Stray Signal & +30% Monument Gold",
    alcove    = "caves [Sanctuary]: guaranteed Stray Signal & +30% Monument Gold",
    meadow    = "open field [Sanctuary]: guaranteed Stray Signal & +30% Monument Gold",
}

-- Known from the start (one or two of each kind), so a new player can open their first areas.
local STARTER_WORDS = { ashen = true, verdant = true, labyrinth = true, expanse = true, cradle = true, fracture = true }

local function knows(vars, word)
    return STARTER_WORDS[word] == true or (vars ~= nil and vars["word_" .. word] == 1)
end

-- Every word, in a fixed order (themes, shapes, dangers), for listing and for picking an unknown one.
local function all_words()
    local out = {}
    for _, w in ipairs(THEMES) do out[#out + 1] = w end
    for _, e in ipairs(SHAPES) do out[#out + 1] = e.word end
    for _, e in ipairs(DANGERS) do out[#out + 1] = e.word end
    return out
end

local function index_of(list, word)
    for i, w in ipairs(list) do
        if w == word then return i end
    end
    return nil
end

local function index_by_word(list, word)
    for i, entry in ipairs(list) do
        if entry.word == word then return i end
    end
    return nil
end

-- The words of a list as the player sees them: known words by name, the rest as "???".
local function shown(words, vars)
    local out = {}
    for _, w in ipairs(words) do out[#out + 1] = knows(vars, w) and w or "???" end
    return table.concat(out, ", ")
end

local function words_in(list)
    local out = {}
    for _, entry in ipairs(list) do out[#out + 1] = entry.word end
    return out
end

-- Deterministic 31-bit string hash (no bit library needed).
local function hash_words(a, b, c)
    local h = 7
    local s = a .. "/" .. b .. "/" .. c
    for i = 1, #s do
        h = (h * 31 + string.byte(s, i)) % 2147483647
    end
    if h == 0 then h = 1 end
    return h
end

local function capitalize(w)
    return string.upper(string.sub(w, 1, 1)) .. string.sub(w, 2)
end

-- A small Park-Miller generator, so one call can draw several numbers (world.random is seeded by the tick).
local function rng(seed)
    local state = seed % 2147483647
    if state <= 0 then state = state + 2147483646 end
    return function(lo, hi)
        state = (state * 48271) % 2147483647
        return lo + state % (hi - lo + 1)
    end
end

-- Today's event address: three words picked from the day number, posted on the terminal and the gate window. Anyone
-- may open it, known words or not (it does not teach them), and it is Rich and pays +50% experience on top of its
-- danger word's trait. The danger is never Nightmare, so a new player can take part.
local EVENT_XP_PERCENT = 25
local DAY_MS = 86400000

local function event_address(world)
    local day = math.floor((world.now_ms or 0) / DAY_MS)
    local roll = rng(day * 7919 + 104729)
    local safe = {}
    for i, e in ipairs(DANGERS) do if e.tier <= 1 then safe[#safe + 1] = i end end
    return roll(1, #THEMES), roll(1, #SHAPES), safe[roll(1, #safe)]
end

local function daily_bounty(world)
    local day = math.floor((world.now_ms or 0) / DAY_MS)
    local roll = rng(day * 13331 + 54321)
    return day, roll(1, 8), roll(1, 4)
end

local BOUNTY_MODS = { 20, 21, 22, 23, 24, 25, 26, 27, 75, 76, 77, 78 }

local ITEM_NAMES = {
    [1] = "Gold", [2] = "Data Scrap", [3] = "Ember Shard", [4] = "Hollow Shard",
    [5] = "Clean Fragment", [6] = "Virus Core",
    [7] = "Sentinel Seal",
    [10] = "Patch Vial", [11] = "Restore Ampoule", [12] = "Sovereign Ampoule",
    [13] = "Flux Cell", [14] = "Surge Cell", [15] = "Reboot Sigil",
    [16] = "Ward Stim", [17] = "Overclock Stim",
    [20] = "Keen Circuit", [21] = "Ruin Circuit", [22] = "Plated Circuit",
    [23] = "Bastion Circuit", [24] = "Stride Module", [25] = "Cipher Module",
    [26] = "Archive Index", [27] = "Apex Module",
    [30] = "Twin Fangs", [31] = "Paired Stilettos", [32] = "Gutting Fangs", [33] = "Null Razors", [34] = "Eclipse Twins",
    [35] = "Ashen Claymore", [36] = "Tempered Greatsword", [37] = "Gravecleaver", [38] = "Faultline Blade", [39] = "Sovereign Ruin",
    [40] = "Signal Rod", [41] = "Lattice Staff", [42] = "Archive Scepter", [43] = "Astral Conduit", [44] = "Keyframe Grimoire",
    [45] = "Rift Cleaver", [46] = "Jagged Halberd", [47] = "Headsman's Moon", [48] = "Cinder Waraxe", [49] = "Oblivion Reaver",
    [50] = "Data Shroud", [51] = "Weaver Coat", [52] = "Archive Vestments", [53] = "Phase Mantle", [54] = "Aether Raiment",
    [55] = "Runner Jacket", [56] = "Striker Harness", [57] = "Hollow Brigandine", [58] = "Static Carapace", [59] = "Vanguard Rig",
    [60] = "Ironclad Harness", [61] = "Bulwark Mail", [62] = "Cinder Plate", [63] = "Bastion Aegis", [64] = "Sentinel Dreadplate",
    [65] = "Pulse Bangle", [66] = "Signal Band", [67] = "Ember Charm", [68] = "Ward Seal", [69] = "Strider Crest",
    [70] = "Cipher Pendant", [71] = "Archivist's Locket", [72] = "Bloodstone Core", [73] = "Sentinel's Circlet", [74] = "Archivist's Keyframe",
    [75] = "Valkyrie Circuit", [76] = "Aether Core", [77] = "Titan Circuit", [78] = "Catalyst Node",
    [79] = "Rogue Tag", [80] = "Signal Treat",
    [81] = "Bypass Wire", [82] = "Radar Pulse", [83] = "Return Sigil",
    [84] = "Echo Shard", [85] = "Warden's Core Key", [86] = "Stabilized Trace", [87] = "Origin Keyframe",
    [88] = "Revive Shard", [89] = "Sunken Ledger", [90] = "Fractured Seal",
    [110] = "Chip: Interrupt Slam", [111] = "Chip: Link Follow-Up", [112] = "Chip: Hold for Rewrite",
    [113] = "Chip: Static Purge", [114] = "Chip: Execute", [115] = "Chip: Auto-Revive",
}

local function address_of(vars)
    local t = THEMES[(vars or {}).gate_theme_word or (vars or {}).gate_theme or 0]
    local s, d = SHAPES[(vars or {}).gate_shape or 0], DANGERS[(vars or {}).gate_danger or 0]
    if t == nil or s == nil or d == nil then return "somewhere" end
    return capitalize(t) .. " " .. capitalize(s.word) .. " of the " .. capitalize(d.word)
end

local function address_words(t, s, d)
    return capitalize(THEMES[t]) .. " " .. capitalize(SHAPES[s].word) .. " of the " .. capitalize(DANGERS[d].word)
end

-- The last few addresses a player opened, newest first, as world text (kept across restarts): "t,s,d|t,s,d|...".
local RECENT_MAX = 5

local function recent_addresses(world, player_id)
    local out = {}
    for ts, ss, ds in string.gmatch(world.get_world_text("gate.recent." .. player_id) or "", "(%d+),(%d+),(%d+)") do
        local t, s, d = tonumber(ts), tonumber(ss), tonumber(ds)
        if THEMES[t] and SHAPES[s] and DANGERS[d] then out[#out + 1] = { t, s, d } end
    end
    return out
end

local function remember_address(world, player_id, t, s, d)
    local keep = { t .. "," .. s .. "," .. d }
    for _, a in ipairs(recent_addresses(world, player_id)) do
        local k = a[1] .. "," .. a[2] .. "," .. a[3]
        if k ~= keep[1] and #keep < RECENT_MAX then keep[#keep + 1] = k end
    end
    world.set_world_text("gate.recent." .. player_id, table.concat(keep, "|"))
end

local GATE_STORE = {
    bookmarks = function(world, player_id)
        local out = {}
        for ts, ss, ds in string.gmatch(world.get_world_text("gate.bookmarks." .. player_id) or "", "(%d+),(%d+),(%d+)") do
            local t, s, d = tonumber(ts), tonumber(ss), tonumber(ds)
            if THEMES[t] and SHAPES[s] and DANGERS[d] then out[#out + 1] = { t, s, d } end
        end
        return out
    end,
    is_bookmarked = function(world, player_id, t, s, d)
        local raw = "|" .. (world.get_world_text("gate.bookmarks." .. player_id) or "") .. "|"
        return string.find(raw, "|" .. t .. "," .. s .. "," .. d .. "|", 1, true) ~= nil
    end,
    toggle_bookmark = function(world, player_id, t, s, d)
        local key = t .. "," .. s .. "," .. d
        local keep = {}
        local removed = false
        for ts, ss, ds in string.gmatch(world.get_world_text("gate.bookmarks." .. player_id) or "", "(%d+),(%d+),(%d+)") do
            local k = ts .. "," .. ss .. "," .. ds
            if k == key then removed = true else keep[#keep + 1] = k end
        end
        if not removed then
            table.insert(keep, 1, key)
            while #keep > 5 do table.remove(keep) end
        end
        world.set_world_text("gate.bookmarks." .. player_id, table.concat(keep, "|"))
        return not removed
    end,
    is_cleared = function(world, player_id, t, s, d)
        local raw = "|" .. (world.get_world_text("gate.cleared." .. player_id) or "") .. "|"
        return string.find(raw, "|" .. t .. "," .. s .. "," .. d .. "|", 1, true) ~= nil
    end,
    mark_cleared = function(world, player_id, t, s, d)
        if not (THEMES[t] and SHAPES[s] and DANGERS[d]) then return end
        local key = t .. "," .. s .. "," .. d
        local raw = world.get_world_text("gate.cleared." .. player_id) or ""
        if string.find("|" .. raw .. "|", "|" .. key .. "|", 1, true) then return end
        world.set_world_text("gate.cleared." .. player_id, raw == "" and key or (raw .. "|" .. key))
    end,
}


local CORRUPTED = "corrupted"
local LIFE = "hp"
local REWRITE_RANGE = 4          -- tiles, in each direction
local STATIC_PER_REWRITE = 15
local STATIC_MAX = 100
local STATIC_BACKLASH_FROM = 50
local STATIC_DRAIN = 5           -- per drain step in the plaza
local PLAZA_MAP = 1
local TOWN_MAPS = { [1] = true }
local function is_town(map_id) return TOWN_MAPS[map_id] == true end
local VOLATILE_EXTRA_STATIC = 10 -- a Volatile area's Rewrites add this much more

local function static_of(vars)
    return (vars or {}).static or 0
end

local function life_percent(npc)
    local hp = npc.vitals and npc.vitals[LIFE]
    if hp == nil or hp.max <= 0 then return 100 end
    return math.floor(hp.cur * 100 / hp.max)
end

-- The life percent at or below which [npc] can be rewritten. Guardians (ids 60-63) open earlier, so the window
-- outlasts a combo already in progress. (Plain numbers: main.lua is at Lua's 200-local limit.)
-- tools/balance_sim.py reads these two lines.
local function rewrite_threshold(npc)
    if npc.npc_id >= 60 and npc.npc_id <= 64 then return 45 end -- GUARDIAN_REWRITE_BELOW_PERCENT = 45
    return 35 -- REWRITE_BELOW_PERCENT = 35
end

local ARCHIVIST = "The Archivist"
local SILENT_THEME = 8
local OBLIVION_DANGER = 6
local EXPANSE_TEMPLATE = 5
local EXPANSE_SHAPE = 4

local RESIDENT_COLOR = "#C7D2FE"

local PARTY_MAX = 2
local PARTY_COLOR = "#86EFAC"

local function companion_of(id) return id + 10 end

-- Resident ids in the player's party, in order (from the engine's companion list, or an override written this tick).
local function party_of(player, override)
    if override ~= nil then return override end
    local out = {}
    for _, n in ipairs(player.companions or {}) do
        if shared.RESIDENTS and shared.RESIDENTS[n - 10] ~= nil then out[#out + 1] = n - 10 end
    end
    return out
end

local function has(list, id)
    for _, v in ipairs(list) do if v == id then return true end end
    return false
end

local LINK_MAX = 100

local LINK_COLOR = "#E879F9"
local CLASS_ANIMATION = { Duelist = 7, Breaker = 13, Invoker = 16, Reaver = 14 }

local NOT_MONSTERS = { [1] = true, [2] = true, [3] = true, [4] = true, [5] = true, [6] = true, [7] = true, [8] = true, [9] = true, [10] = true, [11] = true, [12] = true, [13] = true, [14] = true, [15] = true, [16] = true, [17] = true, [95] = true, [96] = true, [97] = true, [98] = true, [99] = true, [101] = true, [102] = true, [103] = true, [104] = true }

local function is_monster(npc)
    if not npc.is_alive or NOT_MONSTERS[npc.npc_id] or (npc.npc_id >= 70 and npc.npc_id <= 87) then return false end
    local id = npc.instance_id or ""
    return string.find(id, "companion-", 1, true) ~= 1 and string.find(id, "pet-", 1, true) ~= 1
end

-- Party members standing on the player's map, as { id = resident id, npc = their companion instance }.
local function party_here(world, player)
    local here = {}
    local party = party_of(player)
    if #party == 0 then return here end
    local npcs = world.npcs_on_map(player.map_id)
    for _, id in ipairs(party) do
        local inst = "companion-" .. player.id .. "-" .. companion_of(id)
        for _, n in ipairs(npcs) do
            if n.instance_id == inst and n.is_alive then here[#here + 1] = { id = id, npc = n } end
        end
    end
    return here
end

local PENDING_WAVES = {}
local PENDING_SLAMS = {}
local BRUISER_CD = {}

local FRAGMENT_COLOR = "#7DD3FC"

local function fragment_say(world, player_id, text)
    world.send_message(player_id, "[Fragment] " .. text, FRAGMENT_COLOR)
end

shared.THEMES = THEMES
shared.THEME_META = THEME_META
shared.THEME_ELEMENTS = THEME_ELEMENTS
shared.SHAPES = SHAPES
shared.DANGERS = DANGERS
shared.TIER_NAMES = TIER_NAMES
shared.SECRET_ADDRESSES = SECRET_ADDRESSES
shared.TIER_MIN_LEVEL = TIER_MIN_LEVEL
shared.DEPTHS_FLOOR = DEPTHS_FLOOR
shared.FIRST_FLOORS = FIRST_FLOORS
shared.BONUS_FLOOR_TIER = BONUS_FLOOR_TIER
shared.TRAITS = TRAITS
shared.TRAIT_ORDER = TRAIT_ORDER
shared.THEME_INFO = THEME_INFO
shared.SHAPE_INFO = SHAPE_INFO
shared.STARTER_WORDS = STARTER_WORDS
shared.EVENT_XP_PERCENT = EVENT_XP_PERCENT
shared.DAY_MS = DAY_MS
shared.BOUNTY_MODS = BOUNTY_MODS
shared.ITEM_NAMES = ITEM_NAMES
shared.RECENT_MAX = RECENT_MAX
shared.GATE_STORE = GATE_STORE
shared.CORRUPTED = CORRUPTED
shared.LIFE = LIFE
shared.REWRITE_RANGE = REWRITE_RANGE
shared.STATIC_PER_REWRITE = STATIC_PER_REWRITE
shared.STATIC_MAX = STATIC_MAX
shared.STATIC_BACKLASH_FROM = STATIC_BACKLASH_FROM
shared.STATIC_DRAIN = STATIC_DRAIN
shared.PLAZA_MAP = PLAZA_MAP
shared.TOWN_MAPS = TOWN_MAPS
shared.is_town = is_town
shared.home_town_info = function(_player)
    return PLAZA_MAP, 31, 24, "Nullgate Plaza"
end
shared.VOLATILE_EXTRA_STATIC = VOLATILE_EXTRA_STATIC
shared.SILENT_THEME = SILENT_THEME
shared.OBLIVION_DANGER = OBLIVION_DANGER
shared.EXPANSE_TEMPLATE = EXPANSE_TEMPLATE
shared.EXPANSE_SHAPE = EXPANSE_SHAPE
shared.PARTY_MAX = PARTY_MAX
shared.PARTY_COLOR = PARTY_COLOR
shared.RESIDENT_COLOR = RESIDENT_COLOR
shared.LINK_MAX = LINK_MAX
shared.LINK_COLOR = LINK_COLOR
shared.CLASS_ANIMATION = CLASS_ANIMATION
shared.NOT_MONSTERS = NOT_MONSTERS
shared.FRAGMENT_COLOR = FRAGMENT_COLOR
shared.theme_biome = theme_biome
shared.theme_mod_of = theme_mod_of
shared.tier_for_level = tier_for_level
shared.floors_for = floors_for
shared.area_line = area_line
shared.trait_index = trait_index
shared.trait_of = trait_of
shared.knows = knows
shared.all_words = all_words
shared.index_of = index_of
shared.index_by_word = index_by_word
shared.shown = shown
shared.words_in = words_in
shared.hash_words = hash_words
shared.capitalize = capitalize
shared.rng = rng
shared.pick = function(world, list) return list[rng(world.random(1, 2147483646))(1, #list)] end
shared.event_address = event_address
shared.daily_bounty = daily_bounty
shared.address_of = address_of
shared.address_words = address_words
shared.recent_addresses = recent_addresses
shared.remember_address = remember_address
shared.static_of = static_of
shared.life_percent = life_percent
shared.rewrite_threshold = rewrite_threshold
shared.companion_of = companion_of
shared.party_of = party_of
shared.has = has
shared.is_monster = is_monster
shared.party_here = party_here
shared.fragment_say = fragment_say
shared.PENDING_WAVES = PENDING_WAVES
shared.PENDING_SLAMS = PENDING_SLAMS
shared.BRUISER_CD = BRUISER_CD
shared.ARCHIVIST = ARCHIVIST
shared.GOLD_ITEM = 1
shared.CLEAN_FRAGMENT = 5
shared.VIRUS_CORE = 6
shared.GUARDIAN_XP = 200
shared.GUARDIAN_IDS = { [60] = "the Hall Sentinel", [61] = "the Burrowmother", [62] = "the Undertow Drake", [63] = "the Field Mourner" }
