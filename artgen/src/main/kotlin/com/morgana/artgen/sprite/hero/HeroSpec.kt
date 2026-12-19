package com.morgana.artgen.sprite.hero

import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.spec.SpecException

/** Sheet rows, top to bottom, in the engine's sprite layout: facing down, left, right, up. */
enum class HeroFacing { S, W, E, N }

/** Animation states in the engine's column order. */
enum class HeroState(val key: String) { IDLE("idle"), WALK("walk"), ATTACK("attack"), CAST("cast"), HARVEST("harvest"), JUMP("jump"), HURT("hurt") }

/** Body build: shoulder width and limb thickness. Gear fits every body of the same build and height. */
enum class HeroBuild { SLIM, AVERAGE, BROAD }

enum class HairStyle { BALD, SHORT, SWEPT, SPIKY, BOB, LONG, PONYTAIL, BUN, BRAIDS, CURLY, PIGTAILS }

/** What the body itself wears on top: arms are bare for VEST, sleeved for the others; TUNIC and ROBE hang below the hips. */
enum class TopStyle { SHIRT, VEST, TUNIC, ROBE, SWEATER, OVERALLS, SUNDRESS }

enum class BottomStyle { TROUSERS, SKIRT, SHORTS }

enum class AccessoryStyle { NONE, SCARF, CAPE, SATCHEL, APRON }

/**
 * How the arms move in the attack state. Only the arms differ between styles (the head, torso and feet move the same),
 * so a helmet or boots drawn on one style fit a body of another.
 */
enum class AttackStyle { CHOP, TWIN, THRUST }

/** Kinds of worn gear the renderer can draw as paperdoll overlays. */
enum class HeroGearKind(val slot: String) {
    DAGGER("MAIN_HAND"),
    TWIN_DAGGERS("MAIN_HAND"),
    SWORD("MAIN_HAND"),
    GREATSWORD("MAIN_HAND"),
    AXE("MAIN_HAND"),
    STAFF("MAIN_HAND"),
    BUCKLER("OFF_HAND"),
    TOWER_SHIELD("OFF_HAND"),
    CAP("HEAD"),
    HELM("HEAD"),
    CIRCLET("HEAD"),
    HOOD("HEAD"),
    STRAW_HAT("HEAD"),
    COAT("TORSO"),
    HARNESS("TORSO"),
    ROBE("TORSO"),
    PLATE("TORSO"),
    OVERALLS("TORSO"),
    APRON("TORSO"),
    SUNDRESS("TORSO"),
    SWEATER("TORSO"),
    BOOTS("FEET"),
    SABATONS("FEET")
}

/** One character body: a sprite sheet. Colours are `#rrggbb`. */
data class HeroLook(
    val name: String,
    val build: HeroBuild = HeroBuild.AVERAGE,
    /** Overall height, 0.8 to 1.15 (1 is about 41 px tall in a 48 px cell). */
    val height: Float = 1f,
    val skin: Int = 0xE8B896FF.toInt(),
    val hair: HairStyle = HairStyle.SHORT,
    val hairColor: Int = 0x4A3428FF,
    val eyes: Int = 0x2A3A5AFF,
    val top: TopStyle = TopStyle.SHIRT,
    val topColor: Int = 0x6A7A8AFF,
    val trim: Int = 0xC8A060FF.toInt(),
    val bottom: BottomStyle = BottomStyle.TROUSERS,
    val bottomColor: Int = 0x4A4038FF,
    val shoes: Int = 0x3A2C24FF,
    val belt: Int = 0x5A3A28FF,
    val accessory: AccessoryStyle = AccessoryStyle.NONE,
    val accessoryColor: Int = 0xA04040FF.toInt(),
    val attack: AttackStyle = AttackStyle.CHOP
)

/** One worn piece: a paperdoll sheet drawn on the body named [body] (the first body when null). */
data class HeroGear(
    val id: Int,
    val name: String,
    val kind: HeroGearKind,
    val color: Int,
    val accent: Int,
    val body: String? = null,
    /** A small shape variation (0 plain; for blades and staffs 1 adds a jag or a crystal). */
    val variant: Int = 0
)

