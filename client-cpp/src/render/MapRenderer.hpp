#pragma once

#include "render/WorldFx.hpp"

#include <functional>

#include "assets/AssetStore.hpp"
#include "protocol/Packets.hpp"
#include "render/FontRenderer.hpp"
#include "render/GpuShaderPass.hpp"
#include "render/GridProjection.hpp"
#include "render/PaperdollComposer.hpp"
#include "render/StandingProps.hpp"
#include "render/WallRoofs.hpp"
#include "render/TiltProjection.hpp"
#include "render/VisibilityFog.hpp"
#include "state/WorldState.hpp"
#include "world/MapData.hpp"
#include "world/TileStandees.hpp"
#include "world/WorldObjectSprites.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace morgana::render {

/** Who a name over a character belongs to: picks its colour and how readily it gives way to others. */
enum class NameKind : unsigned char { OTHER_PLAYER, SELF, PARTY, HOSTILE, FRIENDLY };

struct FlatRenderCtx;
struct FlatPendingName;
struct FlatPendingOverlay;

struct RenderEntity {
    std::string id;
    std::string name;
    int spriteId = 1;
    float tileX = 0.0f;
    float tileY = 0.0f;
    protocol::Direction direction = protocol::Direction::DOWN;
    bool moving = false;
    bool attacking = false;
    int hp = 100;
    int maxHp = 100;
    std::vector<protocol::PaperdollLayer> paperdollLayers;
    std::string speechBubble;
    bool isGhost = false;
    float castProgress = -1.0f;
    std::uint64_t attackStartMs = 0;
    bool pickingUp = false;
    std::uint64_t pickupStartMs = 0;
    float hitFlash = 0.0f;
    std::string questMarker;
    NameKind nameKind = NameKind::OTHER_PLAYER;
    /** A ground light drawn under it (an NPC's `aura`); kind NONE for none. */
    AuraStyle aura;
    bool corrupted = false;
    float hitRecoilX = 0.0f;
    float hitRecoilY = 0.0f;
    int zLevel = 0;
    float altitudePx = 0.0f;
    int footprintWidth = 1;
    int footprintHeight = 1;
};

struct NeighborMapDraw {
    const world::MapDefinition* map = nullptr;
    int dx = 0;
    int dy = 0;
};

