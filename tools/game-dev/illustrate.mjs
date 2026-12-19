import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { postProcessPngBuffer } from './lib/image-ops.mjs';
import { loadArtBible } from './art-audit.mjs';

export const ILLUSTRATE_PRESETS = {
  banner: {
    width: 800,
    height: 240,
    aspectRatio: '16:9',
    transparent: false,
    prompt: 'Warm cozy storybook watercolor banner with a rustic carved wooden farm sign frame, sunlit rolling green meadows, wildflowers, soft golden clouds, crisp painterly illustration, no text.',
  },
  splash: {
    width: 1280,
    height: 720,
    aspectRatio: '16:9',
    transparent: false,
    prompt: 'Cozy storybook farming village landscape at golden hour, sunlit timber cottage with chimney smoke, blooming orchard, gentle creek bridge, warm painterly gouache illustration, welcoming atmosphere, no text.',
  },
  mascot: {
    width: 512,
    height: 512,
    aspectRatio: '1:1',
    transparent: true,
    prompt: 'Friendly cheerful golden farm dog mascot sitting beside tiny yellow chicks and a woven basket of fresh produce, warm storybook gouache illustration, clean edges, centered composition, no text.',
  },
  building_stylize: {
    width: 256,
    height: 256,
    aspectRatio: '1:1',
    transparent: true,
    prompt: 'Upgrade this pixel-art farm building into crisp, cozy painterly top-down 2.5D game art preserving the exact silhouette, roof angle, doorway placement, and bottom footprint grid alignment.',
  },
  portrait: {
    width: 256,
    height: 256,
    aspectRatio: '1:1',
    transparent: true,
    prompt: 'Warm cozy storybook RPG dialogue bust portrait, shoulders up, expressive friendly face, soft painterly shading, clean silhouette on solid light background, no text.',
  },
};

// ---- Pure Node PNG encoder (CRC32 + deflateSync) ---------------------------------------------------

const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    }
    table[n] = c >>> 0;
  }
  return table;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function pngChunk(type, data) {
  const typeBuf = Buffer.from(type, 'ascii');
  const lenBuf = Buffer.alloc(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const crcInput = Buffer.concat([typeBuf, data]);
  const crcBuf = Buffer.alloc(4);
  crcBuf.writeUInt32BE(crc32(crcInput), 0);
  return Buffer.concat([lenBuf, typeBuf, data, crcBuf]);
}

/** Encodes an RGBA8888 Uint8Array (`width * height * 4`) to a valid PNG Buffer. */
export function encodeRgbaPng(width, height, rgba) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;

  const stride = width * 4;
  const raw = Buffer.alloc((stride + 1) * height);
  for (let y = 0; y < height; y++) {
    const rowOff = y * (stride + 1);
    raw[rowOff] = 0; // filter None
    Buffer.from(rgba.buffer, rgba.byteOffset + y * stride, stride).copy(raw, rowOff + 1);
  }
  const idat = zlib.deflateSync(raw, { level: 6 });
  return Buffer.concat([sig, pngChunk('IHDR', ihdr), pngChunk('IDAT', idat), pngChunk('IEND', Buffer.alloc(0))]);
}

function lerp(a, b, t) {
  return a + (b - a) * t;
}

function blendPx(rgba, width, height, x, y, r, g, b, a) {
  if (x < 0 || y < 0 || x >= width || y >= height || a <= 0) return;
  const idx = (y * width + x) * 4;
  const sa = a / 255;
  const da = rgba[idx + 3] / 255;
  const outA = sa + da * (1 - sa);
  if (outA <= 0) return;
  rgba[idx] = Math.round((r * sa + rgba[idx] * da * (1 - sa)) / outA);
  rgba[idx + 1] = Math.round((g * sa + rgba[idx + 1] * da * (1 - sa)) / outA);
  rgba[idx + 2] = Math.round((b * sa + rgba[idx + 2] * da * (1 - sa)) / outA);
  rgba[idx + 3] = Math.round(outA * 255);
}

