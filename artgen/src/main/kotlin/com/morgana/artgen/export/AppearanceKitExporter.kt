package com.morgana.artgen.export

import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import com.morgana.artgen.sprite.hero.HairStyle
import com.morgana.artgen.sprite.hero.HeroAppearancePart
import com.morgana.artgen.sprite.hero.HeroBuild
import com.morgana.artgen.sprite.hero.HeroGear
import com.morgana.artgen.sprite.hero.HeroGearKind
import com.morgana.artgen.sprite.hero.HeroLook
import com.morgana.artgen.sprite.hero.HeroRenderer
import com.morgana.artgen.sprite.hero.HeroSheetSpec
import com.morgana.artgen.sprite.hero.BottomStyle
import com.morgana.artgen.sprite.hero.TopStyle
import java.nio.file.Files
import java.nio.file.Path

data class AppearanceKitResult(
    val paperdollDir: Path,
    val writtenFiles: List<Path>,
    val bodySpriteId: Int,
    val eyeSpriteId: Int,
    val hairIds: Map<String, Int>,
    val shirtIds: Map<String, Int>,
    val pantsIds: Map<String, Int>,
    val gearIds: Map<String, Int>,
    val catalogJson: String,
    val updatedGameJson: Path? = null
)

/**
 * Exports a complete tintable Paperdoll v2 cozy appearance kit (neutral base body, eyes, hair styles,
 * sweaters, overalls, sundresses, shorts/skirts/trousers, straw sunhat, and apron) to
 * `<gameDir>/assets/paperdolls/<id>.png`, and produces the matching `appearance` JSON catalog block
 * for `game.json`.
 */
object AppearanceKitExporter {

    private val skinTones = listOf(
        Triple("porcelain", "Porcelain", "#F5D6C1"),
        Triple("peach", "Peach", "#E8B896"),
        Triple("honey", "Honey", "#D49B6A"),
        Triple("caramel", "Caramel", "#B5784A"),
        Triple("espresso", "Espresso", "#7B4B2E")
    )

    private val eyeColors = listOf(
        Triple("hazel", "Hazel", "#7A5A32"),
        Triple("sky", "Sky Blue", "#4A80B8"),
        Triple("meadow", "Meadow Green", "#4B8A56"),
        Triple("amber", "Amber", "#C88A32"),
        Triple("plum", "Plum", "#6C4C7E")
    )

    private val hairColors = listOf(
        Triple("chestnut", "Chestnut", "#6B4228"),
        Triple("golden", "Golden Wheat", "#D8AC5C"),
        Triple("auburn", "Auburn", "#9C462C"),
        Triple("charcoal", "Charcoal", "#323036"),
        Triple("sage", "Sage Mist", "#6A8C78"),
        Triple("rose", "Berry Rose", "#B45B70")
    )

    private val shirtColors = listOf(
        Triple("cream", "Cream", "#F0E6D2"),
        Triple("sage", "Sage", "#7AA07A"),
        Triple("sky", "Sky", "#729DC4"),
        Triple("coral", "Coral", "#D87A68"),
        Triple("butter", "Butter", "#E6C868"),
        Triple("lavender", "Lavender", "#9A84B8")
    )

    private val pantsColors = listOf(
        Triple("denim", "Denim", "#567094"),
        Triple("walnut", "Walnut", "#684B36"),
        Triple("moss", "Moss", "#52684A"),
        Triple("slate", "Slate", "#545C68"),
        Triple("berry", "Berry", "#864C5C")
    )