struct RenderWorldExtras {
    const std::vector<protocol::GroundItem>* groundItems = nullptr;
    const std::unordered_map<std::string, protocol::MapProjectile>* projectiles = nullptr;
    const std::vector<state::FloatingTextEntry>* floatingTexts = nullptr;
    const std::vector<state::ParticleEntry>* particles = nullptr;
    const std::vector<state::BossTelegraphEntry>* bossTelegraphs = nullptr;
    const std::vector<state::SkillEffectEntry>* skillEffects = nullptr;
    const std::vector<protocol::HealthOrb>* healthOrbs = nullptr;
    const std::unordered_map<std::string, protocol::MapResourceState>* resources = nullptr;
    const std::vector<state::ActiveAnimationEntry>* activeAnimations = nullptr;
    const std::unordered_map<int, world::AnimationSummary>* animationCatalog = nullptr;
    const std::unordered_map<std::string, protocol::WorldObject>* worldObjects = nullptr;
    const std::vector<protocol::QuestGuide>* questGuides = nullptr;
    std::string selectedTargetId;
    const FontRenderer* font = nullptr;
    const std::vector<NeighborMapDraw>* neighborMaps = nullptr;
    const std::unordered_map<int, world::ItemSummary>* itemCatalog = nullptr;
    bool hasFocusEntity = false;
    float focusTileX = 0.0f;
    float focusTileY = 0.0f;
    int focusZLevel = 0;
    /** Camera tilt, 0 (flat, top-down) to 1 (strong): the ground is drawn as a plane leaning away, characters stay upright. */
    float tilt = 0.0f;
    /** How strongly the tilted view shrinks with distance: 1 a wide lens, 0 none (parallel lines stay parallel, like an isometric picture). */
    float perspective = 1.0f;
    /** Colour behind an outdoor map's edge in the tilted view (`#RRGGBB`); null or empty shows the sky and empty space. */
    const std::string* backdropHex = nullptr;
    /** Camera yaw in radians around the focus (0 = North at top). */
    float cameraYawRad = 0.0f;
    /** The game's opening yaw (`ui.cameraYawDeg`), which standees' first pictures are drawn for. */
    float cameraOpenYawRad = 0.0f;
    /** Phones: the tilted view's off-screen pictures are kept smaller (less far ground is drawn) to save fill rate. */
    bool lowQuality = false;
    /** Names of others shown within this many tiles of the focus (game.json `ui.nameRangeTiles`); 0 = every name. */
    int nameRangeTiles = 0;
    bool colorblindPalette = false;
    bool highContrast = false;
    bool reducedMotion = false;
    /** How world objects look (kind sprites, crop stages); null draws every object as a placeholder box. */
    const world::WorldObjectSprites* objectSprites = nullptr;
    /** Tileset pictures that stand up facing the camera (`standeeBasePx`); null for none. */
    const world::TileStandees* standees = nullptr;
    /** The server's world tick now, for crop stages. */
    long long worldTick = 0;
    /** Optional callout label (e.g. "[G] REWRITE") shown over weakened corrupted entities; empty disables it. */
    std::string rewriteCallout;
    /** Optional set of safe-zone map IDs used to classify exit/return warps vs. deeper-floor stairs. */
    const std::unordered_set<int>* safeZoneMapIds = nullptr;
    /** Ground target tile highlight (drawn on the ground plane in both flat and tilted cameras). */
    bool showTileCursor = false;
    int cursorTileX = 0;
    int cursorTileY = 0;
    /** 0 = tillable/plantable (green), 1 = needs water (blue), 2 = ready/interactable (gold), 3 = blocked (red). */
    int cursorTone = 0;
    /** 2D shadowcast fog-of-war settings (computed from `game.json` `exploration` section). */
    bool losFogEnabled = false;
    int losVisionRadius = 8;
    bool losHideEntities = false;
    bool losShroudMemory = true;
    /** Tactical tile highlights and multi-unit selection rings. */
    const std::vector<state::TileHighlightEntry>* tileHighlights = nullptr;
    const std::unordered_set<std::string>* selectedEntityIds = nullptr;
    /** Lightweight swarm entities (`s_swarm`). */
    const std::vector<protocol::SwarmEntityDto>* swarmEntities = nullptr;
    /** Optional progressive GPU lighting, 2D raycast shadows, bloom, and water reflections. */
    const world::LightingProfile* lighting = nullptr;
};


/**
 * Renders a Morgana Engine map (GROUND -> MASK_1 -> MASK_2 -> Y-sorted Entities -> FRINGE_1 -> FRINGE_2)
 * with integer WorldZoom, pixel-snapped camera, animated water, ground shadows, HP bars,
 * composited Paperdoll v2 characters, NPCs, and day/night ambient tinting.
 */
class MapRenderer {
public:
    explicit MapRenderer(assets::AssetStore& assets);
    ~MapRenderer();

    void invalidateCharacterCache();
    /** Drops every texture built from game art, after the art has changed. */
    void clearArtCache();

    void render(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        const world::SpriteProfile& spriteProfile,
        float camCenterTileX,
        float camCenterTileY,
        const std::vector<RenderEntity>& entities,
        int screenWidth,
        int screenHeight,
        float zoomScale,
        std::uint64_t nowMs,
        float daylight = 1.0f,
        const RenderWorldExtras& extras = {}
    );

