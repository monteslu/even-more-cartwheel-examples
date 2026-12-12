/* Ember Throne: a third-person action adventure through one connected world, on cartwheel and
 * three.c (DESIGN.md). One player; a second pad drops in at any time and plays beside the first.
 *
 *   move       the stick or the d-pad (the camera follows by itself; the right stick turns it)
 *   attack     a light cut, three in a row; heavy: a spinning cut (the maul: an overhead, a ground slam)
 *   dodge      a roll the way you move (invulnerable through it), a back step when you hold no direction
 *   lock       lock on to the nearest foe in view (the camera keeps you both in view); again to let go
 *   use        rest at a shrine, open a chest, pull a lever, open a gate; with nothing near, change weapon
 *   tonic      drink from the flask
 *
 * emberthrone_auto plays itself (for hosts that send no input); emberthrone_bench is the perf gate's scene.
 * Environment (development, native): ADV_FROM=<route index> starts the bot further on (teleported, progress given),
 * ADV_QUALITY=0..4 a graphics preset, ADV_BENCH=1 prints timings every 120 frames, ADV_NO_HUD=1 hides the HUD.
 * A cart host reads the environment only from frame 2 (the engine's env request), so the auto cart answers `from <n>`
 * in ADV_FROM's place and reads the art camera (ADV_CAM_*, sim.c) from frame 2 (tools/capture-art.sh). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/math.h"
#include "cartwheel/particles.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/profile.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/terrain.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "game.h"
#include "tale.h"
#include "../common/coplanar.h"
#include "../common/pad_prompts.h"

void view_fixed(void);

static double wall_s(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static struct {
  bool in_match, built;
  int players;
  cw_action move[4], cam[4], attack, heavy, dodge, use, lock, tonic, swap, guard, special;
  cw_node camera;
  int32_t state, tick, region, kills, hits_taken, hits_landed, dodges, dodged, tells, keys, hearts, charms, maul, route, boss_hp, deaths, rests, stuck;
  int32_t swings, crits, staggers, blocked, held, clears, stones, rumbles;
  int32_t hp[MAXP], stam[MAXP], px[MAXP], py[MAXP], pz[MAXP], pstate[MAXP], target, foes_live, rigs, feet, flags0, flags3, cam_clip_t, world_hash;
  uint32_t hash;
  float cam_clip, cam_jerk, hair_lag, hair_clip, cam_fov;
  int32_t parries, guarded, specials, assists, meter, ladder, ladder_result, scene;
  int32_t cam_jerks;
  int32_t load_steps, load_step_at, load_step_ms, load_stage, slow_stage; /* the longest step of the world's build (a frame under the loading screen), ms */
  t3_vec3 cam_p[2];
  int cam_n;
  double t_sim, t_view, t_frame, t_last;
  int t_n;
} G;

static cw_font font;
static cw_sound snd_move, snd_select, snd_back, snd_music;
static cw_voice music;

static cw_sound tone(float seconds, float hz0, float hz1, float gain, float decay) {
  enum { RATE = 48000 };
  static float pcm[RATE * 6];
  int n = CW_MIN((int)(seconds * RATE), RATE * 6);
  double ph = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / (float)n;
    ph += 2 * 3.14159265358979 * (hz0 + (hz1 - hz0) * t) / RATE;
    pcm[i] = (float)sin(ph) * gain * (float)exp(-t * decay) * (i < 300 ? (float)i / 300.0f : 1);
  }
  return cw_sound_from_pcm(pcm, n, 1, RATE, NULL);
}
/* a slow modal drone with a little melody over it: the music (computed) */
static cw_sound make_music(void) {
  enum { RATE = 32000, SECS = 16 };
  static float pcm[RATE * SECS];
  static const float NOTES[16] = { 220, 0, 261.6f, 293.7f, 329.6f, 0, 293.7f, 261.6f, 220, 0, 196, 220, 261.6f, 0, 246.9f, 220 };
  double a = 0, b = 0, m = 0;
  for (int i = 0; i < RATE * SECS; i++) {
    float t = (float)i / RATE;
    a += 2 * 3.14159265358979 * 110 / RATE, b += 2 * 3.14159265358979 * 164.8 / RATE;
    int note = (int)(t / 1.0f) % 16;
    float nt = t - floorf(t), f = NOTES[note];
    if (f > 0) m += 2 * 3.14159265358979 * f / RATE;
    float env = f > 0 ? (float)exp(-nt * 2.2) * fminf(1, nt * 40) : 0;
    float drone = (float)(sin(a) * 0.5 + sin(b) * 0.3) * (0.6f + 0.4f * (float)sin(t * 0.4));
    pcm[i] = drone * 0.08f + (float)sin(m) * env * 0.09f + (float)sin(m * 2) * env * 0.03f;
  }
  return cw_sound_from_pcm(pcm, RATE * SECS, 1, RATE, NULL);
}
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  cw_audio_play(s == CW_SHELL_SND_MOVE ? snd_move : s == CW_SHELL_SND_BACK ? snd_back : snd_select, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = 1 });
}
static bool front_menu;
static void shell_screen(cw_shell_screen from, cw_shell_screen to, void *u) {
  (void)from, (void)u;
  if (to == CW_SHELL_TITLE || to == CW_SHELL_PLAY) front_menu = to == CW_SHELL_TITLE;
  bool want = to == CW_SHELL_TITLE || to == CW_SHELL_PLAY;
  if (want && !cw_voice_is_playing(music)) music = cw_audio_play(snd_music, &(cw_play_desc){ .bus = cw_shell_music_bus(), .loop = true, .volume = 0.5f * tale_music_duck() });
  if (!want && cw_voice_is_playing(music)) cw_voice_stop(music, 0.3f);
}

/* ── the match ──────────────────────────────────────────────────────── */
static bool build_step(void) {
  if (G.built) return true;
  static bool view_done;
  cw_node root = cw_tree_root(cw_scene_app_tree());
  if (!view_done) {
    int done = 0, total = 1;
    view_done = view_init_step(root, &done, &total);
    G.load_stage = done;
    cw_loading_set(done, total + 1, CW_LOAD_MESHES);
    return false;
  }
  G.load_stage = -1;
  { CW_PROFILE_SCOPE("et.fx_init"); fx_init(root); }
  if (getenv("ADV_GROUND_CHECK")) {
    float worst;
    int bad = world_ground_check(&worst);
    bad += world_tree_check(&worst);
    const wprop *pp;
    extern int world_scatter(const float (**pos)[5], const int **layer);
    const float (*sp)[5];
    const int *sl;
    extern int world_cliff_count(void);
    fprintf(stderr, "adv-ground props=%d boxes=%d scatter=%d floating=%d worst_cm=%d cliffs=%d\n", world_props(&pp), world_box_count(), world_scatter(&sp, &sl), bad, (int)(worst * 100), world_cliff_count());
  }
  G.camera = cw_node_get(root, "World/Camera");
  { cw_value v; G.cam_fov = cw_node_get_prop(G.camera, "fov", &v) && v.f > 1 ? (float)v.f : 60; }
  { CW_PROFILE_SCOPE("et.tale_build"); tale_build(view_figures()); }
  G.built = true;
  return true;
}
static void build_all(void) {
  extern bool g_build_now;
  g_build_now = true;
  while (!build_step()) {}
  g_build_now = false;
}

/* development: start further along the route with the progress a player would have there */
static void jump_ahead(int to) {
  for (int i = 0; i < to && i < g_nroute; i++) {
    const wroute *r = &g_route[i];
    if (r->need_flag >= 0) sim_set_flag(r->need_flag);
  }
  if (sim_has_flag(3)) S.sv.maul = 1;
  if (sim_has_flag(100 + K_THORN)) S.sv.keys |= 1, S.sv.hearts++;
  if (sim_has_flag(100 + K_TIDE)) S.sv.keys |= 2, S.sv.hearts++;
  if (sim_has_flag(2)) S.sv.hearts++;
  if (sim_has_flag(4)) S.sv.hearts++;
  if (sim_has_flag(6)) S.sv.charms++;
  save_data sv = S.sv;
  sim_init(S.players, &sv);
  for (int k = 0; k < g_nobj; k++) world_obj_state(k, g_obj[k].flag >= 0 && sim_has_flag(g_obj[k].flag));
  const wroute *r = &g_route[CW_MAX(0, to - 1)];
  if (to < g_nroute && g_route[to].act == RA_FIGHT) /* a boss: start at the edge of its ring */
    sim_teleport_party(lerpf(r->x, g_route[to].x, 0.55f), lerpf(r->z, g_route[to].z, 0.55f));
  else sim_teleport_party(r->x, r->z);
  bot_jump(to);
}

