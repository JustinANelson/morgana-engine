#include "morgana/domain/map/TileModels.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace morgana::domain::map {

const char* TileAttribute::typeName() const noexcept {
    return std::visit([](const auto& a) noexcept -> const char* {
        using A = std::decay_t<decltype(a)>;
        return A::kType;
    }, data);
}

namespace {

TileTransform::Matrix tiledMatrix(bool h, bool v, bool d) noexcept {
    TileTransform::Matrix m{1, 0, 0, 1};
    if (d) m = m.then({0, 1, 1, 0});
    if (h) m = m.then({-1, 0, 0, 1});
    if (v) m = m.then({1, 0, 0, -1});
    return m;
}

const std::map<TileTransform::Matrix, TileTransform::Spelling>& spellingTable() {
    static const std::map<TileTransform::Matrix, TileTransform::Spelling> kTable = [] {
        std::map<TileTransform::Matrix, TileTransform::Spelling> out;
        for (bool fx : {false, true}) {
            for (int r : TileTransform::kRotations) {
                out.emplace(TileTransform::matrix(fx, false, r), TileTransform::Spelling{fx, r});
            }
        }
        return out;
    }();
    return kTable;
}

const std::map<TileTransform::Matrix, int64_t>& tiledFlagsTable() {
    static const std::map<TileTransform::Matrix, int64_t> kTable = [] {
        std::map<TileTransform::Matrix, int64_t> out;
        for (int bits = 0; bits < 8; ++bits) {
            const bool h = (bits & 4) != 0;
            const bool v = (bits & 2) != 0;
            const bool d = (bits & 1) != 0;
            const auto m = tiledMatrix(h, v, d);
            if (out.find(m) == out.end()) {
                const int64_t flags = (h ? TileTransform::kTiledFlipH : 0LL) |
                                      (v ? TileTransform::kTiledFlipV : 0LL) |
                                      (d ? TileTransform::kTiledFlipD : 0LL);
                out.emplace(m, flags);
            }
        }
        return out;
    }();
    return kTable;
}

bool isValidRotation(int rotation) noexcept {
    return rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270;
}

} // namespace

TileTransform::Matrix TileTransform::matrix(bool flipX, bool flipY, int rotation) noexcept {
    Matrix m{1, 0, 0, 1};
    if (flipX) m = m.then({-1, 0, 0, 1});
    if (flipY) m = m.then({1, 0, 0, -1});
    const int turns = ((rotation % 360 + 360) % 360) / 90;
    for (int i = 0; i < turns; ++i) m = m.then({0, -1, 1, 0});
    return m;
}

TileTransform::Matrix TileTransform::matrix(const TilePlacement& p) noexcept {
    return matrix(p.flipX, p.flipY, p.rotation);
}

TileTransform::Spelling TileTransform::spellingOf(const Matrix& m) {
    const auto& tbl = spellingTable();
    auto it = tbl.find(m);
    if (it == tbl.end()) throw std::runtime_error("Invalid TileTransform matrix");
    return it->second;
}

TilePlacement TileTransform::normalized(const TilePlacement& p) {
    if (!p.flipY && isValidRotation(p.rotation)) return p;
    const auto s = spellingOf(matrix(p));
    TilePlacement out = p;
    out.flipX = s.flipX;
    out.flipY = false;
    out.rotation = s.rotation;
    return out;
}

bool TileTransform::isIdentity(const TilePlacement& p) noexcept {
    return matrix(p) == Matrix{1, 0, 0, 1};
}

TileTransform::Spelling TileTransform::fromTiledFlags(int64_t gid) {
    return spellingOf(tiledMatrix((gid & kTiledFlipH) != 0, (gid & kTiledFlipV) != 0, (gid & kTiledFlipD) != 0));
}

int64_t TileTransform::tiledFlags(const TilePlacement& p) {
    const auto& tbl = tiledFlagsTable();
    auto it = tbl.find(matrix(p));
    if (it == tbl.end()) throw std::runtime_error("Invalid TileTransform matrix for Tiled flags");
    return it->second;
}

std::vector<std::pair<std::string, std::string>> TileTransform::problems(const TilePlacement& p) {
    if (isValidRotation(p.rotation)) return {};
    return {{"rotation", "rotation must be 0, 90, 180 or 270 (got " + std::to_string(p.rotation) + ")"}};
}

bool TileAnimation::isAnimated(const TilePlacement& p) noexcept {
    return p.animationFrames > 1 && p.autotileMode != AutotileMode::ANIMATED_3_FRAME;
}

int TileAnimation::frameAt(const TilePlacement& p, int64_t elapsedMs) noexcept {
    if (!isAnimated(p)) return 0;
    const int64_t speed = std::clamp(p.animationSpeedMs, kMinSpeedMs, kMaxSpeedMs);
    const int64_t frames = std::min(p.animationFrames, kMaxFrames);
    const int64_t step = (elapsedMs >= 0 ? elapsedMs : (elapsedMs - speed + 1)) / speed;
    int64_t frame = step % frames;
    if (frame < 0) frame += frames;
    return static_cast<int>(frame);
}

std::pair<int, int> TileAnimation::sourceAt(const TilePlacement& p, int64_t elapsedMs) noexcept {
    const int frame = frameAt(p, elapsedMs);
    if (frame == 0) return {p.srcTileX, p.srcTileY};
    const int step = std::clamp(p.animationFrameStep, 1, kMaxFrameStep);
    return {p.srcTileX + frame * step, p.srcTileY};
}

