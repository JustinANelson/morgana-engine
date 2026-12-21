package com.morgana.domain.validation

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.ContentSchema
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.GearUpgradeKind
import com.morgana.domain.event.EventCondition
import com.morgana.domain.event.EventConditionType
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.game.VitalRole
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.map.TileAnimation
import com.morgana.domain.map.FloorGeneration
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable

/** Every authorable content collection (one JSON document per entry, one directory per collection). */
enum class ContentCollection(val directoryName: String, val filePrefix: String) {
    MAPS("maps", "map"),
    CLASSES("classes", "class"),
    ITEMS("items", "item"),
    NPCS("npcs", "npc"),
    SPELLS("spells", "spell"),
    SHOPS("shops", "shop"),
    RESOURCES("resources", "resource"),
    RECIPES("recipes", "recipe"),
    QUESTS("quests", "quest"),
    EVENTS("events", "event"),
    COMMON_EVENTS("common_events", "common_event"),
    ANIMATIONS("animations", "anim"),
    ACTION_SKILLS("action_skills", "action_skill"),
    WEAPON_SETS("weapon_sets", "weapon_set"),
    TILESETS("tilesets", "tileset");

    /** File stem for a document id, e.g. `item_007`. */
    fun fileStem(id: Int): String = "%s_%03d".format(filePrefix, id)
}

enum class IssueSeverity { ERROR, WARNING }

/**
 * Machine-readable content problem. [pointer] is an RFC 6901 JSON pointer into the document
 * (empty string = whole document), so tools and agents can jump straight to the offending field.
 */
@Serializable
data class ContentIssue(
    val severity: IssueSeverity,
    val collection: ContentCollection,
    val id: Int,
    val pointer: String,
    val code: String,
    val message: String,
    /** Source file relative to the world directory, when known (e.g. `items/item_007.json`). */
    val file: String = ""
) {
    override fun toString(): String {
        val where = file.ifBlank { "${collection.directoryName}/${collection.fileStem(id)}.json" }
        return "${severity.name} $where$pointer [$code] $message"
    }
}

@Serializable
data class ContentReport(val issues: List<ContentIssue>) {
    val errors: List<ContentIssue> get() = issues.filter { it.severity == IssueSeverity.ERROR }
    val warnings: List<ContentIssue> get() = issues.filter { it.severity == IssueSeverity.WARNING }
    val isValid: Boolean get() = errors.isEmpty()

    fun forDocument(collection: ContentCollection, id: Int): ContentReport =
        ContentReport(issues.filter { it.collection == collection && it.id == id })
}

/** Immutable bundle of every content document, keyed by id. Pure data: no I/O. */
data class ContentCatalog(
    val maps: Map<Int, MapDefinition> = emptyMap(),
    val classes: Map<Int, ClassDefinition> = emptyMap(),
    val items: Map<Int, ItemDefinition> = emptyMap(),
    val npcs: Map<Int, NpcDefinition> = emptyMap(),
    val spells: Map<Int, SpellDefinition> = emptyMap(),
    val shops: Map<Int, ShopDefinition> = emptyMap(),
    val resources: Map<Int, ResourceDefinition> = emptyMap(),
    val recipes: Map<Int, RecipeDefinition> = emptyMap(),
    val quests: Map<Int, QuestDefinition> = emptyMap(),
    val events: Map<Int, EventDefinition> = emptyMap(),
    val commonEvents: Map<Int, CommonEventDefinition> = emptyMap(),
    val animations: Map<Int, AnimationDefinition> = emptyMap(),
    /** Action-combat skills (ADR 0017); empty in a game that uses another combat module. */
    val actionSkills: Map<Int, ActionSkillDefinition> = emptyMap(),
    /** Weapon sets: the combo graphs over [actionSkills]. */
    val weaponSets: Map<Int, WeaponSetDefinition> = emptyMap(),
    /** What the tiles of each tileset sheet are (blocking, material, flat, tags); optional, keyed by tileset id. */
    val tilesets: Map<Int, com.morgana.domain.map.TilesetDefinition> = emptyMap()
)

