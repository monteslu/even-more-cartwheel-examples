/* erosion: a course's ground and its hazards (port.h), the game's own (MIT; see CREDITS).
 *
 *   the ground     made in the canyon's sand by the tools (tools/erosion/course-ground.mjs): its rises and dips, the
 *                  banked bends, the kickers, the sinkholes and the trenches are the sand's own surface, which the ball
 *                  rolls on (walk.c) and the bake lit; the asset's table tells the cart the rest
 *   sinkholes      a ball sunk in one, or in a trench's gap, under its rim has fallen (main.c takes it back to the last
 *                  checkpoint)
 *   quicksand      a patch of wet, dark sand, smooth and rippled in rings: it drags the ball (walk.c)
 *   chutes         a channel the floods polished, pale rock down the middle of a descent with the flow's marks in it:
 *                  it takes the ball along, faster than the stick can (walk.c)
 *   rockfall       stones let go from high in the slot over a place in the floor, one every so often while the ball
 *                  is near: first the stone's shadow on the sand, swelling darker for a second, where it will land (on
 *                  the line the ball is taking); then the stone, falling, a pale block of the upper sandstone lit by
 *                  the light at the height it is at, faces turning through it, grit strung out above it; it bursts
 *                  into dust where it lands, and a ball under it is knocked aside and slowed (the pad thuds; the
 *                  camera never shakes)
 * Everything here lies on the sand: each mark's corners are laid on the ground the ball rolls on, a centimetre over
 * it ("ground" debug command: the most any is off it). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/surface.h"
#include "port.h"

#define ROCKS 4
#define MARKS 24
#define CHUTE_STEP 0.25f
#define ROCK_REACH 18.0f       /* m along: a site lets stones go while the ball is this near */
static float ROCK_WARN = 1.1f;  /* s: the shadow alone, swelling */
#define ROCK_FALL 0.9f         /* s: the stone falling from ROCK_HIGH */
#define ROCK_HIGH 5.6f
#define ROCK_SIZE 0.34f
#define ROCK_BANDS 8
#define GRAINS 5          /* grit shaken off a falling stone, trailing it */
#define ROCK_HIT 0.8f          /* m: the ball's middle this near where a stone lands is struck */
#define LIFT 0.012f            /* m: a mark over the ground */

typedef struct feat {
  int kind;
  float t, u, a[5];
  /* a chute: its groove's middle across every CHUTE_STEP along it */
  float *groove;
  int groove_n;
  /* a sinkhole or a trench: the ground at its rim */
  float rim;
} feat;

typedef struct rock {
  int site, state; /* 0 idle, 1 its shadow, 2 falling */
  float clock, x, z, ground, spin[3], grain[GRAINS][3];
  float light[ROCK_BANDS * 3]; /* the bake's light up the column it falls through */
  t3_attribute *uv;            /* each corner's place in the stone's shading: how far its face looks up */
  const float *nor;            /* its faces' normals (the stone's own frame) */
  cw_node node, shadow, grains[GRAINS];
  t3_material *shadow_mat, *mat;
} rock;

static struct {
  bool built;
  int n;
  feat *f;
  float lux;
  cw_node parent, marks[MARKS];
  t3_material *mark_mats[MARKS];
  int mark_n;
  rock rocks[ROCKS];
  float *site_next; /* a rockfall site's next stone (its clock) */
  float clock;
  int hits, warned;
  uint32_t rnd;
  float worst_lift; /* the most any mark is off the ground it lies on, m (the grounding check) */
} C;

static float raise_marks; /* the marks laid this much higher (the grounding check's control) */

static float rnd(void) {
  C.rnd = C.rnd * 1664525u + 1013904223u;
  return (float)(C.rnd >> 8) / 16777216.0f;
}
static float smooth(float a, float b, float x) {
  float f = (x - a) / (b - a);
  f = f < 0 ? 0 : f > 1 ? 1 : f;
  return f * f * (3 - 2 * f);
}
/* b - a round the loop, the shorter way */
static float along(float a, float b) {
  float d = ero_wrap(b - a + A.length / 2) - A.length / 2;
  return d;
}

/* ── what the ground does ── */
static float groove_at(const feat *f, float t) {
  float a = along(f->t, t) / CHUTE_STEP;
  if (a < 0) a = 0;
  int i = (int)a;
  if (i >= f->groove_n - 1) return f->groove[f->groove_n - 1];
  float w = a - (float)i;
  return f->groove[i] + (f->groove[i + 1] - f->groove[i]) * w;
}

void course_ground(float t, float u, course_at *g) {
  memset(g, 0, sizeof *g);
  for (int i = 0; i < C.n; i++) {
    const feat *f = &C.f[i];
    if (f->kind == FEAT_QUICK) {
      float a = along(f->t, t), r = f->a[0];
      if (fabsf(a) > r) continue;
      g->quick = fmaxf(g->quick, 1 - smooth(r * 0.7f, r, sqrtf(a * a + (u - f->u) * (u - f->u))));
    } else if (f->kind == FEAT_CHUTE && f->groove) {
      float a = along(f->t, t), len = f->a[0];
      if (a < 0 || a > len) continue;
      float across = fabsf(u - groove_at(f, t)), w = f->a[1];
      float on = (1 - smooth(w * 0.8f, w * 1.25f, across)) * smooth(0, 0.6f, a) * (1 - smooth(len - 0.6f, len, a));
      if (on > g->chute) {
        cpt c;
        ero_centre(t, &c);
        /* (along the canyon, and back towards the channel's middle as the flood's polish banks it) */
        float off = u - groove_at(f, t);
        g->chute = on, g->way[0] = c.tx, g->way[1] = c.tz;
        g->centre[0] = -c.nx * off, g->centre[1] = -c.nz * off;
      }
    }
  }
}