int TileAnimation::lastFrameColumn(const TilePlacement& p) noexcept {
    if (!isAnimated(p)) return p.srcTileX;
    return p.srcTileX + (p.animationFrames - 1) * std::max(1, p.animationFrameStep);
}

std::vector<std::pair<std::string, std::string>> TileAnimation::problems(const TilePlacement& p) {
    std::vector<std::pair<std::string, std::string>> out;
    if (p.animationFrames < 1 || p.animationFrames > kMaxFrames) {
        out.emplace_back("animationFrames",
                         "animationFrames must be 1.." + std::to_string(kMaxFrames) + " (got " + std::to_string(p.animationFrames) + ")");
    }
    if (p.animationFrames > 1 && (p.animationSpeedMs < kMinSpeedMs || p.animationSpeedMs > kMaxSpeedMs)) {
        out.emplace_back("animationSpeedMs",
                         "animationSpeedMs must be " + std::to_string(kMinSpeedMs) + ".." + std::to_string(kMaxSpeedMs) +
                             " for an animated tile (got " + std::to_string(p.animationSpeedMs) + ")");
    }
    if (p.animationFrameStep < 1 || p.animationFrameStep > kMaxFrameStep) {
        out.emplace_back("animationFrameStep",
                         "animationFrameStep must be 1.." + std::to_string(kMaxFrameStep) + " (got " + std::to_string(p.animationFrameStep) + ")");
    }
    return out;
}

} // namespace morgana::domain::map

namespace morgana::domain::schema {

namespace {

template <typename Attr>
Json serializeAttr(const Attr& value) {
    Json obj = Json::object();
    obj[map::TileAttribute::kDiscriminator] = Attr::kType;
    detail::forEachField(Attr::schemaFields(), [&](const auto& f) {
        obj[f.name] = toJson(value.*(f.ptr));
    });
    return obj;
}

template <typename Attr>
bool tryDeserializeAttr(std::string_view type, const Json& j, map::TileAttribute& out) {
    if (type != Attr::kType) return false;
    Attr a{};
    detail::forEachField(Attr::schemaFields(), [&](const auto& f) {
        auto it = j.find(f.name);
        if (it != j.end()) {
            using FieldType = std::decay_t<decltype(a.*(f.ptr))>;
            a.*(f.ptr) = fromJson<FieldType>(*it);
        }
    });
    out.data = std::move(a);
    return true;
}

template <typename Attr>
void appendAttrSchema(Json& oneOf, Json& defs) {
    Json def = Json::object();
    def["type"] = "object";
    Json props = Json::object();
    props[map::TileAttribute::kDiscriminator] = Json{{"const", Attr::kType}};
    detail::forEachField(Attr::schemaFields(), [&](const auto& f) {
        using FieldType = std::decay_t<decltype(std::declval<Attr>().*(f.ptr))>;
        Json prop;
        emitSchemaType(static_cast<const FieldType*>(nullptr), prop, defs);
        props[f.name] = std::move(prop);
    });
    def["properties"] = std::move(props);
    def["required"] = Json::array({map::TileAttribute::kDiscriminator});
    def["additionalProperties"] = false;
    oneOf.push_back(std::move(def));
}

template <typename Variant, size_t... Is>
map::TileAttribute deserializeAttrVariant(std::string_view type, const Json& j, std::index_sequence<Is...>) {
    map::TileAttribute out;
    const bool matched = (tryDeserializeAttr<std::variant_alternative_t<Is, Variant>>(type, j, out) || ...);
    if (!matched) throw std::runtime_error("Unknown TileAttribute _type: " + std::string(type));
    return out;
}

template <typename Variant, size_t... Is>
void emitAttrVariantSchemas(Json& oneOf, Json& defs, std::index_sequence<Is...>) {
    (appendAttrSchema<std::variant_alternative_t<Is, Variant>>(oneOf, defs), ...);
}

} // namespace

Json CustomJsonTraits<map::TileAttribute>::toJson(const map::TileAttribute& value) {
    return std::visit([](const auto& a) { return serializeAttr(a); }, value.data);
}

map::TileAttribute CustomJsonTraits<map::TileAttribute>::fromJson(const Json& j) {
    if (!j.is_object()) throw std::runtime_error("Expected object for TileAttribute");
    auto it = j.find(map::TileAttribute::kDiscriminator);
    if (it == j.end() || !it->is_string()) it = j.find("pkt");
    if (it == j.end() || !it->is_string()) it = j.find("type");
    if (it == j.end() || !it->is_string()) {
        throw std::runtime_error("Missing or non-string TileAttribute _type discriminator");
    }
    using V = map::TileAttributeVariant;
    return deserializeAttrVariant<V>(it->get<std::string>(), j, std::make_index_sequence<std::variant_size_v<V>>{});
}

void CustomJsonTraits<map::TileAttribute>::emitSchema(Json& out, Json& defs) {
    const std::string name = map::TileAttribute::schemaDefName();
    if (!defs.contains(name)) {
        defs[name] = Json::object();
        Json oneOf = Json::array();
        using V = map::TileAttributeVariant;
        emitAttrVariantSchemas<V>(oneOf, defs, std::make_index_sequence<std::variant_size_v<V>>{});
        defs[name] = Json{{"oneOf", std::move(oneOf)}};
    }
    out = Json{{"$ref", std::string("#/$defs/") + name}};
}

} // namespace morgana::domain::schema
