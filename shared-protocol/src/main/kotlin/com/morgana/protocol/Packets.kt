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
 * Wire protocol version. Bump it on every breaking packet change; the server rejects clients that do not
 * send the same number in [ClientPacket.Authenticate.protocolVersion].
 */
const val PROTOCOL_VERSION: Int = 4

/**
 * Client -> Server packets.
 */
@Serializable
sealed interface ClientPacket {
    /** Fallback representation for unrecognized client packets (forward compatibility). */
    @Serializable
    @SerialName("c_unknown")
    data class Unknown(
        val rawType: String = "",
        val rawPayload: String = ""
    ) : ClientPacket

    @Serializable
    @SerialName("c_auth")
    data class Authenticate(
        val username: String,
        val password: String,
        val registerIfNew: Boolean = true,
        val requestedClassId: Int = 1,
        val requestedSpriteId: Int = 1,
        /** Must equal [PROTOCOL_VERSION]. Defaults to 0 ("unknown") so clients that predate versioning are rejected clearly. */
        val protocolVersion: Int = 0,
        /** Protocol capabilities supported by the client for feature negotiation. */
        val capabilities: List<String> = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES
    ) : ClientPacket

    /**
     * Returns to an existing character after the connection dropped, using the token from the last
     * [ServerPacket.AuthResult.resumeToken]. The server answers with a normal `s_auth_res` (and a fresh token).
     */
    @Serializable
    @SerialName("c_resume")
    data class ResumeSession(
        val token: String,
        val protocolVersion: Int = 0,
        val capabilities: List<String> = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES
    ) : ClientPacket

    @Serializable
    @SerialName("c_ping")
    data class Ping(val clientTimestampMs: Long) : ClientPacket

    /** Requests pre-login realm metadata (such as the realm's playable classes) for the character creation dropdown. */
    @Serializable
    @SerialName("c_realm_info")
    data object RequestRealmInfo : ClientPacket

    /**
     * The client could not rebuild a snapshot's maps from its cache (see [MapStateSnapshot.mapRefs]). The server forgets
     * which maps it has sent on this connection and resends a full snapshot of the player's current map.
     */
    @Serializable
    @SerialName("c_map_resync")
    data object RequestMapResync : ClientPacket

    /** Opening the world map: asks for a picture and the enemy spawns of every map the character has explored. */
    @Serializable
    @SerialName("c_world_map")
    data object RequestWorldMap : ClientPacket

    /**
     * One movement step. [seq] numbers the steps of a connection from 1 upwards so the server can say which steps its
     * [ServerPacket.CharacterSync.ackMoveSeq] already includes; 0 (older clients) means unnumbered.
     */
    @Serializable
    @SerialName("c_move")
    data class MoveInput(
        val direction: Direction,
        val mode: MovementMode = MovementMode.GRID_LOCKED,
        val deltaPixelsX: Float = 0f,
        val deltaPixelsY: Float = 0f,
        val seq: Int = 0
    ) : ClientPacket

    @Serializable
    @SerialName("c_face")
    data class FaceDirection(val direction: Direction) : ClientPacket

    @Serializable
    @SerialName("c_attack")
    data object Attack : ClientPacket

    @Serializable
    @SerialName("c_cast")
    data class CastSpell(
        val spellId: Int,
        val targetEntityId: String? = null,
        val targetTileX: Int = 0,
        val targetTileY: Int = 0
    ) : ClientPacket

    @Serializable
    @SerialName("c_action")
    data class CustomAction(
        val actionId: String,
        val params: Map<String, String> = emptyMap()
    ) : ClientPacket

    @Serializable
    @SerialName("c_interact")
    data object InteractFacing : ClientPacket

    @Serializable
    @SerialName("c_pickup")
    data object PickupGroundItem : ClientPacket

    @Serializable
    @SerialName("c_use_slot")
    data class UseInventorySlot(val slotIndex: Int) : ClientPacket

    @Serializable
    @SerialName("c_drop_slot")
    data class DropInventorySlot(val slotIndex: Int, val amount: Int = 1) : ClientPacket

    @Serializable
    @SerialName("c_swap_slots")
    data class SwapInventorySlots(val fromSlot: Int, val toSlot: Int) : ClientPacket

