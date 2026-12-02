/* destructo's landmarks: famous buildings of the world, scaled to the field and built of the game's blocks.
 *
 * The sculptor. A landmark is a shape (a function: what fills a point, which material and paint) sampled on a grid of
 * cells, a course at a time, and laid as masonry: each course runs its bricks along x or z in turn (the courses lock
 * together as a running bond does), and a run of filled cells is split into bricks one to fourteen cells long by a small
 * search that keeps every brick's middle over something it stands on (a cell of the course below, or any block or the
 * ground under it). So a brick may reach a cell out past the course below (a corbel: a dome swelling, a saucer's
 * underside) or bridge a gap (a lintel over an arch, a platform between the legs of a tower), and a cell nothing can
 * hold is left out: whatever a shape asks for, everything laid stands on something.
 *
 * The shapes. Most landmarks are cells made by tools/voxelize.mjs (src/lm_data.c): from an openly licensed 3D model
 * of the landmark (CREDITS names each), or from a shape drawn by hand in tools/landmark-procs.mjs where no good open
 * model exists. A solid landmark keeps a skin of small bricks (the detail the camera sees: windows, arches, strata,
 * domes) over a core of big blocks (k cells by k courses: few bodies, and the core is not counted in the share brought
 * down). Steel lattice, statues, shells and roofs on eaves are welded instead: their cells merged into members (the
 * longest box up each column, then across), each welded to the members it touches, so a frame stands that masonry
 * could not (an Eiffel Tower's legs, a statue's arms, an opera house's vaults); a weld goes when either member breaks.
 * Monoliths (Stonehenge) are single stones. Every level is checked (tools/levelcheck.c): it stands still for a minute
 * alone, nothing floats, and the bot clears it within par. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/math.h"
#include "game.h"
#include "lm_data.h"
#include "opts.h"
#include "box3d/box3d.h"

#define GAP 0.004f
#define VGAP 0.0004f /* courses laid all but touching: a tall stack laid 4 mm a course apart drops a hand span at its top as it settles, and slams */
#define CELL(m, p) ((uint16_t)(((p) << 8) | ((m) + 1)))
#define LMAX 14

static inline float sq(float x) { return x * x; }
static inline t3_vec3 v3(float x, float y, float z) { return (t3_vec3){ x, y, z }; }

typedef uint16_t (*shape_fn)(float x, float y, float z);

typedef struct sculpt {
  shape_fn fn;
  float x0, x1, z0, z1, y0, y1; /* the box sampled */
  float cell, course;           /* cell size across and course height */
  bool long_bricks;             /* a big mass: bricks of four cells cost no more than two (fewer, bigger blocks) */
  bool weld;                    /* steel lattice: every cell laid (each brick is welded to the bricks it touches, weld_blocks), not only those standing on support */
} sculpt;

/* something to stand on just under (x, yb, z): a block or the ground */
static bool under(game *g, float x, float yb, float z, float r) {
  cw_qshape3d q = cw_qshape3d_box(v3(x, yb - 0.012f, z), v3(r, 0.008f, r), (t3_quat){ 0, 0, 0, 1 });
  cw_phys_filter f = cw_phys_filter_all();
  cw_shape3d hit[1];
  return cw_world3d_overlap(g->w, &q, &f, hit, 1) > 0;
}

static int sculpt_run(game *g, const sculpt *s) {
  int nx = (int)ceilf((s->x1 - s->x0) / s->cell), nz = (int)ceilf((s->z1 - s->z0) / s->cell);
  int ny = (int)((s->y1 - s->y0) / s->course + 0.02f); /* never past y1 (the next sculpt may start there) */
  if (nx < 1 || nz < 1 || ny < 1 || nx > 400 || nz > 400) return 0;
  uint16_t *code = malloc(sizeof(uint16_t) * (size_t)(nx * nz));
  uint8_t *sup = malloc((size_t)(nx * nz)), *prev = calloc((size_t)(nx * nz), 1), *now = calloc((size_t)(nx * nz), 1);
  int laid = 0;
  for (int j = 0; j < ny; j++) {
    float yb = s->y0 + j * s->course, yc = yb + s->course * 0.5f;
    for (int i = 0; i < nx; i++)
      for (int k = 0; k < nz; k++) {
        int c = i * nz + k;
        float x = s->x0 + (i + 0.5f) * s->cell, z = s->z0 + (k + 0.5f) * s->cell;
        code[c] = s->fn(x, yc, z);
        sup[c] = code[c] && (s->weld || prev[c] || (j == 0 && s->y0 <= 0.001f) || under(g, x, yb, z, s->cell * 0.3f));
      }
    memset(now, 0, (size_t)(nx * nz));
    bool along_x = (j & 1) == 0;
    int nl = along_x ? nz : nx, n = along_x ? nx : nz;
    for (int l = 0; l < nl; l++) {
#define AT(t) (along_x ? (t) * nz + l : l * nz + (t))
      for (int a = 0; a < n;) {
        uint16_t cc = code[AT(a)];
        if (!cc) { a++; continue; }
        int b = a;
        while (b < n && code[AT(b)] == cc) b++;
        /* the run a..b: the cheapest split into bricks, each standing with its middle over support (or a cell dropped) */
        float best[401];
        int from[401];
        best[a] = 0;
        for (int p = a + 1; p <= b; p++) best[p] = 1e30f, from[p] = -1;
        for (int p = a; p < b; p++) {
          if (best[p] >= 1e29f) continue;
          if (best[p] + 30 < best[p + 1]) best[p + 1] = best[p] + 30, from[p + 1] = -(p + 1) - 1; /* drop cell p */
          int lo = -1, hi = -1;
          for (int q = p + 1; q <= b && q - p <= LMAX; q++) {
            if (sup[AT(q - 1)]) { if (lo < 0) lo = q - 1; hi = q - 1; }
            float mid = (p + q - 1) * 0.5f;
            if (lo < 0 || lo > mid || hi < mid) continue;
            int L = q - p;
            float cost = L == 2 ? 0 : L == 1 ? 1.6f : L == 3 ? 0.5f : L == 4 ? (s->long_bricks ? 0.0f : 1.0f) : 1.5f + 0.3f * (L - 5);
            if (q < b && ((q + l + j) & 1)) cost += 0.35f; /* joints staggered line to line */
            if (best[p] + cost < best[q]) best[q] = best[p] + cost, from[q] = p;
          }
        }
        /* lay the split, from the run's end back */
        for (int q = b; q > a;) {
          int p = from[q];
          if (p < -1) { q = -p - 2; continue; } /* a dropped cell */
          if (p < 0) break;
          int mat = (cc & 0xff) - 1, paint = cc >> 8;
          float c0 = (along_x ? s->x0 : s->z0) + p * s->cell, c1 = (along_x ? s->x0 : s->z0) + q * s->cell;
          float o = (along_x ? s->z0 : s->x0) + (l + 0.5f) * s->cell;
          t3_vec3 ctr = along_x ? v3((c0 + c1) * 0.5f, yc, o) : v3(o, yc, (c0 + c1) * 0.5f);
          float hl = (c1 - c0) * 0.5f - GAP, hw = s->cell * 0.5f - GAP, hh = s->course * 0.5f - VGAP;
          g->paint_now = (uint8_t)paint;
          if (game_add_block(g, mat, ctr, along_x ? v3(hl, hh, hw) : v3(hw, hh, hl), 0) >= 0) {
            laid++;
            for (int t = p; t < q; t++) now[AT(t)] = 1;
          }
          q = p;
        }
        a = b;
      }
#undef AT
    }
    if (getenv("LM_DEBUG")) {
      int f = 0, su = 0, pl = 0;
      for (int c = 0; c < nx * nz; c++) f += code[c] != 0, su += sup[c], pl += now[c];
      fprintf(stderr, "course %d y %.2f: %d filled, %d over support, %d laid\n", j, yb, f, su, pl);
    }
    uint8_t *t = prev;
    prev = now, now = t;
  }
  g->paint_now = P_NONE;
  free(code), free(sup), free(prev), free(now);
  return laid;
}

/* one block, its bottom at yb */
static int blk(game *g, int mat, int paint, float x, float yb, float z, float hx, float hy, float hz) {
  g->paint_now = (uint8_t)paint;
  int i = game_add_block(g, mat, v3(x, yb + hy, z), v3(hx - GAP, hy - VGAP, hz - GAP), 0);
  g->paint_now = P_NONE;
  return i;
}
/* a stack of blocks from y0 to y1, w across, seg tall each, tapering to w1 at the top; returns the top */
static float mast(game *g, int mat, int paint, float x, float z, float y0, float y1, float w0, float w1, float seg) {
  int n = (int)((y1 - y0) / seg + 0.5f);
  if (n < 1) n = 1;
  float h = (y1 - y0) / n;
  for (int i = 0; i < n; i++) {
    float w = w0 + (w1 - w0) * (float)i / (float)(n > 1 ? n - 1 : 1);
    blk(g, mat, paint, x, y0 + i * h, z, w * 0.5f, h * 0.5f, w * 0.5f);
  }
  return y0 + n * h;
}

