/* erosion: the canyon asset (port.h), and canyon.js's centre(), locate() and the ball's room on its tables. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/base.h"
#include "cartwheel/vfs.h"
#include "meshoptimizer.h"
#include "port.h"

ero_asset A;
static bool unpacked; /* the meshes decoded into memory of their own (a packed asset) */

void asset_free(void) {
  if (unpacked)
    for (int i = 0; i < A.mesh_count; i++) free((void *)A.meshes[i].pos), free((void *)A.meshes[i].idx);
  free(A.meshes);
  free(A.data);
  memset(&A, 0, sizeof A);
  unpacked = false;
}

typedef struct rd { const uint8_t *p, *end; bool bad; } rd;
static uint32_t u32(rd *r) {
  if (r->p + 4 > r->end) { r->bad = true; return 0; }
  uint32_t v;
  memcpy(&v, r->p, 4);
  r->p += 4;
  return v;
}
static const float *floats(rd *r, size_t n) {
  if (r->p + n * 4 > r->end) { r->bad = true; return NULL; }
  const float *f = (const float *)r->p;
  r->p += n * 4;
  return f;
}
static float f1(rd *r) { const float *f = floats(r, 1); return f ? *f : 0; }
static const uint8_t *bytes(rd *r, size_t n) {
  if (r->p + n > r->end) { r->bad = true; return NULL; }
  const uint8_t *b = r->p;
  r->p += (n + 3) & ~(size_t)3;
  if (r->p > r->end) r->p = r->end;
  return b;
}

static float from_half(uint16_t h) {
  uint32_t sign = (uint32_t)(h & 0x8000) << 16, e = (h >> 10) & 0x1f, m = h & 0x3ff, x;
  if (e == 0) x = sign; /* (the packer flushes the halves' subnormals to zero) */
  else x = sign | (e - 15 + 127) << 23 | m << 13;
  float f;
  memcpy(&f, &x, 4);
  return f;
}

/* one packed mesh (tools/erosion/pack-canyon.mjs): 28 bytes a vertex, meshopt coded */
static bool unpack_mesh(rd *r, ero_mesh *m) {
  m->kind = (int)u32(r), m->nv = (int)u32(r), m->ni = (int)u32(r);
  m->span[0] = f1(r), m->span[1] = f1(r);
  const float *box = floats(r, 6);
  uint32_t vbytes = u32(r), ibytes = u32(r), isize = u32(r);
  const uint8_t *vb = bytes(r, vbytes), *ib = bytes(r, ibytes);
  if (r->bad || !box) return false;
  size_t nv = (size_t)m->nv;
  uint16_t *raw = malloc(nv * 28);
  uint32_t *idx = malloc(sizeof(uint32_t) * (size_t)m->ni);
  float *pos = malloc(sizeof(float) * nv * 13);
  if (!raw || !idx || !pos) return false;
  if (meshopt_decodeVertexBuffer(raw, nv, 28, vb, vbytes) != 0 || meshopt_decodeIndexBuffer(idx, (size_t)m->ni, isize, ib, ibytes) != 0) {
    cw_error("erosion: a canyon mesh does not decode");
    free(raw), free(idx), free(pos);
    return false;
  }
  if (isize == 2) /* widened in place, from the end */
    for (size_t i = (size_t)m->ni; i-- > 0;) idx[i] = ((const uint16_t *)idx)[i];
  float *nor = pos + nv * 3, *light = pos + nv * 6, *lobe = pos + nv * 9;
  for (size_t v = 0; v < nv; v++) {
    const uint16_t *q = raw + v * 14;
    for (int k = 0; k < 3; k++) pos[v * 3 + k] = box[k] + (float)q[k] * box[3 + k];
    float x = (float)(int16_t)q[4] / 32767.0f, y = (float)(int16_t)q[5] / 32767.0f, z = 1 - fabsf(x) - fabsf(y);
    if (z < 0) { float a = (1 - fabsf(y)) * (x >= 0 ? 1 : -1), b = (1 - fabsf(x)) * (y >= 0 ? 1 : -1); x = a, y = b; }
    float l = sqrtf(x * x + y * y + z * z);
    nor[v * 3] = x / l, nor[v * 3 + 1] = y / l, nor[v * 3 + 2] = z / l;
    for (int k = 0; k < 3; k++) light[v * 3 + k] = from_half(q[6 + k]);
    for (int k = 0; k < 4; k++) lobe[v * 4 + k] = from_half(q[10 + k]);
  }
  free(raw);
  m->pos = pos, m->nor = nor, m->light = light, m->lobe = lobe, m->idx = idx;
  return true;
}