function mulberry32(seed) {
  let a = (seed >>> 0) || 1;
  return () => {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/**
 * Renders a deterministic storybook-framed placeholder PNG (sky gradient, sun halo, rolling hills,
 * wildflowers, and wooden sign plaque / mascot medallion) for offline/CI use.
 */
export function renderProceduralIllustration({ preset = 'splash', width, height, seed = 1337, expression = 'neutral' } = {}) {
  const p = ILLUSTRATE_PRESETS[preset] || ILLUSTRATE_PRESETS.splash;
  const w = Math.max(16, Math.round(width ?? p.width));
  const h = Math.max(16, Math.round(height ?? p.height));
  const rgba = new Uint8Array(w * h * 4);
  const rng = mulberry32(seed);

  if (preset === 'portrait') {
    const mood = String(expression || 'neutral').toLowerCase();
    // Cozy portrait medallion bust with expression-specific eyes, brows, mouth, and blush
    const cx = w * 0.5;
    const cy = h * 0.44;
    const headR = Math.min(w, h) * 0.23;
    // Soft warm parchment background
    for (let y = 0; y < h; y++) {
      const ty = y / Math.max(1, h - 1);
      for (let x = 0; x < w; x++) {
        blendPx(rgba, w, h, x, y, Math.round(lerp(244, 224, ty)), Math.round(lerp(236, 212, ty)), Math.round(lerp(218, 190, ty)), 255);
      }
    }
    // Shoulders / tunic
    for (let y = Math.floor(h * 0.62); y < h; y++) {
      for (let x = 0; x < w; x++) {
        const d = Math.hypot((x - cx) / (w * 0.34), (y - h * 0.92) / (h * 0.3));
        if (d <= 1) blendPx(rgba, w, h, x, y, 88, 134, 96, 255);
      }
    }
    // Head + hair crown
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        if (Math.hypot(x - cx, y - (cy - headR * 0.22)) <= headR * 1.12 && y < cy + headR * 0.5) {
          blendPx(rgba, w, h, x, y, 108, 68, 42, 255);
        }
        if (Math.hypot((x - cx) * 1.05, (y - cy) * 0.92) <= headR) {
          blendPx(rgba, w, h, x, y, 238, 192, 156, 255);
        }
        if (mood === 'blush' || mood === 'happy') {
          const dBL = Math.hypot(x - (cx - headR * 0.52), y - (cy + headR * 0.14));
          const dBR = Math.hypot(x - (cx + headR * 0.52), y - (cy + headR * 0.14));
          if (dBL < headR * 0.18 || dBR < headR * 0.18) {
            blendPx(rgba, w, h, x, y, 232, 128, 126, mood === 'blush' ? 150 : 85);
          }
        }
      }
    }
    // Eyes
    const eyeY = Math.round(cy - headR * 0.08);
    const eyeOff = Math.round(headR * 0.36);
    const eyeR = Math.max(2, Math.round(headR * (mood === 'surprised' ? 0.14 : 0.10)));
    for (const ex of [Math.round(cx - eyeOff), Math.round(cx + eyeOff)]) {
      for (let dy = -eyeR; dy <= eyeR; dy++) {
        for (let dx = -eyeR; dx <= eyeR; dx++) {
          if (Math.hypot(dx, dy) <= eyeR) {
            blendPx(rgba, w, h, ex + dx, eyeY + dy, 48, 36, 46, 255);
          }
        }
      }
    }
    // Mouth by mood
    const mouthY = Math.round(cy + headR * 0.4);
    for (let dx = -Math.round(headR * 0.25); dx <= Math.round(headR * 0.25); dx++) {
      const u = dx / Math.max(1, headR * 0.25);
      let my = mouthY;
      if (mood === 'happy' || mood === 'blush') my = mouthY - Math.round((1 - u * u) * headR * 0.12) + Math.round(headR * 0.06);
      else if (mood === 'sad') my = mouthY + Math.round((1 - u * u) * headR * 0.10) - Math.round(headR * 0.05);
      else if (mood === 'surprised') {
        if (Math.abs(u) < 0.45) {
          for (let oy = -2; oy <= 4; oy++) blendPx(rgba, w, h, Math.round(cx + dx), mouthY + oy, 92, 46, 46, 255);
        }
        continue;
      }
      for (let t = 0; t < 2; t++) blendPx(rgba, w, h, Math.round(cx + dx), my + t, 112, 58, 52, 255);
    }
    return encodeRgbaPng(w, h, rgba);
  }

  if (preset === 'mascot') {
    // Transparent medallion frame with warm sunlit glow and cozy silhouette badge
    const cx = w * 0.5;
    const cy = h * 0.5;
    const outerR = Math.min(w, h) * 0.44;
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const dx = x - cx;
        const dy = y - cy;
        const dist = Math.hypot(dx, dy);
        if (dist <= outerR) {
          const t = dist / outerR;
          if (t > 0.92) {
            blendPx(rgba, w, h, x, y, 118, 76, 44, 255); // wooden rim
          } else if (t > 0.87) {
            blendPx(rgba, w, h, x, y, 224, 184, 102, 255); // brass inlay
          } else {
            const skyT = Math.max(0, Math.min(1, y / h));
            const r = Math.round(lerp(252, 214, skyT));
            const g = Math.round(lerp(236, 232, skyT));
            const b = Math.round(lerp(184, 168, skyT));
            blendPx(rgba, w, h, x, y, r, g, b, 255);
          }
        }
      }
    }
    // Rolling meadow inside medallion
    for (let x = 0; x < w; x++) {
      const hillY = h * 0.62 + Math.sin(x / w * Math.PI * 2) * h * 0.05;
      for (let y = Math.floor(hillY); y < h; y++) {
        if (Math.hypot(x - cx, y - cy) < outerR * 0.87) {
          const gT = Math.max(0, Math.min(1, (y - hillY) / (h * 0.3)));
          blendPx(rgba, w, h, x, y, Math.round(lerp(116, 74, gT)), Math.round(lerp(168, 118, gT)), Math.round(lerp(82, 58, gT)), 255);
        }
      }
    }
    // Stylized golden sun emblem / mascot silhouette in center
    const headR = outerR * 0.25;
    for (let y = 0; y < h; y++) {
      for (let x = 0; x < w; x++) {
        const dHead = Math.hypot(x - cx, y - (cy - outerR * 0.08));
        const dBody = Math.hypot((x - cx) * 0.85, (y - (cy + outerR * 0.28)) * 1.15);
        if (dBody <= outerR * 0.34 && Math.hypot(x - cx, y - cy) < outerR * 0.87) {
          blendPx(rgba, w, h, x, y, 216, 152, 72, 255);
        }
        if (dHead <= headR) {
          blendPx(rgba, w, h, x, y, 234, 174, 88, 255);
        }
        // Friendly ears
        const dEarL = Math.hypot((x - (cx - headR * 0.82)) * 1.2, (y - (cy - outerR * 0.14)) * 0.7);
        const dEarR = Math.hypot((x - (cx + headR * 0.82)) * 1.2, (y - (cy - outerR * 0.14)) * 0.7);
        if (dEarL <= headR * 0.42 || dEarR <= headR * 0.42) {
          blendPx(rgba, w, h, x, y, 186, 120, 52, 255);
        }
      }
    }
    return encodeRgbaPng(w, h, rgba);
  }

  // Sky gradient (warm golden morning sky)
  const sunX = w * 0.76;
  const sunY = h * 0.28;
  for (let y = 0; y < h; y++) {
    const ty = y / Math.max(1, h - 1);
    const skyR = Math.round(lerp(132, 252, Math.pow(ty, 0.7)));
    const skyG = Math.round(lerp(184, 224, Math.pow(ty, 0.8)));
    const skyB = Math.round(lerp(222, 168, ty));
    for (let x = 0; x < w; x++) {
      const idx = (y * w + x) * 4;
      const dSun = Math.hypot(x - sunX, y - sunY);
      const glow = Math.max(0, 1 - dSun / (Math.min(w, h) * 0.65));
      rgba[idx] = Math.min(255, Math.round(skyR + glow * glow * 55));
      rgba[idx + 1] = Math.min(255, Math.round(skyG + glow * glow * 45));
      rgba[idx + 2] = Math.min(255, Math.round(skyB + glow * glow * 20));
      rgba[idx + 3] = 255;
    }
  }

  // Soft drifting clouds
  const cloudCount = preset === 'banner' ? 4 : 6;
  for (let c = 0; c < cloudCount; c++) {
    const cx = rng() * w;
    const cy = h * (0.14 + rng() * 0.22);
    const rx = w * (0.06 + rng() * 0.06);
    const ry = h * (0.045 + rng() * 0.03);
    for (let y = Math.floor(cy - ry * 1.4); y <= Math.ceil(cy + ry * 1.4); y++) {
      for (let x = Math.floor(cx - rx * 1.4); x <= Math.ceil(cx + rx * 1.4); x++) {
        const d = Math.hypot((x - cx) / rx, (y - cy) / ry);
        if (d < 1) {
          blendPx(rgba, w, h, x, y, 255, 248, 234, Math.round((1 - d) * 140));
        }
      }
    }
  }

  // Layered rolling hills
  const hills = [
    { base: 0.62, amp: 0.07, freq: 2.1, phase: 0.4, cTop: [128, 168, 108], cBot: [86, 128, 76] },
    { base: 0.72, amp: 0.06, freq: 3.0, phase: 1.7, cTop: [108, 158, 78], cBot: [68, 112, 54] },
    { base: 0.83, amp: 0.045, freq: 4.2, phase: 2.9, cTop: [96, 146, 64], cBot: [52, 92, 42] },
  ];
  for (const hl of hills) {
    for (let x = 0; x < w; x++) {
      const hy = h * (hl.base + Math.sin((x / w) * Math.PI * hl.freq + hl.phase) * hl.amp);
      for (let y = Math.max(0, Math.floor(hy)); y < h; y++) {
        const t = Math.max(0, Math.min(1, (y - hy) / (h * 0.25)));
        blendPx(
          rgba, w, h, x, y,
          Math.round(lerp(hl.cTop[0], hl.cBot[0], t)),
          Math.round(lerp(hl.cTop[1], hl.cBot[1], t)),
          Math.round(lerp(hl.cTop[2], hl.cBot[2], t)),
          255,
        );
      }
    }
  }

  // Cozy wooden sign plaque for banner preset
  if (preset === 'banner') {
    const px0 = Math.round(w * 0.14);
    const px1 = Math.round(w * 0.86);
    const py0 = Math.round(h * 0.2);
    const py1 = Math.round(h * 0.76);
    for (let y = py0; y <= py1; y++) {
      for (let x = px0; x <= px1; x++) {
        const edge = x < px0 + 8 || x > px1 - 8 || y < py0 + 8 || y > py1 - 8;
        const inner = x < px0 + 12 || x > px1 - 12 || y < py0 + 12 || y > py1 - 12;
        if (edge) blendPx(rgba, w, h, x, y, 92, 56, 30, 240);
        else if (inner) blendPx(rgba, w, h, x, y, 224, 184, 98, 240);
        else {
          const grain = Math.sin(y * 0.45) * 6;
          blendPx(rgba, w, h, x, y, Math.round(142 + grain), Math.round(92 + grain * 0.6), Math.round(52 + grain * 0.4), 215);
        }
      }
    }
  }

  return encodeRgbaPng(w, h, rgba);
}

