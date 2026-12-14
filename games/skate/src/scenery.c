/* skate scenery: each park's setting out to the horizon, and its mood. Presentation only: nothing here is ridden, hit
 * or read by the simulation (the parks' own triangles are park.c's).
 *
 *   Sunnyside    a beach town: the boardwalk along the park's east fence, the sand and the sea past it, huts,
 *                umbrellas and lifeguard towers on the beach, pastel low-rise streets to the west, hills behind them;
 *                golden hour, the sun low over the land, long shadows across the park.
 *   Civic Plaza  a city block: streets with lanes, crossings and parked cars round the plaza, sidewalks with trees and
 *                lamps, mid-rise facades with shopfronts and awnings, towers further out, a skyline to the horizon;
 *                early autumn, sun through the street trees, soft shadows.
 *   Big Sky      an event out in the open: sandstone bluffs, a gravel car park of cars and vans, tents and bleachers by
 *                the mega ramp, light towers over the finish and long afternoon shadows.
 *   Rooftops     downtown at sunset: the street runs on past both fences, taller buildings close in north and south
 *                with lit windows and neon blade signs, a skyline all round; the sun on the horizon, warm and long.
 *   Timber Yard  a lumber yard: a gravel yard of board stacks and log piles, a sawmill shed of corrugated sheet, pine
 *                forest on the hills round it, mountains behind; an early morning, gold light through cool air.
 *
 * How it is drawn. The near things are merged into one mesh per surface (facades, brick, glass, roofs, trim, paint,
 * steel, wood, sheet metal, lumber, car paint, the lights' glow): a few draws for a whole town, each a texture from
 * gfx.c with world-scaled coordinates, so a window is a window's size on every building. Forests are instanced. The
 * ground is one radial mesh round the park, flat near it and rising into hills and mountains far off. The far skyline
 * is an impostor: a ring of towers painted on a band (alpha cut) at 650 m, in the haze. Height fog with the sun's
 * scatter gives the distance its air. */
#include <stdlib.h>
#include <string.h>

#include "cartwheel/math.h"
#include "view.h"

