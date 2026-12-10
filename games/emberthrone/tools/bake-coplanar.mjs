// Writes assets/world/coplanar.bin: what laying the world's shared-plane faces apart does to each region (world.c
// wb_coplanar_job, games/common/coplanar.h cop_record), so a load puts it back in place of searching for it.
// Run it after anything that changes the world's meshes (tests/emberthrone-load.mjs fails until then), with the cart
// built: node games/emberthrone/tools/bake-coplanar.mjs [--check] [--gpu gl|webgpu] [--extra <NAME=VALUE ...>]
//   --check   write nothing, fail when the file is not what this build's world gives
import { readFileSync, writeFileSync, mkdirSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { openCart } from '../../../tests/lib/romdev.mjs';
const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const out = join(dirname(fileURLToPath(import.meta.url)), '../assets/world/coplanar.bin');
const h = await openCart('emberthrone', { gpu: arg('--gpu', 'gl'), tag: 'etbake', load: { firstCommand: `env COPLANAR_RECORD=1 ${arg('--extra', '')} -- test_run` } });
const CHUNK = 12000;
let words = [];
try {
  for (let total = 1; words.length < total;) {
    const r = await h.command(`coplanar_record ${words.length} ${CHUNK}`);
    total = r.words;
    if (!r.hex) throw new Error(`no words at ${words.length} of ${total}`);
    for (let i = 0; i < r.hex.length; i += 8) words.push(parseInt(r.hex.slice(i, i + 8), 16) >>> 0);
  }
} finally { await h.close(); }
const buf = Buffer.alloc(words.length * 4);
words.forEach((w, i) => buf.writeUInt32LE(w, i * 4));
const same = existsSync(out) && readFileSync(out).equals(buf);
console.log(`${words.length * 4} bytes, ${same ? 'the same as' : 'not'} assets/world/coplanar.bin`);
if (process.argv.includes('--check')) process.exit(same ? 0 : 1);
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, buf);
