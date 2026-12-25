package com.morgana.protocol

import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.CraftingStationType
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.entity.MailMessageDocument
import com.morgana.domain.entity.MarketListingDocument
import com.morgana.domain.entity.HotbarBindingType
import com.morgana.domain.entity.MapGroundItem
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.entity.MapResourceState
import com.morgana.domain.entity.PartyState
import com.morgana.domain.entity.TradeSessionState
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.game.CharacterAppearanceCatalog
import com.morgana.domain.game.CharacterAppearanceChoice
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.PaperdollLayer
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.chat.ChatStyle
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * Server -> Client packets.
 */
@Serializable
sealed interface ServerPacket {
    /** Fallback representation for unrecognized server packets (forward compatibility). */
    @Serializable
    @SerialName("s_unknown")
    data class Unknown(
        val rawType: String = "",
        val rawPayload: String = ""
    ) : ServerPacket

    @Serializable
    @SerialName("s_auth_res")
    data class AuthResult(
        val success: Boolean,
        val message: String,
        val character: CharacterState? = null,
        val catalog: WorldContentCatalogDto? = null,
        val gameDefinition: GameDefinition? = null,
        val serverProtocolVersion: Int = PROTOCOL_VERSION,
        /** `configKey`s of optional modules this server has switched off (e.g. "trading"); clients hide those features. */
        val disabledModules: List<String> = emptyList(),
        val assetManifest: com.morgana.protocol.realms.AssetManifest? = null,
        val assetBaseUrl: String? = null,
        /** Single-use token for [ClientPacket.ResumeSession]; null when the server did not issue one. */
        val resumeToken: String? = null,
        /** The server's simulation tick at login; the client derives the game clock from it (see `WorldClock`). */
        val serverTick: Long = 0L,
        /** Protocol capabilities enabled on this server. */
        val capabilities: List<String> = emptyList()
    ) : ServerPacket

    /**
     * The server is about to end this session. When [resumable] is false (e.g. the account signed in elsewhere) the
     * client must not reconnect on its own, or the two clients would keep evicting each other.
     */
    @Serializable
    @SerialName("s_session_end")
    data class SessionEnded(val reason: String, val resumable: Boolean = false) : ServerPacket

    @Serializable
    @SerialName("s_pong")
    data class Pong(
        val clientTimestampMs: Long,
        val serverTick: Long,
        val healthy: Boolean = true,
        val degradedSystems: List<String> = emptyList()
    ) : ServerPacket

    /** Pre-login metadata about the connected realm, including its playable character classes. */
    @Serializable
    @SerialName("s_realm_info")
    data class RealmInfo(
        val gameId: String,
        val gameName: String,
        val classes: List<com.morgana.protocol.realms.RealmClassSummary> = emptyList()
    ) : ServerPacket

    @Serializable
    @SerialName("s_map_snapshot")
    data class MapStateSnapshot(
        /**
         * The map the player is on. Null only when [mapRefs] is used and this connection already holds the map at that
         * revision; clients without the `map_cache` capability always receive it.
         */
        val activeMap: @Serializable(with = PackedMapSerializer::class) MapDefinition? = null,
        /** Neighbouring maps, or (with [mapRefs]) only those this connection does not hold yet. */
        val neighborMaps: Map<Int, @Serializable(with = PackedMapSerializer::class) MapDefinition> = emptyMap(),
        /**
         * With the `map_cache` capability: the id and revision of every map this snapshot refers to, the active map first
         * and then its neighbours, so the client can rebuild them from maps it already holds. Empty for other clients.
         */
        val mapRefs: List<MapRef> = emptyList(),
        /**
         * In a seamless world (`worldLayout`): where each neighbouring map's top left tile sits from the active map's top left tile, in
         * tiles. The client draws the neighbours there and places what the server shows across a border; empty for the older N/S/E/W
         * neighbour links, which keep their fixed arrangement.
         */
        val neighborOffsets: Map<Int, com.morgana.domain.map.TileOffset> = emptyMap(),
        val players: List<PublicPlayerSnapshot> = emptyList(),
        val npcs: List<MapNpcInstance> = emptyList(),
        val groundItems: List<MapGroundItem> = emptyList(),
        val projectiles: List<MapProjectile> = emptyList(),
        val resources: List<MapResourceState> = emptyList(),
        /** The world objects (walls, chests, totems) on the map; sent only to clients with the `world_objects` capability. */
        val worldObjects: List<com.morgana.domain.entity.WorldObject> = emptyList(),
        /** The server's simulation tick when this was sent, to keep the client's game clock in step. */
        val serverTick: Long = 0L
    ) : ServerPacket

