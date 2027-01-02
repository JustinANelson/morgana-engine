#include "morgana/server/TickProfiler.hpp"

#include <algorithm>

namespace morgana::server {

TickProfiler::TickProfiler(int windowSize) : windowSize_(windowSize > 0 ? windowSize : 1) {}

void TickProfiler::record(const std::string& section, int64_t durationNs) {
    std::shared_ptr<Ring> ring;
    {
        std::lock_guard<std::mutex> lock(mapMu_);
        auto it = sections_.find(section);
        if (it == sections_.end()) {
            ring = std::make_shared<Ring>(windowSize_);
            sections_.emplace(section, ring);
        } else {
            ring = it->second;
        }
    }
    const int64_t safe = durationNs < 0 ? 0 : durationNs;
    std::lock_guard<std::mutex> lock(ring->mu);
    ring->totalCount += 1;
    ring->lastNs = safe;
    if (safe > ring->maxNs) ring->maxNs = safe;
    ring->samples[ring->writeIdx] = safe;
    ring->writeIdx = (ring->writeIdx + 1) % ring->samples.size();
    if (ring->filled < ring->samples.size()) ring->filled += 1;
}

std::vector<TickProfiler::SectionStats> TickProfiler::snapshot() const {
    std::vector<std::pair<std::string, std::shared_ptr<Ring>>> entries;
    {
        std::lock_guard<std::mutex> lock(mapMu_);
        entries.reserve(sections_.size());
        for (const auto& [k, v] : sections_) entries.emplace_back(k, v);
    }

    std::vector<SectionStats> out;
    out.reserve(entries.size());
    for (const auto& [name, ring] : entries) {
        std::lock_guard<std::mutex> lock(ring->mu);
        if (ring->filled == 0) {
            out.push_back(SectionStats{name, ring->totalCount, 0.0, 0.0, 0.0, 0.0});
            continue;
        }
        std::vector<int64_t> copy(ring->samples.begin(), ring->samples.begin() + static_cast<ptrdiff_t>(ring->filled));
        std::sort(copy.begin(), copy.end());
        double sum = 0.0;
        for (int64_t v : copy) sum += static_cast<double>(v);
        const double avgUs = (sum / static_cast<double>(ring->filled)) / 1000.0;
        const size_t p95Idx = ((ring->filled - 1) * 95) / 100;
        out.push_back(SectionStats{
            name,
            ring->totalCount,
            avgUs,
            static_cast<double>(copy[p95Idx]) / 1000.0,
            static_cast<double>(ring->maxNs) / 1000.0,
            static_cast<double>(ring->lastNs) / 1000.0
        });
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.avgUs > b.avgUs;
    });
    return out;
}

} // namespace morgana::server
