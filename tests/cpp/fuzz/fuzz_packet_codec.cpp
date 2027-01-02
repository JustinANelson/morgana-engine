#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PacketCodec.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace morgana::protocol;
    const std::string_view sv(reinterpret_cast<const char*>(data), size);
    try { (void)PacketCodec::decodeClientJson(sv); } catch (...) {}
    try { (void)PacketCodec::decodeServerJson(sv); } catch (...) {}
    try { (void)PacketCodec::decodeServerCborFrame(data, size); } catch (...) {}
    try { (void)JsonCbor::transcode(sv); } catch (...) {}
    try { (void)JsonCbor::decode(data, size); } catch (...) {}
    return 0;
}
