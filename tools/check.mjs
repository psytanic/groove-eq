// Groove EQ. Copyright (C) 2026 Funky New Media
// SPDX-License-Identifier: AGPL-3.0-only
// Free software, with no warranty: see LICENSE.
// The check: node tools/check.mjs (about half a minute)
//   1. the plugin's measured response: CLEAN against tools/reference.mjs, and each style against its circuit there
//   2. the sound (tools/sound.h): CLEAN is 0.6's to the bit; the styles' curves; DRIVE, MIX, MATCH; no clicks
//   3. the loop, the panel and About, by their own buttons
//   4. no other maker's name in it
//   5. Apple's validator on the Audio Unit, if it is installed (./build.sh)
// Build the tool first: cmake --build build --target eqtool -j 8
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { spawnSync, spawn } from 'node:child_process';
import { homedir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { eqResponse, styleResponse, EQ_TYPES, STYLES } from './reference.mjs';

const root = fileURLToPath(new URL('..', import.meta.url));

const B = (type, freq, gain = 0, q = 1, slope = 24) => ({ on: true, type, freq, gain, q, slope });
const sets = [];
for (const type of EQ_TYPES) for (const freq of [60, 1000, 9000]) for (const [gain, q] of [[-12, 0.7071], [9, 3]]) sets.push({ out: 0, bands: [B(type, freq, gain, q)] });
for (const slope of [12, 24, 36, 48]) for (const t of ['lowcut', 'highcut']) sets.push({ out: 0, bands: [B(t, 500, 0, 0.7071, slope)] }, { out: -3, bands: [B(t, 500, 0, 4, slope)] });
sets.push({ out: 6, bands: [B('lowshelf', 61.36, -25.3), B('bell', 270.9, -8, 1.543), B('bell', 752.2, -6.2, 6.985), B('highshelf', 13640, -14)] });   // several at once
sets.push({ out: 0, bands: [] });

const freqs = Float64Array.from({ length: 40 }, (_, k) => 20 * Math.pow(1000, k / 39));

// The analog styles, against their circuits
const styled = [];
for (const style of STYLES.slice(1)) {
  for (const type of EQ_TYPES) for (const freq of [40, 1000, 6000, 12000]) for (const [gain, q] of [[-12, 0.7071], [4, 1], [9, 3]]) styled.push({ style, out: 0, mix: 1, bands: [B(type, freq, gain, q)] });
  for (const slope of [12, 36, 48]) for (const t of ['lowcut', 'highcut']) styled.push({ style, out: 0, mix: 1, bands: [B(t, 500, 0, 1.2, slope)] });
  styled.push({ style, out: -2, mix: 0.4, bands: [B('lowshelf', 80, 6), B('bell', 900, -9, 1.5), B('highshelf', 7000, 5)] });   // MIX: the phases count too
}
for (const [up, down] of [[12, 12], [6, 4], [15, 18], [0, 10], [-3, 5], [25, 0]]) for (const freq of [30, 100]) styled.push({ style: 'VACUUM', out: 0, mix: 1, bands: [{ ...B('lowshelf', freq, up), atten: down }] });
const line = s => [[s.out, STYLES.indexOf(s.style || 'CLEAN'), 100 * (s.mix ?? 1)].join(' '), ...s.bands.map(b => [EQ_TYPES.indexOf(b.type), b.freq, b.gain, b.q, b.slope, b.atten || 0].join(' '))].join('|');

const comp = [homedir(), ''].map(d => d + '/Library/Audio/Plug-Ins/Components/Groove EQ.component').find(existsSync) || '';   // this user's, or the installer's
const au = existsSync(comp) ? new Promise(done => { let o = ''; const p = spawn('auval', ['-v', 'aufx', 'Greq', 'Funk']); p.stdout.on('data', d => { o += d; }); p.on('close', c => done({ c, o })); }) : null;

const input = [...sets, ...styled].map(line).join('\n') + '\n';
// the rest runs beside the first part
const parts = ['clean', 'styles', 'drive', 'fades', 'loop'].map(what => new Promise(done => { let o = ''; const p = spawn(root + 'build/eqtool_artefacts/Release/eqtool', [what]); p.stdout.on('data', d => { o += d; }); p.on('error', e => done({ c: 1, o: `${what}: ${e}` })); p.on('close', c => done({ c, o: c === null ? o + `FAIL ${what}: it crashed` : o })); }));
const r = spawnSync(root + 'build/eqtool_artefacts/Release/eqtool', ['response'], { input, encoding: 'utf8', maxBuffer: 1 << 26 });
if (r.status !== 0) throw new Error('eqtool failed: ' + (r.stderr || r.error));
const rows = r.stdout.trim().split('\n').map(l => l.split(' ').map(Number));
let bad = rows.length === sets.length + styled.length ? 0 : 1, worst = 0;
sets.forEach((s, i) => {
  const want = eqResponse(s.bands, freqs, 48000);
  let w = 0;
  want.forEach((v, k) => { if (v + s.out > -80) w = Math.max(w, Math.abs(v + s.out - (rows[i] || [])[k])); });   // below -80 dB a float's own noise shows
  worst = Math.max(worst, w);
  if (!(w < 0.05)) { bad++; console.log('FAIL', w, JSON.stringify(s)); }
});
console.log(`response: ${sets.length} EQs against the reference, worst difference ${worst.toFixed(4)} dB`);
let off = 0, where = '';
styled.forEach((s, i) => {
  const want = styleResponse(s.style, s.bands, Array.from(freqs), s.mix), got = rows[sets.length + i] || [];
  let w = 0;
  want.forEach((v, k) => { if (v > -20) w = Math.max(w, Math.abs(v + s.out - got[k])); });
  if (w > off) { off = w; where = JSON.stringify(s); }
  if (!(w < 0.6)) { bad++; console.log('FAIL', w.toFixed(2), JSON.stringify(s)); }
});
console.log(`styles: ${styled.length} EQs against their circuits, 20 Hz to 20 kHz, down to -20 dB, worst difference ${off.toFixed(3)} dB (${where})`);
for (const p of parts) { const { c, o } = await p; if (c !== 0) bad++; console.log(o.trim()); }

// No other maker's name, in the plugin's own source or in what was built from it, but for the four in the MODEL keys' tooltips
const hardware = ['Pultec', 'Neve 1073', 'API 550', 'SSL 4000'], tips = hardware.map(h => `"${h}"`).join(', ');
const names = /pultec|\bneve\b|\b1073\b|\b550[ab]?\b|\bapi 5|\bssl\b|solid state logic|eqp-?1/i;
const texts = readdirSync(root + 'Source').map(f => ['Source/' + f, readFileSync(root + 'Source/' + f, 'latin1').replace(f === 'Editor.cpp' ? tips : '', '')]).concat(['README.md', ...readdirSync(root + 'packaging').map(f => 'packaging/' + f)].map(f => [f, readFileSync(root + f, 'latin1')]));
const built = comp + '/Contents/MacOS/Groove EQ';
if (existsSync(built)) texts.push(['the installed AU', spawnSync('strings', ['-n', '4', built], { encoding: 'latin1', maxBuffer: 1 << 28 }).stdout.split('\n').filter(l => !hardware.includes(l) && /pultec|\bneve\b|solid state logic|eqp-?1/i.test(l)).join('\n')]);
const found = texts.filter(([, t]) => names.test(t));
for (const [f, t] of found) { bad++; console.log('FAIL names:', f, 'has', t.match(names)[0]); }
if (!found.length) console.log(`names: none of another maker's outside the MODEL tooltips, in ${texts.length} files`);

if (au) { const { c, o } = await au; if (c) { bad++; console.log(o); } console.log('auval:', c ? 'FAILED' : 'passed'); }
else console.log('auval: skipped (no AU is installed: ./build.sh, on a Mac)');
console.log(bad ? `${bad} FAILED` : 'ALL PASSED');
process.exit(bad ? 1 : 0);
