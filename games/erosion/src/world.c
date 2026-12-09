/* erosion: the scene (port.h), as Erosion's main.js builds it.
 *
 *   the canyon   his walls (46 pieces round the loop), the sand and the stones, each vertex with the light his bake
 *                left it (the light gathered in its colour, the lobe it is turned by in its two uv sets), drawn in
 *                his sandstone, sand and stones (shaders/erorock.mjs, erosand.mjs, erostone.mjs) on Lambert
 *                materials, casting and taking the sun's shadow, both sides
 *   the light    the sun at his elevation and azimuth, his illuminance and colour, one shadow map over the whole
 *                canyon (fitted as his fitShadow()), drawn once a course and held (the canyon never moves); the
 *                ball's own shadow worked out exactly by the surfaces (lib/erosion.mjs ballSun()); his sky (three's
 *                SkyMesh as his createSky() sets it, in a cube the tools made) behind the crack at his scale
 *   the ball     polished steel (shaders/erosteel.mjs: his dents and scratches), reflecting the canyon round it: a
 *                cube captured from its middle every frame of the bake's coarse walls, the sand and the stones, drawn
 *                there in copies of their materials that leave out the detail the reflection could never show
 *                (REFLECTION_LOD) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/environment.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/surface.h"
#include "cartwheel/vfs.h"
#include "port.h"

#define LAYER_MAIN 1
#define LAYER_MIRROR 4
/* the stones: in the view, but left out of the depth prepass (src/post.c): 7818 small stones, 238 thousand triangles,
 * hide next to nothing, so drawing them twice costs more than the shading the prepass saves on them */
#define LAYER_STONES 8
/* every light in the scene times this (the engine holds a light under 100,000; the exposure is metered, so only the
 * picture's absolute EV moves) */
#define LUX 0.25f
/* the ball's reflection shows the canyon round it minified many times over (the whole of it in the ball's disc): the
 * cube it reflects draws the rock, the sand and the stones worked out this many times coarser than its own texels
 * (their surfaces' lod: the detail a texel of the reflection could never show left out, as a pixel far away leaves
 * it out), and the sand without its grains' glints */
#define REFLECTION_LOD 4.0f
/* the sand's dice (shaders/erosand.mjs DICE) */
#define DICE 1024
/* the grain noise's table of gradients (shaders/lib/erosion.mjs GRADS) */
#define GRADS 128

static struct {
  bool sky_built;
  bool once;  /* the lights, the camera and the surfaces, made with the first course and kept */
  const char *path;
  int step, next_mesh, triangles;
  cw_node root, world, canyon, mirror, sun, cam, ball, probe;
  t3_material *rock, *sand, *stone, *steel;
  t3_material *rock_far, *sand_far, *stone_far; /* the same, worked out coarser, for the ball's reflection (REFLECTION_LOD) */
  t3_texture *strata, *ribs, *volume, *sets, *trail, *black, *noise, *hump, *dice, *runs, *clumps, *grads;
  float runs_at[4], runs_size[4];
  bool noise_done;
  float ball_param[4], light_param[4], trail_param[4];
} W;

static int tris_of[4]; /* triangles of each kind of mesh (the build's log line) */

/* the sun's shadow map holds the canyon alone (the ball's shadow is the surfaces' own, lib/erosion.mjs ballSun()),
 * which never moves: it is drawn once a course, in the frames after the course is built, and held from then on (the
 * renders of a frame then use it as it stands). Frames of the engine's loading screen do not count: its shader phase
 * renders the scene a slice at a time (a few objects of it a frame), so a map drawn there is a map of a few objects,
 * which, held, left a player's canyon black and white (the deterministic runs of the tests do the warm-up inside one
 * frame and never showed it). Until the map is drawn whole it is not held, so a new course's map replaces the last.
 * EROSION_SHADOW_LIVE=1 draws it every frame, as before (development) */
static int shadow_fresh = 2;
static void shadow_hold_exec(cw_pass_ctx *ctx, void *u) {
  (void)u;
  if (!ctx->renderer) return;
  if (cw_loading_active() || shadow_fresh > 0) {
    t3_renderer_set_shadow_hold(ctx->renderer, false);
    if (!cw_loading_active()) shadow_fresh--;
    return;
  }
  static int live = -1;
  if (live < 0) live = getenv("EROSION_SHADOW_LIVE") && atoi(getenv("EROSION_SHADOW_LIVE"));
  if (!live) t3_renderer_set_shadow_hold(ctx->renderer, true);
}

static t3_vec3 V3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

static uint16_t half(float f) {
  uint32_t x;
  memcpy(&x, &f, 4);
  uint32_t sign = (x >> 16) & 0x8000, mant = x & 0x7fffff;
  int e = (int)((x >> 23) & 0xff) - 127 + 15;
  if (e <= 0) return (uint16_t)sign;
  if (e >= 31) return (uint16_t)(sign | 0x7bff);
  return (uint16_t)(sign | (uint32_t)e << 10 | mant >> 13);
}
static t3_texture *half_texture(int w, int h, const float *rgba, bool linear, bool repeat, bool mips) {
  uint16_t *px = malloc(sizeof(uint16_t) * 4 * (size_t)w * h);
  for (size_t i = 0; i < 4 * (size_t)w * h; i++) px[i] = half(rgba[i]);
  t3_texture *t = t3_data_texture_new_typed(w, h, px, T3_HALF_FLOAT_TYPE);
  free(px);
  t->mag_filter = linear ? T3_LINEAR : T3_NEAREST;
  t->min_filter = linear ? (mips ? T3_LINEAR_MIPMAP_LINEAR : T3_LINEAR) : T3_NEAREST;
  t->generate_mipmaps = mips;
  t->wrap_s = t->wrap_t = repeat ? T3_REPEAT : T3_CLAMP_TO_EDGE;
  return t;
}

