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

/**
 * A browsable wiki of one game, built from its data files: every item, monster, spell, quest, recipe, shop, resource, map
 * and class, cross-linked (an item page says who drops it, who sells it and what it crafts into; a monster page says where it
 * spawns and what it is worth), plus a Balance page that works out the numbers a designer tunes (experience per hit point,
 * loot value per kill, crafting margins, how long a level takes) and flags what looks off.
 *
 * Pure: [pages] turns a [ContentCatalog] and the [game] rules into a map of file name to bytes, so the `gameWiki` tool can
 * write it to a folder and the server can serve it live, from the same code. Nothing is typed by hand; change a data file
 * and the wiki follows.
 */
class GameWiki(internal val game: CompiledGame, internal val catalog: ContentCatalog) {
    internal val gameName = game.definition.name
    internal val items = catalog.items
    internal val npcs = catalog.npcs
    internal val lifeVital = game.lifeVitalId

    /** Server ticks per second, to show times in seconds. */
    internal val tps = 20.0

    internal val currencyName: String = items.values.filter { it.type == ItemType.CURRENCY }.minByOrNull { it.id }?.name ?: "gold"

    // ---- Cross-reference indexes -------------------------------------------------------------------------------------

    internal class DropSource(val npc: NpcDefinition, val min: Int, val max: Int, val chancePpm: Long)
    internal class ShopSource(val shop: ShopDefinition, val price: Long, val currency: String)

    internal val droppedBy: Map<Int, List<DropSource>> = buildMap<Int, MutableList<DropSource>> {
        for (n in npcs.values) for (d in n.drops) getOrPut(d.itemId) { mutableListOf() } += DropSource(n, d.minAmount, d.maxAmount, d.chancePpm)
    }
    internal val soldBy: Map<Int, List<ShopSource>> = buildMap<Int, MutableList<ShopSource>> {
        for (s in catalog.shops.values) for (e in s.entries) {
            val base = e.priceOverride.takeIf { it > 0 } ?: items[e.itemId]?.price ?: 0
            val price = if (e.priceOverride > 0) e.priceOverride.toLong() else base.toLong() * s.buyRatePercent / 100
            getOrPut(e.itemId) { mutableListOf() } += ShopSource(s, price, items[e.currencyItemId]?.name ?: currencyName)
        }
    }
    internal val craftedBy: Map<Int, List<RecipeDefinition>> = catalog.recipes.values.groupBy { it.outputItemId }
    internal val usedIn: Map<Int, List<RecipeDefinition>> = buildMap<Int, MutableList<RecipeDefinition>> {
        for (r in catalog.recipes.values) for (i in r.ingredients) getOrPut(i.itemId) { mutableListOf() } += r
    }
    internal val gatheredFrom: Map<Int, List<ResourceDefinition>> = buildMap<Int, MutableList<ResourceDefinition>> {
        for (r in catalog.resources.values) {
            getOrPut(r.rewardItemId) { mutableListOf() } += r
            for (b in r.bonusDrops) getOrPut(b.itemId) { mutableListOf() } += r
        }
    }
    internal val questRewards: Map<Int, List<QuestDefinition>> = buildMap<Int, MutableList<QuestDefinition>> {
        for (q in catalog.quests.values) for (i in q.reward.items) getOrPut(i.itemId) { mutableListOf() } += q
    }
    internal val startingItemOf: Map<Int, List<ClassDefinition>> = buildMap<Int, MutableList<ClassDefinition>> {
        for (c in catalog.classes.values) for (i in c.startingItems) getOrPut(i.itemId) { mutableListOf() } += c
    }
    internal val spawnsByNpc: Map<Int, Map<MapDefinition, Int>> = buildMap<Int, MutableMap<MapDefinition, Int>> {
        for (m in catalog.maps.values) for (s in m.npcSpawns) {
            val per = getOrPut(s.npcId) { linkedMapOf() }
            per[m] = (per[m] ?: 0) + 1
        }
    }
    /** Maps whose generated floors can contain each NPC (a generator lists its monsters and its boss), so they count as placed. */
    internal val generatedOn: Map<Int, List<MapDefinition>> = buildMap<Int, MutableList<MapDefinition>> {
        for (m in catalog.maps.values) m.generator?.let { g ->
            (g.monsters.map { it.npcId } + listOfNotNull(g.bossNpcId.takeIf { it != 0 })).distinct().forEach { getOrPut(it) { mutableListOf() } += m }
        }
    }

