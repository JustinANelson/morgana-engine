export const n = (freq, start, duration, extra = {}) => ({
  type: 'osc', wave: 'triangle', freqStart: freq, freqEnd: freq, start, duration,
  attack: 0.004, decay: Math.min(0.06, duration * 0.45), sustain: 0.25, release: Math.min(0.06, duration * 0.35),
  gain: 0.4, ...extra,
});

export const fm = (carrierHz, start, duration, extra = {}) => ({
  type: 'fm', carrierHz, start, duration, modRatio: 2.0, modIndexStart: 2.5, modIndexEnd: 0.2,
  modDecay: 7, decayRate: 4.5, attack: 0.002, gain: 0.42, ...extra,
});

export const modal = (modes, start, duration, extra = {}) => ({
  type: 'modal', modes, start, duration, strikeMs: 4, strikeNoise: 0.25, gain: 0.5, ...extra,
});

export const ns = (noise, start, duration, extra = {}) => ({
  type: 'noise', noise, start, duration, filterType: 'bandpass', filterStartHz: 1200, filterEndHz: 800,
  filterQ: 1.2, attack: 0.004, decay: Math.min(0.07, duration * 0.4), sustain: 0.2,
  release: Math.min(0.07, duration * 0.35), gain: 0.42, ...extra,
});

export const pluck = (freq, start, duration, extra = {}) => ({
  type: 'pluck', freq, start, duration, brightness: 0.55, pickPos: 0.25, bodyMix: 0.35, gain: 0.48, ...extra,
});
