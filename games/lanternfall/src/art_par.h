/* lanternfall: the parallax families (included once by art.c, which has the noise helpers). Each is 1024 x 512, tiles
 * across, white shaded by form (lit tops and faces lighter, undersides darker) on clear, so a tint and the haze of
 * its depth give it colour. Features are placed by hash along x: no two trees, spires or gears alike. */

static float wrapd(float a, float b) { /* distance across the wrap, 0..0.5 */
  float d = fabsf(a - b);
  return d > 0.5f ? 1 - d : d;
}
static float wrapdx(float a, float b) { /* signed, across the wrap */
  float d = a - b;
  return d > 0.5f ? d - 1 : d < -0.5f ? d + 1 : d;
}

/* Everything that stands in a family stands on ground painted in the same texture: a band from the family's ground
 * line (PAR_GROUND, a share of the height) to the bottom row, which the sky draws on down to the canvas's bottom edge
 * (view.c draw_sky). The ridges are ground themselves; the hanging growth stands on nothing. */
#define PAR_GROUND_TREES 0.925f
#define PAR_GROUND_CRYSTAL 0.925f
#define PAR_GROUND_ARCH 0.88f
#define PAR_GROUND_MACHINE 0.9f
float art_par_ground(int k) {
  return k == PAR_TREES ? PAR_GROUND_TREES : k == PAR_CRYSTAL ? PAR_GROUND_CRYSTAL : k == PAR_ARCH ? PAR_GROUND_ARCH : k == PAR_MACHINE ? PAR_GROUND_MACHINE : -1;
}
/* the control of tests/lanternfall-grounding.mjs: one tree's trunk stops this many rows above its ground (0: none) */
static int par_lift_rows;
#define PAR_LIFT_TREE 3
/* earth under the trees and the spires: a lit rim along the ground line, then soil darkening toward the bottom row,
 * with a little grain (luma only: the band's edge is one straight line, so the gate can measure against it) */
static float par_ground_luma(float fx, float fy, float g, int seed) {
  float d = (fy - g) / (1 - g);
  float rim = sstep(0.08f, 0.0f, d) * 0.1f;
  float grain = 0.05f * (vnoise(fx * 700, fy * 350, seed, 700) - 0.5f);
  return 0.74f - 0.2f * d + rim + grain;
}

