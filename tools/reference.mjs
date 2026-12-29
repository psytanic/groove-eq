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

// ---- the analog styles ----
// Each worked out as its circuit, H(jw), with no sample rate anywhere: what the plugin's digital filter is meant to be.
const C = (re, im = 0) => ({ re, im }), add = (a, b) => C(a.re + b.re, a.im + b.im), mul = (a, b) => C(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re);
const div = (a, b) => { const d = b.re * b.re + b.im * b.im; return C((a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d); };
const par = (r, c, w) => (r === 0 ? C(0) : div(C(r), C(1, w * r * c)));   // a resistor with a capacitor across it
export const STYLES = ['CLEAN', 'VACUUM', 'IRON', 'IMPACT', 'EDGE'];
const KNEE = { VACUUM: 0.8, IRON: 1.2 };
function passiveLow(boost, cut, x) {   // the divider, by its impedances: K and the cut pot in series, 1 and the boost pot to ground
  const G = 10 ** (boost / 20), D = 10 ** (cut / 20), K = Math.max(10, 1.5 * G);
  const Rb = (1 + K) * (G - 1) / (1 + K - G), Ra = (1 + K) * (D - 1);
  const leg = add(C(1), par(Rb, 1 / (10 * 0.49), x)), line = add(C(K), par(Ra, 1 / 100, x));
  return mul(C(1 + K), div(leg, add(line, leg)));
}
const second = (n0, n1, n2, d0, d1, d2, x) => div(C(n0 - n2 * x * x, n1 * x), C(d0 - d2 * x * x, d1 * x));
const LOWQ = { IRON: 1, IMPACT: 0.55, EDGE: 1.1 }, HIGHQ = { IMPACT: 0.55, EDGE: 1.1 };   // a second-order shelf's Q; without one it is first order
// The resonance's own Q (its poles'), which is the coil's: what the dial means in each style
const COIL = {
  VACUUM: b => b.q,
  IRON: b => 10 ** (Math.abs(b.gain) / 40) * 0.75 * b.q * Math.min(1, Math.max(0.7, (b.freq / 1000) ** 0.15)),
  IMPACT: b => 10 ** (Math.abs(b.gain) / 40) * b.q * (0.4 + 0.054 * Math.min(18, Math.abs(b.gain))),
  EDGE: b => 10 ** (Math.abs(b.gain) / 40) * b.q,
};
const shelf = (g, q, x) => { const r = Math.sqrt(g), s = Math.sqrt(r); return q ? second(g, r * s / q, r, 1, s / q, r, x) : div(C(r, x), C(1 / r, x)); };   // a low one; a high one is its mirror in frequency
function bandAt(style, b, f) {
  const x = f / b.freq, g = 10 ** (Math.abs(b.gain) / 20);
  const flip = h => (b.gain < 0 ? div(C(1), h) : h);   // every style's cut is its boost upside down
  switch (b.type) {
    case 'lowcut': case 'highcut': {
      const n = b.slope / 12; let h = C(1);
      for (let k = 1; k <= n; k++) {
        const q = 1 / (2 * Math.cos((2 * k - 1) * Math.PI / (4 * n))) * (k === n ? b.q * Math.SQRT2 * (KNEE[style] || 1) : 1);
        h = mul(h, b.type === 'lowcut' ? second(0, 0, 1, 1, 1 / q, 1, x) : second(1, 0, 0, 1, 1 / q, 1, x));
      }
      return h;
    }
    case 'notch': return second(1, 0, 1, 1, 1 / b.q, 1, x);
    case 'bandpass': return second(0, 1 / b.q, 0, 1, 1 / b.q, 1, x);
    case 'lowshelf':
      return style !== 'VACUUM' ? flip(shelf(g, LOWQ[style], x)) : passiveLow(Math.max(b.gain, 0), (b.atten || 0) + Math.max(-b.gain, 0), x);
    case 'highshelf': return flip(shelf(g, HIGHQ[style], 1 / x));
    default: { const q = COIL[style](b); return flip(add(C(1), mul(C(g - 1), second(0, 1 / q, 0, 1, 1 / q, 1, x)))); }   // the resonance, added to the signal
  }
}
export function styleResponse(style, bands, freqs, mix = 1) {   // dB
  return freqs.map(f => { const h = bands.reduce((a, b) => (b.on ? mul(a, bandAt(style, b, f)) : a), C(1)), m = add(C(1 - mix), mul(C(mix), h)); return 10 * Math.log10(Math.max(1e-30, m.re * m.re + m.im * m.im)); });
}
