import { DEFAULT_SAMPLE_RATE, clamp, createBiquad, dbToGain, gainToDb } from './dsp.mjs';

export function applyChorus(left, right, sr = DEFAULT_SAMPLE_RATE, { rateHz = 0.65, depthMs = 3.2, wet = 0.25 } = {}) {
  if (wet <= 0.001) return [left, right];
  const baseDelay = Math.round(0.012 * sr);
  const depthSamp = (depthMs / 1000) * sr;
  const bufSize = Math.max(64, Math.ceil(baseDelay + depthSamp * 2 + 8));
  const bufL = new Float32Array(bufSize);
  const bufR = new Float32Array(bufSize);
  const outL = new Float32Array(left.length);
  const outR = new Float32Array(right.length);
  let wp = 0;
  const twoPi = 2 * Math.PI;

  for (let i = 0; i < left.length; i++) {
    bufL[wp] = left[i];
    bufR[wp] = right[i];
    const lfoL = Math.sin(twoPi * rateHz * (i / sr));
    const lfoR = Math.cos(twoPi * rateHz * (i / sr));
    const dL = baseDelay + lfoL * depthSamp;
    const dR = baseDelay + lfoR * depthSamp;

    const readTap = (buf, d) => {
      let rp = wp - d;
      while (rp < 0) rp += bufSize;
      const i0 = Math.floor(rp) % bufSize;
      const i1 = (i0 + 1) % bufSize;
      const frac = rp - Math.floor(rp);
      return buf[i0] * (1 - frac) + buf[i1] * frac;
    };

    outL[i] = left[i] * (1 - wet) + readTap(bufL, dL) * wet;
    outR[i] = right[i] * (1 - wet) + readTap(bufR, dR) * wet;
    wp = (wp + 1) % bufSize;
  }
  return [outL, outR];
}

/** Stereo ping-pong / dual-tap feedback delay with HF damping. */
export function applyStereoDelay(left, right, sr = DEFAULT_SAMPLE_RATE, {
  delayMsL = 260,
  delayMsR = 390,
  feedback = 0.34,
  damping = 0.45,
  wet = 0.18,
} = {}) {
  if (wet <= 0.001) return [left, right];
  const dL = Math.max(8, Math.round((delayMsL / 1000) * sr));
  const dR = Math.max(8, Math.round((delayMsR / 1000) * sr));
  const bufL = new Float32Array(dL);
  const bufR = new Float32Array(dR);
  const outL = new Float32Array(left.length);
  const outR = new Float32Array(right.length);
  let iL = 0, iR = 0, lpL = 0, lpR = 0;
  const fb = clamp(feedback, 0, 0.82);

  for (let i = 0; i < left.length; i++) {
    const tapL = bufL[iL];
    const tapR = bufR[iR];
    lpL = lpL * damping + tapL * (1 - damping);
    lpR = lpR * damping + tapR * (1 - damping);
    bufL[iL] = left[i] + lpR * fb;
    bufR[iR] = right[i] + lpL * fb;
    outL[i] = left[i] + tapL * wet;
    outR[i] = right[i] + tapR * wet;
    iL = (iL + 1) % dL;
    iR = (iR + 1) % dR;
  }
  return [outL, outR];
}

export const REVERB_PRESETS = {
  room: { roomSize: 0.68, damping: 0.42, preDelayMs: 8, wet: 0.18 },
  chamber: { roomSize: 0.78, damping: 0.35, preDelayMs: 14, wet: 0.26 },
  hall: { roomSize: 0.84, damping: 0.28, preDelayMs: 22, wet: 0.34 },
  cathedral: { roomSize: 0.90, damping: 0.22, preDelayMs: 32, wet: 0.44 },
  cavern: { roomSize: 0.92, damping: 0.18, preDelayMs: 42, wet: 0.50 },
};