/**
 * Pure, deterministic validator for schema versions, field ranges, and cross-document references.
 * Shared by the F1 editor save path, the file hot-reloader, and the `validateContent` CLI so every
 * authoring route enforces identical rules.
 */
/** Deepest nesting of event steps (answers and if branches inside one another) the content rules accept. */
internal const val MAX_EVENT_NESTING = 8

object ContentValidator {

    fun validate(catalog: ContentCatalog, game: GameDefinition): ContentReport {
        val c = Collector(catalog, game)
        catalog.maps.values.sortedBy { it.id }.forEach { c.map(it) }
        catalog.classes.values.sortedBy { it.id }.forEach { c.cls(it) }
        catalog.items.values.sortedBy { it.id }.forEach { c.item(it) }
        catalog.npcs.values.sortedBy { it.id }.forEach { c.npc(it) }
        catalog.spells.values.sortedBy { it.id }.forEach { c.spell(it) }
        catalog.shops.values.sortedBy { it.id }.forEach { c.shop(it) }
        catalog.resources.values.sortedBy { it.id }.forEach { c.resource(it) }
        catalog.recipes.values.sortedBy { it.id }.forEach { c.recipe(it) }
        catalog.quests.values.sortedBy { it.id }.forEach { c.quest(it) }
        catalog.events.values.sortedBy { it.id }.forEach { c.event(it) }
        catalog.commonEvents.values.sortedBy { it.id }.forEach { c.commonEvent(it) }
        catalog.animations.values.sortedBy { it.id }.forEach { c.animation(it) }
        catalog.actionSkills.values.sortedBy { it.id }.forEach { c.actionSkill(it) }
        catalog.weaponSets.values.sortedBy { it.id }.forEach { c.weaponSet(it) }
        catalog.tilesets.values.sortedBy { it.id }.forEach { c.tileset(it) }
        game.gearUpgrade?.enhancement?.tiers?.forEach { t ->
            if (t.materialItemId !in catalog.items) c.error(ContentCollection.ITEMS, t.materialItemId, "/gearUpgrade/enhancement/tiers/${t.plus - 1}/materialItemId", "missing_reference", "Enhancement to +${t.plus} uses item ${t.materialItemId} which does not exist")
        }
        game.promotion?.tiers?.forEachIndexed { i, t ->
            val at = "/promotion/tiers/$i"
            t.classNames.forEach { (classId, name) ->
                if (classId !in catalog.classes) c.error(ContentCollection.CLASSES, classId, "$at/classNames", "missing_reference", "Promotion tier ${t.name} names class $classId which does not exist")
                if (name.isBlank()) c.error(ContentCollection.CLASSES, classId, "$at/classNames", "invalid_value", "Promotion tier ${t.name} gives class $classId a blank title")
            }
            t.classGrantSpellIds.forEach { (classId, spellIds) ->
                if (classId !in catalog.classes) c.error(ContentCollection.CLASSES, classId, "$at/classGrantSpellIds", "missing_reference", "Promotion tier ${t.name} grants spells to class $classId which does not exist")
                spellIds.filter { it !in catalog.spells }.forEach { c.error(ContentCollection.SPELLS, it, "$at/classGrantSpellIds", "missing_reference", "Promotion tier ${t.name} grants spell $it which does not exist") }
            }
            t.grantSpellIds.filter { it !in catalog.spells }.forEach { c.error(ContentCollection.SPELLS, it, "$at/grantSpellIds", "missing_reference", "Promotion tier ${t.name} grants spell $it which does not exist") }
        }
        game.farming?.let { f ->
            fun item(id: Int, ptr: String, what: String) {
                if (id > 0 && id !in catalog.items) c.error(ContentCollection.ITEMS, id, ptr, "missing_reference", "$what uses item $id which does not exist")
            }
            f.tillToolItemIds.forEachIndexed { i, id -> item(id, "/farming/tillToolItemIds/$i", "Farming's till tools") }
            f.waterToolItemIds.forEachIndexed { i, id -> item(id, "/farming/waterToolItemIds/$i", "Farming's watering tools") }
            f.crops.forEachIndexed { i, crop ->
                item(crop.seedItemId, "/farming/crops/$i/seedItemId", "Crop ${crop.id}")
                item(crop.produceItemId, "/farming/crops/$i/produceItemId", "Crop ${crop.id}")
                if (crop.silverProduceItemId > 0) item(crop.silverProduceItemId, "/farming/crops/$i/silverProduceItemId", "Crop ${crop.id} silver")
                if (crop.goldProduceItemId > 0) item(crop.goldProduceItemId, "/farming/crops/$i/goldProduceItemId", "Crop ${crop.id} gold")
                val seed = catalog.items[crop.seedItemId]
                if (seed != null && seed.equipmentSlotOrNull() != null) {
                    c.error(ContentCollection.ITEMS, seed.id, "/farming/crops/$i/seedItemId", "invalid_value", "Crop ${crop.id}'s seed ${seed.name} is equipment, so using it equips it instead of planting it")
                }
            }
            f.fertilizers.forEachIndexed { i, fert ->
                item(fert.itemId, "/farming/fertilizers/$i/itemId", "Fertilizer ${fert.id}")
            }
            f.tillableMapIds.forEachIndexed { i, id ->
                if (id !in catalog.maps) c.warn(ContentCollection.MAPS, id, "/farming/tillableMapIds/$i", "missing_map_link", "Farming lets map $id be tilled, but it does not exist")
            }
            f.greenhouseMapIds.forEachIndexed { i, id ->
                if (id !in catalog.maps) c.warn(ContentCollection.MAPS, id, "/farming/greenhouseMapIds/$i", "missing_map_link", "Farming marks map $id as a greenhouse, but it does not exist")
            }
        }
        game.npcSchedules?.routines?.forEachIndexed { i, r ->
            val at = "/npcSchedules/routines/$i"
            if (r.npcId !in catalog.npcs) c.error(ContentCollection.NPCS, r.npcId, "$at/npcId", "missing_reference", "A routine is for NPC ${r.npcId}, which does not exist")
            r.stops.forEachIndexed { j, stop ->
                val map = catalog.maps[stop.mapId]
                if (map == null) c.error(ContentCollection.MAPS, stop.mapId, "$at/stops/$j/mapId", "missing_reference", "A stop of NPC ${r.npcId} is on map ${stop.mapId}, which does not exist")
                else if (!map.isInBounds(stop.x, stop.y)) c.error(ContentCollection.MAPS, stop.mapId, "$at/stops/$j", "invalid_value", "A stop of NPC ${r.npcId} at (${stop.x}, ${stop.y}) is off map ${stop.mapId}")
                else if (map.getCell(stop.x, stop.y)?.isBlocked == true) c.warn(ContentCollection.MAPS, stop.mapId, "$at/stops/$j", "invalid_value", "A stop of NPC ${r.npcId} at (${stop.x}, ${stop.y}) is a blocked tile")
            }
        }
        game.npcSchedules?.npcIds?.forEach { npcId ->
            catalog.maps.values.filter { m -> m.npcSpawns.any { it.npcId == npcId } }.forEach { m ->
                c.error(ContentCollection.MAPS, m.id, "/npcSpawns", "invalid_value", "NPC $npcId keeps a routine in npcSchedules, so it must not also be spawned by map ${m.id}")
            }
        }
        game.worldFlags?.areas?.forEachIndexed { i, a ->
            val at = "/worldFlags/areas/$i"
            val map = catalog.maps[a.mapId]
            if (map == null) c.error(ContentCollection.MAPS, a.mapId, "$at/mapId", "missing_reference", "World flag area for '${a.flag}' is on map ${a.mapId}, which does not exist")
            else if (!map.isInBounds(a.x, a.y) || !map.isInBounds(a.x + a.width - 1, a.y + a.height - 1)) {
                c.error(ContentCollection.MAPS, a.mapId, at, "invalid_value", "World flag area for '${a.flag}' (${a.x}, ${a.y}, ${a.width} x ${a.height}) does not fit on map ${a.mapId}")
            }
        }
        game.relationships?.villagers?.forEachIndexed { i, v ->
            val at = "/relationships/villagers/$i"
            if (v.npcId !in catalog.npcs) c.error(ContentCollection.NPCS, v.npcId, "$at/npcId", "missing_reference", "Villager ${v.npcId} is not an NPC")
            listOf("loved" to v.loved, "liked" to v.liked, "disliked" to v.disliked, "hated" to v.hated).forEach { (taste, ids) ->
                ids.forEachIndexed { j, id ->
                    if (id !in catalog.items) c.error(ContentCollection.ITEMS, id, "$at/$taste/$j", "missing_reference", "Villager ${v.npcId} has a taste for item $id, which does not exist")
                }
            }
        }
        game.housing?.tiers?.forEachIndexed { i, t ->
            val at = "/housing/tiers/$i"
            val map = catalog.maps[t.templateMapId]
            if (map == null) {
                c.error(ContentCollection.MAPS, t.templateMapId, "$at/templateMapId", "missing_reference", "Housing tier ${t.tier} uses map ${t.templateMapId}, which does not exist")
            } else {
                if (!map.instanced) {
                    c.error(ContentCollection.MAPS, t.templateMapId, "$at/templateMapId", "invalid_value", "Housing tier ${t.tier} map ${t.templateMapId} must have instanced = true")
                }
                if (!map.isInBounds(t.entryX, t.entryY)) {
                    c.error(ContentCollection.MAPS, t.templateMapId, at, "invalid_value", "Housing tier ${t.tier} entry (${t.entryX}, ${t.entryY}) is off map ${t.templateMapId}")
                }
            }
        }
        return ContentReport(c.issues)
    }

