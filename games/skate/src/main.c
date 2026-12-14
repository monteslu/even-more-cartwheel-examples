/* skate (working title): a skateboarding game for one to four players in split screen, on cartwheel and three.c
 * (DESIGN.md).
 *
 *   shell     title, join (one to four players), pause, settings
 *   setup     the mode (free skate, score attack, score battle), the park, each player's skater
 *   the run   sim.c on the fixed tick from the players' input (or the bots'), view.c and pose.c draw it between ticks,
 *             hud.c on top, one view per player
 *   results   the scores, the goals, the park's high score; again, or back to the setup
 *
 * skate_auto: bots skate a score battle on each park in turn (for hosts that send no input, and the gates).
 * skate_bench: four bots in a four-way split on the mega ramp park (the perf gate's scene).
 * Environment (native development only): SKATE_PARK=n, SKATE_MODE=n, SKATE_PLAYERS=n for the auto builds, SKATE_BENCH=1
 * prints timings every 120 frames, SKATE_QUALITY=0..4 a graphics preset, SKATE_NO_HUD=1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/profile.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "view.h"
#include "../../common/coplanar.h"
#include "../../common/pad_prompts.h"

#ifdef SKATE_AUTOPILOT
#define AUTO 1
#else
#define AUTO 0
#endif
#ifndef SKATE_BENCH
#define SKATE_BENCH 0
#endif

enum { PH_SETUP, PH_RUN, PH_RESULTS };

typedef struct save_data {
  int32_t best[PARK_COUNT], best_combo[PARK_COUNT];
  uint8_t skin[MAXP], mode, park, goofy, pad; /* goofy: a bit a seat (the right foot forward) */
} save_data;

static struct {
  sim S;
  skater prev[MAXP];
  bool built, in_match;
  int phase, players, results_t, best_shown, view_park_id, rag_park_id, back_hold;
  bool new_best;
  ui_state ui;
  bot bots[MAXP];
  cw_action steer[4], ollie, flip, grab, grind, manual, reset;
  cw_action ui_up, ui_down, ui_left, ui_right, ui_accept, ui_back;
  float t;
  int last_tick_seen;
  /* debug fields */
  int32_t d_phase, d_park, d_mode, d_tick, d_players, d_state[MAXP], d_score[MAXP], d_tricks[MAXP], d_bails[MAXP], d_grinds[MAXP], d_manuals[MAXP], d_tokens[MAXP],
    d_best_combo[MAXP], d_lines[MAXP], d_rides[MAXP], d_hikes[MAXP], d_goals[MAXP], d_rag, d_clock;
  float d_pos[MAXP * 3], d_speed[MAXP], d_air[MAXP];
  uint32_t d_hash;
  double t_frame, t_last, t_sim, t_view;
  int t_n;
} G;

static cw_font font;

