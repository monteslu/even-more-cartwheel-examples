// Every release cart carries its launcher art: the manifest's `art` names an
// icon, a cover, a background, a logo, a title screen and 3 to 6 labelled
// screenshots, each one in the cart and the shape wasmcart's describeArtProblems
// expects, with a description and an author beside them; and the engine's own
// art check (deps/cartwheel-engine/tools/check-art.mjs: every picture whole and
// at least the SPEC's size, a logo 1280 wide or 720 tall, a title).
// CONTROLS that must fail: the same checks on a manifest missing its cover, and
// on a cart whose logo is 1140 x 333 (Detexto's before 0.67.1, which
// describeArtProblems passed).
//
//   node tests/cart-art.mjs [game ...]     (default: every release game)
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { deflateSync, crc32 } from 'node:zlib';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const GAMES = ['beatsync', 'destructo', 'detexto', 'emberthrone', 'jewels', 'lanternfall', 'narrowline', 'pinball', 'skate', 'towers'];
const games = process.argv.slice(2).length ? process.argv.slice(2) : GAMES;
// the checks the cart SDK's pack tool uses (wasmcart src/cartArt.js)
const lib = join(ROOT, 'deps', 'cartwheel-sdk', 'cart-wgpu', 'deps', 'wasmcart-wgpu', 'src', 'cartArt.js');
if (!existsSync(lib)) { console.log(`FAIL no ${lib}: the cart SDK is older than the art support`); process.exit(1); }
const { describeArtProblems } = await import(pathToFileURL(lib).href);
const engineArt = join(ROOT, 'deps', 'cartwheel-engine', 'tools', 'check-art.mjs');
if (!existsSync(engineArt)) { console.log(`FAIL no ${engineArt}: run scripts/fetch-deps.sh`); process.exit(1); }
const { checkArt } = await import(pathToFileURL(engineArt).href);

/** what is wrong with one cart's art and credits ([] when nothing) */
function problems(manifest, read) {
  const out = [];
  if (!manifest) return ['no manifest.json'];
  if (typeof manifest.description !== 'string' || !manifest.description.trim()) out.push('no description');
  else if (manifest.description.length > 300) out.push(`description is ${manifest.description.length} characters (over 300)`);
  if (typeof manifest.author !== 'string' || !manifest.author.trim()) out.push('no author');
  const art = manifest.art;
  if (!art) return [...out, 'no art'];
  for (const k of ['icon', 'cover', 'background', 'logo', 'title']) if (typeof art[k] !== 'string') out.push(`no ${k}`);
  const shots = Array.isArray(art.screenshots) ? art.screenshots : [];
  if (shots.length < 3 || shots.length > 6) out.push(`${shots.length} screenshots (3 to 6)`);
  for (const s of shots) if (!s.label || !String(s.label).trim()) out.push(`screenshot ${s.path} has no label`);
  const buf = (p) => { const b = read(p); return b ? Buffer.from(b) : undefined; };
  return [...out, ...describeArtProblems(art, read), ...checkArt(manifest, buf).problems.map((p) => `check-art: ${p}`)];
}

/** a w x h RGBA PNG, transparent but for a solid band across its middle */
function png(w, h) {
  const raw = Buffer.alloc((w * 4 + 1) * h);
  for (let y = h / 3 | 0; y < (2 * h) / 3; y++) for (let x = 0; x < w; x++) raw.writeUInt32BE(0xffffffff, y * (w * 4 + 1) + 1 + x * 4);
  const chunk = (type, data) => {
    const t = Buffer.concat([Buffer.from(type, 'latin1'), data]), len = Buffer.alloc(4), c = Buffer.alloc(4);
    len.writeUInt32BE(data.length);
    c.writeUInt32BE(crc32(t));
    return Buffer.concat([len, t, c]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0), ihdr.writeUInt32BE(h, 4), ihdr[8] = 8, ihdr[9] = 6;
  return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}

function openCart(file) {
  const read = (p) => {
    const r = spawnSync('unzip', ['-p', file, p], { maxBuffer: 1 << 28 });
    return r.status === 0 && r.stdout.length ? new Uint8Array(r.stdout) : null;
  };
  const m = read('manifest.json');
  return { manifest: m ? JSON.parse(Buffer.from(m).toString('utf8')) : null, read };
}

let failed = 0;
let control = null;
for (const g of games) {
  const file = join(ROOT, 'build', 'cart-wgpu', 'carts', `${g}.wasc`);
  if (!existsSync(file)) { failed++; console.log(`FAIL ${g}: no ${file}`); continue; }
  const { manifest, read } = openCart(file);
  const p = problems(manifest, read);
  if (p.length) { failed++; console.log(`FAIL ${g}: ${p.join('; ')}`); } else {
    console.log(`ok   ${g}: ${manifest.art.screenshots.length} screenshots, by ${manifest.author}`);
    control ??= { manifest, read };
  }
}
if (control) {
  const art = { ...control.manifest.art };
  delete art.cover;
  const p = problems({ ...control.manifest, art }, control.read);
  if (!p.some((x) => /cover/.test(x))) { failed++; console.log('FAIL control: a cart with no cover passed'); } else console.log('ok   control: a cart with no cover is caught');
  const small = png(1140, 333), logo = control.manifest.art.logo;
  const q = problems(control.manifest, (path) => (path === logo ? new Uint8Array(small) : control.read(path)));
  if (!q.some((x) => /check-art: logo: .*under 1280 wide and 720 tall/.test(x))) { failed++; console.log(`FAIL control: a cart with a 1140 x 333 logo passed (${q.join('; ') || 'no problem'})`); }
  else console.log('ok   control: a cart with a 1140 x 333 logo is caught');
}
process.exit(failed ? 1 : 0);
