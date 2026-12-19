#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { createGame, runInteractiveCreate } from './create.mjs';
import { inspectGameAssets } from './assets.mjs';
import { exportGame } from './export.mjs';
import { packAtlas } from './atlas-pack.mjs';
import { compileDialoguePath, decompileDialogue } from './dlg-compile.mjs';
import { generateLuaTypes } from './lua-tools.mjs';
import { optimizeGameAssets } from './png-optimize.mjs';
import { SFX_GENRES, SFX_PRESETS, generateSfxFromSpec, listSfxPresetsByGenre, synthesizeSfxVariations, synthesizeWav } from './sfx-gen.mjs';
import { writeAudioFile } from './lib/ogg-encode.mjs';
import {
  AMBIENT_PRESETS,
  MUSIC_GENRES,
  MUSIC_PRESETS,
  encodePresetToMidiBuffer,
  generateAmbientFromSpec,
  generateMusic,
  generateMusicFromSpec,
  listMusicPresetsByGenre,
  synthesizeAmbient,
  synthesizeMusic,
} from './music-gen.mjs';
import { GENRE_AUDIO_PACKS, buildAudioGallery, generateAudioPack, loopifyAudioFile } from './audio-studio.mjs';
import { ILLUSTRATE_PRESETS, generateIllustration, generateIllustrationsFromSpec, generatePortraitSet } from './illustrate.mjs';
import { checkGameAudio } from './audio-check.mjs';
import { importSheet } from './import-sheet.mjs';
import { buildQaGallery } from './qa-gallery.mjs';
import { patchMapFile } from './patch-map.mjs';
import { applyContentBundle } from './apply-bundle.mjs';
import { auditArt } from './art-audit.mjs';
import { prepareSandbox } from './sandbox.mjs';
import { handleUnifiedMcp } from './mcp.mjs';
import { renderView } from './render-view.mjs';
import { runEventScenario } from './scenario-test.mjs';
import { makeApi, resolveConfig } from '../morgana-ctl/tools.mjs';
import { startWatcher } from './watch.mjs';
import { diffPngFiles } from './img-diff.mjs';
import { auditEconomy } from './economy.mjs';
import { startNetSim } from './net-sim.mjs';
import { analyzeDependencies, buildWorldMapHtml, formatMermaidGraph } from './dep-graph.mjs';
import { applyAutotileRules } from './autotile.mjs';
import { importLdtkWorld } from './ldtk-import.mjs';
import { checkI18nLocale, extractI18nStrings, writeI18nOutput } from './i18n.mjs';
import { syncAsepriteAssets } from './aseprite-sync.mjs';
import { inspectSaveData } from './save-inspect.mjs';
import { launchMultiClient } from './multi-client.mjs';
import { findOrphanAssets, findReferences } from './refs.mjs';
import { simulateBalanceCurves } from './balance-sim.mjs';
import { buildPatchManifest, diffPatchManifests } from './patch-manifest.mjs';

function parseArgs(argv) {
  const positionals = [];
  const flags = {};
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg.startsWith('--')) {
      const key = arg.slice(2);
      const next = argv[i + 1];
      if (next !== undefined && !next.startsWith('--')) {
        flags[key] = next;
        i++;
      } else {
        flags[key] = true;
      }
    } else {
      positionals.push(arg);
    }
  }
  return { positionals, flags };
}