/**
 * A body of the spec. With [sheet] false the body is only the shape gear is fitted to (`"body": "<name>"`) and its
 * sprite sheet is not written, so a hand-drawn sheet can own that sprite id.
 */
data class HeroBodyEntry(val id: Int, val look: HeroLook, val sheet: Boolean = true)

/** A character art spec: bodies (sprite ids) and gear (paperdoll ids), all drawn by [HeroRenderer]. */
data class HeroSheetSpec(
    val cellWidth: Int = 32,
    val cellHeight: Int = 48,
    val frames: Map<HeroState, Int> = DEFAULT_FRAMES,
    val bodies: List<HeroBodyEntry> = emptyList(),
    val gear: List<HeroGear> = emptyList()
) {
    init {
        require(
            (cellWidth == 32 && cellHeight == 48) ||
                (cellWidth == 48 && cellHeight == 64) ||
                (cellWidth == 64 && cellHeight == 64)
        ) { "hero sheets must be 32x48, 48x64, or 64x64 cells (got ${cellWidth}x$cellHeight)" }
        require(frames.values.all { it in 0..16 } && (frames[HeroState.WALK] ?: 0) >= 1) { "frame counts must be 0..16 and walk >= 1" }
        val ids = bodies.map { it.id }
        require(ids.size == ids.toSet().size && ids.all { it > 0 }) { "body ids must be positive and unique" }
        val gids = gear.map { it.id }
        require(gids.size == gids.toSet().size && gids.all { it > 0 }) { "gear ids must be positive and unique" }
        require(gear.isEmpty() || bodies.isNotEmpty()) { "gear needs at least one body to be drawn on" }
        gear.forEach { g -> require(g.body == null || bodies.any { it.look.name == g.body }) { "gear ${g.id} names unknown body '${g.body}'" } }
    }

    val totalFrames: Int get() = HeroState.entries.sumOf { frames[it] ?: 0 }

    fun bodyFor(g: HeroGear): HeroLook = bodies.firstOrNull { it.look.name == g.body }?.look ?: bodies.first().look

    companion object {
        val DEFAULT_FRAMES: Map<HeroState, Int> = linkedMapOf(
            HeroState.IDLE to 2, HeroState.WALK to 4, HeroState.ATTACK to 4, HeroState.CAST to 4,
            HeroState.HARVEST to 4, HeroState.JUMP to 3, HeroState.HURT to 2
        )
    }
}

