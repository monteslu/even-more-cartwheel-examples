/* Erosion: a port of mrdoob's Erosion (MIT; see CREDITS and port.h) extended into a game: a polished steel ball
 * rolled against the clock round slot canyons of cross-bedded sandstone, grown by his code from seeds of our own.
 *
 *   the title    the shell's title over the walk: the camera low behind the ball rolling the course at a walker's
 *                pace (his walk, on our canyon)
 *   the course   Play opens the course list (left and right, a run's best time beside each; south rolls): the
 *                course's canyon is made if it is not the one showing
 *   the run      the ball on the start line, a count of three, then the clock until it has come all the way round
 *                the loop to the line again, through every checkpoint in turn (the lines across the slot); north puts
 *                it back at the last one, back at the start; the finish card, the best time a course
 *   the course   its ground (course.c): rises and dips, kickers the ball flies off, banked bends, chutes that take it
 *                faster than the stick can, quicksand that drags; a ball fallen into a sinkhole or a trench is taken
 *                back to the last checkpoint (the picture dims over a third of a second and comes back on it, the
 *                clock running on); a stone that falls on it knocks it aside; a hard landing or a stone thuds through
 *                the pad, never the camera
 *
 * erosion_auto: the game's own bot rolls the first course again and again (hosts that send no input, the look
 * checks). Debug commands: "walk <s> [hold]" (the walk from that time, his ?t=, on the title), "course <file>" (another
 * canyon, canyon.bin his own for the port's look checks), "place <metres>" (the ball that far round the course),
 * "launch <metres> <speed> [u]" (there, rolling on), "features" (the course's ground as the cart reads it), "marks
 * [raise]" and "marksinfo" (the marks on the sand laid again, and as built), "rockwarn <s>" (a stone's warning, the
 * check's control), "botfall 1" (the auto cart's bot into the holes, the falls' flash check). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "port.h"
#include "../../common/pad_prompts.h"

#ifdef EROSION_AUTOPILOT
#define AUTO 1
#else
#define AUTO 0
#endif
#define TPS 60
#define CHECKPOINTS 5

static const course COURSES[COURSE_COUNT] = {
  { "Ember Slot", "course-303.bin" },
  { "Copper Narrows", "course-808.bin" },
  { "Saltlight Gorge", "course-777.bin" },
};

typedef struct save_data {
  int32_t best[8]; /* a course's best time, ticks (0: none yet) */
} save_data;

enum { SCREEN_TITLE, SCREEN_SELECT, SCREEN_LOAD, SCREEN_COUNT, SCREEN_RUN, SCREEN_DONE };

static struct {
  bool built, hold, in_game, new_best;
  int screen, course, shown, pick, best_shown;
  const char *loaded_path, *want_path;
  cw_action roll[4], look[4], brake, restart, back_cp;
  world_view view;
  /* the run */
  int tick, count, clock, next_cp, done_t, knocks, lands, falls;
  float progress, last_t, cp_flash;
  float fall;      /* s since the ball fell in (0: it has not) */
  bool fall_moved; /* (it has been taken back) */
  float fell_note; /* the note that it was taken back, fading */
  int split[CHECKPOINTS + 1];
  float attract;
  /* debug fields */
  int32_t d_mode, d_tris, d_screen, d_clock, d_cp, d_course, d_air, d_falls, d_rock, d_hits, d_warned, d_lands, d_ahead_kind;
  float d_tour, d_cam[3], d_ball[3], d_progress, d_speed, d_air_last, d_shadow, d_quick, d_chute, d_vel[3], d_ahead[3], d_u, d_veil, d_d, d_lift;
} G;

static cw_font font;
#if AUTO
static bool bot_falls; /* "botfall 1" (the auto cart): the bot rolls into the holes, not round them (the falls' flash check) */
#endif

static float course_start(void) { return walk_start_t(); }

/* ── the course's canyon ── */
static bool build_step(void) {
  if (G.built) return true;
  int done, total;
  if (!world_build_step(cw_tree_root(cw_scene_app_tree()), &done, &total)) {
    cw_loading_set(done, total, CW_LOAD_MESHES);
    return false;
  }
  G.built = true;
  G.loaded_path = G.want_path;
  walk_init(G.attract);
  fx_reset_trail();
  if (!sound_ready()) sound_build();
  else sound_course();
  return true;
}