function printUsage() {
  console.log(`morgana-game: Fast game manifest, generator & sanity checker for Morgana Engine games

Usage:
  node tools/game-dev/cli.mjs create [--name <name>] [--genre blank|rpg|mmorpg|roguelike|farming|roleplay] [--skin classic|terminal] [--dir <path>] [--id <slug>] [--flat] [--no-agents] [--git]
  node tools/game-dev/cli.mjs index <game-dir> [--write] [--out <file>]
  node tools/game-dev/cli.mjs check <game-dir> [--json]
  node tools/game-dev/cli.mjs lua-types <game-dir> [--write] [--force]
  node tools/game-dev/cli.mjs assets <game-dir> [--write-ui-heights] [--sheet <out.html>] [--optimize] [--dry-run] [--json]
  node tools/game-dev/cli.mjs sfx (--list-presets [--genre <g>] | --list-genres | --preset <name> --out <file.wav|ogg> [--variations <n>] [--seed <n>] | --spec <spec.json> --out <dir> [--format wav|ogg] [--variations <n>]) [--force]
  node tools/game-dev/cli.mjs music (--list-presets [--genre <g>] | --list-genres | --preset <name> --out <file.ogg|wav|mid> [--backend auto|synth|sf2|lyria] [--model <lyria-4|lyria-3.5|lyria-3-clip-preview>] [--soundfont <file.sf2>] [--midi <file.mid>] [--prompt <text>] [--edit-from <interactionId>] [--ref-audio <file.wav|mp3>] [--bible <audio-bible.json>] [--no-loopify] [--bars <n>] [--bpm <n>] [--seed <n>] | --spec <spec.json> --out <dir> [--format ogg|wav]) [--dry-run] [--force]
  node tools/game-dev/cli.mjs ambient (--list-presets | --preset <name> --out <file.ogg|wav> [--duration <sec>] [--seed <n>] | --spec <spec.json> --out <dir> [--format ogg|wav]) [--force]
  node tools/game-dev/cli.mjs audio-pack <game-dir> [--genre <g>] [--backend synth|sf2|lyria] [--format ogg|wav] [--variations <n>] [--bars <n>] [--dry-run] [--force]
  node tools/game-dev/cli.mjs audio-loopify <in.wav|ogg|mp3> --out <out.ogg|wav> [--target-sec <n>] [--crossfade-sec <n>]
  node tools/game-dev/cli.mjs audio-gallery <game-dir> [--out build/audio-gallery.html]
  node tools/game-dev/cli.mjs audio-check <game-dir> [--normalize] [--trim-silence] [--audit-refs] [--json]
  node tools/game-dev/cli.mjs illustrate (--list-presets | --preset <name> --out <file.png> [--prompt <text>] [--input <png>] [--style-ref <png>] [--remove-bg] [--tolerance <n>] [--pixelize <WxH>] [--palette <#hex,...>] [--outline [#hex]] [--width <n>] [--height <n>] [--backend auto|gemini|comfyui|procedural] [--comfyui-url <url>] [--seed <n>] | --spec <manifest.json> --out <dir>) [--dry-run] [--force]
  node tools/game-dev/cli.mjs portraits --name <id> --out <dir> [--prompt <text>] [--expressions neutral,happy,sad,surprised,blush] [--style-ref <png>] [--remove-bg] [--backend auto|gemini|comfyui|procedural] [--seed <n>] [--dry-run] [--force]
  node tools/game-dev/cli.mjs import-sheet <input.png> --out <out.png> [--format rpgmaker-char|lpc|tileset] [--tile-size <n>] [--force]
  node tools/game-dev/cli.mjs qa-gallery <game-dir> [--out build/qa-gallery.html]
  node tools/game-dev/cli.mjs patch-map <map.json> --ops <ops.json> [--out <file.json>] [--dry-run]
  node tools/game-dev/cli.mjs apply-bundle <game-dir> --bundle <bundle.json> [--dry-run]
  node tools/game-dev/cli.mjs art-audit <game-dir> [--json]
  node tools/game-dev/cli.mjs sandbox <game-dir> [--dry-run] [--out <sandbox.json>]
  node tools/game-dev/cli.mjs render-view <game-dir> --map <id> --out <file.png> [--weather <type>] [--time-permille <0..999>] [--camera-x <x>] [--camera-y <y>] [--tilt <deg>] [--frames <n>] [--dry-run]
  node tools/game-dev/cli.mjs scenario <scenario.json> [--url <adminUrl>] [--data <server-data>] [--token <tok>]
  node tools/game-dev/cli.mjs mcp
  node tools/game-dev/cli.mjs atlas <input-dir> --out <basepath> [--padding <n>] [--max-width <n>] [--pot]
  node tools/game-dev/cli.mjs dialogue <file-or-dir> --out <events-dir> [--force]
  node tools/game-dev/cli.mjs watch <game-dir> [--admin <url>] [--token <tok>] [--data <server-data>] [--dialogues <dir>] [--sfx-spec <file>]
  node tools/game-dev/cli.mjs img-diff <a.png> <b.png> [--out <diff.png>] [--threshold <0..255>] [--max-diff-pct <pct>] [--json]
  node tools/game-dev/cli.mjs economy <game-dir> [--json]
  node tools/game-dev/cli.mjs net-sim --listen <port> --target <host:port> [--latency <ms>] [--jitter <ms>] [--drop <0..1>]
  node tools/game-dev/cli.mjs graph <game-dir> [--out <file.mmd>] [--json]
  node tools/game-dev/cli.mjs world-map <game-dir> --out <file.html>
  node tools/game-dev/cli.mjs autotile <map.json> --rules <autotiles.json> [--layer <n>] [--write]
  node tools/game-dev/cli.mjs import-ldtk <world.ldtk> --out <maps-dir> [--first-id <n>] [--force]
  node tools/game-dev/cli.mjs i18n (extract <game-dir> [--out <file.json|file.csv>] | check <game-dir> --locale <file.json>)
  node tools/game-dev/cli.mjs aseprite-sync <src-dir> --game <game-dir> [--aseprite <exe>] [--sub <sprites|icons|tilesets>] [--dry-run]
  node tools/game-dev/cli.mjs save-inspect <server-data-dir> [--diff <other-dir>] [--json]
  node tools/game-dev/cli.mjs multi-client --count <n> [--admin <url>] [--data <server-data>] [--client <exe>] [--connect <host:port>] [--dry-run]
  node tools/game-dev/cli.mjs refs <game-dir> (--type <item|npc|map|tileset> --id <n> | --orphans) [--json]
  node tools/game-dev/cli.mjs balance-sim <game-dir> [--max-level <n>] [--json]
  node tools/game-dev/cli.mjs dialogue-decompile <event.json> [--out <file.dlg>]
  node tools/game-dev/cli.mjs patch-manifest <dir> --out <manifest.json> [--diff <old-manifest.json>]
  node tools/game-dev/cli.mjs export <game-dir> --out <dir> [--target native|wasm|server-only] [--zip] [--force]
  node tools/game-dev/cli.mjs pixel <studio command...>   local RD Flow 64 pixel art (see tools/pixel-studio/README.md)`);
}