bool course_fallen(float t, float u, float y) {
  float bottom = y - BALL_RADIUS + BALL_SUNK;
  for (int i = 0; i < C.n; i++) {
    const feat *f = &C.f[i];
    if (f->kind == FEAT_PIT) {
      float a = along(f->t, t), r = f->a[0];
      if (a * a + (u - f->u) * (u - f->u) < r * r && bottom < f->rim - 0.6f) return true;
    } else if (f->kind == FEAT_TRENCH) {
      float a = along(f->t, t);
      if (a > -0.3f && a < f->a[0] + 0.3f && bottom < f->rim - 0.6f) return true;
    }
  }
  return false;
}

/* ── the marks on the sand ── */
static t3_texture *rgba_texture(int w, int h, const uint8_t *px, bool repeat) {
  t3_texture *tx = t3_data_texture_new(w, h, px);
  tx->mag_filter = T3_LINEAR, tx->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  tx->generate_mipmaps = true;
  tx->wrap_s = tx->wrap_t = repeat ? T3_REPEAT : T3_CLAMP_TO_EDGE;
  return tx;
}

/* quicksand: wet sand, darker and smoother than what is round it, rippled in faint rings; soft at its edge */
static t3_texture *quick_texture(void) {
  enum { N = 128 };
  uint8_t *px = malloc(N * N * 4);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float x = (i + 0.5f) / N * 2 - 1, y = (j + 0.5f) / N * 2 - 1, r = sqrtf(x * x + y * y);
      float wob = 0.06f * sinf(atan2f(y, x) * 5 + 1.3f) + 0.04f * sinf(atan2f(y, x) * 9 + 0.4f);
      /* (wet: darker and redder than dry sand, its rings the ripples a sinking thing leaves, a pale crust round the edge
       * where it dries) */
      float edge = 1 - smooth(0.78f + wob, 0.98f + wob, r), ring = 0.5f + 0.5f * sinf(r * 30 - 0.8f), crust = smooth(0.66f + wob, 0.8f + wob, r) * (1 - smooth(0.86f + wob, 0.97f + wob, r));
      float shade = 0.42f + 0.2f * ring * ring * smooth(0.05f, 0.5f, r) * (1 - crust) + 0.55f * crust;
      uint8_t *p = px + (j * N + i) * 4;
      p[0] = (uint8_t)(255 * fminf(1, shade)), p[1] = (uint8_t)(255 * fminf(1, shade * (0.86f + 0.1f * crust))), p[2] = (uint8_t)(255 * fminf(1, shade * (0.74f + 0.16f * crust)));
      p[3] = (uint8_t)(255 * edge * 0.95f);
    }
  t3_texture *t = rgba_texture(N, N, px, false);
  free(px);
  return t;
}

/* a chute: pale polished rock down its middle, worn into long scallops by the flow (the marks point the way it ran,
 * downhill), soft at its sides; u across, v along (a tile a metre long) */
static t3_texture *chute_texture(void) {
  enum { W = 64, H = 128 };
  uint8_t *px = malloc(W * H * 4);
  for (int j = 0; j < H; j++)
    for (int i = 0; i < W; i++) {
      float x = (i + 0.5f) / W * 2 - 1, v = (j + 0.5f) / H;
      /* a chevron: the scallops' ridges, bowed downstream */
      float c = v + 0.22f * fabsf(x), scal = fmodf(c * 3, 1.0f), ridge = smooth(0.0f, 0.12f, scal) * (1 - smooth(0.12f, 0.5f, scal));
      float edge = 1 - smooth(0.62f, 1.0f, fabsf(x));
      /* (and the streaks the flow polished along it) */
      float streak = 0.5f + 0.5f * sinf(x * 23 + 1.7f) * sinf(x * 9.3f);
      float shade = 0.95f - 0.34f * ridge - 0.06f * streak;
      uint8_t *p = px + (j * W + i) * 4;
      p[0] = (uint8_t)(255 * shade), p[1] = (uint8_t)(255 * shade * 0.82f), p[2] = (uint8_t)(255 * shade * 0.66f);
      p[3] = (uint8_t)(255 * edge * 0.92f);
    }
  t3_texture *t = rgba_texture(W, H, px, true);
  free(px);
  return t;
}

/* a falling stone's shadow: soft, darkest in its middle */
static t3_texture *shadow_texture(void) {
  enum { N = 64 };
  uint8_t *px = malloc(N * N * 4);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float x = (i + 0.5f) / N * 2 - 1, y = (j + 0.5f) / N * 2 - 1, r = sqrtf(x * x + y * y);
      uint8_t *p = px + (j * N + i) * 4;
      p[0] = p[1] = p[2] = 10;
      p[3] = (uint8_t)(255 * (1 - smooth(0.35f, 1.0f, r)));
    }
  t3_texture *t = rgba_texture(N, N, px, false);
  free(px);
  return t;
}

/* the ground under (x, z), as the ball rests on it (its lowest point) */
static float ground_at(float x, float z, float *guess) {
  float u;
  *guess = ero_locate(x, z, *guess, &u, NULL);
  return ero_floor(*guess, u);
}

