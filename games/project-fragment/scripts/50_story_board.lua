-- Story Thread, Chat Channels, Trade Board, and Forum Board
local OS_APPS = shared.OS_APPS

local SHAPES, DAY_MS, ITEM_NAMES, PLAZA_MAP, SILENT_THEME, OBLIVION_DANGER = shared.SHAPES, shared.DAY_MS, shared.ITEM_NAMES, shared.PLAZA_MAP, shared.SILENT_THEME, shared.OBLIVION_DANGER
local EXPANSE_TEMPLATE, PARTY_MAX, PARTY_COLOR, FRAGMENT_COLOR = shared.EXPANSE_TEMPLATE, shared.PARTY_MAX, shared.PARTY_COLOR, shared.FRAGMENT_COLOR
local ARCHIVIST, CLEAN_FRAGMENT, VIRUS_CORE, GUARDIAN_XP, GUARDIAN_IDS = shared.ARCHIVIST, shared.CLEAN_FRAGMENT, shared.VIRUS_CORE, shared.GUARDIAN_XP, shared.GUARDIAN_IDS
local RESIDENT_ORDER, fill, find_resident = shared.RESIDENT_ORDER, shared.fill, shared.find_resident

-- Story: the Archivist ---------------------------------------------------------------------------------------------
--
-- One thread per player, in the player variable "story":
--   0  not started: the first visit to the Gate Terminal brings the Archivist's first letter (teaches "static")
--   1  rewrite 3 Corrupted monsters                      -> letter 2 (teaches "silent")
--   2  open an Archive Monument in a "silent" area         -> letter 3 (teaches "oblivion")
--   3  open the cache at the bottom of an "oblivion" dungeon -> letter 4 (the end of the thread for now, a reward)
--   4  done
-- The terminal's News page (event 2) and the Board's archived threads show posts by this variable too.


local FINALE_REWARD = 71

local OBJECTIVES = {
    [0] = "Visit the Gate Terminal in the plaza.",
    [1] = "Rewrite 3 Corrupted monsters (Rewrite, key G).",
    [2] = "Open an Archive Monument in an area whose first word is \"silent\".",
    [3] = "Reach the bottom of a dungeon at \"oblivion\" danger and open its Archive Monument.",
    [4] = "Open the broken address 'ashen expanse of the cradle' -- something has changed there.",
    [5] = "Collect 3 Virus Cores by Rewriting Corrupted monsters.",
    [6] = "Enter a dungeon with the 'zero' danger word and open its bottom Archive Monument.",
    [7] = "Nullgate's core is stabilized. (Act 2 complete.)",
}

local function teach(player_id, world, word)
    world.set_variable(player_id, "word_" .. word, 1)
end

local function advance(player_id, world, to)
    world.set_variable(player_id, "story", to)
    world.send_message(player_id, "New thread: " .. OBJECTIVES[to], "#C4B5FD")
    local who = world.get_player(player_id)
    if who ~= nil then
        world.animation(who.map_id, who.x, who.y, 18)
        world.floating_text(who.map_id, who.x, who.y - 1, "GATE LOCK", "info", "#42F0EA")
    end
    shared.forum_event("story" .. to, world, { who = who and who.name or "someone" })
    if who ~= nil and shared.check_recruits then shared.check_recruits(who, world) end
end

-- Real-world Desktop Mailer triggers (welcome + story/level dispatches outside Fragment).
local function check_real_world_mail(player, world, story_override)
    local vars = player.variables or {}
    local id = player.id
    local story = story_override or (vars.story or 0)
    local sent_any = 0

    if (vars.mail_welcome or 0) == 0 then
        world.set_variable(id, "mail_welcome", 1)
        world.send_mail(id, "CC Operations", "Version 1.0.4 Update",
            "Welcome to Fragment v1.0.4! Three-word Gate addresses are now live at the Nullgate Terminal. Known issue: some monsters display cyan nameplates. This is a harmless display bug and does not affect gameplay.")
        world.send_mail(id, "CC Operations", "Thank You",
            "Thank you for registering your Terminal OS account. Your character data is synchronized to the Nullgate server. Reminder: never share personal details with strangers online.")
        world.send_mail(id, "Yuki", "Registered yet?",
            "Hey! Did you finally log into Fragment? Tamsin is already hanging around Nullgate Plaza ready to party up with new divers, and more players will reach out with their Member Addresses as you level up and clear Gates. By the way, did your screen flicker during login? Mine glitched twice...")
        world.send_message(id, "You have 3 new mails on your Desktop. Check them between runs.", "#67E8F9")
        sent_any = sent_any + 3
    end
    if (vars.mail_lv5 or 0) == 0 and (player.level or 1) >= 5 then
        world.set_variable(id, "mail_lv5", 1)
        world.send_mail(id, "Yuki", "Did your screen flicker too?",
            "Check the News feed on your Desktop when you log out for a sec. People are saying players who run too many cyan monsters are getting weird headset lockups. Probably just an urban legend, right? Watch your Static gauge anyway.")
        if sent_any == 0 then world.send_message(id, "New mail on your Desktop. Check it between runs.", "#67E8F9") end
        sent_any = sent_any + 1
    end
    if (vars.mail_story1 or 0) == 0 and story >= 1 then
        world.set_variable(id, "mail_story1", 1)
        world.send_mail(id, "Yuki", "Who is the Archivist?",
            "Did you get a weird mail too? Someone signed 'The Archivist' sent a message to my inbox with no return address. Nobody on the forums knows who they are...")
        if sent_any == 0 then world.send_message(id, "New mail on your Desktop. Check it between runs.", "#67E8F9") end
        sent_any = sent_any + 1
    end
    if (vars.mail_story2 or 0) == 0 and story >= 2 then
        world.set_variable(id, "mail_story2", 1)
        world.send_mail(id, "juno.dat", "off-game: about the silent areas",
            "Hey, messaging you outside Fragment just in case Ops reads game chat. Don't go into a silent area solo -- bring a full party.")
        if sent_any == 0 then world.send_message(id, "New mail on your Desktop. Check it between runs.", "#67E8F9") end
        sent_any = sent_any + 1
    end
    if (vars.mail_cleared3 or 0) == 0 and (vars.areas_cleared or 0) >= 3 then
        world.set_variable(id, "mail_cleared3", 1)
        world.send_mail(id, "Kestrel_9", "speedrun strats?",
            "Heard you already cleared 3 areas! Pro tip: use 'Save' on the Fragment Gate to bookmark fast farming words, and Menu -> Gate Out when your Static gets too high.")
        if sent_any == 0 then world.send_message(id, "New mail on your Desktop. Check it between runs.", "#67E8F9") end
        sent_any = sent_any + 1
    end
    if (vars.mail_story5 or 0) == 0 and story >= 5 then
        world.set_variable(id, "mail_story5", 1)
        world.send_mail(id, "Yuki", "are you okay?! the news is crazy",
            "Did you see the Net News bulletin about starter sectors breaking and Virus Cores?! Please be careful in there -- take a full party and keep Patch Vials ready.")
        if sent_any == 0 then world.send_message(id, "New mail on your Desktop. Check it between runs.", "#67E8F9") end
    end