static void register_surfaces(void) {
  static const cw_surface_param rock[] = {
    { "strata", CW_SURFACE_TEXTURE }, { "ribtex", CW_SURFACE_TEXTURE }, { "volume", CW_SURFACE_TEXTURE3D }, { "sets", CW_SURFACE_TEXTURE },
    { "look", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0.5f } }, { "light", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } }, { "ball", CW_SURFACE_VEC4, .value = { 0, -100, 0, BALL_RADIUS } },
    { "lod", CW_SURFACE_VEC4, .value = { 1, 0, 0, 0 } },
    { "grads", CW_SURFACE_TEXTURE3D }, { "runs", CW_SURFACE_TEXTURE3D }, { "runsAt", CW_SURFACE_VEC4, .value = { 0, 0, 0, 0 } }, { "runsSize", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } },
  };
  cw_surface_register(&(cw_surface_desc){ .name = "erorock", .params = rock, .param_count = 12 });
  static const cw_surface_param sand[] = {
    { "trail", CW_SURFACE_TEXTURE }, { "trailAt", CW_SURFACE_VEC4, .value = { 0.035f, 512, 0, 0 } },
    { "noise", CW_SURFACE_TEXTURE }, { "noiseAt", CW_SURFACE_VEC4, .value = { 0, 0, 1, 1 } }, { "hump", CW_SURFACE_TEXTURE },
    { "light", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } }, { "ball", CW_SURFACE_VEC4, .value = { 0, -100, 0, BALL_RADIUS } },
    { "lod", CW_SURFACE_VEC4, .value = { 1, 0, 0, 0 } }, { "dice", CW_SURFACE_TEXTURE }, { "clumps", CW_SURFACE_TEXTURE },
  };
  cw_surface_register(&(cw_surface_desc){ .name = "erosand", .params = sand, .param_count = 10 });
  static const cw_surface_param stone[] = {
    { "light", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } }, { "ball", CW_SURFACE_VEC4, .value = { 0, -100, 0, BALL_RADIUS } },
    { "lod", CW_SURFACE_VEC4, .value = { 1, 0, 0, 0 } }, { "grads", CW_SURFACE_TEXTURE3D },
  };
  cw_surface_register(&(cw_surface_desc){ .name = "erostone", .params = stone, .param_count = 4 });
  static const cw_surface_param steel[] = { { "wear", CW_SURFACE_FLOAT, .value = { 1 } }, { "sun", CW_SURFACE_VEC4, .value = { 0, 0, 0, 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "erosteel", .params = steel, .param_count = 2 });
  fx_register_surfaces();
}

/* a Lambert material carrying the bake's light in its vertex colours and uv sets (uv1 is read through a light map
 * of nothing, which puts the second set in the program) */
static t3_material *lit_material(const char *surface) {
  t3_material *m = t3_mesh_lambert_material_new(0xffffff);
  m->vertex_colors = true;
  m->shadow_side = T3_DOUBLE_SIDE;
  m->side = T3_DOUBLE_SIDE;
  m->light_map = W.black, t3_retain(W.black);
  m->light_map_intensity = 0;
  cw_surface_apply(m, surface);
  return m;
}

/* the mud runs' lattice (shaders/erorock.mjs: mx_noise_float(p x (4, .11, 4) + 11)): every lattice point the walls
 * reach, each with the gradient its hash picks (three r187 MaterialXNoise.js mx_gradient_float: h & 15 picks two
 * axes and their signs), as bytes (0, 128, 255 for -1, 0, 1) in a volume read texel by texel */
static const float RUNS_SCALE[3] = { 4, 0.11f, 4 }, RUNS_OFFSET = 11;
static void build_runs(void) {
  float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
  for (int i = 0; i < A.mesh_count; i++) {
    const ero_mesh *e = &A.meshes[i];
    if (e->kind != KIND_WALL && e->kind != KIND_MIRROR_WALL) continue;
    for (int v = 0; v < e->nv; v++)
      for (int k = 0; k < 3; k++) lo[k] = fminf(lo[k], e->pos[v * 3 + k]), hi[k] = fmaxf(hi[k], e->pos[v * 3 + k]);
  }
  int at[3], n[3];
  for (int k = 0; k < 3; k++) {
    if (lo[k] > hi[k]) lo[k] = hi[k] = 0;
    at[k] = (int)floorf(lo[k] * RUNS_SCALE[k] + RUNS_OFFSET) - 1;
    n[k] = (int)floorf(hi[k] * RUNS_SCALE[k] + RUNS_OFFSET) + 3 - at[k];
    W.runs_at[k] = (float)at[k], W.runs_size[k] = (float)n[k];
  }
  W.runs_at[3] = W.runs_size[3] = 0;
  uint8_t *px = malloc(4 * (size_t)n[0] * n[1] * n[2]);
  for (int z = 0; z < n[2]; z++)
    for (int y = 0; y < n[1]; y++)
      for (int x = 0; x < n[0]; x++) {
        uint32_t h = mx_hash3(at[0] + x, at[1] + y, at[2] + z) & 15u;
        int ui = h < 8u ? 0 : 1, vi = h < 4u ? 1 : (h == 12u || h == 14u) ? 0 : 2, g[3] = { 0, 0, 0 };
        g[ui] += (h & 1u) ? -1 : 1, g[vi] += (h & 2u) ? -1 : 1;
        uint8_t *t = &px[(((size_t)z * n[1] + y) * n[0] + x) * 4];
        for (int c = 0; c < 3; c++) t[c] = g[c] < 0 ? 0 : g[c] > 0 ? 255 : 128;
        t[3] = 255;
      }
  W.runs = t3_data3d_texture_new(n[0], n[1], n[2], px, T3_RGBA_FORMAT, T3_UNSIGNED_BYTE_TYPE);
  free(px);
  W.runs->mag_filter = W.runs->min_filter = T3_NEAREST;
  W.runs->wrap_s = W.runs->wrap_t = W.runs->wrap_r = T3_CLAMP_TO_EDGE;
  cw_info("erosion: the mud runs' lattice over %d x %d x %d points", n[0], n[1], n[2]);
}

