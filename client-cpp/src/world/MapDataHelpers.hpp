#pragma once

#include "world/MapData.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace morgana::world::detail {

/** Null members mean "not set" on the wire; dropping them lets value() fall back to its default. */
inline nlohmann::json withoutNulls(const nlohmann::json& j) {
    if (j.is_object()) {
        nlohmann::json out = nlohmann::json::object();
        for (const auto& [key, value] : j.items()) {
            if (!value.is_null()) out[key] = withoutNulls(value);
        }
        return out;
    }
    if (j.is_array()) {
        nlohmann::json out = nlohmann::json::array();
        for (const auto& value : j) out.push_back(withoutNulls(value));
        return out;
    }
    return j;
}

inline nlohmann::json readJsonFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) throw std::runtime_error("Failed to open JSON file: " + path);
    nlohmann::json j;
    in >> j;
    return j;
}

inline std::string attributeTypeOf(const nlohmann::json& attr) {
    if (!attr.is_object()) return "none";
    // "pkt" on the wire, "_type" or "type" in files.
    return attr.value("pkt", attr.value("_type", attr.value("type", std::string("none"))));
}

inline nlohmann::json normalizeAttribute(const nlohmann::json& attr, const char* disc) {
    nlohmann::json out = attr.is_object() ? attr : nlohmann::json::object();
    const std::string t = attributeTypeOf(out);
    out.erase("pkt");
    out.erase("_type");
    out.erase("type");
    out[disc] = t;
    return out;
}

inline PhysicsConfig parsePhysicsMetadata(const nlohmann::json& jp) {
    PhysicsConfig cfg;
    if (!jp.is_object()) return cfg;
    const std::string m = jp.value("mode", std::string("TOP_DOWN"));
    if (m == "SIDE_VIEW" || m == "BELT_Z") cfg.mode = m;
    cfg.gravityPxPerSec2 = jp.value("gravityPxPerSec2", cfg.gravityPxPerSec2);
    cfg.jumpVelocityPxPerSec = jp.value("jumpVelocityPxPerSec", cfg.jumpVelocityPxPerSec);
    cfg.maxRunSpeedPxPerSec = jp.value("maxRunSpeedPxPerSec", cfg.maxRunSpeedPxPerSec);
    return cfg;
}

inline LightingProfile parseLightingProfile(const nlohmann::json& jl) {
    LightingProfile lp;
    if (!jl.is_object()) return lp;
    lp.dynamicShadows = jl.value("dynamicShadows", false);
    lp.shadowSoftness = std::clamp(jl.value("shadowSoftness", 0.35f), 0.0f, 1.0f);
    lp.bloomIntensity = std::clamp(jl.value("bloomIntensity", 0.0f), 0.0f, 1.0f);
    lp.waterReflections = jl.value("waterReflections", false);
    lp.gpuPreferred = jl.value("gpuPreferred", false);
    return lp;
}

} // namespace morgana::world::detail