end
shared.check_real_world_mail = check_real_world_mail

shared.story_event = function(kind, player, world, extra)
    local vars = player.variables or {}
    local story = vars.story or 0
    local id = player.id

    if story == 0 and kind == "terminal" then
        teach(id, world, "static")
        world.send_mail(id, ARCHIVIST, "You can see them too",
            "The cyan ones. The operators say it is a display bug. It is not. Those monsters are pieces of something " ..
            "that was deleted, and you can put them back: wear one down and Rewrite it. I added a word to your gate: " ..
            "static. Use it. Rewrite three of them and I will write again. Do not reply. They read the replies.",
            CLEAN_FRAGMENT, 2)
        advance(id, world, 1)
        check_real_world_mail(player, world, 1)
    elseif story == 1 and kind == "rewrite" and (extra.rewrites or 0) >= 3 then
        teach(id, world, "silent")
        world.send_mail(id, ARCHIVIST, "Three",
            "Three clean pieces. Did you feel the Static? That is the old data pushing back. Rest in the plaza when it " ..
            "gets loud. The pieces you saved remember a place. I have given your gate its name: silent. Open a silent " ..
            "area and find its cache. Whatever is inside was left for whoever got there first.")
        advance(id, world, 2)
        check_real_world_mail(player, world, 2)
    elseif story == 2 and kind == "cache" and vars.gate_theme == SILENT_THEME then
        teach(id, world, "oblivion")
        world.send_mail(id, ARCHIVIST, "Before the version you know",
            "Fragment had a version before this one. The operators wiped it, but you cannot wipe a place people " ..
            "remember. The silent areas are what is left of it. The deepest part has one more word: oblivion. Go to the " ..
            "bottom of an oblivion dungeon and open the cache there. Take friends. Leave if the Static gets too loud.")
        advance(id, world, 3)
    elseif story == 3 and kind == "cache" and vars.gate_danger == OBLIVION_DANGER and (SHAPES[vars.gate_shape or 0] and SHAPES[vars.gate_shape or 0].map ~= EXPANSE_TEMPLATE) then
        world.send_mail(id, ARCHIVIST, "Found",
            "You reached it. I can see the old plaza from where you stood, the way it was. Keep this; it was mine. " ..
            "I have to stop writing for a while. They have noticed the letters. If the plaza starts to flicker, it " ..
            "was not me.",
            FINALE_REWARD, 1)
        advance(id, world, 4)
    elseif story == 5 and kind == "rewrite" and (extra.cores or world.item_count(id, VIRUS_CORE)) >= 3 then
        teach(id, world, "zero")
        world.send_mail(id, ARCHIVIST, "The Zero Sector",
            "Three Virus Cores. That is enough to pierce the boundary. I unlocked the final danger word on your terminal: zero. " ..
            "Take your strongest party into a 'zero' dungeon and open the Archive Monument at the bottom.")
        advance(id, world, 6)
    elseif story == 6 and kind == "cache" and vars.gate_danger == 10 and (SHAPES[vars.gate_shape or 0] and SHAPES[vars.gate_shape or 0].map ~= EXPANSE_TEMPLATE) then
        world.send_mail(id, ARCHIVIST, "Stabilized",
            "The Zero Sector monument held the original Keyframe. Nullgate is holding together -- for now. Thank you, partner.",
            74, 1)
        advance(id, world, 7)
    end
end

-- Run by the Gate Terminal (event 2) whenever it is opened.
register.event_command("story_terminal", function(player, event_id, params, world)
    shared.story_event("terminal", player, world, {})
end)

local function show_thread(player, world)
    local vars = player.variables or {}
    local story = vars.story or 0
    local line = OBJECTIVES[story] or OBJECTIVES[4]
    if story == 1 then line = line .. " (" .. math.min(3, vars.rewrites or 0) .. "/3)" end
    world.send_message(player.id, "Current thread: " .. line, "#C4B5FD")