    internal fun isPlaced(npcId: Int): Boolean = (spawnsByNpc[npcId]?.isNotEmpty() == true) || generatedOn.containsKey(npcId)

    internal val questsForNpc: Map<Int, List<QuestDefinition>> = buildMap<Int, MutableList<QuestDefinition>> {
        for (q in catalog.quests.values) for (o in q.objectives) {
            if (o.type == QuestObjectiveType.KILL_NPC || o.type == QuestObjectiveType.TALK_TO_NPC) getOrPut(o.targetId) { mutableListOf() } += q
        }
    }

    // ---- Names and links ---------------------------------------------------------------------------------------------

    internal fun itemLink(id: Int): String = items[id]?.let { link("item-$id.html", it.name) } ?: "<span class=\"bad\">item #$id (missing)</span>"
    internal fun npcLink(id: Int): String = npcs[id]?.let { link("npc-$id.html", it.name) } ?: "<span class=\"bad\">npc #$id (missing)</span>"
    internal fun spellLink(id: Int): String = catalog.spells[id]?.let { link("spell-$id.html", it.name) } ?: "<span class=\"bad\">spell #$id (missing)</span>"
    internal fun mapLink(id: Int): String = catalog.maps[id]?.let { link("map-$id.html", it.name) } ?: "<span class=\"bad\">map #$id (missing)</span>"
    internal fun questLink(q: QuestDefinition) = link("quest-${q.id}.html", q.name)
    internal fun classLink(id: Int): String = catalog.classes[id]?.let { link("class-$id.html", it.name) } ?: "class #$id"
    internal fun attrName(id: String): String = game.definition.attributes.firstOrNull { it.id == id }?.name ?: id
    internal fun vitalName(id: String): String = game.definition.vitals.firstOrNull { it.id == id }?.name ?: id

    internal fun pct(ppm: Long): String = trim(ppm / 10_000.0) + "%"
    internal fun trim(v: Double): String = if (v == Math.floor(v) && !v.isInfinite()) String.format(Locale.ROOT, "%,.0f", v) else String.format(Locale.ROOT, "%,.2f", v).trimEnd('0').trimEnd('.')
    internal fun money(v: Number): String = String.format(Locale.ROOT, "%,d", v.toLong())
    internal fun seconds(ticks: Int): String = trim(ticks / tps) + " s"
    internal fun amountRange(min: Int, max: Int) = if (min == max) "$min" else "$min-$max"

    internal fun isMonster(n: NpcDefinition) = (n.behavior == NpcBehavior.PASSIVE || n.behavior == NpcBehavior.ATTACK_ON_SIGHT) && n.xpReward > 0L

    // ---- Derived balance numbers -------------------------------------------------------------------------------------

    /** What fighting a monster is worth, worked out from its data. */
    class MonsterStats(
        val npc: NpcDefinition,
        val hp: Int,
        /** Damage per second of its basic attack. */
        val dps: Double,
        val xpPerHp: Double,
        /** Expected value of one kill's loot at item base prices (chance x average amount x price). */
        val lootValue: Double,
        /** Kills of this monster that fill a level for a character of its level; null at the level cap. */
        val killsPerLevel: Double?,
        val spawns: Int
    )

