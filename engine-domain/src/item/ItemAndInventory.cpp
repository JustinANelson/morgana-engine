#include "morgana/domain/item/ItemAndInventory.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>

namespace morgana::domain::item {

namespace {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

} // namespace

std::optional<EquipmentSlot> ItemDefinition::equipmentSlotOrNull() const {
    if (!equipSlot.empty()) {
        bool allSpace = true;
        for (unsigned char c : equipSlot) {
            if (!std::isspace(c)) { allSpace = false; break; }
        }
        if (!allSpace) return EquipmentSlot{equipSlot};
    }
    switch (type) {
        case ItemType::WEAPON: return EquipmentSlot{"WEAPON"};
        case ItemType::SHIELD: return EquipmentSlot{"SHIELD"};
        case ItemType::HELMET: return EquipmentSlot{"HELMET"};
        case ItemType::ARMOR: return EquipmentSlot{"ARMOR"};
        case ItemType::BOOTS: return EquipmentSlot{"BOOTS"};
        case ItemType::RING: return EquipmentSlot{"RING"};
        case ItemType::AMULET: return EquipmentSlot{"AMULET"};
        case ItemType::TOOL: return EquipmentSlot{"TOOL"};
        case ItemType::AMMO: return EquipmentSlot{"AMMO"};
        default: return std::nullopt;
    }
}

bool ItemDefinition::canDualWield() const noexcept {
    if (type != ItemType::WEAPON || twoHanded || weaponStyle != WeaponStyle::MELEE) return false;
    for (unsigned char c : equipSlot) {
        if (!std::isspace(c)) return false;
    }
    return true;
}

bool ItemDefinition::isEffectivelyStackable() const noexcept {
    return stackable || type == ItemType::CURRENCY || type == ItemType::AMMO ||
           type == ItemType::CONSUMABLE || type == ItemType::MATERIAL;
}

int ItemDefinition::effectiveMaxStack() const noexcept {
    return isEffectivelyStackable() ? std::max(maxStack, 999) : 1;
}

std::vector<int> ItemDefinition::freshSockets() const {
    if (isEffectivelyStackable()) return {};
    return std::vector<int>(static_cast<size_t>(std::clamp(sockets, 0, ItemStack::kMaxSockets)), 0);
}

void ItemStack::validate() const {
    if (itemId <= 0) throw std::invalid_argument("ItemStack itemId must be positive");
    if (amount <= 0) throw std::invalid_argument("ItemStack amount must be positive");
    if (plus < 0 || plus > kMaxPlus) throw std::invalid_argument("ItemStack plus out of range");
    if (compositionPoints < 0) throw std::invalid_argument("ItemStack compositionPoints must be non-negative");
    if (sockets.size() > static_cast<size_t>(kMaxSockets)) throw std::invalid_argument("ItemStack too many sockets");
    for (int s : sockets) {
        if (s < 0) throw std::invalid_argument("ItemStack socket id must be non-negative");
    }
}

Inventory::Inventory() : maxSlots(kDefaultMaxSlots), slots(static_cast<size_t>(kDefaultMaxSlots), std::nullopt) {}

Inventory::Inventory(int maxSlotsIn)
    : maxSlots(maxSlotsIn), slots(static_cast<size_t>(std::clamp(maxSlotsIn, 1, kMaxSlotsLimit)), std::nullopt) {
    if (maxSlots < 1 || maxSlots > kMaxSlotsLimit) {
        throw std::invalid_argument("Inventory maxSlots must be between 1 and 200");
    }
}

Inventory::Inventory(int maxSlotsIn, std::vector<std::optional<ItemStack>> slotsIn)
    : maxSlots(maxSlotsIn), slots(std::move(slotsIn)) {
    if (maxSlots < 1 || maxSlots > kMaxSlotsLimit) {
        throw std::invalid_argument("Inventory maxSlots must be between 1 and 200");
    }
    if (static_cast<int>(slots.size()) != maxSlots) {
        throw std::invalid_argument("Inventory slots size must equal maxSlots");
    }
}

void Inventory::postFromJson(const schema::Json& j) {
    if (maxSlots < 1 || maxSlots > kMaxSlotsLimit) {
        throw std::runtime_error("Inventory maxSlots out of range");
    }
    if (!j.contains("slots")) {
        slots.assign(static_cast<size_t>(maxSlots), std::nullopt);
    } else if (static_cast<int>(slots.size()) != maxSlots) {
        throw std::runtime_error("Inventory slots size does not match maxSlots");
    }
}

std::optional<ItemStack> Inventory::getSlot(int index) const noexcept {
    if (index < 0 || index >= static_cast<int>(slots.size())) return std::nullopt;
    return slots[static_cast<size_t>(index)];
}

Inventory Inventory::expand(int extraSlots, int cap) const {
    const int clampedCap = std::clamp(cap, 1, kMaxSlotsLimit);
    const int target = std::min(maxSlots + std::max(0, extraSlots), clampedCap);
    if (target <= maxSlots) return *this;
    auto next = slots;
    next.resize(static_cast<size_t>(target), std::nullopt);
    return Inventory(target, std::move(next));
}

int Inventory::totalCountOf(int itemId) const noexcept {
    int sum = 0;
    for (const auto& s : slots) {
        if (s.has_value() && s->itemId == itemId) sum += s->amount;
    }
    return sum;
}

bool Inventory::hasItem(int itemId, int minAmount) const noexcept {
    return totalCountOf(itemId) >= minAmount;
}

InventoryMutationResult Inventory::addItem(const ItemDefinition& itemDef, int amount) const {
    if (amount <= 0) throw std::invalid_argument("Amount to add must be > 0");
    auto next = slots;
    int remaining = amount;
    const int limit = itemDef.effectiveMaxStack();

    if (itemDef.isEffectivelyStackable()) {
        for (auto& slot : next) {
            if (remaining <= 0) break;
            if (slot.has_value() && slot->itemId == itemDef.id && slot->amount < limit) {
                const int space = limit - slot->amount;
                const int transfer = std::min(remaining, space);
                slot->amount += transfer;
                remaining -= transfer;
            }
        }
    }

    for (auto& slot : next) {
        if (remaining <= 0) break;
        if (!slot.has_value()) {
            const int place = itemDef.isEffectivelyStackable() ? std::min(remaining, limit) : 1;
            ItemStack st;
            st.itemId = itemDef.id;
            st.amount = place;
            st.sockets = itemDef.freshSockets();
            slot = std::move(st);
            remaining -= place;
        }
    }

    return {Inventory(maxSlots, std::move(next)), amount - remaining, remaining};
}

InventoryMutationResult Inventory::addStack(const ItemDefinition& itemDef, const ItemStack& stack) const {
    if (itemDef.isEffectivelyStackable()) return addItem(itemDef, stack.amount);
    auto next = slots;
    int remaining = stack.amount;
    for (auto& slot : next) {
        if (remaining <= 0) break;
        if (!slot.has_value()) {
            ItemStack copy = stack;
            copy.amount = 1;
            slot = std::move(copy);
            --remaining;
        }
    }
    return {Inventory(maxSlots, std::move(next)), stack.amount - remaining, remaining};
}

std::optional<std::pair<Inventory, ItemStack>> Inventory::removeFromSlot(int slotIndex, int amount) const {
    if (slotIndex < 0 || slotIndex >= static_cast<int>(slots.size()) || amount <= 0) return std::nullopt;
    const auto& cur = slots[static_cast<size_t>(slotIndex)];
    if (!cur.has_value() || cur->amount < amount) return std::nullopt;
    auto next = slots;
    const int remaining = cur->amount - amount;
    if (remaining > 0) next[static_cast<size_t>(slotIndex)]->amount = remaining;
    else next[static_cast<size_t>(slotIndex)] = std::nullopt;
    ItemStack taken = *cur;
    taken.amount = amount;
    return std::make_pair(Inventory(maxSlots, std::move(next)), std::move(taken));
}

std::optional<Inventory> Inventory::removeByItemId(int itemId, int amount) const {
    if (amount <= 0) return *this;
    if (!hasItem(itemId, amount)) return std::nullopt;
    auto next = slots;
    int rem = amount;
    for (auto& slot : next) {
        if (rem <= 0) break;
        if (slot.has_value() && slot->itemId == itemId) {
            const int take = std::min(rem, slot->amount);
            const int left = slot->amount - take;
            if (left > 0) slot->amount = left;
            else slot = std::nullopt;
            rem -= take;
        }
    }
    return Inventory(maxSlots, std::move(next));
}

std::optional<Inventory> Inventory::removeFromSlotByItem(int index, int itemId, int amount) const {
    if (amount <= 0) return *this;
    if (index < 0 || index >= static_cast<int>(slots.size())) return std::nullopt;
    const auto& cur = slots[static_cast<size_t>(index)];
    if (!cur.has_value() || cur->itemId != itemId || cur->amount < amount) return std::nullopt;
    auto next = slots;
    const int left = cur->amount - amount;
    if (left > 0) next[static_cast<size_t>(index)]->amount = left;
    else next[static_cast<size_t>(index)] = std::nullopt;
    return Inventory(maxSlots, std::move(next));
}

Inventory Inventory::swapSlots(int fromIndex, int toIndex) const {
    if (fromIndex < 0 || fromIndex >= static_cast<int>(slots.size()) ||
        toIndex < 0 || toIndex >= static_cast<int>(slots.size()) || fromIndex == toIndex) {
        return *this;
    }
    auto next = slots;
    std::swap(next[static_cast<size_t>(fromIndex)], next[static_cast<size_t>(toIndex)]);
    return Inventory(maxSlots, std::move(next));
}

int Inventory::roomFor(const ItemDefinition& itemDef) const noexcept {
    const int limit = itemDef.effectiveMaxStack();
    int empty = 0;
    int topUp = 0;
    for (const auto& s : slots) {
        if (!s.has_value()) {
            ++empty;
        } else if (itemDef.isEffectivelyStackable() && s->itemId == itemDef.id) {
            topUp += std::max(0, limit - s->amount);
        }
    }
    if (!itemDef.isEffectivelyStackable()) return empty;
    const int64_t fromEmpty = std::min<int64_t>(static_cast<int64_t>(empty) * limit, std::numeric_limits<int>::max());
    return topUp + static_cast<int>(std::min<int64_t>(fromEmpty, std::numeric_limits<int>::max() - topUp));
}

Inventory Inventory::grownTo(int size) const {
    const int target = std::clamp(size, maxSlots, kMaxSlotsLimit);
    if (target == maxSlots) return *this;
    auto next = slots;
    next.resize(static_cast<size_t>(target), std::nullopt);
    return Inventory(target, std::move(next));
}

Inventory Inventory::sorted(const std::map<int, ItemDefinition>& items) const {
    std::vector<ItemStack> kept;
    std::map<int, int> merged;
    std::vector<int> mergeOrder;

    for (const auto& s : slots) {
        if (!s.has_value()) continue;
        auto it = items.find(s->itemId);
        if (it != items.end() && it->second.isEffectivelyStackable()) {
            if (!merged.contains(s->itemId)) mergeOrder.push_back(s->itemId);
            merged[s->itemId] += s->amount;
        } else {
            kept.push_back(*s);
        }
    }

    for (int id : mergeOrder) {
        const int limit = items.at(id).effectiveMaxStack();
        int left = merged.at(id);
        while (left > 0) {
            const int n = std::min(left, limit);
            ItemStack st;
            st.itemId = id;
            st.amount = n;
            kept.push_back(std::move(st));
            left -= n;
        }
    }

    std::stable_sort(kept.begin(), kept.end(), [&](const ItemStack& a, const ItemStack& b) {
        auto ia = items.find(a.itemId);
        auto ib = items.find(b.itemId);
        const int ordA = (ia != items.end()) ? static_cast<int>(ia->second.type) : std::numeric_limits<int>::max();
        const int ordB = (ib != items.end()) ? static_cast<int>(ib->second.type) : std::numeric_limits<int>::max();
        if (ordA != ordB) return ordA < ordB;
        const std::string nameA = (ia != items.end()) ? toLowerAscii(ia->second.name) : "";
        const std::string nameB = (ib != items.end()) ? toLowerAscii(ib->second.name) : "";
        if (nameA != nameB) return nameA < nameB;
        if (a.itemId != b.itemId) return a.itemId < b.itemId;
        return a.amount > b.amount;
    });

    std::vector<std::optional<ItemStack>> out(static_cast<size_t>(maxSlots), std::nullopt);
    for (size_t i = 0; i < kept.size() && i < out.size(); ++i) {
        out[i] = std::move(kept[i]);
    }
    return Inventory(maxSlots, std::move(out));
}

} // namespace morgana::domain::item