/** Upgraded 6-comb + 3-allpass stereo Freeverb/Schroeder tank with pre-delay and HF damping. */
export function applyStereoReverb(left, right, sr = DEFAULT_SAMPLE_RATE, opts = {}) {
  const cfg = typeof opts === 'number'
    ? { ...REVERB_PRESETS.chamber, wet: opts }
    : typeof opts === 'string'
      ? (REVERB_PRESETS[opts] || REVERB_PRESETS.chamber)
      : { ...REVERB_PRESETS.chamber, ...opts };
  const wet = clamp(Number(cfg.wet ?? 0.25), 0, 1);
  if (wet <= 0.001) return [left, right];

  const scale = sr / 44100;
  const roomSize = clamp(Number(cfg.roomSize ?? 0.80), 0.35, 0.94);
  const damping = clamp(Number(cfg.damping ?? 0.32), 0.05, 0.8);
  const preDelay = Math.max(0, Math.round((Number(cfg.preDelayMs ?? 12) / 1000) * sr));
  const combBaseL = [1116, 1188, 1277, 1356, 1422, 1491];
  const combBaseR = [1139, 1211, 1300, 1379, 1445, 1514];
  const apBase = [225, 341, 556];

  function processChannel(input, combDelays) {
    const combs = combDelays.map((d) => ({ buf: new Float32Array(Math.max(8, Math.round(d * scale))), idx: 0, lp: 0 }));
    const aps = apBase.map((d) => ({ buf: new Float32Array(Math.max(8, Math.round(d * scale))), idx: 0 }));
    const preBuf = preDelay > 0 ? new Float32Array(preDelay) : null;
    let preIdx = 0;
    const out = new Float32Array(input.length);
    const invCombs = 1 / combs.length;

    for (let i = 0; i < input.length; i++) {
      const dry = input[i];
      let x = dry;
      if (preBuf) {
        x = preBuf[preIdx];
        preBuf[preIdx] = dry;
        preIdx = (preIdx + 1) % preDelay;
      }
      let sum = 0;
      for (let c = 0; c < combs.length; c++) {
        const cm = combs[c];
        const y = cm.buf[cm.idx];
        cm.lp = cm.lp * damping + y * (1 - damping);
        cm.buf[cm.idx] = x + cm.lp * roomSize;
        cm.idx++;
        if (cm.idx >= cm.buf.length) cm.idx = 0;
        sum += y;
      }
      let sig = sum * invCombs;
      for (let a = 0; a < aps.length; a++) {
        const ap = aps[a];
        const bufOut = ap.buf[ap.idx];
        const g = 0.5;
        ap.buf[ap.idx] = sig + bufOut * g;
        sig = bufOut - sig * g;
        ap.idx++;
        if (ap.idx >= ap.buf.length) ap.idx = 0;
      }
      out[i] = dry * (1 - wet) + sig * wet * 1.15;
    }
    return out;
  }

  return [processChannel(left, combBaseL), processChannel(right, combBaseR)];
}

/** Mid-Side stereo width adjustment (0 = mono, 1 = unchanged, >1 = wider). */
export function applyStereoWidth(left, right, width = 1.0) {
  if (Math.abs(width - 1) < 0.005) return [left, right];
  const outL = new Float32Array(left.length);
  const outR = new Float32Array(right.length);
  const w = clamp(width, 0, 2);
  for (let i = 0; i < left.length; i++) {
    const mid = (left[i] + right[i]) * 0.5;
    const side = (left[i] - right[i]) * 0.5 * w;
    outL[i] = mid + side;
    outR[i] = mid - side;
  }
  return [outL, outR];
}

/**
 * Full mastering chain: 25 Hz DC blocker -> 3-band EQ -> gentle stereo RMS compressor ->
 * stereo width -> smooth soft-clipper & peak normalization. Returns interleaved Float32Array.
 */
