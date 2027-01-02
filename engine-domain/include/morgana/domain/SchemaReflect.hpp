#pragma once

#include <charconv>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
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

// Insertion-ordered string-keyed map (mirrors Kotlin LinkedHashMap with zero hash randomization).
template <typename V>
struct OrderedStringMap {
    std::vector<std::pair<std::string, V>> entries;

    bool empty() const noexcept { return entries.empty(); }
    size_t size() const noexcept { return entries.size(); }

    const V* find(std::string_view key) const noexcept {
        for (const auto& [k, v] : entries) {
            if (k == key) return &v;
        }
        return nullptr;
    }

    V* find(std::string_view key) noexcept {
        for (auto& [k, v] : entries) {
            if (k == key) return &v;
        }
        return nullptr;
    }

    bool contains(std::string_view key) const noexcept { return find(key) != nullptr; }

    void set(std::string key, V value) {
        if (V* existing = find(key)) {
            *existing = std::move(value);
            return;
        }
        entries.emplace_back(std::move(key), std::move(value));
    }

    bool erase(std::string_view key) {
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (it->first == key) {
                entries.erase(it);
                return true;
            }
        }
        return false;
    }

    bool operator==(const OrderedStringMap&) const = default;
};

template <typename T, typename = void>
struct HasSchemaFields : std::false_type {};

template <typename T>
struct HasSchemaFields<T, std::void_t<decltype(T::schemaFields())>> : std::true_type {};

template <typename T, typename = void>
struct HasPostFromJson : std::false_type {};

template <typename T>
struct HasPostFromJson<T, std::void_t<decltype(std::declval<T&>().postFromJson(std::declval<const Json&>()))>> : std::true_type {};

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
struct IsOrderedSet : std::false_type {};

template <typename U, typename Cmp, typename Alloc>
struct IsOrderedSet<std::set<U, Cmp, Alloc>> : std::true_type {
    using ValueType = U;
};

template <typename T, typename = void>
struct IsOrderedMap : std::false_type {};

template <typename K, typename V, typename Cmp, typename Alloc>
struct IsOrderedMap<std::map<K, V, Cmp, Alloc>> : std::true_type {
    using KeyType = K;
    using ValueType = V;
};

template <typename T, typename = void>
struct IsOrderedStringMap : std::false_type {};

template <typename V>
struct IsOrderedStringMap<OrderedStringMap<V>> : std::true_type {
    using ValueType = V;
};

template <typename E>
struct EnumTraits;

template <typename E, typename = void>
struct HasEnumTraits : std::false_type {};

template <typename E>
struct HasEnumTraits<E, std::void_t<decltype(EnumTraits<E>::entries())>> : std::true_type {};

template <typename T>
struct StringValueTraits;

template <typename T, typename = void>
struct HasStringValueTraits : std::false_type {};

template <typename T>
struct HasStringValueTraits<T, std::void_t<decltype(StringValueTraits<T>::toString(std::declval<const T&>())),
                                           decltype(StringValueTraits<T>::fromString(std::declval<std::string_view>()))>>
    : std::true_type {};

template <typename T>
struct CustomJsonTraits;

template <typename T, typename = void>
struct HasCustomJsonTraits : std::false_type {};

template <typename T>
struct HasCustomJsonTraits<T, std::void_t<decltype(CustomJsonTraits<T>::toJson(std::declval<const T&>())),
                                          decltype(CustomJsonTraits<T>::fromJson(std::declval<const Json&>())),
                                          decltype(CustomJsonTraits<T>::emitSchema(std::declval<Json&>(), std::declval<Json&>()))>>
    : std::true_type {};

template <typename T>
Json toJson(const T& value);

template <typename T>
T fromJson(const Json& j);

template <typename T>
void emitSchemaType(const T* /*tag*/, Json& out, Json& defs);