    fun monsterStats(n: NpcDefinition): MonsterStats {
        val hp = n.vitals[lifeVital] ?: 0
        val dps = n.attackDamage / (n.attackSpeedTicks.coerceAtLeast(1) / tps)
        val loot = n.drops.sumOf { d ->
            val price = items[d.itemId]?.price ?: 0
            d.chancePpm / 1_000_000.0 * (d.minAmount + d.maxAmount) / 2.0 * price
        }
        val need = game.xpToNext(n.level.coerceAtLeast(1))
        return MonsterStats(
            n, hp, dps, if (hp > 0) n.xpReward.toDouble() / hp else 0.0, loot,
            need?.let { if (n.xpReward > 0) it.toDouble() / n.xpReward else null },
            spawnsByNpc[n.id]?.values?.sum() ?: 0
        )
    }

    internal val monsters: List<NpcDefinition> = npcs.values.filter(::isMonster).sortedWith(compareBy({ it.level }, { it.id }))
    internal val stats: Map<Int, MonsterStats> = monsters.associate { it.id to monsterStats(it) }

    internal fun median(values: List<Double>): Double {
        if (values.isEmpty()) return 0.0
        val s = values.sorted()
        return if (s.size % 2 == 1) s[s.size / 2] else (s[s.size / 2 - 1] + s[s.size / 2]) / 2.0
    }

    /** What stands out about a monster against the others within 5 levels of it (needs at least 3 of them). */
    fun flagsFor(m: MonsterStats): List<String> {
        val peers = stats.values.filter { it.npc.id != m.npc.id && kotlin.math.abs(it.npc.level - m.npc.level) <= 5 }
        val out = mutableListOf<String>()
        if (m.hp <= 0) out += "no HP"
        if (m.npc.drops.isEmpty()) out += "no drops"
        if (!isPlaced(m.npc.id)) out += "never spawns"
        if (peers.size >= 3) {
            fun check(label: String, mine: Double, theirs: List<Double>) {
                val med = median(theirs)
                if (med <= 0.0) return
                if (mine < med * 0.5) out += "$label low" else if (mine > med * 2.0) out += "$label high"
            }
            check("XP per HP", m.xpPerHp, peers.map { it.xpPerHp })
            check("DPS", m.dps, peers.map { it.dps })
            check("HP", m.hp.toDouble(), peers.map { it.hp.toDouble() })
            if (m.npc.drops.isNotEmpty()) check("loot", m.lootValue, peers.filter { it.npc.drops.isNotEmpty() }.map { it.lootValue })
        }
        return out
    }

    // ---- Pages -------------------------------------------------------------------------------------------------------

    internal val out = linkedMapOf<String, ByteArray>()
    internal val searchEntries = mutableListOf<Triple<String, String, String>>()

    internal fun put(name: String, title: String, current: String, body: String) {
        out[name] = WikiHtml.page(title, gameName, current, body).toByteArray(Charsets.UTF_8)
    }

    internal fun search(kind: String, name: String, href: String) { searchEntries += Triple(kind, name, href) }

    /** Every file of the site: file name to contents. */
    fun pages(): Map<String, ByteArray> {
        if (out.isNotEmpty()) return out
        items.values.sortedBy { it.id }.forEach { itemPage(it); search("Item", it.name, "item-${it.id}.html") }
        npcs.values.sortedBy { it.id }.forEach { npcPage(it); search(if (isMonster(it)) "Monster" else "NPC", it.name, "npc-${it.id}.html") }
        catalog.spells.values.sortedBy { it.id }.forEach { spellPage(it); search("Spell", it.name, "spell-${it.id}.html") }
        catalog.quests.values.sortedBy { it.id }.forEach { questPage(it); search("Quest", it.name, "quest-${it.id}.html") }
        catalog.shops.values.sortedBy { it.id }.forEach { shopPage(it); search("Shop", it.name, "shop-${it.id}.html") }
        catalog.maps.values.sortedBy { it.id }.forEach { mapPage(it); search("Map", it.name, "map-${it.id}.html") }
        catalog.classes.values.sortedBy { it.id }.forEach { classPage(it); search("Class", it.name, "class-${it.id}.html") }
        catalog.recipes.values.forEach { search("Recipe", it.name, "recipes.html") }
        catalog.resources.values.forEach { search("Resource", it.name, "resources.html") }
        itemsIndex(); monstersIndex(); npcsIndex(); spellsIndex(); questsIndex(); recipesIndex(); shopsIndex(); resourcesIndex(); mapsIndex(); classesIndex()
        balancePage()
        homePage()
        out["wiki.css"] = WikiHtml.CSS.toByteArray(Charsets.UTF_8)
        out["wiki.js"] = WikiHtml.JS.toByteArray(Charsets.UTF_8)
        out["search-index.js"] = searchIndexJs().toByteArray(Charsets.UTF_8)
        return out
    }

