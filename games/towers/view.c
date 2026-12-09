/* towers view: draws the simulation. Render only: nothing here feeds the rules.
 *
 *   the map     mapbuild.c builds its still scenery (the baked ground and path, the props); the camera is fixed for
 *               the map, the whole of it on one screen.
 *   things      creeps, towers, pads, the core, the gates, shells, beams and lightning: instanced meshes (a creep kind
 *               is one mesh per animation frame: thousands of creeps are a handful of draws and no skinning),
 *               rewritten every frame.
 *   light       the ground is baked and drawn unlit; everything that moves takes the bake's light where it stands (the
 *               probe grid), the towers' flashes and the beams' hits are clustered omni lights, and every moving light
 *               shows on the baked ground as a pool of added light (splats); blob shadows under everything. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/math.h"
#include "cartwheel/render3d.h"
#include "cartwheel/rim_light.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/splats.h"
#include "cartwheel/vfs.h"
#include "../common/coplanar.h"
#include "game.h"
#include "mapbuild.h"

t3_color lin(float r, float g, float b) { return mb_lin(r, g, b); }
const float PCOL[MAXP][3] = { { 0.25f, 0.65f, 1.0f }, { 1.0f, 0.55f, 0.12f }, { 0.4f, 0.95f, 0.35f }, { 0.95f, 0.3f, 0.8f } };
/* each tower kind its own hue, far apart round the wheel: violet bolt, ice-cyan frost, rose beam, amber mortar */
const float TCOL[TK_KINDS][3] = { { 0.66f, 0.46f, 1.0f }, { 0.32f, 0.86f, 1.0f }, { 1.0f, 0.28f, 0.52f }, { 1.0f, 0.62f, 0.14f } };

static const t3_mat4 ZERO;
#define PAD_H 0.12f /* a pad's top: the towers stand on it */
#define TSC 1.15f /* the towers drawn a little over their modelled size: a tile across, they read from above */
#define FAR_SPHERE 400.0f
#define GLINT_C 384 /* points on the pools the glints show at */
#define GLINTS 96

typedef struct kindv { mb_chr c; int nwalk, natk; t3_instanced_mesh *im[MB_MAXF], *edge[MB_MAXF]; float r; t3_material *edge_mat; } kindv;
typedef struct partv { t3_instanced_mesh *surf[3], *glow[3], *trim[3]; int n; } partv; /* a model by level (frame) */
typedef struct beamv { int tgt, ray[2]; float on, w, x, z, g, gw, gx, gz, ray_in[2]; t3_vec3 a, b, ga, gb; } beamv;

static struct {
  cw_node root;
  bool have_map, lit;
  mb_built b;
  int map_built, theme;
  tdmap m;
  char *text;
  kindv k[CK_KINDS];
  partv base[TK_KINDS], head[TK_KINDS];
  float muzzle[TK_KINDS][3][3];
  t3_instanced_mesh *pad, *pad_glow, *pad_trim;
  t3_color tint[TK_KINDS][2]; /* a tower's body in its kind's hue: the base lighter, the head deeper */
  t3_instanced_mesh *core[4], *core_glow[4];
  int core_frames;
  t3_instanced_mesh *portal, *portal_glow, *shell, *shell_glow;
  t3_instanced_mesh *beam_core, *beam_glow, *bolt_core, *bolt_glow, *column;
  t3_instanced_mesh *ring;      /* flat rings on the ground: the cursors, the ranges */
  t3_instanced_mesh *halo;      /* a tower's level at a glance: glowing rings round it (one at II, two and a crown at III) */
  uint8_t lvl_seen[MAXT];       /* each slot's tower level as last drawn, and frames since it rose (the upgrade's lift) */
  int up_t[MAXT];
  t3_instanced_mesh *marker;    /* the cursors' markers: a bobbing diamond over the slot */
  t3_instanced_mesh *glint;     /* the pools' surface: glints of the sky on the water, bubbles of light on the lava */
  float glint_c[GLINT_C][3];    /* where they may show: points on the pools (x, z, how deep) */
  int nglint_c;
  cw_splats *shadows, *pools, *glows;
  int nbeam_col, nring;
  view_stats st;
  t3_vec3 eye, at;
  float aspect, dist;
  cw_node core_light, portal_light[MP_MAXSPAWN], beam_light[8];
  float hit[MAXE];             /* each creep's hit glow, eased (render only) */
  float off[MAXE][2];          /* each creep drawn a little apart from those it presses on (eased, render only) */
  float shade_k;               /* the crowd's shade on this map's road (view_map) */
  bool old_crowd;              /* TOWERS_OLD_CROWD (native tests): the crowd as it was, the crowd check's control */
  float gate_k[MP_MAXSPAWN];   /* each gate's glow, eased toward live or quiet */
  float core_hurt, core_ph;    /* the core's health as shown (eased) and its throb's phase */
  /* each beam: how far it is on (eased), where it was last drawn, and the ghost of the last one fading where it was 
   * when it let go */
  beamv beam[MAXT];
  int beam_light_slot[8]; /* the beam each beam light serves (-1 free) */
} V;

float g_cam_k = 1.0f, g_cam_x, g_cam_z; /* development and key art: a closer camera over another point */
float g_tilt = 15.0f, g_lean = 15.0f;
bool g_hide_cursors;

/* ── helpers ────────────────────────────────────────────────────────── */

static t3_instanced_mesh *imesh(const char *name, t3_geometry *g, t3_material *m, int n) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, n);
  im->mesh.base.cast_shadow = false;
  im->mesh.base.receive_shadow = false;
  for (int i = 0; i < n; i++) {
    t3_instanced_mesh_set_matrix_at(im, i, &ZERO);
    t3_instanced_mesh_set_color_at(im, i, (t3_color){ 1, 1, 1 });
  }
  im->instance_matrix->usage = T3_DYNAMIC_DRAW;
  im->instance_color->usage = T3_DYNAMIC_DRAW;
  t3_sphere sph = { { 0, 0, 0 }, FAR_SPHERE };
  t3_instanced_mesh_set_bounding_sphere(im, &sph);
  cw_node node = cw_node_new("Node3D", name);
  cw_node_add_child(V.root, node);
  t3_object *wrap = t3_group_new();
  t3_object_add(wrap, &im->mesh.base);
  cw_node3d_set_object(node, wrap);
  t3_release(wrap), t3_release(g), t3_release(m);
  im->count = 0;
  return im;
}
static t3_material *mat_std(float rough, float metal) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = true;
  m->roughness = rough;
  m->metalness = metal;
  return m;
}
static t3_material *mat_glow(void) {
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true;
  return m;
}
static t3_material *mat_add(void) { /* additive light: beams, bolts, columns */
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true, m->transparent = true, m->depth_write = false, m->blending = T3_ADDITIVE_BLENDING, m->side = T3_DOUBLE_SIDE;
  return m;
}
static t3_quat lean_q(float yaw) {
  float l = g_lean * 3.14159265f / 180.0f;
  t3_quat qx = { cw_sin(l * 0.5f), 0, 0, cw_cos(l * 0.5f) }, qy = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) };
  return t3_quat_multiply(qx, qy);
}
static void put_up(t3_instanced_mesh *im, int i, float x, float y, float z, float yaw, float s) {
  t3_mat4 m;
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, lean_q(yaw), (t3_vec3){ s, s, s });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
}
static void put(t3_instanced_mesh *im, int i, float x, float y, float z, float yaw, float s) {
  t3_mat4 m;
  t3_quat q = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) };
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, q, (t3_vec3){ s, s, s });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
}
static void put_s(t3_instanced_mesh *im, int i, float x, float y, float z, float yaw, float sx, float sy, float sz) {
  t3_mat4 m;
  t3_quat q = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) };
  t3_mat4_compose(&m, (t3_vec3){ x, y, z }, q, (t3_vec3){ sx, sy, sz });
  t3_instanced_mesh_set_matrix_at(im, i, &m);
}
/* a unit segment mesh (along +Z from 0 to 1) stretched from a to b, w wide */
static void put_seg(t3_instanced_mesh *im, int i, t3_vec3 a, t3_vec3 b, float w) {
  t3_vec3 d = { b.x - a.x, b.y - a.y, b.z - a.z };
  float l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
  if (l < 1e-4f) l = 1e-4f, d = (t3_vec3){ 0, 0, 1e-4f };
  t3_vec3 z = { d.x / l, d.y / l, d.z / l };
  t3_vec3 up = fabsf(z.y) > 0.95f ? (t3_vec3){ 1, 0, 0 } : (t3_vec3){ 0, 1, 0 };
  t3_vec3 x = { up.y * z.z - up.z * z.y, up.z * z.x - up.x * z.z, up.x * z.y - up.y * z.x };
  float xl = sqrtf(x.x * x.x + x.y * x.y + x.z * x.z);
  x = (t3_vec3){ x.x / xl, x.y / xl, x.z / xl };
  t3_vec3 y = { z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x };
  t3_mat4 m = { { x.x * w, x.y * w, x.z * w, 0, y.x * w, y.y * w, y.z * w, 0, d.x, d.y, d.z, 0, a.x, a.y, a.z, 1 } };
  t3_instanced_mesh_set_matrix_at(im, i, &m);
}
static void done(t3_instanced_mesh *im, int n) {
  if (!im) return;
  im->count = n;
  im->instance_matrix->version++;
  im->instance_color->version++;
}
static uint32_t hash2(uint32_t a, uint32_t b) {
  uint32_t h = a * 374761393u + b * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float h01(uint32_t a, uint32_t b) { return (float)(hash2(a, b) & 0xffffff) / 16777216.0f; }

static t3_geometry *geo_colored(t3_geometry *g, float r, float gg, float b) {
  int n = g->attributes[T3_ATTR_POSITION]->count;
  float *c = malloc(sizeof(float) * 3 * (size_t)n);
  t3_color l = lin(r, gg, b);
  for (int i = 0; i < n; i++) c[i * 3] = l.r, c[i * 3 + 1] = l.g, c[i * 3 + 2] = l.b;
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, n, 3));
  free(c);
  return g;
}
/* a model's frames as instanced meshes (surface, glow, trim), or a stand-in shape when the file is missing */
static int model_parts(const char *file, const char *name, t3_instanced_mesh **surf, t3_instanced_mesh **glow, t3_instanced_mesh **trim, int maxf, int cap,
                       t3_geometry *(*fallback)(void), float rough) {
  mb_chr c;
  int n = 0;
  if (cw_vfs_exists(file) && mb_chr_load(&c, file)) {
    n = CW_MIN(c.total, maxf);
    for (int f = 0; f < n; f++) { /* the model's own faces laid flush on each other (a trim on its body) 5 mm proud */
      t3_geometry *parts[MB_MAXG];
      for (int g = 0; g < MB_MAXG; g++) parts[g] = g < c.ngroup ? c.geo[g][f] : NULL;
      cop_separate_model(parts, MB_MAXG, 0.005f);
    }
    for (int f = 0; f < n; f++)
      for (int g = 0; g < c.ngroup && g < MB_MAXG; g++) mb_sort_tris(c.geo[g][f]);
    for (int f = 0; f < n; f++) {
      surf[f] = c.geo[0][f] ? imesh(name, t3_retain(c.geo[0][f]), mat_std(rough, 0.15f), cap) : NULL;
      if (glow) glow[f] = c.ngroup > 1 && c.geo[1][f] ? imesh(name, t3_retain(c.geo[1][f]), mat_glow(), cap) : NULL;
      if (trim) trim[f] = c.ngroup > 2 && c.geo[2][f] ? imesh(name, t3_retain(c.geo[2][f]), mat_std(0.5f, 0.2f), cap) : NULL;
    }
    mb_chr_free(&c);
  } else if (fallback) {
    surf[0] = imesh(name, fallback(), mat_std(rough, 0.1f), cap);
    if (glow) glow[0] = NULL;
    if (trim) trim[0] = NULL;
    n = 1;
  }
  return n;
}
static t3_geometry *fb_tower(void) {
  t3_geometry *g = t3_cylinder_geometry_new(0.55f, 0.75f, 1.2f, 12, 1, false);
  t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0.6f, 0, 1 } });
  return geo_colored(g, 0.6f, 0.58f, 0.55f);
}
static t3_geometry *fb_head(void) { return geo_colored(t3_sphere_geometry_new(0.45f, 12, 8), 0.75f, 0.75f, 0.8f); }
static t3_geometry *fb_pad(void) { return geo_colored(t3_cylinder_geometry_new(0.9f, 0.9f, 0.12f, 20, 1, false), 0.6f, 0.6f, 0.62f); }
static t3_geometry *fb_core(void) { return geo_colored(t3_octahedron_geometry_new(1.4f, 0), 0.5f, 0.9f, 1.0f); }
static t3_geometry *fb_portal(void) {
  t3_geometry *g = t3_torus_geometry_new(1.4f, 0.25f, 10, 24, 6.2831853f);
  t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1.6f, 0, 1 } });
  return geo_colored(g, 0.45f, 0.35f, 0.5f);
}
static t3_geometry *fb_shell(void) { return geo_colored(t3_sphere_geometry_new(0.2f, 10, 8), 0.3f, 0.3f, 0.32f); }