static void build_textures(void) {
  build_runs();
  W.strata = half_texture(A.strata_texels, 1, A.strata, true, true, true);
  W.ribs = half_texture(A.strata_texels, 1, A.ribs, true, true, true);
  /* the noise volume: the asset's atlas (its TEXELS slices in rows of 8, each with a texel of border) laid back into
   * the 3D texture it was cut from (noise-volume.js), half floats, filtered and repeating in all three directions */
  {
    const int n = A.volume_texels, tile = n + 2, across = A.volume_size / tile;
    uint16_t *px = malloc(sizeof(uint16_t) * 4 * (size_t)n * n * n);
    for (int z = 0; z < n; z++)
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
          const float *t = &A.volume[(((size_t)(z / across) * tile + 1 + y) * A.volume_size + (size_t)(z % across) * tile + 1 + x) * 4];
          for (int c = 0; c < 4; c++) px[(((size_t)z * n + y) * n + x) * 4 + c] = half(t[c]);
        }
    W.volume = t3_data3d_texture_new(n, n, n, px, T3_RGBA_FORMAT, T3_HALF_FLOAT_TYPE);
    free(px);
    W.volume->mag_filter = W.volume->min_filter = T3_LINEAR;
    W.volume->wrap_s = W.volume->wrap_t = W.volume->wrap_r = T3_REPEAT;
  }
  /* the sets: three rows (bases, dips, kinds) of set_count texels */
  float *s = malloc(sizeof(float) * 4 * 3 * (size_t)A.set_count);
  for (int row = 0; row < 3; row++)
    for (int k = 0; k < A.set_count; k++) memcpy(&s[(row * A.set_count + k) * 4], &A.sets[k * 12 + row * 4], 16);
  /* (halves: a float texture is not filterable on every WebGPU device, and its sampler is part of the program) */
  W.sets = half_texture(A.set_count, 3, s, false, false, false);
  free(s);
  W.sets->flip_y = false;
  const uint8_t k[4] = { 0, 0, 0, 255 };
  W.black = t3_data_texture_new(1, 1, k);
  W.black->channel = 1;
  /* the dice: DICE x DICE texels of random bytes, the same every run (shaders/erosand.mjs: a grain's own, where its
   * glint lies in its cell and which way its facet leans) */
  uint8_t *dice = malloc(4 * (size_t)DICE * DICE);
  uint32_t r = 0x9e3779b9u;
  for (size_t i = 0; i < 4 * (size_t)DICE * DICE; i++) r ^= r << 13, r ^= r >> 17, r ^= r << 5, dice[i] = (uint8_t)(r >> 24);
  W.dice = t3_data_texture_new(DICE, DICE, dice);
  free(dice);
  W.dice->mag_filter = W.dice->min_filter = T3_NEAREST;
  W.dice->wrap_s = W.dice->wrap_t = T3_REPEAT;
  W.dice->generate_mipmaps = false;
  W.dice->flip_y = false;
  cw_surface_set_global_texture("erosand", "dice", W.dice);
  /* the grain noise's gradients: GRADS cubed lattice points, each one of the twelve noise-gpu.js picks from (two of
   * the axes, each signed: the bytes 0, 128 and 255 for -1, 0 and 1), at random, the same every run */
  uint8_t *gr = malloc(4 * (size_t)GRADS * GRADS * GRADS);
  for (size_t i = 0; i < (size_t)GRADS * GRADS * GRADS; i++) {
    r ^= r << 13, r ^= r >> 17, r ^= r << 5;
    uint32_t pick = (r >> 8) % 12u, axis = pick / 4u; /* the axis left out, then the two signs */
    int k = 0;
    for (int c = 0; c < 3; c++) gr[i * 4 + c] = c == (int)axis ? 128 : ((pick >> k++) & 1u) ? 0 : 255;
    gr[i * 4 + 3] = 255;
  }
  W.grads = t3_data3d_texture_new(GRADS, GRADS, GRADS, gr, T3_RGBA_FORMAT, T3_UNSIGNED_BYTE_TYPE);
  free(gr);
  W.grads->mag_filter = W.grads->min_filter = T3_NEAREST;
  W.grads->wrap_s = W.grads->wrap_t = W.grads->wrap_r = T3_REPEAT;
  cw_surface_set_global_texture("erorock", "grads", W.grads);
  cw_surface_set_global_texture("erostone", "grads", W.grads);
  W.clumps = clumps_texture();
  cw_surface_set_global_texture("erosand", "clumps", W.clumps);
}

static void apply_params(t3_material *m, const char *surface) {
  if (!strcmp(surface, "erorock")) {
    cw_surface_set_texture(m, surface, "strata", W.strata);
    cw_surface_set_texture(m, surface, "ribtex", W.ribs);
    cw_surface_set_texture(m, surface, "volume", W.volume);
    cw_surface_set_texture(m, surface, "sets", W.sets);
    const float look[4] = { 1, 1, 1, 0.5f }; /* settings.js: bands, relief, laminae, ribs */
    cw_surface_set(m, surface, "look", look, 4);
    cw_surface_set_texture(m, surface, "runs", W.runs);
    cw_surface_set(m, surface, "runsAt", W.runs_at, 4), cw_surface_set(m, surface, "runsSize", W.runs_size, 4);
  }
}