/* the top of whatever stands highest round (x, z) (a few rays: one may fall between two blocks) */
static float top_at(game *g, float x, float z) {
  cw_phys_filter f = cw_phys_filter_layers(3u);
  float top = 0;
  for (int k = 0; k < 5; k++) {
    float dx = k == 0 ? 0 : (k & 1 ? 0.06f : -0.06f), dz = k == 0 ? 0 : (k & 2 ? 0.06f : -0.06f);
    cw_ray_hit3d h;
    if (cw_world3d_raycast(g->w, v3(x + dx, 80, z + dz), v3(0, -100, 0), &f, &h) && h.point.y + GAP > top) top = h.point.y + GAP;
  }
  return top;
}
bool landmark_crystal(game *g, float x, float z) {
  cw_phys_filter f = cw_phys_filter_layers(3u); /* the ground and the blocks */
  for (int ring = 0; ring < 16; ring++) /* out to 2.9 m: a landmark's flat tops are where its shape puts them */
    for (int a = 0; a < (ring ? 8 : 1); a++) {
      float px = x + (ring ? cw_cos(a * 0.785398f) * ring * 0.18f : 0), pz = z + (ring ? cw_sin(a * 0.785398f) * ring * 0.18f : 0);
      float top = -1e9f, low = 1e9f;
      for (int c = 0; c < 5; c++) {
        float dx = c == 0 ? 0 : (c & 1 ? 0.24f : -0.24f), dz = c == 0 ? 0 : (c & 2 ? 0.24f : -0.24f);
        cw_ray_hit3d h;
        if (!cw_world3d_raycast(g->w, v3(px + dx, 80, pz + dz), v3(0, -100, 0), &f, &h)) { low = -1e9f; break; }
        if (h.point.y > top) top = h.point.y;
        if (h.point.y < low) low = h.point.y;
      }
      if (top - low > 0.03f) continue; /* not flat under it */
      return game_add_target(g, v3(px, top + 0.32f + GAP, pz)) >= 0;
    }
  return false;
}

/* ── a landmark made from a model (tools/voxelize.mjs, src/lm_data.c): its cells laid as masonry. The inside the
 * voxeliser marked as core goes down first as big blocks (k cells by k courses), and the shell of small bricks is
 * laid round and over it, each brick on support as always ── */
static const lm_vox *VX;
static uint8_t *VXG;
static float VX_dx, VX_dy, VX_dz;
static uint8_t vx_at(float x, float y, float z) {
  int i = (int)floorf((x - VX_dx - VX->x0) / VX->cell), j = (int)floorf((y - VX_dy) / VX->course), k = (int)floorf((z - VX_dz - VX->z0) / VX->cell);
  if (i < 0 || j < 0 || k < 0 || i >= VX->nx || j >= VX->ny || k >= VX->nz) return 0;
  return VXG[((size_t)j * VX->nx + i) * VX->nz + k];
}
static uint16_t sh_vox(float x, float y, float z) {
  uint8_t v = vx_at(x, y, z);
  return v == 0 || v >= 254 ? 0 : VX->pal[v - 1];
}
static uint16_t sh_vox_core(float x, float y, float z) { return vx_at(x, y, z) == 255 ? VX->pal[0] : 0; }
static uint16_t sh_vox_core2(float x, float y, float z) { return vx_at(x, y, z) == 254 ? VX->pal[0] : 0; }
/* ── the surface baked into each brick from the model's cells: how enclosed it is (recesses dark, ridges lit), the form's
 * lean toward a fixed light (relief reads where a brick's own faces are all one tone), mineral streaks running down the
 * rock, a drift of warm and cool, and hairline cracks. View-only (block.shade, block.tone); the brick carries them when it falls ── */
static float bk_h(int x, int y, int z, uint32_t s) { return hashf((uint32_t)x * 374761393u ^ (uint32_t)y * 668265263u ^ (uint32_t)z * 2246822519u ^ s * 3266489917u); }
static float bk_noise(float x, float y, float z, uint32_t s) {
  int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
  float fx = x - xi, fy = y - yi, fz = z - zi;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy), fz = fz * fz * (3 - 2 * fz);
  float a = 0;
  for (int c = 0; c < 8; c++) {
    int ox = c & 1, oy = (c >> 1) & 1, oz = c >> 2;
    a += bk_h(xi + ox, yi + oy, zi + oz, s) * (ox ? fx : 1 - fx) * (oy ? fy : 1 - fy) * (oz ? fz : 1 - fz);
  }
  return a;
}
static float bk_fbm(float x, float y, float z, uint32_t s) {
  float v = 0, a = 0.5f;
  for (int i = 0; i < 4; i++) v += a * bk_noise(x, y, z, s + i), x *= 2.03f, y *= 2.03f, z *= 2.03f, a *= 0.5f;
  return v / 0.9375f;
}
static void bake_surface(game *g, const lm_vox *v, int from, float dx, float dy, float dz) {
  const float x0 = dx + v->x0, z0 = dz + v->z0, y0 = dy;
  const int R = (int)cw_clampf(0.4f / v->cell + 0.5f, 1, 3);
  const float L[3] = { -0.42f, 0.58f, 0.7f }, flat = L[2];
  const uint32_t seed = g->L->seed;
  const bool big = v->cell > 0.8f; /* blocks this big (a dam's cliffs) take strata and weather only */
  const float top = fmaxf(1.0f, v->ny * v->course);
  for (int bi = from; bi < g->nb; bi++) {
    block *b = &g->b[bi];
    if (!b->alive || (b->mat != M_STONE && b->mat != M_STEEL)) continue;
    t3_vec3 p = b->home;
    int ci = (int)floorf((p.x - x0) / v->cell), cj = (int)floorf((p.y - y0) / v->course), ck = (int)floorf((p.z - z0) / v->cell);
    float wsum = 0, osum = 0, n[3] = { 0, 0, 0 };
    for (int j = -R; j <= R && !big; j++)
      for (int i = -R; i <= R; i++)
        for (int k = -R; k <= R; k++) {
          int I = ci + i, J = cj + j, K = ck + k;
          if (J < 0) continue; /* the ground under a landmark says nothing of its form */
          bool occ = (I < 0 || K < 0 || I >= v->nx || K >= v->nz || J >= v->ny) ? false : VXG[((size_t)J * v->nx + I) * v->nz + K] != 0;
          float d2 = (float)(i * i + j * j + k * k), w = 1.0f / (1.0f + d2);
          if (d2 == 0) continue; /* the brick itself says nothing of its surroundings */
          wsum += w, osum += w * occ;
          if (!occ) { float il = 1.0f / sqrtf(d2); n[0] += w * i * il, n[1] += w * j * il, n[2] += w * k * il; }
        }
    bool rock = b->paint == P_GRANITE || b->paint == P_GRANITE_WARM || b->paint == P_GRANITE_COOL; /* carved granite takes it all, plain rock and dressed masonry less */
    const float amp = rock ? 1.0f : (b->paint == P_ROCK || b->paint == P_DARK_STONE) ? 0.7f : 1.0f;
    float occ = wsum > 0 ? osum / wsum : 0.5f, nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    float sh = -(occ - 0.5f) * (rock ? (v->cell < 0.3f ? 3.0f : 1.7f) : 1.8f); /* the fine carving (a face) wants its recesses deep; the mountain's big blocks only a little */ /* a recess is over half filled, a ridge under */
    sh = cw_clampf(sh, -0.85f, 0.3f) * amp;
    if (v->cell >= 0.3f) sh = fmaxf(sh, -0.35f);
    if (nl > 0.05f) sh += (rock ? 1.1f : 0.5f * amp) * ((n[0] * L[0] + n[1] * L[1] + n[2] * L[2]) / nl - flat);
    float fx = p.x + 7.7f, fy = p.y, fz = p.z + 3.3f;
    sh += (bk_fbm(fx * 2.4f + fz * 1.2f, fy * 0.5f, fz * 0.9f, seed) - 0.5f) * 0.4f * amp; /* streaks that run down */
    sh += (bk_fbm(fx * 7.0f, fy * 7.0f, fz * 7.0f, seed + 11) - 0.5f) * 0.16f * amp;    /* a grain finer than the courses */
    float cr = bk_fbm(fx * 3.3f + fz * 1.4f, fy * 2.6f - fx * 0.7f, fz * 1.1f, seed + 29);
    if (rock && fabsf(cr - 0.5f) < 0.014f) sh -= 0.6f;                                          /* a crack */
    float tn = (bk_fbm(fx * 0.7f, fy * 0.8f, fz * 0.7f, seed + 41) - 0.5f) * 2.2f * amp;
    if (!rock) { /* dressed masonry, strata and steel: what reads from 20 m is the weather by height, long stains, coursing and strata, not grain */
      float ht = cw_clampf((p.y - y0) / top, 0, 1);
      sh -= (bk_fbm(fx * 1.1f, fy * 0.9f, fz * 1.1f, seed + 5) - 0.5f) * 0.3f * amp; /* the fine grain of the rock noise is not wanted here: keep the larger drift */
      sh += -0.3f * (1 - ht) * (1 - ht) + 0.12f * ht;                                 /* grime gathers at the foot, the top stays clean */
      float st = bk_fbm(fx * 3.6f, fy * 0.22f, fz * 3.6f, seed + 17);                /* long stains running down the face */
      sh -= 0.5f * cw_smoothstep(0.56f, 0.78f, st);
      sh += (((int)floorf((p.y - y0) / 0.6f) & 1) ? 0.07f : -0.07f);                  /* courses, light and dark by turns */
      if (big) sh += 0.32f * sinf(p.y * 2.2f + 6.0f * (bk_fbm(fx * 0.3f, fy * 0.2f, fz * 0.3f, seed + 9) - 0.5f)) ; /* strata */
      tn = (0.5f - ht) * 1.3f + (bk_fbm(fx * 0.5f, fy * 1.4f, fz * 0.5f, seed + 41) - 0.5f) * 1.2f;
      if (b->mat == M_STEEL) tn = cw_smoothstep(0.5f, 0.75f, bk_fbm(fx * 2.0f, fy * 0.5f, fz * 2.0f, seed + 23)) * 1.6f - 0.4f + 0.5f * (1 - ht); /* rust: runs from the joints, thickest low down */
    }
    b->shade = (int8_t)(cw_clampf(sh, -1, 1) * 127.0f), b->tone = (int8_t)(cw_clampf(tn, -1, 1) * 127.0f), b->baked = 1;
  }
}