/* ── init ───────────────────────────────────────────────────────────── */

static const char *const MON_FILE[CK_KINDS] = { "models/skitter.cwchar", "models/ghoul.cwchar", "models/hound.cwchar", "models/imp.cwchar",
                                                "models/sporeling.cwchar", "models/bloater.cwchar", "models/shade.cwchar", "models/ogre.cwchar" };
static const char *const MON_NAME[CK_KINDS] = { "Skitters", "Ghouls", "Hounds", "Imps", "Sporelings", "Bloaters", "Shades", "Ogres" };
static const int MON_CAP[CK_KINDS] = { 3400, 2400, 2000, 1600, 1200, 900, 1600, 600 };
/* each kind's identity colour: its edge (DESIGN.md, the look) */
static const float KIND_RIM[CK_KINDS][3] = { { 0.2f, 1.0f, 1.0f }, { 1.0f, 0.95f, 0.65f }, { 1.0f, 0.55f, 0.1f }, { 1.0f, 0.85f, 0.15f },
                                             { 1.0f, 0.35f, 1.0f }, { 0.7f, 1.0f, 0.1f }, { 0.75f, 0.9f, 1.0f }, { 1.0f, 0.15f, 0.25f } };
/* each kind's body: the modelled colours (a dark body, one accent) lifted and tinted in the kind's colour, so at 20 to 40
 * pixels a kind reads by its colour and its size, not its edge alone: cyan skitters, bone ghouls, orange hounds, gold imps,
 * violet sporelings, lime bloaters, pale shades, crimson ogres */
static const float KIND_BODY[CK_KINDS][3] = { { 0.8f, 2.3f, 2.5f }, { 2.5f, 2.3f, 1.7f }, { 2.8f, 1.4f, 0.45f }, { 2.9f, 2.1f, 0.4f },
                                             { 2.7f, 1.3f, 3.1f }, { 1.7f, 2.7f, 0.5f }, { 1.9f, 2.3f, 2.9f }, { 2.7f, 0.55f, 0.7f } };

static t3_geometry *hull(t3_geometry *g, float d) {
  t3_attribute *pa = g->attributes[T3_ATTR_POSITION], *na = g->attributes[T3_ATTR_NORMAL];
  if (!pa || !na || !g->index) return NULL;
  int n = pa->count;
  const float *p = t3_attribute_f32(pa), *nr = t3_attribute_f32(na);
  float *q = malloc(sizeof(float) * 3 * (size_t)n);
  for (int i = 0; i < n * 3; i++) q[i] = p[i] + nr[i] * d;
  t3_geometry *h = t3_geometry_new();
  t3_geometry_set_attribute(h, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, q, n, 3));
  t3_geometry_set_attribute(h, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, nr, n, 3));
  t3_geometry_set_index(h, t3_attribute_new(g->index->type, g->index->array, g->index->count, 1));
  free(q);
  return h;
}
/* the crowd's rim, baked into the bodies' colours: the camera looks down on the map from a fixed height, and a creep only
 * turns about the vertical, so how near a point of a body is to its silhouette from up there is how near its surface
 * normal is to horizontal, whichever way it faces. Those points take a pale tint of the kind's own hue (the instance
 * colour, the kind's tint and the light, multiplies it), so each body is outlined by a rim of light inside its ink edge
 * and reads against the one it presses on, with no lighting model of its own (a rim light shader on the late waves'
 * creeps cost 0.4 to 0.6 ms of GPU) */
static void bake_rim(t3_geometry *g, int k) {
  t3_attribute *ca = g->attributes[T3_ATTR_COLOR], *na = g->attributes[T3_ATTR_NORMAL];
  if (!ca || !na || ca->type != T3_FLOAT32 || na->count != ca->count) return;
  static const t3_attribute *done_[256]; /* (frames may share a colour buffer: each one tinted once) */
  static int ndone;
  for (int i = 0; i < ndone; i++) if (done_[i] == ca) return;
  if (ndone < 256) done_[ndone++] = ca;
  float strength = 0.5f, lo = 0.35f, hi = 0.9f;
  if (getenv("TOWERS_RIM")) sscanf(getenv("TOWERS_RIM"), "%f,%f,%f", &strength, &lo, &hi); /* (development: tuning the rim) */
  const float *n = t3_attribute_f32(na);
  float *c = t3_attribute_f32(ca);
  int cs = ca->item_size;
  float rim[3] = { 0.55f + 0.45f * KIND_RIM[k][0], 0.55f + 0.45f * KIND_RIM[k][1], 0.55f + 0.45f * KIND_RIM[k][2] };
  for (int i = 0; i < ca->count; i++) {
    float w = cw_smoothstep(lo, hi, 1.0f - fabsf(n[i * 3 + 1])) * strength;
    for (int j = 0; j < 3; j++) c[i * cs + j] += (rim[j] - c[i * cs + j]) * w;
  }
  ca->version++;
}
static void kind_load(int k) {
  kindv *kv = &V.k[k];
  if (!mb_chr_load(&kv->c, MON_FILE[k])) return;
  mb_chr_simplify(&kv->c, 0, 0.14f); /* a creep is 20 to 40 pixels across: a third of its triangles do */
  kv->nwalk = kv->c.nf[0];
  kv->natk = 0;
  for (int f = 0; f < kv->nwalk && f < MB_MAXF; f++) mb_sort_tris(kv->c.geo[0][f]); /* (before the edge copies the order) */
  kv->r = kv->c.rad;
  t3_material *m = t3_mesh_lambert_material_new(0xffffff);
  m->vertex_colors = true;
  /* (on the big bodies, the ogres and the bloaters: they are what packs into a carpet, an ogre wave being a column of them
   * shoulder to shoulder; the smaller kinds part by their spacing, size and shade, and stay as dark against the road as
   * the crowd check asks) */
  if (!V.old_crowd && (k == CK_OGRE || k == CK_BLOATER))
    for (int f = 0; f < kv->nwalk && f < MB_MAXF; f++) if (kv->c.geo[0][f]) bake_rim(kv->c.geo[0][f], k);
  t3_material *em = t3_mesh_basic_material_new(0xffffff);
  em->side = T3_BACK_SIDE;
  t3_color kc = lin(KIND_RIM[k][0], KIND_RIM[k][1], KIND_RIM[k][2]);
  em->color = (t3_color){ kc.r * 0.05f + 0.012f, kc.g * 0.05f + 0.012f, kc.b * 0.05f + 0.016f }; /* an ink outline: the tinted body pops on the dark ground, the outline on the pale path */
  (void)kc;
  for (int f = 0; f < kv->nwalk && f < MB_MAXF; f++) {
    int cap = MON_CAP[k] / CW_MAX(kv->nwalk, 1) * 3 / 2 + 48;
    kv->im[f] = imesh(MON_NAME[k], t3_retain(kv->c.geo[0][f]), t3_retain(m), cap);
    if (k == CK_SKITTER) continue; /* the swarm is cyan specks: an edge on each costs a third of the crowd's edges and reads as nothing */
    t3_geometry *hg = hull(kv->c.geo[0][f], 0.045f);
    if (!hg) continue;
    t3_instanced_mesh *e = imesh(MON_NAME[k], hg, t3_retain(em), 1);
    t3_release(e->instance_matrix), t3_release(e->instance_color);
    e->instance_matrix = t3_retain(kv->im[f]->instance_matrix), e->instance_color = t3_retain(kv->im[f]->instance_color);
    e->mesh.base.render_order = 1;
    kv->edge[f] = e;
  }
  kv->edge_mat = kv->edge[0] ? em : NULL; /* (kept only while an edge mesh holds it: the swarm has none, and its material is freed below) */
  t3_release(em), t3_release(m);
}

static void read_muzzles(void) {
  for (int k = 0; k < TK_KINDS; k++)
    for (int l = 0; l < 3; l++) V.muzzle[k][l][0] = 0, V.muzzle[k][l][1] = 0.6f + 0.1f * (float)l, V.muzzle[k][l][2] = k == TK_BOLT || k == TK_FROST ? 0 : -0.5f;
  size_t len = 0;
  char *b = cw_vfs_exists("models/towers.json") ? (char *)cw_vfs_read("models/towers.json", &len) : NULL;
  if (!b) return;
  char *t = malloc(len + 1);
  memcpy(t, b, len), t[len] = 0, free(b);
  static const char *const KEY[TK_KINDS] = { "\"bolt\"", "\"frost\"", "\"beam\"", "\"mortar\"" };
  for (int k = 0; k < TK_KINDS; k++) {
    const char *p = strstr(t, KEY[k]);
    if (!p) continue;
    for (int l = 0; l < 3; l++) {
      while (*p && (*p < '0' || *p > '9') && *p != '-') p++;
      float v[3];
      for (int c = 0; c < 3; c++) {
        while (*p && (*p < '0' || *p > '9') && *p != '-') p++;
        v[c] = (float)strtod(p, (char **)&p);
      }
      memcpy(V.muzzle[k][l], v, sizeof v);
    }
  }
  free(t);
}