static double wall(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* ── the world ──────────────────────────────────────────────────────────── */

static bool build_world_step(void) {
  if (G.built) return true;
  cw_node root = cw_tree_root(cw_scene_app_tree());
  int done, total;
  if (!view_init_step(root, &done, &total)) {
    cw_loading_set(done, total + 1, CW_LOAD_MESHES);
    return false;
  }
  G.built = true;
  G.view_park_id = G.rag_park_id = -1;
  return true;
}
static void build_world(void) {
  while (!build_world_step()) {}
}

/* The park's view takes seconds to build in the bigger parks (its coplanar pass): it builds a step at a time
 * (view_park_step) under the engine's loading screen, so the window never stands still: in the warm-up's steps for the
 * park behind the title, in a loading phase (cw_loading_begin) for a park put in play. The sim is on the new park at
 * once; render() leaves the view alone until it is built. */
static bool g_park_pending; /* the view of the park the sim is on is still to build */
static bool g_warmed;       /* the warm-up is over: a park now loads in a loading phase of its own */
static bool park_view_step(void) {
  if (!g_park_pending) return true;
  if (!view_park_step(&G.S.k)) return false;
  g_park_pending = false;
  return true;
}
static bool park_load_step(void *u) {
  (void)u;
  bool fin = park_view_step();
  cw_loading_set(fin ? 2 : 1, 2, CW_LOAD_MESHES);
  return fin;
}

/* the sim on park p (the run's, or the setup's preview) and the view of it */
static void park_go(int p, int mode, int players) {
  for (int i = 0; i < MAXP; i++) G.S.skin[i] = (int)G.ui.skin[i];
  sim_init(&G.S, p, mode, players);
#if AUTO
  /* Short timed runs for the split-screen last-line check. */
  if (mode != MODE_FREE && getenv("SKATE_CLOCK")) {
    int ticks = atoi(getenv("SKATE_CLOCK"));
    if (ticks > 0 && ticks < RUN_TICKS) G.S.clock = ticks;
  }
#endif
  memcpy(G.prev, G.S.s, sizeof G.prev);
  if (G.view_park_id != p) {
    G.view_park_id = p;
    if (getenv("SKATE_BAKE")) view_park(&G.S.k); /* (native development: the bake, in render, builds each park at once) */
    else {
      if (!g_park_pending && g_warmed) cw_loading_begin(park_load_step, NULL);
      g_park_pending = true;
    }
  }
  if (G.rag_park_id != p) rag_park(&G.S.k), G.rag_park_id = p;
}

static void begin_run(void) {
  park_go(G.ui.park, G.ui.mode, G.players);
  view_rigs(G.ui.skin, G.players);
  for (int i = 0; i < MAXP; i++) bot_init(&G.bots[i], 1000u + (uint32_t)i * 77u + (uint32_t)G.ui.park * 13u, AUTO ? 2 : 1);
  if (getenv("SKATE_LINE")) for (int i = 0; i < MAXP; i++) G.bots[i].want_line = atoi(getenv("SKATE_LINE")); /* development: one line again and again */
  G.phase = PH_RUN;
  G.results_t = 0;
  save_data *sd = cw_shell_game_save();
  sd->mode = (uint8_t)G.ui.mode, sd->park = (uint8_t)G.ui.park;
  for (int i = 0; i < MAXP; i++) sd->skin[i] = (uint8_t)G.ui.skin[i];
  sd->goofy = 0;
  for (int i = 0; i < MAXP; i++) sd->goofy |= (uint8_t)(G.ui.goofy[i] << i);
  cw_shell_save_commit();
}

static int env_int(const char *name, int def) {
  const char *e = getenv(name);
  return e && *e ? atoi(e) : def;
}

static void start(int players, void *u) {
  (void)u;
  build_world();
  G.players = players;
  G.in_match = true;
  save_data *sd = cw_shell_game_save();
  G.ui.mode = sd->mode % MODE_COUNT, G.ui.park = sd->park % PARK_COUNT;
  for (int i = 0; i < MAXP; i++) G.ui.skin[i] = sd->skin[i] % NSKINS, G.ui.goofy[i] = (sd->goofy >> i) & 1;
  if (!sd->skin[1] && !sd->skin[2] && !sd->skin[3]) for (int i = 0; i < MAXP; i++) G.ui.skin[i] = i % NSKINS;
#if AUTO
  G.ui.mode = env_int("SKATE_MODE", SKATE_BENCH ? MODE_FREE : players > 1 ? MODE_BATTLE : MODE_ATTACK);
  G.ui.park = env_int("SKATE_PARK", SKATE_BENCH ? PARK_MEGA : PARK_SUNNY) % PARK_COUNT;
  /* the bots: the second and fourth ride goofy (SKATE_GOOFY=<bits> sets the seats) */
  for (int i = 0; i < MAXP; i++) G.ui.skin[i] = i % NSKINS, G.ui.goofy[i] = (env_int("SKATE_GOOFY", 0xA) >> i) & 1;
  G.ui.skin[0] = (unsigned)env_int("SKATE_SKIN", 0) % NSKINS;
  begin_run();
#else
  G.phase = PH_SETUP;
  G.ui.row = 0;
  park_go(G.ui.park, MODE_FREE, players);
  view_rigs(G.ui.skin, players);
#endif
}

static void players_changed(int players, void *u) {
  (void)u;
  if (players > G.players && G.phase == PH_RUN) {
    for (int i = G.players; i < players && i < MAXP; i++) {
      G.ui.skin[i] = i % NSKINS;
      G.S.s[i].rng = 0x51ed2701u + (uint32_t)i * 0x9e3779b9u;
      sk_spawn(&G.S.s[i], &G.S.k, i);
    }
    G.S.players = players;
  }
  G.players = players;
  view_rigs(G.ui.skin, players);
}

static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  audio_menu(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1);
}
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *u) {
  (void)from, (void)u;
  audio_music(to == CW_SHELL_TITLE || to == CW_SHELL_PLAY || to == CW_SHELL_JOIN);
}
static void quit_to_title(void *u) {
  (void)u;
  G.in_match = false;
  G.phase = PH_SETUP;
}
static void draw_background(cw_shell_screen s, cw_vec2 canvas, void *u) { (void)s, (void)canvas, (void)u; } /* the park shows through */