static void load_course(const char *path) {
  if (G.loaded_path && !strcmp(G.loaded_path, path) && G.built) return;
  world_unload();
  G.built = false;
  G.want_path = path;
  world_set_course(path);
}

/* ── the run ── */
static void begin_run(void) {
  walk_place(course_start(), true);
  G.screen = SCREEN_COUNT;
  G.count = TPS * 3, G.tick = 0, G.clock = 0, G.next_cp = 1, G.done_t = 0, G.new_best = false;
  G.progress = 0, G.last_t = course_start(), G.cp_flash = 0;
  G.fall = 0, G.fall_moved = false, G.fell_note = 0, G.falls = 0;
  memset(G.split, 0, sizeof G.split);
  course_reset();
  fx_reset_trail();
  fx_markers(course_start(), CHECKPOINTS);
}

/* back on the last checkpoint passed (the start line before the first); snap: the camera there at once (a fall,
 * under the dimmed picture) */
static void to_checkpoint_at(bool snap) {
  float d = A.length * (float)(G.next_cp - 1) / CHECKPOINTS;
  walk_place(ero_wrap(course_start() + d), snap);
  G.progress = d, G.last_t = ero_wrap(course_start() + d);
  fx_reset_trail();
}
static void to_checkpoint(void) { to_checkpoint_at(false); }

/* the fall: the picture dims over FALL_DIM s, the ball is taken back at FALL_MOVE, the picture comes back by FALL_END */
#define FALL_DIM 0.35f
#define FALL_MOVE 0.5f
#define FALL_END 1.05f
static float veil(void) {
  if (G.fall <= 0) return 0;
  float in = G.fall / FALL_DIM, out = (FALL_END - G.fall) / (FALL_END - FALL_MOVE);
  float a = fminf(1, fminf(in, out));
  a = fmaxf(0, a);
  return a * a * (3 - 2 * a);
}

static void start(int players, void *u) {
  (void)players, (void)u;
  G.in_game = true;
  G.screen = AUTO ? SCREEN_LOAD : SCREEN_SELECT;
  G.pick = G.course;
}
static void quit_to_title(void *u) {
  (void)u;
  G.in_game = false;
  G.screen = SCREEN_TITLE;
  walk_init(walk_tour_time());
}
static void draw_background(cw_shell_screen s, cw_vec2 canvas, void *u) { (void)s, (void)canvas, (void)u; } /* the canyon shows through */

static const char *const PAUSE_ITEMS[2] = { "Restart run", "Choose course" };
static void pause_item(int index, void *u) {
  (void)u;
  if (!G.in_game) return;
  if (index == 0 && G.built && G.screen >= SCREEN_COUNT) begin_run();
  if (index == 1) G.screen = SCREEN_SELECT, G.pick = G.course;
}

static bool warmup(void *u) {
  (void)u;
  /* (the reflections' captures need frames of the scene's own pipeline, which the engine's loading screen does not
   * run: the warm-up ends when only they are left, and the frames after it make them under a page that continues the
   * loading screen, bake_page()) */
  return build_step() || world_baking();
}

/* ── debug ── */
static void cmd_walk(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "usage: walk <seconds> [hold]"); return; }
  G.attract = (float)atof(argv[1]);
  G.hold = argc > 2 && atoi(argv[2]);
  G.in_game = false, G.screen = SCREEN_TITLE;
  walk_init(G.attract);
  fx_reset_trail();
  post_snap();
  cw_reply_printf(r, "{\"walk\":%.2f,\"hold\":%d}", G.attract, G.hold);
}
static void cmd_course(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "usage: course <file>"); return; }
  static char path[64];
  snprintf(path, sizeof path, "%s", argv[1]);
  load_course(path);
  cw_reply_printf(r, "{\"course\":\"%s\"}", path);
}
/* "launch <metres> <speed> [u]": the ball that far round the course on the safe line (or at `u` across the canyon), rolling
 * on along the canyon at `speed` m/s, the run going (the course's checks) */