    /** Merges two pieces of gear of the same slot to increase the target's +N level. An older server ignores it. */
    @Serializable
    @SerialName("c_merge_gear")
    data class MergeGear(val targetSlotIndex: Int, val materialSlotIndex: Int) : ClientPacket

    /** Merges stacks and packs the bag by item type and name. An older server ignores it. */
    @Serializable
    @SerialName("c_sort_inventory")
    data object SortInventory : ClientPacket

    @Serializable
    @SerialName("c_unequip")
    data class UnequipSlot(val slot: EquipmentSlot) : ClientPacket

    @Serializable
    @SerialName("c_alloc_stat")
    data class AllocateStatPoint(val attributeId: String) : ClientPacket

    @Serializable
    @SerialName("c_set_pk_mode")
    data class SetPkMode(val mode: com.morgana.domain.entity.PkMode) : ClientPacket

    @Serializable
    @SerialName("c_jump_to")
    data class JumpTo(val targetX: Int, val targetY: Int) : ClientPacket

    /** Issues an RTS/tactics order for up to 64 selected entities (`move`, `attack`, `stop`, or script-defined). */
    @Serializable
    @SerialName("c_unit_order")
    data class UnitOrder(
        val entityIds: List<String>,
        val action: String = "move",
        val tileX: Int = 0,
        val tileY: Int = 0,
        val targetEntityId: String = ""
    ) : ClientPacket

    @Serializable
    @SerialName("c_hotbar")
    data class SetHotbarSlot(
        val hotbarIndex: Int,
        val type: HotbarBindingType,
        val targetId: Int
    ) : ClientPacket

    @Serializable
    @SerialName("c_chat")
    data class SendChat(
        val channel: ChatChannel = ChatChannel.MAP,
        val message: String,
        val targetPlayerName: String = ""
    ) : ClientPacket

    @Serializable
    @SerialName("c_shop_buy")
    data class ShopBuy(val shopId: Int, val entryIndex: Int, val quantity: Int = 1) : ClientPacket

    @Serializable
    @SerialName("c_shop_sell")
    data class ShopSell(
        val shopId: Int,
        val inventorySlotIndex: Int = -1,
        val quantity: Int = 1,
        val slotIndices: List<Int> = emptyList()
    ) : ClientPacket

    /** Buy back entry [entryIndex] of the list the server last sent in `s_shop_buyback` for shop [shopId], at the price the shop paid. */
    @Serializable
    @SerialName("c_shop_buyback")
    data class ShopBuyback(val shopId: Int, val entryIndex: Int) : ClientPacket

    @Serializable
    @SerialName("c_bank_deposit")
    data class BankDeposit(val inventorySlotIndex: Int, val amount: Int = 1) : ClientPacket

    @Serializable
    @SerialName("c_bank_withdraw")
    data class BankWithdraw(val bankSlotIndex: Int, val amount: Int = 1) : ClientPacket

    /** Moves a bag stack into the guild vault; only at the guild's Quartermaster. */
    @Serializable
    @SerialName("c_guild_bank_deposit")
    data class GuildBankDeposit(val inventorySlotIndex: Int, val amount: Int = 1, val tab: Int = -1) : ClientPacket

    /** The founder buys the next vault upgrade (more slots) with Marks held in the vault. */
    @Serializable
    @SerialName("c_guild_bank_upgrade")
    data object GuildBankUpgrade : ClientPacket

    /** Moves a vault stack into the bag; needs the rank the founder allows. */
    @Serializable
    @SerialName("c_guild_bank_withdraw")
    data class GuildBankWithdraw(val bankSlotIndex: Int, val amount: Int = 1) : ClientPacket

    /** The founder sets the lowest rank that may withdraw (`Founder`, `Officer` or `Member`). */
    @Serializable
    @SerialName("c_guild_bank_access")
    data class GuildBankSetAccess(val rank: String) : ClientPacket

    @Serializable
    @SerialName("c_craft")
    data class CraftRecipe(val recipeId: Int) : ClientPacket

    @Serializable
    @SerialName("c_dialogue_choice")
    data class SelectDialogueChoice(val eventId: Int, val choiceIndex: Int) : ClientPacket

