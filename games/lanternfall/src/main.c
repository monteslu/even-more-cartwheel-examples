/* Lanternfall: a 2D exploration platformer on cartwheel (DESIGN.md).
 *
 *   lanternfall        the game: one player, a second can drop in on a pad at any time
 *   lanternfall_auto   the bot plays it through the input struct the pad fills, along the checker's route
 *   lanternfall_bench  the perf gate's scene: a warden fight in a lamp-lit arena with both players (carts read no
 *                   environment, so the scene is chosen at build time)
 * Environment (development, native): LANTERNFALL_ROOM=n starts in room n; LANTERNFALL_ABILITIES=hex grants abilities;
 * LANTERNFALL_BENCH=1 prints frame timings every 120 frames; LANTERNFALL_NO_HUD=1 hides the HUD (key art);
 * LANTERNFALL_MAP_AT=n opens the map at play frame n. A cart host reads the environment only from frame 2 (the
 * engine's env request), so the auto cart answers `room <n>` instead of LANTERNFALL_ROOM, and the key art's camera
 * (LANTERNFALL_ART_ZOOM, LANTERNFALL_ART_UP, view.c) is read every frame. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio.h"
#include "bot.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/gpu.h"
#include "cartwheel/input.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/profile.h"
#include "cartwheel/project.h"
#include "cartwheel/render2d.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "hud.h"
#include "art.h"
#include "view.h"
#include "../../common/pad_prompts.h"

static world W;
static sim S;
static hud_state H;
static bot B;
static void *route_bytes;
static size_t route_len;

static struct {
  bool loaded, in_match, snap;
  int players, last_region;
  cw_action left, right, up, down, jump, attack, dash, shoot, grapple, map;
  int32_t tick, room, region, abilities, pickups, bosses, hp, deaths, step, px, py, relics, won, screen;
  int32_t assist; /* blows per leaf lost: the Settings row (in play, the sim's) */
  uint32_t hash;
  bool up_was[MAXP];
  double t_frame, t_last, t_gpu;
  int t_n;
} G;

static double wall(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* ── the grounding gate's views (tests/lanternfall-grounding.mjs): the camera held at a place in a room, the game
 * still, the players out of the frame; the backdrop's geometry and its painted trees' feet reported ── */
static bool frozen, hud_off;
static bool hold_view(int room, float x, float y) {
  if (room < 0 || room >= W.nrooms) return false;
  sim_teleport(&S, x, y);
  G.snap = true;
  view_lock_camera(true, x, y);
  view_hide_players(true);
  frozen = true;
  return true;
}
static void cmd_view(int argc, const char **argv, cw_reply *r) {
  if (argc < 4) { cw_reply_error(r, "lf_view <room> <x> <y>"); return; }
  if (!hold_view(atoi(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]))) { cw_reply_error(r, "no room %s (lf_rooms lists them)", argv[1]); return; }
  cw_reply_printf(r, "{\"room\":%d}", S.room);
}
static void cmd_freeze(int argc, const char **argv, cw_reply *r) { frozen = argc < 2 || atoi(argv[1]) != 0; cw_reply_printf(r, "{\"frozen\":%d}", frozen); }
static void cmd_sky_only(int argc, const char **argv, cw_reply *r) { bool on = argc < 2 || atoi(argv[1]) != 0; view_sky_only(on); cw_reply_printf(r, "{\"sky_only\":%d}", on); }
static void cmd_par_only(int argc, const char **argv, cw_reply *r) { int k = argc < 2 ? -2 : atoi(argv[1]); view_par_only(k); cw_reply_printf(r, "{\"par_only\":%d}", k); }
static void cmd_hud(int argc, const char **argv, cw_reply *r) { hud_off = argc >= 2 && atoi(argv[1]) == 0; cw_reply_printf(r, "{\"hud\":%d}", !hud_off); }
static void cmd_lift(int argc, const char **argv, cw_reply *r) { art_par_lift(argc < 2 ? 0 : atoi(argv[1])); cw_reply_printf(r, "{\"lift\":%d}", argc < 2 ? 0 : atoi(argv[1])); }
static void cmd_par(int argc, const char **argv, cw_reply *r) { (void)argc, (void)argv; view_par_report(&S, r); }
static void cmd_rooms(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"cell\":[%d,%d],\"rooms\":[", CELL_W, CELL_H);
  for (int i = 0; i < W.nrooms; i++) {
    const room *m = &W.rooms[i];
    cw_reply_printf(r, "%s{\"i\":%d,\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"region\":%d,\"kind\":%d}", i ? "," : "", i, m->x, m->y, m->w, m->h, m->region, m->kind);
  }
  cw_reply_printf(r, "]}");
}