    fun export(
        gameDir: Path,
        firstId: Int = 100,
        build: HeroBuild = HeroBuild.AVERAGE,
        cellWidth: Int = 32,
        cellHeight: Int = 48,
        writeGameJson: Boolean = false
    ): AppearanceKitResult {
        require(firstId >= 1) { "firstId must be >= 1" }
        val paperdollDir = gameDir.resolve("assets").resolve("paperdolls")
        Files.createDirectories(paperdollDir)

        val frames = HeroSheetSpec.DEFAULT_FRAMES
        val baseLook = HeroLook(name = "appearance_base", build = build)
        val written = mutableListOf<Path>()
        var nextId = firstId

        fun save(id: Int, img: com.morgana.artgen.TileImage) {
            val out = paperdollDir.resolve("$id.png")
            Files.write(out, PngEncoder.encode(img))
            written.add(out)
        }

        val bodyId = nextId++
        save(bodyId, HeroRenderer.appearanceSheet(baseLook, HeroAppearancePart.BASE_BODY, frames, cellWidth, cellHeight))

        val eyeId = nextId++
        save(eyeId, HeroRenderer.appearanceSheet(baseLook, HeroAppearancePart.EYES, frames, cellWidth, cellHeight))

        val hairOptions = listOf(
            "short" to ("Short" to HairStyle.SHORT),
            "bob" to ("Bob" to HairStyle.BOB),
            "ponytail" to ("Ponytail" to HairStyle.PONYTAIL),
            "bun" to ("Bun" to HairStyle.BUN),
            "braids" to ("Braids" to HairStyle.BRAIDS),
            "curly" to ("Curly" to HairStyle.CURLY),
            "pigtails" to ("Pigtails" to HairStyle.PIGTAILS),
            "long" to ("Long" to HairStyle.LONG)
        )
        val hairIds = linkedMapOf<String, Int>()
        val hairLabels = linkedMapOf<String, String>()
        for ((key, pair) in hairOptions) {
            val id = nextId++
            hairIds[key] = id
            hairLabels[key] = pair.first
            save(id, HeroRenderer.appearanceSheet(baseLook.copy(hair = pair.second), HeroAppearancePart.HAIR, frames, cellWidth, cellHeight))
        }

        val shirtOptions = listOf(
            "shirt" to ("Shirt" to TopStyle.SHIRT),
            "sweater" to ("Cozy Sweater" to TopStyle.SWEATER),
            "overalls" to ("Overalls" to TopStyle.OVERALLS),
            "sundress" to ("Sundress" to TopStyle.SUNDRESS),
            "vest" to ("Vest" to TopStyle.VEST),
            "tunic" to ("Tunic" to TopStyle.TUNIC)
        )
        val shirtIds = linkedMapOf<String, Int>()
        val shirtLabels = linkedMapOf<String, String>()
        for ((key, pair) in shirtOptions) {
            val id = nextId++
            shirtIds[key] = id
            shirtLabels[key] = pair.first
            save(id, HeroRenderer.appearanceSheet(baseLook.copy(top = pair.second), HeroAppearancePart.TOP, frames, cellWidth, cellHeight))
        }

        val pantsOptions = listOf(
            "trousers" to ("Trousers" to BottomStyle.TROUSERS),
            "shorts" to ("Shorts" to BottomStyle.SHORTS),
            "skirt" to ("Skirt" to BottomStyle.SKIRT)
        )
        val pantsIds = linkedMapOf<String, Int>()
        val pantsLabels = linkedMapOf<String, String>()
        for ((key, pair) in pantsOptions) {
            val id = nextId++
            pantsIds[key] = id
            pantsLabels[key] = pair.first
            save(id, HeroRenderer.appearanceSheet(baseLook.copy(bottom = pair.second), HeroAppearancePart.BOTTOM, frames, cellWidth, cellHeight))
        }

        // Extra cozy wearable overlays (straw sunhat & apron)
        val gearIds = linkedMapOf<String, Int>()
        val strawHatId = nextId++
        gearIds["straw_hat"] = strawHatId
        save(
            strawHatId,
            HeroRenderer.sheet(
                baseLook,
                frames,
                HeroGear(strawHatId, "straw_hat", HeroGearKind.STRAW_HAT, 0xE6C472FF.toInt(), 0xB84A3EFF.toInt()),
                cellWidth,
                cellHeight
            )
        )
        val apronId = nextId++
        gearIds["apron"] = apronId
        save(
            apronId,
            HeroRenderer.sheet(
                baseLook,
                frames,
                HeroGear(apronId, "apron", HeroGearKind.APRON, 0xF2E8D4FF.toInt(), 0xA8845CFF.toInt()),
                cellWidth,
                cellHeight
            )
        )

        val catalogJson = buildCatalogJson(bodyId, eyeId, hairIds, hairLabels, shirtIds, shirtLabels, pantsIds, pantsLabels)
        val updatedGameJson = if (writeGameJson) mergeIntoGameJson(gameDir.resolve("game.json"), catalogJson) else null

        return AppearanceKitResult(
            paperdollDir = paperdollDir,
            writtenFiles = written,
            bodySpriteId = bodyId,
            eyeSpriteId = eyeId,
            hairIds = hairIds,
            shirtIds = shirtIds,
            pantsIds = pantsIds,
            gearIds = gearIds,
            catalogJson = catalogJson,
            updatedGameJson = updatedGameJson
        )
    }