static void cmd_trials(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  bool ok = sim_ladder_start();
  cw_reply_printf(r, "{\"trials\":%d,\"wardens\":%d}", ok ? 1 : 0, S.ladder_n);
}
static void cmd_from(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "usage: from <n>"); return; }
  int n = atoi(argv[1]);
  if (n < 0 || n >= g_nroute) { cw_reply_error(r, "route index %d is not in 0..%d", n, g_nroute - 1); return; }
  bot_reset();
  jump_ahead(n);
  view_reset();
  cw_reply_printf(r, "{\"from\":%d}", n);
}
#ifdef ADV_AUTOPILOT
/* groundcam x z height [pitch yaw [vx vz]] (degrees; pitch -90 looks straight down; v: metres a frame): the camera held
 * there over the ground, or moving on steadily, for the ground measures (tests/emberthrone-ground.mjs, the tuft flicker
 * check); groundcam off gives it back to the game */
static struct { bool on; float x, y, z, h, pitch, yaw, vx, vz; } GCAM;
static void cmd_grounding(int argc, const char **argv, cw_reply *r) {
  float worst = 0, tree_gap = 0;
  int shown = 0, bad = 0;
  extern int world_tree_drawn_check(int *shown, float *worst);
  if (argc > 1 && !strcmp(argv[1], "all")) {
    bad = world_ground_check(&worst);
    bad += world_tree_check(&worst);
  }
  int floating = world_tree_drawn_check(&shown, &tree_gap);
  cw_reply_printf(r, "{\"shown\":%d,\"floating\":%d,\"tree_gap\":%.4f,\"world_checked\":%d,\"world_bad\":%d,\"world_gap\":%.4f}",
                  shown, floating, tree_gap, argc > 1 && !strcmp(argv[1], "all"), bad, worst);
}
static void cmd_groundcam(int argc, const char **argv, cw_reply *r) {
  if (argc >= 2 && !strcmp(argv[1], "off")) { GCAM.on = false; cw_reply_printf(r, "{\"groundcam\":0}"); return; }
  if (argc < 4) { cw_reply_error(r, "usage: groundcam x z height [pitch yaw [vx vz]] | off"); return; }
  GCAM.on = true, GCAM.x = (float)atof(argv[1]), GCAM.z = (float)atof(argv[2]), GCAM.h = (float)atof(argv[3]);
  GCAM.pitch = argc > 4 ? (float)atof(argv[4]) : -90, GCAM.yaw = argc > 5 ? (float)atof(argv[5]) : 0;
  GCAM.vx = argc > 6 ? (float)atof(argv[6]) : 0, GCAM.vz = argc > 7 ? (float)atof(argv[7]) : 0;
  float y = GCAM.y = world_height(GCAM.x, GCAM.z) + GCAM.h; /* (held level while it moves) */
  cw_value v;
  float fov = cw_node_get_prop(G.camera, "fov", &v) && v.f > 1 ? (float)v.f : 60;
  cw_reply_printf(r, "{\"groundcam\":1,\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"ground\":%.3f,\"fov\":%.3f}", GCAM.x, y, GCAM.z, y - GCAM.h, fov);
}
#endif

static void start(int players, void *u) {
  (void)u;
  build_all();
  G.players = players;
  G.in_match = true;
  save_data *sd = cw_shell_game_save();
#ifdef ADV_AUTOPILOT
  sim_init(players, NULL); /* the bot always starts a new journey */
  bot_reset();
  const char *from = getenv("ADV_FROM");
#ifdef ADV_BENCH
  if (!from) from = "22"; /* the bench: the Tidecaller's court, the fight on */
#endif
  if (from) jump_ahead(atoi(from));
  extern bool g_bench;
#ifdef ADV_BENCH
  g_bench = true;
#endif
  if (getenv("ADV_GOD")) g_bench = true;
  if (getenv("ADV_RULES")) { extern int rules_run(void); exit(rules_run()); } /* the combat feel rules (tests/emberthrone-rules.mjs) */
  (void)sd;
  tale_start(true);
#else
  sim_init(players, sd && sd->version == 1 ? sd : NULL);
  tale_start(!(sd && sd->version == 1 && sd->play_ticks > 0));
#endif
  view_reset();
}
static void players_changed(int players, void *u) {
  (void)u;
  for (int i = 0; i < players && i < MAXP; i++)
    if (!S.a[i].used && cw_shell_seat_taken(i)) sim_add_player(i);
  G.players = players;
}
static bool warmup(void *u) {
  (void)u;
  const double t0 = wall_s();
  if (getenv("ADV_LOAD_WHOLE")) build_all(); /* (the load gate's control: the world built in one frame) */
  const bool built = build_step();
  const int32_t ms = (int32_t)((wall_s() - t0) * 1000.0);
  G.load_steps++;
  if (ms > G.load_step_ms) G.load_step_ms = ms, G.load_step_at = G.load_steps, G.slow_stage = G.load_stage;
  if (!built) return false;
  if (!G.in_match) { CW_PROFILE_SCOPE("et.sim_init"); sim_init(1, NULL); } /* a world behind the title, and every program it draws compiled */
  return true;
}