    internal fun searchIndexJs(): String = buildString {
        append("window.WIKI_INDEX=[")
        searchEntries.sortedBy { it.second.lowercase() }.forEachIndexed { i, (kind, name, href) ->
            if (i > 0) append(',')
            append('[').append(jsString(kind)).append(',').append(jsString(name)).append(',').append(jsString(href)).append(']')
        }
        append("];")
    }

    internal fun jsString(s: String): String = buildString {
        append('"')
        for (c in s) when (c) {
            '"' -> append("\\\""); '\\' -> append("\\\\"); '\n' -> append("\\n"); '<' -> append("\\u003c"); '>' -> append("\\u003e")
            else -> append(c)
        }
        append('"')
    }

    internal fun homePage() {
        val counts = listOf(
            "Items" to (items.size to "items.html"), "Monsters" to (monsters.size to "monsters.html"),
            "NPCs" to ((npcs.size - monsters.size) to "npcs.html"), "Spells" to (catalog.spells.size to "spells.html"),
            "Quests" to (catalog.quests.size to "quests.html"), "Recipes" to (catalog.recipes.size to "recipes.html"),
            "Shops" to (catalog.shops.size to "shops.html"), "Resources" to (catalog.resources.size to "resources.html"),
            "Maps" to (catalog.maps.size to "maps.html"), "Classes" to (catalog.classes.size to "classes.html")
        )
        val body = buildString {
            if (game.definition.description.isNotBlank()) append("<p>${esc(game.definition.description)}</p>")
            append("<div class=\"cards\">")
            for ((label, v) in counts) append("<a class=\"card\" href=\"${v.second}\"><b>${v.first}</b>${esc(label)}</a>")
            append("</div>")
            append("<h2>For designers</h2><p>The <a href=\"balance.html\">Balance</a> page works out experience per hit point, loot value per kill, ")
            append("crafting margins and the experience curve from the data files, and flags what stands out. Every table sorts (click a heading) and filters.</p>")
            append(WikiHtml.facts(listOf(
                "Game id" to esc(game.definition.id),
                "Max level" to "${game.definition.progression.maxLevel}",
                "Attributes" to esc(game.definition.attributes.joinToString(", ") { it.name }),
                "Vitals" to esc(game.definition.vitals.joinToString(", ") { it.name }),
                "Currency" to esc(currencyName)
            )))
        }
        put("index.html", "Home", "index.html", body)
    }

    // ---- Items -------------------------------------------------------------------------------------------------------

    internal fun itemStats(i: ItemDefinition): String {
        val parts = mutableListOf<String>()
        if (i.attackDamage != 0) parts += "Attack ${i.attackDamage}"
        if (i.armorDefense != 0) parts += "Defense ${i.armorDefense}"
        if (i.type == ItemType.WEAPON) parts += "speed ${seconds(i.attackSpeedTicks)}"
        if (i.rangeTiles > 1) parts += "range ${i.rangeTiles}"
        i.attributeBonuses.forEach { (k, v) -> parts += "${if (v >= 0) "+" else ""}$v ${attrName(k)}" }
        i.vitalMaxBonuses.forEach { (k, v) -> parts += "${if (v >= 0) "+" else ""}$v max ${vitalName(k)}" }
        i.restore.forEach { (k, v) -> parts += "restores $v ${vitalName(k)}" }
        return parts.joinToString(", ")
    }