static cw_node mesh_node(cw_node parent, t3_geometry *geo, t3_material *mat, int layers, bool cast, const char *name) {
  t3_mesh *m = t3_mesh_new(geo, mat);
  m->base.cast_shadow = cast, m->base.receive_shadow = true;
  t3_object_set_layers(&m->base, (uint32_t)layers);
  cw_node n = cw_node_new("MeshInstance3D", name);
  cw_node_add_child(parent, n);
  cw_node_set(n, "cast_shadow", cw_val_bool(cast));
  cw_node_set(n, "receive_shadow", cw_val_bool(true));
  cw_node_set(n, "static", cw_val_bool(true));
  cw_node_set(n, "layers", cw_val_int(layers));
  cw_mesh3d_set_procedural(n, m);
  t3_release(m);
  return n;
}

/* a mesh of the asset in mat on layers; far (the reflection's material) draws it where the reflection sees it */
static void add_mesh(cw_node parent, const ero_mesh *e, t3_material *mat, int layers, t3_material *far) {
  t3_geometry *geo = t3_geometry_new();
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, e->pos, e->nv, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_POSITION, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, e->nor, e->nv, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_NORMAL, at), t3_release(at);
  float *col = malloc(sizeof(float) * 3 * (size_t)e->nv), *uv0 = malloc(sizeof(float) * 2 * (size_t)e->nv), *uv1 = malloc(sizeof(float) * 2 * (size_t)e->nv);
  for (int v = 0; v < e->nv; v++) {
    for (int k = 0; k < 3; k++) col[v * 3 + k] = e->light[v * 3 + k] + 1e-3f;
    uv0[v * 2] = e->lobe[v * 4], uv0[v * 2 + 1] = e->lobe[v * 4 + 1], uv1[v * 2] = e->lobe[v * 4 + 2], uv1[v * 2 + 1] = e->lobe[v * 4 + 3];
  }
  at = t3_attribute_new(T3_FLOAT32, col, e->nv, 3);
  t3_geometry_set_attribute(geo, T3_ATTR_COLOR, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv0, e->nv, 2);
  t3_geometry_set_attribute(geo, T3_ATTR_UV, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv1, e->nv, 2);
  t3_geometry_set_attribute(geo, T3_ATTR_UV1, at), t3_release(at);
  free(col), free(uv0), free(uv1);
  at = t3_attribute_new(T3_UINT32, e->idx, e->ni, 1);
  t3_geometry_set_index(geo, at), t3_release(at);
  t3_geometry_compute_bounding_sphere(geo);
  t3_geometry_compute_bounding_box(geo);
  bool cast = e->kind != KIND_MIRROR_WALL;
  const char *name = e->kind == KIND_WALL ? "Wall" : e->kind == KIND_SAND ? "Sand" : e->kind == KIND_STONES ? "Stones" : "Mirror";
  /* the reflection's own walls are drawn in far alone; a mesh the view and the reflection both see is drawn in mat in
   * the view and by a second mesh of the same geometry in far in the reflection */
  bool own = e->kind == KIND_MIRROR_WALL, both = far && !own && (layers & LAYER_MIRROR);
  cw_node drawn = mesh_node(parent, geo, own && far ? far : mat, both ? layers & ~LAYER_MIRROR : layers, cast, name);
  /* the walls in chunks with distance LOD (cw_mesh3d_set_procedural_lod; the VisibilityManager below picks each
   * chunk's level within a pixel on screen, and culls the chunks out of view): near they are their own triangles to
   * the bit, far the coarser levels of a wall whose triangles shrink to a few pixels, simplified by their shape alone
   * (the desc's normal and colour weights at 0; the sun's map draws every chunk at level 0, shadow_lod FULL below, so
   * a coarser level never moves a shadow). EROSION_PLOD=0 draws them whole,
   * EROSION_PLOD=<chunk triangles>[,levels[,normal weight[,colour weight]]] tries others (development) */
  if (e->kind == KIND_WALL) {
    const char *pl = getenv("EROSION_PLOD");
    cw_procedural_lod_desc d = { 0 };
    if (pl && *pl) sscanf(pl, "%d,%d,%f,%f", &d.chunk_triangles, &d.levels, &d.normal_weight, &d.color_weight);
    if (!(pl && !strcmp(pl, "0")) && !cw_mesh3d_set_procedural_lod(drawn, &d)) cw_error("erosion: the walls' LOD was refused");
  }
  if (both) {
    mesh_node(parent, geo, far, LAYER_MIRROR, false, "Reflected");
  }
  t3_release(geo);
  if (e->kind != KIND_MIRROR_WALL) W.triangles += e->ni / 3;
  tris_of[e->kind] += e->ni / 3;
}

