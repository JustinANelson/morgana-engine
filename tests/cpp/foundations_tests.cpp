#include "test_harness.hpp"

#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/explore/Exploration.hpp"
#include "morgana/domain/social/SocialRules.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <string>
#include <vector>

using namespace morgana::domain::access;
using namespace morgana::domain::chat;
using namespace morgana::domain::explore;
using namespace morgana::domain::social;
using namespace morgana::domain::stats;
namespace schema = morgana::domain::schema;

void runFoundationsTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "access_level_hierarchy_and_revocation", []() {
        MORGANA_CHECK(hasAtLeast(AccessLevel::DEVELOPER, AccessLevel::MAPPER));
        MORGANA_CHECK(!hasAtLeast(AccessLevel::MONITOR, AccessLevel::MAPPER));
        MORGANA_CHECK(hasPermission(AccessLevel::PLAYER, PermissionFlag::CHAT));
        MORGANA_CHECK(!hasPermission(AccessLevel::PLAYER, PermissionFlag::CHAT, {}, {PermissionFlag::CHAT}));
        // Owner cannot be revoked.
        MORGANA_CHECK(hasPermission(AccessLevel::OWNER, PermissionFlag::EDIT_MAP, {}, {PermissionFlag::EDIT_MAP}));
        MORGANA_CHECK(canOpenAdminPanel(AccessLevel::PLAYER, {PermissionFlag::EDIT_MAP}));
        MORGANA_CHECK_EQ(accessLevelFromRank(99), AccessLevel::OWNER);
        MORGANA_CHECK_EQ(accessLevelFromRank(-3), AccessLevel::PLAYER);
    });

    morgana::test::runTest(ctx, "vital_state_and_status_effect_schema", []() {
        const VitalState full{50, 100};
        MORGANA_CHECK_EQ(full.applyDamage(80).cur, 0);
        MORGANA_CHECK(!full.applyDamage(80).isAlive());
        MORGANA_CHECK_EQ(full.heal(90).cur, 100);

        ActiveStatusEffect eff;
        eff.id = "stun_1";
        eff.type = StatusEffectType::STUN;
        eff.sourceEntityId = "mob_1";
        eff.magnitude = 5;
        eff.attributeModifiers = {{"agi", -3}};
        eff.remainingTicks = 40;
        MORGANA_CHECK(eff.preventsMovement());
        MORGANA_CHECK(eff.preventsActions());
        MORGANA_CHECK(isNegativeStatus(eff.type));

        const auto roundTrip = schema::fromCbor<ActiveStatusEffect>(schema::toCbor(eff));
        MORGANA_CHECK_EQ(roundTrip, eff);
    });

    morgana::test::runTest(ctx, "role_play_chat_parsing_and_recipients", []() {
        const auto me = RolePlayChat::parseCommand("/ME draws her blade");
        MORGANA_CHECK(me.has_value());
        MORGANA_CHECK_EQ(me->style, ChatStyle::ACTION);
        MORGANA_CHECK_EQ(me->text, std::string("draws her blade"));

        const auto ooc = RolePlayChat::parseText("(( brb tea ))", false);
        MORGANA_CHECK_EQ(ooc.style, ChatStyle::OOC);
        MORGANA_CHECK_EQ(ooc.text, std::string("brb tea"));

        MORGANA_CHECK(!RolePlayChat::parseCommand("/unknown hello").has_value());
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)RolePlayChatSettings(-1, 2));
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)RolePlayChatSettings(0, 0));

        const Listener speaker{"a", 1, 5, 5};
        const std::vector<Listener> everyone = {
            speaker,
            {"near", 1, 7, 5},
            {"far", 1, 20, 5},
            {"neighbor", 2, 0, 0},
        };
        const RolePlayChatSettings cfg(4, 2, true);
        const auto quietIds = RolePlayChat::recipients(speaker, everyone, ChatStyle::QUIET, cfg);
        MORGANA_CHECK_EQ(quietIds.size(), size_t(2));

        const auto shoutIds = RolePlayChat::recipients(
            speaker, everyone, ChatStyle::SHOUT, cfg,
            [](int mapId) { return mapId == 1 ? std::set<int>{2} : std::set<int>{}; });
        MORGANA_CHECK_EQ(shoutIds.size(), size_t(4));

        const auto [sender, msg] = RolePlayChat::plainFallback(ChatStyle::NARRATION, "GM", "Thunder rolls.");
        MORGANA_CHECK_EQ(sender, std::string("Narrator"));
        MORGANA_CHECK_EQ(msg, std::string("Thunder rolls."));
    });

    morgana::test::runTest(ctx, "social_rules_and_guild_bank_log", []() {
        auto add1 = FriendRules::add({}, "Alice", "Bob");
        MORGANA_CHECK(add1.updated);
        MORGANA_CHECK(!FriendRules::add(add1.names, "Alice", "bob").updated);
        MORGANA_CHECK(!FriendRules::add(add1.names, "Alice", "alice").updated);
        MORGANA_CHECK(FriendRules::contains(add1.names, "BOB"));
        const auto sorted = FriendRules::sorted({"zoe", "Ben", "amy"}, [](const std::string& n) { return n == "zoe"; });
        MORGANA_CHECK_EQ(sorted[0], std::string("zoe"));
        MORGANA_CHECK_EQ(sorted[1], std::string("amy"));
        MORGANA_CHECK_EQ(sorted[2], std::string("Ben"));

        auto ig = IgnoreRules::add({}, "Alice", "Spammer");
        MORGANA_CHECK(ig.updated);
        MORGANA_CHECK(IgnoreRules::remove(ig.names, "spammer").updated);

        const std::string encoded = GuildBankLog::line(1'728'000 + 20 * 3660, "Ana deposited 5 x Salve");
        const auto [tick, body] = GuildBankLog::parse(encoded);
        MORGANA_CHECK(tick.has_value());
        MORGANA_CHECK_EQ(body, std::string("Ana deposited 5 x Salve"));
        MORGANA_CHECK_EQ(GuildBankLog::display(encoded), std::string("Day 2 01:01  Ana deposited 5 x Salve"));
        MORGANA_CHECK_EQ(GuildBankLog::display("legacy line"), std::string("legacy line"));
    });

    morgana::test::runTest(ctx, "exploration_reveal_negative_coords_and_schema", []() {
        MORGANA_CHECK_EQ(Exploration::chunksAcross(50), 13);
        MORGANA_CHECK_EQ(Exploration::chunkCount(50, 50), 169);

        const auto map1 = Exploration::reveal(nullptr, 20, 20, 0, 0, 7);
        MORGANA_CHECK(map1.has_value());
        MORGANA_CHECK(Exploration::isTileExplored(&(*map1), 20, 0, 0));
        MORGANA_CHECK(!Exploration::isTileExplored(&(*map1), 20, -1, 0));
        MORGANA_CHECK(!Exploration::reveal(&(*map1), 20, 20, 0, 0, 7).has_value());

        const auto map2 = Exploration::revealRect(&(*map1), 20, 20, 12, 12, 8, 8);
        MORGANA_CHECK(map2.has_value());
        MORGANA_CHECK(Exploration::isTileExplored(&(*map2), 20, 19, 19));
        MORGANA_CHECK(Exploration::exploredChunks(&(*map2)) > Exploration::exploredChunks(&(*map1)));
        MORGANA_CHECK(Exploration::percent(&(*map2), 20, 20) > 0);

        const auto roundTrip = schema::fromJson<ExploredMap>(schema::toJson(*map2));
        MORGANA_CHECK_EQ(roundTrip, *map2);
    });
}
