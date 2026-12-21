package com.morgana.domain.item

import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable

/**
 * Visual slots for Paperdolling v2, ordered independently of gameplay [EquipmentSlot]s and direction-sorted at render time.
 */
@Serializable
enum class PaperdollSlot {
    BODY,
    EYES,
    HAIR,
    FEET,
    LEGS,
    TORSO,
    BACK,
    HEAD,
    MAIN_HAND,
    OFF_HAND,
    ACCESSORY,

    /** Gloves and gauntlets: drawn over the body's skin hands and the torso's sleeves, under hair, headgear and held weapons. */
    HANDS,

    /** Gathering tools (pickaxe, hatchet, etc.): shown in place of [MAIN_HAND] during [com.morgana.domain.game.SpriteState.HARVEST]. */
    TOOL,

    /** Mounts (horses, etc.): drawn underneath the seated rider and all worn gear in every direction. */
    MOUNT
}

/**
 * One resolved visual layer drawn onto a character in Paperdolling v2.
 */
@Serializable
data class PaperdollLayer(
    val slot: PaperdollSlot,
    val spriteId: Int,
    val tintHex: String? = null,
    val hidesSlots: Set<PaperdollSlot> = emptySet(),
    /** True when the item is of the game's highest rarity: the client outlines it with a 1 pixel yellow glow. */
    val glow: Boolean = false
)

/**
 * Pure slot-ordering and hide-rule resolver for Paperdolling v2.
 */
object PaperdollComposer {

    // Facing the viewer (DOWN): mounts sit underneath everything; capes, quivers and packs (BACK) hang behind the body; held gear is drawn over it.
    private val DRAW_ORDER_DOWN: Map<PaperdollSlot, Int> = mapOf(
        PaperdollSlot.MOUNT to 0,
        PaperdollSlot.BACK to 1,
        PaperdollSlot.BODY to 2,
        PaperdollSlot.EYES to 3,
        PaperdollSlot.FEET to 4,
        PaperdollSlot.LEGS to 5,
        PaperdollSlot.TORSO to 6,
        PaperdollSlot.HANDS to 7,
        PaperdollSlot.HAIR to 8,
        PaperdollSlot.ACCESSORY to 9,
        PaperdollSlot.HEAD to 10,
        PaperdollSlot.OFF_HAND to 11,
        PaperdollSlot.MAIN_HAND to 12,
        PaperdollSlot.TOOL to 13
    )

    // Facing LEFT the main hand is the far hand, so it sits behind the body; RIGHT mirrors it with the off-hand.
    private val DRAW_ORDER_LEFT: Map<PaperdollSlot, Int> = mapOf(
        PaperdollSlot.MOUNT to 0,
        PaperdollSlot.BACK to 1,
        PaperdollSlot.MAIN_HAND to 2,
        PaperdollSlot.TOOL to 3,
        PaperdollSlot.BODY to 4,
        PaperdollSlot.EYES to 5,
        PaperdollSlot.FEET to 6,
        PaperdollSlot.LEGS to 7,
        PaperdollSlot.TORSO to 8,
        PaperdollSlot.HANDS to 9,
        PaperdollSlot.HAIR to 10,
        PaperdollSlot.ACCESSORY to 11,
        PaperdollSlot.HEAD to 12,
        PaperdollSlot.OFF_HAND to 13
    )

    private val DRAW_ORDER_RIGHT: Map<PaperdollSlot, Int> = mapOf(
        PaperdollSlot.MOUNT to 0,
        PaperdollSlot.BACK to 1,
        PaperdollSlot.OFF_HAND to 2,
        PaperdollSlot.BODY to 3,
        PaperdollSlot.EYES to 4,
        PaperdollSlot.FEET to 5,
        PaperdollSlot.LEGS to 6,
        PaperdollSlot.TORSO to 7,
        PaperdollSlot.HANDS to 8,
        PaperdollSlot.HAIR to 9,
        PaperdollSlot.ACCESSORY to 10,
        PaperdollSlot.HEAD to 11,
        PaperdollSlot.MAIN_HAND to 12,
        PaperdollSlot.TOOL to 13
    )

