#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::audio {

struct AudioClip {
    int sampleRate = 44100;
    int channels = 2;
    std::vector<std::int16_t> samples;
};

/**
 * SDL3 + stb_vorbis dual-channel audio engine with:
 * - Equal-power crossfading for BGM and ambient loops (configurable duration)
 * - Automatic BGM ducking for fanfares/stingers
 * - 16-voice pooled SFX with smart finished-stream reuse
 * - Automatic `_1.._8` variation discovery (non-repeating round-robin/random)
 * - Constant-power stereo spatial panning (`playSfxAt`)
 * - Perceptual volume curve (`perceptualGain`)
 * Gracefully no-ops audio output if no audio device is available while still tracking active track ids.
 */
class AudioEngine {
public:
    /** [resolve] turns a manifest path ("music/town.ogg") into the file to read, or empty when there is none. */
    explicit AudioEngine(std::function<std::string(const std::string&)> resolve);
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // Pure math helpers (exposed for unit tests)
    static float perceptualGain(float linear01);
    static float equalPowerFadeIn(float t);
    static float equalPowerFadeOut(float t);
    static bool isStingerSound(const std::string& soundId);
    static std::vector<std::int16_t> applyStereoPan(const AudioClip& clip, float pan, float gainScale = 1.0f);

    void playMusic(const std::string& trackId, float fadeSec = 1.2f);
    void stopMusic(float fadeSec = 1.2f);
    /** Plays a looping ambient layer concurrently with BGM (empty string fades out and stops). */
    void playAmbient(const std::string& trackId, float fadeSec = 1.2f);
    void playSfx(const std::string& soundId, float pitchJitter = 0.07f);
    /** Plays a spatially panned and distance-attenuated SFX (`pan` in -1..+1, `distanceScale` in 0..1). */
    void playSfxAt(const std::string& soundId, float pan, float distanceScale = 1.0f, float pitchJitter = 0.07f);
    /** Smoothly dips BGM volume to `targetFactor` for `holdSec` then recovers over `recoverSec`. */
    void duckBgm(float targetFactor = 0.42f, float holdSec = 1.1f, float recoverSec = 0.8f);
    void playUiClick();
    void playFootstep(const std::string& surfaceTag = "");
    void playGrassRustle(const std::string& customSoundId = "");
    void playWaterSplash(const std::string& customSoundId = "");
    void update();
    /** Stops everything and forgets the loaded clips: the files behind the ids have changed. */
    void reset();

    void setMuted(bool muted);
    bool isMuted() const { return muted_; }
    void setSuspended(bool suspended);
    bool isSuspended() const { return suspended_; }
    void setBgmVolume(float v);
    float bgmVolume() const { return bgmVolume_; }
    void setAmbientVolume(float v);
    float ambientVolume() const { return ambientVolume_; }
    void setSfxVolume(float v);
    float sfxVolume() const { return sfxVolume_; }

    const std::string& currentMusicTrackId() const { return currentTrackId_; }
    const std::string& currentAmbientTrackId() const { return currentAmbientId_; }
    bool hasAsset(const std::string& manifestRelPath) const { return resolve_ && !resolve_(manifestRelPath).empty(); }

private:
    const AudioClip* loadOgg(const std::string& fullPath);
    const AudioClip* resolveSfxVariant(const std::string& baseSoundId);
    std::size_t acquireSfxSlot();
    void updateBgmGains();
    void updateAmbientGains();
    void playClipInternal(const AudioClip& clip, float gainScale, float pitchJitter, float pan = 0.0f);

    std::function<std::string(const std::string&)> resolve_;
    SDL_AudioDeviceID device_ = 0;
    SDL_AudioStream* bgmStream_ = nullptr;
    SDL_AudioStream* fadingBgmStream_ = nullptr;
    float crossfadeProgress_ = 1.0f;
    float bgmFadeSec_ = 1.2f;
    SDL_AudioStream* ambientStream_ = nullptr;
    SDL_AudioStream* fadingAmbientStream_ = nullptr;
    float ambientCrossfadeProgress_ = 1.0f;
    float ambientFadeSec_ = 1.2f;

    // Automatic BGM ducking envelope
    float duckFactor_ = 1.0f;
    float duckTarget_ = 1.0f;
    float duckHoldSec_ = 0.0f;
    float duckRecoverSec_ = 0.8f;

    std::uint64_t lastUpdateMs_ = 0;
    std::uint32_t pitchSeed_ = 0x9E3779B9u;
    std::string currentTrackId_;
    const AudioClip* currentBgm_ = nullptr;
    std::string currentAmbientId_;
    const AudioClip* currentAmbient_ = nullptr;
    std::vector<SDL_AudioStream*> sfxStreams_;
    std::size_t nextSfxIdx_ = 0;
    std::unordered_map<std::string, AudioClip> cache_;
    std::unordered_map<std::string, std::vector<std::string>> variantCache_;
    std::unordered_map<std::string, int> lastVariantIdx_;
    AudioClip uiClickClip_;
    AudioClip footstepClip_;
    AudioClip grassRustleClip_;
    AudioClip waterSplashClip_;
    bool muted_ = false;
    bool suspended_ = false;
    float bgmVolume_ = 0.35f;
    float ambientVolume_ = 0.45f;
    float sfxVolume_ = 0.65f;
};

} // namespace morgana::audio