    internal fun itemsIndex() {
        val rows = items.values.sortedBy { it.id }.map { i ->
            listOf(
                num(i.id), rawCell(link("item-${i.id}.html", i.name), null), cell(i.type.name.lowercase().replace('_', ' ')),
                num(i.levelReq), num(i.price), cell(itemStats(i)),
                num((droppedBy[i.id]?.size ?: 0) + (soldBy[i.id]?.size ?: 0) + (craftedBy[i.id]?.size ?: 0) + (gatheredFrom[i.id]?.size ?: 0))
            )
        }
        put("items.html", "Items", "items.html", WikiHtml.table(listOf("ID", "Name", "Type", "Level", "Price", "Stats", "Sources"), rows, "t-items"))
    }

    internal fun itemPage(i: ItemDefinition) {
        val body = buildString {
            if (i.description.isNotBlank()) append("<p>${esc(i.description)}</p>")
            val facts = mutableListOf<Pair<String, String>>()
            facts += "Type" to esc(i.type.name.lowercase().replace('_', ' '))
            facts += "Level required" to "${i.levelReq}"
            facts += "Base price" to "${money(i.price)} $currencyName"
            if (i.classReqIds.isNotEmpty()) facts += "Classes" to i.classReqIds.joinToString(", ") { classLink(it) }
            if (i.attributeReq.isNotEmpty()) facts += "Requires" to esc(i.attributeReq.entries.joinToString(", ") { "${it.value} ${attrName(it.key)}" })
            itemStats(i).takeIf { it.isNotEmpty() }?.let { facts += "Stats" to esc(it) }
            if (i.weaponType.isNotBlank()) facts += "Weapon type" to esc(i.weaponType)
            if (i.teachSpellId != 0) facts += "Teaches" to spellLink(i.teachSpellId)
            if (i.nextTierItemId != 0) facts += "Upgrades to" to itemLink(i.nextTierItemId)
            if (i.boundOnPickup) facts += "Binding" to "bound when picked up"
            if (i.stackable) facts += "Stack size" to "${i.maxStack}"
            append(WikiHtml.facts(facts))

            droppedBy[i.id]?.let { list ->
                append("<h2>Dropped by</h2>")
                append(WikiHtml.table(listOf("Monster", "Level", "Chance", "Amount"), list.sortedBy { it.npc.level }.map {
                    listOf(rawCell(npcLink(it.npc.id)), num(it.npc.level), cell(pct(it.chancePpm), it.chancePpm), cell(amountRange(it.min, it.max)))
                }, "t-dropped", false))
            }
            soldBy[i.id]?.let { list ->
                append("<h2>Sold by</h2>")
                append(WikiHtml.table(listOf("Shop", "Price"), list.map {
                    listOf(rawCell(link("shop-${it.shop.id}.html", it.shop.name)), cell("${money(it.price)} ${it.currency}", it.price))
                }, "t-sold", false))
            }
            craftedBy[i.id]?.let { list ->
                append("<h2>Crafted by</h2><ul>")
                list.forEach { r -> append("<li>${esc(r.name)}: ${r.ingredients.joinToString(", ") { "${it.amount}x ${itemLink(it.itemId)}" }} (${esc(r.stationType.name.lowercase().replace('_', ' '))}, level ${r.levelReq})</li>") }
                append("</ul>")
            }
            usedIn[i.id]?.let { list ->
                append("<h2>Used in recipes</h2><ul>")
                list.forEach { r -> append("<li>${esc(r.name)} makes ${r.outputAmount}x ${itemLink(r.outputItemId)}</li>") }
                append("</ul>")
            }
            gatheredFrom[i.id]?.let { list ->
                append("<h2>Gathered from</h2><ul>")
                list.distinctBy { it.id }.forEach { r -> append("<li>${esc(r.name)} (${esc(r.category.name.lowercase().replace('_', ' '))})</li>") }
                append("</ul>")
            }
            questRewards[i.id]?.let { list ->
                append("<h2>Quest reward</h2><ul>")
                list.forEach { q -> append("<li>${questLink(q)} (level ${q.levelReq})</li>") }
                append("</ul>")
            }
            startingItemOf[i.id]?.let { list ->
                append("<h2>Starting item of</h2><p>${list.joinToString(", ") { classLink(it.id) }}</p>")
            }
            if (droppedBy[i.id] == null && soldBy[i.id] == null && craftedBy[i.id] == null && gatheredFrom[i.id] == null &&
                questRewards[i.id] == null && startingItemOf[i.id] == null && i.type != ItemType.CURRENCY
            ) {
                append("<p class=\"note warn\">Nothing in the data gives this item to a player.</p>")
            }
        }
        put("item-${i.id}.html", i.name, "items.html", body)
    }