/* the pause menu's own items in a run (cartwheel/shell.h pause_items): the run again from its start, or back to the
 * setup to pick another park, mode or skater (what holding back does, said on the menu). None on the setup screen. */
static const char *const PAUSE_RUN[2] = { "Restart run", "Change park" };
static bool g_pause_run;
static void pause_item(int index, void *u) {
  (void)u;
  if (!G.in_match || G.phase == PH_SETUP) return;
  if (index == 0) begin_run();
  else {
    G.phase = PH_SETUP;
    park_go(G.ui.park, MODE_FREE, G.players);
  }
}
static void pause_items_sync(void) {
  bool want = G.in_match && G.phase != PH_SETUP;
  if (want != g_pause_run) cw_shell_set_pause_items(want ? PAUSE_RUN : NULL), g_pause_run = want;
}

static bool warmup(void *u) {
  (void)u;
  if (!build_world_step()) return false;
  if (G.view_park_id < 0) park_go(PARK_SUNNY, MODE_FREE, 1); /* a park behind the title */
  if (!park_view_step()) return false;
  g_warmed = true;
  return true;
}

/* ── debug commands (the gates and romdev) ─────────────────────────────── */
static void cmd_run(int argc, const char **argv, cw_reply *r) {
  /* run <park> [mode] [players]: a run now */
  if (argc < 2) { cw_reply_error(r, "usage: run <park> [mode] [players]"); return; }
  int park_i = atoi(argv[1]) % PARK_COUNT, mode = argc > 2 ? atoi(argv[2]) % MODE_COUNT : G.ui.mode;
  int players = argc > 3 ? CW_CLAMP(atoi(argv[3]), 1, MAXP) : G.players > 0 ? G.players : 1;
  /* the shell's match has that many seats (its split views, its HUD rects): a run with more players than the menus
     joined drew one full view under a split HUD */
  if (!G.in_match || players != cw_shell_players()) cw_shell_start(players);
  G.ui.park = park_i, G.ui.mode = mode, G.players = players;
  begin_run();
  cw_reply_printf(r, "{\"park\":%d,\"mode\":%d,\"players\":%d}", G.ui.park, G.ui.mode, G.players);
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.steer[0] = cw_action_find("steer_left"), G.steer[1] = cw_action_find("steer_right"), G.steer[2] = cw_action_find("steer_up"), G.steer[3] = cw_action_find("steer_down");
  G.ollie = cw_action_find("ollie"), G.flip = cw_action_find("flip"), G.grab = cw_action_find("grab"), G.grind = cw_action_find("grind"), G.manual = cw_action_find("manual");
  G.reset = cw_action_find("reset");
  cw_shell_init(&(cw_shell_desc){ .title = "SKATE", .subtitle = "parks, lines and combos for one to four", .max_players = MAXP, .game_save_size = sizeof(save_data),
                                  .game_save_version = 1, .start = start, .players_changed = players_changed, .sound = shell_sound, .screen_changed = shell_screen,
                                  .quit = quit_to_title, .draw_background = draw_background, .pause_item = pause_item, .prompts_setting = true });
  G.ui_up = cw_action_find("ui_up"), G.ui_down = cw_action_find("ui_down"), G.ui_left = cw_action_find("ui_left"), G.ui_right = cw_action_find("ui_right");
  G.ui_accept = cw_action_find("ui_accept"), G.ui_back = cw_action_find("ui_back");
  font = cw_ui_font_sans();
  cw_prompt_set_font(font);
  hud_init(font);
  audio_init();
  cw_quality_full_resolution(true); /* no preset draws below the output size */
  if (getenv("SKATE_QUALITY")) cw_quality_set((cw_quality)CW_CLAMP(atoi(getenv("SKATE_QUALITY")), 0, CW_QUALITY_COUNT - 1), true);
  cop_init(); /* the coplanar debug command: faces that fight for the depth test (games/common/coplanar.h) */
  cw_debug_i32("game.phase", &G.d_phase);
  cw_debug_i32("game.park", &G.d_park);
  cw_debug_i32("game.mode", &G.d_mode);
  cw_debug_i32("game.tick", &G.d_tick);
  cw_debug_i32("game.players", &G.d_players);
  cw_debug_i32("game.clock", &G.d_clock);
  cw_debug_u32("game.hash", &G.d_hash);
  cw_debug_field("skater.state", G.d_state, CW_DBG_I32, MAXP);
  cw_debug_field("skater.score", G.d_score, CW_DBG_I32, MAXP);
  cw_debug_field("skater.tricks", G.d_tricks, CW_DBG_I32, MAXP);
  cw_debug_field("skater.bails", G.d_bails, CW_DBG_I32, MAXP);
  cw_debug_field("skater.grinds", G.d_grinds, CW_DBG_I32, MAXP);
  cw_debug_field("skater.manuals", G.d_manuals, CW_DBG_I32, MAXP);
  cw_debug_field("skater.tokens", G.d_tokens, CW_DBG_I32, MAXP);
  cw_debug_field("skater.best_combo", G.d_best_combo, CW_DBG_I32, MAXP);
  cw_debug_field("skater.goals", G.d_goals, CW_DBG_I32, MAXP);
  cw_debug_field("skater.pos", G.d_pos, CW_DBG_F32, MAXP * 3);
  cw_debug_field("skater.speed", G.d_speed, CW_DBG_F32, MAXP);
  cw_debug_field("skater.max_air", G.d_air, CW_DBG_F32, MAXP);
  cw_debug_field("bot.lines", G.d_lines, CW_DBG_I32, MAXP);
  cw_debug_field("bot.rides", G.d_rides, CW_DBG_I32, MAXP); /* line starts reached on the board */
  cw_debug_field("bot.hikes", G.d_hikes, CW_DBG_I32, MAXP); /* line starts reached by back (none on wheels) */
  cw_debug_i32("rag.live", &G.d_rag);
  cw_debug_f32("view.cam_turn_max", &g_view_metrics.cam_turn_max); /* degrees a frame, the most the view turned */
  cw_debug_f32("view.cam_dist", &g_view_metrics.cam_dist);
  cw_debug_f32("view.push_err_max", &g_view_metrics.push_err_max);
  cw_debug_i32("view.push_samples", &g_view_metrics.push_samples);
  cw_debug_f32("view.foot_err_max", &g_view_metrics.foot_err_max); /* metres, the feet off the deck at worst */
  cw_debug_i32("view.foot_err_state", &g_view_metrics.foot_err_state); /* what it was doing then: state * 10 + 1 pushing + 2 manual */
  cw_debug_f32("view.foot_place_max", &g_view_metrics.foot_place_max); /* metres, a sole outside where a skater's foot goes on the deck, at worst */
  cw_debug_i32("view.foot_place_state", &g_view_metrics.foot_place_state); /* then: state * 100 + foot (1 front, 2 back) * 10 + 1 pushing + 2 manual */
  cw_debug_field("view.hair_tip", g_view_metrics.hair_tip, CW_DBG_F32, MAXP); /* metres, each rider's hair tip off its animated hang (the spring) */
  cw_debug_f32("view.hair_tip_max", &g_view_metrics.hair_tip_max);
  cw_debug_u32("tex.hash", &tex_hash);
  cw_debug_command("run", "run <park> [mode] [players]: start a run now", cmd_run);
#if AUTO
  if (getenv("SKATE_CAM")) sscanf(getenv("SKATE_CAM"), "%f,%f", &g_cam_k, &g_cam_side); /* key art: SKATE_CAM=k,side */
  cw_shell_start(env_int("SKATE_PLAYERS", SKATE_BENCH ? 4 : 2));
#endif
}