    internal val HEX_COLOR = Regex("^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$")

    internal class Collector(val cat: ContentCatalog, val game: GameDefinition) {
        val issues = mutableListOf<ContentIssue>()

        /** The placed maps as one world, built once (only maps that name a position take part). */
        val worldLayout: com.morgana.domain.map.WorldLayout by lazy { com.morgana.domain.map.WorldLayout(cat.maps.values) }

        fun error(col: ContentCollection, id: Int, pointer: String, code: String, msg: String) {
            issues += ContentIssue(IssueSeverity.ERROR, col, id, pointer, code, msg)
        }

        fun warn(col: ContentCollection, id: Int, pointer: String, code: String, msg: String) {
            issues += ContentIssue(IssueSeverity.WARNING, col, id, pointer, code, msg)
        }

        /** Reference check; when [optional], an id of 0 means "none". */
        fun ref(
            col: ContentCollection, id: Int, pointer: String,
            target: ContentCollection, targetId: Int, exists: Boolean, optional: Boolean = true
        ) {
            if (optional && targetId == 0) return
            if (!exists) error(col, id, pointer, "missing_reference", "References ${target.directoryName} id $targetId which does not exist")
        }

        /**
         * Map-to-map links (warps, neighbors, warp commands/spells). A missing destination is a WARNING, not an error:
         * the simulation safely ignores such links, and maps legitimately reference each other in cycles, so creators
         * must be able to save map A before map B exists.
         */
        fun mapLink(col: ContentCollection, id: Int, pointer: String, targetMapId: Int, what: String) {
            if (targetMapId !in cat.maps) {
                warn(col, id, pointer, "missing_map_link", "$what targets maps id $targetMapId which does not exist yet (the link is ignored until it does)")
            }
        }

        fun itemRef(col: ContentCollection, id: Int, pointer: String, itemId: Int, optional: Boolean = true) =
            ref(col, id, pointer, ContentCollection.ITEMS, itemId, itemId in cat.items, optional)

        fun common(col: ContentCollection, id: Int, name: String, schemaVersion: Int) {
            if (id <= 0) error(col, id, "/id", "invalid_id", "id must be a positive integer (got $id)")
            if (name.isBlank()) error(col, id, "/name", "blank_name", "name must not be blank")
            if (schemaVersion > ContentSchema.CURRENT_VERSION) {
                error(col, id, "/schemaVersion", "newer_schema", "Document schemaVersion $schemaVersion is newer than supported ${ContentSchema.CURRENT_VERSION}")
            }
        }

        internal val actionCombat = ActionCombatValidation(cat, game, ::error, ::warn)
    }
}
