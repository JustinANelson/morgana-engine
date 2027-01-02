#include "morgana/server/ServerStressTool.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/PacketLimits.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace morgana::server::tools {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;
using namespace morgana::persistence;
namespace fs = std::filesystem;

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::optional<int> parseInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

class StressWireLoops {
public:
    StressWireLoops() {
        const unsigned hc = std::thread::hardware_concurrency();
        const unsigned count = std::clamp(hc > 1 ? hc - 1 : 1u, 1u, 8u);
        for (unsigned i = 0; i < count; ++i) {
            workers_.emplace_back([this]() { loop(); });
        }
    }

    ~StressWireLoops() { close(); }

    void run(std::function<void()> job) {
        pending_.fetch_add(1, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> lock(mu_);
            jobs_.push_back(std::move(job));
        }
        cv_.notify_one();
    }

    void drain() {
        while (pending_.load(std::memory_order_acquire) > 0) {
            std::this_thread::yield();
        }
    }

    void close() {
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (stop_) return;
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : workers_) {
            if (t.joinable()) t.join();
        }
    }

private:
    void loop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mu_);
                cv_.wait(lock, [this]() { return stop_ || !jobs_.empty(); });
                if (stop_ && jobs_.empty()) return;
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
            if (job) job();
            pending_.fetch_sub(1, std::memory_order_release);
        }
    }

    std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> jobs_;
    std::atomic<int64_t> pending_{0};
    bool stop_ = false;
    std::vector<std::thread> workers_;
};

class StressSession final : public ClientSession {
public:
    StressSession(
        std::string id,
        std::atomic<int64_t>& outbound,
        std::atomic<int64_t>& bytes,
        StressWire wire,
        StressWireLoops& loops
    ) : id_(std::move(id)), outbound_(outbound), bytes_(bytes), wire_(wire), loops_(loops) {}

    const std::string& sessionId() const override { return id_; }
    std::optional<std::string> characterId() const override { return charId_; }
    void setCharacterId(std::optional<std::string> id) override { charId_ = std::move(id); }
    bool isEncrypted() const noexcept override { return true; }

    void send(const ServerPacket& packet) override {
        outbound_.fetch_add(1, std::memory_order_relaxed);
        if (wire_ == StressWire::JSON) {
            bytes_.fetch_add(static_cast<int64_t>(PacketCodec::encodeServerJson(packet).size()), std::memory_order_relaxed);
        } else if (wire_ == StressWire::CBOR) {
            std::string json = PacketCodec::encodeServerJson(packet);
            loops_.run([this, json = std::move(json)]() {
                bytes_.fetch_add(static_cast<int64_t>(PacketCodec::cborFrameOf(json).size()), std::memory_order_relaxed);
            });
        }
    }

    void sendEncoded(const ServerPacket& packet, const std::function<std::string()>& encoded) override {
        outbound_.fetch_add(1, std::memory_order_relaxed);
        if (wire_ == StressWire::JSON) {
            bytes_.fetch_add(static_cast<int64_t>(encoded().size()), std::memory_order_relaxed);
        } else if (wire_ == StressWire::CBOR) {
            std::string json = encoded();
            loops_.run([this, json = std::move(json)]() {
                bytes_.fetch_add(static_cast<int64_t>(PacketCodec::cborFrameOf(json).size()), std::memory_order_relaxed);
            });
        }
        (void)packet;
    }

    void sendFrame(SharedFrame& frame) override {
        outbound_.fetch_add(1, std::memory_order_relaxed);
        if (wire_ == StressWire::JSON) {
            bytes_.fetch_add(static_cast<int64_t>(frame.json().size()), std::memory_order_relaxed);
        } else if (wire_ == StressWire::CBOR) {
            bytes_.fetch_add(static_cast<int64_t>(frame.cbor().size()), std::memory_order_relaxed);
        }
    }

    void close(std::string_view) override {}

private:
    std::string id_;
    std::optional<std::string> charId_;
    std::atomic<int64_t>& outbound_;
    std::atomic<int64_t>& bytes_;
    StressWire wire_;
    StressWireLoops& loops_;
};

