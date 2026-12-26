-- Keyword Gates, Gate Terminal, Archive Monuments, and Extraction
local OS_APPS = shared.OS_APPS

local THEMES, THEME_META, THEME_ELEMENTS, SHAPES, DANGERS, TIER_NAMES = shared.THEMES, shared.THEME_META, shared.THEME_ELEMENTS, shared.SHAPES, shared.DANGERS, shared.TIER_NAMES
local SECRET_ADDRESSES, TRAITS, THEME_INFO, SHAPE_INFO, EVENT_XP_PERCENT, BOUNTY_MODS = shared.SECRET_ADDRESSES, shared.TRAITS, shared.THEME_INFO, shared.SHAPE_INFO, shared.EVENT_XP_PERCENT, shared.BOUNTY_MODS
local ITEM_NAMES, GATE_STORE, PLAZA_MAP, FRAGMENT_COLOR = shared.ITEM_NAMES, shared.GATE_STORE, shared.PLAZA_MAP, shared.FRAGMENT_COLOR
local GUARDIAN_XP, GUARDIAN_IDS = shared.GUARDIAN_XP, shared.GUARDIAN_IDS

-- Opens the area for theme index t, shape index s and danger index d (all already checked), if the player shared.knows
-- forward: shared.QUEST_GATES, shared.open_quest_gate
do
    shared.QUEST_GATES = {
        [2] = { qid = 2, quest = "Harder Things", words = { "shattered", "vault", "echo" }, title = "Shattered Vault of the Echo", theme = 3, shape = 2, map = 3, tier = 0, trait = nil, item = 84, intro = "The sealed address locks in. Hollow echoes ripple through the Vault — defeat the Guardian and claim the Echo Shard from the Archive Monument." },
        [3] = { qid = 3, quest = "The Guardians", words = { "crowned", "sanctum", "warden" }, title = "Crowned Sanctum of the Warden", theme = 4, shape = 1, map = 2, tier = 1, trait = nil, item = 85, intro = "Golden static surrounds the Sanctum. Defeat the Warden Guardian on Floor 2 and claim the Warden's Core Key." },
        [5] = { qid = 5, quest = "Static Interference", words = { "glitched", "reliquary", "phantom" }, title = "Glitched Reliquary of the Phantom", theme = 5, shape = 3, map = 4, tier = 1, trait = "volatile", item = 86, intro = "Cyan interference spikes across the Reliquary. Clear the Guardian and extract the Stabilized Trace from the Archive Monument." },
        [12] = { qid = 12, quest = "The Sunken Archive", words = { "drowned", "crypt", "wraith" }, title = "Sunken Archive of the Wraith", theme = 2, shape = 2, map = 3, tier = 1, trait = "haunted", item = 89, intro = "Cold brackish water floods the Sunken Archive. Watch for Rogue Divers, defeat the Guardian, and claim the Sunken Ledger." },
        [13] = { qid = 13, quest = "Ashen Bastion", words = { "volcanic", "citadel", "maelstrom" }, title = "Ashen Bastion of the Maelstrom", theme = 1, shape = 1, map = 9, tier = 2, trait = "frenzied", item = 90, intro = "WARNING: High-static Nightmare sector. Fight through the Depths, defeat the Guardian, and claim the Fractured Seal." },
        [7] = { qid = 7, quest = "Origin Breach", words = { "nullified", "abyss", "origin" }, title = "Nullified Abyss of the Origin", theme = 8, shape = 1, map = 9, tier = 2, trait = "volatile", item = 87, intro = "WARNING: Entering pre-wipe Origin sector. Fight through the Depths, defeat the Guardian, and recover the Origin Keyframe." },
    }

    shared.open_quest_gate = function(player_id, vars, world, qid)
        local qg = shared.QUEST_GATES[qid]
        if qg == nil then return end
        if (vars["quest_active_" .. qid] or 0) <= 0 then
            world.send_message(player_id, "The Gate rejects '" .. qg.title .. "' — this sealed address only responds while the contract '" .. qg.quest .. "' is active.", "#F87171")
            return
        end
        local fresh_opener = world.get_player(player_id)
        if fresh_opener and shared.enforce_companion_cap then
            shared.enforce_companion_cap(fresh_opener, world)
        end
        local seed = shared.hash_words(qg.words[1], qg.words[2], qg.words[3])
        world.set_variable(player_id, "gate_theme", qg.theme)
        world.set_variable(player_id, "gate_theme_word", qg.theme)
        world.set_variable(player_id, "gate_shape", qg.shape)
        world.set_variable(player_id, "gate_danger", qg.tier == 0 and 1 or (qg.tier == 1 and 3 or 5))
        world.set_variable(player_id, "gate_runs", ((vars or {}).gate_runs or 0) + 1)
        world.set_variable(player_id, "dungeon_tier", qg.tier)
        world.set_variable(player_id, "gate_trait", shared.trait_index(qg.trait))
        world.set_variable(player_id, "gate_event", 0)
        world.set_variable(player_id, "gate_bonus_loot", 0)
        world.set_variable(player_id, "radar_map_id", 0)
        world.set_variable(player_id, "quest_gate_id", qid)
        world.set_variable(player_id, "rewrite_ready", 0)
        world.set_variable(player_id, "gate_seed", seed)
        world.set_run_seed(player_id, seed)
        world.set_state("run_start:" .. player_id, { tick = world.tick, rewrites = ((vars or {}).rewrites or 0) })
        local who = world.get_player(player_id)
        if who ~= nil then
            world.animation(who.map_id, who.x, who.y, 18)
            world.floating_text(who.map_id, who.x, who.y - 1, "QUEST GATE LOCK", "info", "#FDE047")
            world.set_state("latest_plaza_gate", {
                host_id = player_id, host = who.name,
                t = qg.theme, s = qg.shape, d = qg.tier == 0 and 1 or (qg.tier == 1 and 3 or 5),
                qid = qid, at = world.tick,
            })
        end
        world.send_message(player_id, "[Contract Gate] " .. qg.title .. " [" .. seed .. "]", "#FDE047")
        world.send_message(player_id, qg.intro, "#67E8F9")
        world.warp_player(player_id, qg.map, 0, 0)
    end
end