    /**
     * When the last frame was drawn with the camera tilted: the world pixel under screen point (sx, sy), so clicks and
     * taps land where the player sees them. False when the camera was flat (use the flat mapping) or above the horizon.
     */
    bool tiltedScreenToWorld(float sx, float sy, float& worldX, float& worldY) const;
    /** Projects a world-pixel point from the last rendered frame into screen pixels and local scale (flat or tilted). */
    bool worldToScreen(float worldX, float worldY, float& outSx, float& outSy, float& outScale) const;
    bool lastFrameTilted() const { return lastTilted_; }
    bool lastFrameProjected() const { return lastProjection_ != MapProjection::ORTHOGONAL; }
    bool projectedScreenToWorld(float sx, float sy, float& worldX, float& worldY) const;

private:
    static constexpr unsigned kStageGround = 1u;   // tile layers under entities, ground items, objects
    static constexpr unsigned kStageEntities = 2u; // the Y-sorted characters and monsters
    static constexpr unsigned kStageOverlay = 4u;  // fringe layers, effects, text, weather, light
    static constexpr unsigned kStageAll = 7u;
    static constexpr float kZLevelLiftTiles = 1.75f;

    /** The top-down picture, or some of its [stages]; with [proj], entities are placed and scaled by it. */
    void renderFlat(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        const world::SpriteProfile& spriteProfile,
        float camCenterTileX,
        float camCenterTileY,
        const std::vector<RenderEntity>& entities,
        int screenWidth,
        int screenHeight,
        float zoomScale,
        std::uint64_t nowMs,
        float daylight,
        const RenderWorldExtras& extras,
        unsigned stages,
        const TiltProjection* proj,
        bool clampCamera,
        float* outCamX,
        float* outCamY
    );
    void renderFlatGround(const FlatRenderCtx& ctx);
    void renderProjected(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        const world::SpriteProfile& spriteProfile,
        MapProjection mode,
        float camCenterTileX,
        float camCenterTileY,
        const std::vector<RenderEntity>& entities,
        int screenWidth,
        int screenHeight,
        float zoomScale,
        std::uint64_t nowMs,
        float daylight,
        const RenderWorldExtras& extras
    );
    void renderFlatEntities(const FlatRenderCtx& ctx, int minZ, int maxZ, bool includeCards);
    void renderSwarmEntities(const FlatRenderCtx& ctx);
    void renderFlatEntityUi(
        const FlatRenderCtx& ctx,
        const std::vector<FlatPendingName>& names,
        const std::vector<FlatPendingOverlay>& overlays,
        float baseScaleX,
        float baseScaleY
    );
    void renderFlatOverlayFx(const FlatRenderCtx& ctx);
    void renderFlatLighting(const FlatRenderCtx& ctx);
    void drawParallaxLayers(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        float camX,
        float camY,
        int screenWidth,
        int screenHeight,
        std::uint64_t nowMs,
        bool above
    );

    /**
     * Draws [texture] (a flat picture [w] x [h]) on the screen through [proj], as a mesh of strips; ground [farDepth]
     * flat pixels ahead of the focus and beyond is drawn [farShade] darker (0 = no shading).
     */
    void drawWarped(SDL_Renderer* renderer, SDL_Texture* texture, float w, float h, const TiltProjection& proj,
                    float farShade = 0.0f, float farDepth = 1.0f);
    SDL_Texture* ensureTarget(SDL_Renderer* renderer, SDL_Texture*& tex, int w, int h);

    void drawLayerPass(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        world::MapLayer layer,
        int x0,
        int x1,
        int y0,
        int y1,
        float camX,
        float camY,
        float scale,
        std::uint64_t nowMs,
        bool fadeNearFocus = false,
        float focusTileX = 0.0f,
        float focusTileY = 0.0f
    );

    /** The tile [tile] shows at [nowMs]: its texture and source rectangle; null when its tileset is missing. */
    SDL_Texture* sheetSource(const world::TileRef& tile, float ts, std::uint64_t nowMs, SDL_FRect& src);
    /** [sheetSource] for a tile that is drawn in its cell; null for a standee, which [drawStandee] draws whole. */
    SDL_Texture* tileSource(const world::TileRef& tile, float ts, std::uint64_t nowMs, SDL_FRect& src);

