#pragma once

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace morgana::domain::schema {

using Json = nlohmann::json;

template <typename Struct, typename Member>
struct FieldDesc {
    const char* name;
    Member Struct::* ptr;
    bool optional = false;
};

template <typename Struct, typename Member>
constexpr FieldDesc<Struct, Member> field(const char* name, Member Struct::* ptr) noexcept {
    return FieldDesc<Struct, Member>{name, ptr, false};
}

template <typename T, typename = void>
struct HasSchemaFields : std::false_type {};

template <typename T>
struct HasSchemaFields<T, std::void_t<decltype(T::schemaFields())>> : std::true_type {};

template <typename T, typename = void>
struct IsOptional : std::false_type {};

template <typename U>
struct IsOptional<std::optional<U>> : std::true_type {
    using ValueType = U;
};

template <typename T, typename = void>
struct IsVector : std::false_type {};

template <typename U, typename Alloc>
struct IsVector<std::vector<U, Alloc>> : std::true_type {
    using ValueType = U;
};

template <typename T, typename = void>
struct IsOrderedMap : std::false_type {};

template <typename K, typename V, typename Cmp, typename Alloc>
struct IsOrderedMap<std::map<K, V, Cmp, Alloc>> : std::true_type {
    using KeyType = K;
    using ValueType = V;
};

// Enum traits: specialize EnumTraits<E> with defName() and entries() returning array of {name, value}.
template <typename E, typename = void>
struct HasEnumTraits : std::false_type {};

template <typename E>
struct EnumTraits;

template <typename E>
struct HasEnumTraits<E, std::void_t<decltype(EnumTraits<E>::entries())>> : std::true_type {};

// Value encoding/decoding driven by a single descriptor list.
template <typename T>
Json toJson(const T& value);

template <typename T>
T fromJson(const Json& j);

template <typename T>
void emitSchemaType(const T* /*tag*/, Json& out, Json& defs);

namespace detail {

template <typename Tuple, typename Fn, size_t... Is>
void forEachTuple(const Tuple& tup, Fn&& fn, std::index_sequence<Is...>) {
    (fn(std::get<Is>(tup)), ...);
}

template <typename Tuple, typename Fn>
void forEachField(const Tuple& tup, Fn&& fn) {
    forEachTuple(tup, std::forward<Fn>(fn), std::make_index_sequence<std::tuple_size_v<Tuple>>{});
}

template <typename T>
Json schemaRefFor(Json& defs) {
    static_assert(HasSchemaFields<T>::value || HasEnumTraits<T>::value, "Missing schema metadata");
    std::string name;
    if constexpr (HasSchemaFields<T>::value) {
        name = T::schemaDefName();
    } else {
        name = EnumTraits<T>::defName();
    }
    if (!defs.contains(name)) {
        // Reserve key first to break potential recursive self-references.
        defs[name] = Json::object();
        Json def = Json::object();
        if constexpr (HasSchemaFields<T>::value) {
            def["type"] = "object";
            def["properties"] = Json::object();
            forEachField(T::schemaFields(), [&](const auto& f) {
                using FieldType = std::decay_t<decltype(std::declval<T>().*(f.ptr))>;
                Json prop;
                emitSchemaType(static_cast<const FieldType*>(nullptr), prop, defs);
                def["properties"][f.name] = std::move(prop);
            });
            def["additionalProperties"] = false;
        } else if constexpr (HasEnumTraits<T>::value) {
            def["type"] = "string";
            Json vals = Json::array();
            for (const auto& e : EnumTraits<T>::entries()) {
                vals.push_back(e.name);
            }
            def["enum"] = std::move(vals);
        }
        defs[name] = std::move(def);
    }
    return Json{{"$ref", std::string("#/$defs/") + name}};
}

} // namespace detail

template <typename T>
Json toJson(const T& value) {
    using D = std::decay_t<T>;
    if constexpr (std::is_same_v<D, bool>) {
        return Json(value);
    } else if constexpr (std::is_integral_v<D>) {
        return Json(value);
    } else if constexpr (std::is_floating_point_v<D>) {
        return Json(value);
    } else if constexpr (std::is_same_v<D, std::string>) {
        return Json(value);
    } else if constexpr (IsOptional<D>::value) {
        if (!value.has_value()) {
            return Json(nullptr);
        }
        return toJson(*value);
    } else if constexpr (IsVector<D>::value) {
        Json arr = Json::array();
        for (const auto& item : value) {
            arr.push_back(toJson(item));
        }
        return arr;
    } else if constexpr (IsOrderedMap<D>::value) {
        static_assert(std::is_same_v<typename IsOrderedMap<D>::KeyType, std::string>, "Only string map keys supported");
        Json obj = Json::object();
        for (const auto& [k, v] : value) {
            obj[k] = toJson(v);
        }
        return obj;
    } else if constexpr (HasEnumTraits<D>::value) {
        for (const auto& e : EnumTraits<D>::entries()) {
            if (e.value == value) {
                return Json(e.name);
            }
        }
        throw std::runtime_error("Unknown enum value in schema::toJson");
    } else if constexpr (HasSchemaFields<D>::value) {
        Json obj = Json::object();
        detail::forEachField(D::schemaFields(), [&](const auto& f) {
            obj[f.name] = toJson(value.*(f.ptr));
        });
        return obj;
    } else {
        static_assert(!sizeof(D), "Unsupported type in schema::toJson");
    }
}

template <typename T>
T fromJson(const Json& j) {
    using D = std::decay_t<T>;
    if constexpr (std::is_same_v<D, bool>) {
        if (!j.is_boolean()) {
            throw std::runtime_error("Expected boolean");
        }
        return j.get<bool>();
    } else if constexpr (std::is_integral_v<D>) {
        if (!j.is_number_integer()) {
            throw std::runtime_error("Expected integer");
        }
        return j.get<D>();
    } else if constexpr (std::is_floating_point_v<D>) {
        if (!j.is_number()) {
            throw std::runtime_error("Expected number");
        }
        return j.get<D>();
    } else if constexpr (std::is_same_v<D, std::string>) {
        if (!j.is_string()) {
            throw std::runtime_error("Expected string");
        }
        return j.get<std::string>();
    } else if constexpr (IsOptional<D>::value) {
        if (j.is_null()) {
            return std::nullopt;
        }
        return fromJson<typename IsOptional<D>::ValueType>(j);
    } else if constexpr (IsVector<D>::value) {
        if (!j.is_array()) {
            throw std::runtime_error("Expected array");
        }
        D out;
        out.reserve(j.size());
        for (const auto& item : j) {
            out.push_back(fromJson<typename IsVector<D>::ValueType>(item));
        }
        return out;
    } else if constexpr (IsOrderedMap<D>::value) {
        static_assert(std::is_same_v<typename IsOrderedMap<D>::KeyType, std::string>, "Only string map keys supported");
        if (!j.is_object()) {
            throw std::runtime_error("Expected object");
        }
        D out;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out.emplace(it.key(), fromJson<typename IsOrderedMap<D>::ValueType>(it.value()));
        }
        return out;
    } else if constexpr (HasEnumTraits<D>::value) {
        if (!j.is_string()) {
            throw std::runtime_error("Expected enum string");
        }
        const std::string s = j.get<std::string>();
        for (const auto& e : EnumTraits<D>::entries()) {
            if (s == e.name) {
                return e.value;
            }
        }
        throw std::runtime_error("Unknown enum literal: " + s);
    } else if constexpr (HasSchemaFields<D>::value) {
        if (!j.is_object()) {
            throw std::runtime_error("Expected object");
        }
        D out{};
        detail::forEachField(D::schemaFields(), [&](const auto& f) {
            auto it = j.find(f.name);
            if (it != j.end()) {
                using FieldType = std::decay_t<decltype(out.*(f.ptr))>;
                out.*(f.ptr) = fromJson<FieldType>(*it);
            }
        });
        return out;
    } else {
        static_assert(!sizeof(D), "Unsupported type in schema::fromJson");
    }
}

