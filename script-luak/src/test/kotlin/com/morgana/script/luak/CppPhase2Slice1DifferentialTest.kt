package com.morgana.script.luak

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.SwarmRulesDefinition
import com.morgana.domain.game.TurnRulesDefinition
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptTileAttributes
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.spawnSwarm
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.systems.TurnSystem
import java.io.File
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase2Slice1DifferentialTest {
    private fun findOracleBinary(): File? {
        val candidates = listOf(
            File("../build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle"),
            File("build/cpp/tests/cpp/morgana_diff_oracle")
        )
        return candidates.firstOrNull { it.isFile && it.canExecute() }
    }

    private fun runOracle(binary: File, payload: String): String {
        val proc = ProcessBuilder(binary.absolutePath)
            .redirectErrorStream(false)
            .start()
        proc.outputStream.use { it.write(payload.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle exited $code: $stderr" }
        return stdout
    }

    private fun summarizeEffect(eff: ScriptEffect): String = when (eff) {
        is ScriptEffect.DamagePlayer -> "DamagePlayer:${eff.targetId}:${eff.amount}:${eff.vitalId}"
        is ScriptEffect.RemoveItem -> "RemoveItem:${eff.playerId}:${eff.itemId}:${eff.amount}:${eff.slot ?: "null"}"
        is ScriptEffect.OpenWindow ->
            "OpenWindow:${eff.playerId}:${eff.window.name}:${eff.window.tabs.size}:${eff.window.cards.size}:${eff.window.canvasNodes.size}:${eff.window.canvasWidth}"
        is ScriptEffect.RunEventCommands -> "RunEventCommands:${eff.playerId}:${eff.commands.size}"
        is ScriptEffect.SetTileLayer -> "SetTileLayer:${eff.mapId}:${eff.x}:${eff.y}"
        is ScriptEffect.SetTileAttribute -> "SetTileAttribute:${eff.mapId}:${ScriptTileAttributes.typeOf(eff.attribute)}"
        is ScriptEffect.PlaceObject -> "PlaceObject:${eff.kind}:${eff.x}:${eff.y}"
        is ScriptEffect.SpawnSwarm -> "SpawnSwarm:${eff.kind}:${eff.count}"
        is ScriptEffect.PhysicsImpulse -> "PhysicsImpulse:${eff.entityId}:${eff.vx.toInt()}:${eff.vy.toInt()}"
        is ScriptEffect.SpawnNpc -> "SpawnNpc:${eff.instanceId}:${eff.variant ?: ""}"
        is ScriptEffect.SetState -> "SetState:${eff.key}:" + eff.values.toSortedMap().entries.joinToString(",") { "${it.key}=${it.value}" }
        is ScriptEffect.EmitSkillEffect ->
            "EmitSkillEffect:${eff.effect}:${eff.fromX.toInt()}:${eff.fromY.toInt()}:${eff.toX.toInt()}:${eff.toY.toInt()}"
        else -> eff::class.qualifiedName.orEmpty()
    }

    @Test
    fun `LuaPatternLiteralCheck and LuakSandbox world bindings match C++20 engine-script`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val patternSources = listOf(
            "-- string.match(s, 'a+b+c+d+')\nlocal ok = string.find(s, 'a+b+c+d+', 1, true)\nlocal c = s:match('^%d+$')",
            "local x = string.match(s, 'a+b+c+d+')\nlocal y = s:match 'a*b*c*d*'\nlocal z = string.find(s, [[a+b+c+d+]], 1, false)\nlocal w = s:gsub('a-b-c-d-', '')"
        )

        val worldLua = """
            local p = world.get_player("hero-1")
            local m = world.get_map(1)
            local b = world.bag("hero-1")
            local it = world.get_item(10)
            local path = world.find_path(1, 2, 2, 4, 2)
            local step = world.next_step(1, 2, 2, 4, 2)
            local ray = world.raycast(1, 2, 2, 8, 2)
            local ts = world.turn_state(1)
            local sc = world.swarm_count(1, "bat")
            local okWalk = world.is_walkable(1, 5, 2)
            world.damage_player("hero-1", 5, "hp", "trap")
            world.remove_item("hero-1", 10, 1, 1)
            world.open_window("hero-1", {
                name = "status",
                title = "Status",
                tabs = { { id = "t1", label = "Main", active = true } },
                cards = { { id = "c1", title = "Card", selected = true } },
                canvas_nodes = { { id = "n1", kind = "label", x = 10, y = 20, text = "Hi" } },
                canvas_width = 800
            })
            world.start_quest("hero-1", 3)
            world.show_message("hero-1", "Hello!")
            world.set_tile(1, 3, 3, "ground", { tileset = 1, x = 2, y = 1 })
            world.set_tile_attribute(1, 3, 3, "blocked")
            world.place_object("crate", 1, 4, 4, "hero-1", { tag = "loot" })
            world.spawn_swarm(1, { kind = "bee", count = 999, spread = 1.5, hp = 5, speed = 2, damage = 1, radius = 0.05 })
            world.physics_impulse("hero-1", 10, -20)
            local spawned = world.spawn_npc(1, 1, 3, 4, { id = "guard", variant = "elite" })
            world.set_state("quest.flag", { done = true, count = 3 })
            world.skill_effect(1, "slash", 2, 3, 4, 5)
            return table.concat({
                p.name, m.width, b[1].slot, b[1].item_id, it.type,
                #path, step.dir, tostring(ray.hit), ray.x,
                ts.phase, sc, tostring(okWalk), spawned,
                world.clock and world.clock.phase or "none"
            }, "|")
        """.trimIndent()

        // Run Kotlin reference
        val seed = 77L
        val def = BlankGame.definition.copy(
            clock = ClockDefinition(dayLengthTicks = 1200),
            swarm = SwarmRulesDefinition(enabled = true, maxEntitiesPerMap = 64),
            turns = TurnRulesDefinition(enabled = true, phases = listOf("player", "enemy"))
        )
        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(def))
        val cells = MutableList(100) { MapCell() }
        cells[2 * 10 + 5] = MapCell(attribute = TileAttribute.Blocked)
        sim.registerMap(MapDefinition(id = 1, name = "Meadow", width = 10, height = 10, cells = cells))
        sim.items[10] = ItemDefinition(id = 10, name = "Berry", type = ItemType.CONSUMABLE, price = 12, stackable = true, maxStack = 99)
        val baseHero = CharacterState(
            id = "hero-1",
            accountId = "acc-1",
            name = "Aria",
            classId = 1,
            level = 5,
            position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT, 32),
            vitals = mapOf("hp" to VitalState(80, 100))
        )
        val hero = baseHero.copy(
            inventory = baseHero.inventory.copy(
                slots = baseHero.inventory.slots.toMutableList().also { it[0] = ItemStack(10, 3) }
            )
        )
        sim.spawnOrUpdatePlayer(hero)
        val simEvs = mutableListOf<WorldSimulationEvent>()
        sim.spawnSwarm(1, "bat", 1, 4f, 4f, 3, 0.5f, 10, 2f, 2, 0.4f, simEvs)
        TurnSystem.startTurns(sim, 1, listOf("hero-1"), "player", simEvs)

        val g = LuakSandbox.createGlobals()
        val effects = mutableListOf<ScriptEffect>()
        LuakSandbox.bindWorld(g, sim.asScriptWorldView(), effects)
        val retVal = g.load(worldLua, "diff_p2a")!!.call()!!.tojstring()

        val expectedPatternChecks = buildJsonArray {
            for (src in patternSources) {
                add(buildJsonArray {
                    for (v in LuaPatternLiteralCheck.check(src)) {
                        add(buildJsonObject {
                            put("line", v.line)
                            put("message", v.message)
                        })
                    }
                })
            }
        }
        val expected = buildJsonObject {
            put("phase2a", buildJsonObject {
                put("patternChecks", expectedPatternChecks)
                put("worldScript", buildJsonObject {
                    put("effects", JsonArray(effects.map { JsonPrimitive(summarizeEffect(it)) }))
                    put("ok", true)
                    put("value", retVal)
                })
            })
        }.toString()

        val payload = buildJsonObject {
            put("phase2a", buildJsonObject {
                put("patternChecks", JsonArray(patternSources.map { JsonPrimitive(it) }))
                put("worldScript", buildJsonObject {
                    put("seed", seed)
                    put("source", worldLua)
                })
            })
        }.toString()

        val actual = runOracle(oracle!!, payload)
        assertEquals(expected, actual)
    }
}
