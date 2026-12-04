/* erosion: the sand's broad noise, worked out once a course instead of at every pixel of every frame.
 *
 * Four fields of the sand (shaders/erosand.mjs) are three's mx_noise_float (MaterialX Perlin noise) of the world
 * position at a metre or more a feature: the wind's warp of the ripples (p x .35), the ripples' patches (p x .22 + 7.7),
 * the tint (p x 1.7) and where the sand is trodden (p x .3 + 23). The sand is a height field, so each is a function of
 * xz on it: they are worked out here (the same noise, ported line for line from three r187's MaterialXNoise.js, at the
 * height of the sand's own triangles over each texel's middle) into a texture over the sand's extent, SAND_TEXELS a
 * metre, and the shader reads the four in one filtered fetch. Between texels the filter follows the noise to within a
 * few ten-thousandths (it bends over metres, a texel is 3 cm), which the ripples' phase (the warp times 112) carries as
 * well under a degree.
 * Texels just outside the sand (its edges under the walls) take the nearest triangle's plane, so the filter never
 * reads an empty texel beside the sand. Worked out a block of rows a call, over the frames of the course's load.
 *
 * A second texture holds the hummocks (his sand's two Perlin fields of xz alone, p x 1.1 at y 0 and p x 3.7 at y 3.1,
 * .03 and .008 high), as their gradient over xz, worked out exactly at each texel's middle (the derivative of the same
 * noise): the shader turns it into the slope a pixel sees (the gradient times the pixel's step), as the screen
 * derivative of the noise worked out at every pixel did. Between texels the filter follows the gradient to well
 * under a thousandth of a slope (the finer field's features are 27 cm, a texel 3 cm). */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"

#define SAND_TEXELS 32.0f /* texels a metre */
#define SAND_MARGIN 3     /* texels round the sand's extent, and how far past a triangle's edges it is laid */