-- all three words, or the three words are today's event address.
function shared.open_gate(player_id, vars, world, t, s, d, bypass_words)
    local a, b, c = THEMES[t], SHAPES[s].word, DANGERS[d].word
    local et, es, ed = shared.event_address(world)
    local is_event = (t == et and s == es and d == ed)
    if not is_event and not bypass_words then
        for _, w in ipairs({ a, b, c }) do
            if not shared.knows(vars, w) then
                world.send_message(player_id, "The gate does not recognise \"" .. w .. "\" yet. Find it in an Archive Monument.", "#F87171")
                return
            end
        end
    end
    local fresh_opener = world.get_player(player_id)
    if fresh_opener and shared.enforce_companion_cap then
        shared.enforce_companion_cap(fresh_opener, world)
    end
    local seed = shared.hash_words(a, b, c)
    local trait = DANGERS[d].trait
    local biome = shared.theme_biome(t)
    local tmeta = THEME_META[t]
    local smod = SHAPES[s].mod
    world.set_variable(player_id, "gate_theme", biome)
    world.set_variable(player_id, "gate_theme_word", t)
    world.set_variable(player_id, "gate_shape", s)
    world.set_variable(player_id, "gate_danger", d)
    world.set_variable(player_id, "gate_runs", ((vars or {}).gate_runs or 0) + 1)
    world.set_variable(player_id, "dungeon_tier", DANGERS[d].tier)
    world.set_variable(player_id, "gate_trait", shared.trait_index(trait))
    world.set_variable(player_id, "gate_event", is_event and 1 or 0)
    local has_bonus_loot = (trait == "bountiful" or (tmeta and tmeta.mod == "plentiful") or smod == "treasury")
    world.set_variable(player_id, "gate_bonus_loot", has_bonus_loot and 1 or 0)
    world.set_variable(player_id, "radar_map_id", 0)
    world.set_variable(player_id, "quest_gate_id", 0)
    world.set_variable(player_id, "rewrite_ready", 0)
    world.set_variable(player_id, "gate_seed", seed)
    world.set_run_seed(player_id, seed)
    world.set_state("run_start:" .. player_id, { tick = world.tick, rewrites = ((vars or {}).rewrites or 0) })
    shared.remember_address(world, player_id, t, s, d)
    local address = shared.address_words(t, s, d)
    world.send_message(player_id, "[Gate] " .. address .. " [" .. seed .. "]" .. (is_event and ("  *EVENT +" .. EVENT_XP_PERCENT .. "% XP*") or ""), "#67E8F9")
    local mod_parts = {}
    if trait ~= nil then mod_parts[#mod_parts + 1] = TRAITS[trait].name end
    if tmeta and tmeta.mod then mod_parts[#mod_parts + 1] = shared.capitalize(tmeta.mod) end
    if smod then mod_parts[#mod_parts + 1] = shared.capitalize(smod) end
    local elem = THEME_ELEMENTS[biome]
    if elem ~= nil then
        local res_pct = (tmeta and tmeta.mod == "resonant") and 30 or 15
        mod_parts[#mod_parts + 1] = elem.name .. " +" .. res_pct .. "%"
    end
    if #mod_parts > 0 then
        world.send_message(player_id, "[Mods] " .. table.concat(mod_parts, " | "), (elem and elem.color) or "#A5B4FC")
    end
    local who = world.get_player(player_id)
    if who ~= nil then
        world.animation(who.map_id, who.x, who.y, 18)
        world.floating_text(who.map_id, who.x, who.y - 1, "GATE LOCK", "info", "#42F0EA")
        if not bypass_words then
            world.set_state("latest_plaza_gate", {
                host_id = player_id, host = who.name,
                t = t, s = s, d = d, qid = 0, at = world.tick,
            })
        end
    end
    shared.plaza_gossip("gate", world, { who = who and who.name or "someone", address = address, danger = c })
    if DANGERS[d].tier >= 1 then
        shared.forum_event(DANGERS[d].tier >= 2 and "deep" or "gate", world, { who = who and who.name or "someone", address = address })
    end
    local secret = SECRET_ADDRESSES[a .. " " .. b .. " " .. c]
    if secret ~= nil then
        world.send_message(player_id, "The gate stutters. This address was never meant to be listed: " .. secret.name .. ".", "#E879F9")
        world.warp_player(player_id, secret.map, secret.x, secret.y)
        return
    end
    if ((vars or {}).story or 0) == 4 and a == "ashen" and b == "expanse" and c == "cradle" then
        world.send_message(player_id, "WARNING: The familiar address has fractured into a Corrupted Plaza!", "#F87171")
        world.warp_player(player_id, 12, 40, 35)
        world.send_mail(player_id, "The Archivist", "The address broke",
            "You saw it too -- even starter addresses are shifting now. Collect 3 Virus Cores by Rewriting Corrupted monsters so we can force open the Zero Sector.")
        world.set_variable(player_id, "story", 5)
        world.send_message(player_id, "New thread: Collect 3 Virus Cores by Rewriting Corrupted monsters.", "#C4B5FD")
        return
    end
    world.warp_player(player_id, SHAPES[s].map, 0, 0)
end

register.command("gates", "Lists the words the gate understands", 0, function(player, args, world)
    local vars = player.variables
    world.send_message(player.id, "Themes: " .. shared.shown(THEMES, vars), "#A5B4FC")
    world.send_message(player.id, "Shapes: " .. shared.shown(shared.words_in(SHAPES), vars), "#A5B4FC")
    world.send_message(player.id, "Dangers: " .. shared.shown(shared.words_in(DANGERS), vars), "#A5B4FC")
    local et, es, ed = shared.event_address(world)
    world.send_message(player.id, "Event today: " .. shared.address_words(et, es, ed) .. " (/gate event)", "#FDE68A")
    world.send_message(player.id, "Open an area with /gate (a window), /gate <theme> <shape> <danger>, /gate last, or at the Gate Terminal.", "#94A3B8")
    return true
end)

-- Share an address in map chat, the way players trade them (and expose 1-tap Join).
function shared.share_address(player, world, t, s, d)
    world.set_state("latest_plaza_gate", {
        host_id = player.id, host = player.name,
        t = t, s = s, d = d, qid = 0, at = world.tick,
    })
    world.broadcast("[Address] " .. player.name .. " shares: " .. THEMES[t] .. " " .. SHAPES[s].word .. " " .. DANGERS[d].word .. " (/gate join)", player.map_id, "#67E8F9")
end

local function fresh_shared_gate(world, player_id)
    local st = world.get_state("latest_plaza_gate")
    if st == nil or (st.host_id or "") == "" or st.host_id == player_id then return nil end
    local at = tonumber(st.at) or 0
    if at > world.tick or (world.tick - at) > 3600 then return nil end
    local t, s, d = tonumber(st.t) or 0, tonumber(st.s) or 0, tonumber(st.d) or 0
    if THEMES[t] == nil or SHAPES[s] == nil or DANGERS[d] == nil then return nil end
    return { host_id = st.host_id, host = st.host or "Ally", t = t, s = s, d = d, qid = tonumber(st.qid) or 0 }
end

local function join_shared_gate(player, world)
    local sg = fresh_shared_gate(world, player.id)
    if sg == nil then
        world.send_message(player.id, "No active teammate Gate to join right now.", "#94A3B8")
        return false
    end
    world.send_message(player.id, "[Co-op] Joining " .. sg.host .. "'s Gate: " .. shared.address_words(sg.t, sg.s, sg.d) .. "!", "#67E8F9")
    shared.open_gate(player.id, player.variables or {}, world, sg.t, sg.s, sg.d, true)
    return true
end

-- forward: shared.gate_window -- the Gate window, below
-- forward: shared.party_rows, shared.party_toggle, shared.party_react -- party members (roadmap 6.3), below

register.command("gate", "Opens an area from three keywords: /gate <theme> <shape> <danger> (or last, event, share, join)", 0, function(player, args, world)
    local sub = string.lower(args[1] or "")
    if #args == 0 then
        shared.gate_window(player, world)
        return true
    elseif #args == 1 and sub == "join" then
        join_shared_gate(player, world)
        return true
    elseif #args == 1 and (sub == "last" or sub == "share") then
        local last = shared.recent_addresses(world, player.id)[1]
        if last == nil then
            world.send_message(player.id, "You have not opened a gate yet.", "#94A3B8")
        elseif sub == "last" then
            shared.open_gate(player.id, player.variables, world, last[1], last[2], last[3])
        else
            shared.share_address(player, world, last[1], last[2], last[3])
        end
        return true
    elseif #args == 1 and sub == "event" then
        local t, s, d = shared.event_address(world)
        shared.open_gate(player.id, player.variables, world, t, s, d)
        return true
    elseif #args ~= 3 then
        world.send_message(player.id, "Usage: /gate <theme> <shape> <danger>, /gate last, /gate event, /gate share  (see /gates)", "#F87171")
        return true
    end
    local a, b, c = string.lower(args[1]), string.lower(args[2]), string.lower(args[3])
    for qid, qg in pairs(shared.QUEST_GATES) do
        if qg.words[1] == a and qg.words[2] == b and qg.words[3] == c then
            shared.open_quest_gate(player.id, player.variables or {}, world, qid)
            return true
        end
    end
    local t, s, d = shared.index_of(THEMES, a), shared.index_by_word(SHAPES, b), shared.index_by_word(DANGERS, c)
    if not t or not s or not d then
        world.send_message(player.id, "The gate does not answer to \"" .. a .. " " .. b .. " " .. c .. "\". Try /gates.", "#F87171")
        return true
    end
    shared.open_gate(player.id, player.variables, world, t, s, d)
    return true
end)


-- The Gate window ------------------------------------------------------------------------------------------------
--
-- The Gate Terminal's "Open a gate" (and /gate with no words) opens a window instead of typing: tap one known word of
-- each kind, read what the address will be, and open it. The picks are player variables gate_pick_t/s/d (word
-- indexes, 0 = none). Unknown words show as one "???" row per kind. Below the words: today's event address and the
-- player's recent addresses, each a row to tap.

local GATE_WINDOW = "gate"

local function picks(vars)
    vars = vars or {}
    return vars.gate_pick_t or 0, vars.gate_pick_s or 0, vars.gate_pick_d or 0
end

local function theme_word(w) return w end
local function entry_word(e) return e.word end

shared.gate_window = function(player, world, vars, party)
    vars = vars or player.variables or {}
    local pt, ps, pd = picks(vars)
    local et, es, ed = shared.event_address(world)
    local function slot(list, i, word_of)
        if list[i] == nil then return "___" end
        return shared.capitalize(word_of(list[i]))
    end
    local lines = {
        "ADDRESS > " .. slot(THEMES, pt, theme_word) .. " " .. slot(SHAPES, ps, entry_word) .. " of the " .. slot(DANGERS, pd, entry_word),
    }
    if THEMES[pt] then
        lines[#lines + 1] = "Theme: " .. THEME_INFO[THEMES[pt]]
        local elem = THEME_ELEMENTS[shared.theme_biome(pt)]
        local tmeta = THEME_META[pt] or {}
        if elem then
            lines[#lines + 1] = "Element: " .. elem.name .. (tmeta.mod == "resonant" and " (+30%)" or "")
        end
    end
    if SHAPES[ps] then lines[#lines + 1] = "Shape: " .. SHAPE_INFO[SHAPES[ps].word] end
    if DANGERS[pd] then
        local e = DANGERS[pd]
        local t = e.trait and TRAITS[e.trait]
        lines[#lines + 1] = "Danger: " .. TIER_NAMES[e.tier] .. (t and (". " .. t.name .. ": " .. t.text) or ".")
        if SHAPES[ps] then lines[#lines + 1] = shared.area_line(player, SHAPES[ps], e) end
    end
    lines[#lines + 1] = "Event today: " .. shared.address_words(et, es, ed) .. " (anyone may open it: +" .. EVENT_XP_PERCENT .. "% experience, Rich caches)"
    local party_list, party_text = shared.party_rows(player, vars, party, world)
    lines[#lines + 1] = party_text

    -- 6x3 STATUS matrix (Field Type, Dungeon, Area Level, Monsters, Items/Cache, Danger/Trait x Part A/B/C).
    -- '.' = unaffected, 'B' = neutral/structural, 'G' = beneficial/bonus, 'P' = harsher/hazard.
    local grid = {}
    for r = 1, 6 do grid[r] = { ".", ".", "." } end
    if THEMES[pt] then
        local meta = THEME_META[pt] or {}
        local biome = meta.biome or pt
        local mod = meta.mod
        if biome == 1 or biome == 3 then grid[1][1] = "P"
        elseif biome == 4 or biome == 6 then grid[1][1] = "G"
        else grid[1][1] = "B" end
        grid[4][1] = (biome == 3 or mod == "savage") and "P" or "B"
        if biome == 4 and mod == nil then grid[5][1] = "G" end
        if mod == "resonant" then
            grid[1][1], grid[6][1] = "B", "B"
        elseif mod == "savage" then
            grid[1][1], grid[2][1], grid[4][1], grid[6][1] = "P", "P", "P", "P"
        elseif mod == "plentiful" then
            grid[1][1], grid[5][1] = "G", "G"
        end
    end
    if SHAPES[ps] then
        local s = SHAPES[ps]
        if s.map == 5 then
            grid[1][2] = "B"
        else
            grid[2][2], grid[3][2] = "B", "B"
        end
        if s.mod == "treasury" or s.mod == "stockpile" then
            grid[5][2] = "G"
        elseif s.mod == "swarm" then
            grid[2][2], grid[4][2] = "P", "P"
        elseif s.mod == "sanctuary" then
            grid[2][2], grid[5][2], grid[6][2] = "G", "G", "G"
        end
    end
    if DANGERS[pd] then
        local d = DANGERS[pd]
        if d.tier == 0 then
            grid[3][3] = "G"
        elseif d.tier == 1 then
            grid[3][3], grid[4][3] = "B", "P"
        else
            grid[2][3], grid[3][3], grid[4][3] = "P", "P", "P"
        end
        local tr = d.trait
        if tr == nil then
            if d.tier >= 1 then grid[6][3] = "B" end
        elseif tr == "calm" then
            grid[4][3], grid[6][3] = "G", "G"
        elseif tr == "rich" or tr == "gilded" or tr == "bountiful" then
            grid[5][3], grid[6][3] = "G", "G"
        elseif tr == "learned" then
            grid[5][3], grid[6][3] = "G", "B"
        elseif tr == "purified" then
            grid[6][3] = "G"
        elseif tr == "overcharged" then
            grid[6][3] = "B"
        elseif tr == "volatile" then
            grid[5][3], grid[6][3] = "G", "P"
        elseif tr == "brutal" or tr == "swift" or tr == "haunted" then
            grid[4][3], grid[6][3] = "P", "P"
        elseif tr == "frenzied" then
            grid[2][3], grid[4][3], grid[6][3] = "P", "P", "P"
        end
    end
    local row_strs = {}
    for r = 1, 6 do row_strs[r] = grid[r][1] .. grid[r][2] .. grid[r][3] end
    lines[#lines + 1] = "Matrix: " .. table.concat(row_strs, ",")

    local rows = {}
    local function word_rows(kind, label, list, word_of, picked)
        local hidden = 0
        for i, entry in ipairs(list) do
            local w = word_of(entry)
            if shared.knows(vars, w) then
                local note = ""
                if kind == "d" then
                    note = " - " .. TIER_NAMES[entry.tier] .. (entry.trait and (", " .. TRAITS[entry.trait].name) or "")
                end
                rows[#rows + 1] = { label = (i == picked and "> " or "") .. label, value = w .. note, action = kind .. ":" .. i }
            else
                hidden = hidden + 1
            end
        end
        if hidden > 0 then rows[#rows + 1] = { label = label, value = "??? (" .. hidden .. " more to find)" } end
    end
    local sg = fresh_shared_gate(world, player.id)
    local recents = shared.recent_addresses(world, player.id)
    local has_recent = #recents > 0
    if sg ~= nil then
        rows[#rows + 1] = { label = "[JOIN]", value = sg.host .. ": " .. shared.address_words(sg.t, sg.s, sg.d), action = "j:" .. sg.t .. "," .. sg.s .. "," .. sg.d }
    end
    for _, qid in ipairs({ 2, 3, 5, 12, 13, 7 }) do
        if (vars["quest_active_" .. qid] or 0) > 0 and shared.QUEST_GATES[qid] then
            local qg = shared.QUEST_GATES[qid]
            rows[#rows + 1] = { label = "[QUEST]", value = qg.title .. " (" .. qg.quest .. ")", action = "q:" .. qid }
        end
    end
    rows[#rows + 1] = { label = "Event", value = shared.address_words(et, es, ed), action = "e" }
    for _, a in ipairs(recents) do
        rows[#rows + 1] = { label = "Recent", value = shared.address_words(a[1], a[2], a[3]), action = "r:" .. a[1] .. "," .. a[2] .. "," .. a[3] }
    end
    local complete = THEMES[pt] ~= nil and SHAPES[ps] ~= nil and DANGERS[pd] ~= nil
    if complete then
        lines[1] = lines[1] .. (GATE_STORE.is_cleared(world, player.id, pt, ps, pd) and " [CLEARED]" or " [UNEXPLORED]")
    end
    for _, a in ipairs(GATE_STORE.bookmarks(world, player.id)) do
        rows[#rows + 1] = { label = "Bookmark", value = shared.address_words(a[1], a[2], a[3]), action = "b:" .. a[1] .. "," .. a[2] .. "," .. a[3] }
    end
    for _, row in ipairs(party_list) do rows[#rows + 1] = row end
    word_rows("t", "Theme", THEMES, theme_word, pt)
    word_rows("s", "Shape", SHAPES, entry_word, ps)
    word_rows("d", "Danger", DANGERS, entry_word, pd)
    local is_bm = complete and GATE_STORE.is_bookmarked(world, player.id, pt, ps, pd)
    local footer_btns
    if sg ~= nil then
        local short_host = string.sub(sg.host, 1, 10)
        footer_btns = {
            { id = "open", label = "Open gate", enabled = complete },
            { id = "join_shared", label = "Join " .. short_host },
            { id = "rerun_last", label = "Last Gate", enabled = has_recent },
            { id = "bookmark", label = is_bm and "Unsave" or "Save", enabled = complete },
            { id = "random", label = "Random" },
            { id = "companions", label = "Companions" },
        }
    else
        footer_btns = {
            { id = "open", label = "Open gate", enabled = complete },
            { id = "rerun_last", label = "Last Gate", enabled = has_recent },
            { id = "bookmark", label = is_bm and "Unsave" or "Save", enabled = complete },
            { id = "random", label = "Random" },
            { id = "share", label = "Share", enabled = complete },
            { id = "companions", label = "Companions" },
        }
    end
    world.open_window(player.id, {
        name = GATE_WINDOW, hook = "gate_window", title = "Fragment Gate",
        lines = lines,
        rows = rows,
        buttons = footer_btns,
    })
end

-- Sets the picks and redraws (variables written this tick are not in player.variables yet, so pass them along).
local function set_picks(player, world, t, s, d)
    world.set_variable(player.id, "gate_pick_t", t)
    world.set_variable(player.id, "gate_pick_s", s)
    world.set_variable(player.id, "gate_pick_d", d)
    local vars = {}
    for k, v in pairs(player.variables or {}) do vars[k] = v end
    vars.gate_pick_t, vars.gate_pick_s, vars.gate_pick_d = t, s, d
    shared.gate_window(player, world, vars)
end

register.event_command("gate_window", function(player, event_id, params, world)
    local b = params.button or ""
    local vars = player.variables or {}
    local pt, ps, pd = picks(vars)
    local kind, rest = string.match(b, "^(%a):(.*)$")
    if b == "close" then
        world.close_window(player.id, GATE_WINDOW)
    elseif b == "join_shared" or kind == "j" then
        world.close_window(player.id, GATE_WINDOW)
        join_shared_gate(player, world)
    elseif b == "rerun_last" then
        local last = shared.recent_addresses(world, player.id)[1]
        if last == nil then
            world.send_message(player.id, "You have not opened a gate yet.", "#94A3B8")
            return
        end
        world.close_window(player.id, GATE_WINDOW)
        shared.open_gate(player.id, vars, world, last[1], last[2], last[3])
    elseif b == "open" or b == "e" or kind == "r" or kind == "b" then
        local t, s, d = pt, ps, pd
        if b == "e" then
            t, s, d = shared.event_address(world)
        elseif kind == "r" or kind == "b" then
            local x, y, z = string.match(rest, "(%d+),(%d+),(%d+)")
            t, s, d = tonumber(x), tonumber(y), tonumber(z)
        end
        if THEMES[t] == nil or SHAPES[s] == nil or DANGERS[d] == nil then
            world.send_message(player.id, "The terminal flickers: the address is incomplete.", "#F87171")
            return
        end
        world.close_window(player.id, GATE_WINDOW)
        shared.open_gate(player.id, vars, world, t, s, d)
    elseif b == "bookmark" then
        if THEMES[pt] and SHAPES[ps] and DANGERS[pd] then
            local saved = GATE_STORE.toggle_bookmark(world, player.id, pt, ps, pd)
            world.send_message(player.id, (saved and "Bookmarked: " or "Removed bookmark: ") .. shared.address_words(pt, ps, pd), "#67E8F9")
            shared.gate_window(player, world, vars)
        end
    elseif b == "share" then
        if THEMES[pt] and SHAPES[ps] and DANGERS[pd] then shared.share_address(player, world, pt, ps, pd) end
    elseif b == "companions" then
        world.close_window(player.id, GATE_WINDOW)
        shared.party_window(player, world)
    elseif b == "clear" then
        set_picks(player, world, 0, 0, 0)
    elseif b == "random" then
        local roll = shared.rng(world.random(1, 2147483646))
        local function pick_known(list, word_of)
            local known = {}
            for i, e in ipairs(list) do if shared.knows(vars, word_of(e)) then known[#known + 1] = i end end
            if #known == 0 then return 0 end
            return known[roll(1, #known)]
        end
        set_picks(player, world, pick_known(THEMES, theme_word), pick_known(SHAPES, entry_word), pick_known(DANGERS, entry_word))
    elseif kind == "q" then
        world.close_window(player.id, GATE_WINDOW)
        shared.open_quest_gate(player.id, vars, world, tonumber(rest) or 0)
    elseif kind == "p" then
        shared.gate_window(player, world, nil, shared.party_toggle(player, world, tonumber(rest) or 0))
    elseif kind == "t" or kind == "s" or kind == "d" then
        local i = tonumber(rest) or 0
        if kind == "t" then pt = i elseif kind == "s" then ps = i else pd = i end
        set_picks(player, world, pt, ps, pd)
    end
end)

-- The Gate Terminal's "Open a gate" choice.
register.event_command("gate_open_window", function(player, event_id, params, world) shared.gate_window(player, world) end)

local PARTY_WINDOW = "party_roster"
function shared.party_window(player, world, override)
    if shared.sync_companion_levels then shared.sync_companion_levels(player, world) end
    local fresh = world.get_player(player.id) or player
    local vars = fresh.variables or {}
    local rows, summary = shared.party_rows(fresh, vars, override, world)
    local ord = vars.party_order or 0
    local ordNames = { [0] = "Balanced", [1] = "Aggressive", [2] = "Defensive" }
    world.open_window(player.id, {
        name = PARTY_WINDOW, hook = "party_window", title = "Companion Roster",
        lines = { summary, "Tactics: " .. (ordNames[ord] or "Balanced") .. " (or /order, /gift <name>)" },
        rows = rows,
        buttons = {
            { id = "ord:0", label = (ord == 0 and "> " or "") .. "Balanced" },
            { id = "ord:1", label = (ord == 1 and "> " or "") .. "Aggressive" },
            { id = "ord:2", label = (ord == 2 and "> " or "") .. "Defensive" },
            { id = "equip_party", label = "Equip Companions" },
            { id = "directives", label = "Directives" },
            { id = "close", label = "Close" },
        }
    })
end
OS_APPS.party = shared.party_window
register.event_command("party_window", function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, PARTY_WINDOW)
        return
    elseif b == "equip_party" then
        world.close_window(player.id, PARTY_WINDOW)
        if OS_APPS.comp_gear then OS_APPS.comp_gear(player, world) end
        return
    elseif b == "directives" then
        world.close_window(player.id, PARTY_WINDOW)
        if OS_APPS.directives then OS_APPS.directives(player, world) end
        return
    end
    local kind, rest = b:match("^([^:]+):(.*)$")
    if kind == "p" then
        shared.party_window(player, world, shared.party_toggle(player, world, tonumber(rest) or 0))
    elseif kind == "ord" then
        local o = tonumber(rest) or 0
        world.set_variable(player.id, "party_order", o)
        local names = { [0] = "Balanced", [1] = "Aggressive", [2] = "Defensive" }
        world.send_message(player.id, "[Party] Tactics set to " .. (names[o] or "Balanced") .. ".", "#86EFAC")
        shared.party_window(player, world)
    end
end)

register.command("companions", "Opens the Companion Roster to summon or dismiss AI divers", 0, function(player, args, world)
    shared.party_window(player, world)
    return true
end)
register.command("divers", "Opens the Companion Roster to summon or dismiss AI divers", 0, function(player, args, world)
    shared.party_window(player, world)
    return true
end)

-- The Gate Terminal (event 2) sets gate_theme and gate_shape from its first two menus, then runs this step from the
-- danger menu with params.danger set to the chosen word.
register.event_command("open_gate", function(player, event_id, params, world)
    local vars = player.variables or {}
    local t, s = vars.gate_theme or 0, vars.gate_shape or 0
    local d = shared.index_by_word(DANGERS, params.danger or "")
    if THEMES[t] == nil or SHAPES[s] == nil or d == nil then
        world.send_message(player.id, "The terminal flickers: the address is incomplete.", "#F87171")
        return
    end
    shared.open_gate(player.id, vars, world, t, s, d)
end)


-- Archive Monuments ---------------------------------------------------------------------------------------------

-- Gear a cache can hold: each kit's weapons (daggers 3, 5; greatswords 7, 8; staves 10, 11), armour and trinkets.
-- Boss gear (4, the Faultline Blade; 19, the circlet) and the Archivist's Locket (31) never come from a cache.
shared.CACHE_GEAR = { 31, 32, 36, 37, 41, 42, 46, 47, 51, 52, 56, 57, 61, 62, 67, 68, 69, 70, 20, 22, 24, 25 }
shared.THEME_CACHE_LOOT = {
    [1] = { 67, 21, 62 },   -- Ashen
    [2] = { 70, 76, 52 },   -- Drowned
    [3] = { 72, 23, 57 },   -- Hollow
    [4] = { 26, 78, 69 },   -- Gilded
    [5] = { 69, 75, 58 },   -- Static
    [6] = { 68, 12, 56 },   -- Verdant
    [7] = { 77, 62, 63 },   -- Frozen
    [8] = { 71, 27, 53 },   -- Silent
}
local GOLD_ITEM = 1
local CLEAN_FRAGMENT = 5 -- declared before open_cache, whose Gott Statue bonus gives it
local VIRUS_CORE = 6


-- Each player may open each cache copy once. Generated floors reuse map ids once a copy closes, so the key also
-- names the player's run (gate_runs, counted up by every gate they open).
register.event_command("open_cache", function(player, event_id, params, world)
    for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
        if npc.is_alive and npc.npc_id >= 60 and npc.npc_id <= 63 then
            world.floating_text(player.map_id, player.x, player.y - 1, "DEFEAT THE GUARDIAN!", "info", "#F87171")
            world.send_message(player.id, "The Archive Monument is sealed while the floor's Guardian still stands!", "#F87171")
            return
        end
    end
    local runs = (player.variables or {}).gate_runs or 0
    local key = "cache:" .. player.id .. ":" .. runs .. ":" .. player.map_id
    if world.get_state(key) ~= nil then
        world.floating_text(player.map_id, player.x, player.y - 1, "ALREADY SEARCHED", "info", "#94A3B8")
        world.send_message(player.id, "This cache is empty for you now.", "#94A3B8")
        return
    end
    world.set_state(key, { opened = true })
    do
        local best_cache, best_d = nil, nil
        for _, npc in ipairs(world.npcs_on_map(player.map_id)) do
            if npc.is_alive and npc.npc_id == 16 then
                local d = math.abs(npc.x - player.x) + math.abs(npc.y - player.y)
                if best_cache == nil or d < best_d then best_cache, best_d = npc, d end
            end
        end
        if best_cache ~= nil then
            world.animation(player.map_id, best_cache.x, best_cache.y, 15)
            if #world.players_on_map(player.map_id) <= 1 then
                world.remove_npc(player.map_id, best_cache.instance_id)
            else
                world.floating_text(player.map_id, best_cache.x, best_cache.y - 1, "SEARCHED!", "info", "#94A3B8")
            end
        end
    end

    local vars = player.variables or {}
    do
        local qgid = vars.quest_gate_id or 0
        local qg = shared.QUEST_GATES[qgid]
        if qg ~= nil and (vars["quest_active_" .. qgid] or 0) > 0 and world.item_count(player.id, qg.item) < 1 then
            world.give_item(player.id, qg.item, 1)
            world.floating_text(player.map_id, player.x, player.y - 1, "QUEST ITEM RECOVERED!", "info", "#FDE047")
            world.send_message(player.id, "[Contract] Recovered 1x " .. (ITEM_NAMES[qg.item] or "Quest Item") .. " from " .. qg.title .. "! Return to Dispatcher Halle.", "#FDE047")
        end
    end
    local roll = shared.rng(world.random(1, 2147483646) + player.map_id * 7919 + #player.id * 104729)
    local tier = vars.dungeon_tier or 0
    local trait = shared.trait_of(vars)
    local rich = trait == "rich" or vars.gate_event == 1
    local gold = roll(20, 60) * (tier + 1)
    if rich then gold = math.floor(gold * 3 / 2) end
    if trait == "gilded" then gold = math.floor(gold * 16 / 10) end
    if SHAPES[vars.gate_shape or 0] and SHAPES[vars.gate_shape or 0].mod == "sanctuary" then gold = math.floor(gold * 13 / 10) end
    world.give_item(player.id, GOLD_ITEM, gold)
    local tpool = shared.THEME_CACHE_LOOT[vars.gate_theme or 0]
    local pick1 = (tpool and roll(1, 2) == 1) and tpool[roll(1, #tpool)] or shared.CACHE_GEAR[roll(1, #shared.CACHE_GEAR)]
    world.give_item(player.id, pick1, 1)
    local total_gold = gold
    local shard_count = 0
    if rich then
        world.give_item(player.id, 4, 2)
        shard_count = shard_count + 2
        world.send_message(player.id, "[Archive Monument] Rich bonus: +2 Hollow Shards.", "#FDE047")
    end
    GATE_STORE.mark_cleared(world, player.id, vars.gate_theme_word or vars.gate_theme or 0, vars.gate_shape or 0, vars.gate_danger or 0)
    world.set_variable(player.id, "areas_cleared", (vars.areas_cleared or 0) + 1)
    if #(player.companions or {}) >= 1 or tier >= 1 then
        local bonusGold = math.floor(gold / 2)
        total_gold = total_gold + bonusGold
        shard_count = shard_count + 1
        world.give_item(player.id, GOLD_ITEM, bonusGold)
        world.give_item(player.id, 3, 1)
        world.floating_text(player.map_id, player.x, player.y - 1, "ARCHIVE MONUMENT!", "info", "#FDE047")
        world.send_message(player.id, "[Fragment] Archive Monument resonance: +" .. bonusGold .. "g & +1 Ember Shard!", "#FDE047")
    end

    -- One unknown word, two in a Learned area.
    local unknown = {}
    for _, w in ipairs(shared.all_words()) do
        if not shared.knows(vars, w) then unknown[#unknown + 1] = w end
    end
    local teach_n = trait == "learned" and 2 or 1
    if #unknown == 0 then
        world.send_message(player.id, "The cache holds gold and gear. You already know every word.", "#67E8F9")
    end
    local learned_words = {}
    for _ = 1, math.min(teach_n, #unknown) do
        local i = roll(1, #unknown)
        local w = table.remove(unknown, i)
        learned_words[#learned_words + 1] = w
        world.set_variable(player.id, "word_" .. w, 1)
        world.send_message(player.id, "Recovered a word from the cache: \"" .. w .. "\". The gate will answer to it now.", "#67E8F9")
    end
    local bday, bt, bs = shared.daily_bounty(world)
    local s_entry = SHAPES[vars.gate_shape or 0]
    local bounty_cleared = false
    if (vars.gate_theme or 0) == bt and s_entry and SHAPES[bs] and s_entry.map == SHAPES[bs].map and (vars.bounty_day or -1) ~= bday then
        bounty_cleared = true
        total_gold = total_gold + 250
        world.set_variable(player.id, "bounty_day", bday)
        local bmod = BOUNTY_MODS[roll(1, #BOUNTY_MODS)]
        world.give_item(player.id, GOLD_ITEM, 250)
        world.give_item(player.id, bmod, 1)
        world.floating_text(player.map_id, player.x, player.y - 1, "BOUNTY COMPLETE!", "info", "#4ADE80")
        world.send_message(player.id, "[Bounty] Signal Watcher Lyre's daily bounty cleared: +250 Gold & +1 " .. (ITEM_NAMES[bmod] or "Customization Mod") .. "!", "#4ADE80")
    end

    local start = world.get_state("run_start:" .. player.id) or {}
    local elapsed = world.tick - (tonumber(start.tick) or world.tick)
    local run_rewrites = (vars.rewrites or 0) - (tonumber(start.rewrites) or 0)
    local rank, rank_color, rank_gold = "C", "#94A3B8", 0
    local smod_name = nil
    if (elapsed <= 3600 and run_rewrites >= 1) and (tier >= 1 or #(player.companions or {}) >= 1) then
        rank, rank_color, rank_gold = "S", "#FDE047", 80 * (tier + 1)
        local smod = BOUNTY_MODS[roll(1, #BOUNTY_MODS)]
        smod_name = ITEM_NAMES[smod] or "Customization Mod"
        world.give_item(player.id, GOLD_ITEM, rank_gold)
        world.give_item(player.id, smod, 1)
        world.set_variable(player.id, "s_ranks", (vars.s_ranks or 0) + 1)
        world.send_message(player.id, "[Rank S] Area Clear! +" .. rank_gold .. " Gold & +1 " .. smod_name .. ".", rank_color)
        shared.forum_event("srank", world, { who = player.name, address = shared.address_of(vars) })
        shared.plaza_gossip("srank", world, { who = player.name, address = shared.address_of(vars) })
    elseif elapsed <= 6000 then
        rank, rank_color, rank_gold = "A", "#38BDF8", 40 * (tier + 1)
        world.give_item(player.id, GOLD_ITEM, rank_gold)
        world.send_message(player.id, "[Rank A] Area Clear! +" .. rank_gold .. " Gold.", rank_color)
    elseif elapsed <= 9600 then
        rank, rank_color, rank_gold = "B", "#86EFAC", 20 * (tier + 1)
        world.give_item(player.id, GOLD_ITEM, rank_gold)
        world.send_message(player.id, "[Rank B] Area Clear! +" .. rank_gold .. " Gold.", rank_color)
    else
        world.send_message(player.id, "[Rank C] Area Clear.", rank_color)
    end
    total_gold = total_gold + rank_gold
    world.skill_effect(player.map_id, "HEAL_PULSE", player.x, player.y, player.x, player.y, 72, 16)
    world.animation(player.map_id, player.x, player.y, 4)
    if rank == "S" then
        world.skill_effect(player.map_id, "FINISHER_BURST", player.x, player.y, player.x, player.y, 84, 14)
    end
    world.floating_text(player.map_id, player.x, player.y - 2, "RANK " .. rank .. " CLEAR!", "info", rank_color)

    local secs = math.max(0, math.floor(elapsed / 20))
    local time_str = string.format("%02d:%02d", math.floor(secs / 60), secs % 60)
    local loot_str = (ITEM_NAMES[pick1] or "Equipment")
    if shard_count > 0 then loot_str = loot_str .. " + " .. shard_count .. "x Shard" end
    if smod_name then loot_str = loot_str .. " + " .. smod_name end
    local card_rows = {
        { label = "Clear Rank", value = "Rank " .. rank },
        { label = "Clear Time", value = time_str },
        { label = "Rewrites", value = tostring(run_rewrites) },
        { label = "Gold Earned", value = tostring(total_gold) .. "g" },
        { label = "Recovered Loot", value = loot_str },
        { label = "Words Decoded", value = (#learned_words > 0) and table.concat(learned_words, ", ") or "All words known" },
    }
    if bounty_cleared then
        card_rows[#card_rows + 1] = { label = "Daily Bounty", value = "+250g & Customization Mod" }
    end
    world.open_window(player.id, {
        name = "area_clear", hook = "area_clear_window", title = "AREA CLEAR // RANK " .. rank,
        lines = {
            "Sector: " .. shared.address_of(vars),
            "Tier: " .. (TIER_NAMES[tier] or "Normal") .. (trait and (" (" .. shared.capitalize(trait) .. ")") or "") .. "  |  Archive Monument Synchronized",
        },
        rows = card_rows,
        buttons = {
            { id = "gate_out", label = "Gate Out (Return to Plaza)", enabled = true },
            { id = "close", label = "Continue Exploring" },
        },
    })

    shared.story_event("cache", player, world, {})
    if shared.check_recruits then shared.check_recruits(player, world) end
    if shared.sync_companion_levels then shared.sync_companion_levels(player, world) end
end)


-- Area traits in the field --------------------------------------------------------------------------------------
--
-- Brutal and Swift areas pay +25% experience, the event address +50% (they add up). Monsters read the trait of the
-- players on their map (a gate's floors are copies, so those are the players who opened or followed the address):
-- Brutal hits harder, Swift moves faster, Calm moves and hits softer.

local TRAIT_XP_PERCENT = { brutal = 15, swift = 15, haunted = 20, frenzied = 20 }
local TRAIT_MONSTER = {
    brutal = { attack_percent = 125 },
    swift = { move_speed_percent = 133 },
    calm = { attack_percent = 80, move_speed_percent = 85 },
    frenzied = { attack_percent = 115, move_speed_percent = 115 },
}
-- Every monster a gate can put on a floor: the theme families, the Null Mote and the guardians.
local FIELD_MONSTERS = {}
for id = 20, 52 do FIELD_MONSTERS[#FIELD_MONSTERS + 1] = id end
for id = 60, 63 do FIELD_MONSTERS[#FIELD_MONSTERS + 1] = id end

register.on_kill(function(killer, xp, world)
    local vars = killer.variables or {}
    if shared.is_town(killer.map_id) or xp <= 0 then return end
    local bonus = (TRAIT_XP_PERCENT[shared.trait_of(vars) or ""] or 0) + (shared.theme_mod_of(vars) == "savage" and 10 or 0) + (vars.gate_event == 1 and EVENT_XP_PERCENT or 0)
    local extra = bonus > 0 and math.max(1, math.floor(xp * bonus / 100)) or 0
    if extra > 0 then world.award_xp(killer.id, extra) end
    if shared.award_companion_xp then shared.award_companion_xp(killer, xp + extra, world) end
    shared.update_rewrite_ready(killer, world)
end)

register.monster{
    npcs = FIELD_MONSTERS,
    variant = function(npc, world)
        if shared.is_town(npc.map_id) then return nil end
        for _, p in ipairs(world.players_on_map(npc.map_id)) do
            local mod = TRAIT_MONSTER[shared.trait_of(p.variables) or ""]
            if mod ~= nil then return mod end
        end
        return nil
    end,
}

register.on_kill(function(killer, xp, world)
    if xp < GUARDIAN_XP then return end
    for _, n in ipairs(world.npcs_on_map(killer.map_id)) do
        local name = GUARDIAN_IDS[n.npc_id]
        if name ~= nil and not n.is_alive then
            local vars = killer.variables or {}
            local key = "guardian_post:" .. killer.id .. ":" .. (vars.gate_runs or 0) .. ":" .. n.instance_id
            if world.get_state(key) ~= nil then return end
            world.set_state(key, { at = world.tick })
            shared.forum_event("guardian", world, { who = killer.name, guardian = name, address = shared.address_of(vars) })
            world.send_message(killer.id, "[Guardian Defeated] The Archive Monument is unsealed! Activate it to claim rewards & Gate Out, or use /gateout (or return to the glowing entrance portal) to exit to Nullgate Plaza.", "#4ADE80")
            for _, m in ipairs(world.npcs_on_map(killer.map_id)) do
                if m.is_alive and m.npc_id == 16 then
                    world.skill_effect(killer.map_id, "SCAN_WAVE", m.x, m.y, m.x, m.y, 72, 16)
                    world.floating_text(killer.map_id, m.x, m.y - 1, "ARCHIVE MONUMENT (EXIT)", "info", "#FDE047")
                end
            end
            return
        end
    end
end)


-- The Archivist's Room (secret address) ----------------------------------------------------------------------------
-- Walking up to the desk the first time finds what the Archivist left: Clean Fragments, gold and a last note.
do
    local ROOM_MAP = 13
    local DESK = { { 7, 4 }, { 8, 4 } }
    local DESK_FRAGMENTS = 3
    local DESK_GOLD = 250
    register.on_enter_tile{ maps = { ROOM_MAP }, run = function(player, tile, world)
        local vars = player.variables or {}
        if vars.archivist_desk == 1 then return end
        for _, d in ipairs(DESK) do
            if math.max(math.abs(d[1] - player.x), math.abs(d[2] - player.y)) <= 1 then
                world.set_variable(player.id, "archivist_desk", 1)
                world.give_item(player.id, CLEAN_FRAGMENT, DESK_FRAGMENTS)
                world.give_item(player.id, GOLD_ITEM, DESK_GOLD)
                world.send_message(player.id, "[Fragment] On the desk: " .. DESK_FRAGMENTS .. " Clean Fragments, " .. DESK_GOLD .. " gold, and a note.", FRAGMENT_COLOR)
                world.send_message(player.id, "\"If you found this room, you read the Board the way I hoped. Keep the words. They were always yours. - A.\"", "#FDE68A")
                return
            end
        end
    end }
end


-- Gate Out (/gateout): .hack-style safe extraction back to Nullgate Plaza from any field or dungeon
do
    local function gate_out(player, args, world)
        if (shared.is_town and shared.is_town(player.map_id)) or player.map_id == PLAZA_MAP then
            world.send_message(player.id, "You are already in Nullgate Plaza.", "#94A3B8")
            return true
        end
        local home, hx, hy, tname = shared.home_town_info(player)
        world.animation(player.map_id, player.x, player.y, 18)
        world.floating_text(player.map_id, player.x, player.y - 1, "GATE OUT!", "info", "#67E8F9")
        world.send_message(player.id, "[Gate Out] Returned to " .. tname .. ".", "#67E8F9")
        world.warp_player(player.id, home, hx, hy)
        return true
    end
    register.command("gateout", "Extracts from a Gate area back to Nullgate Plaza", 0, gate_out)
    register.command("extract", "Extracts from a Gate area back to Nullgate Plaza", 0, gate_out)
    register.command("unstuck", "Teleports you to a safe open space in town", 0, function(player, args, world)
        local home, hx, hy, tname = shared.home_town_info(player)
        world.animation(player.map_id, player.x, player.y, 18)
        world.warp_player(player.id, home, hx, hy)
        world.floating_text(home, hx, hy - 1, "UNSTUCK", "info", "#67E8F9")
        world.send_message(player.id, "[Unstuck] Teleported to a safe open space in " .. tname .. ".", "#67E8F9")
        return true
    end)
end
