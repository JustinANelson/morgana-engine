#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../TickProfiler.kt.
class TickProfiler {
public:
    struct SectionStats {
        std::string name;
        int64_t count = 0;
        double avgUs = 0.0;
        double p95Us = 0.0;
        double maxUs = 0.0;
        double lastUs = 0.0;
    };

    explicit TickProfiler(int windowSize = 200);

    void record(const std::string& section, int64_t durationNs);
    std::vector<SectionStats> snapshot() const;

    template <typename Fn>
    decltype(auto) measure(const std::string& section, Fn&& fn) {
        const auto start = std::chrono::steady_clock::now();
        struct Guard {
            TickProfiler& self;
            const std::string& name;
            std::chrono::steady_clock::time_point t0;
            ~Guard() {
                const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - t0
                ).count();
                self.record(name, ns);
            }
        } guard{*this, section, start};
        return fn();
    }

private:
    struct Ring {
        explicit Ring(int cap) : samples(static_cast<size_t>(cap > 0 ? cap : 1), 0) {}
        std::mutex mu;
        std::vector<int64_t> samples;
        size_t writeIdx = 0;
        size_t filled = 0;
        int64_t totalCount = 0;
        int64_t maxNs = 0;
        int64_t lastNs = 0;
    };

    int windowSize_;
    mutable std::mutex mapMu_;
    std::map<std::string, std::shared_ptr<Ring>> sections_;
};

} // namespace morgana::server
