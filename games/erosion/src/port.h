/* erosion: the port of mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS) the game is being grown from.
 *
 *   asset.c   the canyon asset (assets/canyon.bin, made by tools/erosion/build-canyon.mjs from his own code): the
 *             meshes with their baked light, the walk, the ball's room, the sun and sky, the rock's tables
 *   world.c   the scene: the canyon in his sandstone, sand and stones (shaders/ero*.mjs), the sun and its shadow, his
 *             sky behind the crack, the steel ball and what it reflects
 *   post.c    his picture: metered exposure and white balance, bloom, vignette and his camera response (filmicHDR)
 *   fx.c      his sand streams, the groove and the dust the ball leaves, the sun it throws about and its glint
 *   sound.c   his soundscape: the slot's ring, the wind, the sand pouring in the beams, the ball rolling and knocking
 *   walk.c    his walk (the camera low behind the ball rolling the canyon at a walker's pace), and taking over: the
 *             ball rolled by the stick as his roll(), the camera following behind it as his follow()
 *   main.c    the app, input, debug fields and commands */
#ifndef EROSION_PORT_H
#define EROSION_PORT_H
#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/scene.h"
#include "three.h"

#define BALL_RADIUS 0.43f
#define BALL_SUNK 0.02f

enum { KIND_WALL, KIND_SAND, KIND_STONES, KIND_MIRROR_WALL };

typedef struct ero_mesh {
  int kind, nv, ni;
  float span[2];
  const float *pos, *nor, *light, *lobe;
  const uint32_t *idx;
} ero_mesh;

typedef struct ero_asset {
  void *data;
  size_t size;
  int mesh_count;
  ero_mesh *meshes;
  /* the centreline: n samples round the loop of `length` m */
  int centre_n;
  float length;
  const float *centre;     /* x, z */
  /* the walk: n rows of cam xyz, yaw, pitch, ball xyz, s, t, 0, 0 every dt s; period s; the line's length */
  int walk_n;
  float walk_period, walk_dt, walk_total;
  const float *walk;
  /* the ball's room: n rows of `across` sand heights (u from -4 every 0.1 m), low, high; every `room_step` m */
  int room_n, room_across, room_stride;
  float room_step;
  const float *room;
  /* the light */
  float to_sun[3], sun_lux, sun_color[3], sky_scale, sky_tint[3];
  /* the rock's tables */
  int strata_texels;
  float strata_period;
  const float *strata, *ribs;  /* RGBA each */
  int volume_size, volume_texels;
  const float *volume;         /* the atlas, RGBA */
  int set_count, set_from;
  const float *sets;           /* 12 floats a set */
  int beam_count;
  const float *beams;          /* t, floorT, topT, along, depth, x, z, drift */
  int stream_count;
  const float *streams;        /* x, z, top, bottom, seed, flow (streams.js sources()) */
  /* the course's ground (tools/erosion/course-ground.mjs): its start line, and a row of 8 a feature (kind, t, u, and
   * five of its own); none on his canyon */
  float course_start;
  int feature_count;
  const float *features;
} ero_asset;

extern ero_asset A;
bool asset_load(const char *path);
void asset_free(void);

/* canyon.js on the asset's tables */
typedef struct cpt { float x, z, tx, tz, nx, nz; } cpt;
void ero_centre(float t, cpt *o);
float ero_wrap(float t);
/* where a point is along the canyon (t) and across it (u), from a guess */
float ero_locate(float x, float z, float guess, float *u, cpt *c);
/* the sand's height at (t, u); the least and most u the ball's middle may have at t */
float ero_floor(float t, float u);
void ero_room(float t, float *low, float *high);
/* the room the ball's middle has in the air (from 60 cm over the sand up), and where the safe line crosses at t */
void ero_room_air(float t, float *low, float *high);
float ero_safe(float t);

/* world.c */
typedef struct world_view {
  float cam[3], aim[3], fov;
  float ball[3];
  float ball_quat[4];
  bool ball_on;
  float trail_odometer;
  float clock;   /* seconds the world has run (the streams' and the dust's time) */
  bool walking;  /* the walk has the ball (its groove is laid behind it when it starts somewhere) */
  float tour;    /* the walk's time */
  float speed;   /* the ball's speed (m/s) */
  int knocks;    /* its knocks against the walls so far, and how hard the last (m/s into the wall) */
  float knock_speed;
  bool air;      /* off the ground; its landings so far, and how hard the last (m/s into the ground) */
  int lands;
  float land_speed;
  float vel[3];  /* its velocity (m/s) */
  float in_quick, on_chute; /* how deep in quicksand, how far on a chute (0 to 1) */
} world_view;
void world_set_course(const char *path);
bool world_build_step(cw_node root, int *done, int *total);
void world_unload(void);
void world_frame(const world_view *v, float dt);
/* the groove: a stretch of the ball's lowest point from a to b (xz), the odometer at each end */
void world_trail(float ax, float az, float bx, float bz, float oa, float ob);
int world_triangles(void);
bool world_baking(void);