/* ── input ──────────────────────────────────────────────────────────────── */

#if AUTO
/* development (the posing's frame strips, games/skate/tools/strip.mjs): the first skater's pad from a script keyed by the
   run's tick, so a paused and stepped run plays it the same: lines "<tick> <sx> <sy> <buttons>", buttons any of o (pop),
   f (flip), g (grab), i (grind), m (manual), r (next start), or - for none; each line holds from its tick on */
static bool pad_script(int tick, input *in) {
  static struct { int t; float sx, sy; char b[8]; } L[256];
  static int n = -1;
  if (n < 0) {
    n = 0;
    const char *path = getenv("SKATE_PAD");
    FILE *f = path ? fopen(path, "r") : NULL;
    if (f) {
      while (n < 256 && fscanf(f, "%d %f %f %7s", &L[n].t, &L[n].sx, &L[n].sy, L[n].b) == 4) n++;
      fclose(f);
    }
  }
  if (!n) return false;
  int k = -1;
  for (int j = 0; j < n && L[j].t <= tick; j++) k = j;
  if (k < 0) return true;
  in->sx = L[k].sx, in->sy = L[k].sy;
  in->ollie = strchr(L[k].b, 'o') != NULL, in->flip = strchr(L[k].b, 'f') != NULL, in->grab = strchr(L[k].b, 'g') != NULL;
  in->grind = strchr(L[k].b, 'i') != NULL, in->manual = strchr(L[k].b, 'm') != NULL;
  in->reset = strchr(L[k].b, 'r') != NULL;
  return true;
}
#endif

