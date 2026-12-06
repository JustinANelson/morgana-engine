#include "audio/AudioEngine.hpp"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace morgana::audio {

AudioEngine::AudioEngine(std::function<std::string(const std::string&)> resolve) : resolve_(std::move(resolve)) {
    device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (device_ == 0) {
        return;
    }
    sfxStreams_.resize(8, nullptr);
}

AudioEngine::~AudioEngine() {
    if (bgmStream_) {
        SDL_DestroyAudioStream(bgmStream_);
        bgmStream_ = nullptr;
    }
    for (auto* s : sfxStreams_) {
        if (s) SDL_DestroyAudioStream(s);
    }
    sfxStreams_.clear();
    if (device_ != 0) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
    }
}

const AudioClip* AudioEngine::loadOgg(const std::string& fullPath) {
    if (auto it = cache_.find(fullPath); it != cache_.end()) {
        return it->second.samples.empty() ? nullptr : &it->second;
    }
    AudioClip& clip = cache_[fullPath];
    std::error_code ec;
    if (fullPath.empty() || !std::filesystem::exists(fullPath, ec)) {
        return nullptr;
    }
    int channels = 0;
    int sampleRate = 0;
    short* decoded = nullptr;
    const int frames = stb_vorbis_decode_filename(fullPath.c_str(), &channels, &sampleRate, &decoded);
    if (frames <= 0 || !decoded || channels <= 0 || sampleRate <= 0) {
        if (decoded) std::free(decoded);
        return nullptr;
    }
    clip.sampleRate = sampleRate;
    clip.channels = channels;
    clip.samples.assign(decoded, decoded + static_cast<std::size_t>(frames) * static_cast<std::size_t>(channels));
    std::free(decoded);
    return &clip;
}

void AudioEngine::playMusic(const std::string& trackId) {
    if (device_ == 0 || trackId.empty() || trackId == currentTrackId_) return;
    currentTrackId_ = trackId;
    const std::string path = resolve_("music/" + trackId + ".ogg");
    currentBgm_ = loadOgg(path);
    if (bgmStream_) {
        SDL_DestroyAudioStream(bgmStream_);
        bgmStream_ = nullptr;
    }
    if (!currentBgm_) return;

    SDL_AudioSpec spec{SDL_AUDIO_S16, currentBgm_->channels, currentBgm_->sampleRate};
    bgmStream_ = SDL_CreateAudioStream(&spec, nullptr);
    if (!bgmStream_) return;
    SDL_BindAudioStream(device_, bgmStream_);
    SDL_SetAudioStreamGain(bgmStream_, muted_ ? 0.0f : bgmVolume_);
    SDL_PutAudioStreamData(
        bgmStream_,
        currentBgm_->samples.data(),
        static_cast<int>(currentBgm_->samples.size() * sizeof(std::int16_t))
    );
}

void AudioEngine::playSfx(const std::string& soundId) {
    if (device_ == 0 || soundId.empty() || muted_) return;
    const std::string path = resolve_("sounds/" + soundId + ".ogg");
    const AudioClip* clip = loadOgg(path);
    if (!clip) return;

    const std::size_t idx = nextSfxIdx_ % sfxStreams_.size();
    ++nextSfxIdx_;
    if (sfxStreams_[idx]) {
        SDL_DestroyAudioStream(sfxStreams_[idx]);
        sfxStreams_[idx] = nullptr;
    }
    SDL_AudioSpec spec{SDL_AUDIO_S16, clip->channels, clip->sampleRate};
    SDL_AudioStream* stream = SDL_CreateAudioStream(&spec, nullptr);
    if (!stream) return;
    sfxStreams_[idx] = stream;
    SDL_BindAudioStream(device_, stream);
    SDL_SetAudioStreamGain(stream, sfxVolume_);
    SDL_PutAudioStreamData(
        stream,
        clip->samples.data(),
        static_cast<int>(clip->samples.size() * sizeof(std::int16_t))
    );
    SDL_FlushAudioStream(stream);
}

void AudioEngine::update() {
    if (device_ == 0 || !bgmStream_ || !currentBgm_ || currentBgm_->samples.empty()) return;
    const int oneSecondBytes = currentBgm_->sampleRate * currentBgm_->channels * static_cast<int>(sizeof(std::int16_t));
    if (SDL_GetAudioStreamQueued(bgmStream_) < oneSecondBytes) {
        SDL_PutAudioStreamData(
            bgmStream_,
            currentBgm_->samples.data(),
            static_cast<int>(currentBgm_->samples.size() * sizeof(std::int16_t))
        );
    }
}

void AudioEngine::reset() {
    if (bgmStream_) {
        SDL_DestroyAudioStream(bgmStream_);
        bgmStream_ = nullptr;
    }
    for (auto*& s : sfxStreams_) {
        if (s) SDL_DestroyAudioStream(s);
        s = nullptr;
    }
    currentBgm_ = nullptr;
    currentTrackId_.clear();
    cache_.clear();
}

void AudioEngine::setMuted(bool muted) {
    muted_ = muted;
    if (bgmStream_) {
        SDL_SetAudioStreamGain(bgmStream_, muted_ ? 0.0f : bgmVolume_);
    }
    for (auto* s : sfxStreams_) {
        if (s) SDL_SetAudioStreamGain(s, muted_ ? 0.0f : sfxVolume_);
    }
}

void AudioEngine::setBgmVolume(float v) {
    bgmVolume_ = std::clamp(v, 0.0f, 1.0f);
    if (bgmStream_ && !muted_) {
        SDL_SetAudioStreamGain(bgmStream_, bgmVolume_);
    }
}

void AudioEngine::setSfxVolume(float v) {
    sfxVolume_ = std::clamp(v, 0.0f, 1.0f);
    if (!muted_) {
        for (auto* s : sfxStreams_) {
            if (s) SDL_SetAudioStreamGain(s, sfxVolume_);
        }
    }
}

} // namespace morgana::audio