static cw_node omni(const char *name, float range) {
  cw_node l = cw_node_new("OmniLight3D", name);
  cw_node_add_child(V.root, l);
  cw_node3d_set_position(l, (t3_vec3){ 0, -60, 0 });
  cw_node_set(l, "energy", cw_val_float(0));
  cw_node_set(l, "range", cw_val_float(range));
  cw_node_set(l, "decay", cw_val_float(2));
  cw_node_set(l, "fog_energy", cw_val_float(0));
  return l;
}

bool view_init_step(cw_node root, int *done_, int *total) {
  enum { S_ROOT, S_KINDS, S_TOWERS = S_KINDS + CK_KINDS, S_PARTS = S_TOWERS + TK_KINDS, S_FX, S_DONE };
  static int step;
  *total = S_DONE;
  int s = step++;
  *done_ = step;
  if (s == S_ROOT) {
    memset(&V, 0, sizeof V);
    V.root = cw_node_new("Node3D", "View");
    cw_node_add_child(root, V.root);
    V.map_built = -1;
    V.old_crowd = getenv("TOWERS_OLD_CROWD") != NULL;
    read_muzzles();
  } else if (s >= S_KINDS && s < S_TOWERS) {
    kind_load(s - S_KINDS);
  } else if (s >= S_TOWERS && s < S_PARTS) {
    int k = s - S_TOWERS;
    for (int part = 0; part < 2; part++) {
      float a = part ? 0.8f : 0.55f;
      V.tint[k][part] = lin(1 - a + a * TCOL[k][0], 1 - a + a * TCOL[k][1], 1 - a + a * TCOL[k][2]);
    }
    static const char *const ID[TK_KINDS] = { "bolt", "frost", "beam", "mortar" };
    char f[64];
    snprintf(f, sizeof f, "models/tower_%s_base.cwchar", ID[k]);
    V.base[k].n = model_parts(f, "TowerBase", V.base[k].surf, V.base[k].glow, V.base[k].trim, 3, MAXT, fb_tower, 0.4f);
    snprintf(f, sizeof f, "models/tower_%s_head.cwchar", ID[k]);
    V.head[k].n = model_parts(f, "TowerHead", V.head[k].surf, V.head[k].glow, V.head[k].trim, 3, MAXT, fb_head, 0.3f);
    { /* the towers pop: a rim of the kind's own hue round every part, lit from the camera's side */
      cw_rim_light_desc rd = cw_rim_light_default();
      rd.color = lin(TCOL[k][0], TCOL[k][1], TCOL[k][2]);
      rd.strength = 1.2f, rd.power = 2.4f, rd.near = 0, rd.far = 1, rd.close = 1;
      for (int l = 0; l < 3; l++) {
        if (V.base[k].surf[l]) cw_rim_light_apply(V.base[k].surf[l]->mesh.materials[0], &rd);
        if (V.head[k].surf[l]) cw_rim_light_apply(V.head[k].surf[l]->mesh.materials[0], &rd);
      }
    }
  } else if (s == S_PARTS) {
    model_parts("models/pad.cwchar", "Pads", &V.pad, &V.pad_glow, &V.pad_trim, 1, MP_MAXSLOT, fb_pad, 0.7f);
    V.core_frames = model_parts("models/core.cwchar", "Core", V.core, V.core_glow, NULL, 4, 1, fb_core, 0.3f);
    model_parts("models/portal.cwchar", "Portals", &V.portal, &V.portal_glow, NULL, 1, MP_MAXSPAWN, fb_portal, 0.6f);
    model_parts("models/shell.cwchar", "Shells", &V.shell, &V.shell_glow, NULL, 1, MAXSH, fb_shell, 0.5f);
  } else if (s == S_FX) {
    V.shadows = cw_splats_new(V.root, "Shadows", CW_SPLATS_SHADOW, MAXE + 256);
    V.pools = cw_splats_new(V.root, "LightPools", CW_SPLATS_LIGHT, 128);
    V.glows = cw_splats_new(V.root, "Glows", CW_SPLATS_LIGHT, 512);
    { /* the beams: a unit cylinder along +Z, a white core and a wide coloured glow */
      t3_geometry *g = t3_cylinder_geometry_new(1, 1, 1, 8, 1, true);
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0.5f, 1 } });
      geo_colored(g, 1, 1, 1);
      V.beam_core = imesh("BeamCore", t3_retain(g), mat_add(), MAXT * 4); /* (a beam and the ghost of the last fading out) */
      V.beam_glow = imesh("BeamGlow", g, mat_add(), MAXT * 4);
      V.beam_core->mesh.base.render_order = 6, V.beam_glow->mesh.base.render_order = 6;
    }
    { /* lightning: thin boxes along each jagged segment */
      t3_geometry *g = t3_box_geometry_new(1, 1, 1, 1, 1, 1);
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0.5f, 1 } });
      geo_colored(g, 1, 1, 1);
      V.bolt_core = imesh("BoltCore", t3_retain(g), mat_add(), 2240); /* (every segment of every bolt fx.c keeps: 160 x 14) */
      V.bolt_glow = imesh("BoltGlow", g, mat_add(), 2240);
      V.bolt_core->mesh.base.render_order = 7, V.bolt_glow->mesh.base.render_order = 7;
    }
    { /* columns of light: the gates, the core, the cursors */
      t3_geometry *g = t3_cylinder_geometry_new(1, 0.55f, 1, 16, 4, true);
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0.5f, 0, 1 } });
      t3_attribute *pa = g->attributes[T3_ATTR_POSITION];
      const float *pp = t3_attribute_f32(pa);
      float *c = malloc(sizeof(float) * 3 * (size_t)pa->count);
      for (int i = 0; i < pa->count; i++) { float k = 1.0f - pp[i * 3 + 1]; k = k * k; c[i * 3] = c[i * 3 + 1] = c[i * 3 + 2] = k; }
      t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, pa->count, 3));
      free(c);
      V.column = imesh("Columns", g, mat_add(), 64);
      V.column->mesh.base.render_order = 5;
    }
    { /* rings on the ground: a thin unit ring, flat, drawn over everything near the ground */
      t3_geometry *g = t3_ring_geometry_new(0.94f, 1.0f, 64, 1);
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } });
      t3_material *m = mat_add();
      m->depth_test = false;
      V.ring = imesh("Rings", geo_colored(g, 1, 1, 1), m, 64);
      V.ring->mesh.base.render_order = 10;
    }
    { /* the level halos: a thin glowing torus, laid flat */
      t3_geometry *g = t3_torus_geometry_new(1.0f, 0.14f, 6, 32, 6.2831853f); /* (a tube three pixels thick: a thinner one crawls as it aliases) */
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1 } });
      V.halo = imesh("LevelHalos", geo_colored(g, 1, 1, 1), mat_glow(), MAXT * 3);
    }
    { /* a cursor's marker: a squat diamond (an octahedron) floating over its slot */
      t3_geometry *g = t3_octahedron_geometry_new(0.42f, 0);
      t3_geometry_apply_matrix4(g, &(t3_mat4){ { 1, 0, 0, 0, 0, 1.4f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } });
      t3_material *m = t3_mesh_basic_material_new(0xffffff);
      m->vertex_colors = true;
      V.marker = imesh("Markers", geo_colored(g, 1, 1, 1), m, MAXP);
      V.marker->mesh.base.render_order = 9;
    }
    { /* a glint: a flat soft spot of light, bright in the middle, gone at its edge (stretched into a streak on the water) */
      float P[13 * 3] = { 0 }, C[13 * 3] = { 1, 1, 1 };
      uint16_t I[12 * 3];
      for (int i = 0; i < 12; i++) {
        P[(i + 1) * 3] = cw_cos((float)i * 0.5235988f), P[(i + 1) * 3 + 2] = cw_sin((float)i * 0.5235988f);
        I[i * 3] = 0, I[i * 3 + 1] = (uint16_t)(1 + i), I[i * 3 + 2] = (uint16_t)(1 + (i + 1) % 12);
      }
      t3_geometry *g = t3_geometry_new();
      t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, P, 13, 3));
      t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, C, 13, 3));
      t3_geometry_set_index(g, t3_attribute_new(T3_UINT16, I, 36, 1));
      V.glint = imesh("PoolGlints", g, mat_add(), GLINTS);
      V.glint->mesh.base.render_order = 2;
    }
    V.core_light = omni("CoreLight", 12);
    for (int i = 0; i < MP_MAXSPAWN; i++) V.portal_light[i] = omni("GateLight", 9);
    for (int i = 0; i < 8; i++) V.beam_light[i] = omni("BeamLight", 6);
  }
  return step >= S_DONE;
}

void view_free(void) {
  for (int k = 0; k < CK_KINDS; k++) mb_chr_free(&V.k[k].c);
  if (V.have_map) mapbuild_free(&V.b);
  free(V.text);
  memset(&V, 0, sizeof V);
}

/* ── the map ────────────────────────────────────────────────────────── */

/* the map's view: begun (the last one freed, the new one's text read), built (mapbuild), ended (what the view keeps of
 * it); view_map does it in one call, view_map_step a stage a call with the lightmap and the coplanar pass after it */
