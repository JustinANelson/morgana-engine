#pragma once

#include "app/AppHelpers.hpp"

struct TickFrame;
struct ShopSellEntry;
struct GateUiLayout;
struct ForgeUiLayout;
struct HoverTipLine;
struct DeferredHoverTip;

struct AppContext {
    std::string gameDir;
    std::string username;
    std::string preferredChar;
    bool preferredCharCreateSent = false; // --char made its character once already
    world::GameMetadata game;
    nlohmann::json rawGameDefinition = nlohmann::json::object();
    world::WorldObjectSprites objectSprites;
    world::ServerTickEstimate serverTickEstimate;
    world::MapDefinition map;
    std::unordered_map<int, world::ItemSummary> itemCatalog;
    std::unordered_map<int, world::ShopSummary> shopCatalog;
    std::unordered_map<int, world::SpellSummary> spellCatalog;
    std::unordered_map<int, world::QuestSummary> questCatalog;
    std::unordered_map<int, world::RecipeSummary> recipeCatalog;
    std::unordered_map<int, world::ResourceSummary> resourceCatalog;
    std::unordered_map<int, world::AnimationSummary> animationCatalog;
    std::unordered_map<int, world::ActionSkillSummary> actionSkillCatalog;
    std::unordered_map<int, world::WeaponSetSummary> weaponSetCatalog;
    std::unordered_map<int, world::NpcSummary> npcCatalog;
    world::ContentCatalog contentCatalog;
    world::MapCache mapCache;
    assets::AssetLibrary library;
    assets::AssetSync assetSync;
    net::HttpFetcher fetcher;
    std::vector<assets::ManifestEntry> activeManifest;
    int currencyItemId = 0;
    std::string currencyName = tr("Currency");
    net::WebSocketClient ws;
    state::WorldState worldState;
    bool online = false;
    std::string connectHost;
    int connectPort = 7002;
    bool connectTls = false;
    std::string resumeToken;
    bool sessionResumable = true;
    int reconnectAttempts = 0;
    std::uint64_t nextReconnectMs = 0;
    ClientScreen screen = ClientScreen::IN_WORLD;
    std::string statusBanner;
    std::string authenticatingBanner;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    std::unique_ptr<assets::AssetStore> assets;
    std::unique_ptr<audio::AudioEngine> audioEngine;
    std::unique_ptr<render::FontRenderer> uiFont;
    std::unique_ptr<render::MapRenderer> mapRenderer;
    float localTileX = 48.0f;
    float localTileY = 83.0f;
    float camTileX = 48.0f;
    float camTileY = 83.0f;
    float predPx = 48.0f * 32.0f;
    float predPy = 83.0f * 32.0f;
    int predZ = 0;
    float touchDx = 0.0f;
    float touchDy = 0.0f;
    bool touchCamActive = false;
    std::deque<protocol::MoveInputPacket> unackedMoves;
    protocol::Direction localDir = protocol::Direction::DOWN;
    bool localMoving = false;
    std::uint64_t attackStartMs = 0;
    std::uint64_t attackUntilMs = 0;
    bool lmbAttackHeld = false;
    bool hasMousePos = false;
    float lastMouseX = 0.0f;
    float lastMouseY = 0.0f;
    std::uint64_t pickupStartMs = 0;
    std::uint64_t pickupUntilMs = 0;
    bool autoLootEnabled = true;
    bool autoGatherEnabled = true;
    bool autoGathering = false;
    int autoGatherNodeX = -1;
    int autoGatherNodeY = -1;
    std::uint64_t lastAutoGatherMs = 0;
    int autoPotionThresholdPercent = 0; // 0 = Off, 35, or 50
    std::uint64_t lastAutoPotMs = 0;
    bool ephemeralChat = true;
    bool chatExpanded = false;
    int chatScrollOffset = 0;
    SDL_FRect lastChatBoxRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatSayBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatUpBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatDownBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatCloseBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatExpandBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect questCardInfoBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect questCardRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect targetFrameRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect phoneStripHitRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect ghostReturnBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    bool touchHoldActive = false;
    std::uint64_t touchHoldStartMs = 0;
    float touchHoldX = 0.0f;
    float touchHoldY = 0.0f;
    struct PartyCardHit { SDL_FRect rect; std::string entityId; };
    std::vector<PartyCardHit> partyCardHits;
    std::string lastAutoLootSig;
    std::uint64_t lastAutoLootMs = 0;
    std::array<int, 5> assignedSkillSlots = {1, 2, 3, 4, 5};
    bool skillsOpen = false;
    int selectedAssignSlot = 0;
    bool chatOpen = false;
    std::string chatDraft;
    int chatChannelIdx = 0;
    int shopTab = 0;                        // 0=Buy, 1=Sell, 2=Buyback
    int lastActiveShopId = 0;
    bool inventoryOpen = false;
    int selectedInvSlot = -1;
    int hoveredInvSlot = -1;
    int invPage = 0;
    int composeTargetSlot = -1;
    int selectedBankSlot = -1;
    float localHpTrail = 1.0f;
    float targetHpTrail = 1.0f;
    std::string lastTargetIdForTrail;
    int lastBannerMapId = -1;
    std::string zoneBannerName;
    std::uint64_t zoneBannerStartMs = 0;
    std::uint64_t zoneBannerUntilMs = 0;
    bool characterOpen = false;
    std::string selectedEquipSlot;
    int shopScrollOffset = 0;
    bool questsOpen = false;
    bool settingsOpen = false;
    bool controlsOpen = false;
    int focusedControlRow = 0;
    std::optional<core::GamepadAction> listeningAction;
    bool ltWasDownForRebind = false;
    bool rtWasDownForRebind = false;
    core::GamepadMapping gamepadMapping = core::GamepadMapping::defaults();
    bool appearanceOpen = false;
    bool worldMapOpen = false;
    bool socialOpen = false;
    int socialTab = 0;
    int selectedMailIdx = 0;
    bool marketOpen = false;
    int marketScrollOffset = 0;
    int selectedGuildBankSlot = -1;
    int activePluginInputIdx = 0;
    float pluginScroll = 0.0f;              // how far the plugin window's text area is scrolled
    std::uint64_t pluginWindowSeen = 0;     // the WorldState::pluginWindowSerial the scroll belongs to
    std::string pluginViewKey;              // id + title of that window: a refresh of the same view keeps the scroll
    int gateActivePart = 0;                 // 3-part Gate Terminal active keyword slot (0=Theme, 1=Shape, 2=Danger)
    float gateWordScroll = 0.0f;            // scroll offset for the active part's word list
    float forgeGearScroll = 0.0f;           // scroll offset for the Forge Held Equipment list
    int forgeStep = 0;                      // 0=Equipment, 1=Upgrade Type, 2=Footer buttons (Enhance)
    int forgeGearIdx = 0;
    int forgeTypeIdx = 0;
    int forgeBtnIdx = 0;
    bool prevForgeUiOpen = false;
    bool minimapVisible = true;
    bool touchControlsVisible = false;
    ui::TouchControlState touchState;
    std::uint64_t lastCombatInputMs = 0;
    float lastSafeLeft = 0.0f;
    float lastSafeTop = 0.0f;
    float lastSafeRight = 0.0f;
    float lastSafeBottom = 0.0f;
    ClientScreen lastNotifiedScreen = ClientScreen::AUTH_FAILED;
    int lastUiModalSync = -1;
    std::uint64_t lastSkillSyncMs = 0;
    std::string lastSkillSyncJson;
    std::string selectedTargetId;
    int craftScrollOffset = 0;
    std::unordered_map<int, SDL_Texture*> minimapTextures;
    std::unordered_map<int, std::unordered_set<int>> discoveredWarps;
    std::unordered_map<int, SDL_Texture*> partyPortraitTextures;
    std::optional<protocol::CharacterAppearanceCatalog> appearanceCatalog;
    protocol::CharacterAppearanceChoice choice;
    std::vector<protocol::PaperdollLayer> localBaseLayers;
    std::unordered_map<std::string, std::vector<protocol::PaperdollLayer>> cachedCharLayers;
    std::unordered_map<std::string, std::string> cachedCharLayerJson;
    protocol::CharacterListPacket charList;
    int selectedCharIdx = 0;
    bool creatingChar = false;
    std::string newCharName;
    bool nameFocused = false;
    bool nameBoxPublished = false;  // web: the page has been told where the name box is
    int selectedClassIdx = 0;
    std::uint64_t lastPingSentMs = 0;
    state::ClientWatchdog watchdog;
    bool charSyncedOnce = false;
    bool textInputActive = false;
    std::string lastWindowTitle;
    SDL_Texture* previewTex = nullptr;
    std::string previewKey;
    int zoomSetting = 0;
    std::map<std::string, core::GamePrefs> gamePrefs; // by game id; the connected game's live values are the members
    std::uint64_t enemyNearUntilMs = 0;
    int hairIdx = 0;
    float daylight = 1.0f;
    bool nightMode = false;
    bool screenShakeEnabled = true;
    int cameraTilt = 0; // 0 flat, 1 tilted, 2 steep (render::RenderWorldExtras::tilt)
    bool cameraTiltChosen = false; // the player picked cameraTilt; until then the game's `ui.camera` decides
    float cameraTiltCurrent = 0.0f;
    float cameraTiltDragTarget = 0.6f;
    bool cameraTiltDragging = false;
    float cameraYawRad = 0.0f;
    float cameraYawTargetRad = 0.0f;
    bool cameraYawCustomized = false;
    bool autoWalkActive = false;
    bool autoWalkInteract = false;
    int autoWalkMapId = -1;
    float autoWalkTileX = 0.0f;
    float autoWalkTileY = 0.0f;
    float autoWalkLastDist = 0.0f;
    std::uint64_t autoWalkProgressMs = 0;
    bool actionCamEnabled = false;
    bool lockOnCamEnabled = false;
    bool rmbCamDown = false;
    bool rmbCamDragging = false;
    float rmbCamDownX = 0.0f, rmbCamDownY = 0.0f, rmbCamLastX = 0.0f, rmbCamLastY = 0.0f;
    bool mmbCamDown = false;
    bool mmbCamDragging = false;
    float mmbCamDownX = 0.0f, mmbCamDownY = 0.0f, mmbCamLastX = 0.0f, mmbCamLastY = 0.0f;
    std::uint64_t mapTransitionStartMs = 0; // when the player last arrived on a new map (not a seamless step)
    bool mapTransitionPending = false;      // a warp was seen; start the transition when the new map is shown
    bool touchSeen = false; // a finger touched the screen: a phone or tablet, so the tilted view draws less far ground
    std::map<SDL_FingerID, SDL_FPoint> fingers; // fingers on the world view, in screen pixels
    std::map<SDL_FingerID, std::uint64_t> fingerLastMs; // last seen timestamp per finger for stale-touch pruning
    float pinchStartDist = 0.0f; // > 0 while two fingers pinch: their distance when the current zoom step began
    float shakeIntensity = 0.0f;
    float hitStopRemainingSec = 0.0f;
    std::mt19937 rng{20261205u};
    SDL_Gamepad* gamepad = nullptr;
    core::GlyphFamily gamepadFamily = core::GlyphFamily::XBOX;
    bool gamepadActive = false;
    bool rumbleEnabled = true;
    bool tvSafeArea = false;
    bool colorblindPalette = false;
    bool crtOverlay = false;
    bool reducedMotion = false;
    bool highContrast = false;
    bool soundCaptions = false;
    struct SoundCaptionEntry {
        std::string text;
        std::uint64_t createdMs = 0;
    };
    std::deque<SoundCaptionEntry> activeCaptions;
    std::string confirmDeleteCharId;
    std::uint64_t glitchBurstStartMs = 0;
    float screenFlashAlpha = 0.0f;
    std::uint8_t screenFlashR = 255;
    std::uint8_t screenFlashG = 255;
    std::uint8_t screenFlashB = 255;
    std::unordered_set<std::string> liveCorruptedIds;
    float uiScale = 1.0f;
    bool quickChatOpen = false;
    int quickChatIdx = 0;
    int quickChatTab = 0; // 0 = the game's commands, 1 = Quick Chat presets
    bool controllerMenuOpen = false;
    int focusedMenuRow = 0;
    int focusedShopRow = 0;
    int focusedCraftRow = 0;
    int focusedQuestIdx = 0;
    int focusedSkillIdx = 0;
    int focusedCharIdx = 0;
    int focusedAppearanceRow = 0;
    int focusedSocialItem = 0;
    int focusedMarketRow = -1;
    int focusedTradeBtn = 0;
    int focusedStallItem = 0;
    int focusedCreateRow = 0;
    std::uint64_t deleteCharConfirmUntilMs = 0;
    int menuNavDirX = 0;
    int menuNavDirY = 0;
    std::uint64_t menuNavNextRepeatMs = 0;
    bool prevGamepadActiveForWeb = false;
    std::uint64_t gamepadDisconnectUntilMs = 0;
    int focusedDialogueChoice = 0;
    int focusedPluginButton = 0;
    bool gamepadCheatSheetOpen = false;
    int focusedSettingIdx = 0;
    bool prevModalOpen = false;
    std::uint64_t modalOpenMs = 0;
    float footstepTimerSec = 0.0f;
    int lastLocalGrassTileX = -999999;
    int lastLocalGrassTileY = -999999;
    int lastLocalWaterTileX = -999999;
    int lastLocalWaterTileY = -999999;
    std::unordered_map<int, std::uint64_t> skillCooldownTotalMs;
    std::string loginServer = "127.0.0.1:7002";
    bool loginTls = false;
    std::string loginUser = tr("Admin");
    std::string loginPass;
    int loginFocus = 0; // -1 none, 0 server, 1 username, 2 password
    core::ClientLog clientLog;
    bool editorMode = false;
    bool editorStrokeActive = false;
    bool editorStrokeSecondary = false;
    int editorHoverTileX = -1;
    int editorHoverTileY = -1;
    editor::MapEditSession mapEditor;
    editor::EventEditSession eventEditor;
    bool showEventEditor = false;
    editor::ContentFormSession contentEditor;
    bool showContentEditor = false;
    editor::MapEditorUi editorUi;
    std::uint64_t lastMs = 0;
    float moveAccumSec = 0.0f;
    int moveSeq = 0;
    std::vector<std::string> inbox;
    bool running = true;
    int exitAfterFrames = 0;
    int frameCount = 0;
    std::string screenshotPath;
    std::string dumpStatePath;
    std::string dumpUiTelemetryPath;
    std::string weatherOverride;
    int timePermilleOverride = -1;
    int cameraXOverride = -1;
    int cameraYOverride = -1;
    float tiltOverride = -1.0f;
    bool headless = false;
    mutable morgana::ui::UiTelemetryRecorder uiTelemetry;
    bool captureWritten = false;
    bool debugOverlay = false;
    bool debugBounds = false;
    float fpsSmoothed = 60.0f;
    float lastFrameMs = 16.6f;
    std::deque<std::string> recentPackets;
    static constexpr std::size_t kCharNameMax = 20;
    void cycleChoice(std::string& idField, const auto& options, int delta) {
        if (options.empty()) return;
        int cur = 0;
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            if (options[static_cast<std::size_t>(i)].id == idField) { cur = i; break; }
        }
        const int n = static_cast<int>(options.size());
        idField = options[static_cast<std::size_t>(((cur + delta) % n + n) % n)].id;
        applyAppearanceChange();
    }
    std::unordered_map<std::string, std::string> computeAimParams(
        const std::string& token,
        int skillId = 0,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        const float ts = static_cast<float>(std::max(1, map.tileSize));
        const float px = (localTileX + 0.5f) * ts;
        const float py = (localTileY + 0.5f) * ts;
        float aimX = px;
        float aimY = py;
        bool aimed = false;
        if (explicitAimX != nullptr && explicitAimY != nullptr) {
            aimX = *explicitAimX;
            aimY = *explicitAimY;
            aimed = true;
        }

        struct AimCand {
            std::string id;
            float x;
            float y;
            float hpFrac;
        };
        std::vector<AimCand> cands;
        cands.reserve(worldState.npcs.size());
        for (const auto& [nid, ne] : worldState.npcs) {
            if (!isHostileNpc(ne)) continue;
            cands.push_back({
                nid,
                (ne.visX + 0.5f) * ts,
                (ne.visY + 0.5f) * ts,
                static_cast<float>(ne.hp) / static_cast<float>(std::max(1, ne.maxHp))
            });
        }

        const world::ActionSkillSummary* skillDef = nullptr;
        if (skillId > 0) {
            if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
                skillDef = &sit->second;
            }
        }

        if (skillDef && skillDef->groundTarget && !cands.empty()) {
            const float reach = std::max(96.0f, skillDef->maxRangePixels);
            const float rad = std::max(32.0f, skillDef->radiusPixels);
            float bestScore = -1e9f;
            for (const auto& seed : cands) {
                if (std::hypot(seed.x - px, seed.y - py) > reach + rad * 0.5f) continue;
                int count = 0;
                float sumX = 0.0f, sumY = 0.0f;
                for (const auto& m : cands) {
                    if (std::hypot(m.x - seed.x, m.y - seed.y) <= rad) {
                        sumX += m.x;
                        sumY += m.y;
                        ++count;
                    }
                }
                if (count > 0) {
                    const float cx = sumX / static_cast<float>(count);
                    const float cy = sumY / static_cast<float>(count);
                    const float score = static_cast<float>(count) * 100.0f -
                        (std::hypot(cx - px, cy - py) / std::max(1.0f, reach)) * 20.0f;
                    if (score > bestScore) {
                        bestScore = score;
                        aimX = cx;
                        aimY = cy;
                        aimed = true;
                    }
                }
            }
        }

        if (!aimed && !cands.empty()) {
            constexpr float AUTO_RANGE = 224.0f;
            constexpr float LOCK_KEEP = 1.15f;
            float nearestDist = 1e9f;
            for (const auto& c : cands) {
                nearestDist = std::min(nearestDist, std::hypot(c.x - px, c.y - py));
            }
            if (!selectedTargetId.empty()) {
                for (const auto& c : cands) {
                    if (c.id == selectedTargetId) {
                        const float selDist = std::hypot(c.x - px, c.y - py);
                        const bool closeOverride = (nearestDist <= 96.0f && selDist > nearestDist + 48.0f);
                        if (selDist <= AUTO_RANGE * LOCK_KEEP && !closeOverride) {
                            aimX = c.x;
                            aimY = c.y;
                            aimed = true;
                        }
                        break;
                    }
                }
            }
            if (!aimed) {
                float bestVal = -1e9f;
                std::string bestId;
                for (const auto& c : cands) {
                    const float dist = std::hypot(c.x - px, c.y - py);
                    if (dist > AUTO_RANGE) continue;
                    const float nearScore = 100.0f - std::clamp(dist / AUTO_RANGE, 0.0f, 1.0f) * 85.0f;
                    const float val = nearScore + (c.hpFrac < 0.35f ? 6.0f : 0.0f);
                    if (val > bestVal) {
                        bestVal = val;
                        bestId = c.id;
                        aimX = c.x;
                        aimY = c.y;
                        aimed = true;
                    }
                }
                if (aimed) selectedTargetId = bestId;
            }
        }

        if (aimed) {
            const float adx = aimX - px;
            const float ady = aimY - py;
            if (std::abs(adx) > std::abs(ady)) {
                localDir = (adx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
            } else if (std::abs(ady) > 1.0f) {
                localDir = (ady < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
            }
        } else {
            float dx = 0.0f, dy = 0.0f;
            switch (localDir) {
                case protocol::Direction::UP: dy = -1.0f; break;
                case protocol::Direction::DOWN: dy = 1.0f; break;
                case protocol::Direction::LEFT: dx = -1.0f; break;
                case protocol::Direction::RIGHT: dx = 1.0f; break;
                case protocol::Direction::UP_LEFT: dx = -0.7071f; dy = -0.7071f; break;
                case protocol::Direction::UP_RIGHT: dx = 0.7071f; dy = -0.7071f; break;
                case protocol::Direction::DOWN_LEFT: dx = -0.7071f; dy = 0.7071f; break;
                case protocol::Direction::DOWN_RIGHT: dx = 0.7071f; dy = 0.7071f; break;
            }
            aimX += dx * 96.0f;
            aimY += dy * 96.0f;
        }
        return {
            {"token", token},
            {"aimX", std::to_string(static_cast<int>(std::round(aimX)))},
            {"aimY", std::to_string(static_cast<int>(std::round(aimY)))}
        };
    }
    void triggerAttack(
        std::uint64_t nowMs,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        if (screen != ClientScreen::IN_WORLD) return;
        const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL);
        if (newSwing) {
            attackStartMs = nowMs;
            if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
        }
        attackUntilMs = std::max(attackUntilMs, nowMs + 390);
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            if (game.actionCombat) {
                if (const auto* wset = activeWeaponSet(); wset != nullptr && !wset->entries.empty()) {
                    ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
                        "input", computeAimParams(wset->entries[0].input, wset->entries[0].skillId, explicitAimX, explicitAimY)
                    }));
                    return;
                }
            }
            ws.sendText(protocol::encodeClientJson(protocol::AttackPacket{}));
        }
    }
    void triggerActionToken(
        const std::string& token,
        std::uint64_t nowMs,
        int skillId = 0,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        if (screen != ClientScreen::IN_WORLD || token.empty()) return;
        int resolvedSkillId = skillId;
        if (resolvedSkillId == 0) {
            if (const auto* wset = activeWeaponSet(); wset != nullptr) {
                for (const auto& entry : wset->entries) {
                    if (entry.input == token) {
                        resolvedSkillId = entry.skillId;
                        break;
                    }
                }
            }
            if (resolvedSkillId == 0 && (token == "F" || token == "ULT") && worldState.equippedUltimateSkillId > 0) {
                resolvedSkillId = worldState.equippedUltimateSkillId;
            }
        }
        if (resolvedSkillId > 0 && !isActionSkillUnlocked(resolvedSkillId)) {
            return;
        }
        const bool isDodge = (token == "SPACE");
        if (isDodge && resolvedSkillId == 0) {
            return;
        }
        if (!isDodge) {
            const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL);
            if (newSwing) {
                attackStartMs = nowMs;
                if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
            }
            attackUntilMs = std::max(attackUntilMs, nowMs + 390);
        }
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
                "input", computeAimParams(token, resolvedSkillId, explicitAimX, explicitAimY)
            }));
        }
    }
    struct SkillBarSlot {
        int skillId = 0;
        std::string token;
        bool gear = false;
    };
    bool musicOverrideActive = false;
    std::string musicOverrideTrack;
    bool ambientOverrideActive = false;
    std::string ambientOverrideTrack;
    int lastAudioRegionTileX = -999;
    int lastAudioRegionTileY = -999;
    /** The desktop button dock, by Menu entry. */
    static constexpr const char* kDockEntries[7] = {"items", "status", "quests", "skills", "map", "social", "settings"};
    static constexpr const char* kQuickChatPresets[6] = {
        N_("Hello!"), N_("Thanks!"), N_("Follow me"), N_("Help!"), N_("Ready!"), N_("Wait a sec")
    };
    std::string languageSetting;
    world::GameMetadata rawGame;
    std::string engineFontPath;
    std::string engineLangDir;
    static constexpr const char* kChatChannels[4] = {"MAP", "GLOBAL", "PARTY", "GUILD"};
    struct QuickSlotInfo {
        std::string type;
        int targetId = 0;
        int iconId = 0;
        int count = -1;
        int cdSec = 0;
    };
    std::vector<ui::HudPanelLayout> customHudLayout;
    float hudUnitFrameExtra = 0.0f;

    // --- Member method declarations ---
    void cancelAutoWalk();
    void faceToward(float targetTileX, float targetTileY);
    void beginCameraTiltDrag();
    void endCameraTiltDrag();
    static std::string captionForSoundId(const std::string& snd);
    void recordPacket(const char* dir, const std::string& rawJson);
    void writeStateDump() const;
    void writeScreenshot() const;
    void drawDebugBoundsOverlay(int sw, int sh) const;
    void drawDebugOverlayPanel(int sw, int sh) const;
    void clearPreview();
    void clearMinimap();
    void invalidateMinimapFor(int mapId);
    bool portraitTouchLayout(int sw, int sh) const;
    SDL_FRect minimapBoxRect(int sw, int sh) const;
    SDL_Texture* ensureMinimapFor(const world::MapDefinition& m);
    void syncWindowTitle();
    static bool isCharNameChar(char ch);
    void setCharName(const std::string& text);
    void appendCharName(const std::string& text);
    void focusNameBox(const SDL_FRect& box);
    void blurNameBox();
    void startCreating();
    void stopCreating();
    void cycleCreateRow(int row, int delta);
    std::pair<std::string, std::string> createRowText(int row) const;
    void sendCreateCharacter();
    void sendChooseSelected();
    void sendDeleteSelected();
    void randomizeAppearance();
    void applyAppearanceChange();
    int localVitalCur(const std::string& id) const;
    render::NameKind npcNameKind(const state::NpcEntity& ne) const;
    int npcLevel(const state::NpcEntity& ne) const;
    bool isHostileNpc(const state::NpcEntity& ne) const;
    bool isHostileKind(const state::NpcEntity& ne) const;
    /** A map that is not a safe zone. What that means for the controls is the game's to say: see the next ones. */
    bool onCombatMap() const;
    void updateEnemyNear(std::uint64_t nowMs);
    bool fightingAllowed() const;
    bool chatAllowedHere() const;
    bool minimapShown() const;
    bool menuEntryShown(const std::string& id) const;
    int companionsNear() const;
    bool commandWheelShown() const;
    std::string commandWheelBadge() const;
    void sendWheelCommand(int index);
    void sendQuickChatRow(int index);
    void cycleCameraTilt();
    core::GamePrefs currentGamePrefs() const;
    void applyGamePrefs();
    void publishGameUi() const;
    static std::pair<int, int> facingStep(protocol::Direction dir);
    std::string touchContextAction() const;
    void runHudButton(int index);
    std::vector<int> visibleKeyboundHudButtons() const;
    const ui::HudButtonDef* findEscapeHudButton() const;
    std::string attackSoundForEquippedWeapon() const;
    std::string equippedWeaponType() const;
    int weaponProficiencyLevel(const std::string& weaponType) const;
    int equipmentProficiencyLevel(const std::string& catId) const;
    bool isActionSkillUnlocked(int skillId) const;
    std::vector<world::WeaponSetEntry> unlockedActionEntries(const world::WeaponSetSummary* wset) const;
    bool screenToWorldPx(float mx, float my, int sw, int sh, float& outWorldX, float& outWorldY) const;
    const world::WeaponSetSummary* activeWeaponSet() const;
    std::string displayActionKey(const std::string& token, bool compact) const;
    static std::string displayTouchActionLabel(const std::string& token);
    static bool isEquippableItem(const world::ItemSummary& item);
    bool classReqSatisfied(const world::ItemSummary& item) const;
    bool canLocalEquip(const world::ItemSummary& item) const;
    std::vector<world::EquipmentSlotDef> activeEquipSlots() const;
    std::vector<int> gearSkillIds(const world::WeaponSetSummary* wset) const;
    std::array<SkillBarSlot, 5> skillBarSlots() const;
    void triggerGearSkill(int skillId, std::uint64_t nowMs);
    void triggerActionSkillIndex(int idx, std::uint64_t nowMs);
    void toggleSkills();
    void assignSkillSlot(int slotIdx, int entryIdx);
    void emitWatchdogAlerts(const std::vector<state::WatchdogAlert>& alerts, std::uint64_t nowMs);
    void sendPluginAction(const std::string& windowId, const std::string& actionId);
    void triggerInteract();
    void selectFirstInventorySlotOnPage();
    void toggleInventory();
    void toggleCharacter();
    void toggleQuests();
    static core::GamepadButton sdlButtonToCore(Uint8 btn);
    static bool isCoreButtonHeld(SDL_Gamepad* pad, core::GamepadButton btn, float triggerThreshold);
    core::GlyphFamily effectiveGlyphFamily() const;
    void toggleSettings();
    void toggleAppearance();
    void toggleWorldMap();
    void toggleSocial();
    std::string selectedTargetPlayerName() const;
    std::string resolveNpcName(const std::string& rawName, int npcId) const;
    int resolveNpcSprite(int rawSpriteId, int npcId) const;
    render::AuraStyle npcAura(int npcId) const;
    void toggleMarket();
    void requestTradeWithTarget();
    void setCatalog(world::ContentCatalog catalog);
    void setGame(world::GameMetadata metadata);
    void clearGameContent();
    bool loadLocalContent(int mapId);
    std::string resolveActiveMusicTrack() const;
    std::string resolveAmbientTrack() const;
    void syncRegionAudio(float fadeSec = 1.2f);
    void spawnGrassRustleFx(float tileX, float tileY, const world::MapCell& cell);
    void spawnWaterSplashFx(float tileX, float tileY, const world::MapCell& cell);
    std::string surfaceTagAt(int tx, int ty) const;
    void reloadArt();
    void useServerArt(const nlohmann::json& manifest, const std::string& baseUrl, bool batching);
    void pumpAssets();
    void persistCache();
    void applyArtUpdate(const protocol::GameArtUpdatedPacket& update);
    void drawAssetProgress();
    void applyContent(const protocol::ServerPacket& pkt);
    bool showActiveMap();
    void resetSessionUi();
    void logout();
    void connectOnline(const std::string& spec, bool useTls, const std::string& user, const std::string& pass);
    void startOffline();
    void toggleCrafting();
    static core::GlyphFamily detectGamepadFamily(SDL_Gamepad* pad);
    void triggerRumble(Uint16 lowFreq, Uint16 highFreq, Uint32 durationMs);
    void cycleHostileTarget();
    void triggerUnstuck();
    bool closeActiveModal();
    /** The Menu as this game wants it: the phone drawer, or with [controller] the longer controller list. */
    std::vector<ui::TouchMenuRow> buildMenuRows(bool controller) const;
    std::vector<ui::TouchMenuRow> buildControllerMenuRows() const;
    void activateControllerMenuRow(const ui::TouchMenuRow& row);
    static std::string systemLanguage();
    std::string effectiveLanguage() const;
    std::string currentLanguageName() const;
    static std::optional<std::string> readTextFile(const std::string& path);
    void loadEngineLanguages();
    void reloadGameLanguages();
    static std::vector<std::string> systemFallbackFonts(const std::string& lang);
    void rebuildFonts();
    void applyLanguage(bool force = false);
    void cycleLanguage();
    void savePersistedSettings() const;
    void loadPersistedSettings();
    static std::string trimCopy(const std::string& v);
    void submitLogin();
    void saveEditedMapToServer();
    void saveEditedMapLocal();
    void openOrCreateEventAtTile(int targetMapId, int tx, int ty);
    void createNewCommonEvent();
    void saveEditedEventToServer();
    void saveEditedEventLocal();
    void testEditedEventOnServer();
    void selectContentRecord(editor::ContentKind kind, int id);
    void createContentRecord(editor::ContentKind kind);
    void duplicateContentRecord();
    void saveEditedContentToServer();
    void saveEditedContentLocal();
    bool toggleMute();
    void sendChatMessage(const std::string& msg);
    QuickSlotInfo resolveQuickSlot(int slotIndex, std::uint64_t nowMs) const;
    void activateHotbarSlot(int index, std::uint64_t nowMs);
    ui::HudSourceState customHudState() const;
    float sceneDaylight(std::uint64_t nowMs) const;
    void runHudAction(const std::string& action, std::uint64_t nowMs);
    bool handleChatTap(float mx, float my);
    bool tapCustomHud(float x, float y);
    bool runHudKey(SDL_Keycode key, std::uint64_t nowMs);
    void chooseDialogue(int choiceIndex);
    void tick();
    void shutdown();
    float tf_createColX(TickFrame& tf, int row) const;
    float tf_createRowY(TickFrame& tf, int row) const;
    SDL_FRect tf_createPrevRect(TickFrame& tf, int row) const;
    SDL_FRect tf_createNextRect(TickFrame& tf, int row) const;
    SDL_FRect tf_createPreviewRect(TickFrame& tf, float cellW, float cellH) const;
    SDL_FRect tf_dlgChoiceRect(TickFrame& tf, int i) const;
    std::vector<ShopSellEntry> tf_buildSellableEntries(TickFrame& tf, int shopCurrencyId, int sellRatePercent) const;
    SDL_FRect tf_dockSlotRect(TickFrame& tf, int i) const;
    SDL_FRect tf_hotbarSlotRect(TickFrame& tf, int idx) const;
    std::pair<std::string, int> tf_dockSkill(TickFrame& tf, int i) const;
    GateUiLayout tf_layoutGateUi(TickFrame& tf, const protocol::PluginWindowDto& pw) const;
    ForgeUiLayout tf_layoutForgeUi(TickFrame& tf, const protocol::PluginWindowDto& pw) const;
    std::vector<const world::RecipeSummary*> tf_filteredRecipes(TickFrame& tf) const;
    void tf_wrapTipLines(TickFrame& tf, const std::string& text, std::vector<HoverTipLine>& out, Uint8 r, Uint8 g, Uint8 b, std::size_t maxChars = 34, int maxLines = 4) const;
    void tf_populateItemTip(TickFrame& tf, const world::ItemSummary& def, const protocol::InventorySlot* inst, int priceOverride = 0, bool compareEquipped = false) const;
    void tickNetwork(TickFrame& tf);
    void tickComputeLayout(TickFrame& tf);
    bool tickHandleWorldTap(TickFrame& tf, float mx, float my, bool fromMouse);
    bool tickHandleWorldTapRest(TickFrame& tf, float mx, float my, bool fromMouse);
    void tickHandleLoginTap(TickFrame& tf, float mx, float my);
    void tickHandleCharSelectTap(TickFrame& tf, float mx, float my);
    void tickHandleLoginGamepad(TickFrame& tf, Uint8 btn);
    void tickHandleCharSelectGamepad(TickFrame& tf, Uint8 btn);
    void tickHandleWorldGamepad(TickFrame& tf, Uint8 btn);
    void tickHandleWorldGamepadRest(TickFrame& tf, Uint8 btn);
    void tickPollEvents(TickFrame& tf);
    void tickHandleEventRest(TickFrame& tf, const SDL_Event& ev);
    void tickSimStep(TickFrame& tf);
    void tickRenderMenus(TickFrame& tf);
    void tickRenderWorld(TickFrame& tf);
    void tickRenderHud(TickFrame& tf);
    void tickRenderChatCustom(TickFrame& tf);
    void tickRenderInvChar(TickFrame& tf);
    void tickRenderShopBag(TickFrame& tf);
    void tickRenderShop(TickFrame& tf);
    void tickRenderMinimap(TickFrame& tf);
    void tickRenderModalsA(TickFrame& tf);
    void tickRenderModalsB(TickFrame& tf);
    void tickRenderTradeStall(TickFrame& tf);
    void tickRenderPluginGate(TickFrame& tf); void tickRenderPluginRich(TickFrame& tf);
    void tickRenderBars(TickFrame& tf);
    void tickRenderTouchUi(TickFrame& tf);
    void tickRenderOverlays(TickFrame& tf);
    void tickRenderEditors(TickFrame& tf);
};