/* his fitShadow(): one map over the whole canyon as the sun sees it, 2.5 m of margin */
static void fit_shadow(void) {
  float s[3] = { A.to_sun[0], A.to_sun[1], A.to_sun[2] };
  float x[3] = { s[2], 0, -s[0] }; /* (0, 1, 0) x toSun */
  float xl = sqrtf(x[0] * x[0] + x[2] * x[2]);
  x[0] /= xl, x[2] /= xl;
  float y[3] = { s[1] * x[2] - s[2] * x[1], s[2] * x[0] - s[0] * x[2], s[0] * x[1] - s[1] * x[0] };
  float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
  for (int i = 0; i < A.mesh_count; i++) {
    const ero_mesh *e = &A.meshes[i];
    if (e->kind != KIND_WALL) continue;
    for (int v = 0; v < e->nv; v += 7) {
      const float *p = &e->pos[v * 3];
      float a[3] = { p[0] * x[0] + p[1] * x[1] + p[2] * x[2], p[0] * y[0] + p[1] * y[1] + p[2] * y[2], p[0] * s[0] + p[1] * s[1] + p[2] * s[2] };
      for (int k = 0; k < 3; k++) lo[k] = fminf(lo[k], a[k] - 2.5f), hi[k] = fmaxf(hi[k], a[k] + 2.5f);
    }
  }
  float half = fmaxf(hi[0] - lo[0], hi[1] - lo[1]) / 2, cx = (lo[0] + hi[0]) / 2, cy = (lo[1] + hi[1]) / 2;
  t3_vec3 target = V3(x[0] * cx + y[0] * cy + s[0] * lo[2], x[1] * cx + y[1] * cy + s[1] * lo[2], x[2] * cx + y[2] * cy + s[2] * lo[2]);
  float up = hi[2] - lo[2] + 5;
  cw_node3d_set_position(W.sun, V3(target.x + s[0] * up, target.y + s[1] * up, target.z + s[2] * up));
  cw_node3d_look_at(W.sun, target, fabsf(s[1]) > 0.99f ? V3(0, 0, 1) : V3(0, 1, 0));
  cw_node_set(W.sun, "shadow_extent", cw_val_float(half));
  cw_node_set(W.sun, "shadow_far", cw_val_float(hi[2] - lo[2] + 10));
}

static void build_sky(void) {
  size_t len;
  uint8_t *d = cw_vfs_read("sky.bin", &len);
  if (!d) { cw_error("erosion: no sky.bin (tools/erosion/build-sky.mjs makes it)"); return; }
  uint32_t n;
  memcpy(&n, d, 4);
  const float *f = (const float *)(d + 4);
  static uint8_t blank[4 * 4];
  const uint8_t *faces[6] = { blank, blank, blank, blank, blank, blank };
  t3_texture *cube = t3_cube_texture_new(2, faces);
  free(cube->pixels);
  uint16_t *px = malloc(sizeof(uint16_t) * 4 * 6 * n * n);
  for (size_t i = 0; i < (size_t)4 * 6 * n * n; i++) px[i] = half(f[i]);
  cube->pixels = (uint8_t *)px;
  cube->width = cube->height = (int)n;
  cube->type = T3_HALF_FLOAT_TYPE;
  cube->needs_flip_env_map = false;
  cube->generate_mipmaps = false;
  cube->min_filter = T3_LINEAR;
  cube->version++;
  free(d);
  t3_scene *sc = cw_render3d_scene(cw_scene_app_tree());
  if (sc) {
    t3_scene_set_background_texture(sc, cube);
    sc->background_intensity = A.sky_scale * LUX;
  }
  t3_release(cube);
}

static bool live_reflection(void);
static void build_ball(void) {
  W.steel = t3_mesh_standard_material_new(0xffffff);
  W.steel->color = (t3_color){ 0.6f, 0.59f, 0.57f };
  W.steel->metalness = 1, W.steel->roughness = 0.02f;
  cw_surface_apply(W.steel, "erosteel");
  t3_geometry *g = t3_sphere_geometry_new(BALL_RADIUS, 72, 48);
  t3_mesh *m = t3_mesh_new(g, W.steel);
  t3_release(g);
  m->base.cast_shadow = false, m->base.receive_shadow = true; /* (its shadow is the surfaces' own) */
  W.ball = cw_node_new("Node3D", "Ball");
  cw_node_add_child(W.world, W.ball);
  cw_node3d_set_object(W.ball, &m->base);
  t3_release(m);
  if (!live_reflection()) return;
  W.probe = cw_node_new("ReflectionProbe3D", "BallProbe");
  cw_node_add_child(W.world, W.probe);
  cw_node_set(W.probe, "size", cw_val_vec3(2.2f, 2.2f, 2.2f));
  cw_node_set(W.probe, "blend_distance", cw_val_float(0.2f));
  cw_node_set(W.probe, "box_projection", cw_val_bool(false));
  cw_node_set(W.probe, "ambient", cw_val_bool(false));
  cw_node_set(W.probe, "resolution", cw_val_int(256));
  cw_node_set(W.probe, "update_mode", cw_val_enum("EVERY_N_FRAMES"));
  cw_node_set(W.probe, "update_every", cw_val_int(1));
  cw_node_set(W.probe, "near", cw_val_float(0.05f));
  cw_node_set(W.probe, "far", cw_val_float(60));
  cw_node_set(W.probe, "cull_mask", cw_val_int(LAYER_MIRROR));
}

/* ── the ball's reflection, baked ──
 * The canyon never moves, so what the ball reflects at a place along the course is the same every time it passes:
 * the cube is captured once a course at a point every REFLECTION_SPACING metres along the line (at the ball's height,
 * prefiltered as the live one was), while the course loads, and the ball reflects the two captures either side of it,
 * cross-faded by how far it has come from one to the next. Each capture is a ReflectionProbe3D made ONCE, hidden
 * once captured; the two in use are shown with their boxes round the ball, sized so that their weights (1 inside a
 * box, falling over blend_distance to its faces, per pixel) are the cross-fade's. EROSION_LIVE_REFLECTION=1 captures
 * one at the ball every frame instead, as before (development; the side by sides). */
#define REFLECTION_SPACING 2.0f
#define REFLECTIONS_MAX 160
#define REFLECTION_BLEND 1000.0f
/* a capture's face size: half the live one's (the ball, under a quarter of the screen across, shows them the same;
 * seventy-five at 256 would hold some 470 MB of the GPU's memory, at 128 under 120) */
