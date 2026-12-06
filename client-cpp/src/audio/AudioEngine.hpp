#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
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
    explicit AudioEngine(std::string gameDir);
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void playMusic(const std::string& trackId);
    void playSfx(const std::string& soundId);
    void update();

    void setMuted(bool muted);
    bool isMuted() const { return muted_; }
    void setBgmVolume(float v);
    float bgmVolume() const { return bgmVolume_; }
    void setSfxVolume(float v);
    float sfxVolume() const { return sfxVolume_; }

private:
    const AudioClip* loadOgg(const std::string& fullPath);

    std::string gameDir_;
    SDL_AudioDeviceID device_ = 0;
    SDL_AudioStream* bgmStream_ = nullptr;
    std::string currentTrackId_;
    const AudioClip* currentBgm_ = nullptr;
    std::vector<SDL_AudioStream*> sfxStreams_;
    std::size_t nextSfxIdx_ = 0;
    std::unordered_map<std::string, AudioClip> cache_;
    bool muted_ = false;
    float bgmVolume_ = 0.35f;
    float sfxVolume_ = 0.65f;
};

} // namespace morgana::audio