/* ── three r187 MaterialXNoise.js: mx_perlin_noise_float (vec3) ── */
static uint32_t rotl(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
static uint32_t bjfinal(uint32_t a, uint32_t b, uint32_t c) {
  c ^= b, c -= rotl(b, 14);
  a ^= c, a -= rotl(c, 11);
  b ^= a, b -= rotl(a, 25);
  c ^= b, c -= rotl(b, 16);
  a ^= c, a -= rotl(c, 4);
  b ^= a, b -= rotl(a, 14);
  c ^= b, c -= rotl(b, 24);
  return c;
}
uint32_t mx_hash3(int x, int y, int z) {
  uint32_t a, b, c;
  a = b = c = 0xdeadbeefu + (3u << 2) + 13u;
  a += (uint32_t)x, b += (uint32_t)y, c += (uint32_t)z;
  return bjfinal(a, b, c);
}
#define hash3 mx_hash3
static float grad(uint32_t hash, float x, float y, float z) {
  uint32_t h = hash & 15u;
  float u = h < 8u ? x : y, v = h < 4u ? y : (h == 12u || h == 14u) ? x : z;
  return ((h & 1u) ? -u : u) + ((h & 2u) ? -v : v);
}
static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
static float perlin(float px, float py, float pz) {
  float fx0 = floorf(px), fy0 = floorf(py), fz0 = floorf(pz);
  int X = (int)fx0, Y = (int)fy0, Z = (int)fz0;
  float fx = px - (float)X, fy = py - (float)Y, fz = pz - (float)Z;
  float u = fade(fx), v = fade(fy), w = fade(fz);
  float v0 = grad(hash3(X, Y, Z), fx, fy, fz), v1 = grad(hash3(X + 1, Y, Z), fx - 1, fy, fz);
  float v2 = grad(hash3(X, Y + 1, Z), fx, fy - 1, fz), v3 = grad(hash3(X + 1, Y + 1, Z), fx - 1, fy - 1, fz);
  float v4 = grad(hash3(X, Y, Z + 1), fx, fy, fz - 1), v5 = grad(hash3(X + 1, Y, Z + 1), fx - 1, fy, fz - 1);
  float v6 = grad(hash3(X, Y + 1, Z + 1), fx, fy - 1, fz - 1), v7 = grad(hash3(X + 1, Y + 1, Z + 1), fx - 1, fy - 1, fz - 1);
  float s1 = 1 - u, t1 = 1 - v, r1 = 1 - w;
  float r = r1 * (t1 * (v0 * s1 + v1 * u) + v * (v2 * s1 + v3 * u)) + w * (t1 * (v4 * s1 + v5 * u) + v * (v6 * s1 + v7 * u));
  return 0.982f * r;
}

/* the same noise and its derivative along x and z (y is held: the hummocks are fields of xz alone) */
static float grad_d(uint32_t hash, float x, float y, float z, float *dx, float *dz) {
  uint32_t h = hash & 15u;
  int ui = h < 8u ? 0 : 1, vi = h < 4u ? 1 : (h == 12u || h == 14u) ? 0 : 2;
  float su = (h & 1u) ? -1.0f : 1.0f, sv = (h & 2u) ? -1.0f : 1.0f, c[3] = { x, y, z }, d[3] = { 0, 0, 0 };
  d[ui] += su, d[vi] += sv;
  *dx = d[0], *dz = d[2];
  return su * c[ui] + sv * c[vi];
}
static float fade_d(float t) { return 30.0f * t * t * (t - 1) * (t - 1); }
static float perlin_d(float px, float py, float pz, float *gx, float *gz) {
  float fx0 = floorf(px), fy0 = floorf(py), fz0 = floorf(pz);
  int X = (int)fx0, Y = (int)fy0, Z = (int)fz0;
  float fx = px - (float)X, fy = py - (float)Y, fz = pz - (float)Z;
  float u = fade(fx), v = fade(fy), w = fade(fz), du = fade_d(fx), dw = fade_d(fz);
  float g[8], ax[8], az[8];
  for (int k = 0; k < 8; k++) {
    int ox = k & 1, oy = (k >> 1) & 1, oz = (k >> 2) & 1;
    g[k] = grad_d(hash3(X + ox, Y + oy, Z + oz), fx - (float)ox, fy - (float)oy, fz - (float)oz, &ax[k], &az[k]);
  }
  float s1 = 1 - u, t1 = 1 - v, r1 = 1 - w;
  float a0 = g[0] * s1 + g[1] * u, a1 = g[2] * s1 + g[3] * u, b0 = g[4] * s1 + g[5] * u, b1 = g[6] * s1 + g[7] * u;
  float A_ = t1 * a0 + v * a1, B_ = t1 * b0 + v * b1;
  /* along x: the corners' own slopes and the fade's */
  float a0x = ax[0] * s1 + ax[1] * u + (g[1] - g[0]) * du, a1x = ax[2] * s1 + ax[3] * u + (g[3] - g[2]) * du;
  float b0x = ax[4] * s1 + ax[5] * u + (g[5] - g[4]) * du, b1x = ax[6] * s1 + ax[7] * u + (g[7] - g[6]) * du;
  /* along z */
  float a0z = az[0] * s1 + az[1] * u, a1z = az[2] * s1 + az[3] * u, b0z = az[4] * s1 + az[5] * u, b1z = az[6] * s1 + az[7] * u;
  *gx = 0.982f * (r1 * (t1 * a0x + v * a1x) + w * (t1 * b0x + v * b1x));
  *gz = 0.982f * (r1 * (t1 * a0z + v * a1z) + w * (t1 * b0z + v * b1z) + dw * (B_ - A_));
  return 0.982f * (r1 * A_ + w * B_);
}

static uint16_t half_of(float f) {
  uint32_t x;
  memcpy(&x, &f, 4);
  uint32_t sign = (x >> 16) & 0x8000, mant = x & 0x7fffff;
  int e = (int)((x >> 23) & 0xff) - 127 + 15;
  if (e <= 0) return (uint16_t)sign;
  if (e >= 31) return (uint16_t)(sign | 0x7bff);
  /* (rounded to the nearest half, not cut) */
  uint32_t h = sign | (uint32_t)e << 10 | mant >> 13;
  if (mant & 0x1000) h++;
  return (uint16_t)h;
}

static struct {
  int w, h, row;
  float x0, z0;
  float *y;        /* the sand's height over each texel's middle (NAN: none) */
  uint8_t *rank;   /* 2: under a triangle, 1: within the margin of one */
  uint16_t *px;
  uint16_t *hump; /* the hummocks' gradient over xz (and their height) */
} S;

void sandnoise_free(void) {
  free(S.y), free(S.rank), free(S.px), free(S.hump);
  memset(&S, 0, sizeof S);
}

/* lays the sand's triangles over the grid: the height of each texel's middle */
static void lay(const ero_mesh *m) {
  const float eps = SAND_MARGIN / SAND_TEXELS;
  for (int t = 0; t + 2 < m->ni; t += 3) {
    const float *a = &m->pos[m->idx[t] * 3], *b = &m->pos[m->idx[t + 1] * 3], *c = &m->pos[m->idx[t + 2] * 3];
    float det = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]);
    if (fabsf(det) < 1e-9f) continue;
    float lo_x = fminf(a[0], fminf(b[0], c[0])) - eps, hi_x = fmaxf(a[0], fmaxf(b[0], c[0])) + eps;
    float lo_z = fminf(a[2], fminf(b[2], c[2])) - eps, hi_z = fmaxf(a[2], fmaxf(b[2], c[2])) + eps;
    int i0 = (int)ceilf((lo_x - S.x0) * SAND_TEXELS - 0.5f), i1 = (int)floorf((hi_x - S.x0) * SAND_TEXELS - 0.5f);
    int j0 = (int)ceilf((lo_z - S.z0) * SAND_TEXELS - 0.5f), j1 = (int)floorf((hi_z - S.z0) * SAND_TEXELS - 0.5f);
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 >= S.w) i1 = S.w - 1;
    if (j1 >= S.h) j1 = S.h - 1;
    /* the barycentric weights' slopes, to measure how far outside an edge a texel lies (metres) */
    float eab = hypotf(b[0] - a[0], b[2] - a[2]), ebc = hypotf(c[0] - b[0], c[2] - b[2]), eca = hypotf(a[0] - c[0], a[2] - c[2]);
    for (int j = j0; j <= j1; j++)
      for (int i = i0; i <= i1; i++) {
        float x = S.x0 + ((float)i + 0.5f) / SAND_TEXELS, z = S.z0 + ((float)j + 0.5f) / SAND_TEXELS;
        float wb = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / det;
        float wc = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / det, wa = 1 - wb - wc;
        /* distances outside each edge (an edge's weight times twice the area over its length) */
        float out = fmaxf(0, fmaxf(-wa * fabsf(det) / ebc, fmaxf(-wb * fabsf(det) / eca, -wc * fabsf(det) / eab)));
        int rank = out <= 0 ? 2 : out <= eps ? 1 : 0;
        size_t k = (size_t)j * S.w + i;
        if (rank == 0 || rank < S.rank[k]) continue;
        S.rank[k] = (uint8_t)rank;
        S.y[k] = wa * a[1] + wb * b[1] + wc * c[1];
      }
  }
}

