package com.morgana.script.luak

import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.script.ScriptBudget
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptMapSnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.stats.VitalState
import net.blueva.luak.Budget
import net.blueva.luak.LuaError
import net.blueva.luak.LuaValue
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assertions.fail
import org.junit.jupiter.api.Test
import com.morgana.domain.script.ScriptWindowButton
import com.morgana.domain.script.ScriptWindowInput
import com.morgana.domain.script.ScriptWindowRow
import kotlin.random.Random

class LuakSandboxTest {

    private class MockWorldView(
        override val currentTick: Long = 42L,
        private val seed: Long = 12345L
    ) : ScriptWorldView {
        private val rng = Random(seed)

        val player = ScriptPlayerSnapshot(
            id = "hero-1",
            name = "Aria",
            mapId = 1,
            x = 10,
            y = 15,
            level = 5,
            attributes = mapOf("strength" to 18, "agility" to 14, "intelligence" to 12),
            vitals = mapOf("hp" to VitalState(80, 100), "mp" to VitalState(40, 50)),
            accessLevel = 2
        )

        val npc = ScriptNpcSnapshot(
            instanceId = "npc-1",
            npcId = 7,
            name = "Forest Goblin",
            mapId = 1,
            x = 12,
            y = 15,
            vitals = mapOf("hp" to VitalState(25, 25)),
            isAlive = true
        )

        val map = ScriptMapSnapshot(
            id = 1,
            name = "Verdant Glade",
            width = 30,
            height = 30,
            moral = "SAFE"
        )

        override fun random(min: Int, max: Int): Int = rng.nextInt(min, max + 1)
        override fun getPlayer(playerId: String): ScriptPlayerSnapshot? = if (playerId == player.id) player else null
        override fun getNpc(mapId: Int, instanceId: String): ScriptNpcSnapshot? = if (mapId == 1 && instanceId == npc.instanceId) npc else null
        override fun getMap(mapId: Int): ScriptMapSnapshot? = if (mapId == 1) map else null
        override fun getItem(itemId: Int): ItemDefinition? = null
        override fun getSpell(spellId: Int): SpellDefinition? = null
        override fun getEntitiesInRange(mapId: Int, x: Int, y: Int, radius: Int): List<ScriptEntitySnapshot> =
            listOf(ScriptEntitySnapshot(true, player.id, mapId, player.x, player.y, player.name))
    }

    @Test
    fun `forbidden globals are completely inaccessible`() {
        val g = LuakSandbox.createGlobals()
        assertEquals("nil", g.load("return tostring(io)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(os)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(package)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(require)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(debug)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(dofile)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(loadfile)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(load)")!!.call()!!.tojstring())
        assertEquals("nil", g.load("return tostring(collectgarbage)")!!.call()!!.tojstring())
    }

    @Test
    fun `infinite loop is halted deterministically by instruction budget`() {
        val g = LuakSandbox.createGlobals()
        g.budget = Budget().apply { instructions = 50_000 }
        try {
            g.load("while true do end")!!.call()
            fail("Expected budget exhaustion LuaError")
        } catch (e: LuaError) {
            assertTrue("budget" in (e.message ?: ""))
        }
    }

    @Test
    fun `pcall cannot swallow instruction budget exhaustion`() {
        val g = LuakSandbox.createGlobals()
        g.budget = Budget().apply { instructions = 50_000 }
        try {
            g.load("pcall(function() while true do end end)")!!.call()
            fail("Expected budget exhaustion to escape pcall")
        } catch (e: LuaError) {
            assertTrue("budget" in (e.message ?: ""))
        }
    }

    @Test
    fun `memory ceiling halts excessive memory allocation`() {
        val g = LuakSandbox.createGlobals()
        g.memoryceiling = 4L * 1024 * 1024
        g.startmemorycount()
        try {
            g.load("local t = {} for i = 1, 5000000 do t[i] = {i} end")!!.call()
            fail("Expected memory ceiling LuaError")
        } catch (e: LuaError) {
            assertTrue("not enough memory" in (e.message ?: ""))
        }
    }