bool asset_load(const char *path) {
  asset_free();
  A.data = cw_vfs_read(path, &A.size);
  if (!A.data) { cw_error("erosion: no %s (tools/erosion/build-canyon.mjs makes it)", path); return false; }
  rd r = { A.data, (const uint8_t *)A.data + A.size, false };
  uint32_t magic = u32(&r);
  bool packed = magic == 0x3242524du;
  unpacked = packed;
  if (magic != 0x3142524du && !packed) { cw_error("erosion: %s is not a canyon asset", path); return false; }
  A.mesh_count = (int)u32(&r);
  A.meshes = calloc((size_t)A.mesh_count, sizeof *A.meshes);
  for (int i = 0; i < A.mesh_count && !r.bad; i++) {
    if (packed) {
      if (!unpack_mesh(&r, &A.meshes[i])) r.bad = true;
      continue;
    }
    ero_mesh *m = &A.meshes[i];
    m->kind = (int)u32(&r), m->nv = (int)u32(&r), m->ni = (int)u32(&r);
    m->span[0] = f1(&r), m->span[1] = f1(&r);
    m->pos = floats(&r, (size_t)m->nv * 3), m->nor = floats(&r, (size_t)m->nv * 3);
    m->light = floats(&r, (size_t)m->nv * 3), m->lobe = floats(&r, (size_t)m->nv * 4);
    m->idx = (const uint32_t *)floats(&r, (size_t)m->ni);
  }
  A.centre_n = (int)u32(&r), A.length = f1(&r), A.centre = floats(&r, (size_t)A.centre_n * 2);
  A.walk_n = (int)u32(&r), A.walk_period = f1(&r), A.walk_dt = f1(&r), A.walk_total = f1(&r), A.walk = floats(&r, (size_t)A.walk_n * 12);
  A.room_n = (int)u32(&r);
  uint32_t across = u32(&r);
  /* (a course's table: three more numbers a row, the room in the air and the safe line) */
  A.room_across = (int)(across & 0xffff), A.room_stride = A.room_across + ((across & 0x10000) ? 5 : 2);
  A.room_step = f1(&r), A.room = floats(&r, (size_t)A.room_n * (size_t)A.room_stride);
  const float *l = floats(&r, 12);
  if (l) {
    memcpy(A.to_sun, l, 12), A.sun_lux = l[3], memcpy(A.sun_color, l + 4, 12), A.sky_scale = l[7], memcpy(A.sky_tint, l + 8, 12);
  }
  A.strata_texels = (int)u32(&r), A.strata_period = f1(&r);
  A.strata = floats(&r, (size_t)A.strata_texels * 4), A.ribs = floats(&r, (size_t)A.strata_texels * 4);
  A.volume_size = (int)u32(&r), A.volume_texels = (int)u32(&r), A.volume = floats(&r, (size_t)A.volume_size * A.volume_size * 4);
  A.set_count = (int)u32(&r), A.set_from = (int)(int32_t)u32(&r), A.sets = floats(&r, (size_t)A.set_count * 12);
  A.beam_count = (int)u32(&r), A.beams = floats(&r, (size_t)A.beam_count * 8);
  if (r.p < r.end) A.stream_count = (int)u32(&r), A.streams = floats(&r, (size_t)A.stream_count * 6);
  /* the course's ground (tools/erosion/course-ground.mjs): 'CRS1', the start line, its features */
  if (r.p + 4 <= r.end && u32(&r) == 0x31535243u) {
    A.course_start = f1(&r), A.feature_count = (int)u32(&r), A.features = floats(&r, (size_t)A.feature_count * 8);
  }
  if (r.bad) { cw_error("erosion: %s ends early", path); return false; }
  cw_info("erosion: canyon %d meshes, loop %.1f m, walk %.1f s, sun %.0f lux", A.mesh_count, A.length, A.walk_period, A.sun_lux);
  return true;
}