namespace detail {

template <typename K>
std::string mapKeyToString(const K& key) {
    using D = std::decay_t<K>;
    if constexpr (std::is_same_v<D, std::string>) {
        return key;
    } else if constexpr (std::is_integral_v<D>) {
        return std::to_string(key);
    } else if constexpr (HasStringValueTraits<D>::value) {
        return StringValueTraits<D>::toString(key);
    } else if constexpr (HasEnumTraits<D>::value) {
        for (const auto& e : EnumTraits<D>::entries()) {
            if (e.value == key) return std::string(e.name);
        }
        throw std::runtime_error("Unknown enum map key in schema::toJson");
    } else {
        static_assert(!sizeof(D), "Unsupported map key type in schema::toJson");
    }
}

template <typename K>
K mapKeyFromString(const std::string& raw) {
    using D = std::decay_t<K>;
    if constexpr (std::is_same_v<D, std::string>) {
        return raw;
    } else if constexpr (std::is_integral_v<D>) {
        D val = 0;
        const char* begin = raw.data();
        const char* end = begin + raw.size();
        const auto [ptr, ec] = std::from_chars(begin, end, val);
        if (ec != std::errc{} || ptr != end) {
            throw std::runtime_error("Expected integer map key, got: " + raw);
        }
        return val;
    } else if constexpr (HasStringValueTraits<D>::value) {
        return StringValueTraits<D>::fromString(raw);
    } else if constexpr (HasEnumTraits<D>::value) {
        for (const auto& e : EnumTraits<D>::entries()) {
            if (raw == e.name) return e.value;
        }
        throw std::runtime_error("Unknown enum map key literal: " + raw);
    } else {
        static_assert(!sizeof(D), "Unsupported map key type in schema::fromJson");
    }
}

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
    if constexpr (HasCustomJsonTraits<D>::value) {
        return CustomJsonTraits<D>::toJson(value);
    } else if constexpr (std::is_same_v<D, bool>) {
        return Json(value);
    } else if constexpr (std::is_integral_v<D>) {
        return Json(value);
    } else if constexpr (std::is_floating_point_v<D>) {
        return Json(value);
    } else if constexpr (std::is_same_v<D, std::string>) {
        return Json(value);
    } else if constexpr (HasStringValueTraits<D>::value) {
        return Json(StringValueTraits<D>::toString(value));
    } else if constexpr (IsOptional<D>::value) {
        if (!value.has_value()) return Json(nullptr);
        return toJson(*value);
    } else if constexpr (IsVector<D>::value) {
        Json arr = Json::array();
        for (const auto& item : value) arr.push_back(toJson(item));
        return arr;
    } else if constexpr (IsOrderedSet<D>::value) {
        Json arr = Json::array();
        for (const auto& item : value) arr.push_back(toJson(item));
        return arr;
    } else if constexpr (IsOrderedMap<D>::value) {
        Json obj = Json::object();
        for (const auto& [k, v] : value) obj[detail::mapKeyToString(k)] = toJson(v);
        return obj;
    } else if constexpr (IsOrderedStringMap<D>::value) {
        Json obj = Json::object();
        for (const auto& [k, v] : value.entries) obj[k] = toJson(v);
        return obj;
    } else if constexpr (HasEnumTraits<D>::value) {
        for (const auto& e : EnumTraits<D>::entries()) {
            if (e.value == value) return Json(e.name);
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
    if constexpr (HasCustomJsonTraits<D>::value) {
        return CustomJsonTraits<D>::fromJson(j);
    } else if constexpr (std::is_same_v<D, bool>) {
        if (!j.is_boolean()) throw std::runtime_error("Expected boolean");
        return j.get<bool>();
    } else if constexpr (std::is_integral_v<D>) {
        if (!j.is_number_integer()) throw std::runtime_error("Expected integer");
        return j.get<D>();
    } else if constexpr (std::is_floating_point_v<D>) {
        if (!j.is_number()) throw std::runtime_error("Expected number");
        return j.get<D>();
    } else if constexpr (std::is_same_v<D, std::string>) {
        if (!j.is_string()) throw std::runtime_error("Expected string");
        return j.get<std::string>();
    } else if constexpr (HasStringValueTraits<D>::value) {
        if (!j.is_string()) throw std::runtime_error("Expected string value");
        return StringValueTraits<D>::fromString(j.get<std::string>());
    } else if constexpr (IsOptional<D>::value) {
        if (j.is_null()) return std::nullopt;
        return fromJson<typename IsOptional<D>::ValueType>(j);
    } else if constexpr (IsVector<D>::value) {
        if (!j.is_array()) throw std::runtime_error("Expected array");
        D out;
        out.reserve(j.size());
        for (const auto& item : j) out.push_back(fromJson<typename IsVector<D>::ValueType>(item));
        return out;
    } else if constexpr (IsOrderedSet<D>::value) {
        if (!j.is_array()) throw std::runtime_error("Expected array");
        D out;
        for (const auto& item : j) out.insert(fromJson<typename IsOrderedSet<D>::ValueType>(item));
        return out;
    } else if constexpr (IsOrderedMap<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        D out;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out.emplace(detail::mapKeyFromString<typename IsOrderedMap<D>::KeyType>(it.key()),
                        fromJson<typename IsOrderedMap<D>::ValueType>(it.value()));
        }
        return out;
    } else if constexpr (IsOrderedStringMap<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        D out;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out.set(it.key(), fromJson<typename IsOrderedStringMap<D>::ValueType>(it.value()));
        }
        return out;
    } else if constexpr (HasEnumTraits<D>::value) {
        if (!j.is_string()) throw std::runtime_error("Expected enum string");
        const std::string s = j.get<std::string>();
        for (const auto& e : EnumTraits<D>::entries()) {
            if (s == e.name) return e.value;
        }
        throw std::runtime_error("Unknown enum literal: " + s);
    } else if constexpr (HasSchemaFields<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        D out{};
        detail::forEachField(D::schemaFields(), [&](const auto& f) {
            auto it = j.find(f.name);
            if (it != j.end()) {
                using FieldType = std::decay_t<decltype(out.*(f.ptr))>;
                out.*(f.ptr) = fromJson<FieldType>(*it);
            }
        });
        if constexpr (HasPostFromJson<D>::value) {
            out.postFromJson(j);
        }
        return out;
    } else {
        static_assert(!sizeof(D), "Unsupported type in schema::fromJson");
    }
}

