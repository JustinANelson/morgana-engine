package com.morgana.domain.sim

/**
 * Multi-unit order dispatch implementation extracted from [WorldSimulation] to keep file size under Mandate #13.
 */
internal fun WorldSimulation.issueUnitOrderImpl(
    characterId: String,
    entityIds: List<String>,
    action: String,
    tileX: Int,
    tileY: Int,
    targetEntityId: String = ""
): List<WorldSimulationEvent> {
    if (players[characterId] == null) return emptyList()
    val hooks = scripts.registry.unitOrderHooks()
    if (hooks.isEmpty() || !modules.isEnabled(OptionalModule.LUA_PLUGINS)) return emptyList()
    val capped = entityIds.filter { it.isNotBlank() }.distinct().take(64)
    if (capped.isEmpty()) return emptyList()
    val view = asScriptWorldView()
    val snap = view.getPlayer(characterId) ?: return emptyList()
    val out = mutableListOf<WorldSimulationEvent>()
    for (hook in hooks) {
        val active = scripts.registry.pluginOf(hook.moduleId)?.requires?.all { modules.isEnabled(it) } ?: true
        if (!active) continue
        for (effect in hook.onOrder(snap, capped, action, tileX, tileY, targetEntityId, view)) {
            out.addAll(applyScriptEffect(effect))
        }
    }
    return out
}