void copyGameContent(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    fs::create_directories(dst, ec);
    if (fs::is_regular_file(src / "game.json", ec)) {
        fs::copy_file(src / "game.json", dst / "game.json", fs::copy_options::overwrite_existing, ec);
    }
    for (const char* folder : {"data", "scripts"}) {
        const fs::path srcFolder = src / folder;
        if (!fs::is_directory(srcFolder, ec)) continue;
        const fs::path dstFolder = dst / folder;
        for (const auto& entry : fs::recursive_directory_iterator(srcFolder, ec)) {
            const auto rel = fs::relative(entry.path(), srcFolder, ec);
            if (ec) continue;
            const fs::path target = dstFolder / rel;
            if (entry.is_directory(ec)) {
                fs::create_directories(target, ec);
            } else if (entry.is_regular_file(ec)) {
                fs::create_directories(target.parent_path(), ec);
                fs::copy_file(entry.path(), target, fs::copy_options::overwrite_existing, ec);
            }
        }
    }
}

} // namespace

StressOptions parseStressArgs(const std::vector<std::string>& args) {
    StressOptions opts;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "--counts") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--counts requires a comma-separated list, e.g. 25,50,100");
            const std::string raw = args[++i];
            opts.counts.clear();
            size_t pos = 0;
            while (pos <= raw.size()) {
                const size_t comma = raw.find(',', pos);
                const std::string tok = trim((comma == std::string::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos));
                if (auto n = parseInt(tok); n.has_value() && *n > 0) opts.counts.push_back(*n);
                if (comma == std::string::npos) break;
                pos = comma + 1;
            }
            if (opts.counts.empty()) throw std::invalid_argument("--counts must contain at least one positive integer");
        } else if (arg == "--ticks") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--ticks requires a positive integer");
            const std::string raw = args[++i];
            const auto n = parseInt(raw);
            if (!n.has_value() || *n <= 0) throw std::invalid_argument("Invalid --ticks: " + raw);
            opts.ticksPerStage = *n;
        } else if (arg == "--layout") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--layout requires spread or clumped");
            const std::string raw = toLower(args[++i]);
            if (raw == "spread") opts.layout = StressLayout::SPREAD;
            else if (raw == "clumped") opts.layout = StressLayout::CLUMPED;
            else throw std::invalid_argument("Unknown --layout '" + raw + "' (expected spread or clumped)");
        } else if (arg == "--aoi") {
            opts.aoi = true;
        } else if (arg == "--wire") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--wire needs none, json or cbor");
            const std::string raw = toLower(args[++i]);
            if (raw == "none") opts.wire = StressWire::NONE;
            else if (raw == "json") opts.wire = StressWire::JSON;
            else if (raw == "cbor") opts.wire = StressWire::CBOR;
            else throw std::invalid_argument("--wire needs none, json or cbor, not " + raw);
        } else if (arg == "--cap") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--cap needs a player count (0 = no cap)");
            const auto n = parseInt(args[++i]);
            if (!n.has_value() || *n < 0) throw std::invalid_argument("--cap needs a player count (0 = no cap)");
            opts.maxVisiblePlayers = *n;
            opts.aoi = true;
        } else if (arg == "--sqlite") {
            opts.sqlite = true;
        } else if (arg == "--game") {
            if (i + 1 >= args.size()) throw std::invalid_argument("--game requires a directory path");
            opts.gameDir = fs::path(args[++i]);
        } else {
            throw std::invalid_argument("Unknown stress test flag: " + arg);
        }
    }
    return opts;
}

