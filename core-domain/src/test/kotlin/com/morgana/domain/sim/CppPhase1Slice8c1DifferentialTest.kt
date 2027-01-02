package com.morgana.domain.sim

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice8c1DifferentialTest {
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

    private fun mapJson(m: MapDefinition): String {
        val spawns = m.npcSpawns.joinToString(",", "[", "]") { s ->
            """{"slotIndex":${s.slotIndex},"npcId":${s.npcId},"spawnX":${s.spawnX},"spawnY":${s.spawnY},"respawnTicks":${s.respawnTicks}}"""
        }
        return """{"id":${m.id},"name":"${m.name}","width":${m.width},"height":${m.height},"tileSize":${m.tileSize},"npcSpawns":$spawns,"cells":${List(m.width * m.height) { """{"attribute":{"_type":"none"}}""" }.joinToString(",", "[", "]")}}"""
    }

    @Test
    fun `combat melee, spell cast, NPC AI chase and strike, and bullet patterns match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 1337L
        val m1 = MapDefinition(
            id = 1, name = "Arena1", width = 10, height = 10,
            cells = List(100) { MapCell() },
            npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 1, spawnX = 5, spawnY = 2, respawnTicks = 100))
        )
        val goblin = NpcDefinition(
            id = 1, name = "Goblin", behavior = NpcBehavior.ATTACK_ON_SIGHT,
            vitals = mapOf("hp" to 40), attackDamage = 4, attackSpeedTicks = 5,
            moveSpeedTicks = 5, aggroRangeTiles = 6, leashRangeTiles = 10, xpReward = 30
        )
        val sword = ItemDefinition(
            id = 10, name = "Iron Blade", type = ItemType.WEAPON,
            attackDamage = 12, attackSpeedTicks = 2, rangeTiles = 1
        )
        val bolt = SpellDefinition(
            id = 2, name = "Spark", targetType = SpellTargetType.SINGLE_TARGET,
            basePower = 10, scales = false, rangeTiles = 6, cooldownTicks = 4
        )

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(BlankGame.definition))
        sim.npcs[1] = goblin
        sim.items[10] = sword
        sim.spells[2] = bolt
        sim.registerMap(m1)
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "acc1", name = "Hero", classId = 1, level = 1,
                position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT, 32),
                equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(10, 1)))
            )
        )

        val steps = listOf(
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"cast","id":"p1","spellId":2}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"tick","deltaMs":50}""",
            """{"kind":"attack","id":"p1"}""",
            """{"kind":"pattern","mapId":1,"x":8,"y":8,"pattern":"radial","count":6,"damage":5,"speed":4.0,"rangePx":128.0}""",
            """{"kind":"tick","deltaMs":50}"""
        )

        val lifeId = sim.game.lifeVitalId
        val traceRows = mutableListOf<String>()
        for (st in steps) {
            when {
                st.contains("\"tick\"") -> sim.stepTick(50)
                st.contains("\"cast\"") -> sim.playerCastSpell("p1", 2)
                st.contains("\"attack\"") -> sim.playerAttack("p1")
                st.contains("\"pattern\"") -> sim.applyScriptEffect(
                    ScriptEffect.SpawnBulletPattern(
                        mapId = 1, tileX = 8, tileY = 8, pattern = "radial",
                        count = 6, damage = 5, speedPxPerTick = 4.0f, rangePx = 128.0f,
                        isFromPlayer = false, sourceEntityId = "boss-1"
                    )
                )
            }
            val p = sim.players.getValue("p1")
            val n = sim.mapNpcs.getValue(1).first()
            traceRows += """{"heroHp":${p.vitals.getValue(lifeId).cur},"heroLv":${p.level},"heroXp":"${p.xp}","npcHp":${n.vitals.getValue(lifeId).cur},"npcX":${n.tileX},"npcY":${n.tileY},"projCount":${sim.mapProjectiles[1]?.size ?: 0},"tick":${sim.currentTick}}"""
        }

        val npcJson = """{"id":1,"name":"Goblin","behavior":"ATTACK_ON_SIGHT","vitals":{"hp":40},"attackDamage":4,"attackSpeedTicks":5,"moveSpeedTicks":5,"aggroRangeTiles":6,"leashRangeTiles":10,"xpReward":30}"""
        val itemJson = """{"id":10,"name":"Iron Blade","type":"WEAPON","attackDamage":12,"attackSpeedTicks":2,"rangeTiles":1}"""
        val spellJson = """{"id":2,"name":"Spark","targetType":"SINGLE_TARGET","basePower":10,"scales":false,"rangeTiles":6,"cooldownTicks":4}"""
        val req = """{"slice8c1":{"seed":$seed,"maps":[${mapJson(m1)}],"npcs":[$npcJson],"items":[$itemJson],"spells":[$spellJson],"hero":{"id":"p1","accountId":"acc1","name":"Hero","mapId":1,"x":2,"y":2,"dir":"RIGHT","weaponId":10},"steps":[${steps.joinToString(",")}]}}"""
        val expected = """{"slice8c1":{"trace":[${traceRows.joinToString(",")}]}}"""
        val actual = runOracle(oracle!!, req)
        assertEquals(expected, actual)
    }
}
