-- Forge, Records, Mascot, News, Wiki, Desktop Hub, and Assist
local OS_APPS = shared.OS_APPS

local THEMES, SHAPES, ITEM_NAMES, LIFE, PLAZA_MAP = shared.THEMES, shared.SHAPES, shared.ITEM_NAMES, shared.LIFE, shared.PLAZA_MAP
local GOLD_ITEM = shared.GOLD_ITEM

-- Nullgate Records (/records) and Plaza Mascot (/mascot, /ride)
do
    local MASCOT_FORMS = {
        [1] = { name = "Ember Hound",  perk = "+25% HP/MP & +150g Treasure Sniff" },
        [2] = { name = "Void Strider", perk = "-20 Static & +25 Link Gauge" },
        [3] = { name = "Data Stag",    perk = "Full HP/MP Restore & +1 Patch Vial" },
        [4] = { name = "Chrome Steed", perk = "+50% HP/MP, -10 Static & +15 Link" },
    }
    local function mascot_stage(xp, form)
        if xp >= 10 then
            local f = MASCOT_FORMS[form or 4] or MASCOT_FORMS[4]
            return 3, f.name, f.perk
        elseif xp >= 4 then
            return 2, "Circuit Hound", "+30% HP/MP & -5 Static"
        else
            return 1, "Data Chick", "Unlocks Field Stride (/ride) at Stage 2 (4 XP)"
        end
    end

    local function show_records(player, world)
        local vars = player.variables or {}
        local stg, stgName = mascot_stage(vars.mascot_xp or 0, vars.mascot_form)
        world.open_window(player.id, {
            name = "records", hook = "records_window", title = "Nullgate Records",
            lines = { "Player Telemetry & Achievements for " .. player.name },
            rows = {
                { label = "Gate Runs", value = tostring(vars.gate_runs or 0) },
                { label = "Areas Cleared", value = tostring(vars.areas_cleared or 0) },
                { label = "S-Rank Clears", value = tostring(vars.s_ranks or 0) },
                { label = "Corrupted Rewritten", value = tostring(vars.rewrites or 0) },
                { label = "Virus Cores Held", value = tostring(world.item_count(player.id, 6)) },
                { label = "Member Addresses", value = tostring(vars.members or 0) .. " / 8" },
                { label = "Story Thread", value = "Act " .. tostring(vars.story or 0) },
                { label = "Plaza Mascot", value = "Stage " .. stg .. " (" .. stgName .. ")" },
            },
            buttons = { { id = "desktop", label = "Desktop" }, { id = "close", label = "Close" } }
        })
    end
    OS_APPS.records = show_records

    register.event_command("records_window", function(player, event_id, params, world)
        if params.button == "close" then
            world.close_window(player.id, "records")
        elseif params.button == "desktop" and OS_APPS.desktop then
            OS_APPS.desktop(player, world)
        end
    end)
    register.command("records", "Opens your Nullgate Records", 0, function(player, args, world)
        show_records(player, world)
        return true
    end)

    local function do_mascot_stride(player, world)
        local vars = player.variables or {}
        local xp = vars.mascot_xp or 0
        local form = vars.mascot_form or 4
        local stg, stgName = mascot_stage(xp, form)
        if stg < 2 then
            world.send_message(player.id, "[Mascot] Raise your Plaza Mascot to Stage 2 (4 Bond XP) to unlock Field Stride (/ride).", "#FBBF24")
            return false
        end
        if shared.is_town(player.map_id) then
            world.send_message(player.id, "[Mascot] " .. stgName .. " is ready! Use /ride inside any Gate Field or Dungeon once per run.", "#67E8F9")
            return false
        end
        local runs = vars.gate_runs or 0
        if (vars.mascot_stride_run or -1) == runs then
            world.send_message(player.id, "[Mascot] " .. stgName .. " already used its Field Stride on this Gate run.", "#94A3B8")
            return false
        end
        world.set_variable(player.id, "mascot_stride_run", runs)
        world.skill_effect(player.map_id, "PULSE_RING", player.x, player.y, player.x, player.y, 44, 14)
        world.animation(player.map_id, player.x, player.y, 15)
        world.floating_text(player.map_id, player.x, player.y - 1, "MASCOT STRIDE: " .. string.upper(stgName) .. "!", "info", "#FDE047")
        local hp = player.vitals and player.vitals[LIFE]
        local max_hp = (hp and hp.max) or 100
        if stg == 2 then
            world.heal_player(player.id, math.max(20, math.floor(max_hp * 0.30)), LIFE)
            world.heal_player(player.id, 30, "mp")
            local ns = math.max(0, shared.static_of(vars) - 5)
            world.set_variable(player.id, "static", ns)
            world.send_message(player.id, "[Field Stride] Circuit Hound surges beside you! (+30% HP/MP, -5 Static)", "#86EFAC")
        elseif form == 1 then
            world.heal_player(player.id, math.max(20, math.floor(max_hp * 0.25)), LIFE)
            world.heal_player(player.id, 25, "mp")
            world.give_item(player.id, GOLD_ITEM, 150)
            world.send_message(player.id, "[Field Stride] Ember Hound sniffs out a stash! (+25% HP/MP & +150 Gold)", "#F97316")
        elseif form == 2 then
            local ns = math.max(0, shared.static_of(vars) - 20)
            world.set_variable(player.id, "static", ns)
            local nl = math.min(100, (vars.link or 0) + 25)
            world.set_variable(player.id, "link", nl)
            world.send_message(player.id, "[Field Stride] Void Strider absorbs interference! (-20 Static & +25 Link)", "#A855F7")
        elseif form == 3 then
            world.heal_player(player.id, 9999, LIFE)
            world.heal_player(player.id, 9999, "mp")
            world.give_item(player.id, 10, 1)
            world.send_message(player.id, "[Field Stride] Data Stag blesses the sector! (Full HP/MP & +1 Patch Vial)", "#38BDF8")
        else
            world.heal_player(player.id, math.max(25, math.floor(max_hp * 0.50)), LIFE)
            world.heal_player(player.id, 50, "mp")
            local ns = math.max(0, shared.static_of(vars) - 10)
            world.set_variable(player.id, "static", ns)
            local nl = math.min(100, (vars.link or 0) + 15)
            world.set_variable(player.id, "link", nl)
            world.send_message(player.id, "[Field Stride] Chrome Steed charges ahead! (+50% HP/MP, -10 Static, +15 Link)", "#FDE047")
        end
        return true
    end

    local function show_mascot(player, world, xp_override, form_override)
        local vars = player.variables or {}
        local xp = xp_override or (vars.mascot_xp or 0)
        local form = form_override or (vars.mascot_form or 4)
        local stg, stgName, stgPerk = mascot_stage(xp, form)
        world.open_window(player.id, {
            name = "mascot", hook = "mascot_window", title = "Plaza Mascot",
            lines = {
                "Companion: " .. stgName .. " (Stage " .. stg .. "/3, Bond XP: " .. xp .. ")",
                "Field Stride (/ride): " .. stgPerk,
                "Stage 3 (10 XP) evolves by diet: Ember Shard -> Ember Hound | Hollow Shard -> Void Strider | Signal Treat -> Data Stag | Clean Frag -> Chrome Steed."
            },
            rows = {
                { label = "Signal Treats (+4 XP -> Data Stag)", value = tostring(world.item_count(player.id, 80)) },
                { label = "Ember Shards (+3 XP -> Ember Hound)", value = tostring(world.item_count(player.id, 3)) },
                { label = "Hollow Shards (+3 XP -> Void Strider)", value = tostring(world.item_count(player.id, 4)) },
                { label = "Clean Fragments (+2 XP -> Chrome Steed)", value = tostring(world.item_count(player.id, 5)) },
                { label = "Patch Vials (+1 XP)", value = tostring(world.item_count(player.id, 10)) },
            },
            buttons = {
                { id = "feed_treat", label = "Feed Treat", enabled = world.item_count(player.id, 80) >= 1 },
                { id = "feed_ember", label = "Feed Ember", enabled = world.item_count(player.id, 3) >= 1 },
                { id = "feed_hollow", label = "Feed Hollow", enabled = world.item_count(player.id, 4) >= 1 },
                { id = "feed_frag", label = "Feed Fragment", enabled = world.item_count(player.id, 5) >= 1 },
                { id = "feed_pot", label = "Feed Vial", enabled = world.item_count(player.id, 10) >= 1 },
                { id = "call_stride", label = "Call Stride (/ride)", enabled = stg >= 2 },
                { id = "pet", label = "Pet Mascot" },
                { id = "desktop", label = "Desktop" },
                { id = "close", label = "Close" },
            }
        })
    end
    OS_APPS.mascot = show_mascot
    register.event_command("mascot_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "mascot")
            return
        elseif b == "desktop" then
            if OS_APPS.desktop then OS_APPS.desktop(player, world) end
            return
        elseif b == "call_stride" then
            world.close_window(player.id, "mascot")
            do_mascot_stride(player, world)
            return
        end
        local vars = player.variables or {}
        local xp = vars.mascot_xp or 0
        local form = vars.mascot_form or 4
        if b == "feed_treat" and world.item_count(player.id, 80) >= 1 then
            world.remove_item(player.id, 80, 1)
            xp = xp + 4
            form = 3
            world.set_variable(player.id, "mascot_xp", xp)
            world.set_variable(player.id, "mascot_form", form)
            world.send_message(player.id, "[Mascot] Devours the Signal Treat! (+4 Bond XP, Data Stag affinity)", "#FDE047")
        elseif b == "feed_ember" and world.item_count(player.id, 3) >= 1 then
            world.remove_item(player.id, 3, 1)
            xp = xp + 3
            form = 1
            world.set_variable(player.id, "mascot_xp", xp)
            world.set_variable(player.id, "mascot_form", form)
            world.send_message(player.id, "[Mascot] Absorbs the Ember Shard! (+3 Bond XP, Ember Hound affinity)", "#F97316")
        elseif b == "feed_hollow" and world.item_count(player.id, 4) >= 1 then
            world.remove_item(player.id, 4, 1)
            xp = xp + 3
            form = 2
            world.set_variable(player.id, "mascot_xp", xp)
            world.set_variable(player.id, "mascot_form", form)
            world.send_message(player.id, "[Mascot] Absorbs the Hollow Shard! (+3 Bond XP, Void Strider affinity)", "#A855F7")
        elseif b == "feed_frag" and world.item_count(player.id, 5) >= 1 then
            world.remove_item(player.id, 5, 1)
            xp = xp + 2
            form = 4
            world.set_variable(player.id, "mascot_xp", xp)
            world.set_variable(player.id, "mascot_form", form)
            world.send_message(player.id, "[Mascot] Happy chirp! (+2 Bond XP, Chrome Steed affinity)", "#67E8F9")
        elseif b == "feed_pot" and world.item_count(player.id, 10) >= 1 then
            world.remove_item(player.id, 10, 1)
            xp = xp + 1
            world.set_variable(player.id, "mascot_xp", xp)
            world.send_message(player.id, "[Mascot] Munches happily! (+1 Bond XP)", "#67E8F9")
        elseif b == "pet" then
            local stg, stgName = mascot_stage(xp, form)
            local runs = vars.gate_runs or 0
            if stg >= 3 and (vars.mascot_gift_run or -1) ~= runs then
                world.set_variable(player.id, "mascot_gift_run", runs)
                world.give_item(player.id, 10, 1)
                world.send_message(player.id, "[Mascot] " .. stgName .. " dug up a Patch Vial for you!", "#FDE047")
            else
                world.send_message(player.id, "[Mascot] " .. stgName .. " nuzzles your hand.", "#86EFAC")
            end
        end
        show_mascot(player, world, xp, form)
    end)

    register.command("mascot", "Opens the Plaza Mascot window", 0, function(player, args, world)
        show_mascot(player, world)
        return true
    end)
    register.command("ride", "Summons your Plaza Mascot's Field Stride in a Gate area", 0, function(player, args, world)
        do_mascot_stride(player, world)
        return true
    end)