static void cmd_launch(int argc, const char **argv, cw_reply *r) {
  if (argc < 3 || !G.built) { cw_reply_error(r, "usage: launch <metres round the course> <speed> [across]"); return; }
  float d = (float)atof(argv[1]), speed = (float)atof(argv[2]), t = ero_wrap(course_start() + d);
  walk_place(t, true);
  if (argc > 3) {
    cpt c;
    ero_centre(t, &c);
    float off = (float)atof(argv[3]) - ero_safe(t);
    walk_shift(c.nx * off, c.nz * off);
  }
  cpt c;
  ero_centre(t, &c);
  walk_kick(c.tx * speed, 0, c.tz * speed, 0);
  G.progress = d, G.last_t = t;
  G.next_cp = 1;
  while (G.next_cp <= CHECKPOINTS && d >= A.length * (float)G.next_cp / CHECKPOINTS) G.next_cp++;
  G.fall = 0, G.fall_moved = false;
  if (G.screen < SCREEN_RUN || G.screen == SCREEN_DONE) G.screen = SCREEN_RUN;
  fx_reset_trail();
  cw_reply_printf(r, "{\"launched\":%.2f,\"speed\":%.2f}", d, speed);
}
/* "features": the course's ground, as the cart reads it: kind, metres round from the start line, across, size */
static void cmd_features(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  static char buf[4096];
  int n = snprintf(buf, sizeof buf, "{\"length\":%.2f,\"start\":%.3f,\"features\":[", A.length, course_start());
  for (int i = 0; i < course_feature_count() && n < (int)sizeof buf - 80; i++) {
    int kind;
    float t, u, size;
    course_feature(i, &kind, &t, &u, &size);
    const float *a = A.features + i * 8 + 3;
    n += snprintf(buf + n, sizeof buf - (size_t)n, "%s[%d,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f]", i ? "," : "", kind, ero_wrap(t - course_start()), u, a[0], a[1], a[2], a[3], a[4], ero_safe(t));
  }
  snprintf(buf + n, sizeof buf - (size_t)n, "]}");
  cw_reply_printf(r, "%s", buf);
}
/* "marks [raise]": the course's marks laid again (`raise` m higher: the grounding check's control); the most any is off
 * the ground */