end

register.event_command("story_status", function(player, event_id, params, world) show_thread(player, world) end)
register.command("story", "Shows your current story thread", 0, function(player, args, world)
    show_thread(player, world)
    return true
end)


-- Chat channels (roadmap 6.7) ---------------------------------------------------------------------------------------
--
-- Whispers: the engine's /w <name> <text> and /r reach players who are online; a name nobody online shared.has comes here, so
-- players can whisper to residents. A resident answers only if you hold their member address (message filtering), and
-- answers in kind: an invitation, today's event address, a greeting, a tip. /shout reaches everyone logged in, and
-- residents in the plaza react. /p talks to your party, and one of them answers. The Trade board (/trades, the HUD
-- button in town) lists four resident offers a day, each one swap per player per day. "[Fragment]" lines are the
-- in-world client talking.

local WHISPER_COLOR = "#F472B6"
local SHOUT_COLOR = "#FDBA74"
local FRAGMENT_COLOR = "#7DD3FC"
local SHOUT_COOLDOWN_TICKS = 200 -- 10 seconds between two shouts
local TRADE_WINDOW = "trades"
local TRADE_OFFERS_PER_DAY = 4



local function has_word(text, words)
    local t = " " .. string.lower(text) .. " "
    for _, w in ipairs(words) do
        if string.find(t, "[^%a]" .. w .. "[^%a]") then return true end
    end
    return false
end

