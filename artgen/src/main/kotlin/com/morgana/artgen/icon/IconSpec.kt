package com.morgana.artgen.icon

import com.morgana.artgen.material.PaletteRamp
import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.spec.SpecException

enum class IconKind {
    COIN,
    TWIN_DAGGERS,
    DAGGER,
    SWORD,
    GREATSWORD,
    AXE,
    HALBERD,
    STAFF,
    SCEPTER,
    GRIMOIRE,
    CIRCLET,
    HELM,
    JACKET,
    HARNESS,
    ROBE,
    MAIL,
    PLATE,
    BANGLE,
    BAND,
    CHARM,
    SEAL,
    LOCKET,
    VIAL,
    CELL,
    AMPOULE,
    STIM,
    SIGIL,
    DATA_CHIP,
    SHARD,
    CORE,
    WIRE,
    CIRCUIT,
    MODULE,
    RADAR,
    KEY,
    LEDGER,
    TAG,
    TREAT,
    ORB
}

enum class IconFinish { NONE, RMXP }

data class IconEntry(
    val id: Int,
    val kind: IconKind,
    val primary: Int = 0xD4D8E2FF.toInt(),
    val secondary: Int = 0x6A7488FF,
    val accent: Int = 0x42F0EAFF,
    val variant: Int = 0
)

data class IconSheetSpec(
    val size: Int = 32,
    val finish: IconFinish = IconFinish.RMXP,
    val icons: List<IconEntry> = emptyList(),
    val projectiles: List<IconEntry> = emptyList()
) {
    init {
        require(size in 8..256) { "icon size must be 8..256 (got $size)" }
        val iIds = icons.map { it.id }
        require(iIds.size == iIds.toSet().size && iIds.all { it > 0 }) { "icon ids must be positive and unique" }
        val pIds = projectiles.map { it.id }
        require(pIds.size == pIds.toSet().size && pIds.all { it > 0 }) { "projectile ids must be positive and unique" }
    }
}

object IconSpecJson {
    fun parse(json: String): IconSheetSpec {
        val root = JsonParser(json).parse() as? JsonValue.Obj ?: throw SpecException("icon spec must be a JSON object")
        val colors = (root.entries["colors"] as? JsonValue.Obj)?.entries?.mapValues { (k, v) ->
            hex((v as? JsonValue.Str)?.value ?: throw SpecException("colors.$k must be a string"), "colors.$k")
        } ?: emptyMap()

        val size = (root.entries["size"] as? JsonValue.Num)?.value?.toInt() ?: 32
        val finishStr = (root.entries["finish"] as? JsonValue.Str)?.value ?: "rmxp"
        val finish = IconFinish.entries.firstOrNull { it.name.equals(finishStr, ignoreCase = true) }
            ?: throw SpecException("unknown icon finish '$finishStr'")

        fun parseList(key: String): List<IconEntry> {
            val arr = (root.entries[key] as? JsonValue.Arr)?.items ?: return emptyList()
            return arr.mapIndexed { idx, v ->
                val o = v as? JsonValue.Obj ?: throw SpecException("$key[$idx] must be an object")
                val path = "$key[$idx]"
                val id = (o.entries["id"] as? JsonValue.Num)?.value?.toInt()
                    ?: throw SpecException("$path.id is required")
                val kindRaw = (o.entries["kind"] as? JsonValue.Str)?.value
                    ?: throw SpecException("$path.kind is required")
                val kind = IconKind.entries.firstOrNull { it.name.equals(kindRaw, ignoreCase = true) }
                    ?: throw SpecException("$path.kind unknown '$kindRaw'")
                fun col(field: String, def: Int): Int {
                    val s = (o.entries[field] as? JsonValue.Str)?.value ?: return def
                    return colors[s] ?: hex(s, "$path.$field")
                }
                IconEntry(
                    id = id,
                    kind = kind,
                    primary = col("primary", 0xD4D8E2FF.toInt()),
                    secondary = col("secondary", 0x6A7488FF),
                    accent = col("accent", 0x42F0EAFF),
                    variant = (o.entries["variant"] as? JsonValue.Num)?.value?.toInt() ?: 0
                )
            }
        }

        return IconSheetSpec(
            size = size,
            finish = finish,
            icons = parseList("icons"),
            projectiles = parseList("projectiles")
        )
    }

    private fun hex(s: String, path: String): Int {
        val h = s.removePrefix("#")
        if (h.length != 6 && h.length != 8) throw SpecException("$path must be #rrggbb or #rrggbbaa (got '$s')")
        val rgb = h.substring(0, 6).toIntOrNull(16) ?: throw SpecException("$path has bad hex '$s'")
        val a = if (h.length == 8) h.substring(6, 8).toInt(16) else 255
        return PaletteRamp.rgba((rgb ushr 16) and 0xFF, (rgb ushr 8) and 0xFF, rgb and 0xFF, a)
    }
}