static cw_shell_setting SETTINGS[2];
/* the pause menu's game item: the boss trials, once a warden has been beaten */
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0 && G.in_match && S.ladder < 0 && !tale_blocking()) sim_ladder_start();
}
static void pause_items(void) {
  const char *items[2] = { G.in_match && S.ladder < 0 && sim_ladder_count() > 0 ? "Boss trials" : NULL, NULL };
  cw_shell_set_pause_items(items);
}
/* the journey kept at a rest (the shell's save, the story's state in it) */
static void save_journey(void) {
#ifndef ADV_AUTOPILOT
  save_data *sd = cw_shell_game_save();
  if (!sd || S.ladder >= 0) return;
  tale_save();
  *sd = S.sv;
  cw_shell_save_commit();
#endif
}
static void menu_art(cw_shell_screen sc, cw_vec2 cs, void *user);
static void init(void *u) {
  (void)u;
  cw_project_load_input();
  const char *mv[4] = { "move_left", "move_right", "move_up", "move_down" }, *cm[4] = { "cam_left", "cam_right", "cam_up", "cam_down" };
  for (int i = 0; i < 4; i++) G.move[i] = cw_action_find(mv[i]), G.cam[i] = cw_action_find(cm[i]);
  G.attack = cw_action_find("attack"), G.heavy = cw_action_find("heavy"), G.dodge = cw_action_find("dodge"), G.use = cw_action_find("use");
  G.lock = cw_action_find("lock"), G.tonic = cw_action_find("tonic"), G.swap = cw_action_find("swap");
  G.guard = cw_action_find("guard"), G.special = cw_action_find("special");
  cw_shell_init(&(cw_shell_desc){ .title = "", .draw_background = menu_art, .accent = {1,.78f,.38f,1}, .max_players = MAXP, .shared_screen = true,
                                  .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .players_changed = players_changed,
                                  .sound = shell_sound, .screen_changed = shell_screen, .pause_item = pause_item, .prompts_setting = true,
                                  .settings_items = (tale_settings(SETTINGS), SETTINGS), .settings_item_count = 2 });
  { CW_PROFILE_SCOPE("et.tale_init"); tale_init(); }
  font = cw_ui_font_sans();
  cw_prompt_set_font(font);
  cw_quality_full_resolution(true); /* no preset draws below the output size */
  if (getenv("ADV_QUALITY")) cw_quality_set((cw_quality)CW_CLAMP(atoi(getenv("ADV_QUALITY")), 0, CW_QUALITY_COUNT - 1), true);
  snd_move = tone(0.05f, 660, 660, 0.25f, 2), snd_select = tone(0.12f, 520, 1040, 0.3f, 3), snd_back = tone(0.12f, 520, 260, 0.3f, 3);
  { CW_PROFILE_SCOPE("et.music"); snd_music = make_music(); }
  cop_init(); /* the coplanar debug command: faces that fight for the depth test (games/common/coplanar.h) */
  cw_debug_i32("level.slow_stage", &G.slow_stage);
  cw_debug_i32("level.load_step_ms", &G.load_step_ms), cw_debug_i32("level.load_step_at", &G.load_step_at);
  cw_debug_i32("game.state", &G.state);
  cw_debug_i32("game.tick", &G.tick);
  cw_debug_i32("game.region", &G.region);
  cw_debug_i32("game.kills", &G.kills);
  cw_debug_i32("game.hits_taken", &G.hits_taken);
  cw_debug_i32("game.hits_landed", &G.hits_landed);
  cw_debug_i32("game.dodges", &G.dodges);
  cw_debug_i32("game.dodged", &G.dodged);
  cw_debug_i32("game.tells", &G.tells);
  cw_debug_i32("game.keys", &G.keys);
  cw_debug_i32("game.hearts", &G.hearts);
  cw_debug_i32("game.charms", &G.charms);
  cw_debug_i32("game.maul", &G.maul);
  cw_debug_i32("game.route", &G.route);
  cw_debug_i32("game.boss_hp", &G.boss_hp);
  cw_debug_i32("game.deaths", &G.deaths);
  cw_debug_i32("game.rests", &G.rests);
  cw_debug_i32("game.flags0", &G.flags0);
  cw_debug_i32("game.flags3", &G.flags3);
  cw_debug_i32("game.target", &G.target);
  cw_debug_i32("game.interact", &S.interact);
  { extern int bot_step_ticks(void); static int32_t rt; (void)rt; }
  cw_debug_i32("game.foes_live", &G.foes_live);
  cw_debug_i32("game.swings", &G.swings);
  cw_debug_i32("game.crits", &G.crits);
  cw_debug_i32("game.staggers", &G.staggers);
  cw_debug_i32("game.blocked", &G.blocked);
  cw_debug_i32("game.held", &G.held);
  cw_debug_i32("game.clears", &G.clears);
  cw_debug_i32("game.stones", &G.stones);
  cw_debug_i32("game.rumbles", &G.rumbles);
  cw_debug_field("player.hp", G.hp, CW_DBG_I32, MAXP);
  cw_debug_field("player.stamina", G.stam, CW_DBG_I32, MAXP);
  cw_debug_field("player.x", G.px, CW_DBG_I32, MAXP);
  cw_debug_field("player.y", G.py, CW_DBG_I32, MAXP);
  cw_debug_field("player.z", G.pz, CW_DBG_I32, MAXP);
  cw_debug_field("player.state", G.pstate, CW_DBG_I32, MAXP);
  cw_debug_u32("game.hash", &G.hash);
  cw_debug_i32("world.hash", &G.world_hash);
  cw_debug_i32("view.rigs", &G.rigs);
  { extern int view_sleeping; cw_debug_i32("view.sleeping", &view_sleeping); }
  { extern int view_lod_picks; cw_debug_i32("view.lod_picks", &view_lod_picks); } /* the figures' detail picks since the start (view_lod) */
  cw_debug_i32("view.feet", &G.feet);
  cw_debug_f32("view.hair_lag", &G.hair_lag);   /* the lead player's hair: its tips' largest lag behind the head (mm) */
  cw_debug_f32("view.hair_clip", &G.hair_clip); /* and its deepest point in the skull, jaw, neck or shoulders (mm; below 0: clear) */
  cw_debug_i32("view.cam_clip_t", &G.cam_clip_t);
  cw_debug_f32("view.cam_clip", &G.cam_clip);
  cw_debug_i32("view.cam_jerks", &G.cam_jerks);
  cw_debug_i32("view.cam_blocked", &S.cam_blocked);
  cw_debug_f32("view.cam_dist", &S.cam_dist);
  cw_debug_f32("view.cam_want", &S.cam_dist_want);
  cw_debug_f32("view.cam_lock", &S.cam_lock);
  cw_debug_i32("bot.stuck", &G.stuck);
  cw_debug_i32("game.parries", &G.parries);
  cw_debug_i32("game.guarded", &G.guarded);
  cw_debug_i32("game.specials", &G.specials);
  cw_debug_i32("game.assists", &G.assists);
  cw_debug_i32("game.meter", &G.meter);
  cw_debug_i32("game.ladder", &G.ladder);
  cw_debug_i32("game.ladder_result", &G.ladder_result);
  cw_debug_i32("game.scene", &G.scene);
  cw_debug_command("trials", "trials: start the boss trials (as the pause menu's item does)", cmd_trials);
  /* every build: a test jumps to a fight (tests/emberthrone-motion.mjs) */
  cw_debug_command("from", "from <n>: further on, at route index n with the progress a player would have there (ADV_FROM on a cart host, which reads the environment only from frame 2)", cmd_from);
#ifdef ADV_AUTOPILOT
  cw_debug_command("grounding", "grounding [all]: check visible tree roots and optionally all world props", cmd_grounding);
  cw_debug_command("groundcam", "groundcam x z height [pitch yaw [vx vz]] | off: hold (or move) the camera over the ground (the ground measures)", cmd_groundcam);
  cw_shell_start(getenv("ADV_PLAYERS") ? CW_CLAMP(atoi(getenv("ADV_PLAYERS")), 1, MAXP) : 1);
#endif
}