#define REFLECTION_RES 128
static struct {
  cw_node node[REFLECTIONS_MAX];
  float at[REFLECTIONS_MAX][3];
  int n, shown[2], baked, wait, done;
  float spacing, guess;
} RF;

static bool live_reflection(void) {
  static int live = -1;
  if (live < 0) live = getenv("EROSION_LIVE_REFLECTION") && atoi(getenv("EROSION_LIVE_REFLECTION"));
  return live;
}

static cw_node reflection_probe(const char *name, float x, float y, float z) {
  cw_node p = cw_node_new("ReflectionProbe3D", name);
  cw_node_add_child(W.world, p);
  cw_node3d_set_position(p, V3(x, y, z));
  cw_node_set(p, "size", cw_val_vec3(1, 1, 1));
  cw_node_set(p, "blend_distance", cw_val_float(REFLECTION_BLEND));
  cw_node_set(p, "box_projection", cw_val_bool(false));
  cw_node_set(p, "ambient", cw_val_bool(false));
  cw_node_set(p, "resolution", cw_val_int(REFLECTION_RES));
  cw_node_set(p, "update_mode", cw_val_enum("ONCE"));
  cw_node_set(p, "near", cw_val_float(0.05f));
  cw_node_set(p, "far", cw_val_float(60));
  cw_node_set(p, "cull_mask", cw_val_int(LAYER_MIRROR));
  return p;
}

static void reflections_build(void) {
  RF.n = (int)ceilf(A.length / REFLECTION_SPACING);
  if (RF.n > REFLECTIONS_MAX) RF.n = REFLECTIONS_MAX;
  if (RF.n < 2) RF.n = 2;
  RF.spacing = A.length / (float)RF.n;
  RF.shown[0] = RF.shown[1] = -1, RF.baked = 0, RF.guess = 0, RF.wait = 3;
  for (int i = 0; i < RF.n; i++) {
    float t = RF.spacing * (float)i;
    cpt c;
    ero_centre(t, &c);
    /* (on the safe line, where the ball rolls: on a course the middle may be a sinkhole) */
    float u = ero_safe(t);
    RF.at[i][0] = c.x + c.nx * u, RF.at[i][1] = ero_floor(t, u) - BALL_SUNK + BALL_RADIUS, RF.at[i][2] = c.z + c.nz * u;
    RF.node[i] = reflection_probe("Reflection", RF.at[i][0], RF.at[i][1], RF.at[i][2]);
    cw_node_set(RF.node[i], "visible", cw_val_bool(false));
  }
}

/* the captures, one a frame: the probe due shown alone, the surfaces lit as a frame of play lights them (the bake's
 * strength, the ball shown) with the ball at the capture point, so its shade and its shadow on the sand under it are in
 * what it reflects, as they were in a capture made at the ball. How many are made so far; once all are, every probe is
 * hidden (each shown again while the ball is by it) */
static int reflections_baked(void) {
  int k = 0;
  /* (the first frames draw the course's shadow map, which the captures then use: a capture before it would draw its
   * own, with only what the capture sees casting) */
  if (RF.wait > 0) { RF.wait--; return 0; }
  while (k < RF.n) {
    cw_value v;
    if (!(cw_node_get_prop(RF.node[k], "captures", &v) && v.i > 0)) break;
    cw_node_set(RF.node[k], "visible", cw_val_bool(false));
    k++;
  }
  if (k < RF.n) {
    const float *a = RF.at[k], ball[4] = { a[0], a[1], a[2], BALL_RADIUS }, light[4] = { 1, LUX, 1, 0 };
    const char *names[4] = { "erorock", "erosand", "erostone", "eroline" };
    for (int i = 0; i < 4; i++) cw_surface_set_global(names[i], "ball", ball, 4), cw_surface_set_global(names[i], "light", light, 4);
    cw_node_set(RF.node[k], "visible", cw_val_bool(true));
  } else RF.baked = 1;
  RF.done = k;
  return k;
}

/* the two captures either side of the ball, their boxes round it: a box of half size r + w x REFLECTION_BLEND gives
 * every point of the ball (within r of its middle on each axis) a weight within r / REFLECTION_BLEND of w */
static void reflections_frame(const float ball[3]) {
  if (!RF.baked) return;
  float u;
  RF.guess = ero_locate(ball[0], ball[2], RF.guess, &u, NULL);
  float s = ero_wrap(RF.guess) / RF.spacing;
  int i = (int)floorf(s) % RF.n, j = (i + 1) % RF.n;
  float f = s - floorf(s), w[2] = { 1 - f, f };
  int want[2] = { i, j };
  for (int k = 0; k < 2; k++) {
    int was = RF.shown[k];
    if (was >= 0 && was != want[0] && was != want[1]) cw_node_set(RF.node[was], "visible", cw_val_bool(false));
  }
  for (int k = 0; k < 2; k++) {
    cw_node p = RF.node[want[k]];
    float h = BALL_RADIUS * 1.05f + w[k] * REFLECTION_BLEND;
    cw_node3d_set_position(p, V3(ball[0], ball[1], ball[2]));
    cw_node_set(p, "size", cw_val_vec3(2 * h, 2 * h, 2 * h));
    /* (its capture point stays where it was baked: a capture made again, for a new quality preset, is made there) */
    const float *a = RF.at[want[k]];
    cw_node_set(p, "origin_offset", cw_val_vec3(a[0] - ball[0], a[1] - ball[1], a[2] - ball[2]));
    cw_node_set(p, "visible", cw_val_bool(true));
    RF.shown[k] = want[k];
  }
}

/* the course the next build makes (an asset of tools/erosion: canyon.bin, his; course-<seed>.bin, ours) */
void world_set_course(const char *path) { W.path = path; }