float ero_wrap(float t) { return t - floorf(t / A.length) * A.length; }

void ero_centre(float t, cpt *o) {
  int N = A.centre_n;
  float f = ero_wrap(t) / A.length * (float)N;
  int i = (int)floorf(f) % N, j = (i + 1) % N, p = (i + N - 1) % N, q = (j + 1) % N;
  float a = f - floorf(f);
  const float *C = A.centre;
  o->x = C[i * 2] + (C[j * 2] - C[i * 2]) * a, o->z = C[i * 2 + 1] + (C[j * 2 + 1] - C[i * 2 + 1]) * a;
  float tx0 = C[j * 2] - C[p * 2], tx1 = C[q * 2] - C[i * 2], tz0 = C[j * 2 + 1] - C[p * 2 + 1], tz1 = C[q * 2 + 1] - C[i * 2 + 1];
  float tx = tx0 + (tx1 - tx0) * a, tz = tz0 + (tz1 - tz0) * a, l = sqrtf(tx * tx + tz * tz);
  o->tx = tx / l, o->tz = tz / l, o->nx = -o->tz, o->nz = o->tx;
}

float ero_locate(float x, float z, float guess, float *u, cpt *c) {
  float t = guess;
  cpt cc;
  for (int i = 0; i < 6; i++) { ero_centre(t, &cc); t += (x - cc.x) * cc.tx + (z - cc.z) * cc.tz; }
  ero_centre(t, &cc);
  if (u) *u = (x - cc.x) * cc.nx + (z - cc.z) * cc.nz;
  if (c) *c = cc;
  return ero_wrap(t);
}

static const float *room_row(float t, float *f) {
  float g = ero_wrap(t) / A.room_step;
  int i = (int)floorf(g) % A.room_n;
  *f = g - floorf(g);
  return A.room + (size_t)i * (size_t)A.room_stride;
}

float ero_floor(float t, float u) {
  float f;
  const float *a = room_row(t, &f), *b = room_row(t + A.room_step, &f);
  float k = (u + 4) / 0.1f;
  k = k < 0 ? 0 : k > (float)(A.room_across - 1) - 0.001f ? (float)(A.room_across - 1) - 0.001f : k;
  int i = (int)k;
  float w = k - (float)i;
  float ha = a[i] + (a[i + 1] - a[i]) * w, hb = b[i] + (b[i + 1] - b[i]) * w;
  return ha + (hb - ha) * f;
}

void ero_room(float t, float *low, float *high) {
  float f;
  const float *a = room_row(t, &f), *b = room_row(t + A.room_step, &f);
  int n = A.room_across;
  *low = a[n] + (b[n] - a[n]) * f, *high = a[n + 1] + (b[n + 1] - a[n + 1]) * f;
}

/* the room in the air (a course's table; else the room on the sand) */
void ero_room_air(float t, float *low, float *high) {
  if (A.room_stride < A.room_across + 5) { ero_room(t, low, high); return; }
  float f;
  const float *a = room_row(t, &f), *b = room_row(t + A.room_step, &f);
  int n = A.room_across + 2;
  *low = a[n] + (b[n] - a[n]) * f, *high = a[n + 1] + (b[n + 1] - a[n + 1]) * f;
}

/* where the safe line crosses at t (a course's table; else the room's middle) */
float ero_safe(float t) {
  float low, high;
  if (A.room_stride < A.room_across + 5) { ero_room(t, &low, &high); return (low + high) / 2; }
  float f;
  const float *a = room_row(t, &f), *b = room_row(t + A.room_step, &f);
  int n = A.room_across + 4;
  return a[n] + (b[n] - a[n]) * f;
}
