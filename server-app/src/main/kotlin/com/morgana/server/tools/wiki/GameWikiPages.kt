package com.morgana.server.tools.wiki

import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.explore.WorldMapTerrain
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.validation.ContentCatalog
import com.morgana.server.tools.wiki.WikiHtml.Cell
import com.morgana.server.tools.wiki.WikiHtml.cell
import com.morgana.server.tools.wiki.WikiHtml.esc
import com.morgana.server.tools.wiki.WikiHtml.link
import com.morgana.server.tools.wiki.WikiHtml.num
import com.morgana.server.tools.wiki.WikiHtml.rawCell
import java.awt.Color
import java.awt.image.BufferedImage
import java.io.ByteArrayOutputStream
import java.util.Locale
import javax.imageio.ImageIO


internal fun GameWiki.spellsIndex() {
    val rows = catalog.spells.values.sortedBy { it.id }.map { s ->
        val cd = s.cooldownTicks / tps
        val perSecond = if (cd > 0) s.basePower * s.hitCount.coerceAtLeast(1) / cd else 0.0
        listOf(
            num(s.id), rawCell(link("spell-${s.id}.html", s.name)), cell(s.targetType.name.lowercase().replace('_', ' ')), num(s.levelReq),
            cell(s.costs.entries.joinToString(", ") { "${it.value} ${vitalName(it.key)}" }), num(s.basePower), num(round1(cd)), num(round1(perSecond)),
            cell(if (s.classReqIds.isEmpty()) "any" else s.classReqIds.joinToString(", ") { catalog.classes[it]?.name ?: "#$it" })
        )
    }
    put("spells.html", "Spells", "spells.html", "<p class=\"muted\"><b>Power/s</b> is base power times hits divided by the cooldown in seconds.</p>" +
        WikiHtml.table(listOf("ID", "Name", "Target", "Level", "Cost", "Power", "Cooldown s", "Power/s", "Classes"), rows, "t-spells"))
}

internal fun GameWiki.spellPage(s: SpellDefinition) {
    val body = buildString {
        if (s.description.isNotBlank()) append("<p>${esc(s.description)}</p>")
        val f = mutableListOf<Pair<String, String>>()
        f += "Target" to esc(s.targetType.name.lowercase().replace('_', ' '))
        f += "Level required" to "${s.levelReq}"
        f += "Classes" to if (s.classReqIds.isEmpty()) "any" else s.classReqIds.joinToString(", ") { classLink(it) }
        if (s.costs.isNotEmpty()) f += "Cost" to esc(s.costs.entries.joinToString(", ") { "${it.value} ${vitalName(it.key)}" })
        f += (if (s.isHealing) "Healing" else "Power") to "${s.basePower}${if (s.hitCount > 1) " x ${s.hitCount} hits" else ""}"
        f += "Cast / cooldown" to "${seconds(s.castTimeTicks)} / ${seconds(s.cooldownTicks)}"
        f += "Range" to "${s.rangeTiles} tiles${if (s.aoeRadiusTiles > 0) ", radius ${s.aoeRadiusTiles}" else ""}"
        s.statusEffectType?.let { f += "Effect" to esc("${it.name.lowercase().replace('_', ' ')} ${s.statusMagnitude} for ${seconds(s.statusDurationTicks)}") }
        f += "Spell levels" to "up to ${s.maxSpellLevel} (${s.castsPerLevel} casts each)"
        append(WikiHtml.facts(f))
        val books = items.values.filter { it.teachSpellId == s.id }
        if (books.isNotEmpty()) append("<h2>Taught by</h2><p>${books.joinToString(", ") { itemLink(it.id) }}</p>")
        val users = npcs.values.filter { s.id in it.spellIds }
        if (users.isNotEmpty()) append("<h2>Used by</h2><p>${users.joinToString(", ") { npcLink(it.id) }}</p>")
    }
    put("spell-${s.id}.html", s.name, "spells.html", body)
}

// ---- Quests ------------------------------------------------------------------------------------------------------