    @Serializable
    @SerialName("c_text_input")
    data class SubmitTextInput(val eventId: Int, val value: String = "", val cancelled: Boolean = false) : ClientPacket

    @Serializable
    @SerialName("c_party")
    data class PartyAction(val action: PartyActionType, val targetPlayerName: String = "") : ClientPacket

    @Serializable
    @SerialName("c_guild")
    data class GuildAction(
        val action: GuildActionType,
        val primaryArg: String = "",
        val secondaryArg: String = ""
    ) : ClientPacket

    /** Sends a letter to a character (online or not), optionally with [amount] of the stack in [inventorySlotIndex] (-1 = nothing attached). */
    @Serializable
    @SerialName("c_mail_send")
    data class SendMail(
        val recipientName: String,
        val subject: String,
        val body: String = "",
        val inventorySlotIndex: Int = -1,
        val amount: Int = 1
    ) : ClientPacket

    @Serializable
    @SerialName("c_market")
    data class MarketAction(
        val action: MarketActionType,
        val listingId: String = "",
        val inventorySlotIndex: Int = -1,
        val amount: Int = 1,
        val price: Int = 0
    ) : ClientPacket

    @Serializable
    @SerialName("c_ignore")
    data class IgnoreAction(val action: IgnoreActionType, val name: String = "") : ClientPacket

    @Serializable
    @SerialName("c_friend")
    data class FriendAction(val action: FriendActionType, val name: String = "") : ClientPacket

    @Serializable
    @SerialName("c_mail")
    data class MailAction(val action: MailActionType, val mailId: String = "") : ClientPacket

    @Serializable
    @SerialName("c_trade")
    data class TradeAction(
        val action: TradeActionType,
        val targetPlayerName: String = "",
        val inventorySlotIndex: Int = 0,
        val amount: Int = 1
    ) : ClientPacket

    @Serializable
    @SerialName("c_admin_cmd")
    data class AdminSlashCommand(val commandLine: String) : ClientPacket

    // --- Live F1 Admin Editor Packets ---
    @Serializable
    @SerialName("c_admin_req_catalog")
    data object RequestAdminCatalog : ClientPacket