/* a mark: a grid of nx by nz corners over the ground, each laid on it LIFT over (its place from `place`) */
typedef void (*place_fn)(void *u, int i, int j, float *x, float *z, float *s, float *v);
static t3_mesh *mark_mesh(int nx, int nz, place_fn place, void *user, t3_material *mat, float guess) {
  int nv = nx * nz;
  float *pos = malloc(sizeof(float) * 3 * (size_t)nv), *nor = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv);
  uint32_t *idx = malloc(sizeof(uint32_t) * 6 * (size_t)(nx - 1) * (size_t)(nz - 1));
  for (int j = 0; j < nz; j++)
    for (int i = 0; i < nx; i++) {
      int v = j * nx + i;
      float x, z, s, w;
      place(user, i, j, &x, &z, &s, &w);
      float y = ground_at(x, z, &guess) + LIFT + raise_marks;
      pos[v * 3] = x, pos[v * 3 + 1] = y, pos[v * 3 + 2] = z;
      nor[v * 3] = 0, nor[v * 3 + 1] = 1, nor[v * 3 + 2] = 0;
      uv[v * 2] = s, uv[v * 2 + 1] = w;
    }
  int ni = 0;
  for (int j = 0; j < nz - 1; j++)
    for (int i = 0; i < nx - 1; i++) {
      uint32_t a = (uint32_t)(j * nx + i), b = a + 1, c = a + (uint32_t)nx, d = c + 1;
      idx[ni++] = a, idx[ni++] = c, idx[ni++] = b, idx[ni++] = b, idx[ni++] = c, idx[ni++] = d;
      /* (how far the mark is off the ground: at its corners and across each cell's middles, as drawn) */
      const uint32_t q[4] = { a, b, c, d };
      float mx = 0, my = 0, mz = 0;
      for (int k = 0; k < 4; k++) {
        mx += pos[q[k] * 3] / 4, my += pos[q[k] * 3 + 1] / 4, mz += pos[q[k] * 3 + 2] / 4;
        C.worst_lift = fmaxf(C.worst_lift, fabsf(pos[q[k] * 3 + 1] - ground_at(pos[q[k] * 3], pos[q[k] * 3 + 2], &guess)));
      }
      C.worst_lift = fmaxf(C.worst_lift, fabsf(my - ground_at(mx, mz, &guess)));
    }
  t3_geometry *g = t3_geometry_new();
  t3_attribute *at = t3_attribute_new(T3_FLOAT32, pos, nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, nor, nv, 3);
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, at), t3_release(at);
  at = t3_attribute_new(T3_FLOAT32, uv, nv, 2);
  t3_geometry_set_attribute(g, T3_ATTR_UV, at), t3_release(at);
  at = t3_attribute_new(T3_UINT32, idx, ni, 1);
  t3_geometry_set_index(g, at), t3_release(at);
  t3_geometry_compute_bounding_sphere(g);
  free(pos), free(nor), free(uv), free(idx);
  t3_mesh *m = t3_mesh_new(g, mat);
  t3_release(g);
  m->base.cast_shadow = false, m->base.receive_shadow = true;
  m->base.render_order = 2;
  t3_object_set_layers(&m->base, 1 | 4);
  return m;
}

/* a mark's material: lambert, its colour the texture's, lit by the sun and (as its emissive) the bake's light where it
 * lies, in the ball's shadow (eroline), blended over the sand */
static t3_material *mark_material(t3_texture *map, float x, float z, float albedo_k) {
  t3_material *mat = t3_mesh_lambert_material_new(0xffffff);
  t3_material_set_map(mat, map);
  /* (the bake's light, as the emissive, through the mark's own pattern too: else it glows flat over it) */
  t3_material_set_texture(mat, T3_EMISSIVE_MAP, map);
  mat->transparent = true, mat->depth_write = false;
  mat->side = T3_DOUBLE_SIDE;
  float l[3] = { 1, 1, 1 };
  fx_light_at(x, z, l);
  static const float SAND[3] = { 0.48f, 0.355f, 0.255f };
  mat->color = (t3_color){ SAND[0] * albedo_k, SAND[1] * albedo_k, SAND[2] * albedo_k };
  mat->emissive = (t3_color){ SAND[0] * albedo_k * l[0] * C.lux / 3.14159265f, SAND[1] * albedo_k * l[1] * C.lux / 3.14159265f, SAND[2] * albedo_k * l[2] * C.lux / 3.14159265f };
  mat->emissive_intensity = 0.55f;
  cw_surface_apply(mat, "eroline");
  return mat;
}

static void add_mark(t3_mesh *m, t3_material *mat, const char *name) {
  if (C.mark_n >= MARKS) { t3_release(m), t3_release(mat); return; }
  cw_node node = cw_node_new("Node3D", name);
  cw_node_add_child(C.parent, node);
  cw_node3d_set_object(node, &m->base);
  t3_release(m);
  /* (the mesh holds the material; its pointer kept to take its surface off) */
  t3_release(mat);
  C.mark_mats[C.mark_n] = mat;
  C.marks[C.mark_n++] = node;
}

typedef struct disc_place { float t, u, r; } disc_place;
static void disc_corner(void *user, int i, int j, float *x, float *z, float *s, float *v) {
  const disc_place *d = user;
  enum { N = 25 };
  float a = ((float)i / (N - 1) * 2 - 1) * d->r, b = ((float)j / (N - 1) * 2 - 1) * d->r;
  cpt c;
  ero_centre(d->t + a, &c);
  *x = c.x + c.nx * (d->u + b), *z = c.z + c.nz * (d->u + b);
  *s = (float)i / (N - 1), *v = (float)j / (N - 1);
}