/* the grid over the course's sand; false when it has none */
bool sandnoise_begin(void) {
  sandnoise_free();
  float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
  for (int i = 0; i < A.mesh_count; i++) {
    const ero_mesh *m = &A.meshes[i];
    if (m->kind != KIND_SAND) continue;
    for (int v = 0; v < m->nv; v++) {
      lo[0] = fminf(lo[0], m->pos[v * 3]), hi[0] = fmaxf(hi[0], m->pos[v * 3]);
      lo[1] = fminf(lo[1], m->pos[v * 3 + 2]), hi[1] = fmaxf(hi[1], m->pos[v * 3 + 2]);
    }
  }
  if (lo[0] > hi[0]) return false;
  S.x0 = lo[0] - SAND_MARGIN / SAND_TEXELS, S.z0 = lo[1] - SAND_MARGIN / SAND_TEXELS;
  S.w = (int)ceilf((hi[0] - lo[0]) * SAND_TEXELS) + 2 * SAND_MARGIN, S.h = (int)ceilf((hi[1] - lo[1]) * SAND_TEXELS) + 2 * SAND_MARGIN;
  size_t n = (size_t)S.w * S.h;
  S.y = malloc(sizeof(float) * n), S.rank = calloc(n, 1), S.px = calloc(n * 4, sizeof(uint16_t)), S.hump = calloc(n * 4, sizeof(uint16_t));
  for (int i = 0; i < A.mesh_count; i++)
    if (A.meshes[i].kind == KIND_SAND) lay(&A.meshes[i]);
  S.row = 0;
  return true;
}

/* the noise of rows of texels: true when every row is done */
bool sandnoise_step(int rows) {
  for (int r = 0; r < rows && S.row < S.h; r++, S.row++) {
    int j = S.row;
    for (int i = 0; i < S.w; i++) {
      size_t k = (size_t)j * S.w + i;
      if (!S.rank[k]) continue;
      float x = S.x0 + ((float)i + 0.5f) / SAND_TEXELS, z = S.z0 + ((float)j + 0.5f) / SAND_TEXELS, y = S.y[k];
      float f[4] = { perlin(x * .35f, y * .35f, z * .35f), perlin(x * .22f + 7.7f, y * .22f + 7.7f, z * .22f + 7.7f),
                     perlin(x * 1.7f, y * 1.7f, z * 1.7f), perlin(x * .3f + 23, y * .3f + 23, z * .3f + 23) };
      for (int c = 0; c < 4; c++) S.px[k * 4 + c] = half_of(f[c]);
      /* the hummocks (erosand.mjs: mx_noise_float(vec3(x, 0, z) x 1.1) x .03 + mx_noise_float(vec3(x, 3.1, z) x 3.7) x .008) */
      float ax, az, bx, bz;
      float ha = perlin_d(x * 1.1f, 0, z * 1.1f, &ax, &az), hb = perlin_d(x * 3.7f, 3.1f * 3.7f, z * 3.7f, &bx, &bz);
      float hump[4] = { ax * 1.1f * .03f + bx * 3.7f * .008f, az * 1.1f * .03f + bz * 3.7f * .008f, ha * .03f + hb * .008f, 0 };
      for (int c = 0; c < 4; c++) S.hump[k * 4 + c] = half_of(hump[c]);
    }
  }
  return S.row >= S.h;
}