/* ── input ──────────────────────────────────────────────────────────── */
static void read_input(input in[MAXP]) {
  memset(in, 0, sizeof(input) * MAXP);
  for (int i = 0; i < MAXP; i++) {
    if (!S.a[i].used) continue;
#ifdef ADV_AUTOPILOT
    bot_input(i, &in[i]);
#else
    cw_vec2 m = cw_input_vector(i, G.move[0], G.move[1], G.move[2], G.move[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
    cw_vec2 c = cw_input_vector(i, G.cam[0], G.cam[1], G.cam[2], G.cam[3], CW_DEADZONE_SCALED_RADIAL, 0.2f);
    in[i] = (input){ m.x, m.y, c.x, c.y, cw_action_just_pressed(i, G.attack), cw_action_just_pressed(i, G.heavy), cw_action_just_pressed(i, G.dodge),
                     cw_action_just_pressed(i, G.use), cw_action_just_pressed(i, G.lock), cw_action_just_pressed(i, G.tonic), cw_action_just_pressed(i, G.swap),
                     cw_action_pressed(i, G.attack), cw_action_pressed(i, G.heavy), cw_action_pressed(i, G.dodge),
                     cw_action_just_pressed(i, G.guard), cw_action_pressed(i, G.guard), cw_action_just_pressed(i, G.special) };
#endif
  }
}

/* ADV_LOG=1: one status line a minute of game time (the soak reads them) */
static void status_line(void) {
  int nan = 0, live = 0;
  for (int i = 0; i < MAXA; i++) {
    const actor *a = &S.a[i];
    if (!a->used) continue;
    t3_vec3 p = a->mv.position;
    if (p.x != p.x || p.y != p.y || p.z != p.z) nan++;
    live += i >= MAXP && a->active && a->state != ST_DEAD;
  }
  fprintf(stderr, "adv-feel tick=%u swings=%d landed=%d taken=%d crits=%d staggers=%d blocked=%d guard_breaks=%d stones=%d stones_hit=%d clears=%d strings=%d held=%d rumbles=%d\n", S.tick, S.swings, S.hits_landed, S.hits_taken, S.crits, S.stagger,
          S.blocked, S.guard_breaks, S.stones_thrown, S.stones_hit, S.clears, S.strings, S.held_ticks, g_rumble_n);
  fprintf(stderr, "adv-status tick=%u route=%d state=%d region=%d kills=%d deaths=%d rests=%d hp=%d keys=%d maul=%d hearts=%d stuck=%d camblock=%d nan=%d live=%d x=%d z=%d boss=%d pst=%d bst=%d bx=%d bz=%d by=%d py=%d shrine=%d\n", S.tick, bot_route_index(), S.state,
          S.region, S.kills, S.deaths, S.sv.rests, S.a[0].hp, S.sv.keys, S.sv.maul, S.sv.hearts, g_bot_stuck, S.cam_blocked, nan, live, (int)S.a[0].mv.position.x, (int)S.a[0].mv.position.z, S.boss >= 0 ? S.a[S.boss].hp : -1, S.a[0].state, S.boss >= 0 ? S.a[S.boss].state : -1,
          S.boss >= 0 ? (int)S.a[S.boss].mv.position.x : 0, S.boss >= 0 ? (int)S.a[S.boss].mv.position.z : 0, S.boss >= 0 ? (int)S.a[S.boss].mv.position.y : 0, (int)S.a[0].mv.position.y, S.sv.shrine);
  fflush(stderr);
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!cw_shell_update()) return;
  if (!G.in_match) return;
  cw_shell_join_press(); /* a second pad drops in with one press (players_changed adds them) */
  input in[MAXP];
  read_input(in);
  double t0 = wall_s();
  /* ADV_TURBO=n (native soak runs): n rule ticks per engine tick, the bot reading the state between them */
  static int turbo = -1;
  if (turbo < 0) turbo = getenv("ADV_TURBO") ? CW_CLAMP(atoi(getenv("ADV_TURBO")), 1, 240) : 1;
  pause_items();
  bool rested = false;
  for (int k = 0; k < turbo && !tale_blocking(); k++) {
    if (k) read_input(in);
    sim_step(in);
    fx_feel();
    tale_events();
    for (int e = 0; e < S.ev_n; e++) rested |= S.ev[e].kind == EV_REST;
    if (getenv("ADV_LOG") && S.tick % (getenv("ADV_LOG_EVERY") ? atoi(getenv("ADV_LOG_EVERY")) : 3600) == 0) status_line();
    if (getenv("ADV_LOG") && S.state == GS_WON && S.state_t == 1) { status_line(); fprintf(stderr, "adv-won tick=%u kills=%d deaths=%d\n", S.tick, S.kills, S.deaths); fflush(stderr); }
  }
  view_fixed();
  tale_tick(1.0f / TPS);
  if (rested) save_journey();
  G.t_sim += (wall_s() - t0) * 1000;
  G.state = S.state, G.tick = (int32_t)S.tick, G.region = S.region, G.kills = S.kills, G.hits_taken = S.hits_taken, G.hits_landed = S.hits_landed;
  G.dodges = S.dodges, G.dodged = S.dodged, G.tells = S.tells, G.keys = S.sv.keys, G.hearts = S.sv.hearts, G.charms = S.sv.charms, G.maul = S.sv.maul, G.route = bot_route_index();
  G.boss_hp = S.boss >= 0 ? S.a[S.boss].hp : -1, G.deaths = S.deaths, G.rests = S.sv.rests, G.flags0 = (int32_t)S.sv.flags[0], G.flags3 = (int32_t)S.sv.flags[3];
  G.swings = S.swings, G.crits = S.crits, G.staggers = S.stagger, G.blocked = S.blocked, G.held = S.held_ticks, G.clears = S.clears, G.stones = S.stones_thrown, G.rumbles = g_rumble_n;
  G.target = S.a[0].target, G.hash = S.hash, G.world_hash = (int32_t)world_hash(), G.stuck = g_bot_stuck, G.cam_clip_t = S.cam_clip_t, G.cam_clip = S.cam_clip;
  int live = 0;
  for (int i = MAXP; i < MAXA; i++) live += S.a[i].used && S.a[i].active && S.a[i].state != ST_DEAD;
  G.foes_live = live;
  for (int i = 0; i < MAXP; i++) {
    const actor *a = &S.a[i];
    G.hp[i] = a->used ? a->hp : 0, G.stam[i] = a->used ? (int)a->stamina : 0, G.pstate[i] = a->used ? a->state : -1;
    G.px[i] = (int)(a->mv.position.x * 100), G.py[i] = (int)(a->mv.position.y * 100), G.pz[i] = (int)(a->mv.position.z * 100);
  }
  G.parries = S.parries, G.guarded = S.guarded, G.specials = S.specials, G.assists = S.assists, G.meter = (int32_t)S.a[0].meter;
  G.ladder = S.ladder, G.ladder_result = S.ladder_result, G.scene = tale_blocking() ? 1 : 0;
  view_stats vs = view_get_stats();
  G.rigs = vs.rigs, G.feet = vs.feet, G.hair_lag = vs.hair_lag, G.hair_clip = vs.hair_clip;
}

/* ── the HUD ────────────────────────────────────────────────────────── */
static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static cw_text_style tstyle(float size, cw_color c) { return (cw_text_style){ .size = size, .color = c, .outline_width = size * 0.065f, .outline_color = rgba(0, 0, 0, .92f*c.a) }; }
static cw_text_metrics measure(const char *s, float size) { cw_text_style st = tstyle(size, rgba(1, 1, 1, 1)); return cw_font_measure(font, s, &st); }
static cw_text_metrics text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = tstyle(size, c);
  if (al != CW_ALIGN_LEFT) { cw_text_metrics m = cw_font_measure(font, s, &st); x -= al == CW_ALIGN_CENTER ? m.width * 0.5f : m.width; }
  return cw_r2d_text(font, s, cw_v2(x, y), &st);
}
/* Capitals cut on a 100-unit grid. The heavy strokes have wedge serifs.
 * Draw the outlines in canvas units so the lettering scales with the menu. */
