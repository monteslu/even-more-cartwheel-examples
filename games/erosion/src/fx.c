/* erosion: what moves in Erosion's canyon besides the ball (port.h), after his streams.js and ball.js.
 *
 *   the streams  sand pouring from the lips of the crack and the overhangs (streams.js): ribbons from where each
 *                leaves the rock to the sand, turned to the camera about the vertical (here on the CPU, for the
 *                program has no named attributes), in his threads and dashes (shaders/erostream.mjs), lit by the
 *                sun where the shadow map lets it through (the engine's sun on a Lambert ribbon facing it: his
 *                lit) scattered forwards (his phase), and a little light from above; added to the frame
 *   the groove   ball.js's trail: in each cell of a grid laid on the ground (here world-locked, 512 cells of
 *                3.5 cm round the ball, wrapped), how near the ball's lowest point passed and how far it had rolled
 *                by then (his stamp()), read by the sand (shaders/erosand.mjs); laid behind it as if it had rolled
 *                there when the walk starts somewhere (his lay())
 *   the dust     his puffs: let go behind it every few centimetres it rolls, swelling and thinning as they drift
 *                (shaders/erodust.mjs), as light as what is round it
 *   its light    his measureSunlit(): how much of the ball is in the sun, from points over its sunward side, each
 *                tested here against the bake's coarse walls (his reads the shadow map); his spotlight at its
 *                middle pointing up, as strong as that makes it; and the scratches' glint (shaders/erosteel.mjs) */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/surface.h"
#include "port.h"

#define TRAIL_N 512
#define TRAIL_CELL 0.035f
#define TRAIL_REACH 0.3f
#define PUFFS 64
#define PUFF_LIFE 1.9f
#define SEGMENTS 64
#define SUNLIT 32
#define GRID_CELL 1.0f

static const float GROOVE_FADE[2] = { 9, 24 };
static const float SAND[3] = { 0.48f, 0.355f, 0.255f }, ROCK_MEAN[3] = { 0.54f, 0.38f, 0.262f };

static struct {
  bool built;
  float lux;
  /* the groove */
  t3_texture *trail;
  uint16_t *texels;
  int col_owner[TRAIL_N], row_owner[TRAIL_N];
  float odometer, last[3];
  bool have_last, dirty;
  /* the streams */
  t3_mesh *streams;
  t3_attribute *stream_pos;
  int stream_n;
  float stream_cam[3];
  /* the dust */
  t3_mesh *dust;
  t3_attribute *dust_pos, *dust_life;
  float born[PUFFS][4], drift[PUFFS][4], since;
  int next;
  uint32_t rnd;
  /* the ball's light */
  cw_node spot;
  float share, spot_energy;
  int frames;
  /* the coarse walls in a grid over xz, for the sun test */
  float gx0, gz0;
  int gw, gh;
  int *cell_start, *cell_tris;
  const float **tri_v; /* three vertex pointers a triangle */
  int tri_n;
  float steel_param[4];
  int sand_mesh;
  float dust_light[3], time;
  cw_node parent, markers[8];
  t3_material *marker_mats[8]; /* (each carries the line's surface, which holds it until taken off) */
  int marker_n;
} F;

