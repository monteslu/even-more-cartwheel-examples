/* The pad's glyphs for a keyboard player.
 *
 * The games bind no keys: every wasmcart host maps the keyboard to pad 0 with its own keymap, so a keyboard player is
 * a pad player and reads the pad's glyphs. The engine's keyboard prompt device is reached only by a raw key a host
 * passes outside its keymap, and the mouse device by a mouse moved over the picture; with no key bindings an action
 * has nothing to draw on either, so a prompt would come out blank. pad_prompts(p, in_play), called once a frame from
 * update (prompts are presentation, never the fixed tick) for a seat, draws that seat's prompts as the pad when its
 * device is the keyboard, or the mouse while in_play (a game where the mouse really plays passes false). Only this
 * header's own forcing is undone each frame, so a test's forced device stands. One translation unit per game calls
 * it (the state is static). */
#ifndef GAMES_PAD_PROMPTS_H
#define GAMES_PAD_PROMPTS_H
#include <stdbool.h>
#include <cartwheel/input.h>
#include <cartwheel/prompt.h>
#include <cartwheel/shell.h>

static inline void pad_prompts(int p, bool in_play) {
  static bool as_pad[CW_INPUT_MAX_PLAYERS];
  if (p < 0 || p >= CW_INPUT_MAX_PLAYERS) return;
  if (as_pad[p]) cw_prompt_force_device(p, CW_PROMPT_NONE), as_pad[p] = false;
  cw_prompt_device d = cw_prompt_device_of(p);
  if (d == CW_PROMPT_KEYBOARD || (d == CW_PROMPT_MOUSE && in_play)) cw_prompt_force_device(p, CW_PROMPT_PAD), as_pad[p] = true;
}
/* the game's own screens, where a prompt that matters is read: play, the pause menu (a controls card behind it) and a
 * page of the game's (how to play) */
static inline bool pad_prompts_playing(void) {
  cw_shell_screen s = cw_shell_screen_now();
  return s == CW_SHELL_PLAY || s == CW_SHELL_PAUSE || s == CW_SHELL_PAGE;
}
/* every seat up to n */
static inline void pad_prompts_seats(int n, bool in_play) {
  for (int p = 0; p < n; p++) pad_prompts(p, in_play);
}
#endif
