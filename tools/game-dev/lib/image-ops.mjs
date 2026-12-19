import { decodePngRgba } from '../atlas-pack.mjs';
import { encodeRgbaPng } from '../illustrate.mjs';

function parseHexRgb(hex) {
  const s = String(hex || '').trim().replace(/^#/, '');
  if (!/^[0-9a-fA-F]{6}$/.test(s)) throw new Error(`Invalid hex color '${hex}'`);
  const n = parseInt(s, 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function colorDist(r1, g1, b1, r2, g2, b2) {
  return Math.hypot(r1 - r2, g1 - g2, b1 - b2);
}

/**
 * Corner-seeded flood-fill background removal with soft 1px alpha feathering along the edge.
 * Expects `{ width, height, rgba: Uint8Array|Buffer }`. Returns a new `{ width, height, rgba }`.
 */
export function removeBackgroundRgba(img, { tolerance = 36 } = {}) {
  const { width: w, height: h } = img;
  const out = new Uint8Array(img.rgba);
  const visited = new Uint8Array(w * h);
  const tol = Math.max(4, Math.min(180, Number(tolerance) || 36));
  const queue = [];

  const seeds = [[0, 0], [w - 1, 0], [0, h - 1], [w - 1, h - 1]];
  const refColors = seeds.map(([x, y]) => {
    const i = (y * w + x) * 4;
    return [out[i], out[i + 1], out[i + 2], out[i + 3]];
  }).filter((c) => c[3] > 20);

  if (refColors.length === 0) return { width: w, height: h, rgba: out };

  const matchesBg = (idx) => {
    if (out[idx + 3] <= 20) return true;
    const r = out[idx], g = out[idx + 1], b = out[idx + 2];
    for (const [rr, gg, bb] of refColors) {
      if (colorDist(r, g, b, rr, gg, bb) <= tol) return true;
    }
    return false;
  };

  for (const [sx, sy] of seeds) {
    const p = sy * w + sx;
    if (!visited[p] && matchesBg(p * 4)) {
      visited[p] = 1;
      queue.push(p);
    }
  }

  let head = 0;
  while (head < queue.length) {
    const p = queue[head++];
    out[p * 4 + 3] = 0;
    const x = p % w;
    const y = (p - x) / w;
    const neighbors = [];
    if (x > 0) neighbors.push(p - 1);
    if (x < w - 1) neighbors.push(p + 1);
    if (y > 0) neighbors.push(p - w);
    if (y < h - 1) neighbors.push(p + w);
    for (const n of neighbors) {
      if (visited[n]) continue;
      if (matchesBg(n * 4)) {
        visited[n] = 1;
        queue.push(n);
      }
    }
  }

  // Soft 1px feather on border pixels touching removed background
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const p = y * w + x;
      const i = p * 4;
      if (out[i + 3] === 0) continue;
      const touchesBg = (
        (x > 0 && visited[p - 1]) ||
        (x < w - 1 && visited[p + 1]) ||
        (y > 0 && visited[p - w]) ||
        (y < h - 1 && visited[p + w])
      );
      if (touchesBg) {
        let minDist = 255;
        for (const [rr, gg, bb] of refColors) {
          minDist = Math.min(minDist, colorDist(out[i], out[i + 1], out[i + 2], rr, gg, bb));
        }
        if (minDist < tol * 1.45) {
          const keep = Math.max(0.25, Math.min(1, (minDist - tol * 0.5) / (tol * 0.95)));
          out[i + 3] = Math.round(out[i + 3] * keep);
        }
      }
    }
  }

  return { width: w, height: h, rgba: out };
}

/** Box-area downsampling preserving transparency and clean pixel-art clusters. */
export function pixelizeRgba(img, targetW, targetH) {
  const tw = Math.max(1, Math.round(targetW));
  const th = Math.max(1, Math.round(targetH ?? targetW));
  const { width: sw, height: sh, rgba: src } = img;
  const out = new Uint8Array(tw * th * 4);

  for (let ty = 0; ty < th; ty++) {
    const y0 = Math.floor((ty * sh) / th);
    const y1 = Math.max(y0 + 1, Math.floor(((ty + 1) * sh) / th));
    for (let tx = 0; tx < tw; tx++) {
      const x0 = Math.floor((tx * sw) / tw);
      const x1 = Math.max(x0 + 1, Math.floor(((tx + 1) * sw) / tw));
      let r = 0, g = 0, b = 0, a = 0, wSum = 0, count = 0;
      for (let sy = y0; sy < y1 && sy < sh; sy++) {
        for (let sx = x0; sx < x1 && sx < sw; sx++) {
          const i = (sy * sw + sx) * 4;
          const pa = src[i + 3];
          a += pa;
          count++;
          if (pa > 16) {
            r += src[i] * pa;
            g += src[i + 1] * pa;
            b += src[i + 2] * pa;
            wSum += pa;
          }
        }
      }
      const oi = (ty * tw + tx) * 4;
      const avgA = count > 0 ? a / count : 0;
      if (avgA >= 120 && wSum > 0) {
        out[oi] = Math.round(r / wSum);
        out[oi + 1] = Math.round(g / wSum);
        out[oi + 2] = Math.round(b / wSum);
        out[oi + 3] = 255;
      }
    }
  }
  return { width: tw, height: th, rgba: out };
}

/** Quantizes opaque/visible pixels to the nearest color in `hexColors`. */
export function quantizePaletteRgba(img, hexColors) {
  const pal = (hexColors || []).map(parseHexRgb);
  if (pal.length === 0) return img;
  const out = new Uint8Array(img.rgba);
  for (let i = 0; i < out.length; i += 4) {
    if (out[i + 3] <= 16) continue;
    let best = pal[0];
    let bestD = Infinity;
    for (const c of pal) {
      const d = colorDist(out[i], out[i + 1], out[i + 2], c[0], c[1], c[2]);
      if (d < bestD) {
        bestD = d;
        best = c;
      }
    }
    out[i] = best[0];
    out[i + 1] = best[1];
    out[i + 2] = best[2];
  }
  return { width: img.width, height: img.height, rgba: out };
}

/** Adds a crisp 1px 4-connected outline around opaque pixels using `outlineHex` (or a darkened neighbor tone). */
export function applyOutlineRgba(img, outlineHex = null) {
  const { width: w, height: h, rgba: src } = img;
  const out = new Uint8Array(src);
  const fixed = outlineHex ? parseHexRgb(outlineHex) : null;
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4;
      if (src[i + 3] > 20) continue;
      let neighbor = null;
      const coords = [[x - 1, y], [x + 1, y], [x, y - 1], [x, y + 1]];
      for (const [nx, ny] of coords) {
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
        const ni = (ny * w + nx) * 4;
        if (src[ni + 3] > 120) {
          neighbor = [src[ni], src[ni + 1], src[ni + 2]];
          break;
        }
      }
      if (!neighbor) continue;
      out[i] = fixed ? fixed[0] : Math.max(12, Math.round(neighbor[0] * 0.36));
      out[i + 1] = fixed ? fixed[1] : Math.max(10, Math.round(neighbor[1] * 0.32));
      out[i + 2] = fixed ? fixed[2] : Math.max(18, Math.round(neighbor[2] * 0.42));
      out[i + 3] = 255;
    }
  }
  return { width: w, height: h, rgba: out };
}

/** Applies composable post-processing stages to a PNG Buffer and returns a new PNG Buffer. */
export function postProcessPngBuffer(pngBuf, opts = {}) {
  const needs = opts.removeBg || opts.pixelize || (opts.palette && opts.palette.length > 0) || opts.outline;
  if (!needs) return pngBuf;
  let img = decodePngRgba(pngBuf);
  if (opts.removeBg) {
    img = removeBackgroundRgba(img, { tolerance: opts.tolerance ?? 36 });
  }
  if (opts.pixelize) {
    const m = String(opts.pixelize).match(/^(\d+)x(\d+)$/i);
    const pw = m ? Number(m[1]) : Number(opts.pixelize);
    const ph = m ? Number(m[2]) : pw;
    if (pw > 0 && ph > 0) img = pixelizeRgba(img, pw, ph);
  }
  if (Array.isArray(opts.palette) && opts.palette.length > 0) {
    img = quantizePaletteRgba(img, opts.palette);
  }
  if (opts.outline) {
    img = applyOutlineRgba(img, typeof opts.outline === 'string' && opts.outline !== 'true' ? opts.outline : null);
  }
  return encodeRgbaPng(img.width, img.height, img.rgba);
}