internal fun GameWiki.objectiveText(o: com.morgana.domain.event.QuestObjective): String {
    val target = when (o.type) {
        QuestObjectiveType.KILL_NPC, QuestObjectiveType.TALK_TO_NPC -> npcLink(o.targetId)
        QuestObjectiveType.COLLECT_ITEM -> itemLink(o.targetId)
        QuestObjectiveType.HARVEST_RESOURCE -> catalog.resources[o.targetId]?.name?.let(::esc) ?: "resource #${o.targetId}"
        QuestObjectiveType.CRAFT_RECIPE -> catalog.recipes[o.targetId]?.name?.let(::esc) ?: "recipe #${o.targetId}"
        QuestObjectiveType.VISIT_MAP -> mapLink(o.targetId)
    }
    val verb = when (o.type) {
        QuestObjectiveType.KILL_NPC -> "Defeat"; QuestObjectiveType.COLLECT_ITEM -> "Collect"; QuestObjectiveType.TALK_TO_NPC -> "Talk to"
        QuestObjectiveType.HARVEST_RESOURCE -> "Gather from"; QuestObjectiveType.CRAFT_RECIPE -> "Craft"; QuestObjectiveType.VISIT_MAP -> "Visit"
    }
    return "$verb ${if (o.requiredCount > 1) "${o.requiredCount}x " else ""}$target"
}

internal fun GameWiki.questsIndex() {
    val rows = catalog.quests.values.sortedWith(compareBy({ it.levelReq }, { it.id })).map { q ->
        val need = game.xpToNext(q.levelReq.coerceAtLeast(1))
        listOf(
            num(q.id), rawCell(link("quest-${q.id}.html", q.name)), num(q.levelReq), num(q.objectives.size), num(q.reward.xp),
            if (need != null && need > 0) cell("${round1(q.reward.xp * 100.0 / need)}%", round1(q.reward.xp * 100.0 / need)) else cell("-"),
            num(q.reward.currencyAmount), cell(if (q.repeatable) "yes" else "")
        )
    }
    put("quests.html", "Quests", "quests.html", "<p class=\"muted\"><b>% of level</b> is the quest's experience against what a character at its level requirement needs to level up.</p>" +
        WikiHtml.table(listOf("ID", "Name", "Level", "Objectives", "XP", "% of level", currencyName.replaceFirstChar { it.uppercase() }, "Repeatable"), rows, "t-quests"))
}

internal fun GameWiki.questPage(q: QuestDefinition) {
    val body = buildString {
        if (q.summary.isNotBlank()) append("<p>${esc(q.summary)}</p>")
        val f = mutableListOf<Pair<String, String>>()
        f += "Level required" to "${q.levelReq}"
        if (q.prerequisiteQuestIds.isNotEmpty()) f += "After" to q.prerequisiteQuestIds.joinToString(", ") { id -> catalog.quests[id]?.let { questLink(it) } ?: "quest #$id" }
        if (q.repeatable) f += "Repeatable" to "yes"
        f += "Reward" to buildString {
            append("${money(q.reward.xp)} XP, ${money(q.reward.currencyAmount)} $currencyName")
            q.reward.items.forEach { append(", ${it.amount}x ${itemLink(it.itemId)}") }
            if (q.reward.teachSpellId != 0) append(", teaches ${spellLink(q.reward.teachSpellId)}")
        }
        append(WikiHtml.facts(f))
        append("<h2>Objectives</h2><ul>")
        q.objectives.forEach { append("<li>${objectiveText(it)}</li>") }
        append("</ul>")
        listOf("Offer" to q.startText, "In progress" to q.inProgressText, "Complete" to q.completionText).filter { it.second.isNotBlank() }.forEach { (k, v) ->
            append("<h2>$k text</h2><p>${esc(v)}</p>")
        }
        val next = catalog.quests.values.filter { q.id in it.prerequisiteQuestIds }
        if (next.isNotEmpty()) append("<h2>Unlocks</h2><p>${next.joinToString(", ") { questLink(it) }}</p>")
    }
    put("quest-${q.id}.html", q.name, "quests.html", body)
}

// ---- Recipes, shops, resources -----------------------------------------------------------------------------------

internal fun GameWiki.recipesIndex() {
    val rows = catalog.recipes.values.sortedBy { it.id }.map { r ->
        val cost = r.ingredients.sumOf { (items[it.itemId]?.price ?: 0).toLong() * it.amount }
        val value = (items[r.outputItemId]?.price ?: 0).toLong() * r.outputAmount
        listOf(
            num(r.id), cell(r.name), cell(r.stationType.name.lowercase().replace('_', ' ')), num(r.levelReq),
            rawCell(r.ingredients.joinToString(", ") { "${it.amount}x ${itemLink(it.itemId)}" }),
            rawCell("${r.outputAmount}x ${itemLink(r.outputItemId)}"), num(cost), num(value), num(value - cost), num(r.xpReward)
        )
    }
    put("recipes.html", "Recipes", "recipes.html", "<p class=\"muted\"><b>Margin</b> is the output's base price minus the ingredients' base prices.</p>" +
        WikiHtml.table(listOf("ID", "Recipe", "Station", "Level", "Ingredients", "Makes", "Cost", "Value", "Margin", "XP"), rows, "t-recipes"))
}

