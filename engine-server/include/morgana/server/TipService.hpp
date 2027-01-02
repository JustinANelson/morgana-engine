#pragma once

#include "morgana/domain/onboarding/Onboarding.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/ServerPackets.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>

namespace morgana::server {

// Exact port of server-app/.../TipService.kt.
class TipService {
public:
    static constexpr int64_t kTipGapTicks = 600;
    static constexpr int64_t kUrgentGapTicks = 100;
    static constexpr int64_t kCheckEveryTicks = 20;

    using SendFn = std::function<bool(const std::string& characterId, const protocol::ServerPacket& packet)>;

    TipService(
        persistence::AccountRepository& accounts,
        const domain::sim::WorldSimulation& simulation,
        SendFn send
    );

    void quietAccount(const std::string& accountId);
    void onLogin(const std::string& characterId);
    void onCharacterUpdated(const std::string& characterId);
    void onDeath(const std::string& characterId);
    void forget(const std::string& characterId);
    std::string control(const std::string& characterId, protocol::TipsAction action);
    std::set<std::string> seen(const std::string& characterId) const;

private:
    struct AccountTips {
        std::set<std::string> seen;
        bool off = false;
    };

    AccountTips* stateOf(const std::string& accountId) const;
    void persist(const std::string& accountId, const AccountTips& state);
    void offer(
        const std::string& characterId,
        const std::set<domain::onboarding::TipTrigger>& oneOff,
        bool force
    );

    persistence::AccountRepository& accounts_;
    const domain::sim::WorldSimulation& sim_;
    SendFn send_;
    mutable std::map<std::string, AccountTips> byAccount_;
    std::map<std::string, int64_t> lastTipTick_;
    std::map<std::string, int64_t> lastCheckTick_;
    std::set<std::string> quiet_;
};

} // namespace morgana::server
