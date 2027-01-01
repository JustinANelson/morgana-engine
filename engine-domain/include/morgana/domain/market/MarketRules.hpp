#pragma once

#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::domain::market {

struct MarketPurchaseResult {
    bool bought = false;
    item::Inventory bag;
    std::string reason;
};

// Pure rules for the player market matching MarketRules.kt.
struct MarketRules {
    static constexpr int kMaxListingsPerSeller = 10;
    static constexpr int kMaxPrice = 1'000'000'000;
    static constexpr int kMaxVisible = 200;
    static constexpr int64_t kListingTicks = 7LL * 24 * 60 * 60 * 20;
    static constexpr int kTaxPercent = 5;

    static const item::ItemDefinition* currencyItem(const std::map<int, item::ItemDefinition>& items) noexcept;
    static int tax(int price) noexcept;
    static int proceeds(int price) noexcept;
    static bool isExpired(const entity::MarketListingDocument& listing, int64_t nowTick) noexcept;

    static std::optional<std::string> listingProblem(const item::ItemDefinition* item,
                                                     const item::ItemDefinition* currency,
                                                     int price,
                                                     int sellerListingCount);

    static MarketPurchaseResult buy(const entity::MarketListingDocument& listing,
                                    std::string_view buyerCharacterId,
                                    const item::Inventory& bag,
                                    const item::ItemDefinition* itemDef,
                                    const item::ItemDefinition* currency);
};

} // namespace morgana::domain::market