static void read_input(input in[MAXP]) {
  memset(in, 0, sizeof(input) * MAXP);
  for (int i = 0; i < G.S.players; i++) {
#if AUTO
    if (i == 0 && getenv("SKATE_IDLE")) continue; /* development: the first skater coasts (the camera check) */
    if (i == 0 && getenv("SKATE_PAD") && pad_script(G.S.tick, &in[0])) continue;
    bot_tick(&G.bots[i], &G.S, i, &in[i]);
    /* Replay a bot's approach with each grind input on the same bar. */
    if (!i && in[i].grind && getenv("SKATE_GRIND_DIR")) {
      int dir = atoi(getenv("SKATE_GRIND_DIR"));
      in[i].sx = dir == 3;
      in[i].sy = (dir == 1) - (dir == 2);
    }
    if (!i && G.S.s[i].st == SK_GRIND && getenv("SKATE_ROCK")) {
      int t = G.S.s[i].grind_t;
      in[i].grind = t == 12 || t == 32;
      in[i].sy = t < 32 ? 1 : -1;
    }
#else
    if (!cw_shell_seat_taken(i)) continue;
    cw_vec2 m = cw_input_vector(i, G.steer[0], G.steer[1], G.steer[2], G.steer[3], CW_DEADZONE_SCALED_RADIAL, 0.18f);
    in[i].sx = m.x, in[i].sy = -m.y;
    in[i].ollie = cw_action_pressed(i, G.ollie);
    in[i].flip = cw_action_pressed(i, G.flip);
    in[i].grab = cw_action_pressed(i, G.grab);
    in[i].grind = cw_action_pressed(i, G.grind);
    in[i].manual = cw_action_pressed(i, G.manual);
    in[i].reset = cw_action_pressed(i, G.reset);
#endif
  }
}

