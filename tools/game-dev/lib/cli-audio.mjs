import fs from 'node:fs';
import path from 'node:path';
import { SFX_GENRES, generateSfxFromSpec, listSfxPresetsByGenre, synthesizeSfxVariations, synthesizeWav } from '../sfx-gen.mjs';
import { writeAudioFile } from './ogg-encode.mjs';
import {
  AMBIENT_PRESETS, MUSIC_GENRES, MUSIC_PRESETS, encodePresetToMidiBuffer,
  generateAmbientFromSpec, generateMusic, generateMusicFromSpec,
  listMusicPresetsByGenre, synthesizeAmbient, synthesizeMusic,
} from '../music-gen.mjs';
import { GENRE_AUDIO_PACKS, buildAudioGallery, generateAudioPack, loopifyAudioFile } from '../audio-studio.mjs';
import { checkGameAudio } from '../audio-check.mjs';

export async function handleAudioCommand(cmd, positionals, flags) {
  if (cmd === 'sfx') {
    if (flags['list-genres']) {
      console.log('Available SFX genres:', SFX_GENRES.join(', '));
      return true;
    }
    if (flags['list-presets']) {
      const genre = typeof flags.genre === 'string' ? flags.genre : undefined;
      const list = listSfxPresetsByGenre(genre);
      console.log(`Available SFX presets (${list.length}):`, list.map((p) => p.id).join(', '));
      return true;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.wav|ogg> for sfx --preset');
      }
      const outPath = path.resolve(flags.out);
      const seed = flags.seed !== undefined ? Number(flags.seed) : undefined;
      const quality = flags.quality !== undefined ? Number(flags.quality) : 5;
      const variations = flags.variations !== undefined ? Number(flags.variations) : 0;
      if (variations > 1) {
        const ext = path.extname(outPath) || '.wav';
        const base = outPath.slice(0, -ext.length);
        const vars = synthesizeSfxVariations({ preset: flags.preset, seed }, variations);
        let written = 0;
        for (const v of vars) {
          const vp = `${base}_${v.index}${ext}`;
          if (fs.existsSync(vp) && !flags.force) continue;
          writeAudioFile(vp, v.wav, { quality });
          written++;
        }
        console.log(`Generated ${written} variation(s) for ${flags.preset} -> ${base}_*${ext}`);
        return true;
      }
      if (fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return true;
      }
      const wav = synthesizeWav({ preset: flags.preset, seed });
      writeAudioFile(outPath, wav, { quality });
      console.log(`Generated ${outPath} (preset=${flags.preset})`);
      return true;
    }
    if (typeof flags.spec === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <dir> for sfx --spec');
      }
      const res = generateSfxFromSpec(flags.spec, flags.out, {
        force: Boolean(flags.force),
        format: typeof flags.format === 'string' ? flags.format : undefined,
        quality: flags.quality !== undefined ? Number(flags.quality) : undefined,
        variations: flags.variations !== undefined ? Number(flags.variations) : undefined,
      });
      console.log(`SFX spec -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
      return true;
    }
    throw new Error('sfx requires --list-presets, --list-genres, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'music') {
    if (flags['list-genres']) {
      console.log('Available music genres:', MUSIC_GENRES.join(', '));
      return true;
    }
    if (flags['list-presets']) {
      const genre = typeof flags.genre === 'string' ? flags.genre : undefined;
      const list = listMusicPresetsByGenre(genre);
      console.log(`Available music presets (${list.length}):`, list.map((p) => p.id).join(', '));
      return true;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.ogg|wav|mid> for music --preset');
      }
      const outPath = path.resolve(flags.out);
      if (!flags['dry-run'] && fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return true;
      }
      if (outPath.toLowerCase().endsWith('.mid') || flags['export-midi']) {
        const mid = encodePresetToMidiBuffer({
          preset: flags.preset,
          bars: flags.bars !== undefined ? Number(flags.bars) : undefined,
          bpm: flags.bpm !== undefined ? Number(flags.bpm) : undefined,
          seed: flags.seed !== undefined ? Number(flags.seed) : undefined,
        });
        fs.mkdirSync(path.dirname(outPath), { recursive: true });
        fs.writeFileSync(outPath, mid);
        console.log(`Generated MIDI ${outPath} (${mid.length} bytes, preset=${flags.preset})`);
        return true;
      }
      const res = await generateMusic({
        preset: flags.preset,
        backend: typeof flags.backend === 'string' ? flags.backend : 'synth',
        model: typeof flags.model === 'string' ? flags.model : undefined,
        soundfont: typeof flags.soundfont === 'string' ? flags.soundfont : undefined,
        midi: typeof flags.midi === 'string' ? flags.midi : undefined,
        prompt: typeof flags.prompt === 'string' ? flags.prompt : undefined,
        previousInteractionId: typeof flags['edit-from'] === 'string' ? flags['edit-from'] : undefined,
        referenceAudioPath: typeof flags['ref-audio'] === 'string' ? flags['ref-audio'] : undefined,
        biblePath: typeof flags.bible === 'string' ? flags.bible : undefined,
        loopify: !Boolean(flags['no-loopify']),
        bars: flags.bars !== undefined ? Number(flags.bars) : undefined,
        bpm: flags.bpm !== undefined ? Number(flags.bpm) : undefined,
        seed: flags.seed !== undefined ? Number(flags.seed) : undefined,
        dryRun: Boolean(flags['dry-run']),
      });
      if (flags['dry-run']) {
        console.log(JSON.stringify(res, null, 2));
        return true;
      }
      writeAudioFile(outPath, res.wav, { quality: flags.quality !== undefined ? Number(flags.quality) : 5 });
      const extra = res.interactionId ? ` interactionId=${res.interactionId}` : '';
      console.log(`Generated ${outPath} (preset=${flags.preset}, backend=${res.backend}${extra})`);
      return true;
    }
    if (typeof flags.spec === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <dir> for music --spec');
      }
      const res = generateMusicFromSpec(flags.spec, flags.out, {
        force: Boolean(flags.force),
        format: typeof flags.format === 'string' ? flags.format : undefined,
        quality: flags.quality !== undefined ? Number(flags.quality) : undefined,
      });
      console.log(`Music spec -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
      return true;
    }
    throw new Error('music requires --list-presets, --list-genres, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'ambient') {
    if (flags['list-presets']) {
      console.log('Available ambient presets:', Object.keys(AMBIENT_PRESETS).join(', '));
      return true;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.ogg|wav> for ambient --preset');
      }
      const outPath = path.resolve(flags.out);
      if (fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return true;
      }
      const wav = synthesizeAmbient({
        preset: flags.preset,
        duration: flags.duration !== undefined ? Number(flags.duration) : undefined,
        seed: flags.seed !== undefined ? Number(flags.seed) : undefined,
      });
      writeAudioFile(outPath, wav, { quality: flags.quality !== undefined ? Number(flags.quality) : 5 });
      console.log(`Generated ${outPath} (preset=${flags.preset})`);
      return true;
    }
    if (typeof flags.spec === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <dir> for ambient --spec');
      }
      const res = generateAmbientFromSpec(flags.spec, flags.out, {
        force: Boolean(flags.force),
        format: typeof flags.format === 'string' ? flags.format : undefined,
        quality: flags.quality !== undefined ? Number(flags.quality) : undefined,
      });
      console.log(`Ambient spec -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
      return true;
    }
    throw new Error('ambient requires --list-presets, --preset <name>, or --spec <spec.json>');
  }


  if (cmd === 'audio-pack') {
    const gameDir = positionals[1];
    if (!gameDir) throw new Error('Usage: audio-pack <game-dir> [--genre <g>] [--backend synth|sf2|lyria] [--format ogg|wav] [--variations <n>] [--bars <n>] [--dry-run] [--force]');
    const res = await generateAudioPack(gameDir, {
      genre: typeof flags.genre === 'string' ? flags.genre : undefined,
      backend: typeof flags.backend === 'string' ? flags.backend : 'synth',
      soundfont: typeof flags.soundfont === 'string' ? flags.soundfont : undefined,
      format: typeof flags.format === 'string' ? flags.format : undefined,
      variations: flags.variations !== undefined ? Number(flags.variations) : 0,
      bars: flags.bars !== undefined ? Number(flags.bars) : undefined,
      quality: flags.quality !== undefined ? Number(flags.quality) : 5,
      dryRun: Boolean(flags['dry-run']),
      force: Boolean(flags.force),
    });
    if (flags.json || flags['dry-run']) console.log(JSON.stringify(res, null, 2));
    else console.log(`audio-pack (${res.genre}, ${res.format}): ${res.generated.length} generated, ${res.skipped.length} skipped -> ${res.gameDir}`);
    return true;
  }

  if (cmd === 'audio-loopify') {
    const inputPath = positionals[1];
    if (!inputPath || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: audio-loopify <in.wav|ogg|mp3> --out <out.ogg|wav> [--target-sec <n>] [--crossfade-sec <n>]');
    }
    const res = loopifyAudioFile(inputPath, flags.out, {
      targetSec: flags['target-sec'] !== undefined ? Number(flags['target-sec']) : undefined,
      crossfadeSec: flags['crossfade-sec'] !== undefined ? Number(flags['crossfade-sec']) : 1.5,
      quality: flags.quality !== undefined ? Number(flags.quality) : 5,
    });
    console.log(`Loopified -> ${res.outPath} (seamDelta ${res.before.seamDelta} -> ${res.after.seamDelta}, duration ${res.after.durationSec}s)`);
    return true;
  }

  if (cmd === 'audio-gallery') {
    const gameDir = positionals[1];
    if (!gameDir) throw new Error('Usage: audio-gallery <game-dir> [--out build/audio-gallery.html]');
    const outPath = typeof flags.out === 'string' ? flags.out : path.join('build', 'audio-gallery.html');
    const res = buildAudioGallery(gameDir, outPath);
    console.log(`Audio QA Gallery -> ${res.outPath} (genre=${res.genre}, music=${res.musicCount}, sounds=${res.soundCount})`);
    return true;
  }

  if (cmd === 'audio-check') {
    const gameDir = positionals[1];
    if (!gameDir) throw new Error('Usage: audio-check <game-dir> [--normalize] [--trim-silence] [--audit-refs] [--json]');
    const res = checkGameAudio(gameDir, {
      normalize: Boolean(flags.normalize),
      trimSilence: Boolean(flags['trim-silence']),
      auditRefs: Boolean(flags['audit-refs']),
      quality: flags.quality !== undefined ? Number(flags.quality) : 5,
    });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`audio-check (${res.gameDir}): ${res.fileCount} file(s), ${(res.totalBytes / 1024).toFixed(1)} KB, ${res.errors.length} error(s), ${res.warnings.length} warning(s)`);
      for (const e of res.errors) console.error('ERROR:', e);
      for (const w of res.warnings) console.warn('WARN:', w);
    }
    if (!res.ok) process.exit(1);
    return true;
  }

  return false;
}