/* ── the match ── */

/* every player to the floor of room n (development: LANTERNFALL_ROOM natively, the `room` request on a cart host) */
static bool go_room(int n) {
  if (n < 0 || n >= W.nrooms) return false;
  const room *r = &W.rooms[n];
  int x = r->x * CELL_W + 6;
  for (int y = r->y * CELL_H + 3; y < (r->y + r->h) * CELL_H; y++)
    if (t_solid(W.t[y][x]) && !t_solid(W.t[y - 1][x]) && !t_solid(W.t[y - 2][x])) { sim_teleport(&S, (float)x + 0.5f, (float)y); return true; }
  return false;
}

/* Settings, the game's own row: how many blows cost a leaf of health. Every one by default; an assist for a player
 * who wants the city without the fights' full weight (the bot plays with every third). Saved with the shell's settings
 * and applied at once, in play too. */
static const char *const ASSIST_CHOICES[3] = { "Every blow", "Every second blow", "Every third blow" };
static int assist_choice;
static cw_shell_setting settings_rows[1] = { { .label = "Leaves lost", .key = "assist", .value = &assist_choice, .choices = ASSIST_CHOICES, .count = 3 } };
static int assist_hits(void) { return CW_CLAMP(assist_choice, 0, 2) + 1; }
static void settings_changed(int index, int value, void *u) {
  (void)index, (void)value, (void)u;
#ifndef LANTERNFALL_AUTOPILOT
  S.assist = assist_hits();
#endif
}

static void new_game(int players) {
  sim_init(&S, &W, players);
#ifdef LANTERNFALL_AUTOPILOT
  S.assist = 3; /* the bot plays with the assist: every third hit costs a leaf */
#endif
  memset(&H, 0, sizeof H);
  H.banner_region = -1;
  G.last_region = -1;
#ifdef LANTERNFALL_BENCH
  S.god = true;
  S.abilities = AB_ALL;
  for (int i = 0; i < W.nrooms; i++)
    if (W.rooms[i].kind == RK_BOSS && W.rooms[i].boss == LANTERNFALL_BENCH) {
      const room *r = &W.rooms[i];
      sim_teleport(&S, (float)(r->x * CELL_W + 20), (float)(r->y * CELL_H + CELL_H - 2));
    }
#else
  if (getenv("LANTERNFALL_ABILITIES")) S.abilities = (uint32_t)strtoul(getenv("LANTERNFALL_ABILITIES"), NULL, 16);
  if (getenv("LANTERNFALL_ROOM")) go_room(atoi(getenv("LANTERNFALL_ROOM")));
  if (getenv("LANTERNFALL_VIEW")) { /* room,x,y (the grounding gate, natively): the camera held there, the game still, nobody in the frame */
    int n = -1;
    float x = 0, y = 0;
    if (sscanf(getenv("LANTERNFALL_VIEW"), "%d,%f,%f", &n, &x, &y) == 3) hold_view(n, x, y);
  }
  if (getenv("LANTERNFALL_SKY_ONLY")) view_sky_only(true);
  if (getenv("LANTERNFALL_PAR_ONLY")) view_par_only(atoi(getenv("LANTERNFALL_PAR_ONLY")));
#ifndef LANTERNFALL_AUTOPILOT
  /* the save: abilities, finds, opened ways, shrines, from the last rest */
  save_state *sv = cw_shell_game_save();
  if (sv->world_hash == W.hash) sim_restore(&S, sv);
  else H.intro_t = 9;
  S.assist = assist_hits();
#endif
#endif
  G.snap = true;
}

#ifdef LANTERNFALL_AUTOPILOT
static void cmd_room(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "usage: room <n>"); return; }
  int n = atoi(argv[1]);
  if (!go_room(n)) { cw_reply_error(r, "no floor found in room %d (of %d)", n, W.nrooms); return; }
  G.snap = true; /* the camera there at once */
  cw_reply_printf(r, "{\"room\":%d}", n);
}
#endif

