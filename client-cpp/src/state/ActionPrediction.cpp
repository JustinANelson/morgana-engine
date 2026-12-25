#include "state/ActionPrediction.hpp"

#include <algorithm>

namespace morgana::state {

void ActionPredictionState::recordTrigger(
    int skillId,
    const std::string& token,
    std::uint64_t nowMs,
    std::uint64_t optimisticCooldownMs,
    float impulseX,
    float impulseY
) {
    prune(nowMs);
    PredictedAction act;
    act.skillId = skillId;
    act.token = token;
    act.startedMs = nowMs;
    act.expiresMs = nowMs + std::max<std::uint64_t>(50ULL, optimisticCooldownMs);
    act.impulseX = impulseX;
    act.impulseY = impulseY;
    act.confirmed = false;
    actions_.push_back(std::move(act));
    if (actions_.size() > 16) {
        actions_.erase(actions_.begin());
    }
}

void ActionPredictionState::reconcileServerCooldown(
    int skillId,
    std::uint64_t authoritativeUntilMs,
    std::uint64_t nowMs
) {
    for (auto& a : actions_) {
        if (a.skillId == skillId) {
            a.confirmed = true;
            // Let the authoritative server cooldown take over immediately.
            a.expiresMs = std::min(a.expiresMs, authoritativeUntilMs > nowMs ? nowMs : a.expiresMs);
        }
    }
    prune(nowMs);
}

void ActionPredictionState::reconcileServerEffect(std::uint64_t nowMs) {
    for (auto& a : actions_) {
        if (!a.confirmed) {
            a.confirmed = true;
            break;
        }
    }
    prune(nowMs);
}

void ActionPredictionState::prune(std::uint64_t nowMs) {
    actions_.erase(
        std::remove_if(actions_.begin(), actions_.end(), [nowMs](const PredictedAction& a) {
            return nowMs >= a.expiresMs;
        }),
        actions_.end()
    );
}

std::uint64_t ActionPredictionState::predictedCooldownUntil(int skillId, std::uint64_t nowMs) const {
    if (skillId <= 0) return 0;
    std::uint64_t best = 0;
    for (const auto& a : actions_) {
        if (a.skillId == skillId && !a.confirmed && a.expiresMs > nowMs) {
            best = std::max(best, a.expiresMs);
        }
    }
    return best;
}

void ActionPredictionState::activeImpulse(std::uint64_t nowMs, float& outX, float& outY) const {
    outX = 0.0f;
    outY = 0.0f;
    for (const auto& a : actions_) {
        if (nowMs >= a.startedMs && nowMs < a.expiresMs) {
            const float span = static_cast<float>(std::max<std::uint64_t>(1ULL, a.expiresMs - a.startedMs));
            const float k = 1.0f - static_cast<float>(nowMs - a.startedMs) / span;
            outX += a.impulseX * k;
            outY += a.impulseY * k;
        }
    }
}

void ActionPredictionState::clear() {
    actions_.clear();
}

} // namespace morgana::state