    /**
     * Entities on the neighbouring maps close to the shared border, in their own map's tile coordinates. Lets the client
     * draw the monsters, players and loot just across the edge ("soft seams"). Sent only to players near a border, and
     * only when something changed; an empty list clears the previous view.
     */
    @Serializable
    @SerialName("s_seam_view")
    data class SeamView(val maps: List<NeighborMapEntities> = emptyList()) : ServerPacket

    /**
     * The owner's full character. [ackMoveSeq] is the highest [ClientPacket.MoveInput.seq] the server had dealt with
     * (applied, or dropped) when it sent this, so a predicting client can replay only the steps after it; 0 = none yet.
     */
    @Serializable
    @SerialName("s_char_sync")
    data class CharacterSync(
        val character: CharacterState,
        val ackMoveSeq: Int = 0,
        /** Experience the character's current bar holds when full (the next level's cost); null at the end of the track. */
        val xpToNext: Long? = null
    ) : ServerPacket

    @Serializable
    @SerialName("s_player_moved")
    data class PlayerUpdated(val player: PublicPlayerSnapshot) : ServerPacket

    @Serializable
    @SerialName("s_player_left")
    data class PlayerLeftMap(val characterId: String, val mapId: Int) : ServerPacket

    /**
     * Points this client's camera at another player ([characterId]) while its own character has fallen (`/spectate`), or back
     * at its own character (null). A new packet type, which older clients decode as `Unknown` and ignore.
     */
    @Serializable
    @SerialName("s_spectate")
    data class SpectateTarget(val characterId: String? = null) : ServerPacket

    /** Triggers a client-side screen effect (`flash`, `fade_out`, `fade_in`, `tint`, `shake`, `letterbox`, `clear`). */
    @Serializable
    @SerialName("s_screen_effect")
    data class ScreenEffect(
        val kind: String,
        val colorHex: String = "#ffffff",
        val alpha: Float = 0.6f,
        val durationTicks: Int = 20,
        val intensity: Float = 0.5f,
        val hold: Boolean = false
    ) : ServerPacket

    /** Controls camera tracking mode, scripted target/rail, free-pan, or zoom (`follow`, `point`, `npc`, `rail`, `free`, `zoom`, `reset`). */
    @Serializable
    @SerialName("s_camera_cmd")
    data class CameraCommand(
        val mode: String,
        val tileX: Float = 0f,
        val tileY: Float = 0f,
        val targetEntityId: String = "",
        val zoom: Float = 0f,
        val durationTicks: Int = 0,
        val rail: List<com.morgana.domain.event.CameraWaypoint> = emptyList()
    ) : ServerPacket

    /** Current turn/phase engine state for [mapId]. */
    @Serializable
    @SerialName("s_turn_state")
    data class TurnStateUpdate(
        val mapId: Int,
        val active: Boolean = false,
        val round: Int = 1,
        val phase: String = "",
        val activeParticipantId: String = "",
        val ticksRemaining: Int = 0
    ) : ServerPacket

    /** Tactical tile highlight overlay group for [mapId]. Empty [tiles] clears [group] (or all groups when blank). */
    @Serializable
    @SerialName("s_tile_highlights")
    data class TileHighlights(
        val mapId: Int,
        val group: String = "default",
        val tiles: List<com.morgana.domain.game.TileHighlight> = emptyList()
    ) : ServerPacket

    @Serializable
    @SerialName("s_npc_sync")
    data class NpcUpdated(val npc: MapNpcInstance) : ServerPacket