static void par_pixel(int k, float fx, float fy, float *a, float *l) {
  *a = 0, *l = 0.85f + 0.15f * (1 - fy);
  switch (k) {
  case PAR_RIDGE: {
    /* A distant cirque in mist, then a darker broken escarpment. Fold the
     * stone along diagonal faults so its striations follow the lit faces. */
    if (fy < 0.15f) break;
    float valley = fbm(fx * 4, 2, 101, 4, 4);
    float cut = fbm(fx * 32, 4, 102, 4, 32);
    float far = 0.145f + 0.27f * valley + 0.13f * cut + 0.11f * fabsf(sinf(fx * 15.708f));
    if (fy < far - 0.17f) break;
    float crest = 0.501f + 0.21f * valley + 0.09f * cut;
    for (int s = 0; s < 6; s++) {
      float cx = ((float)s + hash2(s, 1, 103)) / 6;
      float dx = wrapdx(fx, cx), w = 0.035f + 0.06f * hash2(s, 2, 104);
      float slope = fabsf(dx) / w * (dx > 0 ? 0.8f : 1.35f);
      crest -= (0.14f + 0.14f * hash2(s, 3, 105)) * fmaxf(0, 1 - slope);
    }
    float grain = vnoise(fx * 360, fy * 210, 404, 360);
    crest += 0.014f * grain;
    float z = fy - crest, seam = fx * 36 + fy * 3 + cut * 0.4f;
    float fault = fbm(seam, fy * 3, 401, 3, 36);
    if (z < 0) {
      *a = 0.45f * sstep(far, far + 0.008f, fy) * sstep(far + 0.4f, far + 0.06f, fy);
      *l = 0.8f + 0.18f * fault;
    } else {
      float face = sstep(0.29f, 0.6f, fault);
      float scree = sstep(0.075f, 0, z + 0.07f * (grain - fault));
      *a = 1.0f - 0.10f * sstep(0.025f, 0.28f, z);
      *l = 0.68f + 0.22f * face + 0.19f * scree + 0.055f * grain;
    }
    break;
  }
  case PAR_ARCH: {
    /* Fragments of a viaduct. Adjacent piers share a pointed vault,
     * except where just the springers and trailing ivy survive. */
    const int bays = 7;
    float u = fx * bays;
    int bay = (int)u, tower = (int)(u + 0.5f) % bays;
    float f = u - bay, x = f < 0.5f ? f : f - 1, d = fabsf(x);
    float top = 0.2f + 0.2f * hash2(tower, 4, 106);
    float age = hash2(tower, 2, 345), y = fy - top;
    float chips = vnoise(fx * 270, fy * 72, 316, 270);
    float stone = vnoise(fx * 54, fy * 18, 317, 54);
    float arch = 0.39f + 0.16f * (1 - sqrtf(fmaxf(0, 1 - 4 * (d - 0.5f) * (d - 0.5f))));
    float crown = 0.41f + 0.16f * (1 - sqrtf(fmaxf(0, 1 - 7.2f * (d - 0.5f) * (d - 0.5f))));
    float span = (bay == 0 || bay == 3 || bay == 4) ? 0.51f : 0.17f + 0.07f * hash2(bay, 1, 324) + chips * 0.06f;
    float deck = 0.355f + 0.015f * chips;
    float moss = vnoise(fx * 381 + stone, fy * 13, 323, 381);
    bool bridge = d < span && fy > deck;
    if (bridge && fy < crown) {
      *a = 1;
      *l = fy > arch ? 0.64f + 0.21f * chips : 0.71f;
      if (fy < deck + 0.014f) *l = 0.97f;
      if (fy > crown - 0.008f) *l = 0.52f;
    } else if (bridge && fy < crown + 0.124f * moss * moss * moss && moss + 0.34f * chips > 0.91f) {
      *a = 0.9f; *l = 0.65f;
    }
    float buttress = 0.119f + 0.022f * age + 0.044f * sstep(0.66f, 0.83f, fy);
    bool ledge = fabsf(y - 0.127f) < 0.011f || fabsf(fy - 0.543f) < 0.014f || fabsf(fy - 0.798f) < 0.018f;
    float width = buttress + (ledge ? 0.038f : 0) + 0.008f * chips;
    /* Weathered belfries, with paired openings and steep flanking finials. */
    float roof = age < 0.45f ? 0.035f * chips + x * 0.26f : -0.144f * sstep(0.103f, 0, d);
    if (d > 0.084f) roof = -0.058f * sstep(0.04f, 0, fabsf(d - 0.108f));
    if (d < width && y > roof) {
      float slit = fabsf(d - 0.042f);
      bool opening = slit < 0.026f && y > 0.034f + slit * 1.35f && y < 0.109f;
      *a = opening ? 0 : 1;
      *l = 0.86f - 0.16f * sstep(-0.04f, 0.09f, x);
      if (d > 0.082f) *l += d < 0.10f ? -0.21f : 0.1f;
      if (y < 0 && d < 0.085f) *l = x < 0 ? 0.83f : 0.49f;
      if (ledge) *l = (y < 0.127f || (fy > 0.5f && fy < 0.543f) || (fy > 0.7f && fy < 0.798f)) ? 1 : 0.51f;
      if (d < 0.048f && fy > 0.59f + d && fy < 0.77f) *l -= d < 0.036f ? 0.19f : -0.09f;
      if (!ledge && moss > 0.68f && y < 0.34f * moss) *l -= 0.1f;
    }
    float course = fy * 43;
    *l += 0.18f * (stone - 0.5f) + 0.09f * (chips - 0.5f);
    if (course - floorf(course) < 0.07f) *l *= 0.87f;
    if (fy > PAR_GROUND_ARCH) *a = 1, *l = par_ground_luma(fx, fy, PAR_GROUND_ARCH, 320);
    break;
  }
  case PAR_TREES: {
    if (fy > PAR_GROUND_TREES) { *a = 1; *l = par_ground_luma(fx, fy, PAR_GROUND_TREES, 148); break; }
    /* Offset fans of foliage with trailing lichen. Sample bark, leaf
     * clusters and individual leaf edges once per position, not per bough. */
    float leaf = vnoise(fx * 500 + fy * 62, fy * 230, 143, 500);
    float tuft = fbm(fx * 56 - fy * 9, fy * 38, 137, 3, 56);
    float rag = 0.6f * tuft + 0.4f * leaf;
    float trail = vnoise(fx * 200 + tuft, fy * 9, 234, 200);
    float bark = vnoise(fx * 390 + 2 * trail, fy * 11, 231, 390);
    for (int t = 0; t < 9; t++) {
      float cx = ((float)t + 0.2f + 0.6f * hash2(t, 7, 110)) / 9, h = 0.35f + 0.45f * hash2(t, 8, 111), tw = 0.004f + 0.006f * hash2(t, 9, 112);
      float ctop = 1 - h, dx = wrapdx(fx, cx), lean = (hash2(t, 10, 113) - 0.5f) * 0.03f;
      if (fabsf(dx) > 0.25f * h + 0.02f || fy < ctop - h * 0.12f) continue;
      float height = (fy - ctop) / h;
      float bend = (hash2(t, 0, 230) - 0.5f) * 0.045f;
      float tx = dx - lean * (1 - height) - bend * sstep(0.15f, 0.46f, height) * sstep(PAR_GROUND_TREES, ctop + 0.46f * h, fy);
      float flare = 1 + 1.5f * height + 3 * sstep(PAR_GROUND_TREES - 0.08f, PAR_GROUND_TREES, fy);
      bool foot = t != PAR_LIFT_TREE || !par_lift_rows || fy < PAR_GROUND_TREES - (float)par_lift_rows / 512;
      if (height > 0.14f && foot && fabsf(tx) < tw * (flare + 0.38f * (trail - 0.5f))) {
        *a = 1;
        *l = 0.51f + 0.15f * bark + 0.25f * sstep(tw * flare, -tw * flare, tx * 1.5f);
      }
      if (height > 0.65f) continue;
      for (int c = 0; c < 8; c++) {
        float side = c % 2 ? 1 : -1;
        float reach = h * (0.024f + 0.091f * hash2(t, 20 + c, 114));
        float cy = 0.073f + 0.035f * c + 0.088f * hash2(t, 30 + c, 115);
        float bx = lean * (1 - cy) + bend * 0.7f;
        float rx = (dx - bx) * side, ry = height - cy;
        if (rx < -0.06f * h || rx > reach + 0.11f * h) continue;
        float u = rx / reach;
        if (u > -0.12f && u < 1 && fabsf(ry - 0.18f * (1 - u) * (1 - 0.56f * u)) * h < tw * (2 - u * 1.7f)) {
          *a = 1; *l = 0.59f + 0.18f * bark;
        }
        float radius = 0.053f + 0.05f * hash2(t, 40 + c, 116);
        float x = (rx - reach) / (h * radius);
        float y = ry / radius + 0.15f * x;
        float fringe = 1.32f * (rag - 0.48f);
        float edge = 0.88f + fringe - x * x;
        if (edge <= 0 || y < -edge) continue;
        float tassel = 2.1f * sstep(0.56f, 0.95f, trail) * edge;
        if (y < edge + tassel && leaf + tuft > 0.29f) {
          *a = 1;
          *l = 0.55f + 0.30f * sstep(edge, -edge, y) + 0.38f * (rag - 0.25f) + 0.10f * tuft;
        }
      }
    }
    break;
  }
  case PAR_CRYSTAL: { /* spires of crystal, leaning, each with a lit face and a shaded one, out of a floor of rock */
    for (int s = 0; s < 14; s++) {
      float cx = ((float)s + hash2(s, 11, 118)) / 14, h = 0.25f + 0.55f * hash2(s, 12, 119), w = 0.01f + 0.022f * hash2(s, 13, 120);
      float lean = (hash2(s, 14, 121) - 0.5f) * 0.6f, top = 1 - h;
      if (fy < top) continue;
      float t = (fy - top) / h, dx = wrapdx(fx, cx) - lean * w * (1 - t) * 3, half = w * fminf(1, t * 4);
      if (fabsf(dx) < half) {
        float face = dx / half + 0.22f * (1 - t);
        float stria = vnoise(face * 12, t * 5, 390 + s, 0);
        float crack = vnoise(face * 1.5f + t * 15, t * 18, 355 + s, 0);
        *a = 1;
        *l = face < -0.66f ? 0.77f : face < 0 ? 0.91f : face < 0.68f ? 0.61f : 0.72f;
        *l += 0.13f * (stria - 0.5f) + 0.21f * sstep(0.09f, 0, fabsf(face)) + 0.12f * sstep(0.28f, 0, t);
        if (crack > 0.72f) *l += crack > 0.76f ? -0.07f : 0.15f;
        if (fabsf(dx) > half - 0.001f) *l += 0.16f;
      }
    }
    if (fy > PAR_GROUND_CRYSTAL) *a = 1, *l = par_ground_luma(fx, fy, PAR_GROUND_CRYSTAL, 149) - 0.04f;
    break;
  }
  case PAR_MACHINE: { /* gears with spokes, pipes across, chimney stacks, a gantry */
    float lv = 0.75f;
    for (int g = 0; g < 6; g++) {
      float cx = ((float)g + hash2(g, 15, 122)) / 6, cy = 0.42f + 0.38f * hash2(g, 16, 123), r = 0.05f + 0.09f * hash2(g, 17, 124);
      float dx = wrapdx(fx, cx) * 2, dy = fy - cy, d = sqrtf(dx * dx + dy * dy), ang = atan2f(dy, dx);
      float teeth = (float)(10 + (int)(hash2(g, 18, 125) * 8));
      float rt = r * (sinf(ang * teeth) > 0 ? 1.12f : 1.0f);
      bool hole = d < r * 0.72f && d > r * 0.24f && fmodf(ang + 6.2832f, 1.2566f) > 0.42f;
      if (d < rt && !hole) *a = 1, lv = d < r * 0.24f ? 1.0f : 0.7f + 0.24f * sstep(r, -r, dy);
    }
    for (int p = 0; p < 4; p++) {
      float py = 0.3f + 0.5f * hash2(p, 19, 126), pw = 0.012f + 0.01f * hash2(p, 20, 127);
      /* Ribbed collars and a narrow reflection down each brass pipe. */
      float joint = fabsf(fmodf(fx * (7 + p) + 0.21f * p, 1) - 0.5f);
      float dy = (fy - py) / pw;
      if (fabsf(dy) < (joint < 0.04f ? 1.35f : 1)) {
        *a = 1;
        lv = 0.59f + 0.27f * sstep(0.65f, -0.4f, dy) + 0.21f * sstep(0.45f, 0, fabsf(dy + 0.44f));
        if (joint < 0.04f) lv += joint < 0.026f ? 0.08f : -0.2f;
      }
      float sx = ((float)p + hash2(p, 21, 128)) / 4, sw = 0.01f + 0.012f * hash2(p, 22, 129), st = 0.1f + 0.3f * hash2(p, 23, 130);
      float x = wrapdx(fx, sx) / sw, y = fy - st;
      float row = fmodf(y, 0.09f);
      bool ring = y < 0.03f || row < 0.012f;
      if (y > 0 && fabsf(x) < (y < 0.03f ? 1.5f : ring ? 1.16f : 1)) {
        *a = 1;
        lv = 0.6f + 0.28f * sstep(0.8f, -0.65f, x) + 0.13f * sstep(0.38f, 0, fabsf(x + 0.47f));
        if (ring) lv += row < 0.006f ? 0.2f : -0.15f;
        else if (fabsf(x - 0.28f) < 0.18f && row > 0.03f && row < 0.073f) lv *= 0.59f;
      }
    }
    if (fy > 0.82f && fy < 0.84f && fmodf(fx * 60, 1) > 0.15f) *a = 1, lv = 0.82f;
    if (fy > 0.9f) *a = 1, lv = 0.7f;
    *l = lv;
    break;
  }
  default: { /* growth hanging from above: roots and vines, and rock dripping into stalactites */
    float len = 0.15f + 0.4f * fbm(fx * 18, 3, 104, 3, 18) * fbm(fx * 4, 7, 105, 2, 4) * 2;
    float strand = 0.5f + 0.5f * sinf(fx * 220 + fbm(fx * 9, fy * 4, 106, 2, 9) * 4);
    *a = sstep(len + 0.02f, len - 0.02f, fy) * sstep(0.2f, 0.6f, strand + 0.4f * (1 - fy / (len + 0.01f)));
    for (int s = 0; s < 10; s++) {
      float cx = ((float)s + hash2(s, 24, 131)) / 10, h = 0.15f + 0.35f * hash2(s, 25, 132), w = 0.01f + 0.015f * hash2(s, 26, 133);
      float d = wrapd(fx, cx);
      if (fy < h && d < w * (1 - fy / h)) *a = 1, *l = d < w * 0.3f ? 0.95f : 0.72f;
    }
    *a = fmaxf(*a, sstep(0.1f, 0.06f, fy));
    break;
  }
  }
}