/** Reads a [HeroSheetSpec] from JSON (see `wiki/architecture/tilegen.md`, "Hero sprites"). */
object HeroSpecJson {
    fun parse(json: String): HeroSheetSpec {
        val root = JsonParser(json).parse() as? JsonValue.Obj ?: throw SpecException("hero spec must be a JSON object")
        val colors = (root.entries["colors"] as? JsonValue.Obj)?.entries?.mapValues { (k, v) ->
            hex((v as? JsonValue.Str)?.value ?: throw SpecException("colors.$k must be a string"), "colors.$k")
        } ?: emptyMap()
        fun color(o: JsonValue.Obj, key: String, default: Int, path: String): Int {
            val s = (o.entries[key] as? JsonValue.Str)?.value ?: return default
            return colors[s] ?: hex(s, "$path.$key")
        }
        val cellWidth = num(root, "cellWidth")?.toInt() ?: 32
        val cellHeight = num(root, "cellHeight")?.toInt() ?: 48
        val frames = (root.entries["states"] as? JsonValue.Obj)?.let { st ->
            val m = linkedMapOf<HeroState, Int>()
            for (state in HeroState.entries) m[state] = num(st, state.key)?.toInt() ?: 0
            st.entries.keys.forEach { k -> if (HeroState.entries.none { it.key == k }) throw SpecException("states.$k is not a state") }
            m
        } ?: HeroSheetSpec.DEFAULT_FRAMES
        val bodies = arr(root, "bodies").mapIndexed { i, v ->
            val o = v as? JsonValue.Obj ?: throw SpecException("bodies[$i] must be an object")
            val p = "bodies[$i]"
            val height = num(o, "height")?.toFloat() ?: 1f
            if (height !in 0.8f..1.15f) throw SpecException("$p.height must be 0.8..1.15")
            HeroBodyEntry(
                id = num(o, "id")?.toInt() ?: throw SpecException("$p.id is required"),
                sheet = (o.entries["sheet"] as? JsonValue.Bool)?.value ?: true,
                look = HeroLook(
                    name = str(o, "name") ?: throw SpecException("$p.name is required"),
                    build = enumOf(o, "build", HeroBuild.AVERAGE, p),
                    height = height,
                    skin = color(o, "skin", 0xE8B896FF.toInt(), p),
                    hair = enumOf(o, "hair", HairStyle.SHORT, p),
                    hairColor = color(o, "hairColor", 0x4A3428FF, p),
                    eyes = color(o, "eyes", 0x2A3A5AFF, p),
                    top = enumOf(o, "top", TopStyle.SHIRT, p),
                    topColor = color(o, "topColor", 0x6A7A8AFF, p),
                    trim = color(o, "trim", 0xC8A060FF.toInt(), p),
                    bottom = enumOf(o, "bottom", BottomStyle.TROUSERS, p),
                    bottomColor = color(o, "bottomColor", 0x4A4038FF, p),
                    shoes = color(o, "shoes", 0x3A2C24FF, p),
                    belt = color(o, "belt", 0x5A3A28FF, p),
                    accessory = enumOf(o, "accessory", AccessoryStyle.NONE, p),
                    accessoryColor = color(o, "accessoryColor", 0xA04040FF.toInt(), p),
                    attack = enumOf(o, "attack", AttackStyle.CHOP, p)
                )
            )
        }
        val gear = arr(root, "gear").mapIndexed { i, v ->
            val o = v as? JsonValue.Obj ?: throw SpecException("gear[$i] must be an object")
            val p = "gear[$i]"
            HeroGear(
                id = num(o, "id")?.toInt() ?: throw SpecException("$p.id is required"),
                name = str(o, "name") ?: "gear${i + 1}",
                kind = enumOf<HeroGearKind>(o, "kind", null, p),
                color = color(o, "color", 0xB8BCC8FF.toInt(), p),
                accent = color(o, "accent", 0x6A4A34FF, p),
                body = str(o, "body"),
                variant = num(o, "variant")?.toInt() ?: 0
            )
        }
        return try {
            HeroSheetSpec(cellWidth = cellWidth, cellHeight = cellHeight, frames = frames, bodies = bodies, gear = gear)
        } catch (e: IllegalArgumentException) {
            throw SpecException(e.message ?: "invalid hero spec", e)
        }
    }

    private fun str(o: JsonValue.Obj, k: String): String? = (o.entries[k] as? JsonValue.Str)?.value
    private fun num(o: JsonValue.Obj, k: String): Double? = (o.entries[k] as? JsonValue.Num)?.value
    private fun arr(o: JsonValue.Obj, k: String): List<JsonValue> = (o.entries[k] as? JsonValue.Arr)?.items ?: emptyList()

    private inline fun <reified E : Enum<E>> enumOf(o: JsonValue.Obj, k: String, default: E?, path: String): E {
        val s = str(o, k) ?: return default ?: throw SpecException("$path.$k is required")
        return enumValues<E>().firstOrNull { it.name.equals(s.replace('-', '_'), ignoreCase = true) }
            ?: throw SpecException("$path.$k '$s' is not one of ${enumValues<E>().joinToString { it.name.lowercase() }}")
    }

    internal fun hex(s: String, path: String): Int {
        val m = Regex("#?([0-9a-fA-F]{6})").matchEntire(s.trim()) ?: throw SpecException("$path '$s' is not a #rrggbb colour")
        return ((m.groupValues[1].toLong(16) shl 8) or 0xFF).toInt()
    }
}