    /**
     * A monster that only moved since its last [NpcUpdated]: the client copies these fields onto the monster it already has (and ignores the
     * packet for one it does not know; the server sends the whole monster to anyone who has not seen it). About a third of the size.
     */
    @Serializable
    @SerialName("s_npc_pos")
    data class NpcMoved(
        @SerialName("i") val instanceId: String,
        @SerialName("x") val tileX: Int,
        @SerialName("y") val tileY: Int,
        @SerialName("d") val direction: Direction,
        @SerialName("t") val lastMoveTick: Long = 0L,
        @SerialName("s") val subPixel: Boolean = false,
        @SerialName("px") val pixelX: Float = 0f,
        @SerialName("py") val pixelY: Float = 0f,
        @SerialName("wx") val wanderX: Int = -1,
        @SerialName("wy") val wanderY: Int = -1,
        /** 0 for a monster on the viewer's own map; otherwise the map it is on (a monster across a border in a seamless world). */
        @SerialName("m") val mapId: Int = 0,
        /** Vertical altitude above ground in pixels (`BELT_Z` / jump arcs; omitted when 0). */
        @SerialName("az") val altitudePx: Float = 0f
    ) : ServerPacket

    /** A player who only moved since their last [PlayerUpdated]: the client sets [position] on the player it already has. */
    @Serializable
    @SerialName("s_player_pos")
    data class PlayerMoved(
        @SerialName("c") val characterId: String,
        @SerialName("p") val position: com.morgana.domain.spatial.WorldPosition,
        /** 0 for a player on the viewer's own map; otherwise the map they are on (a player across a border in a seamless world). */
        @SerialName("m") val mapId: Int = 0
    ) : ServerPacket

    /** Every [NpcMoved] and [PlayerMoved] one tick produced for what this player can see, in a single packet. */
    @Serializable
    @SerialName("s_moves")
    data class EntityMoves(@SerialName("n") val npcs: List<NpcMoved> = emptyList(), @SerialName("p") val players: List<PlayerMoved> = emptyList()) : ServerPacket

    @Serializable
    @SerialName("s_ground_items")
    data class GroundItemsUpdated(val mapId: Int, val items: List<MapGroundItem>) : ServerPacket

    /** The health orbs on [mapId] (the whole list; an empty list clears them). */
    @Serializable
    @SerialName("s_orbs")
    data class HealthOrbsUpdated(val mapId: Int, val orbs: List<com.morgana.domain.entity.HealthOrb>) : ServerPacket

    /**
     * What changed in the projectiles on [mapId] since the last [ProjectilesUpdated] or this packet: [upserted] shots are new or changed (replace by
     * `projectileId`), [removedIds] are gone. A free-flight shot that merely flew on is not listed; the client flies it on from its last position.
     */
    @Serializable
    @SerialName("s_proj_delta")
    data class ProjectilesDelta(val mapId: Int, val upserted: List<com.morgana.domain.entity.MapProjectile> = emptyList(), val removedIds: List<String> = emptyList()) : ServerPacket

    @Serializable
    @SerialName("s_projectiles")
    data class ProjectilesUpdated(val mapId: Int, val projectiles: List<MapProjectile>) : ServerPacket

    /**
     * World objects placed or changed ([upserted], the whole object each time) and taken away ([removedIds]) on [mapId]. Sent to clients
     * with the `world_objects` capability, to the players on the map.
     */
    @Serializable
    @SerialName("s_world_objects")
    data class WorldObjectsUpdated(
        val mapId: Int,
        val upserted: List<com.morgana.domain.entity.WorldObject> = emptyList(),
        val removedIds: List<String> = emptyList()
    ) : ServerPacket

    /**
     * Tiles of [mapId] a script changed at runtime (`world.set_tile`), or put back: each [com.morgana.domain.map.TileChange] is the
     * whole new cell. The map keeps its revision, so a client patches the copy it holds (and its map cache). Sent to every client
     * with the `tile_edits` capability; others get the whole map in [MapDefinitionUpdated] instead.
     */
    @Serializable
    @SerialName("s_map_tiles")
    data class MapTilesChanged(val mapId: Int, val changes: List<com.morgana.domain.map.TileChange>) : ServerPacket

    @Serializable
    @SerialName("s_resource_sync")
    data class ResourceNodeUpdated(val resource: MapResourceState) : ServerPacket

