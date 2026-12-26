-- Morgana Farms: the villagers of Thistledown.
-- Where they walk is game.json `npcSchedules`; friendship (daily talk, gift tastes, hearts) is game.json `relationships`.
-- This script gives them a voice: talking opens a window with what they say, a gift list and, for Pell, his shop.
-- Heart events (2, 5 and 8 hearts) are told the first time you talk after reaching them; 5 and 8 also send a letter.
-- What a farmer has seen and learnt is kept in world text (saved with the server):
--   vill:seen:<char>:<npc>  = the highest heart event shown
--   vill:known:<char>:<npc> = "itemId=taste,..." gift reactions seen so far

local COIN = 2
local GIFTABLE = { MATERIAL = true, CONSUMABLE = true }
local NOT_GIFTS = { [COIN] = true, [60] = true }   -- coins and the Homestead Deed

local V = {}
V[1] = {
    name = "Maud", title = "Elder of Thistledown",
    lines = {
        { "Welcome, welcome. Thistledown was quiet for a long while before you came.",
          "The chapel bell needs a new rope. Everything in this valley needs a little something.",
          "Mind the weather. Spring rain is kind; autumn rain has opinions." },
        { "You remind me of the families who first ploughed Homestead Row. Stubborn, in the good way.",
          "I've taken to walking out to the Row in the evenings, just to see the fields green again.",
          "If you find sweet clover in Whisperwood, I'd not say no. My mother used to dry it for tea." },
        { "Sit a while. The well has heard every secret in this town, and it has never told one.",
          "When I'm gone, someone ought to keep the valley's almanac. I've been thinking it might be you.",
          "You've made this place feel young again, dear." },
    },
    events = {
        [2] = { "Maud stops by the well and taps the old stones.", "\"My grandfather laid these. He said a town is a well with people around it. I never understood until now.\"" },
        [5] = { "Maud hands you a folded page from the almanac.", "\"The first harvest the Row ever had. Look at the names. Yours belongs on the next page.\"" },
        [8] = { "Maud is waiting at the chapel steps at dawn.", "\"I wanted someone to see the sun come over the hills with me. I'm glad it's you.\"" },
    },
    letters = {
        [5] = { subject = "A little help for your fields", body = "Dear neighbour, an old sprinkler from my late husband's shed. It still works if you are kind to it. - Maud", item = 64, amount = 1 },
        [8] = { subject = "For the almanac", body = "I have written your name in the valley almanac, beside the first families of the Row. Thistledown is yours as much as mine now. - Maud", item = 70, amount = 5 },
    },
}
V[2] = {
    name = "Pell", title = "Seed Merchant",
    shop = 1,
    lines = {
        { "Seeds, tools and sundries! Cauliflower's dear but it pays. Trust me.",
          "The early farmer gets the parsnips. That's not a saying. I just made it up.",
          "Ship your crops in the bin by the lane. Or sell them to me, I don't mind which." },
        { "I've been keeping the good seed packets back for you. Don't tell anyone.",
          "My father ran this shop, and his mother before him. Never had a customer quite like you.",
          "Melons! If you ever grow a proper melon, you bring it straight here." },
        { "You know, half the valley shops here because you told them to. I owe you.",
          "When the bridge went up, I cried a little. Over a bridge. Don't tell Bram.",
          "Partners, you and me. Well, you farm, I sell seeds. Partners in spirit." },
    },
    events = {
        [2] = { "Pell is counting seed packets and loses track.", "\"Forty-one, forty-two... oh, it's you! I always lose count when friends come in.\"" },
        [5] = { "Pell slides a packet across the counter.", "\"Cauliflower seed from my father's own stock. He saved it for someone who'd do it justice.\"" },
        [8] = { "Pell has hung a new sign by the door: Seeds & Sundries, friend of the Row.", "\"Painted it myself. You'd think a seed merchant would have better handwriting.\"" },
    },
    letters = {
        [5] = { subject = "From my father's stock", body = "These were my father's favourites. Grow them well. - Pell", item = 22, amount = 10 },
        [8] = { subject = "A partner's share", body = "Business has never been better and that is your doing. Here is a partner's share. - Pell", item = COIN, amount = 1000 },
    },
}
V[3] = {
    name = "Bram", title = "Carpenter",
    shop = 2,
    lines = {
        { "Mind the sawdust. Fences, chests, a sturdy scarecrow: wood can be anything.",
          "That bridge over Willow Creek won't build itself. Well, it might if folk keep giving to the fund.",
          "Good timber has a voice. Heartwood sings." },
        { "I measured your lot for a barn, just in case. Old habit.",
          "The Row's fence was my first job. I was twelve, and I nailed my own sleeve to it.",
          "Pumpkins! Big as a cartwheel, some of them. I respect a crop with heft." },
        { "If anything on your farm ever breaks, you come to me first. Not Pell. Me.",
          "I carved your name into the bridge rail. Small, mind. Under mine.",
          "There's a kind of quiet you only get with a plane in your hand and a friend nearby." },
    },
    events = {
        [2] = { "Bram is sanding a fence post and offers you the other end.", "\"Grain runs this way, see? Go with it and the wood helps you. People are the same.\"" },
        [5] = { "Bram drags a chest over, freshly oiled.", "\"Had a spare. Well, I made a spare. Same thing.\"" },
        [8] = { "Bram shows you plans for a little house on your lot.", "\"No rush. Just... when you're ready to stay for good, I'll build it.\"" },
    },
    letters = {
        [5] = { subject = "A spare chest", body = "Made it from the last of the old bridge timbers. Keep something precious in it. - Bram", item = 62, amount = 1 },
        [8] = { subject = "Heartwood", body = "The best wood I have, for the best neighbour I have. - Bram", item = 73, amount = 3 },
    },
}
V[4] = {
    name = "Wren", title = "Fisher",
    lines = {
        { "Shh... they're biting.",
          "Minnows in the town pond, perch and carp out on the Row. The koi... the koi are a rumour.",
          "Patience is most of fishing. The rest is also patience." },
        { "Sit, if you like. The fish don't mind company, so long as it's quiet company.",
          "I saw a golden flash in the deep water last week. Don't laugh.",
          "My mother could read the ponds like a book. I'm still on the first page." },
        { "I caught a koi once. Let it go. It looked at me like it knew my name.",
          "You're the first person I've told where the trout sleep. Keep it close.",
          "Some mornings I come out here just hoping you'll pass by." },
    },
    events = {
        [2] = { "Wren hands you the line without a word. Something tugs.", "\"There. Feel that? That's the pond saying hello.\"" },
        [5] = { "Wren lays two speckled trout on the grass between you.", "\"Breakfast. I caught one for you and one for me. Well. I caught both. You watched.\"" },
        [8] = { "At dawn, a golden koi rises beside Wren's float and turns away.", "\"You saw it too. I'm not mad. I'm not mad!\"" },
    },
    letters = {
        [5] = { subject = "Breakfast", body = "Fresh this morning. Pan, butter, a little salt. - Wren", item = 76, amount = 2 },
        [8] = { subject = "Proof", body = "I finally caught it again, and this time I kept it for you. Proof, for when nobody believes us. - Wren", item = 78, amount = 1 },
    },
}
V[5] = {
    name = "Hazel", title = "Baker",
    lines = {
        { "Fresh from the oven! Well, nearly. The oven's being moody.",
          "Strawberry tarts in spring, blueberry pie in summer. Bring me berries and I'm yours forever.",
          "Bread's out on the Row after lunch. Follow your nose." },
        { "I saved you the end of the loaf. The crusty end. The best end.",
          "Someone left a truffle on my stall once. I still dream about that tart.",
          "Flour on my nose? Oh, it's always there. It's part of the look." },
        { "I'm naming a pie after you. It's going to be the most popular pie in Thistledown.",
          "Everyone's busy, everyone's tired, everyone needs bread. And a friend.",
          "You always smell faintly of soil. It's nice. Earthy. Like proper bread." },
    },
    events = {
        [2] = { "Hazel tears a warm roll in half and hands you the bigger piece.", "\"Payment for taste-testing. You're officially my taster now.\"" },
        [5] = { "Hazel scribbles a recipe card and tucks it in your pocket.", "\"My grandmother's berry tart. You'll need strawberries. Lots of strawberries.\"" },
        [8] = { "Hazel's stall has a new pie on it with a little flag: your name.", "\"Told you. Sold out in an hour.\"" },
    },
    letters = {
        [5] = { subject = "Grow me some strawberries", body = "For the tart. I will be expecting results. - Hazel", item = 23, amount = 10 },
        [8] = { subject = "Your pie's takings", body = "Your pie sold out again. Half the takings are yours, that's only fair. - Hazel", item = COIN, amount = 800 },
    },
}