/** Builds the redacted request payload for the Gemini Image Generation REST API. */
export function buildGeminiImageRequest({ prompt, aspectRatio = '16:9', inputPngPath, styleRefPath, model } = {}) {
  const useModel = model || process.env.GEMINI_IMAGE_MODEL || 'gemini-nano-banana-3';
  const parts = [{ text: styleRefPath ? `${prompt} Match the exact color palette, brushwork, and lighting style of the reference image.` : prompt }];
  if (inputPngPath) {
    const bytes = fs.readFileSync(path.resolve(inputPngPath));
    parts.push({ inlineData: { mimeType: 'image/png', data: bytes.toString('base64') } });
  }
  if (styleRefPath) {
    const bytes = fs.readFileSync(path.resolve(styleRefPath));
    parts.push({ inlineData: { mimeType: 'image/png', data: bytes.toString('base64') } });
  }
  return {
    url: `https://generativelanguage.googleapis.com/v1beta/models/${encodeURIComponent(useModel)}:generateContent`,
    model: useModel,
    body: {
      contents: [{ role: 'user', parts }],
      generationConfig: {
        responseModalities: ['IMAGE'],
        imageConfig: { aspectRatio },
      },
    },
  };
}

/** Builds a ComfyUI API workflow JSON (txt2img or img2img when `inputImageName` is provided). */
export function buildComfyUiWorkflow({
  prompt,
  negativePrompt = 'text, watermark, signature, blurry, low quality',
  width = 800,
  height = 240,
  seed = 1337,
  steps = 20,
  cfg = 7.0,
  denoise = 1.0,
  checkpoint = 'DreamShaper_8_pruned.safetensors',
  inputImageName = null,
} = {}) {
  const wf = {
    '1': { class_type: 'CheckpointLoaderSimple', inputs: { ckpt_name: checkpoint } },
    '2': { class_type: 'CLIPTextEncode', inputs: { text: prompt, clip: ['1', 1] } },
    '3': { class_type: 'CLIPTextEncode', inputs: { text: negativePrompt, clip: ['1', 1] } },
    '5': {
      class_type: 'KSampler',
      inputs: {
        model: ['1', 0],
        positive: ['2', 0],
        negative: ['3', 0],
        latent_image: ['4', 0],
        seed,
        steps,
        cfg,
        sampler_name: 'euler',
        scheduler: 'normal',
        denoise: inputImageName ? Math.min(0.85, denoise) : 1.0,
      },
    },
    '6': { class_type: 'VAEDecode', inputs: { samples: ['5', 0], vae: ['1', 2] } },
    '7': { class_type: 'SaveImage', inputs: { images: ['6', 0], filename_prefix: 'morgana_illustrate' } },
  };
  if (inputImageName) {
    wf['8'] = { class_type: 'LoadImage', inputs: { image: inputImageName } };
    wf['4'] = { class_type: 'VAEEncode', inputs: { pixels: ['8', 0], vae: ['1', 2] } };
  } else {
    wf['4'] = { class_type: 'EmptyLatentImage', inputs: { width, height, batch_size: 1 } };
  }
  return wf;
}

