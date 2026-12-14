/* skate view: draws the run. Presentation only: nothing here feeds the simulation.
 *
 *   the world  a sunny sky (ProceduralSky driving the sun), the sun's shadow map over the whole park (one map, not one
 *              per view: the park holds still), a light haze, filmic tone mapping.
 *   the park   park.c's own triangles, one mesh per surface kind (concrete, plywood, paint, steel, ...), tinted by their
 *              vertex colours; the tokens are spinning gold rings, hidden in each player's view once that player has
 *              taken them (a mask of views on each token).
 *   skaters    a rig per seat: the rider (a skinned glb, posed by pose.c from the board's state) standing on a board
 *              built here (deck, grip, trucks, wheels in the seat's colour). Both follow the simulation between ticks;
 *              a flip turns the board under the rider, a grab lifts it to the hand.
 *   cameras    one per player: behind and above the skater along its run, held still through vert air (the rider
 *              comes back down into view), pulled in when a wall is between it and the rider. Never shaken. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/environment.h"
#include "cartwheel/lightmap.h"
#include "cartwheel/skin_shading.h"
#include "cartwheel/vfs.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/resource.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "../../common/coplanar.h"
#include "view.h"

const char *const SKIN_NAMES[NSKINS] = { "Kai", "Nova", "Dex", "Marlo" };
const char *const SKIN_FILES[NSKINS] = { "models/kai.glb", "models/nova.glb", "models/dex.glb", "models/marlo.glb" };
const float PLAYER_COL[MAXP][3] = { { 1.0f, 0.45f, 0.12f }, { 0.15f, 0.7f, 1.0f }, { 0.55f, 0.95f, 0.25f }, { 1.0f, 0.3f, 0.75f } };

int g_view_shadow_size = 4096;
view_metrics g_view_metrics;
bool g_view_goofy[MAXP];
float g_cam_k = 1, g_cam_side = 0; /* development and key art: a closer camera, off to one side */

typedef struct seat {
  cw_node root, board, rider, sparks;
  cw_node hair; /* the hair spring chain (hair_spring) */
  bool sparking;
  float slide_yaw;
  v3 drawn_f;
  t3_object *model;
  t3_material *skin_mat[2];
  float bounce[3];
  rig rig;
  int skin;
  /* the camera */
  v3 cam_p, cam_h, cam_at;
  bool cam_init;
  v3 cam_fwd, last_p;
  bool cam_fwd_ok;
  float fov, air_y0, low_y; /* the lens (wider with speed); where vert air took off; the camera's height held through it */
  int last_st;
  bool blocked;
  float look_k, wall_k;
  float swing_side; /* which way the camera last swung round the rider (+1 or -1) */
  t3_object *hanger[2], *wheel[4];
  float wheel_a, wheel_speed;
  t3_mesh *shade;
} seat;

static struct {
  cw_node root, world, park, sun, sky, env, fog, post, light;
  cw_node dome[MAXP];     /* the sky dome round each view's camera: one geometry, a node and a view mask each */
  cw_node baked;          /* the park's own meshes: lightmapped (its bake, lightmaps/park<n>.cwlm) */
  cw_lightmap_data *lm;
  cw_node dust[MAXP];     /* a landing's puff */
  int landed[MAXP];
  cw_node cam[MAXP];
  t3_material *mat[MAT_KINDS];
  cw_res skin_res[NSKINS];
  seat seat[MAXP];
  int players;
  cw_node token[PARK_MAXTOKEN];
  int ntoken;
  uint32_t token_seen[MAXP]; /* each player's taken tokens: hidden in that player's view */
  const park *k;
  v3 park_c;
  float park_r;
  int built_park;
} VW;

cw_node view_camera(int i) { return VW.cam[i]; }

/* ── materials ────────────────────────────────────────────────────────── */

static t3_material *park_material(int kind) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = true;
  float ns = 0.8f, ao = 0.9f;
  m->roughness = 1.0f;
  m->metalness = 0;
  if (kind == MAT_METAL) m->metalness = 0.85f, ns = 0.4f;
  if (kind == MAT_GLASS) m->roughness = 0.35f, ns = 0.6f;
  if (kind == MAT_PAINT) ns = 0.5f;
  if (kind == MAT_LEAF) {
    m->side = T3_DOUBLE_SIDE;
    m->alpha_test = .46f;
    t3_material_set_texture(m, T3_MAP, tex_get(kind)->map);
  } else tex_apply(m, kind == MAT_PAINT ? TEX_MURAL : kind, ns, ao);
  return m;
}

/* ── the board ────────────────────────────────────────────────────────── */

