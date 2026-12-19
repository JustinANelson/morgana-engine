// Headless wrapper around the native C++ client for rendering the real game view to PNG (G1).
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(here, '..', '..');

export function resolveClientBinary() {
  const isWin = process.platform === 'win32';
  return path.join(repoRoot, 'client-cpp', 'build', isWin ? 'morgana_client.exe' : 'morgana_client');
}

/**
 * Renders a map with the real C++20/SDL3 client (lighting, roofs, fringe layers, weather, tilt) to a PNG.
 */
export function renderView({
  gameDir,
  mapId = 1,
  outPath = 'build/render_view.png',
  weather = '',
  timePermille = null,
  cameraX = null,
  cameraY = null,
  tilt = null,
  frames = 3,
  dumpTelemetry = '',
  dryRun = false,
} = {}) {
  const absGame = path.resolve(gameDir);
  const absOut = path.resolve(outPath);
  const bin = resolveClientBinary();
  const args = [
    '--game', absGame,
    '--map', String(mapId),
    '--screenshot', absOut,
    '--exit-after-frames', String(Math.max(1, Number(frames) || 3)),
    '--headless',
  ];
  if (weather) args.push('--weather', String(weather).toUpperCase());
  if (timePermille !== null && timePermille !== undefined) args.push('--time-permille', String(Math.max(0, Math.min(999, Number(timePermille)))));
  if (cameraX !== null && cameraX !== undefined) args.push('--camera-x', String(Number(cameraX)));
  if (cameraY !== null && cameraY !== undefined) args.push('--camera-y', String(Number(cameraY)));
  if (tilt !== null && tilt !== undefined) args.push('--tilt', String(Number(tilt)));
  if (dumpTelemetry) args.push('--dump-ui-telemetry', path.resolve(dumpTelemetry));

  if (dryRun) {
    return { ok: true, dryRun: true, command: bin, args, outPath: absOut };
  }
  if (!fs.existsSync(bin)) {
    throw new Error(`Client binary not found at ${bin}. Build it with: cmake --build client-cpp/build --target morgana_client`);
  }
  fs.mkdirSync(path.dirname(absOut), { recursive: true });
  const res = spawnSync(bin, args, { stdio: 'pipe', encoding: 'utf8', timeout: 60_000 });
  if (res.status !== 0) {
    throw new Error(`render_view failed (exit ${res.status}): ${res.stderr || res.stdout}`);
  }
  if (!fs.existsSync(absOut)) {
    throw new Error(`render_view completed but did not write ${absOut}`);
  }
  return { ok: true, outPath: absOut, bytes: fs.statSync(absOut).size, args };
}