    // ---- Monsters and NPCs -------------------------------------------------------------------------------------------

    internal fun monstersIndex() {
        val rows = monsters.map { n ->
            val m = stats.getValue(n.id)
            val flags = flagsFor(m)
            listOf(
                num(n.id), rawCell(link("npc-${n.id}.html", n.name)), num(n.level), num(m.hp), num(n.attackDamage),
                num(round1(m.dps)), num(n.xpReward), num(round2(m.xpPerHp)), num(round1(m.lootValue)),
                if (m.killsPerLevel != null) num(round1(m.killsPerLevel)) else cell("-"), num(m.spawns),
                rawCell(if (flags.isEmpty()) "" else "<span class=\"warn\">${esc(flags.joinToString(", "))}</span>")
            )
        }
        val intro = "<p class=\"muted\">Monsters are the creatures fought for experience. <b>DPS</b> is basic attack damage per second; " +
            "<b>XP/HP</b> is experience per hit point; <b>Loot</b> is the expected base price of one kill's drops; <b>Kills/level</b> is how many " +
            "kills of it a character of its level needs to level up. <b>Flags</b> mark values far from other monsters within 5 levels.</p>"
        put("monsters.html", "Monsters", "monsters.html", intro + WikiHtml.table(
            listOf("ID", "Name", "Level", "HP", "Damage", "DPS", "XP", "XP/HP", "Loot", "Kills/level", "Spawns", "Flags"), rows, "t-monsters"
        ))
    }

    internal fun npcsIndex() {
        val rows = npcs.values.filter { !isMonster(it) }.sortedBy { it.id }.map { n ->
            listOf(
                num(n.id), rawCell(link("npc-${n.id}.html", n.name)), cell(n.title), cell(n.behavior.name.lowercase().replace('_', ' ')),
                num(n.level), rawCell(if (n.shopId != 0) link("shop-${n.shopId}.html", catalog.shops[n.shopId]?.name ?: "shop ${n.shopId}") else ""),
                num(spawnsByNpc[n.id]?.values?.sum() ?: 0)
            )
        }
        put("npcs.html", "NPCs", "npcs.html", WikiHtml.table(listOf("ID", "Name", "Title", "Behavior", "Level", "Shop", "Spawns"), rows, "t-npcs"))
    }