static void start(int players, void *u) {
  (void)u;
  G.players = players;
  G.in_match = true;
  new_game(players);
#ifdef LANTERNFALL_AUTOPILOT
  if (route_bytes && !bot_load(&B, route_bytes, route_len, W.hash)) cw_warn("lanternfall: the route is for another world");
#endif
}

static void players_changed(int players, void *u) {
  (void)u;
  G.players = players;
  if (players > S.players) {
    S.players = players;
    player *p = &S.p[1];
    int16_t hm = S.p[0].hp_max, em = S.p[0].en_max;
    player_spawn(p, S.p[0].x - 1, S.p[0].y);
    p->hp_max = hm, p->hp = hm, p->en_max = em, p->en = em, p->active = 1, p->invuln = 60;
  }
}

static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  sfx(s == CW_SHELL_SND_MOVE ? SFX_MOVE : s == CW_SHELL_SND_BACK ? SFX_BACK : SFX_SELECT, 0.8f);
}
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *u) {
  (void)from, (void)u;
  if (to == CW_SHELL_TITLE) music_play(MOOD_GATE);
}
static void draw_background(cw_shell_screen sc, cw_vec2 canvas, void *u) {
  (void)sc, (void)canvas, (void)u;
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.left = cw_action_find("move_left"), G.right = cw_action_find("move_right"), G.up = cw_action_find("move_up"), G.down = cw_action_find("move_down");
  G.jump = cw_action_find("jump"), G.attack = cw_action_find("attack"), G.dash = cw_action_find("dash"), G.shoot = cw_action_find("shoot");
  G.grapple = cw_action_find("grapple"), G.map = cw_action_find("map");
  cw_shell_init(&(cw_shell_desc){ .title = "LANTERNFALL", .subtitle = "light the old city again", .max_players = MAXP, .shared_screen = true,
                                  .game_save_size = sizeof(save_state), .game_save_version = 2, .start = start, .players_changed = players_changed,
                                  .sound = shell_sound, .screen_changed = shell_screen, .draw_background = draw_background,
                                  .settings_items = settings_rows, .settings_item_count = 1, .settings_changed = settings_changed, .prompts_setting = true });
  cw_font font = cw_ui_font_sans();
  cw_prompt_set_font(font);
  hud_init(font);
  cw_quality_full_resolution(true);
  cw_debug_i32("game.tick", &G.tick);
  cw_debug_i32("game.room", &G.room);
  cw_debug_i32("game.region", &G.region);
  cw_debug_i32("game.abilities", &G.abilities);
  cw_debug_i32("game.pickups", &G.pickups);
  cw_debug_i32("game.bosses", &G.bosses);
  cw_debug_i32("game.relics", &G.relics);
  cw_debug_i32("game.won", &G.won);
  cw_debug_i32("player.hp", &G.hp);
  cw_debug_i32("player.x100", &G.px);
  cw_debug_i32("player.y100", &G.py);
  cw_debug_i32("game.deaths", &G.deaths);
  cw_debug_i32("game.assist", &G.assist);
  cw_debug_i32("bot.step", &G.step);
  cw_debug_u32("game.hash", &G.hash);
  cw_debug_i32("shell.screen_game", &G.screen);
  cw_debug_command("lf_view", "lf_view <room> <x> <y>: hold the camera at x,y (tiles) in that room, the game still and the players out of the frame", cmd_view);
  cw_debug_command("lf_freeze", "lf_freeze [1|0]: hold the game still", cmd_freeze);
  cw_debug_command("lf_sky_only", "lf_sky_only [1|0]: draw the sky layer alone (the backdrop and its parallax)", cmd_sky_only);
  cw_debug_command("lf_par_only", "lf_par_only [k]: draw one parallax depth alone (0 far, 1 middle, 2 near; -1 none, the hazy gradient alone; -2 or none: all)", cmd_par_only);
  cw_debug_command("lf_hud", "lf_hud [1|0]: the HUD on or off", cmd_hud);
  cw_debug_command("lf_lift", "lf_lift <rows>: paint the backdrop trees again with one trunk stopped that many rows above its ground (the grounding gate's control; 0 restores)", cmd_lift);
  cw_debug_command("lf_par", "lf_par: the backdrop's depths on the canvas and every painted tree's, spire's, pier's and stack's foot", cmd_par);
  cw_debug_command("lf_rooms", "lf_rooms: every room: its cells, region and kind", cmd_rooms);
#ifdef LANTERNFALL_AUTOPILOT
#ifndef LANTERNFALL_AUTO_PLAYERS
#define LANTERNFALL_AUTO_PLAYERS 1
#endif
  cw_debug_command("room", "room <n>: every player to the floor of room n (key art on a cart host, where LANTERNFALL_ROOM is read too late)", cmd_room);
#endif
}