StressStageResult runStressStage(int playerCount, const StressOptions& options, const fs::path& tempRoot) {
    const fs::path stageDir = tempRoot / ("stage-" + std::to_string(playerCount));
    std::error_code ec;
    fs::create_directories(stageDir, ec);
    if (options.gameDir.has_value()) copyGameContent(*options.gameDir, stageDir);

    ServerConfig cfg;
    if (options.sqlite) cfg = cfg.withPlayerData(PlayerDataBackend::SQLITE);
    if (options.aoi) {
        AreaOfInterestConfig aoi;
        aoi.enabled = true;
        aoi.maxVisiblePlayers = options.maxVisiblePlayers;
        cfg.areaOfInterest = aoi;
    }
    ServerConfig::save(stageDir, cfg);

    MorganaDataStore dataStore(stageDir, cfg.playerDataBackend(), stageDir);
    if (!options.gameDir.has_value()) {
        GameScaffolder::seedIfEmpty(dataStore.world);
        if (options.layout == StressLayout::SPREAD) {
            if (const auto baseMap = dataStore.world.maps.findById(1); baseMap.has_value()) {
                for (int id = 2; id <= 4; ++id) {
                    if (!dataStore.world.maps.findById(id).has_value()) {
                        auto copy = *baseMap;
                        copy.id = id;
                        copy.name = "Zone " + std::to_string(id);
                        dataStore.world.maps.save(id, copy);
                    }
                }
            }
        }
    }

    MorganaWorldCoordinator::Options coordOpts;
    coordOpts.ownerPolicy = OwnerPolicy(stageDir, []() -> std::optional<std::string> { return std::nullopt; });
    PacketLimitSettings limits;
    limits.enabled = false;
    coordOpts.packetLimits = limits;
    MorganaWorldCoordinator coord(dataStore, nullptr, std::move(coordOpts));

    StressWireLoops loops;
    std::atomic<int64_t> outbound{0};
    std::atomic<int64_t> bytes{0};
    std::vector<std::unique_ptr<StressSession>> sessions;
    sessions.reserve(static_cast<size_t>(std::max(0, playerCount)));

    std::vector<int> mapIds;
    for (const auto& [id, _] : coord.simulation().maps) {
        if (id < 1'000'000) mapIds.push_back(id);
    }
    if (mapIds.empty()) mapIds.push_back(1);

    for (int idx = 0; idx < playerCount; ++idx) {
        auto s = std::make_unique<StressSession>("stress-" + std::to_string(idx), outbound, bytes, options.wire, loops);
        coord.onSessionConnected(s.get());
        client_pkt::Authenticate auth;
        auth.username = "Bot" + std::to_string(idx);
        auth.password = "pw";
        auth.registerIfNew = true;
        auth.requestedClassId = 1;
        auth.protocolVersion = kProtocolVersion;
        coord.handleClientPacket(s.get(), auth);
        const auto charId = s->characterId();
        if (!charId.has_value()) throw std::runtime_error("Bot" + std::to_string(idx) + " failed to authenticate");
        if (options.layout == StressLayout::SPREAD) {
            const int targetMapId = mapIds[static_cast<size_t>(idx) % mapIds.size()];
            const auto& targetMap = coord.simulation().maps.at(targetMapId);
            const int x = std::clamp(2 + (idx * 3) % std::max(1, targetMap.width - 4), 0, targetMap.width - 1);
            const int y = std::clamp(2 + (idx * 5) % std::max(1, targetMap.height - 4), 0, targetMap.height - 1);
            coord.simulation().players.at(*charId).position = spatial::WorldPosition::fromTile(targetMapId, x, y, spatial::Direction::DOWN);
        }
        sessions.push_back(std::move(s));
    }

    for (int i = 0; i < 10; ++i) coord.stepServerTick(50);
    loops.drain();
    outbound.store(0, std::memory_order_relaxed);
    bytes.store(0, std::memory_order_relaxed);

    const std::array<spatial::Direction, 4> dirs = {
        spatial::Direction::LEFT, spatial::Direction::UP, spatial::Direction::RIGHT, spatial::Direction::DOWN
    };
    std::vector<int64_t> tickNanos(static_cast<size_t>(std::max(1, options.ticksPerStage)), 0);
    int overBudget = 0;

    for (int t = 0; t < options.ticksPerStage; ++t) {
        if (t % 2 == 0) {
            const auto dir = dirs[static_cast<size_t>((t / 2) % 4)];
            client_pkt::MoveInput mv;
            mv.direction = dir;
            for (const auto& s : sessions) coord.handleClientPacket(s.get(), mv);
        }
        if (t % 8 == 0) {
            for (const auto& s : sessions) coord.handleClientPacket(s.get(), client_pkt::Attack{});
        }
        const auto t0 = std::chrono::steady_clock::now();
        coord.stepServerTick(50);
        const auto t1 = std::chrono::steady_clock::now();
        tickNanos[static_cast<size_t>(t)] = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
        loops.drain();
        const auto t2 = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t0).count() >= 50'000'000LL) ++overBudget;
    }

    auto sorted = tickNanos;
    std::sort(sorted.begin(), sorted.end());
    const size_t p95Idx = std::clamp(static_cast<size_t>(std::ceil(static_cast<double>(sorted.size()) * 0.95)) - 1,
                                     size_t{0}, sorted.size() - 1);
    double sum = 0.0;
    for (int64_t n : tickNanos) sum += static_cast<double>(n);
    const double avgMs = (sum / static_cast<double>(tickNanos.size())) / 1'000'000.0;
    const double p95Ms = static_cast<double>(sorted[p95Idx]) / 1'000'000.0;
    const double maxMs = static_cast<double>(sorted.back()) / 1'000'000.0;
    const int64_t outboundPerTick = outbound.load() / std::max(1, options.ticksPerStage);
    const double secs = static_cast<double>(options.ticksPerStage) / 20.0;
    const int64_t perPlayerSec = (playerCount == 0 || secs <= 0.0) ? 0 : static_cast<int64_t>(static_cast<double>(bytes.load()) / secs / playerCount);

    loops.close();
    coord.close();
    dataStore.close();
    return StressStageResult{playerCount, avgMs, p95Ms, maxMs, overBudget, outboundPerTick, perPlayerSec};
}