    @Serializable
    @SerialName("s_chat")
    data class ChatBroadcast(
        val channel: ChatChannel,
        val senderEntityId: String = "",
        val senderName: String,
        val message: String,
        val showOverheadBubble: Boolean = true,
        val colorHex: String = channel.defaultColorHex,
        /**
         * How role-play speech should be shown (action, out of character, shout, ...). Only sent as something other than
         * [ChatStyle.NORMAL] to clients with [ProtocolCapabilities.RP_CHAT]; others get the style folded into the text.
         */
        val style: ChatStyle = ChatStyle.NORMAL,
        /** Set on system messages that deserve an on-screen notice; null for everything else (older servers never set it). */
        val notice: NoticeKind? = null
    ) : ServerPacket

    @Serializable
    @SerialName("s_float_text")
    data class FloatingText(
        val mapId: Int,
        val tileX: Int,
        val tileY: Int,
        val text: String,
        val category: FloatingTextCategory = FloatingTextCategory.DAMAGE,
        val colorHex: String = category.defaultColorHex
    ) : ServerPacket

    /** The local player's momentum meter (0..99) and the ticks of empowerment left (0 when not empowered). */
    @Serializable
    @SerialName("s_momentum")
    data class Momentum(val momentum: Int, val empoweredTicks: Int) : ServerPacket

    /** A built-in skill visual (arrow rain, dodge dust, spin whirl) the client draws with no art; positions are world pixels. */
    @Serializable
    @SerialName("s_skill_fx")
    data class SkillEffect(
        val mapId: Int,
        val effect: String,
        val fromX: Float,
        val fromY: Float,
        val toX: Float,
        val toY: Float,
        val radius: Float = 0f,
        val delayTicks: Int = 0,
        val spanTicks: Int = 1,
        val sourceId: String = ""
    ) : ServerPacket

    @Serializable
    @SerialName("s_play_anim")
    data class TriggerAnimation(
        val mapId: Int,
        val tileX: Int,
        val tileY: Int,
        val animationId: Int,
        val soundId: String = "",
        /** Who cast the spell this impact shows (character id or NPC instance id); "" when it is not a spell's. Lets clients draw the shot. */
        val casterEntityId: String = "",
        /** The spell this impact shows; 0 when it is not a spell's. */
        val spellId: Int = 0
    ) : ServerPacket

    @Serializable
    @SerialName("s_open_ui")
    data class OpenUiWindow(
        val windowType: ServerUiWindowType,
        val shopId: Int = 0,
        val stationType: CraftingStationType = CraftingStationType.ANYWHERE,
        val eventId: Int = 0,
        val speakerName: String = "",
        val dialogueText: String = "",
        val choiceLabels: List<String> = emptyList()
    ) : ServerPacket

    /**
     * The password was right; now pick a character. Sent instead of [AuthResult] to clients that advertised
     * [ProtocolCapabilities.CHARACTER_SELECT]. The client answers with [ClientPacket.ChooseCharacter],
     * [ClientPacket.CreateCharacter] or [ClientPacket.DeleteCharacter]; a refused request comes back as this packet again
     * with the reason in [message]. [classes] are the classes a new character can have.
     */
    @Serializable
    @SerialName("s_character_list")
    data class CharacterList(
        val characters: List<CharacterSlot>,
        val maxCharacters: Int,
        val classes: List<com.morgana.protocol.realms.RealmClassSummary> = emptyList(),
        val message: String = "",
        val appearance: CharacterAppearanceCatalog? = null,
        /** The game's name and sprite geometry, so a client that holds no game files can draw this screen. */
        val gameName: String = "",
        val sprites: com.morgana.domain.game.SpriteProfile? = null,
        /**
         * The game's art, sent only to clients that advertised [ProtocolCapabilities.CHARACTER_ART] so they can draw
         * characters before [AuthResult]; the same meaning as the fields there.
         */
        val assetManifest: com.morgana.protocol.realms.AssetManifest? = null,
        val assetBaseUrl: String? = null,
        /** True when [assetBaseUrl] answers batch requests ([ProtocolCapabilities.ASSET_BATCH]). */
        val assetBatch: Boolean = false,
        /** The game's `ui.skin`, so the character screen looks like the game before [AuthResult] brings the rest. */
        val uiSkin: String = ""
    ) : ServerPacket