static void view_map_begin(const tdmap *m) {
  if (V.have_map) mapbuild_free(&V.b);
  V.have_map = false, V.lit = false;
  V.m = *m;
  V.theme = CW_CLAMP(V.m.theme, 0, MP_THEMES - 1);
  free(V.text), V.text = NULL;
  {
    char path[64];
    map_path(V.m.num, path, sizeof path);
    size_t len = 0;
    char *b = cw_vfs_exists(path) ? (char *)cw_vfs_read(path, &len) : NULL;
    if (b) V.text = malloc(len + 1), memcpy(V.text, b, len), V.text[len] = 0, free(b);
  }
}
static void view_map_end(void) {
  V.nglint_c = 0; /* the points on the pools a glint may show at: off their shallows */
  for (int k = 0; k < V.m.nfeat; k++) {
    const mp_feat *f = &V.m.feat[k];
    if (f->kind != FEAT_WATER) continue;
    for (int t = 0; t < 400 && V.nglint_c < GLINT_C; t++) {
      float x = mp_wx(&V.m, f->x - 0.5f) + (h01((uint32_t)k, (uint32_t)t * 2) - 0.5f) * 2 * f->r * MP_TILE, z = mp_wz(&V.m, f->y - 0.5f) + (h01((uint32_t)k + 77, (uint32_t)t * 2 + 1) - 0.5f) * 2 * f->r * MP_TILE;
      float d = mapbuild_pool_deep(&V.m, x, z);
      if (d > 0.15f) V.glint_c[V.nglint_c][0] = x, V.glint_c[V.nglint_c][1] = z, V.glint_c[V.nglint_c++][2] = d;
    }
  }
  for (int k = 0; k < MAXT; k++) V.beam[k] = (beamv){ .tgt = -1, .ray = { -1, -1 } };
  for (int i = 0; i < 8; i++) V.beam_light_slot[i] = -1;
  memset(V.hit, 0, sizeof V.hit);
  memset(V.off, 0, sizeof V.off);
  /* (on the autumn road's leaf litter a spaced crowd shows more body and less of the ink where bodies overlap: its bodies
   * are shaded down a little to stay as far below the road as the packed crowd was) */
  V.shade_k = V.theme == MP_THEME_AUTUMN ? 0.86f : 1.0f;
  if (getenv("TOWERS_SHADE_K")) V.shade_k = (float)atof(getenv("TOWERS_SHADE_K")); /* (development: tuning) */
  memset(V.lvl_seen, 0, sizeof V.lvl_seen);
  for (int k = 0; k < MAXT; k++) V.up_t[k] = 30;
  { /* the crowd's edge in the value opposite the path it walks: dark ink on the pale and middling paths, a pale rim of
     * the kind's hue on the dark ones (the snowfields' frozen earth, the desert's red-brown flags), so a late crowd parts
     * into bodies on every theme */
    bool dark = (V.theme == MP_THEME_SNOW || V.theme == MP_THEME_DESERT) && !getenv("TOWERS_OLD_INK"); /* (TOWERS_OLD_INK: the crowd check's control) */
    for (int k = 0; k < CK_KINDS; k++) {
      if (!V.k[k].edge_mat) continue;
      t3_color kc = lin(KIND_RIM[k][0], KIND_RIM[k][1], KIND_RIM[k][2]);
      V.k[k].edge_mat->color = dark ? (t3_color){ kc.r * 0.3f + 0.22f, kc.g * 0.3f + 0.22f, kc.b * 0.3f + 0.22f }
                                    : (t3_color){ kc.r * 0.05f + 0.012f, kc.g * 0.05f + 0.012f, kc.b * 0.05f + 0.016f };
    }
  }
  V.have_map = true;
  V.map_built = V.m.num;
  cw_info("towers: map %d (%s, %d x %d tiles) built", V.m.num, MP_THEME_ID[V.theme], V.m.w, V.m.h);
}

void view_map(const sim *s) {
  if (s->m.num == V.map_built) return;
  view_map_begin(&s->m);
  if (!mapbuild_build(V.root, &V.m, &V.b)) return;
  view_map_end();
}

/* faces the map lays flush on others (a prop's foot on the ground, the rock's own folds) 5 mm proud: no surface fights
 * another for the depth test (games/common/coplanar.h). After the bake is applied: the bake is of the map as built, and
 * 5 mm changes nothing it holds. */
#define MAP_COP_EPS 0.005f
static void cop_log(int moved, int left) { cw_info("towers: map %d: %d vertices moved off shared planes in %.0f ms, %d pairs left", V.m.num, moved, cop_last_ms, left); }
bool view_lightmap(cw_tree *t, const char *bake_out) {
  if (!V.have_map || V.lit) return V.lit;
  V.lit = true;
  bool ok = mapbuild_lightmap(t, &V.b, bake_out, V.text);
  int left = 0, moved = cop_separate(cw_node3d_object(V.b.node), MAP_COP_EPS, &left);
  cop_log(moved, left);
  return ok;
}

/* view_map and then view_lightmap (with light) a stage a call: the map built (mapbuild_step), its shipped lightmap
 * applied, its coplanar pass on a background worker (polled: nothing else touches the tree meanwhile) */
enum { VM_BEGIN, VM_BUILD, VM_LIGHT, VM_COP, VM_DONE };
static struct { int stage, mb_done, mb_total; cop_task *cop; } VM;
bool view_map_step(const tdmap *m, bool light, int *done, int *total) {
  switch (VM.stage) {
  case VM_BEGIN:
    VM.mb_done = 0;
    if (m->num != V.map_built) view_map_begin(m), VM.stage = VM_BUILD;
    else VM.stage = VM_LIGHT;
    break;
  case VM_BUILD:
    if (mapbuild_step(V.root, &V.m, &V.b, &VM.mb_done, &VM.mb_total)) view_map_end(), VM.stage = VM_LIGHT;
    break;
  case VM_LIGHT:
    if (!light || !V.have_map || V.lit) {
      VM.stage = VM_DONE;
      break;
    }
    V.lit = true;
    mapbuild_lightmap(cw_scene_app_tree(), &V.b, NULL, V.text);
    VM.cop = cop_separate_start(cw_node3d_object(V.b.node), MAP_COP_EPS, true);
    VM.stage = VM_COP;
    break;
  case VM_COP:
    if (cop_separate_done(VM.cop)) {
      int left = 0, moved = cop_separate_finish(VM.cop, &left);
      VM.cop = NULL;
      cop_log(moved, left);
      VM.stage = VM_DONE;
    }
    break;
  }
  VM.mb_total = mapbuild_stages();
  *total = VM.mb_total + 3;
  *done = VM.stage == VM_BEGIN ? 0 : VM.stage == VM_BUILD ? 1 + VM.mb_done : VM.mb_total + 1 + (VM.stage - VM_LIGHT);
  if (VM.stage != VM_DONE) return false;
  VM.stage = VM_BEGIN;
  return true;
}
bool view_map_current(const tdmap *m, bool light) { return m->num == V.map_built && (V.lit || !light || !V.have_map); }
t3_color view_light_at(float x, float z) {
  t3_color c = V.have_map ? mapbuild_light_at(&V.b, x, z) : (t3_color){ 1, 1, 1 };
  float m = CW_MAX(c.r, CW_MAX(c.g, c.b));
  const float LO = 0.6f;
  if (m < LO) c = m > 1e-3f ? (t3_color){ c.r * LO / m, c.g * LO / m, c.b * LO / m } : (t3_color){ LO, LO, LO };
  return c;
}

/* ── the camera: fixed over the whole map ─────────────────────────────── */

#define CAM_FOV 14.0f
void view_camera(const sim *s, cw_node camera, float aspect) {
  const tdmap *m = &s->m;
  float th = tanf(CAM_FOV * 3.14159265f / 360.0f);
  /* the map and a little round it on screen: its height with room for the HUD's top line, its width */
  float hh = (float)m->h * MP_TILE * 0.5f * 1.1f, hw = (float)m->w * MP_TILE * 0.5f * 1.02f;
  float d = CW_MAX(hh / th, hw / (th * aspect)) * g_cam_k;
  t3_vec3 at = { g_cam_x, 0, 0.5f + g_cam_z };
  float tl = g_tilt * 3.14159265f / 180.0f;
  t3_vec3 eye = { at.x, cw_cos(tl) * d, at.z + cw_sin(tl) * d };
  cw_node3d_set_position(camera, eye);
  cw_node_set(camera, "fov", cw_val_float(CAM_FOV));
  cw_node_set(camera, "near", cw_val_float(d * 0.75f));
  cw_node_set(camera, "far", cw_val_float(d * 1.3f));
  cw_node3d_look_at(camera, at, (t3_vec3){ 0, 1, 0 });
  V.eye = eye, V.at = at, V.aspect = aspect, V.dist = d;
}

bool view_screen(t3_vec3 p, float *u, float *v) {
  if (V.aspect <= 0) return false;
  t3_vec3 f = { V.at.x - V.eye.x, V.at.y - V.eye.y, V.at.z - V.eye.z };
  float fl = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
  if (fl < 1e-4f) return false;
  f.x /= fl, f.y /= fl, f.z /= fl;
  const t3_vec3 r = { 1, 0, 0 };
  t3_vec3 up = { r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x };
  t3_vec3 d = { p.x - V.eye.x, p.y - V.eye.y, p.z - V.eye.z };
  float z = d.x * f.x + d.y * f.y + d.z * f.z;
  if (z <= 0.01f) return false;
  float th = tanf(CAM_FOV * 3.14159265f / 360.0f);
  float x = (d.x * r.x + d.y * r.y + d.z * r.z) / (z * th * V.aspect), y = (d.x * up.x + d.y * up.y + d.z * up.z) / (z * th);
  *u = 0.5f + 0.5f * x, *v = 0.5f - 0.5f * y;
  return true;
}
float view_px_per_m(float canvas_h) {
  float th = tanf(CAM_FOV * 3.14159265f / 360.0f);
  return V.dist > 0 ? canvas_h / (2.0f * V.dist * th) : 20;
}

view_stats view_get_stats(void) { return V.st; }

t3_vec3 view_muzzle(const sim *s, int slot) {
  const tower *t = &s->tw[slot];
  int k = t->kind, l = CW_CLAMP(t->level, 1, 3) - 1;
  static const float TOP[3] = { 1.0f, 1.25f, 1.5f };
  const float *mz = V.muzzle[k][l];
  float yaw = k == TK_BEAM || k == TK_MORTAR ? -t->yaw - 1.5707963f : 0;
  float c = cw_cos(yaw), sn = cw_sin(yaw);
  float gx = (mz[0] * c + mz[2] * sn) * TSC, gz = (-mz[0] * sn + mz[2] * c) * TSC;
  return (t3_vec3){ t->x + gx, MP_GROUND_H + PAD_H + (TOP[l] + mz[1]) * TSC, t->y + gz };
}

static void column(float x, float y, float z, float h, float r, t3_color c) {
  if (!V.column || V.nbeam_col >= V.column->instance_matrix->count) return;
  put_s(V.column, V.nbeam_col, x, y, z, 0, r, h, r);
  t3_instanced_mesh_set_color_at(V.column, V.nbeam_col++, c);
}
static void ring(float x, float y, float z, float r, t3_color c) {
  if (!V.ring || V.nring >= V.ring->instance_matrix->count) return;
  put(V.ring, V.nring, x, y, z, 0, r);
  t3_instanced_mesh_set_color_at(V.ring, V.nring++, c);
}
static void shadow_at(float x, float z, float r, float strength) {
  cw_splats_add(V.shadows, (t3_vec3){ x, 0, z }, 2.3f * r, 2.0f * r, 0, 0, (t3_color){ 1, 1, 1 }, strength);
}

/* ── per frame ──────────────────────────────────────────────────────── */