/* the sand's clumps of grains (shaders/erosand.mjs): three r187 MaterialXNoise.js mx_noise_vec3 (three Perlin fields
 * from the bytes of one hash a lattice point) over a plane through the lattice (y .37), CLUMP_CELLS cells across and
 * repeating (the lattice wrapped), CLUMP_TEXELS texels a cell (the filter between them follows the noise closely),
 * each field a byte (-1 to 1): the sand reads it at a clump's size instead of working the noise out at every pixel */
#define CLUMP_CELLS 256
#define CLUMP_TEXELS 4
t3_texture *clumps_texture(void) {
  static uint8_t g[2][CLUMP_CELLS][CLUMP_CELLS][3];
  for (int y = 0; y < 2; y++)
    for (int z = 0; z < CLUMP_CELLS; z++)
      for (int x = 0; x < CLUMP_CELLS; x++) {
        uint32_t h = mx_hash3(x, y, z);
        for (int c = 0; c < 3; c++) g[y][z][x][c] = (uint8_t)((h >> (8 * c)) & 15u);
      }
  const int n = CLUMP_CELLS * CLUMP_TEXELS;
  uint8_t *px = malloc(4 * (size_t)n * n);
  const float fy = 0.37f, v = fade(fy), t1 = 1 - v;
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = ((float)i + 0.5f) / CLUMP_TEXELS, z = ((float)j + 0.5f) / CLUMP_TEXELS;
      int X = (int)floorf(x), Z = (int)floorf(z), X1 = (X + 1) % CLUMP_CELLS, Z1 = (Z + 1) % CLUMP_CELLS;
      float fx = x - (float)X, fz = z - (float)Z, u = fade(fx), w = fade(fz), s1 = 1 - u, r1 = 1 - w;
      for (int c = 0; c < 3; c++) {
        float v0 = grad(g[0][Z][X][c], fx, fy, fz), v1 = grad(g[0][Z][X1][c], fx - 1, fy, fz);
        float v2 = grad(g[1][Z][X][c], fx, fy - 1, fz), v3 = grad(g[1][Z][X1][c], fx - 1, fy - 1, fz);
        float v4 = grad(g[0][Z1][X][c], fx, fy, fz - 1), v5 = grad(g[0][Z1][X1][c], fx - 1, fy, fz - 1);
        float v6 = grad(g[1][Z1][X][c], fx, fy - 1, fz - 1), v7 = grad(g[1][Z1][X1][c], fx - 1, fy - 1, fz - 1);
        float r = 0.982f * (r1 * (t1 * (v0 * s1 + v1 * u) + v * (v2 * s1 + v3 * u)) + w * (t1 * (v4 * s1 + v5 * u) + v * (v6 * s1 + v7 * u)));
        float b = (r * 0.5f + 0.5f) * 255.0f + 0.5f;
        px[((size_t)j * n + i) * 4 + c] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      }
      px[((size_t)j * n + i) * 4 + 3] = 255;
    }
  t3_texture *t = t3_data_texture_new(n, n, px);
  free(px);
  t->mag_filter = t->min_filter = T3_LINEAR;
  t->generate_mipmaps = false;
  t->wrap_s = t->wrap_t = T3_REPEAT;
  t->flip_y = false;
  return t;
}

/* the hummocks' texture (the same grid): their gradient over x and z, their height */
t3_texture *sandnoise_hump_texture(void) {
  t3_texture *t = t3_data_texture_new_typed(S.w, S.h, S.hump, T3_HALF_FLOAT_TYPE);
  t->mag_filter = t->min_filter = T3_LINEAR;
  t->generate_mipmaps = false;
  t->wrap_s = t->wrap_t = T3_CLAMP_TO_EDGE;
  t->flip_y = false;
  return t;
}

/* the texture (half floats, filtered, clamped) and where it lies: x0, z0, then texels a metre over its width, height
 * (uv = (xz - x0z0) x scale) */
t3_texture *sandnoise_texture(float at[4]) {
  t3_texture *t = t3_data_texture_new_typed(S.w, S.h, S.px, T3_HALF_FLOAT_TYPE);
  t->mag_filter = t->min_filter = T3_LINEAR;
  t->generate_mipmaps = false;
  t->wrap_s = t->wrap_t = T3_CLAMP_TO_EDGE;
  t->flip_y = false;
  at[0] = S.x0, at[1] = S.z0, at[2] = SAND_TEXELS / (float)S.w, at[3] = SAND_TEXELS / (float)S.h;
  cw_info("erosion: the sand's broad noise worked out over %d x %d texels (%.0f x %.0f m)", S.w, S.h, S.w / SAND_TEXELS, S.h / SAND_TEXELS);
  return t;
}