internal fun GameWiki.shopsIndex() {
    val rows = catalog.shops.values.sortedBy { it.id }.map { s ->
        val keepers = npcs.values.filter { it.shopId == s.id }
        listOf(
            num(s.id), rawCell(link("shop-${s.id}.html", s.name)), num(s.entries.size), cell("${s.buyRatePercent}%", s.buyRatePercent), cell("${s.sellRatePercent}%", s.sellRatePercent),
            rawCell(keepers.joinToString(", ") { npcLink(it.id) })
        )
    }
    put("shops.html", "Shops", "shops.html", "<p class=\"muted\"><b>Buy</b> is the price players pay as a percent of an item's base price; <b>Sell</b> is what the shop pays them.</p>" +
        WikiHtml.table(listOf("ID", "Shop", "Items", "Buy", "Sell", "Shopkeepers"), rows, "t-shops"))
}

internal fun GameWiki.shopPage(s: ShopDefinition) {
    val body = buildString {
        append(WikiHtml.facts(listOf(
            "Players pay" to "${s.buyRatePercent}% of base price", "Shop pays" to "${s.sellRatePercent}% of base price",
            "Shopkeepers" to (npcs.values.filter { it.shopId == s.id }.joinToString(", ") { npcLink(it.id) }.ifEmpty { "none" })
        )))
        append("<h2>For sale</h2>")
        append(WikiHtml.table(listOf("Item", "Level", "Price", "Currency"), s.entries.map { e ->
            val item = items[e.itemId]
            val price = if (e.priceOverride > 0) e.priceOverride.toLong() else (item?.price ?: 0).toLong() * s.buyRatePercent / 100
            listOf(rawCell(itemLink(e.itemId)), num(item?.levelReq ?: 0), num(price), cell(items[e.currencyItemId]?.name ?: currencyName))
        }, "t-shopitems", false))
    }
    put("shop-${s.id}.html", s.name, "shops.html", body)
}

internal fun GameWiki.resourcesIndex() {
    val rows = catalog.resources.values.sortedBy { it.id }.map { r ->
        listOf(
            num(r.id), cell(r.name), cell(r.category.name.lowercase().replace('_', ' ')), cell(r.requiredTool.name.lowercase()),
            rawCell(itemLink(r.rewardItemId)), cell("${r.minYield}-${r.maxYield}"), num(r.maxHealth), cell(seconds(r.respawnTicks), r.respawnTicks), num(r.xpReward)
        )
    }
    put("resources.html", "Resources", "resources.html", WikiHtml.table(listOf("ID", "Name", "Kind", "Tool", "Gives", "Yield", "Swings", "Respawn", "XP"), rows, "t-resources"))
}

// ---- Maps --------------------------------------------------------------------------------------------------------

internal fun GameWiki.hex(c: Color) = String.format("#%02x%02x%02x", c.red, c.green, c.blue)

internal fun GameWiki.monsterLevels(m: MapDefinition): List<Int> =
    m.npcSpawns.mapNotNull { npcs[it.npcId] }.filter(::isMonster).map { it.level }

internal fun GameWiki.mapsIndex() {
    val rows = catalog.maps.values.sortedBy { it.id }.map { m ->
        val lv = monsterLevels(m)
        listOf(
            num(m.id), rawCell(link("map-${m.id}.html", m.name)), cell("${m.width} x ${m.height}", m.width * m.height),
            cell(m.moral.name.lowercase().replace('_', ' ')),
            cell(if (lv.isEmpty()) "-" else if (lv.min() == lv.max()) "${lv.min()}" else "${lv.min()}-${lv.max()}", lv.minOrNull() ?: 0),
            num(lv.size), num(m.npcSpawns.size - lv.size)
        )
    }
    put("maps.html", "Maps", "maps.html", WikiHtml.table(listOf("ID", "Map", "Size", "Rules", "Monster levels", "Monsters", "Other NPCs"), rows, "t-maps"))
}