    internal fun npcPage(n: NpcDefinition) {
        val body = buildString {
            if (n.chatGreeting.isNotBlank()) append("<p><i>${esc(n.chatGreeting)}</i></p>")
            val facts = mutableListOf<Pair<String, String>>()
            if (n.title.isNotBlank()) facts += "Title" to esc(n.title)
            facts += "Behavior" to esc(n.behavior.name.lowercase().replace('_', ' '))
            facts += "Level" to "${n.level}"
            if (isMonster(n)) {
                val m = stats.getValue(n.id)
                n.vitals.forEach { (k, v) -> facts += vitalName(k) to "$v" }
                n.attributes.takeIf { it.isNotEmpty() }?.let { facts += "Attributes" to esc(it.entries.joinToString(", ") { e -> "${attrName(e.key)} ${e.value}" }) }
                facts += "Attack" to "${n.attackDamage} every ${seconds(n.attackSpeedTicks)} (${round1(m.dps)} DPS)"
                facts += "Aggro / leash" to "${n.aggroRangeTiles} / ${n.leashRangeTiles} tiles"
                facts += "Experience" to "${money(n.xpReward)} (${round2(m.xpPerHp)} per HP)"
                m.killsPerLevel?.let { facts += "Kills to level" to "${round1(it)} at level ${n.level}" }
                facts += "Loot value per kill" to "${round1(m.lootValue)} $currencyName at base prices"
                val flags = flagsFor(m)
                if (flags.isNotEmpty()) facts += "Stands out" to "<span class=\"warn\">${esc(flags.joinToString(", "))}</span>"
            }
            if (n.spellIds.isNotEmpty()) facts += "Spells" to n.spellIds.joinToString(", ") { spellLink(it) }
            if (n.shopId != 0) facts += "Shop" to (catalog.shops[n.shopId]?.let { link("shop-${it.id}.html", it.name) } ?: "shop #${n.shopId} (missing)")
            append(WikiHtml.facts(facts))

            if (n.drops.isNotEmpty()) {
                append("<h2>Drops</h2>")
                append(WikiHtml.table(listOf("Item", "Chance", "Amount", "Expected value"), n.drops.sortedByDescending { it.chancePpm }.map { d ->
                    val ev = d.chancePpm / 1_000_000.0 * (d.minAmount + d.maxAmount) / 2.0 * (items[d.itemId]?.price ?: 0)
                    listOf(rawCell(itemLink(d.itemId)), cell(pct(d.chancePpm), d.chancePpm), cell(amountRange(d.minAmount, d.maxAmount)), num(round2(ev)))
                }, "t-drops", false))
            }
            spawnsByNpc[n.id]?.takeIf { it.isNotEmpty() }?.let { per ->
                append("<h2>Found on</h2><ul>")
                per.forEach { (map, count) -> append("<li>${mapLink(map.id)}: $count spawn${if (count == 1) "" else "s"}</li>") }
                append("</ul>")
            }
            generatedOn[n.id]?.let { list ->
                append("<h2>Generated floors</h2><p>Appears on the generated floors of ${list.joinToString(", ") { mapLink(it.id) }}.</p>")
            }
            questsForNpc[n.id]?.let { list ->
                append("<h2>Quests</h2><ul>")
                list.forEach { append("<li>${questLink(it)} (level ${it.levelReq})</li>") }
                append("</ul>")
            }
        }
        put("npc-${n.id}.html", n.name, if (isMonster(n)) "monsters.html" else "npcs.html", body)
    }

    // ---- Spells ------------------------------------------------------------------------------------------------------

    internal val markerColours = listOf(
        Color(0xFF, 0x4D, 0x4D), Color(0xFF, 0xB0, 0x2E), Color(0xFF, 0xF0, 0x5A), Color(0xC8, 0x6B, 0xFF),
        Color(0xFF, 0x6B, 0xC8), Color(0x5A, 0xE6, 0xE6), Color(0xFF, 0xFF, 0xFF), Color(0xB8, 0xFF, 0x5A)
    )

    internal val questObjectiveItems: Set<Int> =
        catalog.quests.values.flatMap { q -> q.objectives.filter { it.type == QuestObjectiveType.COLLECT_ITEM }.map { it.targetId } }.toSet()

}
