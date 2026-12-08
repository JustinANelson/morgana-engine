package com.morgana.domain.content

import kotlinx.serialization.Serializable

/**
 * A light drawn on the ground under an NPC (`aura` on the NPC), so a landmark NPC such as a gate, a shrine or a terminal reads
 * from across the map. Purely visual: the server only carries it to the client in the content catalog. With the tilted camera
 * it lies on the ground plane and leans back with it.
 */
@Serializable
data class NpcAura(
    /** [STYLE_GLYPH_RINGS]: concentric rings of small glyphs turning in alternate directions; [STYLE_HALO]: one soft pulsing ring. */
    val style: String = STYLE_GLYPH_RINGS,
    /** `#RRGGBB`. */
    val colorHex: String = "#7FD4FF",
    /** Radius of the outer ring in pixels (8 to 256). */
    val radiusPixels: Int = 40,
    /** How many rings (1 to 4). */
    val rings: Int = 3,
    /** Glyphs on the outer ring (3 to 48); inner rings get fewer in proportion. */
    val glyphsPerRing: Int = 12,
    /** Milliseconds for the outer ring to turn once (500 to 120000). */
    val turnMillis: Int = 8000
) {
    companion object {
        const val STYLE_GLYPH_RINGS = "glyph_rings"
        const val STYLE_HALO = "halo"
        const val STYLE_PORTAL_GATE = "portal_gate"
        val STYLES = listOf(STYLE_GLYPH_RINGS, STYLE_HALO, STYLE_PORTAL_GATE)
        val RADIUS = 8..256
        val RINGS = 1..4
        val GLYPHS = 3..48
        val TURN_MILLIS = 500..120000
    }
}