static void setup_update(void) {
  ui_state *ui = &G.ui;
  int p1 = 0;
  if (cw_action_just_pressed(p1, G.ui_up)) ui->row = (ui->row + ROWS - 1) % ROWS, audio_menu(0);
  if (cw_action_just_pressed(p1, G.ui_down)) ui->row = (ui->row + 1) % ROWS, audio_menu(0);
  int d = cw_action_just_pressed(p1, G.ui_right) - cw_action_just_pressed(p1, G.ui_left);
  if (d) {
    audio_menu(0);
    if (ui->row == 0) ui->mode = (ui->mode + MODE_COUNT + d) % MODE_COUNT;
    if (ui->row == 1) {
      ui->park = (ui->park + PARK_COUNT + d) % PARK_COUNT;
      park_go(ui->park, MODE_FREE, G.players);
    }
    if (ui->row == ROW_SKATER) ui->skin[0] = (ui->skin[0] + NSKINS + d) % NSKINS, view_rigs(ui->skin, G.players);
    if (ui->row == ROW_STANCE) ui->goofy[0] = !ui->goofy[0];
  }
  for (int i = 1; i < G.players; i++) {
    if (!cw_shell_seat_taken(i)) continue;
    int e = cw_action_just_pressed(i, G.steer[1]) - cw_action_just_pressed(i, G.steer[0]);
    if (e) ui->skin[i] = (ui->skin[i] + NSKINS + e) % NSKINS, view_rigs(ui->skin, G.players), audio_menu(0);
    if (cw_action_just_pressed(i, G.steer[2]) || cw_action_just_pressed(i, G.steer[3])) ui->goofy[i] = !ui->goofy[i], audio_menu(0);
  }
  save_data *sd = cw_shell_game_save();
  ui->best = sd->best[ui->park];
  if (cw_action_just_pressed(p1, G.ui_accept)) { audio_menu(1); begin_run(); }
}

static void run_update(void) {
#if !AUTO
  /* back held a second and a half: the run ends, back to the setup (a tap is a start point, sim.c) */
  if (cw_action_pressed(0, G.reset)) {
    if (++G.back_hold > TPS * 3 / 2) {
      G.back_hold = 0;
      audio_menu(2);
      G.phase = PH_SETUP;
      park_go(G.ui.park, MODE_FREE, G.players);
      return;
    }
  } else G.back_hold = 0;
#endif
  input in[MAXP];
  read_input(in);
  memcpy(G.prev, G.S.s, sizeof G.prev);
  double t0 = wall();
  sim_step(&G.S, in);
  if (AUTO && getenv("SKATE_BAIL_AT") && G.S.tick == atoi(getenv("SKATE_BAIL_AT"))) sk_force_bail(&G.S.s[0]), fprintf(stderr, "bench: forced bail at tick %d\n", G.S.tick);
  if (AUTO && getenv("SKATE_RUNOUT_AT") && G.S.tick == atoi(getenv("SKATE_RUNOUT_AT"))) sk_force_runout(&G.S.s[0]), fprintf(stderr, "bench: forced run-out at tick %d\n", G.S.tick);
  if (AUTO && getenv("SKATE_VERT_EVERY") && G.S.tick % atoi(getenv("SKATE_VERT_EVERY")) == 0) { /* development: skater 0 sent at a vert wall (x,z,yaw,speed) */
    float x = -14, z = 0, yaw = 0, sp = 9.5f;
    if (getenv("SKATE_VERT_AT")) sscanf(getenv("SKATE_VERT_AT"), "%f,%f,%f,%f", &x, &z, &yaw, &sp);
    sk_place(&G.S.s[0], &G.S.k, V(x, 0, z), yaw, sp);
  }
  G.t_sim += (wall() - t0) * 1000;
  audio_events(&G.S, G.players);
  for (int i = 0; i < G.players; i++) {
    const skater *s = &G.S.s[i];
    char b[48];
    if (s->ev & EV_COMBO) {
      snprintf(b, sizeof b, "+%d", s->last_banked);
      hud_popup(i, b, s->last_banked, 0);
    }
    if (s->ev & EV_SPOT) {
      int delta = s->last_banked - s->mark.previous;
      if (!s->mark.previous) strcpy(b, "Spot best set");
      else if (delta > 0) snprintf(b, sizeof b, "Spot best  +%d", delta);
      else if (delta < 0) snprintf(b, sizeof b, "%d short", -delta);
      else strcpy(b, "Spot best tied");
      hud_popup(i, b, 0, 2);
    }
    if (s->ev & EV_MARK) hud_popup(i, "Start saved", 0, 2);
    if (s->ev & EV_RETRY) hud_popup(i, "Retry", 0, 2);
    if (s->ev & EV_BAD_MARK) hud_popup(i, in[i].grab ? "Save on flat ground" : "Save a start first", 0, 1);
    if (s->ev & EV_LOST) hud_popup(i, "BAIL", 0, 1);
    if (s->ev & EV_TOKEN) {
      int found = sk_token_count(s, &G.S.k);
      if (found == G.S.k.ntoken) snprintf(b, sizeof b, "All %d tokens!", found);
      else snprintf(b, sizeof b, "Tokens  %d / %d", found, G.S.k.ntoken);
      hud_popup(i, b, 0, 2);
    }
    if ((s->ev & EV_GAP) && !(s->ev & EV_COMBO)) hud_popup(i, "GAP", 0, 2);
  }
  if (G.S.state == RUN_OVER) {
    G.phase = PH_RESULTS;
    G.results_t = 0;
    save_data *sd = cw_shell_game_save();
    int best = 0;
    for (int i = 0; i < G.players; i++) best = CW_MAX(best, G.S.s[i].score);
    G.new_best = G.S.mode == MODE_ATTACK && best > sd->best[G.S.park_id];
    if (G.new_best) sd->best[G.S.park_id] = best;
    for (int i = 0; i < G.players; i++) sd->best_combo[G.S.park_id] = CW_MAX(sd->best_combo[G.S.park_id], G.S.s[i].best_combo);
    G.best_shown = sd->best[G.S.park_id];
    cw_shell_save_commit();
  }
}

