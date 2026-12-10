package com.morgana.artgen.vfx

import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.spec.SpecException

enum class VfxKind {
    FIRE_BURST,
    HEAL_PULSE,
    FROST_RING,
    LIGHT_PILLAR,
    SHADOW_IMPACT,
    HEAVY_SLAM,
    QUICK_SLASH,
    REVERSE_SLASH,
    CROSS_SLASH,
    PIERCING_LUNGE,
    GLITCH_STEP,
    STEEL_FAN,
    HEAVY_CLEAVE,
    SUNDER_IMPACT,
    GUARD_SHOCKWAVE,
    SPARK_BURST,
    FROST_SHATTER,
    PHASE_BLINK
}

data class VfxEntry(
    val id: Int,
    val kind: VfxKind,
    val primary: Int = 0xFF8C2AFF.toInt(),
    val secondary: Int = 0xCC331AFF.toInt(),
    val core: Int = 0xFFF8D6FF.toInt(),
    val seed: Long = 1337L
)

data class VfxSheetSpec(
    val cellSize: Int = 48,
    val frames: Int = 5,
    val effects: List<VfxEntry> = emptyList()
) {
    init {
        require(cellSize in 8..256) { "cellSize must be 8..256 (got $cellSize)" }
        require(frames in 1..64) { "frames must be 1..64 (got $frames)" }
        val ids = effects.map { it.id }
        require(ids.size == ids.toSet().size && ids.all { it > 0 }) { "effect ids must be positive and unique" }
    }
}

object VfxSpecJson {
    fun parse(json: String): VfxSheetSpec {
        val root = JsonParser(json).parse() as? JsonValue.Obj ?: throw SpecException("vfx spec must be a JSON object")
        val colors = (root.entries["colors"] as? JsonValue.Obj)?.entries?.mapValues { (k, v) ->
            hex((v as? JsonValue.Str)?.value ?: throw SpecException("colors.$k must be a string"), "colors.$k")
        } ?: emptyMap()

        val cellSize = (root.entries["cellSize"] as? JsonValue.Num)?.value?.toInt() ?: 48
        val frames = (root.entries["frames"] as? JsonValue.Num)?.value?.toInt() ?: 5
        val arr = (root.entries["effects"] as? JsonValue.Arr)?.items ?: emptyList()
        val effects = arr.mapIndexed { idx, v ->
            val o = v as? JsonValue.Obj ?: throw SpecException("effects[$idx] must be an object")
            val path = "effects[$idx]"
            val id = (o.entries["id"] as? JsonValue.Num)?.value?.toInt()
                ?: throw SpecException("$path.id is required")
            val kindRaw = (o.entries["kind"] as? JsonValue.Str)?.value
                ?: throw SpecException("$path.kind is required")
            val kind = VfxKind.entries.firstOrNull { it.name.equals(kindRaw, ignoreCase = true) }
                ?: throw SpecException("$path.kind unknown '$kindRaw'")
            fun col(field: String, def: Int): Int {
                val s = (o.entries[field] as? JsonValue.Str)?.value ?: return def
                return colors[s] ?: hex(s, "$path.$field")
            }
            VfxEntry(
                id = id,
                kind = kind,
                primary = col("primary", 0xFF8C2AFF.toInt()),
                secondary = col("secondary", 0xCC331AFF.toInt()),
                core = col("core", 0xFFF8D6FF.toInt()),
                seed = (o.entries["seed"] as? JsonValue.Num)?.value?.toLong() ?: (100L + id)
            )
        }
        return VfxSheetSpec(cellSize = cellSize, frames = frames, effects = effects)
    }

    private fun hex(s: String, path: String): Int {
        val h = s.removePrefix("#")
        if (h.length != 6 && h.length != 8) throw SpecException("$path must be #rrggbb or #rrggbbaa (got '$s')")
        val rgb = h.substring(0, 6).toIntOrNull(16) ?: throw SpecException("$path has bad hex '$s'")
        val a = if (h.length == 8) h.substring(6, 8).toInt(16) else 255
        return PaletteRamp.rgba((rgb ushr 16) and 0xFF, (rgb ushr 8) and 0xFF, rgb and 0xFF, a)
    }
}