typedef struct { float x, y, scale; int shadow; } inscription;
static void cut(inscription p, float x0, float y0, float x1, float y1,
                float x2, float y2, float x3, float y3) {
  const float x[] = {x0,x1,x2,x3}, y[] = {y0,y1,y2,y3};
  const uint32_t idx[] = {0,1,2,0,2,3};
  cw_vertex2d v[4] = {0};
  for (int i=0; i<4; i++) {
    float h = y[i]*.01f;
    v[i].pos = cw_v2(p.x+p.scale*x[i], p.y+p.scale*y[i]);
    v[i].color = p.shadow ? rgba(.05f,.016f,.012f,.94f) : rgba(1,.99f-.21f*h,.83f-.4f*h,1);
  }
  cw_r2d_triangles((cw_texture){0},v,4,idx,6);
}
static void stem(inscription p, float x, float w) {
  cut(p,x-w,0,x+w,0,x+w,100,x-w,100);
  cut(p,x-16,0,x+16,0,x+w,6,x-w,6);
  cut(p,x-w,94,x+w,94,x+16,100,x-16,100);
}
static void bowl(inscription p, float x, float y, float rx, float ry, bool whole) {
  for (int i=0; i<(whole?48:24); i++) {
    float a = (i-12)*CW_TAU/48, b = (i-11)*CW_TAU/48;
    float c = cw_cos(a), s = cw_sin(a), d = cw_cos(b), t = cw_sin(b);
    cut(p,x+rx*c,y+ry*s,x+rx*d,y+ry*t,x+(rx-11)*d,y+(ry-4)*t,x+(rx-11)*c,y+(ry-4)*s);
  }
}
static void capital(inscription p, char letter) {
  switch (letter) {
  case 'E':
    stem(p,14,5.7f);
    cut(p,14,0,72,0,72,4,14,4);
    cut(p,60,4,72,0,74,19,71,19);
    cut(p,14,45,60,45,60,49,14,49);
    cut(p,52,47,61,36,61,58,52,47);
    cut(p,14,96,73,96,73,100,14,100);
    cut(p,59,96,76,79,79,79,73,100);
    break;
  case 'M':
    stem(p,12,2.2f);
    stem(p,91,5.7f);
    cut(p,10,0,23,0,57,80,51,101);
    cut(p,49,94,87,0,92,0,51,101);
    break;
  case 'B': case 'R':
    stem(p,14,5.7f);
    cut(p,14,0,40,0,40,4,14,4);
    cut(p,14,46,40,46,40,50,14,50);
    bowl(p,40,25,letter=='R'?34:31,25,false);
    if (letter=='B') {
      bowl(p,40,73,36,27,false);
      cut(p,14,96,40,96,40,100,14,100);
    } else {
      cut(p,33,48,47,48,79,97,66,97);
      cut(p,64,94,77,94,92,103,71,101);
    }
    break;
  case 'T':
    stem(p,43,5.7f);
    cut(p,1,0,85,0,85,5,1,5);
    cut(p,1,0,14,4,1,20,-2,20);
    cut(p,72,4,85,0,88,20,85,20);
    break;
  case 'H':
    stem(p,14,5.7f);
    stem(p,78,5.7f);
    cut(p,14,45,78,45,78,50,14,50);
    break;
  case 'O': bowl(p,48,50,47,52,true); break;
  case 'N':
    stem(p,13,2.2f);
    stem(p,78,2.2f);
    cut(p,9,0,23,0,80,82,80,103);
    break;
  }
}
static void title_mark(cw_vec2 cs) {
  const char *letters = "EMBER THRONE";
  const int advances[] = {100,124,100,98,106,52,106,114,107,116,114,76};
  float width = 0;
  for (int i=0; letters[i]; i++) width += advances[i];
  float u = fminf(cs.y/1080,cs.x/1480), cx = cs.x*.5f, y = cs.y*.237f;
  for (int pass=1; pass>=0; pass--) {
    inscription p = {cx-width*u*.5f, y+pass*4*u, u, pass};
    for (int i=0; letters[i]; i++) {
      capital(p,letters[i]);
      p.x += advances[i]*u;
    }
  }
  cw_color gold = rgba(1,.72f,.36f,.93f);
  cw_vec2 sun = cw_v2(cx,y-94*u);
  cw_r2d_circle_lines(sun,37*u,2*u,64,gold);
  cw_r2d_circle_lines(sun,28*u,1.4f*u,64,gold);
  for (int i=0; i<32; i++) {
    float a = i*CW_TAU/32, c = cw_cos(a)*u, s = cw_sin(a)*u;
    float len = i%2 ? 46 : i%4 ? 54 : i%8 ? 63 : i%16 ? 78 : 124;
    cw_vec2 ray[] = {cw_v2(cx+37*c-2*s,sun.y+37*s+2*c),cw_v2(cx+len*c,sun.y+len*s),
                     cw_v2(cx+37*c+2*s,sun.y+37*s-2*c)};
    cw_r2d_polygon(ray,3,gold);
  }
  for (int i=0; i<4; i++) {
    float c = cw_cos(i*CW_PI/2)*u, s = cw_sin(i*CW_PI/2)*u, len = i%2 ? 58 : 21;
    cw_vec2 ray[] = {cw_v2(cx-8*s,sun.y+8*c),cw_v2(cx+len*c,sun.y+len*s),cw_v2(cx+8*s,sun.y-8*c)};
    cw_r2d_polygon(ray,3,rgba(1,.91f,.69f,1));
  }
  float foot = y+147*u;
  for (int side=-1; side<=1; side+=2) {
    float d = u*side;
    cw_vec2 line[] = {cw_v2(cx+18*d,foot-1.6f*u),cw_v2(cx+510*d,foot),cw_v2(cx+18*d,foot+1.6f*u)};
    cw_r2d_polygon(line,3,gold);
    cw_r2d_line(cw_v2(cx+7*d,foot),cw_v2(cx,foot+8*u),2*u,gold);
    cw_r2d_line(cw_v2(cx+7*d,foot),cw_v2(cx,foot-8*u),2*u,gold);
  }
}

static void menu_art(cw_shell_screen sc, cw_vec2 cs, void *user) {
  (void)user;
  if (sc != CW_SHELL_TITLE && sc != CW_SHELL_LOADING) {
    float alpha = sc == CW_SHELL_PAUSE ? .36f : sc == CW_SHELL_JOIN ? .48f : .71f;
    cw_r2d_rect(cw_rect_make(0,0,cs.x,cs.y),rgba(.025f,.022f,.046f,alpha));
    if (sc == CW_SHELL_PAUSE && !S.a[1].used)
      cw_prompt_text(font,"{ui_accept}: a second player joins",-1,cw_v2(cs.x*.98f,cs.y*.025f),cs.y*.025f,rgba(1,1,1,.82f),CW_ALIGN_RIGHT); /* prompt-ok: shell join */
    return;
  }
  if (sc == CW_SHELL_LOADING) {
    cw_r2d_rect(cw_rect_make(0,0,cs.x,cs.y),rgba(.028f,.033f,.065f,1));
    title_mark(cs);
    return;
  }
  /* Concentrate shade behind the lettering and leave the arches open. */
  const float y[] = {0,.18f,.30f,.45f,.60f,.78f,1};
  const float a[] = {.57f,.67f,.76f,.24f,.17f,.12f,.76f};
  const uint32_t idx[] = {0,1,2,0,2,3};
  for (int i=0; i<6; i++) {
    cw_vertex2d v[4] = {0};
    for (int k=0; k<4; k++) {
      int j = i+(k>=2);
      v[k].pos = cw_v2((k==1 || k==2) ? cs.x : 0, y[j]*cs.y);
      v[k].color = rgba(.026f,.035f,.08f,a[j]);
    }
    cw_r2d_triangles((cw_texture){0},v,4,idx,6);
  }
  float u = cs.y/1080;
  static float time;
  time += cw_frame_dt();
  for (int i=1; i<=90; i++) {
    float t = i*.618034f+time*(.016f+.003f*(i%7));
    float life = t-floorf(t), r = (1+i%3)*u;
    float x = cs.x*((i*331%997)/997.f+.03f*cw_sin(time*.54f+i));
    float y0 = cs.y*(1-life);
    float f = cw_sin(CW_PI*life);
    cw_r2d_circle(cw_v2(x,y0),r*3,10,rgba(1,.28f,.04f,.13f*f));
    cw_r2d_line(cw_v2(x,y0),cw_v2(x+r*.6f,y0-r*1.6f),r,rgba(1,.63f,.21f,.85f*f));
  }
  title_mark(cs);
}

static void jewel(float x, float y, float w, float h, cw_color color) {
  cw_vec2 p[] = {cw_v2(x-w,y), cw_v2(x,y-h), cw_v2(x+w,y), cw_v2(x,y+h)};
  cw_r2d_polygon(p,4,color);
}

/* Narrow rails catch the light above the fill. Keep the length of the
 * coloured part proportional to the resource, even down to the last hit. */
static void bar(float x, float y, float w, float h, float k, cw_color c, cw_color back) {
  float r = h*.5f, u = h*.12f, fill = w*cw_clampf(k,0,1);
  cw_color gold = rgba(.94f,.74f,.44f,.95f), ink = rgba(.045f,.027f,.038f,.95f);
  cw_r2d_rect(cw_rect_make(x-u,y-2*u,w+2*u,h+4*u),ink);
  for (int side=-1; side<=1; side+=2) {
    float cap = side<0 ? x : x+w;
    jewel(cap,y+r,r+2*u,r+2*u,ink);
    jewel(cap,y+r,r,r,gold);
    jewel(cap,y+r,r*.63f,r*.63f,ink);
    cw_r2d_rect(cw_rect_make(x,y+r+side*(r+.6f*u)-u*.4f,w,.8f*u),gold);
  }
  cw_r2d_rect(cw_rect_make(x,y,w,h),back);
  if (fill>0) {
    cw_r2d_rect(cw_rect_make(x,y,fill,h),c);
    cw_r2d_rect(cw_rect_make(x,y+r,fill,r),rgba(.08f,.012f,.04f,.26f));
    cw_r2d_rect(cw_rect_make(x,y+u,fill,u),rgba(1,.94f,.73f,.48f));
    float glint = fminf(fill,1.3f*u);
    cw_r2d_rect(cw_rect_make(x+fill-glint,y,glint,h),rgba(1,.9f,.71f,.86f));
  }
}

