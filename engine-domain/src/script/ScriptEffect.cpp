#include "morgana/domain/script/ScriptEffect.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace morgana::domain::script {

const char* ScriptEffect::typeName() const noexcept {
    return std::visit([](const auto& e) noexcept -> const char* {
        return std::decay_t<decltype(e)>::kType;
    }, data);
}

} // namespace morgana::domain::script

namespace morgana::domain::schema {

namespace {

std::string_view shortTypeName(std::string_view fqcn) noexcept {
    const size_t dot = fqcn.rfind('.');
    return dot == std::string_view::npos ? fqcn : fqcn.substr(dot + 1);
}

template <typename E>
Json serializeEffect(const E& value) {
    Json obj = Json::object();
    obj[script::ScriptEffect::kDiscriminator] = E::kType;
    detail::forEachField(E::schemaFields(), [&](const auto& f) {
        obj[f.name] = toJson(value.*(f.ptr));
    });
    return obj;
}

template <typename E>
bool tryDeserializeEffect(std::string_view type, const Json& j, script::ScriptEffect& out) {
    if (type != E::kType && type != shortTypeName(E::kType)) return false;
    E val{};
    detail::forEachField(E::schemaFields(), [&](const auto& f) {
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
bool dispatchDeserialize(std::string_view type, const Json& j, script::ScriptEffect& out,
                         std::variant<Ts...>*) {
    return (tryDeserializeEffect<Ts>(type, j, out) || ...);
}

template <typename E>
void emitEffectVariantSchema(Json& oneOf, Json& defs) {
    Json obj = Json::object();
    obj["type"] = "object";
    Json props = Json::object();
    props[script::ScriptEffect::kDiscriminator] = Json{{"const", E::kType}};
    detail::forEachField(E::schemaFields(), [&](const auto& f) {
        using FieldT = std::decay_t<decltype(std::declval<const E>().*(f.ptr))>;
        Json fieldSchema;
        emitSchemaType(static_cast<const FieldT*>(nullptr), fieldSchema, defs);
        props[f.name] = std::move(fieldSchema);
    });
    obj["properties"] = std::move(props);
    obj["required"] = Json::array({script::ScriptEffect::kDiscriminator});
    oneOf.push_back(std::move(obj));
}

template <typename... Ts>
void emitAllEffectSchemas(Json& oneOf, Json& defs, std::variant<Ts...>*) {
    (emitEffectVariantSchema<Ts>(oneOf, defs), ...);
}

} // namespace

Json CustomJsonTraits<script::ScriptEffect>::toJson(const script::ScriptEffect& value) {
    return std::visit([](const auto& e) { return serializeEffect(e); }, value.data);
}

script::ScriptEffect CustomJsonTraits<script::ScriptEffect>::fromJson(const Json& j) {
    if (!j.is_object()) {
        throw std::invalid_argument("ScriptEffect must be a JSON object");
    }
    std::string type;
    if (auto it = j.find(script::ScriptEffect::kDiscriminator); it != j.end() && it->is_string()) {
        type = it->get<std::string>();
    } else if (auto it2 = j.find("_type"); it2 != j.end() && it2->is_string()) {
        type = it2->get<std::string>();
    } else {
        throw std::invalid_argument("ScriptEffect missing 'type' discriminator");
    }
    script::ScriptEffect out;
    if (!dispatchDeserialize(type, j, out, static_cast<script::ScriptEffectVariant*>(nullptr))) {
        throw std::invalid_argument("Unknown ScriptEffect type: " + type);
    }
    return out;
}

void CustomJsonTraits<script::ScriptEffect>::emitSchema(Json& out, Json& defs) {
    const std::string name = script::ScriptEffect::schemaDefName();
    if (!defs.contains(name)) {
        defs[name] = Json::object();
        Json oneOf = Json::array();
        emitAllEffectSchemas(oneOf, defs, static_cast<script::ScriptEffectVariant*>(nullptr));
        defs[name] = Json{{"oneOf", std::move(oneOf)}};
    }
    out = Json{{"$ref", "#/$defs/" + name}};
}

} // namespace morgana::domain::schema