template <typename T>
void emitSchemaType(const T* /*tag*/, Json& out, Json& defs) {
    using D = std::decay_t<T>;
    if constexpr (HasCustomJsonTraits<D>::value) {
        CustomJsonTraits<D>::emitSchema(out, defs);
    } else if constexpr (std::is_same_v<D, bool>) {
        out = Json{{"type", "boolean"}};
    } else if constexpr (std::is_integral_v<D>) {
        out = Json{{"type", "integer"}};
    } else if constexpr (std::is_floating_point_v<D>) {
        out = Json{{"type", "number"}};
    } else if constexpr (std::is_same_v<D, std::string> || HasStringValueTraits<D>::value) {
        out = Json{{"type", "string"}};
    } else if constexpr (IsOptional<D>::value) {
        Json inner;
        emitSchemaType(static_cast<const typename IsOptional<D>::ValueType*>(nullptr), inner, defs);
        out = Json{{"anyOf", Json::array({std::move(inner), Json{{"type", "null"}}})}};
    } else if constexpr (IsVector<D>::value) {
        Json items;
        emitSchemaType(static_cast<const typename IsVector<D>::ValueType*>(nullptr), items, defs);
        out = Json{{"type", "array"}, {"items", std::move(items)}};
    } else if constexpr (IsOrderedSet<D>::value) {
        Json items;
        emitSchemaType(static_cast<const typename IsOrderedSet<D>::ValueType*>(nullptr), items, defs);
        out = Json{{"type", "array"}, {"items", std::move(items)}};
    } else if constexpr (IsOrderedMap<D>::value) {
        Json addl;
        emitSchemaType(static_cast<const typename IsOrderedMap<D>::ValueType*>(nullptr), addl, defs);
        out = Json{{"type", "object"}, {"additionalProperties", std::move(addl)}};
    } else if constexpr (IsOrderedStringMap<D>::value) {
        Json addl;
        emitSchemaType(static_cast<const typename IsOrderedStringMap<D>::ValueType*>(nullptr), addl, defs);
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

template <typename T>
Json toJsonOmitDefaults(const T& value) {
    using D = std::decay_t<T>;
    if constexpr (HasCustomJsonTraits<D>::value) {
        return CustomJsonTraits<D>::toJson(value);
    } else if constexpr (std::is_same_v<D, bool> || std::is_integral_v<D> ||
                         std::is_floating_point_v<D> || std::is_same_v<D, std::string>) {
        return Json(value);
    } else if constexpr (HasStringValueTraits<D>::value) {
        return Json(StringValueTraits<D>::toString(value));
    } else if constexpr (IsOptional<D>::value) {
        if (!value.has_value()) return Json(nullptr);
        return toJsonOmitDefaults(*value);
    } else if constexpr (IsVector<D>::value || IsOrderedSet<D>::value) {
        Json arr = Json::array();
        for (const auto& item : value) arr.push_back(toJsonOmitDefaults(item));
        return arr;
    } else if constexpr (IsOrderedMap<D>::value) {
        Json obj = Json::object();
        for (const auto& [k, v] : value) obj[detail::mapKeyToString(k)] = toJsonOmitDefaults(v);
        return obj;
    } else if constexpr (IsOrderedStringMap<D>::value) {
        Json obj = Json::object();
        for (const auto& [k, v] : value.entries) obj[k] = toJsonOmitDefaults(v);
        return obj;
    } else if constexpr (HasEnumTraits<D>::value) {
        return toJson(value);
    } else if constexpr (HasSchemaFields<D>::value) {
        const D defaults{};
        Json obj = Json::object();
        detail::forEachField(D::schemaFields(), [&](const auto& f) {
            const auto& cur = value.*(f.ptr);
            const auto& def = defaults.*(f.ptr);
            if (!(cur == def)) {
                obj[f.name] = toJsonOmitDefaults(cur);
            }
        });
        return obj;
    } else {
        static_assert(!sizeof(D), "Unsupported type in schema::toJsonOmitDefaults");
    }
}

template <typename T>
T fromJsonStrict(const Json& j) {
    using D = std::decay_t<T>;
    if constexpr (HasCustomJsonTraits<D>::value) {
        return CustomJsonTraits<D>::fromJson(j);
    } else if constexpr (std::is_same_v<D, bool> || std::is_integral_v<D> ||
                         std::is_floating_point_v<D> || std::is_same_v<D, std::string> ||
                         HasStringValueTraits<D>::value || HasEnumTraits<D>::value) {
        return fromJson<D>(j);
    } else if constexpr (IsOptional<D>::value) {
        if (j.is_null()) return std::nullopt;
        return fromJsonStrict<typename IsOptional<D>::ValueType>(j);
    } else if constexpr (IsVector<D>::value) {
        if (!j.is_array()) throw std::runtime_error("Expected array");
        D out;
        out.reserve(j.size());
        for (const auto& item : j) out.push_back(fromJsonStrict<typename IsVector<D>::ValueType>(item));
        return out;
    } else if constexpr (IsOrderedSet<D>::value) {
        if (!j.is_array()) throw std::runtime_error("Expected array");
        D out;
        for (const auto& item : j) out.insert(fromJsonStrict<typename IsOrderedSet<D>::ValueType>(item));
        return out;
    } else if constexpr (IsOrderedMap<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        D out;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out.emplace(detail::mapKeyFromString<typename IsOrderedMap<D>::KeyType>(it.key()),
                        fromJsonStrict<typename IsOrderedMap<D>::ValueType>(it.value()));
        }
        return out;
    } else if constexpr (IsOrderedStringMap<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        D out;
        for (auto it = j.begin(); it != j.end(); ++it) {
            out.set(it.key(), fromJsonStrict<typename IsOrderedStringMap<D>::ValueType>(it.value()));
        }
        return out;
    } else if constexpr (HasSchemaFields<D>::value) {
        if (!j.is_object()) throw std::runtime_error("Expected object");
        for (auto it = j.begin(); it != j.end(); ++it) {
            bool known = false;
            detail::forEachField(D::schemaFields(), [&](const auto& f) {
                if (it.key() == f.name) known = true;
            });
            if (!known) {
                throw std::runtime_error("Encountered an unknown key '" + it.key() + "'");
            }
        }
        D out{};
        detail::forEachField(D::schemaFields(), [&](const auto& f) {
            auto it = j.find(f.name);
            if (it != j.end()) {
                using FieldType = std::decay_t<decltype(out.*(f.ptr))>;
                out.*(f.ptr) = fromJsonStrict<FieldType>(*it);
            }
        });
        if constexpr (HasPostFromJson<D>::value) {
            out.postFromJson(j);
        }
        return out;
    } else {
        static_assert(!sizeof(D), "Unsupported type in schema::fromJsonStrict");
    }
}

} // namespace morgana::domain::schema
