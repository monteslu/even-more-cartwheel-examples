/* emberthrone: the world. One terrain under four regions joined by stairs, ramps, a passage behind a cracked wall, a
 * shortcut door and a gate that wants two keys:
 *
 *   the meadow (south, the start)   rolling green, a ruined village, the first shrine, stairs up north to the canyon,
 *                                   a door east to the marsh (opened from the marsh side), the keep's gate west
 *   the canyon (north)              amber sandstone floor under violet cliffs, a terrace with the maul's chest, a
 *                                   ledge with a heart, the Thornwarden's ring of pillars up its north stairs, and a
 *                                   passage east to the marsh behind a cracked wall only the maul breaks
 *   the marsh (east)                teal pools and stilt trees, the Tidecaller's marble temple at its south end
 *   the keep (west)                 a red stone keep on an ember hill: a courtyard, a long walled ramp, the Ember
 *                                   King's throne top
 *
 * Everything is built here from tables at start-up, the same on every host: the terrain's heights and paint (a
 * function of x and z, cw_math only), the buildings as boxes (merged per material and region for drawing, one static
 * body per region for collision), the props as glTF instances seated on the ground they stand on (world_props lists
 * them for the grounding check), and the objects the rules touch (g_obj). Paging: the props, buildings and foes of a
 * region more than one step from the player's are hidden and still. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cartwheel/debug.h"
#include "cartwheel/environment.h"
#include "cartwheel/gpu.h"
#include "cartwheel/jobs.h"
#include "cartwheel/physics_nodes.h"
#include "cartwheel/profile.h"
#include "cartwheel/quality.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/terrain.h"
#include "cartwheel/vfs.h"
#include "cartwheel/water.h"
#include "../common/coplanar.h"
#include "cartwheel/platform.h"
#include "game.h"

const char *const REGION_NAME[RG_COUNT] = { "THE GREEN HOLLOW", "THE AMBER CANYON", "THE TIDEMARSH", "THE EMBER KEEP", "THE FROSTSPINE HEIGHTS", "THE UNDERWAY", "THE WINDWARD SPIRE", "THE GLOWCAP WOOD" };

wobj g_obj[MAXOBJ];
int g_nobj;
wfoe g_foe[MAXE];
int g_nfoe;
wroute g_route[256];
int g_nroute;
int g_world_paged;

static cw_tree *W_tree;
static cw_terrain *W_terrain;
static cw_world3d W_phys;
static bool portrait_active, no_focus;
static cw_node W_root, W_env, W_sun, W_sky, W_post, W_haze;
static cw_node W_region_node[RG_COUNT];
static bool W_still; /* the regions' world matrices kept here (world_still) */
static void cmd_still(int argc, const char **argv, cw_reply *r);
static uint32_t W_hash;

cw_world3d world_phys(void) { return W_phys; }
uint32_t world_hash(void) { return W_hash; }

/* ── noise (integer hashing and cw maths: the same bits everywhere) ── */
static float hash01(int x, int z, uint32_t s) {
  uint32_t h = (uint32_t)x * 0x85EBCA77u ^ (uint32_t)z * 0xC2B2AE3Du ^ s * 0x9E3779B1u;
  h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12, h *= 0x297A2D39u, h ^= h >> 15;
  return (float)(h >> 8) / 16777216.0f;
}
static float vnoise(float x, float z, uint32_t s) {
  float fx = floorf(x), fz = floorf(z);
  int ix = (int)fx, iz = (int)fz;
  float u = x - fx, v = z - fz;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  float a = hash01(ix, iz, s), b = hash01(ix + 1, iz, s), c = hash01(ix, iz + 1, s), d = hash01(ix + 1, iz + 1, s);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static float fbm(float x, float z, uint32_t s, int oct) {
  float sum = 0, amp = 0.5f, norm = 0;
  for (int o = 0; o < oct; o++) sum += vnoise(x, z, s + (uint32_t)o * 31u) * amp, norm += amp, x *= 2.03f, z *= 2.03f, amp *= 0.5f;
  return sum / norm;
}
static float smooth01(float e0, float e1, float x) { return cw_smoothstep(e0, e1, x); }

/* the flora's species (see flora at the end), and the trees the builders set by hand */
enum { SP_OAK, SP_BIRCH, SP_ASPEN, SP_WILLOW, SP_PINE, SP_FIR, SP_WINDSWEPT, SP_DEEPWOOD, SP_GLOWCAP, SP_COUNT };
static const char *const SP_FILE[SP_COUNT] = { "flora_oak", "flora_birch", "flora_aspen", "flora_willow", "flora_pine", "flora_fir", "flora_windswept", "flora_deepwood", "flora_glowcap" };
typedef struct fixedtree { int rg, sp; float x, z, s; } fixedtree;
static fixedtree FIXED[96];
static int nfixed;
static void flora_fixed(int rg, int sp, float x, float z, float s) { if (nfixed < (int)CW_ARRAY_LEN(FIXED)) FIXED[nfixed++] = (fixedtree){ rg, sp, x, z, s }; }

/* ── the shape of the land ─────────────────────────────────────────── */
typedef struct zone { int rect; float cx, cz, rx, rz, h, fall, noise; int region, paint; } zone;
/* paint: the terrain layer the zone's flat ground takes (0 grass, 1 meadow flowers, 2 path, 3 sand, 4 rock, 5 mud,
 * 6 cobble, 7 ash) */
static const zone ZONES[] = {
  { 0, 160, 252, 72, 62, 12, 26, 2.2f, RG_MEADOW, 0 },     /* the meadow bowl (rolling: its paths are laid flat by their ramps) */
  { 1, 160, 132, 44, 46, 20, 7, 0.5f, RG_CANYON, 3 },      /* the canyon floor */
  { 0, 160, 70, 19, 19, 27, 4, 0.0f, RG_CANYON, 6 },       /* the Thornwarden's ring */
  { 1, 207, 104, 12, 11, 26, 12, 0.2f, RG_CANYON, 3 },      /* spread the 6 m rise around the chest over 12 m for dodges */
  { 1, 121, 112, 6, 8, 25, 3, 0.0f, RG_CANYON, 3 },        /* the west ledge (a heart) */
  { 0, 268, 212, 46, 88, 7.4f, 18, 1.5f, RG_MARSH, 5 },    /* the marsh basin */
  { 0, 249, 142, 6, 6, 9.2f, 4, 0.0f, RG_MARSH, 0 },       /* the marsh shrine's knoll */
  { 0, 300, 188, 6, 6, 9.6f, 4, 0.3f, RG_MARSH, 0 },       /* the charm's island */
  { 1, 276, 276, 19, 17, 11, 3, 0.0f, RG_MARSH, 6 },       /* the temple court */
  { 0, 60, 168, 46, 82, 19, 16, 1.0f, RG_KEEP, 7 },        /* the keep hill */
  { 1, 64, 206, 17, 13, 22, 3, 0.0f, RG_KEEP, 6 },         /* the courtyard */
  { 1, 55, 108, 16, 16, 30, 3, 0.0f, RG_KEEP, 6 },         /* the throne top */
  { 0, 432, 118, 62, 56, 46, 14, 2.0f, RG_HEIGHTS, 1 },    /* the frostspine heights: a snowy plateau east of the canyon */
  { 1, 270, 66, 7, 30, 20, 4, 0.4f, RG_HEIGHTS, 4 },       /* the gorge the cliff path bridges (its floor a way of its own) */
  { 1, 176, 360, 7, 36, 6, 3, 0.0f, RG_UNDER, 2 },         /* the underway: a cutting under the hollow's south hills, roofed */
  { 0, 195, 474, 72, 56, 16, 18, 1.2f, RG_SPIRE, 0 },      /* the windward spire's downs */
  { 1, 202, 470, 11, 11, 16, 3, 0.0f, RG_SPIRE, 6 },       /* the spire's court */
  { 0, 482, 336, 86, 96, 13, 20, 2.0f, RG_WOOD, 5 },       /* the glowcap wood */
};
#define NZONES ((int)(sizeof ZONES / sizeof ZONES[0]))
/* ramps: the ground along a segment, at a height running from one end to the other (stairs get a ramp 0.35 m under
 * their steps so the steps cover it) */
typedef struct ramp { float ax, az, ah, bx, bz, bh, hw, edge; int paint; } ramp;
static const ramp RAMPS[] = {
  { 160, 211, 12.2f, 160, 178, 19.65f, 3.2f, 3, 2 },       /* meadow to canyon (stairs) */
  { 160, 103, 19.65f, 160, 86, 26.65f, 3.2f, 3, 2 },       /* canyon to the ring (stairs) */
  { 180, 126, 20, 199, 108, 26, 3.2f, 4.5f, 3 },              /* canyon to the terrace */
  { 133, 142, 19.65f, 124, 121, 24.65f, 2.2f, 2, 3 },      /* canyon to the west ledge (stairs) */
  { 198, 136, 20, 244, 141, 9.2f, 3.2f, 4, 2 },            /* canyon to the marsh (the passage) */
  { 272, 246, 7.6f, 274, 259, 11, 3.5f, 3, 2 },            /* marsh to the temple court */
  { 238, 216, 8.6f, 206, 222, 12.4f, 2.8f, 3, 2 },         /* marsh to the meadow (the shortcut) */
  { 120, 241, 12.2f, 97, 232, 16.5f, 3.2f, 4, 2 },         /* meadow to the keep's gate and up */
  { 97, 232, 16.5f, 80, 214, 22, 3.2f, 4, 6 },
  /* Carry the grade beneath both parapets (5.35 m from the centre).
   * Leave room for the terrain sampler beyond the inside faces. */
  { 63, 192, 22, 58, 125, 30, 5.85f, 3, 6 },
  { 160, 300, 12.6f, 160, 252, 12.2f, 2.0f, 2, 2 },        /* the paths (painted, nearly flat) */
  { 160, 252, 12.2f, 160, 211, 12.2f, 2.0f, 2, 2 },
  { 160, 252, 12.2f, 122, 241, 12.2f, 1.8f, 2, 2 },
  { 160, 252, 12.2f, 205, 228, 12.4f, 1.8f, 2, 2 },
  { 160, 176, 20, 160, 103, 19.65f, 2.0f, 2, 2 },
  { 248, 144, 9.2f, 270, 238, 7.6f, 1.35f, 4, 2 },
  /* the switchbacks up the cliffs from the marsh to the heights */
  { 304, 168, 8.4f, 336, 150, 18, 2.6f, 3, 2 },
  { 336, 150, 18, 316, 126, 28, 2.6f, 3, 2 },
  { 316, 126, 28, 352, 108, 38, 2.6f, 3, 2 },
  { 352, 108, 38, 378, 118, 46, 2.6f, 3, 2 },
  /* the cliff path west from the heights, over the gorge (a bridge), down to the Thornwarden's ring */
  { 376, 98, 46, 300, 70, 44, 2.4f, 3, 4 },
  { 300, 70, 44, 282, 70, 44, 2.4f, 2, 4 },               /* the abutments either side of the bridge */
  { 258, 70, 43.2f, 240, 70, 42, 2.4f, 2, 4 },
  { 240, 70, 42, 214, 68, 38, 2.4f, 3, 4 },
  { 214, 68, 38, 181, 70, 27.2f, 2.6f, 3, 2 },
  /* the gorge floor: from the marsh shrine up under the bridge */
  { 252, 136, 9.4f, 270, 98, 20, 2.4f, 3, 2 },
  /* the underway: down out of the hollow, along the cutting, up onto the spire's downs */
  { 160, 300, 12.6f, 168, 326, 6, 3.0f, 2, 2 },
  { 184, 394, 6, 192, 420, 16, 3.0f, 2, 2 },
  { 192, 420, 16, 200, 458, 16, 1.8f, 2, 2 },
  /* the marsh east to the glowcap wood */
  { 306, 246, 8.2f, 360, 282, 14, 3.0f, 4, 2 },
  { 360, 282, 14, 404, 304, 13, 2.4f, 3, 2 },
};
#define NRAMPS ((int)(sizeof RAMPS / sizeof RAMPS[0]))

static float zone_w(const zone *z, float x, float y) {
  float dx = x - z->cx, dy = y - z->cz, out;
  if (z->rect) {
    float ex = fabsf(dx) - z->rx, ey = fabsf(dy) - z->rz;
    ex = ex > 0 ? ex : 0, ey = ey > 0 ? ey : 0;
    out = sqrtf(ex * ex + ey * ey);
  } else {
    float d = sqrtf((dx / z->rx) * (dx / z->rx) + (dy / z->rz) * (dy / z->rz));
    out = d > 1 ? (d - 1) * (z->rx < z->rz ? z->rx : z->rz) : 0;
  }
  return 1 - smooth01(0, z->fall, out);
}
static float ramp_w(const ramp *r, float x, float z, float *h, float *along) {
  float ex = r->bx - r->ax, ez = r->bz - r->az, l2 = ex * ex + ez * ez;
  float t = ((x - r->ax) * ex + (z - r->az) * ez) / l2;
  float tc = t < 0 ? 0 : t > 1 ? 1 : t;
  float qx = r->ax + ex * tc - x, qz = r->az + ez * tc - z, d = sqrtf(qx * qx + qz * qz);
  *h = r->ah + (r->bh - r->ah) * tc;
  if (along) *along = t;
  return 1 - smooth01(r->hw, r->hw + r->edge, d);
}
/* Signed offset from the Frostspine pass. The last section levels
 * out as it meets the east end of the timber bridge. */
static float pass_offset(float x, float z) {
  return z-70-28*cw_clampf((x-300)/76,0,1);
}
/* the analytic land (the terrain samples it at whole metres) */
static float land_ex(float x, float z, int *paint, int *region, int *over, int *blend) {
  float h = 31 + 9 * fbm(x / 55, z / 55, 7, 4); /* the highlands between the regions */
  float bd = fminf(fminf(x, WORLD_N - x), fminf(z, WORLD_N - z));
  h += 26 * (1 - smooth01(0, 60, bd)) + 10 * fbm(x / 23, z / 23, 9, 3) * (1 - smooth01(0, 90, bd)); /* mountains round the edge, craggy */
  /* From the snow pass the two western corners flanking the keep
   * lined up as a level rim. Cut saddles between oblique buttresses.
   * Fade before the keep grounds and the shelf below its windows. */
  if (x<47 && z<384) {
    float weight=(1-smooth01(16,47,x))*(1-smooth01(335,384,z));
    float fold=fbm(x/16,(z-.5f*x)/32,8027,3);
    float spur=1-fabsf(2*fbm(x/38,(z+.65f*x)/54,8028,4)-1);
    float peak=smooth01(.26f,.8f,fold);
    float crest=32+12*fold+peak*(9+26*spur)+6*spur;
    h=lerpf(h,crest,weight);
  }
  int pt = 4, rg = -1, opt = -1;
  float best = 0, ob = 0;
  for (int i = 0; i < NZONES; i++) {
    const zone *zn = &ZONES[i];
    float w = zone_w(zn, x, z);
    if (w <= 0) continue;
    float target = zn->h + zn->noise * (fbm(x / 18, z / 18, 100 + (uint32_t)i, 3) - 0.5f) * 2;
    h = h + (target - h) * w;
    if (w > 0.5f) pt = zn->paint;
    if (w > best) best = w, rg = zn->region;
  }
  /* A wooded shelf below the western ridge opens the view from the keep. */
  if (x < 46 && z > 118 && z < 246) {
    float cut = smooth01(118,151,z)*(1-smooth01(219,246,z));
    float ridge = 16+10*fbm(x/15,z/18,808,3) + (1-smooth01(0,31,x))*(6+16*fbm(x/9,z/17,809,3));
    h += (ridge-h)*cut*(1-smooth01(42,46,x));
  }
  /* The stair climbs out of a fold in the land. Leave the village and the
   * fighting ground level, with the higher shoulder on the east. */
  if (rg == RG_MEADOW && z < 238 && z > 181) {
    float bank = smooth01(4, 19, fabsf(x - 160)) * (1 - smooth01(22, 47, fabsf(x - 160)));
    float rise = smooth01(181, 204, z) * (1 - smooth01(212, 238, z));
    h += bank * rise * ((x > 160 ? 11 : 7) + 5 * fbm(x / 9, z / 11, 412, 3));
  }
  /* Windward's ridges run obliquely across the downs. The western
   * saddle leaves a view through to the highlands as the stair turns. */
  if (rg == RG_SPIRE && z > 410) {
    static const float spurs[][5] = { /* centre, radii, relief */
      { 151, 458, 22, 38, 20 }, { 168, 441, 13, 25, 9 },
      { 160, 504, 26, 19, 12 }, { 197, 514, 29, 21, 17 },
      { 224, 498, 14, 21, 7 }, { 249, 481, 23, 37, 26 },
      { 228, 431, 26, 19, 13 }, { 207, 431, 12, 21, 7 }
    };
    float warp = fbm(x/11, z/14, 582, 3) - .5f, lift = 0;
    for (int k = 0; k < (int)CW_ARRAY_LEN(spurs); k++) {
      const float *s = spurs[k];
      float dz = z-s[1], u = (x-s[0]+.34f*dz+warp*6)/s[2], v = dz/s[3];
      float m = 1-smooth01(.025f, 1, u*u+v*v);
      lift = fmaxf(lift, m*s[4]);
    }
    float outside = smooth01(13, 21, fmaxf(fabsf(x-202), fabsf(z-470)));
    h += lift * outside * smooth01(410, 424, z) * smooth01(0, .7f, best) * (1 + .56f*warp);
  }
  if (best < 0.5f) { /* the highlands take the colour of the nearest region: grass, sand, moss, ash */
    static const int HIGH[RG_COUNT] = { 0, 3, 0, 7, 1, 2, 0, 5 }; /* (the canyon's sand and the underway's earth: the rock is the kit's, place_cliffs) */
    float bd = 1e30f;
    int nr = 0;
    for (int i = 0; i < NZONES; i++) {
      float d = sqrtf(dist2(x, z, ZONES[i].cx, ZONES[i].cz)) - (ZONES[i].rx + ZONES[i].rz) * 0.5f;
      if (d < bd) bd = d, nr = ZONES[i].region;
    }
    pt = HIGH[nr];
  }
  /* Frostspine. Broken, overlapping ridges rise beyond the firs. Keep
   * the shrine, both houses and the line through the pass on low snow. */
  if (x > 338 && x < 555 && z < 205) {
    static const float peaks[][5] = {
      {387,59,30,31,35}, {402,48,24,35,51}, {426,71,24,20,21},
      {446,48,44,35,63}, {461,60,25,27,46}, {486,78,22,25,25},
      {507,108,34,51,67}, {484,131,24,28,35}, {516,149,37,43,54},
      {472,164,43,29,26}, {438,177,30,27,38}, {407,160,24,24,23},
      {386,141,13,15,11}, {417,90,11,12,6}, {463,118,10,14,6}
    };
    float fold = fbm(x/12,z/10,914,4)-.5f;
    float shear = fbm(x/28,z/24,915,3)-.5f;
    float lift = 0;
    for (int i = 0; i < (int)CW_ARRAY_LEN(peaks); i++) {
      const float *p = peaks[i];
      float dz = z-p[1], v = dz/p[3];
      if (fabsf(v) > 1) continue;
      float u = (x-p[0]+.32f*dz+fold*4)/p[2];
      float d = fmaxf(.78f*fabsf(u)+.7f*fabsf(v), fmaxf(fabsf(u),fabsf(v)));
      lift = fmaxf(lift,p[4]*(1-d));
    }
    h += lift * (1 + .48f*fold + .24f*shear);
    if (lift > 4) pt = 1;
  }
  /* Each hairpin grades its own shoulders. Blend the nearest road
   * heights across the slope between turns before laying the ramps. */
  if (x > 293 && x < 399 && z > 84 && z < 181) {
    float d2 = 625, sum = 0, grade = 0;
    for (int i = 0; i < NRAMPS; i++) {
      const ramp *r = &RAMPS[i];
      if (r->ax < 304 || r->az < 108 || r->az > 168 || r->bx > 378) continue;
      float dx = r->bx-r->ax, dz = r->bz-r->az;
      float t = cw_clampf(((x-r->ax)*dx+(z-r->az)*dz)/(dx*dx+dz*dz),0,1);
      float dd = dist2(x,z,r->ax+t*dx,r->az+t*dz);
      d2 = fminf(dd,d2);
      float k = 1/(1+dd);
      grade += k*k*k*lerpf(r->ah,r->bh,t);
      sum += k*k*k;
    }
    if (sum > 0) grade /= sum;
    float d = sqrtf(d2);
    float edge = 9+9*fbm(x/9,z/10,916,3);
    float weight = (1-smooth01(2.7f,edge,d))*smooth01(293,310,x)*(1-smooth01(169,181,z));
    h = lerpf(h, grade + .15f*d, weight);
    if (grade > 27 && weight > .16f) pt = 1;
  }
  /* The crossing fans out as it reaches the wood. Grade its banks
   * outside the footpath so the rock layers have room to break up. */
  if (x > 312 && x < 416 && z > 226 && z < 340) {
    float u = cw_clampf((x-360)/44, 0, 1);
    float path = x < 360 ? 282+(x-360)*2/3 : 282+22*u;
    float grade = x < 360 ? 14+(x-360)*5.8f/54 : 14-u;
    float bank = fabsf(z-path);
    if (bank < 32) {
      float breadth = 13+18*fbm(x/16,z/13,890,3);
      float w = smooth01(312,339,x)*(1-smooth01(395,416,x))*(1-smooth01(3,breadth,bank));
      h -= fmaxf(0,h-grade)*w;
    }
  }
  /* Rolling buttresses around two low clearings. Keep the approach,
   * the shrine, and both sides of the combat lane free of steep slopes. */
  if (rg == RG_WOOD && x > 398) {
    float centre = x < 445 ? 322+(x-445)*18/41 : 322+(x-445)*40/65;
    float bank = z-centre;
    float fold = fbm(x/12,z/10,871,3)-.5f;
    float shoulder = smooth01(6,23,fabsf(bank)+fold*6)*(1-smooth01(26,61,fabsf(bank)));
    float rise = 4+12*fbm(x/23,z/28,874,3)+5*fold;
    float gap = 1-.86f*(1-smooth01(4,19,fabsf(x-(bank<0 ? 496 : 462))));
    float backdrop = 16*smooth01(514,546,x)*(1-smooth01(547,569,x));
    h += smooth01(398,416,x)*smooth01(.1f,.9f,best)*(rise*shoulder*gap + backdrop*(.83f+fold));
  }
  /* A notch in the ridge opens the sky behind the crescent. The
   * court and the top of the quay stay on their level terrace. */
  if (z > 293 && z < 390 && x > 213 && x < 349) {
    float u = fabsf(x-276+(z-293)*.1f+6*(fbm(x/13,z/11,587,3)-.5f));
    float cut = smooth01(293,303,z)*(1-smooth01(347,390,z))*(1-smooth01(12,48,u));
    h -= cut*fmaxf(0,h-12-6*fbm(x/18,z/15,588,3));
  }
  /* The cliff road is cut into the north wall. Spurs widen its
   * exposed lip, then taper away before the gorge and switchbacks. */
  if (x>281 && x<380 && z>34 && z<120) {
    float t=cw_clampf((x-300)/76,0,1);
    float side=pass_offset(x,z), d=fabsf(side);
    float grade=44+2*t;
    float fold=fbm((x+.41f*side)/8,z/12,8024,4);
    float extent=smooth01(281,292,x)*(1-smooth01(363,380,x));
    float shoulder=side<0 ? 26+8*fold : 9+12*fold;
    float weight=extent*(1-smooth01(3,shoulder,d));
    float crest=fbm((x+.62f*side)/19,z/23,8025,3);
    float rise=side<0 ? (1+17*crest+7*(fold-.5f))*smooth01(3+3*fold,14,d)
                      : (fold-.55f)*fmaxf(0,d-3);
    h=lerpf(h,grade+rise,weight);
    if (weight>.16f) pt=1;
  }
  /* Splay the rock at the mouths of the cutting. The inner ramp
   * still defines the road bed and its painted width. */
  if ((z > 290 && z < 337 && x > 132 && x < 198) ||
      (z > 383 && z < 432 && x > 155 && x < 222)) {
    bool north = z < 360;
    float u = cw_clampf((z-(north ? 300 : 394))/26, 0, 1);
    float path = (north ? 160 : 184) + 8*u;
    float grade = north ? 12.6f-6.6f*u : 6+10*u;
    float rock = fbm(x/7, z/9, 223, 3);
    float wing = 1-smooth01(3, 14+10*rock, fabsf(x-path));
    float end = north ? smooth01(290,300,z)*(1-smooth01(327,337,z)) :
                        smooth01(383,393,z)*(1-smooth01(420,432,z));
    if (h > grade) h -= wing*end*(h-grade);
    if (!north && z > 388) {
      /* The shelf widens towards the daylight. Soil between the path
       * and the cliff is shallow enough for a broken ribbon of turf. */
      float d = fabsf(x-path);
      float shelf = (1-smooth01(4.5f,9+5*rock,d))*smooth01(388,395,z)*end;
      h = lerpf(h,grade+(.38f+.52f*rock)*fmaxf(0,d-3),shelf);
      if (d < 6+3*rock && z > 391) pt = 0;
      /* Break up the level skyline with two offset ridges. Keep the
       * spire visible in the saddle as the road crests. */
      float flank = smooth01(5,15,d)*(1-smooth01(15,25,d));
      float along = z + (x < path ? -6 : 2);
      float crest = 1-smooth01(0,13,fabsf(along-399));
      h += flank*end*(crest*(9+12*rock)-5+6*(rock-.5f));
    }
  }
  for (int i = 0; i < NRAMPS; i++) {
    float rh;
    float w = ramp_w(&RAMPS[i], x, z, &rh, NULL);
    if (w <= 0) continue;
    bool crossing = RAMPS[i].ax == 248 && RAMPS[i].az == 144;
    if (crossing) {
      float edge = fbm(x/6,z/7,586,3)-.5f;
      w = cw_clampf(w+1.3f*edge*w*(1-w),0,1);
    }
    h += (rh-h)*w;
    if (crossing) {
      /* Gravel gives way to patches of silt under the water. */
      float depth = smooth01(-.30f, .18f, MARSH_WATER-h);
      float silt = fbm(x/3, z/4, 732, 3);
      float verge = fabsf(x-248-(z-144)*22/94+.64f*cw_sin(z*.52f));
      w *= (1-.52f*smooth01(.4f, 2.9f, verge))*(1-depth*(.3f+.7f*smooth01(.23f, .72f, silt)));
    }
    /* Let the worn strip wander inside the level road bed. */
    if (rg == RG_MEADOW && RAMPS[i].ax == 160 && RAMPS[i].bx == 160 && z >= 211 && z <= 300 && RAMPS[i].az >= 252) {
      float bend = 1.6f * (vnoise(0, z / 9, 419) - 0.5f);
      float edge = fbm(x / 4, z / 5, 420, 3);
      w = fminf(w, 1 - smooth01(0.35f + edge, 2.1f + edge, fabsf(x - 160 - bend)));
    }
    if (RAMPS[i].az == 394) {
      float t = cw_clampf((z-394)/26,0,1);
      float edge = fbm(x/3,z/4,1941,3);
      float offset = .76f*cw_sin(6.3f*t);
      float width = 1.05f+edge+.62f*(1-t);
      w = fminf(w,1-smooth01(width-.62f,width+.64f,fabsf(x-184-8*t-offset)));
    }
    if (RAMPS[i].ax >= 304 && RAMPS[i].az >= 108 && RAMPS[i].az <= 168 && rh > 25) {
      float snow = smooth01(25,42,rh);
      float drift = fbm(x/4,z/5,917,3);
      w *= 1-snow*smooth01(.42f,.7f,drift);
    }
    if (w > 0.7f) pt = RAMPS[i].paint, ob = 0;
    else if (w > 0.45f && (w - 0.45f) / 0.25f > ob) ob = (w - 0.45f) / 0.25f, opt = RAMPS[i].paint; /* a soft edge into what is beside it (narrow: a blended texel reads two layers) */
  }
  /* Packed soil shows through the broken rim of the treasury floor. */
  if (rg==RG_CANYON && x>196 && x<218 && z>96 && z<113) {
    float margin=fminf(x-196,113-z) + 2*fbm(x/4,z/3,1560,2);
    if (margin>3) pt=2, ob=0;
    else if (margin>1) opt=2, ob=.5f*(margin-1);
  }
  /* A worn spur joins the shrine to the cart track. */
  if (x > 186 && x < 199 && z > 433 && z < 456) {
    float t = cw_clampf((z-436)/12,0,1);
    float d = sqrtf(dist2(x,z,195.4f-t*4.6f,436+12*t));
    if (d < 1.36f+.72f*fbm(x/3,z/4,1956,3)) pt = 2, ob = 0;
  }
  if (paint) *paint = pt;
  if (region) *region = rg;
  if (over) *over = opt == pt ? pt : opt;
  if (blend) *blend = opt == pt ? 0 : (int)(ob * 255);
  return h;
}
static float land(float x, float z, int *paint, int *region) { return land_ex(x, z, paint, region, NULL, NULL); }
float world_height(float x, float z) { return W_terrain ? cw_terrain_height_at(W_terrain, x, z) : land(x, z, NULL, NULL); }

int world_region_at(float x, float z) {
  /* the strongest zone; between them, the nearest zone centre */
  int rg = -1;
  land(x, z, NULL, &rg);
  if (rg >= 0) return rg;
  float bd = 1e30f;
  for (int i = 0; i < NZONES; i++) {
    float d = dist2(x, z, ZONES[i].cx, ZONES[i].cz);
    if (d < bd) bd = d, rg = ZONES[i].region;
  }
  return rg < 0 ? 0 : rg;
}

/* ── geometry: boxes merged per material and region ─────────────────── */
typedef struct mbuf { float *p, *n, *uv, *c; uint32_t *ix; int nv, ni, cv, ci; } mbuf;
static mbuf MB[RG_COUNT][MT_COUNT];
static void mb_reserve(mbuf *b, int nv, int ni) {
  if (b->nv + nv > b->cv) {
    b->cv = (b->nv + nv) * 2 + 256;
    b->p = realloc(b->p, sizeof(float) * 3 * (size_t)b->cv), b->n = realloc(b->n, sizeof(float) * 3 * (size_t)b->cv), b->uv = realloc(b->uv, sizeof(float) * 2 * (size_t)b->cv);
    b->c = realloc(b->c, sizeof(float) * 3 * (size_t)b->cv);
  }
  if (b->ni + ni > b->ci) b->ci = (b->ni + ni) * 2 + 384, b->ix = realloc(b->ix, sizeof(uint32_t) * (size_t)b->ci);
}
/* the merged buildings' vertex colour (their material multiplies it in): each block a little lighter or darker, warmer
 * or cooler than the next (a long wall of one texture stops reading as one repeat), and every face darker and damper
 * toward the ground it stands on (rain splash, soil and moss creeping up the foot of a wall), fading out 1.6 m up.
 * MB_DAMP is the colour the foot goes to. Only the merged world meshes draw it; a barrier's own mesh ignores it. */
static float MB_DAMP[3] = { 0.6f, 0.64f, 0.5f };
static void mb_colour(float *out, float wx, float wy, float wz, float cx, float cy, float cz) {
  float k = hash01((int)(cx * 7.3f), (int)(cz * 5.1f + cy * 3.7f), 4401), w = hash01((int)(cx * 3.1f), (int)(cz * 9.7f), 4402);
  float b = 0.86f + 0.22f * k, warm = (w - 0.5f) * 0.07f;
  float a = wy - (W_terrain ? world_height(wx, wz) : wy), g = 1 - cw_clampf(a / 1.6f, 0, 1);
  g = g * g;
  for (int i = 0; i < 3; i++) {
    float c = b * (1 + (i == 0 ? warm : i == 2 ? -warm : 0));
    out[i] = c * (1 + (MB_DAMP[i] - 1) * g);
  }
}
/* a box: centre, half sizes, yaw; uv from world metres on each face (tile metres per repeat) */
static void mb_box(mbuf *b, float cx, float cy, float cz, float hx, float hy, float hz, float yaw, float tile) {
  float s = cw_sin(yaw), c = cw_cos(yaw);
  static const int F[6][4][3] = { { { 1, -1, 1 }, { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 } }, { { -1, -1, -1 }, { -1, -1, 1 }, { -1, 1, 1 }, { -1, 1, -1 } },
                                  { { -1, 1, 1 }, { 1, 1, 1 }, { 1, 1, -1 }, { -1, 1, -1 } }, { { -1, -1, -1 }, { 1, -1, -1 }, { 1, -1, 1 }, { -1, -1, 1 } },
                                  { { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } }, { { 1, -1, -1 }, { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 } } };
  static const float N[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  mb_reserve(b, 24, 36);
  for (int f = 0; f < 6; f++) {
    uint32_t base = (uint32_t)b->nv;
    for (int k = 0; k < 4; k++) {
      float lx = (float)F[f][k][0] * hx, ly = (float)F[f][k][1] * hy, lz = (float)F[f][k][2] * hz;
      float wx = cx + lx * c + lz * s, wz = cz - lx * s + lz * c, wy = cy + ly;
      float *p = b->p + 3 * b->nv, *n = b->n + 3 * b->nv, *uv = b->uv + 2 * b->nv;
      p[0] = wx, p[1] = wy, p[2] = wz;
      mb_colour(b->c + 3 * b->nv, wx, wy, wz, cx, cy, cz);
      n[0] = N[f][0] * c + N[f][2] * s, n[1] = N[f][1], n[2] = -N[f][0] * s + N[f][2] * c;
      /* the face's two axes, in the box's frame (so a wall's courses stay level along it) */
      float u = f < 2 ? lz : lx, v = f == 2 || f == 3 ? lz : ly;
      if (f == 1 || f == 4) u = f == 1 ? lz : lx; /* (mirrored faces keep their direction) */
      float off = f < 2 ? cx * 0.37f + cz * 0.61f : cx * 0.53f + cz * 0.29f;
      uv[0] = (u + off) / tile, uv[1] = -(v + (f == 2 || f == 3 ? 0 : cy)) / tile;
      b->nv++;
    }
    uint32_t q[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
    memcpy(b->ix + b->ni, q, sizeof q), b->ni += 6;
  }
}

/* collision: one static body per region, every box a shape on it */
static cw_body3d W_body[RG_COUNT];
static void col_box(int rg, float cx, float cy, float cz, float hx, float hy, float hz, float yaw) {
  if (!cw_body3d_valid(W_body[rg])) {
    cw_body3d_def bd = cw_body3d_default_def();
    bd.type = CW_BODY_STATIC;
    bd.name = "region";
    W_body[rg] = cw_body3d_create(W_phys, &bd);
  }
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material.friction = 0.6f;
  float s, c;
  cw_sincos(yaw * 0.5f, &s, &c);
  cw_shape3d_box(W_body[rg], &sd, (t3_vec3){ hx, hy, hz }, (cw_xform3){ .p = { cx, cy, cz }, .q = { 0, s, 0, c } });
  W_hash = (W_hash ^ (uint32_t)(int)(cx * 100 + cz * 37 + cy * 11)) * 16777619u;
}

/* the box catalogue: each box remembers its region and material; walkable tops are found by world_ground */
typedef struct sbox { float cx, cy, cz, hx, hy, hz, yaw; int rg, mt; bool span; } sbox;
static bool g_span; /* boxes added while set are spans (a bridge deck): they stand on their ends */
static bool g_nodraw; /* boxes added while set collide and are catalogued but draw nothing (the kit's buildings draw over them) */
static sbox *BOX;
static int nbox, capbox;
static void box_add(int rg, int mt, float cx, float cy, float cz, float hx, float hy, float hz, float yaw, bool solid) {
  if (nbox == capbox) capbox = capbox * 2 + 256, BOX = realloc(BOX, sizeof(sbox) * (size_t)capbox);
  BOX[nbox++] = (sbox){ cx, cy, cz, hx, hy, hz, yaw, rg, mt, g_span };
  static const float TILE[MT_COUNT] = { 2.6f, 2.2f, 2.6f, 2.4f, 1.6f, 2.0f, 3.6f };
  if (!g_nodraw) mb_box(&MB[rg][mt], cx, cy, cz, hx, hy, hz, yaw, TILE[mt]);
  if (solid) col_box(rg, cx, cy, cz, hx, hy, hz, yaw);
}
/* the lowest terrain under a footprint (a box sinks to it so no edge hangs in the air) */
static float ground_min(float cx, float cz, float hx, float hz, float yaw) {
  float s = cw_sin(yaw), c = cw_cos(yaw), lo = 1e30f;
  for (int i = -2; i <= 2; i++)
    for (int k = -2; k <= 2; k++) {
      float lx = hx * (float)i / 2, lz = hz * (float)k / 2;
      float h = world_height(cx + lx * c + lz * s, cz - lx * s + lz * c);
      if (h < lo) lo = h;
    }
  return lo;
}
static float ground_max(float cx, float cz, float hx, float hz, float yaw) {
  float s = cw_sin(yaw), c = cw_cos(yaw), hi = -1e30f;
  for (int i = -2; i <= 2; i++)
    for (int k = -2; k <= 2; k++) {
      float lx = hx * (float)i / 2, lz = hz * (float)k / 2;
      float h = world_height(cx + lx * c + lz * s, cz - lx * s + lz * c);
      if (h > hi) hi = h;
    }
  return hi;
}
/* drawn-only trim on a wall (no body, no walkable top, not in the box catalogue: collision, the ground the rules read and
 * the grounding check's boxes are the wall's own): a base course standing proud of the face at the foot, a coping of
 * flagstones overhanging the top, piers (buttresses) along a long wall rising a little over it, quoins at its ends, and
 * on the keep's tall walls merlons along the coping. Every piece breaks the slab's silhouette or its long flat face; all
 * of them stand on or in the wall or sink into the ground under it, so nothing floats. */
static bool g_kit; /* walls built while set are a house's: the village kit's modules draw over their boxes (house) */
static float g_kit_cx, g_kit_cz, g_kit_top;
static void kit_wall(int rg, float cx, float cz, float len, float thick, float yaw, float lo, float top);
static void wall_trim(int rg, int mt, float cx, float cz, float len, float thick, float yaw, float lo, float hi, float h) {
  float c = cw_cos(yaw), s = cw_sin(yaw), foot = hi - h;
  if (g_kit && g_kit_top) return;
  if (g_kit) { /* a house's wall: only quoins, closing the ends of the kit's modules (their brick and plaster are two faces) */
    if (len > 0.9f)
      for (int e = -1; e <= 1; e += 2) {
        float d = (float)e * (len / 2 - 0.28f), qt = fmaxf(hi, g_kit_top) + 0.22f; /* (over the beam's top: not in its plane) */
        mb_box(&MB[rg][mt], cx + c * d, (lo + qt) / 2, cz - s * d, 0.3f, (qt - lo) / 2, thick / 2 + 0.1f, yaw, 2.6f);
      }
    return;
  }
  mbuf *M = &MB[rg][mt], *F = &MB[rg][MT_FLAG];
  static const float TILE[MT_COUNT] = { 2.6f, 2.2f, 2.6f, 2.4f, 1.6f, 2.0f, 3.6f };
  float t = TILE[mt];
  if (h > 0.6f) mb_box(M, cx, (lo + foot + 0.42f) / 2, cz, len / 2 + 0.03f, (foot + 0.42f - lo) / 2, thick / 2 + 0.07f, yaw, t); /* base course */
  if (h >= 0.8f) mb_box(F, cx, hi + 0.08f, cz, len / 2 + 0.06f, 0.08f, thick / 2 + 0.08f, yaw, 2.4f);                           /* coping */
  if (h >= 1.1f) {
    for (int e = -1; e <= 1; e += 2) { /* quoins */
      float d = (float)e * (len / 2 - 0.28f);
      mb_box(M, cx + c * d, (lo + hi + 0.12f) / 2, cz - s * d, 0.3f, (hi + 0.12f - lo) / 2, thick / 2 + 0.1f, yaw, t);
    }
    int np = (int)(len / 4.6f);
    for (int k = 1; k < np; k++) { /* piers */
      float d = ((float)k / (float)np - 0.5f) * len, top = hi + 0.22f;
      mb_box(M, cx + c * d, (lo + top) / 2, cz - s * d, 0.32f, (top - lo) / 2, thick / 2 + 0.18f, yaw, t);
      mb_box(F, cx + c * d, top + 0.06f, cz - s * d, 0.38f, 0.06f, thick / 2 + 0.24f, yaw, 2.4f);
    }
  }
  if (mt == MT_STONE_RED && h >= 2.5f) /* merlons */
    for (float d = -len / 2 + 0.9f; d < len / 2 - 0.6f; d += 1.5f)
      mb_box(M, cx + c * d, hi + 0.16f + 0.32f, cz - s * d, 0.36f, 0.32f, thick / 2 - 0.05f, yaw, t);
}
/* a wall from (x0, z0) to (x1, z1): its foot sunk to the lowest ground along it, its top `h` over the highest */
static void wall(int rg, int mt, float x0, float z0, float x1, float z1, float h, float thick) {
  float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz), yaw = cw_atan2(dx, dz) - CW_PI / 2;
  float cx = (x0 + x1) / 2, cz = (z0 + z1) / 2;
  float lo = ground_min(cx, cz, len / 2, thick / 2, yaw) - 0.6f, hi = ground_max(cx, cz, len / 2, thick / 2, yaw) + h;
  g_nodraw = g_kit;
  box_add(rg, mt, cx, (lo + hi) / 2, cz, len / 2, (hi - lo) / 2, thick / 2, yaw, true);
  wall_trim(rg, mt, cx, cz, len, thick, yaw, lo, hi, h);
  if (g_kit) kit_wall(rg, cx, cz, len, thick, yaw, lo, fmaxf(hi, g_kit_top));
  /* weathering: a broken course or two standing up from the top, a fallen block at the foot */
  uint32_t hs = (uint32_t)(int)(cx * 13 + cz * 7);
  float c = cw_cos(yaw), s = cw_sin(yaw);
  for (int k = 0; k < 2 && len > 3; k++) {
    float t = (hash01((int)hs, k, 801) - 0.5f) * (len - 1.2f), w = 0.4f + 0.5f * hash01((int)hs, k, 802), hh = 0.15f + 0.35f * hash01((int)hs, k, 803);
    box_add(rg, mt, cx + c * t, hi + hh / 2 - 0.02f, cz - s * t, w / 2, hh / 2 + 0.02f, thick / 2 - 0.04f, yaw, true);
  }
  g_nodraw = false;
  if (h > 1.4f && hash01((int)hs, 3, 804) < 0.7f) {
    float t = (hash01((int)hs, 4, 805) - 0.5f) * (len - 1), side = hash01((int)hs, 5, 806) < 0.5f ? -1.f : 1.f, d = thick / 2 + 0.45f;
    float rx = cx + c * t + s * d * side, rz = cz - s * t + c * d * side, g = ground_min(rx, rz, 0.3f, 0.25f, yaw + 0.4f);
    box_add(rg, mt, rx, g + 0.12f, rz, 0.3f, 0.16f, 0.25f, yaw + 0.4f, true);
  }
}
/* The meadow stair faces south. Use individual worn faces from the limestone
 * sheet, with a short bevel between the riser and the walkable surface. */
static void meadow_tread(int row, float x, float y, float z, float width, float depth, float rise) {
  static const float face[][4] = {
    { .29f,.021f,.53f,.071f }, { .18f,.105f,.38f,.167f },
    { .41f,.105f,.61f,.157f }, { .30f,.207f,.53f,.257f },
    { .27f,.304f,.56f,.362f }, { .61f,.311f,.83f,.36f },
    { .40f,.412f,.55f,.48f }, { .41f,.688f,.65f,.731f }
  };
  mbuf *b = &MB[RG_MEADOW][MT_MARBLE];
  float edge = width * .5f;
  float joints[] = { -edge, -edge+.39f, -1.48f, 0, 1.48f, edge-.39f, edge };
  for (int i=2; i<=4; i++) joints[i] += .44f*(hash01(row,i,831)-.5f);
  for (int col=0; col<6; col++) {
    bool border = col==0 || col==5;
    float wear = hash01(row,col,832), bevel = .027f + wear*.024f;
    const float *uv = face[(row*5+col*3)%8];
    float light = (border ? .212f : .328f) + wear*.062f;
    float front = z + depth*.5f + .02f;
    float height[] = { y-rise-.04f, y-bevel, y, y };
    float at[] = { front, front, front-bevel, z-depth*.5f-.012f };
    /* Keep consecutive risers close to the tread in shade as the camera climbs. */
    float shade[] = { .58f, .74f, .72f, .56f };
    mb_reserve(b,12,18);
    for (int f=0; f<3; f++) {
      int start = b->nv;
      for (int k=0; k<4; k++) {
        int right = k==1 || k==2, j=f+(k>=2);
        int v=b->nv++;
        b->p[v*3] = x+joints[col+right]+(right ? -.008f : .008f);
        b->p[v*3+1] = height[j];
        b->p[v*3+2] = at[j];
        b->n[v*3] = 0;
        b->n[v*3+1] = f==1 ? .707107f : (f==2);
        b->n[v*3+2] = f==1 ? .707107f : (f==0);
        b->uv[v*2] = uv[2*(right ^ (row & 1))];
        b->uv[v*2+1] = uv[k>=2 ? 1 : 3];
        float a = light*shade[j];
        b->c[v*3]=a, b->c[v*3+1]=a*.695f, b->c[v*3+2]=a*.475f;
      }
      uint32_t q[] = { start,start+1,start+2,start,start+2,start+3 };
      memcpy(b->ix+b->ni,q,sizeof q);
      b->ni += 6;
    }
    /* Ochre lozenges on the two outer stones echo the sun gate. */
    if (border) {
      float cx = x+(joints[col]+joints[col+1])*.5f;
      static const float cut[][2] = { {0,.43f},{.132f,0},{0,-.43f},{-.132f,0} };
      mb_reserve(b,4,6);
      int base=b->nv;
      for (int k=0; k<4; k++) {
        int v=b->nv++;
        b->p[3*v]=cx+cut[k][0], b->p[3*v+1]=y+.012f, b->p[3*v+2]=z+cut[k][1];
        b->n[3*v]=0, b->n[3*v+1]=1, b->n[3*v+2]=0;
        b->uv[2*v]=.42f+cut[k][0]*.35f, b->uv[2*v+1]=.044f+cut[k][1]*.05f;
        b->c[3*v]=.54f, b->c[3*v+1]=.235f, b->c[3*v+2]=.071f;
      }
      uint32_t q[] = { base,base+1,base+2,base,base+2,base+3 };
      memcpy(b->ix+b->ni,q,sizeof q);
      b->ni+=6;
    }
  }
}

/* a flight of stairs up from a to b (the steps are solid blocks down into the ground), with low side walls */
static void stairs(int rg, int mt, float ax, float az, float ay, float bx, float bz, float by, float width, bool sides) {
  float dx = bx - ax, dz = bz - az, run = sqrtf(dx * dx + dz * dz), yaw = cw_atan2(dx, dz);
  int n = (int)ceilf((by - ay) / 0.3f);
  float rise = (by - ay) / (float)n, depth = run / (float)n;
  for (int i = 0; i < n; i++) {
    float t = ((float)i + 0.5f) / (float)n, cx = ax + dx * t, cz = az + dz * t, top = ay + rise * (float)(i + 1);
    float lo = ground_min(cx, cz, width / 2, depth / 2, yaw) - 0.5f;
    if (lo > top - 0.3f) lo = top - 0.3f;
    bool hidden = g_nodraw;
    g_nodraw = hidden || rg==RG_MEADOW;
    box_add(rg, mt, cx, (lo + top) / 2, cz, width / 2, (top - lo) / 2, depth / 2 + 0.02f, yaw, true);
    g_nodraw = hidden;
    if (!hidden && rg==RG_MEADOW) {
      mbuf *bed = &MB[rg][MT_FLAG];
      int start = bed->nv;
      mb_box(bed,cx,(lo+top-.064f)/2,cz,width/2,(top-lo-.064f)/2,depth/2-.018f,yaw,3);
      for (int v=start*3; v<bed->nv*3; v++) bed->c[v] *= .24f;
      meadow_tread(i,cx,top,cz,width,depth,rise);
    }
  }
  if (sides)
    for (int sd = -1; sd <= 1; sd += 2) {
      float ox = cw_cos(yaw) * (width / 2 + 0.3f) * (float)sd, oz = -cw_sin(yaw) * (width / 2 + 0.3f) * (float)sd;
      for (int i = 0; i < n; i += 3) {
        float t = ((float)i + 1.5f) / (float)n, cx = ax + dx * t + ox, cz = az + dz * t + oz, top = ay + rise * (float)(i + 2) + 0.9f;
        float lo = ground_min(cx, cz, 0.3f, depth * 1.5f, yaw) - 0.5f;
        int wall_start = MB[rg][MT_STONE].nv;
        box_add(rg, MT_STONE, cx, (lo + top) / 2, cz, 0.3f, (top - lo) / 2, depth * 1.5f + 0.01f, yaw, true);
        if (rg==RG_MEADOW) {
          mbuf *wall = &MB[rg][MT_STONE], *cap = &MB[rg][MT_MARBLE];
          for (int v=wall_start; v<wall->nv; v++) {
            wall->c[3*v]*=.69f, wall->c[3*v+1]*=.53f, wall->c[3*v+2]*=.37f;
          }
          int start=cap->nv;
          mb_box(cap,cx,top+.063f,cz,.364f,.084f,depth*1.5f-.012f,yaw,3.4f);
          mb_box(cap,cx,top+.172f,cz,.322f,.039f,depth*1.5f-.025f,yaw,3.4f);
          for (int v=start; v<cap->nv; v++) {
            cap->c[3*v]*=.34f, cap->c[3*v+1]*=.226f, cap->c[3*v+2]*=.139f;
          }
        }
        if (rg==RG_CANYON) {
          mb_box(&MB[rg][MT_STONE_RED],cx,top+.078f,cz,.41f,.101f,depth*1.49f,yaw,3);
          mb_box(&MB[rg][MT_FLAG],cx,top+.202f,cz,.34f,.049f,depth*1.45f,yaw,4);
        }
      }
    }
}
/* Local facade coordinates: x across the bay, y above sea level, z toward the street.
 * The same merged, weathered material batches as the surrounding garden walls. */
typedef struct facade { int rg; float x, z, yaw, c, s; } facade;
enum { OAK, LIME, FOOT, PANE, SHUTTER, CLAY };
static void joinery(facade f, int finish, float x, float y, float z, float w, float h, float d, float lean) {
  static const int mat[] = { MT_WOOD, MT_MARBLE, MT_STONE, MT_MARBLE, MT_WOOD, MT_MARBLE };
  static const float stain[][3] = {
    { .54f,.50f,.48f }, { .35f,.206f,.119f }, { .62f,.54f,.43f },
    { 1.38f,.508f,.099f }, { .21f,1.32f,1.63f }, { .55f,.18f,.07f }
  };
  mbuf *b = &MB[f.rg][mat[finish]];
  float cx = f.x+x*f.c+z*f.s, cz = f.z-x*f.s+z*f.c;
  int start = b->nv;
  mb_box(b,cx,y,cz,w/2,h/2,d/2,f.yaw,finish==LIME ? 2.05f : 2.25f);
  float c = cw_cos(lean), s = cw_sin(lean);
  for (int i=start; i<b->nv; i++) {
    for (int a=0; a<3; a++) b->c[3*i+a] *= stain[finish][a];
    if (finish==PANE) {
      /* Sample a single patch of limewash for the translucent amber colour.
       * The upper panes fall into the lintel's shadow. */
      b->uv[2*i]=.174f+.021f*(b->p[3*i]-cx+b->p[3*i+2]-cz);
      b->uv[2*i+1]=.482f+.021f*(b->p[3*i+1]-y);
      float light = b->p[3*i+1]>y ? .22f : .94f;
      for (int a=0; a<3; a++) b->c[3*i+a]*=light;
    }
    if (!lean) continue;
    float *p=b->p+3*i, *n=b->n+3*i;
    float u=(p[0]-cx)*f.c-(p[2]-cz)*f.s, v=p[1]-y, du=u*(c-1)+v*s;
    p[0]+=du*f.c, p[2]-=du*f.s, p[1]=y+v*c-u*s;
    u=n[0]*f.c-n[2]*f.s, v=n[1], du=u*(c-1)+v*s;
    n[0]+=du*f.c, n[2]-=du*f.s, n[1]=v*c-u*s;
  }
}

static void cottage_wall(facade f, float len, float lo, float top) {
  float base = world_height(f.x,f.z)+.69f, h=top-base;
  int count = CW_MAX(1,(int)roundf(len/2.5f));
  float bay = len/count;
  joinery(f,FOOT,0,(lo+base)/2,0,len+.04f,base-lo,.59f,0);
  joinery(f,OAK,0,base,0,len+.09f,.17f,.64f,0);
  joinery(f,OAK,0,top-.066f,0,len+.13f,.24f,.71f,0);
  for (int i=0; i<=count; i++) {
    float x = (i-count*.5f)*(len-.19f)/count;
    joinery(f,OAK,x,(top+base)/2,0,.19f,h-.08f,.603f,0);
  }
  for (int i=0; i<count; i++) {
    float x = (i+.5f-count*.5f)*bay;
    if (count==1 || h<1.55f || (count==3 && i==1)) {
      float rail=base+.31f*h;
      joinery(f,OAK,x,rail,.251f,bay-.072f,.14f,.115f,0);
      joinery(f,LIME,x,base+h/2,0,bay-.025f,h-.05f,.49f,0);
      for (int e=-1; e<=1; e+=2) {
        float dx=bay*.5f-.18f, dy=top-.113f-rail;
        joinery(f,OAK,x+e*(bay*.5f-.16f-dx*.5f),top-.113f-dy*.5f,.246f,
                .132f,sqrtf(dx*dx+dy*dy),.086f,e*cw_atan2(dx,dy));
      }
      continue;
    }
    float high=fminf(base+1.62f+.18f*(h-1.8f),top-.38f), low=fmaxf(base+.21f,high-1.28f), mid=(high+low)/2;
    joinery(f,LIME,x,(top+high)/2,0,bay-.02f,top-high,.49f,0);
    joinery(f,LIME,x,(base+low)/2,0,bay-.02f,low-base,.49f,0);
    for (int e=-1; e<=1; e+=2) {
      joinery(f,LIME,x+e*(bay+.91f)*.25f,mid,0,(bay-.96f)*.5f,high-low,.49f,0);
      joinery(f,OAK,x+e*.473f,mid,.04f,.114f,high-low+.09f,.52f,0);
      joinery(f,SHUTTER,x+e*.75f,mid,.299f,.377f,high-low,.087f,e*.035f);
      for (int k=-1; k<=1; k+=2)
        joinery(f,OAK,x+e*.75f,mid+k*(high-low)*.34f,.35f,.39f,.066f,.043f,0);
    }
    joinery(f,PANE,x,mid,.054f,.847f,high-low,.065f,0);
    joinery(f,OAK,x,mid,.054f,.058f,high-low,.175f,0);
    for (int j=-1; j<=1; j+=2)
      joinery(f,OAK,x,mid+j*(high-low)*.17f,.054f,.87f,.042f,.148f,0);
    for (int e=-1; e<=1; e+=2) {
      float rise=(high-low)/3, angle=cw_atan2(.42f,rise);
      for (int k=-1; k<=1; k++) {
        float tilt=k==0 ? angle : -angle;
        joinery(f,OAK,x+e*.215f,mid+k*rise,.054f,.018f,sqrtf(.42f*.42f+rise*rise),.114f,e*tilt);
      }
    }
    joinery(f,OAK,x,high,.102f,1.23f,.13f,.515f,0);
    joinery(f,FOOT,x,low,.112f,1.26f,.123f,.66f,0);
  }
}

/* Keep the interior flags close to the walkable grade even on the hillside.
 * Stop the edge under the walls and bed the threshold into the slope. */
static void cottage_floor(int rg, float cx, float cz, float w, float d) {
  mbuf *b=&MB[rg][MT_FLAG];
  int cols=(int)(w*2), rows=(int)(d*2);
  mb_reserve(b,(cols+1)*(rows+1),cols*rows*6);
  for (int j=0; j<=rows; j++)
    for (int i=0; i<=cols; i++) {
      int v=b->nv++;
      float x=cx+i*.5f-w/2, z=cz+j*.5f-d/2;
      b->p[3*v]=x, b->p[3*v+1]=world_height(x,z)+.034f, b->p[3*v+2]=z;
      b->n[3*v]=0, b->n[3*v+1]=1, b->n[3*v+2]=0;
      b->uv[2*v]=i*.17f, b->uv[2*v+1]=j*.17f;
      float a=i==0 || j==0 || i==cols || j==rows ? .43f : .92f;
      b->c[3*v]=a, b->c[3*v+1]=a*.76f, b->c[3*v+2]=a*.52f;
      if (i && j) {
        int prev=v-cols-1;
        b->ix[b->ni++]=prev-1, b->ix[b->ni++]=v-1, b->ix[b->ni++]=v;
        b->ix[b->ni++]=prev-1, b->ix[b->ni++]=v, b->ix[b->ni++]=prev;
      }
    }
}

/* The terrain pass and building pass share footprints so turf ends at the foundation. */
enum { MILL, LODGE, CROFT, BOTHY };
static const struct cottage { float x,z,w,d,h; int door; } cottages[] = {
  [MILL]={136,252,8,6,3.2f,1}, [LODGE]={178,268,6,5,3,2},
  [CROFT]={124,234,5,5,2.4f,1}, [BOTHY]={226,455,6,6,2,3}
};

/* a ruined house: four walls with a door gap toward `door` (0 south, 1 east, 2 north, 3 west), a broken top */
static void kit_add(int kind, int rg, float x, float y, float z, float yaw, float sx, float sy, float sz);
enum { KB_WALL, KB_WINDOW, KB_ROOF, KB_GABLE, KB_COUNT };
static void house(int rg, float cx, float cz, float w, float d, float h, int door, bool roofed) {
  float x0 = cx - w / 2, x1 = cx + w / 2, z0 = cz - d / 2, z1 = cz + d / 2;
  /* The ruins use open wall modules. Intact cottages share the roof and gables over framed walls. */
  g_kit = true, g_kit_cx = cx, g_kit_cz = cz, g_kit_top = roofed ? ground_max(cx, cz, w / 2, d / 2, 0) + h : 0;
  float gap = 1.6f;
  /* south (z1), east (x1), north (z0), west (x0); the door side in two pieces */
  float hs[4] = { h, h * 0.85f, h * 1.0f, h * 0.7f };
  if (door == 0) wall(rg, MT_STONE, x0, z1, cx - gap / 2, z1, hs[0], 0.5f), wall(rg, MT_STONE, cx + gap / 2, z1, x1, z1, hs[0] * 0.8f, 0.5f);
  else wall(rg, MT_STONE, x0, z1, x1, z1, hs[0], 0.5f);
  if (door == 1) wall(rg, MT_STONE, x1, z0, x1, cz - gap / 2, hs[1], 0.5f), wall(rg, MT_STONE, x1, cz + gap / 2, x1, z1, hs[1], 0.5f);
  else wall(rg, MT_STONE, x1, z0, x1, z1, hs[1], 0.5f);
  if (door == 2) wall(rg, MT_STONE, x0, z0, cx - gap / 2, z0, hs[2], 0.5f), wall(rg, MT_STONE, cx + gap / 2, z0, x1, z0, hs[2], 0.5f);
  else wall(rg, MT_STONE, x0, z0, x1, z0, hs[2], 0.5f);
  if (door == 3) wall(rg, MT_STONE, x0, z0, x0, cz - gap / 2, hs[3], 0.5f), wall(rg, MT_STONE, x0, cz + gap / 2, x0, z1, hs[3], 0.5f);
  else wall(rg, MT_STONE, x0, z0, x0, z1, hs[3], 0.5f);
  g_kit = false;
  if (roofed) { /* the kit's roof (its ridge along the longer side, its eaves on the walls) and a gable over each end wall */
    float top = g_kit_top, span = fminf(w, d), run = fmaxf(w, d), yaw = w <= d ? 0 : CW_PI / 2, k = span / 6;
    kit_add(KB_ROOF, rg, cx, top, cz, yaw, k, k * 0.8f, run / 8);
    for (int e = -1; e <= 1; e += 2) {
      float o = (float)e * (run / 2 + 0.25f);
      kit_add(KB_GABLE, rg, cx + (w <= d ? 0 : o), top, cz + (w <= d ? o : 0), yaw + (e < 0 ? CW_PI : 0), k, k * 0.8f, run / 16);
    }
    cottage_floor(rg,cx,cz,w,d);
    /* Chimney through one roof slope. The two pots sit just above the ridge. */
    facade roof = { rg,cx,cz,yaw,cw_cos(yaw),cw_sin(yaw) };
    float stack = (door==2 ? 1 : -1)*span*.16f, end = (door==2 ? -1 : 1)*run*.32f;
    joinery(roof,FOOT,stack,top+2.48f*k,end,.74f,3.52f*k,.94f,0);
    joinery(roof,CLAY,stack,top+3.95f*k,end,.81f,.13f,1.03f,0);
    joinery(roof,FOOT,stack,top+4.24f*k,end,.92f,.18f,1.12f,0);
    for (int e=-1; e<=1; e+=2) {
      float y = top+4.24f*k, z=end+e*.216f, pot=e<0?.53f:.39f;
      joinery(roof,CLAY,stack,y+pot/2,z,.28f,pot,.28f,0);
      joinery(roof,CLAY,stack,y+pot,z,.34f,.1f,.34f,0);
    }
    for (int ix=-1; ix<=1; ix+=2)
      for (int iz=-1; iz<=1; iz+=2) {
        float x=ix*(span/2+.106f), z=iz*(run/2+.106f);
        float floor=world_height(cx+roof.c*x+roof.s*z,cz-roof.s*x+roof.c*z);
        joinery(roof,OAK,x,(top+floor)/2,z,.264f,top-floor+.132f,.264f,0);
        joinery(roof,FOOT,x,floor+.24f,z,.385f,.92f,.385f,0);
      }
    float a = door*CW_PI/2, depth = door%2 ? w : d;
    facade entry = { rg,cx+cw_sin(a)*depth/2,cz+cw_cos(a)*depth/2,a,cw_cos(a),cw_sin(a) };
    joinery(entry,OAK,0,top-.1f,0,1.89f,.28f,.77f,0);
    if (h>=3) {
      facade hood = { rg,entry.x,entry.z,a-CW_PI/2,entry.s,-entry.c };
      joinery(hood,CLAY,.692f,top-.385f,0,1.13f,.136f,2.55f,.32f);
      joinery(entry,OAK,0,top-.61f,1.135f,2.57f,.131f,.167f,0);
      for (int e=-1; e<=1; e+=2) {
        joinery(entry,OAK,e*.951f,top-.658f,.717f,.166f,.173f,1.03f,0);
        joinery(hood,OAK,.668f,top-.937f,e*.951f,.138f,.874f,.128f,.93f);
      }
    }
    for (int e=-1; e<=1; e+=2) {
      float foot=ground_min(entry.x+e*.86f*entry.c,entry.z-e*.86f*entry.s,.09f,.34f,a)-.13f;
      joinery(entry,OAK,e*.86f,(top+foot)/2,0,.18f,top-foot,.68f,0);
      joinery(entry,OAK,e*.58f,top-.4f,.295f,.139f,.84f,.126f,-e*.77f);
    }
  }
}

static void cottage_build(int rg, int id) {
  const struct cottage *c=&cottages[id];
  house(rg,c->x,c->z,c->w,c->d,c->h,c->door,true);
}

/* the village kit's building pieces (village.glb, tools/make-stylized.mjs: a straight wall and a windowed wall, each a
 * 2 m module of brick outside, plaster inside and a beam along its top; a round-tiled roof for a 6 by 8 m house; a gable),
 * drawn instanced per piece and region (build_kit). A ruined house's wall box is filled with modules side by side, each
 * stretched to the box's length, height and thickness, the brick outward; the box still collides and is what the
 * grounding check reads (the modules stand on the box's sunk foot). Drawn only. */
typedef struct kitb { float x, y, z, yaw, sx, sy, sz; int kind, rg; } kitb;
#define MAXKB 512
static kitb KB[MAXKB];
static int nkb;
static void kit_add(int kind, int rg, float x, float y, float z, float yaw, float sx, float sy, float sz) {
  if (nkb < MAXKB) KB[nkb++] = (kitb){ x, y, z, yaw, sx, sy, sz, kind, rg };
}
static void kit_wall(int rg, float cx, float cz, float len, float thick, float yaw, float lo, float top) {
  float c = cw_cos(yaw), s = cw_sin(yaw);
  /* the house's outside: the side of the box away from its middle */
  float side = ((g_kit_cx - cx) * s + (g_kit_cz - cz) * c) > 0 ? -1.f : 1.f;
  if (g_kit_top) {
    cottage_wall((facade){ rg,cx,cz,yaw+(side<0 ? CW_PI : 0),c*side,s*side },len,lo,top);
    return;
  }
  if (rg == RG_SPIRE) {
    /* The watch house has lost its roof. A low stone sill runs under
     * each opening, with surviving posts and an uneven broken course. */
    facade f = {rg,cx,cz,yaw+(side<0 ? CW_PI : 0),c*side,s*side};
    int bays = CW_MAX(1,(int)roundf(len/2.25f));
    float bay = len/bays, sill = top-1.61f;
    joinery(f,FOOT,0,(lo+sill)/2,0,len,sill-lo,thick,0);
    joinery(f,LIME,0,sill+.055f,0,len+.05f,.11f,thick+.09f,0);
    for (int i=0; i<bays; i++) {
      float u = (i+.5f)*bay-len*.5f;
      if (bays==1 || (i==0 && side>0)) {
        joinery(f,FOOT,u,sill+.85f,0,bay-.01f,1.51f,thick-.024f,0);
      } else {
        for (int e=-1; e<=1; e+=2) {
          float w = bay*.5f-.43f;
          joinery(f,FOOT,u+e*(bay-w)*.5f,sill+.783f,0,w-.006f,1.36f,thick-.02f,0);
          joinery(f,LIME,u+e*.496f,sill+.765f,0,.135f,1.34f,thick+.07f,0);
        }
        joinery(f,OAK,u,top-.097f,0,bay-.015f,.204f,thick+.016f,0);
      }
      for (int j=0; j<3; j++) {
        float h = .04f+.27f*hash01(i*3+j,(int)cz,7781);
        joinery(f,FOOT,u+(j-1)*bay/3,top+h*.5f,0,bay/3-.018f,h,thick-.033f,0);
      }
    }
    return;
  }
  int n = CW_MAX(1, (int)roundf(len / 2.2f));
  if (fabsf(s) > 0.5f) lo += 0.009f, top += 0.009f; /* (walls meeting at a corner: the beams of the two ways 9 mm apart in height) */
  for (int i = 0; i < n; i++) {
    /* (each module 6 mm short of its share and its faces 8 mm out from the box's: no face of it shares a plane with a
     * neighbour's or with the drawn trim, tests/coplanar.mjs) */
    float xo = -len / 2 + ((float)i + 0.5f) * len / (float)n, zo = side * (thick / 2 + 0.008f);
    bool win = n >= 2 && top - lo > 2.4f && hash01((int)(cx * 5) + i, (int)(cz * 5), 4501) < 0.45f;
    kit_add(win ? KB_WINDOW : KB_WALL, rg, cx + c * xo + s * zo, lo, cz - s * xo + c * zo, yaw + (side < 0 ? CW_PI : 0), (len / (float)n - 0.006f) / 2, (top - lo) / 3, (thick + 0.016f) / 0.2f);
  }
}
static t3_object *prop_obj(const char *file);
static void build_kit(void) {
  static const char *const NODE[KB_COUNT] = { "wall", "window", "roof", "gable" };
  for (int rg = 0; rg < RG_COUNT; rg++)
    for (int k = 0; k < KB_COUNT; k++) {
      int n = 0;
      for (int i = 0; i < nkb; i++) n += KB[i].rg == rg && KB[i].kind == k;
      if (!n) continue;
      t3_object *o = prop_obj("village");
      t3_object *src = o ? t3_object_get_by_name(o, NODE[k]) : NULL;
      /* each of the piece's parts (a mesh a material) one instanced draw */
      t3_object *parts[8];
      int np = 0;
      if (src && src->type == T3_MESH) parts[np++] = src;
      for (int c = 0; src && c < src->child_count && np < 8; c++) if (src->children[c]->type == T3_MESH) parts[np++] = src->children[c];
      if (!np) cw_error("emberthrone: village.glb has no %s", NODE[k]);
      for (int p = 0; p < np; p++) {
        t3_mesh *sm = (t3_mesh *)parts[p];
        for (int mi = 0; mi < sm->material_count; mi++) {
          t3_instanced_mesh *im = t3_instanced_mesh_new(sm->geometry, sm->materials[mi], n);
          im->mesh.base.cast_shadow = true, im->mesh.base.receive_shadow = true;
          int j = 0;
          for (int i = 0; i < nkb; i++) {
            if (KB[i].rg != rg || KB[i].kind != k) continue;
            t3_mat4 m;
            t3_mat4_compose(&m, (t3_vec3){ KB[i].x, KB[i].y, KB[i].z }, (t3_quat){ 0, cw_sin(KB[i].yaw * 0.5f), 0, cw_cos(KB[i].yaw * 0.5f) }, (t3_vec3){ KB[i].sx, KB[i].sy, KB[i].sz });
            t3_instanced_mesh_set_matrix_at(im, j++, &m);
          }
          char nm[32];
          snprintf(nm, sizeof nm, "Kit%d_%s_%d_%d", rg, NODE[k], p, mi);
          cw_node node = cw_node_new("MeshInstance3D", nm);
          cw_node_add_child(W_region_node[rg], node);
          cw_mesh3d_set_procedural(node, &im->mesh);
          t3_release(im);
          if (sm->material_count > 1) break; /* (a mesh with groups: one draw of its first; the kit's parts are one material each) */
        }
      }
      if (o) t3_release(o);
    }
  cw_info("emberthrone: %d village kit pieces", nkb);
}

/* ── props: glTF instances seated on the ground ────────────────────── */
#define MAXPROP 512
static wprop PROP[MAXPROP];
/* Scanned boulders have no planar trim to separate. Keep their transforms
 * and bodies available to placement, then attach them with the cliffs. */
static cw_node rock_nodes[MAXPROP];
static int rock_region[MAXPROP], nrock;
static int nprop;
#define MAXPROPRES 64
static cw_res PROP_RES[MAXPROPRES];
static const char *PROP_FILE[MAXPROPRES];
static int nprop_res;
int world_props(const wprop **out) { *out = PROP; return nprop; }
int world_box_count(void) { return nbox; }
static int prop_request(const char *file, bool background) { /* loaded once; -1: no room */
  int k = 0;
  for (; k < nprop_res; k++) if (!strcmp(PROP_FILE[k], file)) break;
  if (k == nprop_res) {
    if (k == MAXPROPRES) { cw_error("emberthrone: more than %d prop models (%s)", MAXPROPRES, file); return -1; }
    char path[64];
    snprintf(path, sizeof path, "models/%s.glb", file);
    PROP_FILE[k] = file, PROP_RES[k] = background ? cw_res_load_async(path, CW_RES_GLTF, NULL, NULL) : cw_res_load(path, CW_RES_GLTF), nprop_res++;
  }
  return k;
}
static int prop_res(const char *file) { return prop_request(file, false); }
static t3_object *prop_obj(const char *file) {
  const int k = prop_res(file);
  return k < 0 ? NULL : cw_gltf_instantiate(PROP_RES[k]);
}
static void shadows(t3_object *o, bool cast) {
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH || o->type == T3_INSTANCED_MESH) o->cast_shadow = cast, o->receive_shadow = true;
  for (int i = 0; i < o->child_count; i++) shadows(o->children[i], cast);
}
/* the brazier's old flame: its glowing tongues (the mesh's part in the ember material: emissive, no emissive map) hidden,
 * the flipbook fire (brazier_flame) burns in its place */
static void hide_tongues(t3_object *o) {
  if (o->type == T3_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int i = 0; i < m->material_count; i++)
      if (m->materials[i] && !m->materials[i]->emissive_map && m->materials[i]->emissive_intensity >= 4) o->visible = false;
  }
  for (int i = 0; i < o->child_count; i++) hide_tongues(o->children[i]);
}
/* a brazier's fire: tongues of flame from a flipbook (tools/make-flame.mjs: each tongue born at the bowl, swelling, letting
 * go and thinning away), six alive at once and evenly staggered, so the fire's brightness holds while each tongue swells
 * and fades: no flicker, no strobe (tests/flash-sweep.json). Its light holds steady. */
static void brazier_flame(int rg, float x, float y, float z) {
  cw_node n = cw_node_new("GPUParticles3D", "Flame");
  cw_node_add_child(W_region_node[rg], n);
  static const char *const P[] = { "amount", "6", "lifetime", "0.9", "explosiveness", "0", "one_shot", "false", "emission_shape", "SPHERE",
    "emission_radius", "0.1", "direction", "vec3(0, 1, 0)", "spread", "6", "speed_min", "0.3", "speed_max", "0.45", "gravity", "vec3(0, 0.5, 0)",
    "size", "0.95", "size_random", "0.15", "size_curve", "\"0 0.75, 0.35 1, 1 0.9\"", "color_ramp", "\"0 1 1 1 0, 0.12 1 1 1 1, 0.8 1 1 1 1, 1 1 1 1 0\"",
    "energy", "3.2", "blend", "ADD", "angle", "0", "angle_random", "0", "soft_distance", "0.15",
    "texture", "\"textures/fx/flame.png\"", "hframes", "8", "vframes", "8", "preprocess", "1", NULL };
  for (int i = 0; P[i]; i += 2) {
    cw_value v;
    const cw_prop *p = cw_node_find_prop(n, P[i], NULL);
    if (p && p->type == CW_T_ENUM) cw_node_set(n, P[i], cw_val_enum(P[i + 1]));
    else if (p && cw_value_parse(P[i + 1], p->type, &v)) cw_node_set(n, P[i], v);
    else cw_error("emberthrone: bad flame setting %s = %s", P[i], P[i + 1]);
  }
  cw_node3d_set_position(n, (t3_vec3){ x, y, z });
}
static cw_node prop_at(int rg, const char *file, float x, float y, float z, float yaw, float scale, float r, float sink, bool cast) {
  t3_object *o = prop_obj(file);
  if (!o) { cw_error("emberthrone: %s did not load", file); return (cw_node){ 0 }; }
  shadows(o, cast);
  if (!strcmp(file, "brazier")) hide_tongues(o);
  char nm[32];
  snprintf(nm, sizeof nm, "P%d_%s", nprop, file);
  cw_node n = cw_node_new("Node3D", nm);
  if (nrock < MAXPROP && (!strncmp(file, "outcrop_", 8) || !strncmp(file, "rock_moss_", 10))) {
    rock_nodes[nrock] = n;
    rock_region[nrock++] = rg;
  } else cw_node_add_child(W_region_node[rg], n);
  cw_node3d_set_object(n, o);
  t3_release(o);
  cw_node3d_set_position(n, (t3_vec3){ x, y, z });
  cw_node3d_set_rotation(n, (t3_vec3){ 0, yaw, 0 });
  cw_node3d_set_scale(n, (t3_vec3){ scale, scale, scale });
  if (nprop == 7 && getenv("ADV_FLOAT_BUG") && strcmp(getenv("ADV_FLOAT_BUG"), "cliff")) y += 0.5f, cw_node3d_set_position(n, (t3_vec3){ x, y, z }); /* the grounding check's control: one tree lifted */
  if (nprop < MAXPROP) PROP[nprop++] = (wprop){ x, y + sink, z, r, file, rg };
  return n;
}
/* a prop at (x, z) on the ground under it (`r`: its footprint, the lowest ground under it so no edge floats; sink
 * pushes it in), facing yaw, scaled. Returns its node. */
static cw_node prop(int rg, const char *file, float x, float z, float yaw, float scale, float r, float sink, bool cast) {
  float y = (r > 0 ? ground_min(x, z, r, r, 0) : world_height(x, z)) - sink;
  /* stood on a building: the top of the box under it */
  float gy = world_ground(x, z, y + 3);
  if (gy > y + 0.02f) y = gy - sink;
  return prop_at(rg,file,x,y,z,yaw,scale,r,sink,cast);
}
/* a tree's crown as a box the camera stops at (layer 3: only the camera's sweep sees it; bodies walk under it) */
static void crown(int rg, float x, float y, float z, float hr, float hy, float cy) {
  if (!cw_body3d_valid(W_body[rg])) col_box(rg, x, -50, z, 0.1f, 0.1f, 0.1f, 0); /* (makes the region's body) */
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.layer = 3;
  cw_shape3d_box(W_body[rg], &sd, (t3_vec3){ hr, hy, hr }, (cw_xform3){ .p = { x, y + cy, z }, .q = { 0, 0, 0, 1 } });
}
/* the props that also block (a tree trunk, a boulder, a pillar, a brazier): a box in the region's body */
static cw_node prop_solid(int rg, const char *file, float x, float z, float yaw, float scale, float r, float sink, float hr, float h) {
  cw_node n = prop(rg, file, x, z, yaw, scale, r, sink, true);
  if (!n.id) return n;
  t3_vec3 p = cw_node3d_position(n);
  col_box(rg, x, p.y + h / 2, z, hr, h / 2, hr, yaw);
  if (!strcmp(file, "tree")) crown(rg, x, p.y, z, 2.0f * scale, 1.4f * scale, 4.8f * scale);
  if (!strcmp(file, "tree_gold")) crown(rg, x, p.y, z, 1.6f * scale, 1.2f * scale, 3.5f * scale);
  if (!strcmp(file, "mangrove")) crown(rg, x, p.y, z, 2.0f * scale, 1.2f * scale, 3.8f * scale);
  return n;
}

/* ── the objects the rules touch ───────────────────────────────────── */
static cw_node OBJ_NODE[MAXOBJ], OBJ_PART[MAXOBJ];
static cw_body3d OBJ_BODY[MAXOBJ];
static int obj_add(wobj o) {
  if (g_nobj >= MAXOBJ) return -1;
  g_obj[g_nobj] = o;
  return g_nobj++;
}
static void dress(int rg, float x, float z, int seed) {
  static const char *const KIND[5] = { "barrel", "crate", "sacks", "barrel", "cart" };
  for (int k = 0; k < 3; k++) {
    int kind = (int)(hash01(seed, k, 820) * 5);
    float a = hash01(seed, k, 821) * CW_TAU, r = 1.05f * (float)k; /* (apart enough that two lying barrels never cross) */
    float px = x + cw_cos(a) * r, pz = z + cw_sin(a) * r;
    if (kind == 4 && k) continue; /* one cart at most, first */
    /* the blocking box of each kind: its footprint's half width and its height (the generated barrel, crate and sacks
     * are sized to these by tools/ai-props) */
    static const float HR[5] = { 0.4f, 0.38f, 0.42f, 0.4f, 1.0f }, HH[5] = { 0.83f, 0.62f, 0.58f, 0.83f, 1.1f };
    float fr = kind == 4 ? 1.3f : 0.45f;
    prop_solid(rg, KIND[kind], px, pz, a, 1.0f, fr, 0.02f, HR[kind], HH[kind]);
  }
}
static cw_node LAMPS[64]; /* the world's lamps and lanterns (the perf probe can put them out) */
static int nlamps;
static void register_lamp(cw_node lamp) {
  cw_node_set(lamp, "fog_energy", cw_val_float(0));
  if (nlamps < (int)CW_ARRAY_LEN(LAMPS)) LAMPS[nlamps++] = lamp;
}

/* One of the eight volumetric lights is the sun. Keep the other seven
 * for nearby lanterns, fires and shrines. Short combat flashes and item
 * glows light surfaces only. Fade to zero at the eighth lamp so swapping
 * the last two by distance cannot pop a pool of light into the mist. */
static void light_mist(float x, float y, float z) {
  enum { SLOTS = 8 };
  float nearest[SLOTS], distance[CW_ARRAY_LEN(LAMPS)];
  for (int i = 0; i < SLOTS; i++) nearest[i] = 45;
  for (int i = 0; i < nlamps; i++) {
    t3_vec3 p = cw_node3d_position(LAMPS[i]);
    float d = distance[i] = sqrtf(dist2(x,z,p.x,p.z) + (p.y-y)*(p.y-y));
    for (int j = 0; j < SLOTS; j++) if (d < nearest[j]) {
      float next = nearest[j];
      nearest[j] = d;
      d = next;
    }
  }
  float end = nearest[SLOTS-1];
  for (int i = 0; i < nlamps; i++) {
    float energy = 1 - smooth01(end-12, end, distance[i]);
    cw_node_set(LAMPS[i], "fog_energy", cw_val_float(energy));
  }
}
static void lamp_post(int rg, float x, float z, float yaw) {
  cw_node n = prop(rg, "lantern_post", x, z, yaw, 1.0f, 0.15f, 0.05f, true);
  if (!n.id) return;
  t3_vec3 p = cw_node3d_position(n);
  col_box(rg, x, p.y + 1.2f, z, 0.08f, 1.2f, 0.08f, 0);
  cw_node l = cw_node_new("OmniLight3D", "LampLight");
  cw_node_add_child(W_region_node[rg], l);
  cw_node_set(l, "color", cw_val_color(1, 0.7f, 0.38f, 1));
  cw_node_set(l, "energy", cw_val_float(10));
  cw_node_set(l, "range", cw_val_float(8));
  cw_node3d_set_position(l, (t3_vec3){ x + cw_sin(yaw) * 0.48f, p.y + 1.85f, z + cw_cos(yaw) * 0.48f });
  register_lamp(l);
}
static int shrine_obj[8], nshrine;
int world_shrine_obj(int s) { return s >= 0 && s < nshrine ? shrine_obj[s] : -1; }
static int shrine(int rg, float x, float z, float yaw) {
  float y = world_height(x, z);
  int i = obj_add((wobj){ OB_SHRINE, rg, x, y, z, yaw, 0, 0, 0, 0, -1, -1, 0 });
  cw_node n = prop(rg, "shrine", x, z, yaw, 1, 1.6f, 0.05f, true);
  OBJ_NODE[i] = n;
  /* Set the crystal into the lintel so the camera can follow a player through the shrine. */
  cw_node c = cw_node_new("Node3D", "Crystal");
  cw_node_add_child(W_region_node[rg], c);
  t3_object *o = prop_obj("crystal");
  cw_node3d_set_object(c, o), t3_release(o);
  cw_node3d_set_position(c, (t3_vec3){ x + cw_sin(yaw) * .326f, cw_node3d_position(n).y + 2.65f, z + cw_cos(yaw) * .326f });
  cw_node3d_set_scale(c, (t3_vec3){ 0.44f, 0.44f, 0.44f });
  OBJ_PART[i] = c;
  cw_node l = cw_node_new("OmniLight3D", "ShrineLight");
  cw_node_add_child(W_region_node[rg], l);
  register_lamp(l);
  cw_node_set(l, "color", cw_val_color(.55f, .83f, .89f, 1));
  cw_node_set(l, "energy", cw_val_float(1.65f));
  cw_node_set(l, "range", cw_val_float(6));
  cw_node3d_set_position(l, (t3_vec3){ x, y + 2.2f, z });
  col_box(rg, x, y + 0.24f, z, 1.1f, 0.24f, 1.1f, 0);
  float s = cw_sin(yaw), c2 = cw_cos(yaw);
  for (int sd = -1; sd <= 1; sd += 2) col_box(rg, x + c2 * 0.85f * (float)sd, y + 1.5f, z - s * 0.85f * (float)sd, 0.16f, 1.05f, 0.2f, yaw);
  shrine_obj[nshrine++] = i;
  return i;
}
/* Render, interaction and collision share the chosen floor, even
 * when the chest sits several storeys above the terrain. */
static int chest_at(int rg, float x, float y, float z, float yaw, int item, int flag) {
  int i = obj_add((wobj){ OB_CHEST, rg, x, y, z, yaw, 1, 0.6f, 0.62f, item, flag, -1, 0 });
  OBJ_NODE[i] = prop_at(rg, "chest", x, y-.02f, z, yaw, 1, 0.5f, 0.02f, true);
  cw_node lid = cw_node_new("Node3D", "Lid");
  cw_node_add_child(OBJ_NODE[i], lid);
  t3_object *o = prop_obj("chest_lid");
  shadows(o, true);
  cw_node3d_set_object(lid, o), t3_release(o);
  cw_node3d_set_position(lid, (t3_vec3){ 0, 0.6f, -0.31f });
  OBJ_PART[i] = lid;
  col_box(rg, x, y + 0.4f, z, 0.5f, 0.4f, 0.31f, yaw);
  return i;
}
static int chest(int rg, float x, float z, float yaw, int item, int flag) {
  return chest_at(rg,x,ground_min(x,z,.5f,.5f,yaw),z,yaw,item,flag);
}
static int pickup(int rg, float x, float z, int item, int flag) {
  float y = world_ground(x, z, world_height(x, z) + 6);
  int i = obj_add((wobj){ OB_PICKUP, rg, x, y, z, 0, 0, 0, 0, item, flag, -1, 0 });
  static const char *const FILE_OF[IT_KINDS] = { "", "heart", "charm", "key_sun", "key_moon", "maul", "tonic" };
  cw_node n = cw_node_new("Node3D", "Pickup");
  cw_node_add_child(W_region_node[rg], n);
  t3_object *o = prop_obj(FILE_OF[item]);
  shadows(o, true);
  cw_node3d_set_object(n, o), t3_release(o);
  cw_node3d_set_position(n, (t3_vec3){ x, y + 0.5f, z });
  OBJ_NODE[i] = n;
  cw_node l = cw_node_new("OmniLight3D", "Glow");
  cw_node_add_child(n, l);
  cw_node_set(l, "fog_energy", cw_val_float(0));
  cw_node_set(l, "color", item == IT_HEART ? cw_val_color(1, 0.35f, 0.45f, 1) : item == IT_KEY_MOON ? cw_val_color(0.7f, 0.5f, 1, 1) : cw_val_color(1, 0.85f, 0.45f, 1));
  cw_node_set(l, "energy", cw_val_float(10));
  cw_node_set(l, "range", cw_val_float(5));
  cw_node3d_set_position(l, (t3_vec3){ 0, 0.6f, 0 });
  OBJ_PART[i] = l;
  return i;
}
static t3_material *world_material_vc(int mt);

/* A single moving leaf, including the raised trim on both faces. The
 * vertices are local to the hinge assembly, so set their colour here
 * rather than sampling the terrain at the origin. */
static void door_trim(mbuf *m, float x, float y, float z, float w, float h, float depth,
                      float roll, t3_color tint) {
  int first = m->nv;
  mb_box(m, x,y,z, w*.5f,h*.5f,depth*.5f, 0, 2.2f);
  float c = cw_cos(roll), s = cw_sin(roll);
  for (int i = first; i < m->nv; i++) {
    float *p = m->p + 3*i, *n = m->n + 3*i, *col = m->c + 3*i;
    float dx = p[0]-x, dy = p[1]-y, nx = n[0], ny = n[1];
    p[0] = x + c*dx - s*dy; p[1] = y + s*dx + c*dy;
    n[0] = c*nx - s*ny; n[1] = s*nx + c*ny;
    float dry = .52f + .48f*cw_clampf(p[1]/1.35f, 0, 1);
    col[0] = tint.r*dry; col[1] = tint.g*dry; col[2] = tint.b*dry;
  }
}

static void shortcut_door(mbuf *m, float w, float h, float thick) {
  const t3_color oak = {.48f,.32f,.27f}, dark = {.072f,.095f,.14f}, gold = {1.24f,.94f,.42f};
  door_trim(m, 0,h*.5f,0, w,h,thick, 0, oak);
  for (int side = -1; side <= 1; side += 2) {
    float face = side*thick*.5f;
    for (int end = -1; end <= 1; end += 2) {
      float x = end*(w*.5f-.125f);
      door_trim(m, x,h*.5f,face, .21f,h-.04f,.064f, 0, dark);
      float y = end > 0 ? h-.33f : .78f;
      door_trim(m, 0,y,face, w-.07f,.19f,.09f, 0, dark);
      door_trim(m, 0,y,face+side*.05f, w-.15f,.032f,.016f, 0, gold);
      for (int j = -2; j <= 2; j++)
        door_trim(m, j*(w-.34f)*.25f,y,face+side*.061f, .092f,.092f,.028f, CW_PI*.25f, gold);
    }
    /* A lozenge surrounds the pull, with light catching the inner edge. */
    float cy = (h+.45f)*.5f;
    for (int i = 0; i < 4; i++) {
      float a = (2*i+1)*CW_PI*.25f;
      float dx = cw_sin(a), dy = cw_cos(a);
      door_trim(m, .55f*dx,cy+.55f*dy,face, 1.1f,.12f,.068f, -a, dark);
      door_trim(m, .505f*dx,cy+.505f*dy,face+side*.037f, 1.01f,.025f,.015f, -a, gold);
    }
    door_trim(m, 0,cy,face, .35f,.35f,.08f, CW_PI*.25f, dark);
    door_trim(m, 0,cy,face+side*.052f, .18f,.18f,.036f, CW_PI*.25f, gold);
    door_trim(m, 0,cy-.115f,face+side*.09f, .064f,.30f,.08f, 0, gold);
  }
}

/* a panel that blocks a way (a gate's bars, a door, a cracked wall): its own node and body */
static int barrier(int kind, int rg, int mt, float x, float z, float yaw, float w, float h, float thick, int item, int flag, int side) {
  float y = ground_min(x, z, w / 2, thick / 2, yaw) - 0.3f;
  int i = obj_add((wobj){ kind, rg, x, y, z, yaw, w, h, thick, item, flag, -1, side });
  /* drawn as its own mesh */
  mbuf m = { 0 };
  float top = ground_max(x, z, w / 2, thick / 2, yaw) + h;
  if (kind == OB_GATE) { /* iron bars and cross rails */
    int bars = (int)(w / 0.35f);
    for (int b = 0; b < bars; b++) mb_box(&m, ((float)b + 0.5f) / (float)bars * w - w / 2, (top - y) / 2, 0, 0.05f, (top - y) / 2, 0.05f, 0, 2);
    for (int r = 0; r < 3; r++) mb_box(&m, 0, 0.6f + (float)r * (top - y - 1) / 2, 0, w / 2, 0.08f, 0.07f, 0, 2);
  } else if (kind == OB_DOOR) {
    shortcut_door(&m, w,top-y,thick);
    /* The jambs remain part of the walls when the leaf swings away.
     * Sink them into the existing piers and parapet outside the opening. */
    bool keep = rg == RG_KEEP;
    int stone = keep ? MT_STONE_RED : MT_STONE;
    float offset = w*.5f + .36f;
    for (int end = -1; end <= 1; end += 2) {
      float px = keep ? x + end*offset*cw_cos(yaw) : x;
      float pz = keep ? z - end*offset*cw_sin(yaw) : z - end*3;
      float r = keep ? .34f : .66f;
      float cap = keep ? top+.48f : ground_min(px,pz,.7f,.7f,0)+5.7f;
      if (keep) {
        float foot = ground_min(px,pz,r,r,yaw)-.32f;
        mb_box(&MB[rg][stone],px,(cap+foot)*.5f,pz,r,(cap-foot)*.5f,r,yaw,2.2f);
      }
      mb_box(&MB[rg][MT_SLATE],px,cap,pz,r+.12f,.12f,r+.12f,yaw,2.2f);
      mb_box(&MB[rg][stone],px,cap+.18f,pz,r+.04f,.075f,r+.04f,yaw,2.2f);
      mb_box(&MB[rg][MT_SLATE],px,cap-.29f,pz,r+.075f,.07f,r+.075f,yaw,2.2f);
    }
  } else { /* the cracked wall: rough blocks */
    int cols = (int)(w / 0.9f), rows = (int)((top - y) / 0.6f);
    for (int r = 0; r < rows; r++)
      for (int cc = 0; cc < cols; cc++) {
        float j = hash01(cc, r, 77) * 0.12f;
        mb_box(&m, ((float)cc + 0.5f + ((r & 1) ? 0.25f : -0.25f)) / (float)cols * w - w / 2, ((float)r + 0.5f) / (float)rows * (top - y), j, w / (float)cols / 2 - 0.02f,
               (top - y) / (float)rows / 2 - 0.02f, thick / 2 - j, 0, 2.4f);
      }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, m.p, m.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, m.n, m.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, m.uv, m.nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, m.ix, m.ni, 1));
  if (kind == OB_DOOR) t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, m.c, m.nv, 3));
  free(m.p), free(m.n), free(m.uv), free(m.c), free(m.ix);
  extern t3_material *world_material(int mt, float tint);
  t3_mesh *mesh = t3_mesh_new(g, kind == OB_DOOR ? world_material_vc(mt) : world_material(kind == OB_GATE ? MT_IRON : mt, kind == OB_CRACKED ? 0.85f : 1));
  mesh->base.cast_shadow = true, mesh->base.receive_shadow = true;
  char nm[24];
  snprintf(nm, sizeof nm, "Barrier%d", i);
  cw_node n = cw_node_new("MeshInstance3D", nm);
  cw_node_add_child(W_region_node[rg], n);
  cw_mesh3d_set_procedural(n, mesh);
  t3_release(mesh), t3_release(g);
  cw_node3d_set_position(n, (t3_vec3){ x, y, z });
  cw_node3d_set_rotation(n, (t3_vec3){ 0, yaw, 0 });
  OBJ_NODE[i] = n;
  cw_body3d_def bd = cw_body3d_default_def();
  bd.type = CW_BODY_STATIC;
  OBJ_BODY[i] = cw_body3d_create(W_phys, &bd);
  float s, c;
  cw_sincos(yaw * 0.5f, &s, &c);
  cw_shape3d_def sd = cw_shape3d_default_def();
  cw_shape3d_box(OBJ_BODY[i], &sd, (t3_vec3){ w / 2, (top - y) / 2, thick / 2 + 0.05f }, (cw_xform3){ .p = { x, (top + y) / 2, z }, .q = { 0, s, 0, c } });
  return i;
}
static int lever(int rg, float x, float z, float yaw, int door, int flag) {
  float y = world_height(x, z);
  int i = obj_add((wobj){ OB_LEVER, rg, x, y, z, yaw, 0.5f, 1, 0.5f, 0, flag, door, 0 });
  OBJ_NODE[i] = prop(rg, "lever", x, z, yaw, 1, 0.25f, 0.05f, true);
  cw_node arm = cw_node_new("Node3D", "Arm");
  cw_node_add_child(OBJ_NODE[i], arm);
  t3_object *o = prop_obj("lever_arm");
  cw_node3d_set_object(arm, o), t3_release(o);
  cw_node3d_set_position(arm, (t3_vec3){ 0, 1.0f, 0 });
  cw_node3d_set_rotation(arm, (t3_vec3){ -0.7f, 0, 0 });
  OBJ_PART[i] = arm;
  col_box(rg, x, y + 0.5f, z, 0.25f, 0.5f, 0.25f, yaw);
  return i;
}

/* show an object's state: a gate up, a door open, a wall gone, a chest open, a pickup gone, a lever pulled */
static float OBJ_ANIM[MAXOBJ];
void world_obj_state(int i, bool done) {
  if (i < 0 || i >= g_nobj) return;
  wobj *o = &g_obj[i];
  OBJ_ANIM[i] = done ? 1 : 0;
  switch (o->kind) {
  case OB_GATE: case OB_DOOR: case OB_CRACKED:
    if (done && cw_body3d_valid(OBJ_BODY[i])) cw_body3d_destroy(OBJ_BODY[i]), OBJ_BODY[i] = (cw_body3d){ 0 };
    if (o->kind == OB_CRACKED) cw_node_set(OBJ_NODE[i], "visible", cw_val_bool(!done));
    else if (o->kind == OB_GATE) cw_node3d_set_position(OBJ_NODE[i], (t3_vec3){ o->x, o->y + (done ? o->sy + 0.4f : 0), o->z });
    else { /* a door swings open on its hinge (its left end) */
      float yaw = o->yaw + (done ? 1.75f : 0), s = cw_sin(o->yaw), c = cw_cos(o->yaw), hx = o->x - c * o->sx / 2, hz = o->z + s * o->sx / 2;
      float s2 = cw_sin(yaw), c2 = cw_cos(yaw);
      cw_node3d_set_position(OBJ_NODE[i], (t3_vec3){ hx + c2 * o->sx / 2, o->y, hz - s2 * o->sx / 2 });
      cw_node3d_set_rotation(OBJ_NODE[i], (t3_vec3){ 0, yaw, 0 });
    }
    break;
  case OB_CHEST: if (OBJ_PART[i].id) cw_node3d_set_rotation(OBJ_PART[i], (t3_vec3){ done ? -1.9f : 0, 0, 0 }); break;
  case OB_PICKUP: cw_node_set(OBJ_NODE[i], "visible", cw_val_bool(!done)); break;
  case OB_LEVER: if (OBJ_PART[i].id) cw_node3d_set_rotation(OBJ_PART[i], (t3_vec3){ done ? 0.7f : -0.7f, 0, 0 }); break;
  default: break;
  }
}

/* the highest walkable top under (x, z) below from_y: the terrain, or a box (a step, a floor) */
float world_ground(float x, float z, float from_y) {
  float best = world_height(x, z);
  for (int i = 0; i < nbox; i++) {
    const sbox *b = &BOX[i];
    float top = b->cy + b->hy;
    if (top <= best || top > from_y) continue;
    float dx = x - b->cx, dz = z - b->cz, s = cw_sin(b->yaw), c = cw_cos(b->yaw);
    float lx = dx * c - dz * s, lz = dx * s + dz * c;
    if (fabsf(lx) <= b->hx && fabsf(lz) <= b->hz) best = top;
  }
  return best;
}

/* ── materials ─────────────────────────────────────────────────────── */
static t3_texture *load_tex(const char *path, bool srgb) {
  size_t len = 0;
  void *png = cw_vfs_exists(path) ? cw_vfs_read(path, &len) : NULL;
  t3_texture *tx = png ? t3_texture_load_memory(png, len) : NULL;
  free(png);
  if (!tx) { cw_error("emberthrone: the texture %s did not load", path); return NULL; }
  tx->wrap_s = tx->wrap_t = T3_REPEAT;
  tx->flip_y = false;
  tx->generate_mipmaps = true;
  tx->min_filter = T3_LINEAR_MIPMAP_LINEAR;
  tx->mag_filter = T3_LINEAR;
  tx->anisotropy = 8;
  tx->color_space = srgb ? T3_SRGB_COLOR_SPACE : T3_NO_COLOR_SPACE;
  return tx;
}
static t3_material *MAT[MT_COUNT];
static t3_material *MAT_TINT[MT_COUNT];
t3_material *world_material(int mt, float tint) {
  static const char *const SET[MT_COUNT] = { "stone", "stone_red", "marble", "flag", "wood", "iron", "slate" };
  if (!MAT[mt]) {
    char p[64];
    t3_material *m = t3_mesh_standard_material_new(0xffffff);
    snprintf(p, sizeof p, "textures/%s_c.png", SET[mt]);
    t3_texture *c = load_tex(p, true);
    snprintf(p, sizeof p, "textures/%s_n.png", SET[mt]);
    t3_texture *n = load_tex(p, false);
    snprintf(p, sizeof p, "textures/%s_orm.png", SET[mt]);
    t3_texture *o = load_tex(p, false);
    if (c) t3_material_set_texture(m, T3_MAP, c), t3_release(c);
    if (n) t3_material_set_texture(m, T3_NORMAL_MAP, n), t3_release(n);
    if (o) t3_material_set_texture(m, T3_ROUGHNESS_MAP, o), t3_material_set_texture(m, T3_AO_MAP, o), t3_release(o);
    m->roughness = 1, m->metalness = mt == MT_IRON ? 0.6f : 0;
    m->normal_scale = (t3_vec2){ 1, 1 };
    MAT[mt] = m;
  }
  if (tint >= 0.999f) return MAT[mt];
  if (!MAT_TINT[mt]) {
    MAT_TINT[mt] = t3_material_clone(MAT[mt]);
    MAT_TINT[mt]->color = (t3_color){ 0.82f, 0.78f, 0.72f };
  }
  return MAT_TINT[mt];
}
/* the merged buildings' material: the set's, with their vertex colour (mb_colour) multiplied in */
static t3_material *MAT_VC[MT_COUNT];
static t3_material *world_material_vc(int mt) {
  if (!MAT_VC[mt]) MAT_VC[mt] = t3_material_clone(world_material(mt, 1)), MAT_VC[mt]->vertex_colors = true;
  return MAT_VC[mt];
}

/* ── foes and route ────────────────────────────────────────────────── */
static void foe_r(int kind, int rg, int group, float x, float z, float yaw, int role) {
  if (g_nfoe >= MAXE) return;
  g_foe[g_nfoe] = (wfoe){ kind, rg, group, x, z, yaw, IS_BOSS(kind) ? 100 + kind : -1, role };
  g_nfoe++;
}
static void foe(int kind, int rg, int group, float x, float z, float yaw) { foe_r(kind, rg, group, x, z, yaw, R_PLAIN); }
static void route(float x, float z, int act, int obj, int need) {
  if (g_nroute < (int)(sizeof g_route / sizeof g_route[0])) g_route[g_nroute++] = (wroute){ x, z, need, act, obj };
}

/* ── the build ─────────────────────────────────────────────────────── */
/* "moss": places in the meadow for the ground's look (tests/emberthrone-moss.mjs): up to 8 points deep inside moss
 * patches (layer 5: every texel within 2 m moss) and, for each, the nearest point as deep inside plain grass (layer 0),
 * at least 5 m from it, as x z pairs */
#define PN (WORLD_N + 1) /* the terrain's samples a side */
static uint8_t PAINT[PN * PN];
static bool deep(int x, int z, int layer) {
  for (int b = -2; b <= 2; b++)
    for (int a = -2; a <= 2; a++) {
      int xx = x + a, zz = z + b;
      if (xx < 0 || zz < 0 || xx >= PN || zz >= PN || PAINT[zz * PN + xx] != layer + 1) return false;
    }
  return true;
}
static void cmd_moss(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_reply_printf(r, "{\"points\":[");
  int n = 0;
  for (int z = 4; z < WORLD_N - 4 && n < 8; z += 3)
    for (int x = 4; x < WORLD_N - 4 && n < 8; x += 3) {
      if (!deep(x, z, 5)) continue;
      bool near = false; /* (one point a patch: none within 12 m of the last) */
      static int lx[8], lz[8];
      for (int k = 0; k < n; k++) near |= abs(lx[k] - x) < 12 && abs(lz[k] - z) < 12;
      if (near) continue;
      int gx = -1, gz = -1, bd = 1 << 30;
      for (int b = -20; b <= 20; b++)
        for (int a = -20; a <= 20; a++) {
          int d = a * a + b * b;
          if (d < 25 || d >= bd || !deep(x + a, z + b, 0)) continue;
          bd = d, gx = x + a, gz = z + b;
        }
      if (gx < 0) continue;
      lx[n] = x, lz[n] = z;
      /* the headings (0, 90, 180, 270 degrees) from which a standing eye 12 m back sees the point: nothing in the line */
      cw_phys_filter f = cw_phys_filter_layers(1u | 8u);
      int clear = 0;
      float pitch[4];
      for (int k = 0; k < 4; k++) {
        float a = (float)k * CW_PI / 2, cx = (float)x + cw_sin(a) * 12, cz = (float)z + cw_cos(a) * 12;
        t3_vec3 o = { cx, world_height(cx, cz) + 1.7f, cz }, p = { (float)x, world_height((float)x, (float)z) + 0.05f, (float)z };
        pitch[k] = cw_atan2(p.y - o.y, 12) * 180 / CW_PI;
        cw_ray_hit3d h;
        clear |= !cw_world3d_raycast(world_phys(), o, (t3_vec3){ p.x - o.x, p.y - o.y, p.z - o.z }, &f, &h) || h.fraction > 0.98f ? 1 << k : 0;
      }
      cw_reply_printf(r, "%s{\"moss\":[%d,%d],\"grass\":[%d,%d],\"clear\":%d,\"pitch\":[%.2f,%.2f,%.2f,%.2f]}", n ? "," : "", x, z, gx, gz, clear, pitch[0], pitch[1], pitch[2], pitch[3]);
      n++;
    }
  cw_reply_printf(r, "]}");
}

/* Distance from the worn edge of the marsh cutting. The ramps keep
 * their broad, level walking surface under the narrower soil track. */
static float cutting_edge(float x, float z) {
  if (x < 319 || x > 404) return 100;
  float axis = 282 + (x-360)*(x<360 ? 2.f/3 : .5f);
  if (fabsf(z-axis) > 10) return 100;
  float bend = 1.48f*cw_sin(.185f*x)+.52f*cw_sin(.43f*x);
  float width = 1.12f+1.16f*fbm(x/5,z/4,1921,3);
  width += 3.8f*(1-smooth01(319,329,x)) + 1.2f*smooth01(398,404,x);
  return fabsf(z-axis-bend) - width;
}

/* A footworn trail from the marsh ramp to the shrine and on to the
 * chest. Keep the soil and the fern beds on the same winding edge. */
static float wood_trail(float x, float z) {
  if (x < 402 || x > 515) return 0;
  float axis = x < 445 ? 322+(x-445)*18/41 : 322+(x-445)*40/65;
  if (fabsf(z-axis) > 6) return 0;
  float bend = 1.02f*cw_sin((x-404)*.31f) + .47f*cw_sin((x-404)*.67f);
  float width = 1.04f + .76f*vnoise(x/5,z/5,1775);
  float wear = fabsf(z-axis-bend) + .85f*(fbm(x/2,z/2,1776,2)-.5f);
  return (1-smooth01(width-.65f,width+.92f,wear))*smooth01(402,406,x)*(1-smooth01(510,515,x));
}

/* Broken paving leads through the snow from the switchback to the
 * shrine, up to the bell towers and back west along the cliff. */
static float frost_road(float x, float z) {
  if (x<372 || x>461 || z<91 || z>138) return 0;
  static const float path[][2] = {
    {376,118},{390,121},{407,128},{418,130},{424,120},
    {433,115},{440,109},{446,107},{454,101},{440,98},{422,100},{399,101},{376,98}
  };
  float d2=36;
  for (int k=1; k<CW_ARRAY_LEN(path); k++) {
    float dx=x-path[k-1][0], dz=z-path[k-1][1];
    float u=path[k][0]-path[k-1][0], v=path[k][1]-path[k-1][1];
    float t=cw_clampf((dx*u+dz*v)/(u*u+v*v),0,1);
    dx-=t*u, dz-=t*v;
    d2=fminf(d2,dx*dx+dz*dz);
  }
  if (d2>=25) return 0;
  float drift=fbm(x/5,z/4,8014,3);
  float width=1.05f+1.36f*drift;
  return 1-smooth01(width-.69f,width+1.1f,sqrtf(d2)+1.45f*(vnoise(x/2,z/2,8015)-.5f));
}

/* the terrain's samples as the land has them (cw_parallel_for rows: each reads the analytic land only, the same bits on
 * any thread), kept from the shaping to the painting */
static struct { float *h, oy; int *pt, *rgn, *ov, *bl; } SHAPE;
static void shape_rows(int z0, int z1, int worker, void *ctx) {
  (void)worker, (void)ctx;
  for (int z = z0; z < z1; z++)
    for (int i = z * PN, x = 0; x < PN; x++, i++) SHAPE.h[i] = land_ex((float)x, (float)z, &SHAPE.pt[i], &SHAPE.rgn[i], &SHAPE.ov[i], &SHAPE.bl[i]) - SHAPE.oy;
}
static void shape_land(void) {
  const size_t n = (size_t)PN * PN;
  SHAPE.h = malloc(sizeof(float) * n), SHAPE.pt = malloc(sizeof(int) * n), SHAPE.rgn = malloc(sizeof(int) * n), SHAPE.ov = malloc(sizeof(int) * n), SHAPE.bl = malloc(sizeof(int) * n);
  SHAPE.oy = cw_terrain_get_def(W_terrain)->origin.y;
  cw_parallel_for(PN, 8, shape_rows, NULL);
}
static void paint_land(void) {
  const int N = WORLD_N + 1;
  float *h = SHAPE.h;
  uint32_t *ctl = malloc(sizeof(uint32_t) * (size_t)N * N);
  int *pt = SHAPE.pt, *rgn = SHAPE.rgn, *ov = SHAPE.ov, *bl = SHAPE.bl;
  cw_terrain_set_heights_m(W_terrain, 0, 0, N, N, h);
  /* paint: the zone's layer on the flat, rock on the steep, grass and flowers blended in the meadow, a path's edge
   * softened into what is beside it */
  for (int z = 0; z < N; z++)
    for (int x = 0; x < N; x++) {
      int i = z * N + x;
      float hl = h[z * N + CW_MAX(x - 1, 0)], hr = h[z * N + CW_MIN(x + 1, N - 1)], hd = h[CW_MAX(z - 1, 0) * N + x], hu = h[CW_MIN(z + 1, N - 1) * N + x];
      float slope = sqrtf((hr - hl) * (hr - hl) + (hu - hd) * (hu - hd)) * 0.5f;
      int base = pt[i], over = base;
      int blend = 0;
      float n = fbm((float)x / 9, (float)z / 9, 501, 3);
      /* patches of a second layer are whole texels of that layer with a narrow blended rim: the shader reads the
       * second layer only where a texel blends, so a wide soft blend everywhere doubles the terrain's cost */
#define PATCH(lo, hi, other) do { if (n >= (hi)) base = (other), over = (other), blend = 0; \
    else if (n > (lo)) over = (other), blend = (int)(((n - (lo)) / ((hi) - (lo))) * 220); } while (0)
      if (base == 0) {                                                          /* darker moss in patches */
        PATCH(0.7f, 0.76f, 5);
        /* and over 25 m swathes of the meadow, a drier, yellow-olive stretch (the packed earth showing in the grass's low
         * places) or a darker, cooler one (the moss), each only a light share, so the grass reads as many greens */
        static int noswath = -1;
        if (noswath < 0) noswath = getenv("ADV_PROBE_NOSWATHES") != NULL; /* (perf probe: the swathes out) */
        if (base == 0 && over == 0 && !noswath) {
          float m = fbm((float)x / 25, (float)z / 25, 707, 3);
          if (m > 0.58f) over = 2, blend = (int)(cw_clampf((m - 0.58f) / 0.14f, 0, 1) * 45);
          else if (m < 0.42f) over = 5, blend = (int)(cw_clampf((0.42f - m) / 0.12f, 0, 1) * 110);
        }
      }
      else if (base == 1) PATCH(0.58f, 0.66f, 4);                              /* rock through the snow, in broad patches */
      else if (base == 3 && rgn[i] == RG_CANYON) {
        /* the canyon floor: the sandstone's darker strata cropping out through the sand in thin broken bands that run
         * across the canyon (whole texels of the darker packed layer at a band's heart, a blended rim; the cliffs' violet
         * rock here read as standing water under the canyon's blue fill), and between them darker stretches where the sand
         * lies thin, so the floor under a fight is never one even sheet of sand */
        float fx = (float)x, fz = (float)z;
        float band = cw_sin((fx * 0.55f + fz * 0.83f) / 4.5f + fbm(fx / 16, fz / 16, 613, 3) * 7);
        float brk = fbm(fx / 10, fz / 10, 617, 3);
        float s = cw_clampf((band - 0.8f) / 0.08f, 0, 1) * cw_clampf((brk - 0.45f) / 0.06f, 0, 1);
        if (s >= 1) base = 2, over = 2, blend = 0;
        else if (s > 0) over = 2, blend = (int)(s * 220);
        else {
          float m = fbm(fx / 14, fz / 14, 719, 3);
          /* Break the broad dark patches with fingers of sandy grass. */
          float bank = smooth01(5,12,fabsf(fx-162));
          m += bank*(.08f+.26f*(fbm(fx/4,fz/4,720,2)-.34f));
          if (m < .4f) base = 2, over = 2, blend = 0;
          else if (m < .49f) over = 2, blend = (int)(cw_clampf((.49f-m)/.09f,0,1)*220);
        }
      }
      else if (base == 5 && rgn[i] == RG_WOOD) { base = 0, over = 0; n = 1 - n; PATCH(0.58f, 0.64f, 5); } /* the wood: grass, moss in the hollows */
      else if (base == 5) { float dry = (h[i] + SHAPE.oy - 8.6f) * 1.2f; if (dry >= 1) base = 0, over = 0; else if (dry > 0.6f) over = 0, blend = (int)((dry - 0.6f) / 0.4f * 220); } /* grass on the marsh's dry humps */
      else if (base == 7) {                                                     /* the keep's hill: rock through the ash */
        PATCH(0.6f, 0.66f, 4);
        /* and cold teal moss in patches: the warm keep carries its complementary accent in its own ground */
        if (base == 7 && over == 7) { n = fbm((float)x / 6, (float)z / 6, 909, 3); if (n > 0.5f) over = 5, blend = (int)(cw_clampf((n - 0.5f) / 0.14f, 0, 1) * 225); } /* (an overlay: the height blend lets it up in the ash's hollows first, fading at its edges) */
      }
      /* the keep's paving: its scan carries moss in the joints already; over 9 m swathes, packed dirt let up into the low
       * joints by the height blend (never more than half a texel's share), so a long courtyard of one cobble breaks into
       * worn and swept stretches. (A moss overlay in patches here drew as blocks of the control grid.) */
      else if (base == 6 && rgn[i] == RG_KEEP) {
        n = fbm((float)x / 9, (float)z / 9, 911, 3);
        if (n > 0.52f) over = 2, blend = (int)(cw_clampf((n - 0.52f) / 0.2f, 0, 1) * 120);
      }
#undef PATCH
      if (bl[i] > 0) over = ov[i], blend = bl[i]; /* a path's soft edge */
      if (rgn[i] == RG_WOOD && (base == 5 || base == 0)) {
        float trail = wood_trail((float)x, (float)z);
        if (trail > .95f) base = over = 2, blend = 0;
        else if (trail > .05f) over = 2, blend = (int)(255*trail);
      }
      /* Ash in the joints, then grass on the banks beside the climb.
       * Follow the road centre through the turn at the courtyard wall. */
      if (x>=74 && x<=104 && z>=207 && z<=239) {
        float along = (97-x)*.687f+(232-z)*.727f;
        float edge = fabsf((97-x)*.727f-(232-z)*.687f);
        float bank = fbm(x/4.f,z/5.f,3210,3);
        float reach = smooth01(-3,2,along)*(1-smooth01(19,24,along));
        float width = edge+1.9f*(bank-.5f);
        float wear = reach*(.29f+.19f*bank+.57f*smooth01(1.2f,3.6f,width));
        float stone = base==6 ? 1 : 0;
        stone += ((over==6 ? 1 : 0)-stone)*blend/255.f;
        if (wear>0 && stone>0) {
          float left = stone*(1-wear);
          if (left<.13f) base=over=7, blend=0;
          else base=6, over=7, blend=(int)(255*(1-left));
        }
        float turf = reach*smooth01(2.7f,4.6f,width)*(1-smooth01(6,9,width));
        if (turf>.12f && slope<.7f) base=7, over=0, blend=(int)(255*turf);
      }
      /* Dark silt between the stones on the way into the shallows.
       * Keep the path dominant so grass stays off the exposed gravel. */
      if (rgn[i] == RG_MARSH && base == 2 && !bl[i] && z > 167 && z < 199) {
        float shore = smooth01(167,177,z)*(1-smooth01(193,199,z));
        float wet = fbm(x/3.f,z/5.f,2011,3);
        float margin = fabsf(x-248-(z-144)*22/94+.64f*cw_sin(z*.52f));
        over = 5;
        blend = (int)(shore*(36+56*wet+33*smooth01(.25f,1.6f,margin)));
      }
      /* Water gathers in the joints outside the lotus. Keep a dry
       * border around the inlay and break up the long runs of cobbles. */
      if (rgn[i] == RG_MARSH && base == 6 && !bl[i]) {
        float r = sqrtf(dist2(x,z,276,276));
        float damp = fbm(x/4.f,z/5.f,1853,3);
        float edge = smooth01(11,17,r+3*(damp-.5f));
        over = 5;
        blend = (int)(255*(.18f+.24f*damp+.52f*edge*smooth01(.23f,.69f,damp)));
      }
      /* Weather the joints around the brass dial. Keep the swept
       * paving at its rim and let damp soil spread in from the verge. */
      if (rgn[i] == RG_SPIRE && base == 6 && !bl[i]) {
        float radius = sqrtf(dist2(x,z,SPIRE_X,SPIRE_Z));
        float damp = fbm(x/4.f,z/5.f,8213,3);
        over = 5;
        blend = (int)(255*(.22f + .23f*damp + .19f*smooth01(8,14,radius)*smooth01(.27f,.69f,damp)));
      }
      if (rgn[i]==RG_HEIGHTS && slope<.61f && pt[i]==1) {
        float road=frost_road(x,z);
        if (road>.03f) {
          float drift=fbm(x/4.f,z/6.f,8020,3);
          float wear=road*(.29f+.71f*smooth01(.235f,.70f,drift));
          base=1, over=6, blend=(int)(wear*255);
          if (wear>.94f) base=over=6, blend=0;
        }
      }
      /* Wind scours the middle of the saddle, leaving snow tongues
       * across the old paving and deeper banks on the uphill side. */
      if (x>=282 && x<=376 && z>63 && z<105 && slope<.7f) {
        float side=pass_offset(x,z);
        if (fabsf(side)<5.5f) {
          float drift=fbm((x+.7f*side)/5,z/4.f,8026,3);
          float wear=1-smooth01(.48f,2.7f,fabsf(side+.36f*cw_sin(x*.47f))+1.8f*(drift-.5f));
          wear*=.26f+.74f*smooth01(.24f,.63f,drift);
          base=1, over=6, blend=(int)(255*wear);
          if (wear<.05f) over=1, blend=0;
          if (wear>.95f) base=6, blend=0;
        }
      }
      float verge = cutting_edge(x,z);
      if (verge < 8 && slope < .85f) {
        base = over = n < .41f ? 5 : 0;
        blend = 0;
        if (verge < -.75f) base = over = 2;
        else if (verge < .85f) over = 2, blend = (int)(255*(1-smooth01(-.75f,.85f,verge)));
      }
      /* Ochre dust collects along the canyon road and between the two
       * wheel tracks. Work on the control map after the ramps are laid
       * down so the cuts through the sandstone get the same treatment. */
      if (rgn[i]==RG_CANYON && z>110 && z<170 && x>136 && x<192 &&
          (base==2 || base==3) && (over==2 || over==3)) {
        float dust=fbm(x/4.f,z/6.f,1772,3);
        float reach=smooth01(110,124,z)*(1-smooth01(150,170,z)) *
                    smooth01(136,150,x)*(1-smooth01(179,192,x));
        float verge=fabsf(x-160+1.7f*(vnoise(0,z/9.f,1773)-.5f));
        float rut=1-smooth01(.16f,1.08f,fabsf(verge-1.24f));
        float earth=base==2 ? 1.f : 0.f;
        if (over!=base) earth+=((over==2 ? 1.f : 0.f)-earth)*blend/255.f;
        float sand=smooth01(.21f,.66f,dust+.09f-.34f*rut);
        earth*=1-reach*sand;
        if (earth<.04f) base=over=3, blend=0;
        else if (earth>.96f) base=over=2, blend=0;
        else base=3, over=2, blend=(int)(255*earth);
      }
      /* rock (in shadow) only on the steep, where the kit's rocks heap over it (place_cliffs, from 33 degrees); the gentler
       * flanks keep their region's ground; the hollow keeps its grass up to 45 degrees */
      bool hollow = slope > 0.55f && (rgn[i] >= 0 ? rgn[i] : world_region_at((float)x, (float)z)) == RG_MEADOW;
      float rock0 = hollow ? 0.85f : 0.72f, rock1 = hollow ? 1.2f : 1.05f;
      if (rgn[i] == RG_MEADOW && z < 230 && z > 189 && abs(x - 160) > 6) {
        rock0 = 0.22f + 0.26f * n;
        rock1 = rock0 + 0.19f;
      }
      if (slope > rock0) { over = 4, blend = (int)(cw_clampf((slope - rock0) * 3.0f, 0, 1) * 255); }
      if (slope > rock1) base = 4, blend = 0;
      /* Damp seams run across the slopes of the wood. Keep bare stone
       * on the steepest faces and let the moss gather on shelves. */
      if (rgn[i] == RG_WOOD && base == 4 && slope > rock1) {
        float seam = fbm((x+.43f*z)/7.f, (h[i]-.13f*x+.06f*z)/2.4f, 2319, 3);
        float wet = smooth01(.40f,.63f,seam+.21f*(n-.5f)-.09f*(slope-1.3f));
        if (wet > .98f) base = over = 5;
        else if (wet > .02f) over = 5, blend = (int)(255*wet);
      }
      /* no uv rotation or scale step: the engine takes both from the nearest control texel unblended, so a change between
       * neighbours is a straight seam (it was a 4 m grid of them); its stochastic tiling already breaks the repeat */
      if (base==0 || over==0)
        for (int k=0; k<CW_ARRAY_LEN(cottages); k++) {
          const struct cottage *c=&cottages[k];
          if (fabsf(x-c->x)<=c->w*.5f+.65f && fabsf(z-c->z)<=c->d*.5f+.65f)
            base=over=2, blend=0;
        }
      ctl[i] = cw_terrain_control(base, over, blend, 0, 0, false);
      PAINT[i] = (uint8_t)(blend == 0 && rgn[i] == RG_MEADOW ? base + 1 : 0); /* (the moss command: whole texels of the meadow) */
    }
  cw_terrain_set_control(W_terrain, 0, 0, N, N, ctl);
  cw_terrain_sync_physics(W_terrain);
  cw_terrain_scatter_invalidate(W_terrain);
  for (int i = 0; i < N * N; i += 97) W_hash = (W_hash ^ (uint32_t)(int)(h[i] * 1000)) * 16777619u;
  free(h), free(ctl), free(pt), free(rgn), free(ov), free(bl);
}

/* The old aqueduct. A recessed arch carries the outer ring, which has
 * lost its upper courses. Bend each stone about the spring line, keeping
 * the mortar joints radial and the material's courses along the curve. */
static void arch_rings(mbuf *b, float cx, float z, float spring, float radius, int bands, float thickness);
static void aqueduct(float cx, float z, float spring, float radius) {
  mbuf *b = &MB[RG_MEADOW][MT_STONE];
  for (int side = -1; side <= 1; side += 2) {
    float x = cx + side * (radius + 1.25f);
    float foot = ground_min(x, z, 1.9f, 2.2f, 0) - 1;
    box_add(RG_MEADOW, MT_STONE, x, (foot + spring) / 2, z, 1.26f, (spring - foot) / 2, 1.65f, 0, true);
    for (int k = 0; k < 3; k++)
      mb_box(b, x, spring - 0.2f - k * 0.36f, z, 1.68f - k * 0.15f, 0.19f, 2.08f - k * 0.16f, 0, 3.4f);
    for (int k = -1; k <= 1; k += 2)
      mb_box(b, x + k * 0.82f, (foot + spring - 0.6f) / 2, z, 0.32f, (spring - foot - 0.6f) / 2, 1.88f, 0, 3.9f);
  }
  arch_rings(b, cx, z, spring, radius, 3, 1);
}

static void arch_rings(mbuf *b, float cx, float z, float spring, float radius, int bands, float thickness) {
  for (int band = 0; band < bands; band++) {
    int count = 23 + band * 6;
    float r = radius + band * 0.89f, step = CW_PI / count;
    for (int i = 0; i < count; i++) {
      if (band == 2 && i > 6 && i < 22) continue;
      float a = (i + 0.5f) * step;
      float h = 0.46f + 0.12f * hash01(i, band, 800);
      float depth = 1.35f + 0.21f * band + 0.12f * hash01(i, band, 801);
      int first = b->nv;
      mb_box(b, cx, spring, z, r * step * 0.495f, h, depth * thickness, 0, 3.6f);
      for (int v = first; v < b->nv; v++) {
        float *p = b->p + v * 3, *n = b->n + v * 3, *col = b->c + v * 3;
        float theta = a - (p[0] - cx) / r, c = cw_cos(theta), s = cw_sin(theta);
        float rad = r + 0.45f + p[1] - spring;
        p[0] = cx + c * rad;
        p[1] = spring + s * rad;
        float nx = n[0], ny = n[1];
        n[0] = s * nx + c * ny;
        n[1] = -c * nx + s * ny;
        float shade = 0.5f + 0.48f * hash01(i, band, 802);
        col[0] = shade, col[1] = shade * 0.83f, col[2] = shade * 0.6f;
        b->uv[2 * v] += i * 0.37f;
      }
    }
  }
}

static void build_meadow(void) {
  const int R = RG_MEADOW;
  shrine(R, 160, 279, 0);
  cottage_build(R,MILL);
  house(R, 186, 246, 7, 7, 2.6f, 3, false);
  house(R, 147, 226, 6, 5, 2.2f, 0, false);
  cottage_build(R,LODGE);
  dress(R, 141.5f, 256, 1), dress(R, 190.5f, 250.5f, 2), dress(R, 150, 222, 3), dress(R, 174, 272, 4);
  lamp_post(R, 156, 270, 0.4f), lamp_post(R, 165, 246, 2.8f), lamp_post(R, 155, 222, 0.2f);
  /* Uneven groups along the verges frame the gap to the pass. */
  flora_fixed(R, SP_OAK, 153, 257, 1.58f);
  flora_fixed(R, SP_BIRCH, 152, 259, 0.78f);
  flora_fixed(R, SP_OAK, 167, 251, 1.32f);
  flora_fixed(R, SP_BIRCH, 168, 250, 0.92f);
  flora_fixed(R, SP_OAK, 152, 235, 1.48f);
  flora_fixed(R, SP_BIRCH, 167, 229, 1.24f);
  prop_solid(R, "outcrop_b", 175, 212, 2.4f, 1.95f, 8.8f, 4.2f, 5.4f, 15.8f);
  prop_solid(R, "outcrop_a", 146, 209, 0.8f, 2.15f, 7.6f, 3.1f, 5.2f, 10.5f);
  /* field walls along the path, broken in places */
  wall(R, MT_STONE, 150, 268, 150, 258, 0.9f, 0.6f);
  wall(R, MT_STONE, 170, 262, 170, 246, 0.9f, 0.6f);
  wall(R, MT_STONE, 150, 240, 150, 232, 0.8f, 0.6f);
  wall(R, MT_STONE, 196, 236, 206, 236, 1.1f, 0.6f);
  /* the old watch tower */
  box_add(R, MT_STONE, 204, ground_min(204, 262, 2, 2, 0) + 3, 262, 2, 3.6f, 2, 0, true);
  box_add(R, MT_STONE, 204, ground_min(204, 262, 2, 2, 0) + 6.8f, 262, 2.4f, 0.4f, 2.4f, 0, true);
  /* the cellar with a heart, walled up behind cracked stone */
  cottage_build(R,CROFT);
  barrier(OB_CRACKED, R, MT_STONE, 126.5f, 234, CW_PI / 2, 1.8f, 2.2f, 0.5f, 0, 1, 0);
  pickup(R, 123.5f, 234, IT_HEART, 2);
  aqueduct(160, 217, 20, 6.4f);
  /* the stairs up to the canyon, between buttresses */
  stairs(R, MT_STONE, 160, 211, 12.2f, 160, 178, 20.0f, 6.2f, true);
  /* the keep's gate: two towers and the bars (both keys) */
  for (int sd = -1; sd <= 1; sd += 2) box_add(RG_KEEP, MT_STONE_RED, 104, ground_min(104, 236 + (float)sd * 4.6f, 1.6f, 1.6f, 0) + 3.5f, 236 + (float)sd * 4.6f, 1.6f, 5.0f, 1.6f, 0, true);
  box_add(RG_KEEP, MT_STONE_RED, 104, ground_max(104, 236, 1, 3, 0) + 5.6f, 236, 1.4f, 0.6f, 6.2f, 0, true);
  barrier(OB_GATE, RG_KEEP, MT_IRON, 104, 236, CW_PI / 2, 6.2f, 4.6f, 0.3f, 3, 9, 0);
  /* trees and stones round the hollow */
  static const float TREES[][3] = { { 128, 272, 0.4f }, { 196, 280, 1.1f }, { 120, 255, 2.0f }, { 205, 248, 0.7f }, { 141, 213, 1.6f }, { 182, 216, 2.6f }, { 112, 266, 0.2f }, { 214, 268, 1.9f } };
  for (int i = 0; i < (int)(sizeof TREES / sizeof TREES[0]); i++) flora_fixed(R, i % 3 == 2 ? SP_BIRCH : SP_OAK, TREES[i][0], TREES[i][1], 1.0f + 0.15f * (float)(i % 3));
  static const float ROCKS[][3] = { { 172, 290, 0.3f }, { 145, 288, 1.2f }, { 192, 258, 2.1f }, { 130, 240, 0.8f } };
  for (int i = 0; i < (int)(sizeof ROCKS / sizeof ROCKS[0]); i++) prop_solid(R, "rock", ROCKS[i][0], ROCKS[i][1], ROCKS[i][2], 0.9f + 0.2f * (float)(i % 2), 0.9f, 0.25f, 0.8f, 1.0f);
  /* foes: raiders on the road and in the ruins */
  foe(K_RAIDER, R, 1, 156, 242, 3.0f);
  foe(K_RAIDER, R, 1, 165, 238, 3.4f);
  foe(K_RAIDER, R, 2, 188, 230, 2.4f);
  foe(K_RAIDER, R, 2, 194, 240, 2.0f);
  foe(K_LANCER, R, 2, 182, 236, 2.8f);
}
/* The Thornwarden guards the sun key. Twelve bronze thorns mark the
 * hours around a dark disc. The floor and the relief over the north
 * wall use the same drawing, turned upright and scaled for the relief. */
static void sun_dial(bool upright) {
  enum { N = 96 };
  static const float hue[][3] = {
    { .60f,.68f,.68f }, { 1.55f,.84f,.27f }, { .83f,.51f,.35f },
    { .68f,.44f,.37f }, { .43f,.49f,.45f }, { 1.06f,.81f,.51f }
  };
  static const int bands[] = { 0,1,3,1,2,1,0,4,1,3,5,3,0,1,2,0 };
  mbuf *b = &MB[RG_CANYON][MT_FLAG];
  float scale = upright ? .56f : 1;
  for (int i=0; i<N; i++) {
    for (int k=0; k<(int)CW_ARRAY_LEN(bands); k++) {
      int first=b->nv, colour=bands[k];
      if (k==10 && i%4) colour=4;
      if (k==14 && i%2) colour=3;
      if (upright) {
        if (k==6 || k==3 || k==7) colour=1;
        if (k==8 || k==0) colour=4;
      }
      float shade=.79f+.21f*hash01(i/2,k,941);
      if (upright && (k==8 || k==0)) shade*=.47f;
      mb_reserve(b,4,6);
      for (int j=0; j<4; j++) {
        int edge=i+j%2, ring=k+j/2;
        float a=CW_TAU*edge/N, u=abs(edge%8-4)*.25f;
        float tip=5.32f+4.55f*u*u, root=3.19f+1.42f*(1-u);
        float radii[]={0,1.83f,1.98f,2.51f,2.62f,root,root+.10f,tip,tip+.135f,
                       10.51f,10.68f,11.23f,11.39f,12.72f,12.89f,14.18f,14.29f};
        float r=scale*radii[ring], x=r*cw_sin(a), y=r*cw_cos(a);
        int v=b->nv++;
        float lift = ring==16 ? -.062f : .032f;
        if (upright) lift=ring==16 ? 0 : .35f+.09f*(ring==4 || ring==8);
        b->p[3*v]=160+x;
        b->p[3*v+1]=upright ? 41.6f+y : 27+lift;
        b->p[3*v+2]=upright ? 50.7f+lift : 70+y;
        b->n[3*v]=0, b->n[3*v+1]=!upright, b->n[3*v+2]=upright;
        b->uv[2*v]=x/7+.1f*k, b->uv[2*v+1]=y/7+(i/8)*.15f;
        float tint=shade;
        if (k==6) tint*=(i%8<4 ? 1.16f : .88f)*(.84f+.21f*(j/2));
        for (int m=0; m<3; m++) b->c[3*v+m]=hue[colour][m]*tint;
      }
      int skip=k ? 0 : 3;
      uint32_t ix[]={first,first+1,first+2,first+2,first+1,first+3};
      if (!upright) for (int t=0; t<6; t+=3) { uint32_t q=ix[t]; ix[t]=ix[t+1]; ix[t+1]=q; }
      memcpy(b->ix+b->ni,ix+skip,(6-skip)*sizeof(*ix)), b->ni+=6-skip;
    }
  }
}

/* Recessed panels in the cut behind the old pillars. Each bay faces
 * the centre. Positive depth comes forward from the stone towards play. */
static void sun_block(float a, float x, float y, float z, float w, float h, float d, int finish) {
  static const float colour[][3] = {
    { .84f,.72f,.59f }, { .32f,.35f,.40f }, { 1.51f,.74f,.24f }, { 1.06f,.92f,.71f }
  };
  mbuf *b=&MB[RG_CANYON][finish ? MT_FLAG : MT_STONE_RED];
  float s=cw_sin(a), c=cw_cos(a), r=20.45f-z;
  int start=b->nv;
  mb_box(b,160+s*r+c*x,y,70-c*r+s*x,w*.5f,h*.5f,d*.5f,-a,finish ? 6 : 4);
  for (int v=start; v<b->nv; v++) {
    float value=.68f+.32f*smooth01(26,34,b->p[3*v+1]);
    for (int j=0; j<3; j++) b->c[3*v+j]*=colour[finish][j]*value;
  }
}

static void thorn_court(void) {
  sun_dial(false);
  /* Leave a full opening for the stair and its two flanking slopes. */
  for (int i=-8; i<=8; i++) {
    /* The return from the high bridge approaches from the east, then
     * cuts diagonally across this quadrant to the stair. */
    if (i>=5) continue;
    float a=CW_TAU*i/20, top=34.6f+2.62f*hash01(i,5,949);
    if (abs(i)<2) top=39;
    if (abs(i)>6) top-=2;
    sun_block(a,0,(top+17)/2,0,6.61f,top-17,1.5f,0);
    /* Stop a dodge and the camera at the plinth, outside the 19 m ring. */
    col_box(RG_CANYON,160+20.45f*cw_sin(a),(top+17)/2,70-20.45f*cw_cos(a),
            3.31f,(top-17)/2,1.28f,-a);
    /* The stair passes the back of the last two bays. Return their
     * plinths into the hillside and frame the upper landing. */
    if (abs(i)>=7) {
      float e=i<0?-1:1;
      sun_block(a,0,20.6f,-.7f,6.83f,6.9f,.99f,0);
      sun_block(a,0,19.8f,-.93f,7.02f,1.26f,2.08f,1);
      sun_block(a,0,20.51f,-.94f,6.96f,.32f,2.01f,3);
      sun_block(a,0,24.1f,-.89f,6.92f,.41f,1.12f,3);
      sun_block(a,0,27.3f,-.84f,5.41f,5.83f,.38f,1);
      for(int end=-1;end<=1;end+=2) {
        sun_block(a,end*2.55f,24.8f,-.91f,.73f,14.3f,1.35f,0);
        sun_block(a,end*2.55f,30.6f,-.86f,.96f,.58f,1.61f,3);
      }
      sun_block(a,e*.1f,27.3f,-1.12f,.46f,5.35f,.32f,2);
      /* Cap the exposed end of each terrace. */
      if (abs(i)==8) {
        sun_block(a,3.14f*e,24.6f,0,1.26f,15.7f,2.7f,0);
        sun_block(a,3.15f*e,24.26f,0,1.62f,.45f,3.02f,3);
        sun_block(a,3.15f*e,30.78f,0,1.61f,.24f,2.98f,2);
        sun_block(a,3.15f*e,32.26f,0,1.79f,.56f,3.12f,3);
        sun_block(a,3.15f*e,32.76f,0,1.47f,.48f,2.92f,1);
      }
    }
    sun_block(a,0,27.34f,.57f,6.34f,1.57f,1.23f,1);
    sun_block(a,0,28.21f,.68f,6.27f,.25f,1.24f,3);
    sun_block(a,0,top-.12f,.09f,6.54f,.43f,1.94f,3);
    sun_block(a,0,top-.56f,.38f,6.43f,.22f,1.48f,1);
    sun_block(a,0,(top+27.63f)/2,.76f,4.88f,top-29.14f,.21f,1);
    for (int e=-1; e<=1; e+=2) {
      float x=2.69f*e;
      sun_block(a,x,(top+27)/2,.85f,.65f,top-26.8f,1,0);
      sun_block(a,x,top-.69f,.92f,.86f,.47f,1.1f,3);
      sun_block(a,x,28.6f,.94f,.87f,.55f,.98f,3);
      sun_block(a,x,top-.99f,1,.78f,.15f,.97f,2);
      sun_block(a,e*2.21f,(top+27.61f)/2,.9f,.083f,top-29.38f,.09f,2);
    }
    for (int k=-2; k<=2; k++) {
      float h=(top-29.72f)*(1-.21f*abs(k));
      sun_block(a,k*.71f,28.48f+h/2,.91f,k ? .21f : .42f,h,.23f,k ? 0 : 2);
    }
  }
  /* North sanctuary. Bed the dial into a stepped wall with two tall
   * tapering uprights either side, visible from the ravine below. */
  sun_block(0,0,42,0,16.63f,16,2.22f,1);
  sun_block(0,0,48.8f,-.22f,11,4.18f,2.4f,0);
  sun_block(0,0,51.12f,-.19f,11.62f,.51f,2.69f,3);
  sun_block(0,0,33.34f,.87f,17.61f,.56f,1.26f,3);
  for (int e=-1; e<=1; e+=2) {
    for (int k=0; k<3; k++) {
      float x=e*(9.14f+1.91f*k), top=53.8f-4.56f*k;
      sun_block(0,x,(top+25)/2,0,1.89f,top-25,3.2f,0);
      sun_block(0,x,(top+28)/2,1.59f,.84f,top-31,.22f,1);
      sun_block(0,x,(top+28)/2,1.76f,.17f,top-32,.18f,2);
      sun_block(0,x,top-.68f,.12f,2.04f,.34f,3.41f,2);
      sun_block(0,x,top,.06f,2.24f,.7f,3.73f,3);
    }
  }
  sun_dial(true);
}

/* Treasury above the east ramp. The fan is cut in the north face.
 * Roll the blocks in the plane of the wall, including their normals. */
static void treasury_stone(float x,float y,float z,float w,float h,float d,float angle,int finish) {
  static const float tone[][3] = {
    { .7f,.73f,.75f }, { .27f,.345f,.395f }, { 1.65f,.83f,.22f }, { .85f,.78f,.62f }
  };
  mbuf *b=&MB[RG_CANYON][finish ? MT_FLAG : MT_STONE_RED];
  int start=b->nv;
  mb_box(b,x,y,z,w/2,h/2,d/2,0,finish ? 5 : 4);
  float s=cw_sin(angle), c=cw_cos(angle);
  for (int i=start;i<b->nv;i++) {
    float *p=b->p+3*i,*n=b->n+3*i;
    float dx=p[0]-x,dy=p[1]-y,nx=n[0],ny=n[1];
    p[0]=x+c*dx-s*dy; p[1]=y+s*dx+c*dy;
    n[0]=c*nx-s*ny; n[1]=s*nx+c*ny;
    for (int k=0;k<3;k++) b->c[3*i+k]*=tone[finish][k];
  }
}
/* Broken pavement follows the heightfield. The chevrons on the
 * central runner point up the last few metres to the coffer. */
static void treasury_floor(void) {
  static const float tones[][3]={
    {.64f,.57f,.49f},{.35f,.45f,.54f},{.19f,.27f,.35f},
    {1.09f,.71f,.32f},{.52f,.25f,.18f}
  };
  mbuf *b=&MB[RG_CANYON][MT_FLAG];
  for (int i=-13;i<=7;i++) for (int j=-5;j<=10;j++) {
    float wear=hash01(i,j,1937);
    if (j>8.2f+2.3f*hash01(i,0,1940)) continue;
    if (i < -9-3.8f*hash01(0,j,1941)) continue;
    float x=210+i, z=101+j;
    /* One colour per facet, so both sides of each inlaid point
     * share an edge without an extra surface on top of the floor. */
    for (int k=0;k<4;k++) {
      static const int corner[][2]={{-1,-1},{-1,1},{1,1},{1,-1}};
      int a=abs(i);
      int tone=wear<.29f ? 1 : 0;
      if (a==3 || j== -4) tone=2;
      if (a<=2 && j>=-3) {
        tone=1;
        if (a==2) tone=(k==(i>0 ? 2 : 0)) ? 3 : 2;
        if (a<2) {
          int band=(j+8-a)%3;
          bool upper=k==3 || (a && k==(i<0 ? 0 : 2));
          tone=band==0 ? (upper ? 2 : 3) : band==1 ? (upper ? 3 : 4) : 2;
        }
      }
      if (wear<.09f && j>=6) tone=0;
      mb_reserve(b,3,3);
      for (int v=0;v<3;v++) {
        int n=b->nv++, idx=(k+v)%4;
        float px=x+(v==2 ? 0 : .5f*corner[idx][0]);
        float pz=z+(v==2 ? 0 : .5f*corner[idx][1]);
        b->p[3*n]=px; b->p[3*n+1]=world_height(px,pz)+.03f; b->p[3*n+2]=pz;
        b->n[3*n]=0; b->n[3*n+1]=1; b->n[3*n+2]=0;
        b->uv[2*n]=(px-210)/5+wear; b->uv[2*n+1]=(pz-101)/5;
        for (int t=0;t<3;t++) b->c[3*n+t]=tones[tone][t]*(.68f+.31f*wear);
        b->ix[b->ni++]=n;
      }
    }
  }
}
static void treasury(void) {
  treasury_floor();
  /* A terminal pier stands above the low end of the east wall. */
  treasury_stone(218,29.2f,112.1f,1.95f,10.4f,2.08f,0,0);
  col_box(RG_CANYON,218,29.2f,112.1f,.975f,5.2f,1.04f,0);
  for (int i=0;i<3;i++) {
    float y=i==0 ? 27.48f : i==1 ? 33.52f : 34.42f;
    treasury_stone(218,y,112.1f,2.22f,.39f,2.31f,0,3);
    treasury_stone(218,y+.23f,112.1f,2.09f,.1f,2.21f,0,2);
  }
  treasury_stone(216.97f,30.57f,112.1f,.2f,5.67f,.97f,0,1);
  treasury_stone(216.82f,30.59f,112.1f,.14f,5.69f,.19f,0,2);
  /* The existing parapets carry the returns. Leave the entire floor
   * open for the skirmish, the chest approach and the moving camera. */
  const int R=RG_CANYON;
  wall(R,MT_STONE_RED,196,96,218,96,1.15f,.68f);
  wall(R,MT_STONE_RED,218,96,218,112,1.15f,.68f);
  treasury_stone(210,30,95.62f,10,11,1.06f,0,1);
  col_box(R,210,30,95.88f,5,5.5f,.89f,0);
  for (int i=-2;i<=2;i++) {
    float top=38.5f-.7f*abs(i);
    treasury_stone(210+i*1.93f,(top+34)/2,95.56f,1.96f,top-34,1.02f,0,0);
    treasury_stone(210+i*1.93f,top,95.56f,2,.28f,1.39f,0,3);
  }
  for (int side=-1;side<=1;side+=2) {
    float x=210+4.6f*side;
    treasury_stone(x,31.7f,95.87f,1.26f,13.8f,1.75f,0,0);
    treasury_stone(x,32.1f,96.76f,.63f,10.7f,.29f,0,1);
    treasury_stone(x,32.6f,96.92f,.104f,9.7f,.09f,0,2);
    for (int k=0;k<3;k++) {
      float y=k==0 ? 27.5f : k==1 ? 37.6f : 38.47f;
      treasury_stone(x,y,95.87f,1.57f,.31f,2.03f,0,3);
      treasury_stone(x,y+.18f,95.87f,1.45f,.085f,1.88f,0,2);
    }
    treasury_stone(x,39.33f,95.87f,.65f,1.38f,.75f,0,1);
    treasury_stone(x,40.06f,95.87f,.77f,.19f,.87f,0,2);
  }
  /* Gilded rays spread up from the sill behind the reward. */
  for (int i=-12;i<=12;i++) {
    float a=i*CW_PI/24, s=cw_sin(a), c=cw_cos(a);
    float len=i%2 ? 1.74f : 2.65f;
    treasury_stone(210+s*(1+len/2),30.4f+c*(1+len/2),96.28f,
                   i%2 ? .073f : .157f,len,.26f,-a,2);
    treasury_stone(210+s*4.02f,30.4f+c*4.02f,96.35f,.555f,.65f,.53f,-a,i%3 ? 3 : 2);
    treasury_stone(210+s*4.48f,30.4f+c*4.48f,96.22f,.608f,.19f,.41f,-a,0);
  }
  for (int j=0;j<3;j++)
    treasury_stone(210,30.4f,96.38f+j*.12f,1.86f-j*.5f,1.86f-j*.5f,.24f,CW_PI/4,j==1 ? 1 : 2);
  for (int i=-3;i<=3;i++)
    treasury_stone(210+i,28.26f,96.21f,.86f,2.59f,.26f,0,0);
  treasury_stone(210,29.48f,96.35f,7.97f,.17f,.39f,0,2);
  treasury_stone(216.34f,29.8f,95.96f,2.36f,11.5f,1.08f,0,0);
  treasury_stone(216.34f,35.57f,95.96f,2.56f,.39f,1.46f,0,3);
  col_box(R,216.34f,29.8f,95.96f,1.18f,5.75f,.54f,0);
  /* Step the side walls down to the ends of the old stonework. */
  for (int i=0;i<7;i++) {
    bool east=i>=3;
    int k=east ? i-3 : i;
    float x=east ? 218 : 203-2.76f*k, z=east ? 97.8f+3.45f*k : 96;
    float top=(east ? 36.4f : 33.7f)-k*2.13f;
    float w=east ? 1.26f : 2.79f, d=east ? 3.48f : 1.26f;
    treasury_stone(x,(top+24)/2,z,w,top-24,d,0,0);
    col_box(R,x,(top+24)/2,z,w/2,(top-24)/2,d/2,0);
    treasury_stone(x,top,z,w+.21f,.36f,d+.23f,0,3);
    treasury_stone(x,top-.39f,z,w+.09f,.08f,d+.1f,0,2);
    if (east) {
      treasury_stone(x-.66f,(top+27)/2,z,.24f,top-27,2.37f,0,1);
      treasury_stone(x-.81f,(top+27)/2,z,.19f,top-27,.26f,0,2);
    }
  }
}

static void build_canyon(void) {
  thorn_court();
  const int R = RG_CANYON;
  shrine(R, 150, 168, 0.3f);
  /* sandstone outcrops and columns of rock */
  static const float SPIRES[][4] = { { 132, 160, 0.3f, 1.3f }, { 188, 160, 1.1f, 1.5f }, { 140, 104, 2.2f, 1.2f }, { 184, 98, 0.8f, 1.4f }, { 125, 128, 1.7f, 1.1f }, { 196, 150, 2.9f, 1.2f } };
  for (int i = 0; i < 6; i++) prop_solid(R, "rock_tall", SPIRES[i][0], SPIRES[i][1], SPIRES[i][2], SPIRES[i][3], 0.8f, 0.4f, 0.9f * SPIRES[i][3], 3.4f * SPIRES[i][3]);
  /* Low spreading crowns break the straight line where the rock meets
   * the grass. Keep the stair clear between the two largest trees. */
  static const float GOLD[][3] = {
    {143,144,1.19f}, {176,168,1.04f}, {182,113,.93f}, {149,115,1.19f}, {200,98,.94f}
  };
  for (int i = 0; i < (int)CW_ARRAY_LEN(GOLD); i++)
    flora_fixed(R, SP_OAK, GOLD[i][0], GOLD[i][1], GOLD[i][2]);
  /* stairs: up to the ring (with buttresses), up to the west ledge */
  stairs(R, MT_FLAG, 160, 103, 19.65f, 160, 86, 27.0f, 6.0f, true);
  stairs(R, MT_STONE, 133, 142, 19.8f, 124, 121, 25.0f, 3.6f, false);
  /* Pair of fire bowls at the foot of the ascent, flanking the first step. */
  for (int side=-1; side<=1; side+=2) {
    float x=160+side*3.37f;
    cw_node bowl=prop_solid(R,"brazier",x,103.83f,0,1.26f,.49f,.04f,.46f,1.15f);
    if (bowl.id) brazier_flame(R,x,cw_node3d_position(bowl).y+1.18f,103.83f);
  }
  /* the ring: six pillars round the Thornwarden's floor */
  for (int k = 0; k < 6; k++) {
    float a = (float)k / 6 * CW_TAU + 0.26f, x = 160 + cw_cos(a) * 15, z = 70 + cw_sin(a) * 15;
    if (z > 80 && fabsf(x - 160) < 6) continue; /* the way in */
    prop_solid(R, "pillar", x, z, a, 1.0f, 0.55f, 0.05f, 0.45f, 4.6f);
  }
  /* the terrace: low walls and the maul's chest */
  treasury();
  chest(R, 210, 101, 0, IT_MAUL, 3);
  pickup(R, 121, 108, IT_HEART, 4);
  /* the passage east, and the cracked wall across it */
  barrier(OB_CRACKED, R, MT_STONE, 214, 137.4f, CW_PI / 2 + 0.11f, 7.0f, 4.2f, 0.9f, 0, 5, 0);
  for (int sd = -1; sd <= 1; sd += 2) box_add(R, MT_STONE, 214, ground_min(214, 137.4f + (float)sd * 4.3f, 0.8f, 0.8f, 0) + 2.6f, 137.4f + (float)sd * 4.3f, 0.8f, 3.4f, 0.8f, 0.11f, true);
  /* foes */
  foe(K_RAIDER, R, 3, 152, 150, 3.1f);
  foe_r(K_RAIDER, R, 3, 160, 146, 3.3f, R_SHIELD); /* the first shield: go round it, or break it with a heavy */
  foe(K_BRUTE, R, 4, 172, 126, 3.0f);
  foe(K_RAIDER, R, 4, 178, 132, 2.6f);
  foe(K_BRUTE, R, 5, 206, 106, 3.3f);
  foe_r(K_RAIDER, R, 5, 200, 110, 3.6f, R_SLINGER); /* stones from behind the brute */
  foe(K_LANCER, R, 6, 154, 108, 3.1f);
  foe_r(K_LANCER, R, 6, 166, 108, 3.2f, R_SHIELD);
  foe_r(K_RAIDER, R, 7, 124, 114, 0.4f, R_SLINGER);
  foe(K_THORN, R, 8, 160, 68, 0);
}
/* Water lilies. The pads ride just above mean water, so the little
 * waves wash over their edges. Cluster them along the reed beds, with
 * folded flowers growing out of the centre of the larger rosettes. */
static void lily_vertex(mbuf *b, float x, float y, float z, float nx, float ny, float nz, float r, float g, float blue) {
  int v = b->nv++;
  float *p = b->p+3*v, *n = b->n+3*v, *c = b->c+3*v;
  float scale = 1/sqrtf(nx*nx + ny*ny + nz*nz);
  p[0] = x, p[1] = y, p[2] = z;
  n[0] = nx*scale, n[1] = ny*scale, n[2] = nz*scale;
  c[0] = r, c[1] = g, c[2] = blue;
  b->uv[2*v] = x*.051f, b->uv[2*v+1] = z*.049f+y*.034f;
}

static void water_lilies(void) {
  mbuf *b = &MB[RG_MARSH][MT_MARBLE];
  for (int i = 0; i < 126; i++) {
    float z = 152 + 100*hash01(i,1,426);
    float x = 250 + .24f*(z-150) + (i%2 ? 1 : -1)*(2.6f + 18*hash01(i,2,426));
    float y = MARSH_WATER+.026f + .022f*hash01(i,3,426);
    float scale = .18f+.19f*hash01(i,4,426);
    float phase = CW_TAU*hash01(i,5,426);
    for (int k = 0; k < 7; k++) {
      float angle = phase+k*2.4f, d = scale*sqrtf(k)*1.58f;
      float px = x + d*cw_cos(angle), pz = z + d*cw_sin(angle);
      float floor = world_height(px,pz);
      if (floor > MARSH_WATER-.14f || floor < MARSH_WATER-1.7f) continue;
      float r = scale*(1-.062f*k), v = .34f+.39f*hash01(i,k,427);
      int first = b->nv;
      mb_reserve(b, 14, 36);
      lily_vertex(b,px,y-.036f,pz,0,1,0,.047f,.13f,.081f);
      for (int j = 0; j <= 12; j++) {
        float a = angle+j*.487f, c = cw_cos(a), s = cw_sin(a);
        float h = .025f*cw_sin(3*a+phase), rim = v*(j%2 ? .84f : 1);
        lily_vertex(b,px+r*c,y+h,pz+r*s,-.23f*c,1,-.23f*s,.43f*rim,.84f*rim,.35f*rim);
        if (j) {
          b->ix[b->ni++] = first;
          b->ix[b->ni++] = b->nv-1;
          b->ix[b->ni++] = b->nv-2;
        }
      }
      if (k || i%3 == 0) continue;
      mb_reserve(b, 15*8, 15*18);
      for (int j = 0; j < 15; j++) {
        float a = angle + j*2.39996f, c = cw_cos(a), s = cw_sin(a);
        float open = j/14.f;
        float len = r*(.16f+.54f*open), rise = r*(.68f-.39f*open);
        float pink = .21f+.32f*hash01(j,i,429);
        for (int row = 0; row < 4; row++) {
          float t = row/3.f, u = r*(row==0 ? .024f : row==3 ? .012f : .126f);
          float h = y-.022f + rise*t*t + r*.09f*t;
          for (int sd = -1; sd <= 1; sd += 2)
            lily_vertex(b,x+len*t*c-u*sd*s,h,z+len*t*s+u*sd*c,
                        -c*t-sd*s*.37f,.88f,-s*t+sd*c*.37f,
                        1.15f+t, .12f+pink*t*t*2, .26f+t*(1.13f-.29f*open));
          if (row) {
            int v = b->nv-4;
            uint32_t ix[] = {v,v+1,v+2, v+2,v+1,v+3};
            memcpy(b->ix+b->ni,ix,sizeof ix), b->ni+=6;
          }
        }
      }
    }
  }
}

/* The Tidecaller's crescent rests on the rear parapet. The pale inner
 * rim, darker outer ring and their bronze ribs are cut from the same
 * arc, narrowing towards both horns. Angles run from the nadir. */
static void moon_arc(float x, float y, float z, float radius, float half_arc, int count, bool outer) {
  mbuf *b = &MB[RG_MARSH][MT_MARBLE];
  for (int i = 0; i < count; i++) {
    float a = ((2*i+1.f)/count-1)*half_arc;
    if (outer && i > count-8) continue;
    bool rib = i%5 == 2;
    float depth = outer ? .45f : .86f;
    int first = b->nv;
    mb_box(b, 0, 0, 0, 1, 1, 1, 0, 1);
    for (int j = first; j < b->nv; j++) {
      float *p = b->p+3*j, *n = b->n+3*j, *col = b->c+3*j;
      float t = a + p[0]*.994f*half_arc/count;
      float c = cw_cos(t), s = cw_sin(t);
      float width = outer ? .44f : .08f + 1.58f*cw_cos(t*CW_PI/(2*half_arc));
      float dr = p[1]*(width+(rib ? .11f : 0));
      float r = radius-dr, nx = n[0], ny = n[1];
      float dz = p[2]*(depth+(rib ? .17f : 0))*(outer ? 1 : .44f+.34f*width);
      p[0] = x+s*r, p[1] = y-c*r, p[2] = z+dz;
      n[0] = c*nx-s*ny, n[1] = s*nx+c*ny;
      b->uv[2*j] = (fabsf(nx) > .5f ? dz : t*radius)/5;
      b->uv[2*j+1] = (fabsf(ny) > .5f ? dz : dr)/5 + i*.13f;
      float v = (.66f+.31f*hash01(i,count,746))*(dr>0 ? 1 : .61f);
      col[0] = v*(rib ? 1.55f : outer ? .18f : .88f);
      col[1] = v*(rib ? .71f : outer ? .31f : 1);
      col[2] = v*(rib ? .24f : outer ? .36f : 1.07f);
    }
  }
}

/* Cut the court into concentric courses. Two staggered rows of petals
 * open toward the arcade. The bronze seams follow the petal outlines. */
static void lotus_court(void) {
  mbuf *b = &MB[RG_MARSH][MT_FLAG];
  enum { SECTORS = 96 };
  static const float palette[][3] = {
    { .10f,.21f,.24f }, { 1.23f,.64f,.22f }, { .22f,.59f,.54f },
    { .57f,.86f,.76f }, { .14f,.19f,.24f }, { .28f,.44f,.44f }
  };
  static const int stone[] = { 1,0,1,2,1,3,1,4,1,0,1,5,0,1,4 };
  /* Top faces share their positions at every course. The outer lip
   * returns into the cobbles, well clear of the pillars' bases. */
  for (int i = 0; i < SECTORS; i++) {
    float phase = CW_TAU*i/SECTORS;
    for (int k = 0; k < (int)CW_ARRAY_LEN(stone); k++) {
      int colour = stone[k];
      if (k == 11 && i%4 == 0) colour = 1;
      float value = .8f+.2f*hash01(i/3,k,398);
      int first = b->nv;
      mb_reserve(b,4,6);
      for (int j = 0; j < 4; j++) {
        int side = j%2, radial = k+j/2;
        float a = phase+side*CW_TAU/SECTORS, c = cw_cos(a), s = cw_sin(a);
        float u = (float)((i+side)%12)/6-1, v = 1-fabsf(u);
        float inner = 3.15f+2.65f*(1-u*u);
        float outer = 6.1f+3.12f*(1-v*v);
        float r[] = { 0,.69f,1.22f,1.42f,inner,inner+.115f,outer,outer+.13f,
                      9.6f,9.79f,10.16f,10.24f,11.12f,11.46f,11.62f,11.69f };
        float dx = r[radial]*c, dz = r[radial]*s;
        int p = b->nv++;
        b->p[p*3] = 276+dx, b->p[p*3+1] = radial == (int)CW_ARRAY_LEN(stone) ? 10.95f : 11.027f, b->p[p*3+2] = 276+dz;
        b->n[p*3] = 0, b->n[p*3+1] = 1, b->n[p*3+2] = 0;
        /* Cut each inlay from the face of a single flag. Leave
         * the rough joints in the dark bed between the petals. */
        float tint = value;
        if (colour == 4) {
          b->uv[2*p] = dx/3.8f;
          b->uv[2*p+1] = dz/3.8f;
        } else {
          float offset = .019f*(hash01(i,k,941)-.5f);
          /* Preserve texel scale through the narrow end of a petal.
           * Project the centre disk in one piece to avoid a pinwheel. */
          if (k < 3) {
            b->uv[2*p] = .45f+.027f*dx;
            b->uv[2*p+1] = .29f+.027f*dz;
          } else {
            float size = .031f / fmaxf(1, (r[k+1]-r[k])*.31f);
            b->uv[2*p] = .45f+offset+(side-.5f)*size*r[radial]*CW_TAU/SECTORS;
            b->uv[2*p+1] = .29f+offset+size*(r[radial]-.5f*(r[k]+r[k+1]));
          }
          tint *= .84f+.18f*hash01(i,k,942);
          if (colour == 1) tint *= j/2 ? 1.3f : .61f;
          if (k == 3 || k == 5) {
            float fold = k == 3 ? v : 1-v;
            tint *= (.55f+.45f*(j/2))*(.72f+.48f*fold)*(i%12 < 6 ? 1 : .73f);
          }
        }
        for (int n = 0; n < 3; n++) b->c[3*p+n] = palette[colour][n]*tint;
      }
      uint32_t ix[] = {first,first+1,first+2,first+2,first+1,first+3};
      int begin = k ? 0 : 3; /* a fan at the centre */
      memcpy(b->ix+b->ni,ix+begin,(6-begin)*sizeof(*ix)), b->ni+=6-begin;
    }
  }
}

static void tide_temple(void) {
  const int R = RG_MARSH;
  mbuf *b = &MB[R][MT_MARBLE], *base = &MB[R][MT_FLAG];
  moon_arc(276, 23.4f, 291.1f, 10.3f, 2.53f, 55, false);
  moon_arc(276, 23.4f, 292.6f, 12.65f, 2.97f, 67, true);
  int piers = base->nv, trim = b->nv;
  /* Fan the plinth out below the arc. Its end piers rise against
   * the shoulders of the outer ring. */
  for (int i = -6; i <= 6; i++) {
    float x = 276 + i*2.1f;
    float h = 2.2f + .24f*i*i;
    mb_box(base, x, 10+h/2, 291.6f, 1.04f, h/2, 1.22f, 0, 6);
    mb_box(b, x, 10+h, 291.6f, 1.08f, .21f, 1.34f, 0, 4);
    mb_box(b, x, 10+h/2, 290.5f, .24f, h/2, .4f, 0, 3);
  }
  /* Flooded quay. Stop short of the sloping entrance and leave
   * the central view of the crescent open between the two arcades. */
  for (int side = -1; side <= 1; side += 2) {
    float x = side < 0 ? 263 : 287.5f, width = side < 0 ? 6 : 7.5f;
    mb_box(base, x, 7.5f, 258.3f, width, 3.46f, 1.14f, 0, 5.4f);
    mb_box(b, x, 10.74f, 258.2f, width+.12f, .24f, 1.3f, 0, 5);
    for (int i = 0; i < 4; i++) {
      float px = x-width+.55f + (2*width-1.1f)*i/3;
      mb_box(b, px, 7.36f, 257.2f, .36f, 3.6f, .56f, 0, 4);
      mb_box(base, px, 10.51f, 257.2f, .57f, .23f, .72f, 0, 4);
    }
    for (int row = 0; row < 2; row++) {
      float z = row ? 289 : 263;
      arch_rings(b, 276 + side*10.5f, z, 16.18f, 3.04f, 1, .42f);
      for (int k = 1; k <= 2; k++) {
        float px = 276 + side*k*7;
        mb_box(base, px, 16.12f, z, .88f, .16f, .88f, 0, 3.8f);
        mb_box(b, px, 16.36f, z, .78f, .11f, .78f, 0, 3);
      }
    }
  }
  /* The flooded foundations stay dark below the pale architrave.
   * Keep the moon, mosaic and stair treads out of this stain. */
  for (int j = piers; j < base->nv; j++) {
    float dry = smooth01(8, 15, base->p[3*j+1]);
    float stone = .24f + .39f*dry;
    base->c[3*j] *= .58f*stone;
    base->c[3*j+1] *= .84f*stone;
    base->c[3*j+2] *= stone;
  }
  for (int j = trim; j < b->nv; j++) {
    float stone = .68f + .21f*smooth01(9, 19, b->p[3*j+1]);
    b->c[3*j] *= stone;
    b->c[3*j+1] *= stone;
    b->c[3*j+2] *= stone;
  }
  /* Broad slabs follow the road grade up from the pool. */
  for (int step = 0; step < 14; step++) {
    float z = 248.5f+step, x = 272+fminf(z-246,13)*2/13;
    for (int k = -2; k <= 2; k++) {
      int first = b->nv;
      mb_box(b, x+1.21f*k, 0, z, .597f, .22f, .494f, .15265f, 3);
      for (int j = first; j < b->nv; j++) {
        float *p = b->p+3*j;
        p[1] += world_height(p[0],p[2])-(step==10 || step==11 ? .136f : .178f);
        float shade = (abs(k)==2 ? .65f : .36f)+.14f*hash01(k,step,753);
        b->c[3*j] = shade*.78f, b->c[3*j+1] = shade, b->c[3*j+2] = shade;
      }
    }
  }
}

/* The way shrine faces west. A small version of the moon above
 * its lintel points travellers to the temple on the far shore. */
static void tide_shrine(void) {
  const float x = 249, z = 143;
  shrine(RG_MARSH, x, z, -CW_PI/2);
  float y = ground_min(x,z,1.6f,1.6f,0)-.05f;
  mbuf *b = &MB[RG_MARSH][MT_MARBLE];
  int first = b->nv;
  moon_arc(0, 0, 0, 10.3f, 2.53f, 25, false);
  for (int i = first; i < b->nv; i++) {
    float *p = b->p+i*3, *n = b->n+i*3, u = p[0], nx = n[0];
    p[0] = x-.119f*p[2], p[1] = y+4.49f+.119f*p[1], p[2] = z+.119f*u;
    n[0] = -n[2], n[2] = nx;
    for (int k=0; k<3; k++) b->c[i*3+k] *= .22f;
  }
  /* The moon rests on the crest of the vaulted shrine. */
  mb_box(b,x,y+3.045f,z,.13f,.105f,.15f,0,2);
}
static void build_marsh(void) {
  const int R = RG_MARSH;
  tide_shrine();
  /* stilt trees and reeds */
  static const float MANG[][2] = { { 262, 165 }, { 290, 172 }, { 252, 196 }, { 296, 214 }, { 258, 228 }, { 288, 240 }, { 246, 262 }, { 300, 258 } };
  for (int i = 0; i < 8; i++) flora_fixed(R, SP_WILLOW, MANG[i][0], MANG[i][1], 1.0f + 0.1f * (float)(i % 3));
  flora_fixed(R, SP_WILLOW, 260, 215, 1.62f);
  flora_fixed(R, SP_WILLOW, 279, 223, 1.38f);
  flora_fixed(R, SP_WILLOW, 281, 226, 0.85f);
  for (int i = 0; i < 18; i++) {
    float x = 240 + hash01(i, 1, 33) * 60, z = 150 + hash01(i, 2, 33) * 110;
    prop(R, "reeds", x, z, (float)i, 1.0f, 0, 0.05f, false);
  }
  water_lilies();
  mbuf *quay = &MB[R][MT_MARBLE];
  int masonry = quay->nv;
  tide_temple();
  lotus_court();
  for (int k = 0; k < 10; k++) {
    float x = 262 + (float)(k % 5) * 7, z = k < 5 ? 263 : 289;
    prop_solid(R, "pillar", x, z, 0, 1.15f, 0.6f, 0.05f, 0.5f, 5.2f);
  }
  wall(R, MT_MARBLE, 257, 262, 257, 290, 1.2f, 0.8f);
  wall(R, MT_MARBLE, 295, 262, 295, 290, 1.2f, 0.8f);
  wall(R, MT_MARBLE, 257, 292, 295, 292, 2.4f, 0.8f);
  /* Water-darkened stone along the quay. Keep the upper moon
   * pale against the bronze ribs and leave the lilies untouched. */
  for (int j = masonry; j < quay->nv; j++) {
    float patina = .105f + .48f*smooth01(10, 22, quay->p[3*j+1]);
    quay->c[3*j] *= .66f*patina;
    quay->c[3*j+1] *= .91f*patina;
    quay->c[3*j+2] *= patina;
  }
  pickup(R, 300, 188, IT_CHARM, 6);
  /* the shortcut: a door in a wall across the passage west, its lever on the marsh side */
  for (int sd = -1; sd <= 1; sd += 2) box_add(R, MT_STONE, 224, ground_min(224, 219 + (float)sd * 3.0f, 0.7f, 0.7f, 0) + 2.5f, 219 + (float)sd * 3.0f, 0.7f, 3.2f, 0.7f, 0.19f, true);
  int door = barrier(OB_DOOR, R, MT_WOOD, 224, 219, CW_PI / 2 + 0.19f, 4.2f, 3.4f, 0.35f, 0, 7, 1);
  int lv = lever(R, 229, 214, -CW_PI / 2, door, 7);
  (void)lv;
  /* foes */
  foe_r(K_LANCER, R, 9, 256, 176, 3.0f, R_LURKER); /* lurkers: under the pools until you wade close */
  foe_r(K_LANCER, R, 9, 266, 182, 3.2f, R_LURKER);
  foe_r(K_LANCER, R, 10, 272, 196, 2.8f, R_LURKER);
  foe(K_RAIDER, R, 10, 284, 204, 2.6f);
  foe_r(K_RAIDER, R, 10, 278, 212, 2.9f, R_SLINGER);
  foe(K_BRUTE, R, 11, 270, 238, 3.1f);
  foe(K_LANCER, R, 11, 278, 236, 3.4f);
  foe(K_TIDE, R, 12, 276, 278, 3.14f);
}
/* Octagonal curtain towers beyond the walkable parapets. Sweep the section
 * directly into the two static building batches, including the flared eaves. */
static void keep_tower(float x, float z, float r, float eave, float peak) {
  float base = ground_min(x, z, r * 1.2f, r * 1.2f, 0) - 2;
  float y[] = { base, eave - r, eave - 0.74f*r, eave - 0.68f*r, eave - 0.57f*r,
                eave, eave + 0.08f*r, eave + 0.31f*r, eave + 0.75f*r, peak - 0.35f, peak };
  const float width[] = {1.1f, 1, 1.15f, 1.15f, 1.04f, 1.04f, 1.32f, 1.05f, 0.82f, 0.04f, 0};
  for (int i = 0; i < 8; i++) {
    float a = i * CW_PI / 4, s = cw_sin(a), c = cw_cos(a);
    for (int j = 0; j < 10; j++) {
      mbuf *b = &MB[RG_KEEP][j < 5 ? MT_STONE_RED : MT_SLATE];
      float slope = (width[j] - width[j+1]) * r * 0.92388f / (y[j+1] - y[j]);
      float norm = 1 / sqrtf(1 + slope * slope);
      mb_reserve(b, 4, 6);
      uint32_t v = (uint32_t)b->nv;
      for (int k = 0; k < 4; k++) {
        int l = j + (k >= 2);
        float rad = r * width[l], side = (k == 1 || k == 2 ? 1 : -1) * rad * 0.3826834f;
        int u = b->nv++;
        float *p = b->p + u*3, *n = b->n + u*3, *col = b->c + u*3;
        p[0] = x + side*c + rad*0.9238795f*s, p[1] = y[l], p[2] = z - side*s + rad*0.9238795f*c;
        n[0] = norm*s, n[1] = norm*slope, n[2] = norm*c;
        b->uv[2*u] = side / 5, b->uv[2*u+1] = -p[1] / 5;
        float light = j >= 5 ? 0.32f : l == 1 || l == 5 ? 0.19f : 0.46f;
        col[0] = light, col[1] = light, col[2] = light * 1.16f;
      }
      uint32_t q[] = {v,v+1,v+2,v,v+2,v+3};
      memcpy(b->ix + b->ni, q, sizeof q), b->ni += 6;
    }
    float h = eave - r - base;
    mb_box(&MB[RG_KEEP][MT_STONE_RED], x+s*r, base+h*0.5f, z+c*r, r*0.094f, h*0.5f, r*0.14f, a, 3);
    for (int k = 0; k < 2; k++) {
      float d = (k ? 0.975f : 0.965f)*r;
      mb_box(&MB[RG_KEEP][MT_IRON], x+s*d+c*r*0.21f, eave-r*(0.32f+k*1.23f), z+c*d-s*r*0.21f,
             r*0.05f, r*0.215f, r*0.042f, a, 2);
    }
  }
}

/* The two courts share a stonecutting pattern. Each block sits on a
 * level terrace, proud of the old paving by a finger's width. The band
 * boundaries share their angles so adjacent rays meet at their tips. */
static void court_dial(int rg, float x, float z, float y, float scale, int rays) {
  mbuf *b = &MB[rg][MT_FLAG];
  const float radius[] = { .06f, 1.4f, 1.62f, 2, 3.2f, 7.9f, 8.15f, 8.54f, 9.45f, 9.67f };
  const float stone[][3] = {
    { .23f, .27f, .31f }, { 1.58f, .87f, .32f }, { .56f, .56f, .53f },
    { 1.24f, 1.17f, .96f }, { .46f, .19f, .14f }
  };
  const float slate[][3] = {
    { .47f,.51f,.58f }, { 1.32f,.86f,.43f }, { .81f,.75f,.69f },
    { 1.04f,1.01f,.92f }, { .46f,.51f,.62f }
  };
  const float (*palette)[3] = rg == RG_KEEP && z > 190 ? slate : stone;
  for (int band = 0; band < 9; band++) {
    for (int i = 0; i < rays*4; i++) {
      int col = band == 1 || band == 5 || band == 8 ? 1 : band == 3 ? (i%4 < 2 ? 1 : 3) :
                band == 7 ? (i%4 == 0 ? 1 : 2) : band == 4 && rg == RG_KEEP ? 4 : 0;
      float a = CW_TAU*i/(rays*4), step = CW_TAU/(rays*4);
      float light = .68f + .32f*hash01(i, band, 3804);
      float h = .018f + .006f*hash01(i, band, 3805);
      /* A blank in the outer band leaves the old cobbles exposed. */
      if (band == 7 && hash01(i, rg, 3806) < .12f) continue;
      int first = b->nv;
      mb_box(b, 0, 0, 0, 1, 1, 1, 0, 1);
      for (int j = first; j < b->nv; j++) {
        float *p = b->p + j*3, *n = b->n + j*3;
        int edge = i + (p[2] > 0), k = band + (p[0] > 0);
        float r = radius[k];
        if (k == 4) r = edge%2 ? 3.1f : edge%4 ? 5.8f : 7.65f;
        float theta = a + step * (p[2] > 0 ? .997f : .003f);
        float c = cw_cos(theta), s = cw_sin(theta);
        r = r*scale - p[0]*.008f;
        float dx = r*c, dz = r*s, nx = n[0], nz = n[2];
        p[0] = x + dx, p[1] = y + (p[1] > 0 ? h : -.045f), p[2] = z + dz;
        n[0] = nx*c - nz*s, n[2] = nx*s + nz*c;
        b->uv[2*j] = dx/5 + i*.37f;
        b->uv[2*j+1] = dz/5 + band*.21f;
        for (int t = 0; t < 3; t++) b->c[3*j+t] = palette[col][t]*light;
      }
    }
  }
}

/* The carved screen rises behind the north parapet, outside the arena.
 * Its central rose repeats the floor mosaic as a relief facing south. */
static void keep_screen(void) {
  mbuf *b = &MB[RG_KEEP][MT_FLAG];
  int first = b->nv;
  for (int bay = -1; bay <= 1; bay++) {
    float x = 55 + 10*bay, y = bay ? 35.5f : 38, w = bay ? 3.6f : 5.9f;
    float rise = w*1.5f;
    int start = b->nv;
    mb_box(b, x, (y+24)/2, 89, w, (y-24)/2, 1, 0, 8);
    /* Two offset circles meet at the point of the arch. */
    for (int side = -1; side <= 1; side += 2) {
      for (int k = 0; k < 16; k++) {
        int prev = b->nv;
        mb_box(b, 0, 0, 0, 1, 1, 1, 0, 1);
        for (int j = prev; j < b->nv; j++) {
          float *p = b->p+3*j, *n = b->n+3*j;
          float t = (k + (p[1]>0))/16.f;
          float dx = w*(1.5f*cw_cos(t*1.2309594f) - .5f);
          float dy = rise*cw_sin(t*1.2309594f);
          p[0] = x + side*(p[0]*side > 0 ? dx : 0);
          p[1] = y + dy;
          p[2] += 89;
          if (n[0]*side > 0) n[0] = side*cw_cos(t*1.2309594f), n[1] = cw_sin(t*1.2309594f);
          b->uv[2*j] = p[0]/8, b->uv[2*j+1] = -p[1]/8;
        }
      }
    }
    for (int j = start; j < b->nv; j++) {
      float v = .14f + .13f*(b->p[3*j+1]-24)/20;
      b->c[3*j] = v*.7f, b->c[3*j+1] = v, b->c[3*j+2] = v*1.4f;
    }
    for (int side = -1; side <= 1; side += 2) {
      float px = x + side*w;
      mb_box(b, px, (y+23)/2, 90, .45f, (y-23)/2, .74f, 0, 5);
      mb_box(b, px, y, 90, .62f, .24f, .94f, 0, 4);
      mb_box(b, px, y-.47f, 90, .54f, .1f, .82f, 0, 4);
      for (int k = 0; k < 16; k++) {
        int prev = b->nv;
        mb_box(b, 0, 0, 0, .42f, 1, .61f, 0, 4);
        for (int j = prev; j < b->nv; j++) {
          float *p = b->p+3*j, *n = b->n+3*j;
          float a = (k+.5f+p[1]*.49f)*1.2309594f/16;
          float c = cw_cos(a), s = cw_sin(a), nx = n[0], r = rise+side*p[0];
          p[0] = x + (side*w*1.5f+p[0])*c - side*w*.5f;
          p[1] = y + r*s;
          p[2] += 90;
          n[0] = nx*c-side*n[1]*s, n[1] = side*nx*s+n[1]*c;
          b->uv[2*j] = (p[0]+k)/5, b->uv[2*j+1] = -p[1]/5;
        }
      }
    }
  }
  for (int j = first; j < b->nv; j++) {
    b->c[3*j] *= .64f, b->c[3*j+1] *= .76f, b->c[3*j+2] *= .91f;
  }
  first = b->nv;
  court_dial(RG_KEEP, 0, 0, 0, .46f, 12);
  for (int j = first; j < b->nv; j++) {
    float *p = b->p+3*j, *n = b->n+3*j, h = p[1], ny = n[1];
    p[0] += 55, p[1] = 38-p[2], p[2] = 90+h*6;
    n[1] = -n[2], n[2] = ny;
  }
}

/* The last gate above the side door. Its sunburst frames the rose on
 * the far wall, with daylight between the individual stone rays. */
static void crown_gate(float x, float z, float spring) {
  mbuf *b = &MB[RG_KEEP][MT_FLAG];
  const float radius = 5.15f;
  for (int side = -1; side <= 1; side += 2) {
    float px = x+side*(radius+1), foot = ground_min(px,z,1.2f,1.5f,0)-1;
    int first = b->nv;
    mb_box(b, px, (foot+spring)/2, z, 1, (spring-foot)/2, 1.25f, 0, 6);
    for (int k = -1; k <= 1; k++) {
      float offset = k*.59f, top = spring-.6f;
      mb_box(b, px+offset, (top+foot)/2, z, .22f, (top-foot)/2, k ? 1.46f : 1.61f, 0, 5);
    }
    for (int v = first; v < b->nv; v++) {
      b->c[3*v] *= .29f, b->c[3*v+1] *= .38f, b->c[3*v+2] *= .56f;
    }
    for (int k = 0; k < 3; k++)
      mb_box(b, px, spring-.14f-.25f*k, z, 1.32f-.1f*k, .13f, 1.92f-.1f*k, 0, 4);
  }
  arch_rings(b, x, z, spring, radius, 2, .91f);
  for (int i = -10; i <= 10; i++) {
    float angle = i*CW_PI/23, c = cw_cos(angle), s = cw_sin(angle);
    float length = i == 0 ? 3.8f : i%2 ? 1.1f : 2.35f;
    int first = b->nv;
    mb_box(b, 0, 0, 0, .39f, length/2, .61f, 0, 3);
    for (int v = first; v < b->nv; v++) {
      float *p = b->p+3*v, *n = b->n+3*v, *col = b->c+3*v;
      bool tip = p[1]>0;
      float r = radius+1.55f+(tip ? length : 0), dx = p[0]*(tip ? .055f : 1);
      p[0] = x + r*s + dx*c, p[1] = spring + r*c - dx*s;
      p[2] = z + p[2]*(tip ? .14f : 1);
      float nx = n[0];
      n[0] = nx*c + n[1]*s, n[1] = n[1]*c - nx*s;
      float light = tip ? 1.9f : .69f;
      col[0] = light, col[1] = light*.67f, col[2] = light*.28f;
    }
  }
}

/* Royal processional road. Lay the paving against the same plane as
 * the graded ramp. The only vertical returns are the existing parapets. */
static void royal_road(void) {
  mbuf *b = &MB[RG_KEEP][MT_FLAG];
  const float edge[] = {0, 1.28f, 2.56f, 2.66f, 3.12f, 3.20f, 4.36f};
  const float stone[][3] = {
    { .85f,.79f,.74f }, { .64f,.65f,.69f }, { 1.42f,.77f,.24f },
    { .37f,.23f,.22f }, { 1.12f,.67f,.32f }, { .42f,.46f,.54f }
  };
  for (int row = 0; row < 52; row++) {
    for (int side = -1; side <= 1; side += 2) {
      for (int k = 0; k < 6; k++) {
        int first = b->nv;
        float light = .78f+.22f*hash01(row,side*k,530);
        int colour = k == 3 && row%4 == 0 ? 2 : k;
        mb_reserve(b,4,6);
        for (int j = 0; j < 4; j++) {
          int v = b->nv++, end = j/2;
          float w = edge[k+j%2] + (j%2 ? -.008f : .008f);
          float bevel = k == 0 || k == 1 ? (2.56f-w)*.44f : 0;
          float z = 128 + 1.2f*(row+end) + (end ? -.011f : .011f) + bevel;
          float x = 58 + (z-125)*5/67 + side*w;
          b->p[3*v] = x, b->p[3*v+1] = world_height(x,z)+.032f, b->p[3*v+2] = z;
          b->n[3*v] = -.009f, b->n[3*v+1] = .993f, b->n[3*v+2] = .118f;
          b->uv[2*v] = x/5 + .16f*k, b->uv[2*v+1] = z/5 + .29f*(row/3);
          for (int q = 0; q < 3; q++) b->c[3*v+q] = stone[colour][q]*light;
        }
        int a = first, d = first+3, l = first+(side>0 ? 2 : 1), r = first+(side>0 ? 1 : 2);
        uint32_t ix[] = {a,l,r,r,l,d};
        memcpy(b->ix+b->ni,ix,sizeof ix), b->ni+=6;
      }
    }
  }
}

/* The arcade outside the coping steps up the slope in six metre
 * bays. The crown gate and the postern have their own openings. */
static void royal_arcade(int side) {
  mbuf *b = &MB[RG_KEEP][MT_FLAG];
  const float yaw = .07449f;
  for (int i = 0; i <= 10; i++) {
    float z = 128 + i*6, x = 58 + (z-125)*5/67 + side*5.69f;
    float spring = 30 - (z-125)*8/67 + 4.3f;
    if (i == 4 || (side > 0 && i == 6)) continue;
    float foot = ground_min(x,z,.66f,.63f,yaw)-.5f;
    float cy = (spring+foot)/2, half = (spring-foot)/2;
    int start = b->nv;
    box_add(RG_KEEP, MT_FLAG, x, cy, z, .59f, half, .58f, yaw, true);
    for (int j = -1; j <= 1; j++)
      mb_box(b, x-side*.56f+j*.027f, cy, z+j*.36f, .19f, half, .14f, yaw, 4);
    for (int v = start; v < b->nv; v++) {
      float light = b->p[3*v+1] > cy ? .64f : .26f;
      b->c[3*v] = light*.66f, b->c[3*v+1] = light*.72f, b->c[3*v+2] = light;
    }
    mb_box(b, x,spring,z,.86f,.16f,.8f,yaw,4);
    mb_box(b, x,spring-.32f,z,.77f,.14f,.73f,yaw,4);
    mb_box(b, x,spring-2.9f,z,.79f,.21f,.74f,yaw,4);
    if (i == 10 || i == 3 || (side>0 && i == 5)) continue;
    /* Form the arch in its own plane, then turn the opening outwards. */
    start = b->nv;
    arch_rings(b,0,0,0,2.50f,1,.42f);
    for (int v = start; v < b->nv; v++) {
      float *p = b->p+3*v, *n = b->n+3*v;
      float u = p[0], w = p[2], nx = n[0], nz = n[2];
      p[0] = x+(3-u)*5/67+w;
      p[1] += spring-(3-u)*8/67;
      p[2] = z+3-u-w*5/67;
      n[0] = nz-.0744f*nx;
      n[2] = -nx-.0744f*nz+.1194f*n[1];
      float inv = 1/sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
      for (int q=0; q<3; q++) n[q] *= inv;
    }
  }
}

/* The meadow faces the portcullis from the east. The stonework and
 * fixed fan sit outside the slot that takes the rising iron grille. */
static void meadow_gate(void) {
  const int R = RG_KEEP;
  mbuf *b = &MB[R][MT_FLAG], *cap = &MB[R][MT_SLATE];
  float sill = ground_max(104, 236, 1, 3, 0), spring = sill+4.94f;
  for (int side = -1; side <= 1; side += 2) {
    float z = 236 + side*4.6f;
    float foot = ground_min(104,z,1.6f,1.6f,0)-1.5f, top = foot+10;
    keep_tower(104,z,1.49f,sill+10.9f,sill+15.2f);
    mb_box(cap,104,top,z,1.77f,.17f,1.77f,0,3);
    for (int face = -1; face <= 1; face += 2) {
      for (int k = -1; k <= 1; k += 2) {
        float pz = z+.98f*k;
        float x = 104+face*1.65f;
        mb_box(cap,x,(foot+spring)/2,pz,.24f,(spring-foot)/2,.29f,0,4);
        mb_box(b,x,spring-.13f,pz,.34f,.16f,.42f,0,3);
        mb_box(b,x,spring-.42f,pz,.29f,.10f,.34f,0,3);
        mb_box(b,x,(foot+sill+1)/2,pz,.33f,(sill+1-foot)/2,.41f,0,3);
      }
      mb_box(cap,104+face*1.61f,spring,z,.38f,.11f,1.59f,0,3);
    }
  }

  /* A dark reveal between the bright fan and the lifting bars. */
  mb_box(cap,104,sill+4.76f,236,1.48f,.32f,3.07f,0,3);
  /* Two worn cart tracks, interrupted where the dirt has covered them.
   * Fit the blocks to the actual grade, leaving the central path bare. */
  for (int row = 0; row < 15; row++) {
    float x = 104.6f + row*.94f, centre = 236 + (x-104)*.315f;
    for (int side = -1; side <= 1; side += 2) {
      for (int band = 0; band < 2; band++) {
        float wear = hash01(row,side*(band+1),902);
        if (row > 9 && wear < (row-9)*.16f) continue;
        float z = centre+side*(band ? 2.52f : 1.42f);
        int start = b->nv;
        mb_box(b,x,0,z,.478f,.13f,band ? .26f : .49f,-.305f,3.1f);
        for (int v = start; v < b->nv; v++) {
          float *p = b->p+3*v, *n = b->n+3*v, *col = b->c+3*v;
          p[1] += world_height(p[0],p[2])-.083f+.018f*wear;
          if (n[1] > .9f) n[0] = .16f, n[1] = .985f, n[2] = .063f;
          float value = (band ? .42f : .24f)+.16f*wear;
          col[0] = value, col[1] = value*.86f, col[2] = value*.73f;
        }
      }
    }
  }

  /* Build in the same plane as the royal arcade, then turn the entire
   * arch a quarter turn. The narrow inner spokes echo the courtyard dial. */
  int first = b->nv;
  arch_rings(b,0,0,0,3.1f,2,1.27f);
  int fan = b->nv;
  for (int i = -8; i <= 8; i++) {
    float theta = i*CW_PI/18, c = cw_cos(theta), s = cw_sin(theta);
    int start = b->nv;
    mb_box(b,0,0,0,.094f,1.49f,.095f,0,2);
    for (int v = start; v < b->nv; v++) {
      float *p = b->p+3*v, *n = b->n+3*v;
      float dx = p[0], r = 1.68f + p[1], nx = n[0], ny = n[1];
      p[0] = dx*c+r*s, p[1] = r*c-dx*s, p[2] += 1.58f;
      n[0] = nx*c+ny*s, n[1] = ny*c-nx*s;
    }
  }
  for (int v = first; v < b->nv; v++) {
    float *p = b->p+3*v, *n = b->n+3*v, *col = b->c+3*v;
    float dx = p[0], nx = n[0];
    p[0] = 104+p[2], p[1] += spring, p[2] = 236-dx;
    n[0] = n[2], n[2] = -nx;
    if (v >= fan) col[0] = 1.65f, col[1] = .82f, col[2] = .22f;
  }
}

/* A blind arcade on the inside of the lower court. Align the spring
 * stones with the existing piers and leave the wall collision intact. */
static void court_bays(float x, float z, float yaw, float length) {
  mbuf *b = &MB[RG_KEEP][MT_FLAG];
  float s = cw_sin(yaw), c = cw_cos(yaw);
  int bays = (int)(length/4.6f);
  float stride = length/bays;
  int start = b->nv;
  for (int i = 0; i < bays; i++) {
    float u = (i+.5f)*stride-length*.5f;
    float span = stride*.5f-.34f;
    for (int side = -1; side <= 1; side += 2) {
      float d = u+side*span;
      mb_box(b,d,.86f,.64f,.175f,1.04f,.145f,0,3);
      mb_box(b,d,.28f,.65f,.25f,.23f,.19f,0,3);
      mb_box(b,d,1.83f,.66f,.27f,.12f,.21f,0,3);
    }
    int ring = b->nv;
    arch_rings(b,0,0,0,2.5f,1,.13f);
    float sx = span/2.95f, sy = .45f;
    for (int v = ring; v < b->nv; v++) {
      float *p = b->p+3*v, *n = b->n+3*v;
      p[0] = u+p[0]*sx;
      p[1] = 1.92f+p[1]*sy;
      p[2] += .648f;
      n[0] /= sx;
      n[1] /= sy;
      float inv = 1/sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
      for (int k = 0; k < 3; k++) n[k] *= inv;
    }
    mb_box(b,u,3.19f,.71f,.19f,.34f,.17f,0,2);
  }
  for (int v = start; v < b->nv; v++) {
    float *p = b->p+3*v, *n = b->n+3*v;
    float u = p[0], w = p[2], nx = n[0], nz = n[2];
    p[0] = x+c*u+s*w, p[1] += 22, p[2] = z-s*u+c*w;
    n[0] = nx*c+nz*s, n[2] = nz*c-nx*s;
  }
}

static void build_keep(void) {
  meadow_gate();
  const int R = RG_KEEP;
  shrine(R, 58, 212, CW_PI / 2);
  static const float grove[][3] = {
    {39,214,1.6f}, {36,207,2}, {42,201,1.41f}, {36,192,1.8f},
    {43,186,1.72f}, {39,180,1.3f}, {45,173,1.54f}, {41,165,2},
    {44,155,1.58f}, {40,148,1.86f}, {76,148,1.65f}, {77,175,1.75f}
  };
  for (int i=0; i<(int)(sizeof grove/sizeof grove[0]); i++)
    flora_fixed(R, i%3==1 ? SP_PINE : SP_ASPEN, grove[i][0], grove[i][1], grove[i][2]);
  court_dial(R, 64, 205, 22, 1.05f, 8);
  royal_road();
  court_dial(R, 55, 108, 30, 1.38f, 12);
  keep_screen();
  crown_gate(59.86f, 150, 32.2f);
  keep_tower(55, 77, 8, 59, 84);
  for (int side = -1; side <= 1; side += 2) {
    keep_tower(55 + side*12, 85, 5, 47, 60);
    keep_tower(55 + side*21, 100, 3.9f, 41, 51);
    keep_tower(58 + side*9, 129, 3.6f, 40, 48);
    keep_tower(63 + side*9, 188, 3.6f, 34, 44);
    for (int i = 0; i < 4; i++) {
      float z = 140 + i*13, x = 58 + (z-125)*0.075f + side*8.5f;
      if (side > 0 && i == 2) continue; /* side door */
      keep_tower(x, z, 1.85f, 36 - i*1.5f, 41 - i*1.5f);
    }
  }
  /* the courtyard walls (open east to the ramp and north to the long ramp) */
  wall(R, MT_STONE_RED, 46, 192, 46, 220, 3.4f, 1.0f);
  wall(R, MT_STONE_RED, 46, 220, 82, 220, 3.4f, 1.0f);
  wall(R, MT_STONE_RED, 46, 192, 58, 192, 3.4f, 1.0f);
  wall(R, MT_STONE_RED, 68, 192, 82, 192, 3.4f, 1.0f);
  wall(R, MT_STONE_RED, 82, 192, 82, 202, 3.4f, 1.0f);
  court_bays(64,220,CW_PI,36);
  court_bays(46,206,CW_PI/2,28);
  court_bays(82,197,-CW_PI/2,10);
  court_bays(52,192,0,12);
  court_bays(75,192,0,14);
  dress(R, 50, 216, 8), dress(R, 78, 216, 9);
  /* the long ramp's walls, with a side door back down to the courtyard (opened from above) */
  /* Keep the lens on the road side of the arcade. A sweep above the
   * low coping otherwise slips between piers and hides the hero's feet.
   * Leave the postern open for the return trip. */
  for (int i = 0; i < 3; i++) {
    float start = i == 2 ? 164 : 127, end = i == 1 ? 161 : 189;
    float z = (start+end)*.5f, x = 58+(z-125)*5/67+(i ? 5.35f : -5.35f);
    float s, c;
    cw_sincos(.07449f*.5f, &s, &c);
    cw_shape3d_def sd = cw_shape3d_default_def();
    sd.layer = 3;
    cw_shape3d_box(W_body[R], &sd, (t3_vec3){ .5f, 8, (end-start)*.5014f },
                   (cw_xform3){ .p = {x,29,z}, .q = {0,s,0,c} });
  }
  royal_arcade(-1);
  royal_arcade(1);
  barrier(OB_DOOR, R, MT_WOOD, 66.15f, 162.5f, CW_PI / 2 + 0.0745f, 3.2f, 3.0f, 0.35f, 0, 8, -1);
  /* Step the coping up with the causeway. The side door stays clear. */
  for (int i = 0; i < 20; i++) {
    float z = 129.5f + 3*i, top = 30 - (z - 125)*8/67 + 1.48f;
    for (int side = -1; side <= 1; side += 2) {
      if (side > 0 && z > 161 && z < 165) continue;
      float x = 58 + (z - 125)*5/67 + side * 5.35f;
      float foot = ground_min(x, z, 0.42f, 1.51f, 0.0745f) - 0.4f;
      if (top <= foot) continue;
      box_add(R, MT_STONE_RED, x, (foot+top)/2, z, 0.42f, (top-foot)/2, 1.51f, 0.0745f, true);
      mb_box(&MB[R][MT_SLATE], x, top, z, 0.54f, 0.14f, 1.53f, 0.0745f, 2);
    }
  }
  /* the throne top: braziers and banners */
  static const float BRAZ[][2] = { { 44, 98 }, { 66, 98 }, { 44, 118 }, { 66, 118 }, { 70, 205 }, { 52, 200 } };
  for (int i = 0; i < 6; i++) {
    prop_solid(R, "brazier", BRAZ[i][0], BRAZ[i][1], 0, 1.0f, 0.5f, 0.02f, 0.5f, 1.0f);
    brazier_flame(R, BRAZ[i][0], world_ground(BRAZ[i][0], BRAZ[i][1], world_height(BRAZ[i][0], BRAZ[i][1]) + 3) + 0.95f, BRAZ[i][1]);
    cw_node l = cw_node_new("OmniLight3D", "Fire");
    cw_node_add_child(W_region_node[R], l);
    register_lamp(l);
    cw_node_set(l, "color", cw_val_color(1, 0.55f, 0.2f, 1));
    cw_node_set(l, "energy", cw_val_float(30));
    cw_node_set(l, "range", cw_val_float(10));
    cw_node3d_set_position(l, (t3_vec3){ BRAZ[i][0], world_height(BRAZ[i][0], BRAZ[i][1]) + 1.8f, BRAZ[i][1] });
  }
  static const float BAN[][3] = { { 42, 108, 0 }, { 68, 108, CW_PI }, { 48, 196, 0.5f }, { 76, 196, 2.6f } };
  for (int i = 0; i < 4; i++) prop_solid(R, "banner", BAN[i][0], BAN[i][1], BAN[i][2], 1.0f, 0.1f, 0.05f, 0.1f, 4);
  wall(R, MT_STONE_RED, 39, 92, 71, 92, 2.8f, 1.0f);
  /* parapets round the throne top (a fight there must not spill over its edge), open where the ramp arrives */
  wall(R, MT_STONE_RED, 39, 92, 39, 124, 1.3f, 0.8f);
  wall(R, MT_STONE_RED, 71, 92, 71, 124, 1.3f, 0.8f);
  wall(R, MT_STONE_RED, 39, 124, 53.5f, 124, 1.3f, 0.8f);
  wall(R, MT_STONE_RED, 63.5f, 124, 71, 124, 1.3f, 0.8f);
  /* foes */
  foe(K_RAIDER, R, 13, 92, 228, 2.2f);
  foe_r(K_RAIDER, R, 13, 88, 222, 2.0f, R_SHIELD);
  foe(K_BRUTE, R, 14, 66, 202, 1.6f);
  foe(K_LANCER, R, 14, 72, 210, 1.8f);
  foe(K_BRUTE, R, 15, 61, 172, 0);
  foe_r(K_LANCER, R, 15, 59, 150, 0, R_SHIELD); /* a shield before the brute on the ramp */
  foe_r(K_RAIDER, R, 16, 58, 136, 0.2f, R_SLINGER);
  foe(K_EMBER, R, 17, 55, 104, 0);
}
/* the engine's scatter (TerrainScatter3D children, layers in scene order: grass, stones, pebbles, the canyon's stones):
 * its placement is a pure function of the cell, so the stones get bodies the shape of the rock,
 * and every instance joins the grounding check (the pebbles too; they are too small to bump into) */
#define MAXSCAT 32768
static float SCAT[MAXSCAT][5];
static int SCAT_LAYER[MAXSCAT], nscat;
int world_scatter(const float (**pos)[5], const int **layer) { *pos = (const float (*)[5])SCAT; *layer = SCAT_LAYER; return nscat; }
static void scatter_bodies(void) {
  nscat = 0;
  for (int el = 1; el <= 3; el++) /* (the stones, pebbles and the canyon's stones: the trees are the game's own, see flora) */
    for (int cz = -1; cz <= WORLD_N / 32 + 1; cz++)
      for (int cx = -1; cx <= WORLD_N / 32 + 1; cx++) {
        static float buf[5 * 1024];
        int n = cw_terrain_scatter_cell(W_terrain, el, cx, cz, buf, 1024), layer = el == 3 ? 1 : el; /* (a stone is layer 1 here) */
        for (int i = 0; i < n && nscat < MAXSCAT; i++) {
          const float *q = buf + 5 * i;
          bool dup = false;
          for (int k = nscat - 1; k >= 0 && k >= nscat - 512 && !dup; k--) dup = SCAT_LAYER[k] == layer && fabsf(SCAT[k][0] - q[0]) < 0.01f && fabsf(SCAT[k][2] - q[2]) < 0.01f;
          if (dup) continue;
          memcpy(SCAT[nscat], q, sizeof(float) * 5), SCAT_LAYER[nscat] = layer, nscat++;
          if (layer == 2) continue; /* a pebble: no body */
          int rg = world_region_at(q[0], q[2]);
          float sc = q[3];
          /* a stone (models/rock.glb: x -1.13..0.88, y -0.15..1.01, z -1.01..1.24 at scale 1, turned by the
           * instance's yaw): one box round its body, drawn in a little from the bounds (the rock is rounded), its foot
           * in the ground; no trunk and no crown (the camera's crown layer is for trees) */
          float cy = cw_cos(q[4]), sy = cw_sin(q[4]), lx = -0.126f * sc, lz = 0.115f * sc;
          col_box(rg, q[0] + lx * cy + lz * sy, q[1] + 0.43f * sc, q[2] - lx * sy + lz * cy, 0.8f * sc, 0.58f * sc, 0.9f * sc, q[4]);
        }
      }
  cw_info("emberthrone: %d scattered stones and pebbles (the stones given bodies)", nscat);
}

/* "stones": how the scattered stones' bodies fit the rock drawn (tests/emberthrone-stones.mjs). For every stone a ray
 * straight down onto it from 4 m over its foot and eight rays in at a third of its height from 3 m out each side,
 * against the world and the crowns (what the feet, the bodies and the camera meet); each hit against the rock's own
 * shape (models/rock.glb at the instance's scale and turn: its top, and its outline that way, out to the bounds and in
 * to 80% of them). Returns the stones, the share of rays that land on the rock (top and sides), the worst top over the
 * rock's and how many stones the camera's crown layer stops above them. */
static bool STONES_MAP_CURRENT; /* (stones_density_map: both stone layers read the maps the terrain makes) */
/* water: the marsh water as last drawn (surfaces, and how many drew a flat normal map because theirs did not load) */
static void cmd_water(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_water_stats w;
  cw_water_get_stats(W_tree, &w);
  cw_reply_printf(r, "{\"surfaces\":%d,\"hidden\":%d,\"flat_normal\":%d,\"triangles\":%d,\"screen\":%d}", w.surfaces, w.hidden, w.flat_normal, w.triangles, w.refraction_screen);
}
static void cmd_stones(int argc, const char **argv, cw_reply *r) {
  (void)argc, (void)argv;
  cw_phys_filter all = cw_phys_filter_layers(1u | 8u), crw = cw_phys_filter_layers(8u);
  int n = 0, top_ok = 0, side_ok = 0, sides = 0, crowned = 0;
  int all_n = 0, steep = 0, overhang = 0; /* every stone; those on ground steeper than 35 degrees (a cliff face: stuck on); those whose
                                             * edge stands out over falling ground (more than a third of its height in
                                             * the air under its outline, laid on the ground's plane at its foot) */
  for (int i = 0; i < nscat; i++) {
    if (SCAT_LAYER[i] != 1) continue;
    float x = SCAT[i][0], z = SCAT[i][2], sc = SCAT[i][3];
    t3_vec3 nr = cw_terrain_normal_at(W_terrain, x, z);
    all_n++, steep += nr.y < 0.819f; /* cos 35 degrees */
    float y0 = world_height(x, z), worst = 0;
    for (int k = 0; k < 8; k++) {
      float a = (float)k / 8 * CW_TAU, dx = cw_sin(a) * 0.9f * sc, dz = cw_cos(a) * 0.9f * sc;
      float plane = y0 - (nr.x * dx + nr.z * dz) / fmaxf(nr.y, 0.2f);
      worst = fmaxf(worst, plane - world_height(x + dx, z + dz));
    }
    if (worst > 0.35f * sc) {
      if (overhang < 8) cw_warn("emberthrone: a stone stands out over falling ground at (%.1f, %.1f): %.2f m", x, z, worst);
      overhang++;
    }
  }
  float worst_top = 0;
  for (int i = 0; i < nscat; i++) {
    if (SCAT_LAYER[i] != 1) continue;
    const float *q = SCAT[i];
    float sc = q[3], cy = cw_cos(q[4]), sy = cw_sin(q[4]);
    if (sc < 0.45f) continue; /* (the small ones: a ray from 3 m out meets the next stone as often as this one) */
    n++;
    cw_ray_hit3d h;
    float rock_top = q[1] + 1.01f * sc;
    if (cw_world3d_raycast(world_phys(), (t3_vec3){ q[0] - 0.126f * sc * cy + 0.115f * sc * sy, q[1] + 4, q[2] + 0.126f * sc * sy + 0.115f * sc * cy }, (t3_vec3){ 0, -4.2f, 0 }, &all, &h)) {
      float y = q[1] + 4 - 4.2f * h.fraction, over = y - rock_top;
      worst_top = fmaxf(worst_top, over);
      top_ok += over < 0.15f * sc && over > -0.45f * sc;
    }
    if (cw_world3d_raycast(world_phys(), (t3_vec3){ q[0], q[1] + 8, q[2] }, (t3_vec3){ 0, -6, 0 }, &crw, &h)) crowned++;
    for (int k = 0; k < 8; k++) {
      float a = (float)k / 8 * CW_TAU, lx = cw_sin(a), lz = cw_cos(a);
      /* the rock's bounds that way (local frame), from its middle */
      float bx = lx > 0 ? 0.88f + 0.126f : 1.133f - 0.126f, bz = lz > 0 ? 1.243f - 0.115f : 1.014f + 0.115f;
      float tx = fabsf(lx) > 1e-4f ? bx / fabsf(lx) : 1e9f, tz = fabsf(lz) > 1e-4f ? bz / fabsf(lz) : 1e9f;
      float out = fminf(tx, tz) * sc;
      float mx = q[0] - 0.126f * sc * cy + 0.115f * sc * sy, mz = q[2] + 0.126f * sc * sy + 0.115f * sc * cy;
      float wx = lx * cy + lz * sy, wz = -lx * sy + lz * cy, y = q[1] + 0.35f * sc;
      if (y < world_height(mx + wx * 3, mz + wz * 3) + 0.1f) continue; /* (the ground in the way: uphill) */
      sides++;
      if (cw_world3d_raycast(world_phys(), (t3_vec3){ mx + wx * 3, y, mz + wz * 3 }, (t3_vec3){ -wx * 3, 0, -wz * 3 }, &all, &h)) {
        float d = 3 * (1 - h.fraction);
        side_ok += d <= out * 1.05f && d >= out * 0.6f;
      }
    }
  }
  cw_reply_printf(r, "{\"stones\":%d,\"top_ok\":%.3f,\"worst_top_m\":%.2f,\"side_ok\":%.3f,\"sides\":%d,\"crowned\":%d,\"all\":%d,\"steep\":%d,\"overhang\":%d,\"map_current\":%d}", n, n ? (float)top_ok / n : 0,
                  worst_top, sides ? (float)side_ok / sides : 0, sides, crowned, all_n, steep, overhang, STONES_MAP_CURRENT);
}
static void lantern(int rg, float x, float y, float z, float r, float g, float b, float e) {
  cw_node l = cw_node_new("OmniLight3D", "Lantern");
  cw_node_add_child(W_region_node[rg], l);
  cw_node_set(l, "color", cw_val_color(r, g, b, 1));
  cw_node_set(l, "energy", cw_val_float(e));
  cw_node_set(l, "range", cw_val_float(rg == RG_WOOD ? 16 : 9));
  cw_node3d_set_position(l, (t3_vec3){ x, y, z });
  register_lamp(l);
}
/* Octagonal masonry courses, a hollow lantern storey and a swept
 * slate cap. The little corner pinnacles use the same profile. */
static void frost_course(float x, float z, float y0, float y1, float r0, float r1, int mt, float shade) {
  mbuf *b = &MB[RG_HEIGHTS][mt];
  float slope = (r0-r1)*.9238795f/(y1-y0), inv = 1/sqrtf(1+slope*slope);
  mb_reserve(b,32,48);
  for (int i = 0; i < 8; i++) {
    float a = i*CW_PI/4, c = cw_cos(a), s = cw_sin(a);
    uint32_t start = b->nv;
    for (int k = 0; k < 4; k++) {
      float radius = k < 2 ? r0 : r1, side = (k == 1 || k == 2 ? 1 : -1)*.3826834f*radius;
      int u = b->nv++;
      float *p = b->p+u*3, *n = b->n+u*3, *col = b->c+u*3;
      p[0] = x+s*radius*.9238795f+c*side;
      p[1] = k < 2 ? y0 : y1;
      p[2] = z+c*radius*.9238795f-s*side;
      n[0] = s*inv, n[1] = slope*inv, n[2] = c*inv;
      b->uv[2*u] = side/3.6f;
      b->uv[2*u+1] = -p[1]/3.6f;
      float v = shade*(.9f+.15f*hash01(i,mt,584));
      col[0] = v, col[1] = v*(mt == MT_IRON ? .53f : 1.05f), col[2] = v*(mt == MT_IRON ? .19f : 1.19f);
    }
    uint32_t q[] = {start,start+1,start+2,start,start+2,start+3};
    memcpy(b->ix+b->ni,q,sizeof q);
    b->ni += 6;
  }
}
/* Each shard has its own broken edge. Sample a ring of shared points
 * so the tilted top stays closed along the entire circumference. */
static void frost_shaft(float x, float z, float base, float top, int seed) {
  enum { N=24 };
  float edge[N][3];
  for (int i=0;i<N;i++) {
    float a=i*CW_TAU/N;
    float r=.75f+.08f*(i%3!=0)+.06f*(hash01(i,seed,5010)-.5f);
    edge[i][0]=r*cw_sin(a);
    edge[i][1]=top+.18f+.23f*cw_cos(a+seed)+.22f*(hash01(i/2,seed,5011)-.5f);
    edge[i][1]=fmaxf(base+.05f,edge[i][1]);
    edge[i][2]=r*cw_cos(a);
  }
  mbuf *b=&MB[RG_HEIGHTS][MT_FLAG];
  mb_reserve(b,N*7,N*9);
  for (int i=0;i<N;i++) {
    const float *l=edge[i], *r=edge[(i+1)%N];
    float dx=r[0]-l[0], dz=r[2]-l[2], len=sqrtf(dx*dx+dz*dz);
    uint32_t start=b->nv;
    float patina=.81f+.26f*hash01(i,seed,5013);
    for (int j=0;j<7;j++) {
      const float *e=(j==1||j==2||j==5)?r:l;
      int v=b->nv++;
      float *p=b->p+3*v, *n=b->n+3*v, *c=b->c+3*v;
      float scale=j<2 ? 1.08f : j==6 ? 0 : 1;
      p[0]=x+scale*e[0], p[1]=j<2 ? base : j==6 ? top+.22f : e[1], p[2]=z+scale*e[2];
      if (j<4) {
        n[0]=-dz/len, n[1]=0, n[2]=dx/len;
        b->uv[2*v]=(i+(e==r))*2.f/N;
        b->uv[2*v+1]=-p[1]/2.8f;
      } else {
        n[0]=0, n[1]=1, n[2]=0;
        b->uv[2*v]=p[0]/3;
        b->uv[2*v+1]=p[2]/3;
      }
      float shade=j<2 ? .54f : j>=4 ? 2.4f : patina;
      c[0]=shade, c[1]=shade*1.03f, c[2]=shade*1.08f;
    }
    uint32_t q[]={start,start+1,start+2,start,start+2,start+3,start+4,start+5,start+6};
    memcpy(b->ix+b->ni,q,sizeof q);
    b->ni+=9;
  }
}

static void frost_beacon(float x, float z, float scale) {
  const int R = RG_HEIGHTS;
  float base = ground_min(x,z,4*scale,4*scale,0)-1;
  float y = world_height(x,z) + 15*scale;
  float top = y + 6*scale;
  frost_course(x,z,base,y,3.82f*scale,2.86f*scale,MT_STONE,.77f);
  col_box(R,x,(base+y)/2,z,3.35f*scale,(y-base)/2,3.35f*scale,0);
  for (int k = 0; k < 3; k++) {
    float h = y-(3.1f+4.5f*k)*scale;
    float r = (3.4f+.26f*k)*scale;
    frost_course(x,z,h-.57f*scale,h-.21f*scale,r-.45f*scale,r,MT_FLAG,.68f);
    frost_course(x,z,h-.21f*scale,h,r,r,MT_IRON,2.35f);
    frost_course(x,z,h,h+.32f*scale,r,r-.35f*scale,MT_MARBLE,.82f);
  }
  for (int i = 0; i < 8; i++) {
    float a = i*CW_PI/4, s = cw_sin(a), c = cw_cos(a);
    float px = x+3.12f*s*scale, pz = z+3.12f*c*scale;
    mb_box(&MB[R][MT_FLAG],px,(y+base)/2,pz,.29f*scale,(y-base)/2,.49f*scale,a,3.1f);
    float foot = y-8.1f*scale;
    mb_box(&MB[R][MT_STONE],px,(foot+base)/2,pz,.55f*scale,(foot-base)/2,.78f*scale,a,3.3f);
    mb_box(&MB[R][MT_FLAG],px,foot,pz,.63f*scale,.22f*scale,.84f*scale,a,2.8f);
    frost_course(px,pz,foot+.17f*scale,foot+2.7f*scale,.59f*scale,.09f*scale,MT_SLATE,.83f);
    mb_box(&MB[R][MT_STONE],px,(top+y)/2,pz,.28f*scale,3*scale,.34f*scale,a,3);
    mb_box(&MB[R][MT_IRON],x+s*2.87f*scale,y-3.6f*scale,z+c*2.87f*scale,.66f*scale,1.36f*scale,.075f*scale,a,2);
    for (int j = 0; j < 3; j++)
      mb_box(&MB[R][MT_MARBLE],px,top-(.32f+j*.47f)*scale,pz,(1.11f-.31f*j)*scale,.26f*scale,.41f*scale,a,2.4f);
    if (i%2 == 0) {
      frost_course(px,pz,y-.4f*scale,y+1.3f*scale,.61f*scale,.56f*scale,MT_MARBLE,.96f);
      frost_course(px,pz,y+1.3f*scale,y+3.8f*scale,.69f*scale,.02f*scale,MT_SLATE,.72f);
    }
  }
  static const float courses[][5] = {
    {-1,-.25f,3,4,.8f}, {-.25f,.06f,4,4,.95f}, {.06f,.27f,4,.01f,1.4f},
    {5.7f,6,3.1f,4.5f,.72f}, {6,6.7f,4.5f,3.68f,1.5f},
    {6.7f,8.8f,3.68f,2.42f,.8f}, {8.8f,9.1f,2.42f,2.58f,2.3f},
    {9.1f,14.4f,2.58f,.5f,.78f}, {14.4f,15,.5f,.63f,2.4f}, {15,18,.63f,.012f,2.4f}
  };
  for (int j = 0; j < (int)CW_ARRAY_LEN(courses); j++) {
    const float *a = courses[j];
    int mt = j < 3 || j == 4 ? MT_MARBLE : j == 6 || j >= 8 ? MT_IRON : MT_SLATE;
    frost_course(x,z,y+a[0]*scale,y+a[1]*scale,a[2]*scale,a[3]*scale,mt,a[4]);
  }
  /* An amber bell hung from the centre beam. */
  mb_box(&MB[R][MT_WOOD],x,top-.18f*scale,z,3.2f*scale,.26f*scale,.3f*scale,0,3);
  frost_course(x,z,y+3.7f*scale,top,.24f*scale,.24f*scale,MT_IRON,2);
  frost_course(x,z,y+2.3f*scale,y+3.97f*scale,1.14f*scale,.4f*scale,MT_IRON,4.6f);
  frost_course(x,z,y+1.7f*scale,y+2.3f*scale,1.55f*scale,1.14f*scale,MT_IRON,5);
  lantern(R,x,y+1.36f*scale,z,1,.31f,.045f,94*scale);
}
/* The solid low barrier stays in the box catalogue. Open timber
 * trusses let the player see down into the gorge between posts. */
static void frost_rail(float x, float y, float z, float len, int span) {
  mbuf *wood = &MB[RG_HEIGHTS][MT_WOOD], *iron = &MB[RG_HEIGHTS][MT_IRON];
  mb_box(wood,x,y+.86f,z,len*.5f+.01f,.08f,.117f,0,2);
  mb_box(wood,x,y+.14f,z,len*.5f+.01f,.085f,.097f,0,2);
  for (int j = 0; j < 2; j++) {
    float c = .934f, s = (j ? 1 : -1)*.35728f;
    float px = x+(j ? 1 : -1)*len*.25f;
    int first = wood->nv;
    mb_box(wood,px,y+.5f,z,.86f,.055f,.065f,0,1.7f);
    for (int k = first; k < wood->nv; k++) {
      float *p = wood->p+k*3, *n = wood->n+k*3, dx = p[0]-px, dy = p[1]-y-.5f, nx = n[0];
      p[0] = px+dx*c-dy*s;
      p[1] = y+.5f+dx*s+dy*c;
      n[0] = nx*c-n[1]*s;
      n[1] = nx*s+n[1]*c;
    }
  }
  for (int j = 0; j < (span == 7 ? 2 : 1); j++) {
    float px = x+(j ? -.5f : .5f)*len;
    bool high = (span+j)%4 == 0;
    float height = high ? 1.63f : 1.05f;
    mb_box(wood,px,y+height/2-.09f,z,.14f,height/2+.09f,.14f,0,1.7f);
    mb_box(iron,px,y+.77f,z,.16f,.063f,.16f,0,1);
    mb_box(iron,px,y+height,z,.19f,.063f,.19f,0,1);
    if (high) {
      frost_course(px,z,y+height+.04f,y+height+.46f,.24f,.035f,MT_IRON,3.8f);
      lantern(RG_HEIGHTS,px,y+height+.18f,z,1,.48f,.14f,8);
    }
  }
}
static void build_heights(void) {
  const int R = RG_HEIGHTS;
  shrine(R, 420, 128, CW_PI);
  frost_beacon(384,108,.79f);
  frost_beacon(463,91,.88f);
  frost_beacon(472,96,.57f);
  lamp_post(R,354,112,-1.3f);
  lamp_post(R,375,113,0);
  lamp_post(R,410,136,2.9f);
  lamp_post(R,456.2f,101.45f,-2.45f);
  house(R, 450, 140, 7, 6, 2.4f, 2, false);
  house(R, 404, 92, 6, 5, 1.8f, 1, false);
  dress(R, 455, 146, 7);
  wall(R, MT_STONE, 436, 150, 462, 150, 1.0f, 0.6f);
  /* Broken courses of the old colonnade stand just above the drifts. */
  for (int k = 0; k < 7; k++) {
    float a = k*CW_TAU/7, x = 432+cw_cos(a)*11, z = 112+cw_sin(a)*9;
    float base = ground_min(x,z,1.2f,1.2f,0)-.5f, y = world_height(x,z);
    float top = y+.9f+3.6f*hash01(k,0,910);
    frost_course(x,z,base,y+.42f,1.53f,1.29f,MT_STONE,.83f);
    frost_course(x,z,y+.42f,y+.6f,1.29f,1,MT_FLAG,.8f);
    /* A bronze collar and fluted shaft under a fractured crown. */
    frost_course(x,z,y+.6f,y+.69f,1.02f,1.02f,MT_IRON,2.7f);
    frost_course(x,z,y+.69f,y+.81f,1.02f,.84f,MT_STONE,.78f);
    frost_shaft(x,z,y+.785f,top,k);
    if (top>y+1.72f) {
      frost_course(x,z,y+1.26f,y+1.32f,.84f,.92f,MT_STONE,.92f);
      frost_course(x,z,y+1.32f,y+1.4f,.92f,.92f,MT_IRON,3.2f);
      frost_course(x,z,y+1.4f,y+1.48f,.92f,.82f,MT_STONE,.92f);
    }
    col_box(R,x,(base+top)/2,z,.96f,(top-base)/2+.12f,.96f,a);
  }
  chest(R, 455, 100, -CW_PI / 2, IT_HEART, 10);
  /* the bridge over the gorge on the cliff path: a timber deck on stone piers, rails both sides */
  {
    float x0 = 283, x1 = 257, y0 = 44.0f, y1 = 43.2f;
    g_span = true;
    for (int i = 0; i < 8; i++) {
      float t = ((float)i + 0.5f) / 8, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t, len = (x0 - x1) / 8;
      box_add(R, MT_WOOD, x, y - 0.2f, 70, len / 2 + 0.02f, 0.2f, 1.7f, 0, true);
      g_span = false;
      for (int sd = -1; sd <= 1; sd += 2) {
        float z = 70+sd*1.6f;
        g_nodraw = true;
        box_add(R, MT_WOOD, x, y + 0.45f, z, len / 2, 0.45f, 0.08f, 0, true);
        g_nodraw = false;
        frost_rail(x,y,z,len,i);
      }
      g_span = true;
    }
    g_span = false;
    for (int k = 0; k < 2; k++) {
      float x = k ? 274.5f : 265.5f, top = y0 + (y1 - y0) * (x0 - x) / (x0 - x1) - 0.4f, lo = ground_min(x, 70, 1, 1.4f, 0) - 0.5f;
      box_add(R, MT_STONE, x, (top + lo) / 2, 70, 1.0f, (top - lo) / 2, 1.4f, 0, true);
    }
  }
  pickup(R, 270, 46, IT_HEART, 15); /* the end of the gorge floor, under the bridge */
  foe(K_BRUTE, R, 18, 430, 142, 3.0f);
  foe(K_LANCER, R, 18, 405, 116, 2.0f);
  foe(K_LANCER, R, 19, 446, 122, 3.6f);
  foe_r(K_RAIDER, R, 19, 396, 100, 1.0f, R_SLINGER);
  foe(K_RAIDER, R, 20, 272, 60, 3.1f);
}
/* Project the flagstones onto the bend, with staggered cross joints.
 * Only the top face is exposed. The bed below is still walkable dirt. */
static float under_axis(float z) {
  return cw_clampf(176+(z-360)*.16f,172.5f,179.5f);
}
static void under_face(const float *xz, float top, int tone, float shade) {
  static const float palette[][3] = {
    {.76f,.86f,1}, {.16f,.28f,.37f}, {1.34f,.68f,.26f}, {1.14f,1.09f,.87f}, {.49f,.23f,.17f}
  };
  mbuf *b = &MB[RG_UNDER][MT_FLAG];
  mb_reserve(b,4,6);
  uint32_t first = b->nv;
  for (int i = 0; i < 4; i++) {
    int j = b->nv++;
    float x = xz[2*i], z = xz[2*i+1];
    b->p[3*j] = x+under_axis(z);
    b->p[3*j+1] = top;
    b->p[3*j+2] = z;
    b->n[3*j] = b->n[3*j+2] = 0;
    b->n[3*j+1] = 1;
    b->uv[2*j] = x/4.6f+shade*3;
    b->uv[2*j+1] = z/4.6f;
    for (int k = 0; k < 3; k++) b->c[3*j+k] = shade*palette[tone][k];
  }
  uint32_t q[] = {first,first+1,first+2,first,first+2,first+3};
  memcpy(b->ix+b->ni,q,sizeof q);
  b->ni += 6;
}
static void under_road(void) {
  for (int row = 0; row < 40; row++) {
    for (int i = -4; i <= 4; i++) {
      float x = i*1.24f, z = 328.75f+row*1.5f + .66f*hash01(i,0,1331);
      float wear = hash01(i,row,1320);
      if (abs(i) == 4 && wear < .3f) continue;
      float left = x-.614f, right = x+.614f;
      float q[] = {left,z-.743f,left,z+.743f,right,z+.743f,right,z-.743f};
      under_face(q,6.013f+.012f*wear,abs(i)==3 ? 1 : 0,.76f+.29f*wear);
      if (abs(i) != 3) continue;
      for (int side = -1; side <= 1; side += 2) {
        float u = x+side*.49f;
        float stripe[] = {u-.036f,z-.744f,u-.036f,z+.744f,u+.036f,z+.744f,u+.036f,z-.744f};
        under_face(stripe,6.032f,2,.72f+.28f*wear);
      }
      for (int t = 0; t < 2; t++) {
        float r = .25f-.058f*t;
        float lozenge[] = {x-r,z,x,z+r*1.5f,x+r,z,x,z-r*1.5f};
        under_face(lozenge,6.031f+t*.007f,t ? 4 : 2,.78f);
      }
    }
  }
  /* A split compass rose, each point cut from two colours of stone.
   * The inner tips meet a small octagonal boss at the centre. */
  for (int k = 0; k < 5; k++) {
    float z = 334+12*k;
    for (int j = 0; j < 32; j++) {
      float angle = j*CW_TAU/32;
      float a = angle+.001f, b = angle+CW_TAU/32-.001f;
      float radii[2][5];
      for (int i = 0; i < 2; i++) {
        int edge = (j+i)%8;
        float r = edge%2 ? .54f : edge == 0 ? 1.67f : edge == 4 ? 1.31f : .91f;
        float *p = radii[i];
        p[0] = .002f, p[1] = .28f, p[2] = r, p[3] = 1.78f, p[4] = 1.86f;
      }
      for (int band = 0; band < 4; band++) {
        float *u = radii[0]+band, *v = radii[1]+band;
        float q[] = {u[0]*cw_sin(a),z+u[0]*cw_cos(a),u[1]*cw_sin(a),z+u[1]*cw_cos(a),
                     v[1]*cw_sin(b),z+v[1]*cw_cos(b),v[0]*cw_sin(b),z+v[0]*cw_cos(b)};
        int tone = band == 0 ? 4 : band == 1 ? (j%2 ? 2 : 3) : band == 2 ? 1 : 2;
        under_face(q,6.034f,tone,.72f+.23f*hash01(j,k,1321));
      }
    }
  }
}
/* Blind lancets along the retaining walls, recessed behind a stone
 * surround. The lattice is set back from the edge of the capitals. */
static void under_lancet(float x, float z, int sd) {
  const int R = RG_UNDER;
  mbuf *b = &MB[R][MT_FLAG];
  float plane = x-sd*.69f;
  int start = b->nv;
  mb_box(b,plane,8.19f,z,.09f,1.42f,1.26f,0,3.6f);
  for (int j = start; j < b->nv; j++) {
    b->c[3*j] = .04f, b->c[3*j+1] = .09f, b->c[3*j+2] = .16f;
  }
  for (int i = -1; i <= 1; i++) {
    mb_box(&MB[R][MT_IRON],plane-sd*.13f,8.21f,z+i*.65f,.052f,1.43f,.055f,0,2.1f);
    if (i) mb_box(b,plane-sd*.14f,8.2f,z+i*1.26f,.16f,1.44f,.13f,0,2.8f);
  }
  mb_box(b,plane-sd*.18f,6.82f,z,.26f,.14f,1.52f,0,2);
  mb_box(b,plane-sd*.15f,9.57f,z,.18f,.1f,1.46f,0,2);
  /* Turn a crown of voussoirs into the plane of the wall. */
  start = b->nv;
  arch_rings(b,0,0,9.68f,1.14f,1,.13f);
  for (int j = start; j < b->nv; j++) {
    float *p = b->p+3*j, *n = b->n+3*j, u = p[0], nx = n[0];
    p[0] = plane-sd*.12f+p[2], p[2] = z-u;
    n[0] = n[2], n[2] = -nx;
  }
}
/* A grated light well in the roof between two ribs. The continuous
 * collision slab above the passage still covers the iron grating. */
static void under_roof(float x, float z, bool well) {
  const int R = RG_UNDER;
  g_nodraw = well;
  box_add(R,MT_STONE,x,13.6f,z,8,.4f,3.05f,0,true);
  g_nodraw = false;
  if (!well) return;
  for (int sd = -1; sd <= 1; sd += 2) {
    mb_box(&MB[R][MT_STONE],x+sd*5,13.6f,z,3,.4f,3.05f,0,3);
    mb_box(&MB[R][MT_STONE],x,13.6f,z+sd*2.51f,2,.4f,.54f,0,3);
    mb_box(&MB[R][MT_FLAG],x+sd*2,13.2f,z,.18f,.22f,2.12f,0,3);
  }
  for (int j = -2; j <= 2; j++)
    mb_box(&MB[R][MT_IRON],x+j*.72f,13.8f,z,.054f,.11f,2.16f,0,1.5f);
  lantern(R,x,11.3f,z,.25f,.63f,1,89);
}
/* The south portal spans the last roof slab. The side piers root in
 * the banks, outside the turn from the stone pavement to the path. */
static void downs_portal(void) {
  const int R = RG_UNDER;
  mbuf *stone = &MB[R][MT_STONE], *trim = &MB[R][MT_MARBLE];
  const float x = 181.6f, z = 390.4f;
  arch_rings(stone,x,z,8.72f,4.46f,2,.75f);
  arch_rings(trim,x,z+.38f,8.72f,4.77f,1,.62f);
  for (int sd = -1; sd <= 1; sd += 2) {
    float px = x+sd*5.56f;
    box_add(R, MT_STONE, px,10.15f,z,1.04f,5.24f,1.16f,0,true);
    for (int i = 0; i < 3; i++) {
      float y = i == 0 ? 6.53f : i == 1 ? 8.65f : 15.35f;
      mb_box(trim,px,y,z,1.25f,.17f,1.3f,0,2.8f);
      mb_box(stone,px,y-.27f,z,1.35f,.14f,1.39f,0,2.2f);
    }
    for (int j = -1; j <= 1; j += 2)
      mb_box(trim,px+j*.68f,11.81f,z+1.1f,.14f,2.96f,.18f,0,2);
    for (int i = 0; i < 5; i++) {
      float size = 1.08f-.17f*i;
      mb_box(stone,px,15.76f+i*.47f,z,size,.244f,size,0,2);
    }
    mb_box(&MB[R][MT_IRON],px,18.35f,z,.16f,.56f,.16f,0,1.8f);
    mb_box(&MB[R][MT_MARBLE],px,18.96f,z,.27f,.13f,.27f,.78f,1);
  }
  mb_box(stone,x,14.36f,z-.39f,4.63f,.62f,.77f,0,3.2f);
  mb_box(trim,x,15.04f,z-.39f,4.59f,.11f,.83f,0,2.4f);
  /* The broken parapet rises towards the intact eastern pier. */
  for (int i = -5; i <= 5; i++) {
    if (i == -2 || i == -1) continue;
    float h = .17f+.46f*hash01(i,1,1952);
    mb_box(stone,x+i*.82f,15.13f+h,z-.39f,.4f,h,.48f,0,2.4f);
  }
}
static void build_under(void) {
  under_road();
  downs_portal();
  const int R = RG_UNDER;
  /* Retain the steep sides of the cutting. Stop short of the diagonal
   * entrances, where the paths cross the line of the walls. */
  for (int sd = -1; sd <= 1; sd += 2) {
    float x = 176 + sd * 7.05f, z = 360 - sd * 3;
    box_add(R, MT_STONE, x, 9.5f, z, 0.65f, 4.1f, 25, 0, true);
    for (int i = 0; i < 7; i++) under_lancet(x,340+i*6,sd);
    for (int i = 0; i < 2; i++)
      mb_box(&MB[R][MT_STONE], x, 6.36f + i*5.95f, z, 0.88f, 0.34f, 25.05f, 0, 3.1f);
  }
  /* the roof over the cutting, on pillars along its sides, lanterns between */
  for (int k = 0; k < 10; k++) {
    float z = 331 + k*6, x = cw_clampf(176+(z-360)*.16f,172,180), floor = 6;
    under_roof(x,z,k == 2 || k == 5 || k == 8);
    box_add(R, MT_STONE, x, floor + 7.1f, z, 5.55f, 0.24f, 0.52f, 0, true);
    for (int sd = -1; sd <= 1; sd += 2) {
      float px = x + sd * 5.2f;
      box_add(R, MT_STONE, px, floor + 3.6f, z, 0.55f, 4.1f, 0.55f, 0, true);
      /* The capitals cross the camera in quick succession. Keep the pale
       * marble on the arch and pick out the lower band in muted bronze. */
      mbuf *band = &MB[R][MT_MARBLE];
      int start = band->nv;
      mb_box(band, px, floor + 2.4f, z, 0.78f, 0.19f, 0.78f, 0, 2);
      for (int j = start; j < band->nv; j++) {
        band->c[3*j] = .29f, band->c[3*j+1] = .16f, band->c[3*j+2] = .085f;
      }
      for (int j = -1; j <= 1; j += 2) {
        mb_box(&MB[R][MT_FLAG],px-sd*.54f,7.31f,z+j*.39f,.155f,1.09f,.13f,0,2);
        mb_box(&MB[R][MT_IRON],px,8.4f+j*.21f,z,.72f,.044f,.72f,0,1.5f);
      }
      /* Leave the second bay open for the camera turn into the duel. */
      if (k > 0 && k != 2 && k < 9 && (k%2 ? 1 : -1) == sd) {
        /* Set the fire beside the pier, clear of the combat camera. */
        float bx = cw_clampf(px,170.95f,181.05f), bz = z+1.95f;
        prop_solid(R,"brazier",bx,bz,0,1,.46f,.02f,.4f,.94f);
        brazier_flame(R,bx,world_height(bx,bz)+.95f,bz);
        lantern(R,bx,world_height(bx,bz)+1.55f,bz,1,.39f,.10f,23);
      }
      mb_box(&MB[R][MT_STONE], px, floor + 0.2f, z, 0.74f, 0.34f, 0.74f, 0, 2);
    }
    arch_rings(&MB[R][MT_STONE], x, z, floor + 2.55f, 4.55f, 1, 0.43f);
    /* Pale reveal behind the dark rib, visible from both directions. */
    arch_rings(&MB[R][MT_MARBLE], x, z, floor+2.55f,4.83f,1,.53f);
  }
  /* Meet the player on the centre stones so the camera clears the west grille. */
  foe(K_RAIDER, R, 21, 175.4f, 356, 3.1f);
  foe_r(K_RAIDER, R, 21, 178, 372, 0.1f, R_SHIELD); /* a shield in the cutting: no room to go round */
}
/* the spire: a stone tower with a stair winding round it to the top */
#define SPIRE_STEP 0.28f
#define SPIRE_TURN 0.2618f
/* Sweep a straight masonry course into one sector of the spiral.
 * Local x points out from the axis and local z follows the climb. */
static void spiral_course(mbuf *b, float a, float y, float r, float half_width,
                          float half_height, float rise, float shade) {
  int first = b->nv;
  mb_box(b, 0, 0, 0, half_width, half_height, 1, 0, 2.4f);
  for (int j = first; j < b->nv; j++) {
    float *p = b->p + 3*j, *n = b->n + 3*j;
    float radial = r + p[0], t = p[2] * .5f;
    float angle = a + t*SPIRE_TURN, c = cw_cos(angle), s = cw_sin(angle);
    float nx = n[0], nz = n[2] - n[1]*rise/(radial*SPIRE_TURN);
    float inv = 1/sqrtf(nx*nx + n[1]*n[1] + nz*nz);
    b->uv[2*j] = (n[0] ? r*angle : p[0])/2.7f;
    b->uv[2*j+1] = (n[1] ? r*angle : y+p[1])/2.7f;
    p[0] = SPIRE_X + c*radial, p[1] += y + t*rise, p[2] = SPIRE_Z + s*radial;
    n[0] = (nx*c - nz*s)*inv, n[1] *= inv, n[2] = (nx*s + nz*c)*inv;
    b->c[3*j] = shade, b->c[3*j+1] = shade*.93f, b->c[3*j+2] = shade*.77f;
  }
}

/* A moulded arch in the local plane of a tower face. Each band shares
 * the spring line of the jambs. The dial above uses the full circle. */
static void wind_arc(mbuf *b, float x, float y, float z, float nx, float nz,
                     float inner, float outer, float depth, float crown, bool full, bool rays) {
  int steps = full ? 32 : 12;
  mb_reserve(b, steps*4, steps*6);
  for (int i = 0; i < steps; i++) {
    uint32_t base = b->nv;
    float shade = .84f + .16f*hash01(i, steps, 342);
    for (int k = 0; k < 4; k++) {
      int edge = i + (k >= 2);
      bool out = k == 1 || k == 2;
      float a = edge*(full ? CW_TAU : CW_PI)/steps, c = cw_cos(a), s = cw_sin(a);
      float r = out ? outer : inner;
      if (rays && out) r *= edge%2 ? .41f : edge%4 ? .72f : 1;
      float d = out ? crown : depth, slope = (depth-crown)/(outer-inner);
      float l = 1/sqrtf(1+slope*slope);
      int j = b->nv++;
      float *p = b->p+3*j, *n = b->n+3*j, *col = b->c+3*j;
      p[0] = x+nz*c*r+nx*d, p[1] = y+r*s, p[2] = z-nx*c*r+nz*d;
      n[0] = l*(nx+nz*c*slope), n[1] = l*s*slope, n[2] = l*(nz-nx*c*slope);
      b->uv[2*j] = .5f + c*r*.48f, b->uv[2*j+1] = .5f - s*r*.48f;
      if (b == &MB[RG_SPIRE][MT_FLAG]) {
        col[0] = 1.62f*shade, col[1] = .86f*shade, col[2] = .29f*shade;
      } else {
        col[0] = shade, col[1] = shade, col[2] = shade;
      }
    }
    uint32_t q[] = {base, base+1, base+2, base, base+2, base+3};
    memcpy(b->ix+b->ni,q,sizeof q), b->ni += 6;
  }
}

static int spire_steps;
static void build_spire(void) {
  const int R = RG_SPIRE;
  shrine(R, 190, 448, 0);
  float base = world_height(SPIRE_X, SPIRE_Z), top = base + 30;
  /* The tower keeps one body and the original walkable stair boxes. */
  g_nodraw = true;
  box_add(R, MT_STONE, SPIRE_X, (top + base - 1) / 2, SPIRE_Z, 3.0f, (top - base + 1) / 2, 3.0f, 0, true);
  g_nodraw = false;
  mb_box(&MB[R][MT_FLAG], SPIRE_X, top - 0.1f, SPIRE_Z, 3.06f, 0.1f, 3.06f, 0, 2.4f);
  /* Recessed bays between paired buttresses. The floor bands follow
   * the rise per turn of the stair rather than the village modules. */
  court_dial(R, SPIRE_X, SPIRE_Z, base, .88f, 8);
  mbuf *stone = &MB[R][MT_MARBLE], *dark = &MB[R][MT_SLATE];
  int marble_start = stone->nv;
  mbuf *brass = &MB[R][MT_FLAG], *core = &MB[R][MT_STONE];
  int core_start = core->nv;
  mb_box(&MB[R][MT_STONE], SPIRE_X, (base+top-1)/2, SPIRE_Z, 2.94f, (top-base+1)/2, 2.94f, 0, 3.35f);
  for (int j = core_start; j < core->nv; j++) {
    core->c[3*j] *= .47f, core->c[3*j+1] *= .44f, core->c[3*j+2] *= .41f;
  }
  for (int f = 0; f < 4; f++) {
    float a = f*CW_PI/2, nx = cw_sin(a), nz = cw_cos(a);
    float x = SPIRE_X + nx*2.96f, z = SPIRE_Z + nz*2.96f;
    for (int side = -1; side <= 1; side += 2) {
      for (int k = 0; k < 2; k++) {
        float d = side*(k ? 1.98f : 2.52f);
        mb_box(stone, x + d*nz, (base+top)/2, z - d*nx, k ? .12f : .25f, 15, k ? .14f : .23f, a, 3.8f);
      }
    }
    for (int t = 0; t < 5; t++) {
      float floor = base + 24*SPIRE_STEP*t;
      for (int k = -1; k <= 1; k++) {
        float d = k*.90f, h = (k ? 2.1f : 2.58f) + (t == 4 ? 0 : .72f);
        float px = x+d*nz, pz = z-d*nx;
        mb_box(dark, px, floor+h*.5f, pz, .32f, h*.5f, .055f, a, 2.6f);
        wind_arc(dark,px,floor+h,pz,nx,nz,.001f,.32f,.055f,.055f,false,false);
        /* Carry the gold tracery down the jambs to the sill. */
        int trim_start = brass->nv;
        for (int side = -1; side <= 1; side += 2) {
          float off = d + side*.268f;
          mb_box(brass,x+off*nz+nx*.073f,floor+(h+.57f)*.5f,z-off*nx+nz*.073f,
                 .021f,(h-.57f)*.5f,.017f,a,2);
        }
        for (int j = trim_start; j < brass->nv; j++) {
          brass->c[3*j] = 1.52f, brass->c[3*j+1] = .8f, brass->c[3*j+2] = .26f;
        }
        wind_arc(brass,px,floor+h,pz,nx,nz,.247f,.293f,.056f,.09f,false,false);
        wind_arc(stone,px,floor+h,pz,nx,nz,.29f,.33f,.089f,.158f,false,false);
        wind_arc(stone,px,floor+h,pz,nx,nz,.33f,.403f,.158f,.13f,false,false);
        wind_arc(stone,px,floor+h,pz,nx,nz,.403f,.424f,.13f,-.025f,false,false);
        for (int sd = -1; sd <= 1; sd += 2) {
          float off = d + sd*.34f;
          mb_box(stone, x + off*nz, floor+h*.5f, z - off*nx, .059f, h*.5f, .13f, a, 3);
        }
        for (int sd = -1; sd <= 1; sd += 2) {
          float off = d + sd*.34f;
          mb_box(stone, x+off*nz, floor+h-.06f, z-off*nx, .093f, .061f, .17f, a, 2);
        }
      }
      if (t < 4) {
        float y = floor+5.04f;
        wind_arc(dark,x,y,z,nx,nz,.001f,1.08f,.03f,.03f,true,false);
        wind_arc(stone,x,y,z,nx,nz,1.025f,1.105f,.03f,.162f,true,false);
        wind_arc(stone,x,y,z,nx,nz,1.105f,1.21f,.162f,-.03f,true,false);
        wind_arc(brass,x,y,z,nx,nz,.16f,.94f,.084f,.048f,true,true);
        wind_arc(brass,x,y,z,nx,nz,.001f,.165f,.15f,.084f,true,false);
        wind_arc(brass,x,y,z,nx,nz,.963f,1.028f,.045f,.082f,true,false);
      }
      mb_box(stone, x, floor+.22f, z, 2.99f, .21f, .24f, a, 4);
      mb_box(dark, x, floor+.5f, z, 3.035f, .07f, .28f, a, 3);
    }
  }
  for (int j = marble_start; j < stone->nv; j++) {
    /* Darker upper courses keep sunlit piers from flashing against
     * recessed windows as the camera turns on the stair. */
    float shade = 1-.64f*smooth01(base+4,base+12,stone->p[3*j+1]);
    stone->c[3*j] *= .43f*shade, stone->c[3*j+1] *= .36f*shade, stone->c[3*j+2] *= .28f*shade;
  }
  int rail_start = stone->nv;
  spire_steps = (int)((top - base) / SPIRE_STEP);
  for (int i = 0; i < spire_steps; i++) {
    float a = (float)i * SPIRE_TURN, y = base + (float)(i + 1) * SPIRE_STEP;
    float cx = SPIRE_X + cw_cos(a) * 4.25f, cz = SPIRE_Z + cw_sin(a) * 4.25f, yaw = -a;
    g_nodraw = true;
    box_add(R, MT_STONE, cx, y - 0.18f, cz, 1.35f, 0.18f, 0.62f, yaw, true);
    if (i % 2 == 0) box_add(R, MT_STONE, SPIRE_X + cw_cos(a) * 5.45f, y + 0.5f, SPIRE_Z + cw_sin(a) * 5.45f, 0.1f, 0.6f, 0.62f, yaw, true);
    g_nodraw = false;
    float wear = .64f + .28f*hash01(i, 3, 502);
    spiral_course(&MB[R][MT_FLAG], a, y-.18f, 4.25f, 1.35f, .18f, 0, wear);
    spiral_course(stone, a, y-.089f, 5.54f, .14f, .088f, 0, .85f);
    spiral_course(stone, a, y+.11f, 5.45f, .152f, .16f, SPIRE_STEP, .68f);
    spiral_course(stone, a, y+.91f, 5.45f, .16f, .08f, SPIRE_STEP, .85f);
    spiral_course(dark, a, y+1.014f, 5.45f, .184f, .025f, SPIRE_STEP, .61f);
    if (i%2 == 0) {
      float x = SPIRE_X + cw_cos(a)*5.45f, z = SPIRE_Z + cw_sin(a)*5.45f;
      mb_box(stone, x, y+.54f, z, .117f, .48f, .16f, yaw, 2.5f);
      mb_box(stone, x, y+.33f, z, .15f, .08f, .21f, yaw, 2.5f);
      mb_box(stone, x, y+.8f, z, .15f, .075f, .21f, yaw, 2.5f);
    }
  }
  /* Warmer limestone on the balustrade, especially on the outer
   * curve where the morning sun strikes several courses together. */
  for (int j = rail_start; j < stone->nv; j++) {
    stone->c[3*j] *= .52f;
    stone->c[3*j+1] *= .45f;
    stone->c[3*j+2] *= .38f;
  }
  /* the top: a parapet on three sides (the stair arrives on the fourth) */
  float la = (float)(spire_steps - 1) * SPIRE_TURN, ca = cw_cos(la), sa = cw_sin(la);
  for (int sd = 0; sd < 4; sd++) {
    float nx = sd == 0 ? 1.f : sd == 1 ? -1.f : 0, nz = sd == 2 ? 1.f : sd == 3 ? -1.f : 0;
    if (nx * ca + nz * sa > 0.7f) continue;
    box_add(R, MT_STONE, SPIRE_X + nx * 2.85f, top + 0.5f, SPIRE_Z + nz * 2.85f, nz != 0 ? 3.0f : 0.15f, 0.5f, nx != 0 ? 3.0f : 0.15f, 0, true);
  }
  court_dial(R, SPIRE_X, SPIRE_Z, top, .27f, 8);
  chest_at(R, SPIRE_X - 1.45f * ca, top, SPIRE_Z - 1.45f * sa, CW_PI / 2 - la, IT_HEART, 12);
  lantern(R, SPIRE_X, top + 2.2f, SPIRE_Z, 1, 0.8f, 0.5f, 20);
  /* The former watch house sits on the terrace, clear of the steep
   * rock shelf that used to stretch the back wall through the hillside. */
  house(R, 179, 483, 7, 5, 2.65f, 1, false);
  cottage_build(R,BOTHY);
  dress(R, 172, 484, 5), dress(R, 230.5f, 459, 6);
  lamp_post(R, 196, 448, 0.0f);
  foe(K_RAIDER, R, 22, 188, 460, 0.2f);
  foe_r(K_RAIDER, R, 22, 214, 486, 3.4f, R_SLINGER);
  foe(K_LANCER, R, 22, 182, 478, 1.4f);
  foe(K_BRUTE, R, 23, 212, 456, 2.2f);
}
static float land_slope(float x, float z);
static t3_vec3 GILLS[8];
int world_glowcaps(const t3_vec3 **out) {
  *out = GILLS;
  return (int)CW_ARRAY_LEN(GILLS);
}
static void build_wood(void) {
  const int R = RG_WOOD;
  shrine(R, 448, 322, -CW_PI / 2);
  /* Open the stone circle where the trail enters and leaves it.
   * Leave the paired mossy rocks on the outside of each bend. */
  for (int k = 0; k < 9; k++) {
    float a = (float)k / 9 * CW_TAU, x = 492 + cw_cos(a) * 9, z = 348 + cw_sin(a) * 9;
    if (k == 1) z += 5;
    if (k == 5) z -= 5;
    prop_solid(R, k % 2 ? "rock_moss_a" : "outcrop_a", x, z, a, k % 2 ? 0.8f : 0.48f, 1.45f, 0.21f, 0.78f, k % 2 ? 0.56f : 2.15f);
  }
  chest(R, 510, 362, 0, IT_CHARM, 11);
  /* Anchor each pool of warm light to the underside of a mature cap.
   * The little fruiting bodies at its foot share the same instanced tile. */
  static const float CLUMPS[][3] = {
    {416,302,1.73f}, {429,323,1.36f}, {444,313,2.12f}, {456,335,1.7f},
    {472,327,1.23f}, {479,353,2.4f}, {496,342,1.8f}, {516,361,1.92f}
  };
  _Static_assert(CW_ARRAY_LEN(GILLS) == CW_ARRAY_LEN(CLUMPS), "one emitter per glowcap clump");
  for (int i = 0; i < (int)CW_ARRAY_LEN(CLUMPS); i++) {
    float x = CLUMPS[i][0], z = CLUMPS[i][1], s = CLUMPS[i][2];
    flora_fixed(R,SP_GLOWCAP,x,z,s);
    for (int k = 0; k < 5; k++) {
      float a = i*2.3f+k*2.4f, d = 1.1f+.37f*k;
      float px = x+d*cw_cos(a), pz = z+d*cw_sin(a);
      if (land_slope(px,pz) < .62f)
        flora_fixed(R,SP_GLOWCAP,px,pz,.13f+.055f*k+.13f*hash01(i,k,881));
    }
    GILLS[i] = (t3_vec3){ x, world_height(x,z)+s*2.48f, z };
    /* A taller cap puts its gills farther above the plants. Scale
     * intensity with height squared to hold the pool at its roots. */
    lantern(R,x,GILLS[i].y,z,1,.42f,.15f,26*s*s);
  }
  foe(K_RAIDER, R, 24, 470, 330, 1.0f);
  foe_r(K_RAIDER, R, 24, 482, 346, 2.0f, R_SHIELD);
  foe(K_RAIDER, R, 25, 500, 320, 3.0f);
  foe_r(K_RAIDER, R, 25, 462, 362, 4.0f, R_SLINGER);
  foe(K_LANCER, R, 26, 520, 350, 2.4f);
  foe(K_LANCER, R, 26, 506, 376, 2.0f);
  foe(K_BRUTE, R, 27, 530, 334, 3.4f);
}
static void route_spire(bool up) {
  /* the stair round the spire, a point every second step's turn (30 degrees), at the stair's outer half */
  for (int k = 0; k <= spire_steps / 2; k++) {
    int i = up ? k * 2 : spire_steps - 1 - k * 2;
    if (i < 0) i = 0;
    float a = (float)i * SPIRE_TURN;
    route(SPIRE_X + cw_cos(a) * 4.78f, SPIRE_Z + cw_sin(a) * 4.78f, RA_GO, -1, -1);
  }
}
static void build_route(void) {
  /* the autopilot's way through the game, in order: rest, the canyon, the maul, the Thornwarden, the passage, the
   * marsh, the Tidecaller, the charm, the glowcap wood, the switchbacks to the heights, the cliff path and its bridge
   * back to the canyon, the hollow's cellar, the underway, the spire's stair, back, the gate, the keep, the Ember King */
  route(160, 282, RA_REST, world_shrine_obj(0), -1);
  route(160, 252, RA_GO, -1, -1);
  route(160, 214, RA_GO, -1, -1);
  route(160, 176, RA_GO, -1, -1);
  route(150, 165, RA_REST, world_shrine_obj(1), -1);
  route(165, 140, RA_GO, -1, -1);
  route(181, 125, RA_GO, -1, -1);
  route(200, 108, RA_GO, -1, -1);
  route(209, 103, RA_USE, -1, 3);
  route(181, 125, RA_GO, -1, -1);
  route(160, 108, RA_GO, -1, -1);
  route(160, 86, RA_GO, -1, -1);
  route(160, 72, RA_FIGHT, -1, 100 + K_THORN);
  route(160, 72, RA_GO, -1, -1);
  route(160, 104, RA_GO, -1, -1);
  route(190, 135, RA_GO, -1, -1);
  route(212.2f, 137.4f, RA_HIT, -1, 5);
  route(228, 139, RA_GO, -1, -1);
  route(248, 145, RA_REST, world_shrine_obj(2), -1);
  route(256, 175, RA_GO, -1, -1);
  route(268, 225, RA_GO, -1, -1);
  route(272, 248, RA_GO, -1, -1);
  route(276, 270, RA_FIGHT, -1, 100 + K_TIDE);
  route(276, 270, RA_GO, -1, -1);
  route(300, 188, RA_GO, -1, 6);
  /* the glowcap wood */
  route(306, 246, RA_GO, -1, -1);
  route(360, 282, RA_GO, -1, -1);
  route(404, 304, RA_GO, -1, -1);
  route(445, 322, RA_REST, world_shrine_obj(6), -1);
  route(508, 360, RA_USE, -1, 11);
  route(404, 304, RA_GO, -1, -1);
  route(360, 282, RA_GO, -1, -1);
  route(306, 246, RA_GO, -1, -1);
  /* up the switchbacks to the heights */
  route(304, 168, RA_GO, -1, -1);
  route(336, 150, RA_GO, -1, -1);
  route(316, 126, RA_GO, -1, -1);
  route(352, 108, RA_GO, -1, -1);
  route(378, 118, RA_GO, -1, -1);
  route(418, 131, RA_REST, world_shrine_obj(4), -1);
  route(453, 102, RA_USE, -1, 10);
  /* the cliff path, the bridge, down to the Thornwarden's ring */
  route(376, 98, RA_GO, -1, -1);
  route(300, 70, RA_GO, -1, -1);
  route(270, 70, RA_GO, -1, -1);
  route(240, 70, RA_GO, -1, -1);
  route(214, 68, RA_GO, -1, -1);
  route(181, 70, RA_GO, -1, -1);
  route(160, 104, RA_GO, -1, -1);
  route(160, 176, RA_GO, -1, -1);
  route(160, 214, RA_GO, -1, -1);
  route(160, 252, RA_GO, -1, -1);
  /* the hollow's cellar */
  route(140, 240, RA_GO, -1, -1);
  route(129, 234, RA_HIT, -1, 1);
  route(123, 234, RA_GO, -1, 2);
  route(129.5f, 235, RA_GO, -1, -1);
  /* the underway and the spire */
  route(160, 262, RA_GO, -1, -1);
  route(160, 300, RA_GO, -1, -1);
  route(168, 326, RA_GO, -1, -1);
  route(176, 360, RA_GO, -1, -1);
  route(184, 394, RA_GO, -1, -1);
  route(192, 420, RA_GO, -1, -1);
  /* Approach the east side of the shrine, then leave towards the
   * stair without crossing the posts on its platform. */
  route(192.3f, 447.6f, RA_REST, world_shrine_obj(5), -1);
  route_spire(true);
  route(SPIRE_X, SPIRE_Z, RA_USE, -1, 12);
  route_spire(false);
  route(192, 420, RA_GO, -1, -1);
  route(184, 394, RA_GO, -1, -1);
  route(168, 326, RA_GO, -1, -1);
  route(160, 300, RA_GO, -1, -1);
  /* Round the south-west corner of the mill before turning towards the gate. */
  route(133, 261, RA_GO, -1, -1);
  /* the gate, the keep */
  route(116, 239, RA_GO, -1, -1);
  route(108, 237, RA_USE, -1, 9);
  route(96, 232, RA_GO, -1, -1);
  route(80, 214, RA_GO, -1, -1);
  route(60, 209, RA_REST, world_shrine_obj(3), -1);
  route(63, 190, RA_GO, -1, -1);
  route(60, 160, RA_GO, -1, -1);
  route(58, 128, RA_GO, -1, -1);
  route(55, 108, RA_FIGHT, -1, 100 + K_EMBER);
}

/* the stones' density maps: none at the brink of a drop (the engine keeps a stone by the ground's slope where it
 * stands, so one at the top of a cliff stood half over the edge, stuck on the face). Grey PNGs over the whole terrain
 * (2 m a texel), 0 where the ground within 3 m of the texel is steeper than 35 degrees, from the terrain's tables
 * (land()); the second, the canyon floor's second layer of stones, 0 outside the canyon too. Made at each start and
 * written to the project's memory layer (cw_vfs_write) before the game first reads the terrain; the scene's Stones and
 * CanyonStones layers name these paths and build their stones from them when they appear (cartwheel-engine 0.77.0).
 * The stones command reports whether both layers read them back (tests/emberthrone-stones.mjs fails when not). */
#define STONES_MAP_PATH "world/stones_density.png"
#define CANYON_STONES_MAP_PATH "world/canyon_stones_density.png"
static uint32_t png_crc(const uint8_t *p, size_t n, uint32_t c) {
  static uint32_t T[256];
  if (!T[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; T[i] = k; }
  c = ~c;
  for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
  return ~c;
}
static uint8_t *png_chunk(uint8_t *o, const char *type, const uint8_t *data, uint32_t n) {
  o[0] = (uint8_t)(n >> 24), o[1] = (uint8_t)(n >> 16), o[2] = (uint8_t)(n >> 8), o[3] = (uint8_t)n;
  memcpy(o + 4, type, 4);
  if (n) memcpy(o + 8, data, n);
  uint32_t c = png_crc(o + 4, n + 4, 0);
  o[8 + n] = (uint8_t)(c >> 24), o[9 + n] = (uint8_t)(c >> 16), o[10 + n] = (uint8_t)(c >> 8), o[11 + n] = (uint8_t)c;
  return o + 12 + n;
}
/* a grey R x R PNG of raw rows (each led by its filter byte, 0), zlib in stored blocks: malloc'd, its length in *len */
static uint8_t *grey_png(const uint8_t *raw, int R, size_t *len) {
  size_t n = (size_t)R * (R + 1), nb = (n + 65534) / 65535;
  uint8_t *z = (uint8_t *)malloc(2 + n + nb * 5 + 4), *q = z;
  *q++ = 0x78, *q++ = 0x01;
  uint32_t s1 = 1, s2 = 0;
  for (size_t at = 0; at < n;) {
    uint32_t l = (uint32_t)(n - at < 65535 ? n - at : 65535);
    *q++ = at + l == n ? 1 : 0;
    *q++ = (uint8_t)l, *q++ = (uint8_t)(l >> 8), *q++ = (uint8_t)~l, *q++ = (uint8_t)(~l >> 8);
    memcpy(q, raw + at, l), q += l;
    for (uint32_t k = 0; k < l; k++) s1 = (s1 + raw[at + k]) % 65521, s2 = (s2 + s1) % 65521;
    at += l;
  }
  uint32_t ad = (s2 << 16) | s1;
  *q++ = (uint8_t)(ad >> 24), *q++ = (uint8_t)(ad >> 16), *q++ = (uint8_t)(ad >> 8), *q++ = (uint8_t)ad;
  uint32_t zn = (uint32_t)(q - z);
  uint8_t *png = (uint8_t *)malloc(8 + 25 + 12 + zn + 12), *o = png;
  static const uint8_t SIG[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
  memcpy(o, SIG, 8), o += 8;
  uint8_t ih[13] = { 0, 0, (uint8_t)(R >> 8), (uint8_t)(R & 255), 0, 0, (uint8_t)(R >> 8), (uint8_t)(R & 255), 8, 0, 0, 0, 0 };
  o = png_chunk(o, "IHDR", ih, 13);
  o = png_chunk(o, "IDAT", z, zn);
  o = png_chunk(o, "IEND", NULL, 0);
  free(z);
  *len = (size_t)(o - png);
  return png;
}
/* a map written to the project layer for the scatter layer that names it; true when it reads back the same and the layer
 * names it */
static bool density_map_write(const char *node, const char *path, const uint8_t *raw, int R) {
  size_t pn = 0, have = 0;
  uint8_t *png = grey_png(raw, R, &pn);
  if (!cw_vfs_write(path, png, pn)) cw_error("emberthrone: cannot write %s", path);
  void *back = cw_vfs_read(path, &have);
  cw_node n = cw_node_get(W_root, node);
  cw_value v;
  bool ok = back && have == pn && !memcmp(back, png, pn) && n.id && cw_node_get_prop(n, "density_map", &v) && v.s && !strcmp(v.s, path);
  free(back), free(png);
  if (!ok) cw_error("emberthrone: %s does not read the density map at %s", node, path);
  return ok;
}
/* the stones' density map's rows (cw_parallel_for: each row reads the analytic land only and writes its own texels and
 * counts, the same bits on any thread) */
enum { STONES_R = WORLD_N / 2 };
static uint8_t STONES_RAW[STONES_R * (STONES_R + 1)], STONES_CANYON[STONES_R * (STONES_R + 1)];
static int STONES_KEPT[STONES_R][2];
static void stones_rows(int j0, int j1, int worker, void *ctx) {
  (void)worker, (void)ctx;
  enum { R = STONES_R };
  uint8_t *raw = STONES_RAW, *canyon = STONES_CANYON;
  for (int j = j0; j < j1; j++) {
    int kept = 0, kept_canyon = 0;
    raw[j * (R + 1)] = canyon[j * (R + 1)] = 0; /* the row's filter: none */
    for (int i = 0; i < R; i++) {
      float cx = (float)i * 2 + 1, cz = (float)j * 2 + 1, H[6][6], step = 0;
      for (int b = 0; b < 6; b++)
        for (int a = 0; a < 6; a++) H[b][a] = land(cx + ((float)a - 2.5f) * 1.2f, cz + ((float)b - 2.5f) * 1.2f, NULL, NULL);
      for (int b = 0; b < 6; b++)
        for (int a = 0; a < 5; a++) step = fmaxf(step, fmaxf(fabsf(H[b][a + 1] - H[b][a]), fabsf(H[a + 1][b] - H[a][b])));
      int rg = -1;
      land(cx, cz, NULL, &rg);
      uint8_t v = step > 0.85f ? 0 : 255; /* a rise of 0.85 m in 1.2 m (35 degrees) within 3 m */
      /* Leave the walk from the terrace ramp to the chest clear on
       * both stone layers, including the return along the lower lip. */
      if (dist2(cx,cz,202,105) < 11*11) v = 0;
      /* Keep the narrow turn between the beacon and the cliff clear. */
      if (dist2(cx,cz,375,97) < 5*5) v = 0;
      raw[j * (R + 1) + 1 + i] = v, kept += v != 0;
      canyon[j * (R + 1) + 1 + i] = rg == RG_CANYON ? v : 0, kept_canyon += rg == RG_CANYON && v;
    }
    STONES_KEPT[j][0] = kept, STONES_KEPT[j][1] = kept_canyon;
  }
}
static void stones_band(int j0, int j1, int worker, void *ctx) { stones_rows(*(const int *)ctx + j0, *(const int *)ctx + j1, worker, NULL); }
/* a band of rows a call, then the maps written; true when done (the load's first call: its threads are still starting) */
static bool stones_density_map(void) {
  enum { R = STONES_R, BAND = 64 };
  static int row;
  if (row > R) return true;
  if (row < R) {
    const int n = CW_MIN(BAND, R - row);
    cw_parallel_for(n, 4, stones_band, &row);
    row += n;
    return false;
  }
  row = R + 1;
  uint8_t *raw = STONES_RAW, *canyon = STONES_CANYON;
  int kept = 0, kept_canyon = 0;
  for (int j = 0; j < R; j++) kept += STONES_KEPT[j][0], kept_canyon += STONES_KEPT[j][1];
  /* ADV_PROBE_NOSTONESMAP (tests/emberthrone-stones.mjs's control): the Stones layer's map never written */
  bool a = !getenv("ADV_PROBE_NOSTONESMAP") && density_map_write("World/Terrain/Stones", STONES_MAP_PATH, raw, R), b = density_map_write("World/Terrain/CanyonStones", CANYON_STONES_MAP_PATH, canyon, R);
  STONES_MAP_CURRENT = a && b;
  cw_info("emberthrone: stones' density map, %d of %d texels kept (the canyon floor's second layer %d)", kept, R * R, kept_canyon);
  return true;
}
static void build_flora(void);
static void attach_flora(void);
static void build_sky(cw_node world);
static bool place_cliffs_step(void);
static bool build_cliffs_batch(void);
static void cliffs_drop(void);
static void cliffs_drop_kind(bool rocks, bool ledges);
static void build_ranges(cw_node world);
static void build_landmarks(cw_node world);
static void foliage_maps(void);
int world_cliff_check(float *worst);
/* the meadow's grass layer drawn with another mesh (the probes below). A new layer takes the old one's place (made
 * when cartwheel-engine before 0.85 left a mesh set on a live layer undrawn; kept so the probes read as they did):
 * every property copied, the mesh set, in the same place among the terrain's children (the layer slot the old one
 * frees, so the stones and pebbles keep theirs), under the old one's name (the same placement seed and paths). The mesh
 * it already draws needs no new layer; an empty mesh is the built-in shape. */
static cw_node grass_with_mesh(cw_node g, const char *mesh) {
  cw_value cur;
  if (cw_node_get_prop(g, "mesh", &cur) && !strcmp(cur.s ? cur.s : "", mesh)) return g;
  cw_node parent = cw_node_parent(g), n = cw_node_new("TerrainScatter3D", "GrassProbe");
  const cw_prop *props[128];
  int np = cw_node_props(g, props, NULL, 128);
  for (int i = 0; i < np; i++) {
    cw_value v;
    if (strcmp(props[i]->name, "mesh") && strcmp(props[i]->name, "name") && cw_node_get_prop(g, props[i]->name, &v)) cw_node_set(n, props[i]->name, v);
  }
  cw_node_set(n, "mesh", cw_val_string(mesh));
  int at = cw_node_index(g);
  char nm[32];
  snprintf(nm, sizeof nm, "%s", cw_node_name(g));
  cw_node_free(g);
  cw_node_add_child_at(parent, n, at);
  cw_node_set_name(n, nm); /* (the old one's name: the same placement seed, the same paths) */
  return n;
}

/* The world is built in stages, one a call (world_build_step), so the loading screen draws between them: built in one
 * call it held a frame for half a minute on a slow machine with the bar at 0%, a picture no different from a locked up
 * game. Each stage is a profiler scope (world.*). */
static void wb_setup(cw_tree *tree) {
  W_tree = tree;
  W_root = cw_tree_root(tree);
  W_haze = cw_node_get(W_root, "World/Haze");
  /* The WebGPU fog jitter produces a bright horizontal band once
   * per 16 samples over the court. Sample the centres of the fog
   * cells on that backend. Keep the volume, shadows and scene TAA. */
  if (cw_gpu_backend() == CW_GPU_WEBGPU)
    cw_node_set(W_haze, "volumetric_temporal", cw_val_float(0));
  W_env = cw_node_get(W_root, "World/Env"), W_sun = cw_node_get(W_root, "World/Sun"), W_sky = cw_node_get(W_root, "World/Sky");
  W_post = cw_node_get(W_root, "World/Post");
  /* Reuse the sorted draw list on the default camera layer for depth. WebGPU saves
   * a second traversal. GL is cheaper on the GPU with separate passes. */
  if (cw_gpu_backend() == CW_GPU_WEBGPU)
    cw_node_set(W_post, "depth_prepass_layers", cw_val_int(1));
  { CW_PROFILE_SCOPE("world.terrain_of"); W_terrain = cw_terrain_of(cw_node_get(W_root, "World/Terrain")); }
  { CW_PROFILE_SCOPE("world.physics"); W_phys = cw_physics3d_world(tree); }
  W_hash = 2166136261u;
  if (W_terrain) { CW_PROFILE_SCOPE("world.shape"); shape_land(); }
}
static void wb_regions(void) {
  paint_land();
  cw_node world = cw_node_get(W_root, "World");
  for (int r = 0; r < RG_COUNT; r++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Region%d", r);
    W_region_node[r] = cw_node_new("Node3D", nm);
    cw_node_add_child(world, W_region_node[r]);
  }
  g_nobj = g_nfoe = g_nroute = nbox = nprop = nrock = nshrine = nfixed = nkb = 0;
}
/* the parts, in the order they were always built (each adds to the shared counts and the merged buffers) */
enum { WB_PARTS = 15, WB_FLORA = 9 };
static void wb_part(int i) {
  static const char *const NAME[WB_PARTS] = { "world.meadow", "world.canyon", "world.marsh", "world.keep", "world.heights", "world.under", "world.spire",
                                               "world.wood", "world.route", "world.flora", "world.kit", "world.ranges", "world.sky", "world.scatter", "world.foliage" };
  CW_PROFILE_SCOPE(NAME[i]);
  cw_node world = cw_node_get(W_root, "World");
  switch (i) {
  case 0: build_meadow(); break;
  case 1: build_canyon(); break;
  case 2: build_marsh(); break;
  case 3: build_keep(); break;
  case 4: build_heights(); break;
  case 5: build_under(); break;
  case 6: build_spire(); break;
  case 7: build_wood(); break;
  case 8: build_route(); break;
  case WB_FLORA: build_flora(); break;
  case 10: build_kit(); break;
  case 11: build_ranges(world), build_landmarks(world); break;
  case 12: build_sky(world); break;
  case 13: scatter_bodies(); break;
  case 14:
    foliage_maps();
    { static bool reg; if (!reg) cw_debug_command("moss", "moss: points deep in the meadow's moss and grass (tests/emberthrone-moss.mjs)", cmd_moss), reg = !reg; }
    { static bool reg; if (!reg) cw_debug_command("water", "water: the marsh water as last drawn (surfaces, flat normal maps)", cmd_water), reg = true; }
    { static bool reg; if (!reg) cw_debug_command("still", "still | still keep <0|1> | still obj <i> <0|1> | still raw <i>: the regions' kept world matrices (tests/emberthrone-still.mjs)", cmd_still), reg = true; }
    { static bool reg; if (!reg) cw_debug_command("stones", "stones: how the scattered stones' bodies fit their rock (tests/emberthrone-stones.mjs)", cmd_stones), reg = true; }
    break;
  }
}
/* the merged buildings: one mesh per region and material */
static void wb_merge(int r) {
  {
    for (int m = 0; m < MT_COUNT; m++) {
      mbuf *b = &MB[r][m];
      if (!b->ni) continue;
      t3_geometry *g = t3_geometry_new();
      t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b->p, b->nv, 3));
      t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b->n, b->nv, 3));
      t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, b->uv, b->nv, 2));
      t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b->c, b->nv, 3));
      t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b->ix, b->ni, 1));
      /* Keep the fine masonry relief quieter than the doorways and actors. */
      t3_material *mat = world_material_vc(m);
      if (r == RG_KEEP && (m == MT_STONE_RED || m == MT_FLAG)) {
        mat = t3_material_clone(mat);
        float relief = m == MT_STONE_RED ? .36f : .52f;
        mat->normal_scale = (t3_vec2){relief, relief};
        mat->ao_map_intensity = .63f;
      }
      t3_mesh *mesh = t3_mesh_new(g, mat);
      if (mat != MAT_VC[m]) t3_release(mat);
      mesh->base.cast_shadow = true, mesh->base.receive_shadow = true;
      char nm[24];
      snprintf(nm, sizeof nm, "Build%d_%d", r, m);
      cw_node n = cw_node_new("MeshInstance3D", nm);
      cw_node_add_child(W_region_node[r], n);
      cw_mesh3d_set_procedural(n, mesh);
      t3_release(mesh), t3_release(g);
      free(b->p), free(b->n), free(b->uv), free(b->c), free(b->ix);
      memset(b, 0, sizeof *b);
    }
  }
}
/* faces laid flush on others (a trim on a wall, a step on a floor, a chest's lid on its body, the props' own parts)
 * layered 1 cm apart, past what the depth buffer tells apart from across a region: no surface fights another for the
 * depth test (games/common/coplanar.h). It is the world's longest part (seconds a region, half a minute in all on a
 * slow machine), so it runs on a worker (cw_job_background), the regions one after another as before (the same
 * result), while the main thread goes on drawing the loading screen; nothing else touches the world until it is done. */
static int wb_moved;
static bool wb_record, wb_hash; /* development: COPLANAR_RECORD=1, COPLANAR_HASH=1 */
static double wb_cop_ms;
static t3_object *wb_cop_root[RG_COUNT];
static volatile int wb_cop_done; /* regions separated so far (the bar) */
static cw_job *wb_cop_job;
/* what the separation does to this world, kept in the cart (assets/world/coplanar.bin, tools/bake-coplanar.mjs writes it):
 * the search took 15 s of a 25 s load, for the same 2,500 corners every time. The records carry a hash of the world
 * they were made from; a region that is not the recorded one is searched as before. */
#define COP_BAKE_PATH "world/coplanar.bin"
static int32_t wb_cop_baked;                /* regions laid apart from the record (level.coplanar_baked) */
static int32_t wb_cop_hash;                 /* the regions as the separation left them (level.coplanar_hash) */
static uint32_t *wb_rec;                    /* COPLANAR_RECORD=1: the records made (the debug command coplanar_record) */
static int wb_nrec;
static uint32_t *wb_bake; /* the file */
static size_t wb_bake_len;
static void cmd_coplanar_record(int argc, const char **argv, cw_reply *r) { /* coplanar_record <from> <n>: words in hex */
  const int from = argc > 1 ? atoi(argv[1]) : 0, n = argc > 2 ? atoi(argv[2]) : 0;
  cw_reply_printf(r, "{\"words\":%d,\"hex\":\"", wb_nrec);
  for (int i = from; i >= 0 && i < wb_nrec && i < from + n; i++) cw_reply_printf(r, "%08x", wb_rec[i]);
  cw_reply_printf(r, "\"}");
}
static void wb_coplanar_job(void *ctx) {
  (void)ctx;
  for (int r = 0; r < RG_COUNT; r++) {
    int moved = wb_bake ? cop_separate_baked(wb_cop_root[r], 0.01f, wb_bake, (int)(wb_bake_len / 4)) : -1;
    if (moved >= 0) wb_cop_baked++;
    else if (wb_record) {
      uint32_t *w;
      int n;
      moved = cop_record(wb_cop_root[r], 0.01f, &w, &n);
      wb_rec = realloc(wb_rec, sizeof *w * (size_t)(wb_nrec + n));
      if (!wb_rec) abort();
      memcpy(wb_rec + wb_nrec, w, sizeof *w * (size_t)n), wb_nrec += n;
      free(w);
    } else moved = cop_separate(wb_cop_root[r], 0.01f, NULL); /* (no count of the pairs left: a whole scan again, seconds a region, for a log line) */
    wb_moved += moved;
    wb_cop_ms += cop_last_ms;
    if (wb_hash) { const uint64_t h = cop_tree_hash(wb_cop_root[r], 0.01f); wb_cop_hash = (int32_t)((uint32_t)wb_cop_hash * 16777619u ^ (uint32_t)(h ^ h >> 32)); }
    __atomic_store_n(&wb_cop_done, r + 1, __ATOMIC_RELEASE);
  }
}
/* true once every region is separated; *regions: how many are */
static bool wb_coplanar(bool wait, int *regions) {
  if (!wb_cop_job) {
    for (int r = 0; r < RG_COUNT; r++) wb_cop_root[r] = cw_node3d_object(W_region_node[r]);
    if (!getenv("COPLANAR_RECORD")) wb_bake = cw_vfs_read(COP_BAKE_PATH, &wb_bake_len); /* (files on the main thread) */
    wb_record = getenv("COPLANAR_RECORD") != NULL, wb_hash = getenv("COPLANAR_HASH") != NULL;
    cw_debug_i32("level.coplanar_baked", &wb_cop_baked), cw_debug_i32("level.coplanar_hash", &wb_cop_hash);
    if (wb_record) cw_debug_command("coplanar_record", "coplanar_record <from> <n>: the separation's records, words in hex (tools/bake-coplanar.mjs)", cmd_coplanar_record);
    wb_cop_job = cw_job_background(wb_coplanar_job, NULL);
  }
  if (!wait && !cw_job_done(wb_cop_job)) {
    *regions = __atomic_load_n(&wb_cop_done, __ATOMIC_ACQUIRE);
    return false;
  }
  cw_job_wait(wb_cop_job); /* (done: returns at once; waited for: runs it here) */
  wb_cop_job = NULL;
  free(wb_bake), wb_bake = NULL;
  *regions = RG_COUNT;
  cw_info("emberthrone: %d vertices moved off shared planes in %.0f ms, %d of %d regions as baked", wb_moved, wb_cop_ms, (int)wb_cop_baked, RG_COUNT);
  return true;
}
static void wb_finish(void);
/* stages: setup, the regions (the land painted and shaped), the parts, a merge and a coplanar pass a region, the cliffs, the rest */
enum { WB_MERGE = 2 + WB_PARTS, WB_COP = WB_MERGE + RG_COUNT, WB_CLIFFS = WB_COP + RG_COUNT, WB_BATCH = WB_CLIFFS + 1, WB_FINISH = WB_BATCH + 1, WB_STAGES = WB_FINISH + 1 };
static int WB_stage;
static bool wb_wait; /* world_build: every stage in this call, the coplanar job waited for */
bool world_build_step(cw_tree *tree, int *done, int *total) {
  int s = WB_stage;
  if (s >= WB_COP && s < WB_CLIFFS) { /* the coplanar regions, on the worker: the bar follows them */
    int regions = 0;
    bool fin = wb_coplanar(wb_wait, &regions);
    WB_stage = fin ? WB_CLIFFS : WB_COP + regions;
    *done = WB_stage, *total = WB_STAGES;
    return false;
  }
  if (s == 0) {
    CW_PROFILE_SCOPE("world.setup");
    static bool stones;
    if (!stones) { /* (calls of its own) */
      W_root = cw_tree_root(tree);
      { CW_PROFILE_SCOPE("world.stones_map"); stones = stones_density_map(); }
      *done = WB_stage, *total = WB_STAGES;
      return false;
    }
    wb_setup(tree);
    if (!W_terrain) { cw_error("emberthrone: no terrain"); *done = *total = WB_STAGES; return true; }
  } else if (s == 1) {
    CW_PROFILE_SCOPE("world.regions");
    wb_regions();
  } else if (s < WB_MERGE) {
    CW_PROFILE_SCOPE("world.part");
    /* the files a part would load all in one call, one a call before it: the materials' textures and the meadow's models,
     * the trees */
    static const char *const FIRST[] = { "shrine", "barrel", "crate", "sacks", "cart", "lantern_post", "rock" };
    static int pre, trees, requested;
    /* The two large kits take longer to decode than a loading frame.
     * Start each on a separate frame and overlap the terrain materials.
     * Immediate builds cannot yield to a future resource update. */
    extern bool g_build_now;
    static const char *const KITS[] = { "village", "cliffs" };
    static int kits[CW_ARRAY_LEN(KITS)];
    if (requested < (int)CW_ARRAY_LEN(KITS)) {
      kits[requested] = prop_request(KITS[requested], !wb_wait && !g_build_now && !cw_is_deterministic_run());
      requested++;
      *done = WB_stage, *total = WB_STAGES;
      return false;
    }
    if (pre < MT_COUNT + (int)CW_ARRAY_LEN(FIRST) || (s == 2 + WB_FLORA && trees < SP_COUNT)) {
      if (pre < MT_COUNT) world_material(pre++, 1);
      else if (pre < MT_COUNT + (int)CW_ARRAY_LEN(FIRST)) prop_res(FIRST[pre++ - MT_COUNT]);
      else prop_res(SP_FILE[trees++]);
      *done = WB_stage, *total = WB_STAGES;
      return false;
    }
    if (s == 2) {
      for (int i = 0; i < requested; i++) {
        if (kits[i] < 0 || cw_res_get_state(PROP_RES[kits[i]]) != CW_RES_STATE_LOADING) continue;
        if (wb_wait || g_build_now || cw_is_deterministic_run()) cw_res_wait(PROP_RES[kits[i]]);
        else { *done = WB_stage, *total = WB_STAGES; return false; }
      }
    }
    wb_part(s - 2);
  } else if (s < WB_COP) {
    CW_PROFILE_SCOPE("world.merge");
    wb_merge(s - WB_MERGE);
    if (s == WB_COP - 1) for (int i = 0; i < g_nobj; i++) world_obj_state(i, false);
  }
  /* the cliffs' rocks and ledge plants after: thousands of the kit's rocks at random sizes, leans and turns share no plane
   * (and the separation's pairing of every instance against the next would take minutes) */
  else if (s == WB_CLIFFS) { /* the rocks placed some rows a call, then batched */
    CW_PROFILE_SCOPE("world.cliffs");
    if (!place_cliffs_step()) {
      *done = WB_stage, *total = WB_STAGES;
      return false;
    }
    for (int i = 0; i < nrock; i++) cw_node_add_child(W_region_node[rock_region[i]], rock_nodes[i]);
    attach_flora();
  } else if (s == WB_BATCH) {
    if (!build_cliffs_batch()) {
      *done = WB_stage, *total = WB_STAGES;
      return false;
    }
  } else {
    CW_PROFILE_SCOPE("world.finish");
    wb_finish();
  }
  WB_stage = s + 1;
  *done = WB_stage, *total = WB_STAGES;
  return WB_stage >= WB_STAGES;
}
void world_build(cw_tree *tree) {
  int d, t;
  wb_wait = true;
  while (!world_build_step(tree, &d, &t)) {}
  wb_wait = false;
}
static void wb_finish(void) {
  g_world_paged = (1 << RG_COUNT) - 1;
  /* perf probes (development, native): what each part of the picture costs */
  if (getenv("ADV_PROBE_NOGRASS")) cw_node_free(cw_node_get(W_root, "World/Terrain/Grass")), cw_node_free(cw_node_get(W_root, "World/Terrain/Turf"));
  /* the meadow without its short turf (0.60.0 had none: the old sides of the grass checks) */
  if (getenv("ADV_PROBE_OLDTUFTS") || getenv("ADV_PROBE_NOTURF")) cw_node_free(cw_node_get(W_root, "World/Terrain/Turf"));
  /* the grass as 0.51.0 drew it (the game's own tuft mesh, shrinking away, no wind): the old side of the tuft checks */
  if (getenv("ADV_PROBE_OLDTUFTS")) {
    cw_node g = cw_node_get(W_root, "World/Terrain/Grass");
    g = grass_with_mesh(g, "models/grass_tuft.glb"), cw_node_set(g, "density", cw_val_float(2)), cw_node_set(g, "scale_min", cw_val_float(0.7f));
    cw_node_set(g, "scale_max", cw_val_float(1.35f)), cw_node_set(g, "visible_range", cw_val_float(15)), cw_node_set(g, "fade", cw_val_float(10));
    cw_node_set(g, "lod_distance", cw_val_float(8)), cw_node_set(g, "fade_mode", cw_val_enum("SHRINK")), cw_node_set(g, "wind_strength", cw_val_float(0));
    cw_node_set(g, "smooth_alpha", cw_val_bool(false)), cw_node_set(g, "two_sided_lighting", cw_val_bool(false)), cw_node_set(g, "tint_jitter", cw_val_float(0));
    cw_node_set(g, "root_from_terrain", cw_val_bool(false)), cw_node_set(g, "bend", cw_val_float(0)), cw_node_set(g, "shadow_at_root", cw_val_bool(false)); /* (0.51.0 grass never bent) */
  }
  /* the foliage cards without smoothed alpha edges, as before 0.77.0 (their side of a timing pair) */
  if (getenv("ADV_PROBE_FOLIAGE_HARD")) {
    static const char *const FOL[] = { "PathGrass", "PathWisps", "PathFlowers", "Bushes", "FlowerBushes", "Ferns", "FieldFlowers", "FieldGrass", "Reeds" };
    char path[64];
    for (int i = 0; i < (int)CW_ARRAY_LEN(FOL); i++)
      snprintf(path, sizeof path, "World/Terrain/%s", FOL[i]), cw_node_set(cw_node_get(W_root, path), "smooth_alpha", cw_val_bool(false));
  }
  /* the grass with no wind, or shrinking away as before (the walk check's parts, measured one at a time) */
  if (getenv("ADV_PROBE_GRASSNOWIND")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "wind_strength", cw_val_float(0));
  if (getenv("ADV_PROBE_BLADESHADOW")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "shadow_at_root", cw_val_bool(false)); /* (the control: a shadow sample per blade) */
  if (getenv("ADV_PROBE_NOBEND")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "bend", cw_val_float(0)); /* (the control: grass that never bends) */
  if (getenv("ADV_PROBE_SOFTEN")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "shadow_soften", cw_val_float((float)atof(getenv("ADV_PROBE_SOFTEN")))); /* (looking at shadow_soften) */
  if (getenv("ADV_PROBE_GRASSSHRINK")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "fade_mode", cw_val_enum("SHRINK"));
  /* the grass cut off hard at a short range (no fade, no cross-fade): the control the walk check's pop measure must catch */
  if (getenv("ADV_PROBE_GRASSPOP")) {
    cw_node g = cw_node_get(W_root, "World/Terrain/Grass");
    cw_node_set(g, "fade_mode", cw_val_enum("SHRINK")), cw_node_set(g, "fade", cw_val_float(0)), cw_node_set(g, "lod_blend", cw_val_float(0)), cw_node_set(g, "visible_range", cw_val_float(9));
  }
  if (getenv("ADV_PROBE_NOFOLIAGE")) { const char *n[8] = { "PathGrass", "PathWisps", "PathFlowers", "Bushes", "FlowerBushes", "Ferns", "FieldFlowers", "FieldGrass" }; for (int i = 0; i < 8; i++) { char p[48]; snprintf(p, sizeof p, "World/Terrain/%s", n[i]); cw_node_free(cw_node_get(W_root, p)); } cw_node_free(cw_node_get(W_root, "World/Terrain/Reeds")); cliffs_drop(); } /* (the foliage layers, the reeds and the cliffs' rocks and ledge plants out: random sizes and turns, no shared planes) */
  if (getenv("ADV_PROBE_DROP")) { char buf[256]; snprintf(buf, sizeof buf, "%s", getenv("ADV_PROBE_DROP")); for (char *t = strtok(buf, "+"); t; t = strtok(NULL, "+")) { char p[64]; snprintf(p, sizeof p, "World/Terrain/%s", t); cw_node_free(cw_node_get(W_root, p)); } } /* (perf probe: these terrain layers out) */
  if (getenv("ADV_PROBE_SET")) { char buf[256]; snprintf(buf, sizeof buf, "%s", getenv("ADV_PROBE_SET")); for (char *t = strtok(buf, "+"); t; t = strtok(NULL, "+")) { char *dot = strchr(t, '.'), *eq = strchr(t, '='); if (!dot || !eq) continue; *dot = *eq = 0; char p[64]; snprintf(p, sizeof p, "World/Terrain/%s", t); cw_node n = cw_node_get(W_root, p); if (!strcmp(eq + 1, "true") || !strcmp(eq + 1, "false")) cw_node_set(n, dot + 1, cw_val_bool(eq[1] == 't')); else cw_node_set(n, dot + 1, cw_val_float((float)atof(eq + 1))); } } /* (perf probe: Layer.prop=value+...) */
  if (getenv("ADV_PROBE_NOCLIFFS") || getenv("ADV_PROBE_NOLEDGES")) cliffs_drop_kind(getenv("ADV_PROBE_NOCLIFFS") != NULL, getenv("ADV_PROBE_NOLEDGES") != NULL); /* (perf probe: the cliffs' rocks, or their ledge plants, out) */
  if (getenv("ADV_PROBE_NOPEBBLES")) cw_node_free(cw_node_get(W_root, "World/Terrain/Pebbles"));
  if (getenv("ADV_PROBE_NOSCATTER")) { const char *n[6] = { "Trees", "Pines", "Mangroves", "Stones", "Pebbles", "CanyonStones" }; for (int i = 0; i < 6; i++) { char p[48]; snprintf(p, sizeof p, "World/Terrain/%s", n[i]); cw_node_free(cw_node_get(W_root, p)); } }
  if (getenv("ADV_PROBE_NOSHADOW")) cw_node_set(W_sun, "shadow", cw_val_bool(false));
  /* the terrain out of the picture (with the grass and stones it carries) */
  if (getenv("ADV_PROBE_NOTERRAIN")) cw_node_set(cw_node_get(W_root, "World/Terrain"), "visible", cw_val_bool(false));
  if (getenv("ADV_PROBE_NOSKYENV")) cw_node_set(W_sky, "environment", cw_val_bool(false));
  if (getenv("ADV_PROBE_NOSKYBG")) cw_node_set(W_sky, "background", cw_val_bool(false));
  /* the anti-aliasing 0.52.0 drew with (FXAA, no TAA): the other side of the motion comparison */
  /* any of the grass layer's properties, "name=value,name=value" (or ;) (a number, true or false, else an enum name): looking at
   * the grass's settings side by side (tests/emberthrone-ground-shots.mjs EMBER_SHOT_ENV) */
  if (getenv("ADV_PROBE_GRASSSET")) {
    cw_node g = cw_node_get(W_root, "World/Terrain/Grass");
    char buf[512];
    snprintf(buf, sizeof buf, "%s", getenv("ADV_PROBE_GRASSSET"));
    for (char *kv = strtok(buf, ",;"); kv; kv = strtok(NULL, ",;")) {
      char *eq = strchr(kv, '='), *end;
      if (!eq) continue;
      *eq = 0;
      float v = strtof(eq + 1, &end);
      if (!strcmp(kv, "mesh")) g = grass_with_mesh(g, eq + 1); /* (mesh= : the built-in shape) */
      else if (!strcmp(kv, "turf")) { if (v == 0) cw_node_free(cw_node_get(W_root, "World/Terrain/Turf")); } /* (turf=0: no short turf) */
      else if (!strncmp(kv, "turf.", 5) && *end == 0) cw_node_set(cw_node_get(W_root, "World/Terrain/Turf"), kv + 5, cw_val_float(v)); /* (turf.<name>=<number>: the turf's) */
      else if (*end == 0 && end != eq + 1) cw_node_set(g, kv, cw_val_float(v));
      else if (!strcmp(eq + 1, "true") || !strcmp(eq + 1, "false")) cw_node_set(g, kv, cw_val_bool(eq[1] == 't'));
      else cw_node_set(g, kv, cw_val_enum(eq + 1));
    }
  }
  if (getenv("ADV_PROBE_GRASSDENSITY")) cw_node_set(cw_node_get(W_root, "World/Terrain/Grass"), "density", cw_val_float((float)atof(getenv("ADV_PROBE_GRASSDENSITY")))); /* (looking at density) */
  if (getenv("ADV_PROBE_NOSHARP")) { cw_node t = cw_node_get(W_root, "World/Terrain"); cw_node_set(t, "blend_sharpness", cw_val_float(0.15f)); for (int k = 5; k <= 7; k++) { char p[32]; snprintf(p, sizeof p, "layer%d_blend_sharpness", k); cw_node_set(t, p, cw_val_float(0)); } }
  if (getenv("ADV_PROBE_NOMACRO")) cw_node_set(cw_node_get(W_root, "World/Terrain"), "macro_tint", cw_val_float(0));
  if (getenv("ADV_PROBE_NOPARALLAX")) cw_node_set(cw_node_get(W_root, "World/Terrain"), "layer6_parallax", cw_val_float(0)); /* (the paving flat, its depth 0: the one layer with a depth, so no parallax is drawn; parallax_distance 0 would not do it, it means the default 30 m) */
  portrait_active = false;
  no_focus = getenv("ADV_PROBE_NOFOCUS") != NULL;
  if (getenv("ADV_PROBE_NOTAA")) cw_node_set(W_post, "taa", cw_val_bool(false));
  if (getenv("ADV_PROBE_FXAA")) cw_node_set(W_post, "taa", cw_val_bool(false)), cw_node_set(W_post, "aa", cw_val_enum("FXAA"));
  if (getenv("ADV_PROBE_NOFOG")) cw_node_set(W_env, "fog_mode", cw_val_enum("NONE"));
  if (getenv("ADV_PROBE_NODETILE")) cw_terrain_set_side_detile(W_terrain, 0);
  if (getenv("ADV_PROBE_TERRAINMED")) cw_terrain_set_quality(W_terrain, 2);
  if (getenv("ADV_PROBE_TERRAINQ")) cw_terrain_set_quality(W_terrain, atoi(getenv("ADV_PROBE_TERRAINQ")));
  if (getenv("ADV_PROBE_NOBUILD")) for (int r = 0; r < RG_COUNT; r++) cw_node_set(W_region_node[r], "visible", cw_val_bool(false));
  if (getenv("ADV_PROBE_NOBLOOM")) cw_node_set(W_post, "bloom", cw_val_bool(false)), cw_node_set(W_post, "vignette", cw_val_bool(false));
  if (getenv("ADV_PROBE_NOWATER")) cw_node_free(cw_node_get(W_root, "World/Water"));
  if (getenv("ADV_PROBE_NOTERRAINSHADOW")) cw_node_set(cw_node_get(W_root, "World/Terrain"), "cast_shadow", cw_val_bool(false));
  if (getenv("ADV_PROBE_SHADOW1")) cw_node_set(W_sun, "shadow_cascades", cw_val_int(1)), cw_node_set(W_sun, "shadow_distance", cw_val_float(28));
  if (getenv("ADV_PROBE_SHADOWNEAR")) cw_node_set(W_sun, "shadow_distance", cw_val_float(26));
  if (getenv("ADV_PROBE_SHADOW32")) cw_node_set(W_sun, "shadow_distance", cw_val_float(32));
  if (getenv("ADV_PROBE_SHADOWSMALL")) cw_node_set(W_sun, "shadow_size", cw_val_int(1024));
  if (getenv("ADV_PROBE_BLOOMLV")) cw_node_set(W_post, "bloom_levels", cw_val_int(3));
  if (getenv("ADV_PROBE_NOLAMPS")) for (int i = 0; i < nlamps; i++) cw_node_set(LAMPS[i], "energy", cw_val_float(0));
  /* the depth pass runs everywhere (main.cwscene depth_prepass): the scene pass no longer writes depth again for what the prepass drew
   * (cartwheel-engine 0.105.0), so the leaf and grass cards are depth tested before they shade and the meadow, where it
   * once cost more than it saved, is cheaper with it too. ADV_PROBE_NOPREPASS turns it off (the perf checks' other side). */
  if (getenv("ADV_PROBE_NOPREPASS")) cw_node_set(W_post, "depth_prepass", cw_val_bool(false));
  if (getenv("ADV_PROBE_NOAA")) cw_node_set(W_post, "aa", cw_val_enum("NONE"));
  if (getenv("ADV_PROBE_FORWARD")) cw_node_set(cw_node_get(W_root, "World/Lighting"), "mode", cw_val_enum("FORWARD"));
  cw_info("emberthrone: probe land %.2f terrain %.2f ground %.2f", land(160, 281, NULL, NULL), world_height(160, 281), world_ground(160, 281, 100));
  cw_info("emberthrone: world built: %d boxes, %d props, %d objects, %d foes, %d route points, hash %08x", nbox, nprop, g_nobj, g_nfoe, g_nroute, W_hash);
}

/* The eight region nodes hold what stands still: the merged buildings, the kit's pieces, the props, the tree tiles,
 * the cliffs' rocks, the lamps and the flames, 2,663 objects. Their world matrices are kept here
 * (cw_render3d_set_world_static: setting it brings each subtree up to date once), so the engine's once-a-view update of
 * the scene's world matrices leaves them alone. What does move in a region moves through its node, and a node that
 * moves brings its own matrices up to date: a gate lifted, a door swung, a chest's lid, a lever's arm
 * (world_obj_state). The crowns sway and the far trees follow the land through their instance matrices, which no
 * world matrix holds; paging and the detail levels only show and hide. Nothing in a region is moved through three.c
 * directly after the world is built (the coplanar search's write of every node into its object, when a figure's model
 * is laid apart, brings what it moves up to date: games/common/coplanar.c). ADV_PROBE_WORLD_ENGINE=1 (a perf probe
 * and a control): the engine's update walks the regions again, as before. */
void world_still(bool on) {
  W_still = on;
  for (int r = 0; r < RG_COUNT; r++)
    if (W_region_node[r].id && cw_node_valid(W_region_node[r])) cw_render3d_set_world_static(W_region_node[r], on);
}
/* still | still keep <0|1> | still obj <i> <0|1> | still raw <i> (tests/emberthrone-still.mjs): the regions' objects, and how many kept a
 * world matrix other than the one a whole update gives now (each brought up to date by the count: 0 while what moves
 * moves through its node); keep: the regions kept by the game or walked by the engine from now on; obj: an object's state shown as done or not (a gate lifted, a door swung, a lid, a lever's
 * arm); raw, the check's control: the first part of an object's model lifted 1.5 m through three.c with no update, as
 * nothing in the game does */
static int still_snap(const t3_object *o, t3_mat4 *out, int n, int cap) {
  if (n < cap) out[n] = o->matrix_world;
  n++;
  for (int i = 0; i < o->child_count; i++) n = still_snap(o->children[i], out, n, cap);
  return n;
}
static char still_said[256]; /* the first stale objects (name<its parent's name>) */
static int still_diff(const t3_object *o, const t3_mat4 *was, int *n, int cap) {
  int bad = *n < cap && memcmp(&was[*n], &o->matrix_world, sizeof(t3_mat4)) != 0;
  if (bad && strlen(still_said) < 180) {
    size_t l = strlen(still_said);
    snprintf(still_said + l, sizeof still_said - l, "%s%s<%s>", l ? " " : "", o->name ? o->name : "?", o->parent && o->parent->name ? o->parent->name : "?");
  }
  (*n)++;
  for (int i = 0; i < o->child_count; i++) bad += still_diff(o->children[i], was, n, cap);
  return bad;
}
static void cmd_still(int argc, const char **argv, cw_reply *r) {
  if (argc >= 3 && (!strcmp(argv[1], "obj") || !strcmp(argv[1], "raw"))) {
    int i = atoi(argv[2]);
    if (i < 0 || i >= g_nobj) { cw_reply_error(r, "still: no such object"); return; }
    if (argv[1][0] == 'o') world_obj_state(i, argc > 3 && atoi(argv[3]));
    else {
      t3_object *o = cw_node3d_object(OBJ_NODE[i]);
      if (!o || !o->child_count) { cw_reply_error(r, "still raw: the object has no part"); return; }
      o->children[0]->position.y += 1.5f;
    }
    cw_reply_printf(r, "{\"obj\":%d,\"kind\":%d,\"region\":%d,\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"yaw\":%.3f}", i, g_obj[i].kind, g_obj[i].region, g_obj[i].x, g_obj[i].y, g_obj[i].z, g_obj[i].yaw);
    return;
  }
  if (argc >= 3 && !strcmp(argv[1], "keep")) world_still(atoi(argv[2]) != 0); /* (a profile's two arms in one run) */
  int total = 0, stale = 0;
  still_said[0] = 0;
  for (int rg = 0; rg < RG_COUNT; rg++) {
    t3_object *o = cw_node3d_object(W_region_node[rg]);
    if (!o) continue;
    int n = still_snap(o, NULL, 0, 0), k = 0;
    t3_mat4 *was = malloc(sizeof *was * (size_t)n);
    still_snap(o, was, 0, n);
    if (o->parent) t3_object_update_world_matrix(o->parent, true, false);
    t3_object_update_matrix_world(o, true);
    stale += still_diff(o, was, &k, n);
    free(was);
    total += n;
  }
  cw_reply_printf(r, "{\"kept\":%d,\"regions\":%d,\"objects\":%d,\"stale\":%d,\"objs\":%d,\"which\":\"%s\"}", W_still ? 1 : 0, RG_COUNT, total, stale, g_nobj, still_said);
}

/* ── paging: the player's region and its neighbours are live ───────── */
#define B(r) (1 << (r))
static const int NEAR[RG_COUNT] = {
  [RG_MEADOW] = B(RG_MEADOW) | B(RG_CANYON) | B(RG_MARSH) | B(RG_KEEP) | B(RG_UNDER),
  [RG_CANYON] = B(RG_MEADOW) | B(RG_CANYON) | B(RG_MARSH) | B(RG_HEIGHTS),
  [RG_MARSH] = B(RG_MEADOW) | B(RG_CANYON) | B(RG_MARSH) | B(RG_HEIGHTS) | B(RG_WOOD),
  [RG_KEEP] = B(RG_MEADOW) | B(RG_KEEP),
  [RG_HEIGHTS] = B(RG_CANYON) | B(RG_MARSH) | B(RG_HEIGHTS),
  [RG_UNDER] = B(RG_MEADOW) | B(RG_UNDER) | B(RG_SPIRE),
  [RG_SPIRE] = B(RG_UNDER) | B(RG_SPIRE),
  [RG_WOOD] = B(RG_MARSH) | B(RG_WOOD),
};
void world_page(float x, float z, int region) {
  /* the marsh water only where it can be seen: from the marsh and within 40 m of it (its refraction copies the frame;
   * from the wood and the heights it is hidden behind the hills anyway) */
  static int water = -1, mirror = -1;
  float wdx = fmaxf(fmaxf(213 - x, x - 323), 0), wdz = fmaxf(fmaxf(120 - z, z - 310), 0);
  int want = region == RG_MARSH || wdx * wdx + wdz * wdz < 40 * 40;
  int reflect = want && cw_gfx_effective(CW_GFX_EFFECTS) == CW_QUALITY_ULTRA;
  if (want != water || reflect != mirror) {
    cw_node w = cw_node_get(W_root, "World/Water");
    if (w.id) {
      cw_node_set(w, "visible", cw_val_bool(want));
      cw_node_set(w, "refraction", cw_val_bool(want));
      cw_node_set(w, "reflection", cw_val_bool(reflect));
    }
    water = want;
    mirror = reflect;
  }
  int live = NEAR[CW_CLAMP(region, 0, RG_COUNT - 1)];
  if (live == g_world_paged) return;
  static int nobuild = -1;
  if (nobuild < 0) nobuild = getenv("ADV_PROBE_NOBUILD") != NULL;
  for (int r = 0; r < RG_COUNT; r++) cw_node_set(W_region_node[r], "visible", cw_val_bool(((live >> r) & 1) && !nobuild));
  g_world_paged = live;
}

/* ── colour: each region's light, blended as the camera moves between them ── */
typedef struct look { float fog[3], density, amb[3], amb_e, sky[3], gnd[3], hemi, sun[3], sun_e, expo; } look;
static const look LOOK[RG_COUNT] = {
  /* the meadow: a low gold afternoon sun and a cool blue fill from the sky (the shade reads blue, not grey), a slate haze
   * that lays the hollow out in planes of depth and fades the far ranges into the light */
  { { .27f, .36f, .46f }, .0014f, { .34f, .61f, 1 }, 1.59f, { .36f, .68f, 1 }, { .34f, .36f, .51f }, 2.12f, { 1, .77f, .52f }, 4.95f, 1.49f },
  /* the canyon: amber light, a cool lavender haze and blue shadows against the orange rock */
  { { 0.7f, 0.66f, 0.86f }, 0.0022f, { .45f, .63f, 1 }, .86f, { .46f, .59f, 1 }, { .49f, .36f, .37f }, 1.35f, { 1, .82f, .6f }, 3.4f, 1.25f },
  /* the marsh: teal and violet, a thicker cool mist */
  { { 0.18f, 0.34f, 0.41f }, 0.0056f, { .74f, .8f, 1 }, 2.18f, { .55f, .63f, 1 }, { .34f, .38f, .46f }, 3.27f, { 1, .84f, .71f }, 3.3f, 1.58f },
  /* the keep: a crimson sunset, ember haze */
  { { 0.72f, 0.42f, 0.37f }, 0.0045f, { .59f, .67f, .95f }, 1.16f, { .52f, .59f, .93f }, { .48f, .23f, .16f }, 1.75f, { 1, .68f, .4f }, 3.45f, 1.24f },
  /* the heights: cold bright air, blue shadows on the snow */
  { { .19f, .265f, .41f }, .00255f, { .44f, .64f, 1 }, .89f, { .4f, .61f, 1 }, { .43f, .37f, .65f }, 1.37f, { 1, .62f, .32f }, 4.12f, 1.09f },
  /* the Underway: cool light wells and warm braziers */
  { { .11f, .28f, .42f }, .016f, { .5f, .72f, 1 }, 1.12f, { .4f, .69f, 1 }, { .56f, .35f, .26f }, 1.4f, { 1, .85f, .68f }, 2.1f, 1.51f },
  /* the spire's downs: wind, a high clear sky */
  { { 0.44f, 0.62f, 0.81f }, 0.0036f, { .55f, .71f, 1 }, 1.1f, { .49f, .70f, 1 }, { .31f, .29f, .29f }, 2.2f, { 1, .83f, .61f }, 5.6f, 1.78f },
  /* The wood: a blue skylight under the canopy against the amber gills. */
  { { .066f, .18f, .264f }, .0073f, { .53f, .73f, 1 }, 1.57f, { .36f, .66f, 1 }, { .42f, .36f, .51f }, 1.94f, { 1, .72f, .49f }, 2.85f, 1.74f },
};
static look CUR;
static float g_amb_k = 1.2f; /* the sky's fill strong enough that a shaded face keeps its detail (the occlusion pass, not black shade, grounds things) */
static float g_expo_k = 1; /* (ADV_PROBE_AMBK / ADV_PROBE_EXPOK, development: the fill and the exposure scaled, read each frame for tuning) */
static bool CUR_SET;
void world_portrait_focus(float metres) {
  bool on = metres > 0 && !no_focus && g_fx_level >= 2;
  if (on != portrait_active) {
    portrait_active = on;
    cw_node_set(W_post, "dof", cw_val_bool(on));
    if (on) {
      cw_node_set(W_post, "dof_focus_range", cw_val_float(.94f));
      cw_node_set(W_post, "dof_blur", cw_val_float(9));
      cw_node_set(W_post, "dof_near_blur", cw_val_float(.2f));
    }
  }
  if (on) cw_node_set(W_post, "dof_focus_distance", cw_val_float(metres));
}

void world_colour(float x, float y, float z, float dt) {
  light_mist(x, y, z);
  /* weights: each zone's pull at the point (the strongest zone of each region), softened */
  float w[RG_COUNT] = { 0 };
  for (int i = 0; i < NZONES; i++) {
    float d = sqrtf(dist2(x, z, ZONES[i].cx, ZONES[i].cz)) - (ZONES[i].rx + ZONES[i].rz) * 0.5f;
    float k = 1 - smooth01(-10, 30, d);
    if (k > w[ZONES[i].region]) w[ZONES[i].region] = k;
  }
  /* Between the two snow zones the road used to fall back to the
   * meadow sun for a few seconds, blowing out the middle of the pass. */
  if (x>299 && x<383 && z>42 && z<126) {
    float side=pass_offset(x,z);
    float pass=smooth01(299,312,x)*(1-smooth01(365,383,x))*
               (1-smooth01(8,27,fabsf(side)))*smooth01(32,41,y);
    w[RG_HEIGHTS]=fmaxf(w[RG_HEIGHTS],pass);
  }
  float sum = 0;
  for (int r = 0; r < RG_COUNT; r++) sum += w[r];
  if (sum < 1e-3f) w[RG_MEADOW] = 1, sum = 1;
  look t = { 0 };
  float *tf = (float *)&t;
  for (int r = 0; r < RG_COUNT; r++) {
    const float *lf = (const float *)&LOOK[r];
    for (int k = 0; k < (int)(sizeof(look) / sizeof(float)); k++) tf[k] += lf[k] * w[r] / sum;
  }
  /* As the stair rises above the trees, let the eye adjust to the
   * sunlit face and the wider expanse of sky beyond the rail. */
  float high = smooth01(19,34,y)*w[RG_SPIRE]/sum;
  /* Pale stone reflects the open sky around the base of the tower.
   * Carry the cooler fill through the first turn of the stairs. */
  float downs = w[RG_SPIRE]/sum - high;
  t.sun_e *= 1-.46f*downs;
  t.expo *= 1-.04f*downs;
  t.hemi *= 1+.43f*downs;
  t.fog[0] *= 1-.45f*downs;
  t.fog[1] *= 1-.32f*downs;
  t.fog[2] *= 1-.18f*downs;
  t.expo *= 1-.39f*high;
  t.sun_e *= 1-.33f*high;
  t.hemi *= 1-.19f*high;
  /* Let the eye adjust to the sun on the pale climb behind the grille.
   * Keep the sky fill under the trees as the direct light falls. */
  float climb = smooth01(71,85,x)*(1-smooth01(102,115,x)) *
                smooth01(203,215,z)*(1-smooth01(235,246,z));
  t.sun_e *= 1-.54f*climb;
  t.expo *= 1-.32f*climb;
  t.hemi *= 1+.12f*climb;
  /* Light bounced off the escarpment reaches under the dial. */
  float ring = w[RG_CANYON]/sum*(1-smooth01(87,116,z));
  /* The eastern cut faces the bright sky on the walk back from the bridge. */
  float east = ring*smooth01(170,183,x);
  t.amb_e *= 1+.78f*ring;
  t.hemi *= 1+.71f*ring;
  t.density += .0038f*ring-.0034f*east;
  t.sun_e *= 1-.24f*ring;
  /* Follow the shaded trail east. Keep the extra fill out of the
   * rapid camera turn across the sunlit clearing to the west. */
  float shade_end = lerpf(134,144,smooth01(171,178,x));
  float pass = w[RG_CANYON]/sum*smooth01(98,110,z)*(1-smooth01(128,shade_end,z));
  t.amb_e *= 1+.44f*pass;
  t.hemi *= 1+.31f*pass;
  t.expo *= 1+.14f*ring-.245f*east+.075f*w[RG_CANYON]/sum*(1-smooth01(114,130,z))+.055f*pass;
  /* Warm light scattered from the sandstone under the canopy. */
  float wood = w[RG_CANYON]/sum*smooth01(98,113,z)*(1-smooth01(149,172,z));
  t.amb_e *= 1+.255f*wood;
  t.hemi *= 1+.32f*wood;
  float landing = w[RG_CANYON]/sum*smooth01(86,96,z)*(1-smooth01(108,123,z));
  t.expo *= 1+.065f*wood+.096f*landing;
  t.sun_e *= 1-.18f*wood*smooth01(120,136,z);
  float terrace = w[RG_CANYON]/sum*smooth01(185,202,x)*(1-smooth01(112,126,z))*smooth01(81,99,z);
  t.amb_e *= 1+.57f*terrace;
  t.hemi *= 1+.46f*terrace;
  t.expo *= 1-.052f*terrace;
  t.sun_e *= 1-.34f*terrace;
  /* Give the guide and the trees behind her some headroom in the morning light. */
  float grove = smooth01(213,242,z)*(1-smooth01(28,51,fabsf(x-160)))*w[RG_MEADOW]/sum;
  t.sun_e *= 1+.075f*w[RG_MEADOW]/sum-.535f*grove;
  t.expo *= 1+.01f*grove;
  t.hemi *= 1+.22f*grove;
  /* Backlight the far trees through the morning mist. */
  t.density += .00145f*grove;
  t.gnd[0] *= 1+.25f*grove;
  t.gnd[1] *= 1+.12f*grove;
  t.fog[0] *= 1-.32f*grove;
  t.fog[1] *= 1-.17f*grove;
  /* Ease down out of the willow shade into the open, reflective court. */
  float court = smooth01(228, 260, z);
  /* Mist over the pool separates the arcade from the cliff beyond
   * it, especially when the camera pans through the white pillars. */
  t.density += .005f*court*w[RG_MARSH]/sum;
  float crossing = smooth01(166, 196, z)*(1-court);
  /* Diffuse light under the willows softens the pan across pale gravel. */
  float bank = (1-smooth01(182,211,z))*w[RG_MARSH]/sum;
  t.sun_e *= 1-.50f*bank;
  t.hemi *= 1+.44f*bank;
  t.expo *= 1+.175f*bank;
  t.gnd[0] *= 1+.28f*bank;
  /* The gravel ramp breaks through the willow canopy. Ease the
   * highlights down before the camera reaches the exposed water. */
  float gravel = smooth01(163,179,z)*(1-smooth01(184,194,z))*w[RG_MARSH]/sum;
  float pool = smooth01(185,198,z)*(1-smooth01(210,228,z))*w[RG_MARSH]/sum;
  t.expo *= 1-.20f*gravel+.155f*pool;
  t.hemi *= 1+.21f*pool;
  t.sun_e *= 1-.34f*gravel;
  /* At the stairs the marble catches full sun while the player is
   * still beneath the canopy. Soften direct light and let the pool
   * bounce cool light into the shadowed steps. */
  float stairs = smooth01(207,222,z)*(1-smooth01(242,262,z))*w[RG_MARSH]/sum;
  t.sun_e *= 1-.61f*stairs;
  t.expo *= 1-.14f*stairs;
  t.hemi *= 1+.42f*stairs;
  t.gnd[0] += .12f*stairs;
  t.gnd[1] += .16f*stairs;
  t.gnd[2] += .14f*stairs;
  t.fog[0] *= 1-.25f*stairs;
  t.fog[1] *= 1-.12f*stairs;
  /* Snow bounces light into the shaded side of the trail. */
  float snow = w[RG_HEIGHTS]/sum;
  t.amb_e *= 1+.16f*snow;
  t.hemi *= 1+.33f*snow;
  /* Light reflected by the snow reaches the shaded side of the coat
   * and the underside of the eaves, where the blue sky is occluded. */
  t.gnd[0] += .52f*snow;
  t.gnd[1] += .47f*snow;
  t.gnd[2] += .25f*snow;
  t.sky[0] *= 1-.12f*snow;
  t.sky[2] *= 1+.09f*snow;
  t.amb[0] *= 1-.09f*snow;
  /* The sunlit approach opens onto pale marble and water. Hold the
   * exposure down here before the camera clears the last willows. */
  t.expo *= 1-(.08f*crossing+.28f*court)*w[RG_MARSH]/sum;
  /* Deep shade between the towers and softer bounce on the lower court. */
  float keep = w[RG_KEEP]/sum*smooth01(120,139,z);
  float arcade = keep*(1-smooth01(185,201,z));
  t.amb_e *= 1+.31f*keep+.61f*arcade;
  t.hemi *= 1+.27f*keep+.57f*arcade;
  t.expo *= 1+.06f*keep+.09f*arcade;
  /* Preserve the directional sky fill at the expense of uniform ambient.
   * Keep shaded vertical surfaces cool and give their undersides bounce. */
  float canopy = w[RG_WOOD]/sum;
  t.amb_e *= 1-.205f*canopy;
  t.hemi *= 1-.035f*canopy;
  t.gnd[0] *= 1+.24f*canopy;
  t.gnd[1] *= 1+.15f*canopy;
  float day = 1-w[RG_UNDER]/sum;
  t.amb_e *= 1-.21f*day;
  t.hemi *= 1+.18f*day;
  t.gnd[0] *= 1+.19f*day;
  t.gnd[1] *= 1+.09f*day;
  t.sky[2] *= 1+.09f*day;
  t.expo *= 1+(.14f*w[RG_MEADOW]+.12f*w[RG_MARSH]+.205f*w[RG_WOOD]
                   -.055f*w[RG_HEIGHTS]-.085f*w[RG_SPIRE]-.04f*w[RG_KEEP])/sum;
  float *cf = (float *)&CUR;
  float e = CUR_SET ? 1 - cw_exp(-dt * 1.5f) : 1;
  CUR_SET = true;
  for (int k = 0; k < (int)(sizeof(look) / sizeof(float)); k++) cf[k] += (tf[k] - cf[k]) * e;
  cw_node_set(W_env, "fog_color", cw_val_color(CUR.fog[0], CUR.fog[1], CUR.fog[2], 1));
  cw_node_set(W_env, "fog_density", cw_val_float(CUR.density));
  /* The sunlit air takes the region's palette too. Ease across the
   * border with the sky fill so a change of biome never cuts the light. */
  cw_node_set(W_haze, "color", cw_val_color(CUR.fog[0], CUR.fog[1], CUR.fog[2], 1));
  cw_node_set(W_haze, "volumetric_albedo", cw_val_color(0.12f + CUR.fog[0], 0.15f + CUR.fog[1], 0.2f + CUR.fog[2], 1));
  cw_node_set(W_haze, "density", cw_val_float(0.0038f + 0.61f * CUR.density));
  cw_node_set(W_env, "ambient_color", cw_val_color(CUR.amb[0], CUR.amb[1], CUR.amb[2], 1));
  { const char *a = getenv("ADV_PROBE_AMBK"), *x = getenv("ADV_PROBE_EXPOK"); if (a) g_amb_k = (float)atof(a); if (x) g_expo_k = (float)atof(x); }
  cw_node_set(W_env, "ambient_energy", cw_val_float(CUR.amb_e * g_amb_k));
  cw_node_set(W_env, "sky_color", cw_val_color(CUR.sky[0], CUR.sky[1], CUR.sky[2], 1));
  cw_node_set(W_env, "ground_color", cw_val_color(CUR.gnd[0], CUR.gnd[1], CUR.gnd[2], 1));
  cw_node_set(W_env, "hemi_energy", cw_val_float(CUR.hemi * g_amb_k));
  /* ProceduralSky would overwrite the regional key on each pre-render.
   * Follow its solar bearing here and keep one owner for the key. */
  cw_sky_state sky;
  cw_sky_get_state(W_tree, &sky);
  if (sky.active)
    cw_node3d_look_at(W_sun, t3_vec3_sub(cw_node3d_position(W_sun), sky.sun_direction), (t3_vec3){0,1,0});
  cw_node_set(W_sun, "color", cw_val_color(CUR.sun[0], CUR.sun[1]*.93f, CUR.sun[2]*.86f, 1));
  cw_node_set(W_sun, "energy", cw_val_float(.77f*CUR.sun_e+1.06f));
  cw_node_set(W_post, "exposure", cw_val_float(CUR.expo * g_expo_k));
  /* Open country needs a firmer black point under the broad skylight.
   * Follow the same feathered region weights as the light. */
  static float grade;
  float target = .67f+(.21f*w[RG_UNDER]+.33f*w[RG_MEADOW]+.32f*w[RG_WOOD]+.19f*w[RG_SPIRE]+.32f*w[RG_CANYON]+
                       (.33f-.09f*court)*w[RG_MARSH]+.1f*w[RG_KEEP])/sum - .10f*arcade - .043f*ring - .045f*grove;
  grade += (target-grade)*e;
  cw_node_set(W_post, "grade_intensity", cw_val_float(grade));
}

/* the grounding check: every prop's base against the walkable ground under it (terrain and buildings), every
 * building box's foot against what is under it. Returns the number off the ground by more than 3 cm. */
int world_ground_check(float *worst_out) {
  int bad = 0;
  float worst = 0;
  for (int i = 0; i < nprop; i++) {
    const wprop *p = &PROP[i];
    float g = world_ground(p->x, p->z, p->y + 0.02f);
    float gap = p->y - g;
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: prop %d (%s) floats %.3f m at (%.1f, %.1f)", i, p->what, gap, p->x, p->z); }
    if (gap > worst) worst = gap;
  }
  for (int i = 0; i < nbox; i++) {
    /* a box stands when something holds it up under its middle or a corner: the ground, a top it sits on, or a box
     * it is set into (a lintel let into its towers) */
    const sbox *b = &BOX[i];
    float s = cw_sin(b->yaw), c = cw_cos(b->yaw), bottom = b->cy - b->hy, hi = -1e30f;
    int ends = 0;
    for (int k = 0; k < 5; k++) {
      float lx = k == 4 ? 0 : (k & 1 ? 1 : -1) * b->hx * 0.95f, lz = k == 4 ? 0 : (k & 2 ? 1 : -1) * b->hz * 0.95f;
      if (b->span) { if (k > 1) break; lx = (k ? 1 : -1) * (b->hx + 0.03f), lz = 0; }
      float x = b->cx + lx * c + lz * s, z = b->cz - lx * s + lz * c;
      float g = world_ground(x, z, bottom + 0.02f);
      for (int j = 0; j < nbox; j++) { /* set into another box */
        const sbox *o = &BOX[j];
        if (j == i || o->cy - o->hy > bottom + (b->span ? 0.15f : 0) || o->cy + o->hy < bottom) continue;
        float dx = x - o->cx, dz = z - o->cz, so = cw_sin(o->yaw), co = cw_cos(o->yaw);
        if (fabsf(dx * co - dz * so) <= o->hx && fabsf(dx * so + dz * co) <= o->hz) g = bottom;
      }
      if (b->span) ends += g >= bottom - 0.03f;
      if (g > hi) hi = g;
    }
    if (b->span) hi = ends == 2 ? bottom : -1e30f; /* a span holds when both its ends rest on something */
    float gap = bottom - hi;
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: box %d floats %.3f m at (%.1f, %.1f)", i, gap, b->cx, b->cz); }
    if (gap > worst) worst = gap;
  }
  for (int i = 0; i < nscat; i++) { /* the engine's scatter: each instance's base on the terrain under it */
    float gap = SCAT[i][1] - world_height(SCAT[i][0], SCAT[i][2]);
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: scatter %d (layer %d) floats %.3f m at (%.1f, %.1f)", i, SCAT_LAYER[i], gap, SCAT[i][0], SCAT[i][2]); }
    if (gap > worst) worst = gap;
  }
  bad += world_cliff_check(&worst); /* the cliffs' rocks (drawn only) */
  *worst_out = worst;
  return bad;
}

/* ── flora: trees placed per region, instanced per species, their crowns swaying in the wind ─────────────────────
 * Each species glb has a Trunk and a Crown (leaf cards, alpha-tested). A tree stands where its region's ground is
 * the kind it grows on, not on a path, a building, a prop, an object or the bot's way; it gets a trunk to bump
 * into and a crown the camera stops at. The crowns turn a little about the top of the trunk every frame. */
static const float SP_PIVOT[SP_COUNT] = { 5.0f, 7.0f, 6.0f, 4.0f, 8.0f, 6.0f, 3.0f, 10.0f, 3.4f }; /* where the crown hinges (tools/make-real-trees.mjs: the grown trees' forks) */
/* the leaf cards hang on branches the trunk mesh draws (EZ-Tree): a small sway, so no card leaves its twig */
static const float SP_SWAY[SP_COUNT] = { 0.01f, 0.014f, 0.014f, 0.014f, 0.007f, 0.007f, 0.012f, 0.005f, 0.008f };
/* per species (at scale 1): the trunk's half width at the foot, and the crown box the camera stops at (half width, half
 * height, its centre's height), from the grown trees' bounds */
static const float SP_TRUNK[SP_COUNT] = { 0.45f, 0.25f, 0.25f, 0.4f, 0.35f, 0.35f, 0.3f, 0.8f, 0.32f };
static const float SP_CROWN[SP_COUNT][3] = { { 3.0f, 3.0f, 7.5f }, { 2.0f, 3.0f, 9.5f }, { 1.4f, 2.5f, 7.5f }, { 3.0f, 2.5f, 5.5f }, { 2.0f, 3.5f, 10.5f },
  { 2.5f, 3.0f, 6.0f }, { 2.5f, 2.0f, 5.0f }, { 4.5f, 5.0f, 14.0f }, { 1.9f, 1.3f, 4.1f } };
typedef struct tree { float x, y, z, yaw, s, phase; int sp, rg; } tree;
#define MAXTREE 4096
static tree TREE[MAXTREE];
static int ntree;
/* the trees are drawn in tiles (FLORA_TILE metres, one species of one region): a tile near the camera draws its full
 * crowns (and they sway), one past FLORA_MID its middle crowns (CrownMid: the half of the crown's leaf cards seen most from outside, swaying
 * too), one past FLORA_NEAR its far crowns (CrownFar, the quarter seen most: tools/make-foliage-lods.mjs; the other cards are
 * hidden from that far), and past FLORA_FAR none. TrunkFar shares the bark vertices and drops fine twigs past FLORA_MID;
 * each tile is one instanced draw per part, culled by its own bounds */
#define FLORA_TILE 48
#define WOOD_TILE 24
#define FLORA_MID 40.0f /* past the sun's shadow range: the cards of a crown seen most (CrownMid) still sway, and hide the rest */
#define FLORA_NEAR 70.0f
#define FLORA_FAR 190.0f
typedef struct fbatch { int sp, rg, first, n; float cx, cz, r; t3_instanced_mesh *trunk, *crown, *mid, *far; t3_geometry *bark; cw_node node, crown_n, mid_n, far_n; int lod; } fbatch;
#define MAXFB 1024
static fbatch FB[MAXFB];
static int nfb;
int world_trees(const float (**unused)[5]) { (void)unused; return ntree; }

/* what grows where: per region, a cell size, the share of cells with a tree, the ground it needs (paint bits), two
 * species and how often the second */
typedef struct grove { float cell, chance; uint32_t paints; int a, b; float b_share; } grove;
static const grove GROVE[RG_COUNT] = {
  [RG_MEADOW] = { 9, 0.72f, 1u << 0, SP_OAK, SP_BIRCH, 0.35f },
  [RG_CANYON] = { 13, 0.52f, (1u << 3), SP_ASPEN, SP_ASPEN, 0 },
  [RG_MARSH] = { 8, 0.68f, (1u << 5) | (1u << 0), SP_WILLOW, SP_BIRCH, 0.15f },
  [RG_KEEP] = { 10, 0.5f, (1u << 7) | (1u << 0), SP_PINE, SP_PINE, 0 },
  [RG_HEIGHTS] = { 9, 0.67f, (1u << 1), SP_FIR, SP_PINE, 0.25f },
  [RG_UNDER] = { 1000, 0, 0, SP_OAK, SP_OAK, 0 },
  [RG_SPIRE] = { 7, 0.89f, 1u << 0, SP_WINDSWEPT, SP_BIRCH, 0.32f },
  [RG_WOOD] = { 7, 0.73f, (1u << 5) | (1u << 0), SP_DEEPWOOD, SP_GLOWCAP, 0.31f },
};
static bool clear_of_things(float x, float z) {
  for (int i = 0; i < nbox; i++) {
    const sbox *b = &BOX[i];
    float r = fmaxf(b->hx, b->hz) + 2.5f;
    if (dist2(x, z, b->cx, b->cz) < r * r) return false;
  }
  for (int i = 0; i < nprop; i++) if (dist2(x, z, PROP[i].x, PROP[i].z) < (PROP[i].r + 3) * (PROP[i].r + 3)) return false;
  for (int i = 0; i < g_nobj; i++) if (dist2(x, z, g_obj[i].x, g_obj[i].z) < 5 * 5) return false;
  for (int i = 0; i < g_nfoe; i++) if (dist2(x, z, g_foe[i].x, g_foe[i].z) < 3 * 3) return false;
  for (int i = 0; i + 1 < g_nroute; i++) { /* the bot's way: a segment between route points kept clear */
    float ax = g_route[i].x, az = g_route[i].z, ex = g_route[i + 1].x - ax, ez = g_route[i + 1].z - az, l2 = ex * ex + ez * ez + 1e-6f;
    float t = cw_clampf(((x - ax) * ex + (z - az) * ez) / l2, 0, 1), qx = ax + ex * t - x, qz = az + ez * t - z;
    if (qx * qx + qz * qz < 3.5f * 3.5f) return false;
  }
  return true;
}
static void add_tree(int rg, int sp, float x, float z, float s, float yaw, float phase) {
  if (ntree >= MAXTREE) return;
  if (rg == RG_HEIGHTS) s *= .68f + .77f*phase/CW_TAU;
  if (sp == SP_DEEPWOOD) s *= 1.02f+.67f*phase/CW_TAU;
  if (rg == RG_SPIRE) s *= 1.18f + .55f*phase/CW_TAU;
  tree *t = &TREE[ntree++];
  *t = (tree){ x, world_height(x, z) - 0.25f * s, z, yaw, s, phase, sp, rg };
  if (sp == SP_GLOWCAP && s < .52f) return; /* small caps have no collision, like the undergrowth */
  col_box(rg, x, t->y + 1.5f * s, z, SP_TRUNK[sp] * s, 1.5f * s, SP_TRUNK[sp] * s, 0);
  crown(rg, x, t->y, z, SP_CROWN[sp][0] * s, SP_CROWN[sp][1] * s, SP_CROWN[sp][2] * s);
}
static void place_trees(void) {
  ntree = 0;
  for (int i = 0; i < nfixed; i++) add_tree(FIXED[i].rg, FIXED[i].sp, FIXED[i].x, FIXED[i].z, FIXED[i].s, hash01(i, 1, 770) * CW_TAU, hash01(i, 2, 770) * CW_TAU);
  /* Stagger the two sides of the climb to leave a window into the court. */
  add_tree(RG_KEEP, SP_FIR, 90,235,.84f,.3f,4.5f);
  add_tree(RG_KEEP, SP_FIR, 87,234,.56f,3.8f,2.1f);
  add_tree(RG_KEEP, SP_FIR, 88,232,.43f,2.1f,3.7f);
  add_tree(RG_KEEP, SP_OAK, 86,231,1.36f,1.4f,2.1f);
  add_tree(RG_KEEP, SP_FIR, 81,225,.77f,2.9f,4.2f);
  add_tree(RG_KEEP, SP_FIR, 84,229,.49f,1.3f,.7f);
  add_tree(RG_KEEP, SP_OAK, 96,220,1.49f,2.7f,5.1f);
  add_tree(RG_KEEP, SP_FIR, 91,214,.79f,1.8f,3.6f);
  /* Keep the original fixed-tree indices stable for the other forests. */
  static const float canyon[][3] = {
    {139,141,.72f}, {141,151,1.07f}, {148,135,.68f},
    {144,120,.85f}, {150,110,.63f}, {151,121,.54f},
    {175,158,.96f}, {179,153,.69f}, {188,143,1.16f},
    {186,140,.59f}, {200,127,1.12f}, {193,124,.86f},
    {212,115,1.24f}, {215,117,.69f}
  };
  for (int i=0; i<(int)CW_ARRAY_LEN(canyon); i++)
    add_tree(RG_CANYON,SP_OAK,canyon[i][0],canyon[i][1],canyon[i][2],
             hash01(i,1,793)*CW_TAU,hash01(i,2,793)*CW_TAU);
  for (int rg = 0; rg < RG_COUNT; rg++) {
    const grove *g = &GROVE[rg];
    if (g->chance <= 0) continue;
    int nc = (int)((float)WORLD_N / g->cell);
    for (int cz = 0; cz < nc; cz++)
      for (int cx = 0; cx < nc; cx++) {
        if (hash01(cx, cz, 700 + (uint32_t)rg) > g->chance || ntree >= MAXTREE) continue;
        float x = ((float)cx + 0.15f + 0.7f * hash01(cx, cz, 710 + (uint32_t)rg)) * g->cell, z = ((float)cz + 0.15f + 0.7f * hash01(cx, cz, 720 + (uint32_t)rg)) * g->cell;
        if (x < 30 || z < 30 || x > WORLD_N - 30 || z > WORLD_N - 30) continue;
        int paint = 0, over = 0, blend = 0, zr = -1;
        land_ex(x, z, &paint, &zr, &over, &blend);
        if (zr != rg || !((g->paints >> paint) & 1) || blend > 40) continue;
        float h0 = world_height(x, z), dx = world_height(x + 1.5f, z) - world_height(x - 1.5f, z), dz = world_height(x, z + 1.5f) - world_height(x, z - 1.5f);
        if (sqrtf(dx * dx + dz * dz) / 3 > 0.45f) continue;
        /* The lower court has its own groves. Keep stray trunks out
         * of the clearing and the view between the two fire bowls. */
        if (rg == RG_CANYON && dist2(x,z,161,135)<31*31) continue;
        /* Keep the shrine approach and the duel on the return under open sky. */
        if (rg == RG_WOOD && dist2(x, z, 433, 316) < 7 * 7) continue;
        if (rg == RG_WOOD && dist2(x, z, 482, 346) < 11 * 11) continue;
        /* The camera orbits behind the firs during the beacon duel.
         * Leave the turn clear of low branches against bright snow. */
        if (rg == RG_HEIGHTS && dist2(x,z,398,111)<5*5) continue;
        if (rg == RG_HEIGHTS && (dist2(x,z,375,103)<7*7 || dist2(x,z,384,108)<8*8 || dist2(x,z,463,91)<9*9 ||
            dist2(x,z,472,96)<6*6 || dist2(x,z,405,116)<7*7 || dist2(x,z,432,112)<12*12)) continue;
        /* Leave room for the camera to orbit the fighters on the causeway. */
        if (rg == RG_MARSH && dist2(x,z,256,175)<10*10) continue;
        if (rg == RG_MARSH && h0 < 7.05f) continue; /* not out in the deep water */
        if (!clear_of_things(x, z)) continue;
        int sp = hash01(cx, cz, 730 + (uint32_t)rg) < g->b_share ? g->b : g->a;
        add_tree(rg, sp, x, z, 0.8f + 0.45f * hash01(cx, cz, 740 + (uint32_t)rg), hash01(cx, cz, 750) * CW_TAU, hash01(cx, cz, 760) * CW_TAU);
      }
  }
}
static t3_mesh *first_mesh(t3_object *o) {
  if (!o) return NULL;
  if (o->type == T3_MESH) return (t3_mesh *)o;
  for (int i = 0; i < o->child_count; i++) { t3_mesh *m = first_mesh(o->children[i]); if (m) return m; }
  return NULL;
}
static void qmul(const float *a, const float *b, float *o) {
  float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
  float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
  o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
static void qrot(const float *q, const float *v, float *o) {
  float p[4] = { v[0], v[1], v[2], 0 }, c[4] = { -q[0], -q[1], -q[2], q[3] }, t[4], r[4];
  qmul(q, p, t), qmul(t, c, r);
  o[0] = r[0], o[1] = r[1], o[2] = r[2];
}
/* a tree's crown matrix: its trunk's transform, turned by the sway about the top of the trunk */
static void crown_matrix(const tree *t, float sway_x, float sway_z, t3_mat4 *m) {
  float sy = cw_sin(t->yaw * 0.5f), cy = cw_cos(t->yaw * 0.5f);
  float qy[4] = { 0, sy, 0, cy };
  float ax = sway_x, az = sway_z, ang = sqrtf(ax * ax + az * az);
  float qs[4] = { 0, 0, 0, 1 };
  if (ang > 1e-6f) { float s = cw_sin(ang * 0.5f) / ang; qs[0] = ax * s, qs[2] = az * s, qs[3] = cw_cos(ang * 0.5f); }
  /* sway in world axes: q = qs * qy */
  float q[4];
  qmul(qs, qy, q);
  float piv[3] = { 0, SP_PIVOT[t->sp] * t->s, 0 }, rp[3];
  qrot(qs, piv, rp);
  t3_vec3 pos = { t->x + piv[0] - rp[0], t->y + piv[1] - rp[1], t->z + piv[2] - rp[2] };
  if (t->rg == RG_CANYON && t->sp == SP_OAK) {
    /* The prevailing wind sets the whole tree at a slight angle.
     * Rotate the swaying crown and the trunk about the same root. */
    float a = .012f+.052f*t->phase/CW_TAU;
    float lean[4] = { 0,0,a,sqrtf(1-a*a) }, turned[4];
    qmul(lean,q,turned);
    memcpy(q,turned,sizeof q);
    float x = pos.x-t->x, y = pos.y-t->y;
    pos.x -= 2*a*(a*x+lean[3]*y);
    pos.y += 2*a*(lean[3]*x-a*y);
  }
  t3_mat4_compose(m, pos, (t3_quat){ q[0], q[1], q[2], q[3] }, (t3_vec3){ t->s, t->s, t->s });
}
/* ── the open ground broken up: big rock outcrops (Poly Haven scans, tools/make-scans.sh) out toward a region's rim and
 * mossy rock clusters through it, each seated on the lowest ground under it and sunk a little (no edge floats), with a
 * body, never on a path, a building, an object or the bot's way. Placed before the trees, which keep clear of them. */
typedef struct rockset { int rg; const char *file; int n; float hr, h, sink, scale_lo, scale_hi, rim_lo; } rockset;
static const rockset ROCKSETS[] = {
  { RG_MEADOW, "outcrop_a", 5, 2.6f, 4.2f, 0.6f, 0.8f, 1.15f, 0.55f },
  { RG_MEADOW, "outcrop_b", 4, 3.0f, 6.0f, 0.8f, 0.7f, 1.0f, 0.65f },
  { RG_MEADOW, "rock_moss_a", 10, 1.4f, 0.8f, 0.12f, 0.8f, 1.3f, 0.0f },
  { RG_MEADOW, "rock_moss_b", 10, 1.4f, 0.6f, 0.1f, 0.8f, 1.3f, 0.0f },
  { RG_SPIRE, "outcrop_a", 6, 2.6f, 4.2f, .6f, 1, 1.9f, .38f },
  { RG_SPIRE, "outcrop_b", 7, 3, 6, .8f, .9f, 1.65f, .42f },
  { RG_SPIRE, "rock_moss_a", 12, 1.4f, .8f, .12f, .8f, 1.6f, .14f },
  { RG_WOOD, "outcrop_b", 10, 3, 6, .8f, 1, 1.8f, .44f },
  { RG_WOOD, "outcrop_a", 10, 2.6f, 4.2f, .6f, .7f, 1.4f, .28f },
  { RG_WOOD, "rock_moss_a", 18, 1.4f, .8f, .12f, .85f, 1.7f, .06f },
};
static void place_rocksets(void) {
  for (int k = 0; k < (int)CW_ARRAY_LEN(ROCKSETS); k++) {
    const rockset *R = &ROCKSETS[k];
    const zone *zn = NULL;
    for (int i = 0; i < NZONES && !zn; i++) if (ZONES[i].region == R->rg) zn = &ZONES[i]; /* the region's first zone: its bowl */
    int placed = 0;
    for (int t = 0; t < 400 && placed < R->n; t++) {
      float a = hash01(k, t, 880) * CW_TAU, d = R->rim_lo + (1.05f - R->rim_lo) * hash01(k, t, 881);
      float x = zn->cx + cw_cos(a) * zn->rx * d, z = zn->cz + cw_sin(a) * zn->rz * d;
      int paint = 0, over = 0, blend = 0, zr = -1;
      land_ex(x, z, &paint, &zr, &over, &blend);
      if (zr != R->rg || paint == 2 || paint == 6 || blend > 20) continue;
      float s = R->scale_lo + (R->scale_hi - R->scale_lo) * hash01(k, t, 882), r = R->hr * s;
      bool ok = true;
      for (int i = 0; i < NRAMPS && ok; i++) { float rh; if (ramp_w(&RAMPS[i], x, z, &rh, NULL) > 0 || ramp_w(&RAMPS[i], x + r, z, &rh, NULL) > 0 || ramp_w(&RAMPS[i], x - r, z, &rh, NULL) > 0 || ramp_w(&RAMPS[i], x, z + r, &rh, NULL) > 0 || ramp_w(&RAMPS[i], x, z - r, &rh, NULL) > 0) ok = false; }
      if (!ok) continue;
      for (int i = 0; i < nbox && ok; i++) { const sbox *b = &BOX[i]; float rr = fmaxf(b->hx, b->hz) + r + 2.0f; if (dist2(x, z, b->cx, b->cz) < rr * rr) ok = false; }
      for (int i = 0; i < nprop && ok; i++) if (dist2(x, z, PROP[i].x, PROP[i].z) < (PROP[i].r + r + 1.5f) * (PROP[i].r + r + 1.5f)) ok = false;
      for (int i = 0; i < g_nobj && ok; i++) if (dist2(x, z, g_obj[i].x, g_obj[i].z) < (r + 5) * (r + 5)) ok = false;
      for (int i = 0; i < g_nfoe && ok; i++) if (dist2(x, z, g_foe[i].x, g_foe[i].z) < (r + 4) * (r + 4)) ok = false;
      for (int i = 0; i + 1 < g_nroute && ok; i++) {
        float ax = g_route[i].x, az = g_route[i].z, ex = g_route[i + 1].x - ax, ez = g_route[i + 1].z - az, l2 = ex * ex + ez * ez + 1e-6f;
        float u = cw_clampf(((x - ax) * ex + (z - az) * ez) / l2, 0, 1), qx = ax + ex * u - x, qz = az + ez * u - z;
        if (qx * qx + qz * qz < (r + 3.5f) * (r + 3.5f)) ok = false;
      }
      if (!ok) continue;
      prop_solid(R->rg, R->file, x, z, hash01(k, t, 883) * CW_TAU, s, r, R->sink * s, r * 0.8f, R->h * s);
      placed++;
    }
    cw_info("emberthrone: %d of %d %s", placed, R->n, R->file);
  }
}
static void build_flora(void) {
  place_rocksets();
  place_trees();
  /* Bucket once by region, species and tile. Prepending in reverse
   * preserves placement order, including the order of the float sums
   * used for the LOD centres. Zero terminates each one-based list. */
  enum { NT = WORLD_N / WOOD_TILE + 1, GROUPS = RG_COUNT * SP_COUNT * NT * NT };
  static tree SORTED[MAXTREE];
  static uint16_t head[GROUPS], next[MAXTREE];
  _Static_assert(MAXTREE <= UINT16_MAX, "tree indices must fit in the tile lists");
  memset(head, 0, sizeof head);
  for (int i = ntree - 1; i >= 0; i--) {
    const tree *t = &TREE[i];
    /* Split the winding forest and willow banks into smaller groups. One trunk
     * otherwise keeps a whole hillside or the opposite bank at full detail. */
    int edge = (t->rg == RG_WOOD || t->rg == RG_MARSH) ? WOOD_TILE : FLORA_TILE;
    int tx = (int)(t->x / edge), tz = (int)(t->z / edge);
    if ((unsigned)tx >= NT || (unsigned)tz >= NT) continue;
    int group = ((t->rg * SP_COUNT + t->sp) * NT + tz) * NT + tx;
    next[i] = head[group];
    head[group] = (uint16_t)(i + 1);
  }
  int k = 0;
  nfb = 0;
  for (int group = 0; group < GROUPS; group++) {
    if (!head[group]) continue;
    int first = k;
    float cx = 0, cz = 0, r = 0;
    for (int j = head[group]; j; j = next[j-1]) {
      const tree *t = &TREE[j-1];
      SORTED[k++] = *t;
      cx += t->x, cz += t->z;
    }
    int n = k - first;
    cx /= (float)n, cz /= (float)n;
    for (int i = first; i < k; i++) r = fmaxf(r, sqrtf(dist2(SORTED[i].x, SORTED[i].z, cx, cz)));
    if (nfb < MAXFB)
      FB[nfb++] = (fbatch){ .sp = SORTED[first].sp, .rg = SORTED[first].rg, .first = first,
                            .n = n, .cx = cx, .cz = cz, .r = r, .lod = -1 };
  }
  memcpy(TREE, SORTED, sizeof(tree) * (size_t)k);
  bool nocrown = getenv("ADV_PROBE_NOCROWNSHADOW") != NULL;
  bool separate = getenv("ADV_PROBE_FOLLOW_ALL") != NULL;
  for (int f = 0; f < nfb; f++) {
    fbatch *b = &FB[f];
    t3_object *o = prop_obj(SP_FILE[b->sp]);
    t3_object *fo = o ? t3_object_get_by_name(o, "CrownFar") : NULL, *mo = o ? t3_object_get_by_name(o, "CrownMid") : NULL;
    t3_mesh *tm = first_mesh(o ? t3_object_get_by_name(o, "Trunk") : NULL), *cm = first_mesh(o ? t3_object_get_by_name(o, "Crown") : NULL);
    t3_mesh *distant = o && !getenv("ADV_PROBE_FULLBARK") ? first_mesh(t3_object_get_by_name(o, "TrunkFar")) : NULL;
    if (tm && b->sp == SP_WILLOW)
      tm->materials[0]->color = (t3_color){ .38f, .29f, .25f };
    if (tm && b->sp == SP_BIRCH)
      tm->materials[0]->color = (t3_color){ 0.34f, 0.29f, 0.22f };
    t3_mesh *fm = fo ? first_mesh(fo) : cm, *mm = mo ? first_mesh(mo) : cm;
    char nm[40];
    snprintf(nm, sizeof nm, "Flora%d_%d_%d", b->rg, b->sp, f);
    b->node = cw_node_new("Node3D", nm);
    /* Attach after planar separation. All three crown LODs coincide by design. */
    for (int part = 0; part < 4; part++) { /* trunks, near/far/mid crowns */
      t3_mesh *src = part == 0 ? tm : part == 1 ? cm : part == 2 ? fm : mm;
      if (!src) continue;
      if ((part == 0 && getenv("ADV_PROBE_NOTRUNKS")) || (part == 1 && getenv("ADV_PROBE_NOCROWNS")) || (part == 2 && getenv("ADV_PROBE_NOFARCROWNS"))) continue; /* (perf probes) */
      t3_instanced_mesh *im = t3_instanced_mesh_new(src->geometry, src->materials[0], b->n);
      if (b->sp == SP_DEEPWOOD && !part) {
        t3_material *bark = t3_material_clone(src->materials[0]);
        bark->color = (t3_color){ .39f,.34f,.31f };
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = bark;
      } else if (b->rg == RG_CANYON) {
        t3_material *m = t3_material_clone(src->materials[0]);
        /* Amber on the open bank, copper under the high walls.
         * A single tint per grove keeps all three crown LODs in step. */
        float amber = smooth01(112,158,b->cz);
        m->color = !part ? (t3_color){ .415f,.32f,.24f } :
          b->sp == SP_OAK ? (t3_color){ 1.73f,.315f+.195f*amber,.085f+.055f*amber } :
          (t3_color){ 1.65f,.71f,.12f };
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = m;
      } else if (b->rg == RG_SPIRE) {
        t3_material *m = t3_material_clone(src->materials[0]);
        if (b->sp == SP_BIRCH)
          m->color = part ? (t3_color){ .78f,.85f,.47f } : (t3_color){ .21f,.205f,.19f };
        else
          m->color = part ? (t3_color){ .61f,.765f,.70f } : (t3_color){ .72f,.59f,.46f };
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = m;
      } else if (b->rg == RG_KEEP && (b->sp == SP_OAK || b->sp == SP_FIR)) {
        /* Copper crowns catch the key above the shaded evergreen bank.
         * Give the bark the same value at every distance. */
        t3_material *m = t3_material_clone(src->materials[0]);
        m->color = !part ? (t3_color){ .34f,.255f,.19f } :
          b->sp == SP_OAK ? (t3_color){ 1.62f,.218f,.052f } :
          (t3_color){ .56f,.82f,.91f };
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = m;
      } else if (b->rg == RG_MEADOW) {
        /* Keep the shaded orchard copper and open up to gold by the stair.
         * Sample the tile once so crown detail changes never shift hue. */
        t3_material *m = t3_material_clone(src->materials[0]);
        float gold = 1 - smooth01(220,275,b->cz);
        if (!part) {
          m->color = b->sp == SP_OAK ? (t3_color){ .49f,.385f,.30f } : (t3_color){ .26f,.225f,.19f };
          m->normal_scale = (t3_vec2){ .55f,.55f };
        } else {
          m->color = b->sp == SP_OAK ? (t3_color){ 1.25f+.27f*gold,.27f+.14f*gold,.055f+.045f*gold } :
            (t3_color){ 1.36f+.1f*gold,.64f+.09f*gold,.18f+.06f*gold };
        }
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = m;
      }
      /* The shadow texels cannot resolve the interior leaf cards. Use the
       * outer half for both cascades, leaving the visible canopy intact. */
      if (part == 1 && mm && mm != cm && !getenv("ADV_PROBE_FULLLEAVES"))
        t3_mesh_set_shadow_geometry(&im->mesh, mm->geometry);
      /* The distant branches and leaves are beyond the 40 m shadow range. */
      im->mesh.base.cast_shadow = part == 0 || ((part == 1 || part == 3) && !nocrown), im->mesh.base.receive_shadow = true;
      im->instance_matrix->usage = part == 1 || part == 3 ? T3_DYNAMIC_DRAW : T3_STATIC_DRAW;
      /* Far leaves stand still with the trunk. Both closer crowns sway
       * around the same pivot and only one is drawn at a time. Follow
       * each placement buffer once, including while the tile is hidden. */
      t3_instanced_mesh *source = part == 2 ? b->trunk : part == 3 ? b->crown : NULL;
      if (source && !separate) {
        t3_release(im->instance_matrix);
        im->instance_matrix = t3_retain(source->instance_matrix);
      } else {
        for (int i = 0; i < b->n; i++) {
          t3_mat4 m;
          crown_matrix(&TREE[b->first+i], 0, 0, &m);
          t3_instanced_mesh_set_matrix_at(im, i, &m);
        }
      }
      cw_node mn = cw_node_new("MeshInstance3D", part == 0 ? "Trunks" : part == 1 ? "Crowns" : part == 2 ? "FarCrowns" : "MidCrowns");
      cw_node_add_child(b->node, mn);
      cw_mesh3d_set_procedural(mn, &im->mesh);
      /* on the land as drawn: past the finest terrain level's reach the coarser levels draw a slope up to metres off
       * the height lookup each tree stands on, so a far tree on a hillside would float; the terrain moves every
       * instance by the drawn surface's offset under it (none near, where the crowns sway) */
      if ((!source || separate) && W_terrain && !getenv("ADV_PROBE_TREES_NOFOLLOW")) cw_terrain_follow(W_terrain, &im->mesh.base);
      if (part == 0) {
        b->trunk = im;
        /* The cached glTF retains the full bark. Let the shadow map and
         * distant tiles share the lighter index buffer and one transform. */
        b->bark = src->geometry;
        if (distant) t3_mesh_set_shadow_geometry(&im->mesh, distant->geometry);
      }
      else if (part == 1) b->crown = im, b->crown_n = mn;
      else if (part == 2) b->far = im, b->far_n = mn;
      else b->mid = im, b->mid_n = mn;
      t3_release(im);
    }
    if (o) t3_release(o);
  }
  if (getenv("ADV_PROBE_NOTREES")) for (int f = 0; f < nfb; f++) cw_node_set(FB[f].node, "visible", cw_val_bool(false));
  cw_info("emberthrone: %d trees in %d tiles", ntree, nfb);
}
/* Clumps at the feet of the field walls, spreading into the lanes.
 * One instance buffer per species, following the same ground as the trees. */
typedef struct planting { const char *file; int count; float size; } planting;
static void plant_beds(int rg, const float beds[][4], int nb, const planting *plants, int np);
static void hollow_gardens(void) {
  static const float beds[][4] = {
    {154,272,3,6}, {166,268,3.5f,7}, {154,261,3,6}, {166,257,3,4},
    {153,253,3,2}, {153,242,3.7f,5}, {167,238,3,5}, {154,230,3,5},
    {167,226,4,8}, {150,217,6,4}, {169,216,5,4}, {145,261,4,4},
    {173,258,3,6}, {179,239,5,4}, {142,244,6,3}
  };
  static const planting plants[] = {
    {"meadow_blades", 290, 1.38f}, {"fern", 7, 1.42f}, {"bush", 4, 1.44f},
    {"bush_flowers", 3, 1.24f}, {"flowers_b", 9, 1.7f}
  };
  plant_beds(RG_MEADOW, beds, CW_ARRAY_LEN(beds), plants, CW_ARRAY_LEN(plants));
}
static void downs_gardens(void) {
  static const float beds[][4] = {
    {180,394,2.9f,3}, {188,396,2.4f,4}, {182,399,2.8f,5},
    {191,402,3.5f,5}, {183,404,3.6f,5}, {192,408,3.1f,5},
    {186,409,3.1f,5}, {194,414,3.7f,5}, {187,415,3.2f,5},
    {196,419,3.6f,5}, {188,421,3.3f,5}, {197,425,3.6f,4}
  };
  static const planting plants[] = {
    {"meadow_blades",156,1.29f}, {"fern",5,1.38f}, {"flowers_b",14,1.94f}
  };
  plant_beds(RG_UNDER,beds,CW_ARRAY_LEN(beds),plants,CW_ARRAY_LEN(plants));
}
static void frost_grass(void) {
  /* Dry tussocks break through the thinner snow on the shoulders.
   * Leave the centre of the road and the two combat clearings bare. */
  static const float beds[][4] = {
    {313,132,3,4}, {321,128,4,2}, {333,114,4,2}, {340,118,5,2},
    {352,112,4,2}, {363,108,5,3}, {372,119,4,3}, {380,114,3,2},
    {387,116,3,3}, {391,128,5,2}, {397,118,5,3}, {400,128,3,4},
    {406,133,5,3}, {410,120,5,3}, {417,121,4,3}, {420,135,5,2},
    {424,113,3,3}, {429,124,3,3}, {433,104,4,4}, {440,118,4,3},
    {449,111,4,3}, {456,106,3,2}, {459,96,4,2}, {433,135,3,4},
    {408,108,5,3}, {393,101,4,3}, {379,92,6,3}, {366,99,6,2},
    {437,123,4,1.7f}, {442,126,3,2}, {445,115,2,2},
    {363,89,5,2}, {356,94,4,1.5f}, {349,84,7,2}, {340,81,5,2},
    {335,87,6,2}, {322,74,6,2}, {316,80,3,2}, {308,69,4,2},
    {301,66,4,2}, {295,74,3,1.4f}
  };
  static const planting plants[] = { {"grass_dry", 106, .84f} };
  plant_beds(RG_HEIGHTS, beds, CW_ARRAY_LEN(beds), plants, CW_ARRAY_LEN(plants));
}
static void wood_gardens(void) {
  /* Ferns fill the damp hollows under the caps. Leave a winding strip
   * of low moss between beds so feet and dropped items stay visible. */
  static const float beds[][4] = {
    {411,300,6,3}, {422,318,8,4}, {429,323,6,5}, {430,310,5,4},
    {439,313,6,4}, {443,328,5,3}, {449,318,4,3}, {456,335,8,4},
    {462,326,4,3}, {469,341,6,4}, {472,327,6,4}, {479,353,7,5},
    {481,336,5,4}, {489,356,6,4}, {496,342,6,5}, {501,348,6,3},
    {503,364,5,3}, {512,356,5,4}
  };
  static const planting plants[] = {
    {"meadow_blades", 114, 1.05f}, {"fern", 15, 1.82f}, {"flowers_b", 8, 1.48f}
  };
  plant_beds(RG_WOOD, beds, CW_ARRAY_LEN(beds), plants, CW_ARRAY_LEN(plants));
}
static void plant_beds(int rg, const float beds[][4], int nb, const planting *plants, int np) {
  for (int p = 0; p < np; p++) {
    t3_object *o = prop_obj(plants[p].file);
    t3_mesh *src = o ? first_mesh(o) : NULL;
    if (!src) { if (o) t3_release(o); continue; }
    static t3_mat4 instances[4350]; /* largest batch, the meadow grasses */
    if (nb * plants[p].count > (int)CW_ARRAY_LEN(instances)) { t3_release(o); continue; }
    int count = 0;
    for (int b = 0; b < nb; b++) {
      const float *bed = beds[b];
      for (int j = 0; j < plants[p].count; j++) {
        int key = 1700 + p * 7;
        float a = CW_TAU * hash01(b, j, key);
        float r = sqrtf(hash01(b, j, key + 1));
        float x = bed[0] + r * bed[2] * cw_cos(a), z = bed[1] + r * bed[3] * cw_sin(a);
        if (rg == RG_UNDER) {
          /* Drift in patches, with bare gravel between them. */
          float drift = fbm(x/4,z/6,1948,2);
          if (drift < .42f || (p == 1 && drift < .56f)) continue;
        }
        if (rg == RG_HEIGHTS) {
          float u = x-bed[0];
          z = bed[1]+(z-bed[1])*.81f+.29f*u+.62f*cw_sin(u*1.26f+b);
          if (x<376 && fabsf(pass_offset(x,z))<2.6f) continue;
          if (frost_road(x,z)>.22f || fbm(x/2,z/3,8019,2)<.34f) continue;
        }
        if (rg == RG_WOOD && wood_trail(x,z) > .35f) continue;
        int paint;
        land(x, z, &paint, NULL);
        if (paint == 2 || (rg == RG_MEADOW && fabsf(x - 160) < 2) || land_slope(x, z) > 0.64f) continue;
        float y = world_height(x,z);
        if (world_ground(x, z, y + 2) > y + 0.1f) continue;
        float s = plants[p].size * (0.72f + 0.6f * hash01(b, j, key + 2));
        if (p == 0) s *= 1.2f - 0.56f * r;
        float half = CW_PI * hash01(b, j, key + 3);
        float height = rg == RG_HEIGHTS ? s*(1.1f+.64f*hash01(b,j,key+4)) : s;
        t3_mat4_compose(&instances[count++], (t3_vec3){x,y - 0.045f * s,z},
          (t3_quat){0,cw_sin(half),0,cw_cos(half)}, (t3_vec3){s,height,s});
      }
    }
    if (count) {
      t3_instanced_mesh *im = t3_instanced_mesh_new(src->geometry, src->materials[0], count);
      for (int i = 0; i < count; i++) t3_instanced_mesh_set_matrix_at(im, i, &instances[i]);
      if (rg == RG_HEIGHTS) {
        /* Pale stems catch light reflected by the snow. */
        t3_material *straw = t3_material_clone(src->materials[0]);
        straw->color = (t3_color){ 2.12f, 2.21f, 2.56f };
        straw->emissive = (t3_color){ .022f, .016f, .014f };
        straw->emissive_intensity = 1;
        t3_release(im->mesh.materials[0]);
        im->mesh.materials[0] = straw;
      }
      im->mesh.base.cast_shadow = rg == RG_MEADOW && (p == 2 || p == 3);
      im->mesh.base.receive_shadow = true;
      cw_node node = cw_node_new("MeshInstance3D", plants[p].file);
      cw_node_add_child(W_region_node[rg], node);
      cw_mesh3d_set_procedural(node, &im->mesh);
      cw_terrain_follow(W_terrain, &im->mesh.base);
      t3_release(im);
    }
    t3_release(o);
  }
}
static void attach_flora(void) {
  hollow_gardens();
  frost_grass();
  downs_gardens();
  wood_gardens();
  for (int f = 0; f < nfb; f++) cw_node_add_child(W_region_node[FB[f].rg], FB[f].node);
}
/* the trees' level of detail from the camera, every frame (render only): full crowns near, the middle and far crowns farther,
 * nothing past FLORA_FAR (the fog has them by then) */
/* the cliffs' rock and ledge plant tiles (build_cliffs): the far class to CLIFF_FAR, the near class and the plants to
 * CLIFF_NEAR (each rock seated for the terrain levels that draw the land out to its class's distance) */
#define CLIFF_NEAR 120.0f
#define CLIFF_FAR 300.0f
typedef struct cbatch {
  int kind, rg, first, n, far;
  float cx, cz, r;
  cw_node node;
  bool shown;
  t3_mesh *mesh;
  t3_geometry **level; /* borrowed from the cached cliffs glTF */
} cbatch;
#define MAXCB 2048
static cbatch CB[MAXCB];
static int ncb;
struct cw_terrain *world_terrain(void) { return W_terrain; }
static void tile_geometry(t3_mesh *m, t3_geometry *g) {
  if (m->geometry == g) return;
  t3_retain(g);
  t3_release(m->geometry);
  m->geometry = g;
}
void world_flora_lod(float x, float y, float z) {
  static int off = -1;
  if (off < 0) off = getenv("ADV_PROBE_NOTREES") != NULL;
  bool full = cw_test_env("ADV_PROBE_FULLCLIFFS") != NULL;
  /* A high camera looks across the valley at exposed ridges. Keep their
   * silhouettes longer as the player climbs above the forest canopy. */
  float reach = lerpf(45, 145, smooth01(25, 42, y));
  for (int c = 0; c < ncb; c++) {
    cbatch *b = &CB[c];
    float d = sqrtf(dist2(x, z, b->cx, b->cz)) - b->r;
    bool on = d < (b->far ? CLIFF_FAR : CLIFF_NEAR);
    /* The closest edge of the tile protects nearby ledges and their shadows. */
    if (on && b->mesh) tile_geometry(b->mesh, b->level[full || d < reach ? 0 : d < 2*reach ? 1 : 2]);
    if (on != b->shown) cw_node_set(b->node, "visible", cw_val_bool(on)), b->shown = on;
  }
  if (off) return;
  for (int f = 0; f < nfb; f++) {
    fbatch *b = &FB[f];
    float d = sqrtf(dist2(x, z, b->cx, b->cz)) - b->r;
    int lod = d < FLORA_MID ? 0 : d < FLORA_NEAR ? 1 : d < FLORA_FAR ? 2 : 3;
    if (lod == b->lod) continue;
    b->lod = lod;
    cw_node_set(b->node, "visible", cw_val_bool(lod < 3));
    if (b->trunk && b->trunk->mesh.shadow_geometry && lod < 3) {
      t3_mesh *m = &b->trunk->mesh;
      tile_geometry(m, lod ? m->shadow_geometry : b->bark);
    }
    if (b->crown_n.id) cw_node_set(b->crown_n, "visible", cw_val_bool(lod == 0));
    if (b->mid_n.id) cw_node_set(b->mid_n, "visible", cw_val_bool(lod == 1));
    if (b->far_n.id) cw_node_set(b->far_n, "visible", cw_val_bool(lod == 2));
  }
}
/* the wind, every frame (render only): the full crowns of the live regions turn about the tops of their trunks */
void world_wind(float t) {
  static float last = -1;
  static int still = -1;
  if (still < 0) still = getenv("ADV_PROBE_NOWIND") != NULL;
  if (still) return;
  if (t - last < 1.0f / 40) return; /* (40 updates a second is smooth for a sway) */
  last = t;
  for (int f = 0; f < nfb; f++) {
    fbatch *b = &FB[f];
    t3_instanced_mesh *sw = b->lod == 0 ? b->crown : b->lod == 1 ? b->mid : NULL; /* (the near and the middle crowns sway) */
    if (!sw || !((g_world_paged >> b->rg) & 1)) continue;
    float amp = SP_SWAY[b->sp];
    for (int i = 0; i < b->n; i++) {
      const tree *tr = &TREE[b->first + i];
      float ph = tr->phase + tr->x * 0.05f;
      float gust = 0.64f + 0.36f * cw_sin(t * 0.7f - (0.8f * tr->x + 0.6f * tr->z) / 14);
      float sx = amp * gust * (cw_sin(t * 1.3f + ph) + 0.35f * cw_sin(t * 2.9f + ph * 1.7f)), sz = amp * 0.4f * cw_sin(t * 1.1f + ph * 0.6f);
      t3_mat4 m;
      crown_matrix(tr, sz, sx, &m);
      t3_instanced_mesh_set_matrix_at(sw, i, &m);
    }
    sw->instance_matrix->version++;
  }
}
/* every shown tree's foot (its trunk instance as drawn: placed on the height lookup, moved by cw_terrain_follow) against the
 * land as the terrain drew it for the last update's camera (ADV_TREE_DRAWN_CHECK: tests/emberthrone-grounding.mjs; the
 * control, ADV_PROBE_TREES_NOFOLLOW=1, leaves the trees on the lookup and must find the far ones on slopes floating) */
int world_tree_drawn_check(int *shown, float *worst) {
  int bad = 0;
  *shown = 0, *worst = 0;
  for (int f = 0; W_terrain && f < nfb; f++) {
    fbatch *b = &FB[f];
    if (!b->trunk || b->lod < 0 || b->lod >= 3) continue;
    for (int i = 0; i < b->n; i++) {
      const tree *tr = &TREE[b->first + i];
      t3_mat4 m;
      t3_instanced_mesh_get_matrix_at(b->trunk, i, &m);
      float gap = m.e[13] + 0.25f * tr->s - cw_terrain_drawn_height_at(W_terrain, tr->x, tr->z);
      (*shown)++;
      if (gap > 0.03f) bad++;
      if (gap > *worst) *worst = gap;
    }
  }
  return bad;
}
int world_tree_check(float *worst) {
  int bad = 0;
  for (int i = 0; i < ntree; i++) {
    float gap = TREE[i].y - world_height(TREE[i].x, TREE[i].z);
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: tree %d floats %.3f m at (%.1f, %.1f)", i, gap, TREE[i].x, TREE[i].z); }
    if (gap > *worst) *worst = gap;
  }
  return bad;
}

/* ── cliffs: the kit's painted rocks heaped over the steep faces and at their feet (drawn only) ─────────────────────
 * Every face of the land steeper than 35 degrees is built over with rocks (cliff_a..c: the Stylized Nature kit's three,
 * a metre high at scale 1; crag_a..c the same three in its desert stone for the canyon and the keep; tools/
 * make-stylized.mjs): each its own size (2 to 7 m), stretch and turn, leaned most of the way out along the face (so
 * the face reads as broken rock in ledges and overhangs, never one painted plane), overlapping the next; each tinted
 * by its region and a little lighter or darker, warmer or cooler than the next. Along the foot of a face, talus: rocks
 * the face has shed, nearly upright. Grass, ferns and bushes grow on the flatter rock tops (the ledges).
 *
 * Seated against the drawn land, not the height lookup: the terrain draws in levels (CDLOD), level L a grid 2^L metres
 * apart, so a far face is drawn metres from its true place. Each rock's base (its middle, two rings round its foot at
 * the height the kit's rounded bottoms reach) is put under the land as EVERY level that can draw it at the distances the
 * rock shows draws it (drawn_h: that level's triangles over the same samples; a morph between two levels lies between
 * them): to 300 m (levels 0..3) when that buries it no more than half, else to 120 m (levels 0..2), else not at all.
 * Nothing stands over walkable ground (a face rock's body above the land only over ground steeper than 27 degrees) or
 * on a path, a building, a prop, an object or the bot's way. No bodies: the land's own collider is the wall. Drawn
 * instanced per piece and region in 64 m tiles, culled by tile at their class's distance; world_cliff_check re-checks
 * every base against every level (tests/emberthrone-grounding.mjs, with a control placed by the height lookup). */
#define NPIECE 6
#define MAXCLIFF 24576
typedef struct cliff { float x, y, z, q[4], sx, sy, sz, col[3]; int piece, rg, far, kind, original; } cliff;
static cliff CL[MAXCLIFF];
static int ncl;
static const float CLIFF_HALF[3][2] = { { 0.714f, 0.661f }, { 0.802f, 0.652f }, { 0.737f, 0.749f } }; /* each piece's half width and depth a metre of height (centred on its origin) */
static const float CLIFF_TOP[3] = { 0.985f, 0.943f, 0.975f }; /* its top over its middle, a metre of height */
/* the region's stone: the desert set (crag) or the grey (cliff), and its tint */
static const bool CLIFF_SAND[RG_COUNT] = { [RG_CANYON] = true, [RG_KEEP] = true };
static const float CLIFF_TINT[RG_COUNT][3] = {
  [RG_MEADOW] = { 1.0f, 0.98f, 0.94f }, [RG_CANYON] = { 1.0f, 0.9f, 0.82f }, [RG_MARSH] = { 0.86f, 0.88f, 0.82f }, [RG_KEEP] = { 0.9f, 0.72f, 0.64f },
  [RG_HEIGHTS] = { 0.96f, 0.98f, 1.04f }, [RG_UNDER] = { 0.78f, 0.76f, 0.74f }, [RG_SPIRE] = { 0.94f, 0.94f, 0.9f }, [RG_WOOD] = { 0.66f, 0.76f, 0.74f },
};
/* the plants on the ledges: per region two of the kit's foliage (bush, fern, grass_tall, grass_wispy, plant) */
enum { LP_BUSH, LP_FERN, LP_GRASS, LP_WISPY, LP_PLANT, LP_COUNT };
static const char *const LP_FILE[LP_COUNT] = { "bush", "fern", "grass_tall", "grass_wispy", "plant" };
static const int LEDGE_PLANT[RG_COUNT][2] = {
  [RG_MEADOW] = { LP_BUSH, LP_GRASS }, [RG_CANYON] = { LP_WISPY, LP_BUSH }, [RG_MARSH] = { LP_FERN, LP_GRASS }, [RG_KEEP] = { LP_WISPY, LP_WISPY },
  [RG_HEIGHTS] = { LP_WISPY, LP_FERN }, [RG_UNDER] = { LP_FERN, LP_FERN }, [RG_SPIRE] = { LP_GRASS, LP_BUSH }, [RG_WOOD] = { LP_FERN, LP_PLANT },
};
static const float LP_SCALE[LP_COUNT] = { 1.0f, 6.0f, 1.3f, 1.3f, 1.6f };
typedef struct ledge { float x, y, z, yaw, s; int kind, rg, rock; } ledge;
#define MAXLEDGE 8192
static ledge LG[MAXLEDGE];
static int nlg;
static float land_slope(float x, float z) {
  float dx = land(x + 1, z, NULL, NULL) - land(x - 1, z, NULL, NULL), dz = land(x, z + 1, NULL, NULL) - land(x, z - 1, NULL, NULL);
  return sqrtf(dx * dx + dz * dz) * 0.5f;
}
/* the same from the terrain's samples (cheaper than the analytic land, and what the collider is) */
static float tslope(float x, float z) {
  float dx = world_height(x + 1, z) - world_height(x - 1, z), dz = world_height(x, z + 1) - world_height(x, z - 1);
  return sqrtf(dx * dx + dz * dz) * 0.5f;
}
static bool route_clear(float x, float z, float r) {
  for (int i = 0; i + 1 < g_nroute; i++) {
    float ax = g_route[i].x, az = g_route[i].z, ex = g_route[i + 1].x - ax, ez = g_route[i + 1].z - az, l2 = ex * ex + ez * ez + 1e-6f;
    float t = cw_clampf(((x - ax) * ex + (z - az) * ez) / l2, 0, 1), qx = ax + ex * t - x, qz = az + ez * t - z;
    if (qx * qx + qz * qz < r * r) return false;
  }
  for (int i = 0; i < NRAMPS; i++) { /* every path and stair, walked or not */
    float rh, along;
    float w = ramp_w(&RAMPS[i], x, z, &rh, &along);
    (void)w;
    float ex = RAMPS[i].bx - RAMPS[i].ax, ez = RAMPS[i].bz - RAMPS[i].az, t = cw_clampf(along, 0, 1);
    float qx = RAMPS[i].ax + ex * t - x, qz = RAMPS[i].az + ez * t - z, lim = RAMPS[i].hw + RAMPS[i].edge + r;
    if (qx * qx + qz * qz < lim * lim) return false;
  }
  return true;
}
/* the land as terrain level L draws it: that level's grid (2^L samples apart) split into triangles the way every level
 * splits its quads (the diagonal from the (x, z + 1) corner to the (x + 1, z) corner) */
static float drawn_samp(int ix, int iz) { return world_height((float)CW_CLAMP(ix, 0, WORLD_N), (float)CW_CLAMP(iz, 0, WORLD_N)); }
static float drawn_h(int L, float x, float z) {
  const int s = 1 << L;
  float fx = x / (float)s, fz = z / (float)s, gx = floorf(fx), gz = floorf(fz), u = fx - gx, v = fz - gz;
  int cx = (int)gx * s, cz = (int)gz * s;
  float h00 = drawn_samp(cx, cz), h10 = drawn_samp(cx + s, cz), h01 = drawn_samp(cx, cz + s), h11 = drawn_samp(cx + s, cz + s);
  return u + v <= 1 ? h00 + u * (h10 - h00) + v * (h01 - h00) : h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11);
}
/* a point of a rock in the world from its own unit frame (u, w: across its footprint, -1..1; y: up its height, 0..1) */
static void rock_pt(const cliff *c, float u, float y, float w, float *o) {
  const int pc = c->piece % 3;
  float l[3] = { u * CLIFF_HALF[pc][0] * c->sx, y * c->sy, w * CLIFF_HALF[pc][1] * c->sz };
  qrot(c->q, l, o);
  o[0] += c->x, o[1] += c->y, o[2] += c->z;
}
/* how far the rock's base stands over the land as drawn by levels 0..lmax (> 0: that far out; the base points: its
 * middle, a ring at half its radius 4 cm up and one at its rim as high as the kit's rounded bottoms reach) */
static float rock_base_gap(const cliff *c, int lmax) {
  float worst = -1e30f, p[3];
  for (int k = -1; k < 16; k++) {
    float a = (float)(k & 7) / 8 * CW_TAU, r = k < 0 ? 0 : k < 8 ? 0.5f : 0.95f, y = k < 0 ? 0 : k < 8 ? 0.04f : 0.18f;
    rock_pt(c, r * cw_cos(a), y, r * cw_sin(a), p);
    for (int L = 0; L <= lmax; L++) worst = fmaxf(worst, p[1] - drawn_h(L, p[0], p[2]));
  }
  return worst;
}
/* seat a rock: sunk straight down until its base is 5 cm under every level to `lmax`; returns how far it sank */
static float rock_seat(cliff *c, int lmax) {
  float g = rock_base_gap(c, lmax) + 0.05f;
  if (g > 0) c->y -= g;
  return g > 0 ? g : 0;
}
/* a face rock clear of the buildings (their boxes as turned boxes, a metre round), the props, the objects and the foes;
 * the paths and the bot's way need no more room than their own (rock_over_walkable keeps every rock off level ground) */
static bool face_clear(float x, float z, float r) {
  for (int i = 0; i < nbox; i++) {
    const sbox *b = &BOX[i];
    float dx = x - b->cx, dz = z - b->cz, c = cw_cos(b->yaw), s = cw_sin(b->yaw);
    float lx = fabsf(dx * c - dz * s) - b->hx, lz = fabsf(dx * s + dz * c) - b->hz;
    float d = sqrtf(fmaxf(lx, 0) * fmaxf(lx, 0) + fmaxf(lz, 0) * fmaxf(lz, 0));
    if (d < r + 1.0f) return false;
  }
  for (int i = 0; i < nprop; i++) if (dist2(x, z, PROP[i].x, PROP[i].z) < (PROP[i].r + r + 1) * (PROP[i].r + r + 1)) return false;
  for (int i = 0; i < g_nobj; i++) if (dist2(x, z, g_obj[i].x, g_obj[i].z) < (r + 4) * (r + 4)) return false;
  for (int i = 0; i < g_nfoe; i++) if (dist2(x, z, g_foe[i].x, g_foe[i].z) < (r + 3) * (r + 3)) return false;
  return true;
}
/* a face rock's body over walkable ground: any point of it above the land where the land is gentler than 27 degrees */
static bool rock_over_walkable(const cliff *c) {
  float p[3];
  for (int k = 0; k < 17; k++) {
    float a = (float)(k & 7) / 8 * CW_TAU, r = k == 16 ? 0 : 1, y = k == 16 ? 0.95f : k < 8 ? 0.35f : 0.75f;
    rock_pt(c, r * cw_cos(a), y, r * cw_sin(a), p);
    if (p[0] < 1 || p[2] < 1 || p[0] > WORLD_N - 1 || p[2] > WORLD_N - 1) return true;
    if (p[1] > world_height(p[0], p[2]) + 0.05f && tslope(p[0], p[2]) < 0.5f) return true;
  }
  return false;
}
/* a rock of piece pc at (x, z): turned by yaw, leaned by `lean` (0 upright .. 1 square to the land) toward the land's
 * normal there, its base on the land; seated for the far class when that buries it no more than `bury` of its height
 * (and no deeper than the near class by more than a fifth), else for the near class; false when neither holds */
static bool rock_make(cliff *c, int rg, int pc, float x, float z, float yaw, float lean, float sx, float sy, float sz, float bury) {
  float dx = (world_height(x + 1, z) - world_height(x - 1, z)) * 0.5f, dz = (world_height(x, z + 1) - world_height(x, z - 1)) * 0.5f;
  float n[3] = { -dx * lean, 1, -dz * lean }, nl = sqrtf(n[0] * n[0] + 1 + n[2] * n[2]);
  n[0] /= nl, n[1] /= nl, n[2] /= nl;
  float qt[4] = { n[2], 0, -n[0], 1 + n[1] }, ql = sqrtf(qt[0] * qt[0] + qt[2] * qt[2] + qt[3] * qt[3]);
  for (int i = 0; i < 4; i++) qt[i] /= ql;
  float qy[4] = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) };
  *c = (cliff){ x, world_height(x, z), z, { 0 }, sx, sy, sz, { 1, 1, 1 }, pc + (CLIFF_SAND[rg] ? 3 : 0), rg, 1, 0 };
  qmul(qt, qy, c->q);
  cliff near = *c;
  float sf = rock_seat(c, 3), sn = rock_seat(&near, 2);
  if (sf <= bury * sy && sf <= sn + 0.2f * sy) return true;
  if (sn > bury * sy) return false;
  *c = near, c->far = 0;
  return true;
}
/* Sloping slabs lean well beyond their feet. Test the exposed stem in
 * the slab's own frame before planting anything on its ledge. */
static bool crosses_stem(const cliff *c) {
  if (c->rg != RG_WOOD) return false;
  int pc = c->piece % 3;
  float inverse[4] = {-c->q[0], -c->q[1], -c->q[2], c->q[3]};
  for (int i = 0; i < ntree; i++) {
    const tree *t = &TREE[i];
    if (t->sp != SP_GLOWCAP || t->s < .52f || dist2(t->x,t->z,c->x,c->z) > 20*20) continue;
    for (int j = 1; j <= 6; j++) {
      float v[3] = {t->x-c->x, t->y + .5f*j*t->s - c->y, t->z-c->z}, p[3];
      qrot(inverse,v,p);
      float r = .52f*t->s;
      if (p[1] >= -r && p[1] <= c->sy+r && fabsf(p[0]) <= c->sx*CLIFF_HALF[pc][0]+r &&
          fabsf(p[2]) <= c->sz*CLIFF_HALF[pc][1]+r) return true;
    }
  }
  return false;
}
static void rock_tint(cliff *c, int ix, int iz) {
  float b = 0.84f + 0.28f * hash01(ix, iz, 1221), w = (hash01(ix, iz, 1222) - 0.5f) * 0.08f;
  for (int i = 0; i < 3; i++) c->col[i] = CLIFF_TINT[c->rg][i] * b * (1 + (i == 0 ? w : i == 2 ? -w : 0));
}
/* The cliffs' rocks, placed in rows of the world a call (place_cliffs_step) so the loading screen draws between them:
 * the faces' rows, then the talus's, in the order they were always placed (each appends to the rocks and plants), the
 * row's coordinate carried from call to call as it was summed before. */
#define PC_MS 20.0 /* a call's rows end once this long has passed (7 ms a row on a fast machine) */
static double pc_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6;
}
static struct { int phase; float gz; int n_steep, n_clear, n_seat, n_walk, nface; } PC;
static bool place_cliffs_step(void) {
  const char *fb = getenv("ADV_FLOAT_BUG");
  const double t_end = pc_now() + PC_MS;
  /* the faces: a rock every 2.7 m or so over ground steeper than 35 degrees */
  const float FSTEP = 2.7f;
  if (PC.phase == 0) ncl = nlg = 0, PC.gz = 6, PC.n_steep = PC.n_clear = PC.n_seat = PC.n_walk = 0, PC.phase = 1;
  if (PC.phase == 1) {
    for (int rows = 0; PC.gz < WORLD_N - 6 && (!rows || pc_now() < t_end); PC.gz += FSTEP, rows++) {
      const float gz = PC.gz;
      for (float gx = 6; gx < WORLD_N - 6; gx += FSTEP) {
        int ix = (int)(gx * 3), iz = (int)(gz * 3);
        float x = gx + (hash01(ix, iz, 1301) - 0.5f) * FSTEP * 0.9f, z = gz + (hash01(ix, iz, 1302) - 0.5f) * FSTEP * 0.9f;
        if (ncl >= MAXCLIFF - 2 || tslope(x, z) < 0.65f || hash01(ix, iz, 1303) > 0.9f) continue;
        PC.n_steep++;
        int rg = world_region_at(x, z);
        float s = hash01(ix, iz, 1304) < 0.12f ? 5 + 2.5f * hash01(ix, iz, 1305) : 2.2f + 2.6f * hash01(ix, iz, 1305);
        float sx = s * (0.9f + 0.5f * hash01(ix, iz, 1306)), sz = s * (0.9f + 0.5f * hash01(ix, iz, 1307)), sy = s * (0.8f + 0.4f * hash01(ix, iz, 1308));
        float r = fmaxf(0.8f * sx, 0.75f * sz);
        if (!route_clear(x, z, 1.0f) || !face_clear(x, z, r)) { PC.n_clear++; continue; }
        cliff c;
        if (!rock_make(&c, rg, (int)(hash01(ix, iz, 1309) * 3) % 3, x, z, hash01(ix, iz, 1310) * CW_TAU, 0.8f + 0.2f * hash01(ix, iz, 1311), sx, sy, sz, 0.6f)) { PC.n_seat++; continue; }
        if (crosses_stem(&c)) continue;
        if (rock_over_walkable(&c)) { PC.n_walk++; continue; }
        c.kind = 1;
        rock_tint(&c, ix, iz);
        CL[ncl++] = c;
        /* a plant on a ledge: the rock's top facing up enough to hold soil */
        float up[3], top[3];
        qrot(c.q, (float[3]){ 0, 1, 0 }, up);
        if (!(rg==RG_HEIGHTS && c.y>30) && up[1] > 0.72f && hash01(ix, iz, 1312) < 0.4f && nlg < MAXLEDGE) {
          rock_pt(&c, 0, CLIFF_TOP[c.piece % 3] * 0.88f, 0, top);
          int kind = LEDGE_PLANT[rg][hash01(ix, iz, 1313) < 0.6f ? 0 : 1];
          LG[nlg++] = (ledge){ top[0], top[1], top[2], hash01(ix, iz, 1314) * CW_TAU, LP_SCALE[kind] * (0.7f + 0.6f * hash01(ix, iz, 1315)), kind, rg, ncl - 1 };
        }
      }
    }
    if (PC.gz < WORLD_N - 6) return false;
    PC.nface = ncl;
    cw_info("emberthrone: face candidates %d: %d not clear, %d too deep to seat, %d over walkable ground", PC.n_steep, PC.n_clear, PC.n_seat, PC.n_walk);
    PC.gz = 8, PC.phase = 2;
    return false;
  }
  /* the talus: where the land rises steeper than 45 degrees within a few metres uphill, rocks along the foot */
  const float STEP = 3.2f;
  if (PC.phase == 2) {
    for (int rows = 0; PC.gz < WORLD_N - 8 && (!rows || pc_now() < t_end); PC.gz += STEP, rows++) {
      const float gz = PC.gz;
      for (float gx = 8; gx < WORLD_N - 8; gx += STEP) {
        int ix = (int)gx, iz = (int)gz;
        float x = gx + (hash01(ix, iz, 1201) - 0.5f) * STEP * 0.8f, z = gz + (hash01(ix, iz, 1202) - 0.5f) * STEP * 0.8f;
        if (ncl >= MAXCLIFF - 2) continue;
        int rg = world_region_at(x, z);
        float s0 = land_slope(x, z);
        if (s0 < 0.25f || s0 > 0.75f) continue;
        float gx2 = land(x + 1, z, NULL, NULL) - land(x - 1, z, NULL, NULL), gz2 = land(x, z + 1, NULL, NULL) - land(x, z - 1, NULL, NULL), gl = sqrtf(gx2 * gx2 + gz2 * gz2) + 1e-6f;
        float up = 0;
        for (int k = 2; k <= 6; k += 2) up = fmaxf(up, land_slope(x + gx2 / gl * (float)k, z + gz2 / gl * (float)k));
        if (up < 1.0f || hash01(ix, iz, 1212) > 0.75f) continue;
        int piece = (int)(hash01(ix, iz, 1203) * 3) % 3;
        float s = 1.6f + 3.2f * hash01(ix, iz, 1204);
        float sx = s * (0.9f + 0.5f * hash01(ix, iz, 1205)), sz = s * (0.9f + 0.5f * hash01(ix, iz, 1206)), sy = s * (0.7f + 0.5f * hash01(ix, iz, 1207));
        float r = fmaxf(CLIFF_HALF[piece][0] * sx, CLIFF_HALF[piece][1] * sz);
        if (!route_clear(x, z, r + 3) || !clear_of_things(x, z)) continue;
        cliff c;
        if (!rock_make(&c, rg, piece, x, z, hash01(ix, iz, 1208) * CW_TAU, 0.15f, sx, sy, sz, 0.6f)) continue;
        if (c.y > world_height(x, z) - 0.3f * sy) c.y = world_height(x, z) - 0.3f * sy; /* (sunk a third at least: shed, not set down) */
        if (crosses_stem(&c)) continue;
        rock_tint(&c, ix, iz);
        CL[ncl++] = c;
      }
    }
    if (PC.gz < WORLD_N - 8) return false;
    PC.phase = 3;
  }
  /* Offset shelves frame each bend of the marsh cutting. Keep them
   * on steep ground, embedded at both near and distant terrain levels. */
  for (int j = 0; j < 44 && ncl < MAXCLIFF; j++) {
    float x = 323 + j*1.78f + hash01(j,0,1922)*1.6f;
    float side = (j%7 < 3 ? -1 : 1);
    float axis = 282 + (x-360)*(x<360 ? 2.f/3 : .5f);
    float w = 1.6f+2.75f*hash01(j,2,1922), h = 4.6f+8.6f*hash01(j,3,1922);
    /* A thin slab, long axis parallel to the contour. Find the low
     * edge of the face before trying progressively higher ledges. */
    for (float d = 4.75f; d < 14; d += .75f) {
      float z = axis + d*side;
      if (tslope(x,z)<.68f || !face_clear(x,z,w)) continue;
      cliff c;
      float yaw = (x<360 ? -.59f : -.46f) + .26f*(hash01(j,0,1919)-.5f);
      if (!rock_make(&c,RG_WOOD,j%3,x,z,yaw,.015f,w,h,1.24f+.16f*w,.75f) ||
          rock_over_walkable(&c)) continue;
      rock_tint(&c,j,1923);
      CL[ncl++] = c;
      break;
    }
  }
  /* Wind-carved fins rise in pairs and split along the ravine. Place their
   * toes clear of the routes, with collision inside each sandstone core. */
  static const float fins[][5] = {
    {127, 169, 11, 26, 0.42f}, {136, 167, 7, 19, 0.65f},
    {179, 162, 8, 16, -0.4f}, {185, 169, 13, 34, -0.25f},
    {194, 155, 10, 24, -0.35f}, {122, 151, 9, 35, 0.2f},
    {134, 137, 8, 17, 0.8f}, {141, 131, 7, 13, 0.4f},
    {146, 109, 9, 29, 0.7f}, {135, 101, 11, 38, 0.35f},
    {178, 100, 10, 21, -0.65f}, {188, 95, 11, 32, -0.3f},
    {122, 81, 13, 58, 0.6f}, {130, 72, 10, 46, 0.12f},
    {185, 65, 10, 35, -0.3f}, {194, 73, 14, 52, -0.55f},
    {139, 40, 13, 54, 0.18f}, {173, 38, 10, 42, -0.3f},
    /* Broken, lower shelves between the free-standing fins. */
    {139,154,6,6,.48f}, {142,139,5,5,-.31f}, {138,125,7,9,.7f},
    {183,149,7,7,-.37f}, {192,144,5,6,.25f}, {200,127,8,11,-.6f},
    {180,109,6,6,.47f}, {174,111,4,4,-.32f},
    {225,103,7,24,.41f}, {229,113,10,19,-.3f}, {222,118,5,8,.64f}
  };
  for (int j = 0; j < (int)CW_ARRAY_LEN(fins); j++) {
    float x = fins[j][0], z = fins[j][1], w = fins[j][2], h = fins[j][3], yaw = fins[j][4];
    if (!route_clear(x, z, 0.8f * w)) continue;
    for (int k = 0; k < 3 && ncl < MAXCLIFF; k++) {
      float offset = k == 0 ? 0 : k == 1 ? 0.36f : -0.4f;
      float s = k ? w * 0.78f : w;
      cliff c;
      if (!rock_make(&c, RG_CANYON, (j + k) % 3, x + offset * w, z + k * 0.18f * w,
                     yaw + k * 0.37f, 0, s, h * (0.81f - k * 0.19f), s * 1.2f, 0.7f)) continue;
      rock_tint(&c, j, k);
      c.col[1] *= 0.65f;
      c.col[2] *= 0.45f;
      CL[ncl++] = c;
      if (!k) col_box(RG_CANYON, x, c.y + h * 0.31f, z, w * 0.49f, h * 0.31f, w * 0.29f, yaw);
    }
  }
  /* Exposed beds run diagonally out of the cutting. Stagger the
   * smaller toes down the banks and leave the portal's sightline open. */
  static const float ledges[][5] = {
    {172,394,6,25,-.4f}, {176,398,4.2f,14,.16f}, {177,402,3.3f,7,.3f},
    {195,395,5.1f,12,.65f}, {195,399,3.8f,8,.41f},
    {179,410,4.8f,11,-.58f}, {182,413,3.1f,5,-.18f},
    {199,408,5.2f,14,.25f}, {199,412,3.7f,6,.57f}
  };
  for (int i = 0; i < (int)CW_ARRAY_LEN(ledges) && ncl < MAXCLIFF; i++) {
    const float *l = ledges[i];
    float x = l[0], z = l[1], w = l[2], h = l[3], yaw = l[4];
    cliff c;
    /* route_clear adds the road bed and graded shoulder to the radius. */
    if (!route_clear(x,z,w*1.04f) ||
        !rock_make(&c,RG_UNDER,i%3,x,z,yaw,0,w,h,w*1.36f,.76f)) continue;
    rock_tint(&c,i,1916);
    CL[ncl++] = c;
    col_box(RG_UNDER,x,c.y+h*.33f,z,w*.44f,h*.33f,w*.52f,yaw);
  }
  int nface = PC.nface;
  /* the grounding check's controls: one rock lifted half a metre clear (cliff), one seated by the height lookup at its
   * middle only, as the first cliffs were (cliff-lookup: it floats where a coarser level draws the land lower) */
  if (fb && !strcmp(fb, "cliff") && ncl) CL[0].y += rock_base_gap(&CL[0], CL[0].far ? 3 : 2) + 0.55f;
  if (fb && !strcmp(fb, "cliff-lookup"))
    for (int i = 0; i < nface; i++)
      if (CL[i].far) {
        float lo = 1e30f, p[3];
        for (int k = 0; k < 8; k++) { rock_pt(&CL[i], 0.95f * cw_cos((float)k / 8 * CW_TAU), 0.18f, 0.95f * cw_sin((float)k / 8 * CW_TAU), p); lo = fminf(lo, world_height(p[0], p[2]) - p[1]); }
        CL[i].y += lo - 0.05f; /* (each far rock's rim on the true land: sunk only as far as the lookup says) */
      }
  int nfar = 0;
  for (int i = 0; i < ncl; i++) nfar += CL[i].far;
  cw_info("emberthrone: %d face rocks, %d talus (%d of all seated for the far levels), %d ledge plants", nface, ncl - nface, nfar, nlg);
  PC.phase = 0; /* (a later call places them again from the start: world_cliff_check's rebuilds) */
  return true;
}
int world_cliff_count(void) { return ncl; }
static void cliffs_drop(void) { for (int c = 0; c < ncb; c++) cw_node_free(CB[c].node), CB[c].node = (cw_node){ 0 }; ncb = 0; }
static void cliffs_drop_kind(bool rocks, bool ledges) {
  int k = 0;
  for (int c = 0; c < ncb; c++) { bool ledge = CB[c].kind >= 100; if ((ledge && ledges) || (!ledge && rocks)) cw_node_free(CB[c].node); else CB[k++] = CB[c]; }
  ncb = k;
}
/* the rocks' and plants' tiles */
static int cliff_tile(const cliff *p) {
  /* Cull the far side of a bend independently of the near wall. Keep
   * the wider tiles on open slopes to limit the number of draws. */
  enum { SIDE = WORLD_N / 32 + 1 };
  int edge = p->rg == RG_WOOD ? 32 : 64;
  int group = (p->rg * NPIECE + p->piece) * 2 + p->far;
  return (group * SIDE + (int)(p->z / edge)) * SIDE + (int)(p->x / edge);
}
static int cliff_key(const void *a, const void *b) {
  return cliff_tile(a) - cliff_tile(b);
}
static int ledge_key(const void *a, const void *b) {
  const ledge *p = a, *q = b;
  int kp = (p->rg * LP_COUNT + p->kind) * 256 + (int)(p->z / 64) * 16 + (int)(p->x / 64);
  int kq = (q->rg * LP_COUNT + q->kind) * 256 + (int)(q->z / 64) * 16 + (int)(q->x / 64);
  return kp - kq;
}
/* the placed rocks and plants sorted and batched into instanced meshes */
static bool build_cliffs_batch(void) {
  /* Decode at most one model per loading frame, before instancing the tiles. */
  static int loaded;
  if (loaded <= LP_COUNT) {
    prop_res(loaded ? LP_FILE[loaded - 1] : "cliffs");
    loaded++;
    return false;
  }
  CW_PROFILE_SCOPE("world.cliffs.batch");
  /* Invert the rock permutation once. Each ledge keeps its exact rock
   * even when two pieces happen to have the same centre. */
  static int sorted[MAXCLIFF];
  for (int i = 0; i < ncl; i++) CL[i].original = i;
  qsort(CL, (size_t)ncl, sizeof(cliff), cliff_key);
  for (int i = 0; i < ncl; i++) sorted[CL[i].original] = i;
  for (int i = 0; i < nlg; i++) LG[i].rock = sorted[LG[i].rock];
  qsort(LG, (size_t)nlg, sizeof(ledge), ledge_key);
  /* Each tile of a given rock shares all three index buffers. Query a temporary
   * instance once per piece. The prop cache keeps its geometries alive. */
  static t3_geometry *levels[NPIECE][3];
  memset(levels, 0, sizeof levels);
  ncb = 0;
  for (int pass = 0; pass < 2; pass++) {
    int n = pass ? nlg : ncl;
    for (int i = 0; i < n;) {
      int j = i + 1;
      while (j < n && (pass ? ledge_key(&LG[i], &LG[j]) : cliff_key(&CL[i], &CL[j])) == 0) j++;
      if (ncb >= MAXCB) break;
      cbatch *c = &CB[ncb];
      *c = (cbatch){ pass ? LP_COUNT * 0 + 100 + LG[i].kind : CL[i].piece, pass ? LG[i].rg : CL[i].rg, i, j - i, pass ? 0 : CL[i].far, .shown = true };
      for (int k = i; k < j; k++) c->cx += pass ? LG[k].x : CL[k].x, c->cz += pass ? LG[k].z : CL[k].z;
      c->cx /= (float)c->n, c->cz /= (float)c->n;
      for (int k = i; k < j; k++) c->r = fmaxf(c->r, sqrtf(dist2(pass ? LG[k].x : CL[k].x, pass ? LG[k].z : CL[k].z, c->cx, c->cz)) + (pass ? 2 : fmaxf(CL[k].sx, CL[k].sz)));
      static const char *const FILE_OF[NPIECE] = { "cliff_a", "cliff_b", "cliff_c", "crag_a", "crag_b", "crag_c" };
      t3_object *o = prop_obj(pass ? LP_FILE[LG[i].kind] : "cliffs");
      t3_mesh *src = first_mesh(pass || !o ? o : t3_object_get_by_name(o, FILE_OF[CL[i].piece]));
      if (!src) { if (o) t3_release(o); i = j; continue; }
      t3_instanced_mesh *im = t3_instanced_mesh_new(src->geometry, src->materials[0], c->n);
      if (!pass) {
        c->mesh = &im->mesh;
        c->level = levels[c->kind];
        if (!c->level[0]) {
          c->level[0] = src->geometry;
          for (int l = 1; l < 3; l++) {
            cw_gltf_instance_set_lod(o, l);
            c->level[l] = src->geometry;
          }
        }
      }
      im->mesh.base.cast_shadow = !pass, im->mesh.base.receive_shadow = true;
      for (int k = 0; k < c->n; k++) {
        t3_mat4 m;
        if (pass) {
          const ledge *q = &LG[i + k];
          t3_mat4_compose(&m, (t3_vec3){ q->x, q->y, q->z }, (t3_quat){ 0, cw_sin(q->yaw * 0.5f), 0, cw_cos(q->yaw * 0.5f) }, (t3_vec3){ q->s, q->s, q->s });
        } else {
          const cliff *q = &CL[i + k];
          t3_mat4_compose(&m, (t3_vec3){ q->x, q->y, q->z }, (t3_quat){ q->q[0], q->q[1], q->q[2], q->q[3] }, (t3_vec3){ q->sx, q->sy, q->sz });
          t3_instanced_mesh_set_color_at(im, k, (t3_color){ q->col[0], q->col[1], q->col[2] });
        }
        t3_instanced_mesh_set_matrix_at(im, k, &m);
      }
      char nm[32];
      snprintf(nm, sizeof nm, "%s%d_%d_%d", pass ? "Ledge" : "Cliff", c->rg, pass ? LG[i].kind : CL[i].piece, ncb);
      c->node = cw_node_new("MeshInstance3D", nm);
      cw_node_add_child(W_region_node[c->rg], c->node);
      cw_mesh3d_set_procedural(c->node, &im->mesh);
      t3_release(im), t3_release(o);
      ncb++;
      i = j;
    }
  }
  cw_info("emberthrone: %d cliff rocks and %d ledge plants in %d tiles", ncl, nlg, ncb);
  return true;
}
/* the cliffs' grounding: each rock's base under the land as every level that can draw it at its class's distance draws
 * it, each ledge plant's root inside its rock under the rock's top; returns how many fail, the worst gap in *worst */
int world_cliff_check(float *worst) {
  int bad = 0;
  for (int i = 0; i < ncl; i++) {
    float gap = rock_base_gap(&CL[i], CL[i].far ? 3 : 2);
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: cliff rock %d (%s) floats %.3f m at (%.1f, %.1f)", i, CL[i].far ? "far" : "near", gap, CL[i].x, CL[i].z); }
    if (gap > *worst) *worst = gap;
  }
  for (int i = 0; i < nlg; i++) {
    float top[3];
    rock_pt(&CL[LG[i].rock], 0, CLIFF_TOP[CL[LG[i].rock].piece % 3] * 0.88f, 0, top);
    float gap = fabsf(LG[i].y - top[1]) + sqrtf(dist2(LG[i].x, LG[i].z, top[0], top[2]));
    if (gap > 0.03f) { bad++; cw_warn("emberthrone: ledge plant %d is %.3f m off its rock at (%.1f, %.1f)", i, gap, LG[i].x, LG[i].z); }
    if (gap > *worst) *worst = gap;
  }
  return bad;
}

/* ── the far ranges: five rings of mountains round the world, past the terrain's own hills ─────────────
 * Each a curtain of peaks (a ridged noise along the ring) from under the horizon to its silhouette, unlit and unfogged,
 * in vertex colour: rock lit warm where its slope faces the low sun and a cool blue in its own shade, darker in the
 * gullies toward its foot, snow on the high peaks, and every colour carried toward the haze with distance (the farthest
 * palest: aerial perspective in layers, the way the fog cannot this far out, as it has everything past 300 m). */
static void build_ranges(cw_node world) {
  static const float RAD[5] = { 600, 720, 840, 960, 1080 }, BASE[5] = { 12, 28, 42, 59, 75 }, AMP[5] = { 56, 77, 110, 145, 190 };
  enum { SEG = 1024, ROWS = 12 };
  t3_texture *relief = load_tex("textures/ranges.png", false);
  const float sun_az = 4.1f; /* the low sun's bearing round the ring (radians, the ring's angle) */
  for (int L = 0; L < 5; L++) {
    int nv = (SEG + 1) * (ROWS + 1), ni = SEG * ROWS * 6;
    float *p = malloc(sizeof(float) * 3 * (size_t)nv), *c = malloc(sizeof(float) * 3 * (size_t)nv), *hs = malloc(sizeof(float) * (SEG + 1));
    float *uv = malloc(sizeof(float) * 2 * (size_t)nv);
    uint32_t *ix = malloc(sizeof(uint32_t) * (size_t)ni);
    for (int s = 0; s <= SEG; s++) {
      float a = (float)s / SEG * CW_TAU, ca = cw_cos(a), sa = cw_sin(a);
      float nx = ca * 6 + 50 * (float)L, nz = sa * 6;
      float n = fbm(nx, nz, 1300 + (uint32_t)L, 4);
      /* Break the broad forms into sharp aretes. Sample on the circle
       * so both ends of the strip share the same silhouette. */
      float crag = 1 - fabsf(2*fbm(nx*5,nz*5,1350+L,4)-1);
      float tooth = fbm(nx*17,nz*17,1360+L,2);
      /* A few long shoulders lead into the highest summits. Lower,
       * serrated cols leave sky between the neighbouring massifs. */
      float massif=smooth01(.31f,.79f,n);
      float ridge=.31f+.52f*massif+(.14f+.16f*massif)*crag+.11f*(tooth-.5f);
      hs[s] = BASE[L] + AMP[L] * ridge * ridge * (0.55f + 0.45f * fbm(nx * 0.3f, nz * 0.3f, 1310 + (uint32_t)L, 3)) + 6 * fbm(nx * 4, nz * 4, 1320 + (uint32_t)L, 3);
    }
    static const float LIT[3] = { 0.62f, 0.52f, 0.42f }, SHD[3] = { 0.16f, 0.2f, 0.3f }, SNOW[3] = { 0.92f, 0.9f, 0.88f }, SNOWSH[3] = { 0.25f, 0.37f, 0.61f };
    static const float HAZE[3] = { 0.39f, 0.52f, 0.68f }, K[5] = { 0.32f, 0.44f, 0.55f, 0.66f, 0.74f };
    for (int s = 0; s <= SEG; s++) {
      float a = (float)s / SEG * CW_TAU, ca = cw_cos(a), sa = cw_sin(a);
      float x = 320 + ca * RAD[L], z = 320 + sa * RAD[L];
      /* the slope along the ring and how it faces the sun: the ring's tangent, signed by which side of the sun it is */
      float dh = (hs[s < SEG ? s + 1 : 1] - hs[s > 0 ? s - 1 : SEG - 1]) / (2 * CW_TAU * RAD[L] / SEG);
      float face = cw_sin(a - sun_az), lit = cw_clampf(0.5f + 1.6f * dh * face + 0.35f * cw_cos(a - sun_az), 0, 1);
      for (int r = 0; r <= ROWS; r++) {
        float t = (float)r / ROWS, h = -60 + (hs[s] + 60) * t;
        int v = s * (ROWS + 1) + r;
        p[v * 3] = x, p[v * 3 + 1] = h, p[v * 3 + 2] = z;
        /* Spurs curl away from the ridge as they descend. Break the
         * vertical stripe of a single summit normal with side valleys. */
        float spur = fbm(x / 32 + 3 * t, z / 32 - 2 * t, 1341 + L, 3);
        float apron = (1 - t) * (55 + 83 * spur);
        p[v * 3] -= ca * apron;
        p[v * 3 + 2] -= sa * apron;
        /* Height rather than row number keeps the rock veins continuous
         * between adjacent peaks. Integer repeats close the ring. */
        uv[2*v] = (float)s/SEG*(9-L) + .314f*L + .018f*(spur-.5f);
        uv[2*v+1] = cw_clampf(.53f-.52f*(h-BASE[L])/AMP[L], .015f, .96f);
        float gully = (0.38f + 0.62f * t) * (0.38f + 0.78f * spur);
        /* Snow holds in the chutes and falls away on steep faces. */
        float line = (h-BASE[L])/AMP[L] + .27f*(spur-.5f) - .085f*fminf(2,fabsf(dh));
        float snow = L >= 1 ? smooth01(.39f,.52f,line) : 0;
        float haze_foot = 1 - smooth01(.02f,.5f,(h-BASE[L])/AMP[L]); /* the foot fades into the air */
        for (int k = 0; k < 3; k++) {
          float rock = lerpf(SHD[k], LIT[k], lit) * gully, sn = lerpf(SNOWSH[k], SNOW[k], lit);
          float col = lerpf(rock, sn, snow);
          col = lerpf(col, HAZE[k], fminf(1, K[L] + haze_foot * (1 - K[L])));
          c[v * 3 + k] = col * (.49f + .09f * L);
        }
      }
    }
    int k = 0;
    for (int s = 0; s < SEG; s++)
      for (int r = 0; r < ROWS; r++) {
        uint32_t a0 = (uint32_t)(s * (ROWS + 1) + r), b0 = a0 + ROWS + 1;
        ix[k++] = a0, ix[k++] = a0 + 1, ix[k++] = b0, ix[k++] = b0, ix[k++] = a0 + 1, ix[k++] = b0 + 1;
      }
    t3_geometry *g = t3_geometry_new();
    t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, p, nv, 3));
    t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, c, nv, 3));
    t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, nv, 2));
    t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, ix, ni, 1));
    free(p), free(c), free(ix), free(hs), free(uv);
    t3_material *m = t3_mesh_basic_material_new(0xffffff);
    if (relief) t3_material_set_texture(m, T3_MAP, relief);
    m->vertex_colors = true, m->fog = false, m->side = T3_DOUBLE_SIDE;
    t3_mesh *mesh = t3_mesh_new(g, m);
    mesh->base.cast_shadow = false, mesh->base.receive_shadow = false, mesh->base.frustum_culled = false;
    char nm[16];
    snprintf(nm, sizeof nm, "Range%d", L); /* (Range0 nearest) */
    cw_node node = cw_node_new("MeshInstance3D", nm);
    cw_node_add_child(world, node);
    cw_mesh3d_set_procedural(node, mesh);
    t3_release(mesh), t3_release(g), t3_release(m);
  }
  if (relief) t3_release(relief);
}

/* The north gate seen beyond the peaks. Shape each voussoir in a
 * tangent frame, then wrap its two ends onto the circle. One material
 * and one mesh for the stone, the two gilt courses and the sun rays. */
static void ring_block(mbuf *b, float angle, float span, float radius, float h, float depth, float taper, float light, bool gilt) {
  const float c = cw_cos(.38f), s = cw_sin(.38f);
  int first = b->nv;
  mb_box(b,0,0,0,1,1,1,0,.87f);
  for (int v=first; v<b->nv; v++) {
    float *p=b->p+3*v, *n=b->n+3*v, *col=b->c+3*v;
    float x=p[0], y=p[1], z=p[2], r=radius+y*h;
    float a=angle+x*span*(y>0 ? taper : 1);
    float sa=cw_sin(a), ca=cw_cos(a);
    p[0]=164 + sa*r*c + z*depth*s;
    p[1]=13 + ca*r;
    p[2]=-38 - sa*r*s + z*depth*c;
    float nx=n[0]*ca+n[1]*sa, ny=n[1]*ca-n[0]*sa, nz=n[2];
    n[0]=nx*c+nz*s, n[1]=ny, n[2]=-nx*s+nz*c;
    float l=light*(y>0 ? 1 : .48f);
    col[0]=l, col[1]=l*(gilt ? .42f : .74f), col[2]=l*(gilt ? .096f : .55f);
  }
}
static void build_landmarks(cw_node world) {
  mbuf b={0};
  /* A few stones short of a complete arch. At the break the outer
   * band ends one course short and the innermost stone hangs over. */
  const float pitch=.075f;
  for (int side=-1; side<=1; side+=2) {
    int start=side<0 ? 1 : 2;
    for (int i=start; i<28; i++) {
      float a=(i+.5f)*pitch*side;
      float wear=hash01(i,side,1411);
      float h=i==start ? 3.6f : 5.1f+wear*1.1f;
      ring_block(&b,a,pitch*.5f,83,h,4.9f+wear*1.5f,1,.058f+.103f*wear,false);
      if (i!=start || side>0)
        ring_block(&b,a,pitch*.483f,79.6f,.73f,6.55f,1,.39f+wear*.18f,true);
      if (i==start) continue;
      if (wear>.17f)
        ring_block(&b,a,pitch*.49f,88.5f,1.06f,6.7f,1,.27f+wear*.17f,true);
      if (i%4==2) {
        ring_block(&b,a,pitch*.57f,84,7.9f,7.7f,.74f,.119f,false);
        float ray=3.4f+5*wear;
        ring_block(&b,a,pitch*.39f,91+ray,ray,2.5f,.03f,.45f,true);
      }
    }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, b.p, b.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, b.n, b.nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, b.uv, b.nv, 2));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, b.c, b.nv, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, b.ix, b.ni, 1));
  free(b.p), free(b.n), free(b.uv), free(b.c), free(b.ix);
  t3_mesh *mesh = t3_mesh_new(g, world_material_vc(MT_MARBLE));
  mesh->base.cast_shadow = false, mesh->base.receive_shadow = false;
  cw_node node = cw_node_new("MeshInstance3D", "Landmark");
  cw_node_add_child(world, node);
  cw_mesh3d_set_procedural(node, mesh);
  t3_release(mesh), t3_release(g);
}

/* ── the foliage's density maps: tall grass and flowers along the paths' edges, bushes, ferns and flowers out in the
 * sward (the hollow, the canyon, the marsh's dry humps, the spire's downs and the glowcap wood: each layer grows only on
 * the ground layers it names, so the canyon's sand takes the grass and bushes and the wood's moss the ferns), reeds
 * along the marsh's water line, nothing on a path, a stair, a building, an object or the bot's way. Grey PNGs a metre a
 * texel over the whole terrain, written to the project layer once the world is built; the scene's foliage layers name
 * them (assets/scenes/main.cwscene) and fill when they appear. */
#define EDGE_MAP_PATH "world/foliage_edge.png"
#define FIELD_MAP_PATH "world/foliage_field.png"
#define REEDS_MAP_PATH "world/foliage_reeds.png"
static const bool FOLIAGE_IN[RG_COUNT] = { [RG_MEADOW] = true, [RG_CANYON] = true, [RG_MARSH] = true, [RG_SPIRE] = true, [RG_WOOD] = true };
/* the foliage's density maps' rows (cw_parallel_for: each texel reads the land, the builders' boxes, objects, props and
 * route, all built by now and left alone, and writes its own texels: the same bits on any thread) */
typedef struct foliage_rows_ctx { uint8_t *edge, *field, *reeds; } foliage_rows_ctx;
static void foliage_rows(int j0, int j1, int worker, void *vctx) {
  (void)worker;
  enum { R = WORLD_N };
  const foliage_rows_ctx *c = vctx;
  uint8_t *edge = c->edge, *field = c->field, *reeds = c->reeds;
  for (int j = j0; j < j1; j++)
    for (int i = 0; i < R; i++) {
      float x = (float)i + 0.5f, z = (float)j + 0.5f;
      int rg = -1, paint;
      land(x, z, &paint, &rg);
      /* Damp joints use the marsh ground layer, which also admits
       * bushes and grass. Keep their roots off the temple paving. */
      if (rg == RG_MARSH && paint == 6) continue;
      float verge = cutting_edge(x,z);
      bool climb = rg==RG_KEEP && x>78 && x<101 && z>211 && z<236;
      if (!climb && verge >= 8 && (rg < 0 || !FOLIAGE_IN[rg])) continue;
      if (rg == RG_CANYON && x>198 && x<218 && z>96 && z<111) continue;
      /* the nearest path or stair edge (negative inside it) */
      float dp = 1e9f;
      for (int k = 0; k < NRAMPS; k++) {
        float rh, along;
        ramp_w(&RAMPS[k], x, z, &rh, &along);
        float ex = RAMPS[k].bx - RAMPS[k].ax, ez = RAMPS[k].bz - RAMPS[k].az, t = cw_clampf(along, 0, 1);
        float qx = RAMPS[k].ax + ex * t - x, qz = RAMPS[k].az + ez * t - z;
        dp = fminf(dp, sqrtf(qx * qx + qz * qz) - RAMPS[k].hw - RAMPS[k].edge * 0.5f);
      }
      /* clear of the buildings (2 m), the objects (4 m), the props (their footprint and 1 m) and the bot's way (1.5 m) */
      bool clear = true;
      for (int k = 0; k < nbox && clear; k++) { float r = fmaxf(BOX[k].hx, BOX[k].hz) + 2; clear = dist2(x, z, BOX[k].cx, BOX[k].cz) >= r * r; }
      for (int k = 0; k < g_nobj && clear; k++) clear = dist2(x, z, g_obj[k].x, g_obj[k].z) >= 16;
      for (int k = 0; k < nprop && clear; k++) clear = dist2(x, z, PROP[k].x, PROP[k].z) >= (PROP[k].r + 1) * (PROP[k].r + 1);
      for (int k = 0; k + 1 < g_nroute && clear; k++) {
        float ax = g_route[k].x, az = g_route[k].z, ex = g_route[k + 1].x - ax, ez = g_route[k + 1].z - az, l2 = ex * ex + ez * ez + 1e-6f;
        float t = cw_clampf(((x - ax) * ex + (z - az) * ez) / l2, 0, 1), qx = ax + ex * t - x, qz = az + ez * t - z;
        clear = qx * qx + qz * qz >= 1.5f * 1.5f;
      }
      if (!clear || land_slope(x, z) > 0.6f) continue;
      if (rg == RG_MARSH) { /* reeds in a band from the shallows to just over the water line; the rest only on the dry humps */
        float h = land(x, z, NULL, NULL), w = h - MARSH_WATER;
        if (dp > -0.4f && w > -0.83f && w < 0.57f) {
          /* Leave pools between beds, tapering into deeper water. */
          float bed = fbm((x-.38f*z)/4.6f, z/6.3f, 1411, 3);
          float fringe = smooth01(-.83f, -.36f, w) * (1-smooth01(.19f, .57f, w));
          /* The crossing runs from (256,175) to (268,225). Don't
           * let either water's edge trace a ruler-straight line. */
          float offset = x - 256 - .24f*(z-175);
          float margin = 1.5f + 4.4f*vnoise(x/8, z/3.8f, 532);
          float bank = smooth01(margin-1, margin+.7f, fabsf(offset));
          reeds[j * (R + 1) + 1 + i] = (uint8_t)(255 * fringe * smooth01(.44f, .68f, bed) * bank);
        }
        if (w < 0.12f) continue;
      }
      if (verge < 8) {
        float clump = fbm(x/5,z/3,1925,3);
        dp = verge + .7f*(clump-.5f);
        if (clump < .42f) dp += 6;
      }
      if (rg == RG_WOOD && wood_trail(x,z) > .28f) continue;
      if (rg == RG_MEADOW) dp += 1.35f + 0.85f * fbm(x / 5, z / 5, 1407, 2);
      float e = dp < 0 ? 0 : dp < 0.6f ? dp / 0.6f : dp < 2.6f ? 1 : dp < 4.5f ? 1 - (dp - 2.6f) / 1.9f : 0; /* a band 0.6 to 2.6 m out from the path's edge */
      float f = cw_clampf((dp - (rg == RG_MEADOW ? 1.5f : 4)) / 6, 0, 1) * (0.5f + 0.5f * fbm(x / 14, z / 14, 1401, 3)); /* the sward, in drifts, past 4 m */
      /* Leave gaps between banks of oats along the orchard lane. */
      if (rg == RG_MEADOW && e > 0) {
        float patch = fbm(x/4.8f,z/3.6f,2317,3);
        e *= .025f+.975f*smooth01(.45f,.66f,patch);
      }
      if (climb) {
        float bank = fabsf((97-x)*.727f-(232-z)*.687f);
        float clump = fbm(x/4.f,z/5.f,3210,3);
        float cover = smooth01(2.7f,4.4f,bank)*(1-smooth01(6,9,bank));
        e = cover*smooth01(.43f,.69f,clump);
        f = cover*smooth01(.23f,.58f,clump);
      }
      edge[j * (R + 1) + 1 + i] = (uint8_t)(e * 255), field[j * (R + 1) + 1 + i] = (uint8_t)(f * 255);
    }
}
static void foliage_maps(void) {
  enum { R = WORLD_N };
  uint8_t *edge = calloc((size_t)R * (R + 1), 1), *field = calloc((size_t)R * (R + 1), 1), *reeds = calloc((size_t)R * (R + 1), 1);
  foliage_rows_ctx ctx = { edge, field, reeds };
  cw_parallel_for(R, 4, foliage_rows, &ctx);
  density_map_write("World/Terrain/PathGrass", EDGE_MAP_PATH, edge, R);
  density_map_write("World/Terrain/Bushes", FIELD_MAP_PATH, field, R);
  density_map_write("World/Terrain/Reeds", REEDS_MAP_PATH, reeds, R);
  /* A gust gathers leaves against the banks. The worn centre stays open. */
  memset(edge, 0, (size_t)R * (R + 1));
  for (int z = 209; z < 289; z++) for (int x = 135; x < 186; x++) {
    float bank = smooth01(0.2f, 2.6f, fabsf(x + 0.5f - 160));
    float drift = fbm(x / 4.0f, z / 7.0f, 199, 3);
    float weight = (0.12f + 0.88f * bank) * smooth01(0.26f, 0.69f, drift);
    edge[z * (R + 1) + 1 + x] = (uint8_t)(weight * 255);
  }
  density_map_write("World/Terrain/LeafDrifts", "world/leaf_drifts.png", edge, R);
  free(edge), free(field), free(reeds);
  cw_terrain_scatter_invalidate(W_terrain);
}

/* ── the sky's clouds: a dome round the camera, the cloud sheet drifting across it ── */
static cw_node SKY_DOME;
static t3_texture *CLOUD_TEX;
static void build_sky(cw_node world) {
  enum { RINGS = 24, SEG = 72 };
  /* Outside the visible crests, just inside the camera far plane. */
  const float R = 1370;
  int nv = (RINGS + 1) * (SEG + 1), ni = RINGS * SEG * 6;
  float *p = malloc(sizeof(float) * 3 * (size_t)nv), *uv = malloc(sizeof(float) * 2 * (size_t)nv), *n = malloc(sizeof(float) * 3 * (size_t)nv);
  uint32_t *ix = malloc(sizeof(uint32_t) * (size_t)ni);
  int v = 0, k = 0;
  for (int r = 0; r <= RINGS; r++) {
    float el = 0.04f + 1.45f * (float)r / RINGS; /* from just over the horizon up to near the zenith */
    float ce = cw_cos(el), se = cw_sin(el);
    for (int s = 0; s <= SEG; s++, v++) {
      float az = (float)s / SEG * CW_TAU, ca = cw_cos(az), sa = cw_sin(az);
      float dx = ce * ca, dy = se, dz = ce * sa;
      p[v * 3] = dx * R, p[v * 3 + 1] = (dy - .092f) * R, p[v * 3 + 2] = dz * R;
      n[v * 3] = -dx, n[v * 3 + 1] = -dy, n[v * 3 + 2] = -dz;
      float k2 = 1.0f / (dy + 0.12f); /* a flat cloud deck seen in perspective */
      uv[v * 2] = dx * k2 * 0.26f, uv[v * 2 + 1] = dz * k2 * 0.26f;
    }
  }
  for (int r = 0; r < RINGS; r++)
    for (int s = 0; s < SEG; s++) {
      uint32_t a = (uint32_t)(r * (SEG + 1) + s), b = a + 1, c = a + SEG + 1, d = c + 1;
      ix[k++] = a, ix[k++] = c, ix[k++] = b, ix[k++] = b, ix[k++] = c, ix[k++] = d;
    }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, p, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, n, nv, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, nv, 2));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, ix, ni, 1));
  free(p), free(uv), free(n), free(ix);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  CLOUD_TEX = load_tex("textures/clouds_c.png", true);
  if (CLOUD_TEX) t3_material_set_texture(m, T3_MAP, CLOUD_TEX);
  m->transparent = true, m->depth_write = false, m->fog = false, m->side = T3_DOUBLE_SIDE;
  m->color = (t3_color){ 0.74f, 0.68f, 0.62f };
  t3_mesh *mesh = t3_mesh_new(g, m);
  mesh->base.cast_shadow = false, mesh->base.receive_shadow = false, mesh->base.frustum_culled = false;
  m->opacity = 0.56f;
  mesh->base.render_order = -100;
  SKY_DOME = cw_node_new("MeshInstance3D", "Clouds");
  cw_node_add_child(world, SKY_DOME);
  cw_mesh3d_set_procedural(SKY_DOME, mesh);
  t3_release(mesh), t3_release(g), t3_release(m);
  if (getenv("ADV_PROBE_NOCLOUDS")) cw_node_set(SKY_DOME, "visible", cw_val_bool(false));
}
void world_sky(t3_vec3 cam, float t) {
  if (!SKY_DOME.id) return;
  cw_node3d_set_position(SKY_DOME, (t3_vec3){ cam.x, cam.y, cam.z });
  if (CLOUD_TEX) CLOUD_TEX->offset = (t3_vec2){ t * 0.0016f, t * 0.0007f };
}