/* steel lattice: each brick from..to is bonded to the others of from..to it touches: the bonded members are one rigid
 * chunk (chunks.c), held up by the support graph and by nothing else (no joint: a joint is a soft constraint). */
static void weld_blocks(game *g, int from, int to) {
  cw_phys_filter f = cw_phys_filter_layers(2u);
  for (int i = from; i < to; i++) {
    const block *a = &g->b[i];
    if (!a->alive || a->target >= 0) continue; /* a crystal is never welded in */
    cw_xform3 xa = game_block_xform(g, i);
    cw_qshape3d q = cw_qshape3d_box(xa.p, v3(a->half.x + 0.012f, a->half.y + 0.006f, a->half.z + 0.012f), xa.q);
    cw_shape3d hit[64];
    int n = cw_world3d_overlap(g->w, &q, &f, hit, 64);
    for (int h = 0; h < n; h++) {
      int j = game_block_of_shape(hit[h]);
      if (j <= i || j >= to || !g->b[j].alive || g->b[j].target >= 0) continue;
      game_weld(g, i, j);
    }
  }
}

/* a bond between blocks i and j (their members stay one chunk), recorded in game.weld */
void game_weld(game *g, int i, int j) {
  if (g->nweld == g->weld_cap) {
    g->weld_cap = g->weld_cap ? g->weld_cap * 2 : 4096;
    g->weld = realloc(g->weld, (size_t)g->weld_cap * sizeof *g->weld);
  }
  g->weld[g->nweld++] = (struct weld_pair){ (uint16_t)i, (uint16_t)j };
}

/* the blocks laid since `from` turned yaw about the vertical through (cx, cz): a landmark set on the field at the
 * angle its default view wants (the grid stays square to the model, so its walls are clean and its members long) */
static void turn_blocks(game *g, int from, float cx, float cz, float yaw) {
  if (yaw == 0) return;
  float s, c;
  cw_sincos(yaw, &s, &c);
  float hs, hc;
  cw_sincos(yaw * 0.5f, &hs, &hc);
  for (int i = from; i < g->nb; i++) {
    block *b = &g->b[i];
    if (!b->alive) continue;
    cw_xform3 x = game_block_xform(g, i);
    float px = x.p.x - cx, pz = x.p.z - cz;
    x.p.x = cx + px * c + pz * s, x.p.z = cz - px * s + pz * c;
    x.q = (t3_quat){ 0, hs, 0, hc };
    cw_body3d_set_transform(g->ch[b->chunk].body, x);
    b->home = x.p;
  }
}
/* ── crystals housed in a model: each crystal goes into a pocket inside the landmark's cells (a hollow inside it, or
 * cells carved out of its mass), near the spot it is given, with the landmark all round it: whichever way a shot comes
 * at it (16 bearings, from 50 degrees below to straight up) it meets HOUSE_WALL of the landmark's cells first, or the
 * ground. The crystal is laid before the bricks, so the bricks over a carved pocket stand on it. Reaching one means
 * breaking the landmark open (bot_exposed, the levels gate's housed check, measures it in the world) ── */
#define HOUSE_MAX 4
#define HOUSE_REACH 5.0f /* m: how far from its spot a crystal's pocket may be */
#define HOUSE_APART 1.0f /* m: two crystals of a model at least this far apart */
static struct { int n; float x[HOUSE_MAX], z[HOUSE_MAX]; } HS; /* the spots asked for the next model laid (model frame) */
static bool HS_ok[HOUSE_MAX];                                 /* which of them the last model housed */
static bool house_old(void) { return opt_on("CRYSTALS_ON_TOP"); } /* the levels gate's control: crystals on top, as they were */
static void house_ask(const float (*spot)[2], int n, float ox, float oz) {
  HS.n = 0;
  memset(HS_ok, 0, sizeof HS_ok);
  if (house_old()) return;
  for (int t = 0; t < n && t < HOUSE_MAX; t++) HS.x[HS.n] = spot[t][0] - ox, HS.z[HS.n] = spot[t][1] - oz, HS.n++;
}
static inline bool hs_full(const lm_vox *v, int i, int j, int k) {
  if (i < 0 || k < 0 || i >= v->nx || k >= v->nz || j >= v->ny) return false;
  if (j < 0) return true; /* the ground */
  return VXG[((size_t)j * v->nx + i) * v->nz + k] != 0;
}
/* how much of the landmark a shot from direction d (unit, m) meets before the pocket centred at c (grid metres):
 * metres of cells, 99 for the ground, 0 when it is open; the pocket's own cells are not counted */
static float hs_ray(const lm_vox *v, float cx, float cy, float cz, float dx, float dy, float dz, int i0, int j0, int k0, int n, int m) {
  float step = 0.5f * fminf(v->cell, v->course), th = 0;
  for (float s = step; s < 80; s += step) {
    float x = cx + dx * s, y = cy + dy * s, z = cz + dz * s;
    int i = (int)floorf(x / v->cell), j = (int)floorf(y / v->course), k = (int)floorf(z / v->cell);
    if (y < 0) return 99;
    if (i < 0 || k < 0 || i >= v->nx || k >= v->nz || j >= v->ny) return th;
    if (i >= i0 && i < i0 + n && j >= j0 && j < j0 + m && k >= k0 && k < k0 + n) continue;
    if (VXG[((size_t)j * v->nx + i) * v->nz + k]) th += step;
  }
  return th;
}
static float hs_enclosed(const lm_vox *v, int i0, int j0, int k0, int n, int m, float need) {
  float cx = (i0 + n * 0.5f) * v->cell, cy = (j0 + m * 0.5f) * v->course, cz = (k0 + n * 0.5f) * v->cell, worst = 99;
  static const float EL[] = { 1.5708f, 0.6f, 0.3f, 0, -0.3f, -0.6f, -0.87f };
  for (int e = 0; e < (int)(sizeof EL / sizeof EL[0]); e++) {
    float se = sinf(EL[e]), ce = cosf(EL[e]);
    for (int a = 0; a < (e == 0 ? 1 : 16); a++) {
      float az = a * 0.3926991f;
      float th = hs_ray(v, cx, cy, cz, ce * cosf(az), se, ce * sinf(az), i0, j0, k0, n, m);
      if (th < worst) worst = th;
      if (worst < need) return worst;
    }
  }
  return worst;
}
/* the floor a crystal in a hollow tower stands on: the empty cells of course j round (i, k), wall to wall (a flood
 * that must not reach the grid's edge, at most HS_FLMAX cells); their count (0: open), the wall's value in *val */