static void results_update(void) {
  G.results_t++;
  audio_roll(&G.S, G.players, false);
#if AUTO
  if (G.results_t > TPS * 6) { /* on to the next park */
    G.ui.park = (G.ui.park + 1) % PARK_COUNT;
    begin_run();
  }
  return;
#endif
  if (G.results_t < 30) return;
  if (cw_action_just_pressed(0, G.ui_accept)) { audio_menu(1); begin_run(); }
  else if (cw_action_just_pressed(0, G.ui_back)) {
    audio_menu(2);
    G.phase = PH_SETUP;
    park_go(G.ui.park, MODE_FREE, G.players);
  }
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!cw_shell_update()) return;
  if (!G.in_match) return;
  cw_shell_join_press();
  if (G.phase == PH_SETUP) setup_update();
  else if (G.phase == PH_RUN) run_update();
  else results_update();
  pause_items_sync();
  rag_step();
  /* debug fields */
  G.d_phase = G.phase, G.d_park = G.S.park_id, G.d_mode = G.S.mode, G.d_tick = G.S.tick, G.d_players = G.S.players, G.d_hash = G.S.hash, G.d_clock = G.S.clock;
  for (int i = 0; i < MAXP; i++) {
    const skater *s = &G.S.s[i];
    G.d_state[i] = s->st, G.d_score[i] = s->score, G.d_tricks[i] = s->tricks, G.d_bails[i] = s->bails, G.d_grinds[i] = s->grinds, G.d_manuals[i] = s->manuals;
    G.d_tokens[i] = s->tokens, G.d_best_combo[i] = s->best_combo, G.d_goals[i] = (int32_t)G.S.goals[i], G.d_lines[i] = G.bots[i].lines_done, G.d_rides[i] = G.bots[i].rides, G.d_hikes[i] = G.bots[i].hikes;
    G.d_pos[i * 3] = s->p.x, G.d_pos[i * 3 + 1] = s->p.y, G.d_pos[i * 3 + 2] = s->p.z, G.d_speed[i] = vlen(s->v), G.d_air[i] = s->max_air;
  }
  G.d_rag = rag_live();
}

/* ── the frame ──────────────────────────────────────────────────────────── */

