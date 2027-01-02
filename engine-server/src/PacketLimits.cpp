#include "morgana/server/PacketLimits.hpp"

#include <algorithm>
#include <variant>

namespace morgana::server {

PacketClassInfo packetClassInfo(PacketClass cls) noexcept {
    switch (cls) {
        case PacketClass::AUTH: return {"login", 6, 12, 20};
        case PacketClass::PRE_AUTH: return {"pre-login", 5, 6, 10};
        case PacketClass::PING: return {"ping", 20, 120, 100};
        case PacketClass::CHAT: return {"chat", 6, 40, 100};
        case PacketClass::MOVE: return {"movement", 40, 1800, 100};
        case PacketClass::ACTION: return {"action", 20, 600, 100};
        case PacketClass::ECONOMY: return {"shop/trade/social", 10, 180, 100};
        case PacketClass::COMMAND: return {"command", 10, 120, 100};
        case PacketClass::EDIT: return {"content edit", 10, 60, 100};
    }
    return {"action", 20, 600, 100};
}

PacketLimiter::PacketLimiter(
    PacketLimitSettings settings,
    double moveRateMultiplier,
    std::function<int64_t()> timeMillis
) : enabled_(settings.enabled),
    scale_(std::clamp(settings.scale, 0.1, 100.0)),
    moveScale_(std::clamp(moveRateMultiplier, 1.0, 10.0)),
    timeMillis_(std::move(timeMillis)) {}

double PacketLimiter::capacity(PacketClass cls) const noexcept {
    const auto info = packetClassInfo(cls);
    const double mult = (cls == PacketClass::MOVE) ? moveScale_ : 1.0;
    return std::max(1.0, static_cast<double>(info.burst) * scale_ * mult);
}

double PacketLimiter::refillPerMs(PacketClass cls) const noexcept {
    const auto info = packetClassInfo(cls);
    const double mult = (cls == PacketClass::MOVE) ? moveScale_ : 1.0;
    return (static_cast<double>(info.perMinute) * scale_ * mult) / 60000.0;
}

LimitDecision PacketLimiter::admit(
    const std::string& sessionId,
    bool authenticated,
    const protocol::ClientPacket& packet
) {
    const PacketClass cls = classify(packet, authenticated);
    if (!enabled_) return LimitDecision{LimitVerdict::ALLOW, cls, std::nullopt};

    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = timeMillis_();
    auto& state = sessions_.try_emplace(sessionId, SessionState{{}, now, 0, -4'611'686'018'427'387'904LL, false}).first->second;
    if (state.kicked) {
        dropped_[cls] += 1;
        return LimitDecision{LimitVerdict::DROP, cls, std::nullopt};
    }

    const double cap = capacity(cls);
    auto& bucket = state.buckets.try_emplace(cls, Bucket{cap, now}).first->second;
    const int64_t elapsed = std::max<int64_t>(0, now - bucket.lastMillis);
    bucket.lastMillis = now;
    bucket.tokens = std::min(cap, bucket.tokens + static_cast<double>(elapsed) * refillPerMs(cls));
    if (bucket.tokens >= 1.0) {
        bucket.tokens -= 1.0;
        return LimitDecision{LimitVerdict::ALLOW, cls, std::nullopt};
    }

    dropped_[cls] += 1;
    if (now - state.windowStart >= kWindowMs) {
        state.windowStart = now;
        state.windowDrops = 0;
    }
    state.windowDrops += 1;
    const auto info = packetClassInfo(cls);
    if (state.windowDrops >= info.kickAfterDrops) {
        ++kicks_;
        state.kicked = true;
        std::optional<std::string> notice;
        if (authenticated) {
            notice = "Disconnected for flooding the server with " + std::string(info.label) + " requests.";
        }
        return LimitDecision{LimitVerdict::KICK, cls, std::move(notice)};
    }
    std::optional<std::string> notice;
    if (authenticated && now - state.lastNotice >= kNoticeEveryMs) {
        state.lastNotice = now;
        notice = "Slow down: too many " + std::string(info.label) + " requests.";
    }
    return LimitDecision{LimitVerdict::DROP, cls, std::move(notice)};
}

void PacketLimiter::forget(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mu_);
    sessions_.erase(sessionId);
}

std::map<PacketClass, int64_t> PacketLimiter::droppedCounts() const {
    std::lock_guard<std::mutex> lock(mu_);
    return dropped_;
}

int64_t PacketLimiter::kickCount() const {
    std::lock_guard<std::mutex> lock(mu_);
    return kicks_;
}

namespace {

template <typename T, typename... Ts>
inline constexpr bool kIsAnyOf = (std::is_same_v<T, Ts> || ...);

} // namespace

