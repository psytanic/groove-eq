// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The reference: a parametric EQ's response worked out in JavaScript, by the Web Audio specification's formulas for
// BiquadFilterNode. check.mjs measures the plugin against it.
export const EQ_TYPES = ['bell', 'lowshelf', 'highshelf', 'lowcut', 'highcut', 'notch', 'bandpass'];
export const EQ_SLOPES = [12, 24, 36, 48];
export const EQ_MAX = 8;
const EQ_NODE = { bell: 'peaking', lowshelf: 'lowshelf', highshelf: 'highshelf', lowcut: 'highpass', highcut: 'lowpass', notch: 'notch', bandpass: 'bandpass' };
export const eqHasGain = t => t === 'bell' || t === 'lowshelf' || t === 'highshelf';
export const eqHasQ = t => t !== 'lowshelf' && t !== 'highshelf';
export const eqIsCut = t => t === 'lowcut' || t === 'highcut';
export function eqStages(b) {
  const type = EQ_NODE[b.type] || 'peaking';
  if (!eqIsCut(b.type)) return [{ type, freq: b.freq, q: b.q, gain: b.gain }];
  const n = Math.max(1, Math.min(4, Math.round((b.slope || 12) / 12))), out = [];
  for (let k = 1; k <= n; k++) {
    let q = 1 / (2 * Math.cos((2 * k - 1) * Math.PI / (4 * n)));
    if (k === n) q *= b.q / Math.SQRT1_2;
    out.push({ type, freq: b.freq, q, gain: 0 });
  }
  return out;
}
const eqNodeQ = s => (s.type === 'lowpass' || s.type === 'highpass' ? 20 * Math.log10(s.q) : s.q);
function eqCoefs(s, sr) {
  const f = Math.min(Math.max(s.freq, 1), sr * 0.4999), w = 2 * Math.PI * f / sr, cs = Math.cos(w), sn = Math.sin(w);
  const A = Math.pow(10, s.gain / 40), aQ = sn / (2 * s.q), aS = sn / 2 * Math.SQRT2, rA = 2 * aS * Math.sqrt(A);
  switch (s.type) {
    case 'lowpass':   return [(1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + aQ, -2 * cs, 1 - aQ];
    case 'highpass':  return [(1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + aQ, -2 * cs, 1 - aQ];
    case 'bandpass':  return [aQ, 0, -aQ, 1 + aQ, -2 * cs, 1 - aQ];
    case 'notch':     return [1, -2 * cs, 1, 1 + aQ, -2 * cs, 1 - aQ];
    case 'lowshelf':  return [A * ((A + 1) - (A - 1) * cs + rA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - rA),
                              (A + 1) + (A - 1) * cs + rA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - rA];
    case 'highshelf': return [A * ((A + 1) + (A - 1) * cs + rA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - rA),
                              (A + 1) - (A - 1) * cs + rA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - rA];
    default:          return [1 + aQ * A, -2 * cs, 1 - aQ * A, 1 + aQ / A, -2 * cs, 1 - aQ / A];
  }
}
export function eqResponse(bands, freqs, sr, out, all = false) {
  out = out || new Float64Array(freqs.length); out.fill(0);
  for (const b of bands) {
    if (!b.on && !all) continue;
    for (const s of eqStages(b)) {
      const [b0, b1, b2, a0, a1, a2] = eqCoefs(s, sr);
      for (let i = 0; i < freqs.length; i++) {
        const w = 2 * Math.PI * freqs[i] / sr, c1 = Math.cos(w), s1 = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
        const nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2, dr = a0 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
        out[i] += 10 * Math.log10(Math.max(1e-30, (nr * nr + ni * ni) / (dr * dr + di * di)));
      }
    }
  }
  return out;
}