#define HS_FLMAX 3000
static struct { int i0, j0, k0, n, m; } HS_tk[HOUSE_MAX]; /* the crystals this model holds so far: a floor laid later runs round them, not through them */
static int HS_ntk;
static bool hs_in_tk(int i, int j, int k) {
  for (int q = 0; q < HS_ntk; q++)
    if (i >= HS_tk[q].i0 && i < HS_tk[q].i0 + HS_tk[q].n && j >= HS_tk[q].j0 && j < HS_tk[q].j0 + HS_tk[q].m && k >= HS_tk[q].k0 && k < HS_tk[q].k0 + HS_tk[q].n) return true;
  return false;
}
static int HS_fl[HS_FLMAX];
static int hs_floor(const lm_vox *v, int i, int j, int k, uint8_t *val) {
  const int NX = v->nx, NZ = v->nz;
  static uint8_t *seen;
  static size_t seen_n;
  if (seen_n < (size_t)NX * NZ) free(seen), seen_n = (size_t)NX * NZ, seen = malloc(seen_n);
  memset(seen, 0, (size_t)NX * NZ);
  int n = 0, head = 0;
  *val = 0;
  if (VXG[((size_t)j * NX + i) * NZ + k] || hs_in_tk(i, j, k)) return 0;
  HS_fl[n++] = i * NZ + k, seen[i * NZ + k] = 1;
  while (head < n) {
    int c = HS_fl[head++], ci = c / NZ, ck = c % NZ;
    static const int DI[4] = { 1, -1, 0, 0 }, DK[4] = { 0, 0, 1, -1 };
    for (int d = 0; d < 4; d++) {
      int a = ci + DI[d], b = ck + DK[d];
      if (a < 0 || b < 0 || a >= NX || b >= NZ) return 0; /* out to the edge: not inside */
      uint8_t q = VXG[((size_t)j * NX + a) * NZ + b];
      if (q) { if (!*val && q < 254) *val = q; continue; }
      if (seen[a * NZ + b] || hs_in_tk(a, j, b)) continue;
      if (n >= HS_FLMAX) return 0;
      seen[a * NZ + b] = 1, HS_fl[n++] = a * NZ + b;
    }
  }
  return *val ? n : 0;
}
typedef struct { int i0, j0, k0; float d2; } hs_cand;
static int hs_cmp(const void *a, const void *b) { float x = ((const hs_cand *)a)->d2, y = ((const hs_cand *)b)->d2; return x < y ? -1 : x > y; }
typedef struct { int i0, j0, k0, n, m; } hs_pocket;
/* the pockets as the search below found them, baked (the search takes seconds on the big models: a level's build must
 * not). A spot not here is searched for at build time and its line printed under HOUSE_DEBUG=1, to bake */
typedef struct { const lm_vox *v; float x, z; hs_pocket p; } hs_baked;
#include "house_baked.h"
/* a pocket p can hold a crystal: all hollow or all mass, standing on the landmark or the ground (in a hollow tower: on a
 * floor laid across it, *nfl cells), apart from those taken; -1 no, else 1 when its cells are mass (carved) */
static int hs_fits(const lm_vox *v, hs_pocket p, float (*taken)[3], int ntaken, int *nfl, uint8_t *fl_val) {
  const int NX = v->nx, NZ = v->nz;
  int full = 0;
  *nfl = 0;
  for (int q = 0; q < ntaken; q++) { /* two crystals at least HOUSE_APART from each other (a hollow pocket is not carved: it stays free) */
    float ex = (p.i0 + p.n * 0.5f) * v->cell - taken[q][0], ey = (p.j0 + p.m * 0.5f) * v->course - taken[q][1], ez = (p.k0 + p.n * 0.5f) * v->cell - taken[q][2];
    if (ex * ex + ey * ey + ez * ez < HOUSE_APART * HOUSE_APART) return -1;
  }
  for (int j = p.j0; j < p.j0 + p.m; j++)
    for (int i = p.i0; i < p.i0 + p.n; i++)
      for (int k = p.k0; k < p.k0 + p.n; k++) full += VXG[((size_t)j * NX + i) * NZ + k] != 0;
  if (full != 0 && full != p.n * p.n * p.m) return -1; /* all hollow or all mass */
  bool floor = true; /* it stands on the landmark or the ground */
  for (int i = p.i0; i < p.i0 + p.n && floor; i++)
    for (int k = p.k0; k < p.k0 + p.n && floor; k++) floor = hs_full(v, i, p.j0 - 1, k);
  if (!floor) {
    if (full || !v->weld || p.j0 == 0) return -1;
    *nfl = hs_floor(v, p.i0, p.j0 - 1, p.k0, fl_val); /* inside a hollow tower: a floor across it, wall to wall, under the crystal */
    if (*nfl <= 0) return -1;
  }
  return full ? 1 : 0;
}
/* the nearest pocket to where spot t's crystal stood (on top of the model there, or on the ground), as enclosed as
 * the model allows: a wall of 0.4 m, else 0.2, else any; the biggest crystal of three sizes that fits */