internal fun GameWiki.mapImage(m: MapDefinition, colourOf: Map<Int, Color>): ByteArray {
    val thumb = WorldMapTerrain.thumbnail(m)
    val px = (512 / maxOf(thumb.cols, thumb.rows)).coerceIn(2, 8)
    val img = BufferedImage(thumb.cols * px, thumb.rows * px, BufferedImage.TYPE_INT_RGB)
    val g = img.createGraphics()
    for (row in 0 until thumb.rows) for (col in 0 until thumb.cols) {
        g.color = when (thumb.at(col, row)) {
            WorldMapTerrain.BLOCKED -> Color(0x59, 0x61, 0x73)
            WorldMapTerrain.WATER -> Color(0x26, 0x59, 0xBF)
            WorldMapTerrain.WARP -> Color(0x33, 0xD9, 0xE6)
            else -> Color(0x2E, 0x61, 0x38)
        }
        g.fillRect(col * px, row * px, px, px)
    }
    val tilePx = px.toDouble() / thumb.scale
    for (s in m.npcSpawns) {
        val colour = colourOf[s.npcId] ?: continue
        val cx = ((s.spawnX + 0.5) * tilePx).toInt()
        val cy = ((s.spawnY + 0.5) * tilePx).toInt()
        val r = (px / 2 + 2).coerceAtLeast(3)
        g.color = Color.BLACK; g.fillOval(cx - r - 1, cy - r - 1, 2 * r + 2, 2 * r + 2)
        g.color = colour; g.fillOval(cx - r, cy - r, 2 * r, 2 * r)
    }
    g.dispose()
    val bytes = ByteArrayOutputStream()
    ImageIO.write(img, "png", bytes)
    return bytes.toByteArray()
}

internal fun GameWiki.mapPage(m: MapDefinition) {
    val spawnGroups = m.npcSpawns.groupBy { it.npcId }
    val monsterIds = spawnGroups.keys.filter { npcs[it]?.let(::isMonster) == true }.sortedBy { npcs[it]?.level ?: 0 }
    val colourOf = monsterIds.withIndex().associate { (i, id) -> id to markerColours[i % markerColours.size] }
    out["map-${m.id}.png"] = mapImage(m, colourOf)
    val warps = m.cells.withIndex().mapNotNull { (idx, c) ->
        (c.attribute as? TileAttribute.Warp)?.let { Triple(it, idx % m.width, idx / m.width) }
    }.groupBy { it.first.targetMapId }
    val body = buildString {
        val f = mutableListOf<Pair<String, String>>()
        f += "Size" to "${m.width} x ${m.height} tiles"
        f += "Rules" to esc(m.moral.name.lowercase().replace('_', ' '))
        if (m.isIndoors) f += "Setting" to "indoors"
        if (m.instanced) f += "Instanced" to "one copy per ${m.instanceOwner.name.lowercase()}"
        m.generator?.let { f += "Generated floors" to (if (it.bossNpcId != 0) "boss: ${npcLink(it.bossNpcId)}" else "yes") }
        val borders = listOf("North" to m.neighbors.northMapId, "South" to m.neighbors.southMapId, "East" to m.neighbors.eastMapId, "West" to m.neighbors.westMapId).filter { it.second != 0 }
        if (borders.isNotEmpty()) f += "Borders" to borders.joinToString(", ") { "${it.first}: ${mapLink(it.second)}" }
        append(WikiHtml.facts(f))
        append("<h2>Map</h2><p class=\"muted\">Terrain from the map's tiles: water blue, walls grey, warps cyan. Dots mark monster spawns, coloured as in the table below.</p>")
        append("<img class=\"map\" src=\"map-${m.id}.png\" alt=\"Map of ${esc(m.name)}\">")
        if (monsterIds.isNotEmpty()) {
            append("<h2>Monsters</h2>")
            append(WikiHtml.table(listOf("", "Monster", "Level", "HP", "XP", "Spawns", "Positions"), monsterIds.map { id ->
                val n = npcs.getValue(id)
                val slots = spawnGroups.getValue(id)
                listOf(
                    rawCell("<span style=\"color:${hex(colourOf.getValue(id))}\">&#9679;</span>"), rawCell(npcLink(id)), num(n.level),
                    num(stats[id]?.hp ?: 0), num(n.xpReward), num(slots.size),
                    cell(slots.take(8).joinToString(" ") { "(${it.spawnX},${it.spawnY})" } + if (slots.size > 8) " ..." else "")
                )
            }, "t-mapmonsters", false))
        }
        val others = spawnGroups.keys.filter { it !in monsterIds }.sorted()
        if (others.isNotEmpty()) {
            append("<h2>Other NPCs</h2><ul>")
            others.forEach { id -> append("<li>${npcLink(id)}${npcs[id]?.title?.takeIf { it.isNotBlank() }?.let { " <span class=\"muted\">(${esc(it)})</span>" } ?: ""}</li>") }
            append("</ul>")
        }
        if (warps.isNotEmpty()) {
            append("<h2>Warps</h2><ul>")
            warps.forEach { (target, list) -> append("<li>To ${mapLink(target)}: ${list.size} tile${if (list.size == 1) "" else "s"}, e.g. (${list.first().second}, ${list.first().third})</li>") }
            append("</ul>")
        }
    }
    put("map-${m.id}.html", m.name, "maps.html", body)
}

