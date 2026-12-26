-- Plaza Residents, Party Roster, Companion Scaling, and Gear Gifting
local OS_APPS = shared.OS_APPS

local PLAZA_MAP, PARTY_MAX, PARTY_COLOR, RESIDENT_COLOR = shared.PLAZA_MAP, shared.PARTY_MAX, shared.PARTY_COLOR, shared.RESIDENT_COLOR

-- Residents: the plaza's other "players" (roadmap 6.1, 6.2) -----------------------------------------------------------
--
-- NPCs 70-77 (tools/residents.py) wander Nullgate Plaza. Every so often one of them says something in map chat, with a
-- speech bubble (engine world.npc_say): small talk, replies to each other, and reactions to what real players just did
-- (a gate address opened, a Rewrite, the story thread, someone crackling with Static). Talking to one opens their menu
-- (events 10-17), whose hook "resident_talk" trades member addresses or asks for news. /members lists the addresses a
-- player holds (player variables member_<npc id>; "members" counts them).

local RESIDENT_COLOR = "#C7D2FE"
-- Times are simulation ticks (20 a second), so they also hold in tests and after a restart (see sane_time).
local CHATTER_EVERY = { 320, 600 }  -- ticks between two lines of plaza chatter (16 to 30 seconds)
local REPLY_AFTER = 70              -- a reply in a two-line exchange
local GOSSIP_FRESH = 8 * 60 * 20    -- how long residents keep talking about something a player did

-- id -> handle, class, what it takes to get their address (nil = nothing), and their small talk.
shared.RESIDENTS = {
    [70] = { name = "Kestrel_9", class = "Duelist", needs = "cleared1", base = 3, offset = 1,
        lines = { "anyone up for a labyrinth run? i have a route", "new personal best on Ashen Labyrinth. not telling you the time. it was bad",
                  "chain a Link opener into Fan of Steel and everything melts", "LFG: fast clears only, no sightseeing" } },
    [71] = { name = "Mossgrave", class = "Breaker", needs = "level5", base = 6, offset = 2,
        lines = { "Brace. Then hit back. That's the whole trick.", "Corrupted ones flicker before they swing. Watch for it.",
                  "Back in my day the plaza had one bench and we liked it.", "Don't Rewrite on a full Static bar. Trust me." } },
    [72] = { name = "juno.dat", class = "Invoker", needs = "story1", base = 2, offset = 0,
        lines = { "has anyone else noticed the Board posts change when you log back in", "i'm keeping a list of every keyword i've seen. it's getting long",
                  "theory: the Archive Monuments aren't loot boxes, they're backups", "the terminal's font is slightly wrong today. or is it me" } },
    [73] = { name = "PellPell", class = "Reaver", needs = "level3", base = 3, offset = 0,
        lines = { "WTB Hollow Shards, paying in gold and compliments", "WTS one (1) slightly cursed Data Scrap. no refunds",
                  "selling gate addresses! (they're free, you just type them, but still)", "price check on a Catalyst Node?" } },
    [74] = { name = "Tamsin", class = "Invoker", base = 1, offset = 0,
        lines = { "how do i open the menu again", "i opened Verdant Expanse of the Cradle and it was so pretty",
                  "is it bad if the monster is cyan", "what does Static do? mine is at zero, is that good?" } },
    [75] = { name = "HexBolt", class = "Breaker", needs = "rewrite3", base = 7, offset = 2,
        lines = { "just soloed a guardian. no big deal. it was a big deal", "rate my build: all attack, no armour, pure confidence",
                  "if you see a guardian, tag me. i'm on the board", "who keeps dying at the Burrowmother, it's always the same name" } },
    [76] = { name = "Orrin_K", class = "Reaver", needs = "cleared3", base = 5, offset = 1,
        lines = { "*warms his hands at the fountain* The roads are cold tonight, friends.", "Hail, travellers! Have any of you seen the Frozen gates?",
                  "*bows* Orrin of the Ashen Roads, at your service.", "(ooc: brb, dinner)" } },
    [77] = { name = "sable", class = "Duelist", needs = "story2", base = 8, offset = 3,
        lines = { "...", "the silent places are quiet for a reason", "some addresses aren't on any list", "they're watching the caches" } },
}
local RESIDENT_ORDER = { 70, 71, 72, 73, 74, 75, 76, 77 }
shared.RESIDENT_ORDER = RESIDENT_ORDER

-- Two-line exchanges: { speaker, line, replier, reply }.
local EXCHANGES = {
    { 74, "is the Gate Terminal the big glowing thing", 71, "It is. Read the News first." },
    { 73, "Kestrel, you buying or selling today?", 70, "neither, i'm speedrunning" },
    { 76, "*raises a cup* To the Ashen Roads!", 72, "orrin it's 2pm" },
    { 75, "who wants to watch me fight a guardian", 71, "Nobody, HexBolt." },
    { 72, "sable, what do you know about the Archivist?", 77, "..." },
    { 70, "Tamsin! wait for my Link opener, then cast. trust me", 74, "ok!! ...it worked!!" },
    { 74, "why did my new staff give me a skill i didn't have", 72, "gear teaches. use it enough and you keep it" },
    { 73, "WTS Paired Stilettos, comes with Viper Rush", 70, "you can't sell the skill, Pell. you have to earn it" },
    { 75, "Quake Slam into Rending Arc. you're welcome", 71, "Learn them both before you show off, HexBolt." },
}

local function resident_on_plaza(world, npc_id)
    for _, n in ipairs(world.npcs_on_map(PLAZA_MAP)) do
        if n.npc_id == npc_id then return n end
    end
    return nil
end

function shared.resident_say(world, npc_id, text)
    local n = resident_on_plaza(world, npc_id)
    if n ~= nil then world.npc_say(PLAZA_MAP, n.instance_id, text, RESIDENT_COLOR) end
end

local function fill(text, gossip)
    return (string.gsub(text, "{(%w+)}", function(k) return tostring(gossip[k] or "") end))
end
shared.fill = fill

-- Things real players did, kept for a while so the plaza can talk about them.
shared.plaza_gossip = function(kind, world, data)
    data.at = world.tick
    world.set_state("gossip_" .. kind, data)
end

local function fresh_gossip(world, kind)
    local g = world.get_state("gossip_" .. kind)
    local at = g and tonumber(g.at or "")
    if at == nil or at > world.tick or world.tick - at > GOSSIP_FRESH then return nil end
    return g
end

-- Lines that only make sense right now: { npc, text }.
local function topical_lines(world, players)
    local out = {}
    local gate = fresh_gossip(world, "gate")
    if gate ~= nil then
        table.insert(out, { 70, "{who} just opened {address}. anyone joining? i'll race you", gate })
        table.insert(out, { 71, "{address}? Bring potions, {who}.", gate })
        table.insert(out, { 73, "ooh {address}, if anything drops there i'm buying", gate })
        if gate.danger == "abyss" or gate.danger == "oblivion" then
            table.insert(out, { 74, "{who} went somewhere called {address}... is that safe??", gate })
            table.insert(out, { 77, "{danger}. they shouldn't have.", gate })
        end
    end
    local rw = fresh_gossip(world, "rewrite")
    if rw ~= nil then
        table.insert(out, { 72, "did {who} just Rewrite something? my screen crackled", rw })
        table.insert(out, { 76, "*shivers* The air hums. Someone has rewritten the world's own data.", rw })
    end
    local sr = fresh_gossip(world, "srank")
    if sr ~= nil then
        table.insert(out, { 75, "{who} pulled an S-Rank clear in {address}. Not bad at all!", sr })
        table.insert(out, { 70, "an S-Rank in {address}?! {who}, carry me next run!", sr })
    end
    local story, loud = 0, nil
    for _, p in ipairs(players) do
        local v = p.variables or {}
        story = math.max(story, v.story or 0)
        if (v.static or 0) >= 50 then loud = p end
    end
    if loud ~= nil then
        local g = { who = loud.name }
        table.insert(out, { 74, "why is {who} buzzing like that", g })
        table.insert(out, { 71, "{who}, sit by the fountain until that Static drains. You're making me nervous.", g })
    end
    if story >= 1 then table.insert(out, { 72, "someone on the Board says the Archivist writes to new players. has anyone gotten a letter?", {} }) end
    if story >= 2 then table.insert(out, { 77, "you've seen the silent places. don't stay long.", {} }) end
    if story >= 3 then table.insert(out, { 72, "i tried 'oblivion' at the terminal and it didn't recognise it. how does anyone know that word", {} }) end
    return out