end


-- Simulated OS News Feed (/news) & Fragment Wiki (/wiki, /guide, /codex)
do
    local show_wiki

    local function show_news(player, world)
        local vars = player.variables or {}
        local story = vars.story or 0
        local et, es, ed = shared.event_address(world)
        local _, bt, bs = shared.daily_bounty(world)
        local headlines = {
            "CC OPERATIONS BULLETIN: Nullgate Plaza v1.0.4 live. Report unstable sectors to Support.",
            "PLAYER GAZETTE: Today's Featured Event Gate is " .. shared.address_words(et, es, ed) .. " (+25% XP, Rich Caches).",
            "BOUNTY DESK: Signal Watcher Lyre seeks clears in " .. shared.capitalize(THEMES[bt]) .. " " .. shared.capitalize(SHAPES[bs].word) .. " sectors.",
        }
        if story >= 2 then
            headlines[#headlines + 1] = "ADVISORY: Unauthorized 'silent' keyword sectors remain quarantined."
        end
        if story >= 4 then
            headlines[#headlines + 1] = "ALERT: Cyan-tagged anomalies and Rogue Diver intrusions reported in Tier 1+ gates."
        else
            headlines[#headlines + 1] = "TIP: Reply to Lyre (/mailreply lyre_bounty) or HexBolt (/mailreply srank_rumor) for field intel."
        end
        world.open_window(player.id, {
            name = "news", hook = "news_window", title = "Fragment Gazette & CC Operations",
            lines = headlines,
            rows = {
                { label = "Story Progress", value = "Act " .. tostring(story) },
                { label = "Event Gate", value = shared.address_words(et, es, ed) },
                { label = "Daily Bounty", value = shared.capitalize(THEMES[bt]) .. " " .. shared.capitalize(SHAPES[bs].word) },
                { label = "S-Rank Clears", value = tostring(vars.s_ranks or 0) },
            },
            buttons = {
                { id = "open_wiki", label = "Open Wiki" },
                { id = "desktop", label = "Desktop" },
                { id = "close", label = "Close" }
            }
        })
    end
    OS_APPS.news = show_news

    register.event_command("news_open", function(player, event_id, params, world)
        show_news(player, world)
    end)

    register.event_command("news_window", function(player, event_id, params, world)
        if params.button == "open_wiki" then
            world.close_window(player.id, "news")
            show_wiki(player, world, "alchemy")
        elseif params.button == "desktop" and OS_APPS.desktop then
            OS_APPS.desktop(player, world)
        elseif params.button == "close" then
            world.close_window(player.id, "news")
        end
    end)

    register.command("news", "Opens the Fragment Gazette & CC Operations feed", 0, function(player, args, world)
        show_news(player, world)
        return true
    end)

    show_wiki = function(player, world, page)
        page = page or "alchemy"
        local title, lines, rows
        if page == "materials" then
            title = "Fragment Wiki: Materials & Drops"
            lines = {
                "Materials drop from Gate monsters, Portals, Archive Monuments, and Corrupted Rewrites.",
                "Use them at Forgemaster Torin's Forge & Alchemy or Signal Watcher Lyre."
            }
            rows = {
                { label = "Data Scrap (" .. world.item_count(player.id, 2) .. ")", value = "Common drops/Crates. +1/+2 Enhance, T1->T2 Evolve, Socket 1, Craft Sigils/Wires/Radar" },
                { label = "Ember Shard (" .. world.item_count(player.id, 3) .. ")", value = "Tier 1+ drops/Barrels/Monuments. T1->T3 Evolve, Craft Sigils/Wires/Ampoules, Mascot" },
                { label = "Hollow Shard (" .. world.item_count(player.id, 4) .. ")", value = "Tier 1-2 drops/Barrels/Monuments. +3 Enhance, T2->T4 Evolve, Craft Radar/Ampoules/Revive" },
                { label = "Sentinel Seal (" .. world.item_count(player.id, 7) .. ")", value = "100% Guardian drop. T4->T5 Evolve, Revive Shard crafting, Q14" },
                { label = "Clean Fragment (" .. world.item_count(player.id, 5) .. ")", value = "Rewrite [G] Corrupted foes & Guardians. +4 Enhance, Sockets, Quality, Gifts" },
                { label = "Virus Core (" .. world.item_count(player.id, 6) .. ")", value = "High-Static / Tier 2 / Story Rewrites. +5 Enhance, Relic Quality, T4->T5 Evolve" },
                { label = "Rogue Tag (" .. world.item_count(player.id, 79) .. ")", value = "Defeat Rogue Divers in Tier 1+ Portals. Trade to Lyre (/bounty) for Mods" },
                { label = "Signal Treat (" .. world.item_count(player.id, 80) .. ")", value = "Catch Stray Signals in Gates. Feed Plaza Mascot (/mascot) for +4 Bond XP" },
            }
        elseif page == "mods" then
            title = "Fragment Wiki: Customization Mods"
            lines = {
                "Open up to 2 sockets on Weapon, Armor, or Accessory at Torin, then install Mods.",
                "Sources: Gate Caches, Relic Broker Vex, Lyre Bounties & Rogue Tag turn-ins, S-Rank Clears."
            }
            rows = {
                { label = "Keen / Ruin Circuit", value = "+4% Crit Chance / +5 Attack Power" },
                { label = "Plated / Bastion Circuit", value = "+5 Defense / +35 Max HP" },
                { label = "Stride / Cipher Module", value = "+3 AGI / +3 INT" },
                { label = "Archive / Apex Module", value = "+35 Max MP / +2 All Stats" },
                { label = "Valkyrie Circuit (T2)", value = "+6 Attack & +4% Crit (Ashen/Drowned/Gilded)" },
                { label = "Aether Core (T2)", value = "+5 INT & +45 Max MP (Static/Frozen/Silent)" },
                { label = "Titan Circuit (T2)", value = "+7 Defense & +50 Max HP (Hollow/Verdant)" },
                { label = "Catalyst Node (T2)", value = "+4 All Stats & +4% Crit (Lyre / S-Rank / Craft)" },
            }
        elseif page == "combat" then
            title = "Fragment Wiki: Combat, Link & Static"
            lines = {
                "Open Links with Launch or Knockdown skills, then follow up with another skill within 2.5s.",
                "Every class has a Lv 1 opener (Duelist: Fang Flurry, Breaker/Invoker/Reaver: RMB/LMB3)."
            }
            rows = {
                { label = "Link Combo", value = "Skill follow-up deals +100% dmg + resource refund; companions strike (TETHER)" },
                { label = "Finisher [X]", value = "100% Link AoE burst shaped by party (Invoker/Breaker/Duelist)" },
                { label = "Phase Shift [V]", value = "100% Link: full HP/MP/STM restore, heal party, -25 Static" },
                { label = "Rewrite [G]", value = "Finish Corrupted foes <=35% HP or Guardians <=45% HP within 4 tiles for Fragments/Cores" },
                { label = "Static (0-100)", value = "Drains in Plaza. 50+: backlash | 60+: +15% Skill DMG, +25% Link, Distortion | 80+: Surge + Enforcer" },
                { label = "Tactics [T]", value = "Cycle /order: Balanced -> Aggressive -> Defensive (Invoker heals <60% HP)" },
            }
        elseif page == "gates" then
            title = "Fragment Wiki: Gates, Bounties & Ranks"
            lines = {
                "Open Gates at Orin using 68 words (24 Themes + 20 Shapes + 24 Dangers). Unlock words in Archive Monuments & Chests.",
                "Featured Event Gate grants +25% XP & Rich Caches even if you don't know the words."
            }
            rows = {
                { label = "Theme (24 words)", value = "Biome drops & Resonance (+15% or +30% Resonant), Savage (+Portal/+XP), Plentiful (+Chests)" },
                { label = "Shape (20 words)", value = "Layout + Treasury (+2 Chests), Stockpile (+5 Breakables), Swarm (+2 Portals), Sanctuary" },
                { label = "Danger (24 words)", value = "Normal (Lv1+), Hard (Lv3+), Nightmare (Lv6+) + 12 Traits (Rich, Gilded, Overcharged, etc.)" },
                { label = "Clear Ranks (S/A/B/C)", value = "Defeat Guardian & open Archive Monument; return via Entrance or Return Sigil" },
                { label = "Data Altars", value = "In-dungeon terminals: Restore Party (40g), Purge Static (40g), or Overclock" },
                { label = "Guardians & Expanse", value = "Sentinel: Breaker | Burrowmother: Reaver | Drake: Invoker | Mourner: Duelist. Expanse: 4 Nodes + Altar + Stray!" },
                { label = "Signal Watcher Lyre", value = "East Plaza: daily Theme+Shape /bounty (250g+Mod) & Rogue Tag turn-ins" },
            }
        else
            title = "Fragment Wiki: Forge & Alchemy"
            lines = {
                "Visit Forgemaster Torin in Nullgate Plaza. Failed upgrades NEVER break gear and add +15% pity!",
                "Bag: " .. world.item_count(player.id, 2) .. " Scrap | " .. world.item_count(player.id, 3) .. " Ember | " .. world.item_count(player.id, 4) .. " Hollow | " .. world.item_count(player.id, 5) .. " Clean Frag | " .. world.item_count(player.id, 6) .. " Virus Core"
            }
            rows = {
                { label = "Enhance +1 / +2", value = "2x Data Scrap (100%)  |  4x Data Scrap (100%)" },
                { label = "Enhance +3 / +4 / +5", value = "2x Hollow (80%)  |  2x Clean Frag (60%)  |  1x Virus Core (40%)" },
                { label = "Open Mod Socket 1 / 2", value = "3 Scrap + 1 Clean Frag  |  2 Clean Frag + 1 Virus Core" },
                { label = "Refine -> Magic / Rare", value = "1 Clean Frag (100%)  |  2 Clean Frag (70%, +15% pity/fail)" },
                { label = "Refine -> Ashen Relic", value = "1 Virus Core (40%, +15% pity/fail; 15% socket chance)" },
                { label = "Evolve T1->T2 / T2->T3", value = "6 Scrap + 2 Ember + 100g  |  8 Scrap + 4 Hollow + 1 Frag + 250g" },
                { label = "Evolve T3->T4 / T4->T5", value = "6 Hollow + 3 Frag + 500g  |  4 Frag + 2 Core + 1 Seal + 1000g" },
            }
        end
        world.open_window(player.id, {
            name = "wiki", hook = "wiki_window", title = title,
            lines = lines,
            rows = rows,
            buttons = {
                { id = "p:alchemy", label = "Alchemy", enabled = page ~= "alchemy" },
                { id = "p:materials", label = "Materials", enabled = page ~= "materials" },
                { id = "p:mods", label = "Mods", enabled = page ~= "mods" },
                { id = "p:combat", label = "Combat", enabled = page ~= "combat" },
                { id = "p:gates", label = "Gates", enabled = page ~= "gates" },
                { id = "desktop", label = "Desktop" },
                { id = "close", label = "Close" },
            }
        })
    end
    OS_APPS.wiki = show_wiki

    register.event_command("wiki_open", function(player, event_id, params, world)
        show_wiki(player, world, "alchemy")
    end)

    register.event_command("wiki_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "wiki")
        elseif b == "desktop" and OS_APPS.desktop then
            OS_APPS.desktop(player, world)
        elseif string.sub(b, 1, 2) == "p:" then
            show_wiki(player, world, string.sub(b, 3))
        end
    end)

    local function open_wiki_cmd(player, args, world)
        local arg = string.lower((args and args[1]) or "alchemy")
        local valid = { alchemy = true, materials = true, mods = true, combat = true, gates = true }
        show_wiki(player, world, valid[arg] and arg or "alchemy")
        return true
    end
    register.command("wiki", "Opens the Fragment Wiki & Alchemy Guide (/wiki [alchemy|materials|mods|combat|gates])", 0, open_wiki_cmd)
    register.command("guide", "Opens the Fragment Wiki & Alchemy Guide", 0, open_wiki_cmd)
    register.command("codex", "Opens the Fragment Wiki & Alchemy Guide", 0, open_wiki_cmd)
end


-- Interactive Forgemaster Torin Forge & Alchemy Bench (/forge)
do
    local ENHANCE_COSTS = {
        [0] = { item = 2, need = 2, rate = "100%" },
        [1] = { item = 2, need = 4, rate = "100%" },
        [2] = { item = 4, need = 2, rate = "80%"  },
        [3] = { item = 5, need = 2, rate = "60%"  },
        [4] = { item = 6, need = 1, rate = "40%"  },
    }
    local SOCKET_COSTS = {
        [0] = { { item = 2, need = 3 }, { item = 5, need = 1 } },
        [1] = { { item = 5, need = 2 }, { item = 6, need = 1 } },
    }
    local QUALITY_NEXT = {
        common = { label = "Magic",       item = 5, need = 1, rate = "100%" },
        magic  = { label = "Rare",        item = 5, need = 2, rate = "70%"  },
        rare   = { label = "Ashen Relic", item = 6, need = 1, rate = "40%"  },
    }
    local ALL_MODS = { 20, 21, 22, 23, 24, 25, 26, 27, 75, 76, 77, 78 }

    local UPGRADE_TYPES = {
        { id = "ENHANCE",         label = "Enhance",        short = "Enhance" },
        { id = "UPGRADE_LEVEL",   label = "Evolve Tier",    short = "Evolve" },
        { id = "ADD_SOCKET",      label = "Open Socket",    short = "Socket" },
        { id = "SOCKET_GEM",      label = "Install Mod",    short = "Install Mod" },
        { id = "UPGRADE_QUALITY", label = "Refine Quality", short = "Refine" },
    }
    local EQUIP_ORDER = { "WEAPON", "ARMOR", "ACCESSORY" }

    local function eval_upgrade(player_id, eq, utype)
        if eq == nil then
            return false, "Select an item", { { label = "No Item", value = "Select equipment", action = "m:info" } }
        end
        local plus = tonumber(eq.plus) or 0
        local rarity = string.lower(tostring(eq.rarity or "common"))
        local socks = tonumber(eq.sockets) or 0
        local filled = tonumber(eq.filled_sockets) or 0
        local max_socks = tonumber(eq.max_sockets) or 2
        local mats = {}

        local function check_reqs(reqs, summary)
            local ok = true
            for _, r in ipairs(reqs) do
                local have = world.item_count(player_id, r.item)
                if have < r.need then ok = false end
                mats[#mats + 1] = {
                    label = ITEM_NAMES[r.item] or ("Item #" .. r.item),
                    value = "Have " .. have .. " / Need " .. r.need,
                    action = (have >= r.need) and "m:ok" or "m:short",
                }
            end
            return ok, summary, mats
        end

        if utype == "ENHANCE" then
            local enh = ENHANCE_COSTS[plus]
            if enh == nil then
                return false, "MAX (+5)", { { label = "Status", value = "Already +5 (MAX)", action = "m:info" } }
            end
            return check_reqs({ enh }, "+" .. plus .. " -> +" .. (plus + 1) .. " (" .. enh.rate .. ")")
        elseif utype == "UPGRADE_LEVEL" then
            local next_name = tostring(eq.next_tier_name or "")
            if next_name ~= "" and type(eq.evolve_costs) == "table" then
                local ereqs = {}
                for k, v in pairs(eq.evolve_costs) do
                    local iid, need = tonumber(k), tonumber(v)
                    if iid and need and need > 0 then ereqs[#ereqs + 1] = { item = iid, need = need } end
                end
                table.sort(ereqs, function(a, b) return a.item < b.item end)
                local egold = tonumber(eq.evolve_gold) or 0
                if egold > 0 then ereqs[#ereqs + 1] = { item = GOLD_ITEM, need = egold } end
                if #ereqs > 0 then
                    return check_reqs(ereqs, "-> " .. next_name)
                end
            end
            return false, "Max / N/A", { { label = "Status", value = "Max tier or not evolvable", action = "m:info" } }
        elseif utype == "ADD_SOCKET" then
            if socks >= max_socks then
                return false, "MAX (" .. socks .. "/" .. max_socks .. ")", { { label = "Status", value = "All sockets open", action = "m:info" } }
            end
            local sc = SOCKET_COSTS[socks]
            if sc ~= nil then
                return check_reqs(sc, "Socket " .. (socks + 1) .. "/" .. max_socks)
            end
            return false, "Locked", { { label = "Status", value = "Cannot add socket", action = "m:info" } }
        elseif utype == "SOCKET_GEM" then
            local mods_in_bag = 0
            for _, mid in ipairs(ALL_MODS) do mods_in_bag = mods_in_bag + world.item_count(player_id, mid) end
            local empty_socks = math.max(0, socks - filled)
            if socks == 0 then
                return false, "No Sockets", { { label = "Empty Sockets", value = "0 (Open socket first)", action = "m:short" } }
            elseif empty_socks == 0 then
                return false, "Full (" .. filled .. "/" .. socks .. ")", { { label = "Empty Sockets", value = "All sockets filled", action = "m:info" } }
            end
            local ok = mods_in_bag > 0
            mats[#mats + 1] = { label = "Empty Sockets", value = tostring(empty_socks) .. " available", action = "m:ok" }
            mats[#mats + 1] = { label = "Mods in Bag", value = "Have " .. mods_in_bag .. " / Need 1", action = ok and "m:ok" or "m:short" }
            return ok, "Empty: " .. empty_socks .. (ok and " [READY]" or " [NEED MOD]"), mats
        elseif utype == "UPGRADE_QUALITY" then
            local qn = QUALITY_NEXT[rarity]
            if qn == nil then
                return false, "MAX (Relic)", { { label = "Status", value = "Already Ashen Relic", action = "m:info" } }
            end
            return check_reqs({ qn }, "-> " .. qn.label .. " (" .. qn.rate .. ")")
        end
        return false, "N/A", { { label = "Status", value = "Unknown upgrade", action = "m:info" } }
    end

    local FORGE_SEL = {}

    local function show_forge(player, world, gear_key, utype)
        local eq_all = world.equipped_gear(player.id) or {}
        local ordered_keys = {}
        for _, sk in ipairs(EQUIP_ORDER) do
            if eq_all[sk] ~= nil then ordered_keys[#ordered_keys + 1] = sk end
        end
        local bag_keys = {}
        for k, v in pairs(eq_all) do
            if v.equipped == false then bag_keys[#bag_keys + 1] = { key = k, slot = tonumber(v.bag_slot) or 999 } end
        end
        table.sort(bag_keys, function(a, b) return a.slot < b.slot end)
        for _, bk in ipairs(bag_keys) do ordered_keys[#ordered_keys + 1] = bk.key end

        if gear_key == nil or eq_all[gear_key] == nil then
            gear_key = ordered_keys[1] or "WEAPON"
        end
        utype = utype or "ENHANCE"
        FORGE_SEL[player.id] = { gear = gear_key, utype = utype }

        local sel_eq = eq_all[gear_key]
        local is_equipped = sel_eq ~= nil and (sel_eq.equipped ~= false)
        local rows = {}

        -- Column 1: Held Equipment (equipped first, then bag gear)
        if #ordered_keys == 0 then
            rows[#rows + 1] = { label = "(No Gear)", value = "Loot or buy equipment", action = "g:NONE" }
        else
            for _, k in ipairs(ordered_keys) do
                local item = eq_all[k]
                local plus = tonumber(item.plus) or 0
                local tag = (item.equipped ~= false) and "[EQ] " or "[BAG] "
                local sname = tostring(item.slot_name or k)
                local pre = (k == gear_key) and "> " or ""
                rows[#rows + 1] = {
                    label = pre .. tag .. sname,
                    value = tostring(item.name) .. (plus > 0 and (" +" .. plus) or ""),
                    action = "g:" .. k,
                }
            end
        end

        -- Column 2: Upgrade Types
        local sel_can, sel_summary, sel_mats = false, "", {}
        local sel_short = "Forge"
        for _, ut in ipairs(UPGRADE_TYPES) do
            local ok, sum, mats = eval_upgrade(player.id, sel_eq, ut.id)
            local pre = (ut.id == utype) and "> " or ""
            rows[#rows + 1] = {
                label = pre .. ut.label,
                value = sum,
                action = "t:" .. ut.id,
            }
            if ut.id == utype then
                sel_can, sel_summary, sel_mats = ok, sum, mats
                sel_short = ut.short
            end
        end

        -- Column 3: Required vs Available Materials
        for _, m in ipairs(sel_mats) do
            rows[#rows + 1] = m
        end
        if sel_eq ~= nil and not is_equipped then
            rows[#rows + 1] = { label = "Bag Item", value = sel_can and "Tap to Equip & Forge in 1 click" or "Tap Equip Item to wear it", action = "m:info" }
        end

        local item_line = "No equipment held"
        if sel_eq ~= nil then
            local plus = tonumber(sel_eq.plus) or 0
            local rarity = string.lower(tostring(sel_eq.rarity or "common"))
            local socks = tonumber(sel_eq.sockets) or 0
            local filled = tonumber(sel_eq.filled_sockets) or 0
            local max_socks = tonumber(sel_eq.max_sockets) or 2
            item_line = (is_equipped and "[Equipped] " or "[In Bag] ") .. tostring(sel_eq.name)
                .. (plus > 0 and (" +" .. plus) or "")
                .. " [" .. shared.capitalize(rarity) .. " | " .. filled .. "/" .. socks .. " mods, max " .. max_socks .. "]"
        end

        local primary_btn
        if sel_eq ~= nil and not is_equipped and not sel_can then
            primary_btn = { id = "equip:" .. gear_key, label = "Equip Item", enabled = true }
        elseif sel_eq ~= nil and not is_equipped and sel_can then
            primary_btn = { id = "do:" .. utype .. ":" .. gear_key, label = "Equip & " .. sel_short, enabled = true }
        else
            primary_btn = { id = "do:" .. utype .. ":" .. gear_key, label = "Forge " .. sel_short, enabled = sel_can and is_equipped }
        end

        world.open_window(player.id, {
            name = "forge", hook = "forge_window", title = "Forgemaster Torin - Forge & Alchemy Bench",
            lines = { item_line, sel_short .. ": " .. sel_summary, gear_key, utype },
            rows = rows,
            buttons = {
                primary_btn,
                { id = "open_crafting", label = "Craft" },
                { id = "open_shop", label = "Forge Shop" },
                { id = "open_wiki", label = "Wiki" },
            }
        })
    end

    local PENDING_FORGE_REFRESH = {}
    register.event_command("forge_open", function(player, event_id, params, world)
        show_forge(player, world, nil, "ENHANCE")
    end)

    register.event_command("forge_window", function(player, event_id, params, world)
        local b = params.button or ""
        local prev = FORGE_SEL[player.id] or {}
        local cur_gear = prev.gear or params.gear_key
        local cur_type = prev.utype or params.utype
        if b == "close" then
            FORGE_SEL[player.id] = nil
            world.close_window(player.id, "forge")
            return
        elseif b == "open_crafting" then
            FORGE_SEL[player.id] = nil
            world.close_window(player.id, "forge")
            world.run_command(player.id, { _type = "open_crafting", stationType = "ANYWHERE" })
            return
        elseif b == "open_shop" then
            FORGE_SEL[player.id] = nil
            world.close_window(player.id, "forge")
            world.open_shop(player.id, 2)
            return
        elseif b == "open_wiki" then
            FORGE_SEL[player.id] = nil
            world.close_window(player.id, "forge")
            if OS_APPS.wiki then OS_APPS.wiki(player, world, "alchemy") end
            return
        elseif string.sub(b, 1, 2) == "g:" then
            show_forge(player, world, string.sub(b, 3), cur_type)
            return
        elseif string.sub(b, 1, 2) == "t:" then
            show_forge(player, world, cur_gear, string.sub(b, 3))
            return
        elseif string.sub(b, 1, 6) == "equip:" then
            local slot = string.sub(b, 7)
            local eq_all = world.equipped_gear(player.id) or {}
            local next_slot = (eq_all[slot] and eq_all[slot].slot_name) or slot
            world.upgrade_gear(player.id, "EQUIP", slot)
            PENDING_FORGE_REFRESH[player.id] = { slot = next_slot, utype = cur_type }
            return
        elseif string.sub(b, 1, 3) == "do:" then
            local kind, slot = string.match(string.sub(b, 4), "^([^:]+):(.+)$")
            if kind ~= nil and slot ~= nil then
                local next_slot = slot
                if string.sub(slot, 1, 4) == "BAG_" then
                    local eq_all = world.equipped_gear(player.id) or {}
                    if eq_all[slot] and eq_all[slot].slot_name then
                        next_slot = eq_all[slot].slot_name
                    end
                end
                world.upgrade_gear(player.id, kind, slot)
                PENDING_FORGE_REFRESH[player.id] = { slot = next_slot, utype = kind }
            end
        end
    end)

    register.tick{ every = 4, run = function(world)
        if next(PENDING_FORGE_REFRESH) == nil then return end
        local pending = PENDING_FORGE_REFRESH
        PENDING_FORGE_REFRESH = {}
        for pid, st in pairs(pending) do
            local p = world.get_player(pid)
            if p ~= nil and st ~= nil then
                show_forge(p, world, st.slot, st.utype or "ENHANCE")
            end
        end
    end }

    register.command("forge", "Opens Forgemaster Torin's Forge & Alchemy Bench", 0, function(player, args, world)
        show_forge(player, world, nil, "ENHANCE")
        return true
    end)
end


-- 4-Stage Infection Tiers, Static Interference Tick, Area Clear Card Handler, and Alt-OS Desktop Hub
do
    OS_APPS.infection_stage = function(s)
        s = s or 0
        if s >= 95 then
            return 3, "Critical", "#F43F5E", "Rewrite locks at 100! Purge at a Data Altar, Phase Shift [V], or Plaza."
        elseif s >= 75 then
            return 2, "Overloaded", "#F97316", "Overcharged (+15% Skill DMG, +25% Link, Distortion) + Static Interference + High-Static Surge (+Core)."
        elseif s >= 60 then
            return 1, "Overcharged", "#22D3EE", "Rewrite backlash + Overcharge (+15% Skill DMG, +25% Link, Data Distortion)."
        elseif s >= 50 then
            return 1, "Flicker", "#FBBF24", "Rewrite backlash active. (Push to 60+ for +15% Skill DMG & +25% Link.)"
        else
            return 0, "Stable", "#4ADE80", "No backlash."
        end
    end

    -- Periodic non-lethal Static Interference pulse when Static >= 75 in a Gate area,
    -- plus throttled low-HP companion speech alerts.
    local LOWHP_SAY_CD = {}
    register.tick{ every = 300, run = function(world)
        for k, t in pairs(LOWHP_SAY_CD) do
            if (world.tick - t) >= 400 then LOWHP_SAY_CD[k] = nil end
        end
        for _, p in ipairs(world.players()) do
            if not shared.is_town(p.map_id) then
                local s = shared.static_of(p.variables)
                if s >= 75 then
                    local hp = p.vitals and p.vitals[LIFE]
                    if ((p.variables or {}).a11y_gentle_hazards or 0) == 0 and hp and hp.cur > 10 and hp.max > 0 then
                        local dmg = math.min(hp.cur - 1, math.max(1, math.floor(hp.max * 0.03)))
                        if dmg > 0 then world.damage_player(p.id, dmg, LIFE) end
                    end
                    world.animation(p.map_id, p.x, p.y, 18)
                    world.skill_effect(p.map_id, "SHOCK", p.x, p.y, p.x, p.y, 32, 8)
                    world.floating_text(p.map_id, p.x, p.y - 1, "STATIC INTERFERENCE", "info", s >= 95 and "#F43F5E" or "#F97316")
                end
                for _, m in ipairs(shared.party_here(world, p)) do
                    local chp = m.npc.vitals and m.npc.vitals[LIFE]
                    if chp and chp.max > 0 and chp.cur > 0 and (chp.cur * 100 / chp.max) < 35 then
                        local lt = LOWHP_SAY_CD[m.npc.instance_id]
                        if lt == nil or (world.tick - lt) >= 400 then
                            LOWHP_SAY_CD[m.npc.instance_id] = world.tick
                            world.npc_say(p.map_id, m.npc.instance_id, "Taking heavy hits - need a hand!", "#FBBF24")
                        end
                    end
                end
            end
        end
    end }

    register.event_command("area_clear_window", function(player, event_id, params, world)
        local b = params.button or ""
        world.close_window(player.id, "area_clear")
        if b == "gate_out" then
            if shared.is_town(player.map_id) then return end
            local home, hx, hy, tname = shared.home_town_info(player)
            world.animation(player.map_id, player.x, player.y, 18)
            world.floating_text(player.map_id, player.x, player.y - 1, "GATE OUT!", "info", "#67E8F9")
            world.send_message(player.id, "[Gate Out] Returned to " .. tname .. ".", "#67E8F9")
            world.warp_player(player.id, home, hx, hy)
        end
    end)

    local function show_desktop(player, world)
        local vars = player.variables or {}
        local story = vars.story or 0
        local et, es, ed = shared.event_address(world)
        local bday = shared.daily_bounty(world)
        local bounty_done = (vars.bounty_day or -1) == bday
        local s = shared.static_of(vars)
        local stg, stg_name = OS_APPS.infection_stage(s)
        local known = 0
        local total_words = shared.all_words()
        for _, w in ipairs(total_words) do
            if shared.knows(vars, w) then known = known + 1 end
        end
        local mascot_xp = vars.mascot_xp or 0
        local m_stg = mascot_xp >= 10 and 3 or (mascot_xp >= 4 and 2 or 1)

        world.open_window(player.id, {
            name = "desktop", hook = "desktop_window", title = "Alt-OS // Terminal Desktop",
            lines = {
                "Handle: " .. player.name .. " (Lv " .. (player.level or 1) .. ")  |  Story: Act " .. story .. "  |  Static: " .. s .. "/100 [" .. stg_name .. "]",
                "Event Gate: " .. shared.address_words(et, es, ed) .. "  |  Words Decoded: " .. known .. "/" .. #total_words,
            },
            rows = {
                { label = "The Board (BBS)", value = "Player forum, rumors & keyword leaks", action = "app:board" },
                { label = "Fragment Gazette (News)", value = "Act " .. story .. " dispatches & Event Gate", action = "app:news" },
                { label = "Nullgate Records", value = tostring(vars.areas_cleared or 0) .. " clears, " .. tostring(vars.s_ranks or 0) .. " S-Ranks", action = "app:records" },
                { label = "Fragment Wiki (Codex)", value = "Alchemy, Materials, Mods, Combat, Gates", action = "app:wiki" },
                { label = "Party & Member Roster", value = tostring(vars.members or 0) .. "/8 addresses, Tactics", action = "app:party" },
                { label = "Party Directives", value = "Companion priority rules & Directive Chips", action = "app:directives" },
                { label = "Companion Gear Gifting", value = "Gift spare weapons/armor to boost ATK/HP", action = "app:comp_gear" },
                { label = "Field Crafting (Recipes)", value = "Craft gear, sigils, wires & consumables", action = "app:crafting" },
                { label = "Restock Dungeon Kit", value = "1-tap top up of Vials, Wires, Radar, Sigil & Revive", action = "app:restock" },
                { label = "Trade Board", value = "Daily Plaza resident material swaps", action = "app:trades" },
                { label = "Plaza Mascot", value = "Stage " .. m_stg .. "/3 (Bond XP: " .. mascot_xp .. ")", action = "app:mascot" },
                { label = "Gate Bounties (Lyre)", value = "Daily Bounty: " .. (bounty_done and "Claimed" or "Active"), action = "app:bounty" },
                { label = "Accessibility & Assist", value = tostring(((vars.a11y_link_window or 0) + (vars.a11y_auto_rewrite or 0) + (vars.a11y_gentle_hazards or 0) + (vars.a11y_verbose_cues or 0))) .. "/4 gameplay assists active", action = "app:assist" },
            },
            buttons = {
                { id = "app:board", label = "Board" },
                { id = "app:news", label = "News" },
                { id = "app:wiki", label = "Wiki" },
                { id = "app:records", label = "Records" },
                { id = "close", label = "Close" },
            },
        })
    end
    OS_APPS.desktop = show_desktop

    register.event_command("desktop_open", function(player, event_id, params, world)
        show_desktop(player, world)
    end)

    register.event_command("desktop_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "desktop")
            return
        end
        local key = string.match(b, "^app:(.+)$")
        if key and OS_APPS[key] then
            world.close_window(player.id, "desktop")
            OS_APPS[key](player, world)
        end
    end)

    local function cmd_desktop(player, args, world)
        show_desktop(player, world)
        return true
    end
    register.command("desktop", "Opens the Alt-OS Terminal Desktop", 0, cmd_desktop)
    register.command("os", "Opens the Alt-OS Terminal Desktop", 0, cmd_desktop)

    OS_APPS.crafting = function(p, w)
        w.run_command(p.id, { _type = "open_crafting", stationType = "ANYWHERE" })
    end
    register.command("craft", "Opens Field Crafting recipes", 0, function(player, args, world)
        world.run_command(player.id, { _type = "open_crafting", stationType = "ANYWHERE" })
        return true
    end)

    local RESTOCK_KIT = {
        { item = 10, name = "Patch Vial",   want = 3, price = 45 },
        { item = 81, name = "Bypass Wire",  want = 2, price = 45 },
        { item = 82, name = "Radar Pulse",  want = 1, price = 55 },
        { item = 83, name = "Return Sigil", want = 1, price = 50 },
        { item = 88, name = "Revive Shard", want = 1, price = 120 },
    }
    local function restock_plan(player_id)
        local rows, buy_list, total = {}, {}, 0
        for _, k in ipairs(RESTOCK_KIT) do
            local have = world.item_count(player_id, k.item)
            local need = math.max(0, k.want - have)
            local sub = need * k.price
            total = total + sub
            if need > 0 then buy_list[#buy_list + 1] = { item = k.item, name = k.name, need = need, sub = sub } end
            rows[#rows + 1] = {
                label = k.name .. " (" .. have .. "/" .. k.want .. ")",
                value = need > 0 and ("Need " .. need .. " (" .. sub .. "g)") or "Stocked",
            }
        end
        return rows, buy_list, total
    end
    local function execute_restock(player, world)
        local _, buy_list, total = restock_plan(player.id)
        if total <= 0 then
            world.send_message(player.id, "[Restock] Your dungeon kit is already stocked!", "#86EFAC")
            return false
        end
        local gold = world.item_count(player.id, GOLD_ITEM)
        if gold < total then
            world.send_message(player.id, "[Restock] Need " .. total .. "g to top up your kit (you have " .. gold .. "g).", "#F87171")
            return false
        end
        world.remove_item(player.id, GOLD_ITEM, total)
        local bought = {}
        for _, b in ipairs(buy_list) do
            world.give_item(player.id, b.item, b.need)
            bought[#bought + 1] = b.need .. "x " .. b.name
        end
        world.send_message(player.id, "[Restock] Spent " .. total .. "g: " .. table.concat(bought, ", ") .. ".", "#4ADE80")
        world.floating_text(player.map_id, player.x, player.y - 1, "KIT RESTOCKED!", "info", "#4ADE80")
        return true
    end
    local function show_restock(player, world)
        local gold = world.item_count(player.id, GOLD_ITEM)
        local rows, _, total = restock_plan(player.id)
        local buy_label = total > 0 and ("Buy Missing (" .. total .. "g)") or "Kit Fully Stocked"
        world.open_window(player.id, {
            name = "restock", hook = "restock_window", title = "Dungeon Kit Restock (Lyra)",
            lines = {
                "Gold: " .. gold .. "g  |  Missing Cost: " .. total .. "g",
                "1-tap top up for Patch Vials, Bypass Wires, Radar Pulse, Return Sigil & Revive Shard.",
            },
            rows = rows,
            buttons = {
                { id = "buy", label = buy_label, enabled = (total > 0 and gold >= total) },
                { id = "shop", label = "Lyra's Shop" },
                { id = "close", label = "Close" },
            },
        })
    end
    OS_APPS.restock = show_restock
    register.event_command("restock_window", function(player, event_id, params, world)
        local b = params.button or ""
        world.close_window(player.id, "restock")
        if b == "buy" then
            execute_restock(player, world)
        elseif b == "shop" then
            world.open_shop(player.id, 1)
        end
    end)
    register.command("restock", "1-tap dungeon kit restock (/restock [go])", 0, function(player, args, world)
        if string.lower((args and args[1]) or "") == "go" then
            execute_restock(player, world)
        else
            show_restock(player, world)
        end
        return true
    end)
end


-- Accessibility & Gameplay Assist App (/assist, /a11y)
do
    local A11Y_KEYS = {
        { var = "a11y_link_window",    label = "Extended Link Window",       desc = "Doubles Link combo window (2.5s -> 5.0s)" },
        { var = "a11y_auto_rewrite",   label = "Auto-Rewrite Assist",        desc = "Auto-triggers Rewrite [G] at <=35% HP, Guardians <=45% (Static <95)" },
        { var = "a11y_gentle_hazards", label = "Reduced Trap & Static",      desc = "Halves Data Chest trap dmg/Static & disables 75+ drain" },
        { var = "a11y_verbose_cues",   label = "Verbose Text Cues",          desc = "Adds non-color chat/tag cues for Links, Rewrites & Portals" },
    }
    local A11Y_ALLOWED = {}
    for _, opt in ipairs(A11Y_KEYS) do A11Y_ALLOWED[opt.var] = true end

    local function show_assist(player, world, vars_override)
        local vars = vars_override or player.variables or {}
        local rows = {}
        for _, opt in ipairs(A11Y_KEYS) do
            local on = (vars[opt.var] or 0) == 1
            rows[#rows + 1] = {
                label = (on and "[ON]  " or "[OFF] ") .. opt.label,
                value = opt.desc,
                action = "toggle:" .. opt.var,
            }
        end
        world.open_window(player.id, {
            name = "assist", hook = "assist_window", title = "Accessibility & Assist Options",
            lines = {
                "Tap any Gameplay Assist below to toggle it (saved per character).",
                "Client Visual/Audio Accessibility (Settings [O]): Reduced Motion (disables shake/flash/glitch), High Contrast UI, Sound Captions, Colorblind Mode (amber telegraphs & thicker brackets), Auto-Potion, and Auto-Loot.",
            },
            rows = rows,
            buttons = {
                { id = "all_on", label = "Enable All" },
                { id = "all_off", label = "Reset Defaults" },
                { id = "desktop", label = "Desktop" },
                { id = "close", label = "Close" },
            },
        })
    end
    OS_APPS.assist = show_assist

    register.event_command("assist_open", function(player, event_id, params, world)
        show_assist(player, world)
    end)

    register.event_command("assist_window", function(player, event_id, params, world)
        local b = params.button or ""
        if b == "close" then
            world.close_window(player.id, "assist")
            return
        elseif b == "desktop" then
            if OS_APPS.desktop then OS_APPS.desktop(player, world) end
            return
        end
        local vars = player.variables or {}
        local nv = {}
        for k, v in pairs(vars) do nv[k] = v end
        if b == "all_on" then
            for _, opt in ipairs(A11Y_KEYS) do
                world.set_variable(player.id, opt.var, 1)
                nv[opt.var] = 1
            end
            world.send_message(player.id, "[Assist] All gameplay accessibility assists enabled.", "#4ADE80")
            show_assist(player, world, nv)
            return
        elseif b == "all_off" then
            for _, opt in ipairs(A11Y_KEYS) do
                world.set_variable(player.id, opt.var, 0)
                nv[opt.var] = 0
            end
            world.send_message(player.id, "[Assist] Gameplay accessibility assists reset to defaults.", "#94A3B8")
            show_assist(player, world, nv)
            return
        end
        local key = string.match(b, "^toggle:(.+)$")
        if key and A11Y_ALLOWED[key] then
            local next_val = ((vars[key] or 0) == 1) and 0 or 1
            world.set_variable(player.id, key, next_val)
            nv[key] = next_val
            show_assist(player, world, nv)
        end
    end)

    local function cmd_assist(player, args, world)
        show_assist(player, world)
        return true
    end
    register.command("assist", "Opens the Accessibility & Assist Options window", 0, cmd_assist)
    register.command("a11y", "Opens the Accessibility & Assist Options window", 0, cmd_assist)
end