/* the course taken down: its nodes, materials, textures and asset (the lights, the camera and the sky stay) */
void world_unload(void) {
  if (W.step == 0) return;
  course_unload();
  fx_unload();
  if (cw_node_valid(W.world)) cw_node_free(W.world);
  const char *names[6] = { "erorock", "erosand", "erostone", "erorock", "erosand", "erostone" };
  t3_material *mats[6] = { W.rock, W.sand, W.stone, W.rock_far, W.sand_far, W.stone_far };
  for (int i = 0; i < 6; i++)
    if (mats[i]) cw_surface_remove(mats[i], names[i]), t3_release(mats[i]);
  if (W.steel) cw_surface_remove(W.steel, "erosteel"), t3_release(W.steel);
  t3_texture *tex[11] = { W.strata, W.ribs, W.volume, W.sets, W.black, W.noise, W.hump, W.dice, W.runs, W.clumps, W.grads };
  for (int i = 0; i < 11; i++)
    if (tex[i]) t3_release(tex[i]);
  asset_free();
  W.world = W.canyon = W.ball = W.probe = (cw_node){ 0 };
  W.rock = W.sand = W.stone = W.steel = NULL;
  W.rock_far = W.sand_far = W.stone_far = NULL;
  W.strata = W.ribs = W.volume = W.sets = W.black = W.noise = W.hump = W.dice = W.runs = W.clumps = W.grads = NULL;
  W.noise_done = false;
  sandnoise_free();
  W.step = 0, W.next_mesh = 0, W.triangles = 0;
  RF.n = 0, RF.baked = 0, RF.done = 0;
  memset(tris_of, 0, sizeof tris_of);
}

bool world_build_step(cw_node root, int *done, int *total) {
  *total = 100;
  if (W.step == 0) {
    /* in four calls of a few tens to hundreds of milliseconds each (one frame held them all): the course's file, the
     * surfaces and the textures, the sand's noise begun, the rest */
    static int sub;
    bool first = !W.once;
    if (sub == 0) {
      if (!asset_load(W.path ? W.path : "canyon.bin")) { *done = 100; return true; }
      sub = 1, *done = 1;
      return false;
    }
    if (sub == 1) {
      if (first) register_surfaces();
      build_textures();
      sub = 2, *done = 2;
      return false;
    }
    if (sub == 2) {
      W.noise_done = !sandnoise_begin();
      sub = 3, *done = 3;
      return false;
    }
    sub = 0;
    W.root = root;
    W.world = cw_node_new("Node3D", "World");
    cw_node_add_child(root, W.world);
    W.canyon = cw_node_new("Node3D", "Canyon");
    cw_node_add_child(W.world, W.canyon);
    W.rock = lit_material("erorock"), apply_params(W.rock, "erorock");
    W.sand = lit_material("erosand"), apply_params(W.sand, "erosand");
    W.stone = lit_material("erostone");
    const float far[4] = { REFLECTION_LOD, 0, 0, 0 };
    W.rock_far = lit_material("erorock"), apply_params(W.rock_far, "erorock"), cw_surface_set(W.rock_far, "erorock", "lod", far, 4);
    W.sand_far = lit_material("erosand"), apply_params(W.sand_far, "erosand"), cw_surface_set(W.sand_far, "erosand", "lod", far, 4);
    W.stone_far = lit_material("erostone"), cw_surface_set(W.stone_far, "erostone", "lod", far, 4);
    W.step = 1;
    *done = 5;
    if (!first) return false;
    W.once = true;
    cw_node *light = &(cw_node){ 0 };
    *light = cw_node_new("LightingSettings", "Lighting");
    cw_node_add_child(root, *light);
    cw_node_set(*light, "mode", cw_val_enum("FORWARD"));
    W.sun = cw_node_new("DirectionalLight3D", "Sun");
    cw_node_add_child(root, W.sun);
    cw_node_set(W.sun, "color", cw_val_color(A.sun_color[0], A.sun_color[1], A.sun_color[2], 1));
    cw_node_set(W.sun, "energy", cw_val_float(A.sun_lux * LUX));
    cw_node_set(W.sun, "shadow", cw_val_bool(true));
    cw_node_set(W.sun, "shadow_size", cw_val_int(4096));
    cw_node_set(W.sun, "shadow_bias", cw_val_float(-0.0004f));
    cw_node_set(W.sun, "shadow_normal_bias", cw_val_float(0.02f));
    cw_pipeline_add_pass(cw_pipeline_of(cw_scene_app_tree()), &(cw_pass_desc){ .name = "ero_sun_held", .phase = CW_PHASE_SHADOW, .order = 1000,
                                                                              .execute = shadow_hold_exec, .webgpu = true });
    W.cam = cw_node_new("Camera3D", "Cam");
    cw_node_add_child(root, W.cam);
    cw_node_set(W.cam, "fov", cw_val_float(52));
    cw_node_set(W.cam, "near", cw_val_float(0.05f));
    cw_node_set(W.cam, "far", cw_val_float(400));
    cw_node_set(W.cam, "current", cw_val_bool(true));
    cw_node_set(W.cam, "cull_layers", cw_val_int(LAYER_MAIN | LAYER_STONES));
    /* the walls' chunks: each one's level within a pixel on screen, those out of view culled, and (the sun's map being
     * held once drawn) the shadow casters culled as any mesh while it is held (cull_held_casters). The shadow maps draw
     * every chunk at level 0 whatever the camera picked (shadow_lod FULL), so the held map is the whole walls' map.
     * EROSION_VIS=0 none, EROSION_VIS=<lod_error_px>, EROSION_HELD=0 casters kept, EROSION_VISOCC=1 occlusion queries,
     * EROSION_SLOD=CAMERA|LIGHT another shadow_lod (development) */
    const char *vis = getenv("EROSION_VIS");
    if (!(vis && !strcmp(vis, "0"))) {
      cw_node vm = cw_node_new("VisibilityManager", "Visibility");
      cw_node_set(vm, "lod_error_px", cw_val_float(vis && *vis ? (float)atof(vis) : 1.0f));
      cw_node_set(vm, "impostors", cw_val_bool(false));
      cw_node_set(vm, "occlusion_cull", cw_val_bool(getenv("EROSION_VISOCC") && atoi(getenv("EROSION_VISOCC"))));
      cw_node_set(vm, "cull_held_casters", cw_val_bool(!(getenv("EROSION_HELD") && !atoi(getenv("EROSION_HELD")))));
      const char *slod = getenv("EROSION_SLOD");
      cw_node_set(vm, "shadow_lod", cw_val_enum(slod && *slod ? slod : "FULL"));
      cw_node_add_child(root, vm);
    }
    return false;
  }
  if (W.step == 1) {
    for (int k = 0; k < 6 && W.next_mesh < A.mesh_count; k++, W.next_mesh++) {
      const ero_mesh *e = &A.meshes[W.next_mesh];
      if (e->kind == KIND_WALL) add_mesh(W.canyon, e, W.rock, LAYER_MAIN, NULL);
      else if (e->kind == KIND_SAND) add_mesh(W.canyon, e, W.sand, LAYER_MAIN | LAYER_MIRROR, W.sand_far);
      else if (e->kind == KIND_STONES) add_mesh(W.canyon, e, W.stone, LAYER_STONES | LAYER_MIRROR, W.stone_far);
      else add_mesh(W.canyon, e, W.rock, LAYER_MIRROR, W.rock_far);
    }
    /* (the sand's broad noise worked out beside the meshes, a block of rows a step) */
    if (!W.noise_done) W.noise_done = sandnoise_step(96);
    *done = 5 + 85 * W.next_mesh / (A.mesh_count ? A.mesh_count : 1);
    if (W.next_mesh >= A.mesh_count && W.noise_done) W.step = 2;
    return false;
  }
  if (W.step == 2) {
    float at[4] = { 0, 0, 1, 1 };
    W.noise = sandnoise_texture(at);
    W.hump = sandnoise_hump_texture();
    sandnoise_free();
    t3_material *sands[2] = { W.sand, W.sand_far };
    for (int i = 0; i < 2; i++) cw_surface_set_texture(sands[i], "erosand", "noise", W.noise), cw_surface_set_texture(sands[i], "erosand", "hump", W.hump), cw_surface_set(sands[i], "erosand", "noiseAt", at, 4);
    build_ball();
    fit_shadow();
    if (!W.sky_built) build_sky(), W.sky_built = true;
    fx_build(W.world, LUX);
    course_build(W.world, LUX);
    shadow_fresh = 2;
    cw_info("erosion: triangles: walls %d, sand %d, stones %d, the reflection's walls %d", tris_of[KIND_WALL], tris_of[KIND_SAND], tris_of[KIND_STONES], tris_of[KIND_MIRROR_WALL]);
    reflections_build(); /* (made with the live one too, so a run of either loads in the same frames) */
    W.step = 3;
    *done = 90;
    return false;
  }
  if (W.step == 3) {
    /* (the captures are made by the frames' pipeline, one a frame, under the page that continues the loading screen) */
    int k = reflections_baked();
    *done = 90 + 10 * k / (RF.n ? RF.n : 1);
    if (k < RF.n) return false;
    cw_info("erosion: the ball's reflection baked at %d places along the course, every %.2f m", RF.n, RF.spacing);
    W.step = 4;
    *done = 100;
    return true;
  }
  *done = 100;
  return true;
}