typedef struct strip_place { const feat *f; int n; } strip_place;
static void strip_corner(void *user, int i, int j, float *x, float *z, float *s, float *v) {
  const strip_place *p = user;
  const feat *f = p->f;
  float a = f->a[0] * (float)j / (p->n - 1), t = ero_wrap(f->t + a), across = ((float)i / 12 * 2 - 1) * f->a[1] * 1.15f;
  cpt c;
  ero_centre(t, &c);
  float u = groove_at(f, t) + across;
  *x = c.x + c.nx * u, *z = c.z + c.nz * u;
  *s = (float)i / 12, *v = a;
}

/* ── the stones ── */
static t3_geometry *stone_geometry(uint32_t seed) {
  t3_geometry *g = t3_icosahedron_geometry_new(ROCK_SIZE, 2);
  t3_attribute *p = g->attributes[T3_ATTR_POSITION];
  float *f = t3_attribute_f32(p);
  for (int v = 0; v < p->count; v++) {
    float x = f[v * 3], y = f[v * 3 + 1], z = f[v * 3 + 2];
    /* broken along a few planes and squashed: a block off the wall (the same corner moved the same way each time) */
    float k = 1 + 0.14f * sinf(x * 11 + (float)seed) * cosf(z * 9 - (float)seed * 0.7f) + 0.08f * sinf(y * 13 + 2) + 0.05f * sinf(x * 31 + y * 23 - z * 27 + (float)seed);
    float cut = fminf(1, 0.82f * ROCK_SIZE / fmaxf(1e-4f, fabsf(y)));
    f[v * 3] = x * k * 1.15f, f[v * 3 + 1] = y * k * 0.78f * fminf(1, cut + 0.3f), f[v * 3 + 2] = z * k * 0.95f;
  }
  p->version++;
  t3_geometry_compute_vertex_normals(g);
  t3_geometry_compute_bounding_sphere(g);
  return g;
}

/* a falling stone's shading, its map and its emissive map: down its height (v) from its underside, in its own shadow
 * and lit by little but the sand's light, to its top in the light from the slot's opening; across it (u) each face a
 * little lighter or darker, the faces of a broken block */
static t3_texture *stone_texture(void) {
  enum { N = 64 };
  uint8_t *px = malloc(N * N * 4);
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      float v = (j + 0.5f) / N, up = smooth(0, 1, v), face = 0.9f + 0.2f * (float)((i * 2654435761u >> 7) % 97) / 96;
      float k = (0.28f + 0.72f * up * up) * face;
      uint8_t *q = px + (j * N + i) * 4;
      q[0] = q[1] = q[2] = (uint8_t)fminf(255, 255 * k);
      q[3] = 255;
    }
  t3_texture *t = rgba_texture(N, N, px, false);
  free(px);
  return t;
}

/* a stone's corners placed in its shading for how it is turned (q): each face's v how far it looks up, its u its own */
static void stone_shade(rock *r, t3_quat q) {
  float *uv = t3_attribute_f32(r->uv);
  /* (y of q applied to n: the second row of q's matrix) */
  float rx = 2 * (q.x * q.y + q.w * q.z), ry = 1 - 2 * (q.x * q.x + q.z * q.z), rz = 2 * (q.y * q.z - q.w * q.x);
  for (int v = 0; v < r->uv->count; v++) {
    const float *n = &r->nor[v * 3];
    float up = rx * n[0] + ry * n[1] + rz * n[2];
    uv[v * 2] = ((float)((v / 3) % 61) + 0.5f) / 61, uv[v * 2 + 1] = fminf(0.995f, fmaxf(0.005f, 0.5f + 0.5f * up));
  }
  r->uv->version++;
}

/* a falling stone: a pale block of the slot's upper sandstone, bleached paler than the wall it falls past so it
 * stands off it, lit by the sun where the sun reaches and (its emissive, set as it falls) by the bake's light at the
 * height it is at */
