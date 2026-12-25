package com.morgana.domain.script

/**
 * Permissions required by scripts to apply specific [ScriptEffect] mutations.
 * If a game declares a `capabilities` set in `game.json`, only effects matching
 * those capabilities are allowed to mutate simulation state.
 * If `capabilities` is null (default), all effects are permitted.
 */
object ScriptCapability {
    const val DAMAGE = "damage"
    const val HEAL = "heal"
    const val INVENTORY = "inventory"
    const val TELEPORT = "teleport"
    const val STATUS = "status"
    const val MESSAGE = "message"
    const val VISUAL = "visual"
    const val PROJECTILE = "projectile"
    const val PROGRESSION = "progression"
    const val VITAL = "vital"
    const val STATE = "state"

    /** Changing map tiles at runtime (`world.set_tile`, `set_tile_attribute`, `restore_tile`). */
    const val TILES = "tiles"

    /**
     * Running event commands from Lua (`world.run_command` and its shorthands, roadmap E11). An event command can give items,
     * warp, start quests and more, so a game that limits its scripts' capabilities must grant this one on purpose.
     */
    const val EVENTS = "events"

    val ALL: Set<String> = setOf(
        DAMAGE,
        HEAL,
        INVENTORY,
        TELEPORT,
        STATUS,
        MESSAGE,
        VISUAL,
        PROJECTILE,
        PROGRESSION,
        VITAL,
        STATE,
        TILES,
        EVENTS
    )

    /** Returns the capability required by this effect. */
    fun requiredCapability(effect: ScriptEffect): String = when (effect) {
        is ScriptEffect.DamagePlayer, is ScriptEffect.DamageNpc -> DAMAGE
        is ScriptEffect.HealPlayer, is ScriptEffect.HealNpc -> HEAL
        is ScriptEffect.GiveItem, is ScriptEffect.RemoveItem, is ScriptEffect.UpgradeGear, is ScriptEffect.GiveGift -> INVENTORY
        is ScriptEffect.WarpPlayer, is ScriptEffect.GrapplePlayer, is ScriptEffect.EnterHome, is ScriptEffect.LeaveHome -> TELEPORT
        is ScriptEffect.ApplyStatus, is ScriptEffect.RemoveStatus, is ScriptEffect.StunNpc -> STATUS
        is ScriptEffect.BroadcastMessage, is ScriptEffect.SendPlayerMessage, is ScriptEffect.SendMail, is ScriptEffect.NpcSay,
        is ScriptEffect.OpenWindow, is ScriptEffect.CloseWindow, is ScriptEffect.OpenShop,
        is ScriptEffect.PlaySound, is ScriptEffect.PlayMusic, is ScriptEffect.PlayAmbient -> MESSAGE
        is ScriptEffect.EmitFloatingText, is ScriptEffect.TriggerAnimation, is ScriptEffect.EmitSkillEffect,
        is ScriptEffect.SetTileHighlights, is ScriptEffect.ClearTileHighlights -> VISUAL
        is ScriptEffect.SpawnProjectile, is ScriptEffect.SpawnBulletPattern -> PROJECTILE
        is ScriptEffect.AwardExperience, is ScriptEffect.SetPlayerVariable, is ScriptEffect.SetRunSeed, is ScriptEffect.AddFriendship -> PROGRESSION
        is ScriptEffect.ConsumeVital -> VITAL
        is ScriptEffect.SetState, is ScriptEffect.SetWorldText, is ScriptEffect.SetWorldFlag, is ScriptEffect.ScheduleOnce, is ScriptEffect.CancelSchedule,
        is ScriptEffect.PlaceObject, is ScriptEffect.RemoveObject, is ScriptEffect.DamageObject, is ScriptEffect.HealObject, is ScriptEffect.SetObjectData,
        is ScriptEffect.WaterSoil, is ScriptEffect.DespawnNpcs, is ScriptEffect.ResetMap, is ScriptEffect.SetCompanions, is ScriptEffect.SpawnNpc, is ScriptEffect.RemoveNpc,
        is ScriptEffect.EnsureHome, is ScriptEffect.SetHomeAccess, is ScriptEffect.InviteToHome, is ScriptEffect.UninviteFromHome, is ScriptEffect.UpgradeHome,
        is ScriptEffect.StartTurns, is ScriptEffect.AdvanceTurn, is ScriptEffect.EndTurns,
        is ScriptEffect.SpawnSwarm, is ScriptEffect.ClearSwarm, is ScriptEffect.PhysicsImpulse -> STATE
        is ScriptEffect.SetTileLayer, is ScriptEffect.SetTileAttribute, is ScriptEffect.RestoreTile -> TILES
        is ScriptEffect.RunEventCommands -> EVENTS
    }
}