    /** Standees (tileset pictures facing the camera, [world::TileStandees]) placed on maps and by world objects. */
    struct StandeeCell { int x; int y; world::TileRef tile; };
    struct StandeeDraw {
        world::TileRef tile;
        SDL_FRect src{};     // its size on the sheet (the position comes from the tile's animation)
        SDL_FRect dst{};
        float camY = 0.0f;   // back-to-front key, the same as the characters'
        float alpha = 1.0f;
        int tileX = 0, tileY = 0;
    };
    const std::vector<StandeeCell>& standeeCellsOf(const world::MapDefinition& map);
    /** Where a standee on flat screen point ([flatX], [flatY]) is drawn, with the camera [proj] (null = flat). */
    static SDL_FRect standeeRect(const TiltProjection* proj, const world::TileStandee& s, float flatX, float flatY, float ts, float scale);
    /** Collects this frame's standees back to front, and steps the fade of those that hide your character. */
    void prepareStandees(const FlatRenderCtx& ctx);
    /** Draws the prepared standees up to [untilCamY]; [before] draws the other upright things up to a depth. */
    void drawStandeesUntil(const FlatRenderCtx& ctx, float untilCamY, const std::function<void(float)>& before);
    void drawStandee(SDL_Renderer* renderer, const StandeeDraw& d, float ts, std::uint64_t nowMs);

    /**
     * Tilted camera: the standing tiles of [map] (see [StandingProps]) in view, drawn as upright cards. The ones whose
     * ground line is at or before flat world y [untilWorldY] and not drawn yet are drawn now, so characters behind a
     * prop are covered by it and those in front are not.
     */
    struct StandingCard { int x; int y; int anchor; std::uint8_t flags; };
    /**
     * Draws the glowing pixels of [tile] (the game's `tilesets/<id>_glow.png`) over it at [dst], additively, pulsing per
     * world tile ([wx], [wy]) and with a one-pixel halo unless on a phone; nothing when the tile has no glow.
     */
    void drawTileGlow(SDL_Renderer* renderer, const world::TileRef& tile, const SDL_FRect& src, const SDL_FRect& dst, float ts,
                      std::uint64_t nowMs, int wx, int wy, float alpha = 1.0f);

    /**
     * The screen rectangle of standing card [c] (snapped, so neighbouring cards meet); false when it has no area. Only for
     * prop cards (footprint, canopy, warp and elevated-prop cards), not walls or decks.
     */
    bool standingCardRect(const world::MapDefinition& map, const TiltProjection& proj, const StandingCard& c,
                          float camX, float camY, float scale, SDL_FRect& out) const;
    /**
     * Once a frame, tilted: which standing props hide the focus character (its sprite is behind one of their cards on
     * screen), and steps each prop's see-through fade toward [kPropFadeAlpha] while it hides them, back to opaque after.
     */
    void updatePropFades(const world::MapDefinition& map, const TiltProjection& proj, int x0, int x1, int y0, int y1,
                         float camX, float camY, float scale, std::uint64_t nowMs, const RenderWorldExtras& extras);
    /** The current fade of the prop standing on cell ([x], [y]): 1 opaque, down to [kPropFadeAlpha]. */
    float propAlphaAt(int x, int y) const;
    /** True if the standing prop at ([x], [y]) spans 3+ tiles horizontally (e.g. a long fence) and should stay world-aligned. */
    bool isWideStandingProp(int x, int y) const;
    /** Vertical lift (in tiles) for an entity or focus box at continuous tile coords ([fx], [fy]) and [zLevel]. */
    float surfaceLiftTiles(const world::MapDefinition& map, float fx, float fy, int zLevel) const;

    void drawStandingCards(SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
                           const std::vector<StandingCard>& cards, std::size_t& next, float untilWorldY,
                           float camX, float camY, float scale, std::uint64_t nowMs, const RenderWorldExtras& extras);
    void prepareTiltedProjectiles(const world::MapDefinition& map, const TiltProjection& proj,
                                  float camX, float camY, float scale, const RenderWorldExtras& extras);
    void drawTiltedProjectilesUntil(SDL_Renderer* renderer, float ts, float untilCamY);
    void drawElevatedCanopy(SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
                            int x0, int x1, int y0, int y1, float camX, float camY, float scale,
                            std::uint64_t nowMs, const RenderWorldExtras& extras);

