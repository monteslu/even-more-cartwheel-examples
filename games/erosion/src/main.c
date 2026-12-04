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
 *
 * erosion_auto: the game's own bot rolls the first course again and again (hosts that send no input, the look
 * checks). Debug commands: "walk <s> [hold]" (the walk from that time, his ?t=, on the title), "course <file>" (another
 * canyon, canyon.bin his own for the port's look checks), "place <metres>" (the ball that far round the course). */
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
  int tick, count, clock, next_cp, done_t, knocks;
  float progress, last_t, cp_flash;
  int split[CHECKPOINTS + 1];
  float attract;
  /* debug fields */
  int32_t d_mode, d_tris, d_screen, d_clock, d_cp, d_course;
  float d_tour, d_cam[3], d_ball[3], d_progress, d_speed;
} G;

static cw_font font;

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
  memset(G.split, 0, sizeof G.split);
  fx_reset_trail();
  fx_markers(course_start(), CHECKPOINTS);
}

/* back on the last checkpoint passed (the start line before the first) */
static void to_checkpoint(void) {
  float d = A.length * (float)(G.next_cp - 1) / CHECKPOINTS;
  walk_place(ero_wrap(course_start() + d), false);
  G.progress = d, G.last_t = ero_wrap(course_start() + d);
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
                                  .game_save_version = 1, .start = start, .quit = quit_to_title, .draw_background = draw_background,
                                  .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item });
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
#if AUTO
  cw_shell_start(1);
#endif
}

/* ── input ── */
#if AUTO
/* the bot: rolls towards the walk's line a few metres ahead, easing off in the bends */
static void bot(walk_input *in) {
  float ahead[3];
  walk_line_ahead(4.0f, ahead);
  float dx = ahead[0] - G.view.ball[0], dz = ahead[2] - G.view.ball[2], l = sqrtf(dx * dx + dz * dz);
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
  if (!play) return;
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
                    .loading = !G.built };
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
