#include "audio/AudioEngine.hpp"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <algorithm>
#include <cmath>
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
    if (fadingBgmStream_) {
        SDL_DestroyAudioStream(fadingBgmStream_);
        fadingBgmStream_ = nullptr;
    }
    if (ambientStream_) {
        SDL_DestroyAudioStream(ambientStream_);
        ambientStream_ = nullptr;
    }
    if (fadingAmbientStream_) {
        SDL_DestroyAudioStream(fadingAmbientStream_);
        fadingAmbientStream_ = nullptr;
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
    const AudioClip* nextClip = loadOgg(path);

    if (fadingBgmStream_) {
        SDL_DestroyAudioStream(fadingBgmStream_);
        fadingBgmStream_ = nullptr;
    }
    if (bgmStream_) {
        fadingBgmStream_ = bgmStream_;
        bgmStream_ = nullptr;
        crossfadeProgress_ = 0.0f;
    } else {
        crossfadeProgress_ = 1.0f;
    }

    currentBgm_ = nextClip;
    if (!currentBgm_) return;

    SDL_AudioSpec spec{SDL_AUDIO_S16, currentBgm_->channels, currentBgm_->sampleRate};
    bgmStream_ = SDL_CreateAudioStream(&spec, nullptr);
    if (!bgmStream_) return;
    SDL_BindAudioStream(device_, bgmStream_);
    const float initialGain = muted_ ? 0.0f : (bgmVolume_ * crossfadeProgress_);
    SDL_SetAudioStreamGain(bgmStream_, initialGain);
    SDL_PutAudioStreamData(
        bgmStream_,
        currentBgm_->samples.data(),
        static_cast<int>(currentBgm_->samples.size() * sizeof(std::int16_t))
    );
}

void AudioEngine::playAmbient(const std::string& trackId) {
    if (trackId == currentAmbientId_) return;
    currentAmbientId_ = trackId;
    if (device_ == 0) return;

    if (fadingAmbientStream_) {
        SDL_DestroyAudioStream(fadingAmbientStream_);
        fadingAmbientStream_ = nullptr;
    }
    if (ambientStream_) {
        fadingAmbientStream_ = ambientStream_;
        ambientStream_ = nullptr;
        ambientCrossfadeProgress_ = 0.0f;
    } else {
        ambientCrossfadeProgress_ = 1.0f;
    }

    currentAmbient_ = nullptr;
    if (trackId.empty()) return;

    const std::string sfxPath = resolve_("sounds/" + trackId + ".ogg");
    const AudioClip* nextClip = loadOgg(sfxPath);
    if (!nextClip) {
        const std::string musicPath = resolve_("music/" + trackId + ".ogg");
        nextClip = loadOgg(musicPath);
    }
    currentAmbient_ = nextClip;
    if (!currentAmbient_) return;

    SDL_AudioSpec spec{SDL_AUDIO_S16, currentAmbient_->channels, currentAmbient_->sampleRate};
    ambientStream_ = SDL_CreateAudioStream(&spec, nullptr);
    if (!ambientStream_) return;
    SDL_BindAudioStream(device_, ambientStream_);
    SDL_SetAudioStreamGain(ambientStream_, muted_ ? 0.0f : (ambientVolume_ * ambientCrossfadeProgress_));
    SDL_PutAudioStreamData(
        ambientStream_,
        currentAmbient_->samples.data(),
        static_cast<int>(currentAmbient_->samples.size() * sizeof(std::int16_t))
    );
}

void AudioEngine::playClipInternal(const AudioClip& clip, float gainScale, float pitchJitter) {
    if (device_ == 0 || muted_ || clip.samples.empty()) return;
    const std::size_t idx = nextSfxIdx_ % sfxStreams_.size();
    ++nextSfxIdx_;
    if (sfxStreams_[idx]) {
        SDL_DestroyAudioStream(sfxStreams_[idx]);
        sfxStreams_[idx] = nullptr;
    }
    SDL_AudioSpec spec{SDL_AUDIO_S16, clip.channels, clip.sampleRate};
    SDL_AudioStream* stream = SDL_CreateAudioStream(&spec, nullptr);
    if (!stream) return;
    sfxStreams_[idx] = stream;
    SDL_BindAudioStream(device_, stream);
    SDL_SetAudioStreamGain(stream, std::clamp(sfxVolume_ * gainScale, 0.0f, 1.0f));
    if (pitchJitter > 0.001f) {
        pitchSeed_ = pitchSeed_ * 1664525u + 1013904223u;
        const float u = static_cast<float>(pitchSeed_ & 0xFFFFu) / 65535.0f;
        const float ratio = 1.0f + (u * 2.0f - 1.0f) * std::clamp(pitchJitter, 0.0f, 0.35f);
        SDL_SetAudioStreamFrequencyRatio(stream, ratio);
    }
    SDL_PutAudioStreamData(
        stream,
        clip.samples.data(),
        static_cast<int>(clip.samples.size() * sizeof(std::int16_t))
    );
    SDL_FlushAudioStream(stream);
}

