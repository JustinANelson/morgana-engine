#include "morgana/domain/explore/Exploration.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>

namespace morgana::domain::explore {

namespace {

// Exact equivalent of Java Math.floorDiv(int, int) for positive divisor.
int floorDiv(int a, int b) noexcept {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((a < 0) != (b < 0))) {
        --q;
    }
    return q;
}

} // namespace

int Exploration::chunksAcross(int tiles) noexcept {
    return (tiles + kChunk - 1) / kChunk;
}

int Exploration::chunkCount(int width, int height) noexcept {
    return chunksAcross(width) * chunksAcross(height);
}

bool Exploration::isChunkExplored(const ExploredMap* map, int width, int chunkX, int chunkY) noexcept {
    if (!map || chunkX < 0 || chunkY < 0) return false;
    const int across = chunksAcross(width);
    if (chunkX >= across) return false;
    const int index = chunkY * across + chunkX;
    const size_t wordIdx = static_cast<size_t>(index / 64);
    if (wordIdx >= map->chunkBits.size()) return false;
    const uint64_t word = static_cast<uint64_t>(map->chunkBits[wordIdx]);
    return ((word >> (index % 64)) & 1ULL) == 1ULL;
}

bool Exploration::isTileExplored(const ExploredMap* map, int width, int tileX, int tileY) noexcept {
    return isChunkExplored(map, width, floorDiv(tileX, kChunk), floorDiv(tileY, kChunk));
}

std::optional<ExploredMap> Exploration::reveal(const ExploredMap* existing,
                                               int width,
                                               int height,
                                               int tileX,
                                               int tileY,
                                               int radius) {
    if (width <= 0 || height <= 0) return std::nullopt;
    const int across = chunksAcross(width);
    const int down = chunksAcross(height);
    const size_t wordCount = static_cast<size_t>((across * down + 63) / 64);
    std::vector<uint64_t> words(wordCount, 0ULL);
    if (existing) {
        const size_t copyCount = std::min(words.size(), existing->chunkBits.size());
        for (size_t i = 0; i < copyCount; ++i) {
            words[i] = static_cast<uint64_t>(existing->chunkBits[i]);
        }
    }

    bool changed = false;
    const int firstX = std::max(0, floorDiv(tileX - radius, kChunk));
    const int lastX = std::min(across - 1, floorDiv(tileX + radius, kChunk));
    const int firstY = std::max(0, floorDiv(tileY - radius, kChunk));
    const int lastY = std::min(down - 1, floorDiv(tileY + radius, kChunk));
    const int rSq = radius * radius;

    for (int cy = firstY; cy <= lastY; ++cy) {
        for (int cx = firstX; cx <= lastX; ++cx) {
            const int left = cx * kChunk;
            const int top = cy * kChunk;
            const int dx = std::max({0, left - tileX, tileX - (left + kChunk - 1)});
            const int dy = std::max({0, top - tileY, tileY - (top + kChunk - 1)});
            if (dx * dx + dy * dy > rSq) continue;
            const int index = cy * across + cx;
            const uint64_t bit = 1ULL << (index % 64);
            uint64_t& word = words[static_cast<size_t>(index / 64)];
            if ((word & bit) == 0ULL) {
                word |= bit;
                changed = true;
            }
        }
    }
    if (!changed) return std::nullopt;
    ExploredMap out;
    out.chunkBits.reserve(words.size());
    for (uint64_t w : words) {
        out.chunkBits.push_back(static_cast<int64_t>(w));
    }
    return out;
}

std::optional<ExploredMap> Exploration::revealRect(const ExploredMap* existing,
                                                   int width,
                                                   int height,
                                                   int x,
                                                   int y,
                                                   int rectWidth,
                                                   int rectHeight) {
    if (width <= 0 || height <= 0 || rectWidth <= 0 || rectHeight <= 0) return std::nullopt;
    const int across = chunksAcross(width);
    const int down = chunksAcross(height);
    const size_t wordCount = static_cast<size_t>((across * down + 63) / 64);
    std::vector<uint64_t> words(wordCount, 0ULL);
    if (existing) {
        const size_t copyCount = std::min(words.size(), existing->chunkBits.size());
        for (size_t i = 0; i < copyCount; ++i) {
            words[i] = static_cast<uint64_t>(existing->chunkBits[i]);
        }
    }

    bool changed = false;
    const int firstX = std::max(0, floorDiv(x, kChunk));
    const int lastX = std::min(across - 1, floorDiv(x + rectWidth - 1, kChunk));
    const int firstY = std::max(0, floorDiv(y, kChunk));
    const int lastY = std::min(down - 1, floorDiv(y + rectHeight - 1, kChunk));

    for (int cy = firstY; cy <= lastY; ++cy) {
        for (int cx = firstX; cx <= lastX; ++cx) {
            const int index = cy * across + cx;
            const uint64_t bit = 1ULL << (index % 64);
            uint64_t& word = words[static_cast<size_t>(index / 64)];
            if ((word & bit) == 0ULL) {
                word |= bit;
                changed = true;
            }
        }
    }
    if (!changed) return std::nullopt;
    ExploredMap out;
    out.chunkBits.reserve(words.size());
    for (uint64_t w : words) {
        out.chunkBits.push_back(static_cast<int64_t>(w));
    }
    return out;
}

int Exploration::exploredChunks(const ExploredMap* map) noexcept {
    if (!map) return 0;
    int sum = 0;
    for (int64_t w : map->chunkBits) {
        sum += std::popcount(static_cast<uint64_t>(w));
    }
    return sum;
}

int Exploration::percent(const ExploredMap* map, int width, int height) noexcept {
    const int total = chunkCount(width, height);
    if (total == 0) return 0;
    return std::clamp(exploredChunks(map) * 100 / total, 0, 100);
}

} // namespace morgana::domain::explore
