#pragma once

#include "morgana/protocol/ClientPackets.hpp"

#include <cstddef>
#include <deque>
#include <optional>

namespace morgana::server {

// Exact port of server-app/.../MoveInputQueue.kt.
class MoveInputQueue {
public:
    static constexpr size_t kDefaultCapacity = 6;

    explicit MoveInputQueue(size_t capacity = kDefaultCapacity) : capacity_(capacity) {}

    int lastHandledSeq() const noexcept { return lastHandledSeq_; }
    size_t size() const noexcept { return waiting_.size(); }

    std::optional<protocol::client_pkt::MoveInput> offer(
        const protocol::client_pkt::MoveInput& step,
        bool allowedNow
    );
    std::optional<protocol::client_pkt::MoveInput> pollReady(bool allowedNow);
    const protocol::client_pkt::MoveInput* peek() const noexcept;
    void markHandled(const protocol::client_pkt::MoveInput& step) noexcept;
    void clear() noexcept;

private:
    size_t capacity_;
    std::deque<protocol::client_pkt::MoveInput> waiting_;
    int lastHandledSeq_ = 0;
};

} // namespace morgana::server
