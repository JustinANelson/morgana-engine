package com.morgana.domain.map

import kotlinx.serialization.Serializable

/** The tile ([x], [y]) of a map now holds [cell]: a runtime change made by a script (`world.set_tile`), or its undoing. */
@Serializable
data class TileChange(val x: Int, val y: Int, val cell: MapCell)