static const float STONE[3] = { 0.80f, 0.66f, 0.50f };
static void build_rocks(void) {
  t3_texture *shade = shadow_texture(), *look = stone_texture();
  for (int i = 0; i < ROCKS; i++) {
    rock *r = &C.rocks[i];
    r->mat = t3_mesh_lambert_material_new(0xffffff);
    t3_material_set_map(r->mat, look);
    t3_material_set_texture(r->mat, T3_EMISSIVE_MAP, look);
    r->mat->color = (t3_color){ STONE[0], STONE[1], STONE[2] };
    r->mat->side = T3_DOUBLE_SIDE;
    r->mat->emissive = (t3_color){ STONE[0] * 0.25f, STONE[1] * 0.25f, STONE[2] * 0.25f };
    r->mat->emissive_intensity = 1.2f;
    cw_surface_apply(r->mat, "eroline");
    t3_geometry *g = stone_geometry(17 + (uint32_t)i * 31);
    t3_attribute *nor = g->attributes[T3_ATTR_NORMAL];
    r->nor = t3_attribute_f32(nor); /* (the mesh's geometry holds it) */
    r->uv = t3_attribute_new(T3_FLOAT32, NULL, nor->count, 2);
    r->uv->usage = T3_DYNAMIC_DRAW;
    t3_geometry_set_attribute(g, T3_ATTR_UV, r->uv);
    stone_shade(r, (t3_quat){ 0, 0, 0, 1 });
    t3_mesh *m = t3_mesh_new(g, r->mat);
    t3_release(g);
    m->base.cast_shadow = false, m->base.receive_shadow = true;
    t3_object_set_layers(&m->base, 1);
    r->node = cw_node_new("Node3D", "FallingStone");
    cw_node_add_child(C.parent, r->node);
    cw_node3d_set_object(r->node, &m->base);
    t3_release(m);
    cw_node_set(r->node, "visible", cw_val_bool(false));
    /* its grit: chips of the same stone, a few centimetres each, lit as it is (their faces mid-way in its shading) */
    for (int k = 0; k < GRAINS; k++) {
      t3_geometry *gg = t3_icosahedron_geometry_new(0.022f + 0.012f * (float)(k % 3), 0);
      t3_attribute *gu = t3_attribute_new(T3_FLOAT32, NULL, gg->attributes[T3_ATTR_POSITION]->count, 2);
      float *u = t3_attribute_f32(gu);
      for (int v = 0; v < gu->count; v++) u[v * 2] = ((float)((v / 3 + k * 7) % 61) + 0.5f) / 61, u[v * 2 + 1] = 0.45f + 0.4f * (float)((v / 3) % 2);
      t3_geometry_set_attribute(gg, T3_ATTR_UV, gu), t3_release(gu);
      t3_mesh *gm = t3_mesh_new(gg, r->mat);
      t3_release(gg);
      gm->base.cast_shadow = false, gm->base.receive_shadow = true;
      t3_object_set_layers(&gm->base, 1);
      r->grains[k] = cw_node_new("Node3D", "Grit");
      cw_node_add_child(C.parent, r->grains[k]);
      cw_node3d_set_object(r->grains[k], &gm->base);
      t3_release(gm);
      cw_node_set(r->grains[k], "visible", cw_val_bool(false));
    }
    /* its shadow: a square over the ground, laid on it each time the stone is let go */
    r->shadow_mat = t3_mesh_lambert_material_new(0x000000);
    t3_material_set_map(r->shadow_mat, shade);
    r->shadow_mat->transparent = true, r->shadow_mat->depth_write = false;
    r->shadow_mat->side = T3_DOUBLE_SIDE;
    r->shadow_mat->opacity = 0;
    cw_surface_apply(r->shadow_mat, "eroline");
    r->site = -1;
  }
  t3_release(shade), t3_release(look);
}

/* a stone's shadow laid where it will land: a grid round (x, z) on the ground */
typedef struct sq_place { float x, z, r; } sq_place;
static void sq_corner(void *user, int i, int j, float *x, float *z, float *s, float *v) {
  const sq_place *p = user;
  *x = p->x + ((float)i / 12 * 2 - 1) * p->r, *z = p->z + ((float)j / 12 * 2 - 1) * p->r;
  *s = (float)i / 12, *v = (float)j / 12;
}
static void lay_shadow(rock *r) {
  if (cw_node_valid(r->shadow)) cw_node_free(r->shadow);
  sq_place p = { r->x, r->z, 0.95f };
  float guess = C.f[r->site].t;
  t3_mesh *m = mark_mesh(13, 13, sq_corner, &p, r->shadow_mat, guess);
  m->base.render_order = 3;
  r->shadow = cw_node_new("Node3D", "StoneShadow");
  cw_node_add_child(C.parent, r->shadow);
  cw_node3d_set_object(r->shadow, &m->base);
  t3_release(m);
}

/* ── building and taking down ── */
static cw_node last_parent;
static float last_lux;
void course_build_again(void) { if (cw_node_valid(last_parent)) course_build(last_parent, last_lux); }
void course_build(cw_node parent, float lux) {
  last_parent = parent, last_lux = lux;
  memset(&C, 0, sizeof C);
  C.parent = parent, C.lux = lux, C.rnd = 99;
  C.n = A.feature_count;
  if (C.n <= 0) return;
  C.f = calloc((size_t)C.n, sizeof *C.f);
  C.site_next = calloc((size_t)C.n, sizeof(float));
  for (int i = 0; i < C.n; i++) {
    const float *row = A.features + i * 8;
    feat *f = &C.f[i];
    f->kind = (int)row[0], f->t = row[1], f->u = row[2];
    memcpy(f->a, row + 3, sizeof f->a);
    if (f->kind == FEAT_CHUTE) {
      /* the groove's middle: the lowest of the sand across the room's middle, every CHUTE_STEP */
      f->groove_n = (int)(f->a[0] / CHUTE_STEP) + 2;
      f->groove = malloc(sizeof(float) * (size_t)f->groove_n);
      for (int k = 0; k < f->groove_n; k++) {
        float t = ero_wrap(f->t + CHUTE_STEP * (float)k), low, high;
        ero_room(t, &low, &high);
        float mid = (low + high) / 2, best = mid, lowest = 1e9f;
        for (float u = mid - 0.8f; u <= mid + 0.8f; u += 0.05f) {
          float h = ero_floor(t, u);
          if (h < lowest) lowest = h, best = u;
        }
        f->groove[k] = best;
      }
      /* (eased along, a groove that wanders cm to cm reads as a jitter) */
      for (int pass = 0; pass < 3; pass++)
        for (int k = 1; k < f->groove_n - 1; k++) f->groove[k] = (f->groove[k - 1] + 2 * f->groove[k] + f->groove[k + 1]) / 4;
    }
    if (f->kind == FEAT_PIT) {
      float most = -1e9f;
      for (int k = 0; k < 16; k++) {
        float ang = (float)k / 16 * 6.2831853f, r = f->a[0] + 0.15f;
        most = fmaxf(most, ero_floor(ero_wrap(f->t + cosf(ang) * r), f->u + sinf(ang) * r));
      }
      f->rim = most;
    }
    if (f->kind == FEAT_TRENCH) {
      float low, high;
      ero_room(ero_wrap(f->t - 0.8f), &low, &high);
      f->rim = ero_floor(ero_wrap(f->t - 0.8f), ero_safe(ero_wrap(f->t - 0.8f)));
    }
  }
  t3_texture *quick = quick_texture(), *chute = chute_texture();
  for (int i = 0; i < C.n; i++) {
    feat *f = &C.f[i];
    cpt c;
    ero_centre(f->t, &c);
    if (f->kind == FEAT_QUICK) {
      disc_place d = { f->t, f->u, f->a[0] * 1.15f };
      t3_material *mat = mark_material(quick, c.x + c.nx * f->u, c.z + c.nz * f->u, 1.0f);
      add_mark(mark_mesh(25, 25, disc_corner, &d, mat, f->t), mat, "Quicksand");
    } else if (f->kind == FEAT_CHUTE && f->groove) {
      strip_place p = { f, (int)(f->a[0] / 0.12f) + 1 };
      ero_centre(ero_wrap(f->t + f->a[0] / 2), &c);
      t3_material *mat = mark_material(chute, c.x + c.nx * f->groove[f->groove_n / 2], c.z + c.nz * f->groove[f->groove_n / 2], 1.45f);
      add_mark(mark_mesh(13, p.n, strip_corner, &p, mat, f->t), mat, "Chute");
    }
  }
  t3_release(quick), t3_release(chute);
  build_rocks();
  C.built = true;
}

