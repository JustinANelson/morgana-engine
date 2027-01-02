#include "morgana/server/HttpCodec.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace morgana::server::http;
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    (void)parseHttpRequest(input, 64 * 1024);
    (void)parseQueryParams(input);
    (void)urlDecodeComponent(input, true);
    (void)urlDecodeComponent(input, false);
    (void)stripQueryAndFragment(input);
    return 0;
}