async function callGeminiImage(req, apiKey) {
  const resp = await fetch(`${req.url}?key=${encodeURIComponent(apiKey)}`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(req.body),
  });
  if (!resp.ok) {
    const errText = await resp.text();
    throw new Error(`Gemini image API failed (${resp.status}): ${errText.slice(0, 400)}`);
  }
  const data = await resp.json();
  const parts = data?.candidates?.[0]?.content?.parts || [];
  const imgPart = parts.find((p) => p?.inlineData?.data);
  if (!imgPart) {
    throw new Error('Gemini image API returned no image data in response.');
  }
  return Buffer.from(imgPart.inlineData.data, 'base64');
}

async function probeComfyUi(baseUrl) {
  try {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 1500);
    const resp = await fetch(`${baseUrl.replace(/\/$/, '')}/system_stats`, { signal: ctrl.signal });
    clearTimeout(timer);
    return resp.ok;
  } catch {
    return false;
  }
}

async function callComfyUi(baseUrl, workflow, inputPngPath) {
  const cleanUrl = baseUrl.replace(/\/$/, '');
  if (inputPngPath) {
    const form = new FormData();
    const bytes = fs.readFileSync(path.resolve(inputPngPath));
    form.append('image', new Blob([bytes], { type: 'image/png' }), path.basename(inputPngPath));
    form.append('overwrite', 'true');
    const up = await fetch(`${cleanUrl}/upload/image`, { method: 'POST', body: form });
    if (!up.ok) throw new Error(`ComfyUI upload failed (${up.status})`);
    const upData = await up.json();
    workflow['8'].inputs.image = upData.name;
  }
  const submit = await fetch(`${cleanUrl}/prompt`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ prompt: workflow }),
  });
  if (!submit.ok) throw new Error(`ComfyUI /prompt failed (${submit.status})`);
  const { prompt_id: promptId } = await submit.json();
  for (let attempt = 0; attempt < 90; attempt++) {
    await new Promise((r) => setTimeout(r, 1000));
    const histResp = await fetch(`${cleanUrl}/history/${encodeURIComponent(promptId)}`);
    if (!histResp.ok) continue;
    const hist = await histResp.json();
    const outputs = hist?.[promptId]?.outputs;
    if (!outputs) continue;
    for (const node of Object.values(outputs)) {
      if (node?.images?.length) {
        const img = node.images[0];
        const params = new URLSearchParams({ filename: img.filename, subfolder: img.subfolder || '', type: img.type || 'output' });
        const imgResp = await fetch(`${cleanUrl}/view?${params.toString()}`);
        if (!imgResp.ok) throw new Error(`ComfyUI /view failed (${imgResp.status})`);
        return Buffer.from(await imgResp.arrayBuffer());
      }
    }
  }
  throw new Error(`ComfyUI timed out waiting for prompt ${promptId}`);
}

