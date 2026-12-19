package com.morgana.domain.sim

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.HomeAccessPolicy
import com.morgana.domain.game.ClaimKindDefinition
import com.morgana.domain.game.ClaimLevel
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.HousingDefinition
import com.morgana.domain.game.HousingTierDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.TerritoryDefinition
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.replay.SimInput
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.systems.HousingSystem
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class HousingSystemTest {
    private val chairItem = ItemDefinition(id = 200, name = "Chair", type = ItemType.CONSUMABLE, maxStack = 10, placesObject = "chair")
    private val postItem = ItemDefinition(id = 201, name = "Post", type = ItemType.CONSUMABLE, maxStack = 1, placesObject = "post")
    private val chestItem = ItemDefinition(id = 202, name = "Chest", type = ItemType.CONSUMABLE, maxStack = 1, placesObject = "chest")

    private fun housingGame() = MorganaClassic.definition.copy(
        worldObjects = WorldObjectsDefinition(
            kinds = listOf(
                WorldObjectKind(id = "post", name = "Post"),
                WorldObjectKind(id = "chest", name = "Chest"),
                WorldObjectKind(id = "chair", name = "Chair"),
                WorldObjectKind(id = "home_exit", name = "Doormat", blocksMovement = false)
            )
        ),
        territory = TerritoryDefinition(
            claimKinds = listOf(
                ClaimKindDefinition(
                    kind = "post",
                    levels = listOf(ClaimLevel(radiusTiles = 4, maxPieces = 20))
                )
            )
        ),
        housing = HousingDefinition(
            enabled = true,
            defaultAccess = HomeAccessPolicy.FRIENDS,
            furnitureKinds = listOf("chair"),
            tiers = listOf(
                HousingTierDefinition(tier = 1, name = "Cabin", templateMapId = 10, entryX = 3, entryY = 3, maxObjects = 2),
                HousingTierDefinition(tier = 2, name = "Farmhouse", templateMapId = 11, entryX = 4, entryY = 4, maxObjects = 5)
            )
        )
    )

    private fun roomMap(id: Int, w: Int, h: Int): MapDefinition {
        val cells = (0 until h).flatMap { y ->
            (0 until w).map { x ->
                val blocked = x == 0 || y == 0 || x == w - 1 || y == h - 1
                if (blocked) MapCell(attribute = TileAttribute.Blocked) else MapCell()
            }
        }
        return MapDefinition(id = id, name = "Tier $id", width = w, height = h, instanced = true, cells = cells)
    }

    private fun sim(): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(housingGame()))
        s.registerMap(MapDefinition(id = 1, name = "Town", width = 12, height = 12))
        s.registerMap(roomMap(10, 7, 7))
        s.registerMap(roomMap(11, 10, 10))
        s.items[chairItem.id] = chairItem
        s.items[postItem.id] = postItem
        s.items[chestItem.id] = chestItem
        for ((id, x) in listOf("alice" to 4, "bob" to 6, "cara" to 8)) {
            val inv = Inventory()
                .addItem(chairItem, 5).updatedInventory
                .addItem(postItem, 1).updatedInventory
                .addItem(chestItem, 2).updatedInventory
            s.spawnOrUpdatePlayer(
                CharacterState(
                    id = id,
                    accountId = id,
                    name = id.replaceFirstChar { it.uppercase() },
                    position = WorldPosition.fromTile(1, x, 4, Direction.DOWN),
                    inventory = inv
                )
            )
        }
        return s
    }

    @Test
    fun `access policies control entry and eject unauthorized visitors when tightened`() {
        val s = sim()
        val out = mutableListOf<WorldSimulationEvent>()
        HousingSystem.ensureHome(s, "alice", 1)

        // Default is FRIENDS: bob is not allowed yet
        assertFalse(HousingSystem.canEnter(s, s.players["bob"]!!, "alice"))
        assertFalse(HousingSystem.enterHome(s, s.players["bob"]!!, "alice", out).first)

        // Explicit invite lets bob in
        assertTrue(HousingSystem.invite(s, "alice", "bob"))
        assertTrue(HousingSystem.enterHome(s, s.players["bob"]!!, "alice", out).first)
        assertTrue(MapInstances.isInstanceId(s.players["bob"]!!.position.mapId))

        // Tightening to OWNER_ONLY ejects bob back to Town
        HousingSystem.setAccess(s, "alice", HomeAccessPolicy.OWNER_ONLY, out)
        assertEquals(1, s.players["bob"]!!.position.mapId)
        assertEquals(6, s.players["bob"]!!.position.tileX)

        // PUBLIC lets cara in without invite
        HousingSystem.setAccess(s, "alice", HomeAccessPolicy.PUBLIC, out)
        assertTrue(HousingSystem.enterHome(s, s.players["cara"]!!, "alice", out).first)

        // FRIENDS + /claim allow lets bob in without explicit home invite
        HousingSystem.uninvite(s, "alice", "bob", out)
        HousingSystem.setAccess(s, "alice", HomeAccessPolicy.FRIENDS, out)
        assertEquals(1, s.players["cara"]!!.position.mapId) // cara ejected
        s.placeWorldObject("post", 1, 4, 5, "alice", null, emptyMap(), out)
        s.executeAdminSlashCommand("alice", "/claim allow Bob")
        assertTrue(HousingSystem.canEnter(s, s.players["bob"]!!, "alice"))
    }

    @Test
    fun `furniture placement is owner-only, indoors-only, capped per tier, and persists across close`() {
        val s = sim()
        val out = mutableListOf<WorldSimulationEvent>()
        HousingSystem.ensureHome(s, "alice", 1)

        // Cannot place furniture outdoors
        val outdoor = s.placeWorldObject("chair", 1, 2, 2, "alice", null, emptyMap(), out)
        assertTrue(outdoor is com.morgana.domain.systems.WorldObjectResult.Refused)

        // Alice enters her home and places 2 chairs (cap for tier 1 is 2)
        assertTrue(HousingSystem.enterHome(s, s.players["alice"]!!, "alice", out).first)
        val instId = s.players["alice"]!!.position.mapId
        assertTrue(s.placeWorldObject("chair", instId, 2, 2, "alice", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Placed)
        assertTrue(s.placeWorldObject("chair", instId, 2, 3, "alice", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Placed)

        // 3rd chair exceeds tier 1 cap (2)
        assertTrue(s.placeWorldObject("chair", instId, 2, 4, "alice", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Refused)

        // Non-furniture cannot be placed indoors
        assertTrue(s.placeWorldObject("chest", instId, 3, 2, "alice", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Refused)

        // Visitor cannot decorate someone else's house
        assertTrue(s.placeWorldObject("chair", instId, 4, 2, "bob", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Refused)

        // Leave and let the empty instance close
        assertTrue(HousingSystem.leaveHome(s, s.players["alice"]!!, out))
        s.closeInstance(instId)
        assertFalse(s.instances.containsKey(instId))

        // Re-enter: new instance id, both chairs hydrated in exact tiles, doormat auto-placed and not counted against cap
        assertTrue(HousingSystem.enterHome(s, s.players["alice"]!!, "alice", out).first)
        val newInstId = s.players["alice"]!!.position.mapId
        assertNotEquals(instId, newInstId)
        assertEquals("home_exit", s.worldObjectAt(newInstId, 3, 4)?.kind)
        assertEquals(2, s.worldObjectsOn(newInstId).count { it.ownerCharacterId != null })
        assertEquals("chair", s.worldObjectAt(newInstId, 2, 2)?.kind)
        assertEquals("chair", s.worldObjectAt(newInstId, 2, 3)?.kind)
    }

    @Test
    fun `upgrading tier migrates open instance and preserves placed furniture`() {
        val s = sim()
        val out = mutableListOf<WorldSimulationEvent>()
        HousingSystem.ensureHome(s, "alice", 1)
        HousingSystem.enterHome(s, s.players["alice"]!!, "alice", out)
        val oldInst = s.players["alice"]!!.position.mapId
        s.placeWorldObject("chair", oldInst, 2, 2, "alice", null, emptyMap(), out)

        val (ok, _) = HousingSystem.upgradeHome(s, "alice", 2, out)
        assertTrue(ok)
        val newInst = s.players["alice"]!!.position.mapId
        assertNotEquals(oldInst, newInst)
        assertFalse(s.instances.containsKey(oldInst))
        assertEquals(2, s.homes["alice"]?.tier)
        assertEquals(11, s.instances[newInst]?.templateMapId)
        assertEquals("chair", s.worldObjectAt(newInst, 2, 2)?.kind)

        // Tier 2 cap is 5, so placing another chair succeeds now
        assertTrue(s.placeWorldObject("chair", newInst, 5, 5, "alice", null, emptyMap(), out) is com.morgana.domain.systems.WorldObjectResult.Placed)
        assertTrue(StateHasher.hash(s).isNotBlank())
    }
}