    @Test
    fun `catastrophic regex ReDoS is halted immediately by bounded pattern wrapper`() {
        val g = LuakSandbox.createGlobals()
        // The probe case with 12 nested greedy quantifiers
        val script = "string.find(string.rep('a', 3000), string.rep('a*', 12) .. 'b')"
        try {
            g.load(script)!!.call()
            fail("Expected pattern bounds check to reject catastrophic pattern")
        } catch (e: LuaError) {
            assertTrue("exceeded max quantifiers" in (e.message ?: ""))
        }
    }

    @Test
    fun `tostring never leaks memory pointer addresses`() {
        val g = LuakSandbox.createGlobals()
        val tableStr = g.load("return tostring({})")!!.call()!!.tojstring()
        assertEquals("table", tableStr)

        val errStr = g.load("local ok, err = pcall(function() error({}) end) return err")!!.call()!!.tojstring()
        assertFalse(Regex("[0-9a-fA-F]{6,}").containsMatchIn(errStr), "Error string should not contain hex addresses: $errStr")
    }

    @Test
    fun `deep non-tail recursion throws Lua stack overflow without crashing JVM`() {
        val g = LuakSandbox.createGlobals()
        val script = """
            local function recurse(n)
                return 1 + recurse(n + 1)
            end
            recurse(1)
        """.trimIndent()
        try {
            g.load(script)!!.call()
            fail("Expected stack overflow")
        } catch (e: LuaError) {
            assertTrue("stack overflow" in (e.message ?: ""))
        }
    }

    @Test
    fun `seeded deterministic randomness from world is reproducible`() {
        fun roll(seed: Long): List<Int> {
            val runtime = LuakScriptRuntime()
            val world = MockWorldView(seed = seed)
            val script = """
                register.formula("test_rand", function(params, world)
                    return world.random(1, 1000)
                end)
            """.trimIndent()
            runtime.loadModule("rand_mod", script, world)
            return List(5) { runtime.registry.evaluateFormula("test_rand", emptyMap(), world)!!.toInt() }
        }

        assertEquals(roll(999L), roll(999L))
    }

    @Test
    fun `world queries read player and npc snapshots accurately`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.command("check_stats", "Inspect stats", 0, function(player, args, world)
                local hero = world.get_player("hero-1")
                local goblin = world.get_npc(1, "npc-1")
                
                assert(hero ~= nil, "hero should exist")
                assert(hero.name == "Aria", "hero name should match")
                assert(hero.attributes["strength"] == 18, "strength should be 18")
                assert(hero.vitals["hp"].cur == 80, "current HP should be 80")
                
                assert(goblin ~= nil, "goblin should exist")
                assert(goblin.name == "Forest Goblin", "goblin name should match")
                assert(goblin.is_alive == true, "goblin should be alive")
                
                return "Stats verified: " .. hero.name .. " vs " .. goblin.name
            end)
        """.trimIndent()

        val res = runtime.loadModule("stats_mod", script, world)
        assertTrue(res is ScriptCompilationResult.Success)

        val cmd = runtime.registry.getCommand("check_stats")
        assertNotNull(cmd)
        val cmdRes = cmd!!.handler(world.player, emptyList(), world)
        assertTrue(cmdRes.handled)
        assertEquals("Stats verified: Aria vs Forest Goblin", cmdRes.feedbackMessage)
    }

    @Test
    fun `effect emission helpers produce declarative script effects`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.command("cast_meteor", "AOE meteor spell", 0, function(player, args, world)
                world.damage_player(player.id, 10, "hp", "self")
                world.damage_npc(1, "npc-1", 45, "hp", player.id)
                world.heal_player(player.id, 5, "hp")
                world.give_item(player.id, 101, 2)
                world.warp_player(player.id, 1, 15, 20)
                world.broadcast("A fiery meteor crashes!", 1, "#FF5555")
                world.send_message(player.id, "You cast meteor!")
                world.npc_say(1, "npc-1", "Nice meteor!", "#A7F3D0")
                world.floating_text(1, 12, 15, "-45!", "CRIT", "#FF0000")
                world.animation(1, 12, 15, 9, "explosion.wav")
                return "Meteor launched"
            end)
        """.trimIndent()