    /**
     * A new-player tip to show once (sent only to clients that advertised [ProtocolCapabilities.TIPS]). [id] names the tip,
     * [title] and [text] may hold `{key:ACTION}` and `{abilities}` placeholders that the client fills in.
     */
    @Serializable
    @SerialName("s_tip")
    data class Tip(val id: String, val title: String, val text: String) : ServerPacket

    /** A free-form message from a server plugin (sent only to clients that advertised [ProtocolCapabilities.PLUGIN_UI]). */
    @Serializable
    @SerialName("s_plugin_msg")
    data class PluginMessage(val channel: String, val payload: Map<String, String> = emptyMap()) : ServerPacket

    /** Open (or replace) a plugin-described window. */
    @Serializable
    @SerialName("s_plugin_window")
    data class PluginWindow(val window: PluginWindowDto) : ServerPacket

    /** Close a plugin window. */
    @Serializable
    @SerialName("s_plugin_window_close")
    data class PluginWindowClose(val windowId: String) : ServerPacket

    @Serializable
    @SerialName("s_play_sound")
    data class PlaySound(val soundId: String) : ServerPacket

    /** Switches background music on the client (`restoreDefault = true` clears an event/script override). */
    @Serializable
    @SerialName("s_play_music")
    data class PlayMusic(val trackId: String, val fadeMs: Int = 1200, val restoreDefault: Boolean = false) : ServerPacket

    /** Switches looping ambient audio on the client (`restoreDefault = true` clears an event/script override). */
    @Serializable
    @SerialName("s_play_ambient")
    data class PlayAmbient(val trackId: String, val fadeMs: Int = 1200, val restoreDefault: Boolean = false) : ServerPacket

    /**
     * A spell the receiving player just cast is cooling down for [durationTicks] (20 per second) from now. Lets the client
     * draw an exact quickbar sweep instead of estimating it. New packet type: older clients decode it as `Unknown` and ignore it.
     */
    @Serializable
    @SerialName("s_spell_cooldown")
    data class SpellCooldown(val spellId: Int, val durationTicks: Int) : ServerPacket

    /**
     * An action skill the receiving player just executed (or attempted while cooling down) is cooling down for
     * [durationTicks] (20 per second) from now, keyed by [skillId] rather than input token so empowered upgrades
     * never corrupt the base skill's timer.
     */
    @Serializable
    @SerialName("s_skill_cooldown")
    data class ActionSkillCooldown(val skillId: Int, val durationTicks: Int) : ServerPacket

    /** Sent on login when offline food-fueled mastery training resolved progress while the player was away. */
    @Serializable
    @SerialName("s_offline_training_report")
    data class OfflineTrainingReport(
        val minutesTrained: Int,
        val focusKind: String,
        val focusId: String,
        val focusName: String,
        val hitsAwarded: Int,
        val startLevel: Int,
        val endLevel: Int,
        val remainingFuelSeconds: Int
    ) : ServerPacket

    @Serializable
    @SerialName("s_show_picture")
    data class ShowPicture(
        val pictureId: String,
        val title: String = "",
        val durationTicks: Int = 0
    ) : ServerPacket

    @Serializable
    @SerialName("s_text_input")
    data class TextInputPrompt(
        val eventId: Int,
        val prompt: String,
        val isNumeric: Boolean = false,
        val defaultValue: String = "",
        val maxLength: Int = 64
    ) : ServerPacket

    @Serializable
    @SerialName("s_trade_sync")
    data class TradeUpdated(val session: TradeSessionState?) : ServerPacket

    @Serializable
    @SerialName("s_party_sync")
    data class PartyUpdated(val party: PartyState?) : ServerPacket

    @Serializable
    @SerialName("s_guild_sync")
    data class GuildUpdated(val guild: GuildDocument?) : ServerPacket

    /** A boss's danger zone: the tiles within [radius] of ([centerX], [centerY]) are marked for [windUpTicks] ticks, then hit. */
    @Serializable
    @SerialName("s_boss_telegraph")
    data class BossTelegraph(val mapId: Int, val centerX: Int, val centerY: Int, val radius: Int, val windUpTicks: Int, val label: String = "") : ServerPacket