static uint16_t half(float f) {
  uint32_t x;
  memcpy(&x, &f, 4);
  uint32_t sign = (x >> 16) & 0x8000, mant = x & 0x7fffff;
  int e = (int)((x >> 23) & 0xff) - 127 + 15;
  if (e <= 0) return (uint16_t)sign;
  if (e >= 31) return (uint16_t)(sign | 0x7bff);
  return (uint16_t)(sign | (uint32_t)e << 10 | mant >> 13);
}
static float halff(uint16_t h) {
  uint32_t sign = (uint32_t)(h & 0x8000) << 16, e = (h >> 10) & 0x1f, m = h & 0x3ff, x = e ? sign | (e - 15 + 127) << 23 | m << 13 : sign;
  float f;
  memcpy(&f, &x, 4);
  return f;
}
static float rnd(void) {
  F.rnd = F.rnd * 1664525u + 1013904223u;
  return (float)(F.rnd >> 8) / 16777216.0f;
}
static float smooth(float a, float b, float x) {
  float t = (x - a) / (b - a);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

/* ── the groove ── */
static int wrapi(int i) { return ((i % TRAIL_N) + TRAIL_N) % TRAIL_N; }
static uint16_t *texel(int ci, int cj) { return F.texels + ((size_t)wrapi(cj) * TRAIL_N + (size_t)wrapi(ci)) * 4; }
static void clear_texel(uint16_t *t) { t[0] = half(10), t[1] = half(-1e5f), t[2] = 0, t[3] = half(1); }

/* the window round (x, z): rows and columns that belonged to cells now out of it start again */
static void trail_window(float x, float z) {
  int ci = (int)floorf(x / TRAIL_CELL), cj = (int)floorf(z / TRAIL_CELL);
  for (int i = ci - TRAIL_N / 2; i < ci + TRAIL_N / 2; i++) {
    int w = wrapi(i);
    if (F.col_owner[w] == i) continue;
    F.col_owner[w] = i;
    for (int j = 0; j < TRAIL_N; j++) clear_texel(F.texels + ((size_t)j * TRAIL_N + (size_t)w) * 4);
    F.dirty = true;
  }
  for (int j = cj - TRAIL_N / 2; j < cj + TRAIL_N / 2; j++) {
    int w = wrapi(j);
    if (F.row_owner[w] == j) continue;
    F.row_owner[w] = j;
    for (int i = 0; i < TRAIL_N; i++) clear_texel(F.texels + ((size_t)w * TRAIL_N + (size_t)i) * 4);
    F.dirty = true;
  }
}

/* his stamp(): the cells within reach of the pass from a to b, the odometer oa and ob at its ends */
static void stamp(float ax, float az, float bx, float bz, float oa, float ob) {
  float lo_x = fminf(ax, bx) - TRAIL_REACH, hi_x = fmaxf(ax, bx) + TRAIL_REACH, lo_z = fminf(az, bz) - TRAIL_REACH, hi_z = fmaxf(az, bz) + TRAIL_REACH;
  float bax = bx - ax, baz = bz - az, bb = fmaxf(bax * bax + baz * baz, 1e-8f);
  for (int cj = (int)floorf(lo_z / TRAIL_CELL); cj <= (int)floorf(hi_z / TRAIL_CELL); cj++)
    for (int ci = (int)floorf(lo_x / TRAIL_CELL); ci <= (int)floorf(hi_x / TRAIL_CELL); ci++) {
      if (F.col_owner[wrapi(ci)] != ci || F.row_owner[wrapi(cj)] != cj) continue;
      float px = ((float)ci + 0.5f) * TRAIL_CELL - ax, pz = ((float)cj + 0.5f) * TRAIL_CELL - az;
      float h = (px * bax + pz * baz) / bb;
      h = h < 0 ? 0 : h > 1 ? 1 : h;
      float dx = px - bax * h, dz = pz - baz * h, d = sqrtf(dx * dx + dz * dz);
      if (d >= TRAIL_REACH) continue;
      uint16_t *t = texel(ci, cj);
      float was_d = halff(t[0]), was_o = halff(t[1]);
      float faded = smooth(GROOVE_FADE[0], GROOVE_FADE[1], ob - was_o);
      if (d < was_d + faded) t[0] = half(d), t[1] = half(oa + (ob - oa) * h), F.dirty = true;
    }
}

/* the walk's ball at a time (its table, as walk.c reads it) */
static void walk_ball(float time, float out[3]) {
  float f = fmodf(time, A.walk_period);
  if (f < 0) f += A.walk_period;
  f /= A.walk_dt;
  int i = (int)floorf(f) % A.walk_n, j = (i + 1) % A.walk_n;
  float a = f - floorf(f);
  for (int k = 0; k < 3; k++) out[k] = A.walk[i * 12 + 5 + k] + (A.walk[j * 12 + 5 + k] - A.walk[i * 12 + 5 + k]) * a;
}

/* his lay(): the groove behind the ball, as if it had rolled the walk's line to where it is (at walk time `tour`) */
static void lay(float tour, const float ball[3]) {
  float at[3] = { ball[0], ball[1], ball[2] }, back = 0;
  for (float s = tour - A.walk_dt; back < GROOVE_FADE[1] && s > tour - 60; s -= A.walk_dt) {
    float p[3];
    walk_ball(s, p);
    float dx = at[0] - p[0], dz = at[2] - p[2], m = sqrtf(dx * dx + dz * dz);
    if (m > 2) break;
    stamp(p[0], p[2], at[0], at[2], F.odometer - back - m, F.odometer - back);
    back += m;
    memcpy(at, p, 12);
  }
}

static void build_trail(void) {
  F.texels = malloc(sizeof(uint16_t) * 4 * TRAIL_N * TRAIL_N);
  for (size_t i = 0; i < (size_t)TRAIL_N * TRAIL_N; i++) clear_texel(F.texels + i * 4);
  for (int i = 0; i < TRAIL_N; i++) F.col_owner[i] = F.row_owner[i] = 0x7fffffff;
  F.trail = t3_data_texture_new_typed(TRAIL_N, TRAIL_N, F.texels, T3_HALF_FLOAT_TYPE);
  F.trail->mag_filter = F.trail->min_filter = T3_LINEAR;
  F.trail->wrap_s = F.trail->wrap_t = T3_REPEAT;
  F.trail->generate_mipmaps = false;
  F.trail->flip_y = false;
  cw_surface_set_global_texture("erosand", "trail", F.trail);
}

static void trail_frame(const world_view *v, bool jumped) {
  float low[3] = { v->ball[0], v->ball[1] - BALL_RADIUS + BALL_SUNK, v->ball[2] };
  trail_window(low[0], low[2]);
  if (!F.have_last || jumped) {
    F.have_last = true;
    if (v->walking) lay(v->tour, low);
  } else {
    float dx = low[0] - F.last[0], dz = low[2] - F.last[2], moved = sqrtf(dx * dx + dz * dz);
    if (moved > 1e-4f) stamp(F.last[0], F.last[2], low[0], low[2], F.odometer, F.odometer + moved), F.odometer += moved;
  }
  memcpy(F.last, low, 12);
  if (F.dirty) {
    size_t n = sizeof(uint16_t) * 4 * TRAIL_N * TRAIL_N;
    memcpy(F.trail->pixels, F.texels, n);
    F.trail->version++;
    F.dirty = false;
  }
  /* metres a texel, texels across, the odometer, the window's half width */
  const float at[4] = { TRAIL_CELL, TRAIL_N, F.odometer, TRAIL_CELL * (TRAIL_N / 2 - 2) };
  cw_surface_set_global("erosand", "trailAt", at, 4);
}

/* ── the streams ── */
static t3_material *additive_lambert(const char *surface, t3_texture *uv1_map) {
  t3_material *m = t3_mesh_lambert_material_new(0xffffff);
  m->transparent = true;
  m->depth_write = false;
  m->blending = T3_ADDITIVE_BLENDING;
  m->light_map = uv1_map, t3_retain(uv1_map);
  m->light_map_intensity = 0;
  cw_surface_apply(m, surface);
  return m;
}

static t3_texture *black_map(void) {
  const uint8_t k[4] = { 0, 0, 0, 255 };
  t3_texture *t = t3_data_texture_new(1, 1, k);
  t->channel = 1;
  return t;
}

static void build_streams(cw_node parent, t3_texture *black) {
  int n = A.stream_count, rows = SEGMENTS + 1, count = n * rows * 2;
  F.stream_n = n;
  if (!n) return;
  float *pos = calloc((size_t)count * 3, sizeof(float)), *nor = malloc(sizeof(float) * 3 * (size_t)count);
  float *uv0 = malloc(sizeof(float) * 2 * (size_t)count), *uv1 = malloc(sizeof(float) * 2 * (size_t)count);
  uint32_t *idx = malloc(sizeof(uint32_t) * 6 * SEGMENTS * (size_t)n);
  int ni = 0;
  for (int s = 0; s < n; s++) {
    const float *S = &A.streams[s * 6];
    float fall = S[2] - S[3], half_w = (powf(fmaxf(fall, 0), 0.75f) * 0.014f + 0.005f) * 3.5f + 0.03f;
    for (int r = 0; r < rows; r++)
      for (int side = 0; side < 2; side++) {
        int i = (s * rows + r) * 2 + side;
        memcpy(&nor[i * 3], A.to_sun, 12);
        uv0[i * 2] = (float)(side * 2 - 1) * half_w, uv0[i * 2 + 1] = (float)r / SEGMENTS * fall;
        uv1[i * 2] = S[4], uv1[i * 2 + 1] = S[5];
      }
    for (int r = 0; r < SEGMENTS; r++) {
      uint32_t a = (uint32_t)((s * rows + r) * 2);
      /* (wound so the side turned to the camera is the front) */
      idx[ni++] = a, idx[ni++] = a + 1, idx[ni++] = a + 2, idx[ni++] = a + 1, idx[ni++] = a + 3, idx[ni++] = a + 2;
    }
  }
  t3_geometry *g = t3_geometry_new();
  F.stream_pos = t3_attribute_new(T3_FLOAT32, pos, count, 3);
  F.stream_pos->usage = T3_DYNAMIC_DRAW;
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, F.stream_pos);
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, nor, count, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv0, count, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv1, count, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV1, at), t3_release(at);
  at = t3_attribute_new(T3_UINT32, idx, ni, 1);
  t3_geometry_set_index(g, at), t3_release(at);
  free(pos), free(nor), free(uv0), free(uv1), free(idx);
  g->bounding_sphere = (t3_sphere){ { 0, 0, 0 }, 1e4f };
  g->has_bounding_sphere = true;
  t3_material *m = additive_lambert("erostream", black);
  F.streams = t3_mesh_new(g, m);
  t3_release(g), t3_release(m);
  F.streams->base.frustum_culled = false;
  F.streams->base.render_order = 2;
  F.streams->base.cast_shadow = false, F.streams->base.receive_shadow = true;
  t3_object_set_layers(&F.streams->base, 1);
  cw_node node = cw_node_new("Node3D", "Streams");
  cw_node_add_child(parent, node);
  cw_node3d_set_object(node, &F.streams->base);
  t3_release(F.streams);
  F.stream_cam[1] = -1e9f;
}

