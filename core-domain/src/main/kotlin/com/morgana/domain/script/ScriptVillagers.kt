package com.morgana.domain.script

/** A character's friendship with a villager as `world.friendship` returns it (see the `relationships` system). */
data class ScriptFriendship(
    val npcId: Int,
    val points: Int,
    val hearts: Int,
    val maxHearts: Int,
    val pointsPerHeart: Int,
    val talkedToday: Boolean,
    val giftsToday: Int,
    val giftsThisWeek: Int,
    /** Why a gift would be refused today (the day's or week's gifts are given), or null when one is welcome. */
    val giftRefusal: String?,
    val birthdayToday: Boolean
)

/** What a gift would do, as `world.gift_preview` returns it: refused with a [reason], or its [taste] (`loved`...`hated`) and [points]. */
data class ScriptGiftPreview(
    val allowed: Boolean,
    val reason: String,
    val taste: String,
    val points: Int,
    val birthday: Boolean,
    val heartsBefore: Int,
    val heartsAfter: Int
)

/** Where a scheduled NPC is heading now (`world.npc_schedule`), and where its one copy stands. */
data class ScriptNpcSchedule(
    val npcId: Int,
    val stopAt: String,
    val stopMapId: Int,
    val stopX: Int,
    val stopY: Int,
    val instanceId: String?,
    val mapId: Int?,
    val x: Int?,
    val y: Int?
)