void course_unload(void) {
  if (!C.built && !C.f) return;
  /* (the surfaces taken off the materials while their meshes still hold them; then the nodes, freed here when the
   * course's marks are laid again, before the world's otherwise) */
  for (int i = 0; i < C.mark_n; i++)
    if (C.mark_mats[i]) cw_surface_remove(C.mark_mats[i], "eroline");
  for (int i = 0; i < ROCKS; i++)
    if (C.rocks[i].shadow_mat) cw_surface_remove(C.rocks[i].shadow_mat, "eroline");
  for (int i = 0; i < ROCKS; i++)
    if (C.rocks[i].mat) cw_surface_remove(C.rocks[i].mat, "eroline");
  for (int i = 0; i < C.mark_n; i++)
    if (cw_node_valid(C.marks[i])) cw_node_free(C.marks[i]);
  for (int i = 0; i < ROCKS; i++) {
    if (cw_node_valid(C.rocks[i].node)) cw_node_free(C.rocks[i].node);
    for (int k = 0; k < GRAINS; k++)
      if (cw_node_valid(C.rocks[i].grains[k])) cw_node_free(C.rocks[i].grains[k]);
    if (cw_node_valid(C.rocks[i].shadow)) cw_node_free(C.rocks[i].shadow);
    if (C.rocks[i].shadow_mat) t3_release(C.rocks[i].shadow_mat);
    if (C.rocks[i].uv) t3_release(C.rocks[i].uv);
    if (C.rocks[i].mat) t3_release(C.rocks[i].mat);
  }
  for (int i = 0; i < C.n; i++) free(C.f[i].groove);
  free(C.f), free(C.site_next);
  memset(&C, 0, sizeof C);
}

/* a run begins: no stone in the air, the sites' clocks from now */
void course_reset(void) {
  for (int i = 0; i < ROCKS; i++) {
    rock *r = &C.rocks[i];
    r->state = 0, r->site = r->site >= 0 ? r->site : -1;
    if (cw_node_valid(r->node)) cw_node_set(r->node, "visible", cw_val_bool(false));
    for (int k = 0; k < GRAINS; k++)
      if (cw_node_valid(r->grains[k])) cw_node_set(r->grains[k], "visible", cw_val_bool(false));
    if (cw_node_valid(r->shadow)) cw_node_set(r->shadow, "visible", cw_val_bool(false));
  }
  for (int i = 0; i < C.n; i++) C.site_next[i] = C.clock + 0.5f;
  C.hits = 0, C.warned = 0;
}

/* ── the stones falling ── */
static void let_go(int site, const world_view *v) {
  rock *r = NULL;
  for (int i = 0; i < ROCKS; i++)
    if (C.rocks[i].state == 0) { r = &C.rocks[i]; break; }
  if (!r) return;
  feat *f = &C.f[site];
  float rad = f->a[0];
  /* where: on the line the ball is taking, where it will be when the stone lands (within the site's reach of its
   * middle) */
  float bu;
  float bt = ero_locate(v->ball[0], v->ball[2], f->t, &bu, NULL);
  float px = v->ball[0] + v->vel[0] * (ROCK_WARN + ROCK_FALL), pz = v->ball[2] + v->vel[2] * (ROCK_WARN + ROCK_FALL), pu;
  float pt = ero_locate(px, pz, bt, &pu, NULL);
  float a = along(f->t, pt), du = pu - f->u, d = sqrtf(a * a + du * du);
  if (d > rad) a *= rad / d, du *= rad / d;
  float t = ero_wrap(f->t + a), u = f->u + du, low, high;
  ero_room(t, &low, &high);
  u = fminf(high, fmaxf(low, u));
  cpt c;
  ero_centre(t, &c);
  r->site = site, r->state = 1, r->clock = 0;
  r->x = c.x + c.nx * u, r->z = c.z + c.nz * u, r->ground = ero_floor(t, u);
  r->spin[0] = rnd() * 6, r->spin[1] = rnd() * 6, r->spin[2] = rnd() * 6;
  lay_shadow(r);
  /* (the bake's light up the column the stone falls through, from the walls round it; the floor's under it) */
  float l[3] = { 1, 1, 1 };
  fx_light_at(r->x, r->z, l);
  if (!fx_light_column(r->x, r->z, r->ground, r->ground + ROCK_HIGH + ROCK_SIZE, ROCK_BANDS, r->light))
    for (int k = 0; k < ROCK_BANDS * 3; k++) r->light[k] = l[k % 3];
  /* (the grit's places from a dice of its own: the course's dice, which times the stones, left as it was) */
  uint32_t dice = 0x9e3779b9u * (uint32_t)(C.warned + 1) ^ (uint32_t)site * 0x85ebca6bu;
  for (int k = 0; k < GRAINS; k++) {
    float d[3];
    for (int j = 0; j < 3; j++) dice = dice * 1664525u + 1013904223u, d[j] = (float)(dice >> 8) / 16777216.0f;
    float a = d[0] * 6.2831853f, out = 0.05f + 0.12f * d[1];
    r->grain[k][0] = cosf(a) * out, r->grain[k][1] = 0.16f + 0.22f * (float)k + 0.1f * d[2], r->grain[k][2] = sinf(a) * out;
  }
  C.warned++;
  float at[3] = { r->x, r->ground + ROCK_HIGH, r->z };
  sound_event(SOUND_ROCK_WARN, 1, at);
}