async function main() {
  const { positionals, flags } = parseArgs(process.argv.slice(2));
  const cmd = positionals[0];
  if (!cmd || cmd === '--help' || cmd === 'help') {
    printUsage();
    return;
  }

  if (cmd === 'create') {
    if (typeof flags.name === 'string' && flags.name.trim()) {
      const res = createGame({
        name: flags.name,
        genre: typeof flags.genre === 'string' ? flags.genre : 'rpg',
        skin: typeof flags.skin === 'string' ? flags.skin : 'classic',
        targetDir: typeof flags.dir === 'string' ? flags.dir : undefined,
        id: typeof flags.id === 'string' ? flags.id : undefined,
        flat: Boolean(flags.flat),
        agents: !Boolean(flags['no-agents']),
        initGit: Boolean(flags.git),
      });
      console.log(`Created "${flags.name}" (${res.genre}, ${res.skin}) at ${res.targetDir}`);
      console.log(`Game check: ${res.check.errors.length} error(s), ${res.check.warnings.length} warning(s)`);
      if (!res.check.ok) process.exit(1);
    } else {
      await runInteractiveCreate();
    }
    return;
  }

  if (cmd === 'sfx') {
    if (flags['list-genres']) {
      console.log('Available SFX genres:', SFX_GENRES.join(', '));
      return;
    }
    if (flags['list-presets']) {
      const genre = typeof flags.genre === 'string' ? flags.genre : undefined;
      const list = listSfxPresetsByGenre(genre);
      console.log(`Available SFX presets (${list.length}):`, list.map((p) => p.id).join(', '));
      return;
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
        return;
      }
      if (fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return;
      }
      const wav = synthesizeWav({ preset: flags.preset, seed });
      writeAudioFile(outPath, wav, { quality });
      console.log(`Generated ${outPath} (preset=${flags.preset})`);
      return;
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
      return;
    }
    throw new Error('sfx requires --list-presets, --list-genres, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'music') {
    if (flags['list-genres']) {
      console.log('Available music genres:', MUSIC_GENRES.join(', '));
      return;
    }
    if (flags['list-presets']) {
      const genre = typeof flags.genre === 'string' ? flags.genre : undefined;
      const list = listMusicPresetsByGenre(genre);
      console.log(`Available music presets (${list.length}):`, list.map((p) => p.id).join(', '));
      return;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.ogg|wav|mid> for music --preset');
      }
      const outPath = path.resolve(flags.out);
      if (!flags['dry-run'] && fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return;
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
        return;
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
        return;
      }
      writeAudioFile(outPath, res.wav, { quality: flags.quality !== undefined ? Number(flags.quality) : 5 });
      const extra = res.interactionId ? ` interactionId=${res.interactionId}` : '';
      console.log(`Generated ${outPath} (preset=${flags.preset}, backend=${res.backend}${extra})`);
      return;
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
      return;
    }
    throw new Error('music requires --list-presets, --list-genres, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'ambient') {
    if (flags['list-presets']) {
      console.log('Available ambient presets:', Object.keys(AMBIENT_PRESETS).join(', '));
      return;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.ogg|wav> for ambient --preset');
      }
      const outPath = path.resolve(flags.out);
      if (fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return;
      }
      const wav = synthesizeAmbient({
        preset: flags.preset,
        duration: flags.duration !== undefined ? Number(flags.duration) : undefined,
        seed: flags.seed !== undefined ? Number(flags.seed) : undefined,
      });
      writeAudioFile(outPath, wav, { quality: flags.quality !== undefined ? Number(flags.quality) : 5 });
      console.log(`Generated ${outPath} (preset=${flags.preset})`);
      return;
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
      return;
    }
    throw new Error('ambient requires --list-presets, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'illustrate') {
    if (flags['list-presets']) {
      console.log('Available illustrate presets:', Object.keys(ILLUSTRATE_PRESETS).join(', '));
      return;
    }
    if (typeof flags.spec === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <dir> for illustrate --spec');
      }
      const res = await generateIllustrationsFromSpec(flags.spec, flags.out, {
        backend: typeof flags.backend === 'string' ? flags.backend : undefined,
        comfyuiUrl: typeof flags['comfyui-url'] === 'string' ? flags['comfyui-url'] : undefined,
        dryRun: Boolean(flags['dry-run']),
        force: Boolean(flags.force),
      });
      console.log(`Illustrate spec -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
      return;
    }
    if (typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Missing --out <file.png> for illustrate');
    }
    const outPath = path.resolve(flags.out);
    if (!flags['dry-run'] && fs.existsSync(outPath) && !flags.force) {
      console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
      return;
    }
    const res = await generateIllustration({
      preset: typeof flags.preset === 'string' ? flags.preset : 'splash',
      prompt: typeof flags.prompt === 'string' ? flags.prompt : undefined,
      input: typeof flags.input === 'string' ? flags.input : undefined,
      styleRef: typeof flags['style-ref'] === 'string' ? flags['style-ref'] : undefined,
      removeBg: Boolean(flags['remove-bg']),
      tolerance: flags.tolerance !== undefined ? Number(flags.tolerance) : undefined,
      pixelize: typeof flags.pixelize === 'string' ? flags.pixelize : (flags.pixelize === true ? '64x64' : undefined),
      palette: typeof flags.palette === 'string' ? flags.palette : undefined,
      outline: flags.outline,
      width: flags.width !== undefined ? Number(flags.width) : undefined,
      height: flags.height !== undefined ? Number(flags.height) : undefined,
      backend: typeof flags.backend === 'string' ? flags.backend : 'auto',
      comfyuiUrl: typeof flags['comfyui-url'] === 'string' ? flags['comfyui-url'] : undefined,
      seed: flags.seed !== undefined ? Number(flags.seed) : undefined,
      dryRun: Boolean(flags['dry-run']),
    });
    if (flags['dry-run']) {
      console.log(JSON.stringify(res, null, 2));
      return;
    }
    fs.mkdirSync(path.dirname(outPath), { recursive: true });
    fs.writeFileSync(outPath, res.png);
    console.log(`Generated ${outPath} (${res.png.length} bytes, backend=${res.backend})`);
    return;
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
    return;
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
    return;
  }

  if (cmd === 'audio-gallery') {
    const gameDir = positionals[1];
    if (!gameDir) throw new Error('Usage: audio-gallery <game-dir> [--out build/audio-gallery.html]');
    const outPath = typeof flags.out === 'string' ? flags.out : path.join('build', 'audio-gallery.html');
    const res = buildAudioGallery(gameDir, outPath);
    console.log(`Audio QA Gallery -> ${res.outPath} (genre=${res.genre}, music=${res.musicCount}, sounds=${res.soundCount})`);
    return;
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
    return;
  }

  if (cmd === 'portraits') {
    if (typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: portraits --name <id> --out <dir> [--prompt <text>] [--expressions a,b,c] [--style-ref <png>] [--remove-bg] [--backend ...]');
    }
    const exprs = typeof flags.expressions === 'string'
      ? flags.expressions.split(',').map((s) => s.trim()).filter(Boolean)
      : undefined;
    const res = await generatePortraitSet({
      name: typeof flags.name === 'string' ? flags.name : 'npc',
      prompt: typeof flags.prompt === 'string' ? flags.prompt : undefined,
      expressions: exprs,
      outDir: flags.out,
      backend: typeof flags.backend === 'string' ? flags.backend : 'auto',
      styleRef: typeof flags['style-ref'] === 'string' ? flags['style-ref'] : undefined,
      width: flags.width !== undefined ? Number(flags.width) : 256,
      height: flags.height !== undefined ? Number(flags.height) : 256,
      seed: flags.seed !== undefined ? Number(flags.seed) : 1337,
      removeBg: Boolean(flags['remove-bg']),
      force: Boolean(flags.force),
      dryRun: Boolean(flags['dry-run']),
    });
    console.log(`Portraits -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
    return;
  }

  if (cmd === 'import-sheet') {
    const inputPath = positionals[1];
    if (!inputPath || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: import-sheet <input.png> --out <out.png> [--format rpgmaker-char|lpc|tileset] [--tile-size <n>] [--force]');
    }
    const res = importSheet(inputPath, flags.out, {
      format: typeof flags.format === 'string' ? flags.format : 'rpgmaker-char',
      tileSize: flags['tile-size'] !== undefined ? Number(flags['tile-size']) : 32,
      force: Boolean(flags.force),
    });
    if (res.skipped) console.log(`Skipped ${res.outPath}: ${res.reason}`);
    else console.log(`Imported ${res.format} -> ${res.outPath} (${res.width}x${res.height}, uiHeight=${res.uiHeight})`);
    return;
  }

  if (cmd === 'qa-gallery') {
    const gameDir = positionals[1];
    if (!gameDir) throw new Error('Usage: qa-gallery <game-dir> [--out build/qa-gallery.html]');
    const outPath = typeof flags.out === 'string' ? flags.out : path.join('build', 'qa-gallery.html');
    const res = buildQaGallery(gameDir, outPath);
    console.log(`QA Gallery -> ${res.outPath} (${JSON.stringify(res.counts)})`);
    return;
  }

  if (cmd === 'atlas') {
    const inputDir = positionals[1];
    if (!inputDir || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: atlas <input-dir> --out <basepath> [--padding <n>] [--max-width <n>] [--pot]');
    }
    const res = packAtlas(inputDir, flags.out, {
      padding: flags.padding !== undefined ? Number(flags.padding) : 1,
      maxWidth: flags['max-width'] !== undefined ? Number(flags['max-width']) : 2048,
      powerOfTwo: Boolean(flags.pot),
    });
    console.log(`Packed ${res.frameCount} frame(s) into ${res.pngPath} (${res.width}x${res.height}, ${res.bytes} B) + ${res.jsonPath}`);
    return;
  }

  if (cmd === 'dialogue') {
    const inputPath = positionals[1];
    if (!inputPath || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: dialogue <file-or-dir> --out <events-dir> [--force]');
    }
    const res = compileDialoguePath(inputPath, flags.out, { force: Boolean(flags.force) });
    console.log(`Dialogue -> ${res.outDir}: ${res.compiled.length} compiled, ${res.skipped.length} skipped`);
    return;
  }

  if (cmd === 'img-diff') {
    const [pA, pB] = [positionals[1], positionals[2]];
    if (!pA || !pB) throw new Error('Usage: img-diff <a.png> <b.png> [--out <diff.png>] [--threshold <n>] [--max-diff-pct <pct>] [--json]');
    const res = diffPngFiles(pA, pB, { out: flags.out, threshold: flags.threshold });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else console.log(`img-diff: ${res.diffPixels}/${res.totalPixels} pixel(s) differ (${res.mismatchPercent}%)${res.outPath ? ` -> ${res.outPath}` : ''}`);
    if (flags['max-diff-pct'] !== undefined && res.mismatchPercent > Number(flags['max-diff-pct'])) {
      process.exit(1);
    }
    return;
  }

  if (cmd === 'net-sim') {
    const target = String(flags.target || '');
    const [tHost, tPortStr] = target.includes(':') ? target.split(':') : ['127.0.0.1', target];
    const sim = await startNetSim({
      listenPort: Number(flags.listen || 7199),
      targetHost: tHost || '127.0.0.1',
      targetPort: Number(tPortStr),
      latencyMs: Number(flags.latency || 80),
      jitterMs: Number(flags.jitter || 20),
      dropRate: Number(flags.drop || 0),
    });
    console.log(`net-sim listening on ${sim.host}:${sim.port} -> ${tHost}:${tPortStr} (latency=${flags.latency || 80}ms, jitter=${flags.jitter || 20}ms, drop=${flags.drop || 0})`);
    await new Promise(() => {}); // Keep running until Ctrl+C
  }

  if (cmd === 'autotile') {
    const mapPath = positionals[1];
    if (!mapPath || typeof flags.rules !== 'string') throw new Error('Usage: autotile <map.json> --rules <autotiles.json> [--layer <n>] [--write]');
    const res = applyAutotileRules(mapPath, flags.rules, { layer: flags.layer, write: Boolean(flags.write) });
    console.log(`autotile (${res.mapPath}): ${res.changedTiles} tile(s) updated${res.wrote ? ' (written)' : ' (dry-run, pass --write to save)'}`);
    return;
  }

  if (cmd === 'import-ldtk') {
    const ldtkPath = positionals[1];
    if (!ldtkPath || typeof flags.out !== 'string') throw new Error('Usage: import-ldtk <world.ldtk> --out <maps-dir> [--first-id <n>] [--force]');
    const res = importLdtkWorld(ldtkPath, flags.out, { firstId: flags['first-id'], force: Boolean(flags.force) });
    console.log(`import-ldtk -> ${res.outDir}: ${res.imported.length} imported, ${res.skipped.length} skipped`);
    return;
  }

  if (cmd === 'aseprite-sync') {
    const srcDir = positionals[1];
    if (!srcDir || typeof flags.game !== 'string') throw new Error('Usage: aseprite-sync <src-dir> --game <game-dir> [--aseprite <exe>] [--sub <sprites|icons|tilesets>] [--dry-run]');
    const res = syncAsepriteAssets(srcDir, flags.game, { aseprite: flags.aseprite, sub: flags.sub, dryRun: Boolean(flags['dry-run']) });
    console.log(`aseprite-sync: ${res.jobs.length} source file(s), ${res.exported.length} exported${res.dryRun ? ' (dry-run)' : ''}`);
    return;
  }

  if (cmd === 'save-inspect') {
    const dataDir = positionals[1];
    if (!dataDir) throw new Error('Usage: save-inspect <server-data-dir> [--diff <other-dir>] [--json]');
    const res = inspectSaveData(dataDir, { diffDir: flags.diff });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`save-inspect (${res.dataDir}): ${res.totalFiles} file(s), ${res.totalBytes} B, ${res.accounts} account(s), ${res.characters} character(s), ${res.sqliteFiles.length} sqlite db(s)`);
      if (res.diff) console.log(`  diff vs ${res.diff.otherDir}: +${res.diff.added.length} -${res.diff.removed.length} ~${res.diff.changed.length}`);
    }
    return;
  }

  if (cmd === 'i18n') {
    const sub = positionals[1];
    const gDir = path.resolve(positionals[2] || '.');
    if (sub === 'extract') {
      const strings = extractI18nStrings(gDir);
      if (typeof flags.out === 'string') {
        const outP = writeI18nOutput(strings, flags.out);
        console.log(`i18n extract: ${Object.keys(strings).length} string(s) -> ${outP}`);
      } else {
        process.stdout.write(JSON.stringify(strings, null, 2) + '\n');
      }
      return;
    }
    if (sub === 'check') {
      if (typeof flags.locale !== 'string') throw new Error('Usage: i18n check <game-dir> --locale <file.json>');
      const res = checkI18nLocale(gDir, flags.locale);
      console.log(`i18n check: ${res.totalKeys} key(s), ${res.missing.length} missing, ${res.extra.length} extra`);
      if (!res.ok) process.exit(1);
      return;
    }
    throw new Error('Usage: i18n (extract <game-dir> [--out <file>] | check <game-dir> --locale <file.json>)');
  }

  if (cmd === 'dialogue-decompile') {
    const evPath = positionals[1];
    if (!evPath) throw new Error('Usage: dialogue-decompile <event.json> [--out <file.dlg>]');
    const doc = JSON.parse(fs.readFileSync(path.resolve(evPath), 'utf8'));
    const dlg = decompileDialogue(doc);
    if (typeof flags.out === 'string') {
      const absOut = path.resolve(flags.out);
      fs.mkdirSync(path.dirname(absOut), { recursive: true });
      fs.writeFileSync(absOut, dlg, 'utf8');
      console.log(`Decompiled ${evPath} -> ${absOut}`);
    } else {
      process.stdout.write(dlg);
    }
    return;
  }

  if (cmd === 'patch-manifest') {
    const dir = positionals[1];
    if (!dir) throw new Error('Usage: patch-manifest <dir> --out <manifest.json> [--diff <old-manifest.json>]');
    const manifest = buildPatchManifest(dir, { outPath: typeof flags.out === 'string' ? flags.out : undefined });
    if (typeof flags.diff === 'string') {
      const oldM = JSON.parse(fs.readFileSync(path.resolve(flags.diff), 'utf8'));
      const d = diffPatchManifests(oldM, manifest);
      console.log(`patch-manifest diff: +${d.added.length} ~${d.changed.length} -${d.removed.length} (${d.downloadBytes} B to download)`);
    } else {
      console.log(`patch-manifest: ${manifest.fileCount} file(s), ${manifest.totalBytes} B`);
    }
    return;
  }

  if (cmd === 'multi-client') {
    const res = await launchMultiClient(flags.count || 2, {
      adminUrl: typeof flags.admin === 'string' ? flags.admin : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      clientExe: typeof flags.client === 'string' ? flags.client : undefined,
      connect: typeof flags.connect === 'string' ? flags.connect : undefined,
      dryRun: Boolean(flags['dry-run']),
    });
    console.log(`multi-client${res.dryRun ? ' (dry-run)' : ''}: ${res.launched.length} client(s)`);
    for (const c of res.launched) console.log(`  ${c.username} -> ${c.connect}${c.pid ? ` (pid=${c.pid})` : ''}`);
    return;
  }

  const gameDir = path.resolve(positionals[1] || '.');

  if (cmd === 'refs') {
    const res = flags.orphans
      ? findOrphanAssets(gameDir)
      : findReferences(gameDir, flags.type || 'item', flags.id || 0);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else if (flags.orphans) {
      console.log(`Orphan assets (${gameDir}): ${res.orphans.length} unused PNG(s)`);
      for (const o of res.orphans) console.log(`  ${o}`);
    } else {
      console.log(`References to ${res.type} #${res.id}: ${res.refs.length}`);
      for (const r of res.refs) console.log(`  ${r}`);
    }
    return;
  }

  if (cmd === 'balance-sim') {
    const res = simulateBalanceCurves(gameDir, { maxLevel: flags['max-level'] });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`Balance simulation (${res.gameName || gameDir}, maxLevel=${res.maxLevel}, xpExpr="${res.xpExpr}"):`);
      for (const row of res.levels) {
        const vTxt = Object.entries(row.vitals).map(([k, v]) => `${k}=${v}`).join(' ');
        console.log(`  Lv ${String(row.level).padStart(2)}: xp=${row.xpRequired}${vTxt ? ' ' + vTxt : ''}`);
      }
    }
    return;
  }

  if (cmd === 'watch') {
    startWatcher(gameDir, {
      adminUrl: typeof flags.admin === 'string' ? flags.admin : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      dialoguesDir: typeof flags.dialogues === 'string' ? flags.dialogues : undefined,
      sfxSpec: typeof flags['sfx-spec'] === 'string' ? flags['sfx-spec'] : undefined,
    });
    console.log(`Watching ${gameDir} (Ctrl+C to stop)...`);
    await new Promise(() => {});
  }

  if (cmd === 'economy') {
    const res = auditEconomy(gameDir);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`Economy audit (${gameDir}): ${res.errors.length} error(s), ${res.warnings.length} warning(s)`);
      for (const e of res.errors) console.log(`  ERROR: ${e}`);
      for (const w of res.warnings) console.log(`  WARN:  ${w}`);
    }
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'graph') {
    const res = analyzeDependencies(gameDir);
    if (!res.ok) throw new Error(res.error);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else if (typeof flags.out === 'string') {
      const mmd = formatMermaidGraph(res);
      fs.mkdirSync(path.dirname(path.resolve(flags.out)), { recursive: true });
      fs.writeFileSync(path.resolve(flags.out), mmd, 'utf8');
      console.log(`Wrote Mermaid dependency graph (${res.keys.length} key(s)) -> ${path.resolve(flags.out)}`);
    } else {
      console.log(`Dependency graph (${gameDir}): ${res.keys.length} key(s), ${res.orphanedReaders.length} orphaned reader(s), ${res.orphanedWriters.length} orphaned writer(s)`);
      for (const k of res.orphanedReaders) console.log(`  ORPHAN READ:  [${k.kind}] ${k.key} <- ${k.readers.join(', ')}`);
      for (const k of res.orphanedWriters) console.log(`  ORPHAN WRITE: [${k.kind}] ${k.key} -> ${k.writers.join(', ')}`);
    }
    return;
  }

  if (cmd === 'world-map') {
    const out = typeof flags.out === 'string' ? flags.out : path.join(gameDir, 'world-map.html');
    const res = buildWorldMapHtml(gameDir, out);
    console.log(`World map (${res.mapCount} map(s)) -> ${res.outPath}`);
    return;
  }

  if (cmd === 'lua-types') {
    const res = generateLuaTypes(gameDir, { write: Boolean(flags.write), force: Boolean(flags.force) });
    if (res.wrote) {
      console.log(`Wrote ${res.typesPath} and ${res.luarcPath} (${res.api.registerHooks.length} hooks, ${res.api.worldMembers.length} world members, source=${res.api.source})`);
    } else {
      process.stdout.write(res.metaContent);
    }
    return;
  }

  if (cmd === 'index') {
    const md = generateGameIndex(gameDir);
    if (flags.write || flags.out) {
      const outPath = path.resolve(typeof flags.out === 'string' ? flags.out : path.join(gameDir, 'GAME_INDEX.md'));
      fs.writeFileSync(outPath, md, 'utf8');
      console.log(`Wrote ${outPath}`);
    } else {
      process.stdout.write(md);
    }
    return;
  }

  if (cmd === 'check') {
    const res = checkGame(gameDir);
    if (flags.json) {
      console.log(JSON.stringify(res, null, 2));
    } else {
      console.log(`Game check (${gameDir}): ${res.errors.length} error(s), ${res.warnings.length} warning(s)`);
      for (const e of res.errors) console.log(`  ERROR: ${e}`);
      for (const w of res.warnings) console.log(`  WARN:  ${w}`);
    }
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'assets') {
    if (flags.optimize) {
      const optRes = optimizeGameAssets(gameDir, { dryRun: Boolean(flags['dry-run']) });
      if (flags.json) {
        console.log(JSON.stringify(optRes, null, 2));
      } else {
        const tag = optRes.dryRun ? ' (dry-run)' : '';
        console.log(`PNG optimize${tag} (${optRes.gameDir}): ${optRes.filesOptimized}/${optRes.filesScanned} file(s) shrunk, saved ${optRes.bytesSaved} byte(s)`);
        for (const d of optRes.details) {
          console.log(`  ${d.file}: ${d.originalBytes} -> ${d.optimizedBytes} (-${d.bytesSaved} B)`);
        }
      }
      return;
    }
    const res = inspectGameAssets(gameDir, {
      writeUiHeights: Boolean(flags['write-ui-heights']),
      sheet: typeof flags.sheet === 'string' ? flags.sheet : undefined,
    });
    if (flags.json) {
      console.log(JSON.stringify(res, null, 2));
    } else {
      console.log(`Asset scan (${res.gameDir}): ${res.count} PNG(s), ${res.warnings.length} warning(s)`);
      for (const w of res.warnings) console.log(`  WARN: ${w}`);
      if (res.wroteUiHeights) console.log(`Updated sprites.uiHeights in game.json (${Object.keys(res.uiHeights).length} sprite(s)).`);
      if (res.sheetPath) console.log(`Wrote contact sheet: ${res.sheetPath}`);
    }
    return;
  }

  if (cmd === 'patch-map') {
    const mapPath = positionals[1];
    if (!mapPath || typeof flags.ops !== 'string') throw new Error('Usage: patch-map <map.json> --ops <ops.json> [--out <file>] [--dry-run]');
    const ops = JSON.parse(fs.readFileSync(path.resolve(flags.ops), 'utf8'));
    const res = patchMapFile(mapPath, Array.isArray(ops) ? ops : (ops.ops || []), { outPath: typeof flags.out === 'string' ? flags.out : null, dryRun: Boolean(flags['dry-run']) });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'apply-bundle') {
    const gDir = positionals[1] || gameDir;
    if (typeof flags.bundle !== 'string') throw new Error('Usage: apply-bundle <game-dir> --bundle <bundle.json> [--dry-run]');
    const bundle = JSON.parse(fs.readFileSync(path.resolve(flags.bundle), 'utf8'));
    const res = applyContentBundle(gDir, bundle, { dryRun: Boolean(flags['dry-run']) });
    console.log(JSON.stringify(res, null, 2));
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'art-audit') {
    const res = auditArt(positionals[1] || gameDir);
    console.log(JSON.stringify(res, null, 2));
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'sandbox') {
    const res = await prepareSandbox(positionals[1] || gameDir, { dryRun: Boolean(flags['dry-run']), manifestOut: typeof flags.out === 'string' ? flags.out : null });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'render-view') {
    const res = renderView({
      gameDir: positionals[1] || gameDir,
      mapId: Number(flags.map ?? 1),
      outPath: typeof flags.out === 'string' ? flags.out : 'build/render_view.png',
      weather: typeof flags.weather === 'string' ? flags.weather : '',
      timePermille: flags['time-permille'] !== undefined ? Number(flags['time-permille']) : null,
      cameraX: flags['camera-x'] !== undefined ? Number(flags['camera-x']) : null,
      cameraY: flags['camera-y'] !== undefined ? Number(flags['camera-y']) : null,
      tilt: flags.tilt !== undefined ? Number(flags.tilt) : null,
      frames: Number(flags.frames ?? 3),
      dumpTelemetry: typeof flags['dump-telemetry'] === 'string' ? flags['dump-telemetry'] : '',
      dryRun: Boolean(flags['dry-run']),
    });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'scenario') {
    const scenPath = positionals[1];
    if (!scenPath) throw new Error('Usage: scenario <scenario.json> [--url <adminUrl>] [--data <server-data>]');
    const fsData = JSON.parse(fs.readFileSync(path.resolve(scenPath), 'utf8'));
    const api = makeApi(resolveConfig({
      url: typeof flags.url === 'string' ? flags.url : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
    }));
    const res = await runEventScenario(fsData, api);
    console.log(JSON.stringify(res, null, 2));
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'pixel') {
    // Local RD Flow 64 pixel art (tools/pixel-studio): every argument after `pixel` goes to the studio unchanged.
    const { runStudio } = await import('./pixel-studio.mjs');
    const rest = process.argv.slice(process.argv.indexOf('pixel') + 1);
    console.log(JSON.stringify(runStudio(rest), null, 2));
    return;
  }

  if (cmd === 'mcp') {
    const readline = await import('node:readline');
    const rl = readline.createInterface({ input: process.stdin });
    rl.on('line', async (line) => {
      if (!line.trim()) return;
      let msg;
      try { msg = JSON.parse(line); } catch {
        process.stdout.write(JSON.stringify({ jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }) + '\n');
        return;
      }
      const reply = await handleUnifiedMcp(msg);
      if (reply) process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...reply }) + '\n');
    });
    rl.on('close', () => process.exit(0));
    process.stderr.write('morgana-dev unified MCP server ready\n');
    return;
  }

  if (cmd === 'export') {
    if (typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Missing --out <dir> for export');
    }
    const res = exportGame(gameDir, flags.out, {
      target: typeof flags.target === 'string' ? flags.target : 'server-only',
      zip: Boolean(flags.zip),
      force: Boolean(flags.force),
    });
    console.log(`Exported ${res.manifest.gameName} (${res.manifest.target}) -> ${res.outDir}`);
    if (res.zipPath) console.log(`Archive: ${res.zipPath}`);
    return;
  }

  throw new Error(`Unknown command '${cmd}'. Run with --help for usage.`);
}

main().catch((err) => {
  console.error(`game-dev error: ${err.message}`);
  process.exit(1);
});