/* each ribbon turned to the camera about the vertical */
static void streams_frame(const world_view *v, float time) {
  if (!F.stream_n) return;
  const float sky[4] = { 0.01f * 10 / (4 * 3.14159265f) * A.sun_lux * F.lux, time, 0, 0 };
  cw_surface_set_global("erostream", "look", sky, 4);
  if (fabsf(v->cam[0] - F.stream_cam[0]) + fabsf(v->cam[2] - F.stream_cam[2]) < 1e-4f) return;
  memcpy(F.stream_cam, v->cam, 12);
  float *p = t3_attribute_f32(F.stream_pos);
  int rows = SEGMENTS + 1;
  for (int s = 0; s < F.stream_n; s++) {
    const float *S = &A.streams[s * 6];
    float tx = v->cam[0] - S[0], tz = v->cam[2] - S[1], l = sqrtf(tx * tx + tz * tz);
    if (l < 1e-4f) l = 1e-4f;
    float ax = -tz / l, az = tx / l;
    float fall = S[2] - S[3], half_w = (powf(fmaxf(fall, 0), 0.75f) * 0.014f + 0.005f) * 3.5f + 0.03f;
    for (int r = 0; r < rows; r++) {
      float y = S[2] + (S[3] - S[2]) * (float)r / SEGMENTS;
      for (int side = 0; side < 2; side++) {
        float k = (float)(side * 2 - 1) * half_w;
        float *q = &p[((s * rows + r) * 2 + side) * 3];
        q[0] = S[0] + ax * k, q[1] = y, q[2] = S[1] + az * k;
      }
    }
  }
  F.stream_pos->version++;
}