export function masterStereoPcm(left, right, sr = DEFAULT_SAMPLE_RATE, opts = {}) {
  const n = left.length;
  const targetPeak = clamp(Number(opts.targetPeak ?? 0.84), 0.1, 0.98);
  const lowShelfDb = Number(opts.lowShelfDb ?? 0);
  const midPeakDb = Number(opts.midPeakDb ?? 0);
  const highShelfDb = Number(opts.highShelfDb ?? 0);
  const compThreshold = dbToGain(Number(opts.compThresholdDb ?? -14));
  const compRatio = Math.max(1, Number(opts.compRatio ?? 2.2));
  const width = Number(opts.width ?? 1.0);
  const interleave = opts.interleave !== false;

  const dcL = createBiquad('highpass', 25, 0.707, 0, sr);
  const dcR = createBiquad('highpass', 25, 0.707, 0, sr);
  const loL = lowShelfDb !== 0 ? createBiquad('lowshelf', 140, 0.707, lowShelfDb, sr) : null;
  const loR = lowShelfDb !== 0 ? createBiquad('lowshelf', 140, 0.707, lowShelfDb, sr) : null;
  const midL = midPeakDb !== 0 ? createBiquad('peaking', 1600, 0.9, midPeakDb, sr) : null;
  const midR = midPeakDb !== 0 ? createBiquad('peaking', 1600, 0.9, midPeakDb, sr) : null;
  const hiL = highShelfDb !== 0 ? createBiquad('highshelf', 6500, 0.707, highShelfDb, sr) : null;
  const hiR = highShelfDb !== 0 ? createBiquad('highshelf', 6500, 0.707, highShelfDb, sr) : null;

  let pL = new Float32Array(n);
  let pR = new Float32Array(n);
  let rmsEnv = 0;
  const atkCoef = Math.exp(-1 / Math.max(1, sr * 0.015));
  const relCoef = Math.exp(-1 / Math.max(1, sr * 0.14));

  for (let i = 0; i < n; i++) {
    let l = dcL.process(left[i]);
    let r = dcR.process(right[i]);
    if (loL) { l = loL.process(l); r = loR.process(r); }
    if (midL) { l = midL.process(l); r = midR.process(r); }
    if (hiL) { l = hiL.process(l); r = hiR.process(r); }

    const level = Math.max(Math.abs(l), Math.abs(r));
    const coef = level > rmsEnv ? atkCoef : relCoef;
    rmsEnv = rmsEnv * coef + level * (1 - coef);
    let gain = 1;
    if (rmsEnv > compThreshold && compRatio > 1.01) {
      const overDb = 20 * Math.log10(rmsEnv / compThreshold);
      const reducedDb = overDb * (1 - 1 / compRatio);
      gain = dbToGain(-reducedDb);
    }
    pL[i] = l * gain;
    pR[i] = r * gain;
  }

  [pL, pR] = applyStereoWidth(pL, pR, width);

  let maxAbs = 0;
  for (let i = 0; i < n; i++) {
    const a = Math.abs(pL[i]);
    const b = Math.abs(pR[i]);
    if (a > maxAbs) maxAbs = a;
    if (b > maxAbs) maxAbs = b;
  }
  const scale = maxAbs > 1e-4 ? Math.min(opts.maxGainBoost ?? 3.2, targetPeak / maxAbs) : 1;

  for (let i = 0; i < n; i++) {
    const sL = Math.tanh(pL[i] * scale);
    const sR = Math.tanh(pR[i] * scale);
    pL[i] = clamp(sL, -targetPeak, targetPeak);
    pR[i] = clamp(sR, -targetPeak, targetPeak);
  }

  // Post-mastering seam polish: DC blocker & compressor have cold-start state at frame 0,
  // so converge both loop ends to their midpoint *after* mastering for near-zero seamDelta.
  if (opts.seamlessLoop && n >= 64) {
    const micro = Math.min(Math.floor(n * 0.02), Math.max(32, Math.round(sr * 0.015)));
    const midL = (pL[0] + pL[n - 1]) * 0.5;
    const midR = (pR[0] + pR[n - 1]) * 0.5;
    for (let i = 0; i < micro; i++) {
      const w = Math.sin((i / micro) * Math.PI * 0.5);
      pL[i] = midL * (1 - w) + pL[i] * w;
      pR[i] = midR * (1 - w) + pR[i] * w;
      const ei = n - 1 - i;
      pL[ei] = midL * (1 - w) + pL[ei] * w;
      pR[ei] = midR * (1 - w) + pR[ei] * w;
    }
  }

  if (!interleave) return { left: pL, right: pR };
  const interleaved = new Float32Array(n * 2);
  for (let i = 0; i < n; i++) {
    interleaved[i * 2] = pL[i];
    interleaved[i * 2 + 1] = pR[i];
  }
  return interleaved;
}

