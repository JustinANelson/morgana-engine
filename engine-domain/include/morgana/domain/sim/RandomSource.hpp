#pragma once

#include <cstdint>
#include <stdexcept>

namespace morgana::domain::sim {

// Deterministic pseudo-random source matching core-domain/.../sim/RandomSource.kt.
class RandomSource {
public:
    virtual ~RandomSource() = default;

    virtual int64_t stateFingerprint() const noexcept { return 0; }

    virtual int nextInt(int bound) = 0;

    int nextIntInclusive(int minVal, int maxVal) {
        if (maxVal <= minVal) return minVal;
        return minVal + nextInt((maxVal - minVal) + 1);
    }

    // Rolls against a basis-point probability (10000 = 100%, 2500 = 25%).
    bool rollBasisPoints(int thresholdBasisPoints) {
        if (thresholdBasisPoints <= 0) return false;
        if (thresholdBasisPoints >= 10'000) return true;
        return nextInt(10'000) < thresholdBasisPoints;
    }

    // Rolls against a parts-per-million probability (1,000,000 = 100%).
    bool rollPerMillion(int64_t thresholdPerMillion) {
        if (thresholdPerMillion <= 0) return false;
        if (thresholdPerMillion >= 1'000'000) return true;
        return static_cast<int64_t>(nextInt(1'000'000)) < thresholdPerMillion;
    }
};

// Fast, deterministic XorShift64* RNG using uint64_t for zero UB.
class SeededRandomSource final : public RandomSource {
public:
    static constexpr int64_t kDefaultSeed = 0x5DEECE66DLL;
    static constexpr uint64_t kZeroFallbackSeed = 0x5CAFEBABE1234567ULL;

    explicit SeededRandomSource(int64_t seed = kDefaultSeed) noexcept
        : state_(seed == 0 ? kZeroFallbackSeed : static_cast<uint64_t>(seed)) {}

    int64_t stateFingerprint() const noexcept override {
        return static_cast<int64_t>(state_);
    }

    int nextInt(int bound) override {
        if (bound <= 0) {
            throw std::invalid_argument("bound must be positive");
        }
        const uint64_t positive = nextU64() >> 1;
        return static_cast<int>(positive % static_cast<uint64_t>(bound));
    }

private:
    uint64_t nextU64() noexcept {
        uint64_t x = state_;
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        state_ = x;
        return x * 2685821657736338717ULL;
    }

    uint64_t state_;
};

} // namespace morgana::domain::sim