local IDS = { 1, 2, 3, 4, 5 }
local TASTE_WORD = { loved = "loves", liked = "likes", neutral = "is fine with", disliked = "dislikes", hated = "hates" }
local REACT = {
    loved = { "Oh! This is my favourite! How did you know?", "For me? You shouldn't have. No, really, I love it!" },
    liked = { "That's lovely, thank you!", "How thoughtful. Thank you." },
    neutral = { "Thank you, that's kind.", "Oh, thanks." },
    disliked = { "Ah... thank you, I suppose.", "Hm. Not really my thing." },
    hated = { "...What is this? Please don't.", "I'd rather you hadn't." },
}

local function seen_key(char_id, npc_id) return "vill:seen:" .. char_id .. ":" .. npc_id end
local function known_key(char_id, npc_id) return "vill:known:" .. char_id .. ":" .. npc_id end

local function known_tastes(world, char_id, npc_id)
    local out = {}
    local text = world.get_world_text(known_key(char_id, npc_id)) or ""
    for id, taste in string.gmatch(text, "(%d+)=(%a+)") do out[tonumber(id)] = taste end
    return out
end

local function remember_taste(world, char_id, npc_id, item_id, taste)
    local known = known_tastes(world, char_id, npc_id)
    if known[item_id] == taste then return end
    known[item_id] = taste
    local parts = {}
    for id, t in pairs(known) do parts[#parts + 1] = id .. "=" .. t end
    table.sort(parts)
    world.set_world_text(known_key(char_id, npc_id), table.concat(parts, ","))
end

local function tier(hearts) if hearts >= 6 then return 3 elseif hearts >= 3 then return 2 else return 1 end end

local function pick(list, world, salt)
    local day = (world.clock and world.clock.day) or 0
    return list[(day + salt) % #list + 1]
end

local function window_name(npc_id) return "villager_" .. npc_id end

-- The bag's giftable items, one row each (with the taste once you have seen it).
local function gift_rows(world, char_id, npc_id)
    local rows, seen = {}, {}
    local known = known_tastes(world, char_id, npc_id)
    for _, s in ipairs(world.bag(char_id)) do
        if not seen[s.item_id] and not NOT_GIFTS[s.item_id] then
            local item = world.get_item(s.item_id)
            if item ~= nil and GIFTABLE[item.type] then
                seen[s.item_id] = true
                local note = known[s.item_id] and ("(" .. known[s.item_id] .. ")") or ""
                rows[#rows + 1] = { label = "Give " .. item.name, value = note, action = "gift:" .. s.item_id }
            end
        end
    end
    return rows
end

local function hearts_text(f)
    local left = f.points_per_heart - (f.points % f.points_per_heart)
    local text = "Friendship: " .. f.hearts .. " of " .. f.max_hearts .. " hearts"
    if f.hearts < f.max_hearts then text = text .. " (" .. left .. " to the next)" end
    return text
end

-- The friendship table as it will be once a gift of [points] is counted (effects apply after the script returns).
local function after_gift(f, points)
    local cap = f.points_per_heart * f.max_hearts
    local pts = math.max(0, math.min(cap, f.points + points))
    return { points = pts, hearts = math.min(f.max_hearts, math.floor(pts / f.points_per_heart)),
             max_hearts = f.max_hearts, points_per_heart = f.points_per_heart }
end

local function open_villager(player, npc_id, world, said)
    local v = V[npc_id]
    local f = world.friendship(player.id, npc_id)
    if v == nil or f == nil then return end
    local lines = { said or pick(v.lines[tier(f.hearts)], world, npc_id) , "", hearts_text(f) }
    if npc_id == 2 and world.clock then
        local in_season = {
            Spring = "Parsnip, Potato, Cauliflower, Strawberry",
            Summer = "Tomato, Blueberry, Melon, Corn",
            Fall = "Corn, Pumpkin, Cranberry, Yam, Eggplant",
            Winter = "No crops grow in Winter - try fishing, foraging, or ranching!",
        }
        lines[#lines + 1] = "In season (" .. world.clock.season .. "): " .. (in_season[world.clock.season] or "")
    end
    if f.birthday_today then lines[#lines + 1] = "It's " .. v.name .. "'s birthday today! A gift means a great deal." end
    local rows = {}
    if f.can_gift then
        rows = gift_rows(world, player.id, npc_id)
        if #rows == 0 then lines[#lines + 1] = "You carry nothing to give. Crops, forage, fish and timber make good gifts." end
    else
        lines[#lines + 1] = f.gift_refusal or "No more gifts today."
    end
    local buttons = {}
    if v.shop then buttons[#buttons + 1] = { id = "shop", label = "Browse the shop" } end
    if npc_id == 3 and shared and shared.open_bram_housing then
        buttons[#buttons + 1] = { id = "housing", label = "House & Upgrades" }
    end
    buttons[#buttons + 1] = { id = "close", label = "Goodbye" }
    world.open_window(player.id, {
        name = window_name(npc_id), title = v.name .. ", " .. v.title, lines = lines, rows = rows, buttons = buttons, hook = "villager",
    })
end

-- A heart event not yet seen, shown instead of the usual window; 5 and 8 hearts also send a letter.
local function heart_event(player, npc_id, world, hearts)
    local v = V[npc_id]
    local seen = tonumber(world.get_world_text(seen_key(player.id, npc_id)) or "0") or 0
    -- The lowest event reached but not yet seen, so none is skipped.
    local due = nil
    for _, level in ipairs({ 8, 5, 2 }) do
        if hearts >= level and level > seen then due = level end
    end
    if due == nil then return false end
    local ev = v.events[due]
    world.set_world_text(seen_key(player.id, npc_id), tostring(due))
    local lines = { ev[1], "", ev[2] }
    local letter = v.letters[due]
    if letter then
        world.send_mail(player.id, v.name, letter.subject, letter.body, letter.item, letter.amount)
        lines[#lines + 1] = ""
        lines[#lines + 1] = "(" .. v.name .. " will send you a letter.)"
    end
    world.open_window(player.id, {
        name = window_name(npc_id), title = v.name .. " - " .. due .. " hearts", lines = lines, hook = "villager",
        buttons = { { id = "talk", label = "Talk" }, { id = "close", label = "Close" } },
    })
    return true
end

register.npc_talk{ npcs = IDS, talk = function(player, npc, world)
    local f = world.friendship(player.id, npc.npc_id)
    if f == nil then return end
    if heart_event(player, npc.npc_id, world, f.hearts) then return end
    local line = pick(V[npc.npc_id].lines[tier(f.hearts)], world, npc.npc_id)
    world.npc_say(npc.map_id, npc.instance_id, line)
    open_villager(player, npc.npc_id, world, line)
end }

local function say(world, npc_id, text)
    local where = world.npc_schedule(npc_id)
    if where and where.instance_id then world.npc_say(where.map_id, where.instance_id, text) end
end

register.event_command("villager", function(player, event_id, params, world)
    local npc_id = tonumber(string.match(params.window or "", "^villager_(%d+)$"))
    local v = npc_id and V[npc_id]
    if v == nil then return end
    local button = params.button or ""
    if button == "close" then
        world.close_window(player.id, window_name(npc_id))
    elseif button == "talk" then
        open_villager(player, npc_id, world)
    elseif button == "shop" and v.shop then
        world.close_window(player.id, window_name(npc_id))
        world.open_shop(player.id, v.shop)
    elseif button == "housing" and npc_id == 3 and shared and shared.open_bram_housing then
        world.close_window(player.id, window_name(npc_id))
        shared.open_bram_housing(player, world)
    else
        local item_id = tonumber(string.match(button, "^gift:(%d+)$"))
        if item_id == nil then return end
        local before = world.friendship(player.id, npc_id)
        local p = world.gift_preview(player.id, npc_id, item_id)
        if p == nil or not p.allowed then
            world.send_message(player.id, (p and p.reason) or "That can't be given.", "#F87171")
            world.close_window(player.id, window_name(npc_id))
            return
        end
        world.give_gift(player.id, npc_id, item_id)
        remember_taste(world, player.id, npc_id, item_id, p.taste)
        local reaction = pick(REACT[p.taste], world, item_id)
        if p.birthday then reaction = "For my birthday? " .. reaction end
        say(world, npc_id, reaction)
        local item = world.get_item(item_id)
        local sign = p.points >= 0 and "+" or ""
        world.open_window(player.id, {
            name = window_name(npc_id), title = v.name .. ", " .. v.title, hook = "villager",
            lines = { "\"" .. reaction .. "\"", "", v.name .. " " .. TASTE_WORD[p.taste] .. " " .. item.name .. ". (" .. sign .. p.points .. " friendship)",
                      hearts_text(after_gift(before, p.points)) },
            buttons = { { id = "close", label = "Goodbye" } },
        })
    end
end)

-- /villagers: where everyone is and how well you know them.
register.command("villagers", "Where Thistledown's villagers are, and your friendship with each", 0, function(player, args, world)
    for _, id in ipairs(IDS) do
        local v = V[id]
        local f = world.friendship(player.id, id)
        local where = world.npc_schedule(id)
        local place = "somewhere in the valley"
        if where and where.map_id then
            local m = world.get_map(where.map_id)
            if m then place = m.name end
        end
        local hearts = f and (f.hearts .. "/" .. f.max_hearts .. " hearts") or ""
        local talked = (f and f.talked_today) and ", talked today" or ""
        world.send_message(player.id, v.name .. ", " .. v.title .. ": " .. place .. " - " .. hearts .. talked, "#F9A8D4")
    end
    return true
end)

local BDAYS = {
    [1] = "Winter 3",
    [2] = "Spring 12",
    [3] = "Summer 20",
    [4] = "Fall 8",
    [5] = "Spring 25",
}

shared = shared or {}
function shared.open_villagers_summary(player, world)
    local rows = {}
    for _, npc_id in ipairs(IDS) do
        local v = V[npc_id]
        local f = world.friendship(player.id, npc_id)
        local where = world.npc_schedule(npc_id)
        local place = "somewhere in the valley"
        if where and where.map_id then
            local m = world.get_map(where.map_id)
            if m then place = m.name end
        end
        local known = known_tastes(world, player.id, npc_id)
        local favs = {}
        for iid, taste in pairs(known) do
            if taste == "loved" or taste == "liked" then
                local it = world.get_item(iid)
                if it then favs[#favs + 1] = it.name .. (taste == "loved" and "!" or "") end
            end
        end
        table.sort(favs)
        local talked = (f and f.talked_today) and "✓" or "○"
        local fav_str = #favs > 0 and ("  |  Likes: " .. table.concat(favs, ", ")) or ""
        rows[#rows + 1] = {
            label = v.name .. " (" .. (BDAYS[npc_id] or "") .. ") " .. talked,
            value = (f and (f.hearts .. "/" .. f.max_hearts .. "h") or "?") .. " · " .. place .. fav_str,
        }
    end
    world.open_window(player.id, {
        name = "villagers_summary", title = "Thistledown Villagers", lines = { "Visit daily to talk (+20) or gift (1/day, 2/week). ✓ = talked today." },
        rows = rows, hook = "villagers_summary", buttons = { { id = "close", label = "Close" } },
    })
end

register.event_command("villagers_summary", function(player, event_id, params, world)
    world.close_window(player.id, "villagers_summary")
end)