// ---- Classes -----------------------------------------------------------------------------------------------------

internal fun GameWiki.classesIndex() {
    val rows = catalog.classes.values.sortedBy { it.id }.map { c ->
        listOf(
            num(c.id), rawCell(link("class-${c.id}.html", c.name)),
            cell(c.baseAttributes.entries.joinToString(", ") { "${attrName(it.key)} ${it.value}" }),
            cell(c.autoStatGrowthPerLevel.entries.joinToString(", ") { "+${it.value} ${attrName(it.key)}" }), num(c.statPointsPerLevel)
        )
    }
    put("classes.html", "Classes", "classes.html", WikiHtml.table(listOf("ID", "Class", "Base attributes", "Growth per level", "Points per level"), rows, "t-classes", false))
}

internal fun GameWiki.classPage(c: ClassDefinition) {
    val body = buildString {
        if (c.description.isNotBlank()) append("<p>${esc(c.description)}</p>")
        append(WikiHtml.facts(listOf(
            "Base attributes" to esc(c.baseAttributes.entries.joinToString(", ") { "${attrName(it.key)} ${it.value}" }),
            "Automatic growth" to esc(c.autoStatGrowthPerLevel.entries.joinToString(", ") { "+${it.value} ${attrName(it.key)} per level" }.ifEmpty { "none" }),
            "Free points" to "${c.statPointsPerLevel} per level",
            "Starts on" to "${mapLink(c.startMapId)} at (${c.startX}, ${c.startY})"
        )))
        if (c.startingItems.isNotEmpty()) append("<h2>Starting items</h2><ul>" + c.startingItems.joinToString("") { "<li>${it.amount}x ${itemLink(it.itemId)}</li>" } + "</ul>")
        val spells = catalog.spells.values.filter { c.id in it.classReqIds || it.id in c.startingSpellIds }.sortedBy { it.levelReq }
        if (spells.isNotEmpty()) {
            append("<h2>${esc(c.abilityTerminology.pluralLabel)}</h2>")
            append(WikiHtml.table(listOf("Name", "Level", "Power", "Cooldown s"), spells.map {
                listOf(rawCell(spellLink(it.id)), num(it.levelReq), num(it.basePower), num(round1(it.cooldownTicks / tps)))
            }, "t-classspells", false))
        }
    }
    put("class-${c.id}.html", c.name, "classes.html", body)
}

// ---- Balance -----------------------------------------------------------------------------------------------------