static void hud_player(int i, float u, cw_vec2 cs) {
  const actor *p = &S.a[i];
  float hw = (300 + (float)(p->hp_max-100))*u, sw = (232 + (p->stamina_max-100))*u;
  float bs = 26*u, y = 22*u;
  char b[48];
  snprintf(b,sizeof b,"P%d",i+1);
  bool pair = S.a[1].used;
  float rad = pair ? fmaxf(25*u, measure(b,bs).width*.65f) : 23*u;
  float bx = i ? cs.x-36*u-fmaxf(hw,sw+140*u) : 44*u+rad*2;
  float x = bx-18*u-rad, cy = y+18*u;
  cw_color gold = rgba(1,.8f,.48f,1), ink = rgba(.048f,.04f,.07f,.96f);
  cw_r2d_circle(cw_v2(x,cy),rad+4*u,40,ink);
  cw_r2d_circle_lines(cw_v2(x,cy),rad,2*u,40,gold);
  cw_color seat = i ? rgba(1,.55f,.45f,1) : rgba(.48f,.97f,.88f,1);
  if (pair) {
    text(b,x,cy-measure(b,bs).height*.5f,bs,seat,CW_ALIGN_CENTER);
  } else {
    for (int j=0; j<12; j++) {
      float a = j*CW_TAU/12;
      jewel(x+rad*cw_cos(a),cy+rad*cw_sin(a),2*u,3*u,gold);
    }
    jewel(x,cy,15*u,28*u,gold);
    jewel(x,cy,12*u,22*u,ink);
    jewel(x,cy,8*u,16*u,seat);
    jewel(x,cy,3*u,10*u,rgba(1,1,.91f,1));
  }
  bool low = p->hp < p->hp_max / 4;
  float pulse = low ? 0.5f - 0.5f * cw_cos((float)S.tick * CW_TAU / 72.0f) : 0; /* low: a slow swell toward a lighter red (never a blink) */
  bar(bx, y, hw, 18 * u, (float)p->hp / (float)p->hp_max, rgba(.87f+.13f*pulse,.17f+.30f*pulse,.23f+.15f*pulse,1), rgba(0.25f, 0.05f, 0.06f, 0.85f));
  bar(bx, y + 26 * u, sw, 12 * u, p->stamina / p->stamina_max, rgba(.23f,.85f,.65f,1), rgba(0.06f, 0.2f, 0.08f, 0.85f));
  { /* the ember meter: full, the special is ready */
    bool full = p->meter >= 100;
    float glow = full ? 0.5f - 0.5f * cw_cos((float)S.tick * CW_TAU / 90.0f) : 0;
    bar(bx + sw + 18 * u, y + 26 * u, 120 * u, 12 * u, p->meter / 100, rgba(1, 0.55f + 0.25f * glow, 0.15f + 0.3f * glow, 1), rgba(0.22f, 0.1f, 0.03f, 0.85f));
    if (full && i == 0) cw_prompt_text(font, "{special}: ember strike", 0, cw_v2(bx + sw + 146 * u, y + 20 * u), bs, rgba(1, 0.85f, 0.55f, 1), CW_ALIGN_LEFT);
  }
  /* The tonic and the two wards of the keep. */
  float fy = y + 56 * u, iu = u * cw_text_drawn_size(font, bs) / bs;
  cw_vec2 vial = cw_v2(bx+12*iu,fy+14*iu);
  cw_r2d_circle(vial,14*iu,24,ink);
  cw_r2d_circle_lines(vial,11*iu,2*iu,24,gold);
  if (p->tonics) cw_r2d_circle(cw_v2(vial.x,vial.y+2*iu),7*iu,16,seat);
  cw_r2d_circle(cw_v2(vial.x-4*iu,vial.y-3*iu),2*iu,8,rgba(1,1,1,1));
  cw_r2d_rect(cw_rect_make(bx+8*iu,fy-4*iu,8*iu,9*iu),ink);
  cw_r2d_rect(cw_rect_make(bx+6*iu,fy-6*iu,12*iu,5*iu),gold);
  snprintf(b, sizeof b, "%d", p->tonics);
  cw_text_metrics tm = text(b, bx + 30 * iu, fy, bs, rgba(1, 1, 1, 1), CW_ALIGN_LEFT);
  float kx = bx + 30 * iu + tm.width + 24 * u;
  for (int k = 0; k < 2; k++) {
    bool have = (S.sv.keys >> k) & 1;
    cw_color kc = k == 0 ? rgba(1, 0.8f, 0.3f, have ? 1 : 0.48f) : rgba(0.75f, 0.55f, 1, have ? 1 : 0.48f);
    cw_r2d_circle(cw_v2(kx+9*iu,fy+7*iu),10*iu,16,ink);
    cw_r2d_circle_lines(cw_v2(kx+9*iu,fy+7*iu),7*iu,3*iu,16,kc);
    cw_r2d_rect(cw_rect_make(kx+6*iu,fy+14*iu,6*iu,16*iu),ink);
    cw_r2d_rect(cw_rect_make(kx+7*iu,fy+14*iu,4*iu,15*iu),kc);
    cw_r2d_rect(cw_rect_make(kx+10*iu,fy+23*iu,7*iu,4*iu),kc);
    kx += 30 * iu;
  }
  if (p->weapon == 1) text("STONEBREAKER", kx + 12 * u, fy, bs, rgba(1, 0.75f, 0.4f, 1), CW_ALIGN_LEFT);
  if (p->state == ST_DEAD && i > 0) text("back soon", bx, fy + 34 * u, bs, rgba(1, 0.6f, 0.5f, 1), CW_ALIGN_LEFT);
}