        runtime.loadModule("spell_mod", script, world)
        val cmd = runtime.registry.getCommand("cast_meteor")!!
        val cmdRes = cmd.handler(world.player, emptyList(), world)

        assertTrue(cmdRes.handled)
        assertEquals("Meteor launched", cmdRes.feedbackMessage)
        assertEquals(10, cmdRes.effects.size)

        assertTrue(cmdRes.effects[0] is ScriptEffect.DamagePlayer)
        assertEquals(10, (cmdRes.effects[0] as ScriptEffect.DamagePlayer).amount)

        assertTrue(cmdRes.effects[1] is ScriptEffect.DamageNpc)
        assertEquals("npc-1", (cmdRes.effects[1] as ScriptEffect.DamageNpc).npcInstanceId)
        assertEquals(45, (cmdRes.effects[1] as ScriptEffect.DamageNpc).amount)

        assertTrue(cmdRes.effects[2] is ScriptEffect.HealPlayer)
        assertTrue(cmdRes.effects[3] is ScriptEffect.GiveItem)
        assertEquals(101, (cmdRes.effects[3] as ScriptEffect.GiveItem).itemId)
        assertEquals(2, (cmdRes.effects[3] as ScriptEffect.GiveItem).amount)

        assertTrue(cmdRes.effects[4] is ScriptEffect.WarpPlayer)
        assertTrue(cmdRes.effects[5] is ScriptEffect.BroadcastMessage)
        assertTrue(cmdRes.effects[6] is ScriptEffect.SendPlayerMessage)
        assertEquals(ScriptEffect.NpcSay(1, "npc-1", "Nice meteor!", "#A7F3D0"), cmdRes.effects[7])
        assertTrue(cmdRes.effects[8] is ScriptEffect.EmitFloatingText)
        assertTrue(cmdRes.effects[9] is ScriptEffect.TriggerAnimation)
    }

    @Test
    fun `script windows and world text are built from lua tables`() {
        val runtime = LuakScriptRuntime()
        val texts = mapOf("forum.t1" to "Where do the silent gates go?", "forum.t2" to "WTS Data Scrap", "news" to "x")
        val world = object : ScriptWorldView by MockWorldView() {
            override fun getWorldText(key: String): String? = texts[key]
            override fun worldTextKeys(prefix: String): List<String> = texts.keys.filter { it.startsWith(prefix) }.sorted()
        }
        val script = """
            register.event_command("board", function(player, event_id, params, world)
                local keys = world.world_text_keys("forum.")
                local rows = {}
                for _, k in ipairs(keys) do table.insert(rows, { label = world.get_world_text(k), value = k, action = "open:" .. k }) end
                world.open_window(player.id, {
                    name = "forum", title = "The Board", hook = "board",
                    lines = { "Threads: " .. #keys, tostring(world.get_world_text("missing")) },
                    rows = rows,
                    buttons = { { id = "new", label = "New thread" }, { id = "off", label = "Off", enabled = false } },
                    inputs = { { id = "text", label = "Post", hint = "Say something", max = 120 } },
                })
                world.set_world_text("forum.t3", params.text)
                world.set_world_text("forum.t1", nil)
                world.close_window(player.id, "forum")
            end)
        """.trimIndent()
        runtime.loadModule("board_mod", script, world)
        val effects = runtime.registry.executeEventCommand("board", MockWorldView().player, 0, mapOf("text" to "hello"), world)!!
        val open = effects[0] as ScriptEffect.OpenWindow
        assertEquals("hero-1", open.playerId)
        val w = open.window
        assertEquals("forum", w.name)
        assertEquals("board", w.hook)
        assertEquals(listOf("Threads: 2", "nil"), w.lines)
        assertEquals(ScriptWindowRow("Where do the silent gates go?", "forum.t1", "open:forum.t1"), w.rows[0])
        assertEquals(listOf(ScriptWindowButton("new", "New thread", true), ScriptWindowButton("off", "Off", false)), w.buttons)
        assertEquals(ScriptWindowInput("text", "Post", "Say something", "", 120), w.inputs.single())
        assertEquals(ScriptEffect.SetWorldText("forum.t3", "hello"), effects[1])
        assertEquals(ScriptEffect.SetWorldText("forum.t1", ""), effects[2])
        assertEquals(ScriptEffect.CloseWindow("hero-1", "forum"), effects[3])
    }

    @Test
    fun `open_window parses rich declarative v2 fields`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.event_command("deck", function(player, event_id, params, world)
                world.open_window(player.id, {
                    name = "deck", title = "Deck", hook = "deck",
                    layout = "wide", closable = false, card_columns = 3,
                    tabs = { { id = "t1", label = "Cards", active = true }, { id = "t2", label = "Relics" } },
                    bars = { { label = "Energy", value = 3, max = 5, color = "#38bdf8", text = "3/5" } },
                    cards = { { id = "c1", title = "Strike", subtitle = "6 dmg", badge = "ATK", badge_color = "#ef4444", icon_id = 4, sprite_id = 2, bar_value = 6, bar_max = 10, bar_color = "#ef4444", color = "#ef4444", action = "play:c1", selected = true } },
                    rows = { { label = "Buff", value = "+2", icon_id = 3, bar_value = 1, bar_max = 2, bar_color = "#22c55e", badge = "UP", badge_color = "#eab308", color = "#22c55e" } },
                    buttons = { { id = "end", label = "End Turn", color = "#f59e0b", icon_id = 9 } }
                })
            end)
        """.trimIndent()
        runtime.loadModule("deck_mod", script, world)
        val open = runtime.registry.executeEventCommand("deck", MockWorldView().player, 0, emptyMap(), world)!!.single() as ScriptEffect.OpenWindow
        val w = open.window
        assertEquals("wide", w.layout)
        assertEquals(false, w.closable)
        assertEquals(3, w.cardColumns)
        assertEquals(2, w.tabs.size)
        assertEquals(true, w.tabs[0].active)
        assertEquals(1, w.bars.size)
        assertEquals("#38bdf8", w.bars[0].color)
        assertEquals(1, w.cards.size)
        assertEquals("play:c1", w.cards[0].action)
        assertEquals(4, w.cards[0].iconId)
        assertEquals(true, w.cards[0].selected)
        assertEquals(3, w.rows[0].iconId)
        assertEquals("UP", w.rows[0].badge)
        assertEquals("#f59e0b", w.buttons[0].color)
        assertEquals(9, w.buttons[0].iconId)
    }

    @Test
    fun `pathfinding extras and object_tick hook work through Luak`() {
        val runtime = LuakScriptRuntime()
        val baseWorld = MockWorldView()
        val world = object : ScriptWorldView by baseWorld {
            override fun findPathEx(
                mapId: Int, fromX: Int, fromY: Int, toX: Int, toY: Int,
                maxNodes: Int, diagonal: Boolean, ignoreEntities: Boolean, ignoreObjects: Boolean, stopDistance: Int,
                maxClimb: Int, maxDrop: Int, useTerrainCost: Boolean, terrainCosts: Map<String, Int>
            ): List<com.morgana.domain.spatial.TileCoord>? =
                listOf(com.morgana.domain.spatial.TileCoord(fromX + 1, fromY), com.morgana.domain.spatial.TileCoord(toX, toY))

            override fun flowStep(
                mapId: Int, fromX: Int, fromY: Int, goals: List<com.morgana.domain.spatial.TileCoord>, maxRange: Int
            ): Pair<com.morgana.domain.spatial.Direction, Int>? =
                com.morgana.domain.spatial.Direction.RIGHT to 3
        }
        val script = """
            register.event_command("nav", function(player, event_id, params, world)
                local p = world.find_path(1, 0, 0, 2, 0, { diagonal = true, stop_distance = 1 })
                local s = world.next_step(1, 0, 0, 2, 0, { diagonal = true })
                local f = world.flow_step(1, 0, 0, { { x = 3, y = 0 } }, 32)
                world.set_world_text("nav_out", tostring(#p) .. ":" .. s.dir .. ":" .. f.dir .. ":" .. tostring(f.dist))
            end)
            register.object_tick({
                kinds = { "turret" },
                interval = 10,
                on_tick = function(obj, world)
                    world.set_world_text("ticked", obj.id .. ":" .. tostring(obj.width) .. "x" .. tostring(obj.height))
                end
            })
        """.trimIndent()
        runtime.loadModule("nav_mod", script, world)
        val navEffects = runtime.registry.executeEventCommand("nav", MockWorldView().player, 0, emptyMap(), world)!!
        assertEquals(ScriptEffect.SetWorldText("nav_out", "2:RIGHT:RIGHT:3"), navEffects.single())

        val tickHook = runtime.registry.objectTickHooks().single()
        assertEquals(10, tickHook.intervalTicks)
        assertTrue(tickHook.covers("turret"))
        assertFalse(tickHook.covers("wall"))
        val snap = com.morgana.domain.script.ScriptObjectSnapshot("obj-1", "turret", 1, 2, 3, null, null, 100, emptyMap(), 100, 2, 3)
        val tickEffects = tickHook.onTick(snap, world)
        assertEquals(ScriptEffect.SetWorldText("ticked", "obj-1:2x3"), tickEffects.single())
    }

    @Test
    fun `raycast and visible_tiles bindings work through Luak`() {
        val runtime = LuakScriptRuntime()
        val baseWorld = MockWorldView()
        val world = object : ScriptWorldView by baseWorld {
            override fun raycast(mapId: Int, x0: Int, y0: Int, x1: Int, y1: Int, maxSteps: Int): com.morgana.domain.spatial.RaycastHit =
                com.morgana.domain.spatial.RaycastHit(hit = true, tileX = 4, tileY = 2, lastOpenX = 3, lastOpenY = 2, steps = 2)

            override fun visibleTiles(
                mapId: Int, x: Int, y: Int, radius: Int, facing: com.morgana.domain.spatial.Direction?, coneHalfAngleDeg: Int
            ): List<com.morgana.domain.spatial.TileCoord> =
                listOf(com.morgana.domain.spatial.TileCoord(x, y), com.morgana.domain.spatial.TileCoord(x + 1, y))
        }
        val script = """
            register.event_command("vis", function(player, event_id, params, world)
                local hit = world.raycast(1, 2, 2, 6, 2)
                local tiles = world.visible_tiles(1, 2, 2, 5, "RIGHT", 45)
                world.set_world_text("vis_out", tostring(hit.hit) .. ":" .. tostring(hit.last_open_x) .. ":" .. tostring(#tiles))
            end)
        """.trimIndent()
        runtime.loadModule("vis_mod", script, world)
        val effects = runtime.registry.executeEventCommand("vis", baseWorld.player, 0, emptyMap(), world)!!
        assertEquals(ScriptEffect.SetWorldText("vis_out", "true:3:2"), effects.single())
    }

    @Test
    fun `formula registration and evaluation works under budget`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.formula("custom_melee", function(params, world)
                local str = params["a.strength"] or 0
                local wpn = params["weapon"] or 0
                local arm = params["armor"] or 0
                return math.max(1, (str * 3) + wpn - arm)
            end)
        """.trimIndent()

        runtime.loadModule("formula_mod", script, world)
        assertTrue(runtime.registry.hasFormula("custom_melee"))

        val damage = runtime.registry.evaluateFormula(
            "custom_melee",
            mapOf("a.strength" to 15L, "weapon" to 10L, "armor" to 5L),
            world
        )
        // (15 * 3) + 10 - 5 = 50
        assertEquals(50L, damage)
    }

    @Test
    fun `event command and condition handlers execute properly`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.event_condition("check_level_5", function(player, event_id, params, world)
                return player.level >= 5
            end)

            register.event_command("grant_quest_reward", function(player, event_id, params, world)
                world.send_message(player.id, "Quest completed: " .. (params["quest_name"] or ""))
                world.give_item(player.id, 99, 1)
            end)
        """.trimIndent()

        runtime.loadModule("event_mod", script, world)

        val meetsCondition = runtime.registry.checkEventCondition("check_level_5", world.player, 1, emptyMap(), world)
        assertEquals(true, meetsCondition)

        val effects = runtime.registry.executeEventCommand(
            "grant_quest_reward",
            world.player,
            1,
            mapOf("quest_name" to "Goblin Menace"),
            world
        )
        assertNotNull(effects)
        assertEquals(2, effects!!.size)
        assertTrue(effects[0] is ScriptEffect.SendPlayerMessage)
        assertTrue(effects[1] is ScriptEffect.GiveItem)
    }

    @Test
    fun `the memory ceiling applies to each call, not to everything a module has ever allocated`() {
        // Regression: hooks run under the module's load-time globals, whose tally was never restarted, so a long-running
        // server crossed the ceiling in total and then failed every call ("not enough memory") until the module was disabled.
        val runtime = LuakScriptRuntime(budget = ScriptBudget(memoryCeilingBytes = 1L * 1024 * 1024))
        val world = MockWorldView()
        val script = """
            register.command("churn", "Allocates and drops about 200 KB", 0, function(player, args, world)
                local t = {}
                for i = 1, 4000 do t[i] = { i, i + 1 } end
                return true
            end)
        """.trimIndent()
        runtime.loadModule("churn_mod", script, world)
        val cmd = runtime.registry.getCommand("churn")!!
        repeat(40) { i -> assertTrue(cmd.handler(world.player, emptyList(), world).handled, "call ${i + 1} still runs") }
        assertFalse(runtime.isModuleDisabled("churn_mod"))
    }

    @Test
    fun `circuit breaker disables module after repeated budget exhaustion`() {
        val runtime = LuakScriptRuntime(
            budget = ScriptBudget(commandInstructions = 1_000L)
        )
        val world = MockWorldView()
        val script = """
            register.command("hang", "Hang loop", 0, function(player, args, world)
                while true do end
            end)
        """.trimIndent()

        runtime.loadModule("hostile_mod", script, world)
        val cmd = runtime.registry.getCommand("hang")!!

        // Trip 5 consecutive failures
        for (i in 1..5) {
            val res = cmd.handler(world.player, emptyList(), world)
            assertFalse(res.handled)
        }

        assertTrue(runtime.isModuleDisabled("hostile_mod"))

        // Next call is rejected immediately by the circuit breaker
        val res = cmd.handler(world.player, emptyList(), world)
        assertFalse(res.handled)
        assertTrue("disabled" in (res.feedbackMessage ?: ""))
    }

    @Test
    fun `static validator detects syntax errors and forbidden symbols`() {
        val invalidTokens = LuakScriptValidator.validate("bad_token", "local x = io.open('foo')")
        assertTrue(invalidTokens is ScriptValidationResult.Invalid)
        assertTrue("Forbidden" in (invalidTokens as ScriptValidationResult.Invalid).message)

        val syntaxError = LuakScriptValidator.validate("syntax_err", "function bad( end")
        assertTrue(syntaxError is ScriptValidationResult.Invalid)

        val validScript = LuakScriptValidator.validate("good", "local x = 42 return x * 2")
        assertTrue(validScript is ScriptValidationResult.Valid)
    }

    @Test
    fun `combat hooks and custom action registration and execution work cleanly`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()

        val script = """
            register.action("ground_slam", function(char_id, params, world)
                world.floating_text(1, 10, 10, "SLAM!", "SKILL", "#F97316")
                world.award_xp(char_id, 100)
                world.consume_vital(char_id, "mp", 15)
            end)

            register.combat({
                on_attack = function(char_id, world)
                    world.spawn_projectile(1, char_id, true, 5, 5, "RIGHT", 4, 12, 2, 1, 0)
                    world.floating_text(1, 5, 5, "FIRE!", "ATTACK", "#EF4444")
                end,
                on_cast = function(char_id, spell_id, target_id, tx, ty, world)
                    world.damage_npc(1, target_id, 30, "hp", char_id)
                end,
                handle_action = function(char_id, action_id, params, world)
                    if action_id == "taunt" then
                        world.broadcast("Taunted by " .. char_id, 1, "#FBBF24")
                    end
                end
            })
        """.trimIndent()

        val comp = runtime.loadModule("combat_mod", script, world)
        assertTrue(comp is ScriptCompilationResult.Success)

        // Verify action execution
        assertTrue(runtime.registry.hasAction("ground_slam"))
        val actionEffects = runtime.registry.executeAction("hero-1", "ground_slam", emptyMap(), world)
        assertNotNull(actionEffects)
        assertEquals(3, actionEffects!!.size)
        assertTrue(actionEffects[0] is ScriptEffect.EmitFloatingText)
        assertTrue(actionEffects[1] is ScriptEffect.AwardExperience)
        assertEquals(100L, (actionEffects[1] as ScriptEffect.AwardExperience).amount)
        assertTrue(actionEffects[2] is ScriptEffect.ConsumeVital)
        assertEquals(15, (actionEffects[2] as ScriptEffect.ConsumeVital).amount)

        // Verify combat hooks
        val hooks = runtime.registry.getCombatHooks()
        assertNotNull(hooks)

        val attackEffects = hooks!!.onPlayerAttack?.invoke("hero-1", world)
        assertNotNull(attackEffects)
        assertEquals(2, attackEffects!!.size)
        assertTrue(attackEffects[0] is ScriptEffect.SpawnProjectile)
        val proj = attackEffects[0] as ScriptEffect.SpawnProjectile
        assertEquals(12, proj.damage)
        assertEquals(com.morgana.domain.spatial.Direction.RIGHT, proj.direction)

        val castEffects = hooks.onPlayerCastSpell?.invoke("hero-1", 42, "npc-1", 5, 6, world)
        assertNotNull(castEffects)
        assertEquals(1, castEffects!!.size)
        assertTrue(castEffects[0] is ScriptEffect.DamageNpc)
        assertEquals(30, (castEffects[0] as ScriptEffect.DamageNpc).amount)

        val combatActionEffects = hooks.handleAction?.invoke("hero-1", "taunt", emptyMap(), world)
        assertNotNull(combatActionEffects)
        assertEquals(1, combatActionEffects!!.size)
        assertTrue(combatActionEffects[0] is ScriptEffect.BroadcastMessage)
    }

    @Test
    fun `instruction budget resets across repeated hook calls`() {
        val world = MockWorldView()
        val runtime = LuakScriptRuntime(
            budget = ScriptBudget(commandInstructions = 500L, actionInstructions = 500L)
        )
        val script = """
            register.command("spin", "small loop", 0, function(player, args, world)
                local sum = 0
                for i = 1, 40 do
                    sum = sum + i
                end
                return tostring(sum)
            end)
        """.trimIndent()

        val comp = runtime.loadModule("budget_mod", script, world)
        assertTrue(comp is ScriptCompilationResult.Success)

        val cmd = runtime.registry.getCommand("spin")
        assertNotNull(cmd)

        repeat(10) { i ->
            val res = cmd!!.handler(world.player, emptyList(), world)
            assertTrue(res.handled, "Call #$i should succeed with fresh instruction budget, got: ${res.feedbackMessage}")
            assertEquals("820", res.feedbackMessage)
        }
        assertFalse(runtime.isModuleDisabled("budget_mod"))
    }

    @Test
    fun `probeHealth returns healthy when runtime and loaded modules are operational`() {
        val world = MockWorldView()
        val runtime = LuakScriptRuntime()
        assertTrue(runtime.probeHealth().healthy)

        val comp = runtime.loadModule("ok_mod", "register.command('ping', '', 0, function() return 'ok' end)", world)
        assertTrue(comp is ScriptCompilationResult.Success)

        val status = runtime.probeHealth()
        assertTrue(status.healthy)
        assertTrue(status.disabledModules.isEmpty())
        assertNull(status.lastError)
    }

    @Test
    fun `probeHealth reports unhealthy with disabled module id after circuit breaker trips`() {
        val world = MockWorldView()
        val runtime = LuakScriptRuntime(
            budget = ScriptBudget(commandInstructions = 100L)
        )
        val comp = runtime.loadModule(
            "bad_mod",
            "register.command('hang', '', 0, function() while true do end end)",
            world
        )
        assertTrue(comp is ScriptCompilationResult.Success)
        val cmd = runtime.registry.getCommand("hang")!!
        repeat(LuakScriptRuntime.MAX_CONSECUTIVE_FAILURES) {
            cmd.handler(world.player, emptyList(), world)
        }
        assertTrue(runtime.isModuleDisabled("bad_mod"))

        val status = runtime.probeHealth()
        assertFalse(status.healthy)
        assertEquals(listOf("bad_mod"), status.disabledModules)
        assertNotNull(status.lastError)
        assertTrue(status.lastError!!.contains("bad_mod"))
    }

    @Test
    fun `screen_effect and camera_control shorthands work through Luak`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.command("cut", "", 0, function(player, args, world)
                world.screen_effect(player.id, "letterbox", "#000000", 1.0, 10, 0.8, true)
                world.camera_control(player.id, "rail", 0, 0, 0, 0, 0, {
                    { tileX = 5, tileY = 6, durationTicks = 20, zoom = 1.5 }
                })
                return "ok"
            end)
        """.trimIndent()
        assertTrue(runtime.loadModule("cam_fx_mod", script, world) is ScriptCompilationResult.Success)
        val res = runtime.registry.getCommand("cut")!!.handler(world.player, emptyList(), world)
        assertTrue(res.handled, "Expected command to succeed, got: ${res.feedbackMessage}")
        val runs = res.effects.filterIsInstance<ScriptEffect.RunEventCommands>()
        assertEquals(2, runs.size)
        val fx = runs[0].commands.single() as com.morgana.domain.event.EventCommand.ScreenEffect
        assertEquals("letterbox", fx.kind)
        assertEquals(true, fx.hold)
        val cam = runs[1].commands.single() as com.morgana.domain.event.EventCommand.CameraControl
        assertEquals("rail", cam.mode)
        assertEquals(1, cam.rail.size)
        assertEquals(1.5f, cam.rail[0].zoom)
    }

    @Test
    fun `turn engine, tile highlights, and unit_order hook work through Luak`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.unit_order(function(player, ids, action, tx, ty, target_id, world)
                world.start_turns(1, ids, "player")
                world.set_tile_highlights(player.id, 1, "range", { { x = tx, y = ty, color = "#22c55e", alpha = 0.5 } })
                world.advance_turn(1)
                world.clear_tile_highlights(player.id, "range")
                world.end_turns(1)
            end)
        """.trimIndent()
        assertTrue(runtime.loadModule("tactics_mod", script, world) is ScriptCompilationResult.Success)
        val hooks = runtime.registry.unitOrderHooks()
        assertEquals(1, hooks.size)
        val effects = hooks[0].onOrder(world.player, listOf("u1", "u2"), "move", 4, 5, "", world)
        assertEquals(5, effects.size)
        assertTrue(effects[0] is ScriptEffect.StartTurns)
        assertTrue(effects[1] is ScriptEffect.SetTileHighlights)
        assertTrue(effects[2] is ScriptEffect.AdvanceTurn)
        assertTrue(effects[3] is ScriptEffect.ClearTileHighlights)
        assertTrue(effects[4] is ScriptEffect.EndTurns)
    }

    @Test
    fun `swarm world bindings spawn count and clear swarm entities`() {
        val runtime = LuakScriptRuntime()
        val world = MockWorldView()
        val script = """
            register.command("swarmtest", "test swarm", 0, function(player, args, world)
                world.spawn_swarm(1, { kind = "bat", sprite_id = 3, x = 5, y = 6, count = 10, spread = 2.0, hp = 12, speed = 3.5, damage = 4 })
                local c = world.swarm_count(1, "bat")
                world.clear_swarm(1, "bat")
                return tostring(c)
            end)
        """.trimIndent()
        assertTrue(runtime.loadModule("swarm_mod", script, world) is ScriptCompilationResult.Success)
        val res = runtime.registry.getCommand("swarmtest")!!.handler(world.player, emptyList(), world)
        assertTrue(res.handled)
        assertEquals("0", res.feedbackMessage)
        assertEquals(2, res.effects.size)
        val spawn = res.effects[0] as ScriptEffect.SpawnSwarm
        assertEquals("bat", spawn.kind)
        assertEquals(10, spawn.count)
        assertEquals(12, spawn.hp)
        val clear = res.effects[1] as ScriptEffect.ClearSwarm
        assertEquals(1, clear.mapId)
        assertEquals("bat", clear.kind)
    }
}