/** Wraps reverb/decay tail beyond `loopFrames` back into start and applies a short boundary crossfade. */
export function wrapSeamlessLoop(left, right, loopFrames, fadeFrames = 2048) {
  const outL = new Float32Array(loopFrames);
  const outR = new Float32Array(loopFrames);
  const tailLen = Math.max(0, left.length - loopFrames);

  for (let i = 0; i < loopFrames; i++) {
    outL[i] = left[i];
    outR[i] = right[i];
  }
  for (let i = 0; i < tailLen; i++) {
    const dest = i % loopFrames;
    const fade = tailLen > fadeFrames && i > tailLen - fadeFrames
      ? (tailLen - i) / fadeFrames
      : 1;
    outL[dest] += left[loopFrames + i] * fade;
    outR[dest] += right[loopFrames + i] * fade;
  }
  // Micro equal-power boundary blend (<=20ms) guarantees zero click at loop wrap.
  // Both ends converge to the exact midpoint (start0 + end0) * 0.5 so seamDelta is near zero.
  const micro = Math.min(Math.floor(loopFrames * 0.02), Math.max(16, Math.round(fadeFrames * 0.15)));
  const midL = (outL[0] + outL[loopFrames - 1]) * 0.5;
  const midR = (outR[0] + outR[loopFrames - 1]) * 0.5;
  for (let i = 0; i < micro; i++) {
    const u = i / micro;
    const w = Math.sin(u * Math.PI * 0.5); // 0 at boundary -> 1 inside
    outL[i] = midL * (1 - w) + outL[i] * w;
    outR[i] = midR * (1 - w) + outR[i] * w;
    const ei = loopFrames - 1 - i;
    outL[ei] = midL * (1 - w) + outL[ei] * w;
    outR[ei] = midR * (1 - w) + outR[ei] * w;
  }
  return [outL, outR];
}

/** Computes detailed signal, loudness, phase, and loop-seam QA metrics. */
export function analyzeStereoPcm(left, right, sr = DEFAULT_SAMPLE_RATE) {
  const n = Math.min(left.length, right.length);
  if (n === 0) {
    return {
      durationSec: 0, peakDb: -120, rmsDb: -120, lufsApprox: -120, crestDb: 0,
      dcOffset: 0, stereoCorrelation: 1, seamDelta: 0, clippedSamples: 0, silentRatio: 1,
    };
  }
  let maxAbs = 0;
  let sumSq = 0;
  let sumL = 0, sumR = 0;
  let sumLR = 0, sumL2 = 0, sumR2 = 0;
  let clippedSamples = 0;
  let silentCount = 0;

  for (let i = 0; i < n; i++) {
    const l = left[i];
    const r = right[i];
    const al = Math.abs(l);
    const ar = Math.abs(r);
    if (al > maxAbs) maxAbs = al;
    if (ar > maxAbs) maxAbs = ar;
    if (al >= 0.998) clippedSamples++;
    if (ar >= 0.998) clippedSamples++;
    if (al < 0.002 && ar < 0.002) silentCount++;
    sumSq += l * l + r * r;
    sumL += l;
    sumR += r;
    sumLR += l * r;
    sumL2 += l * l;
    sumR2 += r * r;
  }

  const rms = Math.sqrt(sumSq / (n * 2));
  const peakDb = gainToDb(maxAbs);
  const rmsDb = gainToDb(rms);
  const denom = Math.sqrt(sumL2 * sumR2);
  const stereoCorrelation = denom > 1e-8 ? Number(clamp(sumLR / denom, -1, 1).toFixed(3)) : 1;
  const seamDelta = Number(Math.max(Math.abs(left[n - 1] - left[0]), Math.abs(right[n - 1] - right[0])).toFixed(4));
  const dcOffset = Number(Math.max(Math.abs(sumL / n), Math.abs(sumR / n)).toFixed(5));
  return {
    durationSec: Number((n / sr).toFixed(2)),
    peakDb,
    rmsDb,
    lufsApprox: Number((rmsDb + 0.69).toFixed(2)),
    crestDb: Number((peakDb - rmsDb).toFixed(2)),
    dcOffset,
    stereoCorrelation,
    seamDelta,
    clippedSamples,
    silentRatio: Number((silentCount / n).toFixed(3)),
  };
}

/**
 * Turns any linear stereo recording (such as a Lyria or FluidSynth track) into a seamless loop
 * by trimming outer silence, picking a low-energy splice point, and applying an equal-power crossfade.
 */