    /** The goods of a stall the player looked at, or of their own stall, for the Stall window. */
    @Serializable
    @SerialName("s_stall_view")
    data class StallViewed(val view: com.morgana.domain.game.StallView) : ServerPacket

    /** Directions for quest objectives that lie on other maps, valid while the player stays on the map they name. */
    @Serializable
    @SerialName("s_quest_guides")
    data class QuestGuides(
        val guides: List<com.morgana.domain.event.QuestGuide>,
        val npcMarkers: Map<Int, String> = emptyMap()
    ) : ServerPacket

    /** Every map the character has explored, sent at login (when the `exploration` module is on). */
    @Serializable
    @SerialName("s_explored")
    data class Exploration(val maps: List<ExploredMapInfo>) : ServerPacket

    /** Answer to [ClientPacket.RequestWorldMap]: terrain and spawns of the explored maps, plus the overworld grid overview. */
    @Serializable
    @SerialName("s_world_map")
    data class WorldMapDetail(
        val maps: List<WorldMapDetailEntry>,
        val overview: List<WorldMapOverviewEntry> = emptyList()
    ) : ServerPacket

    /** One map's exploration changed (the character saw new ground, or entered a new map). */
    @Serializable
    @SerialName("s_explored_map")
    data class ExplorationUpdate(val map: ExploredMapInfo) : ServerPacket

    /** The guild's members with ranks, officers first then online members. Empty when the player has no guild. */
    @Serializable
    @SerialName("s_guild_roster")
    data class GuildRoster(val members: List<GuildMemberEntry>) : ServerPacket

    /**
     * What the player has sold to shop [shopId] and can still buy back, oldest first (at most `SHOP_BUYBACK_LIMIT`). Sent when a
     * shop opens and after every sale or buy-back; an empty list clears it. New packet type: older clients ignore it.
     */
    @Serializable
    @SerialName("s_shop_buyback")
    data class ShopBuyback(val shopId: Int, val entries: List<com.morgana.domain.sim.ShopBuybackEntry>) : ServerPacket

    /** The names the player ignores, sorted. */
    @Serializable
    @SerialName("s_ignore")
    data class IgnoreList(val names: List<String>) : ServerPacket

    /** The market's open listings, newest first (at most `MarketRules.MAX_VISIBLE`). Sent on request and after every change the player makes. */
    @Serializable
    @SerialName("s_market")
    data class MarketListings(val listings: List<MarketListingDocument>) : ServerPacket

    /** The player's friends list, online friends first. Sent on login, on request and whenever a friend's state or the list changes. */
    @Serializable
    @SerialName("s_friends")
    data class FriendList(val friends: List<FriendEntry>) : ServerPacket

    /** The player's whole mailbox, newest first. Sent on login (when there is mail), when it is requested and after every change. */
    @Serializable
    @SerialName("s_mail_inbox")
    data class MailInbox(val messages: List<MailMessageDocument>) : ServerPacket

    // --- Live F1 Admin Sync Packets ---
    @Serializable
    @SerialName("s_admin_map_updated")
    data class MapDefinitionUpdated(val map: @Serializable(with = PackedMapSerializer::class) MapDefinition) : ServerPacket

    @Serializable
    @SerialName("s_admin_catalog_updated")
    data class ContentCatalogUpdated(
        val catalog: WorldContentCatalogDto,
        val summaryMessage: String = "World content updated."
    ) : ServerPacket

    @Serializable
    @SerialName("s_admin_art_updated")
    data class GameArtUpdated(
        val entry: com.morgana.protocol.realms.AssetManifestEntry,
        val manifest: com.morgana.protocol.realms.AssetManifest,
        val pngBase64: String = ""
    ) : ServerPacket

    /** Compact DTO for a single lightweight swarm entity. */
    @Serializable
    data class SwarmEntityDto(
        val id: Int,
        val kind: String,
        val spriteId: Int,
        val x: Float,
        val y: Float,
        val hp: Int,
        val maxHp: Int,
        val radiusTiles: Float = 0.35f
    )

    /** Authoritative snapshot of lightweight swarm entities on [mapId]. */
    @Serializable
    @SerialName("s_swarm")
    data class SwarmSnapshotPacket(
        val mapId: Int,
        val entities: List<SwarmEntityDto>
    ) : ServerPacket
}
