// Deterministic, zero-dependency stereo DSP synthesis, effects, mastering, and seamless loop engine.
// Used by sfx-gen.mjs, music-gen.mjs, audio-studio.mjs, and audio-check.mjs.

export const DEFAULT_SAMPLE_RATE = 44100;

export function clamp(v, lo, hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

export function mulberry32(seed) {
  let a = (seed >>> 0) || 1;
  return () => {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export function midiToFreq(midi) {
  return 440 * Math.pow(2, (midi - 69) / 12);
}

export function dbToGain(db) {
  return Math.pow(10, db / 20);
}

export function gainToDb(g) {
  if (g <= 1e-6) return -120;
  return Number((20 * Math.log10(g)).toFixed(2));
}

/** Constant-power stereo panner (-1 = hard left, 0 = center, +1 = hard right). */
export function addPan(left, right, idx, sample, pan = 0) {
  if (idx < 0 || idx >= left.length) return;
  const p = clamp(pan, -1, 1);
  const angle = (p + 1) * (Math.PI / 4);
  left[idx] += sample * Math.cos(angle);
  right[idx] += sample * Math.sin(angle);
}

/** PolyBLEP anti-aliasing correction term for discontinuities at phase wrap. */
export function polyBlep(t, dt) {
  if (dt <= 0) return 0;
  if (t < dt) {
    const x = t / dt;
    return x + x - x * x - 1;
  }
  if (t > 1 - dt) {
    const x = (t - 1) / dt;
    return x * x + x + x + 1;
  }
  return 0;
}

/** Evaluates an anti-aliased oscillator sample for phase p in [0, 1) and phase increment dt. */
export function sampleOsc(wave, phase, dt, duty = 0.5, rng = null) {
  const p = phase - Math.floor(phase);
  switch (wave) {
    case 'saw': {
      return (2 * p - 1) - polyBlep(p, dt);
    }
    case 'square':
    case 'pulse': {
      const d = clamp(duty, 0.05, 0.95);
      let s = p < d ? 1 : -1;
      s += polyBlep(p, dt);
      s -= polyBlep((p + 1 - d) % 1, dt);
      return s;
    }
    case 'triangle': {
      // Smooth band-limited-ish triangle derived from folded phase
      return 1 - 4 * Math.abs(Math.round(p - 0.25) - (p - 0.25));
    }
    case 'noise':
      return rng ? rng() * 2 - 1 : 0;
    case 'sine':
    default:
      return Math.sin(2 * Math.PI * p);
  }
}

/** Deterministic colored noise generator: white, pink (Paul Kellet 7-pole), brown, crackle, lfsr (NES 15-bit). */
export function createNoiseGen(rng) {
  let b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
  let brown = 0;
  let lfsr = 1;
  let lfsrAccum = 0;
  let lfsrOut = 1;

  return {
    white() {
      return rng() * 2 - 1;
    },
    pink() {
      const white = rng() * 2 - 1;
      b0 = 0.99886 * b0 + white * 0.0555179;
      b1 = 0.99332 * b1 + white * 0.0750759;
      b2 = 0.96900 * b2 + white * 0.1538520;
      b3 = 0.86650 * b3 + white * 0.3104856;
      b4 = 0.55000 * b4 + white * 0.5329522;
      b5 = -0.7616 * b5 - white * 0.0168980;
      const out = b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362;
      b6 = white * 0.115926;
      return clamp(out * 0.16, -1, 1);
    },
    brown() {
      const white = rng() * 2 - 1;
      brown = (brown + 0.025 * white) / 1.025;
      return clamp(brown * 3.2, -1, 1);
    },
    crackle(density = 0.015) {
      const u = rng();
      if (u < density) return (rng() * 2 - 1) * (0.4 + rng() * 0.6);
      return 0;
    },
    lfsr(div = 1, shortMode = false) {
      lfsrAccum++;
      if (lfsrAccum >= Math.max(1, Math.round(div))) {
        lfsrAccum = 0;
        const tap = shortMode ? ((lfsr >> 6) & 1) : ((lfsr >> 1) & 1);
        const fb = (lfsr & 1) ^ tap;
        lfsr = (lfsr >> 1) | (fb << 14);
        lfsrOut = (lfsr & 1) ? 1 : -1;
      }
      return lfsrOut;
    },
    sample(kind = 'white', opts = {}) {
      switch (kind) {
        case 'pink': return this.pink();
        case 'brown': return this.brown();
        case 'crackle': return this.crackle(opts.density ?? 0.015);
        case 'lfsr': return this.lfsr(opts.lfsrDiv ?? 2, Boolean(opts.shortMode));
        case 'white':
        default: return this.white();
      }
    },
  };
}

/** RBJ Audio EQ Cookbook Biquad filter (lowpass, highpass, bandpass, notch, peaking, lowshelf, highshelf). */
export function createBiquad(type = 'lowpass', freqHz = 1000, q = 0.707, gainDb = 0, sr = DEFAULT_SAMPLE_RATE) {
  let b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
  let z1 = 0, z2 = 0;

  function setParams(nextType, nextFreq, nextQ = 0.707, nextGainDb = 0) {
    const f = clamp(nextFreq, 12, sr * 0.47);
    const Q = Math.max(0.05, nextQ);
    const w0 = (2 * Math.PI * f) / sr;
    const cosW = Math.cos(w0);
    const sinW = Math.sin(w0);
    const alpha = sinW / (2 * Q);
    const A = Math.pow(10, nextGainDb / 40);

    let nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;
    switch (nextType) {
      case 'highpass':
        nb0 = (1 + cosW) * 0.5; nb1 = -(1 + cosW); nb2 = (1 + cosW) * 0.5;
        na0 = 1 + alpha; na1 = -2 * cosW; na2 = 1 - alpha;
        break;
      case 'bandpass':
        nb0 = alpha; nb1 = 0; nb2 = -alpha;
        na0 = 1 + alpha; na1 = -2 * cosW; na2 = 1 - alpha;
        break;
      case 'notch':
        nb0 = 1; nb1 = -2 * cosW; nb2 = 1;
        na0 = 1 + alpha; na1 = -2 * cosW; na2 = 1 - alpha;
        break;
      case 'peaking':
        nb0 = 1 + alpha * A; nb1 = -2 * cosW; nb2 = 1 - alpha * A;
        na0 = 1 + alpha / A; na1 = -2 * cosW; na2 = 1 - alpha / A;
        break;
      case 'lowshelf': {
        const sq = 2 * Math.sqrt(A) * alpha;
        nb0 = A * ((A + 1) - (A - 1) * cosW + sq);
        nb1 = 2 * A * ((A - 1) - (A + 1) * cosW);
        nb2 = A * ((A + 1) - (A - 1) * cosW - sq);
        na0 = (A + 1) + (A - 1) * cosW + sq;
        na1 = -2 * ((A - 1) + (A + 1) * cosW);
        na2 = (A + 1) + (A - 1) * cosW - sq;
        break;
      }
      case 'highshelf': {
        const sq = 2 * Math.sqrt(A) * alpha;
        nb0 = A * ((A + 1) + (A - 1) * cosW + sq);
        nb1 = -2 * A * ((A - 1) + (A + 1) * cosW);
        nb2 = A * ((A + 1) + (A - 1) * cosW - sq);
        na0 = (A + 1) - (A - 1) * cosW + sq;
        na1 = 2 * ((A - 1) - (A + 1) * cosW);
        na2 = (A + 1) - (A - 1) * cosW - sq;
        break;
      }
      case 'lowpass':
      default:
        nb0 = (1 - cosW) * 0.5; nb1 = 1 - cosW; nb2 = (1 - cosW) * 0.5;
        na0 = 1 + alpha; na1 = -2 * cosW; na2 = 1 - alpha;
        break;
    }

    const inv = 1 / na0;
    b0 = nb0 * inv;
    b1 = nb1 * inv;
    b2 = nb2 * inv;
    a1 = na1 * inv;
    a2 = na2 * inv;
  }

  setParams(type, freqHz, q, gainDb);

  return {
    setParams,
    reset() { z1 = 0; z2 = 0; },
    process(x) {
      const y = b0 * x + z1;
      z1 = b1 * x - a1 * y + z2;
      z2 = b2 * x - a2 * y;
      return y;
    },
  };
}

export function adsrEnvelope(t, duration, attack = 0.005, decay = 0.05, sustain = 0.4, release = 0.05) {
  if (t < 0 || t >= duration) return 0;
  const a = Math.max(0.0005, attack);
  const d = Math.max(0.0005, decay);
  const r = Math.max(0.0005, release);
  const relStart = Math.max(a + d, duration - r);
  const totalFixed = a + d + r;
  if (totalFixed > duration && duration > 0) {
    const scale = duration / totalFixed;
    const sa = a * scale;
    const sd = d * scale;
    const sr = r * scale;
    if (t < sa) return t / sa;
    if (t < sa + sd) return 1 - ((t - sa) / sd) * (1 - sustain);
    return sustain * Math.max(0, 1 - (t - (sa + sd)) / Math.max(0.0005, sr));
  }
  if (t < a) return t / a;
  if (t < a + d) return 1 - ((t - a) / d) * (1 - sustain);
  if (t < relStart) return sustain;
  return sustain * Math.max(0, 1 - (t - relStart) / r);
}

function shapeSample(x, drive = 1, shape = 'soft') {
  if (drive <= 1.001 && shape === 'soft') return x;
  const d = x * Math.max(0.1, drive);
  switch (shape) {
    case 'tube':
      return d >= 0 ? Math.tanh(d) : Math.tanh(d * 0.85) * 1.08;
    case 'fold': {
      let v = d;
      while (v > 1 || v < -1) {
        if (v > 1) v = 2 - v;
        else if (v < -1) v = -2 - v;
      }
      return v;
    }
    case 'soft':
    default:
      return Math.tanh(d);
  }
}

/** Anti-aliased oscillator layer (supports unison supersaw, dynamic biquad sweep, drive, and bitcrush). */
export function renderOscLayer(left, right, cfg, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(1)) {
  const startSec = Math.max(0, Number(cfg.start) || 0);
  const durSec = Math.max(0.005, Number(cfg.duration) || 0.2);
  const startIdx = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - startIdx);
  if (len <= 0) return;

  const wave = cfg.wave || 'saw';
  const duty = Number(cfg.duty ?? 0.5);
  const f0 = Math.max(18, Number(cfg.freqStart ?? cfg.freq ?? 440));
  const f1 = Math.max(18, Number(cfg.freqEnd ?? f0));
  const pitchCurve = Number(cfg.pitchCurve ?? 1);
  const gain = Number(cfg.gain ?? 0.5);
  const pan = Number(cfg.pan ?? 0);
  const unison = Math.max(1, Math.min(7, Math.round(cfg.unison ?? 1)));
  const detuneCents = Number(cfg.detuneCents ?? 14);
  const attack = Number(cfg.attack ?? 0.004);
  const decay = Number(cfg.decay ?? Math.min(0.08, durSec * 0.4));
  const sustain = Number(cfg.sustain ?? 0.35);
  const release = Number(cfg.release ?? Math.min(0.08, durSec * 0.3));
  const vibHz = Number(cfg.vibratoFreq ?? 0);
  const vibDepth = Number(cfg.vibratoDepth ?? 0);
  const vibDelay = Number(cfg.vibratoDelay ?? 0);
  const tremHz = Number(cfg.tremoloFreq ?? 0);
  const tremDepth = Number(cfg.tremoloDepth ?? 0);
  const drive = Number(cfg.drive ?? 1);
  const shape = cfg.shape || 'soft';
  const crushBits = Number(cfg.bitcrushBits ?? 0);
  const srDiv = Math.max(1, Math.round(cfg.sampleRateDiv ?? 1));

  const phases = new Float64Array(unison);
  const detunes = new Float64Array(unison);
  const pans = new Float64Array(unison);
  for (let v = 0; v < unison; v++) {
    phases[v] = unison > 1 ? rng() * 0.99 : 0;
    const norm = unison > 1 ? (v / (unison - 1)) * 2 - 1 : 0;
    detunes[v] = Math.pow(2, (norm * detuneCents) / 1200);
    pans[v] = clamp(pan + norm * (unison > 1 ? 0.45 : 0), -1, 1);
  }

  const useFilter = Boolean(cfg.filterType || cfg.filterStartHz || cfg.filterEndHz);
  const fType = cfg.filterType || 'lowpass';
  const cut0 = Number(cfg.filterStartHz ?? cfg.filterHz ?? 4000);
  const cut1 = Number(cfg.filterEndHz ?? cut0);
  const fQ = Number(cfg.filterQ ?? 1.0);
  const filtL = useFilter ? createBiquad(fType, cut0, fQ, 0, sr) : null;
  const filtR = useFilter ? createBiquad(fType, cut0, fQ, 0, sr) : null;
  const invUnison = 1 / Math.sqrt(unison);

  let holdL = 0, holdR = 0;
  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const u = clamp(t / durSec, 0, 1);
    const pu = Math.pow(u, pitchCurve);
    let freq = f0 * Math.pow(f1 / f0, pu);
    if (vibHz > 0 && vibDepth > 0 && t >= vibDelay) {
      const ramp = vibDelay > 0 ? clamp((t - vibDelay) / 0.12, 0, 1) : 1;
      freq *= 1 + Math.sin(2 * Math.PI * vibHz * t) * vibDepth * ramp;
    }

    let sL = 0, sR = 0;
    for (let v = 0; v < unison; v++) {
      const vf = freq * detunes[v];
      const dt = vf / sr;
      phases[v] += dt;
      if (phases[v] >= 1) phases[v] -= Math.floor(phases[v]);
      const sample = sampleOsc(wave, phases[v], dt, duty, rng) * invUnison;
      const angle = (pans[v] + 1) * (Math.PI / 4);
      sL += sample * Math.cos(angle);
      sR += sample * Math.sin(angle);
    }

    if (useFilter && (i & 15) === 0) {
      const fc = cut0 * Math.pow(Math.max(20, cut1) / Math.max(20, cut0), u);
      filtL.setParams(fType, fc, fQ, 0);
      filtR.setParams(fType, fc, fQ, 0);
    }
    if (useFilter) {
      sL = filtL.process(sL);
      sR = filtR.process(sR);
    }

    if (drive > 1.001 || shape !== 'soft') {
      sL = shapeSample(sL, drive, shape);
      sR = shapeSample(sR, drive, shape);
    }

    if (srDiv > 1) {
      if (i % srDiv === 0) {
        holdL = sL;
        holdR = sR;
      } else {
        sL = holdL;
        sR = holdR;
      }
    }
    if (crushBits >= 2 && crushBits <= 12) {
      const levels = Math.pow(2, crushBits - 1);
      sL = Math.round(sL * levels) / levels;
      sR = Math.round(sR * levels) / levels;
    }

    let env = adsrEnvelope(t, durSec, attack, decay, sustain, release) * gain;
    if (tremHz > 0 && tremDepth > 0) {
      env *= 1 - tremDepth * (0.5 - 0.5 * Math.cos(2 * Math.PI * tremHz * t));
    }
    left[startIdx + i] += sL * env;
    right[startIdx + i] += sR * env;
  }
}

/** 2- or 3-operator FM synthesis layer for metallic hits, bells, chimes, sci-fi lasers, and FM bass. */
export function renderFmLayer(left, right, cfg, sr = DEFAULT_SAMPLE_RATE) {
  const startSec = Math.max(0, Number(cfg.start) || 0);
  const durSec = Math.max(0.005, Number(cfg.duration) || 0.3);
  const startIdx = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - startIdx);
  if (len <= 0) return;

  const c0 = Math.max(18, Number(cfg.carrierHz ?? cfg.freqStart ?? cfg.freq ?? 440));
  const c1 = Math.max(18, Number(cfg.carrierEndHz ?? cfg.freqEnd ?? c0));
  const modRatio = Number(cfg.modRatio ?? 2.0);
  const modIndex0 = Number(cfg.modIndexStart ?? cfg.modIndex ?? 3.0);
  const modIndex1 = Number(cfg.modIndexEnd ?? 0.2);
  const modDecay = Number(cfg.modDecay ?? 6.0);
  const mod2Ratio = Number(cfg.mod2Ratio ?? 0);
  const mod2Index = Number(cfg.mod2Index ?? 0);
  const attack = Number(cfg.attack ?? 0.002);
  const ampDecay = Number(cfg.decayRate ?? 3.5);
  const gain = Number(cfg.gain ?? 0.45);
  const pan = Number(cfg.pan ?? 0);
  const pitchCurve = Number(cfg.pitchCurve ?? 1);
  const feedback = Number(cfg.feedback ?? 0);

  const twoPi = 2 * Math.PI;
  let cPhase = 0;
  let mPhase = 0;
  let m2Phase = 0;
  let lastMod = 0;

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const u = clamp(t / durSec, 0, 1);
    const cf = c0 * Math.pow(c1 / c0, Math.pow(u, pitchCurve));
    const mf = cf * modRatio;
    const mIdx = modIndex1 + (modIndex0 - modIndex1) * Math.exp(-t * modDecay);

    mPhase += mf / sr;
    const mod1 = Math.sin(twoPi * mPhase + lastMod * feedback) * mIdx;
    lastMod = mod1;

    let mod2 = 0;
    if (mod2Ratio > 0 && mod2Index > 0) {
      m2Phase += (cf * mod2Ratio) / sr;
      mod2 = Math.sin(twoPi * m2Phase) * mod2Index * Math.exp(-t * modDecay * 1.4);
    }

    cPhase += cf / sr;
    const s = Math.sin(twoPi * cPhase + mod1 + mod2);
    const atk = clamp(t / Math.max(0.0005, attack), 0, 1);
    const rel = t > durSec - 0.025 ? clamp((durSec - t) / 0.025, 0, 1) : 1;
    const env = atk * Math.exp(-t * ampDecay) * rel * gain;
    addPan(left, right, startIdx + i, s * env, pan);
  }
}

