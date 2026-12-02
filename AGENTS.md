# Working in even-more-cartwheel-examples

Games built with [cartwheel-engine](https://github.com/monteslu/cartwheel-engine),
one directory each under `games/`. They build against the prebuilt engine SDKs
pinned in `scripts/deps.lock` and ship as dual GL + WebGPU carts (`.wasc`).

## Build and test

| Command | Does |
|---|---|
| `scripts/fetch-deps.sh` | fetches the pinned SDKs and the engine source at the same commit (its test tools) into `deps/` |
| `scripts/build.sh [app ...]` | builds `build/native` (this machine) and `build/cart-wgpu` (the cart that ships); `TARGETS=native` for one tree |
| `node tests/gate.mjs --gates-file <game>-gates.json [gate ...]` | runs a game's gates: the same run on every host it names, frames and debug state compared, each with a control run that must fail |
| `node tests/cart-smoke.mjs <game>` | a short headless run of each game's cart (what CI runs) |
| `node tests/cart-version.mjs [game ...]` | every cart's manifest carries this build's version (below), with a control that must fail |
| `node deps/cartwheel-engine/tools/check-prompts.mjs games/<game>` | the prompt check below (CI runs it for every game listed in `PROMPT_GAMES`) |
| `node tests/check-no-keys.mjs` | the keys guard below: no `key:` binding in any game's input map and no key name in a game's strings (`--control` runs it on `tests/keys-guard-fixture`, which it must catch line for line) |
| `node tests/flash-sweep.mjs [name ...] [--gpu gl\|webgpu\|both]` | the flash sweep (local only, CI has no romdev): every entry of `tests/flash-sweep.json`, a busy stretch of each game, run on romdev on GL and WebGPU and held to the photosensitive flash rules (WCAG 2.3.1, the Harding thresholds), each run with an 8 Hz strobe control that must fail, each game's own old-effect control that must fail, and a motion floor: a stretch that hardly moves proves nothing and fails |

Gates and screenshots that use the GPU go through the engine's GPU lock:
`node deps/cartwheel-engine/tools/with-gpu-suite.mjs <name> <command>`.
Split a game's whole suite into short lock holds rather than one long one.

The repository pins one engine release. When you move the pin, change the engine
commit and every SDK line (with its sha256) in `scripts/deps.lock`, run
`scripts/fetch-deps.sh`, and re-run every gate of every game you touch: a new
engine can change what a frame looks like.

## Showing controls

Prompts use the engine's button prompts (`cartwheel/prompt.h`): text names the
action, and the engine draws the glyph for the device each player holds. A pad
gets a diamond of four dots with the button to press solid, a touch screen the
on-screen control.

The games read the controller only. Every wasmcart host (the play site,
wasmcart-native, libretro, romdev's playtest) maps the keyboard to pad 0 with
one common keymap, so a game binds no keys (no `key:` in an input map or a
binding string), reads no raw keys, and never names one: a keyboard player is
pad 0 and reads the pad's glyphs. A game calls `pad_prompts_seats`
(`games/common/pad_prompts.h`) once a frame from update or render, so a raw key
a host passes outside its keymap, or the mouse in play, still draws the pad's
glyphs. `tests/check-no-keys.mjs` (in CI) holds the rule; a line that really
means a key name carries `keys-ok: <reason>`.

- Never write a button's name or colour in text or art: `{jump}: hop a gap`, not
  a letter or "the green button". Different pads put different letters and
  colours on the same button, and a keyboard or phone has none. The word "Start"
  is the one exception.
- Text says what the button does; the glyph says which one. Draw text that holds
  prompts with `cw_prompt_text` (markup: `{action}`, `{left|right}` for a pair,
  `{pad:west}` for one physical input), and single glyphs with
  `cw_prompt_action` or `cw_prompt_binding`.
- Colours belong to the game. A green lane is fine; telling the player to press
  green is not.
- When a design is about position (lanes, answer slots), lay it out where the
  buttons sit: west, south, east left to right, or a diamond.
- Confirm is south and back is east on every pad.
- Do not track the last device yourself: ask `cw_prompt_device_of`.
- Pass the seat to a prompt that one player reads (a split-screen HUD, a ready
  slot) and `-1` to one every seat reads (a title, an instructions card).
- Every pad has four face buttons, a d-pad, two shoulders, Start and Back.
  Sticks and analog triggers are not always there: anything a game needs must
  also have a binding on a button or the d-pad.

`check-prompts.mjs` fails on the usual slips in string literals ("A: jump",
"(B)", "press X", "LB / RB", "RT: gas"). It cannot see letters drawn in art or in
code, so review those by hand. A line that really means it carries `prompt-ok: <reason>` on it
or on the line above.
