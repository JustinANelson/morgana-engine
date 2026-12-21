#include "audio/AudioEngine.hpp"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>

namespace morgana::audio {

namespace {
constexpr float kHalfPi = 1.57079632679f;
constexpr std::size_t kMaxSfxVoices = 16;
} // namespace

float AudioEngine::perceptualGain(float linear01) {
    const float v = std::clamp(linear01, 0.0f, 1.0f);
    // Gentle x^1.6 curve gives natural low-volume steps while hitting 1.0 at full scale.
    return std::pow(v, 1.6f);
}

float AudioEngine::equalPowerFadeIn(float t) {
    return std::sin(std::clamp(t, 0.0f, 1.0f) * kHalfPi);
}

float AudioEngine::equalPowerFadeOut(float t) {
    return std::cos(std::clamp(t, 0.0f, 1.0f) * kHalfPi);
}

bool AudioEngine::isStingerSound(const std::string& soundId) {
    return soundId == "level_up" ||
           soundId == "quest_complete" ||
           soundId == "boss_roar" ||
           soundId == "relic_unlock" ||
           soundId == "jump_stinger" ||
           soundId == "death";
}

std::vector<std::int16_t> AudioEngine::applyStereoPan(const AudioClip& clip, float pan, float gainScale) {
    if (clip.samples.empty()) return {};
    const float p = std::clamp(pan, -1.0f, 1.0f);
    const float angle = (p + 1.0f) * 0.5f * kHalfPi;
    const float gL = std::cos(angle) * gainScale;
    const float gR = std::sin(angle) * gainScale;
    const std::size_t frames = clip.samples.size() / static_cast<std::size_t>(std::max(1, clip.channels));
    std::vector<std::int16_t> out(frames * 2, 0);
    for (std::size_t i = 0; i < frames; ++i) {
        float l = 0.0f;
        float r = 0.0f;
        if (clip.channels == 1) {
            l = r = static_cast<float>(clip.samples[i]);
        } else {
            l = static_cast<float>(clip.samples[i * static_cast<std::size_t>(clip.channels)]);
            r = static_cast<float>(clip.samples[i * static_cast<std::size_t>(clip.channels) + 1]);
            // Mono-sum gently when hard-panned so content on one side isn't lost.
            const float mid = (l + r) * 0.5f;
            const float blend = std::abs(p) * 0.7f;
            l = l * (1.0f - blend) + mid * blend;
            r = r * (1.0f - blend) + mid * blend;
        }
        out[i * 2] = static_cast<std::int16_t>(std::clamp(l * gL, -32767.0f, 32767.0f));
        out[i * 2 + 1] = static_cast<std::int16_t>(std::clamp(r * gR, -32767.0f, 32767.0f));
    }
    return out;
}

AudioEngine::AudioEngine(std::function<std::string(const std::string&)> resolve) : resolve_(std::move(resolve)) {
    device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (device_ == 0) {
        return;
    }
    sfxStreams_.resize(kMaxSfxVoices, nullptr);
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

const AudioClip* AudioEngine::resolveSfxVariant(const std::string& baseSoundId) {
    if (!resolve_ || baseSoundId.empty()) return nullptr;
    auto it = variantCache_.find(baseSoundId);
    if (it == variantCache_.end()) {
        std::vector<std::string> found;
        for (int i = 1; i <= 8; ++i) {
            const std::string rel = "sounds/" + baseSoundId + "_" + std::to_string(i) + ".ogg";
            const std::string full = resolve_(rel);
            if (!full.empty()) found.push_back(full);
        }
        if (found.empty()) {
            const std::string single = resolve_("sounds/" + baseSoundId + ".ogg");
            if (!single.empty()) found.push_back(single);
        }
        it = variantCache_.emplace(baseSoundId, std::move(found)).first;
    }
    const auto& list = it->second;
    if (list.empty()) return nullptr;
    int pick = 0;
    if (list.size() > 1) {
        pitchSeed_ = pitchSeed_ * 1664525u + 1013904223u;
        pick = static_cast<int>((pitchSeed_ >> 8) % list.size());
        if (auto prevIt = lastVariantIdx_.find(baseSoundId); prevIt != lastVariantIdx_.end() && pick == prevIt->second) {
            pick = (pick + 1) % static_cast<int>(list.size());
        }
        lastVariantIdx_[baseSoundId] = pick;
    }
    return loadOgg(list[static_cast<std::size_t>(pick)]);
}

std::size_t AudioEngine::acquireSfxSlot() {
    for (std::size_t i = 0; i < sfxStreams_.size(); ++i) {
        if (!sfxStreams_[i] || SDL_GetAudioStreamQueued(sfxStreams_[i]) == 0) {
            return i;
        }
    }
    const std::size_t idx = nextSfxIdx_ % sfxStreams_.size();
    ++nextSfxIdx_;
    return idx;
}

void AudioEngine::updateBgmGains() {
    const float base = muted_ ? 0.0f : (perceptualGain(bgmVolume_) * duckFactor_);
    if (bgmStream_) {
        SDL_SetAudioStreamGain(bgmStream_, base * equalPowerFadeIn(crossfadeProgress_));
    }
    if (fadingBgmStream_) {
        SDL_SetAudioStreamGain(fadingBgmStream_, base * equalPowerFadeOut(crossfadeProgress_));
    }
}

void AudioEngine::updateAmbientGains() {
    const float base = muted_ ? 0.0f : perceptualGain(ambientVolume_);
    if (ambientStream_) {
        SDL_SetAudioStreamGain(ambientStream_, base * equalPowerFadeIn(ambientCrossfadeProgress_));
    }
    if (fadingAmbientStream_) {
        SDL_SetAudioStreamGain(fadingAmbientStream_, base * equalPowerFadeOut(ambientCrossfadeProgress_));
    }
}

void AudioEngine::playMusic(const std::string& trackId, float fadeSec) {
    if (trackId.empty()) {
        stopMusic(fadeSec);
        return;
    }
    if (trackId == currentTrackId_) return;
    currentTrackId_ = trackId;
    bgmFadeSec_ = std::max(0.05f, fadeSec);
    if (device_ == 0) return;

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
    updateBgmGains();
    SDL_PutAudioStreamData(
        bgmStream_,
        currentBgm_->samples.data(),
        static_cast<int>(currentBgm_->samples.size() * sizeof(std::int16_t))
    );
}

void AudioEngine::stopMusic(float fadeSec) {
    if (currentTrackId_.empty() && !bgmStream_) return;
    currentTrackId_.clear();
    currentBgm_ = nullptr;
    bgmFadeSec_ = std::max(0.05f, fadeSec);
    if (device_ == 0) return;

    if (fadingBgmStream_) {
        SDL_DestroyAudioStream(fadingBgmStream_);
        fadingBgmStream_ = nullptr;
    }
    if (bgmStream_) {
        fadingBgmStream_ = bgmStream_;
        bgmStream_ = nullptr;
        crossfadeProgress_ = 0.0f;
        updateBgmGains();
    }
}

void AudioEngine::playAmbient(const std::string& trackId, float fadeSec) {
    if (trackId == currentAmbientId_) return;
    currentAmbientId_ = trackId;
    ambientFadeSec_ = std::max(0.05f, fadeSec);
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
    if (trackId.empty()) {
        updateAmbientGains();
        return;
    }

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
    updateAmbientGains();
    SDL_PutAudioStreamData(
        ambientStream_,
        currentAmbient_->samples.data(),
        static_cast<int>(currentAmbient_->samples.size() * sizeof(std::int16_t))
    );
}

void AudioEngine::duckBgm(float targetFactor, float holdSec, float recoverSec) {
    duckTarget_ = std::clamp(targetFactor, 0.1f, 1.0f);
    duckFactor_ = std::min(duckFactor_, duckTarget_);
    duckHoldSec_ = std::max(duckHoldSec_, std::max(0.0f, holdSec));
    duckRecoverSec_ = std::max(0.1f, recoverSec);
    updateBgmGains();
}

void AudioEngine::playClipInternal(const AudioClip& clip, float gainScale, float pitchJitter, float pan) {
    if (device_ == 0 || muted_ || clip.samples.empty()) return;
    const std::size_t idx = acquireSfxSlot();
    if (sfxStreams_[idx]) {
        SDL_DestroyAudioStream(sfxStreams_[idx]);
        sfxStreams_[idx] = nullptr;
    }

    const bool doPan = std::abs(pan) > 0.03f;
    std::vector<std::int16_t> panned;
    const std::int16_t* dataPtr = clip.samples.data();
    std::size_t sampleCount = clip.samples.size();
    int channels = clip.channels;
    if (doPan) {
        panned = applyStereoPan(clip, pan, 1.0f);
        dataPtr = panned.data();
        sampleCount = panned.size();
        channels = 2;
    }

    SDL_AudioSpec spec{SDL_AUDIO_S16, channels, clip.sampleRate};
    SDL_AudioStream* stream = SDL_CreateAudioStream(&spec, nullptr);
    if (!stream) return;
    sfxStreams_[idx] = stream;
    SDL_BindAudioStream(device_, stream);
    SDL_SetAudioStreamGain(stream, std::clamp(perceptualGain(sfxVolume_) * gainScale, 0.0f, 1.0f));
    if (pitchJitter > 0.001f) {
        pitchSeed_ = pitchSeed_ * 1664525u + 1013904223u;
        const float u = static_cast<float>(pitchSeed_ & 0xFFFFu) / 65535.0f;
        const float ratio = 1.0f + (u * 2.0f - 1.0f) * std::clamp(pitchJitter, 0.0f, 0.35f);
        SDL_SetAudioStreamFrequencyRatio(stream, ratio);
    }
    SDL_PutAudioStreamData(stream, dataPtr, static_cast<int>(sampleCount * sizeof(std::int16_t)));
    SDL_FlushAudioStream(stream);
}

void AudioEngine::playSfx(const std::string& soundId, float pitchJitter) {
    if (device_ == 0 || soundId.empty() || muted_) return;
    const AudioClip* clip = resolveSfxVariant(soundId);
    if (!clip) return;
    if (isStingerSound(soundId)) {
        duckBgm(0.42f, 1.1f, 0.8f);
    }
    playClipInternal(*clip, 1.0f, pitchJitter, 0.0f);
}

void AudioEngine::playSfxAt(const std::string& soundId, float pan, float distanceScale, float pitchJitter) {
    if (device_ == 0 || soundId.empty() || muted_) return;
    const float atten = std::clamp(distanceScale, 0.0f, 1.0f);
    if (atten <= 0.02f) return;
    const AudioClip* clip = resolveSfxVariant(soundId);
    if (!clip) return;
    if (isStingerSound(soundId)) {
        duckBgm(0.48f, 1.0f, 0.8f);
    }
    playClipInternal(*clip, atten, pitchJitter, pan);
}

void AudioEngine::playUiClick() {
    if (device_ == 0 || muted_) return;
    if (const AudioClip* clip = resolveSfxVariant("ui_click")) {
        playClipInternal(*clip, 0.85f, 0.04f, 0.0f);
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
    playClipInternal(uiClickClip_, 0.18f, 0.04f, 0.0f);
}

void AudioEngine::playFootstep(const std::string& surfaceTag) {
    if (device_ == 0 || muted_) return;
    if (!surfaceTag.empty()) {
        if (const AudioClip* clip = resolveSfxVariant("footstep_" + surfaceTag)) {
            playClipInternal(*clip, 0.28f, 0.08f, 0.0f);
            return;
        }
    }
    for (const char* candidate : {"footstep", "footstep_dirt", "footstep_stone"}) {
        if (const AudioClip* clip = resolveSfxVariant(candidate)) {
            playClipInternal(*clip, 0.26f, 0.08f, 0.0f);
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
    playClipInternal(footstepClip_, 0.12f, 0.08f, 0.0f);
}

void AudioEngine::playGrassRustle(const std::string& customSoundId) {
    if (device_ == 0 || muted_) return;
    if (!customSoundId.empty()) {
        if (const AudioClip* clip = resolveSfxVariant(customSoundId)) {
            playClipInternal(*clip, 0.34f, 0.10f, 0.0f);
            return;
        }
    }
    for (const char* candidate : {"footstep_tall_grass", "grass_rustle"}) {
        if (const AudioClip* clip = resolveSfxVariant(candidate)) {
            playClipInternal(*clip, 0.32f, 0.10f, 0.0f);
            return;
        }
    }
    if (grassRustleClip_.samples.empty()) {
        constexpr int kRate = 22050;
        constexpr int kCount = (kRate * 110) / 1000;
        grassRustleClip_.sampleRate = kRate;
        grassRustleClip_.channels = 1;
        grassRustleClip_.samples.resize(kCount);
        std::uint32_t ns = 0x2F6E2B1u;
        float prev = 0.0f;
        for (int i = 0; i < kCount; ++i) {
            ns = ns * 1664525u + 1013904223u;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float white = static_cast<float>(ns & 0xFFFFu) / 32767.5f - 1.0f;
            // High-pass filtered noise for a crisp leafy brush.
            const float hp = white - prev * 0.78f;
            prev = white;
            // Soft double-swish envelope mimicking legs parting tall blades.
            const float e1 = std::exp(-std::pow((t - 0.028f) / 0.020f, 2.0f));
            const float e2 = 0.65f * std::exp(-std::pow((t - 0.072f) / 0.024f, 2.0f));
            const float env = e1 + e2;
            grassRustleClip_.samples[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(
                std::clamp(hp * env * 3400.0f, -32000.0f, 32000.0f)
            );
        }
    }
    playClipInternal(grassRustleClip_, 0.24f, 0.10f, 0.0f);
}

void AudioEngine::playWaterSplash(const std::string& customSoundId) {
    if (device_ == 0 || muted_) return;
    if (!customSoundId.empty()) {
        if (const AudioClip* clip = resolveSfxVariant(customSoundId)) {
            playClipInternal(*clip, 0.34f, 0.10f, 0.0f);
            return;
        }
    }
    for (const char* candidate : {"footstep_shallow_water", "footstep_water", "water_splash"}) {
        if (const AudioClip* clip = resolveSfxVariant(candidate)) {
            playClipInternal(*clip, 0.32f, 0.10f, 0.0f);
            return;
        }
    }
    if (waterSplashClip_.samples.empty()) {
        constexpr int kRate = 22050;
        constexpr int kCount = (kRate * 130) / 1000;
        waterSplashClip_.sampleRate = kRate;
        waterSplashClip_.channels = 1;
        waterSplashClip_.samples.resize(kCount);
        std::uint32_t ns = 0x51A7F3C9u;
        float prev = 0.0f;
        for (int i = 0; i < kCount; ++i) {
            ns = ns * 1664525u + 1013904223u;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float white = static_cast<float>(ns & 0xFFFFu) / 32767.5f - 1.0f;
            const float spray = white - prev * 0.62f;
            prev = white;
            // Soft rising plop plus airy splash tail.
            const float plopFreq = 260.0f + 420.0f * (t / 0.13f);
            const float plop = std::sin(2.0f * 3.1415926f * plopFreq * t) * std::exp(-t * 36.0f);
            const float sprayEnv = std::exp(-std::pow((t - 0.042f) / 0.036f, 2.0f));
            waterSplashClip_.samples[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(
                std::clamp((plop * 0.55f + spray * sprayEnv * 0.85f) * 3800.0f, -32000.0f, 32000.0f)
            );
        }
    }
    playClipInternal(waterSplashClip_, 0.24f, 0.10f, 0.0f);
}

void AudioEngine::update() {
    if (device_ == 0) return;

    const std::uint64_t nowMs = SDL_GetTicks();
    const float dt = (lastUpdateMs_ > 0 && nowMs >= lastUpdateMs_)
        ? std::min(0.1f, static_cast<float>(nowMs - lastUpdateMs_) / 1000.0f)
        : 0.016f;
    lastUpdateMs_ = nowMs;

    if (duckHoldSec_ > 0.0f) {
        duckHoldSec_ = std::max(0.0f, duckHoldSec_ - dt);
    } else if (duckFactor_ < 1.0f) {
        duckFactor_ = std::min(1.0f, duckFactor_ + dt / duckRecoverSec_);
        updateBgmGains();
    }

    if (crossfadeProgress_ < 1.0f) {
        crossfadeProgress_ = std::min(1.0f, crossfadeProgress_ + dt / bgmFadeSec_);
        updateBgmGains();
        if (crossfadeProgress_ >= 1.0f && fadingBgmStream_) {
            SDL_DestroyAudioStream(fadingBgmStream_);
            fadingBgmStream_ = nullptr;
        }
    }

    if (ambientCrossfadeProgress_ < 1.0f) {
        ambientCrossfadeProgress_ = std::min(1.0f, ambientCrossfadeProgress_ + dt / ambientFadeSec_);
        updateAmbientGains();
        if (ambientCrossfadeProgress_ >= 1.0f && fadingAmbientStream_) {
            SDL_DestroyAudioStream(fadingAmbientStream_);
            fadingAmbientStream_ = nullptr;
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
    duckFactor_ = 1.0f;
    duckHoldSec_ = 0.0f;
    for (auto*& s : sfxStreams_) {
        if (s) SDL_DestroyAudioStream(s);
        s = nullptr;
    }
    currentBgm_ = nullptr;
    currentTrackId_.clear();
    currentAmbient_ = nullptr;
    currentAmbientId_.clear();
    cache_.clear();
    variantCache_.clear();
    lastVariantIdx_.clear();
}

void AudioEngine::setMuted(bool muted) {
    muted_ = muted;
    updateBgmGains();
    updateAmbientGains();
    for (auto* s : sfxStreams_) {
        if (s) SDL_SetAudioStreamGain(s, muted_ ? 0.0f : perceptualGain(sfxVolume_));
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
    updateBgmGains();
}

void AudioEngine::setAmbientVolume(float v) {
    ambientVolume_ = std::clamp(v, 0.0f, 1.0f);
    updateAmbientGains();
}

void AudioEngine::setSfxVolume(float v) {
    sfxVolume_ = std::clamp(v, 0.0f, 1.0f);
    if (!muted_) {
        const float g = perceptualGain(sfxVolume_);
        for (auto* s : sfxStreams_) {
            if (s) SDL_SetAudioStreamGain(s, g);
        }
    }
}

} // namespace morgana::audio