/** Modal filter-bank layer for physical percussion, swords, anvils, coins, wood doors, footsteps, and glass. */
export function renderModalLayer(left, right, cfg, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(2)) {
  const startSec = Math.max(0, Number(cfg.start) || 0);
  const durSec = Math.max(0.01, Number(cfg.duration) || 0.35);
  const startIdx = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - startIdx);
  if (len <= 0) return;

  const modes = Array.isArray(cfg.modes) && cfg.modes.length > 0
    ? cfg.modes
    : [{ freq: cfg.freq ?? 440, amp: 1, decay: 6 }];
  const gain = Number(cfg.gain ?? 0.5);
  const pan = Number(cfg.pan ?? 0);
  const strikeMs = Math.max(0.5, Number(cfg.strikeMs ?? 4));
  const strikeNoise = Number(cfg.strikeNoise ?? 0.25);
  const pitchJitter = Number(cfg.pitchJitter ?? 0);

  const twoPi = 2 * Math.PI;
  const activeModes = modes.map((m) => ({
    freq: Math.max(25, Number(m.freq) * (1 + (pitchJitter ? (rng() - 0.5) * pitchJitter : 0))),
    amp: Number(m.amp ?? 0.5),
    decay: Math.max(0.5, Number(m.decay ?? 8)),
    phase: rng() * 0.15,
  }));
  const strikeSamples = Math.max(4, Math.round((strikeMs / 1000) * sr));
  let normSum = 0;
  for (const m of activeModes) normSum += Math.abs(m.amp);
  const modeNorm = normSum > 0 ? 1 / Math.max(1, normSum * 0.65) : 1;

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    let sum = 0;
    for (let k = 0; k < activeModes.length; k++) {
      const m = activeModes[k];
      m.phase += m.freq / sr;
      sum += Math.sin(twoPi * m.phase) * m.amp * Math.exp(-t * m.decay);
    }
    sum *= modeNorm;

    if (strikeNoise > 0 && i < strikeSamples) {
      const se = Math.exp(-i / Math.max(1, strikeSamples * 0.3));
      sum += (rng() * 2 - 1) * strikeNoise * se;
    }

    const atk = clamp(t / 0.0012, 0, 1);
    const rel = t > durSec - 0.015 ? clamp((durSec - t) / 0.015, 0, 1) : 1;
    addPan(left, right, startIdx + i, sum * atk * rel * gain, pan);
  }
}

