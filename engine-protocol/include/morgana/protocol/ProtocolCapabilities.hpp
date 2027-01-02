#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol {

inline constexpr int kProtocolVersion = 4;

// Exact port of shared-protocol/.../ProtocolCapabilities.kt.
struct ProtocolCapabilities {
    static constexpr std::string_view kSoftSeams = "soft_seams";
    static constexpr std::string_view kSessionResume = "session_resume";
    static constexpr std::string_view kRealmInfo = "realm_info";
    static constexpr std::string_view kMapCache = "map_cache";
    static constexpr std::string_view kArtV2 = "art_v2";
    static constexpr std::string_view kPluginUi = "plugin_ui";
    static constexpr std::string_view kCharacterSelect = "character_select";
    static constexpr std::string_view kDialogueFlow = "dialogue_flow";
    static constexpr std::string_view kRpChat = "rp_chat";
    static constexpr std::string_view kAssetBatch = "asset_batch";
    static constexpr std::string_view kCharacterArt = "character_art";
    static constexpr std::string_view kTips = "tips";
    static constexpr std::string_view kWorldObjects = "world_objects";
    static constexpr std::string_view kTileEdits = "tile_edits";
    static constexpr std::string_view kCborFrames = "cbor_frames";

    static std::vector<std::string> defaultClientCapabilities() {
        return {
            std::string(kSoftSeams),
            std::string(kSessionResume),
            std::string(kRealmInfo),
            std::string(kMapCache),
            std::string(kArtV2),
            std::string(kPluginUi),
            std::string(kRpChat),
            std::string(kTips),
            std::string(kWorldObjects),
            std::string(kTileEdits),
        };
    }
};

} // namespace morgana::protocol
