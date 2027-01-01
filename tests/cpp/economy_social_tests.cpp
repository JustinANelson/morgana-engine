#include "test_harness.hpp"

#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/explore/WorldMapLayout.hpp"
#include "morgana/domain/mail/MailRules.hpp"
#include "morgana/domain/market/MarketRules.hpp"
#include "morgana/domain/social/GuildRules.hpp"

#include <map>
#include <string>

using namespace morgana::domain::entity;
using namespace morgana::domain::explore;
using namespace morgana::domain::item;
using namespace morgana::domain::mail;
using namespace morgana::domain::market;
using namespace morgana::domain::social;
namespace schema = morgana::domain::schema;

void runEconomySocialTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "guild_rules_lifecycle_and_succession", []() {
        MORGANA_CHECK(GuildRules::creationProblem("A", "TAG", {}).has_value());
        MORGANA_CHECK(GuildRules::creationProblem("Wolves", "WLF", {"wolves"}).has_value());
        MORGANA_CHECK(!GuildRules::creationProblem("Wolves", "WLF", {}).has_value());

        auto g = GuildRules::create("g1", "Wolves", "wlf", "alice");
        MORGANA_CHECK_EQ(g.tag, std::string("WLF"));
        auto j1 = GuildRules::join(g, "bob");
        MORGANA_CHECK_EQ(j1.status, GuildChangeStatus::Updated);
        auto j2 = GuildRules::join(j1.guild, "carol");
        MORGANA_CHECK_EQ(j2.status, GuildChangeStatus::Updated);

        // Promote carol to officer; founder leaving promotes officer carol over earlier member bob.
        auto p = GuildRules::setRank(j2.guild, "alice", "carol", true);
        MORGANA_CHECK_EQ(p.status, GuildChangeStatus::Updated);
        auto l1 = GuildRules::leave(p.guild, "alice");
        MORGANA_CHECK_EQ(l1.status, GuildChangeStatus::Updated);
        MORGANA_CHECK_EQ(l1.guild.founderCharacterId, std::string("carol"));

        // Demote bob check + kick + disband.
        auto k = GuildRules::kick(l1.guild, "carol", "bob");
        MORGANA_CHECK_EQ(k.status, GuildChangeStatus::Updated);
        auto dis = GuildRules::leave(k.guild, "carol");
        MORGANA_CHECK_EQ(dis.status, GuildChangeStatus::Disbanded);

        // Round-trip GuildDocument preserving memberRanks order.
        const auto rt = schema::fromCbor<GuildDocument>(schema::toCbor(j2.guild));
        MORGANA_CHECK_EQ(rt.memberRanks.entries, j2.guild.memberRanks.entries);
    });

    morgana::test::runTest(ctx, "mail_rules_claim_and_delete", []() {
        ItemDefinition potion;
        potion.id = 2; potion.name = "Salve"; potion.type = ItemType::CONSUMABLE; potion.maxStack = 999;
        ItemDefinition bound;
        bound.id = 3; bound.name = "Relic"; bound.boundOnPickup = true;

        MORGANA_CHECK(MailRules::textProblem("  ", "hi").has_value());
        MORGANA_CHECK(MailRules::attachmentProblem(&bound).has_value());
        MORGANA_CHECK(!MailRules::attachmentProblem(&potion).has_value());

        MailMessageDocument msg;
        msg.id = "m1"; msg.subject = "Gift"; msg.attachedItem = ItemStack{2, 5, 100, std::nullopt, 0, 0, {}};
        MORGANA_CHECK(!MailRules::canDelete(msg));

        Inventory smallBag(1);
        ItemStack blocker{3, 1, 100, std::nullopt, 0, 0, {}};
        smallBag.slots[0] = blocker;
        const auto refused = MailRules::claim(msg, smallBag, &potion);
        MORGANA_CHECK(!refused.taken);
        MORGANA_CHECK(!refused.message.claimed);

        Inventory okBag(2);
        const auto claimed = MailRules::claim(msg, okBag, &potion);
        MORGANA_CHECK(claimed.taken);
        MORGANA_CHECK(claimed.message.claimed);
        MORGANA_CHECK_EQ(claimed.bag.totalCountOf(2), 5);
        MORGANA_CHECK(MailRules::canDelete(claimed.message));
    });

    morgana::test::runTest(ctx, "market_rules_tax_listing_and_buy", []() {
        ItemDefinition gold;
        gold.id = 1; gold.name = "Gold"; gold.type = ItemType::CURRENCY;
        ItemDefinition gem;
        gem.id = 5; gem.name = "Sapphire"; gem.type = ItemType::MATERIAL;
        std::map<int, ItemDefinition> catalog{{1, gold}, {5, gem}};

        MORGANA_CHECK_EQ(MarketRules::currencyItem(catalog)->id, 1);
        MORGANA_CHECK_EQ(MarketRules::tax(1000), 50);
        MORGANA_CHECK_EQ(MarketRules::proceeds(1000), 950);
        MORGANA_CHECK(MarketRules::listingProblem(&gold, &gold, 10, 0).has_value());
        MORGANA_CHECK(!MarketRules::listingProblem(&gem, &gold, 100, 0).has_value());

        MarketListingDocument listing;
        listing.id = "l1"; listing.sellerCharacterId = "seller"; listing.item = ItemStack{5, 2, 100, std::nullopt, 0, 0, {}};
        listing.priceCurrencyAmount = 100; listing.createdAtTick = 10;
        MORGANA_CHECK(MarketRules::isExpired(listing, 10 + MarketRules::kListingTicks));
        MORGANA_CHECK(!MarketRules::isExpired(listing, 9 + MarketRules::kListingTicks));

        Inventory buyerBag(4);
        buyerBag = buyerBag.addItem(gold, 150).updatedInventory;
        const auto selfRef = MarketRules::buy(listing, "seller", buyerBag, &gem, &gold);
        MORGANA_CHECK(!selfRef.bought);

        const auto ok = MarketRules::buy(listing, "buyer", buyerBag, &gem, &gold);
        MORGANA_CHECK(ok.bought);
        MORGANA_CHECK_EQ(ok.bag.totalCountOf(1), 50);
        MORGANA_CHECK_EQ(ok.bag.totalCountOf(5), 2);
    });

    morgana::test::runTest(ctx, "world_map_layout_and_world_docs_schema", []() {
        const auto pos = WorldMapLayout::layout({
            {1, 0, 0, 2, 0},
            {2, 0, 0, 0, 1},
            {10, 0, 0, 0, 0},
        });
        MORGANA_CHECK_EQ(pos.size(), size_t(3));
        MORGANA_CHECK_EQ(pos[0].second, (GridPos{0, 0}));
        MORGANA_CHECK_EQ(pos[1].second, (GridPos{1, 0}));
        MORGANA_CHECK_EQ(pos[2].second, (GridPos{3, 0}));

        WorldObject obj{"obj-1", "chest", 1, 5, 6, std::string("alice"), std::nullopt, 10, 50, {{"open", "0"}}};
        MORGANA_CHECK_EQ(schema::fromJson<WorldObject>(schema::toJson(obj)), obj);

        OwnedHome home{"alice", 2, HomeAccessPolicy::PUBLIC, {"bob"}, {{"bed", 3, 4, {}}}};
        MORGANA_CHECK_EQ(schema::fromCbor<OwnedHome>(schema::toCbor(home)), home);
    });
}