function shared.pick(world, list) return list[shared.rng(world.random(1, 2147483646))(1, #list)] end

do
-- Whispers to residents ----------------------------------------------------------------------------------------------

local WHISPER_HELLO = { "hey!", "yo", "oh hi", "hiya. what's up?", "hey, good timing" }
local WHISPER_THANKS = { "np!", "anytime", "no worries", "glad it helped" }
local WHISPER_IDLE = { "can't talk long, mid-dungeon", "lol", "hm?", "brb, guardian", "sorry, lag. what did you say?",
                       "ask me about gates, parties or Links" }

local function whisper_answer(player, world, id, text)
    local r = shared.RESIDENTS[id]
    if has_word(text, { "party", "join", "invite", "inv", "lfp", "lfg", "come" }) then
        local party = shared.party_of(player)
        if shared.has(party, id) then return "i'm already with you, silly" end
        if #party >= PARTY_MAX then return "your party's full. drop someone in /companions and i'm in" end
        return "sure! /summon " .. r.name
    end
    if has_word(text, { "where", "gate", "address", "go", "event", "area" }) then
        local t, s, d = shared.event_address(world)
        return "today's event is " .. shared.address_words(t, s, d) .. ". bonus experience, rich caches. want to go?"
    end
    if has_word(text, { "link", "links", "finisher", "combo" }) then
        return "knock one down or launch it, then hit it with something else. fill the gauge and /finisher"
    end
    if has_word(text, { "static", "rewrite", "corrupted" }) then
        return "weaken the cyan ones to 35%, then Rewrite. and rest in the plaza when your Static gets loud"
    end
    if has_word(text, { "trade", "wts", "wtb", "sell", "buy" }) then
        return "check the Trade board (/trades). i put something up today, maybe"
    end
    if has_word(text, { "thanks", "thx", "ty", "thank" }) then return shared.pick(world, WHISPER_THANKS) end
    if has_word(text, { "hi", "hello", "hey", "yo", "sup", "hiya" }) then return shared.pick(world, WHISPER_HELLO) end
    return shared.pick(world, WHISPER_IDLE)
end

local function whisper_resident(player, world, id, text)
    local r = shared.RESIDENTS[id]
    world.send_message(player.id, "To " .. r.name .. ": " .. text, WHISPER_COLOR)
    world.set_state("whisper_last_" .. player.id, { id = id })
    if ((player.variables or {})["member_" .. id] or 0) <= 0 then
        shared.fragment_say(world, player.id, r.name .. " filters messages: only members on their list can whisper. Trade member addresses in the plaza.")
        return
    end
    world.send_message(player.id, "From " .. r.name .. ": " .. whisper_answer(player, world, id, text), WHISPER_COLOR)
end

local function whisper_command(player, args, world)
    args = args or {}
    local name, text = args[1] or "", table.concat(args, " ", 2)
    if name == "" or text == "" then
        shared.fragment_say(world, player.id, "Usage: /w <name> <message>")
        return true
    end
    local id = find_resident(name)
    if id == nil then
        shared.fragment_say(world, player.id, "No one called \"" .. name .. "\" is logged in.")
    else
        whisper_resident(player, world, id, text)
    end
    return true
end

register.command("ping", "Messages an NPC resident whose member address you hold: /ping <name> <message>", 0, whisper_command)

end

do
-- Trade board --------------------------------------------------------------------------------------------------------

-- Each offer: the resident wants `want` (item, count) and gives `give`.
local TRADE_POOL = {
    { want = { 2, 5 }, give = { 3, 2 }, note = "need scrap for an Alchemy upgrade" },
    { want = { 5, 1 }, give = { 15, 2 }, note = "reboot sigils for a Clean Fragment, fair?" },
    { want = { 3, 3 }, give = { 20, 1 }, note = "keen circuit mod, barely used" },
    { want = { 4, 2 }, give = { 22, 1 }, note = "plated circuit for hollow shards" },
    { want = { 10, 3 }, give = { 13, 3 }, note = "swapping vials, i keep running dry on MP" },
    { want = { 13, 3 }, give = { 10, 3 }, note = "too many flux cells, need healing" },
    { want = { 1, 120 }, give = { 4, 2 }, note = "selling two Hollow Shards" },
    { want = { 2, 8 }, give = { 11, 1 }, note = "scrap for a restore ampoule" },
    { want = { 5, 2 }, give = { 24, 1 }, note = "stride module for fragments" },
    { want = { 3, 2 }, give = { 1, 90 }, note = "buying ember shards" },
}

local function count_text(item) return item[2] .. " " .. (ITEM_NAMES[item[1]] or ("item " .. item[1])) end

-- Today's offers, the same for everyone: { offer, resident id } in board order.
local function todays_offers(world)
    local day = math.floor((world.now_ms or 0) / DAY_MS)
    local roll = shared.rng(day * 7919 + 17)
    local pool, out = {}, {}
    for i = 1, #TRADE_POOL do pool[i] = i end
    for n = 1, math.min(TRADE_OFFERS_PER_DAY, #pool) do
        local k = roll(n, #pool)
        pool[n], pool[k] = pool[k], pool[n]
        out[#out + 1] = { offer = TRADE_POOL[pool[n]], resident = RESIDENT_ORDER[roll(1, #RESIDENT_ORDER)] }
    end
    return out, day
end

local function trades_done(world, player_id, day)
    local st = world.get_state("trades_" .. player_id) or {}
    if tonumber(st.day) ~= day then return {} end
    return st
end

local function trade_window(player, world, done)
    local offers, day = todays_offers(world)
    done = done or trades_done(world, player.id, day)
    local rows = {}
    for i, o in ipairs(offers) do
        local r = shared.RESIDENTS[o.resident]
        local traded = done["o" .. i] ~= nil
        local have = world.item_count(player.id, o.offer.want[1])
        rows[#rows + 1] = {
            label = r.name,
            value = traded and ("(traded) " .. count_text(o.offer.give)) or
                ("gives " .. count_text(o.offer.give) .. " for " .. count_text(o.offer.want) .. " (you have " .. have .. ")"),
            action = traded and nil or ("o:" .. i),
        }
    end
    world.open_window(player.id, {
        name = TRADE_WINDOW, hook = "trade_window", title = "Barter Board",
        lines = { "Daily material barters from Nullgate Plaza residents. Each offer once a day.",
                  "Quote of the day: \"" .. offers[1].offer.note .. "\" - " .. shared.RESIDENTS[offers[1].resident].name },
        rows = rows,
        buttons = { { id = "close", label = "Close" } },
    })
end
OS_APPS.trades = trade_window

register.event_command("trade_window", function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, TRADE_WINDOW)
        return
    end
    local i = tonumber(string.match(b, "^o:(%d+)$") or "")
    if i == nil then return end
    local offers, day = todays_offers(world)
    local o = offers[i]
    if o == nil then return end
    local done = trades_done(world, player.id, day)
    if done["o" .. i] ~= nil then return end
    local r = shared.RESIDENTS[o.resident]
    if world.item_count(player.id, o.offer.want[1]) < o.offer.want[2] then
        world.send_message(player.id, r.name .. " wants " .. count_text(o.offer.want) .. ". You don't have enough.", "#F87171")
        return
    end
    world.remove_item(player.id, o.offer.want[1], o.offer.want[2])
    world.give_item(player.id, o.offer.give[1], o.offer.give[2])
    local st = { day = day }
    for k, v in pairs(done) do if k ~= "day" then st[k] = v end end
    st["o" .. i] = 1
    world.set_state("trades_" .. player.id, st)
    shared.fragment_say(world, player.id, "Trade complete: " .. count_text(o.offer.want) .. " to " .. r.name .. " for " .. count_text(o.offer.give) .. ".")
    shared.resident_say(world, o.resident, shared.pick(world, { "pleasure doing business", "thanks!", "deal!", "ty, gl out there" }))
    trade_window(player, world, st)
end)

register.event_command("trades_open", function(player, event_id, params, world) trade_window(player, world) end)
register.command("barter", "Opens the Barter Board: daily resident material swaps", 0, function(player, args, world)
    trade_window(player, world)
    return true
end)

end


-- The Board: Fragment's player forum (roadmap 6.6) ------------------------------------------------------------------
--
-- Opened from the Gate Terminal (event 2, "Board"), the HUD's Board button or /board, as a script window (engine
-- world.open_window): a list of threads to tap, a thread view, and fields to post or reply. /post <title> | <text> and
-- /reply <thread> <text> do the same from chat.
--
-- Live threads are world text (engine world.set_world_text), so they survive a server restart:
--   forum.index          thread ids, most recent activity first, separated by "|" (at most FORUM_MAX_THREADS)
--   forum.next           the last number given to a player's thread
--   forum.t<id>          author, title, last post number, first kept post number (tab separated)
--   forum.t<id>.p<nnn>   one post: author, text (tab separated); a thread keeps its last FORUM_MAX_POSTS posts
-- Players' threads are numbered; the residents keep four running threads (guardians, hot, sightings, archivist) that
-- they reply to when real players do something: kill a guardian, open a hard address, Rewrite, reach a story beat.
--
-- Archived threads (FORUM_ARCHIVE) are written here and locked. Each shows by the reader's story thread, so the Board
-- changes as the story goes on, and some of them let slip a gate word the reader does not know yet ("leaks"): reading
-- the thread teaches it.

local FORUM_MAX_THREADS = 24
local FORUM_MAX_POSTS = 20
local FORUM_TITLE_MAX = 60
local FORUM_TEXT_MAX = 240
local FORUM_POST_COOLDOWN = 100 -- ticks (5 seconds) between two posts by one player
local FORUM_COLOR = "#A5B4FC"
local FORUM_WINDOW = "board"

local FORUM_ARCHIVE = {
    { id = "cyan", title = "a cyan rat ate my loot", need = 0, posts = {
        { 0, "mossback", "a cyan rat ate my loot?? does that count as a bug or a feature" },
        { 0, "Fragment Operations", "KNOWN ISSUE: some monsters show a cyan nameplate. This is a display bug and is harmless. Locking this thread." },
        { 1, "kettle_", "ok the cyan ones drop these warm fragments if you rewrite them instead of killing them. how did I know to do that" },
        { 1, "mossback", "my Static bar is at 60 and my screen keeps doing a thing" } } },
    { id = "mail", title = "mail from 'the Archivist'?", need = 0, posts = {
        { 0, "kettle_", "anyone else get mail from someone called the Archivist? no subject line, just weird" },
        { 2, "kettle_", "the Archivist stopped answering me. did they write to anyone else?" },
        { 4, "kettle_", "Archivist, if you read this: thank you" } } },
    { id = "gearskills", title = "PSA: gear teaches skills", need = 0, posts = {
        { 0, "Mossgrave", "Better weapons carry a skill of their own. It shows up on a free skill button while you wear the weapon." },
        { 0, "Mossgrave", "Use it enough (it says how many in the description) and you keep it, even after you sell the weapon." },
        { 0, "Tamsin", "so THAT's what the new button is" },
        { 0, "juno.dat", "the Ember Charm teaches every class. nobody reads charm descriptions" } } },
    { id = "lfp", title = "LF party: fracture runs", need = 0, posts = {
        { 0, "Orrin_IV", "LF party for fracture runs, bring potions" },
        { 0, "PellPell", "i'll come if i can keep anything shiny" } } },
    { id = "route", title = "warren route, under ten minutes", need = 0, leaks = { "warren" }, posts = {
        { 0, "Kestrel_9", "warren layouts: put warren as the second word. go left at every fork on floor 1, the stairs are always near a dead end" },
        { 0, "PellPell", "does it work on hard?" },
        { 0, "Kestrel_9", "no idea. hard is too slow for me" } } },
    { id = "rift", title = "the gate knows more words than /gates shows", need = 1, leaks = { "rift" }, posts = {
        { 1, "lantern.jar", "typed rift instead of fracture by accident and the gate took it. same danger, different place. what else is in there?" },
        { 1, "juno.dat", "keeping a list. send me anything that works" } } },
    { id = "silent", title = "silent areas", need = 2, posts = {
        { 2, "lantern.jar", "went to a silent area. nothing makes noise in there. not even my footsteps" },
        { 2, "Fragment Operations", "NOTICE: addresses with the word \"silent\" are not part of Fragment. Please do not visit them. Locked." } } },
    { id = "frozen", title = "frozen roads are open again", need = 2, leaks = { "frozen" }, posts = {
        { 2, "Orrin_IV", "*brushes snow off his cloak* The Frozen roads are open again, friends. First word: frozen." },
        { 2, "juno.dat", "they were never closed. they just weren't listed" } } },
    { id = "twin", title = "the plaza has a twin", need = 1, posts = {
        { 1, "lantern.jar", "silent, the open shape, and the rift word. try it. it's OUR plaza, except it isn't" },
        { 1, "mossback", "went. the fountain still has a cache in it. everything else wants to kill you" },
        { 1, "Fragment Operations", "NOTICE: there is one Nullgate Plaza. Locked." } } },
    { id = "study", title = "where did the Archivist work?", need = 3, posts = {
        { 3, "juno.dat", "found this in an old log: \"kept my papers somewhere gilded, in the oldest maze, where the light goes out.\"" },
        { 3, "kettle_", "the light goes out... eclipse?" },
        { 3, "juno.dat", "don't post the address. people should find it themselves" } } },
    { id = "oblivion", title = "it IS a word", need = 3, posts = {
        { 3, "lantern.jar", "ops deleted my post about oblivion. reposting: it IS a word. the gate takes it" },
        { 3, "Orrin_IV", "my friend opened an oblivion address last night and hasn't logged in since. not joking" },
        { 3, "Fragment Operations", "NOTICE: \"oblivion\" is not a gate word. Accounts that report otherwise will be reviewed. Locked." } } },
    { id = "fountain", title = "did the fountain glitch?", need = 4, posts = {
        { 4, "mossback", "did the plaza fountain glitch for anyone else just now?" },
        { 4, "sable", "it remembered something." } } },
    { id = "grotto_tip", title = "[GUIDE] grotto layouts & Archive Monuments", need = 0, leaks = { "grotto" }, posts = {
        { 0, "Orrin_K", "The caverns of 'grotto' wind narrow, yet their Archive Monuments shine twice as bright when you bring allies." },
        { 0, "Tamsin", "wait, having a party triggers an Archive Monument bonus after defeating the Guardian? wish i knew that earlier!" } } },
    { id = "tactics_guide", title = "[GUIDE] Party Tactics, Gifting & Meet at the Gate", need = 0, posts = {
        { 0, "Mossgrave", "Set your party tactics in Menu -> Party or /order <balanced|aggressive|defensive>. Defensive keeps them glued to you." },
        { 0, "PellPell", "and /gift <name> passes Clean Fragments to buddies -- we remember good partners!" } } },
    { id = "mascot_guide", title = "[PLAZA] raising the Plaza Mascot", need = 0, posts = {
        { 0, "Tamsin", "you can open Menu -> Mascot in Nullgate Plaza and feed it Clean Fragments!" },
        { 0, "Kestrel_9", "mine evolved into a Chrome Steed and keeps handing me free Patch Vials between runs" } } },
    { id = "gate_out_tip", title = "[PSA] Carry a Return Sigil before Static hits 100", need = 0, leaks = { "threshold" }, posts = {
        { 0, "Kestrel_9", "if your screen starts glitching cyan/magenta from Static, use a Return Sigil (or Menu -> Gate Out) to extract immediately, or walk back to the Dungeon Entrance." },
        { 0, "Mossgrave", "also try 'threshold' as your third word for rich caches while farming." } } },
    { id = "broken_address", title = "[ANOMALY] ashen expanse of the cradle broke?!", need = 4, leaks = { "hushed" }, posts = {
        { 4, "Mossgrave", "went to farm starter mobs at ashen expanse of the cradle and landed in a wrecked plaza." },
        { 4, "juno.dat", "starter words shouldn't drift. try 'hushed' if you need a calm run first." },
        { 4, "Fragment Operations", "NOTICE: Sector routing is nominal. Locking thread." } } },
    { id = "virus_cores", title = "[ANOMALY] Virus Cores & the Zero Sector", need = 5, leaks = { "eclipse" }, posts = {
        { 5, "sable", "corrupted monsters in deep or volatile gates drop Virus Cores on Rewrite now." },
        { 5, "juno.dat", "three of them unlock 'zero'. also heard 'eclipse' spawns learned caches if you're hunting words." } } },
}

-- The residents' running threads: id -> who started it and its title.
local FORUM_RUNNING = {
    guardians = { author = "HexBolt", title = "Guardian board: post your kills" },
    hot = { author = "Kestrel_9", title = "Hot addresses (fracture and worse)" },
    sightings = { author = "juno.dat", title = "Corrupted sightings + rewrites" },
    archivist = { author = "juno.dat", title = "who else is getting the Archivist's letters?" },
}

-- Guardians (NPCs 60-63) live on a dungeon's last floor or in a field. Generated floors are copies with their own map
-- ids, so a kill counts as a guardian's when one of them lies dead on the killer's map and the kill was worth a
-- guardian's experience; each guardian is posted about once per player per gate (gate_runs).

-- Writes reach world text only after the hook returns, so the Board reads through its own writes of this tick: a hook
-- may then add several posts (a Rewrite that is also a story beat). The overlay only ever mirrors writes, so it is
-- harmless when a later hook in the same tick sees it.
local forum_overlay = { tick = -1, data = {} }

local function wt_get(world, key)
    if forum_overlay.tick ~= world.tick then forum_overlay = { tick = world.tick, data = {} } end
    local v = forum_overlay.data[key]
    if v == false then return nil end
    if v ~= nil then return v end
    return world.get_world_text(key)
end

local function wt_set(world, key, value)
    if forum_overlay.tick ~= world.tick then forum_overlay = { tick = world.tick, data = {} } end
    if value == nil or value == "" then forum_overlay.data[key] = false else forum_overlay.data[key] = value end
    world.set_world_text(key, value)
end

local function split_tabs(s)
    local out = {}
    for part in string.gmatch((s or "") .. "\t", "([^\t]*)\t") do out[#out + 1] = part end
    return out
end

-- Player text on the Board: one line, no tabs or bars, trimmed and cut to length.
local function forum_clean(text, max)
    local s = string.gsub(tostring(text or ""), "[\t\r\n|]", " ")
    s = string.gsub(s, "^%s+", "")
    s = string.gsub(s, "%s+$", "")
    return string.sub(s, 1, max)
end

local function forum_index(world)
    local ids = {}
    for id in string.gmatch(wt_get(world, "forum.index") or "", "[^|]+") do ids[#ids + 1] = id end
    return ids
end

local function forum_header(world, id)
    local s = wt_get(world, "forum.t" .. id)
    if s == nil then return nil end
    local f = split_tabs(s)
    return { id = id, author = f[1] or "?", title = f[2] or "untitled", last = tonumber(f[3]) or 0, lo = tonumber(f[4]) or 1 }
end

local function forum_post_key(id, n)
    return string.format("forum.t%s.p%03d", id, n)
end

-- Adds a post to thread id (making the thread, with title and started by starter or the poster, when it does not exist) and moves it to the top of the
-- index. Returns the thread as it now is, the posts a reader sees, and whether the thread is new.
local function forum_add(world, id, author, text, title, starter)
    local h = forum_header(world, id)
    local created = h == nil
    if created then h = { id = id, author = starter or author, title = title or "untitled", last = 0, lo = 1 } end
    local posts = {}
    for n = h.lo, h.last do
        local p = wt_get(world, forum_post_key(id, n))
        if p ~= nil then posts[#posts + 1] = split_tabs(p) end
    end
    h.last = h.last + 1
    wt_set(world, forum_post_key(id, h.last), author .. "\t" .. text)
    posts[#posts + 1] = { author, text }
    while h.last - h.lo + 1 > FORUM_MAX_POSTS do
        wt_set(world, forum_post_key(id, h.lo), nil)
        h.lo = h.lo + 1
        table.remove(posts, 1)
    end
    wt_set(world, "forum.t" .. id, h.author .. "\t" .. h.title .. "\t" .. h.last .. "\t" .. h.lo)

    local order = { id }
    for _, other in ipairs(forum_index(world)) do
        if other ~= id then order[#order + 1] = other end
    end
    while #order > FORUM_MAX_THREADS do
        local gone = table.remove(order)
        local gh = forum_header(world, gone)
        if gh ~= nil then
            for n = gh.lo, gh.last do wt_set(world, forum_post_key(gone, n), nil) end
        end
        wt_set(world, "forum.t" .. gone, nil)
    end
    wt_set(world, "forum.index", table.concat(order, "|"))
    return h, posts, created
end

local function forum_notice(world, text)
    for _, p in ipairs(world.players_on_map(PLAZA_MAP)) do
        world.send_message(p.id, "[Board] " .. text, FORUM_COLOR)
    end
end

local function forum_archived(id)
    for _, t in ipairs(FORUM_ARCHIVE) do
        if t.id == id then return t end
    end
    return nil
end

local function forum_list(player, world)
    local rows = {}
    for _, id in ipairs(forum_index(world)) do
        local h = forum_header(world, id)
        if h ~= nil then
            local n = h.last - h.lo + 1
            rows[#rows + 1] = { label = h.title, value = h.author .. " - " .. n .. (n == 1 and " post" or " posts"), action = "t:" .. id }
        end
    end
    local story = (player.variables or {}).story or 0
    for _, t in ipairs(FORUM_ARCHIVE) do
        if story >= t.need then
            rows[#rows + 1] = { label = t.title, value = t.posts[1][2] .. " - locked", action = "a:" .. t.id }
        end
    end
    world.open_window(player.id, {
        name = FORUM_WINDOW, hook = "forum_window", title = "The Board",
        lines = { "Fragment's player forum. Tap a thread to read it. Start one with the fields below, or /post <title> | <text>." },
        rows = rows,
        inputs = {
            { id = "title", label = "Title", hint = "New thread title", max = FORUM_TITLE_MAX },
            { id = "text", label = "Post", hint = "What do you want to say?", max = FORUM_TEXT_MAX },
        },
        buttons = { { id = "new", label = "New thread" }, { id = "list", label = "Refresh" }, { id = "desktop", label = "Desktop" }, { id = "close", label = "Close" } },
    })
end
OS_APPS.board = forum_list

-- A live thread; h and posts come from forum_add when the reader just posted, otherwise they are read here.
local function forum_thread(player, world, id, h, posts)
    if h == nil then
        h = forum_header(world, id)
        if h == nil then
            world.send_message(player.id, "That thread is gone.", "#94A3B8")
            forum_list(player, world)
            return
        end
        posts = {}
        for n = h.lo, h.last do
            local p = wt_get(world, forum_post_key(id, n))
            if p ~= nil then posts[#posts + 1] = split_tabs(p) end
        end
    end
    local lines = { "Started by " .. h.author .. ". Reply below, or /reply " .. id .. " <text>." }
    for _, p in ipairs(posts) do lines[#lines + 1] = "[" .. (p[1] or "?") .. "] " .. (p[2] or "") end
    world.open_window(player.id, {
        name = FORUM_WINDOW, hook = "forum_window", title = h.title,
        lines = lines,
        inputs = { { id = "text", label = "Reply", hint = "Write a reply", max = FORUM_TEXT_MAX } },
        buttons = { { id = "list", label = "Back" }, { id = "reply:" .. id, label = "Reply" }, { id = "t:" .. id, label = "Refresh" } },
    })
end

local function forum_archive_thread(player, world, id)
    local t = forum_archived(id)
    local vars = player.variables or {}
    local story = vars.story or 0
    if t == nil or story < t.need then
        forum_list(player, world)
        return
    end
    local lines = { "This thread is locked." }
    for _, p in ipairs(t.posts) do
        if story >= p[1] then lines[#lines + 1] = "[" .. p[2] .. "] " .. p[3] end
    end
    world.open_window(player.id, {
        name = FORUM_WINDOW, hook = "forum_window", title = t.title,
        lines = lines,
        buttons = { { id = "list", label = "Back" } },
    })
    for _, w in ipairs(t.leaks or {}) do
        if not shared.knows(vars, w) then
            world.set_variable(player.id, "word_" .. w, 1)
            world.send_message(player.id, "You note a word from the thread: \"" .. w .. "\". The gate will answer to it now.", "#67E8F9")
        end
    end
end

-- Whether the player may post now (a short cooldown), and noting that they did.
local function forum_may_post(player, world)
    local key = "forum_cd:" .. player.id
    local st = world.get_state(key)
    local now = world.tick
    if st ~= nil and now < (tonumber(st.until_tick) or 0) and (tonumber(st.until_tick) or 0) - now <= FORUM_POST_COOLDOWN then
        world.send_message(player.id, "Slow down a little before posting again.", "#FBBF24")
        return false
    end
    world.set_state(key, { until_tick = now + FORUM_POST_COOLDOWN })
    return true
end

local function forum_new_thread(player, world, title, text, show)
    title = forum_clean(title, FORUM_TITLE_MAX)
    text = forum_clean(text, FORUM_TEXT_MAX)
    if string.len(title) < 3 or string.len(text) < 2 then
        world.send_message(player.id, "A thread needs a title (3 letters or more) and a first post.", "#F87171")
        return
    end
    if not forum_may_post(player, world) then return end
    local id = tostring((tonumber(wt_get(world, "forum.next") or "0") or 0) + 1)
    wt_set(world, "forum.next", id)
    local h, posts = forum_add(world, id, player.name, text, title)
    world.send_message(player.id, "Posted \"" .. title .. "\" as thread " .. id .. ".", FORUM_COLOR)
    forum_notice(world, player.name .. " started \"" .. title .. "\"")
    if show then forum_thread(player, world, id, h, posts) end
end

local function forum_reply(player, world, id, text, show)
    text = forum_clean(text, FORUM_TEXT_MAX)
    if forum_header(world, id) == nil then
        world.send_message(player.id, "There is no thread " .. id .. ". Open the Board (/board) to see them.", "#F87171")
        return
    end
    if string.len(text) < 2 then
        world.send_message(player.id, "Write something to reply with.", "#F87171")
        return
    end
    if not forum_may_post(player, world) then return end
    local h, posts = forum_add(world, id, player.name, text)
    world.send_message(player.id, "Replied in \"" .. h.title .. "\".", FORUM_COLOR)
    if show then forum_thread(player, world, id, h, posts) end
end

register.event_command("forum_window", function(player, event_id, params, world)
    local b = params.button or ""
    if b == "close" then
        world.close_window(player.id, FORUM_WINDOW)
    elseif b == "list" then
        forum_list(player, world)
    elseif b == "desktop" then
        if OS_APPS.desktop then OS_APPS.desktop(player, world) end
    elseif b == "new" then
        forum_new_thread(player, world, params.title, params.text, true)
    elseif string.sub(b, 1, 2) == "t:" then
        forum_thread(player, world, string.sub(b, 3))
    elseif string.sub(b, 1, 2) == "a:" then
        forum_archive_thread(player, world, string.sub(b, 3))
    elseif string.sub(b, 1, 6) == "reply:" then
        forum_reply(player, world, string.sub(b, 7), params.text, true)
    end
end)

register.event_command("forum_open", function(player, event_id, params, world) forum_list(player, world) end)

register.command("board", "Opens the Board, Fragment's player forum", 0, function(player, args, world)
    forum_list(player, world)
    return true
end)

register.command("post", "Starts a thread on the Board: /post <title> | <text>", 0, function(player, args, world)
    local line = table.concat(args, " ")
    local bar = string.find(line, "|", 1, true)
    if bar == nil then
        world.send_message(player.id, "Usage: /post <title> | <text>", "#F87171")
        return true
    end
    forum_new_thread(player, world, string.sub(line, 1, bar - 1), string.sub(line, bar + 1), false)
    return true
end)

register.command("reply", "Replies to a thread on the Board: /reply <thread> <text>", 0, function(player, args, world)
    if #args < 2 then
        world.send_message(player.id, "Usage: /reply <thread> <text>  (the thread's number or name is on the Board)", "#F87171")
        return true
    end
    local id = string.lower(args[1])
    table.remove(args, 1)
    forum_reply(player, world, id, table.concat(args, " "), false)
    return true
end)

-- The residents post about what real players do: kind picks the thread and the lines, data fills them in.
local FORUM_EVENT_LINES = {
    guardian = {
        { "HexBolt", "{who} took down {guardian} in {address}. fine. FINE. that's impressive" },
        { "HexBolt", "adding {who} to the board: {guardian}, {address}. don't let it go to your head" },
        { "Mossgrave", "Good kill, {who}. Not many walk away from {guardian}." },
    },
    gate = {
        { "Kestrel_9", "{who} opened {address}. timer's running, {who}" },
        { "PellPell", "{address} is open, if anything drops in there i'm buying" },
        { "Mossgrave", "{address}. Bring potions, {who}." },
    },
    deep = {
        { "sable", "{address}. someone should stop them." },
        { "Tamsin", "{who} went into {address}... is that allowed??" },
    },
    rewrite = {
        { "juno.dat", "{who} rewrote a Corrupted one in {address}. that's {n} for them. writing it down" },
        { "Tamsin", "{who} did the cyan thing again! how!!" },
        { "Orrin_K", "*makes a note in his journal* {who} has mended another broken creature. {n} now." },
    },
    srank = {
        { "HexBolt", "{who} just logged an S-Rank clear in {address}. alright, respect." },
        { "Kestrel_9", "S-Rank in {address}! {who} didn't even break stride" },
    },
    story1 = { { "juno.dat", "{who} got a letter too. no subject line, right? RIGHT?" } },
    story2 = { { "juno.dat", "{who} says the letters want them to go somewhere silent. same as kettle_ said" } },
    story3 = { { "sable", "{who} is going deeper than they should." } },
    story4 = { { "juno.dat", "{who} says the Archivist stopped writing. that's everyone now." } },
}
local FORUM_EVENT_THREAD = { guardian = "guardians", gate = "hot", deep = "hot", rewrite = "sightings", srank = "hot",
    story1 = "archivist", story2 = "archivist", story3 = "archivist", story4 = "archivist" }

shared.forum_event = function(kind, world, data)
    local choices = FORUM_EVENT_LINES[kind]
    local id = FORUM_EVENT_THREAD[kind]
    if choices == nil or id == nil then return end
    local roll = shared.rng(world.random(1, 2147483646))
    local chosen = choices[roll(1, #choices)]
    if data.address == nil and data.vars ~= nil then data.address = shared.address_of(data.vars) end
    local text = forum_clean(fill(chosen[2], data), FORUM_TEXT_MAX)
    local run = FORUM_RUNNING[id]
    local h, _, created = forum_add(world, id, chosen[1], text, run.title, run.author)
    if created then
        forum_notice(world, run.author .. " started \"" .. run.title .. "\"")
    else
        forum_notice(world, chosen[1] .. " posted in \"" .. h.title .. "\"")
    end
end