/**
 * Generates an illustration PNG using `auto|gemini|comfyui|procedural` backend.
 * In `dryRun` mode, returns the planned backend and redacted payload without writing files or calling network.
 */
export async function generateIllustration(opts = {}) {
  const bible = opts.gameDir ? loadArtBible(opts.gameDir) : null;
  if (bible) {
    if (!opts.styleRef && bible.styleRef) {
      const refPath = path.resolve(opts.gameDir, bible.styleRef);
      if (fs.existsSync(refPath)) opts = { ...opts, styleRef: refPath };
    }
    if (!opts.palette && Array.isArray(bible.palette) && bible.palette.length > 0) {
      opts = { ...opts, palette: bible.palette };
    }
  }
  const presetName = opts.preset || 'splash';
  const p = ILLUSTRATE_PRESETS[presetName] || ILLUSTRATE_PRESETS.splash;
  const prompt = opts.prompt || p.prompt;
  const width = Math.max(16, Math.round(opts.width ?? p.width));
  const height = Math.max(16, Math.round(opts.height ?? p.height));
  const aspectRatio = opts.aspectRatio || p.aspectRatio;
  const comfyuiUrl = opts.comfyuiUrl || 'http://127.0.0.1:8188';
  const seed = Number(opts.seed ?? 1337);
  const apiKey = opts.apiKey ?? process.env.GEMINI_API_KEY;
  let backend = String(opts.backend || 'auto').toLowerCase();

  if (backend === 'auto') {
    if (apiKey) backend = 'gemini';
    else if (!opts.dryRun && await probeComfyUi(comfyuiUrl)) backend = 'comfyui';
    else backend = 'procedural';
  }

  if (opts.dryRun) {
    if (backend === 'gemini') {
      return { backend, dryRun: true, request: buildGeminiImageRequest({ prompt, aspectRatio, inputPngPath: opts.input, styleRefPath: opts.styleRef, model: opts.model }) };
    }
    if (backend === 'comfyui') {
      const wf = buildComfyUiWorkflow({
        prompt, width, height, seed,
        checkpoint: opts.checkpoint,
        inputImageName: opts.input ? path.basename(opts.input) : null,
      });
      return { backend, dryRun: true, url: `${comfyuiUrl.replace(/\/$/, '')}/prompt`, workflow: wf };
    }
    return { backend: 'procedural', dryRun: true, preset: presetName, width, height, seed };
  }

  let png = null;
  if (backend === 'gemini') {
    if (!apiKey) throw new Error('GEMINI_API_KEY is required when --backend gemini is used.');
    const req = buildGeminiImageRequest({ prompt, aspectRatio, inputPngPath: opts.input, styleRefPath: opts.styleRef, model: opts.model });
    png = await callGeminiImage(req, apiKey);
  } else if (backend === 'comfyui') {
    const wf = buildComfyUiWorkflow({
      prompt, width, height, seed,
      checkpoint: opts.checkpoint,
      inputImageName: opts.input ? path.basename(opts.input) : null,
    });
    png = await callComfyUi(comfyuiUrl, wf, opts.input);
  } else if (backend === 'procedural') {
    png = renderProceduralIllustration({ preset: presetName, width, height, seed, expression: opts.expression });
  } else {
    throw new Error(`Unknown illustrate backend '${backend}'. Expected: auto, gemini, comfyui, procedural.`);
  }

  const processed = postProcessPngBuffer(png, {
    removeBg: Boolean(opts.removeBg),
    tolerance: opts.tolerance,
    pixelize: opts.pixelize,
    palette: Array.isArray(opts.palette) ? opts.palette : (typeof opts.palette === 'string' ? opts.palette.split(',').map((s) => s.trim()).filter(Boolean) : undefined),
    outline: opts.outline,
  });
  return { backend, png: processed, width, height };
}

