#pragma once

#include "assets/AssetStore.hpp"
#include "protocol/Packets.hpp"
#include "render/FontRenderer.hpp"
#include "render/PaperdollComposer.hpp"
#include "state/WorldState.hpp"
#include "world/MapData.hpp"

#include <SDL3/SDL.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::render {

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
        int zoomScale,
        std::uint64_t nowMs,
        float daylight = 1.0f,
        const RenderWorldExtras& extras = {}
    );

private:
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

    void ensureShadowTexture(SDL_Renderer* renderer);
    void ensureTargetReticleTexture(SDL_Renderer* renderer);
    void ensureGlowTexture(SDL_Renderer* renderer);

    SDL_Texture* getOrComposeEntityFrame(
        const world::SpriteProfile& profile,
        const RenderEntity& entity,
        int column
    );

    assets::AssetStore& assets_;
    SDL_Texture* shadowTexture_ = nullptr;
    SDL_Texture* targetReticleTexture_ = nullptr;
    SDL_Texture* glowTexture_ = nullptr;
    std::unordered_map<std::string, SDL_Texture*> entityFrameCache_;
    std::unordered_map<int, SDL_Texture*> plainSpriteTextures_;
};

} // namespace morgana::render
