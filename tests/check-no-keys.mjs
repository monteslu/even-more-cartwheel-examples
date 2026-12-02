// keys guard: games read the controller only. Every wasmcart host maps the keyboard to pad 0 with its own keymap, so
// a game binds no keys and never names one to the player.
//   bindings  every input map (games/<game>/project.cwproj, games/<game>/assets/project.cwproj, any input.cfg): no
//             `key:` item on an input.* line
//   code      every C source and header of a game (shaders left out): no string literal holding a `key:` binding or
//             `{key:` markup, and no key name the player would read (Space, Enter, Esc, Tab, Shift, WASD, "arrow keys",
//             "keyboard", letters such as "Z / C" or "J K L"); a line that really means it carries `keys-ok: <reason>`
//   control   --control runs the same check on tests/keys-guard-fixture (a map with a key binding, a C file with a
//             key-name prompt and a `key:` binding string), which must fail on every one of its planted lines
// Run: node tests/check-no-keys.mjs [--control] [dir]
import fs from 'node:fs';
import path from 'node:path';

const here = path.dirname(new URL(import.meta.url).pathname);
const control = process.argv.includes('--control');
const arg = process.argv.slice(2).find((a) => !a.startsWith('--'));
const root = arg ? path.resolve(arg) : control ? path.join(here, 'keys-guard-fixture') : path.join(here, '..', 'games');

const KEY_WORDS = /\b(Space(bar)?|SPACE|Enter|ENTER|Return|Esc|ESC|Escape|ESCAPE|Tab|TAB|Shift|SHIFT|Ctrl|CTRL|Backspace|WASD|wasd|arrow keys?|[Aa]rrows|[Kk]eyboard)\b/;
const KEY_LETTERS = /(^|[^A-Za-z])[A-Z] ?\/ ?(Up|Down|Left|Right)\b|(^|[^A-Za-z])[A-Z] ?\/ ?[A-Z]([^A-Za-z]|$)|(^|[^A-Za-z])[A-Z] [A-Z] [A-Z]([^A-Za-z]|$)/;
const strings = (line) => [...line.replace(/\/\/.*$/, '').matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => m[1]);

const problems = [];
const walk = (dir) => {
  for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
    const p = path.join(dir, e.name);
    if (e.isDirectory()) { if (!['third_party', 'programs', 'node_modules', 'build'].includes(e.name)) walk(p); continue; }
    const lines = () => fs.readFileSync(p, 'utf8').split('\n');
    if (e.name === 'project.cwproj' || e.name.endsWith('input.cfg')) {
      lines().forEach((l, i) => {
        if (/^\s*input\.\w+\s*=/.test(l) && /(^|[=,]\s*)key:/.test(l)) problems.push(`${p}:${i + 1}: a key binding: ${l.trim()}`);
      });
    } else if (/\.(c|h)$/.test(e.name) && !/shader/i.test(e.name)) {
      let comment = false;
      lines().forEach((l, i, all) => {
        // block comments hold no player text
        let code = '';
        for (let k = 0; k < l.length; k++) {
          if (comment) { if (l.startsWith('*/', k)) comment = false, k++; continue; }
          if (l.startsWith('/*', k)) { comment = true, k++; continue; }
          code += l[k];
        }
        if (/keys-ok:/.test(l) || (i > 0 && /keys-ok:/.test(all[i - 1]))) return;
        for (const s of strings(code)) {
          if (/(^|[\s,{])key:/.test(s)) problems.push(`${p}:${i + 1}: a key binding or key markup in "${s}"`);
          else if (KEY_WORDS.test(s) || KEY_LETTERS.test(s)) problems.push(`${p}:${i + 1}: a key name in "${s}"`);
        }
      });
    }
  }
};
walk(root);

if (control) {
  // every line of the fixture marked PLANTED must be caught, and nothing else
  const planted = [];
  const scan = (dir) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const p = path.join(dir, e.name);
      if (e.isDirectory()) scan(p);
      else fs.readFileSync(p, 'utf8').split('\n').forEach((l, i) => { if (/PLANTED/.test(l)) planted.push(`${p}:${i + 1}`); });
    }
  };
  scan(root);
  const caught = new Set(problems.map((s) => s.split(': ')[0]));
  const missed = planted.filter((x) => !caught.has(x));
  const extra = [...caught].filter((x) => !planted.includes(x));
  for (const s of problems) console.log(`caught ${s}`);
  for (const x of missed) console.log(`MISSED ${x}`);
  for (const x of extra) console.log(`EXTRA  ${x}`);
  const ok = planted.length > 0 && !missed.length && !extra.length;
  console.log(ok ? `keys guard control: FAIL as it must (${problems.length} of ${planted.length} planted lines caught)` : 'keys guard control: did not catch what it must');
  process.exit(ok ? 0 : 1);
}
for (const s of problems) console.log(`FAIL ${s}`);
console.log(problems.length ? `keys guard: ${problems.length} problem(s)` : `keys guard: ok (${root})`);
process.exit(problems.length ? 1 : 0);
