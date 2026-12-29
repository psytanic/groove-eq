// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The check: node tools/check.mjs (about half a minute)
//   1. the plugin's measured response, against tools/reference.mjs
//   2. the loop: what it records, what it repeats, and that the host's playback stops it
//   3. Apple's validator on the Audio Unit, if it is installed (./build.sh)
// Build the tool first: cmake --build build --target eqtool -j 8
import { existsSync } from 'node:fs';
import { spawnSync, spawn } from 'node:child_process';
import { homedir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { eqResponse, EQ_TYPES } from './reference.mjs';

const root = fileURLToPath(new URL('..', import.meta.url));

const B = (type, freq, gain = 0, q = 1, slope = 24) => ({ on: true, type, freq, gain, q, slope });
const sets = [];
for (const type of EQ_TYPES) for (const freq of [60, 1000, 9000]) for (const [gain, q] of [[-12, 0.7071], [9, 3]]) sets.push({ out: 0, bands: [B(type, freq, gain, q)] });
for (const slope of [12, 24, 36, 48]) for (const t of ['lowcut', 'highcut']) sets.push({ out: 0, bands: [B(t, 500, 0, 0.7071, slope)] }, { out: -3, bands: [B(t, 500, 0, 4, slope)] });
sets.push({ out: 6, bands: [B('lowshelf', 61.36, -25.3), B('bell', 270.9, -8, 1.543), B('bell', 752.2, -6.2, 6.985), B('highshelf', 13640, -14)] });   // several at once
sets.push({ out: 0, bands: [] });

const freqs = Float64Array.from({ length: 40 }, (_, k) => 20 * Math.pow(1000, k / 39));
const input = sets.map(s => [s.out, ...s.bands.map(b => [EQ_TYPES.indexOf(b.type), b.freq, b.gain, b.q, b.slope].join(' '))].join('|')).join('\n') + '\n';

const comp = homedir() + '/Library/Audio/Plug-Ins/Components/Groove EQ.component';
const au = existsSync(comp) ? new Promise(done => { let o = ''; const p = spawn('auval', ['-v', 'aufx', 'Greq', 'Funk']); p.stdout.on('data', d => { o += d; }); p.on('close', c => done({ c, o })); }) : null;

const r = spawnSync(root + 'build/eqtool_artefacts/Release/eqtool', ['response'], { input, encoding: 'utf8', maxBuffer: 1 << 26 });
if (r.status !== 0) throw new Error('eqtool failed: ' + (r.stderr || r.error));
const rows = r.stdout.trim().split('\n').map(l => l.split(' ').map(Number));
let bad = rows.length === sets.length ? 0 : 1, worst = 0;
sets.forEach((s, i) => {
  const want = eqResponse(s.bands, freqs, 48000);
  let w = 0;
  want.forEach((v, k) => { if (v + s.out > -80) w = Math.max(w, Math.abs(v + s.out - (rows[i] || [])[k])); });   // below -80 dB a float's own noise shows
  worst = Math.max(worst, w);
  if (!(w < 0.05)) { bad++; console.log('FAIL', w, JSON.stringify(s)); }
});
console.log(`response: ${sets.length} EQs against the reference, worst difference ${worst.toFixed(4)} dB`);
const lp = spawnSync(root + 'build/eqtool_artefacts/Release/eqtool', ['loop'], { encoding: 'utf8' });
if (lp.status !== 0) bad++;
console.log(lp.stdout.trim());
if (au) { const { c, o } = await au; if (c) { bad++; console.log(o); } console.log('auval:', c ? 'FAILED' : 'passed'); }
else console.log('auval: skipped (the AU is not installed: ./build.sh)');
console.log(bad ? `${bad} FAILED` : 'ALL PASSED');
process.exit(bad ? 1 : 0);