static void cmd_marks(int argc, const char **argv, cw_reply *r) {
  course_set_raise(argc > 1 ? (float)atof(argv[1]) : 0);
  course_unload();
  course_build_again();
  cw_reply_printf(r, "{\"worst\":%.4f}", course_worst_lift());
}
/* "rockwarn <seconds>": how long a falling stone's shadow shows before it falls (the hazards check's control) */
static void cmd_rockwarn(int argc, const char **argv, cw_reply *r) {
  if (argc < 2) { cw_reply_error(r, "usage: rockwarn <seconds>"); return; }
  course_set_warn((float)atof(argv[1]));
  cw_reply_printf(r, "{\"rockwarn\":%.2f}", atof(argv[1]));
}
static void cmd_marksinfo(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  static char buf[4096];
  course_marks_info(buf, sizeof buf);
  cw_reply_printf(r, "%s", buf);
}
#if AUTO
static void cmd_botfall(int argc, const char **argv, cw_reply *r) {
  bot_falls = argc > 1 && atoi(argv[1]);
  cw_reply_printf(r, "{\"botfall\":%d}", bot_falls);
}
#endif
static void cmd_place(int argc, const char **argv, cw_reply *r) {
  if (argc < 2 || !G.built) { cw_reply_error(r, "usage: place <metres round the course>"); return; }
  float d = (float)atof(argv[1]);
  walk_place(ero_wrap(course_start() + d), false);
  G.progress = d, G.last_t = ero_wrap(course_start() + d);
  while (G.next_cp <= CHECKPOINTS && d >= A.length * (float)G.next_cp / CHECKPOINTS) G.next_cp++;
  if (G.screen < SCREEN_RUN) G.screen = SCREEN_RUN;
  cw_reply_printf(r, "{\"placed\":%.2f}", d);
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  const char *rn[4] = { "roll_left", "roll_right", "roll_up", "roll_down" }, *ln[4] = { "look_left", "look_right", "look_up", "look_down" };
  for (int i = 0; i < 4; i++) G.roll[i] = cw_action_find(rn[i]), G.look[i] = cw_action_find(ln[i]);
  G.brake = cw_action_find("brake"), G.restart = cw_action_find("restart"), G.back_cp = cw_action_find("checkpoint");
  G.attract = getenv("EROSION_T") ? (float)atof(getenv("EROSION_T")) : 0;
  G.hold = getenv("EROSION_PAUSE") && atoi(getenv("EROSION_PAUSE"));
  G.want_path = COURSES[0].file;
  world_set_course(G.want_path);
  cw_shell_init(&(cw_shell_desc){ .title = "EROSION", .subtitle = "a steel ball round the slot canyons", .max_players = 1, .game_save_size = sizeof(save_data),
                                  .game_save_version = 2, .start = start, .quit = quit_to_title, .draw_background = draw_background,
                                  .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item, .prompts_setting = true });
  font = cw_ui_font_sans();
  cw_prompt_set_font(font);
  hud_init(font);
  cw_quality_full_resolution(true);
  post_install(cw_scene_app_tree());
  cw_debug_i32("walk.mode", &G.d_mode);
  cw_debug_f32("walk.time", &G.d_tour);
  cw_debug_field("cam.pos", G.d_cam, CW_DBG_F32, 3);
  cw_debug_field("ball.pos", G.d_ball, CW_DBG_F32, 3);
  cw_debug_f32("ball.speed", &G.d_speed);
  cw_debug_i32("view.triangles", &G.d_tris);
  cw_debug_i32("game.screen", &G.d_screen);
  cw_debug_i32("game.clock", &G.d_clock);
  cw_debug_i32("game.checkpoint", &G.d_cp);
  cw_debug_i32("game.course", &G.d_course);
  cw_debug_f32("game.progress", &G.d_progress);
  cw_debug_command("walk", "walk <seconds> [hold]: the walk from that time (his ?t=) on the title, held there with hold 1", cmd_walk);
  cw_debug_command("course", "course <file>: another canyon (canyon.bin: his own, for the port's look checks)", cmd_course);
  cw_debug_command("place", "place <metres>: the ball that far round the course, the run going", cmd_place);
  cw_debug_command("launch", "launch <metres> <speed> [u]: the ball that far round on the safe line (or at u across the canyon), rolling on at speed", cmd_launch);
  cw_debug_command("features", "features: the course's ground: kind (1 sinkhole, 2 trench, 3 kicker, 4 quicksand, 5 chute, 6 bank, 7 rockfall), metres from the start, across, size", cmd_features);
  cw_debug_command("marks", "marks [raise]: the course's marks laid again (raise m higher: the grounding control); the most any is off the ground", cmd_marks);
#if AUTO
  cw_debug_command("botfall", "botfall 1: the bot rolls into the sinkholes and trenches (the falls' flash check)", cmd_botfall);
#endif
  cw_debug_command("marksinfo", "marksinfo: the course's marks as built (a check of them)", cmd_marksinfo);
  cw_debug_command("rockwarn", "rockwarn <seconds>: how long a falling stone's shadow shows before it falls (the check's control: 0)", cmd_rockwarn);
  cw_debug_i32("ball.air", &G.d_air);
  cw_debug_f32("ball.air_last", &G.d_air_last);
  cw_debug_i32("ball.lands", &G.d_lands);
  cw_debug_field("ball.vel", G.d_vel, CW_DBG_F32, 3);
  cw_debug_f32("ball.u", &G.d_u);
  cw_debug_f32("ball.d", &G.d_d);
  cw_debug_f32("ball.lift", &G.d_lift);
  cw_debug_f32("ball.quick", &G.d_quick);
  cw_debug_f32("ball.chute", &G.d_chute);
  cw_debug_i32("game.falls", &G.d_falls);
  cw_debug_f32("game.veil", &G.d_veil);
  cw_debug_i32("hazard.rock", &G.d_rock);
  cw_debug_f32("hazard.shadow", &G.d_shadow);
  cw_debug_i32("hazard.hits", &G.d_hits);
  cw_debug_i32("hazard.warned", &G.d_warned);
  cw_debug_field("course.ahead", G.d_ahead, CW_DBG_F32, 3);
  cw_debug_i32("course.ahead_kind", &G.d_ahead_kind);
#if AUTO
  cw_shell_start(1);
#endif
}

/* ── input ── */
#if AUTO
/* the bot: rolls towards the walk's line a few metres ahead, easing off in the bends */