void course_frame(const world_view *v, float dt, bool live, course_events *ev) {
  memset(ev, 0, sizeof *ev);
  if (!C.built) return;
  C.clock += dt;
  float bu;
  float bt = ero_locate(v->ball[0], v->ball[2], v->ball_on ? walk_ball_t() : 0, &bu, NULL);
  for (int i = 0; i < C.n && live; i++) {
    feat *f = &C.f[i];
    if (f->kind != FEAT_ROCK) continue;
    float a = along(bt, f->t);
    /* (the ball near, and not yet past it by more than a few metres) */
    if (a > ROCK_REACH || a < -4) continue;
    bool busy = false;
    for (int k = 0; k < ROCKS; k++) busy |= C.rocks[k].state && C.rocks[k].site == i;
    if (busy || C.clock < C.site_next[i]) continue;
    C.site_next[i] = C.clock + f->a[1] * (0.85f + 0.3f * rnd());
    let_go(i, v);
    ev->warns++;
  }
  for (int i = 0; i < ROCKS; i++) {
    rock *r = &C.rocks[i];
    if (!r->state) continue;
    r->clock += dt;
    float shade = 0;
    if (r->state == 1) {
      float k = ROCK_WARN > 0 ? smooth(0, ROCK_WARN, r->clock) : 1;
      shade = 0.25f + 0.4f * k;
      if (r->clock >= ROCK_WARN) r->state = 2, r->clock = 0, cw_node_set(r->node, "visible", cw_val_bool(true));
    }
    if (r->state == 2) {
      /* falling: from ROCK_HIGH over the ground, under gravity from a start that lands it in ROCK_FALL */
      float T = ROCK_FALL, g = 9.8f, v0 = (ROCK_HIGH - 0.5f * g * T * T) / T, s = r->clock;
      float y = r->ground + ROCK_SIZE * 0.7f + ROCK_HIGH - (v0 * s + 0.5f * g * s * s);
      shade = 0.65f + 0.2f * smooth(0, T, s);
      cw_node3d_set_position(r->node, (t3_vec3){ r->x, y, r->z });
      /* lit by the bake's light at its height (between the column's bands) */
      float b = fminf(ROCK_BANDS - 1.001f, fmaxf(0, (y - r->ground) / (ROCK_HIGH + ROCK_SIZE) * (ROCK_BANDS - 1)));
      int k0 = (int)b;
      float fb = b - (float)k0, e[3];
      for (int c = 0; c < 3; c++) e[c] = (r->light[k0 * 3 + c] * (1 - fb) + r->light[(k0 + 1) * 3 + c] * fb) * STONE[c] * C.lux / 3.14159265f;
      r->mat->emissive = (t3_color){ e[0], e[1], e[2] };
      r->mat->version++;
      /* the grit shaken off it, strung out above it as it drops (none yet as it lets go) */
      float strung = smooth(0, 0.35f, s);
      for (int k = 0; k < GRAINS; k++) {
        cw_node_set(r->grains[k], "visible", cw_val_bool(true));
        cw_node3d_set_position(r->grains[k], (t3_vec3){ r->x + r->grain[k][0] * strung, y + ROCK_SIZE * 0.3f + r->grain[k][1] * strung, r->z + r->grain[k][2] * strung });
      }
      /* (tumbling about its own axis; its faces shaded for where they look as it turns) */
      float sl = sqrtf(r->spin[0] * r->spin[0] + r->spin[1] * r->spin[1] + r->spin[2] * r->spin[2]) + 1e-6f, ha = 0.5f * sl * s * 3, sh = sinf(ha) / sl;
      t3_quat q = { r->spin[0] * sh, r->spin[1] * sh, r->spin[2] * sh, cosf(ha) };
      cw_node3d_set_quaternion(r->node, q);
      stone_shade(r, q);
      if (s >= T) {
        /* it lands: burst into dust; the ball under it struck */
        float at[3] = { r->x, r->ground, r->z };
        fx_burst(at, 14, 1.0f);
        float dx = v->ball[0] - r->x, dz = v->ball[2] - r->z, d = sqrtf(dx * dx + dz * dz);
        float bottom = v->ball[1] - BALL_RADIUS;
        if (v->ball_on && live && d < ROCK_HIT && bottom < r->ground + 1.0f) {
          if (d < 1e-3f) dx = 1, dz = 0, d = 1;
          walk_kick(dx / d * 2.6f, 1.6f, dz / d * 2.6f, 0.25f);
          ev->hit = true, ev->hit_speed = 3;
          C.hits++;
        }
        sound_event(SOUND_ROCK_LAND, 1, at);
        r->state = 0;
        cw_node_set(r->node, "visible", cw_val_bool(false));
        for (int k = 0; k < GRAINS; k++) cw_node_set(r->grains[k], "visible", cw_val_bool(false));
        if (cw_node_valid(r->shadow)) cw_node_set(r->shadow, "visible", cw_val_bool(false));
        continue;
      }
    }
    r->shadow_mat->opacity = shade;
    r->shadow_mat->version++;
  }
}

