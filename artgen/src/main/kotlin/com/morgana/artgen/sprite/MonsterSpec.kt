package com.morgana.artgen.sprite

import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.spec.SpecException
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import com.morgana.artgen.sprite.hero.HeroState

enum class MonsterArchetype {
    SCORPION,
    WISP,
    BRUTE,
    SERPENT,
    LANTERN,
    HARPY,
    RATLING,
    IMP,
    REAPER,
    RAIDER,
    BURROWER,
    RAPTOR,
    APE,
    FOWL,
    STALKER,
    FINCH,
    HULK,
    SCRAMBLER,
    KNIGHT_BOSS,
    BEHEMOTH_BOSS,
    DRAKE_BOSS,
    BANSHEE_BOSS
}

data class MonsterEntry(
    val id: Int,
    val kind: MonsterArchetype,
    val hue: Float = 0f,
    val saturation: Float = 0.5f,
    val valueShift: Float = 0f,
    val strength: Float = 0.75f,
    val scale: Float = 0.8f,
    val seed: Long = 1337L
)

data class MonsterSheetSpec(
    val cellWidth: Int = 64,
    val cellHeight: Int = 64,
    val frames: Map<HeroState, Int> = HeroSheetSpec.DEFAULT_FRAMES,
    val monsters: List<MonsterEntry> = emptyList()
) {
    init {
        require(cellWidth in 24..128 && cellHeight in 24..128) {
            "monster cell size must be 24..128 (got ${cellWidth}x$cellHeight)"
        }
        val ids = monsters.map { it.id }
        require(ids.size == ids.toSet().size && ids.all { it > 0 }) { "monster ids must be positive and unique" }
    }
}

object MonsterSpecJson {
    fun parse(json: String): MonsterSheetSpec {
        val root = JsonParser(json).parse() as? JsonValue.Obj ?: throw SpecException("monster spec must be a JSON object")
        val cellWidth = (root.entries["cellWidth"] as? JsonValue.Num)?.value?.toInt() ?: 64
        val cellHeight = (root.entries["cellHeight"] as? JsonValue.Num)?.value?.toInt() ?: 64
        val arr = (root.entries["monsters"] as? JsonValue.Arr)?.items ?: emptyList()
        val monsters = arr.mapIndexed { idx, v ->
            val o = v as? JsonValue.Obj ?: throw SpecException("monsters[$idx] must be an object")
            val path = "monsters[$idx]"
            val id = (o.entries["id"] as? JsonValue.Num)?.value?.toInt()
                ?: throw SpecException("$path.id is required")
            val kindRaw = (o.entries["kind"] as? JsonValue.Str)?.value
                ?: throw SpecException("$path.kind is required")
            val kind = MonsterArchetype.entries.firstOrNull { it.name.equals(kindRaw, ignoreCase = true) }
                ?: throw SpecException("$path.kind unknown '$kindRaw'")
            val scale = ((o.entries["scale"] as? JsonValue.Num)?.value?.toFloat() ?: 0.8f).coerceIn(0.45f, 1.15f)
            MonsterEntry(
                id = id,
                kind = kind,
                hue = (o.entries["hue"] as? JsonValue.Num)?.value?.toFloat() ?: 0f,
                saturation = (o.entries["saturation"] as? JsonValue.Num)?.value?.toFloat() ?: 0.5f,
                valueShift = (o.entries["valueShift"] as? JsonValue.Num)?.value?.toFloat() ?: 0f,
                strength = (o.entries["strength"] as? JsonValue.Num)?.value?.toFloat() ?: 0.75f,
                scale = scale,
                seed = (o.entries["seed"] as? JsonValue.Num)?.value?.toLong() ?: (300L + id)
            )
        }
        return MonsterSheetSpec(cellWidth = cellWidth, cellHeight = cellHeight, monsters = monsters)
    }
}