    private fun buildCatalogJson(
        bodyId: Int,
        eyeId: Int,
        hairIds: Map<String, Int>,
        hairLabels: Map<String, String>,
        shirtIds: Map<String, Int>,
        shirtLabels: Map<String, String>,
        pantsIds: Map<String, Int>,
        pantsLabels: Map<String, String>
    ): String {
        fun colorArray(items: List<Triple<String, String, String>>): String =
            items.joinToString(",\n      ") { (id, name, hex) ->
                """{ "id": "$id", "name": "$name", "hex": "$hex" }"""
            }

        fun layerArray(ids: Map<String, Int>, labels: Map<String, String>): String =
            ids.entries.joinToString(",\n      ") { (id, spriteId) ->
                """{ "id": "$id", "name": "${labels[id] ?: id}", "spriteId": $spriteId }"""
            }

        return """{
    "bodySpriteId": $bodyId,
    "skinTones": [
      ${colorArray(skinTones)}
    ],
    "eyeSpriteId": $eyeId,
    "eyeColors": [
      ${colorArray(eyeColors)}
    ],
    "hairStyles": [
      ${layerArray(hairIds, hairLabels)}
    ],
    "hairColors": [
      ${colorArray(hairColors)}
    ],
    "shirtStyles": [
      ${layerArray(shirtIds, shirtLabels)}
    ],
    "shirtColors": [
      ${colorArray(shirtColors)}
    ],
    "pantsStyles": [
      ${layerArray(pantsIds, pantsLabels)}
    ],
    "pantsColors": [
      ${colorArray(pantsColors)}
    ]
  }"""
    }

    private fun mergeIntoGameJson(gameJsonPath: Path, catalogJson: String): Path? {
        if (!Files.isRegularFile(gameJsonPath)) return null
        val raw = Files.readString(gameJsonPath)
        val root = JsonParser(raw).parse() as? JsonValue.Obj ?: return null
        val updated = if (root.entries.containsKey("appearance")) {
            val startKey = raw.indexOf("\"appearance\"")
            if (startKey < 0) return null
            val braceStart = raw.indexOf('{', startKey)
            if (braceStart < 0) return null
            var depth = 0
            var braceEnd = -1
            for (i in braceStart until raw.length) {
                when (raw[i]) {
                    '{' -> depth++
                    '}' -> {
                        depth--
                        if (depth == 0) {
                            braceEnd = i
                            break
                        }
                    }
                }
            }
            if (braceEnd < 0) return null
            raw.replaceRange(braceStart..braceEnd, catalogJson)
        } else {
            val closeIdx = raw.lastIndexOf('}')
            if (closeIdx < 0) return null
            val before = raw.substring(0, closeIdx).trimEnd()
            val comma = if (before.endsWith("{") || before.endsWith(",")) "" else ","
            "$before$comma\n  \"appearance\": $catalogJson\n}\n"
        }
        Files.writeString(gameJsonPath, updated)
        return gameJsonPath
    }
}
