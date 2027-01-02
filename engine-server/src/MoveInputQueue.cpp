#include "morgana/server/MoveInputQueue.hpp"

namespace morgana::server {

std::optional<protocol::client_pkt::MoveInput> MoveInputQueue::offer(
    const protocol::client_pkt::MoveInput& step,
    bool allowedNow
) {
    if (waiting_.empty() && allowedNow) return step;
    if (waiting_.size() >= capacity_) {
        markHandled(step);
        return std::nullopt;
    }
    waiting_.push_back(step);
    return std::nullopt;
}

std::optional<protocol::client_pkt::MoveInput> MoveInputQueue::pollReady(bool allowedNow) {
    if (!allowedNow || waiting_.empty()) return std::nullopt;
    auto step = waiting_.front();
    waiting_.pop_front();
    return step;
}

const protocol::client_pkt::MoveInput* MoveInputQueue::peek() const noexcept {
    return waiting_.empty() ? nullptr : &waiting_.front();
}

void MoveInputQueue::markHandled(const protocol::client_pkt::MoveInput& step) noexcept {
    if (step.seq > lastHandledSeq_) lastHandledSeq_ = step.seq;
}

void MoveInputQueue::clear() noexcept {
    waiting_.clear();
}

} // namespace morgana::server