/* ── noise (presentation only: plain floats are fine, but keep to cw_ math so every host draws the same) ── */
static uint32_t sh(int x, int y, uint32_t s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float sh01(int x, int y, uint32_t s) { return (float)(sh(x, y, s) & 0xffffff) / 16777216.0f; }
static float snoise(float x, float y, uint32_t s) {
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = x - (float)x0, fy = y - (float)y0;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  float a = sh01(x0, y0, s), b = sh01(x0 + 1, y0, s), c = sh01(x0, y0 + 1, s), d = sh01(x0 + 1, y0 + 1, s);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float sfbm(float x, float y, int oct, uint32_t s) {
  float sum = 0, amp = 0.5f, norm = 0;
  for (int o = 0; o < oct; o++) sum += amp * snoise(x, y, s + (uint32_t)o * 31u), norm += amp, amp *= 0.5f, x *= 2.03f, y *= 2.03f;
  return sum / norm;
}
static float sstep(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
static uint32_t RNG;
static float rnd(void) {
  RNG = RNG * 1664525u + 1013904223u;
  return (float)(RNG >> 8) / 16777216.0f;
}
static float rr(float a, float b) { return a + (b - a) * rnd(); }

/* ── the merged meshes ─────────────────────────────────────────────────── */
enum { SB_FACADE, SB_BRICK, SB_CURTAIN, SB_ROOF, SB_CONC, SB_TILE, SB_ASPH, SB_PAINT, SB_METAL, SB_WOOD, SB_CORR, SB_LUMBER, SB_CAR, SB_UNDERCAR, SB_GLOW, SB_LEAF,
       SB_SHOP, SB_FOLIAGE, SB_COUNT };
static mesh_build SB[SB_COUNT];
static float TU[SB_COUNT] = { 32, 6, 12, 8, 4, 4.8f, 4, 2, 1, 2.4f, 2, 2.4f, 1, 1, 1, 2, 12, 1 }; /* metres a texture tile spans across */
static float TV[SB_COUNT] = { 28, 6, 14, 8, 4, 4.8f, 4, 2, 1, 2.4f, 2, 2.4f, 1, 1, 1, 2, 14, 1 }; /* and up */

static const scenery_mood *MOOD;
static int G_PARK;

/* Snap texture edges and projecting trim to the same complete bays. */
static float bays(float span, float pitch) {
  return fmaxf(1, floorf(span / pitch + .5f));
}

/* a box, turned by yaw about y, its sides mapped in metres along the wall (u) and up (v), its top in plan; uo offsets
 * the wall's u so neighbours do not repeat the same windows */
static void wbox(int sb, v3 c, float yaw, v3 h, const float col[3], float uo, bool top, bool bottom) {
  mesh_build *b = &SB[sb];
  float s, co;
  cw_sincos(yaw, &s, &co);
  v3 R = V(co, 0, -s), F = V(s, 0, co);
  t3_color l = lin(col[0], col[1], col[2]);
  float tu = TU[sb], tv = TV[sb];
  /* sides: +R, -R, +F, -F */
  for (int f = 0; f < 4; f++) {
    v3 n = f == 0 ? R : f == 1 ? vmul(R, -1) : f == 2 ? F : vmul(F, -1);
    v3 t = f == 0 ? F : f == 1 ? vmul(F, -1) : f == 2 ? vmul(R, -1) : R;
    float hn = f < 2 ? h.x : h.z, ht = f < 2 ? h.z : h.x;
    v3 o = vadd(c, vmul(n, hn));
    /* Plaza cameras stay within the 42 m fence plus the chase arm. A wall facing
     * away from that entire square never contributes to a view or a shadow. */
    if (G_PARK == PARK_PLAZA && vdot(o, n) > 60 * (fabsf(n.x) + fabsf(n.z))) continue;
    /* The longest roof runs east-west. Allow a full chase arm beyond
     * the fence in either direction before dropping outward faces. */
    if (G_PARK == PARK_ROOFS && vdot(o,n) > 105*fabsf(n.x)+55*fabsf(n.z)) continue;
    float u0 = uo + (f == 1 || f == 3 ? 40 : 0);
    v3 P[4] = { vadd(o, vadd(vmul(t, -ht), V(0, -h.y, 0))), vadd(o, vadd(vmul(t, ht), V(0, -h.y, 0))), vadd(o, vadd(vmul(t, ht), V(0, h.y, 0))),
                vadd(o, vadd(vmul(t, -ht), V(0, h.y, 0))) };
    int v[4];
    for (int i = 0; i < 4; i++) {
      float along = (i == 1 || i == 2) ? 2 * ht : 0, up = (i >= 2) ? P[i].y : P[0].y;
      if ((sb == SB_FACADE || sb == SB_SHOP) && G_PARK == PARK_ROOFS) {
        float pitch = sb == SB_SHOP ? 2.4f : 4;
        along = 4 * (floorf(u0 / 4) + (along > 0 ? bays(2*ht,pitch) : 0));
        up = i >= 2 ? 3.5f * bays(2*h.y,3.5f) : 0;
        v[i] = mb_vert(b, P[i], n, along / TU[SB_FACADE], up / TV[SB_FACADE]);
      } else v[i] = mb_vert(b, P[i], n, (u0 + along) / tu, up / tv);
      mb_color(b, v[i], l.r, l.g, l.b);
    }
    mb_quad(b, v[0], v[3], v[2], v[1]);
  }
  for (int f = 0; f < 2; f++) {
    if ((f == 0 && !top) || (f == 1 && !bottom)) continue;
    float y = f == 0 ? c.y + h.y : c.y - h.y;
    v3 n = V(0, f == 0 ? 1 : -1, 0);
    v3 P[4] = { vadd(V(c.x, y, c.z), vadd(vmul(R, -h.x), vmul(F, -h.z))), vadd(V(c.x, y, c.z), vadd(vmul(R, h.x), vmul(F, -h.z))),
                vadd(V(c.x, y, c.z), vadd(vmul(R, h.x), vmul(F, h.z))), vadd(V(c.x, y, c.z), vadd(vmul(R, -h.x), vmul(F, h.z))) };
    int v[4];
    for (int i = 0; i < 4; i++) v[i] = mb_vert(b, P[i], n, P[i].x / tu, P[i].z / tu), mb_color(b, v[i], l.r, l.g, l.b);
    if (f == 0) mb_quad(b, v[0], v[3], v[2], v[1]);
    else mb_quad(b, v[0], v[1], v[2], v[3]);
  }
}
/* a flat quad on the ground (lines, crossings, sidewalk slabs' tops): x0 z0 x1 z1 at height y */
static void flat(int sb, float x0, float z0, float x1, float z1, float y, const float col[3]) {
  mesh_build *b = &SB[sb];
  t3_color l = lin(col[0], col[1], col[2]);
  v3 n = V(0, 1, 0);
  int v[4] = { mb_vert(b, V(x0, y, z0), n, x0 / TU[sb], z0 / TU[sb]), mb_vert(b, V(x1, y, z0), n, x1 / TU[sb], z0 / TU[sb]), mb_vert(b, V(x1, y, z1), n, x1 / TU[sb], z1 / TU[sb]),
               mb_vert(b, V(x0, y, z1), n, x0 / TU[sb], z1 / TU[sb]) };
  for (int i = 0; i < 4; i++) mb_color(b, v[i], l.r, l.g, l.b);
  mb_quad(b, v[0], v[3], v[2], v[1]);
}
/* a cylinder (poles, tanks, logs): from a to c, radius r */
static void cyl(int sb, v3 a, v3 c, float r, int sides, const float col[3], bool caps) {
  mesh_build *b = &SB[sb];
  t3_color l = lin(col[0], col[1], col[2]);
  v3 ax = vnorm(vsub(c, a)), p = fabsf(ax.y) < 0.9f ? V(0, 1, 0) : V(1, 0, 0);
  v3 e1 = vnorm(vcross(ax, p)), e2 = vcross(ax, e1);
  float len = vlen(vsub(c, a));
  for (int i = 0; i < sides; i++) {
    float a0 = 2 * PI_F * (float)i / (float)sides, a1 = 2 * PI_F * (float)(i + 1) / (float)sides, s0, c0, s1, c1;
    cw_sincos(a0, &s0, &c0), cw_sincos(a1, &s1, &c1);
    v3 n0 = vadd(vmul(e1, c0), vmul(e2, s0)), n1 = vadd(vmul(e1, c1), vmul(e2, s1));
    float u0 = (float)i / (float)sides * 2 * PI_F * r / TU[sb], u1 = (float)(i + 1) / (float)sides * 2 * PI_F * r / TU[sb];
    int v[4] = { mb_vert(b, vmad(a, n0, r), n0, u0, 0), mb_vert(b, vmad(a, n1, r), n1, u1, 0), mb_vert(b, vmad(c, n1, r), n1, u1, len / TV[sb]),
                 mb_vert(b, vmad(c, n0, r), n0, u0, len / TV[sb]) };
    for (int k = 0; k < 4; k++) mb_color(b, v[k], l.r, l.g, l.b);
    mb_quad(b, v[0], v[1], v[2], v[3]);
    if (caps)
      for (int e = 0; e < 2; e++) {
        v3 o = e ? c : a, n = e ? ax : vmul(ax, -1);
        int m = mb_vert(b, o, n, 0.5f, 0.5f), q0 = mb_vert(b, vmad(o, n0, r), n, c0 * 0.5f + 0.5f, s0 * 0.5f + 0.5f), q1 = mb_vert(b, vmad(o, n1, r), n, c1 * 0.5f + 0.5f, s1 * 0.5f + 0.5f);
        mb_color(b, m, l.r * 0.9f, l.g * 0.9f, l.b * 0.9f), mb_color(b, q0, l.r, l.g, l.b), mb_color(b, q1, l.r, l.g, l.b);
        if (e) mb_tri(b, m, q0, q1);
        else mb_tri(b, m, q1, q0);
      }
  }
}
/* a cone (tent and umbrella tops, roofs of huts): apex over the centre of a ring of radius r at y */
static void cone_rotated(float phase, int sb, v3 base, float r, float hgt, int sides, const float col_a[3], const float col_b[3]) {
  mesh_build *b = &SB[sb];
  for (int i = 0; i < sides; i++) {
    const float *col = (i & 1) ? col_b : col_a;
    t3_color l = lin(col[0], col[1], col[2]);
    float a0 = phase + 2*PI_F*i/sides, a1 = phase + 2*PI_F*(i+1)/sides, s0, c0, s1, c1;
    cw_sincos(a0, &s0, &c0), cw_sincos(a1, &s1, &c1);
    v3 p0 = V(base.x + c0 * r, base.y, base.z + s0 * r), p1 = V(base.x + c1 * r, base.y, base.z + s1 * r), ap = V(base.x, base.y + hgt, base.z);
    v3 n = vnorm(vcross(vsub(p1, ap), vsub(p0, ap)));
    int v0 = mb_vert(b, p0, n, 0, 0), v1 = mb_vert(b, p1, n, 1, 0), v2 = mb_vert(b, ap, n, 0.5f, 1);
    mb_color(b, v0, l.r, l.g, l.b), mb_color(b, v1, l.r, l.g, l.b), mb_color(b, v2, l.r, l.g, l.b);
    mb_tri(b, v0, v2, v1);
    /* the underside, darker */
    int w0 = mb_vert(b, p0, V(0, -1, 0), 0, 0), w1 = mb_vert(b, p1, V(0, -1, 0), 1, 0), w2 = mb_vert(b, V(base.x, base.y + hgt * 0.6f, base.z), V(0, -1, 0), 0.5f, 1);
    mb_color(b, w0, l.r * 0.5f, l.g * 0.5f, l.b * 0.5f), mb_color(b, w1, l.r * 0.5f, l.g * 0.5f, l.b * 0.5f), mb_color(b, w2, l.r * 0.5f, l.g * 0.5f, l.b * 0.5f);
    mb_tri(b, w0, w1, w2);
  }
}
static void cone(int sb, v3 base, float r, float hgt, int sides, const float col_a[3], const float col_b[3]) {
  cone_rotated(0,sb,base,r,hgt,sides,col_a,col_b);
}

/* ── colours (sRGB) ───────────────────────────────────────────────────── */
static const float WHITE[3] = { 0.95f, 0.95f, 0.93f }, OFFWHITE[3] = { 0.88f, 0.86f, 0.82f }, DARK[3] = { 0.12f, 0.12f, 0.13f };
static const float STEEL[3] = { 0.62f, 0.64f, 0.68f }, POLE[3] = { 0.24f, 0.26f, 0.3f }, ASPH[3] = { 0.36f, 0.36f, 0.38f };
static const float LINE_W[3] = { 0.95f, 0.95f, 0.92f }, LINE_Y[3] = { 1.0f, 0.78f, 0.12f }, CURB[3] = { 0.78f, 0.77f, 0.75f };
static const float PASTEL[8][3] = { { 1.0f, 0.78f, 0.62f }, { 0.62f, 0.86f, 0.9f }, { 1.0f, 0.92f, 0.62f }, { 0.96f, 0.68f, 0.72f },
                                    { 0.72f, 0.9f, 0.7f }, { 0.98f, 0.98f, 0.94f }, { 0.78f, 0.74f, 0.96f }, { 1.0f, 0.7f, 0.5f } };
static const float CITY[8][3] = { { 0.86f, 0.8f, 0.7f }, { 0.7f, 0.72f, 0.76f }, { 0.92f, 0.88f, 0.8f }, { 0.78f, 0.62f, 0.5f },
                                  { 0.6f, 0.66f, 0.72f }, { 0.94f, 0.92f, 0.88f }, { 0.82f, 0.72f, 0.62f }, { 0.68f, 0.74f, 0.7f } };
static const float BRICKS[4][3] = { { 0.78f, 0.42f, 0.3f }, { 0.86f, 0.62f, 0.44f }, { 0.62f, 0.34f, 0.26f }, { 0.9f, 0.8f, 0.64f } };
static const float CARS[10][3] = { { 0.9f, 0.12f, 0.1f }, { 0.12f, 0.35f, 0.85f }, { 0.95f, 0.95f, 0.95f }, { 0.12f, 0.12f, 0.14f }, { 0.75f, 0.76f, 0.78f },
                                   { 1.0f, 0.75f, 0.1f }, { 0.2f, 0.6f, 0.35f }, { 0.55f, 0.1f, 0.15f }, { 0.1f, 0.65f, 0.75f }, { 1.0f, 0.45f, 0.1f } };
static const float NEON[6][3] = { { 1.0f, 0.2f, 0.6f }, { 0.2f, 0.9f, 1.0f }, { 1.0f, 0.6f, 0.1f }, { 0.6f, 0.3f, 1.0f }, { 0.3f, 1.0f, 0.4f }, { 1.0f, 0.9f, 0.3f } };

/* ── pieces ───────────────────────────────────────────────────────────── */

/* One outward-facing pane per light. Use the same batch for the tower
 * offices and the apartments, even when only one floor is occupied. */
static void pane(v3 p, v3 right, v3 front, float w, float h, const float col[3]) {
  t3_color l = lin(col[0],col[1],col[2]);
  mesh_build *b = &SB[SB_GLOW];
  int v[4];
  for (int k=0; k<4; k++) {
    v3 q = vmad(p,right,k==0 || k==3 ? -w : w);
    q.y += k<2 ? -h : h;
    v[k] = mb_vert(b,q,front,0,0);
    mb_color(b,v[k],l.r,l.g,l.b);
  }
  mb_quad(b,v[0],v[1],v[2],v[3]);
}

/* Cast iron fire escapes on the inward walls of the first block.
 * Alternate the flights and leave the opposite end clear for the landing. */
static void escape_stairs(v3 wall, v3 right, v3 front, float yaw, float h) {
  static const float iron[]={.10f,.135f,.18f}, rail[]={.37f,.26f,.19f};
  v3 outer=vmad(wall,front,1.47f);
  int side=1;
  for (float y=3.92f; y<h-.1f; y+=3, side=-side) {
    v3 deck=vmad(wall,front,.76f);
    deck.y=y;
    if (y<4) wbox(SB_METAL,deck,yaw,V(2.94f,.09f,.76f),iron,0,true,true);
    else for (int e=-1;e<=1;e+=2) {
      /* Keep the stairwell open between the two landings. */
      wbox(SB_METAL,vmad(deck,right,2.42f*e),yaw,V(.52f,.09f,.76f),iron,0,true,true);
      wbox(SB_METAL,vmad(deck,front,.62f*e),yaw,V(1.9f,.09f,.14f),iron,0,true,true);
    }
    outer.y=y;
    for (int j=-6;j<=6;j++) {
      v3 post=vmad(outer,right,j*.48f);
      cyl(SB_METAL,post,vadd(post,V(0,1.06f,0)),j%3 ? .024f : .046f,4,iron,false);
    }
    for (int j=1;j<=2;j++){
      v3 mid=vadd(outer,V(0,j*.52f,0));
      wbox(SB_METAL,mid,yaw,V(2.94f,.041f,.046f),j==1 ? iron : rail,0,true,true);
    }
    for(int e=-1;e<=1;e+=2){
      v3 end=vmad(deck,right,e*2.88f);
      wbox(SB_METAL,vadd(end,V(0,1.04f,0)),yaw,V(.04f,.045f,.75f),rail,0,true,true);
      cyl(SB_METAL,vmad(end,front,.58f),vadd(vmad(end,front,-.76f),V(0,-.96f,0)),.058f,5,iron,false);
    }
    if (y+3>=h-.1f) break;
    v3 start=vmad(deck,right,-1.9f*side), step=V(0,3,0);
    step=vmad(step,right,3.8f*side);
    for(int j=1;j<14;j++)
      wbox(SB_METAL,vmad(start,step,j/14.f),yaw,V(.15f,.036f,.44f),iron,0,true,true);
    for (int e=-1;e<=1;e+=2) {
      v3 a=vmad(start,front,e*.44f);
      cyl(SB_METAL,a,vadd(a,step),.077f,5,iron,false);
    }
    v3 hand=vmad(start,front,.44f);
    for(int j=0;j<=4;j++){
      v3 a=vmad(hand,step,j*.25f);
      cyl(SB_METAL,a,vadd(a,V(0,.91f,0)),.036f,4,iron,false);
    }
    hand.y+=.91f;
    cyl(SB_METAL,hand,vadd(hand,step),.048f,5,rail,false);
  }
}

/* Window caps repeat at the same two metre spacing as the brick
 * texture. Leave the corners free for the downpipes. */
static void masonry(v3 wall, v3 right, v3 front, float yaw, float w, float h, float off) {
  static const float stone[]={.58f,.49f,.40f}, iron[]={.135f,.19f,.22f};
  for (int j=1; 3*j+2.45f<h; j++) {
    for (int i=0; i<w*.5f+1; i++) {
      float u=2*i+1-off;
      if (u<.6f || u>w-.6f) continue;
      v3 p=vmad(wall,right,w*.5f-u);
      p.y=3*j+1;
      wbox(SB_CONC,p,yaw,V(.54f,.066f,.145f),stone,0,true,true);
      p.y+=1.54f;
      wbox(SB_CONC,p,yaw,V(.52f,.11f,.087f),stone,0,true,true);
    }
  }
  for(int side=-1;side<=1;side+=2){
    v3 p=vmad(vmad(wall,right,side*(w*.5f-.20f)),front,.17f);
    cyl(SB_METAL,p,vadd(p,V(0,h,0)),.085f,7,iron,false);
    for(float y=3;y<h;y+=3)
      wbox(SB_METAL,vadd(p,V(0,y,0)),yaw,V(.12f,.07f,.23f),iron,0,true,true);
  }
  wbox(SB_METAL,vadd(wall,V(0,h,0)),yaw,V(w*.5f+.32f,.11f,.38f),iron,0,true,true);
  wbox(SB_CONC,vadd(wall,V(0,h+.48f,0)),yaw,V(w*.5f+.42f,.095f,.46f),stone,0,true,true);
}

/* Only a few apartments have their lights on. Match the glass in
 * g_brick and leave a dark strip for a blind above each lit pane. */
static void apartments(v3 center, float yaw, float width, float depth, float h, float uo) {
  static const float warm[] = { .72f,.48f,.24f }, cool[] = { .38f,.52f,.72f };
  float s,c;
  cw_sincos(yaw,&s,&c);
  v3 front = V(s,0,c), right = V(c,0,-s);
  int side = center.x*s+center.z*c < 0 ? 1 : -1;
  v3 wall = vadd(center,vmul(front,side*(depth*.5f+.035f)));
  float off = uo - 2*floorf(uo*.5f);
  bool close = G_PARK==PARK_ROOFS && fabsf(center.x-10)<106 && fabsf(center.z)<75 &&
               width>10 && vdot(center,front)<0;
  if (close) {
    masonry(wall,right,front,yaw,width,h,off);
    escape_stairs(wall,right,front,yaw,h);
  }
  for (int i=0; i<width*.5f+1; i++) {
    float u = 2*i+1-off;
    if (u < .48f || u > width-.48f) continue;
    for (int j=1; 3*j+2.45f<h; j++) {
      float lit = sh01(i,j,981u+(unsigned)(uo*100));
      if (lit < .64f) continue;
      float half = .34f+.31f*sh01(i,j,183);
      v3 p = vadd(wall,vmul(right,side*(width*.5f-u)));
      p.y = 3*j+1.05f+half;
      const float *col = lit>.92f ? cool : warm;
      if (close) {
        for (int e=-1;e<=1;e+=2)
          pane(vmad(p,right,e*.211f),right,front,.179f,half,col);
      } else pane(p,vmul(right,side),vmul(front,side),.39f,half,col);
    }
  }
}

/* The station marks the fountain side of Civic Plaza. Its clock faces -X,
 * visible above the maples even from the fountain ledge approach. */
static void plaza_station(float z, float front, float w) {
  static const float brick[] = {.48f,.225f,.15f}, stone[] = {.68f,.53f,.38f};
  static const float iron[] = {.065f,.105f,.13f}, copper[] = {.11f,.34f,.32f};
  float x = front + 2.6f;
  wbox(SB_BRICK,V(x,14,z),0,V(3.9f,10,3.8f),brick,0,true,true);
  for (int side=-1; side<=1; side+=2) {
    float edge = z+side*3.68f;
    wbox(SB_CONC,V(x-3.96f,14,edge),0,V(.21f,10,.31f),stone,0,true,true);
    /* Recessed concourse glazing behind the stone mullions. */
    float half = (w*.5f-4)*.5f;
    float wing = z+side*(4+half);
    wbox(SB_CURTAIN,V(front-.2f,8,wing),0,V(.12f,3.7f,half),copper,0,true,true);
    for (int j=-2; j<=2; j++)
      wbox(SB_CONC,V(front-.42f,8,wing+j*half*.46f),0,V(.18f,3.8f,.17f),stone,0,true,true);
    wbox(SB_PAINT,V(front-.4f,11.9f,wing),0,V(.44f,.22f,half),iron,0,true,true);
  }
  for (int i=-2; i<=2; i++) {
    float bx = z+1.26f*i;
    wbox(SB_PAINT,V(x-3.94f,9.9f,bx),0,V(.06f,5.5f,.49f),iron,0,true,true);
    wbox(SB_CURTAIN,V(x-4.02f,10,bx),0,V(.04f,5.2f,.32f),copper,0,true,true);
  }
  for (int i=0; i<2; i++) {
    float y = 16.3f+7.4f*i;
    wbox(SB_PAINT,V(x,y,z),0,V(4.32f,.24f,4.22f),iron,0,true,true);
    wbox(SB_CONC,V(x,y+.32f,z),0,V(4.46f,.12f,4.36f),stone,0,true,true);
  }
  static const float ivory[] = {.67f,.58f,.44f};
  v3 face = V(x-4.26f,20,z);
  cyl(SB_PAINT,vadd(face,V(.42f,0,0)),face,2.97f,32,iron,true);
  cyl(SB_PAINT,face,vadd(face,V(-.07f,0,0)),2.62f,32,ivory,true);
  for (int i=0; i<12; i++) {
    float s,c;
    cw_sincos(i*PI_F/6,&s,&c);
    cyl(SB_PAINT,vadd(face,V(-.1f,2*c,2*s)),vadd(face,V(-.1f,2.43f*c,2.43f*s)),.115f,5,iron,true);
  }
  v3 pivot = vadd(face,V(-.18f,0,0));
  cyl(SB_PAINT,pivot,vadd(pivot,V(0,.81f,1.12f)),.16f,6,iron,true);
  cyl(SB_PAINT,pivot,vadd(pivot,V(0,.94f,-1.63f)),.12f,6,iron,true);
  cone_rotated(PI_F*.25f,SB_PAINT,V(x,24.14f,z),6.1f,4.8f,4,copper,copper);
  for (int i=-2; i<=2; i++)
    cyl(SB_PAINT,V(x-4.32f,24.14f,z+2.15f*i),V(x,28.94f,z),.082f,5,iron,false);
  cyl(SB_METAL,V(x,28,z),V(x,31,z),.105f,6,iron,true);
}

/* a city building: facade (or brick, or glass) walls, a shopfront band with an awning, a cornice, a roof with its
 * parapet and its plant; yaw turns it, its front (shops) faces +F */
static void building(float x, float z, float yaw, float w, float d, float h, int style, const float col[3], bool shops, float uo) {
  int wall = style == 0 ? SB_FACADE : style == 1 ? SB_BRICK : SB_CURTAIN;
  float s, c;
  cw_sincos(yaw, &s, &c);
  v3 F = V(s, 0, c), R = V(c, 0, -s);
  bool distant = MOOD == scenery_mood_of(PARK_PLAZA) && x*x+z*z > 125*125;
  if (G_PARK==PARK_ROOFS && x*x+z*z>165*165) distant=true;
  float base = shops ? 4.0f : 0.0f;
  if (shops) {
    /* the ground floor: shop glass set back a little, piers between, an awning over each shop */
    wbox(SB_SHOP, V(x, 2.0f, z), yaw, V(w * 0.5f - 0.2f, 2.0f, d * 0.5f - 0.2f), WHITE, uo, false, false);
    int n = (int)(w / 7.0f);
    /* Keep the seeded colour sequence intact when omitting distant trim. */
    if (distant) for (int i=0; i<n; i++) (void)rnd();
    for (int i = 0; !distant && i <= n; i++) {
      float t = -w * 0.5f + w * (float)i / (float)(n > 0 ? n : 1);
      v3 p = vadd(V(x, 2.0f, z), vadd(vmul(R, t), vmul(F, d * 0.5f - 0.05f)));
      wbox(SB_CONC, p, yaw, V(0.35f, 2.0f, 0.3f), OFFWHITE, 0, false, false);
      if (i < n) {
        const float *ac = PASTEL[(int)(rnd() * 8) & 7];
        float aw = w / (float)n * 0.5f - 0.5f;
        v3 q = vadd(V(x, 3.55f, z), vadd(vmul(R, t + aw + 0.5f), vmul(F, d * 0.5f + 0.7f)));
        /* The promenade and the plaza face the skater from across the
         * road. Give the awnings a valance and timber shopfronts behind. */
        bool arcade = MOOD == scenery_mood_of(PARK_SUNNY) ||
                      (MOOD == scenery_mood_of(PARK_PLAZA) && x*s+z*c < 0 && x*x+z*z < 9300);
        static const float duck[] = { .09f,.32f,.33f }, oxide[] = { .69f,.26f,.15f };
        const float *cloth = arcade ? ((i+(int)uo)&1 ? duck : oxide) : ac;
        wbox(SB_PAINT,q,yaw,V(aw,.12f,.75f),cloth,0,true,true);
        if (arcade) {
          wbox(SB_PAINT,vadd(q,vmul(F,.70f)),yaw,V(aw,.27f,.06f),cloth,0,true,true);
          wbox(SB_PAINT,vadd(vmad(q,F,.72f),V(0,-.19f,0)),yaw,V(aw,.038f,.06f),OFFWHITE,0,true,true);
          for (int j=-1; j<=1; j++) {
            v3 post = vmad(vmad(q,F,-.8f),R,aw*.66f*j);
            post.y = 1.77f;
            wbox(SB_WOOD,post,yaw,V(.083f,1.65f,.11f),POLE,0,true,false);
          }
          wbox(SB_PAINT,vadd(vmad(q,F,-.73f),V(0,-.91f,0)),yaw,V(aw,.08f,.085f),POLE,0,true,true);
          for (int j=-1; j<=1; j+=2) {
            v3 light = vmad(q,R,.5f*aw*j);
            cyl(SB_METAL,light,vadd(light,V(0,-.66f,0)),.031f,5,POLE,false);
            cone(SB_METAL,vadd(light,V(0,-.69f,0)),.26f,.21f,10,POLE,POLE);
            cyl(SB_GLOW,vadd(light,V(0,-.75f,0)),vadd(light,V(0,-.68f,0)),.17f,8,(float[]){1,.74f,.37f},true);
          }
        }
      }
    }
    wbox(SB_CONC, V(x, 4.1f, z), yaw, V(w * 0.5f + 0.15f, 0.12f, d * 0.5f + 0.15f), OFFWHITE, 0, false, true);
  }
  float hh = (h - base) * 0.5f;
  wbox(wall, V(x, base + hh, z), yaw, V(w * 0.5f, hh, d * 0.5f), col, uo, false, false);
  if (style == 1 && shops && MOOD->windows_lit > 0) apartments(V(x,0,z),yaw,w,d,h,uo);
  if (style == 0 && shops && !distant) {
    /* depth on the near facades: a sill course at every floor and piers between the bays, standing out of the wall */
    bool dusk = G_PARK == PARK_ROOFS;
    float storey = dusk ? (h-base)/bays(h-base,3.5f) : 3.5f;
    float bay = dusk ? w/bays(w,4) : 4;
    for (float y = dusk ? base+storey : 7; y < h-1; y += storey)
      for (int e = 0; e < 2; e++) {
        v3 n = e ? F : vmul(F, -1);
        wbox(SB_CONC, vadd(V(x, y + 0.12f, z), vmul(n, d * 0.5f + 0.06f)), yaw, V(w * 0.5f, 0.1f, 0.08f), dusk ? STEEL : OFFWHITE, 0, true, true);
      }
    for (float a = -w*.5f+bay; a < w*.5f-1; a += 2*bay)
      for (int e = 0; e < 2; e++) {
        v3 n = e ? F : vmul(F, -1);
        wbox(dusk ? SB_CONC : SB_FACADE, vadd(V(x, base + hh, z), vadd(vmul(n, d * 0.5f + 0.1f), vmul(R, a))), yaw, V(0.35f, hh, 0.1f), col, uo + a, false, false);
      }
  }
  /* the cornice and the roof, its parapet and its plant */
  if (distant) {
    /* From street level the four parapets read as a single silhouette. */
    wbox(SB_CONC,V(x,h+.61f,z),yaw,V(w*.5f+.24f,.64f,d*.5f+.24f),OFFWHITE,0,true,false);
  } else {
    wbox(SB_CONC, V(x, h + 0.25f, z), yaw, V(w * 0.5f + 0.3f, 0.25f, d * 0.5f + 0.3f), OFFWHITE, 0, false, true);
    wbox(SB_ROOF, V(x, h + 0.45f, z), yaw, V(w * 0.5f, 0.02f, d * 0.5f), OFFWHITE, 0, true, false);
    for (int e = 0; e < 4; e++) {
      v3 n = e == 0 ? R : e == 1 ? vmul(R, -1) : e == 2 ? F : vmul(F, -1);
      float off = e < 2 ? w * 0.5f : d * 0.5f, len = e < 2 ? d * 0.5f : w * 0.5f;
      v3 p = vadd(V(x, h + 0.85f, z), vmul(n, off + 0.12f));
      wbox(SB_CONC, p, yaw + (e < 2 ? 0 : PI_F * 0.5f), V(0.15f, 0.4f, len + 0.25f), OFFWHITE, 0, true, false);
    }
  }
  int units = 1 + (int)(rnd() * 3);
  for (int i = 0; i < units; i++) {
    v3 p = vadd(V(x, h + 1.2f, z), vadd(vmul(R, rr(-w * 0.3f, w * 0.3f)), vmul(F, rr(-d * 0.3f, d * 0.3f))));
    v3 half = V(rr(0.8f, 1.6f), 0.75f, rr(0.8f, 1.4f));
    if (!distant) wbox(SB_METAL, p, yaw, half, STEEL, 0, true, false);
  }
  if (style == 1 && rnd() < 0.5f && !distant) { /* a water tank on legs */
    v3 p = vadd(V(x, h + 0.45f, z), vadd(vmul(R, w * 0.2f), vmul(F, -d * 0.2f)));
    static const float tank[3] = { 0.55f, 0.4f, 0.28f };
    for (int l = 0; l < 4; l++) {
      float a = (float)l * PI_F * 0.5f + 0.78f, sa, ca;
      cw_sincos(a, &sa, &ca);
      cyl(SB_METAL, vadd(p, V(ca * 1.3f, 0, sa * 1.3f)), vadd(p, V(ca * 1.3f, 3.0f, sa * 1.3f)), 0.08f, 5, POLE, false);
    }
    cyl(SB_WOOD, vadd(p, V(0, 3.0f, 0)), vadd(p, V(0, 6.0f, 0)), 1.7f, 12, tank, true);
    cone(SB_METAL, vadd(p, V(0, 6.0f, 0)), 1.8f, 1.0f, 12, POLE, POLE);
  }
}
/* a convex side profile (points along the run f and up y, counter clockwise seen from +R) extruded across +-w about
 * (x, z), each edge its own colour (a windscreen dark, the bonnet painted) */
static void extrude(int sb, float x, float z, float yaw, const float (*P)[2], int n, float w, const float *const *ecol, const float cap[3]) {
  mesh_build *b = &SB[sb];
  float s, c;
  cw_sincos(yaw, &s, &c);
  v3 F = V(s, 0, c), R = V(c, 0, -s), O = V(x, 0, z);
#define PT(i, sd) vadd(vadd(O, vmul(F, P[i][0])), vadd(V(0, P[i][1], 0), vmul(R, (sd) * w)))
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    float df = P[j][0] - P[i][0], dy = P[j][1] - P[i][1], l = sqrtf(df * df + dy * dy);
    if (l < 1e-4f) continue;
    /* outward: the edge turned clockwise in the (f, y) plane */
    v3 nn = vnorm(vadd(vmul(F, dy / l), V(0, -df / l, 0)));
    t3_color cl = lin(ecol[i][0], ecol[i][1], ecol[i][2]);
    int v[4] = { mb_vert(b, PT(i, -1), nn, 0, 0), mb_vert(b, PT(j, -1), nn, 1, 0), mb_vert(b, PT(j, 1), nn, 1, 1), mb_vert(b, PT(i, 1), nn, 0, 1) };
    for (int k = 0; k < 4; k++) mb_color(b, v[k], cl.r, cl.g, cl.b);
    mb_quad(b, v[0], v[3], v[2], v[1]);
  }
  t3_color cc = lin(cap[0], cap[1], cap[2]);
  for (int sd = -1; sd <= 1; sd += 2) {
    v3 nn = vmul(R, (float)sd);
    int first = mb_vert(b, PT(0, sd), nn, 0, 0);
    mb_color(b, first, cc.r, cc.g, cc.b);
    int prev = -1;
    for (int i = 1; i < n; i++) {
      int v = mb_vert(b, PT(i, sd), nn, 0, 0);
      mb_color(b, v, cc.r, cc.g, cc.b);
      if (prev >= 0) {
        if (sd > 0) mb_tri(b, first, v, prev);
        else mb_tri(b, first, prev, v);
      }
      prev = v;
    }
  }
#undef PT
}
/* Share the car paint batch across the whole street. Side windows are
 * inset in a continuous painted frame with a centre pillar. */
static void car_window(v3 origin, v3 f, v3 out, float sill, float roof, float a, float b, float c, float d) {
  mesh_build *m = &SB[SB_CAR];
  t3_color low = lin(.065f,.095f,.14f), high = lin(.24f,.32f,.39f);
  float along[] = {a,b,c,d};
  int v[4];
  for (int i=0;i<4;i++) {
    v3 p = vmad(origin,f,along[i]);
    p.y = i<2 ? sill : roof;
    v[i] = mb_vert(m,p,out,0,0);
    t3_color tint = i<2 ? low : high;
    mb_color(m,v[i],tint.r,tint.g,tint.b);
  }
  if (vdot(vcross(f,V(0,1,0)),out)>0) mb_quad(m,v[0],v[1],v[2],v[3]);
  else mb_quad(m,v[0],v[3],v[2],v[1]);
}

/* One radial strip from tread to alloy lip and a recessed centre.
 * Share the ring vertices across sectors, including the tyre sidewall. */
static void car_wheel(v3 centre, v3 out) {
  mesh_build *m = &SB[SB_CAR];
  const float radius[] = {.325f,.325f,.294f,.202f,.174f,.08f};
  const float offset[] = {-.19f,-.018f,.013f,.015f,.008f,-.006f};
  const float shade[] = {.045f,.06f,.12f,.105f,.79f,.32f};
  v3 up=V(0,1,0), along=vcross(out,up);
  enum { N=12 };
  int prev[N];
  for (int j=0;j<6;j++) {
    int ring[N];
    t3_color tint=lin(shade[j],shade[j],shade[j]*1.04f);
    for (int i=0;i<N;i++) {
      float s,c;
      cw_sincos(2*PI_F*i/N,&s,&c);
      v3 radial=vadd(vmul(up,c),vmul(along,s));
      v3 p=vmad(vmad(centre,radial,radius[j]),out,offset[j]);
      v3 n=j<2 ? radial : j==2 ? vnorm(vadd(radial,out)) : out;
      ring[i]=mb_vert(m,p,n,0,0);
      mb_color(m,ring[i],tint.r,tint.g,tint.b);
    }
    if (j) for (int i=0;i<N;i++) {
      int k=(i+1)%N;
      mb_quad(m,prev[i],prev[k],ring[k],ring[i]);
    }
    for (int i=0;i<N;i++) prev[i]=ring[i];
  }
  for (int i=2;i<N;i++) mb_tri(m,prev[0],prev[i-1],prev[i]);
}

static float forest_floor(float x, float z);

/* One transparent batch for every parked vehicle. The soft perimeter
 * fades out before the next bay. Wheel centres are .76 m in from the ends. */
static t3_material *under_car_material(void) {
  enum { W=64, H=32 };
  uint8_t px[W*H*4];
  for (int j=0;j<H;j++) for (int i=0;i<W;i++) {
    float u=fabsf((i+.5f)*2/W-1), v=fabsf((j+.5f)*2/H-1);
    float x=(u-.55f)*18, z=(v-.65f)*11;
    float shade=.59f*(1-sstep(.59f,.99f,u))*(1-sstep(.48f,.98f,v))
                 +.4f*expf(-x*x-z*z);
    int k=(j*W+i)*4;
    px[k]=px[k+1]=px[k+2]=255;
    px[k+3]=(uint8_t)(255*shade);
  }
  t3_texture *map=t3_texture_new(W,H,px);
  map->wrap_s=map->wrap_t=T3_REPEAT;
  map->color_space=T3_NO_COLOR_SPACE;
  t3_material *m=t3_mesh_basic_material_new(0x080e18);
  m->vertex_colors=m->transparent=true;
  m->depth_write=false;
  t3_material_set_texture(m,T3_MAP,map);
  t3_release(map);
  return m;
}

static void car(float x, float z, float yaw, const float col[3], bool van) {
  float s, c;
  cw_sincos(yaw, &s, &c);
  v3 F = V(s, 0, c), R = V(c, 0, -s), O = V(x,0,z);
  static const float glass[] = {.08f,.13f,.18f}, trim[] = {.095f,.10f,.115f},
                     light[] = {1,.95f,.8f}, tail[] = {.74f,.06f,.04f};
  const float L = van ? 2.45f : 2.25f, W = .88f;
  int paint=SB[SB_CAR].nv, lenses=SB[SB_GLOW].nv;
  const float body[][2] = {{-L+.09f,.24f},{L-.12f,.24f},{L,.42f},{L-.03f,.70f},
                            {L-.36f,.80f},{.96f,.92f},{-1.49f,.96f},{-L,.81f},{-L,.42f}};
  const float *bc[] = {trim,trim,col,col,col,col,col,col,trim};
  extrude(SB_CAR,x,z,yaw,body,9,W,bc,col);
  /* Turn the reflection under the rocker panel and up at the belt
   * line. Only the two side faces share these smooth normals. */
  for (int i=paint;i<SB[SB_CAR].nv;i++) {
    float *n=SB[SB_CAR].nor+3*i;
    if (fabsf(n[0]*R.x+n[2]*R.z)<.99f) continue;
    float t=sstep(.23f,.95f,SB[SB_CAR].pos[3*i+1]);
    v3 normal=vnorm(V(n[0],-.34f+.51f*t,n[2]));
    n[0]=normal.x;
    n[1]=normal.y;
    n[2]=normal.z;
    for (int k=0;k<3;k++) SB[SB_CAR].col[3*i+k]*=.18f+.58f*t;
  }
  if (van) {
    const float top[][2] = {{-2.38f,.79f},{1.62f,.79f},{1.07f,1.85f},{.92f,1.99f},{-2.28f,1.99f},{-2.38f,1.88f}};
    const float *tc[] = {col,glass,col,col,col,col};
    extrude(SB_CAR,x,z,yaw,top,6,.84f,tc,col);
  } else {
    const float cab[][2] = {{-1.78f,.87f},{1.33f,.87f},{.54f,1.44f},{.30f,1.49f},{-.73f,1.49f},{-1.01f,1.39f}};
    const float *cc[] = {col,glass,col,col,col,glass};
    extrude(SB_CAR,x,z,yaw,cab,6,.785f,cc,col);
  }
  for (int side=-1;side<=1;side+=2) {
    v3 out=vmul(R,(float)side), sidewall=vmad(O,out,van ? .849f : .794f);
    if (van) {
      car_window(sidewall,F,out,1.09f,1.82f,-.04f,1.38f,.99f,-.04f);
      car_window(sidewall,F,out,1.09f,1.82f,-2.16f,-.16f,-.16f,-2.16f);
    } else {
      car_window(sidewall,F,out,.98f,1.405f,-.12f,1.05f,.48f,-.17f);
      car_window(sidewall,F,out,.99f,1.405f,-1.45f,-.23f,-.28f,-.84f);
    }
    v3 mirror=vmad(vmad(O,out,.934f),F,van ? 1.22f : .92f);
    mirror.y=van ? 1.18f : .99f;
    wbox(SB_CAR,mirror,yaw,V(.155f,van ? .125f : .065f,.073f),trim,0,true,true);
    for (int end=-1;end<=1;end+=2) {
      v3 wheel=vmad(vmad(O,out,.912f),F,end*(L-.76f));
      wheel.y=.325f;
      car_wheel(wheel,out);
      v3 lamp=vmad(vmad(O,out,.59f),F,end*(L-.014f));
      lamp.y=end>0 ? .64f : .699f;
      wbox(SB_GLOW,lamp,yaw,V(.205f,.056f,.046f),end>0 ? light : tail,0,true,true);
    }
    v3 bumper=vmad(O,F,side*L);
    bumper.y=.41f;
    wbox(SB_CAR,bumper,yaw,V(.848f,.08f,.058f),trim,0,true,true);
  }
  /* The verges are below park level. Sample the same triangles as the
   * forest, including at the far ends of the coastal street. */
  float y=forest_floor(x,z);
  for (int i=paint;i<SB[SB_CAR].nv;i++) SB[SB_CAR].pos[3*i+1]+=y;
  for (int i=lenses;i<SB[SB_GLOW].nv;i++) SB[SB_GLOW].pos[3*i+1]+=y;
  mesh_build *b=&SB[SB_UNDERCAR];
  int first=b->nv;
  for (int k=0;k<4;k++) {
    float u=k>=2, v=k==1 || k==2;
    v3 p=vmad(vmad(O,F,(2*u-1)*(L+.44f)),R,(2*v-1)*1.32f);
    p.y=forest_floor(p.x,p.z)+.018f;
    int a=mb_vert(b,p,V(0,1,0),u,v);
    mb_color(b,a,1,1,1);
  }
  mb_quad(b,first,first+3,first+2,first+1);
}
/* a street lamp: a pole, an arm, a head with a glowing lens */
static void street_lamp(float x, float z, float yaw) {
  float s, c;
  cw_sincos(yaw, &s, &c);
  v3 F = V(s, 0, c);
  cyl(SB_METAL, V(x, 0, z), V(x, 6.5f, z), 0.09f, 6, POLE, false);
  v3 head = vadd(V(x, 6.4f, z), vmul(F, 1.3f));
  cyl(SB_METAL, V(x, 6.4f, z), head, 0.05f, 5, POLE, false);
  wbox(SB_METAL, head, yaw, V(0.22f, 0.08f, 0.4f), POLE, 0, true, true);
  static const float lamp[3] = { 1.0f, 0.88f, 0.62f };
  wbox(SB_GLOW, vadd(head, V(0, -0.09f, 0)), yaw, V(0.17f, 0.01f, 0.33f), lamp, 0, false, true);
}
/* a palm: a leaning ringed trunk and drooping fronds */
static void palm(float x, float z, float h, float lean) {
  float s, c;
  cw_sincos(lean, &s, &c);
  static const float bark[3] = { 0.6f, 0.48f, 0.34f };
  v3 prev = V(x, 0, z);
  for (int i = 1; i <= 6; i++) {
    float t = (float)i / 6;
    v3 p = V(x + s * 1.4f * t * t, h * t, z + c * 1.4f * t * t);
    cyl(SB_WOOD, prev, p, 0.2f - 0.07f * t, 7, bark, false);
    prev = p;
  }
  /* Advance by the original ten fronds × eight samples so new palm
   * detail never shifts subsequent trees or street furniture. */
  for (int i=0;i<80;i++) rnd();
  scenery_palm_crown(&SB[SB_LEAF],prev);
}

/* Spiral phyllotaxis gives each tier an irregular outline. The younger
 * central leaves reach up through the older, yellowing skirt. */
void scenery_palm_crown(mesh_build *b, v3 crown) {
  uint32_t seed = sh((int)(crown.x*17),(int)(crown.z*17),916);
  bool close = fabsf(crown.z)<60 && fabsf(crown.x)<60;
  int count = close ? 17 : 10, steps = close ? 5 : 4;
  for (int f=0;f<count;f++) {
    float age = (float)f/(count-1);
    float a = f*2.39996f + 6.28f*sh01(0,1,seed) + .28f*sh01(f,2,seed), sa, ca;
    cw_sincos(a,&sa,&ca);
    v3 d = V(ca,0,sa), side = V(-sa,0,ca);
    float len = (2.9f+.9f*sh01(f,3,seed))*(.44f+.56f*sstep(0,.39f,age)-.27f*sstep(.7f,1,age));
    float lift = 2.9f-3.05f*age+.32f*sh01(f,4,seed);
    float drop = .41f+.67f*age+.24f*sh01(f,5,seed);
    float tint = .77f+.53f*sh01(f,6,seed);
    float dry = sstep(.72f,1,age);
    t3_color l = lin(.33f+.26f*dry,.57f-.14f*dry,.29f-.09f*dry);
    int last[3] = {0};
    for (int k = 0; k <= steps; k++) {
      float t = (float)k/steps, arc = lift*t*(2-t) - drop*2.15f*t*t;
      float w = .50f*(.04f+4*t*(1-t))*(1-.20f*sh01(f,k,seed));
      v3 rib = vadd(crown,vadd(vmul(d,len*t),V(0,arc,0)));
      v3 n = vnorm(vadd(V(0,1,0),vmul(d,(4.3f*drop*t-2*lift*(1-t))/len)));
      int row[3];
      for(int j=0;j<3;j++) {
        float edge = (float)(j-1);
        v3 pos = vadd(rib,vadd(vmul(side,w*edge),V(0,j==1 ? 0 : -(.40f+.22f*t)*w,0)));
        row[j] = mb_vert(b,pos,vnorm(vadd(n,vmul(side,.42f*edge))),t,j*.5f);
        float shade = (.58f+.63f*t)*(j==1 ? 1.22f : .91f);
        mb_color(b,row[j],l.r*shade*tint,l.g*shade,l.b*(1.2f-.4f*t));
      }
      if(k) for(int j=0;j<2;j++) {
        mb_tri(b,last[j],row[j+1],row[j]);
        mb_tri(b,last[j],last[j+1],row[j+1]);
      }
      memcpy(last,row,sizeof row);
    }
  }
}
/* a lumber stack: boards on bearers, lumber sides, sawn ends */
static void lumber_stack(float x, float z, float yaw, float w, float d, float h) {
  static const float bearer[3] = { 0.42f, 0.34f, 0.26f }, endc[3] = { 0.95f, 0.8f, 0.58f }, lum[3] = { 1, 1, 1 };
  wbox(SB_WOOD, V(x, 0.08f, z), yaw, V(w * 0.5f, 0.08f, 0.1f), bearer, 0, true, false);
  float s, c;
  cw_sincos(yaw, &s, &c);
  v3 F = V(s, 0, c);
  wbox(SB_WOOD, vadd(V(x, 0.08f, z), vmul(F, d * 0.4f)), yaw, V(w * 0.5f, 0.08f, 0.1f), bearer, 0, true, false);
  wbox(SB_WOOD, vadd(V(x, 0.08f, z), vmul(F, -d * 0.4f)), yaw, V(w * 0.5f, 0.08f, 0.1f), bearer, 0, true, false);
  wbox(SB_LUMBER, V(x, 0.16f + h * 0.5f, z), yaw, V(w * 0.5f, h * 0.5f, d * 0.5f), lum, rr(0, 10), true, false);
  (void)endc;
}

/* ── the ground ──────────────────────────────────────────────────────── */
typedef struct ground_fn {
  float flat;       /* metres past the park's bounds kept level */
  float hill, mtn;  /* heights of the near hills and the far mountains */
  float mtn_r;      /* where the mountains start */
} ground_fn;
static v3 G_LO, G_HI;
static ground_fn GF;

static float rect_dist(float x, float z) {
  float dx = fmaxf(fmaxf(G_LO.x - x, x - G_HI.x), 0), dz = fmaxf(fmaxf(G_LO.z - z, z - G_HI.z), 0);
  return sqrtf(dx * dx + dz * dz);
}
static float ground_h(float x, float z) {
  float d = rect_dist(x, z);
  if (G_PARK == PARK_SUNNY && x > G_HI.x + 8) { /* the beach falls to the sea */
    float t = x - G_HI.x - 8;
    float seabed = -.05f - .008f*t - (t > 60 ? (t - 60)*.04f : 0);
    if (t < 210) return seabed;
    /* Two distant island ridges leave the sea open behind the pier. */
    float swell = sfbm(x/110,z/156,4,491);
    float ridge = 1 - fabsf(t-430-.25f*z)/190;
    float outer = 1 - fabsf(t-735+.38f*z)/240;
    float channel = sstep(30,240,fabsf(z+25));
    return fmaxf(seabed,channel*(swell+.2f)*fmaxf(77*ridge,132*outer)-11);
  }
  float h = -0.05f;
  float hills = GF.hill * sfbm(x / 260.0f, z / 260.0f, 4, 7u + (uint32_t)G_PARK);
  float m = sfbm(x / 520.0f, z / 520.0f, 5, 19u + (uint32_t)G_PARK);
  float mtn = GF.mtn * sstep(0.35f, 0.85f, m);
  h += hills * sstep(GF.flat, GF.flat + 180, d) + mtn * sstep(GF.mtn_r, GF.mtn_r + 400, d);
  if (G_PARK == PARK_SUNNY && x > G_HI.x - 30) h *= sstep(G_HI.x + 8, G_HI.x - 30, x); /* no hills on the beach side */
  if (G_PARK == PARK_MEGA) {
    /* Scale the hills about the gravel datum. Scaling the clearance
     * too put the gravel within the depth tolerance of the outer slabs,
     * so plane separation lifted the whole runway through its paint. */
    h = -.05f + (h + .05f)*.22f;
    /* A low apron of scree and a second range visible through the gaps. */
    float ridge = 1-fabsf(2*sfbm(x/120,z/105,4,345)-1);
    float rock = sfbm(x/38,z/41,3,359);
    h += sstep(58,108,d)*(1-sstep(111,184,d))*rock*rock*23;
    h += sstep(132,246,d)*(1-sstep(251,385,d))*(2+ridge*ridge*10+rock*8);
  }
  if (G_PARK == PARK_BARN) {
    /* Bring the forested ridge inside the marine haze, with a dip
     * behind the sawmill that catches the morning light. */
    float r = sqrtf(x*x+z*z);
    h *= .38f;
    /* A broken alpine skyline beyond the low, wooded saddle. */
    float ridge = 1-fabsf(2*sfbm(x/158,z/158,4,177)-1);
    h += sstep(330,565,r)*(48+148*ridge*ridge+52*sfbm(x/78,z/78,3,189));
    h += sstep(149,218,r)*(1-sstep(220,310,r))*(6+15*sfbm(x/52,z/54,3,353));
  }
  return h;
}
/* what the ground is at (x, z): 0 grass and scrub, 1 sand, 2 street; its colour */
static int ground_zone(float x, float z, float h, float col[3]) {
  float d = rect_dist(x, z), n = sfbm(x / 40.0f, z / 40.0f, 3, 41u), far = sstep(150, 700, d);
  const scenery_mood *m = MOOD;
  int zone = 0;
  for (int i = 0; i < 3; i++) col[i] = m->ground_near[i] + (m->ground_far[i] - m->ground_near[i]) * far;
  for (int i = 0; i < 3; i++) col[i] *= 0.85f + 0.3f * n;
  if (h > 60) for (int i = 0; i < 3; i++) col[i] += (m->rock[i] - col[i]) * sstep(60, 220, h);
  if (G_PARK == PARK_MEGA) {
    /* Dark dry washes wind between brighter fans of scree. */
    float wash = sstep(.08f,.34f,fabsf(2*sfbm(x/79,z/95,3,123)-1));
    float t = sstep(22,68,d);
    float v = .59f+.33f*wash+.18f*sstep(0,11,h);
    for (int i=0;i<3;i++) col[i] *= 1+t*(v-1);
  }
  if (G_PARK == PARK_BARN && h > 100) {
    float snow = sstep(192,245,h+54*(n-.5f));
    for (int i=0; i<3; i++) col[i] += (.98f-col[i])*snow;
  }
  if (G_PARK == PARK_SUNNY && x > G_HI.x + 6) {
    zone = 1;
    static const float dry[3] = { 0.98f, 0.88f, 0.66f }, wet[3] = { 0.78f, 0.66f, 0.48f };
    float t = sstep(G_HI.x + 50, G_HI.x + 64, x);
    for (int i = 0; i < 3; i++) col[i] = (dry[i] + (wet[i] - dry[i]) * t) * (0.95f + 0.1f * n);
  }
  if ((G_PARK == PARK_PLAZA || G_PARK == PARK_ROOFS) && d < 420) {
    zone = 2;
    for (int i = 0; i < 3; i++) col[i] = ASPH[i] * (0.9f + 0.2f * n);
  }
  if ((G_PARK == PARK_BARN || G_PARK == PARK_MEGA) && d < (G_PARK == PARK_BARN ? 90 : 40)) { /* the yard's gravel */
    static const float grav[3] = { 0.52f, 0.47f, 0.4f };
    float t = sstep(G_PARK == PARK_BARN ? 70 : 25, G_PARK == PARK_BARN ? 90 : 40, d);
    for (int i = 0; i < 3; i++) col[i] = grav[i] * (0.9f + 0.2f * n) * (1 - t) + col[i] * t;
  }
  return zone;
}
/* The treeline must sit on the tessellated hillside. Sampling its
 * noise again between the distant rings can lift whole crowns clear. */
enum { NR = 64, NA = 128 };
static float rad[NR + 1], ring_y[NR+1][NA];
static float forest_floor(float x, float z) {
  x -= (G_LO.x+G_HI.x)*.5f;
  z -= (G_LO.z+G_HI.z)*.5f;
  float a = cw_atan2(z,x);
  if (a < 0) a += 2*PI_F;
  int j = CW_MIN((int)(a*NA/(2*PI_F)),NA-1), next = (j+1)%NA;
  float step = 2*PI_F/NA;
  /* Coordinates along the two radial edges of the sector. */
  float u = (x*cw_sin((j+1)*step)-z*cw_cos((j+1)*step))/cw_sin(step);
  float v = (z*cw_cos(j*step)-x*cw_sin(j*step))/cw_sin(step);
  int i = 0;
  while (i < NR-1 && rad[i+1] < u+v) i++;
  float f = clampf((u+v-rad[i])/(rad[i+1]-rad[i]),0,1);
  float lo = ring_y[i][j], hi = ring_y[i+1][next];
  /* The ground quad splits along the low-j to high-next diagonal. */
  if (i && u < (1-f)*rad[i])
    return lo*(u/rad[i]) + ring_y[i][next]*(1-f-u/rad[i]) + hi*f;
  return lo*(1-f) + hi*(v/rad[i+1]) + ring_y[i+1][j]*(f-v/rad[i+1]);
}

static void canyon_rim(mesh_build *ground);
static void build_ground(cw_node parent, t3_material *mats[3]) {
  v3 c = vmul(vadd(G_LO, G_HI), 0.5f);
  const float RMAX = 1700;
  float r0 = fmaxf(G_HI.x - G_LO.x, G_HI.z - G_LO.z) * 0.75f + 10;
  /* a disc of radius r0 (the park and round it, flat) and rings out from it, spaced wider with the distance */
  rad[0] = 0;
  for (int i = 1; i <= NR; i++) {
    float t = (float)(i - 1) / (float)(NR - 1);
    rad[i] = i == 1 ? r0 * 0.5f : r0 * 0.5f + (RMAX - r0 * 0.5f) * t * t;
  }
  mesh_build mb[3] = { { 0 }, { 0 }, { 0 } };
  /* The closed outer scarp hides the plain beyond it. Stop once
   * the whole rim is over ground, retaining the near placement grid. */
  for (int i = 0; i < NR && (G_PARK != PARK_MEGA || rad[i] < 300); i++)
    for (int j = 0; j < NA; j++) {
      float a0 = 2 * PI_F * (float)j / NA, a1 = 2 * PI_F * (float)(j + 1) / NA, s0, c0, s1, c1;
      cw_sincos(a0, &s0, &c0), cw_sincos(a1, &s1, &c1);
      v3 P[4] = { V(c.x + c0 * rad[i], 0, c.z + s0 * rad[i]), V(c.x + c1 * rad[i], 0, c.z + s1 * rad[i]), V(c.x + c1 * rad[i + 1], 0, c.z + s1 * rad[i + 1]),
                  V(c.x + c0 * rad[i + 1], 0, c.z + s0 * rad[i + 1]) };
      float col[4][3];
      v3 N[4];
      for (int k = 0; k < 4; k++) {
        P[k].y = ground_h(P[k].x, P[k].z);
        float e = 2.0f;
        N[k] = vnorm(V(ground_h(P[k].x - e, P[k].z) - ground_h(P[k].x + e, P[k].z), 2 * e, ground_h(P[k].x, P[k].z - e) - ground_h(P[k].x, P[k].z + e)));
      }
      ring_y[i][j] = P[0].y;
      ring_y[i+1][j] = P[3].y;
      /* none under the park (its bowls and pits go below the ground): the park's own ground covers it */
      bool inside = true;
      for (int k = 0; k < 4; k++) inside = inside && P[k].x > G_LO.x + 1 && P[k].x < G_HI.x - 1 && P[k].z > G_LO.z + 1 && P[k].z < G_HI.z - 1;
      if (inside) continue;
      v3 mid = vmul(vadd(vadd(P[0], P[1]), vadd(P[2], P[3])), 0.25f);
      float mc[3];
      int zone = ground_zone(mid.x, mid.z, mid.y, mc);
      for (int k = 0; k < 4; k++) ground_zone(P[k].x, P[k].z, P[k].y, col[k]);
      mesh_build *b = &mb[zone];
      float tile = zone == 1 ? 4.0f : zone == 2 ? 4.0f : 8.0f;
      int v[4];
      for (int k = 0; k < 4; k++) {
        v[k] = mb_vert(b, P[k], N[k], P[k].x / tile, P[k].z / tile);
        t3_color l = lin(clampf(col[k][0], 0, 1), clampf(col[k][1], 0, 1), clampf(col[k][2], 0, 1));
        mb_color(b, v[k], l.r, l.g, l.b);
      }
      if (i == 0) mb_tri(b, v[0], v[2], v[3]);
      else mb_quad(b, v[0], v[1], v[2], v[3]);
    }
  if (G_PARK == PARK_MEGA) canyon_rim(&mb[1]);
  for (int z = 0; z < 3; z++) {
    if (!mb[z].nv) { mb_free(&mb[z]); continue; }
    t3_geometry *g = mb_finish(&mb[z]);
    t3_mesh *me = t3_mesh_new(g, mats[z]);
    me->base.cast_shadow = false, me->base.receive_shadow = false; /* outside the sun's map: no shadow look-ups for it */
    cw_node n = cw_node_new("Node3D", "Ground");
    cw_node_add_child(parent, n);
    cw_node3d_set_object(n, &me->base);
    t3_release(me), t3_release(g);
  }
}

/* ── materials ───────────────────────────────────────────────────────── */
static t3_material *tex_mat(int kind, float rough, float metal, float ns, bool vcol) {
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors = vcol;
  m->roughness = rough, m->metalness = metal;
  /* the scenery is seen from tens of metres off: its colour map only (no normal, roughness or occlusion maps: three
     texture reads a pixel saved over a whole town, four times over in a four-way split) */
  (void)ns;
  t3_material_set_texture(m, T3_MAP, tex_get(kind)->map);
  return m;
}
static t3_material *sb_material(int sb) {
  t3_material *m;
  switch (sb) {
  case SB_FACADE:
    m = tex_mat(TEX_FACADE, 0.8f, 0, 0.8f, true);
    if (MOOD->windows_lit > 0) {
      t3_material_set_texture(m, T3_EMISSIVE_MAP, tex_get(TEX_FACADE_LIT)->map);
      m->emissive = (t3_color){ 1, 1, 1 };
      m->emissive_intensity = MOOD->windows_lit;
    }
    return m;
  case SB_BRICK:
    m = tex_mat(MAT_BRICK, 1, 0, 1.0f, true);
    return m;
  case SB_CURTAIN: return tex_mat(TEX_CURTAIN, 0.25f, 0.3f, 0.4f, true);
  case SB_SHOP:
    m = tex_mat(G_PARK == PARK_ROOFS ? TEX_FACADE : TEX_CURTAIN, 0.3f, 0.2f, 0.4f, true);
    m->emissive = lin(1.0f, 0.85f, 0.6f);
    if (G_PARK == PARK_ROOFS) {
      t3_material_set_texture(m, T3_EMISSIVE_MAP, tex_get(TEX_FACADE_LIT)->map);
      m->color = lin(.29f,.35f,.4f);
      m->emissive_intensity = .24f;
    } else m->emissive_intensity = MOOD->windows_lit > 0 ? 0.25f : 0.05f;
    return m;
  case SB_ROOF: return tex_mat(MAT_ROOF, 1, 0, 1.0f, true);
  case SB_CONC: return tex_mat(MAT_CONCRETE, 1, 0, 0.8f, true);
  case SB_TILE: return tex_mat(MAT_TILE, 1, 0, 0.8f, true);
  case SB_ASPH: return tex_mat(MAT_ASPHALT, 1, 0, 1.0f, true);
  case SB_PAINT: return tex_mat(MAT_PAINT, 1, 0, 0.5f, true);
  case SB_METAL: return tex_mat(MAT_METAL, 0.45f, 0.7f, 0.4f, true);
  case SB_WOOD: return tex_mat(MAT_WOOD, 1, 0, 0.8f, true);
  case SB_CORR: return tex_mat(TEX_CORRUGATED, 1, 0.5f, 1.0f, true);
  case SB_LUMBER: return tex_mat(TEX_LUMBER, 1, 0, 1.0f, true);
  case SB_LEAF:
    m = tex_mat(MAT_LEAF, 1, 0, 0.8f, true);
    m->alpha_test = .46f;
    m->side = T3_DOUBLE_SIDE;
    return m;
  case SB_FOLIAGE:
    m = t3_mesh_standard_material_new(0xffffff);
    m->vertex_colors = true, m->roughness = 0.85f, m->side = T3_DOUBLE_SIDE, m->alpha_test = 0.5f;
    t3_material_set_texture(m, T3_MAP, tex_get(TEX_FOLIAGE)->map);
    return m;
  case SB_UNDERCAR: return under_car_material();
  case SB_CAR:
    m = t3_mesh_standard_material_new(0xffffff);
    m->vertex_colors = true, m->roughness = 0.28f, m->metalness = 0.35f; /* car paint: the one glossy thing out here */
    return m;
  default: /* SB_GLOW: lights, lenses, neon: unlit */
    m = t3_mesh_basic_material_new(0xffffff);
    m->vertex_colors = true;
    m->color = (t3_color){ MOOD->glow, MOOD->glow, MOOD->glow };
    return m;
  }
}

/* ── the forests (instanced) ─────────────────────────────────────────── */
/* a tree in two parts, each instanced: its wood (a plain material) and its foliage (alpha-cut cards of the foliage
 * texture, their normals pointed out from the crown's middle, so the crown shades like a volume, not like flat cards) */
typedef struct tree_geo { t3_geometry *wood, *leaves; int leaf_tex; } tree_geo;
static void tex_cyl(mesh_build *b, v3 a, v3 c, float r0, float r1, int sides, t3_color l) {
  for (int i = 0; i < sides; i++) {
    float a0 = 2 * PI_F * (float)i / (float)sides, a1 = 2 * PI_F * (float)(i + 1) / (float)sides, s0, c0, s1, c1;
    cw_sincos(a0, &s0, &c0), cw_sincos(a1, &s1, &c1);
    v3 ax = vnorm(vsub(c, a)), p = fabsf(ax.y) < 0.9f ? V(0, 1, 0) : V(1, 0, 0), e1 = vnorm(vcross(ax, p)), e2 = vcross(ax, e1);
    v3 n0 = vadd(vmul(e1, c0), vmul(e2, s0)), n1 = vadd(vmul(e1, c1), vmul(e2, s1));
    int v[4] = { mb_vert(b, vmad(a, n0, r0), n0, 0, 0), mb_vert(b, vmad(a, n1, r0), n1, 1, 0), mb_vert(b, vmad(c, n1, r1), n1, 1, 1), mb_vert(b, vmad(c, n0, r1), n0, 0, 1) };
    for (int k = 0; k < 4; k++) mb_color(b, v[k], l.r, l.g, l.b);
    mb_quad(b, v[0], v[1], v[2], v[3]);
  }
}
/* a card: centre c, its two half axes, its normal; the texture's whole square */
static void card(mesh_build *b, v3 c, v3 ax, v3 ay, v3 n, t3_color l, float shade_lo) {
  v3 P[4] = { vsub(vsub(c, ax), ay), vsub(vadd(c, ax), ay), vadd(vadd(c, ax), ay), vadd(vsub(c, ax), ay) };
  static const float UV[4][2] = { { 0.01f, 0.01f }, { 0.99f, 0.01f }, { 0.99f, 0.99f }, { 0.01f, 0.99f } };
  int v[4];
  for (int i = 0; i < 4; i++) {
    float k = i < 2 ? shade_lo : 1.0f;
    v[i] = mb_vert(b, P[i], n, UV[i][0], UV[i][1]);
    mb_color(b, v[i], l.r * k, l.g * k, l.b * k);
  }
  mb_quad(b, v[0], v[1], v[2], v[3]);
}
/* Street maples. Each scaffold limb ends in its own spray of leaves.
 * Keep the lower trunk centred over the planter's collision post. */
static tree_geo maple_geo(void) {
  mesh_build w = { 0 }, f = { 0 };
  t3_color bark = lin(.38f,.29f,.23f);
  v3 fork = V(.045f,2.26f,-.04f), leader = V(-.13f,3.92f,.23f);
  tex_cyl(&w,V(0,0,0),fork,.265f,.174f,8,bark);
  tex_cyl(&w,fork,leader,.18f,.095f,6,bark);
  for (int i=0;i<8;i++) {
    float sa,ca;
    cw_sincos(2.40f*i,&sa,&ca);
    v3 out = V(ca,0,sa), side = V(-sa,0,ca);
    float span = i == 7 ? .27f : 2.36f-.16f*i+.45f*sh01(i,1,84);
    v3 root = vmad(fork,vsub(leader,fork),i*.139f);
    v3 elbow = vmad(root,out,span*.52f);
    elbow.y += .81f+.52f*sh01(i,2,84);
    v3 tip = vmad(elbow,out,.48f*span);
    tip.y += .49f+.74f*sh01(i,3,84)+(i==7 ? .68f : 0);
    elbow = vmad(elbow,side,.48f*(sh01(i,4,84)-.5f));
    tex_cyl(&w,root,elbow,.104f-.006f*i,.062f,5,bark);
    tex_cyl(&w,elbow,tip,.066f,.022f,4,bark);
    v3 twig = vmad(tip,side,.81f);
    twig.y -= .33f;
    tex_cyl(&w,elbow,twig,.044f,.012f,3,bark);
    /* Layer tilted sprays around the limb. Shade from the centre of
     * the spray and lift the exposed upper leaves toward gold. */
    for (int j=0;j<5;j++) {
      float sn,cs;
      cw_sincos(1.57f*j+.39f*i+.42f*sh01(i,j,32),&sn,&cs);
      v3 axis = V(cs,0,sn), across = V(-sn,0,cs);
      v3 c = vmad(tip,axis,j==4 ? .06f : .77f);
      c.y += j==4 ? .69f : .64f*sh01(i,j,78)-.23f;
      float s = .87f+.44f*sh01(i,j,91);
      float sun = clampf(.18f*(c.y-3)+.24f*sh01(i,j,19),0,1);
      t3_color leaf = lin(.92f+.22f*sun,.42f+.34f*sun+.09f*sh01(i,j,13),.14f+.12f*sun);
      v3 n = vnorm(vadd(vsub(c,tip),vadd(vmul(out,.38f),V(0,.48f,0))));
      card(&f,c,vmul(across,s),V(-cs*.39f,s*.77f,-sn*.39f),n,leaf,.56f);
      if (j!=4 || i%2 != 0)
        card(&f,c,vmul(axis,s),V(-sn*.44f,s*.68f,cs*.44f),n,leaf,.6f);
    }
  }
  return (tree_geo){ mb_finish(&w), mb_finish(&f), TEX_FOLIAGE };
}
static tree_geo broadleaf_geo(void) {
  if (G_PARK == PARK_PLAZA) return maple_geo();
  mesh_build w = { 0 }, f = { 0 };
  t3_color bark = lin(0.42f, 0.32f, 0.24f), leaf = lin(0.62f, 0.85f, 0.45f);
  tex_cyl(&w, V(0, 0, 0), V(0, 3.4f, 0), 0.24f, 0.15f, 6, bark);
  for (int i = 0; i < 3; i++) {
    float a = (float)i * 2.1f, sa, ca;
    cw_sincos(a, &sa, &ca);
    tex_cyl(&w, V(0, 2.6f, 0), V(ca * 1.3f, 4.2f, sa * 1.3f), 0.1f, 0.05f, 5, bark);
  }
  /* the crown: cards on an ellipsoid round (0, 4.7, 0), each crossed by a second at right angles */
  v3 cc = V(0, 4.7f, 0);
  uint32_t h = 71;
  for (int i = 0; i < 16; i++) {
    h = h * 1664525u + 1013904223u;
    float az = (float)(h >> 8) / 16777216.0f * 2 * PI_F;
    h = h * 1664525u + 1013904223u;
    float el = -0.5f + 1.4f * (float)(h >> 8) / 16777216.0f;
    float sa, ca, se, ce;
    cw_sincos(az, &sa, &ca), cw_sincos(el, &se, &ce);
    v3 dir = V(ca * ce, se, sa * ce);
    v3 c = vadd(cc, V(dir.x * 1.7f, dir.y * 1.2f, dir.z * 1.7f));
    v3 n = vnorm(vadd(dir, V(0, 0.3f, 0)));
    v3 t1 = vnorm(vcross(n, V(0, 1, 0)));
    if (vlen(vcross(n, V(0, 1, 0))) < 0.2f) t1 = V(1, 0, 0);
    v3 t2 = vnorm(vcross(t1, n));
    float s = 1.3f + 0.5f * (float)((h >> 4) & 255) / 255.0f;
    float shade = 0.55f + 0.35f * (dir.y * 0.5f + 0.5f);
    card(&f, c, vmul(t1, s), vmul(V(0, 1, 0), s * 0.85f), n, (t3_color){ leaf.r * shade, leaf.g * shade, leaf.b * shade }, 0.7f);
    card(&f, c, vmul(t2, s), vmul(V(0, 1, 0), s * 0.85f), n, (t3_color){ leaf.r * shade, leaf.g * shade, leaf.b * shade }, 0.7f);
  }
  return (tree_geo){ mb_finish(&w), mb_finish(&f), TEX_FOLIAGE };
}
static tree_geo pine_geo(void) {
  mesh_build w = { 0 }, f = { 0 };
  t3_color bark = lin(0.4f, 0.3f, 0.22f), nd = lin(0.55f, 0.8f, 0.55f);
  tex_cyl(&w, V(0, 0, 0), V(0, 12.5f, 0), 0.28f, 0.06f, 6, bark);
  /* tiers of branch cards out from the trunk, shorter up the tree, each tier turned from the last */
  for (int tier = 0; tier < 10; tier++) {
    float y = 1.6f + 1.09f * tier, len = (3.45f - .29f*tier)*(.91f+.18f*sh01(tier,1,52));
    int nb = 6 - tier / 4;
    for (int k = 0; k < nb; k++) {
      float a = 2*PI_F*(k+.45f*sh01(tier,k,63))/nb + tier*.7f, sa, ca;
      cw_sincos(a, &sa, &ca);
      /* Irregular sockets and hanging sprays break up the ladder of
       * branches. Keep the bases on the trunk even on short boughs. */
      float reach = len*(.73f+.42f*sh01(tier,k,61));
      float socket = y+.81f*(sh01(tier,k,62)-.5f);
      float slope = -.10f-.29f*sh01(tier,k,53)+.017f*tier;
      v3 out = V(ca,slope,sa), side = V(-sa,0,ca);
      v3 ax = vmul(out,reach*.5f);
      v3 c = vadd(V(0,socket,0),ax);
      v3 n = vnorm(V(ca*.76f,.72f,sa*.76f));
      v3 ay = vmul(vnorm(vadd(vmul(side,.66f),V(0,1,0))),.21f+reach*.43f);
      float shade = (.63f+.039f*tier)*(.8f+.37f*sh01(tier,k,64));
      card(&f, c, ax, ay, n, (t3_color){ nd.r * shade, nd.g * shade, nd.b * shade }, 0.8f);
    }
  }
  /* Keep the twig axis vertical at the tip. */
  for (int i=0; i<2; i++) {
    card(&f,V(0,12.1f,0),V(0,1.37f,0),i ? V(.86f,0,0) : V(0,0,.86f),V(0,1,0),nd,.8f);
  }
  return (tree_geo){ mb_finish(&w), mb_finish(&f), TEX_PINECARD };
}
static const float *FOREST_Y; /* the trees' own heights (a planter's top), else the ground's */
static void forest_part(cw_node parent, t3_geometry *g, t3_material *m, const float *xz, int n, uint32_t seed, float scale, bool shadow) {
  t3_instanced_mesh *im = t3_instanced_mesh_new(g, m, n);
  im->mesh.base.cast_shadow = shadow, im->mesh.base.receive_shadow = true;
  for (int i = 0; i < n; i++) {
    float x = xz[i * 2], z = xz[i * 2 + 1], s = scale * (0.75f + 0.5f * sh01(i, 1, seed)), yaw = 6.28f * sh01(i, 2, seed);
    /* Smaller young stands in the hollows, taller crowns on the ridges. */
    if (G_PARK == PARK_BARN)
      s *= .53f + .88f*sstep(.28f,.77f,sfbm(x/39,z/39,3,81));
    t3_mat4 mm;
    t3_quat q = { 0, cw_sin(yaw * 0.5f), 0, cw_cos(yaw * 0.5f) };
    float width = G_PARK == PARK_PLAZA ? s*(.82f+.27f*sh01(i,8,seed)) : s;
    float depth = s;
    if (G_PARK == PARK_BARN) {
      float girth = .79f+.54f*sh01(i,8,seed);
      width = s*girth;
      depth = width*(.88f+.22f*sh01(i,9,seed));
    }
    t3_mat4_compose(&mm, V(x, FOREST_Y ? FOREST_Y[i] : forest_floor(x,z) - 0.25f, z), q, V(width, s * (0.9f + 0.25f * sh01(i, 3, seed)), depth));
    t3_instanced_mesh_set_matrix_at(im, i, &mm);
    float k = 0.85f + 0.3f * sh01(i, 4, seed);
    t3_color tint = { k * (0.95f + 0.1f * sh01(i, 5, seed)), k, k * (0.9f + 0.15f * sh01(i, 6, seed)) };
    if (G_PARK == PARK_BARN && m->alpha_test > 0) {
      float sun = sh01(i,10,seed);
      tint = (t3_color){ k*(.78f+.74f*sun), k*(.89f+.13f*sun), k*(1.26f-.58f*sun) };
    }
    if (G_PARK == PARK_PLAZA && m->alpha_test > 0) {
      float gold = sh01(i,7,seed);
      tint = (t3_color){ k*1.32f, k*(.47f+.62f*gold), k*.84f };
    }
    t3_instanced_mesh_set_color_at(im, i, tint);
  }
  t3_sphere sph = { { (G_LO.x + G_HI.x) * 0.5f, 0, (G_LO.z + G_HI.z) * 0.5f }, 2000 };
  t3_instanced_mesh_set_bounding_sphere(im, &sph);
  cw_node nd = cw_node_new("Node3D", "Forest");
  cw_node_add_child(parent, nd);
  cw_node3d_set_object(nd, &im->mesh.base);
  t3_release(im);
}
/* Two crossed profiles share the whole pine silhouette. */
static t3_geometry *far_geo(int leaf_tex) {
  mesh_build f = { 0 };
  bool pine = leaf_tex == TEX_PINECARD;
  int planes = pine ? 2 : 3;
  t3_color l = lin(.55f,.78f,.42f);
  for (int i = 0; i < planes; i++) {
    float a = (float)i * PI_F / planes, sa, ca;
    cw_sincos(a, &sa, &ca);
    if (pine) {
      /* Two halves per plane let the outer needles catch light from
       * opposite directions. The seam shares the darker central leader. */
      int edge[2][3];
      for (int row=0;row<2;row++) for (int j=-1;j<=1;j++) {
        float r = j*3.56f;
        v3 n = vnorm(V(-sa*.35f+ca*j,.68f,ca*.35f+sa*j));
        int v = mb_vert(&f,V(ca*r,row ? 13.6f : -.66f,sa*r),n,(float)i*.5f+.25f+j*.245f,row ? .996f : .004f);
        float light = (row ? 1.08f : .63f)*(j ? 1 : .77f);
        mb_color(&f,v,light*.74f,light,light*.92f);
        edge[row][j+1]=v;
      }
      for (int j=0;j<2;j++)
        mb_quad(&f,edge[0][j],edge[0][j+1],edge[1][j+1],edge[1][j]);
    } else {
      if (G_PARK == PARK_SUNNY && i < 2) {
        /* The distant broadleaf cards only depict the canopy. Give it
         * a tapered trunk in the same batch using the opaque leaf centre. */
        int trunk[4];
        for (int j=0;j<4;j++) {
          float w = (j < 2 ? .31f : .13f) * (j==0 || j==3 ? -1 : 1);
          trunk[j] = mb_vert(&f,V(ca*w,j<2 ? -.45f : 4.55f,sa*w),V(-sa,0,ca),.5f,.5f);
          mb_color(&f,trunk[j],.25f,.14f,.08f);
        }
        mb_quad(&f,trunk[0],trunk[1],trunk[2],trunk[3]);
      }
      card(&f, V(0, 4.6f, 0), V(ca * 2.6f, 0, sa * 2.6f), V(0, 2.3f, 0), V(0, 1, 0), l, 0.7f);
    }
  }
  return mb_finish(&f);
}
static void forest(cw_node parent, tree_geo tg, const float *xz, int n, uint32_t seed, float scale, bool shadow) {
  if (n > 0 && !getenv("SKATE_NO_FOREST")) {
    /* near trees whole (wood and foliage), far ones (beyond the detailed stand) as crossed cards */
    v3 c = vmul(vadd(G_LO, G_HI), 0.5f);
    float *nxz = malloc(sizeof(float) * 2 * (size_t)n), *fxz = malloc(sizeof(float) * 2 * (size_t)n);
    int nn = 0, nf = 0;
    for (int i = 0; i < n; i++) {
      float dx = xz[i * 2] - c.x, dz = xz[i * 2 + 1] - c.z;
      float detail = tg.leaf_tex == TEX_PINECARD ? 137 : 220;
      bool far = !FOREST_Y && dx * dx + dz * dz > detail * detail;
      float *o = far ? fxz + nf++ * 2 : nxz + nn++ * 2;
      o[0] = xz[i * 2], o[1] = xz[i * 2 + 1];
    }
    t3_material *ml = t3_mesh_standard_material_new(0xffffff);
    ml->vertex_colors = true, ml->roughness = 0.85f;
    ml->side = T3_DOUBLE_SIDE;
    ml->alpha_test = 0.5f;
    t3_material_set_texture(ml, T3_MAP, tex_get(tg.leaf_tex)->map);
    if (nn > 0) {
      t3_material *mw = t3_mesh_standard_material_new(0xffffff);
      mw->vertex_colors = true, mw->roughness = 0.9f;
      forest_part(parent, tg.wood, mw, nxz, nn, seed, scale, shadow);
      forest_part(parent, tg.leaves, ml, nxz, nn, seed, scale, shadow);
      t3_release(mw);
    }
    if (nf > 0) {
      t3_geometry *fg = far_geo(tg.leaf_tex);
      t3_material *far_mat = ml;
      if (tg.leaf_tex == TEX_PINECARD) {
        far_mat = t3_mesh_standard_material_new(0xffffff);
        far_mat->vertex_colors = true;
        far_mat->roughness = .91f;
        far_mat->side = T3_DOUBLE_SIDE;
        far_mat->alpha_test = .42f;
        t3_material_set_texture(far_mat,T3_MAP,tex_get(TEX_SPRUCE)->map);
      }
      forest_part(parent, fg, far_mat, fxz, nf, seed + 1, scale, false);
      if (far_mat != ml) t3_release(far_mat);
      t3_release(fg);
    }
    t3_release(ml);
    free(nxz), free(fxz);
  }
  t3_release(tg.wood), t3_release(tg.leaves);
}
/* scatter n trees over ground within [r0, r1] of the park, not on steep or excluded ground */
static int scatter(float *xz, int cap, int n, float r0, float r1, float hmax, bool (*skip)(float x, float z)) {
  v3 c = vmul(vadd(G_LO, G_HI), 0.5f);
  int k = 0;
  for (int tries = 0; tries < n * 8 && k < n && k < cap; tries++) {
    float a = rr(0, 2 * PI_F), r = rr(0, 1);
    r = r0 + (r1 - r0) * r * r;
    float x = c.x + cw_cos(a) * r, z = c.z + cw_sin(a) * r;
    if (rect_dist(x, z) < r0 * 0.4f) continue;
    float h = ground_h(x, z);
    if (h > hmax || (skip && skip(x, z))) continue;
    /* clumps: a noise field thins the trees into groves */
    if (sfbm(x / 70.0f, z / 70.0f, 2, 77u) < 0.42f) continue;
    xz[k * 2] = x, xz[k * 2 + 1] = z, k++;
  }
  return k;
}

/* ── the far skyline: a band of towers at 650 m (alpha cut), in the haze ── */
static void skyline(cw_node parent, float height, const float tint[3]) {
  mesh_build b = { 0 };
  v3 c = vmul(vadd(G_LO, G_HI), 0.5f);
  const int S = 96;
  const float R = 650;
  t3_color l = lin(tint[0], tint[1], tint[2]);
  for (int i = 0; i <= S; i++) {
    float a = 2 * PI_F * (float)i / S, sa, ca;
    cw_sincos(a, &sa, &ca);
    v3 n = V(-ca, 0, -sa);
    int v0 = mb_vert(&b, V(c.x + ca * R, -2, c.z + sa * R), n, (float)i / S * 7, 0);
    int v1 = mb_vert(&b, V(c.x + ca * R, height, c.z + sa * R), n, (float)i / S * 7, 1);
    mb_color(&b, v0, l.r, l.g, l.b), mb_color(&b, v1, l.r, l.g, l.b);
    if (i > 0) mb_quad(&b, v0 - 2, v0, v1, v1 - 2);
  }
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->vertex_colors = true;
  m->side = T3_DOUBLE_SIDE;
  m->alpha_test = 0.5f;
  m->fog = true;
  t3_material_set_texture(m, T3_MAP, tex_get(TEX_SKYLINE)->map);
  if (MOOD->windows_lit > 0) {
    m->color = (t3_color){ 1.15f, 1.1f, 1.2f };
  }
  t3_geometry *g = mb_finish(&b);
  t3_mesh *me = t3_mesh_new(g, m);
  me->base.cast_shadow = false, me->base.receive_shadow = false;
  me->base.frustum_culled = false;
  cw_node n = cw_node_new("Node3D", "Skyline");
  cw_node_add_child(parent, n);
  cw_node3d_set_object(n, &me->base);
  t3_release(me), t3_release(g), t3_release(m);
}

/* ── the sea ─────────────────────────────────────────────────────────── */
static void sea(cw_node parent, float x0, float shore) {
  mesh_build b = { 0 };
  v3 n = V(0, 1, 0);
  const float Y = -0.42f, X1 = 3000, Z = 3000;
  /* the near water in strips (it takes the sky's light as it goes), the far in one quad */
  int v[4] = { mb_vert(&b, V(x0, Y, -Z), n, x0 / 8, -Z / 8), mb_vert(&b, V(X1, Y, -Z), n, X1 / 8, -Z / 8), mb_vert(&b, V(X1, Y, Z), n, X1 / 8, Z / 8),
               mb_vert(&b, V(x0, Y, Z), n, x0 / 8, Z / 8) };
  mb_quad(&b, v[0], v[3], v[2], v[1]);
  t3_material *m = t3_mesh_standard_material_new(0xffffff);
  m->color = lin(MOOD->water[0], MOOD->water[1], MOOD->water[2]);
  m->roughness = 0.06f, m->metalness = 0.0f;
  t3_material_set_texture(m, T3_NORMAL_MAP, tex_get(TEX_WATER)->normal);
  m->normal_scale = (t3_vec2){ 0.5f, 0.5f };
  t3_geometry *g = mb_finish(&b);
  t3_mesh *me = t3_mesh_new(g, m);
  me->base.cast_shadow = false, me->base.receive_shadow = false;
  cw_node nd = cw_node_new("Node3D", "Sea");
  cw_node_add_child(parent, nd);
  cw_node3d_set_object(nd, &me->base);
  t3_release(me), t3_release(g), t3_release(m);
  /* surf: a white line along the shore, broken */
  static const float foam[3] = { 0.98f, 0.98f, 0.96f };
  for (int i = 0; i < 80; i++) {
    float z = -400 + (float)i * 10 + rr(0, 4), w = rr(3, 9);
    float xs = shore + rr(-1, 1.5f);
    flat(SB_PAINT, xs, z, xs + rr(0.6f, 1.6f), z + w, Y + 0.03f, foam);
  }
}

/* ── each park's setting ─────────────────────────────────────────────── */

/* Groups of lit desks separated by the vertical ribs. Only the two
 * elevations facing the park can be seen on these diagonal blocks. */
static void office_lights(float x,float z,float y,float h,float r) {
  static const float warm[]={.82f,.59f,.31f}, cool[]={.45f,.63f,.82f};
  for(int e=0;e<2;e++) {
    v3 n=e ? V(x<0 ? 1 : -1,0,0) : V(0,0,z<0 ? 1 : -1);
    v3 right=V(n.z,0,-n.x), wall=vmad(V(x,y,z),n,r+.08f);
    int bays=(int)(r*.83f/2.4f);
    if (!bays) continue;
    float pitch=(r*.83f-.88f)/bays;
    for(int j=0;3.5f*j+3<h;j++) {
      int floor=(int)y+j;
      unsigned seed=sh((int)x,(int)z,750+e);
      if(sh01(0,floor,seed)<.33f) continue;
      for(int side=-1;side<=1;side+=2) {
        float lit=sh01(side,floor,seed);
        for(int b=0;b<bays;b++) {
          if(sh01(side*(b+2),floor,seed)>.18f+.68f*lit) continue;
          v3 p=vmad(wall,right,side*(.44f+pitch*(b+.5f)));
          p.y+=3.5f*j+1.74f;
          pane(p,right,n,pitch*.414f,.77f,lit>.64f ? warm : cool);
        }
      }
    }
  }
}

/* The spires each own a whole block. Their setbacks and vertical ribs
 * break up the rows of flat roofs. A single beacon marks the very top. */
static void spire(float x, float z, float height, int tiers) {
  static const float glass[] = { .46f, .63f, .84f }, trim[] = { .38f, .43f, .52f };
  static const float gold[] = { 1, .61f, .25f }, red[] = { 1, .06f, .11f };
  float y = 0, r = 16;
  for (int i=0; i<tiers; i++) {
    float h = i ? 9 : height - 9*(tiers-1);
    if (G_PARK==PARK_ROOFS) office_lights(x,z,y,h,r);
    wbox(SB_CURTAIN,V(x,y+h*.5f,z),0,V(r,h*.5f,r),glass,0,true,false);
    wbox(SB_GLOW,V(x,y+h-.6f,z),0,V(r+.12f,.26f,r+.12f),gold,0,false,false);
    for (int side=-1; side<=1; side+=2) {
      for (int j=-1; j<=1; j++) {
        float t = j*r*.83f;
        wbox(SB_CONC,V(x+t,y+h*.5f,z+side*r),0,V(.42f,h*.5f,.38f),trim,0,true,false);
        wbox(SB_CONC,V(x+side*r,y+h*.5f,z+t),0,V(.38f,h*.5f,.42f),trim,0,true,false);
      }
    }
    r *= .69f;
    y += h;
  }
  if (tiers > 2) {
    cone(SB_METAL,V(x,y,z),r,11,8,trim,trim);
    cyl(SB_METAL,V(x,y+9,z),V(x,y+22,z),.46f,5,trim,false);
    wbox(SB_GLOW,V(x,y+22,z),0,V(.72f,.94f,.72f),red,0,true,true);
  }
}

/* a street grid of city blocks from radius r0 out to r1 round the park (the ring road at r0, its sidewalks), each
 * block filled with buildings; heights grow outward from hmin to hmax */
static void city(float ring, float block, float street, float r1, float hmin, float hmax, bool lights, bool neon) {
  float x0 = G_LO.x - ring, x1 = G_HI.x + ring, z0 = G_LO.z - ring, z1 = G_HI.z + ring;
  /* the ring road's lines (the asphalt is the ground's): a centre line, edge lines, crossings at the corners */
  float mx0 = G_LO.x - ring * 0.5f, mx1 = G_HI.x + ring * 0.5f, mz0 = G_LO.z - ring * 0.5f, mz1 = G_HI.z + ring * 0.5f;
  for (float x = mx0 + 8; x < mx1 - 8; x += 6) flat(SB_PAINT, x, mz0 - 0.08f, x + 3, mz0 + 0.08f, 0.012f, LINE_W), flat(SB_PAINT, x, mz1 - 0.08f, x + 3, mz1 + 0.08f, 0.012f, LINE_W);
  for (float z = mz0 + 8; z < mz1 - 8; z += 6) flat(SB_PAINT, mx0 - 0.08f, z, mx0 + 0.08f, z + 3, 0.012f, LINE_W), flat(SB_PAINT, mx1 - 0.08f, z, mx1 + 0.08f, z + 3, 0.012f, LINE_W);
  for (int cnr = 0; cnr < 4; cnr++) {
    float cx = (cnr & 1) ? mx1 : mx0, cz = (cnr & 2) ? mz1 : mz0;
    for (int s = 0; s < 7; s++) {
      float o = -ring * 0.35f + (float)s * ring * 0.11f;
      flat(SB_PAINT, cx + o, cz + ((cnr & 2) ? -ring * 0.5f - 3.5f : ring * 0.5f + 0.5f), cx + o + ring * 0.06f, cz + ((cnr & 2) ? -ring * 0.5f - 0.5f : ring * 0.5f + 3.5f), 0.012f, LINE_W);
    }
  }
  /* the sidewalk round the fence (the park's side of the street) */
  float sw = 4.0f;
  wbox(SB_TILE, V((G_LO.x + G_HI.x) * 0.5f, 0.07f, G_LO.z - sw * 0.5f - 0.2f), 0, V((x1 - x0) * 0.5f - ring + sw, 0.08f, sw * 0.5f), CURB, 0, true, false);
  wbox(SB_TILE, V((G_LO.x + G_HI.x) * 0.5f, 0.07f, G_HI.z + sw * 0.5f + 0.2f), 0, V((x1 - x0) * 0.5f - ring + sw, 0.08f, sw * 0.5f), CURB, 0, true, false);
  wbox(SB_TILE, V(G_LO.x - sw * 0.5f - 0.2f, 0.07f, (G_LO.z + G_HI.z) * 0.5f), 0, V(sw * 0.5f, 0.08f, (z1 - z0) * 0.5f - ring), CURB, 0, true, false);
  wbox(SB_TILE, V(G_HI.x + sw * 0.5f + 0.2f, 0.07f, (G_LO.z + G_HI.z) * 0.5f), 0, V(sw * 0.5f, 0.08f, (z1 - z0) * 0.5f - ring), CURB, 0, true, false);
  /* parked cars along the far curb of the ring road, lamps along the park's sidewalk */
  for (float x = x0 + 10; x < x1 - 10; x += rr(5.6f, 9)) {
    if (rnd() < 0.8f) car(x, z0 + 1.6f, PI_F * 0.5f + (rnd() < 0.5f ? PI_F : 0), CARS[(int)(rnd() * 10) % 10], rnd() < 0.15f);
    if (rnd() < 0.8f) car(x + 2, z1 - 1.6f, PI_F * 0.5f + (rnd() < 0.5f ? PI_F : 0), CARS[(int)(rnd() * 10) % 10], rnd() < 0.15f);
  }
  for (float z = z0 + 10; z < z1 - 10; z += rr(5.6f, 9)) {
    if (rnd() < 0.8f) car(x0 + 1.6f, z, rnd() < 0.5f ? 0 : PI_F, CARS[(int)(rnd() * 10) % 10], rnd() < 0.15f);
    if (rnd() < 0.8f) car(x1 - 1.6f, z + 3, rnd() < 0.5f ? 0 : PI_F, CARS[(int)(rnd() * 10) % 10], rnd() < 0.15f);
  }
  for (float x = G_LO.x + 6; x < G_HI.x; x += 18) street_lamp(x, G_LO.z - 3.4f, PI_F), street_lamp(x + 9, G_HI.z + 3.4f, 0);
  for (float z = G_LO.z + 6; z < G_HI.z; z += 18) street_lamp(G_LO.x - 3.4f, z, -PI_F * 0.5f), street_lamp(G_HI.x + 3.4f, z + 9, PI_F * 0.5f);
  (void)lights;
  /* the blocks: a grid out from the ring road (the blocks in line with the park span its width) */
  float pitch = block + street;
  int nb = (int)((r1 - ring) / pitch) + 1;
  v3 pc = vmul(vadd(G_LO, G_HI), 0.5f);
  for (int bi = -nb; bi <= nb; bi++)
    for (int bj = -nb; bj <= nb; bj++) {
      if (bi == 0 && bj == 0) continue;
      float ax0, ax1, az0, az1;
      if (bi == 0) ax0 = x0 + street * 0.5f, ax1 = x1 - street * 0.5f;
      else if (bi > 0) ax0 = x1 + street * 0.5f + (float)(bi - 1) * pitch, ax1 = ax0 + block;
      else ax1 = x0 - street * 0.5f - (float)(-bi - 1) * pitch, ax0 = ax1 - block;
      if (bj == 0) az0 = z0 + street * 0.5f, az1 = z1 - street * 0.5f;
      else if (bj > 0) az0 = z1 + street * 0.5f + (float)(bj - 1) * pitch, az1 = az0 + block;
      else az1 = z0 - street * 0.5f - (float)(-bj - 1) * pitch, az0 = az1 - block;
      float cx = (ax0 + ax1) * 0.5f, cz = (az0 + az1) * 0.5f, wx = ax1 - ax0, wz = az1 - az0;
      float dist = sqrtf((cx - pc.x) * (cx - pc.x) + (cz - pc.z) * (cz - pc.z));
      if (dist > r1) continue;
      wbox(SB_TILE, V(cx, 0.08f, cz), 0, V(wx * 0.5f, 0.08f, wz * 0.5f), CURB, 0, true, false);
      if ((neon || G_PARK == PARK_PLAZA) && bi && bj && dist > 138 && dist < 265 && sh01(bi,bj,791) > (neon ? .58f : .75f)) {
        float scale = sh01(bi,bj,901);
        spire(cx,cz,51+40*scale,scale > .57f ? 4 : 2);
        continue;
      }
      float near = 1 - sstep(80, r1, dist);
      for (int side = 0; side < 4; side++) {
        /* a block in line with the park keeps only its outward side's row (the side toward the park too, facing it) */
        float len = side < 2 ? wx : wz;
        int n = (int)(len / 22.0f);
        if (n < 1) n = 1;
        if (n > 6) n = 6;
        float seg = (len - 6) / (float)n;
        float across = side < 2 ? wz : wx;
        float dep = fminf(18, across * 0.5f - 3);
        if (dep < 6) continue;
        for (int i = 0; i < n; i++) {
          float t = -len * 0.5f + 3 + seg * ((float)i + 0.5f);
          float yaw = side == 0 ? PI_F : side == 1 ? 0 : side == 2 ? -PI_F * 0.5f : PI_F * 0.5f;
          float px = side < 2 ? cx + t : cx + (side == 2 ? -1 : 1) * (wx * 0.5f - 2.5f - dep * 0.5f);
          float pz = side < 2 ? cz + (side == 0 ? -1 : 1) * (wz * 0.5f - 2.5f - dep * 0.5f) : cz + t;
          /* the rows facing along x stop short of the corners the rows facing along z hold */
          if (side >= 2 && fabsf(t) > len * 0.5f - dep - 3) continue;
          float h = hmin + (hmax - hmin) * (1 - near) * rnd() + rr(0, 10) + (rnd() < 0.15f ? rr(10, 30) * (1 - near) : 0);
          bool station = G_PARK == PARK_PLAZA && bi == 1 && bj == 0 && side == 2 && i == n/2;
          if (neon) {
            float rise = sh01((int)px,(int)pz,47);
            h = 9 + rise*rise*10 + (1-near)*(h-12)*.64f;
          }
          int style = h > 45 ? 2 : (rnd() < 0.45f ? 1 : 0);
          const float *col = style == 1 ? BRICKS[(int)(rnd() * 4) & 3] : CITY[(int)(rnd() * 8) & 7];
          float dusk[3] = { .59f*col[0], .66f*col[1], .84f*col[2] };
          if (neon) col = dusk;
          else if (G_PARK == PARK_PLAZA) {
            float scale = sh01((int)px,(int)pz,721);
            h = 10 + scale*scale*14 + (1-near)*(h-12);
            float gray = style == 1 ? .41f : .71f;
            for (int a=0; a<3; a++) dusk[a] = .46f*col[a]+.54f*gray;
            if (near > .7f) {
              float shade = .51f+.29f*sh01((int)px,(int)pz,722);
              for (int a=0; a<3; a++) dusk[a] *= shade;
            }
            if (station) h = 14;
            col = dusk;
          }
          building(px, pz, yaw, seg - 1.0f, dep, h, style, col, near > 0.3f, rr(0, 64));
          if (station) plaza_station(pz,px-dep*.5f,seg-1);
          if (neon && near > 0.4f && rnd() < 0.7f) {
            /* a blade sign out from the facade, lit */
            float s, c;
            cw_sincos(yaw, &s, &c);
            v3 F = V(s, 0, c), R = V(c, 0, -s);
            v3 p = vadd(V(px, rr(6, 11), pz), vadd(vmul(F, dep * 0.5f + 0.8f), vmul(R, rr(-seg * 0.3f, seg * 0.3f))));
            const float *nc = NEON[(int)(rnd() * 6) % 6];
            wbox(SB_METAL, p, yaw + PI_F * 0.5f, V(0.85f, rr(1.6f, 3.0f), 0.12f), DARK, 0, true, true);
            wbox(SB_GLOW, p, yaw + PI_F * 0.5f, V(0.7f, 0.12f, 0.14f), nc, 0, true, true);
            wbox(SB_GLOW, vadd(p, V(0, 0.9f, 0)), yaw + PI_F * 0.5f, V(0.55f, 0.1f, 0.14f), NEON[((int)(rnd() * 6) + 1) % 6], 0, true, true);
            wbox(SB_GLOW, vadd(p, V(0, -0.9f, 0)), yaw + PI_F * 0.5f, V(0.6f, 0.1f, 0.14f), nc, 0, true, true);
          }
        }
      }
      if (near > 0.5f && rnd() < 0.7f) street_lamp(ax0 + 0.8f, az0 + 0.8f, PI_F * 0.25f);
    }
}

static bool beach_skip(float x, float z) { (void)z; return x > G_HI.x - 2; }

/* Inlaid sunrise and paired racing stripes through the two quarter-pipe approaches.
 * World UVs keep the finish continuous across the bands. */
static void sun_band(float cx, float z, float r, float width, int steps, int skip, t3_color c) {
  mesh_build *b = &SB[SB_PAINT];
  int last[2] = {0};
  for (int i = 0; i <= steps; i++) {
    float s, co;
    cw_sincos(2 * PI_F * i / steps, &s, &co);
    int row[2];
    for (int j = 0; j < 2; j++) {
      float radius = r + j * width, x = cx + radius * co, y = z + radius * s;
      row[j] = mb_vert(b, V(x, .004f, y), V(0, 1, 0), x / TU[SB_PAINT], y / TU[SB_PAINT]);
      mb_color(b, row[j], c.r, c.g, c.b);
    }
    if (i && (!skip || i % skip)) mb_quad(b, last[0], row[0], row[1], last[1]);
    last[0] = row[0], last[1] = row[1];
  }
}

/* The two frames are fixed to the pier. The rim and the suspended
 * cabins move independently about a common axle. */
enum { PIER_SEATS = 16 };
static const float enamel[] = {.98f,.42f,.19f}, tide_blue[] = {.13f,.38f,.45f};
static struct {
  v3 hub, pin[PIER_SEATS];
  cw_node rim, cars;
  float last;
} pier;

static void pier_wheel(float x, float z) {
  pier.hub = V(x,20,z);
  for (int side=-1;side<=1;side+=2) {
    for (int s=-1;s<=1;s+=2) {
      cyl(SB_PAINT,V(x+side*2.95f,1.6f,z+s*6),V(x+side*2.2f,20,z),.4f,8,tide_blue,false);
      wbox(SB_PAINT,V(x+side*2.95f,2.1f,z+s*6),0,V(.81f,.5f,.84f),enamel,0,true,false);
    }
    cyl(SB_PAINT,V(x+side*2.7f,7,z-4.27f),V(x+side*2.7f,7,z+4.27f),.21f,6,WHITE,false);
  }
  cyl(SB_PAINT,V(x-2.6f,20,z),V(x+2.6f,20,z),1.44f,24,enamel,true);
  cyl(SB_PAINT,V(x-2.73f,20,z),V(x+2.73f,20,z),.86f,20,WHITE,true);
}

void scenery_pier_pose(float seconds) {
  if (!cw_node_valid(pier.rim) || seconds == pier.last) return;
  pier.last=seconds;
  float a=fmodf(seconds,84.f)*(2*PI_F/84.f), sn,cs;
  cw_sincos(a,&sn,&cs);
  cw_node3d_set_quaternion(pier.rim,(t3_quat){-cw_sin(.5f*a),0,0,cw_cos(.5f*a)});
  t3_instanced_mesh *cars=(t3_instanced_mesh *)cw_node3d_object(pier.cars);
  for(int i=0;i<PIER_SEATS;i++){
    /* Rotate the suspension point only. Keeping the cabin axes in
     * world space cancels the rim's rotation under gravity. */
    v3 p=pier.pin[i];
    v3 at=V(0,p.y*cs+p.z*sn,p.z*cs-p.y*sn);
    t3_mat4 matrix;
    t3_mat4_compose(&matrix,at,(t3_quat){0,0,0,1},V(1,1,1));
    t3_instanced_mesh_set_matrix_at(cars,i,&matrix);
  }
  cars->instance_matrix->version++;
}

/* Sweep a single tube around the axle. Adjacent straight cylinders
 * overlap on the inside of each bend and flicker as the rim turns. */
static void pier_ring(float x,float radius,float tube,const float color[3]) {
  enum { steps=PIER_SEATS*4, sides=5 };
  int row[steps][sides];
  mesh_build *b=&SB[SB_PAINT];
  t3_color c=lin(color[0],color[1],color[2]);
  for(int i=0;i<steps;i++){
    float sn,cs;
    cw_sincos(i*2*PI_F/steps,&sn,&cs);
    v3 center=V(x,radius*sn,radius*cs);
    for(int j=0;j<sides;j++){
      float u,v;
      cw_sincos(j*2*PI_F/sides,&u,&v);
      v3 n=V(u,v*sn,v*cs);
      row[i][j]=mb_vert(b,vmad(center,n,tube),n,0,0);
      mb_color(b,row[i][j],c.r,c.g,c.b);
    }
  }
  for(int i=0;i<steps;i++) for(int j=0;j<sides;j++){
    int a=(i+1)%steps,bj=(j+1)%sides;
    mb_quad(b,row[i][j],row[i][bj],row[a][bj],row[a][j]);
  }
}

/* After the static batches have been flushed and separated, reuse the
 * paint builder for two meshes local to the hub. */
void scenery_pier_build(cw_node parent) {
  const float gold[]={1,.72f,.2f}, pane[]={.14f,.31f,.39f};
  for(int i=0;i<PIER_SEATS;i++){
    float sn,cs;
    cw_sincos(i*2*PI_F/PIER_SEATS,&sn,&cs);
    pier.pin[i]=V(0,15*sn,15*cs);
  }
  for(int side=-1;side<=1;side+=2){
    float x=side*1.31f;
    pier_ring(x,15,.173f,WHITE);
    pier_ring(x,13.57f,.105f,enamel);
    v3 prev=V(x,0,15),inner=V(x,0,13.57f);
    for(int i=1;i<=PIER_SEATS*4;i++){
      float sn,cs;
      cw_sincos(i*2*PI_F/(PIER_SEATS*4),&sn,&cs);
      v3 p=V(x,15*sn,15*cs), q=V(x,13.57f*sn,13.57f*cs);
      cyl(SB_PAINT,i%2 ? prev : inner,i%2 ? q : p,.065f,4,gold,false);
      if(i%4==0){
        cyl(SB_PAINT,V(x,1.36f*sn,1.36f*cs),p,.112f,5,tide_blue,false);
        if(side<0) cyl(SB_PAINT,p,V(-x,p.y,p.z),.126f,6,WHITE,false);
      }
      prev=p;
      inner=q;
    }
  }
  t3_material *m=sb_material(SB_PAINT);
  t3_geometry *rim=mb_finish(&SB[SB_PAINT]);
  t3_mesh *wheel=t3_mesh_new(rim,m);
  pier.rim=cw_node_new("Node3D","PierRim");
  cw_node_add_child(parent,pier.rim);
  cw_node3d_set_object(pier.rim,&wheel->base);
  cw_node3d_set_position(pier.rim,pier.hub);
  t3_release(wheel);
  t3_release(rim);

  wbox(SB_PAINT,V(0,-.23f,0),0,V(.61f,.23f,.19f),tide_blue,0,false,false);
  wbox(SB_PAINT,V(0,-.52f,0),0,V(1.09f,.12f,.98f),gold,0,true,true);
  wbox(SB_PAINT,V(0,-1.13f,0),0,V(.96f,.52f,.82f),pane,0,false,false);
  for(int side=-1;side<=1;side+=2)
    for(int i=-1;i<=1;i++)
      wbox(SB_PAINT,V(side*.96f,-1.13f,i*.81f),0,V(.041f,.52f,.051f),WHITE,0,false,false);
  wbox(SB_PAINT,V(0,-1.66f,0),0,V(1.04f,.075f,.907f),WHITE,0,true,false);
  wbox(SB_PAINT,V(0,-2.03f,0),0,V(1,.31f,.87f),WHITE,0,false,true);
  t3_release(m);
  m=t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors=true;
  m->roughness=.56f;
  t3_geometry *cabin=mb_finish(&SB[SB_PAINT]);
  t3_instanced_mesh *cars=t3_instanced_mesh_new(cabin,m,PIER_SEATS);
  /* Use the same instanced vertex-colour programs as the tree stands. */
  for(int i=0;i<PIER_SEATS;i++){
    t3_color tint=i%2 ? lin(.99f,.48f,.24f) : lin(.25f,.76f,.84f);
    t3_instanced_mesh_set_color_at(cars,i,tint);
  }
  t3_sphere bounds={V(0,-1,0),18};
  t3_instanced_mesh_set_bounding_sphere(cars,&bounds);
  pier.cars=cw_node_new("Node3D","PierCabins");
  cw_node_add_child(parent,pier.cars);
  cw_node3d_set_object(pier.cars,&cars->mesh.base);
  cw_node3d_set_position(pier.cars,pier.hub);
  pier.last=-1;
  scenery_pier_pose(0);
  t3_release(cars);
  t3_release(cabin);
  t3_release(m);
}

/* The middle spawn faces along X. Paint a setting sun and curling
 * breakers into the existing double circle, leaving the joints visible. */
static void beach_seal(void) {
  mesh_build *b = &SB[SB_PAINT];
  sun_band(4,6,3.05f,.33f,90,3,lin(.98f,.86f,.58f));
  for (int i=-5; i<=5; i++) {
    float y = i*.438f;
    float span = sqrtf(2.48f*2.48f-(fabsf(y)+.18f)*(fabsf(y)+.18f));
    t3_color color = i<0 ? lin(.05f,.41f-.045f*i,.57f-.027f*i) :
                           lin(.99f,.36f+.087f*i,.13f+.045f*i);
    int last[2] = {0};
    for (int j=0;j<=20;j++) {
      float u = j*.1f-1, sn,cs;
      cw_sincos(u*4.7f+.45f*i,&sn,&cs);
      int row[2];
      for (int k=0;k<2;k++) {
        float x = 4+y+(k-.5f)*(.34f+.024f*cs)+(i<0?.15f*sn*(1-u*u):0);
        float z = 6+span*u;
        row[k] = mb_vert(b,V(x,.004f,z),V(0,1,0),x/TU[SB_PAINT],z/TU[SB_PAINT]);
        mb_color(b,row[k],color.r,color.g,color.b);
      }
      if (j) mb_quad(b,last[0],row[0],row[1],last[1]);
      memcpy(last,row,sizeof row);
    }
  }
}

/* Streamline hotel towers behind the promenade. Recessed glazing,
 * projecting balconies and a stepped terracotta fin catch the coast light. */
static void coast_hotel(float z, int floors, const float *trim) {
  const float x = -80;
  float height = floors*3.3f;
  wbox(SB_CONC,V(x,height*.5f,z),0,V(6,height*.5f,11),OFFWHITE,0,true,false);
  for (int i=2;i<floors;i++) {
    float y = i*3.3f;
    wbox(SB_CURTAIN,V(x+6,y+1.56f,z),0,V(.24f,1.19f,10.6f),WHITE,0,false,false);
    wbox(SB_CONC,V(x+6.75f,y,z),0,V(1.01f,.24f,11.14f),OFFWHITE,0,true,true);
    wbox(SB_PAINT,V(x+7.62f,y+.42f,z),0,V(.09f,.20f,10.98f),trim,0,true,false);
    wbox(SB_METAL,V(x+7.62f,y+1.09f,z),0,V(.055f,.055f,10.97f),POLE,0,true,true);
    for (int j=-4;j<=4;j++)
      wbox(SB_METAL,V(x+7.62f,y+.81f,z+2.67f*j),0,V(.047f,.25f,.047f),POLE,0,false,false);
    for (int j=-2;j<=2;j++)
      wbox(SB_CONC,V(x+6.85f,y+1.61f,z+4.93f*j),0,V(.71f,1.48f,.12f),OFFWHITE,0,false,false);
  }
  for (int i=-1;i<=1;i++) {
    float h = height+4-1.45f*abs(i);
    wbox(SB_PAINT,V(x+7.45f,h*.5f,z+5+i*.82f),0,V(.65f,h*.5f,.36f),i ? OFFWHITE : trim,0,true,false);
  }
  for (int side=-1;side<=1;side+=2) {
    wbox(SB_CURTAIN,V(x,height*.5f,z+side*11.09f),0,V(4.65f,height*.48f,.14f),WHITE,0,true,false);
    for (int i=2;i<=floors;i++)
      wbox(SB_CONC,V(x,i*3.3f,z+side*11.22f),0,V(5.94f,.21f,.33f),OFFWHITE,0,true,true);
  }
  wbox(SB_ROOF,V(x,height+1,z-3),0,V(4,1.04f,6),trim,0,true,false);
}

static void shrub(float x, float y, float z, float r);
/* Painted swells on the inside of the seawall. The three bands share
 * edges and follow the same world UVs. Leave concrete above and below. */
static void seawall(void) {
  mesh_build *b = &SB[SB_PAINT];
  const t3_color ink[] = { lin(.08f,.48f,.56f), lin(.96f,.76f,.43f), lin(.94f,.35f,.13f) };
  int prev[3][2];
  for (int i=0; i<=320; i++) {
    float z = -40 + .25f*i;
    float swell = cw_sin(.62f*z + .63f*cw_sin(.31f*z));
    float crest = .58f + .19f*swell + .076f*cw_sin(1.24f*z);
    float edge[] = {.245f+.053f*cw_sin(.62f*z-.95f), crest-.075f, crest, crest+.087f+.056f*swell};
    for (int j=0; j<3; j++) {
      int row[2];
      for (int k=0; k<2; k++) {
        float y = edge[j+k];
        row[k] = mb_vert(b,V(G_HI.x-SEAWALL_PAINT,y,z),V(-1,0,0),z/TU[SB_PAINT],y/TU[SB_PAINT]);
        mb_color(b,row[k],ink[j].r,ink[j].g,ink[j].b);
      }
      if (i) mb_quad(b,prev[j][0],row[0],row[1],prev[j][1]);
      prev[j][0] = row[0];
      prev[j][1] = row[1];
    }
  }
}

/* Beyond the coping, a public beach park. Keep the path continuous
 * from the west street to the planks, with open gaps in the planting. */
static void beach_park(void) {
  static const float sand[] = {.92f,.82f,.63f}, path[] = {.78f,.72f,.64f};
  static const float tape[] = {.08f,.39f,.45f}, pad[] = {.99f,.34f,.12f};
  static const float cord[] = {.19f,.17f,.15f};
  for (int side=-1;side<=1;side+=2) {
    float z = side*62;
    flat(SB_PAINT,-43,side*49-2,43,side*49+2,.01f,path);
    for (int i=0;i<3;i++) {
      float x = 23-23*i;
      flat(SB_PAINT,x-10,z-7,x+10,z+7,.012f,sand);
      for (int k=-1;k<=1;k+=2) {
        float p = x+8*k, q = z+4*k;
        flat(SB_PAINT,p-.06f,z-4,p+.06f,z+4,.033f,tape);
        flat(SB_PAINT,x-8,q-.06f,x+8,q+.06f,.033f,tape);
        cyl(SB_METAL,V(x,0,z+5*k),V(x,2.65f,z+5*k),.068f,6,WHITE,true);
        cyl(SB_PAINT,V(x,0,z+5*k),V(x,1.6f,z+5*k),.15f,6,pad,true);
      }
      /* A contrasting top band keeps the nets visible at ramp height. */
      for (int j=0;j<=5;j++)
        wbox(SB_PAINT,V(x,1.44f+.2f*j,z),0,V(.018f,j==5?.053f:.018f,5),j==5?WHITE:cord,0,true,true);
      for (int j=-15;j<=15;j++)
        wbox(SB_PAINT,V(x,1.94f,z+.3f*j),0,V(.015f,.5f,.015f),cord,0,false,false);
    }
    for (int i=0;i<10;i++) {
      float x = -36+8*i;
      if (i%3!=2) {
        float edge = side*45;
        for (int j=-3;j<=3;j++) {
          float dz = rr(-.65f,.65f), r = rr(.45f,1.16f);
          shrub(x+j,-.06f,edge+dz,r);
        }
        if (i%3==0) {
          float height = rr(6,10), lean = rr(0,6);
          palm(x,edge,height,lean);
        }
        for (int k=-1;k<=1;k+=2) {
          wbox(SB_WOOD,V(x,.46f,side*73+k*.8f),0,V(1.35f,.06f,.22f),sand,0,true,true);
          for (int leg=-1;leg<=1;leg+=2)
            wbox(SB_METAL,V(x+leg,.16f,side*73+k*.8f),0,V(.08f,.24f,.16f),tape,0,false,false);
        }
        wbox(SB_WOOD,V(x,.82f,side*73),0,V(1.35f,.08f,.44f),sand,0,true,true);
        cyl(SB_WOOD,V(x,0,side*73),V(x,3,side*73),.08f,6,WHITE,false);
        cone(SB_PAINT,V(x,2.5f,side*73),2.6f,.63f,12,i%2?tape:pad,WHITE);
      }
      float d = side*rr(81,100);
      float height = rr(7,14), lean = rr(0,6);
      palm(x,d,height,lean);
      for (int j=0;j<10;j++) {
        float dx = rr(-5,5), dz = rr(-4,4), r = rr(1,3);
        shrub(x+dx,-.07f,d+dz,r);
      }
    }
  }
}

static void set_sunny(cw_node parent) {
  seawall();
  beach_seal();
  coast_hotel(-49,6,(float[]){.24f,.57f,.60f});
  coast_hotel(14,8,(float[]){.87f,.36f,.19f});
  coast_hotel(75,5,(float[]){.16f,.47f,.53f});
  /* Salt-tolerant hedges flank the street, with gaps at the crossings. */
  for (int i=-22;i<=22;i++) {
    if (i%7==0) continue;
    float z = 2.8f*i;
    for (int j=0;j<3;j++) {
      float r = .80f+.82f*sh01(i,j,81);
      shrub(-43.8f+.48f*j,-.08f,z+.91f*j,r);
    }
  }
  for (int side = -1; side <= 1; side += 2) {
    float z = 14 * side;
    sun_band(18,z, 2.95f, .42f, 96, 0, lin(.12f, .54f, .59f));
    sun_band(18,z, 3.48f, .09f, 96, 0, lin(.95f, .86f, .67f));
    sun_band(18,z, 3.75f, .7f, 96, 3, lin(.94f, .50f, .19f));
    for (int dir = -1; dir <= 1; dir += 2) {
      float x = 18 + dir * 6;
      flat(SB_PAINT, x, z - 11, x + .2f, z + 11, .004f, (float[]){.14f,.54f,.57f});
      flat(SB_PAINT, x + .28f, z - 11, x + .36f, z + 11, .004f, (float[]){.96f,.81f,.55f});
    }
  }
  /* the boardwalk along the east fence */
  static const float boards[3] = { 0.86f, 0.7f, 0.52f }, rail[3] = { 0.95f, 0.95f, 0.92f };
  float bx = G_HI.x + 1.0f;
  wbox(SB_WOOD, V(bx + 4, 0.25f, 0), 0, V(4, 0.25f, 180), boards, 0, true, false);
  for (float z = -178; z < 178; z += 3) cyl(SB_WOOD, V(bx + 8.1f, 0, z), V(bx + 8.1f, 1.2f, z), 0.06f, 5, rail, false);
  wbox(SB_WOOD, V(bx + 8.1f, 1.15f, 0), 0, V(0.07f, 0.05f, 178), rail, 0, true, true);
  for (float z = -170; z < 170; z += 12) palm(bx + rr(-0.5f, 0.5f) - 0.4f, z + rr(-2, 2), rr(7, 10), rr(0, 6.28f));
  /* Timber shade shelters on the planks. The two open bays frame the
   * wheel through a turn. Diagonal braces meet the underside of each beam. */
  static const float tide[] = { .12f,.39f,.42f }, weathered[] = { .55f,.37f,.21f };
  for (int side=-1; side<=1; side+=2) {
    float x = bx+4.5f, z = 21*side;
    for (int i=-1; i<=1; i++) {
      float cross = z+i*5;
      wbox(SB_WOOD,V(x,4.08f,cross),0,V(2.96f,.16f,.13f),weathered,0,true,true);
      for (int j=-1; j<=1; j+=2) {
        float px = x+2.3f*j;
        wbox(SB_WOOD,V(px,2.21f,cross),0,V(.14f,1.72f,.14f),boards,0,true,false);
        cyl(SB_WOOD,V(px,2.92f,cross),V(px-j,3.96f,cross),.12f,5,weathered,false);
        wbox(SB_METAL,V(px,.86f,cross),0,V(.17f,.36f,.17f),POLE,0,true,false);
      }
    }
    for (int j=-1; j<=1; j+=2) {
      wbox(SB_WOOD,V(x+2.3f*j,4.36f,z),0,V(.16f,.13f,5.86f),tide,0,true,true);
      wbox(SB_WOOD,V(x+2.3f*j,4.45f,z),0,V(.17f,.025f,5.87f),rail,0,true,true);
    }
    for (int i=-12; i<=12; i++)
      wbox(SB_WOOD,V(x,4.54f,z+.46f*i),0,V(3.08f,.065f,.15f),i%4 ? boards : tide,0,true,true);
  }
  /* Low planters leave a clear view down the pier. Taller clusters
   * wrap the shade structures, breaking up the long straight seawall. */
  for (int side=-1;side<=1;side+=2) {
    for (int i=0;i<4;i++) {
      float z = side*(11+9*i);
      wbox(SB_WOOD,V(bx+.97f,.82f,z),0,V(.62f,.34f,3.04f),weathered,0,true,false);
      for (int j=-3;j<=3;j++)
        shrub(bx+.97f+.24f*sh01(i,j,28),1.08f,z+.81f*j,.57f+.42f*sh01(i,j,42));
    }
    /* Nautical pennants hanging from a bowed line between uprights. */
    for (int bay=-1;bay<=0;bay++) {
      v3 prev = V(bx+2.1f,3.92f,side*21+bay*5);
      for (int j=1;j<=7;j++) {
        float t = j/7.f;
        v3 next = V(prev.x,3.92f-1.87f*t*(1-t),side*21+bay*5+t*5);
        cyl(SB_METAL,prev,next,.019f,4,POLE,false);
        v3 tip = vadd(vmul(vadd(prev,next),.5f),V(-.14f,-.68f,.12f));
        mesh_build *b = &SB[SB_PAINT];
        t3_color l = (j%3==0) ? lin(.95f,.31f,.09f) : (j%3==1) ? lin(.95f,.85f,.55f) : lin(.12f,.46f,.56f);
        v3 n = vnorm(vcross(vsub(tip,prev),vsub(next,prev)));
        int a = mb_vert(b,prev,n,0,0), c = mb_vert(b,tip,n,.5f,1), d = mb_vert(b,next,n,1,0);
        mb_color(b,a,l.r,l.g,l.b);
        mb_color(b,c,l.r,l.g,l.b);
        mb_color(b,d,l.r,l.g,l.b);
        mb_tri(b,a,c,d);
        prev=next;
      }
    }
  }
  /* Split the pier railing at the wheel platform. */
  float wx = bx+95, wz = 0;
  for (int s=-1; s<=1; s+=2) {
    for (float x=bx+8; x<bx+150; x+=4)
      cyl(SB_WOOD,V(x,-3,wz+4*s),V(x,1.4f,wz+4*s),.18f,6,boards,false);
    for (float x=bx+10; x<bx+150; x+=3)
      if (fabsf(x-wx)>6) cyl(SB_WOOD,V(x,1.6f,wz+4.3f*s),V(x,2.6f,wz+4.3f*s),.05f,4,rail,false);
    for (int t=-1; t<=1; t+=2)
      cyl(SB_WOOD,V(wx+s*4,-3,wz+t*7),V(wx+s*4,1.4f,wz+t*7),.36f,6,boards,false);
  }
  wbox(SB_WOOD,V(bx+79,1.5f,wz),0,V(71,.12f,4.5f),boards,0,true,true);
  wbox(SB_WOOD,V(wx,1.46f,wz),0,V(6,.14f,9),boards,0,true,true);
  pier_wheel(wx,wz);
  /* huts, umbrellas, lifeguard towers on the sand */
  for (int i = 0; i < 9; i++) {
    float z = -150 + (float)i * 36 + rr(-4, 4), x = bx + 16 + rr(0, 4);
    const float *c = PASTEL[i & 7];
    wbox(SB_PAINT, V(x, 1.4f, z), 0, V(1.6f, 1.4f, 1.8f), c, rr(0, 9), false, false);
    wbox(SB_PAINT, V(x - 1.62f, 1.2f, z), 0, V(0.02f, 0.9f, 0.6f), WHITE, 0, false, false);
    wbox(SB_PAINT,V(x-1.74f,2.36f,z),0,V(.37f,.06f,.94f),WHITE,0,true,true);
    wbox(SB_CURTAIN,V(x-1.65f,1.64f,z),0,V(.025f,.35f,.46f),WHITE,0,false,false);
    wbox(SB_WOOD,V(x,2.79f,z),0,V(1.76f,.08f,1.93f),WHITE,0,true,true);
    cone(SB_PAINT, V(x, 2.8f, z), 2.6f, 1.3f, 4, WHITE, c);
  }
  for (int i = 0; i < 60; i++) {
    float x = bx + rr(22, 52), z = rr(-170, 170);
    /* Keep the scatter sequence stable when moving parasols clear of the pier. */
    if (z > -24 && z < -8) continue;
    if (fabsf(z-wz)<7) z -= 16;
    const float *a = PASTEL[(int)(rnd() * 8) & 7], *b = WHITE;
    cyl(SB_METAL, V(x, 0, z), V(x, 2.2f, z), 0.03f, 4, WHITE, false);
    cone(SB_PAINT, V(x, 1.95f, z), rr(1.0f, 1.4f), 0.45f, 10, a, b);
    if (rnd() < 0.6f) wbox(SB_PAINT, V(x + 1.2f, ground_h(x + 1.2f, z) + 0.02f, z), rr(0, 3), V(0.45f, 0.02f, 0.95f), PASTEL[(int)(rnd() * 8) & 7], 0, true, false);
  }
  for (int i = 0; i < 3; i++) {
    float x = bx + 44, z = i == 1 ? 24 : -110 + (float)i * 110, y = ground_h(x, z);
    for (int l = 0; l < 4; l++) cyl(SB_WOOD, V(x + ((l & 1) ? 1.2f : -1.2f), y, z + ((l & 2) ? 1.2f : -1.2f)), V(x + ((l & 1) ? 0.8f : -0.8f), y + 2.6f, z + ((l & 2) ? 0.8f : -0.8f)), 0.08f, 5, WHITE, false);
    static const float red[3] = { 0.9f, 0.2f, 0.15f };
    wbox(SB_WOOD,V(x,y+2.60f,z),0,V(1.75f,.12f,1.75f),WHITE,0,true,true);
    wbox(SB_PAINT,V(x,y+3.05f,z),0,V(1.1f,.34f,1.1f),red,0,true,true);
    wbox(SB_CURTAIN,V(x,y+3.92f,z),0,V(1.05f,.54f,1.05f),WHITE,0,true,true);
    wbox(SB_PAINT,V(x,y+4.57f,z),0,V(1.22f,.12f,1.22f),red,0,true,true);
    for (int side=-1; side<=1; side+=2) {
      cyl(SB_WOOD,V(x-1.75f,y+2.7f,z+side*.46f),V(x-3.65f,y,z+side*.46f),.06f,5,WHITE,false);
      for (int e=-1; e<=1; e+=2)
        cyl(SB_WOOD,V(x+e*1.03f,y+3.36f,z+side*1.03f),V(x+e*1.03f,y+4.5f,z+side*1.03f),.07f,4,WHITE,false);
    }
    for (int r=1; r<9; r++)
      wbox(SB_WOOD,V(x-3.65f+r*.21f,y+r*.3f,z),0,V(.135f,.05f,.47f),WHITE,0,true,true);
    cone(SB_PAINT, V(x, y + 4.6f, z), 1.6f, 0.7f, 4, WHITE, WHITE);
  }
  /* the town to the west: two-storey pastel fronts along a street, palms, cars */
  float sx = G_LO.x - 9;
  for (float z = -170; z < 170; z += rr(6, 9)) if (rnd() < 0.65f) car(sx + 3.3f, z, rnd() < 0.5f ? 0 : PI_F, CARS[(int)(rnd() * 10) % 10], rnd() < 0.2f);
  for (float z = -160; z < 160; z += 18) street_lamp(G_LO.x - 3.5f, z, -PI_F * 0.5f);
  for (int row = 0; row < 3; row++)
    for (float z = -170; z < 170;) {
      float w = rr(9, 16), d = rr(10, 14), h = row == 0 ? rr(6.5f, 10) : rr(7, 14);
      float x = sx - 8 - d * 0.5f - (float)row * 34;
      building(x, z + w * 0.5f, PI_F * 0.5f, w, d, h, rnd() < 0.2f ? 1 : 0, PASTEL[(int)(rnd() * 8) & 7], row == 0, rr(0, 60));
      if (row == 0 && rnd() < 0.5f) palm(x + d * 0.5f + 3, z + w + 0.5f, rr(6, 9), rr(0, 6));
      z += w + rr(0.5f, 3);
    }
  RNG = 7832;
  beach_park();
  /* hills behind the town: scrub and trees */
  static float xz[2 * 900];
  RNG = 4401;
  int n = scatter(xz, 900, 420, 200, 900, 400, beach_skip);
  forest(parent, broadleaf_geo(), xz, n, 11, 1.6f, false);
}

/* a shrub in a planter: crossed foliage cards over a box of soil */
static void shrub(float x, float y, float z, float r) {
  t3_color l = lin(0.55f, 0.8f, 0.42f);
  float turn = r;
  if (G_PARK == PARK_MEGA) {
    float dry = sh01((int)x,(int)z,113);
    l = lin(.32f+.39f*dry,.43f+.16f*dry,.29f);
  }
  if (G_PARK == PARK_SUNNY) {
    turn += 3*sh01((int)x,(int)(z*10),379);
    l = lin(.57f,.73f,.47f);
  }
  for (int i = 0; i < 3; i++) {
    float a = (float)i * 1.05f + turn, sa, ca;
    cw_sincos(a, &sa, &ca);
    card(&SB[SB_FOLIAGE], V(x, y + r * 0.8f, z), V(ca * r, 0, sa * r), V(0, r * 0.8f, 0), V(0, 1, 0), l, 0.6f);
  }
  card(&SB[SB_FOLIAGE], V(x, y + r * 1.1f, z), V(r, 0, 0), V(0, 0, r), V(0, 1, 0), l, 1.0f);
}
/* the plaza dressed: granite bands across its paving, and on the sidewalk round it planters, benches, bins and
 * bollards (outside the fence: nothing a line runs through) */
static void plaza_dress(void) {
  static const float granite[3] = { 0.39f, 0.4f, 0.44f }, soil[3] = { 0.3f, 0.22f, 0.16f }, slat[3] = { 0.62f, 0.44f, 0.28f }, iron[3] = { 0.16f, 0.17f, 0.2f };
  for (float x = -36; x <= 36; x += 12) flat(SB_TILE, x - 0.2f, -19.5f, x + 0.2f, 41.5f, 0.008f, granite);
  for (float z = -12; z <= 40; z += 12) flat(SB_TILE, -41.5f, z - 0.2f, 41.5f, z + 0.2f, 0.009f, granite);
  for (int side = 0; side < 4; side++)
    for (float t = -36; t <= 36; t += 9) {
      float x = side < 2 ? t : (side == 2 ? G_LO.x - 1.6f : G_HI.x + 1.6f), z = side < 2 ? (side == 0 ? G_LO.z - 1.6f : G_HI.z + 1.6f) : t;
      float yaw = side == 0 ? PI_F : side == 1 ? 0 : side == 2 ? -PI_F * 0.5f : PI_F * 0.5f;
      int k = ((int)(t + 40) / 9 + side) % 4;
      if (k == 0) { /* a planter */
        wbox(SB_CONC, V(x, 0.3f, z), yaw, V(1.1f, 0.3f, 0.55f), OFFWHITE, 0, true, false);
        wbox(SB_PAINT, V(x, 0.58f, z), yaw, V(1.0f, 0.02f, 0.45f), soil, 0, true, false);
        shrub(x - 0.45f * (side < 2), 0.6f, z - 0.45f * (side >= 2), 0.55f), shrub(x + 0.45f * (side < 2), 0.6f, z + 0.45f * (side >= 2), 0.5f);
      } else if (k == 1 || k == 3) { /* a bench: slats on iron legs */
        float s, c;
        cw_sincos(yaw, &s, &c);
        v3 R = V(c, 0, -s);
        for (int e = -1; e <= 1; e += 2) wbox(SB_METAL, vadd(V(x, 0.22f, z), vmul(R, 0.75f * (float)e)), yaw, V(0.04f, 0.22f, 0.22f), iron, 0, true, false);
        for (int sl = 0; sl < 3; sl++) wbox(SB_WOOD, vadd(V(x, 0.46f, z), vmul(V(s, 0, c), -0.15f + 0.15f * (float)sl)), yaw, V(0.9f, 0.025f, 0.06f), slat, 0, true, true);
        wbox(SB_WOOD, vadd(V(x, 0.75f, z), vmul(V(s, 0, c), -0.26f)), yaw, V(0.9f, 0.12f, 0.025f), slat, 0, true, true);
      } else { /* a bin and two bollards */
        cyl(SB_METAL, V(x, 0, z), V(x, 0.85f, z), 0.28f, 10, iron, true);
        cyl(SB_METAL, V(x + 1.4f * (side < 2), 0, z + 1.4f * (side >= 2)), V(x + 1.4f * (side < 2), 0.9f, z + 1.4f * (side >= 2)), 0.1f, 8, STEEL, true);
        cyl(SB_METAL, V(x - 1.4f * (side < 2), 0, z - 1.4f * (side >= 2)), V(x - 1.4f * (side < 2), 0.9f, z - 1.4f * (side >= 2)), 0.1f, 8, STEEL, true);
      }
    }
}

static void set_plaza(cw_node parent) {
  city(18, 46, 14, 380, 14, 70, false, false);
  plaza_dress();
  /* street trees along the park's sidewalk */
  static float xz[2 * 120];
  int n = 0;
  for (float x = G_LO.x + 10; x < G_HI.x; x += 15) xz[n * 2] = x, xz[n * 2 + 1] = G_LO.z - 3.2f, n++, xz[n * 2] = x + 7, xz[n * 2 + 1] = G_HI.z + 3.2f, n++;
  for (float z = G_LO.z + 10; z < G_HI.z; z += 15) xz[n * 2] = G_LO.x - 3.2f, xz[n * 2 + 1] = z, n++, xz[n * 2] = G_HI.x + 3.2f, xz[n * 2 + 1] = z + 7, n++;
  forest(parent, broadleaf_geo(), xz, n, 21, 1.44f, true);
  /* the plaza's own trees, on its planters (parks.c: their trunks and planters are the park's, solid) */
  {
    static const float PT[7][3] = { { -27, 2.2f, -33 }, { 27, 2.2f, -33 }, { 38.5f, 0.6f, -8 }, { 38.5f, 0.6f, 6 }, { 38.5f, 0.6f, 20 }, { -38.5f, 0.6f, 18 }, { -38.5f, 0.6f, 30 } };
    static float pxz[14], py[7];
    for (int i = 0; i < 7; i++) pxz[i * 2] = PT[i][0], pxz[i * 2 + 1] = PT[i][2], py[i] = PT[i][1];
    FOREST_Y = py;
    forest(parent, broadleaf_geo(), pxz, 7, 23, 1.24f, true);
    FOREST_Y = NULL;
  }
  /* The city blocks and skyline occlude the ground beyond the ring. Keep
   * the multi-layer maple crowns only along the playable streets. */
  static const float tint[3] = { 0.62f, 0.68f, 0.78f };
  skyline(parent, 160, tint);
}

/* Eroded sandstone in the distance. The same ring profile supplies
 * ledges on the opposite sides of a canyon. Long vertical fractures
 * follow a single radial sample through the strata. */
static void mesa(mesh_build *b, float x, float z, float height, float rx, float rz, unsigned seed) {
  static const float level[] = { -0.18f, .09f, .21f, .39f, .43f, .44f, .57f, .61f, .86f, .88f, .90f, .98f, 1 };
  static const float width[] = { 1.33f, 1.06f, .81f, .75f, .71f, .59f, .57f, .52f, .47f, .44f, .46f, .42f, .37f };
  static const float value[] = { .56f, .98f, .86f, .67f, .92f, .73f, .92f, .67f, .74f, .44f, .92f, .84f, 1 };
  int tiles = 2 + (int)((rx+rz)*.1f);
  enum { N = 36, L = sizeof level / sizeof *level };
  v3 rim[L][N];
  float shade[N], ledge[L];
  /* Vary the caprock depth and the foot of the cliff by formation. */
  float belt = .32f*(sh01(1,0,seed)-.5f);
  for (int j=0; j<L; j++)
    ledge[j] = level[j] + belt*4*level[j]*(1-level[j]);
  for (int i = 0; i < N; i++) {
    float s, c;
    cw_sincos(2*PI_F*i/N, &s, &c);
    float cut = sh01(i, 1, seed);
    float flute = snoise(c*5,s*5,seed+33);
    float radius = .48f + .23f*cut + .31f*snoise(c*2,s*2,seed) + .27f*flute;
    float tilt = (sh01(i, 2, seed)-.5f)*.087f + c*.03f;
    shade[i] = .32f + .39f*cut + .42f*flute;
    for (int j = 0; j < L; j++) {
      float r = radius * width[j] * (.96f + .08f*sh01(i,j+3,seed));
      rim[j][i] = V(x + rx*c*r, height*(ledge[j]+tilt*(.45f+ledge[j])), z + rz*s*r);
    }
  }
  for (int j=0; j<L; j++) {
    t3_color rock = j == 4 || j == 10 ? lin(.94f,.63f,.48f) :
                    j < 3 ? lin(.94f,.64f,.49f) : lin(.88f,.49f,.39f);
    for (int i=0; i<=N; i++) {
      int k = i%N;
      v3 p = rim[j][k];
      v3 dy = vsub(rim[CW_MIN(j+1,L-1)][k],rim[CW_MAX(j-1,0)][k]);
      v3 da = vsub(rim[j][(k+1)%N],rim[j][(k+N-1)%N]);
      v3 n = vnorm(vcross(dy,da));
      int a = mb_vert(b,p,n,(float)i*tiles/N,p.y/23);
      float light = value[j]*shade[k];
      mb_color(b,a,rock.r*light,rock.g*light,rock.b*light);
      if (j && i) mb_quad(b,a-N-2,a-1,a,a-N-1);
    }
  }
  int first = b->nv-N-1;
  int top = mb_vert(b,V(x,height,z),V(0,1,0),0,0);
  mb_color(b,top,.57f,.26f,.13f);
  for (int i=0;i<N;i++) mb_tri(b,top,first+i+1,first+i);
}

/* Two fault scarps beyond the freestanding buttes. The same fracture
 * offsets carry through every course. Vary the erosion along the rim
 * so the cap disappears into saddles between the plateaus. */
static void escarpment(mesh_build *b, int far) {
  enum { N = 512 };
  static const float rise[] = { -.18f, .43f, .58f, .62f, .91f, .96f, 1 };
  static const float reach[] = { .69f, .84f, .91f, .94f, .96f, .95f, 1 };
  static const float tone[] = { .24f,.81f,.51f,.96f,.62f,1,.87f };
  int seed = 525 + far*80;
  /* Stay inside the 380 m sky dome even at the ends of the run. */
  float range = far ? 267 : 209;
  t3_color stone = far ? lin(.41f,.48f,.75f) : lin(.68f,.41f,.46f);
  for (int i=0;i<=N;i++) {
    float s,c;
    cw_sincos(2*PI_F*(i%N)/N,&s,&c);
    float fracture = sh01(i%N,0,seed);
    float cut = sfbm(9*c,9*s,4,seed);
    float shelf = sstep(.38f,.58f,cut);
    float r = range*(.87f+.115f*snoise(c*4,s*4,seed)+.031f*fracture);
    float peak = range*(.025f+.067f*cut+.046f*shelf+.021f*fracture+far*.049f);
    /* Leave the gap behind the festival sun open. */
    if (s>0) peak *= .39f+.61f*sstep(.07f,.44f,fabsf(c));
    /* The far ridge only needs the broad changes in slope. */
    int stride = far ? 4 : 7;
    for (int j=0;j<7;j+=far ? 2 : 1) {
      float d = r*reach[j];
      float h = peak*rise[j];
      float tilt = j<3 ? .95f : .27f;
      v3 normal = vnorm(V(-c,tilt,-s));
      int k = mb_vert(b,V(d*c,h,d*s),normal,i*.22f,h/32);
      float light = tone[j]*(.45f+.44f*fracture+.16f*cut);
      mb_color(b,k,stone.r*light,stone.g*light,stone.b*light);
      if (i && j) mb_quad(b,k-stride-1,k-1,k,k-stride);
    }
  }
}

/* Clusters of fallen sandstone at the foot of the cliffs. Bury the
 * widest course, shade the base and leave a broken sunlit top. */
static void talus(mesh_build *b) {
  for (int i=0;i<95;i++) {
    float s,c;
    cw_sincos(2*PI_F*sh01(i,0,924),&s,&c);
    float radius = 94+74*sh01(i,1,924);
    for (int j=0;j<9;j++) {
      int seed = 963+i;
      float x = c*radius+38*(sh01(j,0,seed)-.5f);
      float z = s*radius+38*(sh01(j,1,seed)-.5f);
      if (rect_dist(x,z)<36) continue;
      float y = forest_floor(x,z);
      float size = (.46f+sh01(j,2,seed))*(j ? 1.7f : 5.1f);
      float h = size*(.21f+.48f*sh01(j,3,seed));
      float hue = .18f+.43f*sh01(j,4,seed);
      int start = b->nv;
      for (int k=0;k<5;k++) {
        float u,v;
        cw_sincos(2*PI_F*k/5+i+j,&u,&v);
        float r = size*(.62f+.48f*sh01(j,k+5,seed));
        for (int t=0;t<2;t++) {
          float w = r*(t ? .22f+.41f*sh01(j,15,seed) : 1);
          float dy = t ? h*(.58f+.52f*sh01(j,k+10,seed)) : -size*.61f;
          v3 p = V(x+v*w,y+dy,z+u*w*.81f);
          int a = mb_vert(b,p,vnorm(V(v,t ? .94f : .08f,u)),p.x/9,p.y/9);
          float light = hue*(t ? .89f : .11f);
          mb_color(b,a,light,.37f*light,.21f*light);
        }
      }
      for (int k=0;k<5;k++) {
        int a=start+2*k, next=start+2*((k+1)%5);
        mb_quad(b,a,a+1,next+1,next);
        if (k>0 && k<4) mb_tri(b,start+1,next+1,a+1);
      }
    }
  }
}

static void canyon_rim(mesh_build *ground) {
  talus(ground);
  /* The gap in the skyline frames the landing from the tower. */
  static const float bluffs[][5] = {
    {-75, 154, 49, 57, 38}, {-53, 149, 64, 15, 20}, {-35, 152, 32, 11, 9},
    { 41, 164, 61, 26, 34}, { 59, 161, 51, 14, 19}, { 86, 174, 41, 42, 35},
    {142,  76, 40, 39, 59}, {158,   7, 34, 48, 39}, {137, -25, 58, 19, 13},
    {152, -41, 48, 24, 22}, {120,-121, 39, 47, 57},
    { 44,-152, 46, 59, 37}, { 15,-150, 54, 14, 19}, {-61,-159, 27, 48, 39},
    {-142,-67, 47, 51, 48}, {-127,-12, 37, 15, 14}, {-132, 27, 66, 30, 21},
    {-144, 60, 48, 53, 38}
  };
  for (int i=0; i<(int)(sizeof bluffs / sizeof *bluffs); i++) {
    const float *p = bluffs[i];
    mesa(ground,p[0]*1.11f,p[1]*1.12f,p[2]*(.58f+.39f*sh01(i,0,401)),p[3],p[4],665u+i);
    /* Broken spurs step down toward the basin, leaving the landing clear. */
    if (p[3] > 20) {
      float side = sh01(i,1,511)-.5f;
      mesa(ground,p[0]*.83f-side*p[1]*.29f,p[1]*.85f+side*p[0]*.29f,
           6+10*sh01(i,2,511),p[3]*.45f,p[4]*.39f,819u+i);
    }
  }
  /* Submit the long walls last so the buttes occlude them early. */
  escarpment(ground,0);
  escarpment(ground,1);
}

/* Portable lighting rigs beyond the fence. Build into the same two
 * batches as the car park, including the reflector faces. */
static void floodlights(float x, float z, float yaw) {
  static const float frame[] = { .22f, .25f, .28f }, lens[] = { 1, .92f, .73f };
  float s,c;
  cw_sincos(yaw,&s,&c);
  v3 right = V(c,0,-s), front = V(-s,0,-c);
  wbox(SB_METAL,V(x,.5f,z),yaw,V(1.45f,.68f,1.35f),STEEL,0,true,false);
  for (int side = -1; side <= 1; side += 2) {
    v3 p = vadd(V(x,1,z),vmul(right,.85f*side));
    cyl(SB_METAL,p,vadd(p,V(0,14,0)),.12f,6,frame,false);
    for (int i=0; i<6; i++) {
      v3 a = vadd(p,V(0,2.2f*i,0));
      cyl(SB_METAL,a,vadd(vadd(a,V(0,2.2f,0)),vmul(right,-1.7f*side)),.063f,4,STEEL,false);
    }
  }
  v3 head = V(x,15.5f,z);
  wbox(SB_METAL,head,yaw,V(2.6f,1.3f,.39f),frame,0,true,true);
  for (int i=0; i<8; i++) {
    v3 l = vadd(vadd(head,vmul(right,(i%4-1.5f)*1.24f)),V(0,i<4?-.61f:.61f,0));
    l = vadd(l,vmul(front,.46f));
    wbox(SB_GLOW,l,yaw,V(.49f,.48f,.08f),lens,0,true,true);
  }
}

/* Big Sky spectators. The seated legs belong to the stands. Only the
 * upper bodies lean, each around its hip, in three instanced draws. */
enum { FAN_POSES=3, STAND_ROWS=10, BLOCK_SEATS=11, STAND_CAPACITY=2*3*STAND_ROWS*BLOCK_SEATS };
typedef struct {
  v3 hip;
  float yaw, height, phase, rate, shade;
  int pose, row;
} spectator;
static struct {
  spectator seats[STAND_CAPACITY];
  int count, totals[FAN_POSES];
  cw_node group[FAN_POSES];
  float last;
} audience;

static void stand_row(float x, float y, float z, int row) {
  t3_color denim=lin(.19f,.22f,.26f), shoe=lin(.52f,.49f,.43f);
  for (int i=0; i<BLOCK_SEATS; i++) {
    int col=(int)(x*10)+i;
    /* Leave the steps between sections clear, with occasional groups
     * of empty seats. Keep all randomness separate from the parked cars. */
    if (sh01(col/3,row,331)<.16f || sh01(col,row,332)<.18f) continue;
    spectator *p=&audience.seats[audience.count++];
    p->row=row;
    p->hip=V(x+(i-5)*.71f,y+.08f,z-.19f);
    p->yaw=.006f*x+.32f*(sh01(col,row,333)-.5f);
    p->height=.87f+.29f*sh01(col,row,334);
    p->phase=6.28f*sh01(col,row,335);
    p->rate=2.7f+2.8f*sh01(col,row,336);
    /* The canopy shades the upper rows. */
    p->shade=.90f-.38f*sstep(0,9,row);
    float cheer=sh01(col,row,337);
    p->pose=cheer<.47f ? 0 : cheer<.81f ? 1 : 2;
    audience.totals[p->pose]++;
    for (int side=-1; side<=1; side+=2) {
      v3 hip=vadd(p->hip,V(side*.092f,0,0));
      v3 knee=vadd(hip,V(side*.042f-.08f*p->yaw,-.03f,-.36f));
      v3 ankle=vadd(knee,V(0,-.45f,.045f));
      /* The seats are outside the fence. Only the tops of the thighs,
       * fronts of the shins and toe boxes face the playable area. */
      v3 across=V(-.081f,0,0), front=V(0,0,-1);
      card(&SB[SB_PAINT],vmul(vadd(knee,hip),.5f),across,vmul(vsub(hip,knee),.5f),V(0,1,0),denim,.75f);
      card(&SB[SB_PAINT],vmul(vadd(knee,ankle),.5f),across,vmul(vsub(knee,ankle),.5f),front,denim,.47f);
      card(&SB[SB_PAINT],vadd(ankle,V(0,-.03f,-.084f)),across,V(0,.056f,.084f),front,shoe,.64f);
    }
  }
}

/* Low detail at the fence. Shape the shirt with contrasting shoulders
 * and waist, then give each silhouette a different cap and arm gesture. */
static t3_geometry *fan_body(int pose) {
  static const float skin[][3]={{.87f,.55f,.37f},{.59f,.32f,.21f},{.96f,.71f,.49f}};
  static const float shirt[][3]={{.95f,.93f,.88f},{.98f,.40f,.16f},{.14f,.65f,.77f}};
  static const float cap[][3]={{.16f,.20f,.29f},{.94f,.8f,.46f},{.25f,.14f,.1f}};
  const float *cloth=shirt[pose], *face=skin[pose];
  v3 neck=V(0,.60f,-.095f);
  wbox(SB_PAINT,V(0,.215f,-.045f),0,V(.156f,.265f,.112f),cloth,0,true,false);
  cyl(SB_PAINT,V(-.18f,.466f,-.08f),V(.18f,.466f,-.08f),.131f,6,cloth,false);
  cyl(SB_PAINT,neck,V(0,.798f,-.121f),.117f,6,face,false);
  cyl(SB_PAINT,V(0,.743f,-.11f),V(0,.858f,-.116f),.129f,6,cap[pose],true);
  if (pose!=2) wbox(SB_PAINT,V(0,.764f,-.25f),0,V(.094f,.019f,.077f),cap[pose],0,true,true);
  for (int side=-1; side<=1; side+=2) {
    v3 shoulder=V(.182f*side,.477f,-.076f);
    bool raised=pose==2 || (pose==1 && side==1);
    v3 elbow=raised ? V(.37f*side,.689f,-.13f) : V(.241f*side,.237f,-.21f);
    v3 hand=raised ? V((pose==2 ? .435f : .25f)*side,1.002f,-.21f) : V(.135f*side,.176f,-.457f);
    cyl(SB_PAINT,shoulder,elbow,.082f,5,cloth,false);
    cyl(SB_PAINT,elbow,hand,.057f,4,face,true);
  }
  return mb_finish(&SB[SB_PAINT]);
}

void scenery_fans_pose(float seconds, const sim *run) {
  if (!audience.count || seconds==audience.last || !cw_node_valid(audience.group[0])) return;
  audience.last=seconds;
  /* A landed combo lifts the crowd in a short wave. In split screen
   * follow the strongest response once, shared across every view. */
  float cheer[STAND_ROWS]={0};
  if (run) for (int j=0;j<run->players;j++) {
    const skater *s=&run->s[j];
    if (!s->last_banked_t) continue;
    float strength=sstep(100,1400,s->last_banked);
    for (int row=0;row<STAND_ROWS;row++) {
      float age=(BANK_TICKS-s->last_banked_t)*TICK_DT-.035f*row;
      float rise=sstep(.07f,.36f,age)*(1-sstep(.49f,1.43f,age));
      cheer[row]=fmaxf(cheer[row],strength*rise);
    }
  }
  t3_instanced_mesh *group[FAN_POSES];
  int at[FAN_POSES]={0};
  for (int k=0;k<FAN_POSES;k++) group[k]=(t3_instanced_mesh *)cw_node3d_object(audience.group[k]);
  for (int i=0;i<audience.count;i++) {
    const spectator *p=&audience.seats[i];
    float sy,cy,sr,cr;
    float lean=(p->pose ? .13f : .048f)*cw_sin(seconds*p->rate+p->phase);
    cw_sincos(.5f*p->yaw,&sy,&cy);
    cw_sincos(.5f*lean,&sr,&cr);
    t3_mat4 m;
    t3_quat turn={sy*sr,sy*cr,cy*sr,cy*cr};
    if (cheer[p->row]>0) {
      float sn,cs;
      cw_sincos(.5f*cheer[p->row]*(p->pose ? .34f : .21f),&sn,&cs);
      turn=t3_quat_multiply(turn,(t3_quat){sn,0,0,cs});
    }
    t3_mat4_compose(&m,p->hip,turn,V(1,p->height,1));
    t3_instanced_mesh_set_matrix_at(group[p->pose],at[p->pose]++,&m);
  }
  for (int k=0;k<FAN_POSES;k++) group[k]->instance_matrix->version++;
}

static void build_audience(cw_node parent) {
  t3_material *m=t3_mesh_standard_material_new(0xffffff);
  m->vertex_colors=true;
  m->roughness=1;
  for (int k=0;k<FAN_POSES;k++) {
    t3_geometry *g=fan_body(k);
    t3_instanced_mesh *im=t3_instanced_mesh_new(g,m,audience.totals[k]);
    int index=0;
    for (int i=0;i<audience.count;i++) {
      const spectator *p=&audience.seats[i];
      if (p->pose!=k) continue;
      float value=p->shade*(.45f+.55f*sh01(i,k,341));
      t3_color c=lin(value*(.52f+.48f*sh01(i,k,344)),value*(.63f+.37f*sh01(i,k,342)),value);
      t3_instanced_mesh_set_color_at(im,index++,c);
    }
    t3_sphere sphere={V(0,4,78),48};
    t3_instanced_mesh_set_bounding_sphere(im,&sphere);
    cw_node node=audience.group[k]=cw_node_new("Node3D","Grandstand");
    cw_node_add_child(parent,node);
    cw_node3d_set_object(node,&im->mesh.base);
    t3_release(im);
    t3_release(g);
  }
  t3_release(m);
  audience.last=-1;
  scenery_fans_pose(0,NULL);
}

/* The event stage sits behind the far fence. Steel passes behind the
 * wheel so there is a clear view of the quarter pipe from the roll-in. */
static void festival_stage(void) {
  static const float iron[] = { .19f,.24f,.27f }, panel[] = { .075f,.28f,.32f };
  static const float flame[] = { .97f,.32f,.11f }, gold[] = { 1,.79f,.36f };
  float z = 77;
  for (int s=-1; s<=1; s+=2) {
    float x = 12*s;
    wbox(SB_CONC,V(x,.5f,z),0,V(2,.76f,2),POLE,0,true,false);
    for (int j=-1;j<=1;j+=2) {
      cyl(SB_METAL,V(x+j,1,z),V(x+j,18,z),.18f,7,iron,false);
      for (int i=1;i<17;i+=2)
        cyl(SB_METAL,V(x+j,i,z),V(x-j,i+2,z),.095f,5,STEEL,false);
    }
    wbox(SB_PAINT,V(x,10,z-.34f),0,V(1.42f,6.4f,.12f),panel,0,true,true);
    for (int k=0;k<4;k++) {
      float y = 5+2.65f*k;
      for (int j=-1;j<=1;j+=2)
        cyl(SB_GLOW,V(x,y+1,z-.55f),V(x+j*1.1f,y,z-.55f),.17f,5,k%2 ? gold : flame,true);
    }
  }
  for (int j=0;j<=1;j++) {
    float y = 16+2*j;
    wbox(SB_METAL,V(0,y,z),0,V(14,.21f,.29f),iron,0,true,true);
    for (int i=-12;i<12;i+=2)
      cyl(SB_METAL,V(i,y,z),V(i+2,34-y,z),.11f,5,STEEL,false);
  }
  /* A halo of lamps around the festival sun, with the sandstone
   * visible through the steel. Each ray joins the outer hoop. */
  for (int i=0;i<40;i++) {
    float a = PI_F*i/20, b = PI_F*(i+1)/20;
    v3 c = V(0,18,z-.9f), u = V(cw_cos(a),cw_sin(a),0), v = V(cw_cos(b),cw_sin(b),0);
    cyl(SB_METAL,vmad(c,u,6),vmad(c,v,6),.38f,6,iron,true);
    c.z -= .35f;
    cyl(SB_GLOW,vmad(c,u,6),vmad(c,v,6),.18f,6,gold,true);
    if (!(i%2)) cyl(SB_PAINT,vmad(c,u,6),vmad(c,u,i%4 ? 7.2f : 8.1f),.22f,5,flame,true);
  }
  for (int j=-4;j<=4;j++) {
    float width = sqrtf(5.1f*5.1f-j*j);
    wbox(SB_PAINT,V(0,18+j,z-.85f),0,V(width,.37f,.64f),iron,0,true,true);
    wbox(SB_GLOW,V(0,18+j,z-1.51f),0,V(width,.34f,.06f),j>0 ? gold : flame,0,true,true);
  }
  for (int j=-1;j<=1;j+=2)
    cyl(SB_METAL,V(1.55f*j,12,z-.62f),V(1.55f*j,24,z-.62f),.14f,6,iron,false);

  /* Two shaded grandstands flank the stage. Tiered seats, struts and
   * panelled canopies read as separate layers on the descent. */
  for (int side=-1;side<=1;side+=2) {
    float x=side*33;
    for (int j=0;j<STAND_ROWS;j++) {
      float y=.75f+.61f*j, row=73+1.1f*j;
      wbox(SB_CONC,V(x,y*.5f-.12f,row),0,V(14,y*.5f+.12f,.55f),POLE,0,true,false);
      for (int k=0;k<3;k++) {
        stand_row(x+9.2f*(k-1),y+.49f,row,j);
        wbox(SB_PAINT,V(x+9.2f*(k-1),y+.23f,row),0,V(3.96f,.26f,.36f),(j+k)%4 ? panel : flame,0,true,true);
      }
    }
    /* The two aisles share their pitch with the seat terraces. */
    for (int aisle=-1; aisle<=1; aisle+=2) {
      float px=x+4.6f*aisle;
      for (int j=0;j<STAND_ROWS;j++) {
        float y=.75f+.61f*j, row=73+1.1f*j;
        wbox(SB_PAINT,V(px,y+.023f,row-.45f),0,V(.58f,.02f,.096f),gold,0,true,false);
        if (j%3==0) cyl(SB_METAL,V(px,y,row),V(px,y+1.02f,row),.049f,5,iron,false);
      }
      cyl(SB_METAL,V(px,1.77f,73),V(px,7.26f,82.9f),.065f,6,OFFWHITE,true);
    }
    /* A dark fascia under the front rail separates the crowd from the run. */
    wbox(SB_PAINT,V(x,.76f,71.59f),0,V(14,.58f,.08f),panel,0,true,false);
    wbox(SB_PAINT,V(x,1.26f,71.46f),0,V(14,.075f,.04f),flame,0,true,false);
    for (int j=-7;j<=7;j++)
      cyl(SB_METAL,V(x+2*j,.50f,71.58f),V(x+2*j,1.78f,71.58f),.046f,5,iron,false);
    cyl(SB_METAL,V(x-14,1.78f,71.58f),V(x+14,1.78f,71.58f),.056f,6,STEEL,true);
    for (int j=-2;j<=2;j++) {
      float px=x+7*j;
      cyl(SB_METAL,V(px,-.3f,85),V(px,14,85),.22f,6,iron,true);
      cyl(SB_METAL,V(px,6,85),V(px,11,76),.18f,6,iron,true);
      cyl(SB_METAL,V(px,11,85),V(px,11,72),.20f,6,iron,true);
      cyl(SB_METAL,V(px,14,85),V(px,11,72),.07f,5,STEEL,false);
      if (j<2) {
        wbox(SB_PAINT,V(px+3.5f,11.2f,78.5f),0,V(3.49f,.13f,6.65f),j%2 ? OFFWHITE : flame,0,true,true);
        wbox(SB_PAINT,V(px+3.5f,10.94f,71.81f),0,V(3.49f,.38f,.09f),panel,0,true,true);
        wbox(SB_GLOW,V(px+3.5f,10.9f,71.68f),0,V(3.0f,.071f,.06f),gold,0,true,true);
      }
    }
  }
}

/* Repeat the striped sun above the grandstand on the two aprons.
 * Clip each paint band to a circle, leaving asphalt between colours. */
static void runway_sun(float x, float z) {
  sun_band(x,z,4.6f,.44f,64,0,lin(.06f,.47f,.48f));
  sun_band(x,z,5.24f,.12f,64,0,lin(.93f,.78f,.54f));
  sun_band(x,z,5.6f,.79f,64,2,lin(.92f,.46f,.18f));
  mesh_build *b = &SB[SB_PAINT];
  for (int i=0; i<10; i++) {
    t3_color c = lin(.94f,.26f+.057f*i,.11f+.025f*i);
    int last[2] = {0};
    for (int j=0; j<=6; j++) {
      float dz = (i-4.5f)*.84f + (j-3)*(.093f+.003f*i);
      float span = sqrtf(4.2f*4.2f-dz*dz);
      int row[2];
      for (int k=0; k<2; k++) {
        float u = x+(k ? span : -span);
        row[k] = mb_vert(b,V(u,.006f,z+dz),V(0,1,0),u/TU[SB_PAINT],(z+dz)/TU[SB_PAINT]);
        mb_color(b,row[k],c.r,c.g,c.b);
      }
      if (j) mb_quad(b,last[0],row[0],row[1],last[1]);
      last[0]=row[0], last[1]=row[1];
    }
  }
}

/* Painted edges of the runway and the two practice bays. Keep the
 * 8 m board line clear. The markings point down the landing lane. */
static void runway(void) {
  static const float teal[] = { .06f,.46f,.48f }, rust[] = { .84f,.25f,.13f }, bone[] = { .93f,.78f,.54f };
  for (int s=-1;s<=1;s+=2) {
    float x = 6.45f*s;
    runway_sun(16*s,-22);
    runway_sun(15*s,10);
    /* Butt the colours together so the depth pass cannot lift a
     * course-length stripe over the individual orange intervals. */
    float start = -61;
    for (int i=0;i<13;i++) {
      float z = -59+i*8;
      flat(SB_PAINT,x-.33f,start,x+.33f,z,.006f,teal);
      start = z+1.36f;
      flat(SB_PAINT,x-.33f,z,x+.33f,start,.006f,rust);
      for (int k=0;k<3;k++) {
        float a=x-s*(.68f+.28f*k);
        flat(SB_PAINT,a-.09f,z+1,a+.09f,z+2.48f-k*.34f,.006f,bone);
      }
    }
    flat(SB_PAINT,x-.33f,start,x+.33f,43,.006f,teal);
    /* Outside the practice ramps, weathered staging lot stripes. */
    for (int i=0;i<7;i++) {
      float z=-60+i*5;
      flat(SB_PAINT,s<0?-29:15,z,s<0?-14:39,z+.13f,.006f,bone);
    }
  }
  for (int s=-1;s<=1;s+=2) {
    float x=26+s*6.3f;
    flat(SB_PAINT,x-.24f,-15,x+.24f,5,.006f,teal);
    flat(SB_PAINT,x+.4f,-15,x+.51f,5,.006f,bone);
  }
  for (int i=0;i<16;i++) {
    float x=-4+i*.5f, z=13+(i%2)*.5f;
    if (i==7 || i==8) continue;
    flat(SB_PAINT,x,z,x+.49f,z+.49f,.006f,bone);
  }
}

static void set_mega(void) {
  festival_stage();
  runway();
  /* White distance marks with a longer tick every ten metres. */
  static const float chalk[] = { .86f, .83f, .73f }, ember[] = { 1, .39f, .13f };
  for (int s=-1; s<=1; s+=2) {
    float x = 7.0f*s;
    flat(SB_PAINT,x-.09f,-61,x+.09f,43,.006f,chalk);
    for (int z=-60; z<=40; z+=2) {
      float end = x + s*(z%10 ? .66f : 1.4f);
      flat(SB_PAINT,fminf(x+.09f*s,end),z,fmaxf(x+.09f*s,end),z+.24f,.006f,z%10 ? chalk : ember);
    }
    floodlights(16*s,73,.27f*s);
    floodlights(45,42*s,PI_F*.5f);
  }

  /* the gravel car park east of the fence: rows of cars and vans */
  float px = G_HI.x + 12;
  for (int row = 0; row < 3; row++)
    for (float z = -60; z < 60; z += 3.0f)
      if (rnd() < 0.7f) car(px + (float)row * 9 + (row & 1) * 2, z, (row & 1) ? PI_F * 0.5f : -PI_F * 0.5f, CARS[(int)(rnd() * 10) % 10], rnd() < 0.3f);
  /* Trackside stalls with fitted valances, backdrops and service counters. */
  static const float canvas[][3] = {{.06f,.42f,.48f},{.86f,.27f,.10f},{.19f,.23f,.35f}};
  static const float trim[] = {.11f,.14f,.18f};
  for (int i = 0; i < 7; i++) {
    float x = G_LO.x - 10, z = -70 + (float)i * 18;
    const float *c = canvas[i%3];
    for (int l = 0; l < 4; l++) {
      v3 leg = V(x + ((l&1)?3:-3), -.16f, z + ((l&2)?3:-3));
      cyl(SB_METAL,leg,vadd(leg,V(0,2.7f,0)),.07f,5,STEEL,false);
    }
    cone_rotated(PI_F*.25f,SB_PAINT,V(x,2.6f,z),4.4f,1.46f,4,c,c);
    wbox(SB_PAINT,V(x,2.43f,z),0,V(3.1f,.18f,3.1f),c,0,true,false);
    wbox(SB_PAINT,V(x-2.94f,1.09f,z),0,V(.04f,1.2f,2.91f),trim,0,true,false);
    wbox(SB_PAINT,V(x+2,.4f,z),0,V(.55f,.52f,2.48f),c,0,true,false);
    wbox(SB_WOOD,V(x+2,.96f,z),0,V(.65f,.05f,2.55f),WHITE,0,true,false);
  }
  /* bleachers along the landing: steps of planks on steel */
  for (int s = 0; s < 6; s++) {
    float x = G_LO.x - 22 - (float)s * 0.9f, y = 0.4f + (float)s * 0.45f;
    wbox(SB_WOOD, V(x, y, 12), 0, V(0.42f, 0.05f, 22), WHITE, 0, true, true);
    for (float z = -9; z <= 33; z += 6) cyl(SB_METAL, V(x, 0, z), V(x, y, z), 0.05f, 4, STEEL, false);
  }
  /* banners on poles round the run */
  for (int i = 0; i < 10; i++) {
    float z = G_LO.z + 10 + (float)i * 14, x = G_LO.x - 3;
    cyl(SB_METAL, V(x, 0, z), V(x, 7, z), 0.06f, 5, WHITE, false);
    wbox(SB_PAINT, V(x, 5.6f, z + 0.7f), 0, V(0.02f, 1.2f, 0.6f), NEON[i % 6], 0, false, false);
  }
  /* Islands of sage around the washes, clear of the event parking. */
  for (int i=0;i<152;i++) {
    float s,c;
    cw_sincos(i*2.4f,&s,&c);
    float radius = 73+57*sh01(i,0,721);
    for (int k=0;k<6;k++) {
      float x = c*radius+17*(sh01(i,k,722)-.5f);
      float z = s*radius+13*(sh01(i,k,723)-.5f);
      if (rect_dist(x,z)<(x>0 ? 35 : 19)) continue;
      float r = .51f+1.08f*sh01(i,k,724);
      shrub(x,forest_floor(x,z)-.19f*r,z,r);
    }
  }
  /* Saguaros and their offshoots break up the foot of the cliffs.
   * Root them on the rendered terrain so they follow its coarser slope. */
  static const float sage[] = { .28f, .47f, .33f };
  float xz[2 * 72];
  RNG = 5150;
  int n = scatter(xz, 72, 72, 90, 146, 300, NULL);
  for (int i=0; i<n; i++) {
    float x = xz[2*i], z = xz[2*i+1];
    v3 p = V(x,forest_floor(x,z)-.2f,z);
    float h = rr(1.4f,6.8f), r = .09f + .03f*h;
    cyl(SB_PAINT,p,vadd(p,V(0,h,0)),r,6,sage,true);
    float a = cw_atan2(z,x) + rr(-.75f,.75f);
    for (int s=-1; s<=1 && h>3; s+=2) {
      v3 root = vadd(p,V(0,h*rr(.26f,.57f),0));
      v3 elbow = vadd(root,V(-s*cw_sin(a)*r*3.7f,r*1.5f,s*cw_cos(a)*r*3.7f));
      cyl(SB_PAINT,root,elbow,.75f*r,5,sage,false);
      cyl(SB_PAINT,vsub(elbow,V(0,r*.56f,0)),vadd(elbow,V(0,h*rr(.16f,.41f),0)),.80f*r,5,sage,true);
    }
  }
}

/* Elevated rail on the far side of the fence. Put all four abutments
 * clear of the street traffic, and leave the roof-to-roof gaps alone. */
static void skytrain(float x, float z, float yaw, int spans, float h) {
  static const float steel[] = {.19f,.26f,.32f}, rust[] = {.48f,.21f,.12f};
  static const float lamp[] = {1,.66f,.35f};
  float sn,cs;
  cw_sincos(yaw,&sn,&cs);
  v3 right=V(cs,0,-sn),front=V(sn,0,cs);
  float r=spans*7;
  wbox(SB_METAL,V(x,h,z),yaw,V(r,.34f,2.2f),steel,0,true,true);
  for (int s=-1;s<=1;s+=2) {
    v3 p=vmad(V(x,h,z),front,s*2.1f);
    wbox(SB_PAINT,p,yaw,V(r,.7f,.15f),rust,0,true,true);
    for (int j=-1;j<=1;j+=2)
      wbox(SB_METAL,vadd(p,V(0,j*.71f,0)),yaw,V(r,.075f,.29f),steel,0,true,true);
    for (int i=0;i<spans*7;i++)
      wbox(SB_METAL,vmad(p,right,2*i+1-r),yaw,V(.055f,.66f,.22f),steel,0,true,true);
  }
  for (int i=0;i<=spans;i++) {
    v3 p=vmad(V(x,0,z),right,14*i-r);
    wbox(SB_CONC,vadd(p,V(0,.48f*h-.13f,0)),yaw,V(.71f,.48f*h+.21f,1.02f),STEEL,0,true,false);
    wbox(SB_CONC,vadd(p,V(0,h-1,0)),yaw,V(2.46f,.36f,2.25f),POLE,0,true,true);
    for (int j=-1;j<=1;j+=2)
      cyl(SB_METAL,vadd(p,V(0,h-3.3f,0)),vmad(vadd(p,V(0,h-1,0)),right,j*2.3f),.28f,6,steel,false);
    if (i==spans) break;
    for (int j=-1;j<=1;j+=2) {
      v3 q=vmad(vadd(p,V(0,h-.82f,0)),front,j*2);
      wbox(SB_GLOW,vmad(q,right,7),yaw,V(1.35f,.08f,.13f),lamp,0,true,true);
    }
  }
  for (int s=-1;s<=1;s+=2) {
    v3 rail=vmad(V(x,h+.405f,z),front,s*.77f);
    wbox(SB_METAL,rail,yaw,V(r,.065f,.074f),POLE,0,true,false);
    for(int end=-1;end<=1;end+=2)
      wbox(SB_PAINT,vmad(vadd(rail,V(0,.36f,0)),right,end*(r-.55f)),yaw,V(.32f,.36f,.19f),rust,0,true,true);
  }
}

static cw_node shuttle[2][2];

/* Local X along the line. The axles are .38 m above the railhead.
 * Each line batches its cars into one body and one light mesh. */
static void metro_car(int line, int i, int count) {
  static const float shell[]={.83f,.86f,.84f}, belt[][3]={{.04f,.40f,.47f},{.64f,.125f,.065f}}, gold[]={1,.53f,.085f};
  static const float rubber[]={.065f,.085f,.11f}, pane[]={.12f,.22f,.29f}, silver[]={.51f,.58f,.62f};
  static const float lamp[]={1,.71f,.42f}, tail[]={1,.07f,.024f};
  const float *trim=belt[line];
  float x=14*i-7*(count-1);
  wbox(SB_PAINT,V(x,2.44f,0),0,V(6.79f,1.36f,1.5f),shell,0,true,true);
  wbox(SB_PAINT,V(x,3.83f,0),0,V(6.68f,.11f,1.36f),silver,0,true,false);
  wbox(SB_PAINT,V(x,3.98f,0),0,V(6.37f,.06f,1.09f),shell,0,true,false);
  wbox(SB_PAINT,V(x,1.07f,0),0,V(6.81f,.14f,1.43f),rubber,0,true,true);
  if(i+1<count) wbox(SB_PAINT,V(x+7,2.29f,0),0,V(.23f,1.13f,1.16f),rubber,0,true,true);
  for (int s=-1;s<=1;s+=2) {
    float bogie=x+s*4.62f;
    wbox(SB_PAINT,V(bogie,.91f,0),0,V(1.44f,.22f,1.19f),rubber,0,true,true);
    for(int j=-1;j<=1;j+=2) {
      v3 axle=V(bogie+j*.85f,.85f,0);
      cyl(SB_PAINT,vadd(axle,V(0,0,-.91f)),vadd(axle,V(0,0,.91f)),.38f,8,rubber,true);
    }
    wbox(SB_PAINT,V(x+s*3.65f,4.13f,0),0,V(1.21f,.11f,.87f),silver,0,true,false);
    wbox(SB_PAINT,V(x+s*3.65f,4.245f,0),0,V(.98f,.024f,.67f),rubber,0,true,false);
    // Inset pairs of doors interrupt the enamel belt and the glazing.
    for(int k=-1;k<=1;k++) {
      float mid=x+k*5.12f, half=k?1.65f:2.16f;
      wbox(SB_PAINT,V(mid,1.71f,s*1.51f),0,V(half,.245f,.024f),trim,0,true,true);
      wbox(SB_PAINT,V(mid,2.04f,s*1.51f),0,V(half,.046f,.022f),gold,0,true,true);
      wbox(SB_PAINT,V(mid,2.81f,s*1.515f),0,V(half,.64f,.025f),rubber,0,true,true);
      int panes=k?3:4;
      for(int j=0;j<panes;j++) {
        float u=mid+half*((2*j+1.f)/panes-1);
        bool lit=sh01(i*11+k,j,722+line)>.31f;
        card(&SB[lit?SB_GLOW:SB_PAINT],V(u,2.83f,s*1.59f),V(s*(half/panes-.085f),0,0),
             V(0,.475f,0),V(0,0,s),lit?lin(.76f,.59f,.41f):lin(.22f,.36f,.42f),lit?.37f:.53f);
      }
    }
    for(int j=-1;j<=1;j+=2) {
      float door=x+j*2.82f;
      wbox(SB_PAINT,V(door,2.32f,s*1.518f),0,V(.64f,1.15f,.04f),pane,0,true,true);
      for(int d=-1;d<=1;d+=2) {
        float u=door+d*.30f;
        wbox(SB_PAINT,V(u,2.30f,s*1.57f),0,V(.268f,1.075f,.022f),silver,0,true,true);
        card(&SB[SB_PAINT],V(u,2.8f,s*1.635f),V(s*.205f,0,0),V(0,.43f,0),V(0,0,s),lin(.19f,.32f,.4f),.44f);
      }
    }
    if(i==(s<0?0:count-1)) {
      float end=x+s*6.8f;
      wbox(SB_PAINT,V(end,2.79f,0),0,V(.072f,.88f,1.43f),rubber,0,true,true);
      wbox(SB_PAINT,V(end,1.63f,0),0,V(.13f,.29f,1.46f),trim,0,true,true);
      wbox(SB_GLOW,V(end+s*.1f,3.48f,0),0,V(.04f,.09f,.49f),gold,0,true,true);
      for(int j=-1;j<=1;j+=2) {
        wbox(SB_PAINT,V(end+s*.08f,2.69f,j*.658f),0,V(.035f,.55f,.61f),pane,0,true,true);
        wbox(SB_GLOW,V(end+s*.14f,1.65f,j*1.08f),0,V(.047f,.108f,.19f),s>0?lamp:tail,0,true,true);
      }
    }
  }
}

void scenery_train_pose(float seconds) {
  if(!cw_node_valid(shuttle[0][0])) return;
  for(int line=0;line<2;line++) {
    // Ease to rest at either buffer and wait before the return trip.
    float travel=line?9:18, leg=travel+5;
    float t=fmodf(seconds+(line?10:3),2*leg);
    float u=fminf(1,(t>leg?t-leg:t)/travel);
    u=u*u*(3-2*u);
    float offset=(t>leg?1-2*u:2*u-1)*(line?19:47);
    v3 p=line?V(90,8.6f,-offset):V(9+offset,10.8f,-39);
    for(int k=0;k<2;k++) cw_node3d_set_position(shuttle[line][k],p);
  }
}

void scenery_train_build(cw_node parent) {
  for(int line=0;line<2;line++) {
    int count=line?2:3;
    for(int i=0;i<count;i++) metro_car(line,i,count);
    for(int k=0;k<2;k++) {
      int batch=k?SB_GLOW:SB_PAINT;
      t3_geometry *geo=mb_finish(&SB[batch]);
      t3_material *mat=sb_material(batch);
      t3_mesh *mesh=t3_mesh_new(geo,mat);
      mesh->base.cast_shadow=mesh->base.receive_shadow=false;
      cw_node n=shuttle[line][k]=cw_node_new("Node3D",k?"MetroLights":"Metro");
      cw_node_add_child(parent,n);
      cw_node3d_set_object(n,&mesh->base);
      if(line) cw_node3d_set_rotation(n,V(0,PI_F*.5f,0));
      t3_release(mesh);
      t3_release(geo);
      t3_release(mat);
    }
  }
  scenery_train_pose(0);
}

/* Lattice mast, cantilever, hoist and warning beacons. */
static void tower_crane(float x, float z, float h, float yaw) {
  static const float paint[] = {.81f,.38f,.063f}, beacon[] = {1,.055f,.022f};
  v3 r=V(cw_cos(yaw),0,-cw_sin(yaw)), p=V(x,h,z);
  wbox(SB_CONC,V(x,1,z),yaw,V(1.7f,1.3f,1.7f),STEEL,0,true,false);
  for (int j=0;j<4;j++) {
    v3 a=V(x+(j&1?1:-1),0,z+(j&2?1:-1));
    v3 b=V(0,0,j&2?-2:2);
    if (j==0 || j==3) b=V(j==0?2:-2,0,0);
    cyl(SB_PAINT,a,vadd(a,V(0,h,0)),.155f,5,paint,true);
    for (int y=2;y<h-2;y+=2)
      cyl(SB_PAINT,vadd(a,V(0,y,0)),vadd(vadd(a,b),V(0,y+2,0)),.085f,4,paint,false);
  }
  wbox(SB_METAL,p,yaw,V(2.2f,.64f,1.93f),POLE,0,true,true);
  for (int j=0;j<2;j++)
    wbox(SB_PAINT,vmad(vadd(p,V(0,.66f+j*1.85f,0)),r,10),yaw,V(21,.14f,.52f),paint,0,true,true);
  for (int i=-11;i<31;i+=2)
    cyl(SB_PAINT,vmad(vadd(p,V(0,(i&2)?.66f:2.51f,0)),r,i),vmad(vadd(p,V(0,(i&2)?2.51f:.66f,0)),r,i+2),.14f,5,paint,true);
  wbox(SB_CONC,vmad(vadd(p,V(0,-.42f,0)),r,-9),yaw,V(1.62f,1.07f,1.48f),POLE,0,true,true);
  wbox(SB_CURTAIN,vmad(vadd(p,V(0,-.48f,0)),r,3.16f),yaw,V(1.28f,1.05f,1.4f),STEEL,0,true,true);
  v3 apex=vadd(p,V(0,8,0));
  for (int i=-1;i<=1;i+=2) {
    cyl(SB_PAINT,apex,vmad(p,r,i*1.35f),.14f,6,paint,false);
    cyl(SB_METAL,apex,vmad(vadd(p,V(0,2.6f,0)),r,i>0?29:-10),.056f,5,POLE,false);
  }
  wbox(SB_GLOW,apex,0,V(.23f,.28f,.22f),beacon,0,true,true);
  v3 end=vmad(vadd(p,V(0,2.55f,0)),r,31);
  wbox(SB_GLOW,end,0,V(.21f,.26f,.24f),beacon,0,true,true);
  for (int j=0;j<2;j++) {
    v3 hook=vmad(p,r,22+.39f*j);
    cyl(SB_METAL,vadd(hook,V(0,.63f,0)),vadd(hook,V(0,-10,0)),.045f,4,POLE,false);
    wbox(SB_PAINT,vadd(hook,V(0,-10,0)),yaw,V(.22f,.48f,.34f),paint,0,true,true);
  }
}

/* Sheet-metal faces fitted over the two rideable service boxes.
 * The grilles and caps stay flush with the existing grind surfaces. */
static void condenser(float x,float z,float yaw,int fans) {
  static const float rim[] = {.18f,.23f,.29f}, blue[] = {.21f,.45f,.51f};
  v3 run=V(cw_cos(yaw),0,-cw_sin(yaw)), across=V(-run.z,0,run.x);
  for (int k=0;k<fans;k++) {
    v3 p=vmad(V(x,10.4f,z),run,2*k+1-fans);
    for (int s=-1;s<=1;s+=2) {
      v3 face=vmad(p,across,s*.706f);
      wbox(SB_PAINT,face,yaw,V(.973f,.384f,.014f),rim,0,true,false);
      for (int j=-2;j<=2;j++)
        wbox(SB_METAL,vadd(face,V(0,.121f*j,0)),yaw,V(.86f,.031f,.023f),STEEL,0,true,true);
    }
    v3 top=vadd(p,V(0,.411f,0));
    cyl(SB_METAL,top,vadd(top,V(0,.012f,0)),.56f,18,rim,true);
    for (int i=0;i<6;i++) {
      float angle=PI_F*i/3;
      v3 v=V(cw_cos(angle),0,cw_sin(angle));
      wbox(SB_METAL,vmad(vadd(top,V(0,.016f,0)),v,.28f),-angle,V(.17f,.006f,.047f),blue,0,true,true);
    }
  }
}

/* Dress only freestanding rails. The stairs have linked sections and
 * their feet meet individual steps. Keep all hardware below the grind. */
static void rail_mounts(const park *k) {
  static const float iron[]={.23f,.27f,.31f}, zinc[]={.68f,.72f,.74f};
  for (int i=0;i<k->ne;i++) {
    const pedge *e=&k->e[i];
    if (e->kind!=EDGE_RAIL || e->prev>=0 || e->next>=0) continue;
    for (int j=0;j<k->nrest;j++) {
      if (k->rest_piece[j]!=e->piece) continue;
      v3 foot=k->rest[j];
      wbox(SB_METAL,foot,0,V(.087f,.018f,.14f),iron,0,true,false);
      cyl(SB_METAL,vadd(foot,V(0,.017f,0)),vadd(foot,V(0,.076f,0)),.042f,8,zinc,true);
      for (int s=-1;s<=1;s+=2)
        wbox(SB_METAL,vadd(foot,V(0,.024f,.098f*s)),0,V(.016f,.007f,.016f),zinc,0,true,false);
    }
    for (int s=-1;s<=1;s+=2) {
      v3 end=vadd(s<0 ? e->a : e->b,V(0,-.03f,0));
      cyl(SB_METAL,vmad(end,e->t,-s*.075f),vmad(end,e->t,s*.004f),.031f,8,zinc,true);
    }
  }
}

/* A broken chevron reads from either a high trick camera or a low
 * chase camera. Only the overlap of the two bars gets lateral cues. */
static void roof_arrow(float x,float z,float y,float size,bool right,const float tint[3]) {
  mesh_build *b=&SB[SB_PAINT];
  t3_color c=lin(tint[0],tint[1],tint[2]);
  for (int side=-1;side<=1;side+=2) {
    int a=b->nv;
    for (int j=0;j<4;j++) {
      float v=(j<2 ? .04f : .5f)*side;
      float u=(j==1 || j==2 ? .24f : -.02f)-.64f*fabsf(v);
      float px=x+size*(right ? -v : u), pz=z+size*(right ? u : v);
      int t=mb_vert(b,V(px,y,pz),V(0,1,0),px*.5f,pz*.5f);
      mb_color(b,t,c.r,c.g,c.b);
    }
    if (side<0) mb_quad(b,a,a+1,a+2,a+3);
    else mb_quad(b,a,a+3,a+2,a+1);
  }
}

/* Stencilled sunset on the tar. Separate strips expose the seams
 * between the warm disc and its reflection. The same motif fits inside
 * the existing landing circle two roofs down. */
static void roof_sunset(float x,float z,float y,float r) {
  static const float bands[][3]={
    {.11f,.43f,.48f},{.12f,.55f,.60f},{.17f,.66f,.66f},{.42f,.77f,.72f},
    {.94f,.33f,.19f},{.99f,.47f,.18f},{1,.64f,.24f},{1,.76f,.34f}
  };
  mesh_build *b=&SB[SB_PAINT];
  for (int i=0;i<8;i++) {
    t3_color c=lin(bands[i][0],bands[i][1],bands[i][2]);
    float lo=-1+i*.25f+(i<4 ? .085f-.012f*i : .025f);
    float hi=-.75f+i*.25f-.016f;
    int a=b->nv;
    for (int j=0;j<=5;j++) {
      float h=lo+(hi-lo)*j*.2f;
      float w=sqrtf(1-h*h);
      for (int side=-1;side<=1;side+=2) {
        float px=x+r*h,pz=z+side*r*w;
        int v=mb_vert(b,V(px,y,pz),V(0,1,0),px*.5f,pz*.5f);
        mb_color(b,v,c.r,c.g,c.b);
      }
      if (j) { mb_quad(b,a,a+1,a+3,a+2); a+=2; }
    }
  }
  for (int side=-1;side<=1;side+=2)
    for (int i=0;i<4;i++) {
      float near=z+side*r*1.06f, far=z+side*r*(1.68f+.14f*i);
      float h=x+r*(.24f*i-.38f);
      flat(SB_PAINT,h,fminf(near,far),h+.105f*r,fmaxf(near,far),y,bands[2+i]);
    }
}

static void roof_transfer(void) {
  static const float gold[]={1,.68f,.13f}, red[]={.87f,.21f,.12f},
                     chalk[]={.83f,.80f,.67f}, petrol[]={.085f,.34f,.38f};
  /* The gold stripe picks up again across the open alley. */
  for (int i=0;i<2;i++) {
    float a=i ? -15.15f : -37, b=i ? -3 : -20.85f, y=i ? 8.008f : 10.008f;
    flat(SB_PAINT,a,-3.19f,b,-2.98f,y,gold);
    flat(SB_PAINT,a,-2.89f,b,-2.83f,y,chalk);
    for (float x=a+.35f;x<b-.2f;x+=1)
      flat(SB_PAINT,x-.085f,-4.68f,x+.085f,-4.45f,y,gold);
  }
  for (int i=0;i<ROOF_MARKS;i++) {
    roof_arrow(roof_switch_x(i),-5.05f,10.013f,1.33f,true,gold);
    roof_arrow(roof_launch_x(i),-3.91f,10.009f,1.19f,false,chalk);
    roof_arrow(3.8f+1.55f*i,0,8.009f,2.68f,false,gold);
  }
  for (int side=-1;side<=1;side+=2) {
    float z=-6+side*.68f;
    flat(SB_PAINT,-46,z-.074f,-37.1f,z+.074f,10.008f,red);
    /* Contrasting bands on the run-up frame the launch ramp. */
    z=side*1.79f;
    flat(SB_PAINT,-1,z-.22f,11,z+.22f,8.008f,petrol);
    flat(SB_PAINT,-1,z-.055f,11,z+.055f,8.014f,chalk);
  }
}

static void set_roofs(cw_node parent) {
  roof_transfer();
  roof_sunset(-29.4f,4.3f,10.008f,3.14f);
  roof_sunset(31,-4,6.008f,1.91f);
  skytrain(9,-39,0,10,10.8f);
  skytrain(90,0,PI_F*.5f,5,8.6f);
  tower_crane(85,39,41,PI_F-.42f);
  tower_crane(-69,-29,34,-.17f);
  tower_crane(66,-42.9f,38,-.26f);
  condenser(-36,7,0,3);
  condenser(-26,-8,PI_F*.5f,2);
  city(14, 40, 12, 330, 20, 80, true, true);
  static const float tint[3] = { 0.5f, 0.52f, 0.66f };
  skyline(parent, 190, tint);
  static const float amber[] = { .93f,.64f,.21f };
  /* Clearance markings around the roof rail and fan housings. */
  static const float ivory[] = { .84f,.82f,.66f };
  for (int s=-1; s<=1; s+=2) {
    float z = -6+s*.94f;
    flat(SB_PAINT,-46.8f,z-.057f,s>0 ? -37.1f : -29.2f,z+.057f,10.005f,ivory);
    for (int i=0; i<=8; i++) {
      float x = -46+2*i;
      if (s>0 && x>-37) continue;
      flat(SB_PAINT,x-.12f,z+.15f*s-.09f,x+.12f,z+.15f*s+.09f,10.005f,amber);
    }
  }
  for (int i=0; i<2; i++) {
    float x = i ? -26 : -36, z = i ? -8 : 7, w = i ? 1.24f : 3.55f, d = i ? 2.55f : 1.24f;
    for (int s=-1; s<=1; s+=2) {
      flat(SB_PAINT,x-w+.05f,z+d*s-.05f,x+w-.05f,z+d*s+.05f,10.005f,amber);
      flat(SB_PAINT,x+w*s-.05f,z-d,x+w*s+.05f,z+d,10.005f,amber);
    }
  }
  /* Short bars along each roof edge, clear of the take-off ramp. */
  static const float edges[][2] = { {-20,10}, {-16,8}, {12,8}, {19.5f,6}, {44,6}, {50,4} };
  for (int i=0; i<6; i++) {
    float x = edges[i][0], dir = (i&1) ? 1 : -1, y = edges[i][1]+.006f;
    for (int z=-12; z<=12; z++) {
      if (i==2 && abs(z)<=3) continue;
      float t = x + dir*.5f;
      flat(SB_PAINT,t-.31f,z-.26f,t+.31f,z+.26f,y,amber);
    }
  }
}

/* A mill reservoir in the gap between the two eastern drying sheds.
 * Keep the legs splayed and the frame open against the distant ridge. */
static void yard_tank(float x, float z) {
  static const float spruce[] = {.10f,.37f,.35f}, iron[] = {.21f,.24f,.25f},
                     red[] = {.78f,.24f,.11f}, oak[] = {.48f,.32f,.21f};
  for (int i=0;i<4;i++) {
    float a=(i<2 ? 1 : -1), b=(i==0 || i==3 ? 1 : -1);
    v3 foot=V(x+a*4,0,z+b*4), top=V(x+a*2.9f,13,z+b*2.9f);
    wbox(SB_CONC,foot,0,V(.63f,1,.63f),OFFWHITE,0,true,false);
    cyl(SB_WOOD,foot,top,.47f,6,oak,true);
    for (int j=0;j<2;j++) {
      v3 low=vmad(foot,vsub(top,foot),.09f+j*.44f);
      v3 high=vmad(foot,vsub(top,foot),.53f+j*.44f);
      v3 other=V(x+(high.z-z),high.y,z-(high.x-x));
      cyl(SB_WOOD,high,other,.22f,5,oak,false);
      cyl(SB_METAL,low,other,.095f,4,iron,false);
      cyl(SB_METAL,V(x+(low.z-z),low.y,z-(low.x-x)),high,.095f,4,iron,false);
    }
  }
  cyl(SB_METAL,V(x,0,z),V(x,13,z),.42f,8,iron,false);
  cyl(SB_METAL,V(x,12.65f,z),V(x,13,z),5,24,iron,true);
  cyl(SB_PAINT,V(x,13,z),V(x,20,z),4.34f,24,spruce,false);
  for (int i=0;i<6;i++) {
    float y=13.24f+1.27f*i;
    cyl(SB_METAL,V(x,y,z),V(x,y+.13f,z),4.40f,24,iron,false);
  }
  cyl(SB_PAINT,V(x,15.56f,z),V(x,17.33f,z),4.37f,24,OFFWHITE,false);
  cyl(SB_PAINT,V(x,16.08f,z),V(x,16.81f,z),4.38f,24,red,false);
  cone(SB_CORR,V(x,20,z),4.83f,2.3f,24,red,red);
  cyl(SB_METAL,V(x,22,z),V(x,22.8f,z),.36f,8,iron,true);
  for (int i=0;i<16;i++) {
    float a=i*PI_F/8, sn,cs,tn,ct;
    cw_sincos(a,&sn,&cs);
    cw_sincos(a+PI_F/8,&tn,&ct);
    v3 p=V(x+4.89f*cs,14.1f,z+4.89f*sn);
    cyl(SB_METAL,p,V(p.x,13,p.z),.051f,4,iron,false);
    cyl(SB_METAL,p,V(x+4.89f*ct,p.y,z+4.89f*tn),.057f,4,iron,false);
  }
}

static void yard_shed(float z) {
  static const float rafters[] = {.38f,.23f,.13f}, fascia[] = {.69f,.23f,.12f};
  for (int i=-1;i<=1;i++) {
    float p=z+8*i;
    for (int s=-1;s<=1;s+=2) {
      float x=54+s*4.6f;
      wbox(SB_WOOD,V(x,3,p),0,V(.22f,3.1f,.22f),rafters,0,true,false);
      cyl(SB_WOOD,V(x,4,p),V(x,5.9f,p+(i==1?-2:2)),.18f,4,rafters,false);
      cyl(SB_WOOD,V(x,6,p),V(54,7.9f,p),.22f,4,rafters,false);
    }
    wbox(SB_WOOD,V(54,5.88f,p),0,V(5,.2f,.19f),rafters,0,true,true);
  }
  for (int i=-1;i<=1;i+=2) {
    float bay=z+i*4;
    wbox(SB_METAL,V(49,5.42f,bay),0,V(.38f,.13f,1.66f),DARK,0,true,true);
    wbox(SB_GLOW,V(48.95f,5.22f,bay),0,V(.35f,.09f,1.52f),(float[]){1,.74f,.37f},0,false,true);
    for (int j=0;j<(i==1 ? 3 : 2);j++) {
      float y=.89f+j*1.48f;
      wbox(SB_LUMBER,V(51.8f,y,bay),0,V(1.9f,.66f,3.17f),(float[]){.92f,.72f,.49f},j,true,true);
      for (int k=-1;k<=1;k+=2) {
        wbox(SB_WOOD,V(51.8f,y-.74f,bay+k*2),0,V(1.96f,.08f,.12f),rafters,0,true,false);
        wbox(SB_METAL,V(49.87f,y,bay+k*1.62f),0,V(.05f,.66f,.063f),DARK,0,true,false);
      }
    }
  }
  for (int s=-1;s<=1;s+=2) {
    wbox(SB_PAINT,V(54+s*5.6f,5.68f,z),0,V(.12f,.22f,9.5f),fascia,0,true,true);
    mesh_build *b=&SB[SB_CORR];
    v3 n=vnorm(V(.4f*s,1,0));
    int v[4];
    for (int i=0;i<4;i++) {
      int edge=i==1 || i==2;
      v[i]=mb_vert(b,V(54+edge*s*5.7f,8-edge*2.28f,z+(i<2?-9.5f:9.5f)),n,edge*3,i<2?0:9.5f);
      mb_color(b,v[i],.24f,.30f,.33f);
    }
    if (s>0) mb_quad(b,v[0],v[3],v[2],v[1]);
    else mb_quad(b,v[0],v[1],v[2],v[3]);
  }
}

/* Stencilled fir inside the mill stamp. Use world UVs throughout so
 * scuffs run uninterrupted over the three tiers of the tree. */
static void yard_paint(void) {
  static const float amber[] = {.94f,.58f,.13f}, ivory[] = {.94f,.84f,.61f}, green[] = {.09f,.33f,.3f};
  sun_band(0,-4,3.28f,.41f,80,0,lin(.09f,.33f,.30f));
  sun_band(0,-4,3.77f,.11f,80,0,lin(.94f,.84f,.61f));
  sun_band(0,-4,4,.55f,80,4,lin(.94f,.58f,.13f));
  mesh_build *b=&SB[SB_PAINT];
  for (int i=0;i<3;i++) {
    float z=-6.91f+i*1.19f, w=1.23f+i*.53f;
    t3_color c=i==0 ? lin(.94f,.58f,.13f) : i==1 ? lin(.94f,.84f,.61f) : lin(.09f,.33f,.3f);
    for (int s=-1;s<=1;s+=2) {
      v3 p[4]={V(0,.004f,z), V(s*w,.004f,z+1.97f), V(s*.79f,.004f,z+1.97f), V(0,.004f,z+1.01f)};
      int v[4];
      for (int j=0;j<4;j++) {
        v[j]=mb_vert(b,p[j],V(0,1,0),p[j].x/TU[SB_PAINT],p[j].z/TU[SB_PAINT]);
        mb_color(b,v[j],c.r,c.g,c.b);
      }
      if (s>0) mb_quad(b,v[0],v[3],v[2],v[1]);
      else mb_quad(b,v[0],v[1],v[2],v[3]);
    }
  }
  flat(SB_PAINT,-.3f,-2.96f,.3f,-1.22f,.004f,green);
  for (int s=-1;s<=1;s+=2) {
    float x=s*5.6f;
    flat(SB_PAINT,x-.13f,-36,x+.13f,22,.004f,amber);
    for (int j=-8;j<=5;j++)
      flat(SB_PAINT,x-s*.49f-.055f,4*j-1.3f,x-s*.49f+.055f,4*j+.65f,.004f,ivory);
    for (int i=0;i<2;i++) {
      float z=i ? 17 : -12.86f;
      float width=i ? 4.6f : 5.6f;
      x=18+width*s;
      flat(SB_PAINT,x-.17f,z-8,x+.17f,z+8,.004f,green);
      for (int j=-7;j<=7;j++)
        flat(SB_PAINT,x+s*.52f-.29f,z+j-.09f,x+s*.52f+.29f,z+j+.09f,.004f,amber);
    }
  }
}

static void set_barn(cw_node parent) {
  yard_paint();
  yard_tank(54,24);
  yard_shed(-32);
  yard_shed(0);
  /* stacks of boards in rows, log piles, a sawmill shed and its office */
  for (int row = 0; row < 3; row++)
    for (int i = 0; i < 6; i++) {
      float x = G_HI.x + 14 + (float)row * 11, z = -48 + (float)i * 16;
      if (!row && (i==1 || i==3)) x-=9; /* in front of the central shed posts */
      lumber_stack(x, z, PI_F * 0.5f * (float)(row & 1), rr(5, 7), rr(2.4f, 3.2f), rr(1.4f, 2.6f));
    }
  for (int i = 0; i < 8; i++) {
    float x = G_LO.x + 6 + (float)i * 10, z = G_HI.z + 16;
    lumber_stack(x, z, 0, rr(5, 7), rr(2.4f, 3), rr(1.2f, 2.4f));
  }
  static const float logc[3] = { 0.55f, 0.4f, 0.28f };
  for (int pile = 0; pile < 3; pile++) {
    float px = G_LO.x - 20, pz = -30 + (float)pile * 28;
    for (int layer = 0; layer < 4; layer++)
      for (int i = 0; i < 6 - layer; i++) {
        float y = 0.35f + (float)layer * 0.6f, z = pz - 2.0f + (float)i * 0.72f + (float)layer * 0.36f;
        cyl(SB_WOOD, V(px - 4, y, z), V(px + 4, y, z), 0.34f, 8, logc, true);
      }
  }
  /* the sawmill: a long shed of corrugated sheet on a concrete plinth, a pitched roof, big doors */
  static const float shed[3] = { 0.62f, 0.72f, 0.82f }, roofc[3] = { 0.63f, 0.32f, 0.24f }, door[3] = { 0.9f, 0.85f, 0.7f };
  float sz = G_LO.z - 34;
  wbox(SB_CONC, V(0, 0.3f, sz), 0, V(36, 0.3f, 13), OFFWHITE, 0, true, false);
  wbox(SB_CORR, V(0, 4.6f, sz), 0, V(35, 4.0f, 12), shed, 0, false, false);
  for (int sd = -1; sd <= 1; sd += 2) {
    /* the roof's two slopes */
    mesh_build *b = &SB[SB_CORR];
    t3_color l = lin(roofc[0], roofc[1], roofc[2]);
    v3 n = vnorm(V(0, 1, (float)sd * 0.5f));
    int v[4] = { mb_vert(b, V(-36, 8.6f, sz + (float)sd * 13), n, -18, 0), mb_vert(b, V(36, 8.6f, sz + (float)sd * 13), n, 18, 0), mb_vert(b, V(36, 13.6f, sz), n, 18, 5),
                 mb_vert(b, V(-36, 13.6f, sz), n, -18, 5) };
    for (int k = 0; k < 4; k++) mb_color(b, v[k], l.r, l.g, l.b);
    if (sd > 0) mb_quad(b, v[0], v[1], v[2], v[3]);
    else mb_quad(b, v[0], v[3], v[2], v[1]);
  }
  /* Dark door reveals and a continuous band of clerestory glazing
   * break up the sunlit sheet-metal frontage. */
  static const float frame[3] = {.19f,.21f,.24f}, glass[3] = {.49f,.70f,.81f};
  float front = sz+12;
  wbox(SB_PAINT,V(0,8.53f,front+.54f),0,V(36,.18f,.52f),frame,0,true,true);
  for (int i=-9; i<=9; i++) {
    float x = i*3.59f;
    wbox(SB_PAINT,V(x,7.44f,front+.06f),0,V(1.74f,.81f,.09f),frame,0,true,true);
    wbox(SB_CURTAIN,V(x,7.44f,front+.17f),0,V(1.6f,.67f,.04f),glass,0,true,true);
  }
  /* Raised ridge monitor. The fascia masks where the curb meets the
   * roof, with alternating panes of clear and smoke-stained glass. */
  static const float slate[] = {.27f,.34f,.39f}, ash[] = {.61f,.65f,.63f};
  static const float cream[] = {.79f,.76f,.66f}, ochre[] = {.77f,.47f,.16f};
  wbox(SB_CORR,V(4,13.52f,sz),0,V(15,1.66f,3.4f),slate,0,false,false);
  wbox(SB_CORR,V(4,15.28f,sz),0,V(15.54f,.15f,3.96f),roofc,0,true,true);
  for (int i=-5; i<=5; i++) {
    float x = 4+2.68f*i;
    wbox(SB_CURTAIN,V(x,14.14f,sz+3.46f),0,V(1.25f,.77f,.09f),i%3 ? glass : ash,0,true,false);
    wbox(SB_PAINT,V(x,14.14f,sz+3.57f),0,V(.04f,.78f,.045f),frame,0,true,false);
  }
  for (int i=-1; i<=1; i++) {
    float x = i*18;
    wbox(SB_PAINT,V(x,3.4f,front+.1f),0,V(3.85f,3,.17f),frame,0,true,false);
    wbox(SB_CORR,V(x,6.4f,front+1),0,V(4.1f,.15f,1.08f),roofc,0,true,true);
    /* Sectional doors. The west shutter stops above the timber waiting
     * on the dock. Keep a dark reveal behind it even in morning sun. */
    for (int panel=(i==-1 ? 4 : 0); panel<7; panel++) {
      float y = .86f+.8f*panel;
      wbox(SB_CORR,V(x,y,front+.35f),0,V(3.5f,.367f,.06f),
           panel==0 ? slate : panel==1 ? ochre : i==1 ? ash : cream,0,true,true);
    }
    if (i==-1) {
      static const float dark[] = {.066f,.077f,.093f};
      wbox(SB_PAINT,V(x,2,front+.3f),0,V(3.52f,1.64f,.03f),dark,0,false,false);
      wbox(SB_CONC,V(x,.41f,front+1.7f),0,V(3.85f,.3f,1.7f),slate,0,true,false);
      wbox(SB_GLOW,V(x,3.4f,front+.35f),0,V(1.44f,.06f,.04f),cream,0,true,false);
      for (int j=0; j<3; j++) {
        float bx=x-.69f+.22f*j, y=1.05f+.69f*j;
        wbox(SB_LUMBER,V(bx,y,front+1.53f),0,V(2.42f,.31f,.94f),cream,j,true,false);
        for (int side=-1; side<=1; side+=2)
          wbox(SB_PAINT,V(bx+side*1.62f,y,front+1.53f),0,V(.055f,.32f,.97f),frame,0,true,false);
      }
    }
    for (int side=-1; side<=1; side+=2) {
      float jamb=x+3.74f*side;
      for (int j=0; j<3; j++)
        wbox(SB_CURTAIN,V(x+(.54f+j*1.08f)*side,4.86f,front+.44f),0,V(.485f,.30f,.04f),glass,0,true,true);
      wbox(SB_METAL,V(jamb,3.4f,front+.35f),0,V(.12f,2.94f,.16f),slate,0,true,false);
      cyl(SB_PAINT,V(jamb,4.91f,front+.4f),V(jamb,6.3f,front+1.9f),.095f,5,frame,false);
      float post=x+side*4.15f;
      cyl(SB_PAINT,V(post,.45f,front+1.32f),V(post,2,front+1.32f),.17f,6,ochre,true);
      cyl(SB_PAINT,V(post,1.5f,front+1.32f),V(post,1.74f,front+1.32f),.18f,6,frame,false);
    }
  }
  /* Dust collectors, return ducts and running lights on the saw line. */
  static const float zinc[] = {.51f,.56f,.57f}, lamp[] = {1,.72f,.32f};
  for (int i=0; i<3; i++) {
    float x = -29+i*6, y = i==1 ? 21 : 18, z = sz+1;
    cyl(SB_METAL,V(x,10,z),V(x,y,z),2.16f,12,zinc,false);
    cone(SB_METAL,V(x,y,z),2.34f,1.28f,12,frame,zinc);
    for (int j=0; j<3; j++) {
      float h = y-.46f-2.1f*j;
      cyl(SB_METAL,V(x,h,z),V(x,h+.18f,z),2.24f,12,frame,false);
    }
    cyl(SB_METAL,V(x,y-1,z),V(x,y-1,z+6),.57f,8,zinc,true);
    cyl(SB_METAL,V(x,y-.94f,z+5.64f),V(x+4,10,z+5.64f),.52f,8,zinc,false);
  }
  for (int i=-3; i<=3; i+=2) {
    float x = i*9;
    wbox(SB_PAINT,V(x,3.53f,front+.16f),0,V(2.6f,1.65f,.2f),frame,0,true,false);
    for (int j=0; j<5; j++)
      wbox(SB_METAL,V(x,2.41f+j*.56f,front+.44f),0,V(2.37f,.11f,.18f),zinc,0,true,false);
    for (int j=-1; j<=1; j+=2)
      cyl(SB_METAL,V(x+3.41f*j,.5f,front+.5f),V(x+3.41f*j,8.4f,front+.5f),.18f,6,frame,false);
    wbox(SB_GLOW,V(x,5.72f,front+.41f),0,V(1.51f,.13f,.16f),lamp,0,false,false);
  }
  for (int i=0; i<2; i++) {
    float x = 22+4*i, h = 20+5*i;
    cyl(SB_METAL,V(x,10,sz),V(x,h,sz),1,12,zinc,true);
    cyl(SB_METAL,V(x,h,sz),V(x,h+.26f,sz),1.14f,12,slate,true);
    for (int j=0; j<2; j++)
      cyl(SB_METAL,V(x,14+j*2,sz),V(x,14.23f+j*2,sz),1.09f,12,frame,true);
    for (int k=0; k<2; k++)
      cyl(SB_PAINT,V(x,h-1-2*k,sz),V(x,h-2*k,sz),1.04f,12,door,false);
  }
  /* Shared inspection deck and guard rail around the two stacks. */
  wbox(SB_METAL,V(24,17.16f,sz),0,V(4.16f,.17f,1.86f),slate,0,true,true);
  for (int side=-1; side<=1; side+=2) {
    float z=sz+side*1.76f;
    wbox(SB_PAINT,V(24,18.44f,z),0,V(4.06f,.062f,.062f),ochre,0,true,true);
    wbox(SB_PAINT,V(24+side*4,18.44f,sz),0,V(.062f,.062f,1.72f),ochre,0,true,true);
    for (int j=-2; j<=2; j++)
      wbox(SB_PAINT,V(24+2*j,17.86f,z),0,V(.056f,.56f,.056f),ochre,0,false,false);
  }
  /* The mill's sorting line runs past the loading doors. Portal frames,
   * hoist and trolley rails put a second silhouette in front of the shed. */

  for (int i=-1; i<=1; i++) {
    float x = i*24;
    for (int j=0; j<2; j++) {
      float z = front+5+j*6;
      wbox(SB_METAL,V(x,4.6f,z),0,V(.24f,4.72f,.24f),ochre,0,true,false);
      wbox(SB_CONC,V(x,.42f,z),0,V(.66f,.53f,.66f),frame,0,true,false);
      cyl(SB_METAL,V(x,7,z),V(x,9,z+(j ? -2 : 2)),.15f,6,ochre,false);
    }
    wbox(SB_METAL,V(x,9.16f,front+8),0,V(.35f,.2f,3.6f),ochre,0,true,true);
  }
  for (int j=0; j<2; j++) {
    float z = front+5+j*6;
    wbox(SB_METAL,V(0,9.7f,z),0,V(27,.39f,.22f),ochre,0,true,true);
    wbox(SB_METAL,V(0,10.12f,z),0,V(27,.06f,.33f),frame,0,true,true);
  }
  /* Flange and web stiffeners on the near face of the travelling crane. */
  wbox(SB_METAL,V(0,9.32f,front+11),0,V(27,.07f,.33f),slate,0,true,true);
  for (int j=-13; j<=13; j++)
    wbox(SB_METAL,V(2*j,9.72f,front+11.25f),0,V(.053f,.34f,.064f),ochre,0,true,false);
  wbox(SB_METAL,V(-9,10.5f,front+8),0,V(1.55f,.33f,3.46f),frame,0,true,true);
  for (int j=-1; j<=1; j+=2)
    cyl(SB_METAL,V(-9+j*.7f,10.2f,front+8),V(-9+j*.7f,6.1f,front+8),.054f,5,frame,false);
  wbox(SB_METAL,V(-9,6.13f,front+8),0,V(1.1f,.31f,.3f),ochre,0,true,true);
  /* gables */
  for (int e = -1; e <= 1; e += 2) {
    mesh_build *b = &SB[SB_CORR];
    t3_color l = lin(shed[0], shed[1], shed[2]);
    v3 n = V((float)e, 0, 0);
    int v[3] = { mb_vert(b, V(35.0f * (float)e, 8.6f, sz - 12), n, 0, 0), mb_vert(b, V(35.0f * (float)e, 8.6f, sz + 12), n, 12, 0), mb_vert(b, V(35.0f * (float)e, 13.6f, sz), n, 6, 2.5f) };
    for (int k = 0; k < 3; k++) mb_color(b, v[k], l.r, l.g, l.b);
    if (e > 0) mb_tri(b, v[0], v[2], v[1]);
    else mb_tri(b, v[0], v[1], v[2]);
  }
  building(G_LO.x - 18, G_LO.z - 18, PI_F * 0.5f, 10, 8, 6, 0, PASTEL[5], false, 4);
  /* trucks */
  for (int i = 0; i < 4; i++) car(G_HI.x + 50, -30 + (float)i * 9, 0, CARS[(i * 3) % 10], true);
  /* the forest on the hills */
  static float xz[2 * 3200];
  RNG = 777;
  /* The closest cloud bank crosses the hills at 296 m from each
   * camera. Place the forest on the near ridges only, clear of the sky
   * even from the downhill end of the yard. */
  int n = scatter(xz, 3200, 1730, 139, 228, 260, NULL);
  forest(parent, pine_geo(), xz, n, 41, 1.31f, false);
  static float near[2 * 200];
  int m = 0;
  for (int i = 0; i < 200 && m < 200; i++) {
    float a = rr(0, 6.28f), r = rr(95, 136);
    float x = (G_LO.x + G_HI.x) * 0.5f + cw_cos(a) * r, z = (G_LO.z + G_HI.z) * 0.5f + cw_sin(a) * r;
    if (z < G_LO.z - 10 && fabsf(x) < 45) continue;
    near[m * 2] = x, near[m * 2 + 1] = z, m++;
  }
  forest(parent, pine_geo(), near, m, 42, 1.3f, true);
}

/* ── the moods ───────────────────────────────────────────────────────── */
static const scenery_mood MOODS[PARK_COUNT] = {
  /* Sunnyside: golden hour, the sea a deep teal */
  { .time = 16.8f, .north = 210, .sun_energy = 4.95f, .sky_energy = 1.6f, .mie = 0.55f, .rayleigh = 1.1f, .exposure = -.44f, .hemi = 1.23f, .lm_gain = .32f,
    .zenith = { 0.045f, 0.392f, 0.76f }, .horizon = { 1.f, 0.685f, 0.38f }, .cloud = { 1.0f, 0.86f, 0.72f }, .fog = { 0.78f, 0.76f, 0.73f }, .fog_density = 0.0028f,
    .ground_near = { 0.56f, 0.59f, 0.36f }, .ground_far = { 0.55f, 0.51f, 0.31f }, .rock = { 0.66f, 0.56f, 0.46f }, .water = { 0.04f, 0.42f, 0.55f },
    .shadow_soft = 0.0f, .glow = 1.4f },
  /* Civic Plaza: a bright hazy morning */
  { .time = 8.4f, .north = 159, .sun_energy = 6.6f, .sky_energy = 1.95f, .mie = 0.6f, .rayleigh = 1.2f, .exposure = .51f, .hemi = 0.21f, .lm_gain = 0.29f,
    .zenith = { 0.09f, 0.34f, 0.68f }, .horizon = { 1.0f, .82f, .66f }, .cloud = { 1.0f, .89f, .75f }, .fog = { 0.58f, 0.66f, 0.81f }, .fog_density = 0.0021f,
    .ground_near = { 0.45f, 0.62f, 0.32f }, .ground_far = { 0.5f, 0.58f, 0.42f }, .rock = { 0.6f, 0.58f, 0.55f }, .water = { 0.1f, 0.3f, 0.4f },
    .shadow_soft = 1.0f, .glow = 1.2f },
  /* Big Sky: a late afternoon in red rock country */
  { .time = 17.55f, .north = 278, .sun_energy = 7.4f, .sky_energy = 1.9f, .mie = 0.48f, .rayleigh = 1.4f, .exposure = 0.02f, .hemi = 0.27f, .lm_gain = 0.64f,
    .zenith = { 0.045f, 0.28f, 0.65f }, .horizon = { 1.0f, 0.58f, 0.32f }, .cloud = { 1.0f, 0.65f, 0.46f }, .fog = { 0.84f, 0.54f, 0.53f }, .fog_density = 0.0026f,
    .ground_near = { 0.80f, 0.52f, 0.32f }, .ground_far = { 0.74f, 0.39f, 0.27f }, .rock = { 0.8f, 0.5f, 0.34f }, .water = { 0.1f, 0.3f, 0.4f },
    .shadow_soft = 0.0f, .glow = 1.2f },
  /* Rooftops: sunset, the windows and the signs coming on */
  { .time = 18.34f, .north = 154, .sun_energy = 2.35f, .sky_energy = 2.15f, .mie = 0.7f, .rayleigh = 1.3f, .exposure = 1.99f, .hemi = 0.64f, .lm_gain = 1.16f,
    .zenith = { 0.057f, 0.20f, 0.53f }, .horizon = { 1.0f, 0.65f, 0.39f }, .cloud = { .91f, 0.42f, 0.32f }, .fog = { 0.82f, 0.51f, 0.56f }, .fog_density = 0.00285f,
    .ground_near = { 0.4f, 0.5f, 0.3f }, .ground_far = { 0.45f, 0.45f, 0.4f }, .rock = { 0.5f, 0.45f, 0.42f }, .water = { 0.1f, 0.3f, 0.4f },
    .shadow_soft = 0.0f, .glow = 1.85f, .windows_lit = .39f },
  /* Timber Yard: early morning, gold light through cool air */
  { .time = 8.1f, .north = 300, .sun_energy = 6.15f, .sky_energy = 1.38f, .mie = 0.6f, .rayleigh = 1.2f, .exposure = -0.57f, .hemi = 0.07f, .lm_gain = 0.56f,
    .zenith = { 0.25f, 0.49f, 0.86f }, .horizon = { 1, 0.9f, 0.73f }, .cloud = { 1.0f, 0.92f, 0.82f }, .fog = { 0.52f, 0.66f, 0.84f }, .fog_density = 0.0047f,
    .ground_near = { 0.32f, 0.43f, 0.24f }, .ground_far = { 0.22f, 0.35f, 0.24f }, .rock = { 0.56f, 0.56f, 0.6f }, .water = { 0.1f, 0.3f, 0.4f },
    .shadow_soft = 0.0f, .glow = 1.2f },
};
const scenery_mood *scenery_mood_of(int park) { return &MOODS[park % PARK_COUNT]; }

void scenery_build(cw_node parent, const park *k, int park_index) {
  G_PARK = park_index % PARK_COUNT;
  MOOD = &MOODS[G_PARK];
  /* the fence round each park (park.c's kit_fence in parks.c): the setting starts at it */
  static const float FENCE[PARK_COUNT][4] = { { -42, -42, SEAWALL_X, 42 }, { -42, -42, 42, 42 }, { -30, -80, 40, 70 }, { -64, -34, 84, 34 }, { -40, -40, 40, 40 } };
  G_LO = V(FENCE[G_PARK][0], 0, FENCE[G_PARK][1]), G_HI = V(FENCE[G_PARK][2], 0, FENCE[G_PARK][3]);
  static const ground_fn GFS[PARK_COUNT] = { { 140, 60, 140, 500 }, { 420, 25, 60, 700 }, { 60, 40, 320, 450 }, { 380, 25, 60, 700 }, { 70, 120, 380, 500 } };
  GF = GFS[G_PARK];
  RNG = 12345u + (uint32_t)G_PARK * 7919u;
  memset(&audience,0,sizeof audience);
  memset(SB, 0, sizeof SB);
  rail_mounts(k);
  t3_material *gm[3];
  gm[0] = tex_mat(TEX_GROUND, 1, 0, 1.0f, true);
  gm[1] = tex_mat(G_PARK == PARK_MEGA ? TEX_SANDSTONE : TEX_SAND, 1, 0, 0.8f, true);
  gm[2] = tex_mat(MAT_ASPHALT, 1, 0, 1.0f, true);
  build_ground(parent, gm);
  for (int i = 0; i < 3; i++) t3_release(gm[i]);
  switch (G_PARK) {
  case PARK_SUNNY: set_sunny(parent); sea(parent, G_HI.x + 50, G_HI.x + 54); break;
  case PARK_PLAZA: set_plaza(parent); break;
  case PARK_MEGA: set_mega(); break;
  case PARK_ROOFS: set_roofs(parent); break;
  default: set_barn(parent); break;
  }
  for (int s = 0; s < SB_COUNT; s++) {
    if (!SB[s].nv) { mb_free(&SB[s]); continue; }
    t3_geometry *g = mb_finish(&SB[s]);
    t3_material *m = sb_material(s);
    t3_mesh *me = t3_mesh_new(g, m);
    /* no scenery in the sun's map: it lies outside the park the map covers, and a town in the shadow pass costs more than it shows */
    me->base.cast_shadow = false;
    me->base.receive_shadow = (G_PARK == PARK_MEGA || G_PARK == PARK_ROOFS || G_PARK == PARK_SUNNY || G_PARK == PARK_BARN) && s == SB_PAINT; /* painted approaches */
    cw_node n = cw_node_new("Node3D", "Scenery");
    cw_node_add_child(parent, n);
    cw_node3d_set_object(n, &me->base);
    t3_release(me), t3_release(g), t3_release(m);
  }
  if (G_PARK==PARK_MEGA) build_audience(parent);
}