static bool hs_search(const lm_vox *v, int t, float (*taken)[3], int ntaken, hs_pocket *out) {
  const int NX = v->nx, NY = v->ny, NZ = v->nz;
  float sx = HS.x[t] - v->x0, sz = HS.z[t] - v->z0; /* grid metres */
  int si = (int)floorf(sx / v->cell), sk = (int)floorf(sz / v->cell), top = 0;
  for (int j = NY - 1; j >= 0 && si >= 0 && sk >= 0 && si < NX && sk < NZ; j--) if (VXG[((size_t)j * NX + si) * NZ + sk]) { top = j + 1; break; }
  float sy = top * v->course;
  static const float NEED[] = { 0.4f, 0.2f, 0.06f }, SIZE[][2] = { { 0.44f, 0.64f }, { 0.34f, 0.48f }, { 0.26f, 0.36f } };
  for (int pass = 0; pass < 9; pass++) {
    float need = NEED[pass / 3];
    int n = (int)fmaxf(1, roundf(SIZE[pass % 3][0] / v->cell)), m = (int)fmaxf(1, roundf(SIZE[pass % 3][1] / v->course));
    int st = n > 1 ? n / 2 : 1, sj = m > 1 ? m / 2 : 1, R = (int)ceilf(HOUSE_REACH / v->cell);
    int nc = 0, cap = (2 * R / st + 2) * (2 * R / st + 2) * (NY / sj + 2);
    hs_cand *cs = malloc(sizeof *cs * (size_t)cap);
    for (int i0 = si - R; i0 <= si + R; i0 += st)
      for (int k0 = sk - R; k0 <= sk + R; k0 += st) {
        if (i0 < 0 || k0 < 0 || i0 + n > NX || k0 + n > NZ) continue;
        for (int j0 = 0; j0 + m <= NY && nc < cap; j0 += sj) {
          float ex = (i0 + n * 0.5f) * v->cell - sx, ey = (j0 + m * 0.5f) * v->course - sy, ez = (k0 + n * 0.5f) * v->cell - sz;
          cs[nc++] = (hs_cand){ i0, j0, k0, ex * ex + ey * ey + ez * ez };
        }
      }
    qsort(cs, (size_t)nc, sizeof *cs, hs_cmp);
    for (int c = 0; c < nc; c++) {
      hs_pocket p = { cs[c].i0, cs[c].j0, cs[c].k0, n, m };
      int nfl;
      uint8_t fv;
      if (hs_fits(v, p, taken, ntaken, &nfl, &fv) < 0) continue;
      if (hs_enclosed(v, p.i0, p.j0, p.k0, n, m, need) < need) continue;
      *out = p;
      free(cs);
      return true;
    }
    free(cs);
  }
  return false;
}
/* the pockets for the spots asked, carved and filled, the crystals laid (model frame: the grid's middle at dx, dz) */
static void house_crystals(game *g, const lm_vox *v, float dx, float dy, float dz) {
  memset(HS_ok, 0, sizeof HS_ok);
  HS_ntk = 0;
  const int NX = v->nx, NY = v->ny, NZ = v->nz;
  float taken[HOUSE_MAX][3];
  int ntaken = 0;
#define HI(i, j, k) (((size_t)(j) * NX + (i)) * NZ + (k))
  for (int t = 0; t < HS.n; t++) {
    hs_pocket p;
    bool found = false;
    for (size_t b = 0; b < sizeof HS_BAKED / sizeof HS_BAKED[0] && !found; b++)
      if (HS_BAKED[b].v == v && fabsf(HS_BAKED[b].x - HS.x[t]) < 0.005f && fabsf(HS_BAKED[b].z - HS.z[t]) < 0.005f) p = HS_BAKED[b].p, found = true;
    int nfl = 0, full = -1;
    uint8_t fl_val = 0;
    if (found) full = hs_fits(v, p, taken, ntaken, &nfl, &fl_val);
    if (!found || full < 0) {
      if (!hs_search(v, t, taken, ntaken, &p)) {
        if (opt_on("HOUSE_DEBUG")) fprintf(stderr, "house: spot %d (%.2f, %.2f): NO POCKET\n", t, HS.x[t], HS.z[t]);
        continue;
      }
      full = hs_fits(v, p, taken, ntaken, &nfl, &fl_val);
      for (int q = 0; q < (int)(sizeof LMV_NAMES / sizeof LMV_NAMES[0]); q++)
        if (LMV_NAMES[q].v == v && opt_on("HOUSE_DEBUG")) fprintf(stderr, "bake:  { &LMV_%s, %.2ff, %.2ff, { %d, %d, %d, %d, %d } },\n", LMV_NAMES[q].name, HS.x[t], HS.z[t], p.i0, p.j0, p.k0, p.n, p.m);
    }
    const int n = p.n, m = p.m, i0 = p.i0, j0 = p.j0, k0 = p.k0;
    if (nfl > 0) for (int q = 0; q < nfl; q++) VXG[HI(HS_fl[q] / NZ, j0 - 1, HS_fl[q] % NZ)] = fl_val; /* (welded to the walls it meets) */
    /* carve: the pocket's cells, and a core over it laid as bricks instead (its blocks are laid first, before the
     * crystal could hold them up) */
    if (full == 1) {
      for (int j = j0; j < j0 + m; j++)
        for (int i = i0; i < i0 + n; i++)
          for (int k = k0; k < k0 + n; k++) VXG[HI(i, j, k)] = 0;
      if (v->core > 1) {
        int K = v->core;
        for (int gi = i0 / K * K; gi < i0 + n; gi += K)
          for (int gk = k0 / K * K; gk < k0 + n; gk += K)
            for (int gj = j0 / K * K; gj < NY; gj += K)
              for (int j = gj; j < gj + K && j < NY; j++)
                for (int i = gi; i < gi + K && i < NX; i++)
                  for (int k = gk; k < gk + K && k < NZ; k++) if (VXG[HI(i, j, k)] >= 254) VXG[HI(i, j, k)] = 1;
      }
    }
    t3_vec3 at = v3(dx + v->x0 + (i0 + n * 0.5f) * v->cell, dy + (j0 + m * 0.5f) * v->course, dz + v->z0 + (k0 + n * 0.5f) * v->cell);
    if (game_add_target_box(g, at, v3(n * v->cell * 0.5f - GAP, m * v->course * 0.5f - VGAP, n * v->cell * 0.5f - GAP)) >= 0) {
      HS_ok[t] = true;
      HS_tk[HS_ntk].i0 = i0, HS_tk[HS_ntk].j0 = j0, HS_tk[HS_ntk].k0 = k0, HS_tk[HS_ntk].n = n, HS_tk[HS_ntk].m = m, HS_ntk++;
      taken[ntaken][0] = (i0 + n * 0.5f) * v->cell, taken[ntaken][1] = (j0 + m * 0.5f) * v->course, taken[ntaken][2] = (k0 + n * 0.5f) * v->cell, ntaken++;
    }
    if (opt_on("HOUSE_DEBUG")) fprintf(stderr, "house: spot %d (%.2f, %.2f) -> pocket %s%s at %.2f %.2f %.2f, %dx%dx%d cells, wall %.2f m\n", t, HS.x[t], HS.z[t], full ? "carved" : "hollow", nfl ? " on a floor" : "", at.x, at.y, at.z, n, m, n, hs_enclosed(v, i0, j0, k0, n, m, -1));
  }
#undef HI
  HS.n = 0;
}

/* the spots the model could not house (and every spot under the control): a crystal on top there, as before */
static void house_rest(game *g, const float (*spot)[2], int n, float yaw) {
  float s, c;
  cw_sincos(yaw, &s, &c);
  for (int t = 0; t < n; t++) if (t >= HOUSE_MAX || !HS_ok[t]) landmark_crystal(g, spot[t][0] * c + spot[t][1] * s, -spot[t][0] * s + spot[t][1] * c);
}

/* the model's cells, the grid's middle at (dx, dz), its foot at dy, the whole turned yaw about that middle; returns the
 * blocks laid */
static int build_vox_turned(game *g, const lm_vox *v, float dx, float dy, float dz, float yaw) {
  size_t n = (size_t)v->nx * v->ny * v->nz, c = 0;
  int from0 = g->nb;
  VXG = malloc(n);
  for (int r = 0; r < v->nruns && c < n; r++) {
    uint8_t val = v->runs[2 * r], cnt = v->runs[2 * r + 1];
    for (int t = 0; t < cnt && c < n; t++) VXG[c++] = val;
  }
  VX = v, VX_dx = dx, VX_dy = dy, VX_dz = dz;
  int tgt0 = g->ntgt;
  if (HS.n) house_crystals(g, v, dx, dy, dz); /* the crystals asked for, laid first in their pockets */
  float x0 = dx + v->x0, z0 = dz + v->z0, x1 = x0 + v->nx * v->cell, z1 = z0 + v->nz * v->cell, y0 = dy, y1 = dy + v->ny * v->course;
  int laid = 0;
  if (v->core > 1) {
    int cf = g->nb;
    sculpt k = { sh_vox_core, x0, x1, z0, z1, y0, y1, v->cell * v->core, v->course * v->core, true, v->bond != 0 };
    laid += sculpt_run(g, &k);
    if (v->core >= 4) {
      sculpt k2 = { sh_vox_core2, x0, x1, z0, z1, y0, y1, v->cell * (v->core / 2), v->course * (v->core / 2), true, v->bond != 0 };
      laid += sculpt_run(g, &k2);
    }
    for (int i = cf; i < g->nb; i++) g->b[i].tag = 2; /* the core: not counted in the share brought down */
  }
  if (v->weld) { /* a welded lattice: its cells as members, each the longest box of one paint up the column, then as wide
                  * as that holds (a member is a body, however many cells: fewer, longer joints keep the frame stiff) */
    int from = g->nb, NX = v->nx, NY = v->ny, NZ = v->nz;
#define VI(i, j, k) (((size_t)(j) * NX + (i)) * NZ + (k))
    uint8_t *used = calloc(n, 1);
    for (int j = 0; j < NY; j++)
      for (int i = 0; i < NX; i++)
        for (int k = 0; k < NZ; k++) {
          uint8_t c0 = VXG[VI(i, j, k)];
          if (!c0 || c0 >= 254 || used[VI(i, j, k)]) continue;
          int h = 1, w = 1, d = 1;
          while (j + h < NY && h < v->mh && VXG[VI(i, j + h, k)] == c0 && !used[VI(i, j + h, k)]) h++;
          for (bool grow = true; grow && i + w < NX && w < v->mw;) {
            for (int t = 0; t < h && grow; t++) grow = VXG[VI(i + w, j + t, k)] == c0 && !used[VI(i + w, j + t, k)];
            if (grow) w++;
          }
          for (bool grow = true; grow && k + d < NZ && d < v->mw;) {
            for (int t = 0; t < h && grow; t++)
              for (int s2 = 0; s2 < w && grow; s2++) grow = VXG[VI(i + s2, j + t, k + d)] == c0 && !used[VI(i + s2, j + t, k + d)];
            if (grow) d++;
          }
          for (int t = 0; t < h; t++)
            for (int s2 = 0; s2 < w; s2++)
              for (int u = 0; u < d; u++) used[VI(i + s2, j + t, k + u)] = 1;
          uint16_t cc = v->pal[c0 - 1];
          if (blk(g, (cc & 0xff) - 1, cc >> 8, x0 + (i + w * 0.5f) * v->cell, y0 + j * v->course, z0 + (k + d * 0.5f) * v->cell,
                  w * v->cell * 0.5f, h * v->course * 0.5f, d * v->cell * 0.5f) >= 0)
            laid++;
        }
#undef VI
    free(used);
    bake_surface(g, v, from, dx, dy, dz);
    turn_blocks(g, from0, dx, dz, yaw);
    weld_blocks(g, from, g->nb);
  } else {
    sculpt s = { sh_vox, x0, x1, z0, z1, y0, y1, v->cell, v->course, false, v->bond != 0 };
    laid += sculpt_run(g, &s);
    bake_surface(g, v, from0, dx, dy, dz);
    if (v->bond) weld_blocks(g, from0, g->nb); /* the part's bricks bonded to those they touch: a piece that breaks where it is hit */
    turn_blocks(g, from0, dx, dz, yaw);
  }
  for (int t = tgt0; t < g->ntgt; t++) if (g->tgt[t].blk >= 0) g->tgt[t].home = g->b[g->tgt[t].blk].home; /* (turned with the model) */
  free(VXG), VXG = NULL;
  return laid;
}
static int build_vox(game *g, const lm_vox *v, float dx, float dy, float dz) { return build_vox_turned(g, v, dx, dy, dz, 0); }

