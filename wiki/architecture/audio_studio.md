---
type: Architecture
title: "Audio Studio: Multi-Genre SFX, Music & Ambient Pipeline"
description: "Offline deterministic DSP synthesis, Lyria 4 Interactions API & FluidSynth SF2 backends, genre audio packs, seamless loopification, QA gallery, and runtime audio upgrades."
tags: [audio, music, sfx, tooling, dsp, client]
code: ["tools/game-dev/lib/dsp.mjs", "tools/game-dev/lib/dsp-fx.mjs", "tools/game-dev/lib/music-instruments.mjs", "tools/game-dev/lib/music-genres.mjs", "tools/game-dev/sfx-gen.mjs", "tools/game-dev/lib/sfx-recipe-helpers.mjs", "tools/game-dev/lib/sfx-presets-a.mjs", "tools/game-dev/lib/sfx-presets-b.mjs", "tools/game-dev/music-gen.mjs", "tools/game-dev/audio-studio.mjs", "tools/game-dev/audio-check.mjs", "client-cpp/src/audio/AudioEngine.cpp"]
symbols: ["SFX_PRESETS", "MUSIC_PRESETS", "AMBIENT_PRESETS", "GENRE_AUDIO_PACKS", "AudioEngine", "composeArrangement", "loopifyStereoPcm"]
generated: { by: gemini-neon-high, at: 2026-12-19T22:50:00Z }
stale_after: 2027-06-19T00:00:00Z
---

# Audio Studio: Multi-Genre SFX, Music & Ambient Pipeline

Morgana Engine includes a complete offline-to-runtime audio studio in `tools/game-dev/` paired with a dual-channel spatial audio engine in `client-cpp/` so games of any genre can ship professional, cohesive, seamlessly looping sound effects, ambient beds, and background music without leaving the engine workflow.

## Architecture

1. **DSP Core (`tools/game-dev/lib/dsp.mjs`)**: Zero-dependency, deterministic 44.1 kHz stereo engine featuring PolyBLEP anti-aliased oscillators (`saw`, `square`, `pulse`, `triangle`, `sine`, unison supersaw), colored noise generators (`white`, `pink`, `brown`, `crackle`, 15-bit NES `lfsr`), RBJ Audio EQ Cookbook biquad filters, 2/3-operator FM synthesis, modal physical-modeling filter banks, upgraded Karplus-Strong plucks, stereo chorus, ping-pong delay, 6-comb/3-allpass Freeverb/Schroeder reverb Tank (`room`, `chamber`, `hall`, `cathedral`, `cavern`), Mid-Side width, 25 Hz DC blocker + 3-band EQ + RMS compressor + soft-clip limiter mastering chain, pure-JS 16-bit WAV decode, signal/LUFS/correlation analysis, and seamless `loopifyStereoPcm` splicing.
2. **Multi-Genre SFX Studio (`tools/game-dev/sfx-gen.mjs`)**: 85+ layered stereo presets across 8 genres/categories (`core_ui`, `footsteps`, `fantasy_rpg`, `cozy_farming`, `dark_roguelike`, `scifi_cyberpunk`, `horror_mystery`, `retro_chiptune`), plus `synthesizeSfxVariations` (subtle pitch, filter, decay, and seed shifts exported as `<name>_1..N.ogg`) and full backwards compatibility with legacy single-layer recipes.
3. **Multi-Genre Music & Ambient Studio (`tools/game-dev/lib/music-instruments.mjs`, `lib/music-genres.mjs`, `music-gen.mjs`)**:
   - 18 stereo instrument voices (`guitar`, `harp`, `lute`, `piano`, `flute`, `bass`, `chime`, `marimba`, `strings`, `brass`, `organ`, `pad`, `synth_lead`, `synth_bass`, `arp_synth`, `chip_pulse`, `chip_square`, `chip_tri`) + 15 drum/percussion voices (`kick`, `snare`, `hihat_closed`, `hihat_open`, `shaker`, `tambourine`, `timpani`, `taiko`, `rimshot`, `cyber_kick`, `cyber_snare`, `hand_drum`, `chip_kick`, `chip_snare`, `chip_hat`).
   - 32 music presets across all genres sharing a deterministic A–A'–B–A' arranger (`composeArrangement`) for both offline DSP rendering and multi-track Format-1 MIDI export (including Channel 10 GM percussion).
   - 14 ambient soundscape loops (`birdsong`, `rain`, `hearth`, `creek`, `storm`, `wind_howl`, `forest_night`, `dungeon_drip`, `tavern_murmur`, `ocean_waves`, `scifi_hum`, `cyber_rain`, `crypt_drone`, `market_day`).
   - Three music backends: deterministic offline `synth`, FluidSynth `sf2`, and Google's **Lyria 4** via the official `v1beta/interactions` API (`lyria-4`, `lyria-3.5`, `lyria-3-clip-preview`, supporting multi-turn `previous_interaction_id` edits, purely instrumental audio references, and `audio-bible.json` style prompts). External audio is normalized and passed through `loopifyStereoPcm`.
4. **Genre Packs, Audio Bible, Mastering QA & Audition Gallery (`audio-studio.mjs`, `audio-check.mjs`)**:
   - `audio-pack <game-dir>` auto-detects game genre, scans `data/` for referenced tracks/ambients/surfaces/events, writes `audio-bible.json` (if missing) and `audio-provenance.json`, and generates missing `.ogg`/`.wav` assets without overwriting existing files (Mandate #9).
   - `audio-loopify` converts any `.wav`/`.ogg`/`.mp3` into a seamlessly looping mastered track.
   - `audio-gallery` emits a dark-themed HTML5 audition gallery with a dual-channel BGM/Ambient mixer, "Test Loop Seam (-2.5s)" button, and SFX pitch-jitter audition buttons.
   - `audio-check --audit-refs` reports LUFS, peak/RMS, crest factor, DC offset, stereo correlation, clipping, loop-seam delta, `audio-bible.json` thresholds, and missing `data/` references.
5. **Runtime Engine Integration**:
   - `EventCommand.PlayMusic` (`play_music`) and `EventCommand.PlayAmbient` (`play_ambient`) with `ContentValidation`, `WorldSimulationEvent.MusicChanged`/`AmbientChanged`, `ServerPacket.PlayMusic`/`PlayAmbient` (`s_play_music`/`s_play_ambient`), and F1 Event Editor support.
   - Lua bindings `world.play_sound`, `world.play_music`, and `world.play_ambient` (capability `message`, documented in `docs/API_REFERENCE.md`).
   - `client-cpp` `AudioEngine`: 16-voice smart-reuse SFX pool, equal-power crossfades with configurable duration, perceptual volume curve, automatic BGM ducking for stingers, automatic `_1.._8` non-repeating SFX variation discovery, spatial panning/attenuation (`playSfxAt`), and region-aware BGM/ambient switching (`MapRegion`).

## CLI & MCP

CLI (`tools/game-dev/cli.mjs`): `sfx`, `music`, `ambient`, `audio-pack`, `audio-loopify`, `audio-gallery`, `audio-check`.
Unified MCP (`tools/game-dev/mcp.mjs`): `audio_generate_sfx`, `audio_generate_music`, `audio_generate_ambient`, `audio_generate_pack`, `audio_loopify`, `audio_gallery`, `audio_check`.