static void bot(walk_input *in) {
  float ahead[3];
  walk_line_ahead(2.5f, ahead);
  if (bot_falls) {
    float u, t = ero_locate(G.view.ball[0], G.view.ball[2], walk_ball_t(), &u, NULL), ah, ac, sz;
    int kind;
    if (course_ahead(t, u, 12, &ah, &ac, &sz, &kind) && (kind == FEAT_PIT || kind == FEAT_TRENCH)) {
      cpt c;
      float tt = ero_wrap(t + fmaxf(ah, 0) + sz);
      ero_centre(tt, &c);
      ahead[0] = c.x + c.nx * (u + ac), ahead[2] = c.z + c.nz * (u + ac);
    }
  }
  float dx = ahead[0] - G.view.ball[0], dz = ahead[2] - G.view.ball[2], l = sqrtf(dx * dx + dz * dz);
  if (l < 0.01f) return;
  dx /= l, dz /= l;
  /* (its speed across the way to the aim taken off too, so it settles on the line instead of swinging across it) */
  float nx = -dz, nz = dx, across = G.view.vel[0] * nx + G.view.vel[2] * nz;
  dx -= nx * across * 0.35f, dz -= nz * across * 0.35f;
  l = sqrtf(dx * dx + dz * dz);
  if (l < 0.01f) return;
  dx /= l, dz /= l;
  float yaw = walk_yaw(), fx = -sinf(yaw), fz = cosf(yaw);
  /* forward (fx, fz), right (-fz, fx) */
  in->y = dx * fx + dz * fz, in->x = dx * -fz + dz * fx;
  float k = G.view.speed > 4.2f ? 0.55f : 1;
  in->x *= k, in->y *= k;
}
#endif

static void read_input(walk_input *in, bool play) {
  memset(in, 0, sizeof *in);
  if (!play || G.fall > 0) return;
#if AUTO
  bot(in);
#else
  cw_vec2 m = cw_input_vector(0, G.roll[0], G.roll[1], G.roll[2], G.roll[3], CW_DEADZONE_SCALED_RADIAL, 0.15f);
  cw_vec2 lk = cw_input_vector(0, G.look[0], G.look[1], G.look[2], G.look[3], CW_DEADZONE_SCALED_RADIAL, 0.15f);
  in->x = m.x, in->y = -m.y, in->look_x = lk.x, in->look_y = lk.y;
  in->brake = cw_action_pressed(0, G.brake);
#endif
}

/* how far round the course the ball has come since the start line (backwards counts against it) */
static void follow_progress(void) {
  float t = walk_ball_t(), d = t - G.last_t;
  if (d > A.length / 2) d -= A.length;
  if (d < -A.length / 2) d += A.length;
  G.progress += d, G.last_t = t;
}