    // When facing UP, held gear draws behind the body/torso while capes/quivers (BACK) draw over the back.
    private val DRAW_ORDER_UP: Map<PaperdollSlot, Int> = mapOf(
        PaperdollSlot.MOUNT to 0,
        PaperdollSlot.MAIN_HAND to 1,
        PaperdollSlot.TOOL to 2,
        PaperdollSlot.OFF_HAND to 3,
        PaperdollSlot.BODY to 4,
        PaperdollSlot.EYES to 5,
        PaperdollSlot.FEET to 6,
        PaperdollSlot.LEGS to 7,
        PaperdollSlot.TORSO to 8,
        PaperdollSlot.HANDS to 9,
        PaperdollSlot.HAIR to 10,
        PaperdollSlot.ACCESSORY to 11,
        PaperdollSlot.HEAD to 12,
        PaperdollSlot.BACK to 13
    )

    /** Returns draw order rank (`0` drawn first / furthest back) for [slot] when facing [direction]. */
    fun drawOrderRank(slot: PaperdollSlot, direction: Direction): Int =
        when (direction.primaryCardinal()) {
            Direction.UP -> DRAW_ORDER_UP
            Direction.LEFT -> DRAW_ORDER_LEFT
            Direction.RIGHT -> DRAW_ORDER_RIGHT
            else -> DRAW_ORDER_DOWN
        }.getValue(slot)

    /**
     * Filters out slots hidden by other layers (`hidesSlots`) and returns visible layers sorted back-to-front
     * for [direction]. Layers cannot hide their own slot.
     */
    fun composeLayers(rawLayers: List<PaperdollLayer>, direction: Direction): List<PaperdollLayer> {
        if (rawLayers.isEmpty()) return emptyList()
        val hiddenSlots = buildSet {
            for (layer in rawLayers) {
                for (hidden in layer.hidesSlots) {
                    if (hidden != layer.slot) add(hidden)
                }
            }
        }
        return rawLayers
            .filter { it.spriteId > 0 && it.slot !in hiddenSlots }
            .sortedBy { drawOrderRank(it.slot, direction) }
    }

    /** Combines base character layers (body/hair/basic clothes) with equipped items in canonical composition order.
     *  Equipped armor for TORSO, LEGS, or FEET replaces any base clothing layer in the same slot. */
    fun resolveCharacterLayers(
        baseLayers: List<PaperdollLayer>,
        equipment: EquipmentLoadout,
        itemCatalog: Map<Int, ItemDefinition>,
        direction: Direction = Direction.DOWN,
        classId: Int = 0,
        topRarityId: String? = null
    ): List<PaperdollLayer> {
        val eqLayers = equipment.resolvedPaperdollLayers(itemCatalog, classId, topRarityId)
        val effectiveBase = baseLayers.filter { b ->
            b.slot == PaperdollSlot.BODY || b.slot == PaperdollSlot.EYES || b.slot == PaperdollSlot.HAIR || eqLayers.none { it.slot == b.slot }
        }
        return composeLayers(effectiveBase + eqLayers, direction)
    }

    /**
     * Resolves held-slot visibility for the entity's current animation [state]:
     * - During [com.morgana.domain.game.SpriteState.HARVEST], if a [PaperdollSlot.TOOL] layer is present, it is shown
     *   in place of [PaperdollSlot.MAIN_HAND].
     * - Outside [com.morgana.domain.game.SpriteState.HARVEST], if [PaperdollSlot.MAIN_HAND] is present, [PaperdollSlot.TOOL]
     *   is hidden so weapons and gathering tools never overlap in the same hand.
     */
    fun layersForState(
        layers: List<PaperdollLayer>,
        state: com.morgana.domain.game.SpriteState?
    ): List<PaperdollLayer> {
        if (layers.isEmpty()) return layers
        val hasTool = layers.any { it.slot == PaperdollSlot.TOOL }
        val hasMainHand = layers.any { it.slot == PaperdollSlot.MAIN_HAND }
        if (!hasTool || !hasMainHand) return layers
        val hidden = if (state == com.morgana.domain.game.SpriteState.HARVEST) {
            PaperdollSlot.MAIN_HAND
        } else {
            PaperdollSlot.TOOL
        }
        return layers.filter { it.slot != hidden }
    }
}