    @Serializable
    @SerialName("c_admin_save_map")
    data class SaveMapDefinition(val map: @Serializable(with = PackedMapSerializer::class) MapDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_item")
    data class SaveItemDefinition(val item: ItemDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_npc")
    data class SaveNpcDefinition(val npc: NpcDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_spell")
    data class SaveSpellDefinition(val spell: SpellDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_shop")
    data class SaveShopDefinition(val shop: ShopDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_resource")
    data class SaveResourceDefinition(val resource: ResourceDefinition) : ClientPacket

    /** Saves the game's rules (`game.json`) from the F1 Game rules panel; needs server maintenance rights and applies after a restart. */
    @Serializable
    @SerialName("c_admin_save_game")
    data class SaveGameDefinition(val game: com.morgana.domain.game.GameDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_action_skill")
    data class SaveActionSkillDefinition(val skill: com.morgana.domain.content.ActionSkillDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_weapon_set")
    data class SaveWeaponSetDefinition(val weaponSet: com.morgana.domain.content.WeaponSetDefinition) : ClientPacket

    /** Switches the server's optional systems: [disabled] are the `configKey`s to turn off, every other built-in system is turned on. Needs server maintenance rights. */
    @Serializable
    @SerialName("c_admin_set_modules")
    data class SetModules(val disabled: List<String>) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_class")
    data class SaveClassDefinition(val classDefinition: com.morgana.domain.content.ClassDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_recipe")
    data class SaveRecipeDefinition(val recipe: RecipeDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_quest")
    data class SaveQuestDefinition(val quest: QuestDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_event")
    data class SaveEventDefinition(val event: EventDefinition) : ClientPacket

    /** Run unsaved event steps once for the editing admin, without changing the saved event catalog. */
    @Serializable
    @SerialName("c_admin_test_event")
    data class TestEventCommands(val eventId: Int, val commands: List<EventCommand>) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_common_event")
    data class SaveCommonEventDefinition(val commonEvent: CommonEventDefinition) : ClientPacket

    @Serializable
    @SerialName("c_admin_save_animation")
    data class SaveAnimationDefinition(val animation: AnimationDefinition) : ClientPacket

    /** Saves a tileset document (what a sheet's tiles are, its autotiles) from the F1 Tilesets panel. */
    @Serializable
    @SerialName("c_admin_save_tileset")
    data class SaveTilesetDefinition(val tileset: com.morgana.domain.map.TilesetDefinition) : ClientPacket

    /** Uploads a PNG into the realm's `assets/` folder from the F1 Art panel, validated with `GameAssets` rules. */
    @Serializable
    @SerialName("c_admin_import_art")
    data class ImportGameArt(
        val kind: com.morgana.protocol.realms.AssetKind,
        val assetId: String,
        val pngBase64: String
    ) : ClientPacket

    /** The player turns new-player tips off or on, or has them all shown again (needs [ProtocolCapabilities.TIPS]). */
    @Serializable
    @SerialName("c_tips")
    data class TipsControl(val action: TipsAction) : ClientPacket

    /** A free-form message for a server plugin (needs [ProtocolCapabilities.PLUGIN_UI]); [channel] is `<pluginId>:<name>`. */
    @Serializable
    @SerialName("c_plugin_msg")
    data class PluginMessage(val channel: String, val payload: Map<String, String> = emptyMap()) : ClientPacket

    /** The player pressed a button of a plugin window; [values] is the text of the window's inputs (input id to text). */
    @Serializable
    @SerialName("c_plugin_action")
    data class PluginAction(val windowId: String, val buttonId: String, val values: Map<String, String> = emptyMap()) : ClientPacket

    /** The player closed a plugin window. */
    @Serializable
    @SerialName("c_plugin_window_closed")
    data class PluginWindowClosed(val windowId: String) : ClientPacket

    /** After [ServerPacket.CharacterList]: play this character of the signed-in account. */
    @Serializable
    @SerialName("c_choose_character")
    data class ChooseCharacter(val characterId: String) : ClientPacket

    /** After [ServerPacket.CharacterList]: make a new character (see [CharacterNames] for the name rules) and play it. */
    @Serializable
    @SerialName("c_create_character")
    data class CreateCharacter(
        val name: String,
        val classId: Int = 1,
        val spriteId: Int = 0,
        val appearance: CharacterAppearanceChoice? = null
    ) : ClientPacket

    /** Updates the active character's base appearance (skin tone, hair, basic shirt & pants) in-game. */
    @Serializable
    @SerialName("c_update_appearance")
    data class UpdateAppearance(val appearance: CharacterAppearanceChoice) : ClientPacket

    /** Equips one learned ultimate action skill (or 0 to unequip) into the character's 4th skill slot. */
    @Serializable
    @SerialName("c_equip_ultimate")
    data class EquipUltimate(val skillId: Int) : ClientPacket

    /** After [ServerPacket.CharacterList]: delete a character for good. [confirmName] must be the character's name. */
    @Serializable
    @SerialName("c_delete_character")
    data class DeleteCharacter(val characterId: String, val confirmName: String) : ClientPacket

    /** Sets the character's active mastery training focus (`WEAPON` + weaponTypeId or `SKILL` + actionSkillId). */
    @Serializable
    @SerialName("c_training_focus")
    data class SetTrainingFocus(val focusKind: String, val focusId: String) : ClientPacket

    /** Loads food from [slotIndex] into the single-tier offline training ration bar. */
    @Serializable
    @SerialName("c_training_fuel")
    data class FuelOfflineTraining(val slotIndex: Int, val amount: Int = 1) : ClientPacket

    /** Clears loaded offline training rations and unlocks the food tier. */
    @Serializable
    @SerialName("c_training_clear")
    data object ClearOfflineTrainingFuel : ClientPacket

    /** Toggles daily-capped online AFK training mode (does not consume offline food). */
    @Serializable
    @SerialName("c_training_afk")
    data class ToggleAfkTraining(val active: Boolean) : ClientPacket

    /** Manage 3-tier lifeskill specialization branches: `UNLOCK_JOURNEYMAN`, `PROMOTE_GRANDMASTER`, or `STEP_DOWN`. */
    @Serializable
    @SerialName("c_lifeskill_action")
    data class LifeskillAction(val action: String, val branchId: String) : ClientPacket
}