/* a family's rows (cw_parallel_for: each pixel is a pure function of its place and the family, written once: the same
 * bits on any thread) */
typedef struct par_rows_ctx { int k; uint8_t *px; } par_rows_ctx;
static void par_rows(int y0, int y1, int worker, void *vctx) {
  (void)worker;
  const par_rows_ctx *c = vctx;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < 1024; x++) {
      float a = 0, l = 0; /* four samples a pixel: smooth edges */
      for (int q = 0; q < 4; q++) {
        float sa, sl;
        par_pixel(c->k, ((float)x + 0.25f + 0.5f * (float)(q & 1)) / 1024, ((float)y + 0.25f + 0.5f * (float)(q >> 1)) / 512, &sa, &sl);
        a += sa * 0.25f, l += sl * sa;
      }
      uint8_t *o = c->px + 4 * (y * 1024 + x);
      o[0] = o[1] = o[2] = u8(a > 0 ? l / (a * 4) : 0.8f), o[3] = u8(a);
    }
}
static void make_par_one(int k, uint8_t *px) {
  par_rows_ctx ctx = { k, px };
  cw_parallel_for(512, 4, par_rows, &ctx);
  if (A.par[k].id) cw_texture_destroy(A.par[k]);
  A.par[k] = cw_texture_from_pixels(1024, 512, px, &(cw_texture_desc){ .repeat = true });
  const char *dump = getenv("LANTERNFALL_PAR_DUMP"); /* (the grounding gate, natively: each family's pixels, raw RGBA rows) */
  if (dump) {
    char path[512];
    snprintf(path, sizeof path, "%s/par%d.rgba", dump, k);
    FILE *f = fopen(path, "wb");
    if (f) fwrite(px, 1, 1024 * 512 * 4, f), fclose(f);
  }
}
static void make_parallax_begin(void) {
  if (getenv("LANTERNFALL_PAR_LIFT")) par_lift_rows = atoi(getenv("LANTERNFALL_PAR_LIFT"));
}
/* the trees painted again with one trunk stopped `rows` texture rows above the ground (the gate's control; 0 restores) */
void art_par_lift(int rows) {
  par_lift_rows = rows;
  make_par_one(PAR_TREES, par_px);
}
int art_par_lift_rows(void) { return par_lift_rows; }

