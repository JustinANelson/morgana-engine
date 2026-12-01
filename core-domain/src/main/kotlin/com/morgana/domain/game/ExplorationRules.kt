package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * Extra rules for exploration (`exploration` in `game.json`). Without this section the world is revealed only by walking.
 */
@Serializable
data class ExplorationDefinition(
    /** Places that are revealed whole the moment a character steps into them (a town, a camp, a dungeon floor). */
    val revealAreas: List<RevealAreaDefinition> = emptyList()
)

/**
 * A rectangle of one map ([x], [y] top left, [width] x [height] tiles) that is added to a character's map in full when they
 * first stand inside it, so a town shows up complete on the minimap and the world map, with its shops and services, without
 * having to be walked end to end. [name] is what the character is told they discovered.
 */
@Serializable
data class RevealAreaDefinition(
    val name: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val width: Int,
    val height: Int
) {
    /** Whether the tile ([tileX], [tileY]) of map [onMapId] is inside this area. */
    fun contains(onMapId: Int, tileX: Int, tileY: Int): Boolean =
        onMapId == mapId && tileX >= x && tileY >= y && tileX < x + width && tileY < y + height
}