export function loopifyStereoPcm(left, right, sr = DEFAULT_SAMPLE_RATE, {
  targetSec,
  crossfadeSec = 1.5,
  trimThreshold = 0.004,
} = {}) {
  const srcLen = Math.min(left.length, right.length);
  if (srcLen < 64) return [left, right];

  let start = 0;
  while (start < srcLen - 1 && Math.abs(left[start]) < trimThreshold && Math.abs(right[start]) < trimThreshold) {
    start++;
  }
  let end = srcLen;
  while (end > start + 64 && Math.abs(left[end - 1]) < trimThreshold && Math.abs(right[end - 1]) < trimThreshold) {
    end--;
  }

  const trimmedLen = end - start;
  const maxXfade = Math.max(32, Math.floor(trimmedLen * 0.25));
  const xfade = Math.min(maxXfade, Math.max(32, Math.round(crossfadeSec * sr)));

  let loopLen = trimmedLen - xfade;
  if (targetSec && targetSec * sr < loopLen && targetSec * sr > xfade * 2) {
    loopLen = Math.round(targetSec * sr);
  }
  if (loopLen < xfade * 2) loopLen = Math.max(64, trimmedLen - Math.min(xfade, Math.floor(trimmedLen / 3)));

  // Search a small window around the splice end for the lowest boundary mismatch to avoid beat/transient smears.
  const searchRadius = Math.min(Math.round(sr * 0.25), Math.max(0, Math.floor((trimmedLen - loopLen - xfade) * 0.5)));
  let bestShift = 0;
  let bestDiff = Infinity;
  for (let shift = -searchRadius; shift <= searchRadius; shift += 16) {
    const posA = start + loopLen + shift;
    const posB = start + xfade;
    if (posA < start + xfade || posA >= end - xfade) continue;
    const diff = Math.abs(left[posA] - left[posB]) + Math.abs(right[posA] - right[posB]);
    if (diff < bestDiff) {
      bestDiff = diff;
      bestShift = shift;
    }
  }
  loopLen = Math.max(64, Math.min(trimmedLen - xfade, loopLen + bestShift));

  const outL = new Float32Array(loopLen);
  const outR = new Float32Array(loopLen);
  for (let i = 0; i < loopLen; i++) {
    outL[i] = left[start + i];
    outR[i] = right[start + i];
  }
  // Equal-power overlap-add of the tail onto the head.
  for (let i = 0; i < xfade; i++) {
    const u = i / xfade;
    const fadeIn = Math.sin(u * Math.PI * 0.5);
    const fadeOut = Math.cos(u * Math.PI * 0.5);
    const tailIdx = start + loopLen + i;
    const tL = tailIdx < end ? left[tailIdx] : 0;
    const tR = tailIdx < end ? right[tailIdx] : 0;
    outL[i] = outL[i] * fadeIn + tL * fadeOut;
    outR[i] = outR[i] * fadeIn + tR * fadeOut;
  }
  return [outL, outR];
}

/** Pure-JS 16-bit PCM WAV decoder returning `{ left, right, sampleRate, channels }`. */
export function decodeWavBuffer(wavBuf) {
  if (!wavBuf || wavBuf.length < 44 || wavBuf.toString('ascii', 0, 4) !== 'RIFF' || wavBuf.toString('ascii', 8, 12) !== 'WAVE') {
    throw new Error('Not a valid RIFF WAVE buffer.');
  }
  let channels = 1;
  let sampleRate = DEFAULT_SAMPLE_RATE;
  let bitsPerSample = 16;
  let dataOffset = -1;
  let dataSize = 0;

  let offset = 12;
  while (offset + 8 <= wavBuf.length) {
    const chunkId = wavBuf.toString('ascii', offset, offset + 4);
    const chunkSize = wavBuf.readUInt32LE(offset + 4);
    if (chunkId === 'fmt ' && chunkSize >= 16) {
      channels = wavBuf.readUInt16LE(offset + 10);
      sampleRate = wavBuf.readUInt32LE(offset + 12);
      bitsPerSample = wavBuf.readUInt16LE(offset + 22);
    } else if (chunkId === 'data') {
      dataOffset = offset + 8;
      dataSize = Math.min(chunkSize, wavBuf.length - dataOffset);
      break;
    }
    offset += 8 + chunkSize + (chunkSize & 1);
  }
  if (dataOffset < 0 || bitsPerSample !== 16) {
    throw new Error(`Unsupported WAV format (bitsPerSample=${bitsPerSample}). Expected 16-bit PCM.`);
  }
  const bytesPerFrame = channels * 2;
  const frames = Math.floor(dataSize / Math.max(2, bytesPerFrame));
  const left = new Float32Array(frames);
  const right = new Float32Array(frames);
  for (let i = 0; i < frames; i++) {
    const base = dataOffset + i * bytesPerFrame;
    const l = wavBuf.readInt16LE(base) / 32768;
    const r = channels >= 2 ? wavBuf.readInt16LE(base + 2) / 32768 : l;
    left[i] = l;
    right[i] = r;
  }
  return { left, right, sampleRate, channels };
}
