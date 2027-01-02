#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PackedMap.hpp"

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace morgana::protocol;
    const size_t expected = size > 0 ? (data[0] % 8) : 0;
    try { (void)realms::AssetBundle::decode(data, size, expected); } catch (...) {}
    try {
        const std::string_view sv(reinterpret_cast<const char*>(data), size);
        const auto j = nlohmann::json::parse(sv.begin(), sv.end());
        (void)PackedMap::unpack(j);
    } catch (...) {}
    try {
        const auto j = JsonCbor::decode(data, size);
        (void)PackedMap::unpack(j);
    } catch (...) {}
    return 0;
}