/* a box into a builder (centre, half sizes along x y z), its own colour */
static void board_box(mesh_build *b, v3 c, v3 h, const float col[3], bool open_top) {
  static const float N[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  for (int f = 0; f < 6; f++) {
    v3 n = V(N[f][0], N[f][1], N[f][2]);
    if (open_top && n.y > .5f) continue;
    v3 a = fabsf(n.y) > 0.5f ? V(1, 0, 0) : V(0, 1, 0), bb = vcross(n, a);
    float ha = fabsf(a.x) * h.x + fabsf(a.y) * h.y + fabsf(a.z) * h.z, hb = fabsf(bb.x) * h.x + fabsf(bb.y) * h.y + fabsf(bb.z) * h.z;
    float hn = fabsf(n.x) * h.x + fabsf(n.y) * h.y + fabsf(n.z) * h.z;
    v3 o = vadd(c, vmul(n, hn));
    int v[4];
    const float S[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int i = 0; i < 4; i++) {
      v[i] = mb_vert(b, vadd(o, vadd(vmul(a, S[i][0] * ha), vmul(bb, S[i][1] * hb))), n, S[i][0] * 0.5f + 0.5f, S[i][1] * 0.5f + 0.5f);
      t3_color l = lin(col[0], col[1], col[2]);
      mb_color(b, v[i], l.r, l.g, l.b);
    }
    mb_quad(b, v[0], v[1], v[2], v[3]);
  }
}
static void bx(mesh_build *b, v3 c, v3 h, const float col[3]) {
  board_box(b,c,h,col,false);
}
/* a box along z with no ends (an axle: an end cap would lie a few millimetres inside the wheel's face, the two in
   one plane at a distance) */
static void rod_z(mesh_build *b, v3 c, v3 h, const float col[3]) {
  mesh_build t = { 0 };
  bx(&t, c, h, col);
  for (int f = 0; f < 4; f++) { /* +x -x +y -y: the first four faces bx writes */
    int v[4];
    for (int k = 0; k < 4; k++) {
      int i = f * 4 + k;
      v[k] = mb_vert(b, V(t.pos[i * 3], t.pos[i * 3 + 1], t.pos[i * 3 + 2]), V(t.nor[i * 3], t.nor[i * 3 + 1], t.nor[i * 3 + 2]), t.uv[i * 2], t.uv[i * 2 + 1]);
      mb_color(b, v[k], t.col[i * 3], t.col[i * 3 + 1], t.col[i * 3 + 2]);
    }
    mb_quad(b, v[0], v[1], v[2], v[3]);
  }
  mb_free(&t);
}
/* a wheel: a short cylinder across z at c */
static void wheel(mesh_build *b, v3 c, float r, float w, const float col[3]) {
  const int S = 12;
  t3_color l = lin(col[0], col[1], col[2]);
  for (int i = 0; i < S; i++) {
    float a0 = 2 * PI_F * (float)i / S, a1 = 2 * PI_F * (float)(i + 1) / S, s0, c0, s1, c1;
    cw_sincos(a0, &s0, &c0), cw_sincos(a1, &s1, &c1);
    v3 n0 = V(c0, s0, 0), n1 = V(c1, s1, 0);
    int v[4] = { mb_vert(b, vadd(c, V(c0 * r, s0 * r, -w)), n0, 0, 0), mb_vert(b, vadd(c, V(c1 * r, s1 * r, -w)), n1, 1, 0),
                 mb_vert(b, vadd(c, V(c1 * r, s1 * r, w)), n1, 1, 1), mb_vert(b, vadd(c, V(c0 * r, s0 * r, w)), n0, 0, 1) };
    /* a printed band on two of the segments: the spin shows */
    float kk = (i % 6 == 0) ? 0.45f : 1.0f;
    for (int k = 0; k < 4; k++) mb_color(b, v[k], l.r * kk, l.g * kk, l.b * kk);
    mb_quad(b, v[0], v[3], v[2], v[1]);
    for (int sd = -1; sd <= 1; sd += 2) {
      int m = mb_vert(b, vadd(c, V(0, 0, w * (float)sd)), V(0, 0, (float)sd), 0.5f, 0.5f);
      int p = mb_vert(b, vadd(c, V(c0 * r, s0 * r, w * (float)sd)), V(0, 0, (float)sd), 0, 0);
      int q = mb_vert(b, vadd(c, V(c1 * r, s1 * r, w * (float)sd)), V(0, 0, (float)sd), 1, 0);
      float hub = (i % 4 == 0) ? 0.3f : 0.85f; /* the hub's spokes of shade */
      mb_color(b, m, l.r * 0.5f, l.g * 0.5f, l.b * 0.5f), mb_color(b, p, l.r * hub, l.g * hub, l.b * hub), mb_color(b, q, l.r * hub, l.g * hub, l.b * hub);
      if (sd > 0) mb_tri(b, m, p, q);
      else mb_tri(b, m, q, p);
    }
  }
}
/* development (tests/skate-board.mjs, the board's shape as the camera sees it): SKATE_BOARD_IDS=1 draws the deck red, its grip
   magenta, the trucks blue and the wheels green, flat and unlit, and hides the rider, so a frame's pixels say which part each
   is. The wheel meshes follow the deck, grip and truck hardware. */
static void board_ids(t3_object *g, int first_wheel) {
  if (!getenv("SKATE_BOARD_IDS")) return;
  static const uint32_t ID[4] = { 0xff0000, 0xff00ff, 0x0000ff, 0x00ff00 };
  for (int i = 0; i < g->child_count; i++) {
    t3_object *o = g->children[i];
    if (o->type != T3_MESH) continue;
    t3_mesh *m = (t3_mesh *)o;
    t3_material *b = t3_mesh_basic_material_new(ID[i < 2 ? i : i < first_wheel ? 2 : 3]);
    b->tone_mapped = false, b->fog = false;
    for (int k = 0; k < m->material_count; k++) t3_release(m->materials[k]), m->materials[k] = b, t3_retain(b);
    t3_release(b);
    o->cast_shadow = false;
  }
}

/* the earlier board (SKATE_BOARD_CONTROL=1: tests/skate-board.mjs's control, which must fail its measures): a
   12 mm plank with tall kicktails, light steel trucks of boxes, wide cream wheels */
static t3_object *board_model_control(const float col[3], t3_object *wheels[4]) {
  mesh_build deck = { 0 }, grip = { 0 }, hw = { 0 }, wb = { 0 };
  const int NS = 16;
  const float L = 0.40f, W = 0.105f, T = 0.012f;
  /* along the length: the deck's height (kicktails rise over the last 13 cm) */
  for (int i = 0; i < NS; i++) {
    float x0 = -L + 2 * L * (float)i / NS, x1 = -L + 2 * L * (float)(i + 1) / NS;
    float y0 = DECK_Y - T + 0.06f * cw_pow(clampf((fabsf(x0) - 0.27f) / 0.13f, 0, 1), 1.6f), y1 = DECK_Y - T + 0.06f * cw_pow(clampf((fabsf(x1) - 0.27f) / 0.13f, 0, 1), 1.6f);
    /* round the ends: the width narrows over the last 6 cm */
    float w0 = W * (fabsf(x0) > 0.34f ? cw_pow(1 - (fabsf(x0) - 0.34f) / 0.07f, 0.5f) : 1), w1 = W * (fabsf(x1) > 0.34f ? cw_pow(1 - clampf((fabsf(x1) - 0.34f) / 0.07f, 0, 0.98f), 0.5f) : 1);
    v3 n = vnorm(V(-(y1 - y0), x1 - x0, 0));
    /* the top (grip) and the bottom (the graphic in the seat's colour) */
    int a = mb_vert(&grip, V(x0, y0 + T, -w0), n, x0, -w0), b2 = mb_vert(&grip, V(x1, y1 + T, -w1), n, x1, -w1), c = mb_vert(&grip, V(x1, y1 + T, w1), n, x1, w1), d = mb_vert(&grip, V(x0, y0 + T, w0), n, x0, w0);
    mb_quad(&grip, a, d, c, b2);
    t3_color gc = lin(col[0], col[1], col[2]), wc = lin(0.95f, 0.92f, 0.85f);
    bool stripe = (i == 4 || i == 11);
    int e = mb_vert(&deck, V(x0, y0, -w0), vmul(n, -1), 0, 0), f = mb_vert(&deck, V(x1, y1, -w1), vmul(n, -1), 1, 0), g = mb_vert(&deck, V(x1, y1, w1), vmul(n, -1), 1, 1),
        h = mb_vert(&deck, V(x0, y0, w0), vmul(n, -1), 0, 1);
    t3_color cc = stripe ? wc : gc;
    mb_color(&deck, e, cc.r, cc.g, cc.b), mb_color(&deck, f, cc.r, cc.g, cc.b), mb_color(&deck, g, cc.r, cc.g, cc.b), mb_color(&deck, h, cc.r, cc.g, cc.b);
    mb_quad(&deck, e, f, g, h);
    /* the edges: plywood */
    t3_color ec = lin(0.85f, 0.7f, 0.5f);
    for (int sd = -1; sd <= 1; sd += 2) {
      float ww0 = w0 * (float)sd, ww1 = w1 * (float)sd;
      int p = mb_vert(&deck, V(x0, y0, ww0), V(0, 0, (float)sd), 0, 0), q = mb_vert(&deck, V(x1, y1, ww1), V(0, 0, (float)sd), 1, 0), r = mb_vert(&deck, V(x1, y1 + T, ww1), V(0, 0, (float)sd), 1, 1),
          s = mb_vert(&deck, V(x0, y0 + T, ww0), V(0, 0, (float)sd), 0, 1);
      mb_color(&deck, p, ec.r, ec.g, ec.b), mb_color(&deck, q, ec.r, ec.g, ec.b), mb_color(&deck, r, ec.r, ec.g, ec.b), mb_color(&deck, s, ec.r, ec.g, ec.b);
      if (sd > 0) mb_quad(&deck, p, q, r, s);
      else mb_quad(&deck, p, s, r, q);
    }
  }
  /* trucks and wheels */
  static const float steel[3] = { 0.78f, 0.8f, 0.84f }, urethane[3] = { 1.0f, 0.95f, 0.75f };
  for (int t = -1; t <= 1; t += 2) {
    float x = 0.21f * (float)t;
    bx(&hw, V(x, 0.075f, 0), V(0.03f, 0.016f, 0.03f), steel);    /* the baseplate and kingpin */
    bx(&hw, V(x, 0.045f, 0), V(0.014f, 0.014f, 0.09f), steel);   /* the hanger and axle */
  }
  wheel(&wb, V(0, 0, 0), 0.028f, 0.018f, urethane); /* one wheel, four times: each turns on its axle */
  t3_object *g = t3_group_new();
  t3_material *md = t3_mesh_standard_material_new(0xffffff);
  md->vertex_colors = true, md->roughness = 0.45f;
  t3_material *mg = t3_mesh_standard_material_new(0x222326);
  mg->roughness = 0.95f;
  tex_apply(mg, MAT_ASPHALT, 1.2f, 0.6f);
  mg->color = lin(0.16f, 0.16f, 0.17f);
  t3_material *mh = t3_mesh_standard_material_new(0xffffff);
  mh->vertex_colors = true, mh->roughness = 0.35f, mh->metalness = 0.3f;
  t3_mesh *m1 = t3_mesh_new(mb_finish(&deck), md), *m2 = t3_mesh_new(mb_finish(&grip), mg), *m3 = t3_mesh_new(mb_finish(&hw), mh);
  t3_mesh *ms[3] = { m1, m2, m3 };
  for (int i = 0; i < 3; i++) {
    ms[i]->base.cast_shadow = true, ms[i]->base.receive_shadow = true;
    t3_release(ms[i]->geometry);
    t3_object_add(g, ms[i]);
    t3_release(ms[i]);
  }
  t3_geometry *wg = mb_finish(&wb);
  for (int t = 0; t < 4; t++) {
    t3_mesh *w = t3_mesh_new(wg, mh);
    w->base.cast_shadow = true, w->base.receive_shadow = true;
    w->base.position = V(0.21f * ((t & 1) ? 1.0f : -1.0f), 0.028f, 0.085f * ((t & 2) ? 1.0f : -1.0f));
    t3_object_add(g, w);
    wheels[t] = &w->base;
    t3_release(w);
  }
  t3_release(wg);
  t3_release(md), t3_release(mg), t3_release(mh);
  board_ids(g,3);
  return g;
}

/* a prism into a builder: a convex outline in the (z, y) plane (counterclockwise seen from +x), from x0 to x1 */
static void prism(mesh_build *b, const float (*o)[2], int n, float x0, float x1, const float col[3]) {
  t3_color l = lin(col[0], col[1], col[2]);
  for (int sd = 0; sd < 2; sd++) { /* the two ends, fanned */
    float x = sd ? x1 : x0, nx = sd ? 1.0f : -1.0f;
    int v0 = -1, vp = -1;
    for (int i = 0; i < n; i++) {
      int k = sd ? n - 1 - i : i;
      int v = mb_vert(b, V(x, o[k][1], o[k][0]), V(nx, 0, 0), o[k][0], o[k][1]);
      mb_color(b, v, l.r, l.g, l.b);
      if (v0 < 0) v0 = v;
      else if (vp >= 0 && vp != v0) mb_tri(b, v0, vp, v);
      vp = v;
    }
  }
  for (int i = 0; i < n; i++) { /* the sides */
    const float *p = o[i], *q = o[(i + 1) % n];
    v3 nn = vnorm(V(0, -(q[0] - p[0]), q[1] - p[1])); /* outward: the edge turned clockwise */
    int a = mb_vert(b, V(x0, p[1], p[0]), nn, 0, 0), c = mb_vert(b, V(x1, p[1], p[0]), nn, 1, 0), d = mb_vert(b, V(x1, q[1], q[0]), nn, 1, 1), e = mb_vert(b, V(x0, q[1], q[0]), nn, 0, 1);
    mb_color(b, a, l.r, l.g, l.b), mb_color(b, c, l.r, l.g, l.b), mb_color(b, d, l.r, l.g, l.b), mb_color(b, e, l.r, l.g, l.b);
    mb_quad(b, a, c, d, e);
  }
}

#define WHEEL_OFFSET .0875f
/* The park-wide shadow map misses details the size of a wheel. Combine
 * the four contact patches and the softer occlusion below the deck on
 * one quad in the pavement frame, independent of the deck's roll. */
static t3_texture *board_shade_map(void) {
  static t3_texture *map;
  if (map) return map;
  enum { W=128, H=64 };
  static uint8_t px[W*H*4];
  for (int j=0; j<H; j++) for (int i=0; i<W; i++) {
    float x = fabsf((i+.5f)/W-.5f), z = .5f*fabsf((j+.5f)/H-.5f);
    float u = (x-BOARD_AXLE_X)/.038f, v = (z-WHEEL_OFFSET)/.029f;
    float d = u*u + v*v;
    float dx = fmaxf(x-.21f,0)/.14f, dz = z/.125f;
    float shade = .25f*expf(-dx*dx-dz*dz) + .43f*expf(-d) + .27f*expf(-4*d);
    int p = 4*(j*W+i);
    px[p] = px[p+1] = px[p+2] = 255;
    px[p+3] = (uint8_t)(255*shade);
  }
  map = t3_texture_new(W,H,px);
  map->wrap_s = map->wrap_t = T3_REPEAT;
  map->color_space = T3_NO_COLOR_SPACE;
  return map;
}

static t3_mesh *board_shade(cw_node root) {
  /* Keep the translucent contact patch clear of the ground even at 70 m with a 24-bit depth buffer. */
  mesh_build b = {0};
  for (int k=0; k<4; k++) {
    float u = k>=2, v = k==1 || k==2;
    int a = mb_vert(&b,V(u-.5f,.0135f,.5f*(v-.5f)),V(0,1,0),u,v);
    mb_color(&b,a,1,1,1);
  }
  mb_quad(&b,0,1,2,3);
  t3_geometry *geo = mb_finish(&b);
  t3_material *mat = t3_mesh_basic_material_new(0x0a101d);
  mat->vertex_colors = mat->transparent = true;
  mat->depth_write = false;
  t3_material_set_texture(mat,T3_MAP,board_shade_map());
  t3_mesh *shade = t3_mesh_new(geo,mat);
  shade->base.cast_shadow = shade->base.receive_shadow = false;
  shade->base.render_order = 6;
  cw_node node = cw_node_new("Node3D","BoardShade");
  cw_node_add_child(root,node);
  cw_node3d_set_object(node,&shade->base);
  t3_release(geo);
  t3_release(mat);
  t3_release(shade);
  return shade;
}

/* Revolve the rounded tread and the two recessed bearing shields. Only
 * the outer sidewall carries the broken ink stripe that shows the spin. */
static void wheel_round(mesh_build *b, float r, float w, float offset, const float col[3]) {
  enum { SEGMENTS=20 };
  t3_color rubber = lin(col[0],col[1],col[2]);
  t3_color ink = lin(.19f,.18f,.22f), alloy = lin(.72f,.74f,.76f), seal = lin(.11f,.12f,.15f);
  /* Radius, distance from centre, radial and axial normal, material. */
  enum { TREAD, PRINT, SEAL, STEEL };
  static const struct { float radius, z, nr, nz; int finish; } profile[] = {
    {1,   .62f,  1, .06f, TREAD},
    {.95f,.88f,.76f,.65f, TREAD},
    {.83f,   1,.18f,.98f, TREAD},
    {.75f,   1,  0,    1, PRINT},
    {.61f,   1,  0,    1, PRINT},
    {.54f,   1,  0,    1, TREAD},
    {.42f,.89f,-.6f, .8f, SEAL},
    {.28f,.89f,  0,    1, SEAL},
    {.22f,   1,-.5f,.87f, STEEL},
    {.12f,   1,  0,    1, STEEL},
  };
  enum { RINGS = sizeof profile / sizeof *profile };
  int ring[2][RINGS][SEGMENTS];
  for (int i=0; i<SEGMENTS; i++) {
    float sn,cs;
    cw_sincos(2*PI_F*i/SEGMENTS,&sn,&cs);
    for (int face=0; face<2; face++) {
      int side = face ? 1 : -1;
      for (int k=0; k<RINGS; k++) {
        float radius = profile[k].radius*r, nr = profile[k].nr;
        v3 pos = V(cs*radius,sn*radius,offset+side*w*profile[k].z);
        int v = mb_vert(b,pos,V(cs*nr,sn*nr,side*profile[k].nz),0,0);
        ring[face][k][i] = v;
        t3_color color = rubber;
        switch (profile[k].finish) {
          case PRINT: if (side*offset>0 && i%10<7) color = ink; break;
          case SEAL: color = seal; break;
          case STEEL: color = alloy; break;
        }
        mb_color(b,v,color.r,color.g,color.b);
      }
    }
  }
  for (int face=0; face<2; face++) {
    int side = face ? 1 : -1;
    int centre = mb_vert(b,V(0,0,offset+side*w),V(0,0,side),0,0);
    mb_color(b,centre,ink.r,ink.g,ink.b);
    for (int i=0; i<SEGMENTS; i++) {
      int j = (i+1)%SEGMENTS;
      if (!face) mb_quad(b,ring[0][0][i],ring[0][0][j],ring[1][0][j],ring[1][0][i]);
      int a = face ? i : j, c = face ? j : i;
      for (int k=1; k<RINGS; k++) {
        int *outer = ring[face][k-1], *inner = ring[face][k];
        mb_quad(b,outer[a],outer[c],inner[c],inner[a]);
      }
      mb_tri(b,centre,ring[face][RINGS-1][a],ring[face][RINGS-1][c]);
    }
  }
}

/* the deck's half width at x along it: popsicle ends, each a half circle as wide as the deck */
static float deck_half_w(float x, float L, float W) {
  float e = fabsf(x) - (L - W);
  return e <= 0 ? W : W * sqrtf(fmaxf(0, 1 - (e / W) * (e / W)));
}

/* the rail's outward normal at x on side sd (+1 the toe edge, -1 the heel): square to the outline, round the ends */
static v3 rail_normal(float x, float L, float W, float sd) {
  const float e = 0.002f;
  float dw = (deck_half_w(x + e, L, W) - deck_half_w(x - e, L, W)) / (2 * e);
  if (fabsf(x) > L - e) dw = x > 0 ? -40.0f : 40.0f; /* the tip: straight out along the board */
  return vnorm(V(-clampf(dw, -40, 40), 0, sd));
}

/* the board: a street deck, nose along +x, its top at y = DECK_Y between the trucks (view.h's measures). The deck is
   81 cm by 20.3 cm and 11 mm thick: concave across its width (the rails 4 mm over the middle), kicked up 19 degrees
   at both ends (pose.c's deck_rise), with cut grip on top, a rider print underneath and the maple's thin edge
   between. The trucks sit low and narrow under it, dark: a small baseplate, the kingpin's housing and a bushing, and
   a triangular hanger tapering out to the axle, so the gap under the deck stays open between the wheels. The wheels
   are 53 mm across and 31 mm wide, rounded at the lips. */
static t3_object *board_model(int skin, const float col[3], t3_object *wheels[4], t3_object *hangers[2]) {
  if (getenv("SKATE_BOARD_CONTROL")) return board_model_control(col, wheels);
  mesh_build deck = { 0 }, grip = { 0 }, hw = { 0 }, wb = { 0 };
  const int NX = 48, NZ = 8;
  const float L = BOARD_HALF_LENGTH, W = BOARD_HALF_WIDTH, T = BOARD_THICKNESS, CONC = BOARD_CONCAVE;
  /* the top's height at (x, z) and its normal */
#define DECK_H(x, z, w) (DECK_Y + deck_rise((x), NULL) + CONC * ((z) / W) * ((z) / W))
  t3_color ec = lin(0.86f, 0.74f, 0.56f), ec2 = lin(0.62f, 0.5f, 0.36f);
  for (int i = 0; i < NX; i++) {
    float x0 = -L + 2 * L * (float)i / NX, x1 = -L + 2 * L * (float)(i + 1) / NX;
    float w0 = deck_half_w(x0, L, W), w1 = deck_half_w(x1, L, W), sl0, sl1;
    deck_rise(x0, &sl0), deck_rise(x1, &sl1);
    for (int j = 0; j < NZ; j++) {
      float t0 = -1 + 2 * (float)j / NZ, t1 = -1 + 2 * (float)(j + 1) / NZ;
      float X[4] = { x0, x1, x1, x0 }, Z[4] = { t0 * w0, t1 * w1, t1 * w1, t0 * w0 }, SL[4] = { sl0, sl1, sl1, sl0 };
      Z[1] = t0 * w1, Z[2] = t1 * w1, Z[3] = t1 * w0;
      int a[4], c[4];
      for (int k = 0; k < 4; k++) {
        float y = DECK_H(X[k], Z[k], W);
        v3 n = vnorm(V(-SL[k], 1, -2 * CONC * Z[k] / (W * W)));
        float u=.5f+.5f*X[k]/L, v=.2f*Z[k]/W;
        a[k] = mb_vert(&grip, V(X[k], y, Z[k]), n, u, .75f+v);
        c[k] = mb_vert(&deck, V(X[k], y - T, Z[k]), vmul(n, -1), u, .25f+v);
        mb_color(&deck, c[k], 1, 1, 1);
      }
      /* (x0,t0) (x1,t0) (x1,t1) (x0,t1): the top faces up, the bottom down */
      mb_quad(&grip, a[0], a[3], a[2], a[1]);
      mb_quad(&deck, c[0], c[1], c[2], c[3]);
    }
    /* the rails: the maple's edge, 11 mm, a darker ply line along its middle */
    for (int sd = -1; sd <= 1; sd += 2) {
      float z0 = w0 * (float)sd, z1 = w1 * (float)sd, ya = DECK_H(x0, z0, W), yb = DECK_H(x1, z1, W);
      v3 n0 = rail_normal(x0, L, W, (float)sd), n1 = rail_normal(x1, L, W, (float)sd);
      for (int ly = 0; ly < 3; ly++) {
        float f0 = (float)ly / 3, f1 = (float)(ly + 1) / 3;
        t3_color cc = ly == 1 ? ec2 : ec;
        /* The unprinted strip between faces leaves the maple untinted. */
        int p = mb_vert(&deck, V(x0, ya - T + T * f0, z0), n0, .48f, .495f);
        int q = mb_vert(&deck, V(x1, yb - T + T * f0, z1), n1, .52f, .495f);
        int r = mb_vert(&deck, V(x1, yb - T + T * f1, z1), n1, .52f, .505f);
        int s = mb_vert(&deck, V(x0, ya - T + T * f1, z0), n0, .48f, .505f);
        mb_color(&deck, p, cc.r, cc.g, cc.b), mb_color(&deck, q, cc.r, cc.g, cc.b), mb_color(&deck, r, cc.r, cc.g, cc.b), mb_color(&deck, s, cc.r, cc.g, cc.b);
        if (sd > 0) mb_quad(&deck, p, q, r, s);
        else mb_quad(&deck, p, s, r, q);
      }
    }
  }
#undef DECK_H
  /* the trucks: dark cast metal, the axle bright steel, the bushings a muted version of the seat's colour */
  static const float cast[3] = { 0.30f, 0.31f, 0.33f }, plate[3] = { 0.24f, 0.25f, 0.27f }, steel[3] = { 0.62f, 0.63f, 0.66f };
  const float bush[3] = { 0.35f + 0.4f * col[0], 0.35f + 0.4f * col[1], 0.35f + 0.4f * col[2] };
  const float R = BOARD_WHEEL_R, AX = BOARD_AXLE_X, under = DECK_Y - T; /* the deck's underside between the trucks */
  /* (the parts stack without overlapping: each one's top is the face under it, so no two faces lie in one plane inside
     another part, where the depth test would pick between them at a distance) */
  /* Include a 6 mm riser in the baseplate. At Big Sky's far starting
   * platform the deck and plate need over 12 mm of depth separation. */
  const float plate_h = .015f;
  const float hang_top = R + 0.0262f, plate_lo = under - plate_h, house_lo = 0.0645f;
  for (int t = -1; t <= 1; t += 2) {
    float x = AX * (float)t, in = -(float)t; /* in: toward the deck's middle, where the kingpin leans */
    /* Seat the riser in the curved maple and omit its hidden top face. */
    board_box(&hw, V(x, under - plate_h*.5f + .0005f, 0), V(.0315f, plate_h*.5f + .0005f, .0295f), plate, true);
    bx(&hw, V(x + in * 0.007f, 0.5f * (plate_lo + house_lo), 0), V(0.0165f, 0.5f * (plate_lo - house_lo), 0.0135f), plate); /* the kingpin's housing */
    bx(&hw, V(x + in * 0.012f, 0.5f * (house_lo + hang_top), 0), V(0.0072f, 0.5f * (house_lo - hang_top), 0.0098f), bush); /* the bushing */
  }
  mesh_build hanger = {0};
  {
    /* the hanger, seen from behind a flat triangle: deep at the pivot, tapering out to the axle */
    static const float HG[6][2] = { { -0.066f, -HANGER_DROP }, { 0.066f, -HANGER_DROP }, { 0.066f, 0.0074f }, { 0.019f, 0.0262f }, { -0.019f, 0.0262f }, { -0.066f, 0.0074f } };
    prism(&hanger, HG, 6, -HANGER_HALF, HANGER_HALF, cast);
    /* the axle, out of the hanger into the wheel's hub (no nut: its face would lie a few millimetres over the wheel's) */
    for (int sd = -1; sd <= 1; sd += 2) rod_z(&hanger, V(0, 0, 0.0842f * (float)sd), V(0.0031f, 0.0031f, 0.0182f), steel);
  }
  static const float urethane[3] = { 0.83f, 0.79f, 0.68f };
  /* The printed bands spin together. Pairing both wheels leaves
   * two draws for independent hangers at the original seven meshes. */
  for (int side=-1; side<=1; side+=2) wheel_round(&wb,R,.0155f,side*WHEEL_OFFSET,urethane);
  t3_object *g = t3_group_new();
  t3_material *md = t3_mesh_standard_material_new(0xffffff);
  md->vertex_colors = true, md->roughness = 0.5f;
  tex_apply(md, MAT_METAL, .13f, .16f);
  t3_texture *print = deck_print(skin,col);
  t3_material_set_texture(md,T3_MAP,print);
  t3_material *mg = t3_mesh_standard_material_new(0xffffff);
  mg->roughness = 0.95f;
  tex_apply(mg, MAT_ASPHALT, 1.2f, 0.6f);
  t3_material_set_texture(mg,T3_MAP,print);
  t3_release(print);
  t3_material *mh = t3_mesh_standard_material_new(0xffffff);
  mh->vertex_colors = true, mh->roughness = 0.45f, mh->metalness = 0.55f;
  t3_material *mw = t3_mesh_standard_material_new(0xffffff);
  mw->vertex_colors = true, mw->roughness = 0.6f, mw->metalness = 0;
  t3_mesh *m1 = t3_mesh_new(mb_finish(&deck), md), *m2 = t3_mesh_new(mb_finish(&grip), mg), *m3 = t3_mesh_new(mb_finish(&hw), mh);
  t3_mesh *ms[3] = { m1, m2, m3 };
  for (int i = 0; i < 3; i++) {
    ms[i]->base.cast_shadow = true, ms[i]->base.receive_shadow = true;
    t3_release(ms[i]->geometry);
    t3_object_add(g, ms[i]);
    t3_release(ms[i]);
  }
  t3_geometry *hg = mb_finish(&hanger), *wg = mb_finish(&wb);
  for (int pair=0; pair<2; pair++) {
    for (int axle=0; axle<2; axle++) {
      t3_mesh *mesh = t3_mesh_new(pair ? wg : hg, pair ? mw : mh);
      mesh->base.cast_shadow = mesh->base.receive_shadow = true;
      mesh->base.position = V(axle ? AX : -AX,R,0);
      t3_object_add(g,mesh);
      (pair ? wheels : hangers)[axle] = &mesh->base;
      t3_release(mesh);
    }
  }
  t3_release(hg);
  t3_release(wg);
  t3_release(md), t3_release(mg), t3_release(mh), t3_release(mw);
  board_ids(g,5);
  return g;
}

/* ── init ─────────────────────────────────────────────────────────────── */

static void hide_all(t3_object *o) {
  o->visible = false;
  for (int i = 0; i < o->child_count; i++) hide_all(o->children[i]);
}
/* The glTF shares materials across instances. Give each rider independent
 * reflected light, including when several seats use the same skin. */
static void rider_materials(seat *s, t3_object *o) {
  if (o->type == T3_SKINNED_MESH) {
    t3_mesh *mesh = (t3_mesh *)o;
    for (int i=0; i<mesh->material_count; i++) {
      t3_material *src = mesh->materials[i];
      if (!src->name || !src->map) continue;
      int part = !strcmp(src->name,"skin_face") ? 0 : !strcmp(src->name,"skin_skin") ? 1 : -1;
      if (part < 0) continue;
      if (!s->skin_mat[part]) {
        t3_material *m = s->skin_mat[part] = t3_material_clone(src);
        cw_skin_shading_desc skin;
        if (cw_skin_shading_get(src,&skin)) cw_skin_shading_apply(m,&skin);
        /* Reuse albedo so eyebrows, lip edges and freckles shadow the fill. */
        t3_material_set_texture(m,T3_EMISSIVE_MAP,m->map);
      }
      mesh->materials[i] = t3_retain(s->skin_mat[part]);
      t3_release(src);
    }
  }
  if (o->type == T3_SKINNED_MESH || o->type == T3_MESH) o->cast_shadow = !(o->name && !strncmp(o->name, "Hair", 4)), o->receive_shadow = true;
  for (int i = 0; i < o->child_count; i++) rider_materials(s,o->children[i]);
}

/* the sky behind everything: a dome of colour from a deep blue overhead to a pale blue at the horizon, and a few
 * layered marine clouds (the ProceduralSky still lights the park and fills the reflections; its own background is off:
 * a physical sky at this exposure reads grey, and this game's sky is a postcard's) */
static void sky_dome(cw_node parent, const scenery_mood *md) {
  for (int k = 0; k < MAXP; k++)
    if (cw_node_valid(VW.dome[k])) cw_node_free(VW.dome[k]);
  mesh_build b = { 0 };
  /* the dome is unlit: it holds its brightness whatever the park's exposure, a bright sky over a darker ground */
  bool coast = md == scenery_mood_of(PARK_SUNNY);
  float sk = (coast ? 2.15f : 2.5f) * cw_pow(2.0f, -md->exposure), ck = sk * 1.1f;
  sk /= 1.0f - DITHER_K; /* (the dither's mean, given back) */
  /* Match the ProceduralSky latitude and declination so the scattering
   * lobe sits above the same part of the coast as the sun's reflection. */
  float sh, ch, sl, cl, sd, cd, so, co;
  cw_sincos((md->time - 12)*PI_F/12, &sh, &ch);
  cw_sincos(34*PI_F/180, &sl, &cl);
  cw_sincos(18*PI_F/180, &sd, &cd);
  cw_sincos(md->north*PI_F/180, &so, &co);
  float east = -cd*sh, south = cd*ch*sl - sd*cl;
  v3 sun = V(east*co+south*so, sd*sl+cd*ch*cl, south*co-east*so);
  const int AZ = 80, EL = 40;
  const float R = 380;
  for (int j = 0; j <= EL; j++) {
    float e = -0.12f + (PI_F * 0.5f + 0.12f) * (float)j / EL, se, ce;
    cw_sincos(e, &se, &ce);
    float k = clampf(se, 0, 1);
    /* horizon pale, zenith deep; a warm whisper at the very bottom */
    /* the mood's horizon up to its zenith, quickly: most of the sky is near the zenith's colour */
    float kk = cw_pow(k, coast ? .239f : .29f); /* a thin band of the horizon's colour, the rest the zenith's */
    float r = md->horizon[0] + (md->zenith[0] - md->horizon[0]) * kk, g = md->horizon[1] + (md->zenith[1] - md->horizon[1]) * kk, bl = md->horizon[2] + (md->zenith[2] - md->horizon[2]) * kk;
    if (se < 0) r = md->fog[0], g = md->fog[1], bl = md->fog[2];
    t3_color c = lin(r, g, bl);
    for (int i = 0; i <= AZ; i++) {
      float a = 2 * PI_F * (float)i / AZ, sa, ca;
      cw_sincos(a, &sa, &ca);
      v3 p = V(ca * ce * R, se * R, sa * ce * R);
      int v = mb_vert(&b, p, vmul(vnorm(p), -1), (float)i / AZ * 72, (e + 0.12f) / (PI_F * 0.5f + 0.12f) * 20); /* (the dither's texels: finer than a pixel) */
      float d = 1-clampf(vdot(vmul(p,1/R),sun),0,1);
      float glow = (.42f/(1+21*d) + 1.85f/(1+530*d)) * clampf(1.25f-2*sun.y,0,1);
      if (coast) glow *= .79f;
      mb_color(&b, v, (c.r+glow)*sk, (c.g+.54f*glow)*sk, (c.b+.18f*glow)*sk);
    }
  }
  for (int j = 0; j < EL; j++)
    for (int i = 0; i < AZ; i++) {
      int a = j * (AZ + 1) + i;
      mb_quad(&b, a, a + 1, a + AZ + 2, a + AZ + 1);
    }
  /* clouds: cumulus cards (the cloud texture, soft edged, sunlit tops) at 300 m, a few overlapping in each bank */
  mesh_build cb = { 0 };
  uint32_t h = 977;
  t3_color tint = lin(md->cloud[0], md->cloud[1], md->cloud[2]);
  /* Two long banks sit low over the sea on either side of the pier.
   * Keep a strip of sky behind the cabins at the top of the wheel. */
  int banks = coast ? 12 : 10;
  for (int c = 0; c < banks; c++) {
    h = h * 1664525u + 1013904223u;
    float az = (float)(h >> 8) / 16777216.0f * 2 * PI_F;
    h = h * 1664525u + 1013904223u;
    float el = 0.02f + 0.26f * (float)(h >> 8) / 16777216.0f;
    if (c >= 10) {
      az = c == 10 ? -.39f : .36f;
      el = c == 10 ? .045f : .083f;
    }
    for (int p = 0; p < 2; p++) {
      h = h * 1664525u + 1013904223u;
      float da = ((float)(h >> 8) / 16777216.0f - 0.5f) * 0.22f, de = ((float)((h >> 4) & 255) / 255.0f) * 0.03f;
      float sa, ca, se, ce;
      cw_sincos(az + da, &sa, &ca), cw_sincos(el + de, &se, &ce);
      float R = 300 - (float)p * 4;
      v3 cen = V(ca * ce * R, se * R, sa * ce * R);
      v3 fw = vnorm(vmul(cen, -1)), right = vnorm(vcross(fw, V(0, 1, 0))), up = vcross(right, fw);
      float wx = 64 + 48 * (float)((h >> 12) & 255) / 255.0f, wy = wx * (p ? .14f : .26f);
      v3 P[4] = { vsub(cen, vmul(right, wx)), vadd(cen, vmul(right, wx)), vadd(vadd(cen, vmul(right, wx)), vmul(up, wy * 2)), vadd(vsub(cen, vmul(right, wx)), vmul(up, wy * 2)) };
      static const float UV[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
      int v[4];
      float k = ck * (coast ? .72f + .40f*p : .75f + .49f*p);
      for (int i = 0; i < 4; i++) v[i] = mb_vert(&cb, P[i], fw, (p & 1) ? 1 - UV[i][0] : UV[i][0], (UV[i][1]+p)*.5f), mb_color(&cb, v[i], tint.r * k, tint.g * k, tint.b * k);
      mb_quad(&cb, v[0], v[1], v[2], v[3]);
    }
  }
  /* dithered: a smooth gradient over a few levels of the screen's 8 bits bands (a sunset's most); noise finer than a
     pixel, a level and a half deep, breaks the bands up. (Drawn with the transparent pass's program, the clouds' own:
     first of the transparent things, behind everything the depth test keeps in front of it.) */
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true;
  m->side = T3_DOUBLE_SIDE;
  m->depth_write = false;
  m->fog = false;
  if (!getenv("SKATE_NO_DITHER")) m->transparent = true, t3_material_set_texture(m, T3_MAP, tex_dither());
  t3_geometry *g = mb_finish(&b);
  t3_material *cm = t3_mesh_basic_material_new(0xffffff);
  cm->vertex_colors = true, cm->side = T3_DOUBLE_SIDE, cm->transparent = true, cm->depth_write = false, cm->fog = false;
  t3_material_set_texture(cm, T3_MAP, tex_get(TEX_CLOUD)->map);
  t3_geometry *cg = mb_finish(&cb);
  /* one dome a view, each round its own camera and drawn only in its view (view_masks): the same geometry and
     materials, a node each */
  for (int k = 0; k < MAXP; k++) {
    t3_mesh *me = t3_mesh_new(g, m);
    me->base.cast_shadow = false, me->base.receive_shadow = false;
    me->base.frustum_culled = false;
    me->base.render_order = -100;
    t3_mesh *cme = t3_mesh_new(cg, cm);
    cme->base.cast_shadow = false, cme->base.receive_shadow = false, cme->base.frustum_culled = false, cme->base.render_order = -99;
    t3_object_add(&me->base, &cme->base);
    t3_release(cme);
    cw_node n = cw_node_new("Node3D", "SkyDome");
    cw_node_add_child(parent, n);
    cw_node3d_set_object(n, &me->base);
    t3_release(me);
    cw_node_set(n, "visible", cw_val_bool(k == 0));
    VW.dome[k] = n;
  }
  t3_release(g), t3_release(m), t3_release(cg), t3_release(cm);
}

/* what each view draws, said before the frame (a mask of views per object keeps a split screen in one pass): each
 * view's sky dome round its own camera, and a token gone from the view of each player who has taken it. views: how
 * many the frame draws (1 when one camera fills the screen: a mask means nothing there, visible says it all). */
static void view_masks(int views) {
  /* The depth camera looks along the light's -Z axis. Starting it
   * inside the park cuts away the half facing the sun. Give all views
   * one stable projection with the park midway through its 260 m depth. */
  cw_sky_state sky;
  cw_sky_get_state(cw_scene_app_tree(), &sky);
  if (sky.active) cw_node3d_set_position(VW.sun, vmad(VW.park_c, sky.sun_direction, 130));
  if (views < 1) views = 1;
  /* the one-pass gate's controls (tests/skate-onepass.mjs): SKATE_VIEWS_CONTROL=masks gives each view the next one's
     dome and tokens, =tokens the next one's tokens only */
  static int shift = -1;
  if (shift < 0) {
    const char *c = getenv("SKATE_VIEWS_CONTROL");
    shift = c && !strcmp(c, "masks") ? 3 : c && !strcmp(c, "tokens") ? 2 : 0;
  }
  const int sh = (shift & 1) && views > 1 ? 1 : 0, sht = (shift & 2) && views > 1 ? 1 : 0;
  for (int k = 0; k < MAXP; k++) {
    if (!cw_node_valid(VW.dome[k])) continue;
    bool on = k < views;
    cw_node_set(VW.dome[k], "visible", cw_val_bool(on));
    if (!on) continue;
    v3 c = cw_node3d_global_position(VW.cam[k]);
    cw_node3d_set_position(VW.dome[k], V(c.x, 0, c.z));
    cw_node3d_set_views(VW.dome[k], views > 1 ? 1u << ((k + sh) % views) : CW_VIEWS_ALL);
  }
  for (int t = 0; t < VW.ntoken; t++) {
    if (!cw_node_valid(VW.token[t])) continue;
    uint32_t m = 0;
    for (int v = 0; v < views && v < MAXP; v++)
      if (!(VW.token_seen[v] & (1u << t))) m |= 1u << ((v + sht) % views);
    cw_node_set(VW.token[t], "visible", cw_val_bool(m != 0));
    cw_node3d_set_views(VW.token[t], views > 1 ? m : CW_VIEWS_ALL);
  }
}

bool view_init_step(cw_node root, int *done, int *total) {
  enum { S_ROOT, S_TEX, S_MATS = S_TEX + MAT_KINDS * 8, S_SKINS, S_DONE = S_SKINS + NSKINS };
  static int step, tex_k;
  *total = S_DONE;
  *done = step;
  if (step == S_ROOT) {
    memset(&VW, 0, sizeof VW);
    VW.root = root;
    VW.world = cw_node_new("Node3D", "World");
    cw_node_add_child(root, VW.world);
    VW.env = cw_node_new("WorldEnvironment", "Env");
    cw_node_add_child(root, VW.env);
    cw_node_set(VW.env, "use_background", cw_val_bool(false));
    cw_node_set(VW.env, "hemi_energy", cw_val_float(0.35f));
    cw_node_set(VW.env, "sky_color", cw_val_color(0.55f, 0.7f, 1.0f, 1));
    cw_node_set(VW.env, "ground_color", cw_val_color(0.5f, 0.45f, 0.38f, 1));
    VW.sun = cw_node_new("DirectionalLight3D", "Sun");
    cw_node_add_child(root, VW.sun);
    cw_node_set(VW.sun, "shadow", cw_val_bool(true));
    cw_node_set(VW.sun, "shadow_size", cw_val_int(g_view_shadow_size));
    cw_node_set(VW.sun, "shadow_extent", cw_val_float(60));
    cw_node_set(VW.sun, "shadow_far", cw_val_float(260));
    cw_node_set(VW.sun, "shadow_bias", cw_val_float(-0.00018f));
    cw_node_set(VW.sun, "shadow_normal_bias", cw_val_float(0.03f));
    VW.sky = cw_node_new("ProceduralSky", "Sky");
    cw_node_add_child(root, VW.sky);
    cw_node_set(VW.sky, "sun", cw_val_string("../Sun"));
    cw_node_set(VW.sky, "time_of_day", cw_val_float(14.5f));
    cw_node_set(VW.sky, "latitude", cw_val_float(34));
    cw_node_set(VW.sky, "declination", cw_val_float(18));
    cw_node_set(VW.sky, "north", cw_val_float(30));
    cw_node_set(VW.sky, "mie", cw_val_float(0.3f));
    cw_node_set(VW.sky, "rayleigh", cw_val_float(1.25f));
    cw_node_set(VW.sky, "sun_energy", cw_val_float(4.2f));
    cw_node_set(VW.sky, "background", cw_val_bool(false));
    VW.fog = cw_node_new("HeightFog", "Haze");
    cw_node_add_child(root, VW.fog);
    cw_node_set(VW.fog, "density", cw_val_float(0.0009f));
    cw_node_set(VW.fog, "height_falloff", cw_val_float(0.06f));
    cw_node_set(VW.fog, "start_distance", cw_val_float(90));
    cw_node_set(VW.fog, "sun_scatter", cw_val_float(0.2f));
    cw_node_set(VW.fog, "use_sky_color", cw_val_bool(false));
    cw_node_set(VW.fog, "sky_distance", cw_val_float(90)); /* the sky stays blue: the haze is on the ground's distance, not on it */
    cw_node_set(VW.fog, "color", cw_val_color(0.55f, 0.7f, 0.95f, 1));
    VW.post = cw_node_new("PostProcess", "Post");
    cw_node_add_child(root, VW.post);
    cw_node_set(VW.post, "hdr", cw_val_bool(true));
    cw_node_set(VW.post, "msaa", cw_val_int(4));
    cw_node_set(VW.post, "bloom", cw_val_bool(false)); /* a sunny afternoon has little to bloom: the 0.8 ms goes to the four views */
    cw_node_set(VW.post, "bloom_intensity", cw_val_float(0.05f));
    cw_node_set(VW.post, "bloom_threshold", cw_val_float(2.5f));
    cw_node_set(VW.post, "exposure_ev", cw_val_float(0.0f));
    cw_node_set(VW.post, "tonemap", cw_val_enum("ACES_FILMIC")); /* contrast and colour: the sky stays blue, the shadows dark */
    cw_node_set(VW.post, "vignette", cw_val_bool(true)); /* a light frame on each view: the eye goes to the middle */
    cw_node_set(VW.post, "vignette_intensity", cw_val_float(0.42f));
    cw_node_set(VW.post, "vignette_smoothness", cw_val_float(0.55f));
    /* (SKATE_VIEWS_CONTROL=vignette: one vignette over the whole screen, the one-pass gate's other control) */
    cw_node_set(VW.post, "vignette_per_view", cw_val_bool(!(getenv("SKATE_VIEWS_CONTROL") && !strcmp(getenv("SKATE_VIEWS_CONTROL"), "vignette"))));
    /* the grade (tools/make-lut.mjs): a gentle S-curve and a little saturation after the tone curve */
    if (!getenv("SKATE_NO_GRADE")) {
      cw_node_set(VW.post, "lut", cw_val_string("grade.cube"));
      cw_node_set(VW.post, "grade", cw_val_bool(true));
      cw_node_set(VW.post, "grade_intensity", cw_val_float(1.0f));
    }
    cw_node_set(VW.sky, "sky_energy", cw_val_float(1.9f));
    if (getenv("SKATE_SKY")) { /* development: SKATE_SKY=sky_energy,mie,rayleigh,exposure_ev,time */
      float se = 1.9f, mi = 0.3f, ra = 1.25f, ev = 0, tod = 14.5f;
      sscanf(getenv("SKATE_SKY"), "%f,%f,%f,%f,%f", &se, &mi, &ra, &ev, &tod);
      cw_node_set(VW.sky, "sky_energy", cw_val_float(se)), cw_node_set(VW.sky, "mie", cw_val_float(mi)), cw_node_set(VW.sky, "rayleigh", cw_val_float(ra));
      cw_node_set(VW.post, "exposure_ev", cw_val_float(ev)), cw_node_set(VW.sky, "time_of_day", cw_val_float(tod));
    }
    VW.light = cw_node_new("LightingSettings", "Lighting");
    cw_node_add_child(root, VW.light);
    cw_node_set(VW.light, "mode", cw_val_enum("CLUSTERED"));
    for (int i = 0; i < MAXP; i++) {
      char nm[16];
      snprintf(nm, sizeof nm, "Cam%d", i + 1);
      VW.cam[i] = cw_node_new("Camera3D", nm);
      cw_node_set(VW.cam[i], "fov", cw_val_float(68));
      cw_node_set(VW.cam[i], "near", cw_val_float(0.1f));
      cw_node_set(VW.cam[i], "far", cw_val_float(420));
      cw_node_set(VW.cam[i], "current", cw_val_bool(i == 0));
      cw_node_add_child(root, VW.cam[i]);
    }
    /* split screen: one post chain over the laid-out views and the scene in one pass; the vignette stays each view's */
    cw_pipeline_set_views_shared_post(cw_pipeline_of(cw_scene_app_tree()), true);
    VW.built_park = -1;
    tex_k = 0;
  } else if (step >= S_TEX && step < S_MATS) {
    /* the textures, a band of rows at a time */
    while (tex_k < TEX_KINDS && tex_warm(tex_k)) tex_k++;
    if (tex_k < TEX_KINDS) tex_warm(tex_k);
    if (step == S_MATS - 1) while (tex_k < TEX_KINDS) { while (!tex_warm(tex_k)) {} tex_k++; }
  } else if (step == S_MATS) {
    for (int k = 0; k < MAT_KINDS; k++) VW.mat[k] = park_material(k);
  } else if (step >= S_SKINS && step < S_DONE) {
    int s = step - S_SKINS;
    VW.skin_res[s] = cw_res_load(SKIN_FILES[s], CW_RES_GLTF);
    if (!cw_res_gltf(VW.skin_res[s])) cw_error("skate: %s did not load", SKIN_FILES[s]);
  }
  step++;
  *done = step;
  return step >= S_DONE;
}

/* ── the park ─────────────────────────────────────────────────────────── */

/* A wheel with an open axle. Trace each half from the tread centre
 * to the bore, sharing the centre rings across both faces. */
static t3_geometry *token_geo(void) {
  mesh_build b = {0};
  enum { GOLD, HONEY, RIM, SEAL, PRINT };
  const t3_color colors[] = {
    lin(1,.76f,.08f), lin(.91f,.33f,.01f), lin(1,.96f,.67f), lin(.06f,.1f,.19f)
  };
  static const struct { float r, z, nr, nz; int finish; } section[] = {
    {.46f,    0,   1,   0,HONEY},
    {.46f,.045f,   1,   0,GOLD},
    {.46f,.068f,   1,   0,RIM},
    {.46f,.095f,   1,   0,GOLD},
    {.44f,.134f, .7f, .7f,GOLD},
    {.41f,.145f, .2f,.98f,RIM},
    {.39f,.145f,   0,   1,GOLD},
    {.37f,.145f,   0,   1,PRINT},
    {.34f,.145f,   0,   1,PRINT},
    {.32f,.145f,   0,   1,GOLD},
    {.29f,.145f,   0,   1,GOLD},
    {.26f,.122f,-.7f, .7f,HONEY},
    {.25f,.118f,   0,   1,SEAL},
    {.22f,.118f,   0,   1,SEAL},
    {.21f,.122f,   0,   1,RIM},
    {.19f,.105f,-.8f, .6f,GOLD},
    {.19f,    0,  -1,   0,HONEY},
  };
  enum { N=32, LAST=sizeof section/sizeof *section-1 };
  int ring[2][LAST+1][N];
  for (int i=0;i<N;i++) {
    float sn,cs;
    cw_sincos(2*PI_F*i/N,&sn,&cs);
    for (int face=0;face<2;face++) {
      int side=face ? 1 : -1;
      for (int k=0;k<=LAST;k++) {
        if (face && (k==0 || k==LAST)) {
          ring[face][k][i]=ring[0][k][i];
          continue;
        }
        float r=section[k].r, nr=section[k].nr;
        int v=mb_vert(&b,V(cs*r,sn*r,side*section[k].z),V(cs*nr,sn*nr,side*section[k].nz),0,0);
        ring[face][k][i]=v;
        int finish=section[k].finish;
        if (finish==PRINT) finish=i%8<5 ? SEAL : GOLD;
        t3_color c=colors[finish];
        mb_color(&b,v,c.r,c.g,c.b);
      }
    }
  }
  for (int face=0;face<2;face++) for (int k=1;k<=LAST;k++) {
    int *outer=ring[face][k-1], *inner=ring[face][k];
    for (int i=0;i<N;i++) {
      int j=(i+1)%N, a=face ? i : j, c=face ? j : i;
      mb_quad(&b,outer[a],outer[c],inner[c],inner[a]);
    }
  }
  return mb_finish(&b);
}

/* the park's light and air: its sky, sun, haze and exposure (scenery.c's moods) */
static void apply_mood(const scenery_mood *md) {
  const char *lut = md == scenery_mood_of(PARK_PLAZA) ? "plaza.cube" :
                    md == scenery_mood_of(PARK_SUNNY) ? "coast.cube" : "grade.cube";
  if (!getenv("SKATE_NO_GRADE")) cw_node_set(VW.post, "lut", cw_val_string(lut));
  cw_node_set(VW.sky, "time_of_day", cw_val_float(md->time));
  cw_node_set(VW.sky, "north", cw_val_float(md->north));
  cw_node_set(VW.sky, "sun_energy", cw_val_float(md->sun_energy));
  cw_node_set(VW.sky, "sky_energy", cw_val_float(md->sky_energy));
  cw_node_set(VW.sky, "mie", cw_val_float(md->mie));
  cw_node_set(VW.sky, "rayleigh", cw_val_float(md->rayleigh));
  /* (SKATE_EXPOSURE: stops more, the look gate's control) */
  cw_node_set(VW.post, "exposure_ev", cw_val_float(md->exposure + (getenv("SKATE_EXPOSURE") ? (float)atof(getenv("SKATE_EXPOSURE")) : 0)));
  cw_node_set(VW.env, "hemi_energy", cw_val_float(md->hemi * (getenv("SKATE_HEMIK") ? (float)atof(getenv("SKATE_HEMIK")) : 1)));
  if (getenv("SKATE_TONE")) cw_node_set(VW.post, "tonemap", cw_val_enum(getenv("SKATE_TONE"))); /* development: the look gate's matrix */
  cw_node_set(VW.env, "sky_color", cw_val_color(md->zenith[0] * 0.6f + 0.3f, md->zenith[1] * 0.6f + 0.3f, md->zenith[2] * 0.6f + 0.35f, 1));
  cw_node_set(VW.fog, "color", cw_val_color(md->fog[0], md->fog[1], md->fog[2], 1));
  cw_node_set(VW.fog, "density", cw_val_float(md->fog_density));
  cw_node_set(VW.fog, "height_falloff", cw_val_float(md == scenery_mood_of(PARK_BARN) ? .012f : md == scenery_mood_of(PARK_MEGA) ? .023f : .06f));
  cw_node_set(VW.fog, "start_distance", cw_val_float(md == scenery_mood_of(PARK_PLAZA) ? 60 : 90));
  sky_dome(VW.root, md);
}

/* decals on the park: wax along the ledges and the coping, our own tags and stickers on its walls, skid marks on its
 * ground. Each is a quad a hair off its surface, kept only where all four corners lie on that surface. */
static bool on_surface(const park *k, v3 p, v3 n, unsigned mask) {
  phit h;
  if (!park_cast(k, vmad(p, n, 0.06f), vmul(n, -0.12f), mask, &h)) return false;
  return vdot(h.fn, n) > 0.97f && fabsf(h.t - 0.5f) < 0.1f;
}
static void decal_quad(mesh_build *b, v3 c, v3 r, v3 u, v3 n, int cell, float alpha_k) {
  float u0 = (float)(cell & 3) / 4 + 0.004f, u1 = (float)((cell & 3) + 1) / 4 - 0.004f, v0 = (float)(cell >> 2) / 4 + 0.004f, v1 = (float)((cell >> 2) + 1) / 4 - 0.004f;
  int q[4] = { mb_vert(b, vsub(vsub(c, r), u), n, u0, v0), mb_vert(b, vsub(vadd(c, r), u), n, u1, v0), mb_vert(b, vadd(vadd(c, r), u), n, u1, v1), mb_vert(b, vadd(vsub(c, r), u), n, u0, v1) };
  for (int i = 0; i < 4; i++) mb_color(b, q[i], alpha_k, alpha_k, alpha_k);
  mb_quad(b, q[0], q[1], q[2], q[3]);
}
static void park_decals(const park *k) {
  mesh_build b = { 0 };
  uint32_t rng = 9001u + (uint32_t)k->theme * 31u;
#define DRND() (rng = rng * 1664525u + 1013904223u, (float)(rng >> 8) / 16777216.0f)
  /* wax: along each ledge and coping edge, on the top beside the lip */
  for (int i = 0; i < k->ne; i++) {
    const pedge *e = &k->e[i];
    if (e->kind == EDGE_RAIL || e->len < 0.8f) continue;
    v3 side = vnorm(vcross(e->t, e->up));
    float in = 0;
    for (int s = -1; s <= 1; s += 2) {
      v3 p = vadd(vmul(vadd(e->a, e->b), 0.5f), vmul(side, 0.12f * (float)s));
      if (on_surface(k, vsub(p, vmul(e->up, 0.01f)), e->up, 1u << SURF_RIDE)) in = (float)s;
    }
    if (in == 0) continue;
    for (float t = 0.2f; t < e->len - 0.4f; t += 1.0f) {
      float len = fminf(1.0f, e->len - 0.2f - t) * 0.5f;
      v3 c = vadd(vadd(e->a, vmul(e->t, t + len)), vmul(side, in * 0.09f));
      c = vadd(c, vmul(e->up, -0.01f + 0.006f));
      decal_quad(&b, c, vmul(e->t, len), vmul(side, 0.09f), e->up, 12 + (int)(DRND() * 2), 1);
    }
  }
  /* tags and stickers on the walls: a random wall triangle by area, a spot in it */
  float area_sum = 0;
  for (int i = 0; i < k->nt; i++) {
    const ptri *t = &k->t[i];
    if (t->surf != SURF_WALL || fabsf(t->n.y) > 0.2f || (t->mat != MAT_PAINT && t->mat != MAT_CONCRETE && t->mat != MAT_WOOD)) continue;
    area_sum += vlen(vcross(vsub(t->b, t->a), vsub(t->c, t->a))) * 0.5f;
  }
  int placed = 0;
  for (int tries = 0; tries < 900 && placed < 46 && area_sum > 0; tries++) {
    float pick = DRND() * area_sum;
    const ptri *t = NULL;
    for (int i = 0; i < k->nt; i++) {
      const ptri *q = &k->t[i];
      if (q->surf != SURF_WALL || fabsf(q->n.y) > 0.2f || (q->mat != MAT_PAINT && q->mat != MAT_CONCRETE && q->mat != MAT_WOOD)) continue;
      pick -= vlen(vcross(vsub(q->b, q->a), vsub(q->c, q->a))) * 0.5f;
      if (pick <= 0) { t = q; break; }
    }
    if (!t) continue;
    float s = DRND(), r = DRND();
    if (s + r > 1) s = 1 - s, r = 1 - r;
    v3 p = vadd(t->a, vadd(vmul(vsub(t->b, t->a), s), vmul(vsub(t->c, t->a), r)));
    v3 n = t->n, rt = vnorm(vcross(V(0, 1, 0), n)), up = vcross(n, rt);
    bool sticker = DRND() < 0.45f;
    int cell = sticker ? 6 + (int)(DRND() * 6) : (int)(DRND() * 6);
    float w = sticker ? 0.12f + 0.1f * DRND() : 0.5f + 0.6f * DRND(), h = sticker ? w * 0.8f : w * 0.7f;
    if (!sticker && p.y < 0.15f + h) p.y = 0.15f + h + 0.05f;
    /* Stickers sit on the paint, including the raised wave bands. */
    bool sea = k->theme == PARK_SUNNY && fabsf(p.x-SEAWALL_X) < .001f && n.x < -.99f;
    v3 c = vmad(p, n, .008f + (sea ? SEAWALL_PAINT : 0));
    v3 R = vmul(rt, w), U = vmul(up, h);
    if (!on_surface(k, vadd(vadd(p, R), U), n, 1u << SURF_WALL) || !on_surface(k, vsub(vadd(p, R), U), n, 1u << SURF_WALL) || !on_surface(k, vadd(vsub(p, R), U), n, 1u << SURF_WALL) ||
        !on_surface(k, vsub(vsub(p, R), U), n, 1u << SURF_WALL))
      continue;
    decal_quad(&b, c, R, U, n, cell, 1);
    placed++;
  }
  /* skids and wax smears on the ground near the obstacles */
  for (int tries = 0; tries < 600 && placed < 110; tries++) {
    float rx = DRND();
    float rz = DRND();
    v3 p = V(k->lo.x + (k->hi.x - k->lo.x) * rx, k->hi.y + 1, k->lo.z + (k->hi.z - k->lo.z) * rz);
    phit h;
    if (!park_ground(k, p, 0, k->hi.y - k->lo.y + 2, &h) || h.fn.y < 0.98f) continue;
    const ptri *t = &k->t[h.tri];
    if (t->mat != MAT_CONCRETE && t->mat != MAT_ASPHALT && t->mat != MAT_TILE && t->mat != MAT_WOOD) continue;
    float a = DRND() * 6.28f, sa, ca;
    cw_sincos(a, &sa, &ca);
    v3 R = V(ca * 0.9f, 0, sa * 0.9f), U = V(-sa * 0.35f, 0, ca * 0.35f), n = V(0, 1, 0);
    p = h.p;
    if (!on_surface(k, vadd(vadd(p, R), U), n, 1u << SURF_RIDE) || !on_surface(k, vsub(vadd(p, R), U), n, 1u << SURF_RIDE) || !on_surface(k, vadd(vsub(p, R), U), n, 1u << SURF_RIDE) ||
        !on_surface(k, vsub(vsub(p, R), U), n, 1u << SURF_RIDE))
      continue;
    decal_quad(&b, vadd(p, V(0, 0.006f, 0)), R, U, n, DRND() < 0.7f ? 14 + (int)(DRND() * 2) : 12, 1);
    placed++;
  }
#undef DRND
  if (!b.nv) { mb_free(&b); return; }
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = true;
  m->transparent = true;
  m->depth_write = false;
  m->roughness = 0.6f;
  m->side = T3_DOUBLE_SIDE; /* (the wax and the skids lie either way up) */
  const tex_set *ts = tex_get(TEX_DECALS);
  t3_material_set_texture(m, T3_MAP, ts->map);
  t3_material_set_texture(m, T3_ROUGHNESS_MAP, ts->rough);
  t3_geometry *g = mb_finish(&b);
  t3_mesh *me = t3_mesh_new(g, m);
  me->base.cast_shadow = false, me->base.receive_shadow = true;
  me->base.render_order = 5;
  cw_node n = cw_node_new("Node3D", "Decals");
  cw_node_add_child(VW.park, n);
  cw_node3d_set_object(n, &me->base);
  t3_release(me), t3_release(g), t3_release(m);
}

static int bake_settings(cw_lightmap_settings *s) {
  *s = cw_lightmap_settings_default();
  s->texel_density = 3.0f;
  s->max_size = 1024;
  s->samples = 48;
  s->bounces = 1;
  s->probe_spacing = 0;
  s->denoise = 2;
  s->direct_samples = 1;
  return 0;
}

/* the park's view: its meshes, decals, scenery and lightmap (view_park_begin), the coplanar pass over them, its tokens
 * and its sun (view_park_end) */
static void view_park_begin(const park *k) {
  if (cw_node_valid(VW.park)) cw_node_free(VW.park);
  if (VW.lm) cw_lightmap_free(VW.lm), VW.lm = NULL;
  VW.park = cw_node_new("Node3D", "Park");
  cw_node_add_child(VW.world, VW.park);
  VW.baked = cw_node_new("Node3D", "Baked");
  cw_node_add_child(VW.park, VW.baked);
  VW.k = k;
  for (int i = 0; i < MAXP; i++) VW.seat[i].bounce[0] = 0;
  const scenery_mood *md = scenery_mood_of(k->theme);
  apply_mood(md);
  for (int m = 0; m < MAT_KINDS; m++) {
    mesh_build b = { 0 };
    int last_palm = -1;
    float inv = 1.0f / MAT_TILE_M[m];
    for (int i = 0; i < k->nt; i++) {
      const ptri *t = &k->t[i];
      if (t->mat != m) continue;
      /* The first leaf of each palm starts at the trunk tip. Expand
       * that proxy only for rendering, preserving the park and its bake. */
      if (m == MAT_LEAF && k->theme == PARK_SUNNY) {
        if (last_palm != t->piece) scenery_palm_crown(&b,t->a);
        last_palm = t->piece;
        continue;
      }
      t3_color c = lin(t->col[0], t->col[1], t->col[2]);
      /* A lighter limestone finish keeps the pavement readable with the softer morning sun. */
      if (k->theme == PARK_PLAZA && m == MAT_TILE) c = lin(.99f,.91f,.79f);
      if (m == MAT_PAINT && t->surf == SURF_WALL)
        c = (t3_color){ .69f + .31f*c.r, .69f + .31f*c.g, .69f + .31f*c.b };
      const v3 *P[3] = { &t->a, &t->b, &t->c }, *N[3] = { &t->na, &t->nb, &t->nc };
      int indices[3];
      for (int j = 0; j < 3; j++) {
        /* walls and sides keep the face's own normal: only ride surfaces are smooth (their curves) */
        v3 n = t->surf == SURF_RIDE ? *N[j] : t->n;
        if (t->surf == SURF_NONE) n = *N[j];
        float u = t->uvs[j * 2] * inv, v = t->uvs[j * 2 + 1] * inv;
        if (m == MAT_PAINT) {
          if (t->surf == SURF_WALL) {
            u = t->uvs[2*j];
            v = .15f + .83f * t->uvs[2*j+1];
          } else {
            /* Reserve the bottom eighth for neutral floor paint. */
            u += .43f * v;
            v = .0625f + .0004f * P[j]->z;
          }
        }
        indices[j] = mb_vert(&b, *P[j], n, u, v);
        /* Board contact polishes the crown of each tube. Keep the
         * paint on its flanks and leave the vertical supports alone. */
        if (m==MAT_METAL && t->surf==SURF_NONE && n.y>.9f)
          mb_color(&b, indices[j],.69f,.72f,.76f);
        else mb_color(&b, indices[j], c.r, c.g, c.b);
      }
      mb_tri(&b, indices[0], indices[1], indices[2]);
    }
    if (!b.nv) { mb_free(&b); continue; }
    t3_geometry *g = mb_finish(&b);
    t3_mesh *me = t3_mesh_new(g, VW.mat[m]);
    me->base.cast_shadow = m != MAT_GLASS;
    me->base.receive_shadow = m != MAT_LEAF;
    /* the park's own surfaces are baked (sky light, its occlusion, the sun's bounce): one lightmap each */
    char nm[16];
    snprintf(nm, sizeof nm, "S%d", m);
    cw_node n = cw_node_new("MeshInstance3D", nm);
    cw_node_add_child(VW.baked, n);
    bool baked = m != MAT_LEAF && m != MAT_GLASS;
    cw_node_set(n, "gi_mode", cw_val_enum(baked ? "STATIC" : "DYNAMIC"));
    cw_node_set(n, "cast_shadow", cw_val_bool(m != MAT_GLASS));
    cw_node_set(n, "receive_shadow", cw_val_bool(me->base.receive_shadow));
    cw_mesh3d_set_procedural(n, me);
    t3_release(me), t3_release(g);
  }
  if (!getenv("SKATE_NO_DECALS")) park_decals(k); /* (development switches: what each part costs) */
  if (!getenv("SKATE_NO_SCENERY")) scenery_build(VW.park, k, k->theme);
  if (!getenv("SKATE_BAKE")) {
    char path[48];
    snprintf(path, sizeof path, "lightmaps/park%d.cwlm", k->theme);
    VW.lm = cw_vfs_exists(path) ? cw_lightmap_load(path) : NULL;
    if (VW.lm) cw_lightmap_apply_shaded(cw_scene_app_tree(), VW.baked, VW.lm, md->lm_gain * (getenv("SKATE_LMK") ? (float)atof(getenv("SKATE_LMK")) : 1), CW_LIGHTMAP_LIT);
    else cw_error("skate: park %d has no bake (%s): it draws unbaked", k->theme, path);
  }
  /* faces laid flush on others (a sign on a facade, a sidewalk on the street, the town's boxes sharing faces) layered
   * apart: no surface fights another for the depth test (games/common/coplanar.h). The camera stays in the park and sees
   * the town out to the horizon through a near plane 10 cm out, so what counts as one plane grows with the distance from
   * the park (1 mm in it, 2.4 cm a hundred metres out, what the depth buffer cannot tell apart there), and the layers are
   * 5 mm apart in the park and twice that tolerance further out. After the bake is applied: it is of the park as built,
   * and the few millimetres change nothing it holds. */
  cop_set_view(0.1f, (t3_vec3){ (k->lo.x + k->hi.x) * 0.5f, 0, (k->lo.z + k->hi.z) * 0.5f }, 0);
}
#define PARK_COP_EPS 0.005f
static void view_park_end(const park *k, int moved, int left) {
  if (k->theme == PARK_ROOFS && !getenv("SKATE_NO_SCENERY")) scenery_train_build(VW.park);
  if (k->theme == PARK_SUNNY && !getenv("SKATE_NO_SCENERY")) scenery_pier_build(VW.park);
  const scenery_mood *md = scenery_mood_of(k->theme);
  cw_info("skate: park %d: %d vertices moved off shared planes in %.0f ms, %d pairs left", k->theme, moved, cop_last_ms, left);
  /* the tokens */
  t3_material *tm = t3_mesh_standard_material_new(0xffffff);
  tm->vertex_colors = true;
  tm->emissive = lin(1.0f, 0.62f, 0.1f);
  tm->emissive_intensity = 0.15f * fminf(1.0f, cw_pow(2.0f, -md->exposure));
  tm->metalness = 0.32f, tm->roughness = 0.33f;
  t3_geometry *tg = token_geo();
  VW.ntoken = k->ntoken;
  for (int i = 0; i < k->ntoken; i++) {
    VW.token[i] = cw_node_new("Node3D", "Token");
    cw_node_add_child(VW.park, VW.token[i]);
    t3_mesh *me = t3_mesh_new(tg, tm);
    me->base.cast_shadow = true;
    cw_node3d_set_object(VW.token[i], &me->base);
    t3_release(me);
    cw_node3d_set_position(VW.token[i], k->token[i]);
  }
  t3_release(tg), t3_release(tm);
  /* the sun's shadow map over the whole park */
  VW.park_c = vmul(vadd(k->lo, k->hi), 0.5f);
  VW.park_c.y = 0;
  float ex = fmaxf(k->hi.x - k->lo.x, k->hi.z - k->lo.z) * 0.5f;
  VW.park_r = ex;
  cw_node3d_set_position(VW.sun, VW.park_c);
  cw_node_set(VW.sun, "shadow_extent", cw_val_float(fminf(ex, 70)));
  memset(VW.token_seen, 0, sizeof VW.token_seen);
  for (int i = 0; i < MAXP; i++) VW.seat[i].cam_init = false;
}
void view_park(const park *k) {
  view_park_begin(k);
  int left = 0, moved = cop_separate(cw_node3d_object(VW.park), PARK_COP_EPS, &left);
  view_park_end(k, moved, left);
}
/* the same a stage a call (true: built): the coplanar pass (seconds in the bigger parks) on a background worker while
 * the loading screen draws; the calls between only ask whether it is done (nothing else touches the tree meanwhile) */
static cop_task *park_cop;
bool view_park_step(const park *k) {
  if (!park_cop) {
    view_park_begin(k);
    park_cop = cop_separate_start(cw_node3d_object(VW.park), PARK_COP_EPS, true);
    return false;
  }
  if (!cop_separate_done(park_cop)) return false;
  int left = 0, moved = cop_separate_finish(park_cop, &left);
  park_cop = NULL;
  view_park_end(k, moved, left);
  return true;
}

/* the park's bake (native development, SKATE_BAKE=<dir>): the sky's light on the park's own surfaces, its occlusion and
 * the sun's bounce, into <dir>/park<n>.cwlm (the cart packs lightmaps/). The sun's direct light stays real time. */
bool view_bake(const char *dir, int park_index) {
  cw_tree *t = cw_scene_app_tree();
  /* the sun, in the bake for its bounce only (the lightmaps hold the indirect light) */
  cw_node sun = cw_node_new("DirectionalLight3D", "BakeSun");
  cw_node_add_child(VW.baked, sun);
  cw_node3d_set_quaternion(sun, cw_node3d_quaternion(VW.sun));
  cw_value e;
  float energy = cw_node_get_prop(VW.sun, "energy", &e) ? e.f : 3.0f;
  cw_node_set(sun, "energy", cw_val_float(energy));
  cw_value c;
  if (cw_node_get_prop(VW.sun, "color", &c)) cw_node_set(sun, "color", c);
  cw_node_set(sun, "bake", cw_val_bool(true));
  cw_node_set(sun, "realtime", cw_val_bool(false));
  cw_tree_pre_render(t, 0);
  cw_lightmap_settings s;
  bake_settings(&s);
  double t0 = cw_time();
  cw_lightmap_data *lm = cw_lightmap_bake(t, VW.baked, &s);
  cw_node_free(sun);
  if (!lm) return false;
  char path[512];
  snprintf(path, sizeof path, "%s/park%d.cwlm", dir, park_index);
  bool ok = cw_lightmap_save(lm, path);
  snprintf(path, sizeof path, "%s/park%d.hash", dir, park_index);
  FILE *hf = fopen(path, "wb");
  if (hf) fprintf(hf, "%08x\n", park_geom_hash(VW.k)), fclose(hf);
  else ok = false;
  snprintf(path, sizeof path, "%s/park%d.cwlm", dir, park_index);
  cw_lightmap_info info;
  cw_lightmap_get_info(lm, &info);
  fprintf(stderr, "skate: baked park %d: %d meshes, %d texels, %.1f s -> %s\n", park_index, info.meshes, info.texels, cw_time() - t0, path);
  cw_lightmap_free(lm);
  return ok;
}

/* ── rigs ─────────────────────────────────────────────────────────────── */

/* The hair swings: a ponytail, a fall of hair down the back, the headband's tails and the ends of a cap's tufts are
 * skinned to HairA and HairB (tools/chars/make-skaters.mjs), which pose.c never turns. The engine's SpringBone3D runs
 * them as one chain from the head that lags behind the body, sways and settles back to its hang; the head and the
 * upper back are kept out of it. The game's own pose leaves the two bones alone (unbound from its flush), so the
 * spring adds to the animated hang each tick instead of being written over at render. teleport_distance is raised
 * above the default 0.25 m a tick: a mega ramp run passes 15 m/s, and a back-to-start jump (many metres) still counts
 * as a teleport. SKATE_NO_SPRING (native) leaves the hair rigid, as before. */
static void hair_spring(seat *s) {
  if (getenv("SKATE_NO_SPRING")) return;
  cw_pose *p = &s->rig.pose;
  int a = cw_pose_find(p, "HairA"), b = cw_pose_find(p, "HairB");
  if (a < 0 || b < 0 || !p->bone) return;
  p->bone[a] = NULL, p->bone[b] = NULL;
  cw_node sb = cw_node_new("SpringBone3D", "HairSpring");
  cw_node_add_child(s->rider, sb);
  cw_node_set(sb, "teleport_distance", cw_val_float(0.6f));
  cw_node ch = cw_node_new("SpringBoneChain3D", "Hair");
  cw_node_add_child(sb, ch);
  cw_node_set(ch, "root_bone", cw_val_string("HairA"));
  cw_node_set(ch, "end_bone", cw_val_string("HairB"));
  cw_node_set(ch, "stiffness", cw_val_float(250));
  cw_node_set(ch, "damping", cw_val_float(25));
  cw_node_set(ch, "max_angle", cw_val_float(0.5f));
  cw_node_set(ch, "radius", cw_val_float(0.02f));
  s->hair = ch;
  cw_node head = cw_node_new("SpringBoneCollision3D", "Skull");
  cw_node_add_child(sb, head);
  cw_node_set(head, "bone", cw_val_string("Head"));
  cw_node_set(head, "shape", cw_val_enum("SPHERE"));
  cw_node_set(head, "radius", cw_val_float(0.09f));
  cw_node_set(head, "offset", cw_val_vec3(0, 0.09f, 0));
  cw_node back = cw_node_new("SpringBoneCollision3D", "Back");
  cw_node_add_child(sb, back);
  cw_node_set(back, "bone", cw_val_string("Chest"));
  cw_node_set(back, "shape", cw_val_enum("CAPSULE"));
  cw_node_set(back, "radius", cw_val_float(0.1f));
  cw_node_set(back, "offset", cw_val_vec3(0, 0, 0));
  cw_node_set(back, "tail", cw_val_vec3(0, 0.22f, 0));
}

static void release_rider_materials(seat *s) {
  for (int j = 0; j < 2; j++) if (s->skin_mat[j]) {
    cw_skin_shading_remove(s->skin_mat[j]);
    t3_release(s->skin_mat[j]);
    s->skin_mat[j] = NULL;
  }
}

void view_shutdown(void *user) {
  (void)user;
  for (int i = 0; i < MAXP; i++) release_rider_materials(&VW.seat[i]);
}

void view_rigs(const int skin[MAXP], int players) {
  for (int i = 0; i < MAXP; i++) {
    seat *s = &VW.seat[i];
    bool want = i < players;
    if (cw_node_valid(s->root) && (!want || s->skin != skin[i])) {
      release_rider_materials(s);
      cw_node_free(s->root);
      if (cw_node_valid(s->rider)) cw_node_free(s->rider);
      if (cw_node_valid(s->sparks)) cw_node_free(s->sparks);
      cw_pose_free(&s->rig.pose);
      memset(s, 0, sizeof *s);
    }
    if (!want || cw_node_valid(s->root)) continue;
    s->skin = skin[i];
    char nm[16];
    snprintf(nm, sizeof nm, "Skater%d", i + 1);
    s->root = cw_node_new("Node3D", nm);
    cw_node_add_child(VW.world, s->root);
    s->board = cw_node_new("Node3D", "Board");
    cw_node_add_child(s->root, s->board);
    t3_object *bo = board_model(s->skin, PLAYER_COL[i], s->wheel, s->hanger);
    cw_node3d_set_object(s->board, bo);
    t3_release(bo);
    if (!getenv("SKATE_BOARD_IDS")) s->shade = board_shade(s->root);
    s->sparks = cw_node_new("GPUParticles3D", "Sparks");
    cw_node_add_child(VW.world, s->sparks);
    cw_node_set(s->sparks, "emitting", cw_val_bool(false));
    cw_node_set(s->sparks, "amount", cw_val_int(32));
    cw_node_set(s->sparks, "lifetime", cw_val_float(.23f));
    cw_node_set(s->sparks, "lifetime_random", cw_val_float(0.5f));
    cw_node_set(s->sparks, "spread", cw_val_float(35));
    cw_node_set(s->sparks, "speed_min", cw_val_float(1.5f));
    cw_node_set(s->sparks, "speed_max", cw_val_float(4.0f));
    cw_node_set(s->sparks, "draw_mode", cw_val_enum("STRETCHED"));
    cw_node_set(s->sparks, "stretch", cw_val_float(.022f));
    cw_node_set(s->sparks, "size", cw_val_float(.009f));
    cw_node_set(s->sparks, "color", cw_val_color(1, .45f, .095f, 1));
    cw_node_set(s->sparks, "energy", cw_val_float(6));
    cw_node_set(s->sparks, "blend", cw_val_enum("ADD"));
    if (!cw_node_valid(VW.dust[i])) {
      VW.dust[i] = cw_node_new("GPUParticles3D", "Dust");
      cw_node_add_child(VW.world, VW.dust[i]);
      cw_node *d = &VW.dust[i];
      cw_node_set(*d, "emitting", cw_val_bool(false));
      cw_node_set(*d, "one_shot", cw_val_bool(true));
      cw_node_set(*d, "explosiveness", cw_val_float(0.95f));
      cw_node_set(*d, "amount", cw_val_int(24));
      cw_node_set(*d, "lifetime", cw_val_float(0.7f));
      cw_node_set(*d, "lifetime_random", cw_val_float(0.4f));
      cw_node_set(*d, "emission_shape", cw_val_enum("SPHERE"));
      cw_node_set(*d, "emission_radius", cw_val_float(0.25f));
      cw_node_set(*d, "direction", cw_val_vec3(0, 0.4f, 0));
      cw_node_set(*d, "spread", cw_val_float(85));
      cw_node_set(*d, "speed_min", cw_val_float(0.6f));
      cw_node_set(*d, "speed_max", cw_val_float(1.8f));
      cw_node_set(*d, "gravity", cw_val_vec3(0, -0.6f, 0));
      cw_node_set(*d, "damping", cw_val_float(2.5f));
      cw_node_set(*d, "size", cw_val_float(0.085f));
      cw_node_set(*d, "size_random", cw_val_float(0.5f));
      cw_node_set(*d, "color", cw_val_color(0.52f, 0.48f, 0.43f, 0.16f));
      cw_node_set(*d, "blend", cw_val_enum("ALPHA"));
    }
    s->rider = cw_node_new("Node3D", "Rider");
    cw_node_add_child(VW.world, s->rider);
    t3_object *inst = cw_gltf_instantiate(VW.skin_res[s->skin % NSKINS]);
    if (inst) {
      rider_materials(s,inst);
      cw_node3d_set_object(s->rider, inst);
      s->model = inst;
      if (getenv("SKATE_BOARD_IDS")) hide_all(inst); /* (the board alone: board_ids) */
      t3_release(inst);
      if (rig_bind(&s->rig, cw_node3d_object(s->rider))) {
        s->rig.style = s->skin % NSKINS;
        hair_spring(s);
      }
    }
  }
  VW.players = players;
  /* the sun's map: 4096 texels for one or two views, 2048 when the screen is split three or four ways (each view is a
     quarter of the screen: the finer map is not seen, its cost is) */
  int ss = players > 2 ? 2048 : g_view_shadow_size;
  cw_node_set(VW.sun, "shadow_size", cw_val_int(ss));
}

/* ── the frame ────────────────────────────────────────────────────────── */

static t3_quat quat_basis(v3 x, v3 y, v3 z) {
  /* rotation whose columns are x, y, z */
  float m00 = x.x, m11 = y.y, m22 = z.z, tr = m00 + m11 + m22;
  t3_quat q;
  if (tr > 0) {
    float s = sqrtf(tr + 1) * 2;
    q = (t3_quat){ (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s };
  } else if (m00 > m11 && m00 > m22) {
    float s = sqrtf(1 + m00 - m11 - m22) * 2;
    q = (t3_quat){ 0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s };
  } else if (m11 > m22) {
    float s = sqrtf(1 + m11 - m00 - m22) * 2;
    q = (t3_quat){ (y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s };
  } else {
    float s = sqrtf(1 + m22 - m00 - m11) * 2;
    q = (t3_quat){ (z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s };
  }
  float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return (t3_quat){ q.x / l, q.y / l, q.z / l, q.w / l };
}
static t3_quat qmul(t3_quat a, t3_quat b) {
  return (t3_quat){ a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                    a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
static t3_quat qaxis(v3 ax, float a) {
  float s, c;
  cw_sincos(a * 0.5f, &s, &c);
  return (t3_quat){ ax.x * s, ax.y * s, ax.z * s, c };
}

/* the skater between ticks */
static float sstep_v(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
/* Ease the visible deck and both shoes back onto the running line.
 * Sample both ends of the fixed tick so pauses and fractional renders
 * cannot restart a slide. A quick second pop carries the remaining turn. */
static v3 ride_heading(const skater *k) {
  if (!k->land_yaw || k->land_t >= 13 || k->st == SK_BAIL) return k->f;
  float duration = 3+8*fabsf(k->land_yaw);
  float yaw = k->land_yaw*(1-sstep_v(0,duration,k->land_t));
  return vrot(k->f,k->u,yaw);
}

static void interp(const skater *a, const skater *b, float al, v3 *p, v3 *f, v3 *u) {
  bool jump = (b->ev & EV_RETRY) || vlen(vsub(a->p, b->p)) > 3.0f; /* a reset or a respawn: no slide across the park */
  if (jump) al = 1;
  *p = vlerp(a->p, b->p, al);
  *f = vnorm(vlerp(ride_heading(a), ride_heading(b), al));
  *u = vnorm(vlerp(a->u, b->u, al));
  if (vlen(*f) < 0.5f) *f = b->f;
  if (vlen(*u) < 0.5f) *u = b->u;
  *f = vnorm(vperp(*f, *u));
}

static void place_board(seat *s, const skater *k, v3 p, v3 f, v3 u, float t) {
  v3 side = vcross(f, u);
  t3_quat q = quat_basis(f, u, side);
  /* tricks on the board itself (a flip, the ollie's pop, a tuck, a carve's tilt, a manual, a grind's tip): pose.c
     works them out with the rider's body, so the feet and the deck agree (a bail's board lies on the ground) */
  t3_quat lq = { 0, 0, 0, 1 };
  v3 lp = V(0, 0, 0);
  if (k->st != SK_BAIL && s->rig.bound) lq = s->rig.board_q, lp = s->rig.board_p;
  (void)t;
  cw_node3d_set_position(s->root, p);
  cw_node3d_set_quaternion(s->root, q);
  cw_node3d_set_position(s->board, lp);
  cw_node3d_set_quaternion(s->board, lq);
}

/* Each hanger counters the deck roll and steers about the surface
 * normal. Opposite yaw at the tail and nose puts both axles on the
 * same turning circle. Manuals, grinds and tricks keep the deck frame. */
static void wheel_motion(seat *s, const skater *k, float spin) {
  t3_quat roll = s->rig.board_q;
  bool carve = k->st == SK_ROLL && s->rig.bound && roll.x != 0;
  t3_quat wheel = qaxis(V(0,0,1),-spin);
  for (int a=0; a<2; a++) {
    if (!s->hanger[a]) { /* The original board used by the shape control. */
      for (int i=a; i<4; i+=2) {
        s->wheel[i]->quaternion = wheel;
        s->wheel[i]->matrix_world_needs_update = true;
      }
      continue;
    }
    t3_quat truck = {0,0,0,1};
    if (carve) {
      t3_quat undo = {-roll.x,0,0,roll.w};
      float yaw = (a ? -1 : 1)*1.55f*roll.x;
      truck = qmul(undo,qaxis(V(0,1,0),yaw));
    }
    s->hanger[a]->quaternion = truck;
    s->wheel[a]->quaternion = qmul(truck,wheel);
    s->hanger[a]->matrix_world_needs_update = s->wheel[a]->matrix_world_needs_update = true;
  }
}

#ifdef SKATE_AUTOPILOT
/* Measure both wheel centres on each axle in the local pavement frame.
 * The older rigid board has four independent wheel meshes. */
static void trace_carve(const seat *s, int tick) {
  t3_quat deck = cw_node3d_quaternion(s->board);
  v3 pos = cw_node3d_position(s->board);
  bool paired = s->hanger[0] != NULL;
  float gap = 0, steer[2];
  for (int a=0; a<2; a++) {
    t3_quat q = qmul(deck,s->wheel[a]->quaternion);
    v3 axis = t3_vec3_apply_quat(V(0,0,1),q);
    steer[a] = axis.x;
    for (int j=0; j<2; j++) {
      v3 hub = s->wheel[paired ? a : a+2*j]->position;
      v3 centre = vadd(pos,t3_vec3_apply_quat(hub,deck));
      if (paired) centre = vmad(centre,axis,j ? WHEEL_OFFSET : -WHEEL_OFFSET);
      gap = fmaxf(gap,fabsf(centre.y-(paired ? BOARD_WHEEL_R : .028f)));
    }
  }
  fprintf(stderr,"carve-pose %d %.6f %.6f %.6f %.6f %.6f\n",tick,deck.x,steer[0],steer[1],gap,s->rig.foot_err);
}
#endif

/* the chase camera */
static void camera(int i, const skater *k, v3 p, float dt) {
  seat *s = &VW.seat[i];
  v3 travel = V(k->v.x, 0, k->v.z);
  float sp = vlen(travel);
  v3 want_h = sp > 1.0f ? vmul(travel, 1.0f / sp) : (vlen(V(k->f.x, 0, k->f.z)) > 0.3f ? vnorm(V(k->f.x, 0, k->f.z)) : s->cam_h);
  if (k->fakie && sp <= 1.0f) want_h = vmul(want_h, -1);
  /* a jump (a start point, back on the board after a bail): a cut, not a slide across the park */
  if (s->cam_init && ((k->ev & EV_RETRY) || vlen(vsub(p, s->last_p)) > 3.0f)) s->cam_init = false, s->cam_fwd_ok = false;
  s->last_p = p;
  if (!s->cam_init) s->cam_h = want_h;
  bool hold = (k->st == SK_AIR && k->vert) || (k->st == SK_ROLL && k->u.y < 0.5f) || k->st == SK_BAIL;
  if (!hold && vlen(want_h) > 0.5f) {
    /* swing round toward the run about the rider, a share of the angle a frame and never faster than 2.2 radians a
       second: a run that turned right about (down out of vert air, back from a wall) is swung round to, a side
       picked, not lerped through the rider (a lerp between opposite headings never turns) */
    float rate = 1 - cw_exp(-dt * (s->blocked ? 7.0f : k->st == SK_GRIND ? 5.0f : 3.2f));
    float ang = cw_atan2(vcross(s->cam_h, want_h).y, vdot(s->cam_h, want_h));
    if (fabsf(ang) > 3.1f) ang = (s->swing_side < 0 ? -1.0f : 1.0f) * fabsf(ang); /* (a heading straight back: the side it last swung to) */
    else if (fabsf(ang) > 0.05f) s->swing_side = ang < 0 ? -1.0f : 1.0f;
    float step = clampf(ang * rate, -2.2f * dt, 2.2f * dt);
    if (getenv("SKATE_CAM_LERP")) /* the camera check's control: the old lerp toward the run (stuck when the run turns about) */
      s->cam_h = vnorm(vlerp(s->cam_h, want_h, rate)), step = 0;
    s->cam_h = vnorm(vrot(s->cam_h, V(0, 1, 0), step));
  }
  /* low and close at a roll, further back and wider with speed (the ground rushes past under it) */
  float fast = clampf((sp - 3.0f) / 9.0f, 0, 1);
  v3 at = vadd(p, V(0, 1.05f, 0));
  float back = (3.45f + 1.72f * fast) * g_cam_k, up = (0.89f + 0.38f * fast) * g_cam_k;
  float want_fov = 58 + 13 * fast;
  /* vert air: the camera stays down at the coping's height and looks up at the rider, so the height shows */
  if (k->st == SK_AIR && s->last_st != SK_AIR) s->air_y0 = p.y;
  s->last_st = k->st;
  bool vert_air = k->st == SK_AIR && k->vert;
  /* On a steep transition the rider leans out toward the lens. Give
   * the board room above the HUD, then ease back to the rolling view. */
  float wall = vert_air ? 1 : k->st == SK_ROLL ? clampf((.85f-k->u.y)*2,0,1) : 0;
  if (!s->cam_init) s->wall_k = wall;
  float follow = wall > s->wall_k ? 8 : 4;
  s->wall_k += (wall-s->wall_k)*(1-cw_exp(-dt*follow));
  back += 1.6f*g_cam_k*s->wall_k;
  /* a bail: watch the body tumble from further back (it can fly back past where the board stopped) */
  v3 hips;
  if (k->st == SK_BAIL && rag_hips(i, &hips)) at = vadd(hips, V(0, 0.5f, 0)), back = fmaxf(back, 6.0f * g_cam_k), up = 2.4f * g_cam_k;
  v3 want = vadd(vadd(vsub(at, vmul(s->cam_h, back)), V(0, up, 0)), vmul(vcross(s->cam_h, V(0, 1, 0)), g_cam_side));
  if (vert_air) {
    float rise = p.y - s->air_y0;
    want.y = fminf(want.y, s->air_y0 + 1.05f + up + 0.4f * fmaxf(rise, 0));
    want_fov += 6;
  }
  if (!s->cam_init) s->fov = want_fov;
  s->fov += (want_fov - s->fov) * (1 - cw_exp(-dt * 2.5f));
  cw_node_set(VW.cam[i], "fov", cw_val_float(s->fov));
  /* keep a wall from coming between: pull in along the line to the rider */
  phit h;
  v3 d = vsub(want, at);
  s->blocked = false;
  if (VW.k && park_cast(VW.k, at, d, (1u << SURF_RIDE) | (1u << SURF_WALL), &h) && h.t < 0.6f) {
    /* a ramp behind the rider (it rolled down out of vert air, or back from a wall): over it, not into the rider's back */
    /* (or a wall right behind a start point): above it, else round to one side or the other */
    static const float TRY[5][2] = { { 0.8f, 0.6f }, { -0.8f, 0.6f }, { 1.5f, 0.8f }, { -1.5f, 0.8f }, { 0, 2.2f } };
    for (int c = 0; c < 5; c++) {
      float sa, ca;
      cw_sincos(TRY[c][0], &sa, &ca);
      v3 hh = V(s->cam_h.x * ca - s->cam_h.z * sa, 0, s->cam_h.x * sa + s->cam_h.z * ca);
      v3 cand = vadd(vsub(at, vmul(hh, back * 0.8f)), V(0, up + TRY[c][1], 0));
      phit h2;
      if (!park_cast(VW.k, at, vsub(cand, at), (1u << SURF_RIDE) | (1u << SURF_WALL), &h2)) { want = cand, d = vsub(want, at); break; }
    }
    s->blocked = true;
  }
  if (VW.k && park_cast(VW.k, at, d, (1u << SURF_RIDE) | (1u << SURF_WALL), &h)) want = vmad(at, d, fmaxf(0.15f, h.t - 0.08f)), d = vsub(want, at);
  /* and a wall seen from behind (the outside of a building the rider skates the roof of): cast back from the camera */
  if (VW.k && park_cast(VW.k, want, vmul(d, -1), (1u << SURF_RIDE) | (1u << SURF_WALL), &h)) want = vmad(at, d, fmaxf(0.15f, 1 - h.t - 0.08f));
  if (!s->cam_init) s->cam_p = want, s->cam_at = at, s->cam_init = true;
  /* it catches up faster when it has fallen far behind */
  float lag = vlen(vsub(s->cam_p, want));
  float kp = 1 - cw_exp(-dt * (lag > 3.0f ? 14.0f : 7.0f)), ka = 1 - cw_exp(-dt * 9.0f);
  s->cam_p = vlerp(s->cam_p, want, kp);
  /* and never closer than 2.4 m across the ground (a rider rolling back toward it): it backs off along the run */
  {
    v3 off = vsub(s->cam_p, at);
    float hd = sqrtf(off.x * off.x + off.z * off.z);
    if (hd < 2.4f * g_cam_k && k->st != SK_BAIL) {
      v3 dirh = hd > 0.05f ? V(off.x / hd, 0, off.z / hd) : vmul(s->cam_h, -1);
      v3 np = V(at.x + dirh.x * 2.4f * g_cam_k, s->cam_p.y, at.z + dirh.z * 2.4f * g_cam_k);
      phit hb;
      if (!VW.k || !park_cast(VW.k, at, vsub(np, at), (1u << SURF_RIDE) | (1u << SURF_WALL), &hb)) s->cam_p = np;
    }
  }
  s->cam_at = vlerp(s->cam_at, at, ka);
  /* the camera's own floor: never under the ground it looks across */
  if (VW.k && park_ground(VW.k, s->cam_p, 0.3f, 40, &h) && s->cam_p.y < h.p.y + 0.4f) s->cam_p.y = h.p.y + 0.4f;
  if (getenv("SKATE_CAMLOG") && atoi(getenv("SKATE_CAMLOG")) == i) /* development: where the camera went */
    fprintf(stderr, "bench cam %d st %d vert %d p %.1f %.1f %.1f cam %.1f %.1f %.1f want %.1f %.1f %.1f h %.2f %.2f blocked %d\n", i, k->st, k->vert, p.x, p.y, p.z, s->cam_p.x, s->cam_p.y, s->cam_p.z, want.x, want.y, want.z,
            s->cam_h.x, s->cam_h.z, s->blocked);
  cw_node3d_set_position(VW.cam[i], s->cam_p);
  /* along the run, the horizon in view; down at the rider when the camera has had to go over or round something */
  s->look_k += ((s->blocked ? 1.0f : 0.0f) - s->look_k) * (1 - cw_exp(-dt * 4.0f));
  v3 look = vlerp(vadd(vadd(s->cam_at, vmul(s->cam_h, 4.0f)), V(0, 0.25f, 0)), vadd(s->cam_at, vmul(s->cam_h, 1.0f)), s->look_k);
  look = vlerp(look, vadd(p,V(0,.30f,0)), s->wall_k);
  cw_node3d_look_at(VW.cam[i], look, V(0, 1, 0));
  if (getenv("SKATE_VIEWCAM")) { /* development: the rider seen from a set angle (az degrees from behind the run, 90 its right; el; dist; fov; the height it looks at) */
    float az = 90, el = 8, dist = 3.2f, fov = 40, aim = 0.85f;
    sscanf(getenv("SKATE_VIEWCAM"), "%f,%f,%f,%f,%f", &az, &el, &dist, &fov, &aim);
    v3 c = vadd(p, V(0, aim, 0)), back = vmul(s->cam_h, -1), right = vcross(s->cam_h, V(0, 1, 0));
    float sa, ca, se, ce;
    cw_sincos(az * 0.0174533f, &sa, &ca), cw_sincos(el * 0.0174533f, &se, &ce);
    v3 dir = vadd(vadd(vmul(back, ca * ce), vmul(right, sa * ce)), V(0, se, 0));
    cw_node3d_set_position(VW.cam[i], vmad(c, dir, dist));
    cw_node3d_look_at(VW.cam[i], c, V(0, 1, 0));
    cw_node_set(VW.cam[i], "fov", cw_val_float(fov));
  }
  /* measurements: how fast the view turns (a jerk is a cut the eye cannot follow), how far it sits from the rider */
  v3 fwd = vnorm(vsub(look, s->cam_p));
  if (s->cam_fwd_ok && dt > 0) { float a = cw_acos(clampf(vdot(fwd, s->cam_fwd), -1, 1)) * 57.29578f; if (a > g_view_metrics.cam_turn_max) g_view_metrics.cam_turn_max = a; }
  s->cam_fwd = fwd, s->cam_fwd_ok = true;
  if (i == 0) g_view_metrics.cam_dist = vlen(vsub(s->cam_p, p));
}

/* how far vert air turns the board out of the wall's plane, about the coping's line (radians toward level); *face is
   the ramp face's own turn where it took off (0 for a vertical wall, more for a lip short of vertical). 0 when not in
   vert air. The board turns from the face toward level with the air's rise: none at the coping, most at the top, and
   the higher the air the further (a 2.5 m air or more: a little over half way, so a big air still reads steep). */
static float vert_turn(const skater *k, float *face) {
  *face = 0;
  if (k->st != SK_AIR || !k->vert || !VW.k) return 0;
  phit h;
  v3 o = vadd(vmad(k->takeoff, k->vert_n, 0.3f), V(0, -0.15f, 0));
  if (park_cast(VW.k, o, vmul(k->vert_n, -0.6f), 1u << SURF_RIDE, &h) && h.n.y > 0) *face = cw_asin(clampf(h.n.y, 0, 1));
  float rise = k->p.y - k->takeoff_y, top = k->v.y > 0 ? rise + k->v.y * k->v.y / (2 * GRAV) : k->peak_y - k->takeoff_y;
  float frac = clampf(rise / fmaxf(top, 0.05f), 0, 1), reach = 0.55f * clampf(top / 2.5f, 0, 1);
  return *face + (PI_F * 0.5f - *face) * reach * frac * frac * (3 - 2 * frac);
}

/* Sample the baked ground once per rider. Smooth over narrow seams and
 * use an exposure-relative floor when airborne beyond the baked surface. */
static void rider_bounce(seat *s, v3 p, float dt) {
  if (!VW.k || !s->skin_mat[0]) return;
  const scenery_mood *md = scenery_mood_of(VW.k->theme);
  t3_color e = {0};
  cw_lightmap_irradiance_below(VW.lm,vadd(p,V(0,.45f,0)),&e);
  float scale = cw_pow(2,-md->exposure);
  float a = s->bounce[0] ? 1-cw_exp(-10*dt) : 1;
  float *b = s->bounce;
  float rgb[3] = {e.r,e.g,e.b};
  for (int j=0;j<3;j++) {
    float light = scale*.13f+fminf(scale*.36f,rgb[j]*md->lm_gain*.22f);
    b[j] += a*(light-b[j]);
  }
  for (int j=0;j<2;j++) {
    t3_material *m = s->skin_mat[j];
    if (m) m->emissive = (t3_color){m->color.r*b[0],m->color.g*b[1],m->color.b*b[2]};
  }
}

void view_frame(const sim *S, const skater prev[MAXP], float alpha, int players, float dt) {
  static float t;
  t += dt;
  for (int i = 0; i < MAXP; i++) {
    seat *s = &VW.seat[i];
    if (!cw_node_valid(s->root)) continue;
    const skater *k = &S->s[i];
    v3 p, f, u;
    interp(&prev[i], k, alpha, &p, &f, &u);
    rider_bounce(s,p,dt);
    v3 bp = p, bf = f, bu = u; /* the board's own placement (a bail throws it off the rider) */
    float run_tick = 0, wheel_delta = 0;
    if (k->st == SK_BAIL && k->runout && VW.k) {
      phit gh;
      if (park_ground(VW.k, p, .5f, 3, &gh)) p = gh.p, u = gh.n;
      f = vperp(f,u);
      if (vlen(f) < .2f) f = vperp(V(1,0,0),u);
      f = vnorm(f);
      /* Lose at most 50 cm over 35 ticks. Even the peak closing
       * speed (1.29 m/s) stays below the jog in skater.c. */
      run_tick = k->bail_t+alpha;
      float distance = fminf(.50f,.14f*vlen(k->bail_v));
      float lead = distance*sstep_v(0,10,run_tick)*(1-sstep_v(10,45,run_tick));
      float span = run_tick < 10 ? 10 : -35;
      float phase = clampf((run_tick < 10 ? run_tick : run_tick-45)/span,0,1);
      wheel_delta = distance*6*phase*(1-phase)*TPS/span;
      bp = vadd(p,vmul(f,lead)), bf = f, bu = u;
#ifdef SKATE_AUTOPILOT
      if (getenv("SKATE_RUNLOG")) fprintf(stderr,"run-board %.4f %.6f\n",run_tick,vdot(bp,f));
#endif
    } else if (k->st == SK_BAIL && VW.k) {
      /* a bail: the board gets away from the rider, lying on the ground and spinning out as it slides */
      phit gh;
      v3 n = park_ground(VW.k, p, 0.5f, 3.0f, &gh) ? gh.n : V(0, 1, 0);
      if (park_ground(VW.k, p, 0.5f, 3.0f, &gh)) bp = gh.p;
      v3 ff = vperp(f, n);
      if (vlen(ff) < 0.2f) ff = vperp(V(1, 0, 0), n);
      float spin = 2.5f * (1 - cw_exp(-(float)k->bail_t * 0.04f));
      bf = vrot(vnorm(ff), n, spin), bu = n;
    }
    {
      /* vert air, drawn with its real attitude (the simulation keeps the board square to the wall's plane): it leaves
         at the angle of the ramp's face where it took off and turns toward level about the line of the coping only
         as far as the air's height allows, most at the top, and is back at the face's angle by the time it comes
         down to the coping, so it meets the wall square. Between ticks both ends' turns are blended (a takeoff and a
         landing do not jump), about the rider's middle. */
      const skater *a = &prev[i];
      float al = vlen(vsub(a->p, k->p)) > 3.0f ? 1.0f : alpha, a0, b0, ta = vert_turn(a, &a0), tb = vert_turn(k, &b0);
      const skater *vs = (k->st == SK_AIR && k->vert) ? k : (a->st == SK_AIR && a->vert) ? a : NULL;
      v3 ax = vs ? vcross(vs->vert_n, V(0, 1, 0)) : V(0, 0, 0);
      if (vs && vlen(ax) > 0.5f) {
        ax = vnorm(ax);
        float th = ta + (tb - ta) * al, th0 = a0 + (b0 - a0) * al;
        v3 c = vadd(p, vmul(vrot(u, ax, th0), 0.6f));
        f = vrot(f, ax, th), u = vrot(u, ax, th);
        p = vsub(c, vmul(u, 0.6f));
      }
    }
    s->rig.goofy = g_view_goofy[i];
    /* The same tick can be drawn repeatedly while paused or capturing
     * frames. Only advance the rider and wheels when the board moves. */
    int ticks = S->tick - s->rig.pose_tick;
    float pose_dt = dt > 0 ? TICK_DT*clampf((float)ticks,0,4) : 0;
    s->rig.pose_tick = S->tick;
    /* Turn across the bar during the catch and unwind on the way out.
     * The camera still follows the line of travel. */
    bool bar = k->st == SK_GRIND && VW.k && VW.k->e[k->edge].kind == EDGE_RAIL;
    /* Measure the lateral impulse in the departing deck frame. Keep it
     * through the catch even after the simulation clears rail_pop. */
    if (k->st != s->rig.last_st && !(bar && s->rig.last_st == SK_AIR)) {
      s->rig.hop_side = 0;
      if (k->st == SK_AIR && k->rail_pop && s->rig.on_bar && k->grind_kind != 3) {
        float lateral = vdot(k->v,vcross(s->drawn_f,V(0,1,0)));
        if (fabsf(lateral) > .3f) s->rig.hop_side = clampf(lateral/3,-1,1);
      }
    }
    if ((k->grind_kind == 3 || s->rig.hop_side != 0) && (bar || (k->st == SK_AIR && s->rig.on_bar))) {
      int age = bar ? k->grind_t : k->air_t;
      if (age < BAR_CATCH && s->rig.last_st != k->st) {
        v3 old = vlen(s->drawn_f) > .5f ? s->drawn_f : prev[i].f;
        s->slide_yaw = cw_atan2(vdot(vcross(k->f,old),u),vdot(k->f,old));
      }
      if (age < BAR_CATCH)
        f = vnorm(vperp(vrot(k->f,u,s->slide_yaw*(1-sstep_v(0,BAR_CATCH,age+alpha))),u));
    }
    s->drawn_f = f;
    if (k->st != SK_AIR) s->rig.on_bar = bar;
    if (s->rig.bound) rig_pose(&s->rig, k, pose_dt, S->tick*TICK_DT, run_tick, p, f, u);
    if (k->st == SK_BAIL) place_board(s, k, bp, bf, bu, t);
    else place_board(s, k, p, f, u, t);
    /* Signed speed reverses the printed bands when rolling fakie.
     * The wheels freewheel through a jump, independent of vertical speed. */
    if (k->st == SK_ROLL || (k->st == SK_BAIL && k->runout)) s->wheel_speed = vdot(k->v,k->f)+wheel_delta;
    else s->wheel_speed *= 1-.38f*pose_dt;
    s->wheel_a = fmodf(s->wheel_a + s->wheel_speed*pose_dt/BOARD_WHEEL_R, 2*PI_F);
    wheel_motion(s,k,s->wheel_a);
    if (s->shade) {
      float opacity = k->st==SK_ROLL ? 1-sstep_v(.0f,.04f,fabsf(s->rig.board_q.z)) : 0;
      s->shade->base.visible = opacity>0;
      s->shade->materials[0]->opacity = opacity;
    }
    if (!bar && cw_node_valid(VW.dust[i]) && VW.landed[i] == SK_AIR && (k->st == SK_ROLL || k->st == SK_GRIND)) {
      cw_node3d_set_position(VW.dust[i], vadd(p, V(0, 0.05f, 0)));
      cw_node_set(VW.dust[i], "emitting", cw_val_bool(false));
      cw_node_set(VW.dust[i], "emitting", cw_val_bool(true));
    }
    VW.landed[i] = k->st;
    /* the rider stands on the deck, turned with the board (not its flips) */
    v3 side = vcross(f, u);
    t3_quat q = quat_basis(f, u, side);
    v3 rp = vadd(p, vmul(u, DECK_Y));
    cw_node3d_set_position(s->rider, rp);
    cw_node3d_set_quaternion(s->rider, q);
    if (s->rig.bound) {
      if (i == 0 && s->rig.push_err >= 0) {
        g_view_metrics.push_samples++;
        g_view_metrics.push_err_max = fmaxf(g_view_metrics.push_err_max,s->rig.push_err);
      }
      if (i == 0 && (k->st == SK_ROLL || k->st == SK_GRIND) && s->rig.foot_err > g_view_metrics.foot_err_max) g_view_metrics.foot_err_max = s->rig.foot_err, g_view_metrics.foot_err_state = k->st * 10 + (k->push_t > 0) + 2 * k->manual;
      /* where the feet stand on the deck (over the trucks, across the middle, on top): the feel gate's measure */
      int which;
      float place = k->st != SK_BAIL ? rig_foot_place(&s->rig, &which) : 0;
      if (i == 0 && place > g_view_metrics.foot_place_max) g_view_metrics.foot_place_max = place, g_view_metrics.foot_place_state = k->st * 100 + which * 10 + (k->push_t > 0) + 2 * k->manual;
      t3_mat4 m;
      t3_mat4_compose(&m, rp, q, V(1, 1, 1));
      rag_tick(i, k, &s->rig, s->rider, &m);
      if (!rag_active(i)) cw_pose_flush(&s->rig.pose);
      /* the hair spring: how far its tip hangs off the animated hang (metres, last tick), the most seen */
      cw_value tv;
      g_view_metrics.hair_tip[i] = cw_node_valid(s->hair) && cw_node_get_prop(s->hair, "tip_distance", &tv) ? (float)tv.f : 0;
      if (g_view_metrics.hair_tip[i] > g_view_metrics.hair_tip_max) g_view_metrics.hair_tip_max = g_view_metrics.hair_tip[i];
    }
    /* Only steel hangers throw sparks. Start at the loaded axle. */
    bool grinding = k->st == SK_GRIND && k->grind_kind != 3 && (!bar || k->grind_t >= BAR_CATCH);
    if (grinding != s->sparking) cw_node_set(s->sparks, "emitting", cw_val_bool(grinding)), s->sparking = grinding;
    if (grinding) {
      float axle = k->grind_kind == 1 ? 1 : k->grind_kind == 2 ? -1 : k->fakie ? 1 : -1;
      cw_node3d_set_position(s->sparks, vmad(p,f,axle*BOARD_AXLE_X));
      v3 back = vnorm(vadd(vmul(k->v, -1.0f / fmaxf(vlen(k->v), 0.1f)), V(0, 0.6f, 0)));
      cw_node_set(s->sparks, "direction", cw_val_vec3(back.x, back.y, back.z));
    }
#ifdef SKATE_AUTOPILOT
    if (!i && s->rig.bound && getenv("SKATE_LANDLOG")) {
      rig *r = &s->rig;
      v3 nose = t3_vec3_apply_quat(V(1,0,0),qmul(cw_node3d_quaternion(s->root),cw_node3d_quaternion(s->board)));
      fprintf(stderr,"landing %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n",
              S->tick,k->st,k->land_kind,nose.x,nose.z,k->f.x,k->f.z,vlen(k->v),
              r->s.chest,r->pose.pos[r->hips].y,r->foot_err);
    }
    if (!i && k->st==SK_ROLL && getenv("SKATE_CARVELOG")) trace_carve(s,S->tick);
    if (!i && s->rig.bound && (bar || k->rail_pop) && getenv("SKATE_HOPLOG")) {
      rig *r = &s->rig;
      v3 head = cw_pose_model_position(&r->pose,r->head);
      v3 hip = cw_pose_model_position(&r->pose,r->hips);
      v3 front = cw_pose_model_position(&r->pose,r->goofy ? r->h_r : r->h_l);
      v3 rear = cw_pose_model_position(&r->pose,r->goofy ? r->h_l : r->h_r);
      fprintf(stderr,"hop-pose %d %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n",
              S->tick,bar ? k->grind_t : -1-k->air_t,cw_atan2(f.z,f.x),r->foot_err,
              hip.y,r->deck_p.y,hip.z,head.z,front.y,rear.y,r->board_q.z);
    }
    if (!i && s->rig.bound && (bar || (k->st == SK_AIR && s->rig.on_bar && k->air_t <= BAR_CATCH)) && getenv("SKATE_GRINDLOG")) {
      rig *r = &s->rig;
      fprintf(stderr,"rail-pose %d %d %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %d\n",
              S->tick,k->grind_kind,bar ? k->grind_t : -1-k->air_t,r->board_p.y,r->board_q.z,r->board_q.w,
              r->foot_err,r->pose.pos[r->hips].y,r->s.hx,f.x,s->sparking);
    }
#endif
    if (i < players) {
      camera(i, k, p, dt);
      VW.token_seen[i] = (uint32_t)k->tokens;
    }
  }
  if (getenv("SKATE_SKY")) { static int once; cw_value e; if (!once++ && cw_node_get_prop(VW.sky, "sun_elevation", &e)) fprintf(stderr, "sun elevation %.1f\n", e.f); }
  /* the tokens spin and bob */
  for (int i = 0; i < VW.ntoken; i++) {
    if (!cw_node_valid(VW.token[i])) continue;
    v3 b = VW.k->token[i];
    cw_node3d_set_position(VW.token[i], V(b.x, b.y + 0.12f * cw_sin(t * 2.0f + (float)i), b.z));
    cw_node3d_set_rotation(VW.token[i], V(0, t * 1.25f + (float)i, t * .82f));
  }
  /* one view per player, each with its sky dome and the tokens its player has not taken */
  cw_node cams[MAXP];
  for (int i = 0; i < MAXP; i++) cams[i] = VW.cam[i];
  view_masks(cw_shell_split(NULL, cams));
  (void)players;
}

void view_title_camera(const park *k, float t) {
  v3 c = vmul(vadd(k->lo, k->hi), 0.5f);
  float r = fmaxf(k->hi.x - k->lo.x, k->hi.z - k->lo.z) * 0.42f, s, co;
  cw_sincos(t * 0.06f, &s, &co);
  v3 p = V(c.x + s * r, 11 + 3 * cw_sin(t * 0.13f), c.z + co * r);
  cw_node3d_set_position(VW.cam[0], p);
  /* across the park to its setting beyond: the horizon in the top third */
  cw_node3d_look_at(VW.cam[0], V(c.x - s * r * 0.4f, 1.5f, c.z - co * r * 0.4f), V(0, 1, 0));
  cw_node_set(VW.cam[0], "fov", cw_val_float(64));
  /* one view, whatever the players: the menus sit over the whole picture */
  cw_pipeline_split(cw_pipeline_of(cw_scene_app_tree()), &VW.cam[0], 1);
  view_masks(1);
}