/* ── the dust ── */
static void build_dust(cw_node parent, t3_texture *black) {
  int count = PUFFS * 4;
  float *pos = calloc((size_t)count * 3, sizeof(float)), *nor = malloc(sizeof(float) * 3 * (size_t)count);
  float *uv0 = malloc(sizeof(float) * 2 * (size_t)count), *uv1 = calloc((size_t)count * 2, sizeof(float));
  uint32_t *idx = malloc(sizeof(uint32_t) * 6 * PUFFS);
  static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
  for (int i = 0; i < PUFFS; i++) {
    for (int c = 0; c < 4; c++) {
      int v = i * 4 + c;
      nor[v * 3] = 0, nor[v * 3 + 1] = 1, nor[v * 3 + 2] = 0;
      uv0[v * 2] = corner[c][0], uv0[v * 2 + 1] = corner[c][1];
      pos[v * 3 + 1] = -50;
    }
    uint32_t a = (uint32_t)(i * 4);
    idx[i * 6] = a, idx[i * 6 + 1] = a + 1, idx[i * 6 + 2] = a + 2, idx[i * 6 + 3] = a, idx[i * 6 + 4] = a + 2, idx[i * 6 + 5] = a + 3;
    F.born[i][3] = -100;
  }
  t3_geometry *g = t3_geometry_new();
  F.dust_pos = t3_attribute_new(T3_FLOAT32, pos, count, 3);
  F.dust_pos->usage = T3_DYNAMIC_DRAW;
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, F.dust_pos);
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, nor, count, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv0, count, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, at), t3_release(at);
  F.dust_life = t3_attribute_new(T3_FLOAT32, uv1, count, 2);
  F.dust_life->usage = T3_DYNAMIC_DRAW;
  t3_geometry_set_attribute(g, T3_ATTR_UV1, F.dust_life);
  at = t3_attribute_new(T3_UINT32, idx, PUFFS * 6, 1);
  t3_geometry_set_index(g, at), t3_release(at);
  free(pos), free(nor), free(uv0), free(uv1), free(idx);
  g->bounding_sphere = (t3_sphere){ { 0, 0, 0 }, 1e4f };
  g->has_bounding_sphere = true;
  t3_material *m = t3_mesh_lambert_material_new(0x000000);
  m->transparent = true;
  m->depth_write = false;
  m->side = T3_DOUBLE_SIDE;
  m->light_map = black, t3_retain(black);
  m->light_map_intensity = 0;
  cw_surface_apply(m, "erodust");
  F.dust = t3_mesh_new(g, m);
  t3_release(g), t3_release(m);
  F.dust->base.frustum_culled = false;
  F.dust->base.render_order = 3;
  F.dust->base.cast_shadow = F.dust->base.receive_shadow = false;
  t3_object_set_layers(&F.dust->base, 1);
  cw_node node = cw_node_new("Node3D", "Dust");
  cw_node_add_child(parent, node);
  cw_node3d_set_object(node, &F.dust->base);
  t3_release(F.dust);
}

static void dust_frame(const world_view *v, float time, float moved, float dx, float dz, const float light[3]) {
  F.since += moved;
  if (moved > 1e-4f && F.since > 0.04f && v->ball_on) {
    F.since = 0;
    float ux = dx / moved, uz = dz / moved, side = (rnd() - 0.5f) * 0.34f, back = 0.3f + 0.22f * rnd();
    int k = F.next++ % PUFFS;
    F.born[k][0] = v->ball[0] - ux * back - uz * side, F.born[k][1] = v->ball[1] - BALL_RADIUS + BALL_SUNK;
    F.born[k][2] = v->ball[2] - uz * back + ux * side, F.born[k][3] = time;
    float r2 = rnd();
    F.drift[k][0] = -ux * (0.1f + 0.3f * rnd()) - uz * side * 1.6f, F.drift[k][1] = 0.06f + 0.3f * r2 * r2;
    F.drift[k][2] = -uz * (0.1f + 0.3f * rnd()) + ux * side * 1.6f, F.drift[k][3] = 0.7f + 0.6f * rnd();
  }
  float *p = t3_attribute_f32(F.dust_pos), *life = t3_attribute_f32(F.dust_life);
  static const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
  for (int i = 0; i < PUFFS; i++) {
    float age = (time - F.born[i][3]) / PUFF_LIFE;
    bool alive = age >= 0 && age <= 1;
    float slowed = 1 - expf(age * -2.2f), size = (sqrtf(fmaxf(age, 0)) * 0.3f + 0.04f) * F.drift[i][3];
    float mid[3] = { F.born[i][0] + F.drift[i][0] * slowed, F.born[i][1] + F.drift[i][1] * slowed + size * 0.55f, F.born[i][2] + F.drift[i][2] * slowed };
    float tx = v->cam[0] - mid[0], ty = v->cam[1] - mid[1], tz = v->cam[2] - mid[2], tl = sqrtf(tx * tx + ty * ty + tz * tz);
    if (tl < 1e-4f) tl = 1e-4f;
    float ax = tz, az = -tx, al = sqrtf(ax * ax + az * az);
    if (al < 1e-4f) al = 1e-4f;
    ax /= al, az /= al;
    /* above = towards x aside */
    float fx = tx / tl, fy = ty / tl, fz = tz / tl;
    float bx = fy * az - fz * 0, by = fz * ax - fx * az, bz = fx * 0 - fy * ax;
    for (int c = 0; c < 4; c++) {
      float *q = &p[(i * 4 + c) * 3];
      if (!alive) { q[0] = 0, q[1] = -50, q[2] = 0; continue; }
      q[0] = mid[0] + ax * corner[c][0] * size + bx * corner[c][1] * size;
      q[1] = mid[1] + by * corner[c][1] * size;
      q[2] = mid[2] + az * corner[c][0] * size + bz * corner[c][1] * size;
      life[(i * 4 + c) * 2] = age, life[(i * 4 + c) * 2 + 1] = F.drift[i][3] + F.born[i][0] * 3.7f;
    }
  }
  F.dust_pos->version++, F.dust_life->version++;
  const float colour[4] = { SAND[0] * 1.5f * light[0], SAND[1] * 1.5f * light[1], SAND[2] * 1.5f * light[2], 0 };
  cw_surface_set_global("erodust", "light", colour, 4);
}

