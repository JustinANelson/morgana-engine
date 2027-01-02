#include "morgana/server/WebSocketCodec.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace morgana::server::ws;
    {
        WebSocketFrameParser parser(64 * 1024);
        std::vector<WsFrameEvent> events;
        (void)parser.feed(data, size, events);
    }
    if (size > 1) {
        WebSocketFrameParser parser(64 * 1024);
        std::vector<WsFrameEvent> events;
        const size_t step = 1 + (data[0] % 13);
        size_t off = 1;
        while (off < size) {
            const size_t n = std::min(step, size - off);
            if (!parser.feed(data + off, n, events)) break;
            off += n;
        }
    }
    return 0;
}
