package com.morgana.client.audio

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TilesetCatalog

/**
 * Which footstep sound a cell makes. The tileset documents decide (`material` of the tile, see
 * [com.morgana.domain.map.TilesetDefinition]); the sound is `footstep_<material>`, falling back to `footstep_dirt` when the
 * game has no sound by that name. Tiles whose tileset has no document keep the engine's older guesses for its built-in
 * sheets ([legacyMaterial]). Pure, unit-tested.
 */
object FootstepSurface {
    const val DEFAULT_MATERIAL = "dirt"

    /** Layers whose tile the foot touches, topmost first. */
    private val SURFACE_LAYERS = listOf(MapLayer.MASK_2, MapLayer.MASK_1, MapLayer.GROUND)

    /** The material a tileset document gives the topmost surface tile of [cell], or null when none says. */
    fun materialOf(cell: MapCell, tilesets: TilesetCatalog): String? {
        for (layer in SURFACE_LAYERS) {
            val placement = cell.layers[layer] ?: continue
            val material = tilesets.propertiesOf(placement)?.material
            if (!material.isNullOrEmpty()) return material
        }
        return null
    }

    /**
     * The guesses used before tileset documents existed, for the built-in sheets: tileset 104 is wood, the `x4` RPG Maker
     * pack slots are stone floors, tileset 101 has stone paths in rows 7..12 and stone props from row 25.
     */
    fun legacyMaterial(cell: MapCell): String {
        val ground = cell.layers[MapLayer.GROUND]
        val mask = cell.layers[MapLayer.MASK_1]
        return when {
            mask?.tilesetId == 104 || ground?.tilesetId == 104 -> "wood"
            ground != null && ground.tilesetId >= 100 && ground.tilesetId % 10 == 4 -> "stone"
            mask != null && mask.tilesetId == 101 && mask.srcTileY >= 25 -> "stone"
            ground != null && ground.tilesetId == 101 && ground.srcTileY in 7..12 -> "stone"
            else -> DEFAULT_MATERIAL
        }
    }

    /** The sound id to play for a step on [cell]; [hasSound] says whether the game or engine has a sound by that id. */
    fun soundIdFor(cell: MapCell, tilesets: TilesetCatalog, hasSound: (String) -> Boolean): String {
        val material = materialOf(cell, tilesets) ?: legacyMaterial(cell)
        val id = "footstep_$material"
        return if (hasSound(id)) id else "footstep_$DEFAULT_MATERIAL"
    }
}