/** Colored noise layer through a dynamic biquad sweep with optional modulation/grain bursts. */
export function renderNoiseLayer(left, right, cfg, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(3)) {
  const startSec = Math.max(0, Number(cfg.start) || 0);
  const durSec = Math.max(0.005, Number(cfg.duration) || 0.25);
  const startIdx = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - startIdx);
  if (len <= 0) return;

  const noiseKind = cfg.noise || 'white';
  const genL = createNoiseGen(rng);
  const genR = createNoiseGen(rng);
  const fType = cfg.filterType || 'bandpass';
  const cut0 = Number(cfg.filterStartHz ?? cfg.filterHz ?? 1200);
  const cut1 = Number(cfg.filterEndHz ?? cut0);
  const fQ = Number(cfg.filterQ ?? 1.2);
  const filtL = createBiquad(fType, cut0, fQ, 0, sr);
  const filtR = createBiquad(fType, cut0, fQ, 0, sr);
  const attack = Number(cfg.attack ?? 0.005);
  const decay = Number(cfg.decay ?? Math.min(0.08, durSec * 0.4));
  const sustain = Number(cfg.sustain ?? 0.35);
  const release = Number(cfg.release ?? Math.min(0.08, durSec * 0.3));
  const gain = Number(cfg.gain ?? 0.45);
  const pan = Number(cfg.pan ?? 0);
  const modHz = Number(cfg.modFreq ?? cfg.vibratoFreq ?? 0);
  const modDepth = Number(cfg.modDepth ?? cfg.vibratoDepth ?? 0);
  const stereo = cfg.stereo !== false;
  const drive = Number(cfg.drive ?? 1);
  const crushBits = Number(cfg.bitcrushBits ?? 0);
  const noiseOpts = { density: cfg.density ?? 0.02, lfsrDiv: cfg.lfsrDiv ?? 2, shortMode: cfg.shortMode };

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const u = clamp(t / durSec, 0, 1);
    if ((i & 15) === 0) {
      const fc = cut0 * Math.pow(Math.max(20, cut1) / Math.max(20, cut0), u);
      filtL.setParams(fType, fc, fQ, 0);
      if (stereo) filtR.setParams(fType, fc, fQ, 0);
    }
    let sL = filtL.process(genL.sample(noiseKind, noiseOpts));
    let sR = stereo ? filtR.process(genR.sample(noiseKind, noiseOpts)) : sL;
    if (drive > 1.001) {
      sL = Math.tanh(sL * drive);
      sR = Math.tanh(sR * drive);
    }
    if (crushBits >= 2 && crushBits <= 12) {
      const levels = Math.pow(2, crushBits - 1);
      sL = Math.round(sL * levels) / levels;
      sR = Math.round(sR * levels) / levels;
    }

    let env = adsrEnvelope(t, durSec, attack, decay, sustain, release) * gain;
    if (modHz > 0 && modDepth > 0) {
      env *= 1 - modDepth * (0.5 - 0.5 * Math.sin(2 * Math.PI * modHz * t));
    }
    const angle = (clamp(pan, -1, 1) + 1) * (Math.PI / 4);
    left[startIdx + i] += sL * env * Math.cos(angle) * 1.25;
    right[startIdx + i] += sR * env * Math.sin(angle) * 1.25;
  }
}