void AudioEngine::playSfx(const std::string& soundId, float pitchJitter) {
    if (device_ == 0 || soundId.empty() || muted_) return;
    const std::string path = resolve_("sounds/" + soundId + ".ogg");
    const AudioClip* clip = loadOgg(path);
    if (!clip) return;
    playClipInternal(*clip, 1.0f, pitchJitter);
}

void AudioEngine::playUiClick() {
    if (device_ == 0 || muted_) return;
    if (const AudioClip* clip = loadOgg(resolve_("sounds/ui_click.ogg"))) {
        playClipInternal(*clip, 0.85f, 0.04f);
        return;
    }
    if (uiClickClip_.samples.empty()) {
        constexpr int kRate = 22050;
        constexpr int kCount = (kRate * 28) / 1000;
        uiClickClip_.sampleRate = kRate;
        uiClickClip_.channels = 1;
        uiClickClip_.samples.resize(kCount);
        for (int i = 0; i < kCount; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float env = std::exp(-t * 140.0f);
            const float wave = std::sin(2.0f * 3.1415926f * 920.0f * t) * 0.65f +
                               std::sin(2.0f * 3.1415926f * 1380.0f * t) * 0.35f;
            uiClickClip_.samples[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(std::clamp(wave * env * 14000.0f, -32000.0f, 32000.0f));
        }
    }
    playClipInternal(uiClickClip_, 0.18f, 0.04f);
}

void AudioEngine::playFootstep(const std::string& surfaceTag) {
    if (device_ == 0 || muted_) return;
    if (!surfaceTag.empty()) {
        const std::string tagged = "sounds/footstep_" + surfaceTag + ".ogg";
        if (const AudioClip* clip = loadOgg(resolve_(tagged))) {
            playClipInternal(*clip, 0.24f, 0.08f);
            return;
        }
    }
    for (const char* candidate : {"sounds/footstep.ogg", "sounds/footstep_dirt.ogg", "sounds/footstep_stone.ogg"}) {
        if (const AudioClip* clip = loadOgg(resolve_(candidate))) {
            playClipInternal(*clip, 0.22f, 0.08f);
            return;
        }
    }
    if (footstepClip_.samples.empty()) {
        constexpr int kRate = 22050;
        constexpr int kCount = (kRate * 45) / 1000;
        footstepClip_.sampleRate = kRate;
        footstepClip_.channels = 1;
        footstepClip_.samples.resize(kCount);
        std::uint32_t ns = 0x13572468u;
        for (int i = 0; i < kCount; ++i) {
            ns = ns * 1664525u + 1013904223u;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float env = std::exp(-t * 95.0f);
            const float thump = std::sin(2.0f * 3.1415926f * 95.0f * t);
            const float grit = (static_cast<float>(ns & 0xFFu) / 127.5f - 1.0f) * 0.06f;
            footstepClip_.samples[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(std::clamp((thump * 0.85f + grit) * env * 5500.0f, -32000.0f, 32000.0f));
        }
    }
    playClipInternal(footstepClip_, 0.08f, 0.08f);
}

void AudioEngine::update() {
    if (device_ == 0) return;

    const std::uint64_t nowMs = SDL_GetTicks();
    const float dt = (lastUpdateMs_ > 0 && nowMs >= lastUpdateMs_)
        ? std::min(0.1f, static_cast<float>(nowMs - lastUpdateMs_) / 1000.0f)
        : 0.016f;
    lastUpdateMs_ = nowMs;

    if (crossfadeProgress_ < 1.0f) {
        crossfadeProgress_ = std::min(1.0f, crossfadeProgress_ + dt / 1.2f);
        if (bgmStream_) {
            SDL_SetAudioStreamGain(bgmStream_, muted_ ? 0.0f : (bgmVolume_ * crossfadeProgress_));
        }
        if (fadingBgmStream_) {
            SDL_SetAudioStreamGain(fadingBgmStream_, muted_ ? 0.0f : (bgmVolume_ * (1.0f - crossfadeProgress_)));
            if (crossfadeProgress_ >= 1.0f) {
                SDL_DestroyAudioStream(fadingBgmStream_);
                fadingBgmStream_ = nullptr;
            }
        }
    }

    if (ambientCrossfadeProgress_ < 1.0f) {
        ambientCrossfadeProgress_ = std::min(1.0f, ambientCrossfadeProgress_ + dt / 1.2f);
        if (ambientStream_) {
            SDL_SetAudioStreamGain(ambientStream_, muted_ ? 0.0f : (ambientVolume_ * ambientCrossfadeProgress_));
        }
        if (fadingAmbientStream_) {
            SDL_SetAudioStreamGain(fadingAmbientStream_, muted_ ? 0.0f : (ambientVolume_ * (1.0f - ambientCrossfadeProgress_)));
            if (ambientCrossfadeProgress_ >= 1.0f) {
                SDL_DestroyAudioStream(fadingAmbientStream_);
                fadingAmbientStream_ = nullptr;
            }
        }
    }

    if (bgmStream_ && currentBgm_ && !currentBgm_->samples.empty()) {
        const int oneSecondBytes = currentBgm_->sampleRate * currentBgm_->channels * static_cast<int>(sizeof(std::int16_t));
        if (SDL_GetAudioStreamQueued(bgmStream_) < oneSecondBytes) {
            SDL_PutAudioStreamData(
                bgmStream_,
                currentBgm_->samples.data(),
                static_cast<int>(currentBgm_->samples.size() * sizeof(std::int16_t))
            );
        }
    }

    if (ambientStream_ && currentAmbient_ && !currentAmbient_->samples.empty()) {
        const int oneSecondBytes = currentAmbient_->sampleRate * currentAmbient_->channels * static_cast<int>(sizeof(std::int16_t));
        if (SDL_GetAudioStreamQueued(ambientStream_) < oneSecondBytes) {
            SDL_PutAudioStreamData(
                ambientStream_,
                currentAmbient_->samples.data(),
                static_cast<int>(currentAmbient_->samples.size() * sizeof(std::int16_t))
            );
        }
    }
}

void AudioEngine::reset() {
    if (bgmStream_) {
        SDL_DestroyAudioStream(bgmStream_);
        bgmStream_ = nullptr;
    }
    if (fadingBgmStream_) {
        SDL_DestroyAudioStream(fadingBgmStream_);
        fadingBgmStream_ = nullptr;
    }
    crossfadeProgress_ = 1.0f;
    if (ambientStream_) {
        SDL_DestroyAudioStream(ambientStream_);
        ambientStream_ = nullptr;
    }
    if (fadingAmbientStream_) {
        SDL_DestroyAudioStream(fadingAmbientStream_);
        fadingAmbientStream_ = nullptr;
    }
    ambientCrossfadeProgress_ = 1.0f;
    for (auto*& s : sfxStreams_) {
        if (s) SDL_DestroyAudioStream(s);
        s = nullptr;
    }
    currentBgm_ = nullptr;
    currentTrackId_.clear();
    currentAmbient_ = nullptr;
    currentAmbientId_.clear();
    cache_.clear();
}

void AudioEngine::setMuted(bool muted) {
    muted_ = muted;
    if (bgmStream_) {
        SDL_SetAudioStreamGain(bgmStream_, muted_ ? 0.0f : (bgmVolume_ * crossfadeProgress_));
    }
    if (fadingBgmStream_) {
        SDL_SetAudioStreamGain(fadingBgmStream_, muted_ ? 0.0f : (bgmVolume_ * (1.0f - crossfadeProgress_)));
    }
    if (ambientStream_) {
        SDL_SetAudioStreamGain(ambientStream_, muted_ ? 0.0f : (ambientVolume_ * ambientCrossfadeProgress_));
    }
    if (fadingAmbientStream_) {
        SDL_SetAudioStreamGain(fadingAmbientStream_, muted_ ? 0.0f : (ambientVolume_ * (1.0f - ambientCrossfadeProgress_)));
    }
    for (auto* s : sfxStreams_) {
        if (s) SDL_SetAudioStreamGain(s, muted_ ? 0.0f : sfxVolume_);
    }
}

void AudioEngine::setSuspended(bool suspended) {
    if (suspended_ == suspended || device_ == 0) {
        suspended_ = suspended;
        return;
    }
    suspended_ = suspended;
    if (suspended_) {
        SDL_PauseAudioDevice(device_);
    } else {
        SDL_ResumeAudioDevice(device_);
    }
}

void AudioEngine::setBgmVolume(float v) {
    bgmVolume_ = std::clamp(v, 0.0f, 1.0f);
    if (!muted_) {
        if (bgmStream_) SDL_SetAudioStreamGain(bgmStream_, bgmVolume_ * crossfadeProgress_);
        if (fadingBgmStream_) SDL_SetAudioStreamGain(fadingBgmStream_, bgmVolume_ * (1.0f - crossfadeProgress_));
    }
}

void AudioEngine::setAmbientVolume(float v) {
    ambientVolume_ = std::clamp(v, 0.0f, 1.0f);
    if (!muted_) {
        if (ambientStream_) SDL_SetAudioStreamGain(ambientStream_, ambientVolume_ * ambientCrossfadeProgress_);
        if (fadingAmbientStream_) SDL_SetAudioStreamGain(fadingAmbientStream_, ambientVolume_ * (1.0f - ambientCrossfadeProgress_));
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