    /**
     * Tilted: the shadows standing props and wall faces cast on the ground (the map's `grade` light), plus a soft contact
     * shadow under each prop's footprint, for the cells of the [fw] x [fh] flat picture at camera ([camX], [camY]).
     */
    void drawCastShadows(SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj, float camX,
                         float camY, float scale, int fw, int fh, std::uint64_t nowMs);
    void drawSunbeams(SDL_Renderer* renderer, const world::MapDefinition& map, float w, float h, std::uint64_t nowMs,
                      float daylight, bool reducedMotion) const;
    void drawDioramaFocus(SDL_Renderer* renderer, const world::MapDefinition& map, float w, float h) const;
    void drawForegroundParallaxMotes(SDL_Renderer* renderer, const world::MapDefinition& map, float camX, float camY,
                                     float w, float h, std::uint64_t nowMs, float daylight, bool reducedMotion) const;

    /** The map's own ambient particles (`motes`) over a [w] x [h] screen, [px] screen pixels to a world pixel; false if it has none. */
    bool drawMapMotes(SDL_Renderer* renderer, const world::MapDefinition& map, float w, float h, std::uint64_t nowMs, float px);

    /** Floating combat text, drawn upright over where [toScreen] puts a character's feet (screen pixels, scale k). */
    void drawFloatingTexts(SDL_Renderer* renderer, const world::MapDefinition& map, const world::SpriteProfile& spriteProfile,
                           const RenderWorldExtras& extras,
                           const std::function<void(float worldX, float worldY, float& sx, float& sy, float& k)>& toScreen);

    /** Quest guide markers (on screen) and edge arrows (off screen), with [toScreen] from world pixels to the screen. */
    void drawQuestGuides(SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
                         float screenW, float screenH, float playerPx, float playerPy, float ts, std::uint64_t nowMs,
                         const std::function<void(float worldX, float worldY, float& sx, float& sy)>& toScreen);

    /** Upright in-world EXIT (cyan) vs DEEPER (gold) stair/warp markers on combat maps. */
    void drawWarpMarkers(SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
                         float focusPx, float focusPy, float ts, std::uint64_t nowMs,
                         const std::function<void(float worldX, float worldY, float& sx, float& sy)>& toScreen);

    void updateTallGrassRustle(const world::MapDefinition& map, const std::vector<RenderEntity>& entities, std::uint64_t nowMs);
    float computeTallGrassSwayPx(int tx, int ty, float swayStrength, std::uint64_t nowMs, bool reducedMotion) const;
    void drawTallGrassBlades(
        SDL_Renderer* renderer, const world::MapCell& cell, int tx, int ty, int rowPart,
        float camX, float camY, float scale, float ts, std::uint64_t nowMs,
        bool reducedMotion, const TiltProjection* proj
    ) const;
    void drawShallowWaterSurface(
        SDL_Renderer* renderer, const world::MapCell& cell, int tx, int ty, int pass,
        float camX, float camY, float scale, float ts, std::uint64_t nowMs,
        bool reducedMotion, const TiltProjection* proj
    ) const;

    void ensureShadowTexture(SDL_Renderer* renderer);
    void ensureTargetReticleTexture(SDL_Renderer* renderer);
    void ensureGlowTexture(SDL_Renderer* renderer);

    SDL_Texture* getOrComposeEntityFrame(
        const world::SpriteProfile& profile,
        const RenderEntity& entity,
        int column,
        protocol::Direction cardinalDir
    );