std::string stressCapacityLine(const std::vector<StressStageResult>& results) {
    const StressStageResult* best = nullptr;
    int tested = 0;
    for (const auto& r : results) {
        if (r.players > tested) tested = r.players;
        if (r.status() == "OK" && (!best || r.players > best->players)) best = &r;
    }
    if (!best) return "Capacity: no stage stayed within the 20 TPS budget";
    std::string bw;
    if (best->bytesPerPlayerSecond > 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), ", %.1f KB/s sent per player", static_cast<double>(best->bytesPerPlayerSecond) / 1024.0);
        bw = buf;
    }
    const std::string more = (best->players == tested) ? " (the largest count tried; the limit is higher)" : "";
    return "Capacity: " + std::to_string(best->players) + " players at 20 TPS on one server" + bw + more;
}

int runStressCli(const std::vector<std::string>& args, std::ostream& out) {
    const auto opts = parseStressArgs(args);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tempRoot = fs::temp_directory_path() / ("morgana-stress-" + std::to_string(stamp));
    std::error_code ec;
    fs::create_directories(tempRoot, ec);
    const char* layoutName = (opts.layout == StressLayout::SPREAD) ? "spread" : "clumped";
    const char* wireName = (opts.wire == StressWire::NONE) ? "none" : (opts.wire == StressWire::JSON ? "json" : "cbor");
    out << "Morgana Server Stress Test | layout=" << layoutName << " | ticks/stage=" << opts.ticksPerStage
        << " | aoi=" << (opts.aoi ? "true" : "false") << " | cap=" << opts.maxVisiblePlayers
        << " | wire=" << wireName << " | sqlite=" << (opts.sqlite ? "true" : "false") << "\n";
    char hdr[160];
    std::snprintf(hdr, sizeof(hdr), "%-8s | %-9s | %-9s | %-9s | %-6s | %-13s | %-12s | %s",
                  "Players", "Avg (ms)", "P95 (ms)", "Max (ms)", ">50ms", "Outbound/tick", "KB/s/player", "Status");
    out << hdr << "\n" << std::string(93, '-') << "\n";
    std::vector<StressStageResult> results;
    for (int count : opts.counts) {
        const auto res = runStressStage(count, opts, tempRoot);
        results.push_back(res);
        char line[192];
        std::snprintf(line, sizeof(line), "%-8d | %9.2f | %9.2f | %9.2f | %6d | %13lld | %12.1f | %s",
                      res.players, res.avgMs, res.p95Ms, res.maxMs, res.overBudgetTicks,
                      static_cast<long long>(res.outboundPerTick),
                      static_cast<double>(res.bytesPerPlayerSecond) / 1024.0,
                      res.status().c_str());
        out << line << "\n";
    }
    out << stressCapacityLine(results) << "\n";
    fs::remove_all(tempRoot, ec);
    return 0;
}

} // namespace morgana::server::tools