/* The loading, a part a frame under the loading screen (cw_app_desc.warmup): the world, the moves and the sounds, then
 * the painting (view_init_step), then the simulation. All of it in init held the first frame for twenty seconds on a
 * slow machine with the bar at 0%, a picture no different from a game locked up. */
static bool warmup(void *u) {
  (void)u;
  static int step;
  const int sound = audio_init_steps(), paint = view_init_steps(), total = 2 + sound + paint;
  if (step == 0) {
    CW_PROFILE_SCOPE("lf.world");
    if (!world_load(&W, "world.bin")) cw_error("lanternfall: world.bin is missing or from another build");
    route_bytes = cw_asset_load("route.bin", &route_len);
    moves_init();
  } else if (step < 1 + sound) {
    CW_PROFILE_SCOPE("lf.audio");
    audio_init_step(step - 1);
  } else if (step < 1 + sound + paint) view_init_step(step - 1 - sound);
  else {
    CW_PROFILE_SCOPE("lf.sim");
    G.loaded = true;
    sim_init(&S, &W, 1);
#ifdef LANTERNFALL_AUTOPILOT
    cw_shell_start(LANTERNFALL_AUTO_PLAYERS);
#endif
    cw_loading_set(total, total, CW_LOAD_ASSETS);
    return true;
  }
  step++;
  cw_loading_set(step, total, step < 1 + sound ? CW_LOAD_ASSETS : CW_LOAD_TEXTURES);
  return false;
}

/* ── input ── */

static void read_input(pinput in[MAXP]) {
  memset(in, 0, sizeof(pinput) * MAXP);
#ifdef LANTERNFALL_AUTOPILOT
  if (cw_test_env("LANTERNFALL_IDLE")) return; /* (stills: nobody at the controls; cw_test_env: a cart host delivers it at frame 2) */
  bot_input(&B, &S, 0, &in[0]);
  for (int i = 1; i < S.players; i++) bot_follow(&S, i, &in[i]);
#else
  for (int i = 0; i < S.players; i++) {
    if (!cw_shell_seat_taken(i)) continue;
    cw_vec2 m = cw_input_vector(i, G.left, G.right, G.up, G.down, CW_DEADZONE_RADIAL, 0.35f);
    in[i].mx = (int8_t)(m.x > 0.4f ? 1 : m.x < -0.4f ? -1 : 0);
    in[i].my = (int8_t)(m.y > 0.5f ? 1 : m.y < -0.5f ? -1 : 0);
    in[i].jump = cw_action_just_pressed(i, G.jump);
    in[i].jump_held = cw_action_pressed(i, G.jump);
    in[i].attack = cw_action_just_pressed(i, G.attack);
    in[i].shoot = cw_action_just_pressed(i, G.shoot);
    in[i].dash = cw_action_just_pressed(i, G.dash);
    in[i].dash_held = cw_action_pressed(i, G.dash);
    in[i].grapple = cw_action_just_pressed(i, G.grapple);
    bool up = in[i].my < 0;
    in[i].interact = up && !G.up_was[i] && S.p[i].on_ground;
    G.up_was[i] = up;
  }
#endif
}

/* pad rumble: every blow is felt in the hands (the camera never shakes) */
static void rumble(int seat, float low, float high, int ms) {
  if (seat >= 0 && seat < S.players && cw_shell_seat_taken(seat)) cw_input_rumble(seat, low, high, ms);
}
static void rumble_all(float low, float high, int ms) {
  for (int i = 0; i < S.players; i++) rumble(i, low, high, ms);
}

