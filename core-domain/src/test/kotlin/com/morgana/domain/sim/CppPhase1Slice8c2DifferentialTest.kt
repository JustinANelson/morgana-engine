package com.morgana.domain.sim

import com.morgana.domain.access.AccessLevel
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.RecipeIngredient
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.ShopEntry
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.DialogueChoice
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjective
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestReward
import com.morgana.domain.game.BlankGame
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.ToolType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import java.io.File
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase1Slice8c2DifferentialTest {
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
        val cells = m.cells.joinToString(",", "[", "]") { c ->
            when (val a = c.attribute) {
                is TileAttribute.ResourceNode -> """{"attribute":{"_type":"resource_node","resourceId":${a.resourceId}}}"""
                is TileAttribute.ShopTile -> """{"attribute":{"_type":"shop","shopId":${a.shopId}}}"""
                else -> """{"attribute":{"_type":"none"}}"""
            }
        }
        return """{"id":${m.id},"name":"${m.name}","width":${m.width},"height":${m.height},"tileSize":${m.tileSize},"cells":$cells}"""
    }

    @Test
    fun `harvest, shop, craft, event dialogue choices, quest completion, admin and script effects match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val seed = 2027L
        val m1Cells = MutableList(100) { MapCell() }
        m1Cells[2 * 10 + 3] = MapCell(attribute = TileAttribute.ResourceNode(1))
        val m1 = MapDefinition(id = 1, name = "Town1", width = 10, height = 10, cells = m1Cells)
        val m2 = MapDefinition(id = 2, name = "Field2", width = 10, height = 10, cells = List(100) { MapCell() })

        val gold = ItemDefinition(id = 1, name = "Gold", type = ItemType.CURRENCY, stackable = true, maxStack = 99999)
        val ore = ItemDefinition(id = 2, name = "Ore", type = ItemType.MATERIAL, stackable = true, maxStack = 50, price = 6)
        val tonic = ItemDefinition(id = 3, name = "Tonic", type = ItemType.CONSUMABLE, stackable = true, maxStack = 20, price = 10)
        val blade = ItemDefinition(id = 4, name = "Blade", type = ItemType.WEAPON, attackDamage = 12, price = 30)

        val shop = ShopDefinition(
            id = 1, name = "Shop", currencyItemId = 1,
            buyRatePercent = 100, sellRatePercent = 50,
            entries = listOf(ShopEntry(itemId = 3))
        )
        val recipe = RecipeDefinition(
            id = 1, name = "Forge", outputItemId = 4, outputAmount = 1,
            ingredients = listOf(RecipeIngredient(itemId = 2, amount = 2), RecipeIngredient(itemId = 3, amount = 1))
        )
        val rock = ResourceDefinition(
            id = 1, name = "Vein", requiredTool = ToolType.NONE,
            rewardItemId = 2, minYield = 2, maxYield = 2, maxHealth = 1, respawnTicks = 10, xpReward = 15
        )
        val quest = QuestDefinition(
            id = 5, name = "Scout",
            objectives = listOf(QuestObjective(type = QuestObjectiveType.VISIT_MAP, targetId = 2, requiredCount = 1)),
            reward = QuestReward(xp = 40, currencyAmount = 0)
        )
        val ev = EventDefinition(
            id = 10, name = "Elder", mapId = 1, tileX = 2, tileY = 1,
            pages = listOf(
                EventPage(
                    commands = listOf(
                        EventCommand.ShowDialogue(
                            speakerName = "Elder", text = "Hello {player}",
                            choices = listOf(
                                DialogueChoice(
                                    label = "Go",
                                    commands = listOf(
                                        EventCommand.SetSwitch("met", true),
                                        EventCommand.AddVariable("favors", 3),
                                        EventCommand.StartQuest(5)
                                    )
                                )
                            )
                        )
                    )
                )
            )
        )

        val sim = WorldSimulation(rng = SeededRandomSource(seed), game = CompiledGame.compile(BlankGame.definition))
        sim.items[1] = gold
        sim.items[2] = ore
        sim.items[3] = tonic
        sim.items[4] = blade
        sim.shops[1] = shop
        sim.recipes[1] = recipe
        sim.resources[1] = rock
        sim.quests[5] = quest
        sim.events[10] = ev
        sim.registerMap(m1)
        sim.registerMap(m2)

        var hero = CharacterState(
            id = "p1", accountId = "acc1", name = "Hero", classId = 1, level = 1,
            accessLevel = AccessLevel.OWNER,
            position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT, 32)
        )
        hero = hero.copy(inventory = hero.inventory.addItem(gold, 100).updatedInventory)
        sim.spawnOrUpdatePlayer(hero)

        val steps = listOf(
            """{"kind":"interact","id":"p1"}""",
            """{"kind":"openShop","id":"p1","shopId":1}""",
            """{"kind":"buy","id":"p1","shopId":1,"entry":0,"qty":3}""",
            """{"kind":"sell","id":"p1","shopId":1,"itemId":3,"qty":1}""",
            """{"kind":"craft","id":"p1","recipeId":1}""",
            """{"kind":"admin","id":"p1","cmd":"/item 1 7"}""",
            """{"kind":"scriptGive","id":"p1","itemId":3,"amount":2}""",
            """{"kind":"tick","deltaMs":50}"""
        )

        val lifeId = sim.game.lifeVitalId
        val traceRows = mutableListOf<String>()
        for (st in steps) {
            when {
                st.contains("\"interact\"") -> sim.playerInteractFacing("p1")
                st.contains("\"openShop\"") -> {
                    val out = mutableListOf<WorldSimulationEvent>()
                    sim.openShopFor("p1", 1, out)
                }
                st.contains("\"buy\"") -> sim.shopBuy("p1", 1, 0, 3)
                st.contains("\"sell\"") -> {
                    val slot = sim.players.getValue("p1").inventory.slots.indexOfFirst { it?.itemId == 3 }
                    if (slot >= 0) sim.shopSell("p1", 1, slot, 1)
                }
                st.contains("\"craft\"") -> sim.craftRecipe("p1", 1)
                st.contains("\"admin\"") -> sim.executeAdminSlashCommand("p1", "/item 1 7")
                st.contains("\"scriptGive\"") -> sim.applyScriptEffect(ScriptEffect.GiveItem("p1", 3, 2))
                st.contains("\"tick\"") -> sim.stepTick(50)
            }
            val p = sim.players.getValue("p1")
            traceRows += """{"blade":${p.inventory.totalCountOf(4)},"gold":${p.inventory.totalCountOf(1)},"hp":${p.vitals.getValue(lifeId).cur},"ore":${p.inventory.totalCountOf(2)},"sw":${p.switches["met"] ?: false},"tick":${sim.currentTick},"tonic":${p.inventory.totalCountOf(3)},"var":${p.variables["favors"] ?: 0},"xp":"${p.xp}"}"""
        }

        val itemsJson = """[{"id":1,"name":"Gold","type":"CURRENCY","stackable":true,"maxStack":99999},{"id":2,"name":"Ore","type":"MATERIAL","stackable":true,"maxStack":50,"price":6},{"id":3,"name":"Tonic","type":"CONSUMABLE","stackable":true,"maxStack":20,"price":10},{"id":4,"name":"Blade","type":"WEAPON","attackDamage":12,"price":30}]"""
        val shopsJson = """[{"id":1,"name":"Shop","currencyItemId":1,"buyRatePercent":100,"sellRatePercent":50,"entries":[{"itemId":3}]}]"""
        val recipesJson = """[{"id":1,"name":"Forge","outputItemId":4,"outputAmount":1,"ingredients":[{"itemId":2,"amount":2},{"itemId":3,"amount":1}]}]"""
        val resJson = """[{"id":1,"name":"Vein","requiredTool":"NONE","rewardItemId":2,"minYield":2,"maxYield":2,"maxHealth":1,"respawnTicks":10,"xpReward":15}]"""
        val questsJson = """[{"id":5,"name":"Scout","objectives":[{"type":"VISIT_MAP","targetId":2,"requiredCount":1}],"reward":{"xp":40,"currencyAmount":0}}]"""
        val eventsJson = """[{"id":10,"name":"Elder","mapId":1,"tileX":2,"tileY":1,"pages":[{"commands":[{"_type":"dialogue","speakerName":"Elder","text":"Hello {player}","choices":[{"label":"Go","commands":[{"_type":"set_switch","switchId":"met","value":true},{"_type":"add_variable","variableId":"favors","delta":3},{"_type":"start_quest","questId":5}]}]}]}]}]"""
        val req = """{"slice8c2":{"seed":$seed,"maps":[${mapJson(m1)},${mapJson(m2)}],"items":$itemsJson,"shops":$shopsJson,"recipes":$recipesJson,"resources":$resJson,"quests":$questsJson,"events":$eventsJson,"hero":{"id":"p1","accountId":"acc1","name":"Hero","mapId":1,"x":2,"y":2,"dir":"RIGHT","accessLevel":"OWNER","startItems":[{"itemId":1,"amount":100}]},"steps":[${steps.joinToString(",")}]}}"""
        val expected = """{"slice8c2":{"trace":[${traceRows.joinToString(",")}]}}"""
        val actual = runOracle(oracle!!, req)
        assertEquals(expected, actual)
    }
}