static const float SIZE[CK_KINDS] = { 0.9f, 1.05f, 1.1f, 1.0f, 1.15f, 1.45f, 1.15f, 1.65f }; /* small swarms, fat bloaters, big ogres */
/* a packed crowd drawn as bodies: each creep is drawn a little apart from the ones it overlaps (their drawn sizes, not
 * the crowd's radii: a big body on a small radius overlaps its neighbours), eased so nothing jumps and never more
 * than SPREAD_MAX from where the rules have it (render only: the rules never see it). At most SPREAD_N neighbours a
 * creep, from the rules' own grid of 2 m cells */
#define SPREAD_MAX 0.45f
#define SPREAD_N 14
static void spread_creeps(const sim *s) {
  const int W = s->m.w, H = s->m.h;
  for (int i = 0; i < MAXE; i++) {
    const creep *e = &s->e[i];
    if (!e->alive) continue;
    if (e->age <= 1) { V.off[i][0] = V.off[i][1] = 0; continue; }
    float ri = V.k[e->kind].r * SIZE[e->kind] * (e->boss ? 2.2f : 1.0f) * 0.62f, px = 0, pz = 0;
    int cx = CW_CLAMP(mp_tx(&s->m, e->x), 0, W - 1), cy = CW_CLAMP(mp_ty(&s->m, e->y), 0, H - 1), seen = 0;
    /* this cell and the neighbour cells on the creep's side of it */
    int sx = e->x - mp_wx(&s->m, cx) > 0 ? 1 : -1, sy = e->y - mp_wz(&s->m, cy) > 0 ? 1 : -1;
    const int DX[4] = { 0, sx, 0, sx }, DY[4] = { 0, 0, sy, sy };
    for (int c = 0; c < 4 && seen < SPREAD_N; c++) {
      int qx = cx + DX[c], qy = cy + DY[c];
      if (qx < 0 || qy < 0 || qx >= W || qy >= H) continue;
      for (int k = s->cell_start[qy * W + qx]; k < s->cell_start[qy * W + qx + 1] && seen < SPREAD_N; k++) {
        int j = s->cell_idx[k];
        const creep *o = &s->e[j];
        if (j == i || !o->alive) continue;
        float dx = (e->x + V.off[i][0]) - (o->x + V.off[j][0]), dz = (e->y + V.off[i][1]) - (o->y + V.off[j][1]);
        float rr = ri + V.k[o->kind].r * SIZE[o->kind] * (o->boss ? 2.2f : 1.0f) * 0.62f, d2 = dx * dx + dz * dz;
        if (d2 >= rr * rr) continue;
        seen++;
        float d = sqrtf(d2);
        if (d < 1e-3f) dx = h01((uint32_t)i, 9) - 0.5f, dz = h01((uint32_t)i, 10) - 0.5f, d = sqrtf(dx * dx + dz * dz) + 1e-4f;
        float push = (rr - d) / rr; /* 0 touching .. 1 on top of it */
        px += dx / d * push, pz += dz / d * push;
      }
    }
    float tx = V.off[i][0] + px * 0.12f, tz = V.off[i][1] + pz * 0.12f, l = sqrtf(tx * tx + tz * tz);
    if (l > SPREAD_MAX) tx *= SPREAD_MAX / l, tz *= SPREAD_MAX / l;
    /* drift back toward the rules' position when nothing presses (so a thinning crowd closes up) */
    V.off[i][0] = tx * (px == 0 && pz == 0 ? 0.92f : 1.0f), V.off[i][1] = tz * (px == 0 && pz == 0 ? 0.92f : 1.0f);
  }
}

static void sync_creeps(const sim *s, float time) {
  static int cnt[CK_KINDS][MB_MAXF];
  memset(cnt, 0, sizeof cnt);
  int drawn = 0;
  static const float RATE[CK_KINDS] = { 2.6f, 1.5f, 2.4f, 1.8f, 1.4f, 1.0f, 1.2f, 0.9f };
  if (!V.old_crowd) spread_creeps(s);
  for (int i = 0; i < MAXE; i++) {
    const creep *e = &s->e[i];
    if (!e->alive) continue;
    kindv *kv = &V.k[e->kind];
    if (kv->nwalk <= 0) continue;
    float spd = e->frozen ? 0 : e->slow_t > 0 ? 1 - e->slow_k : 1;
    float ph = time * RATE[e->kind] * spd * (0.85f + 0.3f * h01((uint32_t)i, 3)) + h01((uint32_t)i, 4) * 8.0f;
    int fr = (int)((ph - floorf(ph)) * (float)kv->nwalk);
    if (e->frozen > 0) fr = 0;
    t3_instanced_mesh *im = kv->im[fr];
    if (!im || cnt[e->kind][fr] >= im->instance_matrix->count) continue;
    int n = cnt[e->kind][fr]++;
    /* each body its own: a size and a shade of its kind's colour of its own (a crowd of one kind is a crowd of figures) */
    float vary = V.old_crowd ? 1.0f : 0.93f + 0.14f * h01((uint32_t)i, 11), shade = V.old_crowd ? 1.0f : (0.78f + 0.44f * h01((uint32_t)i, 12)) * V.shade_k;
    float sc = SIZE[e->kind] * vary * (e->boss ? 2.2f : 1.0f) * (e->flash > 0 ? 1.08f : 1.0f);
    float yaw = -e->face + 1.5708f;
    float y = e->kind == CK_SHADE ? 0.12f + 0.08f * cw_sin(time * 2.2f + (float)i) : 0;
    float ox = V.old_crowd ? 0 : V.off[i][0], oz = V.old_crowd ? 0 : V.off[i][1];
    put_up(im, n, e->x + ox, y, e->y + oz, yaw, sc);
    t3_color gl = view_light_at(e->x, e->y);
    float lm = CW_MAX(gl.r, CW_MAX(gl.g, gl.b)), lk = lm > 1.4f ? 1.4f / lm : 1.0f;
    const float *kb = KIND_BODY[e->kind];
    t3_color c = { gl.r * lk * kb[0] * shade, gl.g * lk * kb[1] * shade, gl.b * lk * kb[2] * shade };
    if (g_strobe_control && e->flash > 0) c = (t3_color){ 3.5f, 3.0f, 2.6f }; /* (the control: a white pop on every hit) */
    else if (e->frozen > 0) c = (t3_color){ 1.4f, 1.9f, 2.6f };
    else if (e->stun > 0) c = (t3_color){ c.r * 0.5f + 1.1f, c.g * 0.5f + 0.9f, c.b * 0.5f + 1.6f }; /* stunned by an arc: lit violet-white */
    else if (e->slow_t > 0) c.r *= 0.6f, c.g *= 0.9f, c.b *= 1.7f;
    if (e->boss) c.r *= 1.3f;
    { /* a hit warms the body toward white: quickly in, slowly out, so a creep struck again and again glows rather than blinks */
      float want = e->flash > 0 ? 1.0f : 0.0f, h = e->age <= 1 ? 0 : V.hit[i];
      h += (want - h) * (want > h ? 0.5f : 0.12f);
      V.hit[i] = h;
      float k = 0.5f * h;
      if (!g_strobe_control) c = (t3_color){ c.r + (2.6f - c.r) * k, c.g + (2.3f - c.g) * k, c.b + (2.0f - c.b) * k };
    }
    t3_instanced_mesh_set_color_at(im, n, c);
    if (e->boss || e->kind == CK_OGRE || e->kind == CK_BLOATER) shadow_at(e->x + ox, e->y + oz, 0.4f * sc, 0.55f);
    if (e->boss) ring(e->x + ox, 0.06f, e->y + oz, 1.6f, (t3_color){ 2.4f, 0.5f, 0.45f }); /* a boss stands in a ring of its colour */
    else if (e->kind != CK_SKITTER && ((i & 1) == 0 || s->nenemies < 1200)) shadow_at(e->x + ox, e->y + oz, 0.3f * sc, 0.4f); /* (the swarm casts none) */
    drawn++;
  }
  { /* the fallen: each body tips over onto its side and sinks into the ground, darkening, over half a second */
    const corpse *dead;
    int nd = fx_corpses(&dead);
    for (int i = 0; i < nd; i++) {
      const corpse *c = &dead[i];
      kindv *kv = &V.k[c->kind];
      if (c->age >= CORPSE_LIFE || kv->nwalk <= 0 || !kv->im[0] || cnt[c->kind][0] >= kv->im[0]->instance_matrix->count) continue;
      float a = (float)c->age / (float)CORPSE_LIFE, tip = cw_smoothstep(0, 0.4f, a) * 1.45f, sink = cw_smoothstep(0.3f, 1.0f, a);
      float sc = SIZE[c->kind] * (c->boss ? 2.2f : 1.0f) * (1.0f - 0.35f * sink);
      float yaw = -c->face + 1.5708f, l = g_lean * 3.14159265f / 180.0f * (1 - cw_smoothstep(0, 0.4f, a));
      t3_quat qx = { cw_sin(l * 0.5f), 0, 0, cw_cos(l * 0.5f) }, qy = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) }, qt = { 0, 0, cw_sin(tip * 0.5f), cw_cos(tip * 0.5f) };
      t3_mat4 m;
      t3_mat4_compose(&m, (t3_vec3){ c->x, -0.9f * sink * sc, c->z }, t3_quat_multiply(t3_quat_multiply(qx, qy), qt), (t3_vec3){ sc, sc, sc });
      int n = cnt[c->kind][0]++;
      t3_instanced_mesh_set_matrix_at(kv->im[0], n, &m);
      t3_color gl = view_light_at(c->x, c->z);
      const float *kb = KIND_BODY[c->kind];
      float d = 0.75f * (1 - 0.6f * a);
      t3_instanced_mesh_set_color_at(kv->im[0], n, (t3_color){ gl.r * kb[0] * d, gl.g * kb[1] * d, gl.b * kb[2] * d });
    }
  }
  for (int k = 0; k < CK_KINDS; k++)
    for (int f = 0; f < V.k[k].nwalk && f < MB_MAXF; f++) {
      done(V.k[k].im[f], cnt[k][f]);
      if (V.k[k].edge[f]) V.k[k].edge[f]->count = cnt[k][f];
    }
  V.st.creeps_drawn = drawn;
}