/**
 * Generates a consistent NPC expression portrait set (`neutral`, `happy`, `sad`, `surprised`, `blush`).
 * Generates `neutral` first, then passes it as `input` reference for every other mood.
 */
export async function generatePortraitSet({
  name = 'npc',
  prompt,
  expressions = ['neutral', 'happy', 'sad', 'surprised', 'blush'],
  outDir,
  backend = 'auto',
  styleRef,
  width = 256,
  height = 256,
  seed = 1337,
  removeBg = false,
  force = false,
  dryRun = false,
} = {}) {
  const absOut = path.resolve(outDir);
  fs.mkdirSync(absOut, { recursive: true });
  const generated = [];
  const skipped = [];
  const basePrompt = prompt || ILLUSTRATE_PRESETS.portrait.prompt;
  const baseFile = path.join(absOut, `${name}_neutral.png`);

  for (const expr of expressions) {
    const outFile = path.join(absOut, `${name}_${expr}.png`);
    if (!dryRun && fs.existsSync(outFile) && !force) {
      skipped.push(outFile);
      continue;
    }
    const exprPrompt = expr === 'neutral'
      ? `${basePrompt} Neutral calm expression.`
      : `${basePrompt} Keep the exact same character, hair, clothing, and angle, changing ONLY the facial expression to: ${expr}.`;
    const refInput = (expr !== 'neutral' && fs.existsSync(baseFile)) ? baseFile : undefined;
    const res = await generateIllustration({
      preset: 'portrait',
      prompt: exprPrompt,
      expression: expr,
      input: refInput,
      styleRef,
      width,
      height,
      backend,
      seed,
      removeBg,
      dryRun,
    });
    if (!dryRun && res.png) {
      fs.writeFileSync(outFile, res.png);
    }
    generated.push({ expression: expr, outFile, backend: res.backend });
  }
  return { outDir: absOut, generated, skipped };
}

