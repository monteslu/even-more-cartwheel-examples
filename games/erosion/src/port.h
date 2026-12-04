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
  int room_n, room_across;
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

/* sound.c */
void sound_build(void);
bool sound_ready(void);
void sound_course(void);
void sound_frame(const world_view *v, const float forward[3], float dt);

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

/* the courses (main.c) */
#define COURSE_COUNT 3
typedef struct course { const char *name, *file; } course;

/* hud.c */
#include "cartwheel/render2d.h"
typedef struct hud_state {
  int screen, clock, count, checkpoint, checkpoints, best, pick, course_count, done;
  float progress, cp_flash;
  bool new_best, loading;
  const char *course_name;
  const course *courses;
  const int32_t *bests;
} hud_state;
void hud_init(cw_font font);
void hud_draw(const hud_state *h);
#endif