PacketClass PacketLimiter::classify(const protocol::ClientPacket& packet, bool authenticated) noexcept {
    namespace cp = protocol::client_pkt;
    return std::visit([authenticated](const auto& p) noexcept -> PacketClass {
        using T = std::decay_t<decltype(p)>;
        if constexpr (kIsAnyOf<T, cp::Authenticate, cp::ResumeSession,
                               cp::ChooseCharacter, cp::CreateCharacter, cp::DeleteCharacter>) {
            return PacketClass::AUTH;
        } else if constexpr (kIsAnyOf<T, cp::Ping, cp::RequestRealmInfo>) {
            return PacketClass::PING;
        } else if (!authenticated) {
            return PacketClass::PRE_AUTH;
        } else if constexpr (kIsAnyOf<T, cp::MoveInput, cp::FaceDirection, cp::JumpTo>) {
            return PacketClass::MOVE;
        } else if constexpr (std::is_same_v<T, cp::SendChat>) {
            return PacketClass::CHAT;
        } else if constexpr (std::is_same_v<T, cp::AdminSlashCommand>) {
            return PacketClass::COMMAND;
        } else if constexpr (kIsAnyOf<T, cp::ShopBuy, cp::ShopSell, cp::ShopBuyback,
                                      cp::BankDeposit, cp::BankWithdraw,
                                      cp::GuildBankDeposit, cp::GuildBankWithdraw,
                                      cp::GuildBankSetAccess, cp::GuildBankUpgrade,
                                      cp::CraftRecipe, cp::PartyAction, cp::GuildAction,
                                      cp::TradeAction, cp::SendMail, cp::MailAction,
                                      cp::FriendAction, cp::MarketAction, cp::IgnoreAction>) {
            return PacketClass::ECONOMY;
        } else if constexpr (kIsAnyOf<T, cp::RequestAdminCatalog, cp::SaveMapDefinition, cp::SaveItemDefinition,
                                      cp::SaveNpcDefinition, cp::SaveSpellDefinition, cp::SaveShopDefinition,
                                      cp::SaveResourceDefinition, cp::SaveClassDefinition,
                                      cp::SaveActionSkillDefinition, cp::SaveWeaponSetDefinition,
                                      cp::SetModules, cp::SaveGameDefinition, cp::SaveRecipeDefinition,
                                      cp::SaveQuestDefinition, cp::SaveEventDefinition,
                                      cp::SaveCommonEventDefinition, cp::TestEventCommands,
                                      cp::SaveAnimationDefinition, cp::SaveTilesetDefinition,
                                      cp::ImportGameArt>) {
            return PacketClass::EDIT;
        } else {
            return PacketClass::ACTION;
        }
    }, packet);
}

std::optional<std::string> InputLimits::violation(const protocol::ClientPacket& packet) {
    namespace cp = protocol::client_pkt;
    return std::visit([](const auto& p) -> std::optional<std::string> {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, cp::SendChat>) {
            if (p.message.size() > kMaxChat) return "Message too long (max 300 characters).";
            if (p.targetPlayerName.size() > kMaxPlayerNameArg) return "Invalid recipient.";
        } else if constexpr (std::is_same_v<T, cp::AdminSlashCommand>) {
            if (p.commandLine.size() > kMaxCommand) return "Command too long (max 300 characters).";
        } else if constexpr (std::is_same_v<T, cp::PartyAction> || std::is_same_v<T, cp::TradeAction>) {
            if (p.targetPlayerName.size() > kMaxPlayerNameArg) return "Invalid player name.";
        } else if constexpr (std::is_same_v<T, cp::SendMail>) {
            if (p.recipientName.size() > kMaxPlayerNameArg) return "Invalid recipient.";
            if (p.subject.size() > 200 || p.body.size() > 2000) return "Letter too long.";
        } else if constexpr (std::is_same_v<T, cp::IgnoreAction> || std::is_same_v<T, cp::FriendAction>) {
            if (p.name.size() > kMaxPlayerNameArg) return "Invalid player name.";
        } else if constexpr (std::is_same_v<T, cp::MarketAction>) {
            if (p.listingId.size() > 64) return "Invalid listing.";
        } else if constexpr (std::is_same_v<T, cp::MailAction>) {
            if (p.mailId.size() > 64) return "Invalid letter.";
        } else if constexpr (std::is_same_v<T, cp::GuildAction>) {
            if (p.primaryArg.size() > kMaxGuildText) return "Text too long (max 200 characters).";
            if (p.secondaryArg.size() > kMaxGuildTag) return "Guild tag too long (max 8 characters).";
        } else if constexpr (std::is_same_v<T, cp::CustomAction>) {
            if (p.actionId.size() > 64 || p.params.size() > 32) return "Action payload too large.";
        } else if constexpr (std::is_same_v<T, cp::UnitOrder>) {
            if (p.entityIds.size() > 64 || p.action.size() > 32 || p.targetEntityId.size() > 64) {
                return "Unit order too large.";
            }
            for (const auto& id : p.entityIds) {
                if (id.size() > 64) return "Unit order too large.";
            }
        } else if constexpr (std::is_same_v<T, cp::PluginMessage>) {
            if (p.channel.size() > 64 || p.payload.size() > 32) return "Plugin message too large.";
            for (const auto& [k, v] : p.payload) {
                if (k.size() > 64 || v.size() > 1000) return "Plugin message too large.";
            }
        } else if constexpr (std::is_same_v<T, cp::PluginAction>) {
            if (p.windowId.size() > 64 || p.buttonId.size() > 64 || p.values.size() > 6) {
                return "Plugin action too large.";
            }
            for (const auto& [k, v] : p.values) {
                if (k.size() > 64 || v.size() > 500) return "Plugin action too large.";
            }
        } else if constexpr (std::is_same_v<T, cp::PluginWindowClosed>) {
            if (p.windowId.size() > 64) return "Plugin action too large.";
        } else if constexpr (std::is_same_v<T, cp::CreateCharacter>) {
            if (p.name.size() > 64) return "Name too long.";
        } else if constexpr (std::is_same_v<T, cp::ChooseCharacter>) {
            if (p.characterId.size() > 64) return "Invalid character.";
        } else if constexpr (std::is_same_v<T, cp::DeleteCharacter>) {
            if (p.characterId.size() > 64 || p.confirmName.size() > 64) return "Invalid character.";
        } else if constexpr (std::is_same_v<T, cp::SubmitTextInput>) {
            if (p.value.size() > 200) return "Input too long (max 200 characters).";
        } else if constexpr (std::is_same_v<T, cp::ShopSell>) {
            if (p.slotIndices.size() > 200) return "Too many slots.";
        }
        return std::nullopt;
    }, packet);
}

} // namespace morgana::server
