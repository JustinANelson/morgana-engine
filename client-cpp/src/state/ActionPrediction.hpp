#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::state {

/**
 * Pure C++20 client-side optimistic action prediction state (zero SDL dependency).
 * Tracks brief swing/skill lunge impulses and optimistic cooldown previews (~250ms)
 * and reconciles cleanly when authoritative server cooldown or effect packets arrive.
 */
struct PredictedAction {
    int skillId = 0;
    std::string token;
    std::uint64_t startedMs = 0;
    std::uint64_t expiresMs = 0;
    float impulseX = 0.0f;
    float impulseY = 0.0f;
    bool confirmed = false;
};

class ActionPredictionState {
public:
    static constexpr std::uint64_t kDefaultWindowMs = 250ULL;

    void recordTrigger(
        int skillId,
        const std::string& token,
        std::uint64_t nowMs,
        std::uint64_t optimisticCooldownMs = kDefaultWindowMs,
        float impulseX = 0.0f,
        float impulseY = 0.0f
    );

    void reconcileServerCooldown(int skillId, std::uint64_t authoritativeUntilMs, std::uint64_t nowMs);
    void reconcileServerEffect(std::uint64_t nowMs);
    void prune(std::uint64_t nowMs);

    std::uint64_t predictedCooldownUntil(int skillId, std::uint64_t nowMs) const;
    void activeImpulse(std::uint64_t nowMs, float& outX, float& outY) const;
    std::size_t pendingCount() const { return actions_.size(); }
    void clear();

private:
    std::vector<PredictedAction> actions_;
};

} // namespace morgana::state