static void hud(void) {
  cw_vec2 cs = cw_r2d_canvas_size();
  float u = cs.y / 1080.0f, bs = 26 * u;
  cw_r2d_begin(NULL);
  if (tale_blocking()) { /* a scene: its subtitles and choices only */
    tale_draw(font);
    cw_r2d_end();
    return;
  }
  for (int i = 0; i < MAXP; i++) if (S.a[i].used) hud_player(i, u, cs);
  { /* Fade the join hint after the first minute of play. */
    float ja = .82f * cw_clampf((float)(3600 - S.sv.play_ticks) / 120.0f, 0, 1);
    if (!S.a[1].used && ja > 0.01f) cw_prompt_text(font, "{ui_accept}: a second player joins", -1, cw_v2(cs.x - 28 * u, 28 * u), bs, rgba(1, 1, 1, ja), CW_ALIGN_RIGHT); /* prompt-ok: the join press is the shell's */
  }
  /* the lock reticle: a diamond over the target */
  const actor *p = &S.a[0];
  if (p->target >= 0) {
    const actor *t = &S.a[p->target];
    float su, sv;
    if (view_screen((t3_vec3){ t->mv.position.x, t->mv.position.y + KIND[t->kind].height * 0.62f, t->mv.position.z }, &su, &sv)) {
      float x = su * cs.x, y = sv * cs.y, r = 12 * u;
      for (int k = 0; k < 4; k++) {
        float a = (float)k * CW_PI / 2;
        cw_r2d_circle(cw_v2(x + cw_cos(a) * r, y + cw_sin(a) * r), 3.2f * u, 8, rgba(1, 0.95f, 0.6f, 0.95f));
      }
      cw_r2d_circle(cw_v2(x, y), 4 * u, 10, rgba(1, 1, 1, 0.9f));
      if (!t->boss) bar(x - 40 * u, y - 46 * u, 80 * u, 7 * u, (float)t->hp / (float)t->hp_max, rgba(1, 0.35f, 0.3f, 1), rgba(0.2f, 0, 0, 0.8f));
    }
  }
  /* the boss: a name and a long bar along the bottom */
  if (S.boss >= 0) {
    const actor *b = &S.a[S.boss];
    float w = cs.x * 0.56f, x = (cs.x - w) / 2, y = cs.y - 84 * u;
    text(KIND[b->kind].name, x, y - 40 * u, 30 * u, rgba(1, 0.92f, 0.8f, 1), CW_ALIGN_LEFT);
    bar(x, y, w, 16 * u, (float)b->hp / (float)b->hp_max, rgba(0.95f, 0.45f, 0.15f, 1), rgba(0.2f, 0.06f, 0.02f, 0.85f));
  }
  /* what the lead player can use here */
  if (S.interact >= 0 && p->state == ST_MOVE) {
    const wobj *o = &g_obj[S.interact];
    const char *what = o->kind == OB_SHRINE ? "{use}: rest" : o->kind == OB_CHEST ? "{use}: open" : o->kind == OB_LEVER ? "{use}: pull" : o->kind == OB_GATE ? ((S.sv.keys & o->item) == o->item ? "{use}: unlock" : "the gate wants two keys") : "{use}: open";
    cw_prompt_text(font, what, 0, cw_v2(cs.x * 0.5f, cs.y * 0.7f), 30 * u, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
  /* a spared warden can be called */
  for (int k = K_THORN; k <= K_TIDE; k++)
    if (sim_assist_ready(k)) {
      cw_prompt_text(font, k == K_THORN ? "{use}: call the Thornwarden" : "{use}: call the Tidecaller", 0, cw_v2(cs.x * 0.5f, cs.y * 0.7f), 30 * u, rgba(0.85f, 1, 0.7f, 1), CW_ALIGN_CENTER);
      break;
    }
  /* the boss trials: the stage and the clock, then the result */
  if (S.ladder >= 0) {
    char b[96];
    int t = S.ladder_t / 60;
    snprintf(b, sizeof b, "BOSS TRIALS  %d / %d   %d:%02d", CW_MIN(S.ladder + 1, S.ladder_n), S.ladder_n, t / 60, t % 60);
    text(b, cs.x * 0.5f, 26 * u, 30 * u, rgba(1, 0.9f, 0.6f, 1), CW_ALIGN_CENTER);
    if (S.ladder_result) {
      text(S.ladder_result == 1 ? "TRIALS CLEARED" : "THE TRIALS END", cs.x * 0.5f, cs.y * 0.36f, 64 * u, rgba(1, 0.85f, 0.45f, 1), CW_ALIGN_CENTER);
      if (S.ladder_result == 1) {
        int best = S.sv.ladder_best ? S.sv.ladder_best / 60 : 0;
        snprintf(b, sizeof b, best ? "%d:%02d   best %d:%02d" : "%d:%02d", t / 60, t % 60, best / 60, best % 60);
        text(b, cs.x * 0.5f, cs.y * 0.36f + 80 * u, 30 * u, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
      }
    }
  }
  /* the first minute: the controls */
  if (S.sv.play_ticks < 60 * 50 && S.sv.rests == 0 && cw_shell_prompts_shown()) {
    cw_prompt_text(font, "{attack}: cut   {heavy}: heavy   {dodge}: roll   {guard}: guard, tap as it lands to parry   {lock}: lock on   {tonic}: drink", 0, cw_v2(cs.x * 0.5f, cs.y - 60 * u), bs, rgba(1, 1, 1, 0.85f), CW_ALIGN_CENTER);
  }
  /* banners: a region's name, an item found, a boss */
  if (S.banner_t > 0) {
    float a = cw_clampf((float)S.banner_t / 40.0f, 0, 1), y = cs.y * (.25f+.11f*(cw_text_scale()-1));
    char b[96];
    const char *line = S.banner_kind == 0 ? REGION_NAME[CW_CLAMP(S.banner_item, 0, RG_COUNT - 1)] : S.banner_kind == 1 ? sim_item_name(S.banner_item) : S.banner_kind == 2 ? "WARDEN FALLEN" : S.banner_kind == 4 ? KIND[S.banner_item].name : "LOCKED";
    cw_text_metrics title = measure(line, 48*u);
    float cx = cs.x*.5f, mid = y+title.height*.5f;
    float wing = fminf(cx*.95f,title.width*.5f+150*u);
    for (int side=-1; side<=1; side+=2) {
      cw_vertex2d strip[4] = {0};
      for (int k=0; k<4; k++) {
        bool outer = k==1 || k==2;
        strip[k].pos = cw_v2(cx+(outer ? side*wing : 0),mid+(k<2 ? -1 : 1)*(title.height*.5f+7*u));
        strip[k].color = rgba(.026f,.023f,.05f,outer ? 0 : .77f*a);
      }
      cw_r2d_triangles((cw_texture){0},strip,4,(uint32_t[]){0,1,2,0,2,3},6);
      float end = cx+side*(title.width*.5f+25*u);
      cw_color gold = rgba(1,.83f,.53f,a);
      jewel(end,mid,6*u,9*u,gold);
      cw_r2d_line(cw_v2(end,mid),cw_v2(cx+side*wing,mid),1.8f*u,gold);
    }
    y += text(line,cx,y,48*u,rgba(1,.91f,.72f,a),CW_ALIGN_CENTER).height;
    if (S.banner_kind == 2 && S.banner_item) { snprintf(b, sizeof b, "%s and a heart vessel", sim_item_name(S.banner_item)); text(b, cs.x * 0.5f, y + 6 * u, 30 * u, rgba(1, 1, 1, a), CW_ALIGN_CENTER); }
    if (S.banner_kind == 1 && S.banner_item == IT_MAUL) cw_prompt_text(font, "{swap}: change weapon   it breaks cracked stone", 0, cw_v2(cs.x * 0.5f, y + 8 * u), bs, rgba(1, 1, 1, a), CW_ALIGN_CENTER);
    if (S.banner_kind == 3) text("the gate wants the Sun Key and the Moon Key", cs.x * 0.5f, y + 6 * u, 30 * u, rgba(1, 1, 1, a), CW_ALIGN_CENTER);
  }
  { /* the flash check's control only (ADV_STROBE_CONTROL, development): a white wash over the screen at 10 Hz, the
     * strobe the check must catch */
    static int strobe = -1;
    if (strobe < 0) strobe = getenv("ADV_STROBE_CONTROL") != NULL;
    if (strobe && (S.tick / 3) % 2) cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), rgba(1, 1, 1, 0.6f));
  }
  tale_draw(font); /* barks over play */
  if (S.state == GS_FALLEN) {
    float a = cw_clampf((float)S.state_t / 60.0f, 0, 0.75f);
    cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), rgba(0.1f, 0.02f, 0.03f, a));
    text("FALLEN", cs.x * 0.5f, cs.y * 0.4f, 80 * u, rgba(1, 0.35f, 0.3f, 1), CW_ALIGN_CENTER);
    text("you wake at the last shrine you rested at", cs.x * 0.5f, cs.y * 0.4f + 96 * u, 30 * u, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
  if (S.state == GS_WON) {
    float a = cw_clampf((float)S.state_t / 120.0f, 0, 0.6f);
    cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), rgba(0.05f, 0.03f, 0.0f, a));
    text(tale_ending() == 2 ? "THE FIRE GOES OUT" : tale_ending() == 1 ? "THE NEW KEEPER" : "THE EMBER KING HAS FALLEN", cs.x * 0.5f, cs.y * 0.38f, 64 * u, rgba(1, 0.85f, 0.45f, 1), CW_ALIGN_CENTER);
    char b[96];
    snprintf(b, sizeof b, "%d foes   %d falls   %d minutes", S.kills, S.sv.deaths, S.sv.play_ticks / 3600);
    text(b, cs.x * 0.5f, cs.y * 0.38f + 84 * u, 30 * u, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
  }
  cw_r2d_end();
}