/**
 * Batch-generates illustrations from a JSON manifest (`{ backend?, defaults?, items: [{ out, preset?, prompt?, width?, height?, input?, seed? }] }`).
 * Never overwrites existing files unless `opts.force` is true.
 */
export async function generateIllustrationsFromSpec(specPath, outDir, opts = {}) {
  const absSpec = path.resolve(specPath);
  const absOut = path.resolve(outDir);
  const raw = JSON.parse(fs.readFileSync(absSpec, 'utf8'));
  const items = Array.isArray(raw.items) ? raw.items : [];
  fs.mkdirSync(absOut, { recursive: true });
  const generated = [];
  const skipped = [];

  for (const item of items) {
    const outFile = path.resolve(absOut, item.out || `${item.preset || 'image'}.png`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }
    const res = await generateIllustration({
      ...(raw.defaults || {}),
      ...item,
      backend: opts.backend || item.backend || raw.backend || 'auto',
      comfyuiUrl: opts.comfyuiUrl || item.comfyuiUrl || raw.comfyuiUrl,
      dryRun: Boolean(opts.dryRun),
    });
    if (!opts.dryRun && res.png) {
      fs.mkdirSync(path.dirname(outFile), { recursive: true });
      fs.writeFileSync(outFile, res.png);
    }
    generated.push({ outFile, backend: res.backend });
  }
  return { outDir: absOut, generated, skipped };
}
