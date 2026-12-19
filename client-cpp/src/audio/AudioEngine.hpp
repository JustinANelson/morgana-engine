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
 * Lightweight SDL3 + stb_vorbis Ogg Vorbis audio engine for looping BGM and pooled SFX.
 * Gracefully no-ops if no audio device is available.
 */
class AudioEngine {
public:
    /** [resolve] turns a manifest path ("music/town.ogg") into the file to read, or empty when there is none. */
    explicit AudioEngine(std::function<std::string(const std::string&)> resolve);
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void playMusic(const std::string& trackId);
    /** Plays a looping ambient layer concurrently with BGM (empty string fades out and stops). */
    void playAmbient(const std::string& trackId);
    void playSfx(const std::string& soundId, float pitchJitter = 0.07f);
    void playUiClick();
    void playFootstep(const std::string& surfaceTag = "");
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

    const std::string& currentAmbientTrackId() const { return currentAmbientId_; }
    bool hasAsset(const std::string& manifestRelPath) const { return resolve_ && !resolve_(manifestRelPath).empty(); }

private:
    const AudioClip* loadOgg(const std::string& fullPath);
    void playClipInternal(const AudioClip& clip, float gainScale, float pitchJitter);

    std::function<std::string(const std::string&)> resolve_;
    SDL_AudioDeviceID device_ = 0;
    SDL_AudioStream* bgmStream_ = nullptr;
    SDL_AudioStream* fadingBgmStream_ = nullptr;
    float crossfadeProgress_ = 1.0f;
    SDL_AudioStream* ambientStream_ = nullptr;
    SDL_AudioStream* fadingAmbientStream_ = nullptr;
    float ambientCrossfadeProgress_ = 1.0f;
    std::uint64_t lastUpdateMs_ = 0;
    std::uint32_t pitchSeed_ = 0x9E3779B9u;
    std::string currentTrackId_;
    const AudioClip* currentBgm_ = nullptr;
    std::string currentAmbientId_;
    const AudioClip* currentAmbient_ = nullptr;
    std::vector<SDL_AudioStream*> sfxStreams_;
    std::size_t nextSfxIdx_ = 0;
    std::unordered_map<std::string, AudioClip> cache_;
    AudioClip uiClickClip_;
    AudioClip footstepClip_;
    bool muted_ = false;
    bool suspended_ = false;
    float bgmVolume_ = 0.35f;
    float ambientVolume_ = 0.45f;
    float sfxVolume_ = 0.65f;
};

} // namespace morgana::audio
