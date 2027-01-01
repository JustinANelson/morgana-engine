#include "morgana/domain/replay/ReplayModels.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace morgana::domain::replay {

const char* SimInput::typeName() const noexcept {
    return std::visit([](const auto& inp) noexcept -> const char* {
        return std::decay_t<decltype(inp)>::kType;
    }, data);
}

} // namespace morgana::domain::replay

namespace morgana::domain::schema {

namespace {

std::string_view shortInputTypeName(std::string_view fqcn) noexcept {
    const size_t dot = fqcn.rfind('.');
    return dot == std::string_view::npos ? fqcn : fqcn.substr(dot + 1);
}

template <typename Inp>
Json serializeInput(const Inp& value) {
    Json obj = Json::object();
    obj[replay::SimInput::kDiscriminator] = Inp::kType;
    detail::forEachField(Inp::schemaFields(), [&](const auto& f) {
        obj[f.name] = toJson(value.*(f.ptr));
    });
    return obj;
}

template <typename Inp>
bool tryDeserializeInput(std::string_view type, const Json& j, replay::SimInput& out) {
    if (type != Inp::kType && type != shortInputTypeName(Inp::kType)) return false;
    Inp val{};
    detail::forEachField(Inp::schemaFields(), [&](const auto& f) {
        auto it = j.find(f.name);
        if (it != j.end()) {
            using FieldT = std::decay_t<decltype(val.*(f.ptr))>;
            val.*(f.ptr) = fromJson<FieldT>(*it);
        }
    });
    out.data = std::move(val);
    return true;
}

template <typename... Ts>
bool dispatchInputDeserialize(std::string_view type, const Json& j, replay::SimInput& out,
                              std::variant<Ts...>*) {
    return (tryDeserializeInput<Ts>(type, j, out) || ...);
}

template <typename Inp>
void emitInputVariantSchema(Json& oneOf, Json& defs) {
    Json obj = Json::object();
    obj["type"] = "object";
    Json props = Json::object();
    props[replay::SimInput::kDiscriminator] = Json{{"const", Inp::kType}};
    detail::forEachField(Inp::schemaFields(), [&](const auto& f) {
        using FieldT = std::decay_t<decltype(std::declval<const Inp>().*(f.ptr))>;
        Json fieldSchema;
        emitSchemaType(static_cast<const FieldT*>(nullptr), fieldSchema, defs);
        props[f.name] = std::move(fieldSchema);
    });
    obj["properties"] = std::move(props);
    obj["required"] = Json::array({replay::SimInput::kDiscriminator});
    oneOf.push_back(std::move(obj));
}

template <typename... Ts>
void emitAllInputSchemas(Json& oneOf, Json& defs, std::variant<Ts...>*) {
    (emitInputVariantSchema<Ts>(oneOf, defs), ...);
}

} // namespace

Json CustomJsonTraits<replay::SimInput>::toJson(const replay::SimInput& value) {
    return std::visit([](const auto& inp) { return serializeInput(inp); }, value.data);
}

replay::SimInput CustomJsonTraits<replay::SimInput>::fromJson(const Json& j) {
    if (!j.is_object()) {
        throw std::invalid_argument("SimInput must be a JSON object");
    }
    std::string type;
    if (auto it = j.find(replay::SimInput::kDiscriminator); it != j.end() && it->is_string()) {
        type = it->get<std::string>();
    } else if (auto it2 = j.find("_type"); it2 != j.end() && it2->is_string()) {
        type = it2->get<std::string>();
    } else {
        throw std::invalid_argument("SimInput missing 'type' discriminator");
    }
    replay::SimInput out;
    if (!dispatchInputDeserialize(type, j, out, static_cast<replay::SimInputVariant*>(nullptr))) {
        throw std::invalid_argument("Unknown SimInput type: " + type);
    }
    return out;
}

void CustomJsonTraits<replay::SimInput>::emitSchema(Json& out, Json& defs) {
    const std::string name = replay::SimInput::schemaDefName();
    if (!defs.contains(name)) {
        defs[name] = Json::object();
        Json oneOf = Json::array();
        emitAllInputSchemas(oneOf, defs, static_cast<replay::SimInputVariant*>(nullptr));
        defs[name] = Json{{"oneOf", std::move(oneOf)}};
    }
    out = Json{{"$ref", "#/$defs/" + name}};
}

} // namespace morgana::domain::schema