bool course_ahead(float t, float u, float reach, float *ahead, float *across, float *size, int *kind) {
  bool any = false;
  float best = reach;
  for (int i = 0; i < C.n; i++) {
    const feat *f = &C.f[i];
    float a, du, r;
    if (f->kind == FEAT_PIT || f->kind == FEAT_QUICK) a = along(t, f->t) - f->a[0], du = f->u - u, r = f->a[0];
    else if (f->kind == FEAT_TRENCH) {
      /* (the gap: from the far wall to the ledge's edge, as wide as it is) */
      a = along(t, f->t);
      float low, high, mt = ero_wrap(f->t + f->a[0] / 2);
      ero_room(mt, &low, &high);
      float safe = ero_safe(mt), wall = f->a[1] > 0 ? low : high, edge = safe - (f->a[1] > 0 ? 0.55f : -0.55f);
      du = (wall + edge) / 2 - u, r = fabsf(edge - wall) / 2;
      if (a < -f->a[0]) continue;
    } else continue;
    if (a < -0.5f || a > best) continue;
    best = a, any = true;
    *ahead = a, *across = du, *size = r, *kind = f->kind;
  }
  for (int i = 0; i < ROCKS; i++) {
    const rock *rk = &C.rocks[i];
    if (!rk->state) continue;
    float ru, rt = ero_locate(rk->x, rk->z, t, &ru, NULL), a = along(t, rt);
    if (a < -0.5f || a > best) continue;
    best = a, any = true;
    *ahead = a, *across = ru - u, *size = ROCK_HIT, *kind = FEAT_ROCK;
  }
  return any;
}

void course_debug(int *rock_state, float *shadow, int *hits, int *warned) {
  int st = 0;
  float sh = 0;
  for (int i = 0; i < ROCKS; i++)
    if (C.rocks[i].state > st || (C.rocks[i].state && C.rocks[i].shadow_mat->opacity > sh)) st = C.rocks[i].state, sh = C.rocks[i].shadow_mat->opacity;
  *rock_state = st, *shadow = sh, *hits = C.hits, *warned = C.warned;
}

float course_worst_lift(void) { return C.worst_lift; }
int course_feature_count(void) { return C.n; }
/* a feature's place for the checks: kind, d round the course from the start line, u */
bool course_feature(int i, int *kind, float *t, float *u, float *size) {
  if (i < 0 || i >= C.n) return false;
  *kind = C.f[i].kind, *t = C.f[i].t, *u = C.f[i].u, *size = C.f[i].a[0];
  return true;
}
void course_set_raise(float raise) { raise_marks = raise; }
void course_set_warn(float seconds) { ROCK_WARN = seconds; }
/* the marks as built, for the checks: how many, and each one's corners and whether it is shown */
int course_marks_info(char *out, int cap) {
  int n = snprintf(out, (size_t)cap, "{\"marks\":%d,\"list\":[", C.mark_n);
  for (int i = 0; i < C.mark_n && n < cap - 120; i++) {
    t3_object *o = cw_node3d_object(C.marks[i]);
    cw_value v;
    bool shown = cw_node_get_prop(C.marks[i], "visible", &v) ? v.b : true;
    t3_mesh *m = (t3_mesh *)o;
    t3_attribute *p = m && m->geometry ? m->geometry->attributes[T3_ATTR_POSITION] : NULL;
    const float *f = p ? t3_attribute_f32(p) : NULL;
    n += snprintf(out + n, (size_t)(cap - n), "%s{\"node\":%d,\"obj\":%d,\"shown\":%d,\"objvis\":%d,\"verts\":%d,\"first\":[%.2f,%.2f,%.2f],\"layers\":%u,\"opacity\":%.2f,\"map\":%d,\"matvis\":%d,\"trans\":%d,\"dw\":%d,\"dt\":%d,\"blend\":%d}", i ? "," : "",
                  cw_node_valid(C.marks[i]), o != NULL, shown, o ? o->visible : -1, p ? p->count : 0, f ? f[0] : 0, f ? f[1] : 0, f ? f[2] : 0, o ? o->layers : 0,
                  m && m->material_count ? m->materials[0]->opacity : -1, m && m->material_count && m->materials[0]->map ? 1 : 0, m && m->material_count ? m->materials[0]->visible : -1, m && m->material_count ? m->materials[0]->transparent : -1, m && m->material_count ? m->materials[0]->depth_write : -1, m && m->material_count ? m->materials[0]->depth_test : -1, m && m->material_count ? m->materials[0]->blending : -1);
  }
  n += snprintf(out + n, (size_t)(cap - n), "]}");
  return n;
}