static void run_tick(float dt, bool play) {
  save_data *sd = cw_shell_game_save();
  if (G.screen == SCREEN_SELECT && play) {
    if (cw_action_just_pressed(0, cw_action_find("ui_left"))) G.pick = (G.pick + COURSE_COUNT - 1) % COURSE_COUNT;
    if (cw_action_just_pressed(0, cw_action_find("ui_right"))) G.pick = (G.pick + 1) % COURSE_COUNT;
    if (cw_action_just_pressed(0, cw_action_find("ui_accept"))) G.course = G.pick, G.screen = SCREEN_LOAD;
    if (cw_action_just_pressed(0, cw_action_find("ui_back"))) cw_shell_to_title(), quit_to_title(NULL);
  }
  if (G.screen == SCREEN_LOAD) {
    load_course(COURSES[G.course].file);
    if (G.built) begin_run();
    return;
  }
  walk_input in;
  read_input(&in, play && (G.screen == SCREEN_RUN || G.screen == SCREEN_DONE));
  if (G.screen == SCREEN_COUNT && play && --G.count <= 0) G.screen = SCREEN_RUN;
#if !AUTO
  if (play && G.screen >= SCREEN_COUNT && cw_action_just_pressed(0, G.restart)) { begin_run(); return; }
  if (play && G.screen == SCREEN_RUN && cw_action_just_pressed(0, G.back_cp)) to_checkpoint();
  if (play && G.screen == SCREEN_DONE && G.done_t > TPS && cw_action_just_pressed(0, G.brake)) { begin_run(); return; }
#endif
  walk_update(play ? dt : 0, &in, G.screen == SCREEN_SELECT, &G.view);
  if (!play) return;
  course_events ev;
  course_frame(&G.view, dt, G.screen == SCREEN_RUN && G.fall <= 0, &ev);
  if (ev.hit) cw_input_rumble(0, 0.9f, 0.5f, 260);
  /* a landing from the air: a thud through the pad as hard as it came down (never the camera) */
  if (G.view.lands != G.lands) {
    G.lands = G.view.lands;
    if (G.view.land_speed > 1.5f) {
      float k = fminf(1, (G.view.land_speed - 1.5f) / 4);
      cw_input_rumble(0, 0.3f + 0.6f * k, 0.1f + 0.3f * k, 90 + (int)(140 * k));
      if (G.view.land_speed > 3) { float at[3] = { G.view.ball[0], G.view.ball[1] - BALL_RADIUS, G.view.ball[2] }; fx_burst(at, 6, 0.7f); }
    }
  }
  /* fallen in: dimmed, taken back to the last checkpoint, shown again; the clock runs on */
  if (G.screen == SCREEN_RUN) {
    float u;
    float t = ero_locate(G.view.ball[0], G.view.ball[2], walk_ball_t(), &u, NULL);
    if (G.fall <= 0 && course_fallen(t, u, G.view.ball[1])) {
      G.fall = 1e-4f, G.fall_moved = false, G.falls++;
      sound_event(SOUND_FALL, 1, G.view.ball);
      cw_input_rumble(0, 0.5f, 0.2f, 220);
    }
  }
  if (G.fall > 0) {
    G.fall += dt;
    if (!G.fall_moved && G.fall >= FALL_MOVE) to_checkpoint_at(true), G.fall_moved = true, G.fell_note = 1;
    if (G.fall >= FALL_END) G.fall = 0;
  }
  G.fell_note = fmaxf(0, G.fell_note - dt * 0.45f);
  if (G.screen == SCREEN_RUN) {
    G.clock++;
    follow_progress();
    if (G.next_cp <= CHECKPOINTS && G.progress >= A.length * (float)G.next_cp / CHECKPOINTS) {
      G.split[G.next_cp] = G.clock;
      G.next_cp++;
      G.cp_flash = 1;
      if (G.next_cp > CHECKPOINTS) {
        G.screen = SCREEN_DONE;
        int c = G.course;
        G.new_best = !sd->best[c] || G.clock < sd->best[c];
        if (G.new_best) sd->best[c] = G.clock;
        G.best_shown = sd->best[c];
        cw_shell_save_commit();
      }
    }
  }
  if (G.screen == SCREEN_DONE) {
    G.done_t++;
#if AUTO
    if (G.done_t > TPS * 4) begin_run();
#endif
  }
  G.cp_flash = fmaxf(0, G.cp_flash - dt * 0.8f);
  /* a knock on the rock: the pad, never the camera */
  if (G.view.knocks != G.knocks) {
    G.knocks = G.view.knocks;
    float k = fminf(1, G.view.knock_speed / 3);
    cw_input_rumble(0, 0.2f + 0.6f * k, 0.15f + 0.4f * k, 80 + (int)(120 * k));
  }
}

/* the course's reflections being baked before the title first shows: a page like the engine's loading screen (its
 * dark page, its thin bar and its stage), drawn over the frames that make them */