template <typename T>
void emitSchemaType(const T* /*tag*/, Json& out, Json& defs) {
    using D = std::decay_t<T>;
    if constexpr (std::is_same_v<D, bool>) {
        out = Json{{"type", "boolean"}};
    } else if constexpr (std::is_integral_v<D>) {
        out = Json{{"type", "integer"}};
    } else if constexpr (std::is_floating_point_v<D>) {
        out = Json{{"type", "number"}};
    } else if constexpr (std::is_same_v<D, std::string>) {
        out = Json{{"type", "string"}};
    } else if constexpr (IsOptional<D>::value) {
        Json inner;
        emitSchemaType(static_cast<const typename IsOptional<D>::ValueType*>(nullptr), inner, defs);
        out = Json{{"anyOf", Json::array({std::move(inner), Json{{"type", "null"}}})}};
    } else if constexpr (IsVector<D>::value) {
        Json items;
        emitSchemaType(static_cast<const typename IsVector<D>::ValueType*>(nullptr), items, defs);
        out = Json{{"type", "array"}, {"items", std::move(items)}};
    } else if constexpr (IsOrderedMap<D>::value) {
        Json addl;
        emitSchemaType(static_cast<const typename IsOrderedMap<D>::ValueType*>(nullptr), addl, defs);
        out = Json{{"type", "object"}, {"additionalProperties", std::move(addl)}};
    } else if constexpr (HasEnumTraits<D>::value || HasSchemaFields<D>::value) {
        out = detail::schemaRefFor<D>(defs);
    } else {
        static_assert(!sizeof(D), "Unsupported type in emitSchemaType");
    }
}

template <typename T>
std::vector<uint8_t> toCbor(const T& value) {
    return Json::to_cbor(toJson(value));
}

template <typename T>
T fromCbor(const std::vector<uint8_t>& bytes) {
    return fromJson<T>(Json::from_cbor(bytes));
}

template <typename T>
Json emitJsonSchema(const std::string& title) {
    Json defs = Json::object();
    Json rootRef = detail::schemaRefFor<T>(defs);
    Json doc = Json::object();
    doc["$schema"] = "https://json-schema.org/draft/2020-12/schema";
    doc["title"] = title;
    doc["$ref"] = rootRef["$ref"];
    doc["$defs"] = std::move(defs);
    return doc;
}

} // namespace morgana::domain::schema