static void render(void *u, double alpha) {
  (void)u;
  /* the game binds no keys (every host maps the keyboard to pad 0): a raw key outside a host's keymap, or the mouse in
   * play, draws the pad's glyphs (common/pad_prompts.h) */
  pad_prompts_seats(MAXP, pad_prompts_playing());
  cw_shell_screen sc = cw_shell_screen_now();
  float dt = 1.0f / 60.0f;
  G.t += dt;
  if (G.built) {
    double t0 = wall();
    for (int i = 0; i < MAXP; i++) g_view_goofy[i] = G.ui.goofy[i];
    bool view = !g_park_pending; /* (a park put in play this frame: its view builds from the next, under the loading screen) */
    if (view && (G.S.k.theme == PARK_SUNNY || G.S.k.theme == PARK_MEGA || G.S.k.theme == PARK_ROOFS)) {
      bool run = G.in_match && (G.phase == PH_RUN || G.phase == PH_RESULTS);
      float clock = run ? G.S.tick*TICK_DT : G.t;
      if (G.S.k.theme == PARK_SUNNY) scenery_pier_pose(clock);
      else if (G.S.k.theme == PARK_ROOFS) scenery_train_pose(clock);
      else scenery_fans_pose(clock, run ? &G.S : NULL);
    }
    if (G.in_match && (G.phase == PH_RUN || G.phase == PH_RESULTS)) {
      if (view) view_frame(&G.S, G.prev, sc == CW_SHELL_PLAY ? (float)alpha : 1.0f, G.players, sc == CW_SHELL_PLAY ? dt : 0);
      audio_roll(&G.S, G.players, sc == CW_SHELL_PLAY && G.phase == PH_RUN);
    } else {
      if (G.in_match && view) view_frame(&G.S, G.prev, 1.0f, 0, dt);
      if (view) view_title_camera(&G.S.k, G.t);
      audio_roll(&G.S, G.players, false);
    }
    G.t_view += (wall() - t0) * 1000;
  }
  if (G.built && getenv("SKATE_BAKE")) { /* native development: bake every park's lightmap into $SKATE_BAKE, then quit */
    static int bp = -1, wait;
    if (bp < 0) bp = 0, park_go(0, MODE_FREE, 1), wait = 4;
    else if (--wait == 0) {
      if (!view_bake(getenv("SKATE_BAKE"), bp)) exit(1);
      if (++bp >= PARK_COUNT) exit(0);
      park_go(bp, MODE_FREE, 1), wait = 4;
    }
  }
  bool hud = !getenv("SKATE_NO_HUD");
  if (hud && G.in_match && (sc == CW_SHELL_PLAY || sc == CW_SHELL_PAUSE)) {
    CW_PROFILE_SCOPE("skate.hud");
    cw_r2d_begin(NULL);
    if (G.phase == PH_SETUP) hud_setup(&G.ui, G.players);
    else {
      hud_draw(&G.S, G.players, 1, G.t);
      if (G.phase == PH_RESULTS) hud_results(&G.S, G.players, G.best_shown, G.new_best);
    }
    cw_r2d_end();
  }
  cw_quality_auto_measure(sc == CW_SHELL_PLAY && G.phase == PH_RUN);
  double now = wall();
  if (G.t_last > 0) G.t_frame += (now - G.t_last) * 1000;
  G.t_last = now;
  G.t_n++;
  if (getenv("SKATE_BENCH") && sc == CW_SHELL_PLAY && G.t_n >= 120) {
    cw_render3d_stats rs;
    cw_render3d_get_stats(cw_scene_app_tree(), &rs);
    fprintf(stderr, "bench frame_ms=%.2f sim_ms=%.2f view_ms=%.2f tick=%d park=%d players=%d draws=%d tris=%d score=%d,%d,%d,%d tricks=%d,%d,%d,%d rag=%d\n", G.t_frame / G.t_n, G.t_sim / G.t_n,
            G.t_view / G.t_n, G.S.tick, G.S.park_id, G.players, rs.draw_calls, rs.triangles, G.S.s[0].score, G.S.s[1].score, G.S.s[2].score, G.S.s[3].score, G.S.s[0].tricks,
            G.S.s[1].tricks, G.S.s[2].tricks, G.S.s[3].tricks, rag_live());
    const cw_pass_stat *pst;
    int np = cw_pipeline_pass_stats(cw_pipeline_of(cw_scene_app_tree()), &pst);
    fprintf(stderr, "bench_passes gpu_total=%.2f", cw_pipeline_gpu_ms(cw_pipeline_of(cw_scene_app_tree())));
    for (int k = 0; k < np; k++)
      if (pst[k].ran && (pst[k].gpu_ms_avg > 0.02f || pst[k].cpu_ms_avg > 0.3f)) fprintf(stderr, " %s=%.2f/%.2f", pst[k].name, pst[k].gpu_ms_avg, pst[k].cpu_ms_avg);
    fprintf(stderr, "\n");
    fflush(stderr);
    G.t_sim = G.t_view = G.t_frame = 0;
    G.t_n = 0;
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Skate", .width = 1280, .height = 720, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update, .render = render, .shutdown = view_shutdown };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app(NULL, &app);
}
