package com.morgana.artgen.sprite

import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.spec.SpecException
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import com.morgana.artgen.sprite.hero.HeroState

enum class ObjectSpriteKind {
    SHRINE,
    PORTAL,
    CRATE,
    BARREL,
    CHEST,
    TRAINING_DUMMY,
    INVISIBLE_ANCHOR
}

data class ObjectSpriteEntry(
    val id: Int,
    val kind: ObjectSpriteKind,
    val primary: Int = 0x5A6478FF,
    val secondary: Int = 0x3A2E28FF,
    val glow: Int = 0x42F0EAFF,
    val seed: Long = 1337L
)

data class ObjectSpriteSheetSpec(
    val cellWidth: Int = 64,
    val cellHeight: Int = 64,
    val frames: Map<HeroState, Int> = HeroSheetSpec.DEFAULT_FRAMES,
    val objects: List<ObjectSpriteEntry> = emptyList()
) {
    init {
        require(cellWidth in 16..128 && cellHeight in 16..128) {
            "object cell size must be 16..128 (got ${cellWidth}x$cellHeight)"
        }
        val ids = objects.map { it.id }
        require(ids.size == ids.toSet().size && ids.all { it > 0 }) { "object ids must be positive and unique" }
    }

    val totalFrames: Int get() = HeroState.entries.sumOf { frames[it] ?: 0 }
}

object ObjectSpriteSpecJson {
    fun parse(json: String): ObjectSpriteSheetSpec {
        val root = JsonParser(json).parse() as? JsonValue.Obj ?: throw SpecException("object spec must be a JSON object")
        val colors = (root.entries["colors"] as? JsonValue.Obj)?.entries?.mapValues { (k, v) ->
            hex((v as? JsonValue.Str)?.value ?: throw SpecException("colors.$k must be a string"), "colors.$k")
        } ?: emptyMap()

        val cellWidth = (root.entries["cellWidth"] as? JsonValue.Num)?.value?.toInt() ?: 64
        val cellHeight = (root.entries["cellHeight"] as? JsonValue.Num)?.value?.toInt() ?: 64
        val arr = (root.entries["objects"] as? JsonValue.Arr)?.items ?: emptyList()

        val objects = arr.mapIndexed { idx, v ->
            val o = v as? JsonValue.Obj ?: throw SpecException("objects[$idx] must be an object")
            val path = "objects[$idx]"
            val id = (o.entries["id"] as? JsonValue.Num)?.value?.toInt()
                ?: throw SpecException("$path.id is required")
            val kindRaw = (o.entries["kind"] as? JsonValue.Str)?.value
                ?: throw SpecException("$path.kind is required")
            val kind = ObjectSpriteKind.entries.firstOrNull { it.name.equals(kindRaw, ignoreCase = true) }
                ?: throw SpecException("$path.kind unknown '$kindRaw'")
            fun col(field: String, def: Int): Int {
                val s = (o.entries[field] as? JsonValue.Str)?.value ?: return def
                return colors[s] ?: hex(s, "$path.$field")
            }
            ObjectSpriteEntry(
                id = id,
                kind = kind,
                primary = col("primary", 0x5A6478FF),
                secondary = col("secondary", 0x3A2E28FF),
                glow = col("glow", 0x42F0EAFF),
                seed = (o.entries["seed"] as? JsonValue.Num)?.value?.toLong() ?: (200L + id)
            )
        }
        return ObjectSpriteSheetSpec(cellWidth = cellWidth, cellHeight = cellHeight, objects = objects)
    }

    private fun hex(s: String, path: String): Int {
        val h = s.removePrefix("#")
        if (h.length != 6 && h.length != 8) throw SpecException("$path must be #rrggbb or #rrggbbaa (got '$s')")
        val rgb = h.substring(0, 6).toIntOrNull(16) ?: throw SpecException("$path has bad hex '$s'")
        val a = if (h.length == 8) h.substring(6, 8).toInt(16) else 255
        return PaletteRamp.rgba((rgb ushr 16) and 0xFF, (rgb ushr 8) and 0xFF, rgb and 0xFF, a)
    }
}