/* ── frame ──────────────────────────────────────────────────────────── */
static void render(void *u, double alpha) {
  (void)u;
  /* the game binds no keys (every host maps the keyboard to pad 0): a raw key outside a host's keymap, or the mouse in
   * play, draws the pad's glyphs (common/pad_prompts.h) */
  pad_prompts_seats(MAXP, pad_prompts_playing());
  cw_shell_screen sc = cw_shell_screen_now();
  g_fx_level = CW_MAX(0, cw_gfx_effective(CW_GFX_EFFECTS) - 1);
  if (G.built) {
    static float t;
    t += cw_frame_dt();
    int w, h;
    cw_window_size(&w, &h);
    float focus;
    view_camera(G.camera, (float)alpha, (float)w / (float)h);
    {
      cw_dir_camera dc;
      bool on = tale_camera(&dc, &focus);
      if (on) { cw_node3d_set_position(G.camera, dc.pos); cw_node3d_look_at(G.camera, dc.look, (t3_vec3){ 0, 1, 0 }); }
      cw_node_set(G.camera, "fov", cw_val_float(on ? dc.fov : G.cam_fov));
      if (cw_voice_is_playing(music)) cw_voice_set_volume(music, 0.5f * tale_music_duck());
    }
#ifdef ADV_AUTOPILOT
    if (GCAM.on) {
      focus = 0;
      GCAM.x += GCAM.vx, GCAM.z += GCAM.vz;
      t3_vec3 cp = { GCAM.x, GCAM.y, GCAM.z };
      cw_node3d_set_position(G.camera, cp);
      float pa = GCAM.pitch * CW_PI / 180, ya = GCAM.yaw * CW_PI / 180;
      if (GCAM.pitch <= -89.5f) cw_node3d_set_rotation(G.camera, (t3_vec3){ -CW_PI / 2, 0, 0 }); /* straight down, screen up -z */
      else cw_node3d_look_at(G.camera, (t3_vec3){ cp.x - sinf(ya) * cosf(pa), cp.y + sinf(pa), cp.z - cosf(ya) * cosf(pa) }, (t3_vec3){ 0, 1, 0 });
    }
#endif
    if (sc == CW_SHELL_TITLE || (front_menu && (sc == CW_SHELL_JOIN || sc == CW_SHELL_SETTINGS))) {
      focus = 0;
      world_page(60,156,RG_KEEP);
      /* Trace a slow oval through the arcade. Follow the slope so the
       * throne stays centred between the menu and the button prompts. */
      float drift = cw_sin(t*.18f), travel = 3.4f*cw_cos(t*.18f);
      cw_node3d_set_position(G.camera, (t3_vec3){60.3f+.64f*drift+.075f*travel, 28.7f-.12f*travel, 156+travel});
      cw_node3d_look_at(G.camera, (t3_vec3){55,51,91}, (t3_vec3){0,1,0});
      cw_node_set(G.camera,"fov",cw_val_float(47));
    }
    world_portrait_focus(focus);
    view_lod(G.camera, h);
    t3_vec3 p = cw_node3d_position(G.camera);
    if (G.cam_n >= 2 && S.tick > 2 && S.state == GS_PLAY) {
      float jx = p.x - 2 * G.cam_p[0].x + G.cam_p[1].x, jy = p.y - 2 * G.cam_p[0].y + G.cam_p[1].y, jz = p.z - 2 * G.cam_p[0].z + G.cam_p[1].z;
      if (jx * jx + jy * jy + jz * jz > 0.05f * 0.05f) G.cam_jerks++;
    }
    G.cam_p[1] = G.cam_p[0], G.cam_p[0] = p, G.cam_n++;
    world_colour(p.x, p.y, p.z, cw_frame_dt());
    world_flora_lod(p.x, p.y, p.z);
    { /* ADV_TREE_DRAWN_CHECK=<n>: every n frames, the shown trees' feet against the land as drawn (the grounding check) */
      static int every = -1, frame;
      if (every < 0) every = getenv("ADV_TREE_DRAWN_CHECK") ? atoi(getenv("ADV_TREE_DRAWN_CHECK")) : 0;
      if (every > 0 && ++frame % every == 0) {
        extern int world_tree_drawn_check(int *shown, float *worst);
        int shown;
        float worst;
        int off = world_tree_drawn_check(&shown, &worst);
        fprintf(stderr, "adv-trees-drawn frame=%d x=%d z=%d shown=%d floating=%d worst_cm=%d\n", frame, (int)p.x, (int)p.z, shown, off, (int)(worst * 100));
      }
    }
    world_wind(t);
    world_sky(p, t);
    double t0 = wall_s();
    view_sync((float)alpha);
    fx_events();
    { /* ADV_FX_LOG=1 (the flash check): the frame each blow, stagger and roar shows on */
      static int log = -1, frame;
      if (log < 0) log = getenv("ADV_FX_LOG") != NULL;
      frame++;
      for (int k = 0; log && k < S.ev_n; k++) {
        int kd = S.ev[k].kind;
        if (kd == EV_HIT || kd == EV_CRIT || kd == EV_STAGGER || kd == EV_ROAR || kd == EV_DOWN || kd == EV_SHOCK || kd == EV_GUARD_BREAK || kd == EV_KILL)
          fprintf(stderr, "adv-fx frame=%d tick=%u kind=%d\n", frame, S.tick, kd);
      }
    }
    if (sc == CW_SHELL_PLAY) fx_tick(t);
    G.t_view += (wall_s() - t0) * 1000;
  }
  bool show = !cw_test_env("ADV_NO_HUD") && !g_hide_hud; /* (cw_test_env: a cart host delivers it at frame 2) */
  if (show && G.in_match && cw_shell_hud_shown()) hud();
  cw_quality_auto_measure(sc == CW_SHELL_PLAY);
  double now = wall_s();
  if (G.t_last > 0) G.t_frame += (now - G.t_last) * 1000;
  G.t_last = now, G.t_n++;
  if (getenv("ADV_BENCH") && sc == CW_SHELL_PLAY) {
    static int n;
    static double g_sum, g_max; /* each frame's GPU total over the window (one frame alone is not the window) */
    float gpu = cw_pipeline_gpu_ms(cw_pipeline_of(cw_scene_app_tree()));
    g_sum += gpu;
    if (gpu > g_max) g_max = gpu;
    if (++n % 120 == 0) {
      cw_render3d_stats rs;
      cw_render3d_get_stats(cw_scene_app_tree(), &rs);
      fprintf(stderr, "bench frame_ms=%.2f sim_ms=%.2f view_ms=%.2f tick=%d region=%d foes=%d rigs=%d draws=%d tris=%d boss_hp=%d\n", G.t_frame / G.t_n, G.t_sim / G.t_n,
              G.t_view / G.t_n, (int)S.tick, S.region, G.foes_live, G.rigs, rs.draw_calls, rs.triangles, G.boss_hp);
      cw_terrain_stats ts;
      cw_terrain_get_stats(world_terrain(), &ts);
      fprintf(stderr, "bench_terrain patches=%d far=%d culled=%d scatter_inst=%d scatter_draws=%d select_ms=%.2f scatter_ms=%.2f upload_ms=%.2f\n", ts.patches, ts.patches_far, ts.patches_culled, ts.scatter_instances, ts.scatter_draws, ts.select_ms, ts.scatter_ms, ts.upload_ms);
      const cw_pass_stat *pst;
      int np = cw_pipeline_pass_stats(cw_pipeline_of(cw_scene_app_tree()), &pst);
      fprintf(stderr, "bench_passes gpu_total=%.2f gpu_mean=%.2f gpu_max=%.2f", cw_pipeline_gpu_ms(cw_pipeline_of(cw_scene_app_tree())), g_sum / 120, g_max);
      g_sum = g_max = 0;
      for (int k = 0; k < np; k++)
        if (pst[k].gpu_ms_avg > 0.005f || pst[k].cpu_ms_avg > 0.3f) fprintf(stderr, " %s=%.2f/%.2f/%.2f%s", pst[k].name, pst[k].gpu_ms_avg, pst[k].cpu_ms_avg, pst[k].gpu_ms, pst[k].ran ? "" : "~");
      fprintf(stderr, "\n");
      fflush(stderr);
      G.t_sim = G.t_view = G.t_frame = 0, G.t_n = 0;
    }
  }
  { /* a state the program table lacks: each one on its own short log line, once (a long list is cut short in some hosts' logs) */
    static char seen[8192];
    const char *m = cw_pipeline_missing_states(cw_scene_app_tree());
    if (m && *m) {
      char line[256];
      for (const char *p = m; *p;) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n && n < sizeof line - 2) {
          memcpy(line, p, n), line[n] = 0;
          char key[260];
          snprintf(key, sizeof key, "|%s|", line);
          if (!strstr(seen, key) && strlen(seen) + strlen(key) < sizeof seen) strcat(seen, key), cw_warn("emberthrone: missing program state %s", line);
        }
        p += n + (e ? 1 : 0);
      }
    }
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Ember Throne", .width = 1280, .height = 720, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update, .render = render };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