#define WT_T 0.78f /* Willis Tower: a tube's width (its antennas stand on the middle two) */

/* one block turned yaw about y, its bottom at yb */
static int blk_yaw(game *g, int mat, int paint, float x, float yb, float z, float hx, float hy, float hz, float yaw) {
  g->paint_now = (uint8_t)paint;
  int i = game_add_block(g, mat, v3(x, yb + hy, z), v3(hx - GAP, hy - VGAP, hz - GAP), yaw);
  g->paint_now = P_NONE;
  return i;
}

/* ── Stonehenge: the sarsen circle of uprights capped by a ring of lintels, part fallen; inside it the horseshoe of
 * five great trilithons rising to the back, the bluestones and the altar stone. Monoliths, as they are: each stone
 * one block (its upper part a second, a little narrower: the stones taper and are dressed at the top) ── */
#define SH_R 7.6f
static void sarsen(game *g, float a, float r, float h, float w, float t, int paint) {
  float x = cw_sin(a) * r, z = cw_cos(a) * r;
  float lo = h * 0.62f;
  blk_yaw(g, M_STONE, paint, x, 0, z, w * 0.5f, lo * 0.5f, t * 0.5f, a);
  blk_yaw(g, M_STONE, paint, x, lo, z, w * 0.44f, (h - lo) * 0.5f, t * 0.46f, a);
}
/* a trilithon's leg with a crystal sealed inside it (Stonehenge's stones are monoliths, with no inside to house one):
 * the leg's lower part laid as a foot, four slabs round a hollow and a cap over it, the same stone outside; the crystal
 * stands on the foot in the hollow, the slabs a hand thick all round it. Breaking the stone is the way to it */
static bool sealed_leg(game *g, float x, float z, float hx, float hgt, float hz, float a) {
  const float FOOT = 0.4f, HC = 0.19f, HY = 0.2f, CR = 0.12f; /* the hollow's half width and half height, the crystal's half width */
  float ca = cw_cos(a), sa = cw_sin(a);
#define LEG_AT(u, w, yb) x + (u) * ca + (w) * sa, yb, z - (u) * sa + (w) * ca
  blk_yaw(g, M_STONE, P_SARSEN, x, 0, z, hx, FOOT * 0.5f, hz, a);
  float wy = FOOT, wall = HC + (hz - HC) * 0.5f, end = HC + (hx - HC) * 0.5f;
  blk_yaw(g, M_STONE, P_SARSEN, LEG_AT(0, wall, wy), hx, HY, (hz - HC) * 0.5f, a);
  blk_yaw(g, M_STONE, P_SARSEN, LEG_AT(0, -wall, wy), hx, HY, (hz - HC) * 0.5f, a);
  blk_yaw(g, M_STONE, P_SARSEN, LEG_AT(end, 0, wy), (hx - HC) * 0.5f, HY, HC, a);
  blk_yaw(g, M_STONE, P_SARSEN, LEG_AT(-end, 0, wy), (hx - HC) * 0.5f, HY, HC, a);
  blk_yaw(g, M_STONE, P_SARSEN, x, wy + 2 * HY, z, hx, (hgt - wy - 2 * HY) * 0.5f, hz, a);
#undef LEG_AT
  return game_add_target_box(g, v3(x, wy + HY - 0.02f, z), v3(CR, HY - 0.02f, CR)) >= 0; /* on the foot, a hair under the cap */
}
static void build_stonehenge(game *g, const level_def *L) {
  int sealed = 0, want = house_old() ? 0 : (L->targets < 2 ? L->targets : 2); /* the crystals sealed in the legs of the two side trilithons at the back */
  const float step = 6.2831853f / 30;
  /* the circle: the stones that still stand (stone 0 faces the launcher), and the runs of lintels on them */
  static const uint8_t stands[30] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1, 1 };
  static const uint8_t lintel[30] = { 1, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 1, 1 }; /* on i and i + 1 */
  const float H = 2.2f;
  for (int i = 0; i < 30; i++) {
    float a = i * step;
    uint32_t hsh = hash32((uint32_t)i * 977u + 13u);
    float wob = 0.9f + 0.2f * hashf(hsh);
    bool capped = lintel[i] || lintel[(i + 29) % 30]; /* an upright under a lintel is dressed to the ring's height (a lintel on two uprights of different heights tips off) */
    if (stands[i]) sarsen(g, a, SH_R, capped ? H : H * (0.97f + 0.06f * hashf(hsh >> 3)), 0.86f * wob, 0.5f, P_SARSEN);
    else if ((hsh & 3) == 0) { /* fallen: lying in the grass beside its socket */
      float x = cw_sin(a) * (SH_R + 0.9f), z = cw_cos(a) * (SH_R + 0.9f);
      blk_yaw(g, M_STONE, P_SARSEN, x, 0, z, 0.42f, 0.24f, 0.78f, a + 0.3f);
    }
  }
  for (int i = 0; i < 30; i++) {
    if (!lintel[i] || !stands[i] || !stands[(i + 1) % 30]) continue;
    float a = (i + 0.5f) * step, r = SH_R * cw_cos(step * 0.5f);
    blk_yaw(g, M_STONE, P_SARSEN, cw_sin(a) * r, H, cw_cos(a) * r, SH_R * cw_sin(step * 0.5f) - 0.01f, 0.2f, 0.19f, a);
  }
  /* the bluestone circle, small and many gone */
  for (int i = 0; i < 40; i++) {
    uint32_t hsh = hash32((uint32_t)i * 131u + 7u);
    if (hsh % 5 < 2) continue;
    float a = i * 6.2831853f / 40, h = 0.55f + 0.35f * hashf(hsh >> 4);
    blk_yaw(g, M_STONE, P_DARK_STONE, cw_sin(a) * 4.5f, 0, cw_cos(a) * 4.5f, 0.17f, h * 0.5f, 0.12f, a);
  }
  /* the horseshoe of trilithons, open toward the launcher, the great one at the back; [angle, height, standing] */
  static const float TRI[5][3] = { { 1.15f, 2.15f, 2 }, { -1.15f, 2.15f, 1 }, { 2.05f, 2.5f, 2 }, { -2.05f, 2.5f, 2 }, { 3.14159f, 2.95f, 0 } };
  for (int t = 0; t < 5; t++) {
    float a = TRI[t][0], h = TRI[t][1], r = 2.9f;
    float cx = cw_sin(a) * r, cz = cw_cos(a) * r, tx = cw_cos(a), tz = -cw_sin(a); /* along the trilithon */
    int st = (int)TRI[t][2];
    for (int k = 0; k < 2; k++) {
      float o = (k ? 0.55f : -0.55f);
      if (st == 1 && k) { blk_yaw(g, M_STONE, P_SARSEN, cx + tx * o * 2.2f, 0, cz + tz * o * 2.2f, 0.5f, 0.25f, 1.1f, a + 0.4f); continue; } /* one leg down */
      if (st == 0 && !k) continue;
      float x = cx + tx * o, z = cz + tz * o, lo = h * 0.62f;
      if (sealed < want && (t == 2 || t == 3) && k == (t == 2 ? 0 : 1)) sealed += sealed_leg(g, x, z, 0.45f, lo, 0.31f, a);
      else blk_yaw(g, M_STONE, P_SARSEN, x, 0, z, 0.45f, lo * 0.5f, 0.31f, a);
      blk_yaw(g, M_STONE, P_SARSEN, x, lo, z, 0.4f, (h - lo) * 0.5f, 0.29f, a);
    }
    if (st == 2) blk_yaw(g, M_STONE, P_SARSEN, cx, h, cz, 1.1f, 0.22f, 0.25f, a);
    if (st == 0) blk_yaw(g, M_STONE, P_SARSEN, cx + tx * 1.4f, 0, cz + tz * 1.4f - 0.6f, 1.15f, 0.22f, 0.32f, a + 1.0f); /* the great lintel, fallen */
  }
  /* the altar stone, flat in the middle */
  blk(g, M_STONE, P_SAND_STONE, 0, 0, 0.6f, 0.95f, 0.16f, 0.32f);
  static const float spot[][2] = { { 0, 0.6f }, { 0, -2.9f } }; /* (the crystals' places before, under the control) */
  for (int t = sealed; t < L->targets && t < 2; t++) landmark_crystal(g, spot[t][0], spot[t][1]);
}

