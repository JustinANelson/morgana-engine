package com.morgana.client.ui

/**
 * The one list of places the HUD can open, shared by the Menu window (touch and desktop) so the same things appear under the same
 * headings everywhere. Pure: what a given game shows is decided from [Context], so it is tested without a screen.
 *
 * Windows that only support another window are not destinations. Controls and Accessibility are reached from Settings, the vendor
 * finder from the World map, and the ignore list from Friends, so each topic has one door.
 */
object HudMenuModel {
    enum class Category(val label: String) {
        CHARACTER("Character"),
        JOURNAL("Journal"),
        WORLD("World"),
        SOCIAL("Social"),
        SYSTEM("System")
    }

    enum class Destination(val category: Category) {
        CHARACTER(Category.CHARACTER),
        INVENTORY(Category.CHARACTER),
        ABILITIES(Category.CHARACTER),
        CRAFTING(Category.CHARACTER),
        MASTERY(Category.CHARACTER),
        QUESTS(Category.JOURNAL),
        BESTIARY(Category.JOURNAL),
        PETS(Category.JOURNAL),
        MINIMAP(Category.WORLD),
        WORLD_MAP(Category.WORLD),
        PARTY(Category.SOCIAL),
        GUILD(Category.SOCIAL),
        FRIENDS(Category.SOCIAL),
        MAIL(Category.SOCIAL),
        MARKET(Category.SOCIAL),
        STALL(Category.SOCIAL),
        CHAT(Category.SYSTEM),
        SETTINGS(Category.SYSTEM),
        ADMIN(Category.SYSTEM)
    }

    /** What the connected game and the player allow; one flag per destination that can be absent. */
    data class Context(
        val spells: Boolean = true,
        val crafting: Boolean = false,
        val mastery: Boolean = false,
        val bestiary: Boolean = false,
        val pets: Boolean = false,
        val party: Boolean = false,
        val guild: Boolean = false,
        val friends: Boolean = false,
        val ignore: Boolean = false,
        val mail: Boolean = false,
        val market: Boolean = false,
        val stall: Boolean = false,
        val minimap: Boolean = false,
        val exploration: Boolean = false,
        val chat: Boolean = false,
        val staff: Boolean = false
    )

    data class Section(val category: Category, val destinations: List<Destination>)

    /** Whether [d] is offered at all. Friends also covers the ignore list, which lives inside that window. */
    fun available(d: Destination, c: Context): Boolean = when (d) {
        Destination.CHARACTER, Destination.INVENTORY, Destination.QUESTS, Destination.SETTINGS -> true
        Destination.ABILITIES -> c.spells
        Destination.CRAFTING -> c.crafting
        Destination.MASTERY -> c.mastery
        Destination.BESTIARY -> c.bestiary
        Destination.PETS -> c.pets
        Destination.MINIMAP -> c.minimap
        Destination.WORLD_MAP -> c.exploration
        Destination.PARTY -> c.party
        Destination.GUILD -> c.guild
        Destination.FRIENDS -> c.friends || c.ignore
        Destination.MAIL -> c.mail
        Destination.MARKET -> c.market
        Destination.STALL -> c.stall
        Destination.CHAT -> c.chat
        Destination.ADMIN -> c.staff
    }

    /** The menu, grouped by heading in a fixed order; a heading with nothing under it is left out. */
    fun sections(c: Context): List<Section> =
        Category.entries.mapNotNull { cat ->
            val list = Destination.entries.filter { it.category == cat && available(it, c) }
            if (list.isEmpty()) null else Section(cat, list)
        }
}
