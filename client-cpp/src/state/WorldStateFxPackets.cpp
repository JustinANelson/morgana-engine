#include "state/WorldState.hpp"
#include "state/WorldStateHelpers.hpp"

namespace morgana::state {

using namespace detail;

void WorldState::applyFxAndSocialPacket(const protocol::ServerPacket& pkt, std::uint64_t nowMs) {
    std::visit([&](const auto& msg) {
        using T = std::decay_t<decltype(msg)>;
        if constexpr (std::is_same_v<T, protocol::SpellCooldownPacket>) {
            spellCooldownUntilMs[msg.spellId] = nowMs + static_cast<std::uint64_t>(std::max(0, msg.durationTicks)) * 50ULL;
        } else if constexpr (std::is_same_v<T, protocol::PlaySoundPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(PendingSoundCue{msg.soundId, false, 0, 0});
        } else if constexpr (std::is_same_v<T, protocol::PlayMusicPacket>) {
            pendingMusicCue = PendingTrackCue{msg.trackId, msg.fadeMs, msg.restoreDefault};
        } else if constexpr (std::is_same_v<T, protocol::PlayAmbientPacket>) {
            pendingAmbientCue = PendingTrackCue{msg.trackId, msg.fadeMs, msg.restoreDefault};
        } else if constexpr (std::is_same_v<T, protocol::TriggerAnimationPacket>) {
            if (!msg.soundId.empty()) pendingSounds.push_back(PendingSoundCue{msg.soundId, true, msg.tileX, msg.tileY});
            if (!msg.casterEntityId.empty()) {
                if (auto nit = npcs.find(msg.casterEntityId); nit != npcs.end()) {
                    nit->second.attackStartMs = nowMs;
                    nit->second.attackUntilMs = nowMs + 380ULL;
                    const float dx = static_cast<float>(msg.tileX) - nit->second.visX;
                    const float dy = static_cast<float>(msg.tileY) - nit->second.visY;
                    if (std::abs(dx) > 0.1f || std::abs(dy) > 0.1f) {
                        if (std::abs(dx) >= std::abs(dy)) {
                            nit->second.direction = (dx >= 0.0f) ? protocol::Direction::RIGHT : protocol::Direction::LEFT;
                        } else {
                            nit->second.direction = (dy >= 0.0f) ? protocol::Direction::DOWN : protocol::Direction::UP;
                        }
                    }
                    spawnBurst(nit->second.visX + 0.5f, nit->second.visY + 0.45f, 5, 165, 243, 252, 2.0f, 0.25f, 2.5f, 2.5f, true, true);
                    if (std::hypot(dx, dy) > 1.35f && (msg.mapId == 0 || msg.mapId == activeMapId) && msg.animationId != 15) {
                        skillEffects.push_back(SkillEffectEntry{
                            "BOLT",
                            (nit->second.visX + 0.5f) * 32.0f,
                            (nit->second.visY + 0.35f) * 32.0f,
                            (static_cast<float>(msg.tileX) + 0.5f) * 32.0f,
                            (static_cast<float>(msg.tileY) + 0.35f) * 32.0f,
                            20.0f,
                            0.0f,
                            0.28f
                        });
                    }
                }
            }
            if ((msg.mapId == 0 || msg.mapId == activeMapId) && msg.animationId > 0) {
                float angleDeg = 0.0f;
                const PlayerEntity* bestAttacker = nullptr;
                float bestDist = 4.5f;
                if (auto lit = players.find(localCharacterId); lit != players.end()) {
                    const float d = std::hypot(static_cast<float>(msg.tileX) - lit->second.visX,
                                               static_cast<float>(msg.tileY) - lit->second.visY);
                    if (d < bestDist && lit->second.attackUntilMs >= nowMs) {
                        bestAttacker = &lit->second;
                        bestDist = d;
                    }
                }
                if (!bestAttacker) {
                    for (const auto& [_, pe] : players) {
                        if (pe.attackUntilMs < nowMs) continue;
                        const float d = std::hypot(static_cast<float>(msg.tileX) - pe.visX,
                                                   static_cast<float>(msg.tileY) - pe.visY);
                        if (d < bestDist) {
                            bestDist = d;
                            bestAttacker = &pe;
                        }
                    }
                }
                if (bestAttacker) {
                    const float dx = static_cast<float>(msg.tileX) - bestAttacker->visX;
                    const float dy = static_cast<float>(msg.tileY) - bestAttacker->visY;
                    if (std::hypot(dx, dy) > 0.25f) {
                        angleDeg = std::atan2(dy, dx) * (180.0f / 3.14159265f);
                    } else {
                        switch (protocol::primaryCardinal(bestAttacker->direction)) {
                            case protocol::Direction::RIGHT: angleDeg = 0.0f; break;
                            case protocol::Direction::DOWN: angleDeg = 90.0f; break;
                            case protocol::Direction::LEFT: angleDeg = 180.0f; break;
                            case protocol::Direction::UP: angleDeg = 270.0f; break;
                            default: angleDeg = 0.0f; break;
                        }
                    }
                } else if (!msg.casterEntityId.empty()) {
                    if (auto nit = npcs.find(msg.casterEntityId); nit != npcs.end()) {
                        const float dx = static_cast<float>(msg.tileX) - nit->second.visX;
                        const float dy = static_cast<float>(msg.tileY) - nit->second.visY;
                        if (std::hypot(dx, dy) > 0.25f) {
                            angleDeg = std::atan2(dy, dx) * (180.0f / 3.14159265f);
                        } else {
                            switch (protocol::primaryCardinal(nit->second.direction)) {
                                case protocol::Direction::RIGHT: angleDeg = 0.0f; break;
                                case protocol::Direction::DOWN: angleDeg = 90.0f; break;
                                case protocol::Direction::LEFT: angleDeg = 180.0f; break;
                                case protocol::Direction::UP: angleDeg = 270.0f; break;
                                default: angleDeg = 0.0f; break;
                            }
                        }
                    }
                }
                activeAnimations.push_back(ActiveAnimationEntry{
                    msg.tileX, msg.tileY, msg.animationId, 0.0f, 0.6f, angleDeg, true
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::BossTelegraphPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                bossTelegraphs.push_back(BossTelegraphEntry{
                    msg.centerX,
                    msg.centerY,
                    std::max(0, msg.radius),
                    msg.label,
                    0.0f,
                    std::max(0.25f, static_cast<float>(msg.windUpTicks) * 0.05f)
                });
            }
        } else if constexpr (std::is_same_v<T, protocol::SkillEffectPacket>) {
            actionPrediction.reconcileServerEffect(nowMs);
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                std::string ef = msg.effect;
                for (char& ch : ef) {
                    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                }
                const float minDur = (ef == "FROST_NOVA") ? 0.45f : 0.2f;
                skillEffects.push_back(SkillEffectEntry{
                    msg.effect,
                    msg.fromX,
                    msg.fromY,
                    msg.toX,
                    msg.toY,
                    msg.radius,
                    0.0f,
                    std::max(minDur, static_cast<float>(msg.spanTicks) * 0.05f)
                });
                const float toTileX = msg.toX / 32.0f;
                const float toTileY = msg.toY / 32.0f;
                if (ef == "TETHER") {
                    spawnBurst(toTileX, toTileY, 12, 34, 211, 238, 2.6f, 0.42f, 3.6f, -1.2f, true, true);
                    spawnBurst(toTileX, toTileY, 8, 232, 121, 249, 2.4f, 0.38f, 3.0f, -1.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.045f);
                    pendingShake = std::max(pendingShake, 4.5f);
                    pendingGlitchBurst = true;
                } else if (ef == "LINK_RING") {
                    spawnBurst(toTileX, toTileY, 10, 34, 211, 238, 2.8f, 0.40f, 3.2f, -0.6f, true, true);
                    spawnBurst(toTileX, toTileY, 6, 253, 224, 71, 2.4f, 0.36f, 2.8f, -0.4f, true, true);
                    pendingShake = std::max(pendingShake, 2.5f);
                } else if (ef == "FINISHER_BURST") {
                    spawnBurst(toTileX, toTileY, 24, 232, 121, 249, 3.4f, 0.55f, 5.5f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 18, 34, 211, 238, 3.1f, 0.50f, 4.8f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 10, 255, 248, 200, 3.6f, 0.42f, 3.8f, -1.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.065f);
                    pendingShake = std::max(pendingShake, 6.5f);
                    pendingGlitchBurst = true;
                    triggerFlash(0.22f, 220, 245, 255);
                } else if (ef == "PULSE_RING") {
                    spawnBurst(toTileX, toTileY, 8, 232, 121, 249, 2.4f, 0.35f, 3.2f, -0.5f, true, true);
                } else if (ef == "RADIAL_BURST") {
                    spawnBurst(toTileX, toTileY, 20, 232, 121, 249, 3.0f, 0.52f, 5.5f, -0.8f, true, true);
                    spawnBurst(toTileX, toTileY, 14, 34, 211, 238, 2.8f, 0.48f, 4.8f, -0.8f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.06f);
                    pendingShake = std::max(pendingShake, 6.0f);
                    pendingGlitchBurst = true;
                    triggerFlash(0.16f, 232, 180, 255);
                } else if (ef == "HEAL_PULSE") {
                    spawnBurst(toTileX, toTileY, 16, 74, 222, 128, 2.0f, 0.65f, 3.2f, -2.2f, true, true);
                    spawnBurst(toTileX, toTileY, 12, 56, 189, 248, 1.8f, 0.65f, 2.8f, -2.2f, true, true);
                    triggerFlash(0.14f, 100, 235, 210);
                } else if (ef == "SHATTER") {
                    spawnBurst(toTileX, toTileY, 14, 251, 191, 36, 3.6f, 0.45f, 3.2f, 7.5f, true, true);
                    spawnBurst(toTileX, toTileY, 8, 214, 178, 132, 3.6f, 0.45f, 3.0f, 7.5f, false, false);
                    pendingShake = std::max(pendingShake, 2.8f);
                } else if (ef == "SCAN_WAVE") {
                    spawnBurst(toTileX, toTileY, 12, 34, 211, 238, 4.6f, 0.45f, 3.0f, 0.0f, true, true);
                } else if (ef == "FROST_NOVA") {
                    spawnBurst(toTileX, toTileY, 16, 115, 228, 255, 3.8f, 0.48f, 3.2f, 0.4f, true, true);
                    spawnBurst(toTileX, toTileY, 10, 232, 248, 255, 3.8f, 0.48f, 2.8f, 0.4f, true, true);
                    pendingShake = std::max(pendingShake, 2.8f);
                } else if (ef == "TRAP_BLAST") {
                    spawnBurst(toTileX, toTileY, 22, 255, 92, 56, 4.8f, 0.52f, 4.4f, 2.0f, true, true);
                    spawnBurst(toTileX, toTileY, 14, 255, 210, 90, 4.8f, 0.48f, 3.6f, 2.0f, true, true);
                    pendingHitStopSec = std::max(pendingHitStopSec, 0.05f);
                    pendingShake = std::max(pendingShake, 6.5f);
                    triggerFlash(0.24f, 255, 68, 56);
                } else {
                    spawnBurst(toTileX, toTileY, 8, 175, 225, 255, 2.2f, 0.38f, 3.0f, 1.5f, true, true);
                }
            }
        } else if constexpr (std::is_same_v<T, protocol::ChatBroadcastPacket>) {
            addChatLine(msg.senderName, msg.message, msg.colorHex, nowMs);
            if (msg.showOverheadBubble && !msg.senderEntityId.empty() && !msg.message.empty()) {
                speechBubbles[msg.senderEntityId] = SpeechBubble{msg.message, nowMs + 4500};
            }
            if (!msg.notice.empty()) {
                pushToast(toasts, ToastEntry{"", msg.message, msg.notice, 0.0f, 4.0f});
            }
        } else if constexpr (std::is_same_v<T, protocol::PartyUpdatedPacket>) {
            party = msg.party;
        } else if constexpr (std::is_same_v<T, protocol::GuildUpdatedPacket>) {
            guild = msg.guild;
            if (!guild.has_value()) guildRoster.clear();
        } else if constexpr (std::is_same_v<T, protocol::GuildRosterPacket>) {
            guildRoster = msg.members;
        } else if constexpr (std::is_same_v<T, protocol::FriendListPacket>) {
            friends = msg.friends;
        } else if constexpr (std::is_same_v<T, protocol::IgnoreListPacket>) {
            ignoredNames = msg.names;
        } else if constexpr (std::is_same_v<T, protocol::MailInboxPacket>) {
            mailInbox = msg.messages;
        } else if constexpr (std::is_same_v<T, protocol::TradeUpdatedPacket>) {
            tradeSession = msg.session;
        } else if constexpr (std::is_same_v<T, protocol::MarketListingsPacket>) {
            marketListings = msg.listings;
        } else if constexpr (std::is_same_v<T, protocol::StallViewedPacket>) {
            activeStall = msg.view;
        } else if constexpr (std::is_same_v<T, protocol::TextInputPromptPacket>) {
            activeTextInput = msg;
            textInputDraft = msg.defaultValue;
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowPacket>) {
            activePluginWindow = msg.window;
            ++pluginWindowSerial;
            pluginInputValues.clear();
            for (const auto& inp : msg.window.inputs) {
                pluginInputValues[inp.id] = inp.initial;
            }
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowClosePacket>) {
            if (activePluginWindow.has_value() && activePluginWindow->id == msg.windowId) {
                activePluginWindow.reset();
                pluginInputValues.clear();
            }
        } else if constexpr (std::is_same_v<T, protocol::ShowPicturePacket>) {
            if (msg.pictureId.empty()) {
                activePicture.reset();
            } else {
                const float dur = msg.durationTicks > 0 ? static_cast<float>(msg.durationTicks) * 0.05f : 0.0f;
                activePicture = ActivePictureOverlay{msg.pictureId, msg.title, 0.0f, dur};
            }
        } else if constexpr (std::is_same_v<T, protocol::ScreenEffectPacket>) {
            cameraFx.applyScreenEffect(msg, pendingShake, pendingFlashAlpha, pendingFlashR, pendingFlashG, pendingFlashB);
        } else if constexpr (std::is_same_v<T, protocol::CameraCommandPacket>) {
            float curX = cameraFx.targetX, curY = cameraFx.targetY;
            if (const auto lit = players.find(localCharacterId); lit != players.end()) {
                curX = lit->second.visX;
                curY = lit->second.visY;
            }
            cameraFx.applyCameraCommand(msg, curX, curY);
        } else if constexpr (std::is_same_v<T, protocol::TurnStateUpdatePacket>) {
            tactics.applyTurnState(msg);
        } else if constexpr (std::is_same_v<T, protocol::TileHighlightsPacket>) {
            tactics.applyTileHighlights(msg.group, msg.tiles);
        } else if constexpr (std::is_same_v<T, protocol::SwarmSnapshotPacket>) {
            if (msg.mapId == 0 || msg.mapId == activeMapId) {
                swarmEntities = msg.entities;
            }
        } else if constexpr (std::is_same_v<T, protocol::OfflineTrainingReportPacket>) {
            offlineTrainingReport = msg;
            const std::string tMsg = msg.focusName + " Lv." + std::to_string(msg.startLevel) + "->" + std::to_string(msg.endLevel) + " (" + std::to_string(msg.minutesTrained) + "m)";
            pushToast(toasts, ToastEntry{"Offline Training", tMsg, "GOOD", 0.0f, 5.0f});
        }
    }, pkt);
}

} // namespace morgana::state