static void sync_towers(const sim *s, float time) {
  static const float TOP[3] = { 1.0f, 1.25f, 1.5f };
  int nb[TK_KINDS][3] = { { 0 } }, nh[TK_KINDS][3] = { { 0 } }, npad = 0, nbeam = 0;
  bool lit_seen[8] = { false };
  int nhalo = 0;
  for (int k = 0; k < s->m.nslot; k++) {
    float x = mp_wx(&s->m, s->m.slot[k].x), z = mp_wz(&s->m, s->m.slot[k].y);
    const tower *t = &s->tw[k];
    int own = t->alive ? t->owner : sim_slot_owner(s, k);
    const float *pc = PCOL[own];
    t3_color gl = view_light_at(x, z);
    if (V.pad && npad < MP_MAXSLOT) {
      put(V.pad, npad, x, MP_GROUND_H, z, (float)(k % 4) * 1.5707963f, 1);
      t3_instanced_mesh_set_color_at(V.pad, npad, gl);
      if (V.pad_trim) put(V.pad_trim, npad, x, MP_GROUND_H, z, (float)(k % 4) * 1.5707963f, 1), t3_instanced_mesh_set_color_at(V.pad_trim, npad, (t3_color){ lin(pc[0], pc[1], pc[2]).r * 1.8f, lin(pc[0], pc[1], pc[2]).g * 1.8f, lin(pc[0], pc[1], pc[2]).b * 1.8f });
      if (V.pad_glow) {
        float p = t->alive ? 0.4f : 0.9f + 0.3f * cw_sin(time * 2.0f + (float)k);
        put(V.pad_glow, npad, x, MP_GROUND_H, z, (float)(k % 4) * 1.5707963f, 1);
        t3_color pl = lin(pc[0], pc[1], pc[2]);
        t3_instanced_mesh_set_color_at(V.pad_glow, npad, (t3_color){ pl.r * 2 * p, pl.g * 2 * p, pl.b * 2 * p });
      }
      npad++;
    }
    if (!t->alive) { V.lvl_seen[k] = 0; continue; }
    int L = CW_CLAMP(t->level, 1, 3) - 1, kd = t->kind;
    partv *b = &V.base[kd], *h = &V.head[kd];
    int fb = CW_MIN(L, b->n - 1), fh = CW_MIN(L, h->n - 1);
    float grow = t->age < 20 ? 0.3f + 0.7f * (float)t->age / 20.0f : 1.0f; /* rising out of the pad */
    if (t->level > V.lvl_seen[k] && V.lvl_seen[k] > 0) V.up_t[k] = 0; /* an upgrade: it lifts and settles over half a second */
    V.lvl_seen[k] = t->level;
    if (V.up_t[k] < 30) grow *= 1.0f + 0.16f * cw_sin(3.14159265f * (float)V.up_t[k]++ / 30.0f);
    const float *tc = TCOL[kd];
    float pulse = 1.0f;
    /* the bolt's coil and the mortar's mouth charge up before a shot and cool after it: one smooth swell a shot (the
     * control: a step to full at the shot) */
    float since = (float)(TOWER[kd].period[L] - t->cd), charge = 1.0f - cw_smoothstep(0, kd == TK_BOLT ? 16.0f : 22.0f, since);
    charge = CW_MAX(charge, cw_smoothstep(kd == TK_BOLT ? 16.0f : 24.0f, 0, (float)t->cd));
    if (kd == TK_BOLT) pulse = g_strobe_control ? 1.0f + 2.5f * CW_MAX(0.0f, 1.0f - since / 12.0f) + 0.25f * cw_sin(time * 9 + (float)k) : 1.0f + 1.8f * charge + 0.12f * cw_sin(time * 2.2f + (float)k);
    else if (kd == TK_FROST) pulse = 1.0f + 0.4f * cw_sin(time * 2.5f + (float)k);
    else if (kd == TK_BEAM) pulse = t->tgt >= 0 ? 1.4f + 0.8f * (t->beam_k - 1) : 0.8f;
    else pulse = g_strobe_control ? 1.0f + 2.0f * CW_MAX(0.0f, 1.0f - since / 20.0f) : 1.0f + 1.5f * charge;
    t3_color glc = lin(tc[0], tc[1], tc[2]);
    if (t->level >= 3 && t->branch == BR_B) { /* the B branch glows in a second hue: arc white-cyan, blizzard white, prism gold, napalm red-orange */
      static const float B2[TK_KINDS][3] = { { 0.55f, 0.95f, 1.0f }, { 0.9f, 0.97f, 1.0f }, { 1.0f, 0.75f, 0.25f }, { 1.0f, 0.32f, 0.08f } };
      glc = lin(B2[kd][0], B2[kd][1], B2[kd][2]);
    }
    glc = (t3_color){ glc.r * 2.4f * pulse, glc.g * 2.4f * pulse, glc.b * 2.4f * pulse };
    if (fb >= 0 && b->surf[fb] && nb[kd][fb] < MAXT) {
      int n = nb[kd][fb]++;
      put_s(b->surf[fb], n, x, MP_GROUND_H + PAD_H, z, 0, TSC, TSC * grow, TSC);
      t3_instanced_mesh_set_color_at(b->surf[fb], n, (t3_color){ gl.r * V.tint[kd][0].r, gl.g * V.tint[kd][0].g, gl.b * V.tint[kd][0].b });
      if (b->glow[fb]) put_s(b->glow[fb], n, x, MP_GROUND_H + PAD_H, z, 0, TSC, TSC * grow, TSC), t3_instanced_mesh_set_color_at(b->glow[fb], n, glc);
      if (b->trim[fb]) put_s(b->trim[fb], n, x, MP_GROUND_H + PAD_H, z, 0, TSC, TSC * grow, TSC), t3_instanced_mesh_set_color_at(b->trim[fb], n, lin(pc[0], pc[1], pc[2]));
    }
    float yaw = kd == TK_BEAM || kd == TK_MORTAR ? -t->yaw - 1.5707963f : kd == TK_BOLT ? time * 0.8f + (float)k : time * 0.4f + (float)k;
    float hy = MP_GROUND_H + PAD_H + TOP[L] * grow * TSC;
    if (kd == TK_MORTAR) hy -= 0.08f * CW_MAX(0.0f, 1.0f - (float)(TOWER[TK_MORTAR].period[L] - t->cd) / 10.0f); /* the recoil */
    if (fh >= 0 && h->surf[fh] && nh[kd][fh] < MAXT) {
      int n = nh[kd][fh]++;
      put(h->surf[fh], n, x, hy, z, yaw, grow * TSC);
      t3_instanced_mesh_set_color_at(h->surf[fh], n, (t3_color){ gl.r * V.tint[kd][1].r, gl.g * V.tint[kd][1].g, gl.b * V.tint[kd][1].b });
      if (h->glow[fh]) put(h->glow[fh], n, x, hy, z, yaw, grow * TSC), t3_instanced_mesh_set_color_at(h->glow[fh], n, glc);
      if (h->trim[fh]) put(h->trim[fh], n, x, hy, z, yaw, grow * TSC), t3_instanced_mesh_set_color_at(h->trim[fh], n, lin(pc[0], pc[1], pc[2]));
    }
    if (V.halo && t->level >= 2 && nhalo + 3 <= MAXT * 3) { /* its level at a glance: a ring round the base at II; at III a second, and a crown turning over the head in its branch's hue */
      float base = MP_GROUND_H + PAD_H, k2 = 0.55f + 0.45f * cw_smoothstep(0, 30, (float)V.up_t[k]);
      t3_color hc = { glc.r * 0.5f * k2 / pulse, glc.g * 0.5f * k2 / pulse, glc.b * 0.5f * k2 / pulse };
      put_s(V.halo, nhalo, x, base + 0.35f * TSC * grow, z, 0, 0.62f * TSC, 1, 0.62f * TSC), t3_instanced_mesh_set_color_at(V.halo, nhalo++, hc);
      if (t->level >= 3) {
        put_s(V.halo, nhalo, x, base + 0.7f * TSC * grow, z, 0, 0.56f * TSC, 1, 0.56f * TSC), t3_instanced_mesh_set_color_at(V.halo, nhalo++, hc);
        float cy = hy + 0.95f * TSC * grow;
        put_s(V.halo, nhalo, x, cy, z, 0, 0.42f * TSC, 1.6f, 0.42f * TSC), t3_instanced_mesh_set_color_at(V.halo, nhalo++, (t3_color){ hc.r * 1.4f, hc.g * 1.4f, hc.b * 1.4f });
      }
    }
    /* a shadow cast away from the sun (north-west light: south-east of the tower), and the tower's glow on the ground */
    cw_splats_add(V.shadows, (t3_vec3){ x + 0.5f, 0, z + 0.45f }, 2.4f, 1.8f, 0.6f, 0, (t3_color){ 1, 1, 1 }, 0.75f);
    if (kd == TK_FROST) {
      float r = sim_tower_reach(t);
      cw_splats_add(V.glows, (t3_vec3){ x, 0, z }, r * 2, r * 2, time * 0.3f, 0, (t3_color){ 0.25f, 0.65f, 1.0f }, 0.16f + 0.05f * cw_sin(time * 2.5f + (float)k));
    } else
      cw_splats_add(V.glows, (t3_vec3){ x, 0, z }, 2.6f, 2.6f, 0, 0, lin(tc[0], tc[1], tc[2]), 0.35f * pulse);
    cw_splats_add(V.glows, (t3_vec3){ x, 0, z }, 3.2f, 3.2f, 0, 0, lin(pc[0], pc[1], pc[2]), 0.9f); /* a lit disc of the owner's colour under every tower */
    /* the beam: from the emitter to the target, white-hot at its core, wider and hotter as it ramps. It swells in on a
     * new target over a few frames and, when it lets go, fades out where it was (never a step on or off); its shimmer
     * is slow, and its light stays with it (the control: a 7 Hz flicker, on and off at once) */
    if (kd == TK_BEAM) {
      bool on = t->tgt >= 0 && s->e[t->tgt].alive;
      beamv *bv = &V.beam[k];
      if (bv->tgt != (on ? t->tgt : -1)) { /* let go, or moved on: the old beam fades from where it was */
        if (bv->tgt >= 0 && bv->on > 0.02f && !g_strobe_control) bv->ga = bv->a, bv->gb = bv->b, bv->gw = bv->w, bv->g = bv->on, bv->gx = bv->x, bv->gz = bv->z;
        bv->tgt = on ? t->tgt : -1, bv->on = 0;
      }
      float lit = 0;
      if (bv->g > 0.02f && nbeam < MAXT * 4) {
        float f = bv->g;
        put_seg(V.beam_core, nbeam, bv->ga, bv->gb, bv->gw * 0.3f * f);
        t3_instanced_mesh_set_color_at(V.beam_core, nbeam, (t3_color){ 6 * f, 5 * f, 6 * f });
        put_seg(V.beam_glow, nbeam, bv->ga, bv->gb, bv->gw * f);
        t3_instanced_mesh_set_color_at(V.beam_glow, nbeam, (t3_color){ glc.r * 0.45f * f, glc.g * 0.45f * f, glc.b * 0.45f * f });
        nbeam++;
        cw_splats_add(V.glows, (t3_vec3){ bv->gx, 0, bv->gz }, 2.2f, 2.2f, time * 3, 0, lin(tc[0], tc[1], tc[2]), 1.2f * f);
        if (!on) lit = 18 * f, bv->x = bv->gx, bv->z = bv->gz;
        bv->g *= 0.75f;
      } else
        bv->g = 0;
      if (on && nbeam < MAXT * 4) {
        const creep *e = &s->e[t->tgt];
        t3_vec3 a = view_muzzle(s, k), bpt = { e->x, 0.7f, e->y };
        float ramp = (t->beam_k - 1) * 0.5f;
        float fl = g_strobe_control ? 0.85f + 0.15f * cw_sin(time * 47 + (float)k * 3) : 0.95f + 0.05f * cw_sin(time * 3.5f + (float)k * 3);
        float in = g_strobe_control ? 1.0f : cw_smoothstep(0, 8, (float)t->beam_t);
        if (TOWER[TK_BEAM].extra[L]) { /* the pierce: on to the edge of its range */
          float dx = bpt.x - a.x, dz = bpt.z - a.z, l = sqrtf(dx * dx + dz * dz) + 1e-4f, r = TOWER[TK_BEAM].range[L];
          float ext = CW_MAX(r - sqrtf((e->x - t->x) * (e->x - t->x) + (e->y - t->y) * (e->y - t->y)), 0.0f);
          bpt = (t3_vec3){ bpt.x + dx / l * ext, 0.5f, bpt.z + dz / l * ext };
        }
        float wg = (0.16f + 0.14f * ramp) * fl;
        put_seg(V.beam_core, nbeam, a, bpt, (0.05f + 0.05f * ramp) * fl * in);
        t3_instanced_mesh_set_color_at(V.beam_core, nbeam, (t3_color){ (6 + 4 * ramp) * in, (5 + 3 * ramp) * in, (6 + 4 * ramp) * in });
        put_seg(V.beam_glow, nbeam, a, bpt, wg * in);
        t3_instanced_mesh_set_color_at(V.beam_glow, nbeam, (t3_color){ glc.r * 0.45f * in, glc.g * 0.45f * in, glc.b * 0.45f * in });
        nbeam++;
        bv->a = a, bv->b = bpt, bv->w = wg, bv->on = in, bv->x = e->x, bv->z = e->y;
        cw_splats_add(V.glows, (t3_vec3){ e->x, 0, e->y }, 2.2f + ramp, 2.2f + ramp, time * 3, 0, lin(tc[0], tc[1], tc[2]), (1.2f + ramp) * in);
        lit = CW_MAX(lit, (18 + 14 * ramp) * fl * in);
        for (int q = 0; q < 2; q++) { /* the prism's split rays: from the creep it burns on to two more (they swell in with it) */
          int o = t->tgt2[q];
          if (bv->ray[q] != o) bv->ray[q] = o, bv->ray_in[q] = 0;
          bv->ray_in[q] = CW_MIN(bv->ray_in[q] + 0.2f, 1.0f);
          if (o < 0 || !s->e[o].alive || nbeam >= MAXT * 4 - 1) continue;
          float ri = cw_smoothstep(0, 1, bv->ray_in[q]) * cw_smoothstep(0, 8, (float)t->beam_t);
          t3_vec3 c0 = { e->x, 0.7f, e->y }, c1 = { s->e[o].x, 0.6f, s->e[o].y };
          put_seg(V.beam_core, nbeam, c0, c1, 0.035f * fl * ri);
          t3_instanced_mesh_set_color_at(V.beam_core, nbeam, (t3_color){ 5 * ri, 4.5f * ri, 3 * ri });
          put_seg(V.beam_glow, nbeam, c0, c1, 0.11f * fl * ri);
          t3_instanced_mesh_set_color_at(V.beam_glow, nbeam, (t3_color){ 0.9f * ri, 0.55f * ri, 0.25f * ri });
          nbeam++;
        }
      }
      /* its light: the one it holds, or a free one (which swells in with it); given back when the beam has faded */
      int li = -1;
      for (int j = 0; j < 8; j++)
        if (V.beam_light_slot[j] == k) li = j;
      if (lit > 0.3f && li < 0)
        for (int j = 0; j < 8 && li < 0; j++)
          if (V.beam_light_slot[j] < 0 && (g_strobe_control || bv->on < 0.5f)) li = j, V.beam_light_slot[j] = k;
      if (li >= 0) {
        cw_node3d_set_position(V.beam_light[li], (t3_vec3){ bv->x, 1.0f, bv->z });
        cw_node_set(V.beam_light[li], "color", cw_val_color(tc[0], tc[1], tc[2], 1));
        cw_node_set(V.beam_light[li], "energy", cw_val_float(lit));
        lit_seen[li] = true;
        if (lit <= 0.3f) V.beam_light_slot[li] = -1;
      }
    }
  }
  for (int i = 0; i < 8; i++)
    if (!lit_seen[i]) cw_node_set(V.beam_light[i], "energy", cw_val_float(0)), V.beam_light_slot[i] = -1;
  for (int kd = 0; kd < TK_KINDS; kd++)
    for (int l = 0; l < 3; l++) {
      done(V.base[kd].surf[l], nb[kd][l]), done(V.base[kd].glow[l], nb[kd][l]), done(V.base[kd].trim[l], nb[kd][l]);
      done(V.head[kd].surf[l], nh[kd][l]), done(V.head[kd].glow[l], nh[kd][l]), done(V.head[kd].trim[l], nh[kd][l]);
    }
  done(V.pad, npad), done(V.pad_glow, npad), done(V.pad_trim, npad);
  done(V.halo, nhalo);
  done(V.beam_core, nbeam), done(V.beam_glow, nbeam);
  int tw = 0;
  for (int k = 0; k < s->m.nslot; k++) tw += s->tw[k].alive;
  V.st.towers = tw;
}