/* sounds, banners, cards and rumble from the tick's events */
static void react(void) {
  for (int i = 0; i < S.players; i++) {
    uint32_t e = S.p[i].ev;
    if (e & PE_JUMP) sfx(SFX_JUMP, 0.5f);
    if (e & (PE_DJUMP | PE_WALLJ)) sfx(SFX_DJUMP, 0.5f);
    if ((e & PE_LAND) && S.p[i].land_v > 14) sfx(SFX_LAND, fminf(0.6f, S.p[i].land_v / 40));
    if (e & PE_DASH) sfx(SFX_DASH, 0.5f);
    if (e & PE_POUND_LAND) sfx(SFX_POUND, 0.8f), rumble(i, 0.9f, 0.5f, 160);
    if ((e & PE_LAND) && S.p[i].land_v > 20) rumble(i, 0.35f, 0.1f, 70);
    if (e & PE_SPRINT) sfx_pitch(SFX_DASH, 0.5f, 1.3f), rumble(i, 0.1f, 0.4f, 90);
    if (e & PE_DASH) rumble(i, 0.0f, 0.3f, 60);
    if (e & PE_SPLASH) sfx(SFX_SPLASH, 0.5f);
    if (e & PE_STROKE) sfx(SFX_STROKE, 0.4f);
    if (e & PE_GRAPPLE) sfx(SFX_GRAPPLE, 0.5f);
    if (e & PE_CLING) sfx(SFX_CLING, 0.4f);
  }
  for (int i = 0; i < S.nev; i++) {
    const event *e = &S.ev[i];
    switch (e->kind) {
    case EV_STRIKE: sfx_pitch(SFX_STRIKE, 0.45f, 0.9f + 0.1f * (float)(S.tick % 3)); break;
    case EV_HIT: sfx_pitch(SFX_HIT, 0.55f, e->a == 2 ? 1.6f : 1.0f), rumble(e->b, 0.25f, 0.45f, 60); break;
    case EV_KILL: sfx(SFX_KILL, 0.6f), rumble(e->b, 0.55f, 0.6f, 110); break;
    case EV_PARRY: sfx_pitch(SFX_HIT, 0.5f, 1.8f), rumble(e->a, 0.1f, 0.6f, 50); break;
    case EV_BOUNCE: sfx_pitch(SFX_DJUMP, 0.45f, 1.25f), rumble(e->a, 0.15f, 0.3f, 50); break;
    case EV_ECHO: sfx_pitch(SFX_SAVE, 0.6f, e->a ? 1.2f : 0.7f); if (e->a) rumble_all(0.3f, 0.3f, 200); break;
    case EV_KEEPSAKE: H.card_kind = CARD_KEEPSAKE, H.card_arg = e->a, H.card_dye = e->b, H.card_t = 6; break;
    case EV_CHARM:
      if (e->b == 0) H.card_kind = CARD_CHARM, H.card_arg = e->a, H.card_t = 6;
      else sfx(SFX_SAVE, 0.7f), rumble_all(0.6f, 0.2f, 300); /* (the second wind) */
      break;
    case EV_TRIAL: H.trial_msg = 0, H.trial_t = 2.5f, sfx(SFX_DOOR, 0.8f), rumble_all(0.6f, 0.1f, 250), music_play(MOOD_BOSS); break;
    case EV_TRIAL_WAVE: if (e->a > 0) H.trial_msg = 1, H.trial_t = 1.8f; sfx(SFX_ENEMY_TELL, 0.6f); break;
    case EV_TRIAL_DONE: H.trial_msg = 2, H.trial_t = 2.5f, sfx(SFX_SECRET, 0.8f), rumble_all(0.4f, 0.3f, 200); break;
    case EV_BOSS_PHASE: sfx(SFX_BOSS_DOWN, 0.7f), rumble_all(1.0f, 0.6f, 450); break;
    case EV_BOLT: sfx(SFX_BOLT, 0.45f); break;
    case EV_HURT: sfx(SFX_HURT, 0.6f), rumble(e->a, 0.9f, 0.7f, 180); break;
    case EV_DIE: sfx(SFX_DIE, 0.7f); G.snap = true; break;
    case EV_PICKUP: sfx(SFX_PICKUP, 0.7f), H.card_kind = e->a, H.card_arg = e->b, H.card_t = 5; break;
    case EV_SAVE:
      sfx(SFX_SAVE, 0.6f);
#ifndef LANTERNFALL_AUTOPILOT
      {
        save_state *sv = cw_shell_game_save();
        sim_save(&S, sv);
        cw_shell_save_commit();
        hud_menu_build(&S, &H);
        H.menu_open = H.menu_n > 1;
      }
#endif
      break;
    case EV_BREAK: sfx(SFX_BREAK, 0.6f); break;
    case EV_SECRET: sfx(SFX_SECRET, 0.6f); break;
    case EV_BOSS_START: H.boss_idx = e->a, H.boss_t = 3; music_play(MOOD_BOSS); break;
    case EV_BOSS_TELL: sfx(SFX_TELL, 0.5f); break;
    case EV_BOSS_ACT: sfx(SFX_BOSS_ACT, 0.5f); break;
    case EV_BOSS_HIT: sfx(SFX_HIT, 0.5f), rumble_all(0.35f, 0.5f, 70); break;
    case EV_BOSS_DOWN: sfx(SFX_BOSS_DOWN, 0.8f), rumble_all(1.0f, 1.0f, 700); break;
    case EV_ENEMY_TELL: sfx(SFX_ENEMY_TELL, 0.3f); break;
    case EV_SHOT: sfx(SFX_SHOT, 0.3f); break;
    case EV_SEAL: sfx(SFX_DOOR, 0.8f); break;
    default: break;
    }
  }
  int region = S.room >= 0 ? W.rooms[S.room].region : 0;
  if (region != G.last_region) {
    H.banner_region = region, H.banner_t = 3.5f;
    G.last_region = region;
  }
  if (!S.b.active && S.trial_room < 0) music_play(region_mood(region));
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  G.screen = (int32_t)cw_shell_screen_now();
  if (!cw_shell_update()) return;
  if (!G.in_match) return;
  cw_shell_join_press();
  if (H.banner_t > 0 && H.intro_t <= 0) H.banner_t -= (float)DT; /* (the region's name waits for the opening lines to close: never text over text) */
  if (H.card_t > 0) H.card_t -= (float)DT;
  if (H.intro_t > 0) H.intro_t -= (float)DT;
  if (H.trial_t > 0) H.trial_t -= (float)DT;
  if (S.won) H.won_t += (float)DT;
  { /* LANTERNFALL_MAP_AT=n (development, stills of the map): the map opens at play frame n */
    static int map_at = -1, frames;
    if (map_at < 0) map_at = getenv("LANTERNFALL_MAP_AT") ? atoi(getenv("LANTERNFALL_MAP_AT")) : 0;
    if (map_at && ++frames == map_at) H.map_open = true;
  }
#ifndef LANTERNFALL_AUTOPILOT
  /* the map and the shrine's menu hold the game still */
  if (cw_action_just_pressed(0, G.map) && !H.menu_open) { H.map_open = !H.map_open; sfx(SFX_MAP, 0.5f); return; }
  if (H.map_open) {
    if (cw_action_just_pressed(0, G.attack)) H.map_open = false, sfx(SFX_BACK, 0.5f);
    return;
  }
  if (H.menu_open) {
    cw_vec2 m = cw_input_vector(0, G.left, G.right, G.up, G.down, CW_DEADZONE_RADIAL, 0.5f);
    static int held;
    int dir = m.y > 0.5f ? 1 : m.y < -0.5f ? -1 : 0;
    if (dir && !held) H.menu_sel = (H.menu_sel + dir + H.menu_n) % H.menu_n, sfx(SFX_MOVE, 0.5f);
    held = dir;
    if (cw_action_just_pressed(0, G.attack)) H.menu_open = false, sfx(SFX_BACK, 0.5f);
    if (cw_action_just_pressed(0, G.jump)) {
      int e = H.menu_ents[H.menu_sel];
      H.menu_open = false;
      if (e != S.save_ent) {
        S.save_ent = e;
        sim_teleport(&S, W.ents[e].x, W.ents[e].y);
        G.snap = true;
        sfx(SFX_SAVE, 0.6f);
      }
    }
    return;
  }
#endif
  if (frozen) return;
  pinput in[MAXP];
  read_input(in);
  sim_step(&S, in);
  react();
  view_events(&S);
  G.tick = (int32_t)S.tick, G.room = S.room, G.region = S.room >= 0 ? W.rooms[S.room].region : -1, G.abilities = (int32_t)S.abilities;
  G.pickups = 0;
  for (int k = 0; k < PK_KINDS; k++) G.pickups += sim_pickups_got(&S, k);
  G.bosses = __builtin_popcount(S.bosses_down), G.hp = S.p[0].hp, G.deaths = S.deaths, G.relics = S.relics, G.won = S.won;
  G.px = (int32_t)lroundf(S.p[0].x * 100), G.py = (int32_t)lroundf(S.p[0].y * 100), G.step = B.i, G.hash = S.hash;
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  /* the game binds no keys (every host maps the keyboard to pad 0): a raw key outside a host's keymap, or the mouse in
   * play, draws the pad's glyphs (common/pad_prompts.h) */
  pad_prompts_seats(MAXP, pad_prompts_playing());
  /* Auto (the graphics default) times play alone: the title and the menus are not what a rung has to carry */
  cw_quality_auto_measure(G.loaded && G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY);
  if (!G.loaded) return;
  cw_shell_screen sc = cw_shell_screen_now();
  G.assist = G.in_match ? S.assist : assist_hits(); /* (here: the menus hold the tree, and its ticks, still) */
  static float t;
  t += 1.0f / 60.0f;
  static bool bench_env, bench_read;
  if (!bench_read) bench_env = getenv("LANTERNFALL_BENCH") != NULL, bench_read = true;
  double tb0 = 0;
  if (bench_env) cw_gpu_finish(), tb0 = wall(); /* (the bench: this frame alone, to GPU completion) */
  view_camera(&S, 1.0f / 60.0f, G.snap);
  G.snap = false;
  if (sc == CW_SHELL_PLAY || sc == CW_SHELL_PAUSE || !G.in_match) view_tick(&S, sc == CW_SHELL_PLAY ? 1.0f / 60.0f : 0);
  view_draw(&S, t);
  static cw_r2d_stats world_stats; /* (the bench: the world pass alone, before the HUD pass) */
  world_stats = *cw_r2d_get_stats();
  bool show_hud = G.in_match && (sc == CW_SHELL_PLAY || sc == CW_SHELL_PAUSE);
#ifdef LANTERNFALL_AUTOPILOT
  if (cw_test_env("LANTERNFALL_NO_HUD")) show_hud = false;
#endif
  if (hud_off) show_hud = false;
  if (show_hud) hud_draw(&S, &H, t);
  if (bench_env) cw_gpu_finish(), G.t_gpu += (wall() - tb0) * 1000;
  double now = wall();
  if (G.t_last > 0) G.t_frame += (now - G.t_last) * 1000;
  G.t_last = now;
  G.t_n++;
  if (getenv("LANTERNFALL_BENCH") && sc == CW_SHELL_PLAY && G.t_n >= 120) {
    view_stats vs = view_get_stats();
    cw_pipeline *pl = cw_pipeline_of(cw_scene_app_tree());
    fprintf(stderr, "bench submit_ms=%.3f end_ms=%.3f frame_ms=%.2f draw_ms=%.3f gpu_ms=%.3f sprites=%d lights=%d particles=%d enemies=%d room=%d boss=%d\n", (double)vs.submit_ms, (double)vs.end_ms, G.t_frame / G.t_n, G.t_gpu / G.t_n,
            pl ? cw_pipeline_gpu_ms(pl) : -1.0, vs.sprites, vs.lights, vs.particles, vs.enemies, S.room, S.b.active);
    const cw_pass_stat *pst;
    int np = pl ? cw_pipeline_pass_stats(pl, &pst) : 0;
    fprintf(stderr, "bench_passes gpu_total=%.3f", pl ? cw_pipeline_gpu_ms(pl) : -1.0);
    for (int k = 0; k < np; k++)
      if (pst[k].ran) fprintf(stderr, " %s=%.3f/%.3f", pst[k].name, pst[k].gpu_ms_avg, pst[k].cpu_ms_avg);
    fprintf(stderr, "\n");
    const cw_r2d_stats *rs = &world_stats; /* (the stream: what the world pass asked of the renderer) */
    fprintf(stderr, "bench_r2d draws=%u batches=%u vertices=%u commands=%u gpu_calls=%u lights=%u\n", rs->draw_calls, rs->batches, rs->vertices, rs->commands,
            rs->gpu_calls, rs->lights);
    if (getenv("LANTERNFALL_BENCH_DUMP")) cw_debug_dump_json(getenv("LANTERNFALL_BENCH_DUMP")); /* (with CW_R2D_TIMERS=1: each part's GPU time) */
    G.t_frame = 0, G.t_n = 0, G.t_gpu = 0;
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Lanternfall", .width = 1280, .height = 720, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update, .render = render };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