/* a landmark made from its model alone, and its crystals */
/* a model at the field's middle turned yaw, its crystals at the spots (given square to the model, turned with it) */
static void build_model_turned(game *g, const level_def *L, const lm_vox *v, const float (*spot)[2], int nspot, float yaw) {
  int n = L->targets < nspot ? L->targets : nspot;
  house_ask(spot, n, 0, 0);
  build_vox_turned(g, v, 0, 0, 0, yaw);
  house_rest(g, spot, n, yaw);
}
static void build_model(game *g, const level_def *L, const lm_vox *v, const float (*spot)[2], int nspot) { build_model_turned(g, L, v, spot, nspot, 0); }
static uint16_t sh_box_fill(float x, float y, float z) { (void)x, (void)y, (void)z; return CELL(M_STONE, P_ROCK); }

/* ── Ahu Tongariki: fifteen moai in a row on their stone platform, their backs to the sea ── */
static void build_moai(game *g, const level_def *L) {
  const float AHU = 0.45f, LEN = 23.0f;
  sculpt p = { sh_box_fill, -LEN / 2, LEN / 2, -1.95f, 1.2f, 0, AHU, 0.3f, AHU / 2, true };
  sculpt_run(g, &p);
  static const float spot[][2] = { { -3.8f, -1.45f }, { 3.1f, -1.45f }, { 9.2f, -1.45f } }; /* each inside the moai nearest it */
  int n = L->targets < 3 ? L->targets : 3;
  bool ok[3] = { false, false, false };
  for (int m = 0; m < 15; m++) {
    float x = -LEN / 2 + 0.75f + m * (LEN - 1.5f) / 14, step = (LEN - 1.5f) / 14;
    int want = -1;
    for (int t = 0; t < n; t++) if (fabsf(spot[t][0] - x) <= step * 0.5f) want = t;
    if (want >= 0) house_ask(&spot[want], 1, x, 0);
    build_vox(g, &LMV_moai, x, AHU, 0);
    if (want >= 0) ok[want] = HS_ok[0];
  }
  for (int t = 0; t < n; t++) if (!ok[t]) landmark_crystal(g, spot[t][0], spot[t][1]);
}

/* ── the Statue of Liberty on its pedestal, on the eleven-pointed star of Fort Wood ── */
static uint16_t sh_star_fort(float x, float y, float z) {
  (void)y;
  float a = atan2f(z, x), t = fmodf((a + 3.14159265f) * 11.0f / 6.2831853f, 1.0f);
  float r = 2.7f + 0.9f * (1 - fabsf(t - 0.5f) * 2); /* a point every eleventh of the way round */
  return sqrtf(x * x + z * z) < r ? CELL(M_STONE, P_WHITE_STONE) : 0;
}
static void build_liberty(game *g, const level_def *L) {
  const float FORT = 0.9f;
  sculpt f = { sh_star_fort, -3.7f, 3.7f, -3.7f, 3.7f, 0, FORT, 0.25f, 0.3f, true };
  sculpt_run(g, &f);
  static const float spot[][2] = { { 0, 2.1f }, { -1.8f, -1.1f } };
  int n = L->targets < 2 ? L->targets : 2;
  house_ask(spot, n, 0, 0);
  build_vox(g, &LMV_liberty, 0, FORT, 0);
  house_rest(g, spot, n, 0);
}