/* what stands in a family: each feature's foot on the ground line, in texture shares (x across the wrap, hw its half
 * width there), as the painter places them. The ridges and the hanging growth have none. */
int art_par_features(int k, par_feature *out, int max) {
  int n = 0;
  switch (k) {
  case PAR_TREES:
    for (int t = 0; t < 9 && n < max; t++) {
      float cx = ((float)t + 0.2f + 0.6f * hash2(t, 7, 110)) / 9, h = 0.35f + 0.45f * hash2(t, 8, 111), tw = 0.004f + 0.006f * hash2(t, 9, 112);
      float ctop = 1 - h, lean = (hash2(t, 10, 113) - 0.5f) * 0.03f, g = PAR_GROUND_TREES;
      float flare = 1.0f + 1.5f * (g - ctop) / h + 3;
      float x = cx + lean * (1 - g) / h;
      out[n++] = (par_feature){ .x = x - floorf(x), .hw = tw * flare, .top = ctop, .id = t };
    }
    break;
  case PAR_CRYSTAL:
    for (int s = 0; s < 14 && n < max; s++) {
      float cx = ((float)s + hash2(s, 11, 118)) / 14, h = 0.25f + 0.55f * hash2(s, 12, 119), w = 0.01f + 0.022f * hash2(s, 13, 120);
      float lean = (hash2(s, 14, 121) - 0.5f) * 0.6f, top = 1 - h, g = PAR_GROUND_CRYSTAL, t = (g - top) / h;
      float x = cx + lean * w * (1 - t) * 3;
      out[n++] = (par_feature){ .x = x - floorf(x), .hw = w * fminf(1, t * 4), .top = top, .id = s };
    }
    break;
  case PAR_ARCH:
    for (int b = 0; b < 7 && n < max; b++) out[n++] = (par_feature){ .x = (float)b / 7, .hw = 0.13f / 7, .top = 0.2f + 0.2f * hash2(b, 4, 106), .id = b };
    break;
  case PAR_MACHINE:
    for (int p = 0; p < 4 && n < max; p++) {
      float sx = ((float)p + hash2(p, 21, 128)) / 4, sw = 0.01f + 0.012f * hash2(p, 22, 129), st = 0.1f + 0.3f * hash2(p, 23, 130);
      out[n++] = (par_feature){ .x = sx, .hw = sw, .top = st, .id = p };
    }
    break;
  default: break;
  }
  return n;
}