/* ── the sun on the ball ── */
static void build_grid(void) {
  int tris = 0;
  float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
  for (int i = 0; i < A.mesh_count; i++) {
    const ero_mesh *e = &A.meshes[i];
    if (e->kind != KIND_MIRROR_WALL) continue;
    tris += e->ni / 3;
    for (int v = 0; v < e->nv; v++) lo[0] = fminf(lo[0], e->pos[v * 3]), hi[0] = fmaxf(hi[0], e->pos[v * 3]), lo[1] = fminf(lo[1], e->pos[v * 3 + 2]), hi[1] = fmaxf(hi[1], e->pos[v * 3 + 2]);
  }
  F.gx0 = lo[0] - 1, F.gz0 = lo[1] - 1;
  F.gw = (int)ceilf((hi[0] - lo[0] + 2) / GRID_CELL), F.gh = (int)ceilf((hi[1] - lo[1] + 2) / GRID_CELL);
  F.tri_n = tris;
  F.tri_v = malloc(sizeof(float *) * 3 * (size_t)tris);
  int *counts = calloc((size_t)F.gw * F.gh + 1, sizeof(int));
  int t = 0;
  for (int pass = 0; pass < 2; pass++) {
    t = 0;
    for (int i = 0; i < A.mesh_count; i++) {
      const ero_mesh *e = &A.meshes[i];
      if (e->kind != KIND_MIRROR_WALL) continue;
      for (int k = 0; k < e->ni; k += 3, t++) {
        const float *a = &e->pos[e->idx[k] * 3], *b = &e->pos[e->idx[k + 1] * 3], *c = &e->pos[e->idx[k + 2] * 3];
        if (pass == 0) F.tri_v[t * 3] = a, F.tri_v[t * 3 + 1] = b, F.tri_v[t * 3 + 2] = c;
        int x0 = (int)floorf((fminf(a[0], fminf(b[0], c[0])) - F.gx0) / GRID_CELL), x1 = (int)floorf((fmaxf(a[0], fmaxf(b[0], c[0])) - F.gx0) / GRID_CELL);
        int z0 = (int)floorf((fminf(a[2], fminf(b[2], c[2])) - F.gz0) / GRID_CELL), z1 = (int)floorf((fmaxf(a[2], fmaxf(b[2], c[2])) - F.gz0) / GRID_CELL);
        for (int z = z0; z <= z1; z++)
          for (int x = x0; x <= x1; x++) {
            int cell = z * F.gw + x;
            if (pass == 0) counts[cell + 1]++;
            else F.cell_tris[counts[cell]++] = t;
          }
      }
    }
    if (pass == 0) {
      for (int c = 0; c < F.gw * F.gh; c++) counts[c + 1] += counts[c];
      F.cell_start = malloc(sizeof(int) * ((size_t)F.gw * F.gh + 1));
      memcpy(F.cell_start, counts, sizeof(int) * ((size_t)F.gw * F.gh + 1));
      F.cell_tris = malloc(sizeof(int) * (size_t)(counts[F.gw * F.gh] + 1));
    }
  }
  free(counts);
  cw_info("erosion: the sun test over %d coarse wall triangles in %d x %d cells", tris, F.gw, F.gh);
}

