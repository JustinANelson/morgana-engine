#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"

using morgana::domain::game::BlankGameCore;
using morgana::domain::game::GameDefinitionCore;
namespace schema = morgana::domain::schema;

void runSchemaTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "game_definition_json_and_cbor_roundtrip", []() {
        const GameDefinitionCore original = BlankGameCore::definition();
        const auto json = schema::toJson(original);
        const auto fromJ = schema::fromJson<GameDefinitionCore>(json);
        MORGANA_CHECK_EQ(fromJ.id, original.id);
        MORGANA_CHECK_EQ(fromJ.name, original.name);
        MORGANA_CHECK_EQ(fromJ.attributes.size(), original.attributes.size());
        MORGANA_CHECK_EQ(fromJ.vitals.size(), original.vitals.size());
        MORGANA_CHECK(fromJ.vitals[0].role.has_value());
        MORGANA_CHECK_EQ(fromJ.combat.melee, original.combat.melee);

        const auto cborBytes = schema::toCbor(original);
        MORGANA_CHECK(!cborBytes.empty());
        const auto fromC = schema::fromCbor<GameDefinitionCore>(cborBytes);
        MORGANA_CHECK_EQ(fromC.id, original.id);
        MORGANA_CHECK_EQ(fromC.vitals[1].maxExpr, original.vitals[1].maxExpr);
        MORGANA_CHECK_EQ(fromC.progression.xpExpr.value(), original.progression.xpExpr.value());
    });

    morgana::test::runTest(ctx, "emit_json_schema_draft_2020_12", []() {
        const auto doc = schema::emitJsonSchema<GameDefinitionCore>("Morgana game definition (game.json)");
        MORGANA_CHECK_EQ(doc["$schema"].get<std::string>(), std::string("https://json-schema.org/draft/2020-12/schema"));
        MORGANA_CHECK_EQ(doc["$ref"].get<std::string>(), std::string("#/$defs/com.morgana.domain.game.GameDefinition"));
        MORGANA_CHECK(doc["$defs"].contains("com.morgana.domain.game.GameDefinition"));
        MORGANA_CHECK(doc["$defs"].contains("com.morgana.domain.game.AttributeDefinition"));
        MORGANA_CHECK(doc["$defs"].contains("com.morgana.domain.game.VitalDefinition"));
        MORGANA_CHECK(doc["$defs"].contains("com.morgana.domain.game.VitalRole"));

        const auto& vitalProps = doc["$defs"]["com.morgana.domain.game.VitalDefinition"]["properties"];
        MORGANA_CHECK(vitalProps.contains("role"));
        MORGANA_CHECK(vitalProps["role"].contains("anyOf"));
        MORGANA_CHECK_EQ(doc["$defs"]["com.morgana.domain.game.VitalRole"]["enum"][0].get<std::string>(), std::string("life"));
    });
}