void landmark_build(game *g, const level_def *L) {
  g->paint_now = P_NONE;
  switch (L->lm) {
  case LM_SPHINX: { static const float s[][2] = { { -3.6f, 0 }, { 1.4f, 0 }, { 5.5f, 0.75f } }; build_model(g, L, &LMV_sphinx, s, 3); break; }
  case LM_SPACE_NEEDLE: { static const float s[][2] = { { 0, 1.35f }, { -1.35f, 0 } }; build_model(g, L, &LMV_needle, s, 2); break; }
  case LM_GIZA: { static const float s[][2] = { { -5.8f, -6.7f }, { 3.4f, -0.7f }, { 10.2f, 5.3f } }; build_model(g, L, &LMV_giza, s, 3); break; }
  case LM_EIFFEL: { static const float s[][2] = { { 1.0f, 1.6f }, { -1.0f, -1.6f } }; build_model(g, L, &LMV_eiffel, s, 2); break; }
  case LM_EMPIRE_STATE: {
    static const float spot[][2] = { { 1.75f, 0 }, { -2.05f, 0.75f } };
    int n = L->targets < 2 ? L->targets : 2;
    house_ask(spot, n, 0, 0);
    build_vox(g, &LMV_empire, 0, 0, 0);
    mast(g, M_STEEL, P_SILVER, 0, 0, top_at(g, 0, 0), 17.0f, 0.14f, 0.08f, 0.9f);
    house_rest(g, spot, n, 0);
    break;
  }
  case LM_OPERA_HOUSE: { /* turned 40 degrees on the field: the default view is the one from the quay, into the shells' glazed mouths */
    static const float s[][2] = { { 6.2f, 0 }, { -7.4f, 2.6f } }; /* the first spot well inside the podium's rounded harbour end (at 7.6 the crystal lay into its edge bricks) */
    int n = L->targets < 2 ? L->targets : 2;
    house_ask(s, n, 0, 0); /* the crystals housed in the podium, under the shells */
    build_vox_turned(g, &LMV_opera_podium, 0, 0, 0, 0.698f);
    build_vox_turned(g, &LMV_opera_shells, 0, 0, 0, 0.698f);
    house_rest(g, s, n, 0.698f);
    break;
  }
  case LM_TAJ_MAHAL: { static const float s[][2] = { { 0, 2.6f }, { 2.6f, 0 }, { -4.2f, 4.2f } }; build_model(g, L, &LMV_taj_mahal, s, 3); break; }
  case LM_WILLIS: {
    static const float spot[][2] = { { 0.75f, 0.78f }, { -0.78f, -0.78f } };
    int n = L->targets < 2 ? L->targets : 2;
    house_ask(spot, n, 0, 0);
    build_vox(g, &LMV_willis, 0, 0, 0);
    for (int k = 0; k < 2; k++) { float az = (k ? -1 : 0) * WT_T + (k ? 0.18f : -0.12f); mast(g, M_STEEL, P_WHITE_PAINT, 0, az, top_at(g, 0, az), 18.4f, 0.15f, 0.15f, 3.4f); }
    house_rest(g, spot, n, 0);
    break;
  }
  case LM_NEUSCHWANSTEIN: { /* turned 25 degrees: the default view is the three-quarter one, the gatehouse in front */
    static const float s[][2] = { { 7.3f, 0 }, { -3.0f, 0.6f }, { 2.8f, 0 } };
    build_vox_turned(g, &LMV_ns_rock, 0, 0, 0, -0.436f);
    build_vox_turned(g, &LMV_ns_gate, 0, 0, 0, -0.436f); /* the gatehouse in brick courses (welded members read as planks) */
    build_model_turned(g, L, &LMV_neuschwanstein, s, 3, -0.436f);
    break;
  }
  case LM_BURJ_KHALIFA: { static const float s[][2] = { { -0.95f, 0.9f }, { 0, -1.2f } }; build_model(g, L, &LMV_burj_khalifa, s, 2); break; }
  case LM_STONEHENGE: build_stonehenge(g, L); break;
  case LM_PETRONAS: { static const float s[][2] = { { 0, 0.75f }, { 0, -0.75f } }; build_vox(g, &LMV_pt_bridge, 0, 0, 0); build_model(g, L, &LMV_petronas, s, 2); break; }
  case LM_CN_TOWER: { static const float s[][2] = { { 0, 2.4f } }; /* clear of the base (a crystal at the shaft's foot lay into it) */ build_model(g, L, &LMV_cn_tower, s, 1); break; }
  case LM_ANGKOR_WAT: { static const float s[][2] = { { 5.2f, 0 }, { -5.2f, 0 }, { 0, 4.4f } }; build_model(g, L, &LMV_angkor_wat, s, 3); break; }
  case LM_ST_BASILS: { static const float s[][2] = { { 0, 5.4f }, { 5.4f, 0 }, { -5.4f, 0 } }; build_vox(g, &LMV_sb_base, 0, 0, 0); build_model(g, L, &LMV_st_basils, s, 3); break; }
  case LM_TOWER_BRIDGE: { static const float s[][2] = { { -4.0f, 0 }, { 4.0f, 0 } }; build_vox(g, &LMV_tb_steel, 0, 0, 0); build_model(g, L, &LMV_tower_bridge, s, 2); break; }
  case LM_MOAI: build_moai(g, L); break;
  case LM_COLOSSEUM: { static const float s[][2] = { { -5.6f, 3.2f }, { 5.6f, -3.2f } }; build_vox(g, &LMV_col_cavea, 0, 0, 0); build_model(g, L, &LMV_colosseum, s, 2); break; }
  case LM_BIG_BEN: { static const float s[][2] = { { 2.4f, 0 }, { -2.4f, 0 } }; build_model(g, L, &LMV_big_ben, s, 2); break; }
  case LM_PISA: { static const float s[][2] = { { -2.8f, 0 } }; build_model(g, L, &LMV_pisa, s, 1); break; }
  case LM_PARTHENON: { static const float s[][2] = { { -3.5f, 0 }, { 3.5f, 0 } }; build_vox(g, &LMV_pa_base, 0, 0, 0); build_model(g, L, &LMV_parthenon, s, 2); break; }
  case LM_PAGODA: { static const float s[][2] = { { 0, 2.3f } }; build_model(g, L, &LMV_pagoda, s, 1); break; }
  case LM_CHICHEN_ITZA: { static const float s[][2] = { { 0.9f, 0.9f }, { -0.9f, -0.9f } }; /* two spots, not one twice (two crystals in one place lay into each other) */ build_model(g, L, &LMV_chichen_itza, s, 2); break; }
  case LM_LIBERTY: build_liberty(g, L); break;
  case LM_RUSHMORE: { /* a mountain in big blocks and the four faces cut fine: two grids of the one model (the rock, the heads in bricks of 15 cm, welded into pieces that break where they are hit), the rock laid first */
    static const float s[][2] = { { -6.6f, -0.3f }, { 5.0f, 0.0f }, { 1.6f, -3.3f } };
    int n = L->targets < 3 ? L->targets : 3;
    house_ask(s, n, 0, 0); /* the crystals housed in the mountain behind the faces */
    build_vox(g, &LMV_m_rushmore, 0, 0, 0);
    build_vox(g, &LMV_m_rushmore_heads, 0, 0, 0);
    house_rest(g, s, n, 0);
    break; }
  case LM_KREMLIN: { static const float s[][2] = { { 6.0f, 1.6f }, { -6.0f, -1.8f } }; build_model(g, L, &LMV_kremlin, s, 2); break; }
  case LM_TAIPEI: { static const float s[][2] = { { 1.9f, 0 }, { -1.9f, 0 } }; build_model(g, L, &LMV_m_taipei, s, 2); break; }
  case LM_GOLDEN_GATE: { static const float s[][2] = { { 4.6f, 0 }, { -4.6f, 0 } }; build_model(g, L, &LMV_golden_gate, s, 2); break; }
  case LM_BROOKLYN: { static const float s[][2] = { { 3.0f, 0 }, { -3.0f, 0 }, { 12.5f, 0 } }; build_model(g, L, &LMV_brooklyn, s, 3); break; }
  case LM_CHRYSLER: { static const float s[][2] = { { 2.2f, 0 }, { -2.2f, 0 } }; build_model(g, L, &LMV_m_chrysler, s, 2); break; }
  case LM_BERLIN_TV: { static const float s[][2] = { { 1.7f, 0 }, { -1.7f, 0 } }; build_model(g, L, &LMV_m_berlin_tv, s, 2); break; }
  case LM_BURJ_ARAB: { static const float s[][2] = { { -0.35f, -1.2f }, { 0.9f, 2.0f } }; build_model(g, L, &LMV_m_burj_arab, s, 2); break; }
  case LM_GATEWAY: { static const float s[][2] = { { 6.5f, 0 }, { -6.5f, 0 } }; build_model(g, L, &LMV_gateway, s, 2); break; }
  case LM_ARC: { static const float s[][2] = { { -2.1f, -0.7f }, { 4.1f, 1.7f } }; build_model(g, L, &LMV_m_arc, s, 2); break; }
  case LM_BRANDENBURG: { static const float s[][2] = { { 4.2f, 0 }, { -4.2f, 0 } }; build_model(g, L, &LMV_brandenburg, s, 2); break; }
  case LM_PANTHEON: { static const float s[][2] = { { -2.6f, 1.4f }, { 2.6f, 2.5f } }; build_model(g, L, &LMV_m_pantheon, s, 2); break; }
  case LM_NOTRE_DAME: { static const float s[][2] = { { -0.2f, 6.7f }, { 4.5f, -3.0f } }; build_model(g, L, &LMV_m_notre_dame, s, 2); break; }
  case LM_TOKYO_TOWER: { static const float s[][2] = { { 0, 0 } }; build_model(g, L, &LMV_tokyo_tower, s, 1); break; }
  case LM_ATOMIUM: { static const float s[][2] = { { 2.2f, 0 }, { -2.5f, 2.2f } }; build_model(g, L, &LMV_atomium, s, 2); break; }
  case LM_GREAT_WALL: { static const float s[][2] = { { -3.8f, -1.2f }, { 4.5f, 0.0f } }; build_model(g, L, &LMV_great_wall, s, 2); break; }
  case LM_HAGIA_SOPHIA: { static const float s[][2] = { { -1.0f, -3.2f }, { 3.2f, 1.0f } }; build_model(g, L, &LMV_m_hagia, s, 2); break; }
  case LM_BLUE_MOSQUE: { static const float s[][2] = { { -0.1f, 3.5f }, { 3.7f, -4.0f } }; build_model(g, L, &LMV_m_blue_mosque, s, 2); break; }
  case LM_MONT_ST_MICHEL: { static const float s[][2] = { { -3.0f, -0.3f }, { -3.0f, 0.8f } }; build_model(g, L, &LMV_m_msm, s, 2); break; }
  case LM_JAPANESE_CASTLE: { static const float s[][2] = { { 6.5f, 0 }, { -6.5f, 0 } }; build_model(g, L, &LMV_m_himeji, s, 2); break; }
  case LM_MACHU_PICCHU: { static const float s[][2] = { { 1.0f, 3.8f }, { 4.8f, 5.0f } }; build_model(g, L, &LMV_machu, s, 2); break; }
  case LM_HOOVER: { static const float s[][2] = { { -3.4f, 4.2f }, { 0.0f, -1.8f } }; build_vox(g, &LMV_hoover_rock, 0, 0, 0); int r0 = g->nb; build_model(g, L, &LMV_hoover, s, 2); water_setup(g, r0, g->nb, 12.9f, 700.0f, 14.0f); break; }
  case LM_ABU_SIMBEL: { static const float s[][2] = { { 0.0f, -2.0f }, { 3.5f, -2.0f } }; build_model(g, L, &LMV_abu_simbel, s, 2); break; }
  case LM_SYDNEY_BRIDGE: { static const float s[][2] = { { 6.0f, 0 }, { -6.0f, 0 } }; build_model(g, L, &LMV_sydney_bridge, s, 2); break; }
  case LM_BOROBUDUR: { static const float s[][2] = { { 8.0f, 3.0f }, { -5.5f, 5.0f } }; build_model(g, L, &LMV_borobudur, s, 2); break; }
  case LM_SHWEDAGON: { static const float s[][2] = { { 3.6f, -2.0f }, { -3.6f, 2.0f } }; build_model(g, L, &LMV_shwedagon, s, 2); break; }
  case LM_TEMPLE_HEAVEN: { static const float s[][2] = { { 5.0f, 0.0f }, { -4.2f, 2.0f } }; build_model(g, L, &LMV_temple_heaven, s, 2); break; }
  case LM_SAGRADA: { static const float s[][2] = { { 3.2f, 0.4f }, { -3.2f, 0.4f } }; build_model(g, L, &LMV_sagrada, s, 2); break; }
  case LM_PETRA: { static const float s[][2] = { { 3.2f, 3.0f }, { -3.2f, 3.0f } }; build_model(g, L, &LMV_petra, s, 2); break; }
  default: break;
  }
  g->paint_now = P_NONE;
}