static void sync_core_gates(const sim *s, float time) {
  float cx = s->core_x, cz = s->core_y;
  { /* the core's health as it shows: eased over half a second, and its throb's phase run on (a throb that quickens as it
     * is hurt, never a jump in its phase or its colour) */
    float want = (float)s->core_hp / (float)CORE_HP;
    if (V.core_hurt <= 0 || s->core_hp == CORE_HP) V.core_hurt = want;
    V.core_hurt += (want - V.core_hurt) * 0.06f;
    V.core_ph += (2.0f + 2.0f * (1 - V.core_hurt)) / 60.0f;
  }
  int f = s->core_hp > CORE_HP * 3 / 4 ? 0 : s->core_hp > CORE_HP / 2 ? 1 : s->core_hp > 0 ? 2 : 3;
  f = CW_MIN(f, V.core_frames - 1);
  for (int k = 0; k < V.core_frames; k++) done(V.core[k], 0), done(V.core_glow[k], 0);
  if (f >= 0 && V.core[f]) {
    float bob = 0.05f * cw_sin(time * 1.3f);
    put(V.core[f], 0, cx, bob, cz, time * 0.15f, 1);
    t3_instanced_mesh_set_color_at(V.core[f], 0, view_light_at(cx, cz));
    done(V.core[f], 1);
    if (V.core_glow[f]) {
      float hurt = V.core_hurt, p = 0.8f + 0.3f * cw_sin(V.core_ph);
      put(V.core_glow[f], 0, cx, bob, cz, time * 0.15f, 1);
      t3_instanced_mesh_set_color_at(V.core_glow[f], 0, (t3_color){ (0.4f + 1.6f * (1 - hurt)) * p, (1.4f * hurt + 0.3f) * p, (2.2f * hurt + 0.3f) * p });
      done(V.core_glow[f], 1);
    }
  }
  float hurt = V.core_hurt;
  t3_color cc = { 0.3f + 0.7f * (1 - hurt), 0.6f * hurt + 0.2f, 1.0f * hurt + 0.2f };
  cw_splats_add(V.glows, (t3_vec3){ cx, 0, cz }, 6, 6, 0, 0, cc, 0.8f + 0.2f * cw_sin(time * 2));
  column(cx, 0.02f, cz, 7, 1.6f, (t3_color){ cc.r * 0.35f, cc.g * 0.35f, cc.b * 0.35f });
  cw_node3d_set_position(V.core_light, (t3_vec3){ cx, 3, cz });
  cw_node_set(V.core_light, "color", cw_val_color(cc.r, cc.g, cc.b, 1));
  cw_node_set(V.core_light, "energy", cw_val_float(22));
  shadow_at(cx, cz, 1.6f, 0.6f);
  for (int g = 0; g < s->m.nspawn && V.portal; g++) {
    float x, z;
    mp_gate_pos(&s->m, g, &x, &z);
    float yaw = mp_gate_side(&s->m, g) ? 1.5707963f : 0; /* the gate faces along its path into the map */
    put(V.portal, g, x, 0, z, yaw, 1);
    t3_instanced_mesh_set_color_at(V.portal, g, view_light_at(x, z));
    bool live = false;
    for (int k = 0; k < MAXGRP; k++) live |= s->grp[k].live && s->grp[k].spawn == g;
    V.gate_k[g] += ((live ? 1.0f : 0.0f) - V.gate_k[g]) * 0.04f; /* a gate wakes and quiets over a second, never at a step */
    float p = 1.0f + 1.2f * V.gate_k[g] + 0.4f * cw_sin(time * 3 + (float)g);
    if (V.portal_glow) put(V.portal_glow, g, x, 0, z, yaw, 1), t3_instanced_mesh_set_color_at(V.portal_glow, g, (t3_color){ 2.0f * p, 0.35f * p, 1.6f * p });
    cw_splats_add(V.glows, (t3_vec3){ x, 0, z }, 4.5f, 4.5f, time, 0, (t3_color){ 1.0f, 0.25f, 0.8f }, 0.6f * p);
    cw_node3d_set_position(V.portal_light[g], (t3_vec3){ x, 2.2f, z });
    cw_node_set(V.portal_light[g], "color", cw_val_color(1, 0.3f, 0.85f, 1));
    cw_node_set(V.portal_light[g], "energy", cw_val_float(18 * p));
  }
  done(V.portal, s->m.nspawn), done(V.portal_glow, s->m.nspawn);
  for (int g = s->m.nspawn; g < MP_MAXSPAWN; g++) cw_node_set(V.portal_light[g], "energy", cw_val_float(0));
}

static void sync_shells(const sim *s, float time) {
  int n = 0;
  for (int k = 0; k < MAXSH && V.shell; k++) {
    const shell *sh = &s->sh[k];
    if (!sh->alive || n >= V.shell->instance_matrix->count) continue;
    float t = (float)sh->t / (float)CW_MAX(sh->T, 1), x = sh->x0 + (sh->tx - sh->x0) * t, z = sh->y0 + (sh->ty - sh->y0) * t;
    float dist = sqrtf((sh->tx - sh->x0) * (sh->tx - sh->x0) + (sh->ty - sh->y0) * (sh->ty - sh->y0));
    float y0 = sh->T > 30 ? MP_GROUND_H + 1.8f : 0.6f, peak = sh->T > 30 ? 3.0f + dist * 0.45f : 1.5f;
    float y = y0 * (1 - t) + 4.0f * peak * t * (1 - t) + 0.4f * t;
    put(V.shell, n, x, y, z, time * 6 + (float)k, sh->T > 30 ? 1.0f : 0.7f);
    t3_instanced_mesh_set_color_at(V.shell, n, (t3_color){ 1, 1, 1 });
    if (V.shell_glow) put(V.shell_glow, n, x, y, z, time * 6 + (float)k, sh->T > 30 ? 1.0f : 0.7f), t3_instanced_mesh_set_color_at(V.shell_glow, n, (t3_color){ 4, 1.8f, 0.4f });
    shadow_at(x, z, 0.3f, 0.5f * (0.4f + 0.6f * t));
    n++;
  }
  done(V.shell, n), done(V.shell_glow, n);
  V.st.shells = n;
}