static void bake_page(void) {
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = true, .clear_color = cw_rgba(0.063f, 0.075f, 0.102f, 1) });
  cw_vec2 cs = cw_r2d_canvas_size();
  float s = cs.y / 540.0f, bw = fminf(cs.x * 0.6f, 420 * s), x = (cs.x - bw) * 0.5f, y = cs.y * 0.5f, frac = world_bake_progress();
  cw_r2d_rect(cw_rect_make(x, y, bw, 6 * s), cw_rgba(0.165f, 0.188f, 0.271f, 1));
  cw_r2d_rect(cw_rect_make(x, y, bw * frac, 6 * s), cw_rgba(1, 0.698f, 0.243f, 1));
  char label[64];
  snprintf(label, sizeof label, "Building the scene\xe2\x80\xa6 %d%%", (int)(frac * 100));
  cw_r2d_text(cw_ui_font_sans(), label, cw_v2(x, y + 14 * s), &(cw_text_style){ .size = 16 * s, .color = cw_rgba(0.604f, 0.631f, 0.714f, 1) });
  cw_r2d_end();
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  pad_prompts_seats(1, pad_prompts_playing());
  bool play = cw_shell_update();
  cw_shell_screen sc = cw_shell_screen_now();
  float dt = 1.0f / 60.0f;
  if (!G.built) {
    build_step();
  } else if (!G.in_game) {
    walk_input in = { 0 };
    walk_update(dt, &in, !G.hold, &G.view);
  } else {
    run_tick(dt, play && sc == CW_SHELL_PLAY);
  }
  if (G.built) {
    world_frame(&G.view, dt);
    float fw[3] = { G.view.aim[0] - G.view.cam[0], G.view.aim[1] - G.view.cam[1], G.view.aim[2] - G.view.cam[2] }, fl = sqrtf(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]);
    if (fl > 1e-6f) fw[0] /= fl, fw[1] /= fl, fw[2] /= fl;
    sound_frame(&G.view, fw, dt);
  }
  /* (EROSION_NO_HUD=1: the frames for the launcher art, the canyon and the ball alone) */
  const char *no_hud = getenv("EROSION_NO_HUD");
  if (G.in_game && (sc == CW_SHELL_PLAY || sc == CW_SHELL_PAUSE) && !(no_hud && atoi(no_hud))) {
    save_data *sd = cw_shell_game_save();
    hud_state h = { .screen = G.screen, .clock = G.clock, .count = G.count, .checkpoint = G.next_cp - 1, .checkpoints = CHECKPOINTS,
                    .progress = G.progress / (A.length > 0 ? A.length : 1), .cp_flash = G.cp_flash, .done = G.done_t, .best = sd->best[G.course], .new_best = G.new_best,
                    .course_name = COURSES[G.course].name, .pick = G.pick, .courses = COURSES, .course_count = COURSE_COUNT, .bests = sd->best,
                    .loading = !G.built, .veil = veil(), .fell_note = G.fell_note };
    cw_r2d_begin(NULL);
    hud_draw(&h);
    cw_r2d_end();
  }
  cw_quality_auto_measure(sc == CW_SHELL_PLAY && G.in_game);
  cw_shell_draw();
  if (!G.built && !G.in_game && world_baking()) bake_page();
  G.d_mode = walk_mode(), G.d_tour = walk_tour_time(), G.d_tris = world_triangles();
  G.d_screen = G.in_game ? G.screen : -1, G.d_clock = G.clock, G.d_cp = G.next_cp - 1, G.d_course = G.course, G.d_progress = G.progress;
  G.d_speed = G.view.speed;
  G.d_air = G.view.air, G.d_air_last = walk_air_last(), G.d_lands = G.view.lands;
  memcpy(G.d_vel, G.view.vel, 12);
  G.d_quick = G.view.in_quick, G.d_chute = G.view.on_chute, G.d_falls = G.falls, G.d_veil = veil();
  course_debug(&G.d_rock, &G.d_shadow, &G.d_hits, &G.d_warned);
  if (G.built && A.length > 0) {
    float u, t = ero_locate(G.view.ball[0], G.view.ball[2], walk_ball_t(), &u, NULL), ah = 0, ac = 0, sz = 0;
    int kind = 0;
    G.d_u = u - ero_safe(t), G.d_d = ero_wrap(t - course_start()), G.d_lift = G.view.ball[1] - ero_floor(t, u) - BALL_RADIUS;
    if (course_ahead(t, u, 14, &ah, &ac, &sz, &kind)) {
      /* (across in the view's terms: + to the right as the camera looks) */
      cpt c;
      ero_centre(t, &c);
      float yaw = walk_yaw(), rx = -cosf(yaw), rz = -sinf(yaw), right = (c.nx * rx + c.nz * rz) * ac;
      G.d_ahead[0] = ah, G.d_ahead[1] = right, G.d_ahead[2] = sz;
    } else G.d_ahead[0] = -1, G.d_ahead[1] = 0, G.d_ahead[2] = 0;
    G.d_ahead_kind = kind;
  }
  memcpy(G.d_cam, G.view.cam, 12), memcpy(G.d_ball, G.view.ball, 12);
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Erosion", .width = 1280, .height = 720, .debug = true, .init = init, .warmup = warmup, .render = render };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app(NULL, &app);
}