    assets::AssetStore& assets_;
    SDL_Texture* shadowTexture_ = nullptr;
    SDL_Texture* targetReticleTexture_ = nullptr;
    SDL_Texture* glowTexture_ = nullptr;
    /** Glowing tiles get a halo (four more draws) unless the client is on a touch device (extras.lowQuality). */
    bool tileGlowHalo_ = true;
    bool lastTilted_ = false;
    MapProjection lastProjection_ = MapProjection::ORTHOGONAL;
    float lastProjCamX_ = 0.0f, lastProjCamY_ = 0.0f, lastProjScale_ = 1.0f, lastProjTileSize_ = 32.0f;
    TiltProjection lastProj_;
    float lastCamX_ = 0.0f, lastCamY_ = 0.0f, lastScale_ = 1.0f;
    float lastFlatCamX_ = 0.0f, lastFlatCamY_ = 0.0f, lastFlatScale_ = 1.0f;
    SDL_Texture* tiltGround_ = nullptr;  // the flat ground, for the tilted camera
    SDL_Texture* tiltOverlay_ = nullptr; // the flat overlay (fringe, effects), for the tilted camera
    // Tilted camera only: the map whose standing tiles are drawn upright this frame (null otherwise).
    const world::MapDefinition* standingMap_ = nullptr;
    StandingProps standing_;
    std::optional<world::TileRef> standingWallTopTile_;
    std::optional<world::TileRef> standingWallFaceTile_;
    std::optional<world::TileRef> standingWallFaceBaseTile_;
    WallRoofs wallRoofs_; // of the same map and revision as [standing_]
    bool isFaceTexturedWallCell(const world::MapDefinition& map, int wx, int wy) const;
    const world::TileStandees* standees_ = nullptr; // this frame's
    struct StandeeCells { int revision = -1; const void* cellsPtr = nullptr; int version = -1; std::vector<StandeeCell> cells; };
    std::unordered_map<int, StandeeCells> standeeCells_; // by map id
    std::vector<StandeeDraw> standeeDraws_;
    std::size_t nextStandee_ = 0;
    std::unordered_map<std::uint64_t, float> standeeFade_; // see-through ones by cell: alpha
    std::uint64_t standeeFadeMs_ = 0;
    int standingStandees_ = -1; // the standees version [standing_] was worked out with
    int standingMapId_ = -1;
    int standingRevision_ = -1;
    const void* standingCells_ = nullptr;
    /**
     * Per cell, which prop its standing card belongs to (cards that touch and stand on the same row are one prop, so a
     * whole house fades at once), or -1. Rebuilt with [standing_].
     */
    std::vector<int> propId_;
    std::vector<bool> propIsLarge_;         // indexed by propId: true if width >= 4 or height >= 4
    std::vector<int> propSpanX_;            // indexed by propId: horizontal tile span (maxX - minX + 1)
    std::vector<float> propCenterX_;        // mean (x + 0.5f) per propId for cohesive billboarding
    std::unordered_map<int, float> propFade_; // props now (or still) see-through: id -> alpha, 1 opaque
    std::unordered_map<int, float> cellFade_; // per-cell fade alpha for large props (key: y * width + x)
    std::uint64_t propFadeMs_ = 0;
    static constexpr float kPropFadeAlpha = 0.4f;
    static constexpr float kPropFadeMs = 150.0f;
    /** A tile-sized picture a see-through cell's layers are drawn into first, so the cell fades as one. */
    SDL_Texture* cellCompose_ = nullptr;
    int cellComposeSize_ = 0;
    std::unordered_map<std::string, SDL_Texture*> entityFrameCache_;
    std::unordered_map<int, SDL_Texture*> plainSpriteTextures_;
    int grassMapId_ = -1;
    std::unordered_map<std::string, std::pair<int, int>> entityLastTile_;
    std::unordered_map<std::uint64_t, std::uint64_t> grassRustleMs_;
    std::unordered_map<std::uint64_t, std::uint64_t> waterRippleMs_;
    struct TiltedProjectileDraw {
        float camY = 0.0f;
        float sx = 0.0f;
        float sy = 0.0f;
        float tailSx = 0.0f;
        float tailSy = 0.0f;
        float depthScale = 1.0f;
        double angleDeg = 0.0;
        int spriteId = 0;
        bool isFromPlayer = true;
    };
    std::vector<TiltedProjectileDraw> tiltedProjectiles_;
    std::size_t nextTiltedProjectile_ = 0;
    VisibilityFog visibilityFog_;
    std::unique_ptr<GpuShaderPass> gpuPass_;
};

} // namespace morgana::render