/* sandnoise.c */
bool sandnoise_begin(void);
bool sandnoise_step(int rows);
t3_texture *sandnoise_texture(float at[4]);
t3_texture *sandnoise_hump_texture(void);
t3_texture *clumps_texture(void);
void sandnoise_free(void);
/* three r187 MaterialXNoise.js mx_hash_int(x, y, z): the hash of a lattice point */
uint32_t mx_hash3(int x, int y, int z);
float world_bake_progress(void); /* how much of the reflections' bake is done, 0 to 1 */

/* fx.c */
void fx_register_surfaces(void);
void fx_build(cw_node parent, float lux);
void fx_unload(void);
void fx_reset_trail(void);
void fx_markers(float start, int count);
void fx_frame(const world_view *v, float dt);
/* the bake's light of the sand round (x, z) (false: none there); a burst of dust at a point */
bool fx_light_at(float x, float z, float out[3]);
void fx_burst(const float at[3], int count, float size);
bool fx_light_column(float x, float z, float y0, float y1, int n, float *out);

/* sound.c */
void sound_build(void);
bool sound_ready(void);
void sound_course(void);
void sound_frame(const world_view *v, const float forward[3], float dt);
enum { SOUND_ROCK_WARN, SOUND_ROCK_LAND, SOUND_LAND, SOUND_FALL, SOUND_ROCK_HIT };
void sound_event(int kind, float strength, const float at[3]);

/* post.c */
void post_install(cw_tree *tree);
void post_snap(void);
float post_ev100(void);

/* walk.c */
typedef struct walk_input { float x, y, look_x, look_y; bool run, reset, brake; } walk_input;
void walk_init(float start_time);
void walk_update(float dt, const walk_input *in, bool advance, world_view *out);
int walk_mode(void);       /* 0 the walk, 1 the ball taken over */
float walk_tour_time(void);
void walk_set_tour_time(float t);
float walk_ball_t(void);
float walk_yaw(void);
float walk_start_t(void);
void walk_place(float t, bool snap);
void walk_line_ahead(float ahead, float out[3]);
void walk_kick(float vx, float vy, float vz, float keep);
void walk_shift(float dx, float dz);
bool walk_in_air(void);
float walk_air_last(void);

/* course.c: the course's ground (tools/erosion/course-ground.mjs), what of it the sand cannot show, and its hazards */
enum { FEAT_PIT = 1, FEAT_TRENCH, FEAT_KICKER, FEAT_QUICK, FEAT_CHUTE, FEAT_BANK, FEAT_ROCK };
typedef struct course_at { float quick, chute, way[2], centre[2]; } course_at;
void course_ground(float t, float u, course_at *g);
/* the ball fallen into a sinkhole or a trench's gap: in one and sunk under its rim */
bool course_fallen(float t, float u, float y);
void course_build(cw_node parent, float lux);
void course_build_again(void);
void course_unload(void);
void course_reset(void);
/* what the hazards did to the ball this frame */
typedef struct course_events { bool hit; float hit_speed; int warns; } course_events;
void course_frame(const world_view *v, float dt, bool live, course_events *ev);
/* the nearest hazard in the way ahead within `reach` m (a sinkhole, a trench's gap, quicksand, a rock's shadow): how far
 * ahead, and how far across from the ball (+ to the canyon's left), and its kind; false if none */
bool course_ahead(float t, float u, float reach, float *ahead, float *across, float *size, int *kind);
float course_worst_lift(void);
int course_marks_info(char *out, int cap);
void course_set_raise(float raise);
void course_set_warn(float seconds);
int course_feature_count(void);
bool course_feature(int i, int *kind, float *t, float *u, float *size);
/* the hazards' state for the checks: the rock nearest the ball (0 none, 1 its shadow swelling, 2 falling), its shadow's
 * strength, the rocks that have hit so far */
void course_debug(int *rock_state, float *shadow, int *hits, int *warned);

/* the courses (main.c) */
#define COURSE_COUNT 3
typedef struct course { const char *name, *file; } course;

/* hud.c */
#include "cartwheel/render2d.h"
typedef struct hud_state {
  int screen, clock, count, checkpoint, checkpoints, best, pick, course_count, done;
  float progress, cp_flash;
  bool new_best, loading;
  float veil;      /* the picture dimmed (a fall), 0 to 1 */
  float fell_note; /* "back to the checkpoint", fading */
  const char *course_name;
  const course *courses;
  const int32_t *bests;
} hud_state;
void hud_init(cw_font font);
void hud_draw(const hud_state *h);
#endif