static bool hits(const float o[3], const float d[3], const float *a, const float *b, const float *c) {
  float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
  float p[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
  float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
  if (fabsf(det) < 1e-9f) return false;
  float inv = 1 / det, s[3] = { o[0] - a[0], o[1] - a[1], o[2] - a[2] };
  float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv;
  if (u < 0 || u > 1) return false;
  float q[3] = { s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0] };
  float w = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
  if (w < 0 || u + w > 1) return false;
  return (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv > 1e-3f;
}

/* the sun reaches p (nothing of the coarse walls between it and the sky) */
static bool in_sun(const float p[3]) {
  const float *d = A.to_sun;
  float reach = (40 - p[1]) / fmaxf(d[1], 0.05f), horizontal = reach * sqrtf(d[0] * d[0] + d[2] * d[2]);
  int last = -1;
  for (float h = 0; h <= horizontal + GRID_CELL; h += GRID_CELL * 0.25f) {
    float k = horizontal > 1e-4f ? h / horizontal * reach : 0;
    int x = (int)floorf((p[0] + d[0] * k - F.gx0) / GRID_CELL), z = (int)floorf((p[2] + d[2] * k - F.gz0) / GRID_CELL);
    if (x < 0 || z < 0 || x >= F.gw || z >= F.gh) break;
    int cell = z * F.gw + x;
    if (cell == last) continue;
    last = cell;
    for (int i = F.cell_start[cell]; i < F.cell_start[cell + 1]; i++) {
      int t = F.cell_tris[i];
      if (hits(p, d, F.tri_v[t * 3], F.tri_v[t * 3 + 1], F.tri_v[t * 3 + 2])) return false;
    }
    if (horizontal < 1e-4f) break;
  }
  return true;
}

/* his measureSunlit(): of SUNLIT points over its sunward side, spread evenly over its disc as the sun sees it, the
 * share in the light */
static float measure_sunlit(const float c[3]) {
  const float *s = A.to_sun;
  float ax = s[1] * 0 - s[2] * 1, ay = s[2] * 0 - s[0] * 0, az = s[0] * 1 - s[1] * 0; /* toSun x up */
  float al = sqrtf(ax * ax + ay * ay + az * az);
  ax /= al, ay /= al, az /= al;
  float ox = s[1] * az - s[2] * ay, oy = s[2] * ax - s[0] * az, oz = s[0] * ay - s[1] * ax;
  int lit = 0;
  for (int i = 0; i < SUNLIT; i++) {
    float out = sqrtf(((float)i + 0.5f) / SUNLIT) * 0.95f, turn = (float)i * 2.39996f, up = sqrtf(1 - out * out) * BALL_RADIUS;
    float cs = cosf(turn) * BALL_RADIUS * out, sn = sinf(turn) * BALL_RADIUS * out;
    float p[3] = { c[0] + s[0] * up + ax * cs + ox * sn, c[1] + s[1] * up + ay * cs + oy * sn, c[2] + s[2] * up + az * cs + oz * sn };
    lit += in_sun(p);
  }
  return (float)lit / SUNLIT;
}

static void build_spot(cw_node parent) {
  F.spot = cw_node_new("SpotLight3D", "BallLight");
  cw_node_add_child(parent, F.spot);
  cw_node_set(F.spot, "color", cw_val_color(A.sun_color[0], A.sun_color[1], A.sun_color[2], 1));
  cw_node_set(F.spot, "energy", cw_val_float(0));
  cw_node_set(F.spot, "angle", cw_val_float(1.4f));
  cw_node_set(F.spot, "penumbra", cw_val_float(1));
  cw_node_set(F.spot, "decay", cw_val_float(2));
  cw_node_set(F.spot, "range", cw_val_float(0));
  cw_node_set(F.spot, "shadow", cw_val_bool(false));
}

static void spot_frame(const world_view *v) {
  if (F.frames++ % 4 == 0) F.share = v->ball_on ? measure_sunlit(v->ball) : 0;
  /* E ρ r² / 4 a steradian, BALL.spot.gain (6) times over */
  float strong = v->ball_on ? A.sun_lux * F.lux * 0.6f * BALL_RADIUS * BALL_RADIUS / 4 * F.share * 6 : 0;
  F.spot_energy += (strong - F.spot_energy) * 0.25f;
  cw_node_set(F.spot, "energy", cw_val_float(fminf(F.spot_energy, 1e5f)));
  cw_node3d_set_position(F.spot, (t3_vec3){ v->ball[0], v->ball[1], v->ball[2] });
  cw_node3d_look_at(F.spot, (t3_vec3){ v->ball[0], v->ball[1] + 4, v->ball[2] }, (t3_vec3){ 0, 0, 1 });
  /* the scratches' glint: the sun's irradiance where the ball is in it */
  const float sun[4] = { A.sun_color[0] * A.sun_lux * F.lux * F.share, A.sun_color[1] * A.sun_lux * F.lux * F.share, A.sun_color[2] * A.sun_lux * F.lux * F.share, 0 };
  cw_surface_set_global("erosteel", "sun", sun, 4);
}

void fx_register_surfaces(void) {
  static const cw_surface_param stream[] = { { "look", CW_SURFACE_VEC4, .value = { 0, 0, 0, 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "erostream", .params = stream, .param_count = 1 });
  static const cw_surface_param dust[] = { { "light", CW_SURFACE_VEC4, .value = { 0, 0, 0, 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "erodust", .params = dust, .param_count = 1 });
  static const cw_surface_param line[] = { { "light", CW_SURFACE_VEC4, .value = { 1, 1, 1, 0 } }, { "ball", CW_SURFACE_VEC4, .value = { 0, -100, 0, BALL_RADIUS } } };
  cw_surface_register(&(cw_surface_desc){ .name = "eroline", .params = line, .param_count = 2 });
  static const cw_surface_param fall[] = { { "light", CW_SURFACE_VEC4, .value = { 0, 0, 0, 0 } } };
  cw_surface_register(&(cw_surface_desc){ .name = "erofall", .params = fall, .param_count = 1 });
}

/* the groove smoothed over (a run starts, the walk jumps): laid again from where the ball is */
void fx_reset_trail(void) {
  if (!F.built) return;
  for (size_t i = 0; i < (size_t)TRAIL_N * TRAIL_N; i++) clear_texel(F.texels + i * 4);
  F.have_last = false, F.dirty = true;
}

/* the course's effects taken down (their nodes go with the world's) */
void fx_unload(void) {
  if (!F.built) return;
  cw_surface_set_global_texture("erosand", "trail", NULL);
  t3_release(F.trail);
  if (F.stream_pos) t3_release(F.stream_pos);
  t3_release(F.dust_pos), t3_release(F.dust_life);
  free(F.texels), free(F.cell_start), free(F.cell_tris), free(F.tri_v);
  for (int i = 0; i < F.marker_n; i++)
    if (F.marker_mats[i]) cw_surface_remove(F.marker_mats[i], "eroline");
  memset(&F, 0, sizeof F);
}

void fx_build(cw_node parent, float lux) {
  memset(&F, 0, sizeof F);
  F.lux = lux;
  F.rnd = 1;
  F.sand_mesh = -1, F.parent = parent;
  F.dust_light[0] = F.dust_light[1] = F.dust_light[2] = 1;
  t3_texture *black = black_map();
  build_trail();
  build_grid();
  build_streams(parent, black);
  build_dust(parent, black);
  build_spot(parent);
  t3_release(black);
  F.built = true;
}

/* the light by the ball (for the dust): the sand's baked light where it lies, which carries what its walls send it */
/* the bake's light of the sand within 1.5 m of (x, z): its mean, as the vertices carry it (false: none there) */
static bool light_at(float x, float z, float out[3]) {
  if (F.sand_mesh < 0)
    for (int i = 0; i < A.mesh_count; i++)
      if (A.meshes[i].kind == KIND_SAND) F.sand_mesh = i;
  if (F.sand_mesh < 0) return false;
  const ero_mesh *e = &A.meshes[F.sand_mesh];
  /* a coarse scan of every 97th vertex for the nearest, then the vertices about it in the list (the sand's vertices
   * lie in the list as they lie on the ground, near ones near) */
  float best = 1e18f;
  int bi = 0;
  for (int v = 0; v < e->nv; v += 97) {
    float dx = e->pos[v * 3] - x, dz = e->pos[v * 3 + 2] - z, d = dx * dx + dz * dz;
    if (d < best) best = d, bi = v;
  }
  int from = bi - 6000 < 0 ? 0 : bi - 6000, to = bi + 6000 > e->nv ? e->nv : bi + 6000;
  float sum[3] = { 0, 0, 0 }, w = 0;
  for (int v = from; v < to; v++) {
    float dx = e->pos[v * 3] - x, dz = e->pos[v * 3 + 2] - z;
    if (dx * dx + dz * dz > 1.5f * 1.5f) continue;
    for (int k = 0; k < 3; k++) sum[k] += e->light[v * 3 + k];
    w += 1;
  }
  if (w <= 0) return false;
  for (int k = 0; k < 3; k++) out[k] = sum[k] / w;
  return true;
}

bool fx_light_at(float x, float z, float out[3]) { return F.built && light_at(x, z, out); }

/* a burst of dust at `at` (a stone landing, the ball's hard landing): `count` puffs thrown out round it and up, `size`
 * times a rolling puff's size */
void fx_burst(const float at[3], int count, float size) {
  if (!F.built) return;
  for (int n = 0; n < count; n++) {
    int k = F.next++ % PUFFS;
    float ang = rnd() * 6.2831853f, out = 0.25f + 0.9f * rnd();
    F.born[k][0] = at[0] + cosf(ang) * 0.15f, F.born[k][1] = at[1], F.born[k][2] = at[2] + sinf(ang) * 0.15f, F.born[k][3] = F.time - 0.05f * rnd();
    F.drift[k][0] = cosf(ang) * out, F.drift[k][1] = 0.15f + 0.5f * rnd(), F.drift[k][2] = sinf(ang) * out;
    F.drift[k][3] = size * (0.9f + 0.8f * rnd());
  }
}

/* the bake's light up a column of the slot over (x, z): the walls' light within 3 m of it, in `n` bands from y0 to y1
 * (out: n rgb); a band no wall reaches takes its neighbours' (false: no wall near). Read from the reflection's coarse
 * walls, which carry the same bake as the full ones in fewer vertices: one scan a stone. */
bool fx_light_column(float x, float z, float y0, float y1, int n, float *out) {
  if (!F.built || n < 1) return false;
  int kind = KIND_WALL;
  for (int i = 0; i < A.mesh_count; i++)
    if (A.meshes[i].kind == KIND_MIRROR_WALL) kind = KIND_MIRROR_WALL;
  float w[16] = { 0 };
  if (n > 16) n = 16;
  memset(out, 0, sizeof(float) * 3 * (size_t)n);
  float step = (y1 - y0) / (float)(n > 1 ? n - 1 : 1);
  for (int i = 0; i < A.mesh_count; i++) {
    const ero_mesh *e = &A.meshes[i];
    if (e->kind != kind) continue;
    for (int v = 0; v < e->nv; v++) {
      const float *p = &e->pos[v * 3];
      float dx = p[0] - x, dz = p[2] - z;
      if (dx * dx + dz * dz > 9) continue;
      float b = (p[1] - y0) / step;
      int k = (int)floorf(b + 0.5f);
      if (k < 0 || k >= n || fabsf(b - (float)k) > 0.75f) continue;
      for (int c = 0; c < 3; c++) out[k * 3 + c] += e->light[v * 3 + c];
      w[k] += 1;
    }
  }
  bool any = false;
  for (int k = 0; k < n; k++)
    if (w[k] > 0) { any = true; for (int c = 0; c < 3; c++) out[k * 3 + c] /= w[k]; }
  if (!any) return false;
  /* (the empty bands from the nearest full one) */
  for (int k = 0; k < n; k++) {
    if (w[k] > 0) continue;
    int near = -1;
    for (int d = 1; d < n && near < 0; d++)
      if (k - d >= 0 && w[k - d] > 0) near = k - d;
      else if (k + d < n && w[k + d] > 0) near = k + d;
    for (int c = 0; c < 3; c++) out[k * 3 + c] = out[near * 3 + c];
  }
  return true;
}

/* the light by the ball, for the dust: as bright as the rock round it */
static void dust_light_at(const world_view *v, float out[3]) {
  float l[3];
  if (!light_at(v->ball[0], v->ball[2], l)) { out[0] = out[1] = out[2] = 1; return; }
  for (int k = 0; k < 3; k++) out[k] = l[k] * F.lux / 3.14159265f * ROCK_MEAN[k];
}

/* the course's lines across the slot: the start line and the checkpoints, a pale band of sand raked level a hand wide,
 * lit by the sun and the bake's light where it lies */
void fx_markers(float start, int count) {
  for (int i = 0; i < F.marker_n; i++) {
    if (cw_node_valid(F.markers[i])) cw_node_free(F.markers[i]);
    if (F.marker_mats[i]) cw_surface_remove(F.marker_mats[i], "eroline"), F.marker_mats[i] = NULL;
  }
  F.marker_n = 0;
  if (!F.built) return;
  for (int m = 0; m < count && m < 8; m++) {
    float t = ero_wrap(start + A.length * (float)m / count), low, high;
    ero_room(t, &low, &high);
    low -= 0.38f, high += 0.38f;
    cpt c;
    ero_centre(t, &c);
    enum { N = 33 };
    float pos[N * 2 * 3], nor[N * 2 * 3];
    uint32_t idx[(N - 1) * 6];
    float half_w = m == 0 ? 0.07f : 0.04f;
    for (int k = 0; k < N; k++) {
      float u = low + (high - low) * (float)k / (N - 1), y = ero_floor(t, u) + 0.012f;
      for (int s = 0; s < 2; s++) {
        float a = s ? half_w : -half_w, dy = ero_floor(t + a, u) - ero_floor(t, u);
        float *p = &pos[(k * 2 + s) * 3];
        p[0] = c.x + c.nx * u + c.tx * a, p[1] = y + dy, p[2] = c.z + c.nz * u + c.tz * a;
        float *n = &nor[(k * 2 + s) * 3];
        n[0] = 0, n[1] = 1, n[2] = 0;
      }
    }
    int ni = 0;
    for (int k = 0; k < N - 1; k++) {
      uint32_t a = (uint32_t)(k * 2);
      idx[ni++] = a, idx[ni++] = a + 2, idx[ni++] = a + 1, idx[ni++] = a + 1, idx[ni++] = a + 2, idx[ni++] = a + 3;
    }
    t3_geometry *g = t3_geometry_new();
    t3_attribute *at = t3_attribute_new(T3_FLOAT32, pos, N * 2, 3);
    t3_geometry_set_attribute(g, T3_ATTR_POSITION, at), t3_release(at);
    at = t3_attribute_new(T3_FLOAT32, nor, N * 2, 3);
    t3_geometry_set_attribute(g, T3_ATTR_NORMAL, at), t3_release(at);
    at = t3_attribute_new(T3_UINT32, idx, ni, 1);
    t3_geometry_set_index(g, at), t3_release(at);
    t3_geometry_compute_bounding_sphere(g);
    static const float CHALK[3] = { 0.6f, 0.5f, 0.38f }, START[3] = { 0.7f, 0.6f, 0.47f };
    const float *alb = m == 0 ? START : CHALK;
    t3_material *mat = t3_mesh_lambert_material_new(0xffffff);
    mat->color = (t3_color){ alb[0], alb[1], alb[2] };
    mat->side = T3_DOUBLE_SIDE;
    float l[3] = { 1, 1, 1 };
    light_at(c.x + c.nx * (low + high) / 2, c.z + c.nz * (low + high) / 2, l);
    mat->emissive = (t3_color){ alb[0] * l[0] * F.lux / 3.14159265f, alb[1] * l[1] * F.lux / 3.14159265f, alb[2] * l[2] * F.lux / 3.14159265f };
    mat->emissive_intensity = 0.55f; /* (the sand by it reads its light turned and shaded by its relief: about half) */
    cw_surface_apply(mat, "eroline"); /* (in the ball's shadow where it stands in the sun) */
    F.marker_mats[F.marker_n] = mat;
    t3_mesh *mesh = t3_mesh_new(g, mat);
    t3_release(g), t3_release(mat);
    mesh->base.cast_shadow = false, mesh->base.receive_shadow = true;
    t3_object_set_layers(&mesh->base, 1 | 4);
    cw_node node = cw_node_new("Node3D", m == 0 ? "StartLine" : "Checkpoint");
    cw_node_add_child(F.parent, node);
    cw_node3d_set_object(node, &mesh->base);
    t3_release(mesh);
    F.markers[F.marker_n++] = node;
  }
}

void fx_frame(const world_view *v, float dt) {
  (void)dt;
  if (!F.built) return;
  float dx = v->ball[0] - F.last[0], dz = v->ball[2] - F.last[2], jump = sqrtf(dx * dx + dz * dz);
  bool jumped = F.have_last && jump > 2;
  /* (in the air the ball leaves no groove and raises no dust; it lands where the groove starts again) */
  float moved = F.have_last && !jumped && !v->air ? jump : 0;
  F.time = v->clock;
  if (v->air) {
    F.last[0] = v->ball[0], F.last[1] = v->ball[1] - BALL_RADIUS + BALL_SUNK, F.last[2] = v->ball[2];
  } else trail_frame(v, jumped);
  streams_frame(v, v->clock);
  if (F.frames % 8 == 0) dust_light_at(v, F.dust_light);
  dust_frame(v, v->clock, moved, dx, dz, F.dust_light);
  spot_frame(v);
}