/* napalm: the burning patches glow on the path, swelling in and dying down (fx.c throws the flames) */
static void sync_fires(const sim *s) {
  for (int k = 0; k < MAXFIRE; k++) {
    const fire *f = &s->fire[k];
    if (!f->alive) continue;
    float a = cw_smoothstep(0, 10, (float)f->t) * cw_smoothstep((float)f->T, (float)f->T - 50, (float)f->t);
    cw_splats_add(V.glows, (t3_vec3){ f->x, 0, f->y }, f->r * 2.2f, f->r * 2.2f, (float)k, 0, (t3_color){ 1.0f, 0.42f, 0.12f }, 1.1f * a);
    shadow_at(f->x, f->y, f->r * 0.8f, 0.35f * a); /* the char it leaves */
  }
}

/* cloud shadows drifting over the map: a few wide soft shadows sailing slowly with the wind (a crossing takes a
 * minute or more), each fading in at the upwind edge and out at the downwind one, so the still map lives and nothing
 * pops or flashes. They lie at the ground's height, over the path and what walks on it too. */
static void sync_clouds(float time) {
  if (V.theme == MP_THEME_CRYSTAL) return; /* (the vale lies under its own glow) */
  float hw = (float)V.m.w * MP_TILE * 0.5f + 10, hh = (float)V.m.h * MP_TILE * 0.5f + 10, span = hw * 2;
  for (int i = 0; i < 5; i++) {
    float sp = 0.55f + 0.25f * h01((uint32_t)i, 11), u = fmodf(time * sp + h01((uint32_t)i, 12) * span, span) / span; /* 0..1 across */
    float x = -hw + u * span, z = -hh + (0.15f + 0.7f * h01((uint32_t)i, 13)) * hh * 2 + (u - 0.5f) * 6;
    float a = cw_smoothstep(0, 0.15f, u) * cw_smoothstep(1, 0.85f, u);
    float l = 16 + 10 * h01((uint32_t)i, 14), w = 11 + 6 * h01((uint32_t)i, 15);
    cw_splats_add(V.shadows, (t3_vec3){ x, MP_GROUND_H + 0.03f, z }, l, w, 0.35f + 0.3f * h01((uint32_t)i, 16), 0, (t3_color){ 1, 1, 1 }, 0.2f * a);
  }
}

static void sync_bolts(void) {
  const float *seg;
  int ns = fx_bolt_segments(&seg), n = 0;
  for (int i = 0; i < ns && n < V.bolt_core->instance_matrix->count; i++) {
    const float *q = seg + i * 7;
    t3_vec3 a = { q[0], q[1], q[2] }, b = { q[3], q[4], q[5] };
    float w = q[6];
    put_seg(V.bolt_core, n, a, b, 0.06f * w);
    t3_instanced_mesh_set_color_at(V.bolt_core, n, (t3_color){ 7 * w, 8 * w, 12 * w });
    put_seg(V.bolt_glow, n, a, b, 0.24f * w);
    t3_instanced_mesh_set_color_at(V.bolt_glow, n, (t3_color){ 0.35f * w, 0.6f * w, 1.6f * w });
    n++;
  }
  done(V.bolt_core, n), done(V.bolt_glow, n);
  V.st.zaps = n;
}

static void sync_cursors(const sim *s, float time, const bool show[MAXP]) {
  int nm = 0;
  for (int i = 0; i < MAXP; i++) {
    const player *p = &s->p[i];
    if (!p->active || p->slot < 0 || !show[i] || g_hide_cursors) continue;
    float x = mp_wx(&s->m, s->m.slot[p->slot].x), z = mp_wz(&s->m, s->m.slot[p->slot].y);
    t3_color pc = lin(PCOL[i][0], PCOL[i][1], PCOL[i][2]);
    float pulse = 1.6f + 0.5f * cw_sin(time * 4 + (float)i);
    ring(x, MP_GROUND_H + 0.06f, z, 1.15f, (t3_color){ pc.r * 3 * pulse, pc.g * 3 * pulse, pc.b * 3 * pulse });
    ring(x, MP_GROUND_H + 0.06f, z, 1.05f, (t3_color){ pc.r * 2 * pulse, pc.g * 2 * pulse, pc.b * 2 * pulse });
    const tower *t = &s->tw[p->slot];
    float dk = g_cursor_k[i];
    if (t->alive && dk > 0.01f) { /* its reach (and the next level's), while the player is choosing */
      float r = sim_tower_reach(t);
      ring(t->x, 0.08f, t->y, r, (t3_color){ pc.r * 0.9f * dk, pc.g * 0.9f * dk, pc.b * 0.9f * dk });
      if (t->level < 3) ring(t->x, 0.08f, t->y, t->level == 2 && t->kind == TK_FROST ? 9.0f : sim_tower_range(t->kind, t->level + 1), (t3_color){ pc.r * 0.3f * dk, pc.g * 0.3f * dk, pc.b * 0.3f * dk });
    }
    if (V.marker && nm < MAXP) {
      float top = t->alive ? MP_GROUND_H + 2.9f + 0.3f * (float)t->level : MP_GROUND_H + 1.6f;
      put(V.marker, nm, x, top + 0.25f * cw_sin(time * 4 + (float)i), z, time * 2, 1);
      t3_instanced_mesh_set_color_at(V.marker, nm++, (t3_color){ pc.r * 2.5f, pc.g * 2.5f, pc.b * 2.5f });
    }
    column(x, MP_GROUND_H, z, 3.5f, 0.9f, (t3_color){ pc.r * 0.4f, pc.g * 0.4f, pc.b * 0.4f });
  }
  done(V.marker, nm);
}

/* the pools' surfaces move: glints of the sky come and go on the water, drifting with the wind; on the lava, bubbles
 * of molten light swell and fade; sparks of light on the crystal pools */
static void sync_pools(float time) {
  if (!V.glint) return;
  bool lava = V.theme == MP_THEME_VOLCANO, crystal = V.theme == MP_THEME_CRYSTAL;
  int n = 0, want = CW_MIN(GLINTS, V.nglint_c / (lava ? 12 : crystal ? 6 : 8));
  static const float SKY[MP_THEMES][3] = { { 0.62f, 0.78f, 0.92f }, { 0.70f, 0.76f, 0.86f }, { 0.70f, 0.86f, 0.95f }, { 0.82f, 0.88f, 0.98f }, { 0, 0, 0 }, { 0, 0, 0 } };
  t3_color sky = lin(SKY[V.theme][0], SKY[V.theme][1], SKY[V.theme][2]);
  for (int i = 0; i < want; i++) {
    float T = (lava ? 4.5f : crystal ? 1.6f : 2.4f) * (0.8f + 0.5f * h01((uint32_t)i, 1)), u = time / T + h01((uint32_t)i, 2);
    uint32_t cyc = (uint32_t)(int)floorf(u);
    float p = u - floorf(u), k = cw_sin(3.14159265f * p);
    const float *c = V.glint_c[hash2((uint32_t)i * 7919u, cyc) % (uint32_t)V.nglint_c];
    float yaw = (lava || crystal ? 6.2831853f : 1.1f) * h01((uint32_t)i, cyc + 5), x = c[0] + 0.5f * p * 0.6f, z = c[1] + 0.5f * p * 0.8f, sz = 0.6f + 0.6f * h01((uint32_t)i, cyc + 9);
    k *= k;
    t3_color col;
    if (lava) put_s(V.glint, n, c[0], MB_POOL_LEVEL + 0.02f, c[1], yaw, 0.35f * sz, 1, 0.35f * sz), col = (t3_color){ 1.1f * k, 0.38f * k, 0.07f * k };
    else if (crystal) put_s(V.glint, n, x, MB_POOL_LEVEL + 0.02f, z, yaw, 0.22f * sz, 1, 0.22f * sz), col = (t3_color){ 0.3f * k, 1.1f * k, 1.2f * k };
    else {
      float a = (0.18f + 0.3f * c[2]) * k;
      put_s(V.glint, n, x, MB_POOL_LEVEL + 0.02f, z, yaw, 0.42f * sz, 1, 0.07f * sz), col = (t3_color){ sky.r * a, sky.g * a, sky.b * a };
    }
    t3_instanced_mesh_set_color_at(V.glint, n++, col);
  }
  done(V.glint, n);
}

void view_sync(const sim *s, float time, const bool show_cursor[MAXP]) {
  if (!V.root.id) return;
  cw_splats_begin(V.shadows);
  cw_splats_begin(V.glows);
  V.nbeam_col = 0, V.nring = 0;
  sync_towers(s, time);
  sync_core_gates(s, time);
  sync_creeps(s, time);
  sync_shells(s, time);
  sync_fires(s);
  sync_clouds(time);
  sync_bolts();
  sync_cursors(s, time, show_cursor);
  sync_pools(time);
  cw_splats_end(V.shadows);
  cw_splats_end(V.glows);
  done(V.column, V.nbeam_col);
  done(V.ring, V.nring);
  { /* development (A/B timing): TOWERS_HIDE bits hide 1 the crowd, 2 the blob shadows, 4 the glows, 16 the crowd's edges */
    static int hide = -1;
    if (hide < 0) hide = getenv("TOWERS_HIDE") ? atoi(getenv("TOWERS_HIDE")) : 0;
    if (hide & 1) for (int k = 0; k < CK_KINDS; k++) for (int f = 0; f < MB_MAXF; f++) { if (V.k[k].im[f]) V.k[k].im[f]->count = 0; if (V.k[k].edge[f]) V.k[k].edge[f]->count = 0; }
    if (hide & 16) for (int k = 0; k < CK_KINDS; k++) for (int f = 0; f < MB_MAXF; f++) if (V.k[k].edge[f]) V.k[k].edge[f]->count = 0;
    if (hide & 2) cw_splats_mesh(V.shadows)->count = 0;
    if (hide & 4) cw_splats_mesh(V.glows)->count = 0;
  }
  cw_splats_begin(V.pools);
  cw_splats_add_lights(V.pools, cw_node_parent(V.root), 0, 0.12f / 3.14159265f);
  cw_splats_end(V.pools);
}