internal fun GameWiki.balancePage() {
    val body = buildString {
        append("<p class=\"note\">Everything here is computed from the data files. The numbers are for comparing content with other content ")
        append("(is this monster worth more experience than its neighbours? does this recipe lose money?), not predictions of play.</p>")

        append("<h2>Experience curve</h2>")
        val maxLevel = game.definition.progression.maxLevel
        var cumulative = 0L
        val levels = (1 until maxLevel).map { lv ->
            val need = game.xpToNext(lv) ?: 0L
            cumulative += need
            val near = stats.values.filter { kotlin.math.abs(it.npc.level - lv) <= 2 }
            val avgXp = median(near.map { it.npc.xpReward.toDouble() })
            listOf(
                num(lv), num(need), num(cumulative),
                if (near.isEmpty()) cell("-") else num(round1(avgXp)),
                if (near.isEmpty() || avgXp <= 0) cell("-") else num(round1(need / avgXp)),
                num(near.size)
            )
        }
        append("<p class=\"muted\"><b>Typical kills</b> is the experience to the next level divided by the median experience of monsters within 2 levels. ")
        append("A jump in this column marks a level that will feel much slower or faster than its neighbours.</p>")
        append(WikiHtml.table(listOf("Level", "XP to next", "Total XP", "Median monster XP", "Typical kills", "Monsters nearby"), levels, "t-curve"))

        append("<h2>Monsters that stand out</h2>")
        val flagged = monsters.map { stats.getValue(it.id) to flagsFor(stats.getValue(it.id)) }.filter { it.second.isNotEmpty() }
        if (flagged.isEmpty()) append("<p class=\"good\">Nothing stands out.</p>") else {
            append(WikiHtml.table(listOf("Monster", "Level", "Flags"), flagged.map { (m, f) ->
                listOf(rawCell(npcLink(m.npc.id)), num(m.npc.level), cell(f.joinToString(", ")))
            }, "t-flagged"))
        }

        append("<h2>Loot per kill by level</h2>")
        append(WikiHtml.table(listOf("Monster", "Level", "HP", "XP", "Loot value", "Value per HP"), monsters.map { n ->
            val m = stats.getValue(n.id)
            listOf(rawCell(npcLink(n.id)), num(n.level), num(m.hp), num(n.xpReward), num(round1(m.lootValue)), num(if (m.hp > 0) round2(m.lootValue / m.hp) else 0.0))
        }, "t-loot"))

        append("<h2>Crafting that loses money</h2>")
        val losing = catalog.recipes.values.mapNotNull { r ->
            val cost = r.ingredients.sumOf { (items[it.itemId]?.price ?: 0).toLong() * it.amount }
            val value = (items[r.outputItemId]?.price ?: 0).toLong() * r.outputAmount
            if (value < cost) Triple(r, cost, value) else null
        }
        if (losing.isEmpty()) append("<p class=\"good\">Every recipe's output is worth at least its ingredients.</p>") else {
            append("<p class=\"muted\">Not necessarily wrong (crafting also gives experience), but worth a look.</p>")
            append(WikiHtml.table(listOf("Recipe", "Cost", "Value", "Margin"), losing.map { (r, c, v) -> listOf(cell(r.name), num(c), num(v), num(v - c)) }, "t-losing", false))
        }

        append("<h2>Shop loops</h2>")
        val loops = catalog.shops.values.flatMap { s ->
            s.entries.mapNotNull { e ->
                val item = items[e.itemId] ?: return@mapNotNull null
                val buy = if (e.priceOverride > 0) e.priceOverride.toLong() else item.price.toLong() * s.buyRatePercent / 100
                val sell = item.price.toLong() * s.sellRatePercent / 100
                if (e.currencyItemId == s.currencyItemId && sell > buy) Triple(s, item, buy to sell) else null
            }
        }
        if (loops.isEmpty()) append("<p class=\"good\">No shop pays more for an item than it sells it for.</p>") else {
            append("<p class=\"bad\">Buying and reselling these at the same shop makes money without limit.</p>")
            append(WikiHtml.table(listOf("Shop", "Item", "Buy", "Sell"), loops.map { (s, i, p) ->
                listOf(rawCell(link("shop-${s.id}.html", s.name)), rawCell(itemLink(i.id)), num(p.first), num(p.second))
            }, "t-loops", false))
        }

        append("<h2>Data problems</h2>")
        val unobtainable = items.values.filter { i ->
            i.type != ItemType.CURRENCY && droppedBy[i.id] == null && soldBy[i.id] == null && craftedBy[i.id] == null &&
                gatheredFrom[i.id] == null && questRewards[i.id] == null && startingItemOf[i.id] == null
        }.sortedBy { it.id }
        val unspawned = monsters.filter { !isPlaced(it.id) }
        val unusedMaterials = items.values.filter { it.type == ItemType.MATERIAL && usedIn[it.id] == null && it.id !in questObjectiveItems }.sortedBy { it.id }
        append("<ul>")
        append("<li>${unobtainable.size} item(s) nothing in the data gives a player${unobtainable.takeIf { it.isNotEmpty() }?.let { ": " + it.joinToString(", ") { i -> itemLink(i.id) } } ?: ""}</li>")
        append("<li>${unspawned.size} monster(s) that never spawn${unspawned.takeIf { it.isNotEmpty() }?.let { ": " + it.joinToString(", ") { n -> npcLink(n.id) } } ?: ""}</li>")
        append("<li>${unusedMaterials.size} material(s) no recipe or quest uses${unusedMaterials.takeIf { it.isNotEmpty() }?.let { ": " + it.joinToString(", ") { i -> itemLink(i.id) } } ?: ""}</li>")
        append("</ul>")
    }
    put("balance.html", "Balance", "balance.html", body)
}

internal fun GameWiki.round1(v: Double) = Math.round(v * 10.0) / 10.0
internal fun GameWiki.round2(v: Double) = Math.round(v * 100.0) / 100.0