end

-- The plaza's chatter: every few seconds, check whether a reply or a new line is due.
register.tick{ every = 20, run = function(world)
    local players = world.players_on_map(PLAZA_MAP)
    if #players == 0 then return end
    for _, p in ipairs(players) do
        if (p.variables or {}).rewrite_ready ~= 0 then world.set_variable(p.id, "rewrite_ready", 0) end
        if (p.variables or {}).link ~= 0 then world.set_variable(p.id, "link", 0) end
        if (p.variables or {}).link_open ~= 0 or (p.variables or {}).link_timer ~= 0 then
            if shared.clear_link_hud then shared.clear_link_hud(world, p.id) end
        end
        local hp = p.vitals and p.vitals["hp"]
        if hp and hp.cur < hp.max then world.heal_player(p.id, 9999, "hp") end
        local mp = p.vitals and p.vitals["mp"]
        if mp and mp.cur < mp.max then world.heal_player(p.id, 9999, "mp") end
    end
    local now = world.tick
    local st = world.get_state("chatter") or {}
    -- Times saved before a restart (the tick starts again from 0) would silence the plaza: forget them.
    if (tonumber(st.next_at or 0) or 0) > now + CHATTER_EVERY[2] then st = {} end
    local pending_at = tonumber(st.pending_at or 0) or 0
    if st.pending_npc ~= nil and now >= pending_at then
        shared.resident_say(world, tonumber(st.pending_npc), st.pending_text)
        st.pending_npc, st.pending_text, st.pending_at = nil, nil, nil
        world.set_state("chatter", { next_at = st.next_at })
        return
    end
    if now < (tonumber(st.next_at or 0) or 0) then return end

    local roll = shared.rng(world.random(1, 2147483646))
    local next_at = now + CHATTER_EVERY[1] + roll(0, CHATTER_EVERY[2] - CHATTER_EVERY[1] - 1)
    local topical = topical_lines(world, players)
    local roll_pick = roll(0, 9)
    if #topical > 0 and roll_pick < 5 then
        local t = topical[roll(1, #topical)]
        shared.resident_say(world, t[1], fill(t[2], t[3]))
        world.set_state("chatter", { next_at = next_at })
    elseif roll_pick < 7 then
        local e = EXCHANGES[roll(1, #EXCHANGES)]
        shared.resident_say(world, e[1], e[2])
        world.set_state("chatter", { next_at = next_at, pending_npc = e[3], pending_text = e[4], pending_at = now + REPLY_AFTER })
    else
        local id = RESIDENT_ORDER[roll(1, #RESIDENT_ORDER)]
        local lines = shared.RESIDENTS[id].lines
        shared.resident_say(world, id, lines[roll(1, #lines)])
        world.set_state("chatter", { next_at = next_at })
    end
end }

-- Slower 5-second plaza sync for mail, recruits, and companion level scaling (also triggered on warp into plaza).
local function sync_plaza_player(p, world)
    if shared.check_real_world_mail then shared.check_real_world_mail(p, world) end
    if shared.check_recruits then shared.check_recruits(p, world) end
    if shared.sync_companion_levels then shared.sync_companion_levels(p, world) end
    if ((p.variables or {}).quest_active_8 or 0) > 0 then
        local last = tonumber(world.get_state("tamsin_wave:" .. p.id) or -1000) or -1000
        if world.tick - last >= 300 then
            local t = resident_on_plaza(world, 74)
            if t ~= nil then
                world.set_state("tamsin_wave:" .. p.id, world.tick)
                world.npc_say(PLAZA_MAP, t.instance_id, "Hey " .. p.name .. "! Over here by the west side of the fountain!", "#67E8F9")
                world.floating_text(PLAZA_MAP, t.x, t.y - 1, "TAMSIN", "info", "#67E8F9")
            end
        end
    end
end

register.tick{ every = 100, run = function(world)
    local players = world.players_on_map(PLAZA_MAP)
    if #players == 0 then return end
    for _, p in ipairs(players) do
        sync_plaza_player(p, world)
    end
end }

register.warp(function(player, warp, world)
    if warp and warp.map_id == PLAZA_MAP then
        sync_plaza_player(player, world)
    end
end)

-- Why a resident will not trade addresses yet, or nil when they will.
local function address_refusal(r, player, world)
    local vars = player.variables or {}
    if r.needs == "cleared1" and (vars.areas_cleared or 0) < 1 then
        return "Clear your first Gate area and open its Archive Monument first, then we'll talk speedruns."
    elseif r.needs == "story1" and (vars.story or 0) < 1 then
        return "hmm, maybe later? check the Gate Terminal first, there's stuff on there you should see"
    elseif r.needs == "level3" and (player.level or 1) < 3 then
        return "Reach Level 3 first! I only swing my axe for divers who can keep up."
    elseif r.needs == "level5" and (player.level or 1) < 5 then
        return "Come back when you've got a few levels on you. Five, say."
    elseif r.needs == "cleared3" and (vars.areas_cleared or 0) < 3 then
        return "Clear three Gate areas and prove yourself on the roads, traveller, then my axe is yours."
    elseif r.needs == "rewrite3" and (vars.rewrites or 0) < 3 and (player.level or 1) < 8 then
        return "My list is for Anomaly hunters only. Land 3 Rewrites (or hit Lv 8) and I'll send you my address."
    elseif r.needs == "story2" and (vars.story or 0) < 2 then
        return "...not yet. Find the silent places first."
    end
    return nil
end

local function count_members(vars, extra)
    local n = 0
    for _, id in ipairs(RESIDENT_ORDER) do
        if (vars["member_" .. id] or 0) > 0 or id == extra then n = n + 1 end
    end
    return n
end

do
    local RECRUIT_MAILS = {
        [70] = {
            subject = "Saw your first clear!",
            body = "Nice job clearing your first Gate area! I'm Kestrel_9 (Duelist). I just logged into Nullgate Plaza -- come find me in town to trade Member Addresses."
        },
        [72] = {
            subject = "You saw the Archivist's mail too?",
            body = "Hey, it's juno.dat (Invoker). Saw you checked the Gate Terminal and picked up the Archivist's thread. Come find me in Nullgate Plaza so we can trade Member Addresses."
        },
        [73] = {
            subject = "Lv 3! Let's meet in the plaza!",
            body = "Look at you hitting Level 3! PellPell (Reaver) here. I'm hanging out in Nullgate Plaza now -- walk up and trade Member Addresses with me!"
        },
        [71] = {
            subject = "You can hold your own now",
            body = "Level 5. Good. Mossgrave (Breaker) here -- I'm by the south-west side of Nullgate Plaza. Come talk to me if you want my Member Address."
        },
        [76] = {
            subject = "Three Gates cleared!",
            body = "Hail, traveller! Orrin_K (Reaver) has returned to Nullgate Plaza. Three Archive Monuments claimed -- seek me out in the plaza to trade Member Addresses."
        },
        [75] = {
            subject = "Anomaly hunter!",
            body = "HexBolt (Breaker) here. Word got around that you're hunting anomalies and Guardians. Catch me on the east side of Nullgate Plaza to trade Member Addresses!"
        },
        [77] = {
            subject = "the silent places",
            body = "you reached the silent sectors and lived. i'm sable (Duelist). find me in Nullgate Plaza if you want my Member Address."
        },
    }

    shared.check_recruits = function(player, world)
        local fresh = world.get_player(player.id) or player
        local vars = fresh.variables or {}
        for _, id in ipairs(RESIDENT_ORDER) do
            if id ~= 74 and (vars["unlocked_" .. id] or 0) <= 0 then
                local r = shared.RESIDENTS[id]
                local quest_vis = ((id == 75 and ((vars.quest_active_4 or 0) > 0 or (vars.quest_active_18 or 0) > 0))
                    or ((id == 70 or id == 71) and (vars.quest_active_15 or 0) > 0))
                if r ~= nil and (address_refusal(r, fresh, world) == nil or quest_vis) then
                    world.set_variable(fresh.id, "unlocked_" .. id, 1)
                    if (vars["recruit_sent_" .. id] or 0) <= 0 and not quest_vis then
                        world.set_variable(fresh.id, "recruit_sent_" .. id, 1)
                        local mail = RECRUIT_MAILS[id]
                        if mail ~= nil then
                            world.send_mail(fresh.id, r.name, mail.subject, mail.body)
                        end
                        world.send_message(fresh.id, "[Plaza] " .. r.name .. " (" .. r.class .. ") arrived in Nullgate Plaza! Talk to them to trade Member Addresses.", "#A5B4FC")
                        world.floating_text(fresh.map_id, fresh.x, fresh.y - 2, "NEW DIVER: " .. r.name, "info", "#A5B4FC")
                    elseif address_refusal(r, fresh, world) == nil and (vars["recruit_sent_" .. id] or 0) <= 0 then
                        world.set_variable(fresh.id, "recruit_sent_" .. id, 1)
                        local mail = RECRUIT_MAILS[id]
                        if mail ~= nil then world.send_mail(fresh.id, r.name, mail.subject, mail.body) end
                    end
                end
            end
        end
    end
end

local function open_resident_quick(player, world, id, vars_override, frags_override)
    local r = shared.RESIDENTS[id]
    if r == nil then return end
    local fresh = world.get_player(player.id) or player
    local vars = vars_override or fresh.variables or {}
    local in_party = shared.has(shared.party_of(fresh), id)
    local clv = math.min(30, math.max(1, (vars["comp_lv_" .. id] or 0) > 0 and vars["comp_lv_" .. id] or math.max(r.base or 1, (fresh.level or 1) + (r.offset or 0))))
    local aff = vars["aff_" .. id] or 0
    local frags = frags_override ~= nil and frags_override or world.item_count(fresh.id, 5)
    world.open_window(fresh.id, {
        name = "resident_quick", hook = "resident_quick_window", title = r.name .. " (" .. r.class .. ", Lv " .. clv .. ")",
        lines = {
            "Affinity: " .. aff .. "  |  Party: " .. (in_party and "Active" or "In Plaza") .. "  |  Clean Fragments: " .. frags,
            "Choose a quick action below:",
        },
        buttons = {
            { id = "party:" .. id, label = in_party and "Dismiss" or "Summon" },
            { id = "equip:" .. id, label = "Equip Gear" },
            { id = "gift:" .. id, label = "Gift Fragment", enabled = frags >= 1 },
            { id = "news:" .. id, label = "Chat" },
            { id = "close", label = "Close" },
        },
    })
end

register.event_command("resident_quick_window", function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, "resident_quick")
        return
    end
    local action, id_s = b:match("^([^:]+):(%d+)$")
    local id = tonumber(id_s or "")
    local r = id and shared.RESIDENTS[id]
    if r == nil then return end
    if action == "party" then
        world.close_window(player.id, "resident_quick")
        shared.party_toggle(player, world, id)
    elseif action == "equip" then
        world.close_window(player.id, "resident_quick")
        if OS_APPS.comp_gear then OS_APPS.comp_gear(player, world, id) end
    elseif action == "gift" then
        local ok, aff, nv, left_frags = shared.gift_fragment_to_resident(player, world, id)
        if not ok then return end
        shared.resident_say(world, id, "Thanks for the fragment, " .. player.name .. "!")
        open_resident_quick(player, world, id, nv, left_frags)
    elseif action == "news" then
        world.close_window(player.id, "resident_quick")
        local topical = {}
        for _, t in ipairs(topical_lines(world, { player })) do
            if t[1] == id then table.insert(topical, t) end
        end
        local roll = shared.rng(world.random(1, 2147483646))
        if #topical > 0 then
            local t = topical[roll(1, #topical)]
            shared.resident_say(world, id, fill(t[2], t[3]))
        else
            shared.resident_say(world, id, r.lines[roll(1, #r.lines)])
        end
    end
end)

-- Direct single-interaction resident handler (0 clicks to trade address; 1-tap quick card once held).
register.event_command("resident_interact", function(player, event_id, params, world)
    local id = tonumber(params.resident or "")
    local r = id and shared.RESIDENTS[id]
    if r == nil then return end
    local vars = player.variables or {}
    if id == 74 and (vars["member_74"] or 0) <= 0 then
        world.set_variable(player.id, "member_74", 1)
        world.set_variable(player.id, "recruit_sent_74", 1)
        world.set_variable(player.id, "members", count_members(vars, 74))
        world.send_mail(player.id, "Tamsin", "Hey! Want to party up?",
            "Hi! I'm Tamsin (Invoker). Thanks for talking to me in Nullgate Plaza! Open Companions (/companions) anytime if you want a healer/caster with you.")
        world.send_message(player.id, "Tamsin (Invoker) shared her Member Address. Open Companions (/companions) to bring her along.", "#A5B4FC")
        world.floating_text(player.map_id, player.x, player.y - 2, "NEW ALLY: Tamsin", "info", "#A5B4FC")
        shared.resident_say(world, 74, "added you, " .. player.name .. "! ping me if you want to run a gate!")
        return
    end
    if (vars["member_" .. id] or 0) <= 0 then
        local refusal = address_refusal(r, player, world)
        if refusal ~= nil then
            shared.resident_say(world, id, refusal)
            return
        end
        world.set_variable(player.id, "member_" .. id, 1)
        world.set_variable(player.id, "members", count_members(vars, id))
        world.send_message(player.id, "Member address received: " .. r.name .. " (" .. r.class .. "). /members lists yours.", "#A5B4FC")
        shared.resident_say(world, id, "added you, " .. player.name .. "! ping me if you find a good gate")
        return
    end
    open_resident_quick(player, world, id)
end)

register.event_command("resident_talk", function(player, event_id, params, world)
    local id = tonumber(params.resident or "")
    local r = id and shared.RESIDENTS[id]
    if r == nil then return end
    local vars = player.variables or {}
    if id == 74 and (vars["member_74"] or 0) <= 0 then
        world.set_variable(player.id, "member_74", 1)
        world.set_variable(player.id, "recruit_sent_74", 1)
        world.set_variable(player.id, "members", count_members(vars, 74))
        world.send_mail(player.id, "Tamsin", "Hey! Want to party up?",
            "Hi! I'm Tamsin (Invoker). Thanks for talking to me in Nullgate Plaza! Open Companions (/companions) anytime if you want a healer/caster with you.")
        world.send_message(player.id, "Tamsin (Invoker) shared her Member Address. Open Companions (/companions) to bring her along.", "#A5B4FC")
        world.floating_text(player.map_id, player.x, player.y - 2, "NEW ALLY: Tamsin", "info", "#A5B4FC")
        if params.action == "address" then
            shared.resident_say(world, 74, "added you, " .. player.name .. "! ping me if you want to run a gate!")
            return
        end
    end
    if params.action == "address" then
        if (vars["member_" .. id] or 0) > 0 then
            shared.resident_say(world, id, "you've already got my address, " .. player.name .. "!")
            return
        end
        local refusal = address_refusal(r, player, world)
        if refusal ~= nil then
            shared.resident_say(world, id, refusal)
            return
        end
        world.set_variable(player.id, "member_" .. id, 1)
        world.set_variable(player.id, "members", count_members(vars, id))
        world.send_message(player.id, "Member address received: " .. r.name .. " (" .. r.class .. "). /members lists yours.", "#A5B4FC")
        shared.resident_say(world, id, "added you, " .. player.name .. "! ping me if you find a good gate")
    elseif params.action == "party" then
        shared.party_toggle(player, world, id)
    elseif params.action == "news" then
        local topical = {}
        for _, t in ipairs(topical_lines(world, { player })) do
            if t[1] == id then table.insert(topical, t) end
        end
        local roll = shared.rng(world.random(1, 2147483646))
        if #topical > 0 then
            local t = topical[roll(1, #topical)]
            shared.resident_say(world, id, fill(t[2], t[3]))
        else
            shared.resident_say(world, id, r.lines[roll(1, #r.lines)])
        end
    end
end)

local function list_members(player, world)
    local vars = player.variables or {}
    local names = {}
    for _, id in ipairs(RESIDENT_ORDER) do
        if (vars["member_" .. id] or 0) > 0 then
            local in_party = false
            for _, n in ipairs(player.companions or {}) do if n == id + 10 then in_party = true end end
            table.insert(names, shared.RESIDENTS[id].name .. " (" .. shared.RESIDENTS[id].class .. ")" .. (in_party and " [party]" or ""))
        end
    end
    if #names == 0 then
        world.send_message(player.id, "No member addresses yet. Talk to the players in the plaza and trade addresses.", "#A5B4FC")
    else
        world.send_message(player.id, "Member addresses (" .. #names .. "/" .. #RESIDENT_ORDER .. "): " .. table.concat(names, ", "), "#A5B4FC")
    end
end

register.command("members", "Opens the Party & Member roster", 0, function(player, args, world)
    shared.party_window(player, world)
    return true
end)
register.event_command("member_list", function(player, event_id, params, world) shared.party_window(player, world) end)


-- Party members (roadmap 6.3) ---------------------------------------------------------------------------------------
--
-- A resident whose member address you hold can join your party (at most PARTY_MAX): from their talk menu ("Party up"),
-- the Gate window's Party rows, or /invite <name>; /disband [name] sends them back. A party member is the companion NPC
-- resident id + 10 (NPCs 80-87, engine `companion` section, `world.set_companions`): it follows you through gates and
-- fights with its class kit (Duelist, Breaker and Reaver in melee, Invoker from range), hitting harder as you level. Party members
-- talk in the field: on arriving somewhere new, now and then while you explore, and when you Rewrite.


local PARTY_CHAT_EVERY = 100 -- ticks between two checks for party chatter (5 seconds)

local PARTY_LINES = {
    Duelist = { "on it!", "left side's mine", "launch them, then chain it. works every time", "this layout is fast, keep moving",
                "wait for me at the stairs!", "that one's cyan, save it for a Rewrite" },
    Breaker = { "Behind me.", "I'll hold this one.", "Brace!", "Hit them while they're down.", "Slow down. Let them come to us.",
                "Corrupted ones flicker before they swing." },
    Invoker = { "casting!", "stay out of the blast", "they're weak to fire... probably", "give me a second, i'm out of MP",
                "i can see the cache from here, i think", "this area's light is wrong. i like it" },
    Reaver = { "I'll take the big one.", "Stand clear of the swing!", "Let them bleed.", "Jumping in!",
               "Down they go. Your turn.", "That one's Corrupted. Hit it harder." },
}
local ARRIVE_LINES = { "ok, here we go", "stay close", "this place looks corrupted", "nice address", "i've never been here before",
                       "who picked these words" }
local REWRITE_LINES = { "clean Rewrite!", "watch your Static", "that's the cyan one, nice", "how do you even do that" }
local JOIN_LINES = { "See you at the Gate!", "I'll meet you at the Fragment Gate!", "Ready! Let's head to the Gate.", "Meet you on the other side!" }
local LEAVE_LINES = { "see you around!", "good run", "ping me next time" }

do
    local function comp_xp_needed(lv)
        return 120 * lv * lv + 180 * lv
    end

    shared.sync_companion_levels = function(player, world)
        local fresh = world.get_player(player.id) or player
        local vars = fresh.variables or {}
        local plv = fresh.level or 1
        local party = shared.party_of(fresh)
        local floor_lv = math.max(1, plv - 1)
        for _, id in ipairs(RESIDENT_ORDER) do
            local r = shared.RESIDENTS[id]
            local cur = vars["comp_lv_" .. id] or 0
            local target
            if shared.has(party, id) then
                target = cur > 0 and math.max(cur, floor_lv) or math.min(30, math.max(r.base or 1, plv + (r.offset or 0)))
            else
                target = math.min(30, math.max(floor_lv, math.max(r.base or 1, plv + (r.offset or 0))))
            end
            if cur < target then
                world.set_variable(fresh.id, "comp_lv_" .. id, target)
                if cur == 0 or not shared.has(party, id) then
                    world.set_variable(fresh.id, "comp_xp_" .. id, 0)
                end
            end
        end
    end

    shared.award_companion_xp = function(player, xp, world)
        if xp <= 0 then return end
        local fresh = world.get_player(player.id) or player
        local vars = fresh.variables or {}
        local party = shared.party_of(fresh)
        if #party == 0 then return end
        local plv = fresh.level or 1
        for _, id in ipairs(party) do
            local r = shared.RESIDENTS[id]
            if r ~= nil then
                local lv = vars["comp_lv_" .. id] or 0
                if lv <= 0 then lv = math.min(30, math.max(r.base or 1, plv + (r.offset or 0))) end
                local cxp = (vars["comp_xp_" .. id] or 0) + xp
                local leveled = false
                while lv < 30 and cxp >= comp_xp_needed(lv) do
                    cxp = cxp - comp_xp_needed(lv)
                    lv = lv + 1
                    leveled = true
                end
                world.set_variable(fresh.id, "comp_lv_" .. id, lv)
                world.set_variable(fresh.id, "comp_xp_" .. id, cxp)
                if leveled then
                    world.send_message(fresh.id, "[Party] " .. r.name .. " leveled up to Lv " .. lv .. "!", "#4ADE80")
                    local inst = "companion-" .. fresh.id .. "-" .. shared.companion_of(id)
                    for _, n in ipairs(world.npcs_on_map(fresh.map_id)) do
                        if n.instance_id == inst then
                            world.skill_effect(fresh.map_id, "HEAL_PULSE", n.x, n.y, n.x, n.y, 32, 10)
                            world.animation(fresh.map_id, n.x, n.y, 15)
                            world.floating_text(fresh.map_id, n.x, n.y - 1, r.name .. " LV " .. lv .. "!", "info", "#4ADE80")
                            break
                        end
                    end
                end
            end
        end
    end
end

-- Who shared.has a party, so the chatter tick can find them (there is no list of every player). Script state holds flat
-- strings, so the ids are kept comma-separated; it is not saved, so the Gate window and party changes write it again.
local function party_players(world)
    local st = world.get_state("party_players") or {}
    local list = {}
    for pid in string.gmatch(st.ids or "", "[^,]+") do list[#list + 1] = pid end
    return list
end

local function track_party(world, player_id, on)
    local list, found = {}, false
    for _, pid in ipairs(party_players(world)) do
        if pid == player_id then found = true end
        if pid ~= player_id then list[#list + 1] = pid end
    end
    if found == on and not on then return end
    if on then
        if found then return end
        list[#list + 1] = player_id
    end
    world.set_state("party_players", { ids = table.concat(list, ",") })
end

-- A party member speaks: a bubble over its companion if it stands beside the player, else a party line to the player.
function shared.party_say(world, player, id, text)
    local inst = "companion-" .. player.id .. "-" .. shared.companion_of(id)
    for _, n in ipairs(world.npcs_on_map(player.map_id)) do
        if n.instance_id == inst then
            world.npc_say(player.map_id, inst, text, PARTY_COLOR)
            return
        end
    end
    world.send_message(player.id, "[Party] " .. shared.RESIDENTS[id].name .. ": " .. text, PARTY_COLOR)
end

local function set_party(player, world, ids)
    local npcs = {}
    for _, id in ipairs(ids) do npcs[#npcs + 1] = shared.companion_of(id) end
    world.set_companions(player.id, npcs)
    track_party(world, player.id, #ids > 0)
end

shared.companion_cap = function(player)
    local humans = math.max(1, (player and player.party_size) or 1)
    return math.max(0, math.min(PARTY_MAX, 3 - humans))
end

shared.enforce_companion_cap = function(player, world)
    local fresh = world.get_player(player.id) or player
    local cap = shared.companion_cap(fresh)
    local party = shared.party_of(fresh)
    if #party <= cap then return party end
    local kept, dropped = {}, {}
    for i, id in ipairs(party) do
        if i <= cap then
            kept[#kept + 1] = id
        else
            local r = shared.RESIDENTS[id]
            dropped[#dropped + 1] = r and r.name or tostring(id)
        end
    end
    set_party(fresh, world, kept)
    world.send_message(fresh.id, "[Companions] Human party size is " .. (fresh.party_size or 1) .. " (companion cap " .. cap .. "); dismissed " .. table.concat(dropped, ", ") .. ".", PARTY_COLOR)
    return kept
end

-- Adds or removes resident [id]; returns the new party (resident ids).
shared.party_toggle = function(player, world, id)
    local fresh = world.get_player(player.id) or player
    local party = shared.party_of(fresh)
    local r = shared.RESIDENTS[id]
    if r == nil then return party end
    local roll = shared.rng(world.random(1, 2147483646))
    if shared.has(party, id) then
        local left = {}
        for _, v in ipairs(party) do if v ~= id then left[#left + 1] = v end end
        set_party(fresh, world, left)
        world.send_message(fresh.id, r.name .. " returned to the plaza.", PARTY_COLOR)
        shared.resident_say(world, id, LEAVE_LINES[roll(1, #LEAVE_LINES)])
        return left
    end
    local vars = fresh.variables or {}
    if (vars["member_" .. id] or 0) <= 0 then
        world.send_message(fresh.id, "You need " .. r.name .. "'s member address first. Trade addresses with them in Nullgate Plaza.", "#F87171")
        return party
    end
    local cap = shared.companion_cap(fresh)
    if #party >= cap then
        if cap == 0 then
            world.send_message(fresh.id, "Your human party is full (3+ players); no AI companion slots available.", "#F87171")
        else
            world.send_message(fresh.id, "Companion slots full (" .. #party .. "/" .. cap .. "). /dismiss <name> first.", "#F87171")
        end
        return party
    end
    party[#party + 1] = id
    set_party(fresh, world, party)
    world.send_message(fresh.id, r.name .. " (" .. r.class .. ") joined as an AI companion. /dismiss " .. r.name .. " sends them back.", PARTY_COLOR)
    shared.resident_say(world, id, JOIN_LINES[roll(1, #JOIN_LINES)])
    return party
end

-- The Gate window's companion line and rows: one per member address, tap to summon or dismiss.
shared.party_rows = function(player, vars, override, world)
    local party = shared.party_of(player, override)
    local cap = shared.companion_cap(player)
    if world ~= nil and override == nil and #party > 0 then track_party(world, player.id, true) end
    local rows = {}
    local unlocked = 0
    for _, id in ipairs(RESIDENT_ORDER) do
        if (vars["member_" .. id] or 0) > 0 then
            local r = shared.RESIDENTS[id]
            local in_party = shared.has(party, id)
            local clv = math.min(30, math.max(1, (vars["comp_lv_" .. id] or 0) > 0 and vars["comp_lv_" .. id] or math.max(r.base or 1, (player.level or 1) + (r.offset or 0))))
            local info = "Lv " .. clv
            if in_party then
                local cxp = vars["comp_xp_" .. id] or 0
                local need = 120 * clv * clv + 180 * clv
                info = info .. " | " .. cxp .. "/" .. need .. " XP"
            end
            rows[#rows + 1] = { label = in_party and "> Active" or "Summon", action = "p:" .. id,
                value = r.name .. " (" .. r.class .. ", " .. info .. ")" .. (in_party and " - with you, tap to dismiss" or " - tap to summon") }
            unlocked = unlocked + 1
        end
    end
    local names = {}
    for _, id in ipairs(party) do names[#names + 1] = shared.RESIDENTS[id].name end
    local humans = math.max(1, player.party_size or 1)
    local total_slots = math.min(3, humans + #names)
    local text = "Party Slots: " .. total_slots .. "/3 (" .. humans .. " Human, " .. #names .. " Companion" .. (#names == 1 and "" or "s") .. ") | Addresses: " .. unlocked .. "/" .. #RESIDENT_ORDER
    if unlocked < #RESIDENT_ORDER then
        text = text .. ". Meet unlocked divers in Nullgate Plaza to trade Member Addresses."
    end
    return rows, text
end

shared.party_react = function(world, player, what)
    local party = shared.party_of(player)
    if #party == 0 then return end
    local roll = shared.rng(world.random(1, 2147483646))
    if what == "rewrite" and roll(1, 3) == 1 then
        shared.party_say(world, player, party[roll(1, #party)], REWRITE_LINES[roll(1, #REWRITE_LINES)])
    end
end

local function find_resident(text)
    local want = string.lower(text or "")
    if want == "" then return nil end
    for _, id in ipairs(RESIDENT_ORDER) do
        if string.lower(shared.RESIDENTS[id].name) == want then return id end
    end
    for _, id in ipairs(RESIDENT_ORDER) do
        if string.find(string.lower(shared.RESIDENTS[id].name), want, 1, true) == 1 then return id end
    end
    return nil
end
shared.find_resident = find_resident

register.command("summon", "Summons an AI diver whose member address you hold: /summon <name>", 0, function(player, args, world)
    local id = find_resident(table.concat(args or {}, " "))
    if id == nil then
        world.send_message(player.id, "Who? /summon <name>. /members lists the addresses you hold.", "#F87171")
    elseif shared.has(shared.party_of(player), id) then
        world.send_message(player.id, shared.RESIDENTS[id].name .. " is already travelling with you.", PARTY_COLOR)
    else
        shared.party_toggle(player, world, id)
    end
    return true
end)

register.command("dismiss", "Sends an AI companion back to the plaza (or all): /dismiss [name]", 0, function(player, args, world)
    local party = shared.party_of(player)
    local text = table.concat(args or {}, " ")
    if #party == 0 then
        world.send_message(player.id, "You have no AI companions active.", PARTY_COLOR)
    elseif text == "" or string.lower(text) == "all" then
        set_party(player, world, {})
        world.send_message(player.id, "Your AI companions returned to the plaza.", PARTY_COLOR)
    else
        local id = find_resident(text)
        if id == nil or not shared.has(party, id) then
            world.send_message(player.id, "They are not travelling with you.", "#F87171")
        else
            shared.party_toggle(player, world, id)
        end
    end
    return true
end)

-- Party chatter: a line on arriving somewhere new, and now and then while out in an area (not in the plaza).
register.tick{ every = PARTY_CHAT_EVERY, run = function(world)
    for _, pid in ipairs(party_players(world)) do
        local player = world.get_player(pid)
        if player ~= nil then
            local party = shared.party_of(player)
            if #party > 0 and not shared.is_town(player.map_id) then
                local roll = shared.rng(world.random(1, 2147483646))
                local key = "party_map_" .. pid
                local last = world.get_state(key) or {}
                local who = party[roll(1, #party)]
                if tonumber(last.map or "") ~= player.map_id then
                    world.set_state(key, { map = player.map_id })
                    shared.party_say(world, player, who, ARRIVE_LINES[roll(1, #ARRIVE_LINES)])
                elseif roll(1, 8) == 1 then
                    local lines = PARTY_LINES[shared.RESIDENTS[who].class]
                    local vars = player.variables or {}
                    if (vars.static or 0) >= 50 and roll(1, 2) == 1 then
                        shared.party_say(world, player, who, "your Static's getting loud. go easy on the Rewrites")
                    else
                        shared.party_say(world, player, who, lines[roll(1, #lines)])
                    end
                end
            end
        end
    end
end }


-- Two-way Desktop Mail replies, Companion Tactics (/order), and Companion Gifting (/gift)
do
    shared.RESIDENT_BY_NAME = {
        kestrel_9 = { id = 70, name = "Kestrel_9" },
        mossgrave = { id = 71, name = "Mossgrave" },
        ["juno.dat"] = { id = 72, name = "juno.dat" },
        pellpell = { id = 73, name = "PellPell" },
        tamsin = { id = 74, name = "Tamsin" },
        hexbolt = { id = 75, name = "HexBolt" },
        orrin_k = { id = 76, name = "Orrin_K" },
        sable = { id = 77, name = "sable" },
    }

    register.command("mailreply", "Replies to a Desktop email topic", 0, function(player, args, world)
        local topic = string.lower((args and args[1]) or "")
        local vars = player.variables or {}
        local id = player.id
        if topic == "yuki_reg" and (vars.reply_yuki_reg or 0) == 0 then
            world.set_variable(id, "reply_yuki_reg", 1)
            world.set_variable(id, "word_hushed", 1)
            world.send_mail(id, "Yuki", "Re: Registered yet?",
                "Nice!! Glad you made it in. Here's a spare Patch Vial and a chill starter danger word I found: 'hushed'. Catch you by the fountain!",
                10, 1)
            world.send_message(id, "Reply sent to Yuki! Check Desktop Mailer for her reply.", "#67E8F9")
        elseif topic == "yuki_flicker" and (vars.reply_yuki_flicker or 0) == 0 then
            world.set_variable(id, "reply_yuki_flicker", 1)
            world.send_mail(id, "Yuki", "Re: Did your screen flicker too?",
                "Wait, yours glitched too?! Check the Board rumors about 'gilded labyrinth eclipse' -- someone said there's a hidden room behind that address.")
            world.send_message(id, "Reply sent to Yuki!", "#67E8F9")
        elseif topic == "juno_silent" and (vars.reply_juno_silent or 0) == 0 then
            world.set_variable(id, "reply_juno_silent", 1)
            world.send_mail(id, "juno.dat", "Re: off-game: about the silent areas",
                "Glad you read this off-server. Take this Clean Fragment before you dive in.",
                5, 1)
            world.send_message(id, "Reply sent to juno.dat!", "#67E8F9")
        elseif topic == "archivist_warn" and (vars.reply_archivist or 0) == 0 then
            world.set_variable(id, "reply_archivist", 1)
            world.give_item(id, 6, 1)
            world.send_mail(id, "CC Operations", "AUTOMATED ACCOUNT REVIEW",
                "SYSTEM NOTICE: Your reply to an unregistered external address was intercepted. Automated diagnostics extracted 1x Virus Core from your session cache.")
            world.send_message(id, "Your risky reply triggered an Ops intercept (+1 Virus Core).", "#F87171")
        elseif topic == "lyre_bounty" and (vars.reply_lyre_bounty or 0) == 0 then
            world.set_variable(id, "reply_lyre_bounty", 1)
            world.send_mail(id, "Signal Watcher Lyre", "Re: Rogue Diver sightings",
                "Good eye. Keep an ear out at Hard/Nightmare portals -- Rogue Divers carry encrypted Rogue Tags I'll trade for Customization Mods. Take this Clean Fragment for the road.",
                5, 1)
            world.send_message(id, "Reply sent to Signal Watcher Lyre! Check Desktop Mailer.", "#67E8F9")
        elseif topic == "srank_rumor" and (vars.reply_srank_rumor or 0) == 0 then
            world.set_variable(id, "reply_srank_rumor", 1)
            world.send_mail(id, "HexBolt", "Re: Clearing under 3 minutes",
                "Bring a full party, pop this Overclock Stim before the guardian room, or Rewrite a Corrupted mob on the way to lock in an S-Rank clear.",
                17, 1)
            world.send_message(id, "Reply sent to HexBolt! Check Desktop Mailer.", "#67E8F9")
        else
            world.send_message(id, "You already replied to that thread.", "#94A3B8")
        end
        return true
    end)

    register.command("order", "Sets party companion tactics: /order <balanced|aggressive|defensive|next>", 0, function(player, args, world)
        local mode = string.lower((args and args[1]) or "balanced")
        local code = 0
        local label = "Balanced"
        local ack = "Copy that, keeping formation!"
        if mode == "next" or mode == "cycle" then
            local cur = (player.variables or {}).party_order or 0
            local nxt = (cur + 1) % 3
            if nxt == 1 then
                code, label, ack = 1, "Aggressive", "Copy that, focusing fire!"
            elseif nxt == 2 then
                code, label, ack = 2, "Defensive (Triage)", "Got it, guarding and healing!"
            end
        elseif mode == "aggressive" or mode == "atk" then
            code, label, ack = 1, "Aggressive", "Copy that, focusing fire!"
        elseif mode == "defensive" or mode == "def" or mode == "heal" then
            code, label, ack = 2, "Defensive (Triage)", "Got it, guarding and healing!"
        end
        world.set_variable(player.id, "party_order", code)
        world.floating_text(player.map_id, player.x, player.y - 1, "ORDER: " .. string.upper(label), "info", "#86EFAC")
        world.send_message(player.id, "[Party] Tactics set to " .. label .. ".", "#86EFAC")
        for _, n in ipairs(world.npcs_on_map(player.map_id)) do
            if n.instance_id and string.find(n.instance_id, "companion-" .. player.id .. "-", 1, true) then
                world.npc_say(player.map_id, n.instance_id, ack, "#86EFAC")
                break
            end
        end
        return true
    end)

    local function award_affinity_milestones(player, world, id, aff, vars_in)
        local res = shared.RESIDENTS[id]
        if res == nil then return end
        local vars = vars_in or (world.get_player(player.id) or player).variables or {}
        if aff >= 3 and (vars["aff_rew3_" .. id] or 0) == 0 then
            world.set_variable(player.id, "aff_rew3_" .. id, 1)
            vars["aff_rew3_" .. id] = 1
            world.send_mail(player.id, res.name, "Thanks for the fragments!",
                "Hey, thanks for always looking out for me in Nullgate! Take these Patch Vials for our next run.",
                10, 2)
        end
        if aff >= 4 and (vars["aff_rew4_" .. id] or 0) == 0 then
            world.set_variable(player.id, "aff_rew4_" .. id, 1)
            vars["aff_rew4_" .. id] = 1
            local rclass = res.class or ""
            local gift_mod = ({ Duelist = 75, Breaker = 77, Invoker = 76, Reaver = 21 })[rclass] or 78
            local tip = (id % 2 == 0) and "silent expanse rift" or "gilded labyrinth eclipse"
            world.send_mail(player.id, res.name, "Something I dug up for you",
                "We've cleared enough gates together that you should have this module. Also, rumor says the unlisted address '" .. tip .. "' still responds at the terminal.",
                gift_mod, 1)
        end
    end
    shared.award_affinity_milestones = award_affinity_milestones

    shared.gift_fragment_to_resident = function(player, world, id)
        local res = shared.RESIDENTS[id]
        if res == nil then return false, 0, nil, 0 end
        local fresh = world.get_player(player.id) or player
        local vars = fresh.variables or {}
        if (vars["member_" .. id] or 0) <= 0 then
            world.send_message(player.id, "You don't have " .. res.name .. "'s member address yet.", "#F87171")
            return false, 0, vars, world.item_count(player.id, 5)
        end
        local have = world.item_count(player.id, 5)
        if have < 1 then
            world.send_message(player.id, "You need a Clean Fragment to gift.", "#F87171")
            return false, 0, vars, have
        end
        world.remove_item(player.id, 5, 1)
        local aff = (vars["aff_" .. id] or 0) + 1
        local nv = {}
        for k, v in pairs(vars) do nv[k] = v end
        nv["aff_" .. id] = aff
        world.set_variable(player.id, "aff_" .. id, aff)
        world.send_message(player.id, "Gifted 1 Clean Fragment to " .. res.name .. " (Affinity " .. aff .. ").", "#86EFAC")
        award_affinity_milestones(player, world, id, aff, nv)
        return true, aff, nv, have - 1
    end

    register.command("gift", "Gifts a Clean Fragment to a resident whose address you hold: /gift <name>", 0, function(player, args, world)
        local target = string.lower((args and args[1]) or "")
        local r = shared.RESIDENT_BY_NAME[target]
        if r == nil then
            world.send_message(player.id, "Usage: /gift <resident name> (e.g. /gift pellpell)", "#94A3B8")
            return true
        end
        shared.gift_fragment_to_resident(player, world, r.id)
        return true
    end)
end


-- Companion Gear Gifting (/equip, /outfit): hand spare weapons, armor & accessories to party members for real ATK/HP
do
    local GEAR_STATS = {
        [30] = { name = "Twin Fangs",         slot = "Weapon", class_hint = "Duelist", atk = 6,  hp = 0,   tier = 1 },
        [31] = { name = "Paired Stilettos",   slot = "Weapon", class_hint = "Duelist", atk = 12, hp = 0,   tier = 2 },
        [32] = { name = "Gutting Fangs",      slot = "Weapon", class_hint = "Duelist", atk = 18, hp = 0,   tier = 3 },
        [33] = { name = "Null Razors",        slot = "Weapon", class_hint = "Duelist", atk = 26, hp = 0,   tier = 4 },
        [34] = { name = "Eclipse Twins",      slot = "Weapon", class_hint = "Duelist", atk = 36, hp = 0,   tier = 5 },
        [35] = { name = "Ashen Claymore",     slot = "Weapon", class_hint = "Breaker", atk = 6,  hp = 0,   tier = 1 },
        [36] = { name = "Tempered Greatsword",slot = "Weapon", class_hint = "Breaker", atk = 12, hp = 0,   tier = 2 },
        [37] = { name = "Gravecleaver",       slot = "Weapon", class_hint = "Breaker", atk = 18, hp = 0,   tier = 3 },
        [38] = { name = "Faultline Blade",    slot = "Weapon", class_hint = "Breaker", atk = 26, hp = 0,   tier = 4 },
        [39] = { name = "Sovereign Ruin",     slot = "Weapon", class_hint = "Breaker", atk = 36, hp = 0,   tier = 5 },
        [40] = { name = "Signal Rod",         slot = "Weapon", class_hint = "Invoker", atk = 6,  hp = 0,   tier = 1 },
        [41] = { name = "Lattice Staff",      slot = "Weapon", class_hint = "Invoker", atk = 12, hp = 0,   tier = 2 },
        [42] = { name = "Archive Scepter",    slot = "Weapon", class_hint = "Invoker", atk = 18, hp = 0,   tier = 3 },
        [43] = { name = "Astral Conduit",     slot = "Weapon", class_hint = "Invoker", atk = 26, hp = 0,   tier = 4 },
        [44] = { name = "Keyframe Grimoire",  slot = "Weapon", class_hint = "Invoker", atk = 36, hp = 0,   tier = 5 },
        [45] = { name = "Rift Cleaver",       slot = "Weapon", class_hint = "Reaver",  atk = 6,  hp = 0,   tier = 1 },
        [46] = { name = "Jagged Halberd",     slot = "Weapon", class_hint = "Reaver",  atk = 12, hp = 0,   tier = 2 },
        [47] = { name = "Headsman's Moon",    slot = "Weapon", class_hint = "Reaver",  atk = 18, hp = 0,   tier = 3 },
        [48] = { name = "Cinder Waraxe",      slot = "Weapon", class_hint = "Reaver",  atk = 26, hp = 0,   tier = 4 },
        [49] = { name = "Oblivion Reaver",    slot = "Weapon", class_hint = "Reaver",  atk = 36, hp = 0,   tier = 5 },
        [50] = { name = "Data Shroud",        slot = "Armor",  class_hint = "Invoker", atk = 0,  hp = 35,  tier = 1 },
        [51] = { name = "Weaver Coat",        slot = "Armor",  class_hint = "Invoker", atk = 0,  hp = 70,  tier = 2 },
        [52] = { name = "Archive Vestments",  slot = "Armor",  class_hint = "Invoker", atk = 0,  hp = 110, tier = 3 },
        [53] = { name = "Phase Mantle",       slot = "Armor",  class_hint = "Invoker", atk = 0,  hp = 160, tier = 4 },
        [54] = { name = "Aether Raiment",     slot = "Armor",  class_hint = "Invoker", atk = 0,  hp = 220, tier = 5 },
        [55] = { name = "Runner Jacket",      slot = "Armor",  class_hint = "Duelist", atk = 0,  hp = 35,  tier = 1 },
        [56] = { name = "Striker Harness",    slot = "Armor",  class_hint = "Duelist", atk = 0,  hp = 70,  tier = 2 },
        [57] = { name = "Hollow Brigandine",  slot = "Armor",  class_hint = "Duelist", atk = 0,  hp = 110, tier = 3 },
        [58] = { name = "Static Carapace",    slot = "Armor",  class_hint = "Duelist", atk = 0,  hp = 160, tier = 4 },
        [59] = { name = "Vanguard Rig",       slot = "Armor",  class_hint = "Duelist", atk = 0,  hp = 220, tier = 5 },
        [60] = { name = "Ironclad Harness",   slot = "Armor",  class_hint = "Breaker", atk = 0,  hp = 35,  tier = 1 },
        [61] = { name = "Bulwark Mail",       slot = "Armor",  class_hint = "Breaker", atk = 0,  hp = 70,  tier = 2 },
        [62] = { name = "Cinder Plate",       slot = "Armor",  class_hint = "Breaker", atk = 0,  hp = 110, tier = 3 },
        [63] = { name = "Bastion Aegis",      slot = "Armor",  class_hint = "Breaker", atk = 0,  hp = 160, tier = 4 },
        [64] = { name = "Sentinel Dreadplate",slot = "Armor",  class_hint = "Breaker", atk = 0,  hp = 220, tier = 5 },
        [65] = { name = "Pulse Bangle",       slot = "Acc",    class_hint = nil,       atk = 4,  hp = 35,  tier = 1 },
        [66] = { name = "Signal Band",        slot = "Acc",    class_hint = nil,       atk = 6,  hp = 50,  tier = 2 },
        [67] = { name = "Ember Charm",        slot = "Acc",    class_hint = nil,       atk = 8,  hp = 65,  tier = 2 },
        [68] = { name = "Ward Seal",          slot = "Acc",    class_hint = nil,       atk = 6,  hp = 85,  tier = 3 },
        [69] = { name = "Strider Crest",      slot = "Acc",    class_hint = nil,       atk = 10, hp = 70,  tier = 3 },
        [70] = { name = "Cipher Pendant",     slot = "Acc",    class_hint = nil,       atk = 11, hp = 85,  tier = 4 },
        [71] = { name = "Archivist's Locket", slot = "Acc",    class_hint = nil,       atk = 12, hp = 110, tier = 4 },
        [72] = { name = "Bloodstone Core",    slot = "Acc",    class_hint = nil,       atk = 14, hp = 110, tier = 5 },
        [73] = { name = "Sentinel's Circlet", slot = "Acc",    class_hint = nil,       atk = 10, hp = 140, tier = 5 },
        [74] = { name = "Archivist's Keyframe",slot = "Acc",   class_hint = nil,       atk = 14, hp = 140, tier = 5 },
    }

    local function show_comp_gear(player, world, res_id, vars_override)
        local vars = vars_override or player.variables or {}
        if res_id == nil then
            local rows = {}
            for _, id in ipairs(RESIDENT_ORDER) do
                local r = shared.RESIDENTS[id]
                if r and (vars["member_" .. id] or 0) > 0 then
                    local atk = vars["comp_atk_" .. id] or 0
                    local hp = vars["comp_hp_" .. id] or 0
                    local aff = vars["aff_" .. id] or 0
                    rows[#rows + 1] = {
                        label = r.name .. " (" .. r.class .. ")",
                        value = "ATK +" .. atk .. "/50  HP +" .. hp .. "/280  |  Aff " .. aff,
                        action = "pick:" .. id,
                    }
                end
            end
            if #rows == 0 then
                rows[#rows + 1] = { label = "No Member Addresses yet", value = "Meet divers in Nullgate Plaza first." }
            end
            world.open_window(player.id, {
                name = "comp_gear", hook = "comp_gear_window", title = "Companion Gear Gifting",
                lines = {
                    "Hand spare weapons, armor, or accessories to your party companions.",
                    "Gifted gear permanently boosts their ATK and Max HP (+25% ATK on matching class weapons) and raises Affinity!"
                },
                rows = rows,
                buttons = { { id = "desktop", label = "Desktop" }, { id = "close", label = "Close" } },
            })
            return
        end

        local r = shared.RESIDENTS[res_id]
        if r == nil then show_comp_gear(player, world, nil, vars) return end
        local cur_atk = vars["comp_atk_" .. res_id] or 0
        local cur_hp = vars["comp_hp_" .. res_id] or 0
        local rows = {}
        local has_useful_t12 = false
        for item_id = 30, 74 do
            local g = GEAR_STATS[item_id]
            local count = g and world.item_count(player.id, item_id) or 0
            if g and count >= 1 then
                local match = (g.slot == "Weapon" and g.class_hint == r.class)
                local eff_atk = match and math.floor(g.atk * 1.25) or g.atk
                local next_atk = (eff_atk > 0) and math.min(50, math.max(cur_atk + 2, eff_atk)) or cur_atk
                local next_hp = (g.hp > 0) and math.min(280, math.max(cur_hp + 15, g.hp)) or cur_hp
                local d_atk = next_atk - cur_atk
                local d_hp = next_hp - cur_hp
                local at_cap = (d_atk == 0 and d_hp == 0)
                if not at_cap and g.tier <= 2 then has_useful_t12 = true end
                local desc
                if at_cap then
                    desc = g.slot .. " T" .. g.tier .. " [AT CAP]"
                else
                    local parts = {}
                    if d_atk > 0 then parts[#parts + 1] = "+" .. d_atk .. " ATK -> " .. next_atk .. "/50" .. (match and " Match!" or "") end
                    if d_hp > 0 then parts[#parts + 1] = "+" .. d_hp .. " HP -> " .. next_hp .. "/280" end
                    desc = g.slot .. " T" .. g.tier .. " (" .. table.concat(parts, ", ") .. ")"
                end
                rows[#rows + 1] = {
                    label = g.name .. " (x" .. count .. ")",
                    value = desc,
                    action = at_cap and nil or ("give:" .. res_id .. ":" .. item_id),
                }
            end
        end
        if #rows == 0 then
            rows[#rows + 1] = { label = "No spare gear in bag", value = "Loot Data Chests, Archive Monuments, or Shops." }
        end
        world.open_window(player.id, {
            name = "comp_gear", hook = "comp_gear_window", title = "Equip " .. r.name .. " (" .. r.class .. ")",
            lines = {
                "Current Companion Bonuses: ATK +" .. cur_atk .. "/50  |  HP +" .. cur_hp .. "/280  |  Affinity " .. (vars["aff_" .. res_id] or 0),
                "Tap any spare gear below to gift & equip it on " .. r.name .. "."
            },
            rows = rows,
            buttons = {
                { id = "gift_spare:" .. res_id, label = "Gift Spare T1-T2", enabled = has_useful_t12 },
                { id = "back", label = "All Companions" },
                { id = "close", label = "Close" },
            },
        })
    end
    OS_APPS.comp_gear = show_comp_gear

    register.event_command("comp_gear_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "comp_gear")
            return
        elseif b == "desktop" then
            if OS_APPS.desktop then OS_APPS.desktop(player, world) end
            return
        elseif b == "back" then
            show_comp_gear(player, world, nil)
            return
        end
        local pick_id = tonumber(string.match(b, "^pick:(%d+)$") or "")
        if pick_id then
            show_comp_gear(player, world, pick_id)
            return
        end
        local spare_rid = tonumber(string.match(b, "^gift_spare:(%d+)$") or "")
        if spare_rid then
            local r = shared.RESIDENTS[spare_rid]
            if r == nil then return end
            local vars = (world.get_player(player.id) or player).variables or {}
            local cur_atk = vars["comp_atk_" .. spare_rid] or 0
            local cur_hp = vars["comp_hp_" .. spare_rid] or 0
            local cur_aff = vars["aff_" .. spare_rid] or 0
            local nv = {}
            for k, v in pairs(vars) do nv[k] = v end
            local gifted = 0
            for item_id = 30, 74 do
                local g = GEAR_STATS[item_id]
                if g and g.tier <= 2 then
                    local cnt = world.item_count(player.id, item_id)
                    for _ = 1, cnt do
                        local match = (g.slot == "Weapon" and g.class_hint == r.class)
                        local eff_atk = match and math.floor(g.atk * 1.25) or g.atk
                        local next_atk = (eff_atk > 0) and math.min(50, math.max(cur_atk + 2, eff_atk)) or cur_atk
                        local next_hp = (g.hp > 0) and math.min(280, math.max(cur_hp + 15, g.hp)) or cur_hp
                        if next_atk == cur_atk and next_hp == cur_hp then break end
                        world.remove_item(player.id, item_id, 1)
                        cur_atk, cur_hp, cur_aff = next_atk, next_hp, cur_aff + 1
                        gifted = gifted + 1
                    end
                end
            end
            if gifted > 0 then
                world.set_variable(player.id, "comp_atk_" .. spare_rid, cur_atk)
                world.set_variable(player.id, "comp_hp_" .. spare_rid, cur_hp)
                world.set_variable(player.id, "aff_" .. spare_rid, cur_aff)
                nv["comp_atk_" .. spare_rid] = cur_atk
                nv["comp_hp_" .. spare_rid] = cur_hp
                nv["aff_" .. spare_rid] = cur_aff
                if shared.award_affinity_milestones then
                    shared.award_affinity_milestones(player, world, spare_rid, cur_aff, nv)
                end
                world.floating_text(player.map_id, player.x, player.y - 1, "+" .. gifted .. " GEAR GIFTED!", "info", "#4ADE80")
                world.send_message(player.id, "[Party Gear] Gifted " .. gifted .. " spare T1-T2 item(s) to " .. r.name .. "! (ATK +" .. cur_atk .. "/50, HP +" .. cur_hp .. "/280, Aff " .. cur_aff .. ")", "#4ADE80")
            else
                world.send_message(player.id, "No useful T1-T2 spare gear to gift to " .. r.name .. ".", "#94A3B8")
            end
            show_comp_gear(player, world, spare_rid, nv)
            return
        end
        local rid_s, iid_s = string.match(b, "^give:(%d+):(%d+)$")
        local rid, iid = tonumber(rid_s or ""), tonumber(iid_s or "")
        if rid and iid and GEAR_STATS[iid] then
            if world.item_count(player.id, iid) < 1 then
                world.send_message(player.id, "You no longer have that item in your bag.", "#F87171")
                show_comp_gear(player, world, rid)
                return
            end
            local r = shared.RESIDENTS[rid]
            if r == nil then return end
            local g = GEAR_STATS[iid]
            local vars = player.variables or {}
            local cur_atk = vars["comp_atk_" .. rid] or 0
            local cur_hp = vars["comp_hp_" .. rid] or 0
            local match = (g.slot == "Weapon" and g.class_hint == r.class)
            local eff_atk = match and math.floor(g.atk * 1.25) or g.atk
            local next_atk = cur_atk
            if eff_atk > 0 then next_atk = math.min(50, math.max(cur_atk + 2, eff_atk)) end
            local next_hp = cur_hp
            if g.hp > 0 then next_hp = math.min(280, math.max(cur_hp + 15, g.hp)) end
            if next_atk == cur_atk and next_hp == cur_hp then
                world.send_message(player.id, r.name .. "'s " .. g.slot .. " bonus is already at max (ATK +" .. cur_atk .. "/50, HP +" .. cur_hp .. "/280).", "#FBBF24")
                show_comp_gear(player, world, rid)
                return
            end
            local next_aff = (vars["aff_" .. rid] or 0) + 1

            world.remove_item(player.id, iid, 1)
            world.set_variable(player.id, "comp_atk_" .. rid, next_atk)
            world.set_variable(player.id, "comp_hp_" .. rid, next_hp)
            world.set_variable(player.id, "aff_" .. rid, next_aff)
            world.floating_text(player.map_id, player.x, player.y - 1, r.name .. " EQUIPPED!", "info", "#4ADE80")
            world.send_message(player.id, "[Party Gear] Gifted " .. g.name .. " to " .. r.name .. "! (ATK +" .. next_atk .. ", HP +" .. next_hp .. ", Aff " .. next_aff .. ")", "#4ADE80")
            if (vars["comp_gifted_" .. rid] or 0) == 0 or g.tier >= 4 then
                world.set_variable(player.id, "comp_gifted_" .. rid, 1)
                world.send_mail(player.id, r.name, "Thanks for the " .. g.name .. "!",
                    "Equipped the " .. g.name .. " you handed me — feels way sharper than my old kit. Ready for the next Gate whenever you are!",
                    nil, 0)
            end
            local nv = {}
            for k, v in pairs(vars) do nv[k] = v end
            nv["comp_atk_" .. rid] = next_atk
            nv["comp_hp_" .. rid] = next_hp
            nv["aff_" .. rid] = next_aff
            nv["comp_gifted_" .. rid] = 1
            if shared.award_affinity_milestones then
                shared.award_affinity_milestones(player, world, rid, next_aff, nv)
            end
            show_comp_gear(player, world, rid, nv)
        end
    end)

    local function cmd_comp_gear(player, args, world)
        show_comp_gear(player, world, nil)
        return true
    end
    register.command("equip", "Gift spare gear to party companions for real ATK/HP bonuses", 0, cmd_comp_gear)
    register.command("outfit", "Gift spare gear to party companions for real ATK/HP bonuses", 0, cmd_comp_gear)
end
