#include "morgana/domain/market/MarketRules.hpp"

namespace morgana::domain::market {

const item::ItemDefinition* MarketRules::currencyItem(const std::map<int, item::ItemDefinition>& items) noexcept {
    auto it1 = items.find(1);
    if (it1 != items.end() && it1->second.type == item::ItemType::CURRENCY) {
        return &it1->second;
    }
    // std::map is ordered by item id ascending, so first CURRENCY match is lowest id.
    for (const auto& [id, def] : items) {
        if (def.type == item::ItemType::CURRENCY) return &def;
    }
    return nullptr;
}

int MarketRules::tax(int price) noexcept {
    return static_cast<int>(static_cast<int64_t>(price) * kTaxPercent / 100LL);
}

int MarketRules::proceeds(int price) noexcept {
    return price - tax(price);
}

bool MarketRules::isExpired(const entity::MarketListingDocument& listing, int64_t nowTick) noexcept {
    return (nowTick - listing.createdAtTick) >= kListingTicks;
}

std::optional<std::string> MarketRules::listingProblem(const item::ItemDefinition* item,
                                                       const item::ItemDefinition* currency,
                                                       int price,
                                                       int sellerListingCount) {
    if (!currency) return "This world has no currency, so nothing can be sold.";
    if (!item) return "That item does not exist.";
    if (item->type == item::ItemType::CURRENCY) return "Currency cannot be sold on the market.";
    if (item->boundOnPickup) return item->name + " is bound to you and cannot be sold.";
    if (price < 1 || price > kMaxPrice) {
        return "The price must be between 1 and " + std::to_string(kMaxPrice) + " " + currency->name + ".";
    }
    if (sellerListingCount >= kMaxListingsPerSeller) {
        return "You already have " + std::to_string(kMaxListingsPerSeller) + " listings up.";
    }
    return std::nullopt;
}

MarketPurchaseResult MarketRules::buy(const entity::MarketListingDocument& listing,
                                      std::string_view buyerCharacterId,
                                      const item::Inventory& bag,
                                      const item::ItemDefinition* itemDef,
                                      const item::ItemDefinition* currency) {
    if (!itemDef || !currency) {
        return {false, bag, "That listing can no longer be bought."};
    }
    if (listing.sellerCharacterId == buyerCharacterId) {
        return {false, bag, "That is your own listing; cancel it instead."};
    }
    auto paidOpt = bag.removeByItemId(currency->id, listing.priceCurrencyAmount);
    if (!paidOpt.has_value()) {
        return {false, bag,
                "You need " + std::to_string(listing.priceCurrencyAmount) + " " + currency->name + " for that."};
    }
    if (paidOpt->roomFor(*itemDef) < listing.item.amount) {
        return {false, bag,
                "Your bag is too full for " + itemDef->name + " x" + std::to_string(listing.item.amount) + "."};
    }
    auto added = paidOpt->addStack(*itemDef, listing.item);
    if (added.overflowAmount > 0) {
        return {false, bag,
                "Your bag is too full for " + itemDef->name + " x" + std::to_string(listing.item.amount) + "."};
    }
    return {true, std::move(added.updatedInventory), ""};
}

} // namespace morgana::domain::market