/** Upgraded Karplus-Strong waveguide pluck layer with pick position and body resonance. */
export function renderPluckLayer(left, right, cfg, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(4)) {
  const startSec = Math.max(0, Number(cfg.start) || 0);
  const durSec = Math.max(0.05, Number(cfg.duration) || 0.8);
  const freq = Math.max(40, Number(cfg.freq ?? cfg.freqStart ?? 220));
  const startIdx = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - startIdx);
  if (len <= 0) return;

  const period = Math.max(2, Math.round(sr / freq));
  const ring = new Float32Array(period);
  const brightness = clamp(Number(cfg.brightness ?? 0.52), 0.15, 0.95);
  const pickPos = clamp(Number(cfg.pickPos ?? 0.25), 0.05, 0.5);
  const damping = clamp(Number(cfg.damping ?? (0.9964 - (freq > 380 ? 0.001 : 0))), 0.96, 0.9994);
  const bodyMix = clamp(Number(cfg.bodyMix ?? 0.38), 0, 1);
  const gain = Number(cfg.gain ?? 0.5);
  const pan = Number(cfg.pan ?? 0);

  let prev = 0;
  for (let i = 0; i < period; i++) {
    const white = rng() * 2 - 1;
    prev = prev * (1 - brightness) + white * brightness;
    ring[i] = prev;
  }
  // Pick-position comb notch for authentic guitar/harp tone
  const pickOffset = Math.max(1, Math.round(period * pickPos));
  for (let i = period - 1; i >= pickOffset; i--) {
    ring[i] -= ring[i - pickOffset] * 0.48;
  }

  const bodyFilt = createBiquad('peaking', Math.min(320, Math.max(110, freq * 0.8)), 1.6, 5.5, sr);
  let pos = 0;
  let last = 0;
  for (let i = 0; i < len; i++) {
    const cur = ring[pos];
    const next = (cur + last) * 0.5 * damping;
    last = cur;
    ring[pos] = next;
    pos++;
    if (pos >= period) pos = 0;

    const t = i / sr;
    const atk = clamp(t / 0.003, 0, 1);
    const rel = t > durSec - 0.05 ? clamp((durSec - t) / 0.05, 0, 1) : 1;
    const env = atk * rel * gain;
    const body = bodyFilt.process(cur);
    const s = cur * (1 - bodyMix) + body * bodyMix;
    addPan(left, right, startIdx + i, s * env, pan);
  }
}

/** Stereo LFO-modulated chorus for pads, strings, synth leads, and cozy electric pianos. */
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