int world_triangles(void) { return W.triangles; }

/* the course is drawn and only its reflections are being captured (they need frames: the warm-up hands over to them) */
bool world_baking(void) { return W.step == 3; }
float world_bake_progress(void) { return RF.n ? (float)RF.done / (float)RF.n : 0; }

void world_trail(float ax, float az, float bx, float bz, float oa, float ob) { (void)ax, (void)az, (void)bx, (void)bz, (void)oa, (void)ob; }

void world_frame(const world_view *v, float dt) {
  /* (no view yet: the frame a run begins on, before the walk has placed the camera, keeps the last one) */
  if (W.step < 4 || v->fov <= 0) return;
  cw_node3d_set_position(W.cam, V3(v->cam[0], v->cam[1], v->cam[2]));
  cw_node3d_look_at(W.cam, V3(v->aim[0], v->aim[1], v->aim[2]), V3(0, 1, 0));
  cw_node_set(W.cam, "fov", cw_val_float(v->fov));
  cw_node3d_set_position(W.ball, V3(v->ball[0], v->ball[1], v->ball[2]));
  cw_node3d_set_quaternion(W.ball, (t3_quat){ v->ball_quat[0], v->ball_quat[1], v->ball_quat[2], v->ball_quat[3] });
  cw_node_set(W.ball, "visible", cw_val_bool(v->ball_on));
  if (cw_node_valid(W.probe)) cw_node3d_set_position(W.probe, V3(v->ball[0], v->ball[1], v->ball[2]));
  else reflections_frame(v->ball);
  const float ball[4] = { v->ball[0], v->ball[1], v->ball[2], BALL_RADIUS }, light[4] = { 1, LUX, v->ball_on ? 1.f : 0.f, 0 };
  const char *names[4] = { "erorock", "erosand", "erostone", "eroline" };
  for (int i = 0; i < 4; i++) {
    cw_surface_set_global(names[i], "ball", ball, 4);
    cw_surface_set_global(names[i], "light", light, 4);
  }
  fx_frame(v, dt);
}
