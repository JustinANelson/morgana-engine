#include "morgana/domain/event/EventCommand.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace morgana::domain::event {

bool DialogueChoice::operator==(const DialogueChoice& other) const {
    return label == other.label && commands == other.commands;
}

namespace cmd {

bool ShowDialogue::operator==(const ShowDialogue& o) const {
    return speakerName == o.speakerName && text == o.text && portraitId == o.portraitId && choices == o.choices;
}

std::vector<EventCondition> Conditional::allConditions() const {
    std::vector<EventCondition> out;
    out.reserve(1 + extraConditions.size());
    out.push_back(condition);
    for (const auto& c : extraConditions) out.push_back(c);
    return out;
}

bool Conditional::operator==(const Conditional& o) const {
    return condition == o.condition && then == o.then && otherwise == o.otherwise &&
           extraConditions == o.extraConditions && matchMode == o.matchMode;
}

bool Loop::operator==(const Loop& o) const {
    return commands == o.commands;
}

} // namespace cmd

const char* EventCommand::typeName() const noexcept {
    return std::visit([](const auto& c) noexcept -> const char* {
        using C = std::decay_t<decltype(c)>;
        return C::kType;
    }, data);
}

} // namespace morgana::domain::event

namespace morgana::domain::schema {

namespace {

template <typename Cmd>
Json serializeCommand(const Cmd& value) {
    Json obj = Json::object();
    obj[event::EventCommand::kDiscriminator] = Cmd::kType;
    detail::forEachField(Cmd::schemaFields(), [&](const auto& f) {
        obj[f.name] = toJson(value.*(f.ptr));
    });
    return obj;
}

template <typename Cmd>
bool tryDeserializeCommand(std::string_view type, const Json& j, event::EventCommand& out) {
    if (type != Cmd::kType) return false;
    Cmd c{};
    detail::forEachField(Cmd::schemaFields(), [&](const auto& f) {
        auto it = j.find(f.name);
        if (it != j.end()) {
            using FieldType = std::decay_t<decltype(c.*(f.ptr))>;
            c.*(f.ptr) = fromJson<FieldType>(*it);
        }
    });
    out.data = std::move(c);
    return true;
}

template <typename Cmd>
void appendCommandSchema(Json& oneOf, Json& defs) {
    Json def = Json::object();
    def["type"] = "object";
    Json props = Json::object();
    props[event::EventCommand::kDiscriminator] = Json{{"const", Cmd::kType}};
    detail::forEachField(Cmd::schemaFields(), [&](const auto& f) {
        using FieldType = std::decay_t<decltype(std::declval<Cmd>().*(f.ptr))>;
        Json prop;
        emitSchemaType(static_cast<const FieldType*>(nullptr), prop, defs);
        props[f.name] = std::move(prop);
    });
    def["properties"] = std::move(props);
    def["required"] = Json::array({event::EventCommand::kDiscriminator});
    def["additionalProperties"] = false;
    oneOf.push_back(std::move(def));
}

template <typename Variant, size_t... Is>
event::EventCommand deserializeVariant(std::string_view type, const Json& j, std::index_sequence<Is...>) {
    event::EventCommand out;
    const bool matched = (tryDeserializeCommand<std::variant_alternative_t<Is, Variant>>(type, j, out) || ...);
    if (!matched) {
        throw std::runtime_error("Unknown EventCommand _type: " + std::string(type));
    }
    return out;
}

template <typename Variant, size_t... Is>
void emitVariantSchemas(Json& oneOf, Json& defs, std::index_sequence<Is...>) {
    (appendCommandSchema<std::variant_alternative_t<Is, Variant>>(oneOf, defs), ...);
}

} // namespace

Json CustomJsonTraits<event::EventCommand>::toJson(const event::EventCommand& value) {
    return std::visit([](const auto& c) { return serializeCommand(c); }, value.data);
}

event::EventCommand CustomJsonTraits<event::EventCommand>::fromJson(const Json& j) {
    if (!j.is_object()) throw std::runtime_error("Expected object for EventCommand");
    auto it = j.find(event::EventCommand::kDiscriminator);
    if (it == j.end() || !it->is_string()) it = j.find("pkt");
    if (it == j.end() || !it->is_string()) it = j.find("type");
    if (it == j.end() || !it->is_string()) {
        throw std::runtime_error("Missing or non-string EventCommand _type discriminator");
    }
    using V = event::EventCommandVariant;
    return deserializeVariant<V>(it->get<std::string>(), j, std::make_index_sequence<std::variant_size_v<V>>{});
}

void CustomJsonTraits<event::EventCommand>::emitSchema(Json& out, Json& defs) {
    const std::string name = event::EventCommand::schemaDefName();
    if (!defs.contains(name)) {
        // Insert placeholder first so recursive commands (dialogue/if/loop) terminate cleanly.
        defs[name] = Json::object();
        Json oneOf = Json::array();
        using V = event::EventCommandVariant;
        emitVariantSchemas<V>(oneOf, defs, std::make_index_sequence<std::variant_size_v<V>>{});
        defs[name] = Json{{"oneOf", std::move(oneOf)}};
    }
    out = Json{{"$ref", std::string("#/$defs/") + name}};
}

} // namespace morgana::domain::schema
