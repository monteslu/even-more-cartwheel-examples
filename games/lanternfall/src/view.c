/* lanternfall: drawing the world (view.h). Canvas layers, back to front:
 *   sky          a bright hazy gradient, then three parallax depths of the region's own shapes (screen space, unlit)
 *   drop         a hole through a floor falls away into the dark: dusk, mist, hanging roots (unlit)
 *   wall         the room's back wall (lit: the lamps and the hero's lantern shade its relief), and a cave's shade
 *                under every rock ceiling (the depths behind recede under the rock)
 *   tiles        rock, its bright walkable lip, ledges, thorns, props, lamps (lit, normal-mapped)
 *   actors       the hero (a skeleton of shapes, animated in code), enemies, wardens (lit)
 *   fx           glows, particles, shots, the lantern's halo (additive, unlit)
 *   water        pools and flooded halls over everything they cover
 *   frame        dark silhouettes nearer than the playfield at the room's sides and ceiling (unlit, sliding faster)
 *   front        the distortion layer: shockwaves
 * Mood comes from colour: every region is mid-key under a bright ambient, the lamps add warmth or chill. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "cartwheel/debug.h"
#include "creatures.h"
#include "scenery.h"
#include "view.h"

#include "cartwheel/profile.h"
#include "cartwheel/debug.h"

cw_camera2d g_cam;
bool g_gi = true; /* 2D global illumination (v0.37 engines): on unless a test or a slow host turns it off */
static float zoom = 60; /* canvas units per tile */
static view_stats VS;
/* the grounding gate's views (tests/lanternfall-grounding.mjs, through main.c's debug commands): the camera held at a
 * place, the players kept out of the frame, the sky layer drawn alone */
static bool cam_locked, sky_only, hide_players;
static int par_only = -2; /* -2 every parallax depth, -1 none (the hazy gradient alone), else that depth alone */
static cw_vec2 cam_lock;
#include <time.h>
static double now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}
static float cur_tint[3];
static int showcase_mode(void);
/* LANTERNFALL_SHOWCASE_PLAIN: the showcase over the room's rock and sky alone (no lamps, no props behind a creature) */
static bool showcase_plain(void) { return showcase_mode() && getenv("LANTERNFALL_SHOWCASE_PLAIN") != NULL; }
static bool flat_props(void);
static float showcase_zoom(void);

/* ── colours ── */
static cw_color hexc(uint32_t c, float a) { return (cw_color){ (float)((c >> 16) & 255) / 255.0f, (float)((c >> 8) & 255) / 255.0f, (float)(c & 255) / 255.0f, a }; }
static cw_color mixc(cw_color a, cw_color b, float t) { return (cw_color){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }
static cw_color scalec(cw_color a, float k) { return (cw_color){ a.r * k, a.g * k, a.b * k, a.a }; }
static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
/* the value structure is set by luma, the same in every region whatever its palette: a colour moved to luma L (0..1),
 * keeping its hue (scaled down, or mixed toward a white of its own tint) */
static float luma(cw_color c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }
static cw_color toluma(cw_color c, float L) {
  float l = luma(c);
  if (l >= L) return scalec(c, L / (l > 1e-4f ? l : 1e-4f));
  cw_color w = mixc(rgba(1, 1, 1, c.a), c, 0.25f);
  float lw = luma(w), k = (L - l) / (lw - l > 1e-4f ? lw - l : 1e-4f);
  return mixc(c, w, k > 1 ? 1 : k);
}
/* the value steps (luma): the hazy depth, the parallax depths far to near, the back wall, the rock's body */
enum { V_HAZE = 218, V_TOP = 178, V_FAR = 196, V_MID = 170, V_NEAR = 134, V_WALL = 126, V_ROCK = 76 };
#define VAL(v) ((float)(v) / 255.0f)

/* ── particles ── */
#define MAXPART 2400
typedef struct part { float x, y, vx, vy, life, max, size, rot, spin, grav; cw_color c; uint8_t kind, add; } part;
static part P[MAXPART];
static int np;
static uint32_t prng = 12345;
static float frand(void) {
  prng ^= prng << 13, prng ^= prng >> 17, prng ^= prng << 5;
  return (float)(prng & 0xffffff) / 16777215.0f;
}
static void emit(float x, float y, float vx, float vy, float life, float size, cw_color c, int kind, bool add, float grav) {
  if (np >= MAXPART) return;
  P[np++] = (part){ x, y, vx, vy, life, life, size, frand() * 6.28f, (frand() - 0.5f) * 6, grav, c, (uint8_t)kind, add };
}
void view_emit(float x, float y, float vx, float vy, float life, float size, cw_color c, bool add, float grav) { emit(x, y, vx, vy, life, size, c, 0, add, grav); }
static void burst(float x, float y, int n, float speed, float life, float size, cw_color c, bool add, float grav) {
  for (int i = 0; i < n; i++) {
    float a = frand() * 6.2832f, s = speed * (0.3f + 0.7f * frand());
    emit(x, y, cosf(a) * s, sinf(a) * s, life * (0.6f + 0.4f * frand()), size * (0.6f + 0.6f * frand()), c, 0, add, grav);
  }
}

/* flashes the effects draw: screen pulses for a warden's tell, a pickup's light */
static float last_hp_t[MAXP];

/* the painting a part a call (view_init_step), so the loading screen draws between the parts: done in one call it held
 * the first frame for twenty seconds on a slow machine, the bar at 0%, no different from a game locked up */
int view_init_steps(void) { return art_init_steps() + creatures_init_steps() + scenery_init_steps() + 1; }
void view_init_step(int i) {
  int a = art_init_steps(), c = creatures_init_steps(), s = scenery_init_steps();
  if (i < a) {
    CW_PROFILE_SCOPE("lf.art");
    art_init_step(i);
  } else if (i < a + c) {
    static const char *const NAME[] = { "lf.enemies", "lf.wardens", "lf.hero" };
    CW_PROFILE_SCOPE(NAME[i - a < 2 ? i - a : 2]);
    creatures_init_step(i - a);
  } else if (i < a + c + s) {
    static const char *const NAME[] = { "lf.scenery.decals", "lf.scenery.props", "lf.scenery.supports", "lf.scenery.landmarks", "lf.scenery.tablets", "lf.scenery.map" };
    int k = i - a - c, n = s - 5;
    CW_PROFILE_SCOPE(NAME[k < n ? 0 : 1 + k - n]);
    scenery_init_step(k);
  } else {
    if (getenv("LANTERNFALL_NO_GI")) g_gi = false; /* (the perf breakdown) */
    np = 0;
  }
}
void view_init(void) {
  for (int i = 0; i < view_init_steps(); i++) view_init_step(i);
}

/* the canvas a window pass draws on: cw_r2d_canvas_size answers for the current or last pass, so before the first one
 * (the first frame) it is 0 x 0; the window's logical size is the same thing then. 0 x 0 still: nothing is drawn (a
 * zero zoom made the view NaN, every culling test false, and the first frame drew every entity in the world). */
cw_vec2 view_canvas(void) {
  cw_vec2 cs = cw_r2d_canvas_size();
  if (cs.x >= 1 && cs.y >= 1) return cs;
  int w = 0, h = 0;
  cw_window_size(&w, &h);
  return (cw_vec2){ (float)w, (float)h };
}

float view_px_per_tile(void) { return zoom; }
cw_vec2 view_world_to_screen(cw_vec2 w) {
  cw_vec2 cs = view_canvas();
  return (cw_vec2){ (w.x - g_cam.position.x) * zoom + cs.x * 0.5f, (w.y - g_cam.position.y) * zoom + cs.y * 0.5f };
}

/* the camera's room (view_camera), when it took it, the room the player has moved to and for how long, and the
 * backdrop's reference line (the top of the camera's room, eased with the view) */
enum { CAM_ROOM_SETTLE = 6, CAM_ROOM_HOLD = 20 };
#define CAM_GLIDE_S 0.6f
static int cam_room = -1, cam_room_t = CAM_ROOM_HOLD, cam_pend = -1, cam_pend_t = 0;
static float cam_par_y = 0;

void view_camera(const sim *s, float dt, bool snap) {
  cw_vec2 cs = view_canvas();
  if (cs.y < 1) return;
  zoom = cs.y / (float)CELL_H;
  if (showcase_mode()) zoom *= showcase_zoom();
  /* key art (development): LANTERNFALL_ART_ZOOM=k the camera k times closer on the players, LANTERNFALL_ART_UP=t
   * looking t tiles above them (the hero in the lower half of the frame); read every frame, as a cart host delivers
   * the environment at frame 2 */
  float up = 0;
  {
    const char *z = cw_test_env("LANTERNFALL_ART_ZOOM"), *u = cw_test_env("LANTERNFALL_ART_UP");
    if (z && atof(z) > 0) zoom *= (float)atof(z);
    if (u) up = (float)atof(u);
  }
  float vw = cs.x / zoom, vh = cs.y / zoom;
  /* the players' middle, a little ahead of where player 1 runs */
  float tx = 0, ty = 0;
  int n = 0;
  for (int i = 0; i < s->players; i++)
    if (s->p[i].active) tx += s->p[i].x, ty += s->p[i].y - 1.2f, n++;
  if (n) tx /= (float)n, ty /= (float)n;
  ty -= up;
  tx += s->p[0].vx * 0.18f;
  if (cam_locked) tx = cam_lock.x, ty = cam_lock.y, snap = true; /* (the grounding gate's views: held where it was put) */
  /* The camera's room: the walls that bound the view. Rooms stand side by side and one above another, so a change of
   * room moves the view by up to a whole screen; the walls of the room the camera holds are the bound, not the room
   * the player is in this tick. The camera takes the player's new room once the player has been there CAM_ROOM_SETTLE
   * ticks, and never within CAM_ROOM_HOLD frames of its last change: a hop in and out of a doorway (up a chain through
   * the floor of the room above and dropping back, several times in a second) no longer whips the view back and
   * forth (the flash check caught it at five flashes a second where a bright room above showed and hid). The view then
   * glides to the new room at most a screen in CAM_GLIDE_S seconds (a swell of thirty frames or more for a whole
   * room; the ease inside a room is as before, faster than the hero falls).
   * LANTERNFALL_OLD_CAMERA=1 (the flash sweep's control): the room taken at once and the old quick glide, which must
   * fail the check. */
  bool old = cw_test_env("LANTERNFALL_OLD_CAMERA") != NULL;
  if (snap || g_cam.zoom == 0) cam_room = s->room, cam_room_t = CAM_ROOM_HOLD, cam_pend = -1;
  if (old) cam_room = s->room;
  else if (s->room != cam_room) {
    if (s->room != cam_pend) cam_pend = s->room, cam_pend_t = 0;
    else cam_pend_t++;
    if (cam_pend_t >= CAM_ROOM_SETTLE && cam_room_t >= CAM_ROOM_HOLD) cam_room = s->room, cam_room_t = 0, cam_pend = -1;
  } else cam_pend = -1;
  if (cam_room_t < CAM_ROOM_HOLD) cam_room_t++;
  if (cam_room >= 0 && !showcase_mode()) { /* the room's walls bound the view */
    const room *r = &s->w->rooms[cam_room];
    float x0 = (float)(r->x * CELL_W) + vw * 0.5f, x1 = (float)((r->x + r->w) * CELL_W) - vw * 0.5f;
    float y0 = (float)(r->y * CELL_H) + vh * 0.5f, y1 = (float)((r->y + r->h) * CELL_H) - vh * 0.5f;
    tx = x1 < x0 ? (x0 + x1) * 0.5f : tx < x0 ? x0 : tx > x1 ? x1 : tx;
    ty = y1 < y0 ? (y0 + y1) * 0.5f : ty < y0 ? y0 : ty > y1 ? y1 : ty;
  }
  /* the backdrop's rest line: where the camera stands at the top of its room (the depths lift as it drops down a tall
   * room, and sit at their painted place in a one-cell room) */
  float par_target = (float)(cam_room >= 0 ? s->w->rooms[cam_room].y * CELL_H : 0) + CELL_H * 0.5f;
  if (snap || g_cam.zoom == 0) g_cam.position = (cw_vec2){ tx, ty }, cam_par_y = par_target;
  else {
    float k = 1 - expf(-dt * 9), cap = old ? 1e9f : vh * dt / CAM_GLIDE_S;
    float dx = (tx - g_cam.position.x) * k, dy = (ty - g_cam.position.y) * k, l = sqrtf(dx * dx + dy * dy);
    if (l > cap) dx *= cap / l, dy *= cap / l;
    g_cam.position.x += dx;
    g_cam.position.y += dy;
    float dp = (par_target - cam_par_y) * k; /* (the backdrop's reference line glides the same way: no jump in the far layers) */
    if (fabsf(dp) > cap) dp = dp > 0 ? cap : -cap;
    cam_par_y += dp;
  }
  g_cam.zoom = zoom;
}

/* ── shapes in world units ── */
static void quadc(cw_vec2 a, cw_vec2 b, cw_vec2 c, cw_vec2 d, cw_color col) {
  cw_vec2 p[4] = { a, b, c, d };
  cw_r2d_polygon(p, 4, col);
}
/* a tapered limb from a to b */
static void limb(cw_vec2 a, cw_vec2 b, float wa, float wb, cw_color c) {
  float dx = b.x - a.x, dy = b.y - a.y, l = sqrtf(dx * dx + dy * dy) + 1e-5f, nx = -dy / l, ny = dx / l;
  quadc((cw_vec2){ a.x + nx * wa, a.y + ny * wa }, (cw_vec2){ b.x + nx * wb, b.y + ny * wb }, (cw_vec2){ b.x - nx * wb, b.y - ny * wb },
        (cw_vec2){ a.x - nx * wa, a.y - ny * wa }, c);
  cw_r2d_circle(a, wa, 10, c);
  cw_r2d_circle(b, wb, 10, c);
}
static cw_vec2 v2(float x, float y) { return (cw_vec2){ x, y }; }
static cw_vec2 polar(cw_vec2 o, float a, float l) { return (cw_vec2){ o.x + sinf(a) * l, o.y + cosf(a) * l }; } /* a = 0 straight down */
static void glow(float x, float y, float r, cw_color c) {
  cw_r2d_sprite(&(cw_sprite){ .texture = A.soft, .pos = { x, y }, .size = { r * 2, r * 2 }, .pivot = { 0.5f, 0.5f }, .color = c });
}
/* the perf breakdown (development): LANTERNFALL_PERF_OFF=shadows,vol,post,water,dist,occl,lights turns parts off */
static bool perf_off(const char *what) {
  static const char *e;
  static int read;
  if (!read) e = getenv("LANTERNFALL_PERF_OFF"), read = 1;
  return e && strstr(e, what);
}
static void light(float x, float y, float r, cw_color c, float e, bool shadows) {
  if (perf_off("lights")) return;
  if (perf_off("shadows")) shadows = false;
#ifdef LANTERNFALL_R2D_V2
  /* soft penumbras from the distance field; a breath of glow in the air round each lamp */
  cw_r2d_light(&(cw_light2d){ .pos = { x, y }, .radius = r, .color = c, .energy = e * 1.25f, .falloff = 1.6f, .height = r * 0.35f, .shadows = shadows,
                              .softness = 0.45f, .volumetric = perf_off("vol") ? 0 : shadows ? 0.03f : 0.015f });
#else
  cw_r2d_light(&(cw_light2d){ .pos = { x, y }, .radius = r, .color = c, .energy = e, .falloff = 1.6f, .height = r * 0.35f, .shadows = shadows });
#endif
  VS.lights++;
}
/* things that glow: they ignore the lights (emission) and go past 1 (intensity) so the bloom picks them up */
void view_light(float x, float y, float r, cw_color c, float e, bool shadows) { light(x, y, r, c, e, shadows); }
static void glowing(float intensity) {
#ifdef LANTERNFALL_R2D_V2
  cw_r2d_set_emissive(intensity > 1 ? 1.0f : 0.0f);
  cw_r2d_set_intensity(intensity);
#else
  (void)intensity;
#endif
}

/* ── background ── */
/* each region's complementary accent: cool steel blue against the warm regions, lantern amber against the cool */
static cw_color comp_accent(int region) {
  if (region == R_BLOOM) return rgba(0.3f, 0.8f, 0.52f, 1); /* (the gardens: green leaves against the pink blossom) */
  cw_color k = hexc(REGIONS[region].sky, 1);
  return k.r > k.b + 0.05f ? rgba(0.42f, 0.66f, 1.0f, 1) : rgba(1.0f, 0.68f, 0.32f, 1);
}
/* where each parallax depth sits on the canvas this frame (draw_sky draws it, view_par_report tells the grounding gate) */
typedef struct par_layer { int tex; float w, h, u0, su, y0, ground; cw_color col; } par_layer;
static const int8_t EXPO[NREGIONS] = { [R_FORGE] = 49, [R_CLOCK] = 10, [R_ROOTWAY] = 24, [R_FROST] = 6, [R_SKY] = -8, [R_GATE] = 16, [R_GLASS] = -8 };
static void par_layout(const sim *s, int region, par_layer out[3]) {
  const region_info *ri = &REGIONS[region];
  int ex = EXPO[region];
  cw_vec2 cs = view_canvas();
  cw_color comp = comp_accent(region);
  static const uint8_t SET[NREGIONS][3] = {
    [R_GATE] = { PAR_RIDGE, PAR_ARCH, PAR_TREES },      [R_ROOTWAY] = { PAR_RIDGE, PAR_TREES, PAR_HANG },
    [R_GLASS] = { PAR_RIDGE, PAR_CRYSTAL, PAR_HANG },   [R_FEN] = { PAR_RIDGE, PAR_TREES, PAR_HANG },
    [R_CLOCK] = { PAR_RIDGE, PAR_MACHINE, PAR_ARCH },   [R_TIDAL] = { PAR_RIDGE, PAR_ARCH, PAR_HANG },
    [R_STAR] = { PAR_RIDGE, PAR_CRYSTAL, PAR_ARCH },    [R_SKY] = { PAR_RIDGE, PAR_ARCH, PAR_CRYSTAL },
    [R_ARCHIVE] = { PAR_RIDGE, PAR_ARCH, PAR_HANG },    [R_FORGE] = { PAR_RIDGE, PAR_MACHINE, PAR_MACHINE },
    [R_FROST] = { PAR_RIDGE, PAR_CRYSTAL, PAR_HANG },   [R_BLOOM] = { PAR_RIDGE, PAR_TREES, PAR_HANG },
    [R_HEART] = { PAR_RIDGE, PAR_TREES, PAR_HANG },
  };
  static const float PAR[3] = { 0.14f, 0.32f, 0.55f };
  bool cool = comp.r > comp.b; /* (a cool region: its far ridges glow the full lantern amber, the warm accent of the frame) */
  cw_color cols[3] = { toluma(mixc(hexc(ri->far, 1), comp, cool ? 1.0f : 0.85f), VAL(V_FAR + ex - (cool ? 12 : 0))), toluma(region == R_FORGE || region == R_CLOCK ? mixc(comp, rgba(0.3f, 0.36f, 0.48f, 1), 0.35f) : mixc(hexc(ri->mid, 1), comp, comp.b > comp.r ? 0.6f : 0.25f), VAL(V_MID + ex)), toluma(hexc(ri->near, 1), VAL(V_NEAR + ex)) };
  if (region == R_ROOTWAY) cols[1] = toluma(rgba(.32f,.61f,.91f,1), .70f);
  if (region == R_FORGE || region == R_CLOCK) cols[2] = mixc(cols[2], rgba(0.42f, 0.5f, 0.6f, 1), 0.45f); /* cool steel against the heat */
  /* the depths rest where the camera stands at the top of its room and lift as it drops down a tall room; the rest line
   * (view_camera's cam_par_y) glides into the next room with the view, so a doorway never jolts the backdrop */
  for (int k = 0; k < 3; k++) {
    par_layer *l = &out[k];
    l->tex = SET[region][k];
    l->w = cs.y * (1.7f + 0.35f * (float)((region * 3 + k) % 4)) * (k == 2 && SET[region][1] == SET[region][2] ? 1.45f : 1), l->h = cs.y * (0.85f - 0.06f * (float)k);
    l->u0 = g_cam.position.x * zoom * PAR[k] / l->w + (float)region * 0.37f + (float)k * 0.21f;
    l->su = cs.x / l->w;
    float yoff = -(g_cam.position.y - cam_par_y) * zoom * PAR[k] * 0.35f;
    l->y0 = cs.y - l->h + yoff + cs.y * 0.1f * (float)(2 - k);
    if (l->tex == PAR_HANG) l->y0 = -cs.y * 0.05f + yoff; /* the hanging growth comes from above */
    l->ground = l->tex == PAR_RIDGE ? 1.0f : art_par_ground(l->tex); /* (the ridges are ground down to their bottom row) */
    l->col = cols[k];
  }
}
/* The old city seen through the breach. The lanterns in its crown stay
 * behind the nearer tree line as the eye moves down a shaft. */
static void distant_beacon(cw_vec2 cs, int region, cw_color haze, float drift) {
  const float h = cs.y;
  const bool mill = region == R_CLOCK || region == R_FORGE;
  const bool observatory = region == R_STAR || region == R_GLASS || region == R_FROST || region == R_SKY;
  const float period = h*1.85f, base = h*(.72f + .13f*(region%5) - (region == R_GATE ? .61f : 0)) - drift;
  cw_color ink = mixc(hexc(REGIONS[region].near, 1), haze, .28f);
  cw_color shine = mixc(hexc(REGIONS[region].accent, 1), rgba(1,1,.92f,1), .55f);
  ink.a = .48f;
  if (region == R_ROOTWAY) ink = rgba(.15f,.33f,.57f,.61f);
  for (float x = base - period*floorf((base+.35f*h)/period); x < cs.x+.35f*h; x += period) {
    cw_vec2 center = v2(x, h*(.4f+.045f*(region%3)));
    float radius = h*(mill ? .19f : .145f);
    glow(x, center.y, h*.48f, rgba(shine.r,shine.g,shine.b,.64f));
    cw_r2d_circle_lines(center, radius, h*.009f, 72, ink);
    cw_r2d_circle_lines(center, radius*.91f, h*.002f, 72, ink);
    int divisions = mill ? 32 : 12;
    for (int i = 0; i < divisions; i++) {
      float a = i*6.2831853f/divisions;
      cw_vec2 b = polar(center, a, radius);
      cw_r2d_line(b, polar(center, a, radius*(mill ? 1.08f : i%3 ? 1.04f : 1.19f)), h*(mill ? .016f : .004f), ink);
      if (mill && i%4 == 0) cw_r2d_line(b, center, .012f*h, ink);
      if (observatory && !(i%3)) cw_r2d_circle(b, h*.007f, 10, shine);
    }
    if (observatory) {
      cw_r2d_circle(center, .047f*h, 40, shine);
      cw_r2d_circle_lines(center, .062f*h, .002f*h, 48, shine);
    }
    for (int i = -3; i <= 3; i++) {
      if (observatory && i == 0) continue;
      float cx = x + .082f*h*i;
      float y = center.y + h*(.043f*abs(i) + (i%2 ? .06f : 0) + (observatory ? .055f : 0) + .012f*i);
      float w = h*(i == 0 ? .044f : .023f);
      cw_r2d_rect(cw_rect_make(cx-w, y, 2*w, h-y), ink);
      cw_r2d_rect(cw_rect_make(cx-w*1.23f, y, w*2.46f, h*.008f), ink);
      if (!mill) {
        quadc(v2(cx-1.25f*w,y),v2(cx-w*.13f,y-w*2.55f),v2(cx+w*.13f,y-w*2.55f),v2(cx+1.25f*w,y),ink);
        cw_r2d_line(v2(cx,y-2*w),v2(cx,y-3.5f*w),.0025f*h,ink);
      }
      for (int j = -1; j <= 1; j++)
        cw_r2d_rect(cw_rect_make(cx+w*(.53f*j-.09f), y+.015f*h, w*.18f, j ? .021f*h : .032f*h), shine);
    }
  }
}

/* Feathered light through broken roof slats. Each strip widens and
 * dissipates over the trees. The two ends share a vanishing point. */
static void draw_shafts(cw_vec2 cs, int region, float t, float drift) {
  const float h = cs.y, period = h*1.26f;
  float base = h*(.22f+.18f*(region%4)) - drift;
  cw_color sun = mixc(hexc(REGIONS[region].accent,1), rgba(1,1,.96f,1), .66f);
  float slope = (region%3 == 1 ? -.42f : .36f) + .014f*sinf(t*.25f);
  for (float x = base-period*floorf((base+.65f*h)/period); x < cs.x+.6f*h; x += period) {
    static const float edges[][2] = {{-.19f,.024f},{-.13f,.083f},{.036f,.034f},{.125f,.011f},{.194f,.046f}};
    for (int i = 0; i < 5; i++) {
      float offset = edges[i][0]*h, w = edges[i][1]*h;
      float alpha = (i==1 ? .28f : .17f) + .035f*sinf(t*.47f+i);
      cw_vertex2d v[12];
      static const uint32_t idx[] = {0,1,4,1,5,4,1,2,5,2,6,5,2,3,6,3,7,6,4,5,8,5,9,8,5,6,9,6,10,9,6,7,10,7,11,10};
      for (int row = 0; row < 3; row++) for (int col = 0; col < 4; col++) {
        float y = .48f*row, u = col==0 ? -1 : col==1 ? -.55f : col==2 ? .45f : 1;
        sun.a = col == 0 || col == 3 || row == 2 ? 0 : row == 0 ? alpha*.55f : alpha;
        v[4*row+col] = (cw_vertex2d){v2(x + slope*y*h + (offset+u*w)*(1+y*.61f), y*h), {0,0}, sun};
      }
      cw_r2d_triangles((cw_texture){0}, v, 12, idx, 36);
    }
  }
}
static void draw_sky(const sim *s, float t, int region) {
  const region_info *ri = &REGIONS[region];
  /* a little more light behind the rock-heavy halls of the Forge, a little less in the snow (luma steps) */
  int ex = EXPO[region];
  cw_vec2 cs = view_canvas();
  cw_r2d_use_layer(L_SKY);
  /* a bright hazy depth behind everything: the playfield and the rock read as darker shapes against it */
  cw_color haze = toluma(hexc(ri->sky, 1), VAL(V_HAZE + ex));
  cw_color comp = comp_accent(region);
  cw_color top = toluma(hexc(ri->sky, 1), VAL(V_TOP + ex)), bot = toluma(mixc(haze, comp, 0.35f), VAL(V_HAZE + ex));
  cw_vertex2d v[4] = { { { 0, 0 }, { 0, 0 }, top }, { { cs.x, 0 }, { 1, 0 }, top }, { { cs.x, cs.y }, { 1, 1 }, bot }, { { 0, cs.y }, { 0, 1 }, bot } };
  uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
  cw_r2d_triangles((cw_texture){ 0 }, v, 4, idx, 6);
  /* parallax: three depths of the region's own shapes (far ridges, then its family of arches, trees, crystals,
   * machinery or hanging growth), each a value step darker than the one behind, the haze of its depth baked in.
   * One unlit layer: no fog pass, no extra full-screen layers. */
  par_layer L[3];
  par_layout(s, region, L);
  for (int k = 0; k < 3; k++) {
    if (k == 1 && par_only == -2) distant_beacon(cs, region, haze, g_cam.position.x * zoom * .083f);
    const par_layer *l = &L[k];
    if (par_only != -2 && par_only != k) continue;
    cw_vec2 pos[4] = { { 0, l->y0 }, { cs.x, l->y0 }, { cs.x, l->y0 + l->h }, { 0, l->y0 + l->h } };
    cw_vec2 uv[4] = { { l->u0, 0.002f }, { l->u0 + l->su, 0.002f }, { l->u0 + l->su, 0.998f }, { l->u0, 0.998f } }; /* (inset: no bleed from the wrapped edge) */
    cw_r2d_quad(A.par[l->tex], pos, uv, l->col);
    /* a standing family's ground runs on below its bottom row to the canvas's bottom edge (the layer lifts as the camera
     * drops down a tall room; the trees and spires stay on their earth, which recedes into shadow toward the viewer) */
    if (l->ground >= 0 && l->y0 + l->h < cs.y) {
      float yb = l->y0 + l->h;
      cw_color deep = scalec(l->col, 0.8f);
      cw_vertex2d fv[4] = { { { 0, yb }, { l->u0, 0.997f }, l->col }, { { cs.x, yb }, { l->u0 + l->su, 0.997f }, l->col },
                            { { cs.x, cs.y }, { l->u0 + l->su, 0.998f }, deep }, { { 0, cs.y }, { l->u0, 0.998f }, deep } };
      uint32_t fidx[6] = { 0, 1, 2, 0, 2, 3 };
      cw_r2d_triangles(A.par[l->tex], fv, 4, fidx, 6);
    }
  }
  if (region == R_FORGE && par_only == -2) {
    /* Furnace light rises into the mill's cold steel. */
    glow(cs.x*.63f, cs.y*.71f, cs.y*.49f, rgba(1.85f,1.1f,.36f,.53f));
  }
  if (par_only == -2) draw_shafts(cs, region, t, g_cam.position.x * zoom * .13f);
}

/* the hazy depth's colour (draw_sky's gradient at the bottom, before the accent): the air the rock's edges sit in */
static cw_color sky_haze(int region) {
  return toluma(mixc(hexc(REGIONS[region].sky, 1), comp_accent(region), 0.2f), VAL(V_HAZE + EXPO[region] - 40));
}

/* ── tiles ── */
static bool open_tile(int t) { return !t_solid(t); }

/* distance (tiles, capped) from every open tile to the nearest rock: the back wall fades out away from the rock,
 * so the middle of a big room opens onto the deep parallax behind it */
static uint8_t (*rockdist)[TW], (*rockin)[TW]; /* rockin: how deep each rock tile sits in the rock (0 open, to 3) */
static uint32_t fhash(uint32_t a, uint32_t b);
static bool rock_dirty;
static void build_rockdist(const sim *s) {
  if (!rockdist) rockdist = malloc(sizeof(uint8_t) * TH * TW);
  for (int y = 0; y < TH; y++)
    for (int x = 0; x < TW; x++) rockdist[y][x] = t_solid(s->t[y][x]) ? 0 : 20;
  for (int y = 0; y < TH; y++) /* two chamfer passes */
    for (int x = 0; x < TW; x++) {
      int d = rockdist[y][x];
      if (x > 0 && rockdist[y][x - 1] + 1 < d) d = rockdist[y][x - 1] + 1;
      if (y > 0 && rockdist[y - 1][x] + 1 < d) d = rockdist[y - 1][x] + 1;
      rockdist[y][x] = (uint8_t)d;
    }
  for (int y = TH - 1; y >= 0; y--)
    for (int x = TW - 1; x >= 0; x--) {
      int d = rockdist[y][x];
      if (x < TW - 1 && rockdist[y][x + 1] + 1 < d) d = rockdist[y][x + 1] + 1;
      if (y < TH - 1 && rockdist[y + 1][x] + 1 < d) d = rockdist[y + 1][x] + 1;
      rockdist[y][x] = (uint8_t)d;
    }
  if (!rockin) rockin = malloc(sizeof(uint8_t) * TH * TW);
  for (int y = 0; y < TH; y++)
    for (int x = 0; x < TW; x++) rockin[y][x] = t_solid(s->t[y][x]) ? 3 : 0;
  for (int y = 0; y < TH; y++)
    for (int x = 0; x < TW; x++) {
      int d = rockin[y][x];
      if (x > 0 && rockin[y][x - 1] + 1 < d) d = rockin[y][x - 1] + 1;
      if (y > 0 && rockin[y - 1][x] + 1 < d) d = rockin[y - 1][x] + 1;
      rockin[y][x] = (uint8_t)d;
    }
  for (int y = TH - 1; y >= 0; y--)
    for (int x = TW - 1; x >= 0; x--) {
      int d = rockin[y][x];
      if (x < TW - 1 && rockin[y][x + 1] + 1 < d) d = rockin[y][x + 1] + 1;
      if (y < TH - 1 && rockin[y + 1][x] + 1 < d) d = rockin[y + 1][x] + 1;
      rockin[y][x] = (uint8_t)d;
    }
}

static float wall_alpha(int x, int y) {
  x = x < 0 ? 0 : x >= TW ? TW - 1 : x, y = y < 0 ? 0 : y >= TH ? TH - 1 : y;
  float d = (float)rockdist[y][x];
  return 0.6f * (d <= 1 ? 1 : d >= 6 ? 0 : 1 - (d - 1) / 5.0f); /* (a band round the rock: the room opens onto the depth behind) */
}

static void draw_room_wall(const sim *s, int ri, float x0, float y0, float x1, float y1) {
  const room *r = &s->w->rooms[ri];
  const region_info *g = &REGIONS[r->region];
  int m = region_material(r->region);
  cw_color c = toluma(mixc(hexc(g->mid, 1), hexc(g->sky, 1), 0.35f), VAL(V_WALL));
  int rx0 = r->x * CELL_W + 2, ry0 = r->y * CELL_H + 2, rx1 = (r->x + r->w) * CELL_W - 2, ry1 = (r->y + r->h) * CELL_H - 2;
  int ax = rx0 > (int)x0 - 2 ? rx0 : ((int)x0 - 2) & ~1, ay = ry0 > (int)y0 - 2 ? ry0 : ((int)y0 - 2) & ~1;
  /* 2 x 2 tile quads of the wall texture, each corner's alpha from its distance to the rock: a smooth fade */
  static cw_vertex2d v[4 * 1200];
  static uint32_t idx[6 * 1200];
  int nq = 0;
  for (int y = ay; y < ry1 && y < y1 + 2; y += 2)
    for (int x = ax; x < rx1 && x < x1 + 2; x += 2) {
      float a[4] = { wall_alpha(x, y), wall_alpha(x + 2, y), wall_alpha(x + 2, y + 2), wall_alpha(x, y + 2) };
      if (a[0] + a[1] + a[2] + a[3] < 0.02f || nq >= 1200) continue;
      /* hidden behind rock (the quad and the ring round it all solid): not drawn, the lit pass never pays for it */
      bool covered = true;
      for (int yy = y - 1; yy <= y + 2 && covered; yy++)
        for (int xx = x - 1; xx <= x + 2 && covered; xx++) covered = w_in(xx, yy) && t_solid(s->t[yy][xx]);
      if (covered) continue;
      static const float CX[4] = { 0, 2, 2, 0 }, CY[4] = { 0, 0, 2, 2 };
      for (int k = 0; k < 4; k++) {
        cw_color cc = c;
        cc.a = a[k];
        float wx = (float)x + CX[k], wy = (float)y + CY[k];
        float bx = (float)(x & ~7), by = (float)(y & ~7); /* (one texture across eight tiles, each 2 x 2 quad inside one copy: no grid) */
        v[nq * 4 + k] = (cw_vertex2d){ { wx, wy }, { (wx - bx) / 8.0f, (wy - by) / 8.0f }, cc };
      }
      uint32_t b = (uint32_t)nq * 4;
      uint32_t q[6] = { b, b + 1, b + 2, b, b + 2, b + 3 };
      memcpy(idx + nq * 6, q, sizeof q);
      nq++;
    }
  if (nq) cw_r2d_triangles(A.wall[m], v, nq * 4, idx, nq * 6);
  VS.sprites += nq;
}

/* the rock: each tile a quad of its region's atlas (the cell for its open sides and its place in the two-tile period),
 * its corners shaded by how deep in the rock they sit and by a slow grain across the world, so the fill reads as one
 * mass with no tile grid. Under overhangs the rock is shaped past the tiles: a wedge from each step's tip to the next
 * step's tip turns a staircase underside into one sloping face, and a concave corner left over gets a round fillet,
 * as the convex corners are rounded in the art. (Only drawing: the tiles are what the bodies collide with.) */
static bool rock_at(const sim *s, int x, int y) {
  if (!w_in(x, y)) return true;
  int t = s->t[y][x];
  return t == T_SOLID || t == T_CRACKED || t == T_SECRET;
}
static bool empty_at(const sim *s, int x, int y) { return w_in(x, y) && s->t[y][x] == T_EMPTY; }
static float grain(float x, float y) { /* smooth value noise over the world, 0..1 */
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = x - (float)xi, fy = y - (float)yi;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
#define GH_(a, b) ((float)(fhash((uint32_t)(a) * 73856093u, (uint32_t)(b) * 19349663u) & 0xffff) / 65535.0f)
  float a = GH_(xi, yi), b = GH_(xi + 1, yi), c = GH_(xi, yi + 1), d = GH_(xi + 1, yi + 1);
#undef GH_
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
/* a tile corner's colour: deeper in the rock a step darker and a little toward the region's complementary accent
 * (cool shadow in warm rock, warm in cool), and the slow grain */
static int rock_region; /* (the region whose accent the corners lean to: the room in view) */
static cw_color corner_colour(cw_color body, int x, int y) {
  float d = 0;
  for (int k = 0; k < 4; k++) {
    int tx = x - 1 + (k & 1), ty = y - 1 + (k >> 1);
    d += w_in(tx, ty) ? (float)rockin[ty][tx] : 3;
  }
  d *= 0.25f;
  d = d > 3 ? 3 : d;
  float sh = (1.2f - 0.05f * d) * (0.93f + 0.14f * grain((float)x * 0.21f, (float)y * 0.21f));
  cw_color c = scalec(body, sh);
  cw_color k = comp_accent(rock_region);
  bool warm = k.b > k.r; /* (a warm region: its accent is cool; cool shadow suits warm rock, the reverse muddies) */
  return mixc(c, toluma(k, luma(c)), warm ? 0.1f + 0.16f * d : 0.03f + 0.03f * d);
}

enum { RB_MAX = 4, RB_V = 4 * 3600, RB_I = 6 * 3600 };
typedef struct rock_batch { int region, nv, ni; cw_vertex2d v[RB_V]; uint32_t i[RB_I]; } rock_batch;
static rock_batch *RBS;
static int nrb;
static rock_batch *batch_of(int region) {
  if (!RBS) RBS = malloc(sizeof(rock_batch) * RB_MAX);
  for (int k = 0; k < nrb; k++)
    if (RBS[k].region == region) return &RBS[k];
  if (nrb == RB_MAX) return NULL;
  RBS[nrb] = (rock_batch){ .region = region };
  return &RBS[nrb++];
}
/* a convex polygon (world points) inside tile (tx, ty), textured by atlas cell `mask` of that tile's place */
static void rock_poly(int region, int tx, int ty, int mask, const cw_vec2 *p, const cw_color *c, int n) {
  rock_batch *b = batch_of(region);
  if (!b || b->nv + n > RB_V || b->ni + (n - 2) * 3 > RB_I) return;
  const float AT = (float)(TILE_PX * 8);
  float ox = (float)((tx & 1) * TILE_PX * 4 + (mask % 4) * TILE_PX) + 0.5f, oy = (float)((ty & 1) * TILE_PX * 4 + (mask / 4) * TILE_PX) + 0.5f;
  const float S = (float)TILE_PX - 1.0f; /* (half a texel in from each side: no bleed from the next cell) */
  for (int k = 0; k < n; k++)
    b->v[b->nv + k] = (cw_vertex2d){ p[k], { (ox + (p[k].x - (float)tx) * S) / AT, (oy + (p[k].y - (float)ty) * S) / AT }, c[k] };
  for (int k = 1; k + 1 < n; k++) b->i[b->ni++] = (uint32_t)b->nv, b->i[b->ni++] = (uint32_t)(b->nv + k), b->i[b->ni++] = (uint32_t)(b->nv + k + 1);
  b->nv += n;
  VS.sprites++;
}
static int tile_region(const sim *s, int x, int y) {
  int cr = s->w->cell_room[y / CELL_H][x / CELL_W];
  return cr != 0xffff ? s->w->rooms[cr].region : s->room >= 0 ? s->w->rooms[s->room].region : 0;
}
static cw_color rock_body(int region, int tt) {
  /* a value nudge per region: darker rock where the haze is pale (the Gate, the Frostvault: the value range), lighter in
   * the rock-heavy Forge (its halls are mostly rock) */
  static const int8_t ROCKV[NREGIONS] = { [R_GATE] = -12, [R_FROST] = -10, [R_FORGE] = 16 };
  cw_color body = toluma(hexc(REGIONS[region].ground, 1), VAL(V_ROCK + ROCKV[region]));
  if (tt == T_CRACKED) body = mixc(body, rgba(1, 0.85f, 0.6f, 1), 0.18f);
  if (tt == T_SECRET) body = scalec(body, 0.93f);
  return body;
}
/* the part of air tile (tx, ty) above the line y = ya + (x - xa) * k (rock above it): a wedge's piece */
enum { SW = 160, SH = 100 };
static uint8_t keep_sq[SH][SW]; /* open-side bits of the rock tiles in view not to bevel or round (a wedge covers that side) */
static int kx0, ky0;
static void keep(int x, int y, int bit) {
  int kx = x - kx0, ky = y - ky0;
  if (kx >= 0 && ky >= 0 && kx < SW && ky < SH) keep_sq[ky][kx] |= (uint8_t)bit;
}
static bool keep_has(int x, int y, int bit) {
  int kx = x - kx0, ky = y - ky0;
  return kx >= 0 && ky >= 0 && kx < SW && ky < SH && (keep_sq[ky][kx] & bit);
}
static void wedge_piece(const sim *s, int tx, int ty, float xa, float ya, float k, cw_color body) {
  { /* a side of this tile the wedge covers whole: the rock tile beyond it runs on into the wedge, no bevel between */
    float la = ya + ((float)tx - xa) * k, lb = ya + ((float)tx + 1 - xa) * k, lo = fminf(la, lb);
    if (lo >= (float)ty - 1e-4f) keep(tx, ty - 1, 4); /* (at the wedge's thin end the tip above turns square: an obtuse corner) */
    if (la >= (float)ty + 1 - 1e-4f) keep(tx - 1, ty, 2);
    if (lb >= (float)ty + 1 - 1e-4f) keep(tx + 1, ty, 8);
  }
  cw_vec2 p[6];
  int n = 0;
  float X[2] = { (float)tx, (float)tx + 1 };
  float Y[2] = { ya + (X[0] - xa) * k, ya + (X[1] - xa) * k };
  /* clip the tile's square to y <= line: walk its corners clockwise */
  cw_vec2 q[4] = { { X[0], (float)ty }, { X[1], (float)ty }, { X[1], (float)ty + 1 }, { X[0], (float)ty + 1 } };
  for (int i = 0; i < 4; i++) {
    cw_vec2 a = q[i], b = q[(i + 1) & 3];
    float la = ya + (a.x - xa) * k, lb = ya + (b.x - xa) * k;
    bool ina = a.y <= la + 1e-5f, inb = b.y <= lb + 1e-5f;
    if (ina) p[n++] = a;
    if (ina != inb) {
      float da = a.y - la, db = b.y - lb, t = da / (da - db);
      p[n++] = (cw_vec2){ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
    }
  }
  (void)Y;
  if (n < 3) return;
  cw_color c[6];
  for (int i = 0; i < n; i++) c[i] = corner_colour(body, (int)lroundf(p[i].x), (int)lroundf(p[i].y));
  rock_poly(tile_region(s, tx, ty), tx, ty, 0, p, c, n);
}
/* ── the rock's undersides (an overhang's flat bottom, a wedge's sloping face): an organic edge ──
 * Each underside is a list of segments the rock lies above. Along each, a skirt of rock hangs a little below the edge
 * (chipped, a slow undulation, a bulge on a wedge's face, small stalactites where the air below has room), textured as
 * the rock's own interior and fading in over the tile's edge, so no long straight line or flat band is left; then the
 * edge is shaded: a thin dark rim, a soft band of the air's haze and bounce light just inside it, a feather of a pixel
 * or two outward (no hard cut against the sky). Behind it the backdrop under a ceiling falls into a cave's shade
 * (draw_cave_shade, the wall layer: the trees and towers far behind recede under the rock). Only drawing: the skirt at most
 * under half a tile below the tiles, a drip under a tile, and the tiles are what the bodies collide with. */
typedef struct under_seg { float xa, ya, xb, yb, top; int region; uint8_t taper_a, taper_b, wedge; } under_seg;
enum { MAX_UNDER = 640 };
static under_seg UND[MAX_UNDER];
static int nund;
static void under_add(float xa, float ya, float xb, float yb, float top, int region, bool ta, bool tb, bool wedge) {
  if (nund < MAX_UNDER) UND[nund++] = (under_seg){ xa, ya, xb, yb, top, region, ta, tb, wedge };
}
/* how far the skirt hangs below the edge at world point (x, y): chips over a slow undulation, a bulge on a wedge */
static float under_drop(float x, float y, float s, bool wedge) {
  float g = grain(x * 0.8f + 3.1f, y * 0.8f);
  float d = 0.03f + 0.24f * g * g + 0.1f * grain(x * 2.6f + 11.0f, y * 2.6f) + 0.05f * grain(x * 7.1f + 5.0f, y * 7.1f);
  if (wedge) d += 0.22f * 4 * s * (1 - s) * (0.4f + grain(x * 0.37f, y * 0.37f + 9));
  return d > 0.45f ? 0.45f : d;
}
static float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
/* a convex polygon of the rock's interior art whose texture comes from uvp (points inside the rock), clamped to one tile */
static void rock_poly_uv(int region, const cw_vec2 *p, const cw_vec2 *uvp, const cw_color *c, int n) {
  rock_batch *b = batch_of(region);
  if (!b || b->nv + n > RB_V || b->ni + (n - 2) * 3 > RB_I) return;
  float mx = 0, my = 0;
  for (int k = 0; k < n; k++) mx += uvp[k].x, my += uvp[k].y;
  int tx = (int)floorf(mx / (float)n), ty = (int)floorf(my / (float)n);
  const float AT = (float)(TILE_PX * 8), S = (float)TILE_PX - 1.0f;
  float ox = (float)((tx & 1) * TILE_PX * 4) + 0.5f, oy = (float)((ty & 1) * TILE_PX * 4) + 0.5f;
  for (int k = 0; k < n; k++) {
    float u = uvp[k].x - (float)tx, v = uvp[k].y - (float)ty;
    u = u < 0 ? 0 : u > 1 ? 1 : u, v = v < 0 ? 0 : v > 1 ? 1 : v;
    b->v[b->nv + k] = (cw_vertex2d){ p[k], { (ox + u * S) / AT, (oy + v * S) / AT }, c[k] };
  }
  for (int k = 1; k + 1 < n; k++) b->i[b->ni++] = (uint32_t)b->nv, b->i[b->ni++] = (uint32_t)(b->nv + k), b->i[b->ni++] = (uint32_t)(b->nv + k + 1);
  b->nv += n;
  VS.sprites++;
}
/* the rock above (x, y) going up: how many tiles thick (to 3), from row `top` (the segment's rock row below it is wedge) */
static float under_thick(const sim *s, float x, float y, float top) {
  int tx = (int)floorf(x), n = 0;
  while (n < 3 && rock_at(s, tx, (int)top - 1 - n)) n++;
  return (y - top) + (float)n;
}
/* the open air below (x, y) going down, in tiles (to 3) */
static float under_air(const sim *s, float x, float y) {
  int tx = (int)floorf(x), ty = (int)floorf(y + 0.01f), n = 0;
  while (n < 3 && !rock_at(s, tx, ty + n) && !(w_in(tx, ty + n) && t_solid(s->t[ty + n][tx]))) n++;
  return (float)n - (y - floorf(y + 0.01f));
}
enum { UN = 64 }; /* (most sample points along one segment) */
typedef struct under_pts { int n; float x[UN + 1], y[UN + 1], d[UN + 1], in[UN + 1], tp[UN + 1]; } under_pts;
static void under_sample(const sim *s, const under_seg *g, under_pts *o) {
  float len = sqrtf((g->xb - g->xa) * (g->xb - g->xa) + (g->yb - g->ya) * (g->yb - g->ya));
  int n = (int)ceilf(len / 0.125f);
  n = n < 2 ? 2 : n > UN ? UN : n;
  o->n = n;
  for (int i = 0; i <= n; i++) {
    float t = (float)i / (float)n, x = g->xa + (g->xb - g->xa) * t, y = g->ya + (g->yb - g->ya) * t;
    float tp = 1; /* a free end (the rock turns up round a rounded corner): the skirt and its cover taper away */
    if (g->taper_a) tp = fminf(tp, smooth01((x - g->xa) / 0.5f));
    if (g->taper_b) tp = fminf(tp, smooth01((g->xb - x) / 0.5f));
    float air = under_air(s, x, y);
    float d = under_drop(x, y, t, g->wedge) * tp;
    d = fminf(d, fmaxf(0, air * 0.3f)); /* (a low gap keeps its height) */
    o->x[i] = x, o->y[i] = y, o->d[i] = d, o->in[i] = 0.16f * tp, o->tp[i] = tp;
  }
}
static void draw_under_skirts(const sim *s) {
  for (int k = 0; k < nund; k++) {
    const under_seg *g = &UND[k];
    under_pts P;
    under_sample(s, g, &P);
    cw_color body = rock_body(g->region, T_SOLID);
    for (int i = 0; i < P.n; i++) {
      if (P.d[i] + P.in[i] + P.d[i + 1] + P.in[i + 1] < 0.01f) continue;
      /* two rows: a feather above (the art shifted half a tile up fades in over the tile's own), the skirt below */
      for (int row = 0; row < 2; row++) {
        float ta = row ? -P.in[i] : -P.in[i] - 0.16f, tb = row ? -P.in[i + 1] : -P.in[i + 1] - 0.16f;
        float ba = row ? P.d[i] : -P.in[i], bb = row ? P.d[i + 1] : -P.in[i + 1];
        cw_vec2 p[4] = { { P.x[i], P.y[i] + ta }, { P.x[i + 1], P.y[i + 1] + tb }, { P.x[i + 1], P.y[i + 1] + bb }, { P.x[i], P.y[i] + ba } };
        cw_vec2 u[4];
        cw_color c[4];
        for (int j = 0; j < 4; j++) {
          u[j] = (cw_vec2){ p[j].x, p[j].y - 0.5f };
          c[j] = corner_colour(body, (int)lroundf(p[j].x), (int)lroundf(p[j].y - 0.1f));
        }
        if (!row) c[0].a = c[1].a = 0;
        rock_poly_uv(g->region, p, u, c, 4);
      }
    }
    /* stalactites: a few short drips of rock where the air below has room */
    float len = fabsf(g->xb - g->xa);
    for (int j = 0; j < (int)(len * 2.0f); j++) {
      float x = fminf(g->xa, g->xb) + ((float)j + 0.5f) * 0.5f;
      uint32_t h = fhash((uint32_t)(x * 2.0f) * 2654435761u, (uint32_t)(g->ya * 8.0f) + 977u);
      if ((h % 100u) >= 18u) continue;
      x += ((float)((h >> 8) & 255) / 255.0f - 0.5f) * 0.3f;
      float t = (x - g->xa) / (g->xb - g->xa);
      if (t < 0.12f || t > 0.88f) continue;
      float y = g->ya + (g->yb - g->ya) * t;
      if (under_air(s, x, y) < 2.0f) continue;
      float d = under_drop(x, y, t, g->wedge), w = 0.1f + 0.1f * (float)((h >> 16) & 255) / 255.0f, l = 0.14f + 0.22f * (float)((h >> 24) & 255) / 255.0f;
      float lean = ((float)((h >> 4) & 15) / 15.0f - 0.5f) * 0.12f;
      /* a drip: wide at the root, a rounded shoulder, a blunt tip */
      cw_vec2 p[5] = { { x - w, y + d - 0.06f }, { x + w, y + d - 0.06f }, { x + w * 0.45f + lean * 0.5f, y + d + l * 0.55f }, { x + lean, y + d + l }, { x - w * 0.4f + lean * 0.5f, y + d + l * 0.6f } };
      cw_vec2 u[5];
      cw_color c[5];
      for (int q = 0; q < 5; q++) u[q] = (cw_vec2){ p[q].x, p[q].y - 0.9f }, c[q] = scalec(corner_colour(body, (int)lroundf(x), (int)lroundf(y)), q == 3 ? 0.88f : 1);
      rock_poly_uv(g->region, p, u, c, 5);
    }
  }
}
/* a strip along the sample points between depths ya (above: into the rock, negative) and yb, colours ca to cb */
static void under_band(const under_pts *P, const float *ya, const float *yb, cw_color ca, cw_color cb) {
  static cw_vertex2d v[(UN + 1) * 2];
  static uint32_t idx[UN * 6];
  for (int i = 0; i <= P->n; i++) {
    v[i * 2] = (cw_vertex2d){ { P->x[i], P->y[i] + ya[i] }, { 0, 0 }, (cw_color){ ca.r, ca.g, ca.b, ca.a * P->tp[i] } };
    v[i * 2 + 1] = (cw_vertex2d){ { P->x[i], P->y[i] + yb[i] }, { 0, 0 }, (cw_color){ cb.r, cb.g, cb.b, cb.a * P->tp[i] } };
  }
  for (int i = 0; i < P->n; i++) {
    uint32_t b = (uint32_t)i * 2, q[6] = { b, b + 2, b + 3, b, b + 3, b + 1 };
    memcpy(idx + i * 6, q, sizeof q);
  }
  cw_r2d_triangles((cw_texture){ 0 }, v, (P->n + 1) * 2, idx, P->n * 6);
}
static cw_color sky_haze(int region);
static void draw_under_shading(const sim *s) {
  for (int k = 0; k < nund; k++) {
    const under_seg *g = &UND[k];
    under_pts P;
    under_sample(s, g, &P);
    cw_color body = rock_body(g->region, T_SOLID), haze = sky_haze(g->region);
    float A[UN + 1], B[UN + 1];
    float thick = 9;
    for (int i = 0; i <= P.n; i++) thick = fminf(thick, under_thick(s, P.x[i], P.y[i], g->top));
    /* the air's haze and its bounce light just inside the edge: the rock sits in the same air as the trees */
    float hb = fminf(0.42f, thick - 0.2f);
    if (hb > 0.1f) {
      for (int i = 0; i <= P.n; i++) A[i] = P.d[i] - hb, B[i] = P.d[i] - 0.03f;
      cw_color h0 = haze, h1 = haze;
      h0.a = 0, h1.a = 0.17f;
      under_band(&P, A, B, h0, h1);
    }
    /* a thin dark rim on the edge, then a feather of a pixel or two outward (no hard cut against the sky) */
    for (int i = 0; i <= P.n; i++) A[i] = P.d[i] - 0.06f, B[i] = P.d[i];
    cw_color r0 = scalec(body, 0.5f), r1 = r0;
    r0.a = 0, r1.a = 0.55f;
    under_band(&P, A, B, r0, r1);
    for (int i = 0; i <= P.n; i++) A[i] = P.d[i], B[i] = P.d[i] + 0.04f;
    cw_color f0 = scalec(body, 0.6f), f1 = f0;
    f0.a = 0.6f, f1.a = 0;
    under_band(&P, A, B, f0, f1);
  }
}
/* the backdrop under a rock ceiling falls into a cave's shade (the wall layer, behind the playfield) */
/* (a grid at half a tile: each point's shade from how near the rock above it is, blurred sideways and down, so a
 * shaft of sky or a ledge's end leaves no hard upright edge) */
static void draw_cave_shade(const sim *s, float x0, float y0, float x1, float y1, int region) {
  enum { GX = 90, GY = 56 };
  static float val[GY][GX], tmp[GY][GX];
  static cw_vertex2d v[GX * GY];
  static uint32_t idx[(GX - 1) * (GY - 1) * 6];
  float gx0 = floorf(x0) - 2, gy0 = floorf(y0) - 1;
  int nx = (int)((x1 + 2 - gx0) * 2) + 1, ny = (int)((y1 + 1 - gy0) * 2) + 1;
  nx = nx > GX ? GX : nx, ny = ny > GY ? GY : ny;
  for (int j = 0; j < ny; j++)
    for (int i = 0; i < nx; i++) {
      float wx = gx0 + (float)i * 0.5f, wy = gy0 + (float)j * 0.5f;
      int tx = (int)floorf(wx), ty = (int)floorf(wy);
      float sh = 1;
      if (!rock_at(s, tx, ty)) {
        int k = 1;
        while (k <= 4 && !rock_at(s, tx, ty - k)) k++;
        float dy = wy - (float)(ty - k + 1);
        float f = 1 - dy / 3.2f;
        sh = k > 4 || f <= 0 ? 0 : f * f;
      }
      val[j][i] = sh;
    }
  for (int pass = 0; pass < 2; pass++) { /* sideways, 1.5 tiles each way, twice; then a little down */
    for (int j = 0; j < ny; j++)
      for (int i = 0; i < nx; i++) {
        float a = 0;
        int n = 0;
        for (int d = -3; d <= 3; d++)
          if (i + d >= 0 && i + d < nx) a += val[j][i + d], n++;
        tmp[j][i] = a / (float)n;
      }
    for (int j = 0; j < ny; j++)
      for (int i = 0; i < nx; i++) val[j][i] = (tmp[j][i] + (j ? tmp[j - 1][i] : tmp[j][i])) * 0.5f;
  }
  cw_color c = toluma(hexc(REGIONS[region].near, 1), 0.05f);
  for (int j = 0; j < ny; j++)
    for (int i = 0; i < nx; i++) {
      cw_color cc = c;
      cc.a = 0.5f * val[j][i];
      v[j * nx + i] = (cw_vertex2d){ { gx0 + (float)i * 0.5f, gy0 + (float)j * 0.5f }, { 0, 0 }, cc };
    }
  int ni = 0;
  for (int j = 0; j + 1 < ny; j++)
    for (int i = 0; i + 1 < nx; i++) {
      uint32_t a = (uint32_t)(j * nx + i), b = a + 1, d = a + (uint32_t)nx, e = d + 1;
      if (val[j][i] + val[j][i + 1] + val[j + 1][i] + val[j + 1][i + 1] < 0.01f) continue;
      uint32_t q[6] = { a, b, e, a, e, d };
      memcpy(idx + ni, q, sizeof q);
      ni += 6;
    }
  if (ni) cw_r2d_triangles((cw_texture){ 0 }, v, nx * ny, idx, ni);
}

/* a dark rim along a wedge's face, as the tiles' bevels darken their edges */
static void wedge_rim(cw_vec2 a, cw_vec2 b, float nx, float ny, cw_color body) {
  cw_color e = scalec(body, 0.5f), i = e;
  e.a = 0.6f, i.a = 0;
  const float w = 0.13f;
  cw_vertex2d v[4] = { { a, { 0, 0 }, e }, { b, { 0, 0 }, e }, { { b.x + nx * w, b.y + ny * w }, { 0, 0 }, i }, { { a.x + nx * w, a.y + ny * w }, { 0, 0 }, i } };
  uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
  cw_r2d_triangles((cw_texture){ 0 }, v, 4, idx, 6);
}
/* a round fillet in air tile (tx, ty) at its corner (cx, cy) (one of its four), rock on both sides of the corner */
static void fillet(const sim *s, int tx, int ty, int cx, int cy, cw_color body) {
  const float R = 30.0f / 64.0f;
  float sx = cx == tx ? 1 : -1, sy = cy == ty ? 1 : -1; /* into the tile */
  cw_vec2 p[8];
  int n = 0;
  p[n++] = (cw_vec2){ (float)cx, (float)cy };
  for (int k = 0; k <= 6; k++) { /* the arc round (cx + sx R, cy + sy R), from the side wall to the ceiling */
    float a = (float)k / 6 * 1.5707963f;
    p[n++] = (cw_vec2){ (float)cx + sx * R - sx * R * cosf(a), (float)cy + sy * R - sy * R * sinf(a) };
  }
  cw_color c[8];
  for (int i = 0; i < n; i++) c[i] = corner_colour(body, cx, cy);
  rock_poly(tile_region(s, tx, ty), tx, ty, 0, p, c, n);
}

enum { Z_ROCK, Z_DECAL, Z_SUPPORT, Z_TRIM, Z_PROP, Z_THINGS }; /* the tiles layer's bands (draw_tiles, view_draw) */
static void draw_tiles(const sim *s, float x0, float y0, float x1, float y1, float t) {
  int tx0 = (int)floorf(x0) - 1, ty0 = (int)floorf(y0) - 1, tx1 = (int)ceilf(x1) + 1, ty1 = (int)ceilf(y1) + 1;
  nrb = 0, nund = 0;
  rock_region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  /* shaping under overhangs first: it says which tips must keep a square corner where a wedge meets them */
  for (int y = 0; y < SH; y++) memset(keep_sq[y], 0, SW);
  kx0 = tx0, ky0 = ty0;
  if (!perf_off("shape"))
    for (int y = ty0; y <= ty1; y++)
      for (int x = tx0 - 6; x <= tx1 + 6;) {
        if (rock_at(s, x, y) || !rock_at(s, x, y - 1)) { x++; continue; }
        int a = x, b = x;
        while (!rock_at(s, b + 1, y) && rock_at(s, b + 1, y - 1)) b++;
        x = b + 1;
        bool lcon = rock_at(s, a - 1, y), rcon = rock_at(s, b + 1, y);
        int w = b - a + 1;
        cw_color body = rock_body(tile_region(s, a < 0 ? 0 : a, y), T_SOLID);
        bool lf = lcon, rf = rcon; /* concave corners still to fillet */
        for (int side = 0; side < 2; side++) {
          if (side == 0 ? !(rcon && !lcon) : !(lcon && !rcon)) continue;
          /* the step's face: the rock beside the run reaches down to row y + h */
          int cx = side == 0 ? b + 1 : a - 1, h = 0;
          while (h < 4 && rock_at(s, cx, y + h)) h++;
          if (h < 1 || h > 3) continue;
          int L = 2 * h + 1;
          L = L > w ? w : L > 5 ? 5 : L;
          float k = (float)h / (float)L;
          /* descending toward the step (side 0: to the right) from (xa, y): the line and the tiles it covers */
          float xa = side == 0 ? (float)(b + 1 - L) : (float)(a + L), kk = side == 0 ? k : -k;
          bool ok = true;
          for (int i = 0; i < L && ok; i++) {
            int tx = side == 0 ? b - i : a + i;
            float edge = side == 0 ? (float)(tx + 1) : (float)tx, ly = (float)y + (edge - xa) * kk;
            for (int ty = y; (float)ty < ly - 1e-4f && ok; ty++) ok = empty_at(s, tx, ty);
          }
          if (!ok) continue;
          for (int i = 0; i < L; i++) {
            int tx = side == 0 ? b - i : a + i;
            for (int ty = y; ty < y + h; ty++) wedge_piece(s, tx, ty, xa, (float)y, kk, body);
          }
          cw_vec2 pa = { xa, (float)y }, pb = { (float)cx + (side == 0 ? 0 : 1), (float)(y + h) };
          float ex = pb.x - pa.x, ey = pb.y - pa.y, el = sqrtf(ex * ex + ey * ey);
          float nx = side == 0 ? ey / el : -ey / el, ny = side == 0 ? -ex / el : ex / el; /* (into the rock) */
          if (ny > 0) nx = -nx, ny = -ny;
          if (perf_off("under")) wedge_rim(pa, pb, nx, ny, body);
          else under_add(pa.x, pa.y, pb.x, pb.y, (float)y, tile_region(s, a < 0 ? 0 : a, y - 1 < 0 ? 0 : y - 1), false, false, true);
          (void)nx;
          if (side == 0) rf = false; else lf = false;
        }
        if (lf && empty_at(s, a, y)) fillet(s, a, y, a, y, body);
        if (rf && empty_at(s, b, y)) fillet(s, b, y, b + 1, y, body);
      }
  for (int y = ty0; y <= ty1; y++)
    for (int x = tx0; x <= tx1; x++) {
      if (!w_in(x, y)) continue;
      int tt = s->t[y][x];
      if (!t_solid(tt) || tt == T_BOSSDOOR || tt == T_SEAL) continue; /* (the doors: drawn in the effects layer) */
      int region = tile_region(s, x, y);
      bool o_up = open_tile(s->t[y - 1 < 0 ? 0 : y - 1][x]), o_r = x + 1 < TW && open_tile(s->t[y][x + 1]);
      bool o_dn = y + 1 < TH && open_tile(s->t[y + 1][x]), o_l = x > 0 && open_tile(s->t[y][x - 1]);
      int mask = (o_up ? 1 : 0) | (o_r ? 2 : 0) | (o_dn ? 4 : 0) | (o_l ? 8 : 0);
      int kx = x - kx0, ky = y - ky0;
      if (kx >= 0 && ky >= 0 && kx < SW && ky < SH) mask &= ~keep_sq[ky][kx];
      cw_color body = rock_body(region, tt);
      cw_vec2 p[4] = { { (float)x, (float)y }, { (float)x + 1, (float)y }, { (float)x + 1, (float)y + 1 }, { (float)x, (float)y + 1 } };
      cw_color c[4];
      for (int k = 0; k < 4; k++) c[k] = corner_colour(body, (int)p[k].x, (int)p[k].y);
      rock_poly(region, x, y, mask, p, c, 4);
    }
  /* the flat undersides the wedges left: runs of rock over open air, each end tapering where the rock turns up round a
   * rounded corner (and running on where a wedge or a wall carries it) */
  if (!perf_off("under")) {
    for (int y = ty0; y <= ty1 + 1; y++)
      for (int x = tx0 - 6; x <= tx1 + 6;) {
        int kx = x - kx0, ky = y - 1 - ky0;
        bool kept = kx >= 0 && ky >= 0 && kx < SW && ky < SH && (keep_sq[ky][kx] & 4);
        if (!w_in(x, y) || rock_at(s, x, y) || !rock_at(s, x, y - 1) || kept) { x++; continue; }
        int a = x, b = x;
        for (;;) {
          int nx = b + 1, nkx = nx - kx0;
          bool nk = nkx >= 0 && ky >= 0 && nkx < SW && ky < SH && (keep_sq[ky][nkx] & 4);
          if (!w_in(nx, y) || rock_at(s, nx, y) || !rock_at(s, nx, y - 1) || nk || tile_region(s, nx, y - 1) != tile_region(s, a, y - 1)) break;
          b = nx;
        }
        x = b + 1;
        under_add((float)a, (float)y, (float)(b + 1), (float)y, (float)y, tile_region(s, a, y - 1), !rock_at(s, a - 1, y - 1) && !keep_has(a, y - 1, 8), !rock_at(s, b + 1, y - 1) && !keep_has(b, y - 1, 2), false);
      }
    draw_under_skirts(s);
  }
  for (int k = 0; k < nrb; k++)
    if (RBS[k].ni) cw_r2d_triangles(A.rock[RBS[k].region], RBS[k].v, RBS[k].nv, RBS[k].i, RBS[k].ni);
  /* the tiles layer is drawn in bands of z, each band's art from one atlas array, so the sort groups them into few
   * batches: the painted art (mipmapped pages) and the plain art (rock trim, lips, ledges, thorns) would otherwise
   * alternate draw by draw. Each band draws over the one below it, as the submission order did before. */
  cw_r2d_set_z(Z_DECAL);
  /* features set into the rock two tiles deep or more (scenery.c): no stretch of rock one repeating pattern */
  for (int y = ty0; y <= ty1 && !perf_off("decal"); y++)
    for (int x = tx0; x <= tx1; x++) {
      if (!w_in(x, y) || rockin[y][x] < 2 || !t_solid(s->t[y][x]) || s->t[y][x] == T_BOSSDOOR || s->t[y][x] == T_SEAL) continue;
      uint32_t h = fhash((uint32_t)x * 2654435761u, (uint32_t)y * 40503u + 7u);
      if ((h % 100u) >= 16u) continue;
      int region = tile_region(s, x, y);
      scenery_decal(region_material(region), (float)x + 0.5f, (float)y + 0.5f, h / 100u, corner_colour(rock_body(region, s->t[y][x]), x, y), rockin[y][x] >= 3 ? 3.6f : 2.0f);
      VS.sprites++;
    }
  if (nund) draw_under_shading(s); /* the undersides shaded */
  /* what lies on the rock: lips, cracks; ledges, thorns, molten channels (what holds a ledge: the band under it) */
  cw_r2d_set_z(Z_TRIM);
  for (int y = ty0; y <= ty1; y++)
    for (int x = tx0; x <= tx1; x++) {
      if (!w_in(x, y)) continue;
      int tt = s->t[y][x];
      int region = tile_region(s, x, y);
      const region_info *g = &REGIONS[region];
      int m = region_material(region);
      if (t_solid(tt)) {
        if (tt == T_BOSSDOOR || tt == T_SEAL) continue;
        bool o_up = open_tile(s->t[y - 1 < 0 ? 0 : y - 1][x]), o_r = x + 1 < TW && open_tile(s->t[y][x + 1]), o_l = x > 0 && open_tile(s->t[y][x - 1]);
        if (tt == T_CRACKED) { /* the cracks show */
          cw_vec2 a = v2((float)x + 0.15f, (float)y + 0.3f), b = v2((float)x + 0.5f, (float)y + 0.55f), c = v2((float)x + 0.85f, (float)y + 0.35f);
          limb(a, b, 0.03f, 0.02f, rgba(0.15f, 0.1f, 0.08f, 0.8f));
          limb(b, c, 0.02f, 0.015f, rgba(0.15f, 0.1f, 0.08f, 0.8f));
          limb(b, v2((float)x + 0.45f, (float)y + 0.95f), 0.025f, 0.01f, rgba(0.15f, 0.1f, 0.08f, 0.8f));
        }
        if (o_up && tt != T_CRACKED) { /* the walkable lip: the brightest value in the scene's ground */
          int v = (x * 7 + y * 3) & 3;
          /* over a rounded corner the lip starts in from the edge, following the curve */
          float l0 = o_l ? 0.28f : 0, l1 = o_r ? 0.28f : 0;
          cw_r2d_sprite(&(cw_sprite){ .texture = A.lip[m], .src = { (float)(v * TILE_PX) + l0 * TILE_PX, 0, (1 - l0 - l1) * TILE_PX, 40 },
                                      .pos = { (float)x + l0, (float)y - 12.0f / 64.0f }, .size = { 1.0f - l0 - l1, 40.0f / 64.0f }, .color = hexc(g->top, 1) });
          VS.sprites++;
        }
      } else if (tt == T_ONEWAY) {
        bool l = x > 0 && s->t[y][x - 1] == T_ONEWAY, r = x + 1 < TW && s->t[y][x + 1] == T_ONEWAY;
        if (!l && !flat_props()) { /* what holds the ledge up (scenery.c): brackets, chains or roots */
          int b = x;
          while (b + 1 < TW && s->t[y][b + 1] == T_ONEWAY) b++;
          int cl = 0, cr = 0;
          for (int k = 1; k <= 12 && !cl; k++) if (y - k >= 0 && t_solid(s->t[y - k][x])) cl = k;
          for (int k = 1; k <= 12 && !cr; k++) if (y - k >= 0 && t_solid(s->t[y - k][b])) cr = k;
          cw_r2d_set_z(Z_SUPPORT);
          scenery_ledge(x, b, y, x > 0 && t_solid(s->t[y][x - 1]), b + 1 < TW && t_solid(s->t[y][b + 1]), cl, cr, m, hexc(g->ground, 1));
          cw_r2d_set_z(Z_TRIM);
        }
        int piece = !l ? 0 : !r ? 2 : 1;
        cw_r2d_sprite(&(cw_sprite){ .texture = A.ledge[m], .src = { (float)(piece * TILE_PX), 0, TILE_PX, 28 }, .pos = { (float)x, (float)y },
                                    .size = { 1.0f, 28.0f / 64.0f }, .color = mixc(hexc(g->ground, 1), hexc(g->top, 1), 0.55f) });
        VS.sprites++;
      } else if (tt == T_SPIKE && (region == R_FORGE || region == R_CLOCK)) { /* a molten channel, flowing, glowing */
        float fl = t * 0.35f;
        if ((x % 4) == 0) light((float)x + 0.5f, (float)y + 0.2f, 4.5f, rgba(1, 0.55f, 0.2f, 1), 0.55f, false);
        glowing(2.2f);
        cw_r2d_sprite(&(cw_sprite){ .texture = A.molten, .src = { fl * 64.0f + (float)(x % 4) * 16.0f, 0, TILE_PX, 40 }, .pos = { (float)x, (float)y + 0.25f },
                                    .size = { 1.0f, 0.75f }, .color = rgba(1, 0.62f, 0.22f, 1) });
        glowing(1);
        VS.sprites++;
      } else if (tt == T_SPIKE) {
        cw_r2d_sprite(&(cw_sprite){ .texture = A.thorns, .pos = { (float)x, (float)y + 1 - 40.0f / 64.0f }, .size = { 1.0f, 40.0f / 64.0f },
                                    .color = mixc(hexc(g->accent, 1), rgba(0.95f, 0.3f, 0.35f, 1), 0.65f) });
        VS.sprites++;
      }
    }
}

/* drops: a hole through a room's floor (a trapdoor down) falls away into the dark, with mist low in it and roots,
 * icicles, chains or weed hanging from the floor's edge and the bridge, never the sky's bands through a window; a hole
 * through a room's ceiling darkens up into its shaft */
static void draw_drops(const sim *s, float x0, float x1, float y0, float y1, float t) {
  int tx0 = (int)floorf(x0) - 1, tx1 = (int)ceilf(x1) + 1;
  for (int cy = (int)floorf(y0 / CELL_H) - 1; cy <= (int)(y1 / CELL_H) + 1; cy++) {
    if (cy < 0 || cy >= GH) continue;
    for (int edge = 0; edge < 2; edge++) { /* 0: a room's bottom row (a drop), 1: a room's top row (a shaft up) */
      int y = edge == 0 ? cy * CELL_H + CELL_H - 1 : cy * CELL_H;
      for (int x = tx0; x <= tx1;) {
        if (!w_in(x, y) || rock_at(s, x, y) || s->t[y][x] == T_BOSSDOOR || s->t[y][x] == T_SEAL) { x++; continue; }
        int cr = s->w->cell_room[cy][x / CELL_W];
        const room *rm = cr != 0xffff ? &s->w->rooms[cr] : NULL;
        if (!rm || (edge == 0 ? (rm->y + rm->h) * CELL_H - 1 : rm->y * CELL_H) != y) { x++; continue; }
        int a = x;
        while (x <= tx1 + 8 && w_in(x, y) && !rock_at(s, x, y)) x++;
        int b = x - 1, region = rm->region;
        const region_info *g = &REGIONS[region];
        cw_color dk = toluma(hexc(g->ground, 1), 0.035f), clear = dk;
        clear.a = 0;
        float fa = (float)a, fb = (float)b + 1;
        if (edge == 0) {
          /* the gradient: a dusk leaning to the region's complementary accent under the bridge (the far air's colour), falling to near black at the room's edge */
          float ya = (float)y - 1.0f, ym = (float)y + 0.45f, yb = (float)y + 1.02f;
          cw_color hi = toluma(mixc(hexc(g->near, 1), comp_accent(region), 0.85f), 0.22f), mid = toluma(mixc(hexc(g->near, 1), comp_accent(region), 0.75f), 0.13f);
          hi.a = 0.96f, mid.a = 1;
          cw_vertex2d v[8] = { { { fa, ya }, { 0, 0 }, hi }, { { fb, ya }, { 0, 0 }, hi }, { { fb, ym }, { 0, 0 }, mid }, { { fa, ym }, { 0, 0 }, mid },
                               { { fb, yb }, { 0, 0 }, dk }, { { fa, yb }, { 0, 0 }, dk } };
          uint32_t idx[12] = { 0, 1, 2, 0, 2, 3, 3, 2, 4, 3, 4, 5 };
          cw_r2d_triangles((cw_texture){ 0 }, v, 6, idx, 12);
          /* the hanging things: from the bridge (one-way tiles over the hole) and from the floor's edges */
          int mat = region_material(region);
          cw_color hc = toluma(hexc(g->ground, 1), 0.045f); /* (silhouettes against the dusk) */
          for (int hx = a - 1; hx <= b + 1; hx++) {
            bool bridge = hx >= a && hx <= b && w_in(hx, y - 1) && s->t[y - 1][hx] == T_ONEWAY;
            bool rim = (hx == a - 1 || hx == b + 1) && rock_at(s, hx, y - 1);
            if (!bridge && !rim) continue;
            for (int k = 0; k < (rim ? 2 : 1); k++) {
              uint32_t hsh = fhash((uint32_t)hx * 2654435761u, (uint32_t)(y * 3 + k));
              float px = rim ? (hx == a - 1 ? fa + 0.05f + 0.12f * (float)k : fb - 0.05f - 0.12f * (float)k) : (float)hx + 0.2f + 0.6f * (float)(hsh & 255) / 255.0f;
              float top = bridge ? (float)y - 1 + 0.42f : (float)y - 0.1f, len = 0.5f + 1.1f * (float)((hsh >> 8) & 255) / 255.0f;
              if (!bridge && (hsh & 1)) continue;
              float sway = 0.06f * sinf(t * 1.3f + (float)hx);
              if (mat == MAT_CRYSTAL) { /* icicles and shards */
                cw_vec2 q[3] = { { px - 0.09f, top }, { px + 0.09f, top }, { px + sway, top + len * 0.7f } };
                cw_r2d_polygon(q, 3, mixc(hc, rgba(0.7f, 0.85f, 1, 1), 0.25f));
              } else if (mat == MAT_BRASS) { /* chains */
                for (float cyy = top; cyy < top + len; cyy += 0.16f) cw_r2d_circle_lines(v2(px, cyy + 0.08f), 0.05f, 0.025f, 8, hc);
              } else if (mat == MAT_CORAL) { /* weed */
                limb(v2(px, top), v2(px + sway * 3, top + len * 0.5f), 0.05f, 0.04f, hc);
                limb(v2(px + sway * 3, top + len * 0.5f), v2(px - sway * 2, top + len), 0.04f, 0.015f, hc);
              } else if (mat == MAT_CLOUD) { /* wisps */
                cw_color wc = toluma(hexc(g->sky, 1), 0.5f);
                wc.a = 0.35f;
                glow(px + sway * 2, top + len * 0.5f, 0.35f + 0.25f * len, wc);
              } else { /* roots: a crooked strand and a fork */
                cw_vec2 r0 = v2(px, top), r1 = v2(px + 0.12f + sway, top + len * 0.45f), r2 = v2(px - 0.05f + sway * 2, top + len);
                limb(r0, r1, 0.045f, 0.03f, hc);
                limb(r1, r2, 0.03f, 0.01f, hc);
                if (len > 1) limb(r1, v2(r1.x + 0.25f, r1.y + 0.35f), 0.02f, 0.008f, hc);
              }
            }
          }
          /* mist low in the drop, drifting */
          cw_color mc = toluma(mixc(hexc(g->sky, 1), comp_accent(region), 0.7f), 0.5f);
          for (int k = 0; k < (b - a + 3) / 2; k++) {
            float ph = (float)k * 1.7f + (float)a, mx = fa + fmodf((float)k * 1.37f + t * 0.25f + ph * 0.1f, fb - fa + 1) - 0.5f;
            cw_color c = mc;
            c.a = 0.28f + 0.08f * sinf(t * 0.7f + ph);
            cw_r2d_sprite(&(cw_sprite){ .texture = A.soft, .pos = { mx, (float)y - 0.05f + 0.12f * sinf(t * 0.5f + ph) }, .size = { 2.6f, 0.7f },
                                        .pivot = { 0.5f, 0.5f }, .color = c });
          }
        } else {
          float ya = (float)y, ym = (float)y + 0.6f, yb = (float)y + 2.4f; /* (inside the room: the room above draws its own drop) */
          cw_color mid = dk;
          mid.a = 0.9f;
          cw_vertex2d v[6] = { { { fa, ya }, { 0, 0 }, dk }, { { fb, ya }, { 0, 0 }, dk }, { { fb, ym }, { 0, 0 }, mid }, { { fa, ym }, { 0, 0 }, mid },
                               { { fb, yb }, { 0, 0 }, clear }, { { fa, yb }, { 0, 0 }, clear } };
          uint32_t idx[12] = { 0, 1, 2, 0, 2, 3, 3, 2, 4, 3, 4, 5 };
          cw_r2d_triangles((cw_texture){ 0 }, v, 6, idx, 12);
        }
      }
    }
  }
}

/* doors that are shut by a warden, and the heart's seal: bright bars of light */
static void draw_barriers(const sim *s, float x0, float y0, float x1, float y1, float t) {
  for (int y = (int)y0 - 1; y <= (int)y1 + 1; y++)
    for (int x = (int)x0 - 1; x <= (int)x1 + 1; x++) {
      if (!w_in(x, y)) continue;
      int tt = s->t[y][x];
      if (tt != T_BOSSDOOR && tt != T_SEAL) continue;
      cw_color c = tt == T_SEAL ? rgba(1, 0.8f, 0.35f, 1) : rgba(0.9f, 0.35f, 1, 1);
      float pulse = 0.75f + 0.25f * sinf(t * 4 + (float)(x + y) * 0.7f);
      cw_r2d_rect((cw_rect){ (float)x + 0.15f, (float)y, 0.7f, 1 }, scalec(c, 0.55f * pulse));
      glow((float)x + 0.5f, (float)y + 0.5f, 1.1f, scalec(c, 0.35f * pulse));
    }
}

/* ── props and lamps ── */
/* what holds a one-way ledge up (placeholder art): a chain hanging from the rock to the ledge's end (HOLD_CEIL, from
 * e->y down arg tiles), a post standing up to it (HOLD_FLOOR, from e->y up arg tiles), a bracket from a wall (HOLD_WALL) */
static void draw_support(const ent *e, const region_info *g) {
  if (!flat_props()) { /* painted (scenery.c); the shapes below stand in under LANTERNFALL_PROPS_FLAT */
    scenery_support(e->hold, e->x, e->y, e->arg, hexc(g->ground, 1));
    return;
  }
  float x = e->x, y = e->y, len = (float)e->arg;
  cw_color iron = mixc(hexc(g->ground, 1), rgba(0.25f, 0.24f, 0.26f, 1), 0.6f), wood = mixc(hexc(g->ground, 1), rgba(0.45f, 0.32f, 0.2f, 1), 0.5f);
  if (e->hold & HOLD_CEIL) {
    for (float k = 0; k < len; k += 0.5f) cw_r2d_round_rect((cw_rect){ x - 0.09f, y + k + 0.04f, 0.18f, 0.42f }, 0.08f, 3, scalec(iron, (int)(k * 2) & 1 ? 0.85f : 1));
  } else if (e->hold & HOLD_FLOOR) {
    cw_r2d_rect((cw_rect){ x - 0.13f, y - len, 0.26f, len }, wood);
    cw_r2d_rect((cw_rect){ x - 0.3f, y - len, 0.6f, 0.18f }, scalec(wood, 0.8f));
  } else {
    float s = (e->hold & HOLD_WALL_L) ? -1.0f : 1.0f; /* (the wall is on side s) */
    cw_vec2 p[3] = { v2(x + s * 0.5f, y), v2(x - s * 0.6f, y), v2(x + s * 0.5f, y + len * 0.6f) };
    cw_r2d_polygon(p, 3, iron);
  }
}

/* a region's landmark: its beacon tower painted in the region's own building (scenery.c), the lamp lit in its accent;
 * arg is the region. Big enough to know the room by, and marked on the map. The shapes below stand in under
 * LANTERNFALL_PROPS_FLAT. */
static void draw_landmark(const ent *e, const region_info *g, float t) {
  float x = e->x, y = e->y, lx, ly;
  if (!flat_props() && scenery_landmark((int)(g - REGIONS), x, y, t, &lx, &ly)) { /* (painted: scenery.c) */
    light(lx, ly, 10, hexc(g->accent, 1), 0.85f * (0.88f + 0.12f * sinf(t * 2.3f + x)), true);
    return;
  }
  cw_color stone = mixc(hexc(g->ground, 1), rgba(0.62f, 0.6f, 0.56f, 1), 0.35f), acc = hexc(g->accent, 1);
  cw_r2d_rect((cw_rect){ x - 2.2f, y - 0.6f, 4.4f, 0.6f }, scalec(stone, 0.8f));
  cw_r2d_rect((cw_rect){ x - 1.6f, y - 1.2f, 3.2f, 0.6f }, scalec(stone, 0.9f));
  cw_vec2 shaft[4] = { v2(x - 1.0f, y - 1.2f), v2(x + 1.0f, y - 1.2f), v2(x + 0.6f, y - 7.6f), v2(x - 0.6f, y - 7.6f) };
  cw_r2d_polygon(shaft, 4, stone);
  for (int k = 0; k < 4; k++) cw_r2d_rect((cw_rect){ x - 0.9f + 0.08f * (float)k, y - 2.4f - 1.4f * (float)k, 1.8f - 0.16f * (float)k, 0.12f }, scalec(stone, 0.7f));
  cw_r2d_rect((cw_rect){ x - 1.0f, y - 8.0f, 2.0f, 0.4f }, scalec(stone, 0.75f));
  cw_vec2 roof[3] = { v2(x - 1.1f, y - 9.6f), v2(x + 1.1f, y - 9.6f), v2(x, y - 10.8f) };
  cw_r2d_polygon(roof, 3, scalec(stone, 0.75f));
  float fl = 0.85f + 0.15f * sinf(t * 2.3f + x);
  glowing(2.4f);
  cw_r2d_round_rect((cw_rect){ x - 0.7f, y - 9.6f, 1.4f, 1.6f }, 0.3f, 6, scalec(acc, fl));
  glowing(1);
  light(x, y - 8.8f, 10, acc, 0.85f * fl, true);
}

/* LANTERNFALL_PROPS_FLAT=1 (development): the props as the old drawn shapes */
static bool flat_props(void) {
  static int f = -1;
  if (f < 0) f = getenv("LANTERNFALL_PROPS_FLAT") != NULL;
  return f;
}
static void draw_prop(const ent *e, const region_info *g, float t) {
  float x = e->x, y = e->y;
  bool painted = !flat_props() && scenery_prop(e->sub, e->arg, x, y, (int)(g - REGIONS), t); /* (scenery.c) */
  if (painted && e->sub != PR_MACHINE) return;
  cw_color leaf = mixc(hexc(g->top, 1), hexc(g->accent, 1), 0.3f), dark = hexc(g->ground, 1), acc = hexc(g->accent, 1);
  float sway = sinf(t * 1.3f + x * 0.7f) * 0.06f;
  switch (e->sub) {
  case 0: /* a tuft of tall grass */
    for (int k = 0; k < 4; k++) {
      float bx = x - 0.3f + (float)k * 0.2f, h = 0.5f + 0.15f * (float)((k * 5 + (int)x) % 3);
      limb(v2(bx, y), v2(bx + sway * 4 + (float)(k - 2) * 0.05f, y - h), 0.05f, 0.01f, scalec(leaf, 0.85f + 0.05f * (float)k));
    }
    break;
  case 1: /* a mushroom cluster with glowing caps */
    for (int k = 0; k < 3; k++) {
      float bx = x - 0.25f + (float)k * 0.25f, h = 0.3f + 0.12f * (float)k;
      limb(v2(bx, y), v2(bx, y - h), 0.04f, 0.035f, rgba(0.92f, 0.88f, 0.8f, 1));
      cw_r2d_arc(v2(bx, y - h), 0, 0.14f + 0.03f * (float)k, -1.5708f, 1.5708f, 12, acc);
    }
    break;
  case 2: /* a rock */
    cw_r2d_circle(v2(x, y - 0.05f), 0.32f, 10, scalec(dark, 1.25f));
    cw_r2d_circle(v2(x - 0.08f, y - 0.14f), 0.16f, 8, scalec(dark, 1.5f));
    break;
  case 3: /* a fern */
    for (int k = -2; k <= 2; k++) limb(v2(x, y), v2(x + (float)k * 0.22f + sway * 3, y - 0.55f + fabsf((float)k) * 0.12f), 0.05f, 0.015f, leaf);
    break;
  case 4: /* crystals */
    for (int k = 0; k < 3; k++) {
      float bx = x - 0.2f + (float)k * 0.2f, h = 0.35f + 0.2f * (float)(k == 1);
      cw_vec2 p[3] = { { bx - 0.09f, y }, { bx + 0.09f, y }, { bx + (float)(k - 1) * 0.05f, y - h } };
      cw_r2d_polygon(p, 3, mixc(acc, rgba(1, 1, 1, 1), 0.3f));
    }
    break;
  case 5: /* flowers */
    for (int k = 0; k < 3; k++) {
      float bx = x - 0.25f + (float)k * 0.25f, h = 0.35f + 0.1f * (float)k;
      limb(v2(bx, y), v2(bx + sway * 3, y - h), 0.025f, 0.02f, scalec(leaf, 0.8f));
      cw_r2d_circle(v2(bx + sway * 3, y - h), 0.09f, 8, k == 1 ? acc : mixc(acc, rgba(1, 1, 1, 1), 0.5f));
    }
    break;
  case PR_PIPE: { /* a steel pipe down from the ceiling: flanges, a valve, a spout breathing steam */
    float len = (float)e->arg * 0.6f + 0.4f;
    cw_color steel = rgba(0.42f, 0.5f, 0.6f, 1);
    cw_r2d_rect((cw_rect){ x - 0.16f, y, 0.32f, len }, steel);
    cw_r2d_rect((cw_rect){ x - 0.06f, y, 0.07f, len }, rgba(0.68f, 0.76f, 0.85f, 1)); /* its lit edge */
    for (float k = 0.5f; k < len; k += 1.1f) cw_r2d_rect((cw_rect){ x - 0.24f, y + k, 0.48f, 0.12f }, scalec(steel, 0.75f));
    cw_r2d_circle_lines(v2(x, y + len * 0.6f), 0.22f, 0.06f, 10, rgba(0.8f, 0.3f, 0.2f, 1));
    limb(v2(x, y + len), v2(x + 0.35f, y + len + 0.3f), 0.15f, 0.13f, steel);
    break;
  }
  case PR_MACHINE: { /* a machine: a riveted housing, a turning gear, a piston, a furnace mouth or a pilot light */
    uint8_t v = e->arg;
    float wd = 2.0f + (float)(v & 3) * 0.3f, ht = 1.1f + (float)((v >> 2) & 3) * 0.25f, spin = t * (0.6f + (float)(v & 1)) * ((v & 8) ? 1 : -1);
    cw_color steel = rgba(0.4f, 0.47f, 0.56f, 1), brass = mixc(acc, rgba(0.8f, 0.62f, 0.3f, 1), 0.6f);
    cw_vec2 gc = v2(x + ((v & 16) ? 0.6f : -0.6f), y - ht - 0.7f);
    for (int k = 0; k < 10 && !painted; k++) { /* the gear's teeth, then its body and hub */
      float a = spin + (float)k * 0.6283f;
      limb(gc, v2(gc.x + cosf(a) * 1.0f, gc.y + sinf(a) * 1.0f), 0.13f, 0.13f, scalec(brass, 0.8f));
    }
    if (!painted) {
      cw_r2d_circle(gc, 0.85f, 20, brass);
      cw_r2d_circle(gc, 0.55f, 16, scalec(brass, 0.7f));
      cw_r2d_circle(gc, 0.2f, 10, rgba(0.9f, 0.85f, 0.7f, 1));
      float pump = 0.25f * sinf(t * 2.4f + x);
      cw_r2d_rect((cw_rect){ x - wd * 0.15f, y - ht - 1.5f + pump, 0.22f, 1.5f }, rgba(0.75f, 0.8f, 0.86f, 1)); /* the piston */
      cw_r2d_round_rect((cw_rect){ x - wd * 0.5f, y - ht, wd, ht }, 0.12f, 4, steel);
      cw_r2d_rect((cw_rect){ x - wd * 0.5f, y - ht, wd, 0.12f }, rgba(0.62f, 0.7f, 0.8f, 1));
      for (int k = 0; k < 4; k++) cw_r2d_circle(v2(x - wd * 0.4f + (float)k * wd * 0.27f, y - ht + 0.3f), 0.05f, 6, rgba(0.75f, 0.8f, 0.85f, 1));
    }
    if (g->accent == REGIONS[R_FORGE].accent) { /* a furnace mouth, glowing */
      glowing(2.4f);
      cw_r2d_round_rect((cw_rect){ x - 0.4f, y - ht * 0.6f, 0.8f, ht * 0.45f }, 0.15f, 4, rgba(1, 0.6f, 0.2f, 1));
      glowing(1);
    }
    glowing(2.6f); /* a pilot light: the cool accent */
    cw_r2d_circle(v2(x + wd * 0.35f, y - ht + 0.32f), 0.09f, 8, rgba(0.45f, 0.75f, 1, 1));
    glowing(1);
    break;
  }
  case PR_TREE: { /* a tree of the gardens: a leaning trunk, branches, a crown of leaf masses and blossom */
    uint8_t v = e->arg;
    float h = 3.0f + (float)(v & 3) * 0.45f, lean = ((float)((v >> 2) & 3) - 1.5f) * 0.18f, sw = sinf(t * 0.9f + x) * 0.05f;
    cw_color bark = mixc(dark, rgba(0.35f, 0.24f, 0.18f, 1), 0.5f), lf = mixc(leaf, rgba(0.35f, 0.62f, 0.3f, 1), 0.35f);
    cw_vec2 top = v2(x + lean * h + sw, y - h);
    limb(v2(x, y), top, 0.3f, 0.14f, bark);
    limb(v2(x + lean * h * 0.5f, y - h * 0.55f), v2(x + lean * h * 0.5f + 1.1f, y - h * 0.8f), 0.1f, 0.05f, bark);
    limb(v2(x + lean * h * 0.6f, y - h * 0.65f), v2(x + lean * h * 0.6f - 1.0f, y - h * 0.92f), 0.09f, 0.04f, bark);
    for (int k = 0; k < 7; k++) {
      float a = (float)k * 0.9f + (float)v, r = 0.6f + 0.25f * (float)((v + k) % 3);
      cw_vec2 c = v2(top.x + cosf(a) * 1.0f, top.y + sinf(a) * 0.55f + 0.1f);
      cw_r2d_circle(c, r, 14, scalec(lf, 0.82f + 0.06f * (float)(k % 3)));
      cw_r2d_circle(v2(c.x - 0.15f, c.y - 0.2f), r * 0.6f, 12, scalec(lf, 1.08f)); /* the lit side */
    }
    for (int k = 0; k < 6; k++) cw_r2d_circle(v2(top.x + cosf((float)k * 2.1f + (float)v) * 1.3f, top.y + sinf((float)k * 1.7f) * 0.7f), 0.1f, 6, acc);
    break;
  }
  case PR_CLUSTER: { /* a cluster of crystals taller than the hero, faceted, glowing a little from within */
    uint8_t v = e->arg;
    cw_color cc = mixc(acc, rgba(1, 1, 1, 1), 0.25f);
    for (int k = 0; k < 5; k++) {
      float bx = x - 1.0f + (float)k * 0.5f, hgt = 1.0f + (float)((v + k * 3) % 5) * 0.4f, lean = ((float)((v >> k) & 3) - 1.5f) * 0.25f, w = 0.22f + 0.05f * (float)(k & 1);
      cw_vec2 l[3] = { v2(bx - w, y), v2(bx, y), v2(bx + lean, y - hgt) }, r[3] = { v2(bx, y), v2(bx + w, y), v2(bx + lean, y - hgt) };
      glowing(1.25f);
      cw_r2d_polygon(l, 3, cc);
      cw_r2d_polygon(r, 3, scalec(cc, 0.6f));
      glowing(1);
    }
    break;
  }
  case PR_KELP: { /* tall weed swaying in the current, bulbs along it */
    for (int k = 0; k < 3; k++) {
      float bx = x - 0.5f + (float)k * 0.5f, hgt = 2.2f + (float)((e->arg + k) % 3) * 0.6f;
      cw_vec2 prev = v2(bx, y);
      for (int j = 1; j <= 6; j++) {
        float f = (float)j / 6;
        cw_vec2 p = v2(bx + sinf(t * 1.1f + bx + f * 2.5f) * 0.35f * f, y - hgt * f);
        limb(prev, p, 0.09f * (1.1f - f * 0.6f), 0.08f * (1.1f - f * 0.6f), scalec(leaf, 0.7f + 0.1f * (float)k));
        if (j == 3 || j == 5) cw_r2d_circle(p, 0.13f, 8, acc);
        prev = p;
      }
    }
    break;
  }
  case PR_SHELF: { /* a shelf of old books */
    float wd = 1.8f, ht = 2.6f;
    cw_color wood = rgba(0.36f, 0.25f, 0.2f, 1);
    cw_r2d_rect((cw_rect){ x - wd * 0.5f, y - ht, wd, ht }, wood);
    for (int r = 0; r < 3; r++) {
      float ry = y - ht + 0.15f + (float)r * 0.85f;
      for (int k = 0; k < 9; k++) {
        uint32_t hsh = (uint32_t)(e->arg * 31 + r * 7 + k * 13);
        static const uint32_t BOOK[5] = { 0x8a3a3a, 0x3a5a8a, 0x6a7a3a, 0xc0a060, 0x5a3a6a };
        float bh = 0.5f + (float)(hsh % 3) * 0.08f;
        cw_r2d_rect((cw_rect){ x - wd * 0.45f + (float)k * 0.19f, ry + 0.7f - bh, 0.16f, bh }, hexc(BOOK[hsh % 5], 1));
      }
      cw_r2d_rect((cw_rect){ x - wd * 0.5f, ry + 0.7f, wd, 0.1f }, scalec(wood, 1.3f));
    }
    break;
  }
  case PR_STATUE: { /* a hooded lamplighter of stone on a plinth, a lantern held out, still burning */
    cw_color stone = rgba(0.5f, 0.5f, 0.5f, 1);
    float f = (e->arg & 1) ? 1.0f : -1.0f;
    cw_r2d_rect((cw_rect){ x - 0.8f, y - 0.7f, 1.6f, 0.7f }, scalec(stone, 0.8f));
    cw_vec2 robe[5] = { v2(x - 0.55f, y - 0.7f), v2(x + 0.55f, y - 0.7f), v2(x + 0.3f, y - 2.6f), v2(x, y - 3.1f), v2(x - 0.35f, y - 2.5f) };
    cw_r2d_polygon(robe, 5, stone);
    cw_r2d_circle(v2(x, y - 3.0f), 0.32f, 12, stone);
    limb(v2(x + f * 0.2f, y - 2.4f), v2(x + f * 0.9f, y - 2.6f), 0.1f, 0.08f, stone);
    glowing(2.8f);
    cw_r2d_circle(v2(x + f * 0.95f, y - 2.35f), 0.14f, 10, rgba(1, 0.85f, 0.5f, 1));
    glowing(1);
    break;
  }
  case PR_LANDMARK: draw_landmark(e, g, t); break;
  case PR_SUPPORT: draw_support(e, g); break;
  default: { /* hanging vines / roots / chains from the ceiling: arg is the length */
    float len = (float)e->arg * 0.5f;
    cw_vec2 prev = v2(x, y);
    for (int k = 1; k <= 6; k++) {
      float f = (float)k / 6;
      cw_vec2 p = v2(x + sinf(t * 0.9f + x + f * 2) * 0.12f * f, y + len * f);
      limb(prev, p, 0.045f * (1.2f - f * 0.5f), 0.04f * (1.2f - f * 0.5f), e->sub == 7 ? scalec(dark, 1.4f) : scalec(leaf, 0.75f));
      if (e->sub == 6 && (k & 1)) cw_r2d_circle(p, 0.09f, 6, leaf);
      prev = p;
    }
    if (e->sub == 8) glow(prev.x, prev.y, 0.25f, acc), cw_r2d_circle(prev, 0.08f, 8, acc);
    break;
  }
  }
}

static void draw_lamp(const ent *e, const region_info *g, float t, bool lights_on) {
  cw_color acc = hexc(g->accent, 1);
  if (acc.r - acc.b < 0.2f) acc = mixc(acc, rgba(1, 0.72f, 0.4f, 1), 0.7f); /* warm lamps in cool regions */
  /* glowing growth on the floor of a warm region glows its cool complement (bioluminescent blue) */
  { cw_color k = hexc(g->sky, 1); if (e->hold == HOLD_FLOOR && (e->sub == 5 || e->sub == 6) && k.r > k.b + 0.05f) acc = rgba(0.42f, 0.7f, 1.0f, 1); }
  float x = e->x, y = e->y, flick = 0.9f + 0.1f * sinf(t * 7.3f + x) * sinf(t * 3.1f + y);
  cw_vec2 core;
  if (e->hold == HOLD_CEIL) { /* a lantern on a chain */
    float len = (float)e->arg * 0.45f, sw = sinf(t * 0.8f + x) * 0.05f;
    core = v2(x + sw * len, y + len + 0.35f);
    limb(v2(x, y), v2(core.x, core.y - 0.35f), 0.03f, 0.03f, rgba(0.25f, 0.22f, 0.2f, 1));
    cw_r2d_round_rect((cw_rect){ core.x - 0.22f, core.y - 0.32f, 0.44f, 0.6f }, 0.08f, 4, rgba(0.3f, 0.25f, 0.22f, 1));
    glowing(3.0f);
    cw_r2d_round_rect((cw_rect){ core.x - 0.15f, core.y - 0.24f, 0.3f, 0.44f }, 0.06f, 4, mixc(acc, rgba(1, 1, 1, 1), 0.45f));
    glowing(1);
  } else if (e->sub == 7) { /* a shrine candle by an item */
    core = v2(x, y - 1.1f);
    cw_r2d_rect((cw_rect){ x - 0.12f, y - 1.0f, 0.24f, 1.0f }, rgba(0.85f, 0.8f, 0.7f, 1));
  } else if (e->sub == 9) { /* a lantern post: an iron post, a lantern of warm glass */
    core = v2(x, y - 1.75f);
    cw_r2d_rect((cw_rect){ x - 0.07f, y - 1.6f, 0.14f, 1.6f }, rgba(0.2f, 0.18f, 0.18f, 1));
    cw_r2d_rect((cw_rect){ x - 0.22f, y - 0.12f, 0.44f, 0.12f }, rgba(0.2f, 0.18f, 0.18f, 1));
    cw_r2d_round_rect((cw_rect){ x - 0.24f, y - 2.1f, 0.48f, 0.62f }, 0.08f, 4, rgba(0.22f, 0.2f, 0.2f, 1));
    glowing(2.4f);
    cw_r2d_round_rect((cw_rect){ x - 0.16f, y - 2.02f, 0.32f, 0.46f }, 0.05f, 4, rgba(1, 0.62f, 0.24f, 1));
    glowing(1);
    if (lights_on) light(core.x, core.y, 6.0f, rgba(1, 0.66f, 0.32f, 1), 0.5f * flick, false);
    return;
  } else if (e->sub == 8) { /* a pilot light: a steel jet with a small blue flame */
    core = v2(x, y - 0.75f);
    cw_r2d_rect((cw_rect){ x - 0.08f, y - 0.5f, 0.16f, 0.5f }, rgba(0.45f, 0.52f, 0.6f, 1));
    glowing(1.6f);
    cw_vec2 fl[3] = { v2(x - 0.12f, y - 0.5f), v2(x + 0.12f, y - 0.5f), v2(x + sinf(t * 9 + x) * 0.04f, y - 0.95f - 0.08f * flick) };
    cw_r2d_polygon(fl, 3, rgba(0.5f, 0.8f, 1, 1));
    glowing(1);
    if (lights_on) light(core.x, core.y, 4.5f, rgba(0.45f, 0.7f, 1, 1), 0.55f * flick, false);
    return;
  } else { /* a glowing growth or brazier on the floor */
    core = v2(x, y - 0.55f);
    if (e->sub == 4) {
      cw_r2d_round_rect((cw_rect){ x - 0.3f, y - 0.5f, 0.6f, 0.5f }, 0.1f, 4, rgba(0.3f, 0.26f, 0.24f, 1));
      glowing(3.5f);
      cw_r2d_circle(core, 0.2f * flick, 10, mixc(acc, rgba(1, 1, 0.8f, 1), 0.5f));
      glowing(1);
    } else {
      for (int k = 0; k < 3; k++) {
        cw_vec2 p[3] = { { x - 0.2f + (float)k * 0.15f, y }, { x - 0.05f + (float)k * 0.15f, y }, { x - 0.1f + (float)k * 0.12f, y - 0.5f - 0.25f * (float)(k == 1) } };
        glowing(1.5f);
        cw_r2d_polygon(p, 3, mixc(acc, rgba(1, 1, 1, 1), 0.35f));
        glowing(1);
      }
    }
  }
  /* lamps lean warm against cool regions and cool against warm ones: colour contrast, not darkness */
  float warm = acc.r - acc.b;
  cw_color lc = warm > 0.2f ? mixc(acc, rgba(0.75f, 0.9f, 1, 1), 0.35f) : mixc(acc, rgba(1, 0.7f, 0.38f, 1), 0.8f);
  if (acc.b > acc.r + 0.3f) lc = acc; /* (the blue growth lights blue) */
  if (lights_on) light(core.x, core.y, e->hold == HOLD_CEIL ? 9.0f : 6.0f, lc, (e->hold == HOLD_CEIL ? 0.8f : 0.5f) * flick, e->hold == HOLD_CEIL);
}

/* ── framing: dark silhouettes in front of everything, nearer than the playfield (their layer's camera is zoomed in,
 * so they slide past faster), at the room's sides and hanging from its ceiling: columns, trunks, chains, shards ── */
#define FRAME_PAR 1.32f
/* a group drawn at its world place when the camera stands at e, and sliding FRAME_PAR times as fast as the world */
static void frame_at(float ex, float ey) {
  cw_xform2d m = cw_xform2d_identity();
  m.tx = -(FRAME_PAR - 1) * (g_cam.position.x - ex), m.ty = -(FRAME_PAR - 1) * (g_cam.position.y - ey);
  cw_r2d_set_transform(&m);
}
static uint32_t fhash(uint32_t a, uint32_t b) {
  uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u;
  h ^= h >> 15, h *= 2246822519u, h ^= h >> 13;
  return h;
}
static void draw_framing(const sim *s, float t) {
  if (s->room < 0) return;
  const room *r = &s->w->rooms[s->room];
  const region_info *g = &REGIONS[r->region];
  cw_color ink = mixc(scalec(hexc(g->ground, 1), 0.32f), scalec(hexc(g->sky, 1), 0.2f), 0.35f), ink2 = scalec(ink, 1.35f);
  float X0 = (float)(r->x * CELL_W), X1 = (float)((r->x + r->w) * CELL_W), Y0 = (float)(r->y * CELL_H), Y1 = (float)((r->y + r->h) * CELL_H);
  cw_vec2 cs = view_canvas();
  float vw = cs.x / zoom, vh = cs.y / zoom;
  float cxL = X0 + vw * 0.5f, cxR = X1 - vw * 0.5f, cyT = Y0 + vh * 0.5f;
  if (cxR < cxL) cxL = cxR = (X0 + X1) * 0.5f;
  int fam;
  switch (r->region) {
  case R_ROOTWAY: case R_FEN: case R_BLOOM: case R_HEART: fam = 1; break;
  case R_CLOCK: case R_FORGE: fam = 2; break;
  case R_GLASS: case R_FROST: case R_STAR: fam = 3; break;
  case R_TIDAL: fam = 4; break;
  default: fam = 0; break;
  }
  for (int side = 0; side < 2; side++) { /* the sides: something big standing at each wall */
    uint32_t h = fhash((uint32_t)s->room, (uint32_t)side);
    float x = side ? X1 - 1.2f - (float)(h % 3) * 0.6f : X0 + 1.2f + (float)(h % 3) * 0.6f, dir = side ? -1.0f : 1.0f;
    frame_at(side ? cxR : cxL, g_cam.position.y);
    switch (fam) {
    case 0: { /* a column with its capital and base */
      float w = 1.4f + (float)((h >> 4) % 3) * 0.3f;
      cw_r2d_rect((cw_rect){ x - w * 0.5f, Y0, w, Y1 - Y0 }, ink);
      cw_r2d_rect((cw_rect){ x - w * 0.75f, Y0 + 2.2f, w * 1.5f, 0.6f }, ink2);
      cw_r2d_rect((cw_rect){ x - w * 0.75f, Y1 - 2.8f, w * 1.5f, 0.7f }, ink2);
      cw_r2d_rect((cw_rect){ x - w * 0.12f + dir * w * 0.2f, Y0, w * 0.1f, Y1 - Y0 }, scalec(ink2, 1.15f)); /* a fluted edge */
      break;
    }
    case 1: { /* a trunk with roots, leaves hanging off it */
      float w = 1.2f + (float)((h >> 4) % 3) * 0.35f;
      limb(v2(x, Y0), v2(x + dir * 0.4f, Y1), w * 0.45f, w * 0.6f, ink);
      for (int k = 0; k < 3; k++) limb(v2(x + dir * 0.3f, Y1 - 2.2f), v2(x + dir * (1.2f + (float)k * 0.7f), Y1 - 1.6f + (float)k * 0.3f), 0.25f, 0.06f, ink);
      for (int k = 0; k < 6; k++) {
        float ly = Y0 + 2.5f + (float)k * 1.3f, sw = sinf(t * 1.2f + (float)k + x) * 0.1f;
        cw_r2d_circle(v2(x + dir * (0.7f + (float)(k % 3) * 0.3f) + sw, ly), 0.32f + 0.08f * (float)(k % 2), 8, ink2);
      }
      break;
    }
    case 2: { /* a girder and a chain hanging beside it, a hook at its end */
      float w = 1.0f;
      cw_r2d_rect((cw_rect){ x - w * 0.5f, Y0, w, Y1 - Y0 }, ink);
      for (float yy = Y0 + 0.5f; yy < Y1; yy += 1.6f) limb(v2(x - w * 0.5f, yy), v2(x + w * 0.5f, yy + 1.6f), 0.06f, 0.06f, ink2);
      float cx = x + dir * 1.8f, len = 4.0f + (float)((h >> 8) % 4), sw = sinf(t * 0.7f + x) * 0.12f;
      for (int k = 0; k < (int)(len * 2.5f); k++)
        cw_r2d_circle_lines(v2(cx + sw * (float)k / (len * 2.5f), Y0 + 1.6f + (float)k * 0.4f), 0.16f, 0.06f, 8, ink2);
      cw_r2d_arc(v2(cx + sw, Y0 + 1.6f + len + 0.3f), 0.2f, 0.32f, 0, 3.4f, 10, ink2);
      break;
    }
    case 3: { /* shards of crystal leaning in from the corner */
      for (int k = 0; k < 3; k++) {
        float bx = x + dir * (float)k * 0.8f, hgt = 4.0f + (float)((h >> (k * 3)) % 4) * 1.2f, lean = dir * (0.6f + 0.3f * (float)k);
        cw_vec2 p[3] = { v2(bx - 0.5f, Y1), v2(bx + 0.5f, Y1), v2(bx + lean, Y1 - hgt) };
        cw_r2d_polygon(p, 3, k == 1 ? ink2 : ink);
      }
      cw_vec2 q[3] = { v2(x - 0.6f, Y0), v2(x + dir * 1.4f, Y0), v2(x + dir * 0.5f, Y0 + 3.0f + (float)(h % 3)) };
      cw_r2d_polygon(q, 3, ink);
      break;
    }
    default: { /* weed rising and swaying, a rock at its foot */
      cw_r2d_circle(v2(x, Y1 - 0.4f), 1.4f, 16, ink);
      for (int k = 0; k < 3; k++) {
        cw_vec2 prev = v2(x + dir * (float)k * 0.5f, Y1 - 1.2f);
        for (int j = 1; j <= 6; j++) {
          float f = (float)j / 6;
          cw_vec2 p = v2(prev.x + sinf(t * 0.9f + f * 3 + (float)k) * 0.18f, Y1 - 1.2f - f * (5.0f + (float)k));
          limb(prev, p, 0.16f * (1.1f - f * 0.5f), 0.14f * (1.1f - f * 0.5f), k == 1 ? ink2 : ink);
          prev = p;
        }
      }
      break;
    }
    }
  }
  /* hanging from the ceiling, a few to a cell: roots, vines or chains, short, kept to the top of the frame */
  for (int c = 0; c < r->w * 3; c++) {
    uint32_t h = fhash((uint32_t)s->room * 7u + 3u, (uint32_t)c);
    float x = X0 + 4 + (float)c * ((X1 - X0 - 8) / (float)(r->w * 3)) + (float)(h % 5), len = 1.0f + (float)((h >> 3) % 4) * 0.6f;
    float sw = sinf(t * 0.8f + x) * 0.08f;
    frame_at(x < cxL ? cxL : x > cxR ? cxR : x, cyT);
    if (fam == 2) {
      for (int k = 0; k < (int)(len * 2.5f); k++) cw_r2d_circle_lines(v2(x + sw * (float)k * 0.2f, Y0 + 1.4f + (float)k * 0.4f), 0.14f, 0.05f, 8, ink);
    } else if (fam == 3) {
      cw_vec2 p[3] = { v2(x - 0.35f, Y0 + 1.5f), v2(x + 0.35f, Y0 + 1.5f), v2(x + 0.1f, Y0 + 1.5f + len * 1.4f) };
      cw_r2d_polygon(p, 3, ink);
    } else {
      cw_vec2 prev = v2(x, Y0 + 1.2f);
      for (int k = 1; k <= 4; k++) {
        float f = (float)k / 4;
        cw_vec2 p = v2(x + sw * f * 3 + sinf(f * 4 + x) * 0.2f, Y0 + 1.2f + len * f * 1.4f);
        limb(prev, p, 0.12f * (1.2f - f * 0.6f), 0.1f * (1.2f - f * 0.6f), ink);
        prev = p;
      }
      if (fam == 1) cw_r2d_circle(prev, 0.22f, 8, ink2);
    }
  }
  cw_r2d_set_transform(NULL);
}

/* ── the hero: a hooded lamplighter, drawn from a skeleton every frame ── */
static float run_phase[MAXP];
static void draw_hero(const sim *s, int i, float t) {
  const player *p = &s->p[i];
  if (!p->active) return;
  /* hurt: a soft pale shimmer that swells and fades about twice a second (never a blink) */
  float shimmer = p->invuln > 0 ? (0.5f - 0.5f * cosf((float)p->invuln * 0.21f)) * fminf(1, (float)p->invuln / 20.0f) : 0;
  float f = p->facing_left ? -1.0f : 1.0f;
  float x = p->x, y = p->y;
  float sp = fabsf(p->vx) / RUN;
  if (p->on_ground) run_phase[i] += fabsf(p->vx) * DT * 1.35f;
  float ph = run_phase[i];
  bool air = !p->on_ground && p->state != PS_SWIM;
  cw_color cloak = i == 0 ? rgba(0.13f, 0.56f, 0.62f, 1) : rgba(0.72f, 0.36f, 0.62f, 1);
  cw_color cloak_d = scalec(cloak, 0.7f), skin = rgba(0.98f, 0.86f, 0.72f, 1), boot = rgba(0.32f, 0.22f, 0.18f, 1), trim = rgba(1.0f, 0.82f, 0.38f, 1);
  if (shimmer > 0) cloak = mixc(cloak, rgba(1, 1, 1, 1), 0.45f * shimmer), cloak_d = mixc(cloak_d, rgba(1, 1, 1, 1), 0.35f * shimmer);
  float bob = p->on_ground ? fabsf(sinf(ph * 3.1416f)) * 0.08f * sp : 0;
  float lean = p->state == PS_DASH ? 0.35f : air ? -p->vy * 0.008f : sp * 0.18f;
  if (p->state == PS_CLING) lean = -0.1f;
  cw_vec2 hip = v2(x, y - 0.82f - bob);
  /* legs: run cycle, tucked in the air, splayed when clinging */
  for (int k = 0; k < 2; k++) {
    float side = k ? 1.0f : -1.0f, a1, a2;
    if (p->state == PS_CLING) a1 = f * (0.5f + side * 0.3f), a2 = -f * 0.4f;
    else if (p->state == PS_SWIM) a1 = sinf(t * 6 + side * 1.5f) * 0.4f, a2 = 0.3f;
    else if (air) a1 = f * (p->vy < 0 ? 0.6f : 0.2f) + side * 0.25f * f, a2 = -f * (p->vy < 0 ? 1.0f : 0.4f);
    else {
      float c = ph * 3.1416f + side * 1.5708f;
      a1 = f * sinf(c) * 0.75f * sp;
      a2 = -f * (0.15f + fmaxf(0, cosf(c)) * 0.9f * sp);
    }
    cw_vec2 knee = polar(hip, a1, 0.42f), foot = polar(knee, a1 + a2, 0.42f);
    cw_color lc = k ? cloak_d : scalec(cloak_d, 0.8f);
    limb(hip, knee, 0.11f, 0.095f, lc);
    limb(knee, foot, 0.095f, 0.08f, boot);
    cw_r2d_round_rect((cw_rect){ foot.x - 0.06f + f * 0.04f, foot.y - 0.06f, 0.2f, 0.12f }, 0.05f, 3, boot);
  }
  /* the cloak: a polygon swept back by speed and falling */
  cw_vec2 neck = v2(hip.x + lean * f * 0.6f, hip.y - 0.62f);
  float sweep = -f * (0.25f + sp * 0.5f + (p->state == PS_DASH ? 0.6f : 0)), lift = air ? -p->vy * 0.012f : 0;
  float wave = sinf(t * 9 + ph * 2) * 0.06f;
  cw_vec2 cl[6] = { neck, v2(neck.x + f * 0.18f, neck.y + 0.1f), v2(hip.x + f * 0.22f, hip.y + 0.25f), v2(hip.x + sweep * 0.6f, hip.y + 0.38f + lift + wave),
                    v2(hip.x + sweep, hip.y + 0.2f + lift * 1.5f - wave), v2(neck.x - f * 0.22f, neck.y + 0.15f) };
  cw_r2d_polygon(cl, 6, cloak);
  limb(hip, neck, 0.2f, 0.17f, cloak_d);
  cw_r2d_rect((cw_rect){ hip.x - 0.2f, hip.y - 0.12f, 0.4f, 0.07f }, trim);
  /* the arm and the lantern staff; during a strike it sweeps an arc */
  float arm = p->state == PS_CLING ? -2.6f : 0.6f + sinf(ph * 3.1416f) * 0.4f * sp;
  if (p->atk_t > 0) {
    float k = 1 - (float)p->atk_t / 14.0f;
    arm = p->atk_dir == 1 ? -2.6f + k * 2.2f : p->atk_dir == 2 ? -0.4f + k * 2.0f : -1.8f + k * 3.0f;
  }
  cw_vec2 sh = v2(neck.x + f * 0.05f, neck.y + 0.12f), hand = polar(sh, f * arm, 0.5f);
  limb(sh, hand, 0.075f, 0.065f, cloak_d);
  float sa = f * (arm + 2.9f);
  cw_vec2 tip = polar(hand, sa, 0.85f), butt = polar(hand, sa, -0.35f);
  limb(butt, tip, 0.04f, 0.035f, rgba(0.45f, 0.3f, 0.2f, 1));
  glowing(4.0f);
  cw_r2d_circle(tip, 0.13f, 10, rgba(1, 0.92f, 0.6f, 1));
  glowing(1);
  cw_r2d_circle(hand, 0.07f, 8, skin);
  /* the hood and the face in its shadow: two bright eyes */
  cw_vec2 head = v2(neck.x + f * 0.08f, neck.y - 0.24f);
  cw_r2d_circle(head, 0.27f, 16, cloak);
  cw_vec2 hood[4] = { v2(head.x - f * 0.25f, head.y - 0.1f), v2(head.x - f * 0.05f, head.y - 0.42f), v2(head.x - f * 0.5f, head.y - 0.2f + wave), v2(head.x - f * 0.3f, head.y + 0.05f) };
  cw_r2d_polygon(hood, 4, cloak);
  cw_r2d_circle(v2(head.x + f * 0.09f, head.y + 0.03f), 0.17f, 12, rgba(0.12f, 0.12f, 0.18f, 1));
  glowing(2.5f);
  for (int k = 0; k < 2; k++) cw_r2d_circle(v2(head.x + f * (0.06f + 0.09f * (float)k), head.y + 0.0f), 0.032f, 6, rgba(1, 0.95f, 0.7f, 1));
  glowing(1);
  /* the lantern lights the world around the hero (every lamp in a lit layer adds to the light buffer) */
  light(tip.x, tip.y, 8, rgba(1, 0.85f, 0.6f, 1), 0.55f, true);
}

/* ── enemies ── */
/* the newer kinds (placeholder shapes: the drawing only, every number that matters is in sim.c) */
bool enemy_eye_line(const sim *s, const enemy *e, float *x0, float *x1, float *y);
static void draw_enemy_extra(const enemy *e, float t, cw_color shell, cw_color eye, cw_color hot) {
  float f = e->facing_left ? -1.0f : 1.0f, x = e->x, y = e->y;
  bool tell = e->state == ES_TELL;
  float tk = tell ? (float)e->t / (float)(enemy_tell_ticks(e->kind) > 0 ? enemy_tell_ticks(e->kind) : 30) : 0;
  switch (e->kind) {
  case EN_PUFF: { /* a soft round puff; swelling (the tell), then thorns all round (stay off it: strike it from above) */
    bool spiky = e->state == ES_ACT;
    float r = 0.55f * (1 + (tell ? tk * 0.25f : spiky ? 0.25f : 0.04f * sinf(t * 3 + x)));
    cw_vec2 c = v2(x, y - 0.55f);
    cw_color body = mixc(shell, rgba(0.9f, 0.9f, 1, 1), spiky ? 0.05f : 0.35f);
    if (spiky || tell)
      for (int k = 0; k < 10; k++) {
        float a = (float)k * 0.628f + t * 0.8f, l = spiky ? 0.45f : 0.45f * tk;
        cw_vec2 d = polar(c, a, r * 0.9f), q = polar(c, a, r + l);
        limb(d, q, 0.08f, 0.01f, spiky ? hot : mixc(body, hot, tk));
      }
    cw_r2d_circle(c, r, 18, body);
    cw_r2d_circle(v2(c.x + f * 0.18f, c.y - 0.08f), 0.08f, 8, eye);
    cw_r2d_circle(v2(c.x + f * 0.36f, c.y - 0.08f), 0.06f, 8, eye);
    break;
  }
  case EN_DROPPER: { /* a bulb on a thread from the ceiling; it shivers (the tell), then falls and bursts */
    float shake = tell ? sinf(t * 60) * 0.08f * tk : 0;
    if (e->state == ES_IDLE || e->state == ES_TELL || (e->state == ES_REST && e->t >= 90))
      limb(v2(x, e->hy - 1.05f - 0.6f), v2(x + shake, y - 0.9f), 0.02f, 0.02f, rgba(0.85f, 0.85f, 0.75f, 0.8f));
    cw_vec2 c = v2(x + shake, y - 0.5f);
    cw_r2d_circle(c, 0.48f, 16, shell);
    cw_r2d_circle(v2(c.x, c.y + 0.12f), 0.3f, 12, mixc(shell, hot, tell ? 0.4f + 0.5f * tk : 0.25f));
    cw_r2d_circle(v2(c.x + f * 0.12f, c.y - 0.1f), 0.07f, 8, eye);
    if (e->state == ES_REST && e->t < 90) cw_r2d_circle_lines(v2(c.x, c.y - 0.7f), 0.25f, 0.05f, 10, rgba(1, 1, 0.6f, 0.7f)); /* (stunned) */
    break;
  }
  case EN_BURROWER: { /* under the floor: a ripple of dust that follows you; then a jaw bursts up, and rests out */
    bool out = (e->aux & 1) != 0;
    if (!out) {
      float k = tell ? 0.5f + 0.5f * tk : 0.25f;
      for (int i = 0; i < 4; i++) {
        float dx = ((float)i - 1.5f) * 0.35f + sinf(t * 12 + (float)i) * 0.06f * k;
        cw_r2d_circle(v2(x + dx, y - 0.08f - fabsf(sinf(t * 9 + (float)i)) * 0.18f * k), 0.12f + 0.08f * k, 8, rgba(0.6f, 0.5f, 0.4f, 0.5f + 0.4f * k));
      }
      break;
    }
    float rise = e->state == ES_ACT ? fminf(1, (float)e->t / 4.0f) : 1;
    cw_vec2 c = v2(x, y - 0.6f * rise);
    cw_r2d_arc(c, 0, 0.7f, -1.5708f, 1.5708f, 16, shell);
    for (int k = -2; k <= 2; k++) limb(v2(x + (float)k * 0.22f, c.y - 0.35f), v2(x + (float)k * 0.26f, c.y - 0.75f), 0.06f, 0.01f, rgba(0.95f, 0.92f, 0.85f, 1));
    cw_r2d_circle(v2(x + f * 0.25f, c.y - 0.15f), 0.08f, 8, eye);
    break;
  }
  default: { /* the eye: a lantern eye on a stalk; it charges (the line it will burn shows), then burns */
    limb(v2(x, y), v2(x + sinf(t + x) * 0.05f, y - 0.9f), 0.1f, 0.07f, scalec(shell, 0.7f));
    cw_vec2 c = v2(x, y - 1.15f);
    cw_r2d_circle(c, 0.42f, 16, shell);
    cw_r2d_circle(v2(c.x + f * 0.12f, c.y), 0.22f + 0.06f * tk, 12, rgba(1, 1, 0.95f, 1));
    glowing(tell ? 2 + 3 * tk : 1.5f);
    cw_r2d_circle(v2(c.x + f * 0.2f, c.y), 0.1f, 8, tell ? hot : eye);
    glowing(1);
    break;
  }
  }
}

static void draw_enemy(const enemy *e, int region, float t) {
  const region_info *g = &REGIONS[region];
  float f = e->facing_left ? -1.0f : 1.0f, x = e->x, y = e->y;
  bool tell = e->state == ES_TELL;
  float tk = tell ? (float)e->t / 30.0f : 0;
  cw_color hot = rgba(1, 0.42f, 0.25f, 1), shell = mixc(rgba(0.55f, 0.2f, 0.45f, 1), hexc(g->accent, 1), 0.2f);
  if (e->flash > 0) shell = mixc(shell, rgba(1, 1, 1, 1), 0.55f * (float)e->flash / 8.0f); /* (a tint that eases off) */
  cw_color eye = tell ? mixc(rgba(1, 0.9f, 0.4f, 1), rgba(1, 1, 1, 1), 0.5f - 0.5f * cosf(tk * 6.2832f)) : rgba(1, 0.85f, 0.35f, 1); /* (one swell per tell) */
  if (e->kind >= EN_PUFF) { draw_enemy_extra(e, t, shell, eye, hot); return; }
  switch (e->kind) {
  case EN_CRAWLER: {
    float rear = tell ? fminf(1, tk * 2) * 0.35f : 0;
    for (int k = 0; k < 3; k++) {
      float lx = x + (float)(k - 1) * 0.35f, sw = sinf(t * 14 + (float)k * 2) * 0.12f * (e->state == ES_ACT ? 2 : 1);
      limb(v2(lx, y - 0.35f), v2(lx + sw - 0.2f, y), 0.04f, 0.03f, scalec(shell, 0.6f));
      limb(v2(lx, y - 0.35f), v2(lx + sw + 0.2f, y), 0.04f, 0.03f, scalec(shell, 0.6f));
    }
    cw_vec2 c = v2(x, y - 0.45f - rear * 0.5f);
    cw_r2d_arc(c, 0, 0.62f, -1.5708f - rear * f, 1.5708f - rear * f, 18, shell);
    cw_r2d_arc(c, 0.2f, 0.32f, -1.2f - rear * f, 1.2f - rear * f, 12, mixc(shell, hot, 0.5f));
    cw_r2d_circle(v2(x + f * 0.5f, y - 0.35f - rear), 0.08f, 6, eye);
    if (tell) glow(x + f * 0.5f, y - 0.35f - rear, 0.6f, scalec(rgba(1, 0.6f, 0.2f, 1), 0.6f));
    break;
  }
  case EN_SPITTER: {
    float swell = tell ? 1 + tk * 0.45f : 1 + sinf(t * 2 + x) * 0.04f;
    limb(v2(x, y), v2(x + sinf(t + x) * 0.1f, y - 0.8f), 0.12f, 0.09f, rgba(0.35f, 0.55f, 0.3f, 1));
    cw_r2d_circle(v2(x, y - 1.0f), 0.38f * swell, 16, shell);
    cw_r2d_circle(v2(x + f * 0.18f, y - 1.0f), 0.16f * swell, 12, tell ? eye : hot);
    if (tell) glow(x + f * 0.18f, y - 1.0f, 0.9f * swell, scalec(rgba(1, 0.5f, 0.2f, 1), 0.5f + 0.5f * tk));
    break;
  }
  case EN_FLYER: {
    float flap = sinf(t * (tell ? 30 : 16) + x) * 0.6f, spread = tell ? 1.4f : 1;
    for (int k = -1; k <= 1; k += 2) {
      cw_vec2 w[3] = { v2(x, y - 0.45f), v2(x + (float)k * 0.9f * spread, y - 0.45f - 0.4f - flap * 0.4f), v2(x + (float)k * 0.7f * spread, y - 0.2f + flap * 0.2f) };
      cw_r2d_polygon(w, 3, tell ? mixc(shell, hot, 0.6f) : mixc(shell, rgba(0.9f, 0.85f, 1, 1), 0.3f));
    }
    cw_r2d_circle(v2(x, y - 0.45f), 0.25f, 12, scalec(shell, 0.8f));
    cw_r2d_circle(v2(x + f * 0.1f, y - 0.5f), 0.06f, 6, eye);
    break;
  }
  case EN_HOPPER: {
    float sq = tell ? 1 - tk * 0.35f : e->state == ES_ACT ? 1.2f : 1;
    cw_r2d_circle(v2(x, y - 0.42f * sq), 0.5f, 16, shell);
    cw_r2d_circle(v2(x + f * 0.3f, y - 0.7f * sq), 0.13f, 10, rgba(1, 1, 1, 1));
    cw_r2d_circle(v2(x + f * 0.33f, y - 0.7f * sq), 0.07f, 8, eye);
    limb(v2(x - f * 0.2f, y - 0.2f), v2(x - f * 0.55f, y), 0.08f, 0.06f, scalec(shell, 0.7f));
    if (tell) glow(x, y - 0.4f, 0.9f, scalec(rgba(1, 0.5f, 0.3f, 1), 0.4f * tk));
    break;
  }
  default: { /* knight */
    float raise = tell ? fminf(1, tk) : 0, thrust = e->state == ES_ACT ? 1 : 0;
    limb(v2(x - 0.15f, y - 0.9f), v2(x - 0.2f, y), 0.12f, 0.1f, scalec(shell, 0.6f));
    limb(v2(x + 0.15f, y - 0.9f), v2(x + 0.2f, y), 0.12f, 0.1f, scalec(shell, 0.6f));
    cw_r2d_round_rect((cw_rect){ x - 0.4f, y - 1.75f, 0.8f, 0.95f }, 0.15f, 4, mixc(shell, rgba(0.7f, 0.72f, 0.8f, 1), 0.5f));
    cw_r2d_circle(v2(x, y - 1.95f), 0.25f, 12, rgba(0.7f, 0.72f, 0.8f, 1));
    cw_r2d_rect((cw_rect){ x + f * 0.05f - 0.03f, y - 2.0f, 0.2f * f, 0.06f }, eye);
    /* shield in front */
    cw_r2d_round_rect((cw_rect){ x + f * 0.45f - 0.18f, y - 1.6f, 0.36f, 1.1f }, 0.12f, 4, mixc(hexc(g->accent, 1), rgba(0.5f, 0.5f, 0.6f, 1), 0.5f));
    cw_vec2 hand = v2(x + f * 0.25f, y - 1.3f - raise * 0.5f);
    cw_vec2 tip = v2(hand.x + f * (1.2f + thrust * 1.3f), hand.y - raise * 0.6f + thrust * 0.4f);
    limb(v2(hand.x - f * 0.6f, hand.y + raise * 0.3f), tip, 0.04f, 0.03f, rgba(0.6f, 0.5f, 0.4f, 1));
    if (tell) glow(tip.x, tip.y, 0.5f, rgba(1, 1, 0.8f, 0.8f * raise));
    break;
  }
  }
}

/* LANTERNFALL_CREATURES_FLAT=1 (development): the old flat shapes, the creature check's control */
static bool flat_creatures(void) {
  static int f = -1;
  if (f < 0) f = getenv("LANTERNFALL_CREATURES_FLAT") != NULL;
  return f;
}
static void enemy_art(const enemy *e, int region, float t) {
  if (flat_creatures() || e->kind >= EN_KINDS_PAINTED) draw_enemy(e, region, t);
  else creature_enemy(e, region, t);
}

/* ── the wardens ── */
static void draw_boss(const boss *b, float t);
static void boss_art(const boss *b, int region, float t) {
  if (flat_creatures()) draw_boss(b, t);
  else creature_boss(b, region, t);
}
static void draw_boss(const boss *b, float t) {
  if (!b->active) return;
  float f = b->facing_left ? -1.0f : 1.0f, x = b->x, y = b->y, hw = boss_hw(b->idx), hh = boss_hh(b->idx);
  bool tell = b->state == ES_TELL;
  float tk = tell ? (float)b->t / (float)boss_tell_ticks(b->move) : 0;
  static const uint32_t BODY[NBOSSES] = { 0x5f8a3a, 0x3f8cb8, 0xc89a48, 0x2f9aa0, 0xc8c8dc, 0x9a3a58 }; /* (mid values: lit, they stay shapes) */
  static const uint32_t GLOW[NBOSSES] = { 0xd6ff6a, 0xbff6ff, 0xffd060, 0x8affe6, 0xffe6a0, 0xffb060 };
  cw_color body = hexc(BODY[b->idx], 1), gl = hexc(GLOW[b->idx], 1);
  if (b->flash > 0) body = mixc(body, rgba(1, 1, 1, 1), 0.45f * (float)b->flash / 6.0f); /* (a tint that eases off) */
  float breathe = sinf(t * 2.2f) * 0.05f;
  float crouch = tell && (b->move == BM_LEAP || b->move == BM_CHARGE) ? tk * 0.35f : 0;
  cw_vec2 c = v2(x, y - hh - breathe + crouch * hh);
  switch (b->idx) {
  case 0: /* a mossy beast: a broad back of moss, horns, glowing eyes */
    cw_r2d_arc(v2(x, y), 0, hw * 1.15f, -1.5708f, 1.5708f, 24, scalec(body, 0.7f));
    cw_r2d_circle(v2(c.x, c.y + 0.2f), hh * 0.95f, 24, body);
    for (int k = 0; k < 5; k++) cw_r2d_circle(v2(c.x - hw * 0.8f + (float)k * hw * 0.4f, c.y - hh * 0.7f + fabsf((float)k - 2) * 0.15f), 0.35f, 10, mixc(body, gl, 0.4f));
    limb(v2(c.x + f * hw * 0.5f, c.y - hh * 0.4f), v2(c.x + f * hw * 1.1f, c.y - hh * 1.1f), 0.18f, 0.05f, rgba(0.9f, 0.85f, 0.7f, 1));
    break;
  case 1: /* a glass mantis: thin limbs, scythe arms */
    limb(v2(x - 0.6f, y), v2(c.x, c.y + 0.5f), 0.1f, 0.12f, body);
    limb(v2(x + 0.6f, y), v2(c.x, c.y + 0.5f), 0.1f, 0.12f, body);
    cw_r2d_round_rect((cw_rect){ c.x - 0.45f, c.y - 1.0f, 0.9f, 1.6f }, 0.4f, 6, body);
    for (int k = -1; k <= 1; k += 2) {
      float up = tell && (b->move == BM_SWEEP_LOW || b->move == BM_SWEEP_HIGH) ? tk : 0;
      cw_vec2 el = v2(c.x + (float)k * 0.6f, c.y - 0.6f - up * 0.6f), sc = v2(el.x + f * 1.4f, el.y + 0.3f - up);
      limb(v2(c.x, c.y - 0.6f), el, 0.08f, 0.07f, body);
      limb(el, sc, 0.12f, 0.02f, mixc(body, gl, 0.6f));
    }
    break;
  case 2: /* a brass sentinel: a boxy torso with a core */
    cw_r2d_round_rect((cw_rect){ c.x - hw, c.y - hh * 0.9f, hw * 2, hh * 1.6f }, 0.3f, 6, body);
    cw_r2d_rect((cw_rect){ x - hw * 0.7f, y - 0.7f, 0.5f, 0.7f }, scalec(body, 0.7f));
    cw_r2d_rect((cw_rect){ x + hw * 0.7f - 0.5f, y - 0.7f, 0.5f, 0.7f }, scalec(body, 0.7f));
    cw_r2d_circle(v2(c.x, c.y - 0.1f), 0.5f + tk * 0.2f, 18, mixc(gl, rgba(1, 1, 1, 1), tk));
    break;
  case 3: /* a serpent: a coiling body of segments */
    for (int k = 6; k >= 0; k--) {
      float u = (float)k / 6, sx = c.x - f * u * 3.2f, sy = c.y + sinf(t * 3 + u * 5) * 0.5f + u * 0.4f;
      cw_r2d_circle(v2(sx, sy), 0.95f - u * 0.45f, 16, k & 1 ? body : mixc(body, gl, 0.25f));
    }
    break;
  case 4: { /* the sky warden: a great bird of pale feathers */
    float flap = sinf(t * 5) * 0.5f;
    for (int k = -1; k <= 1; k += 2) {
      cw_vec2 w[4] = { v2(c.x, c.y - 0.2f), v2(c.x + (float)k * 2.8f, c.y - 1.4f - flap), v2(c.x + (float)k * 3.2f, c.y - 0.3f - flap * 0.5f), v2(c.x + (float)k * 1.0f, c.y + 0.5f) };
      cw_r2d_polygon(w, 4, mixc(body, gl, 0.15f));
    }
    cw_r2d_circle(c, 0.9f, 16, body);
    cw_r2d_circle(v2(c.x + f * 0.7f, c.y - 0.6f), 0.5f, 14, body);
    cw_vec2 beak[3] = { v2(c.x + f * 1.1f, c.y - 0.7f), v2(c.x + f * 1.7f, c.y - 0.5f), v2(c.x + f * 1.1f, c.y - 0.4f) };
    cw_r2d_polygon(beak, 3, gl);
    break;
  }
  default: /* the heart of thorns: a heart wrapped in thorny vines, pulsing */
    for (int k = 0; k < 10; k++) {
      float a = (float)k * 0.628f + t * 0.3f;
      limb(c, v2(c.x + cosf(a) * hw * 1.6f, c.y + sinf(a) * hh * 1.1f), 0.18f, 0.04f, scalec(body, 0.6f));
    }
    cw_r2d_circle(c, hw * (0.9f + 0.06f * sinf(t * 6)), 28, body);
    cw_r2d_circle(v2(c.x, c.y - 0.2f), hw * 0.45f, 20, mixc(body, gl, 0.5f + 0.5f * tk));
    break;
  }
  /* the eye every warden has: where it looks, it will strike */
  cw_vec2 eye = v2(c.x + f * hw * 0.55f, c.y - hh * 0.25f);
  if (b->idx == 3) eye = v2(c.x + f * 0.5f, c.y - 0.3f);
  if (b->idx == 4) eye = v2(c.x + f * 0.85f, c.y - 0.7f);
  glowing(tell ? 5.0f : 2.5f);
  cw_r2d_circle(eye, 0.16f + tk * 0.06f, 10, tell ? rgba(1, 1, 1, 1) : gl);
  glowing(1);
  light(c.x + f * hw * 1.5f, c.y - hh, 8, gl, 0.3f + tk * 0.5f, false); /* (in front of it: the warden is lit, not blown out) */
}

/* tells the player reads: marks where rain or pillars will fall, the line a sweep will cut, the dive's aim */
static void draw_tells(const sim *s, float t) {
  const boss *b = &s->b;
  if (!b->active || b->state != ES_TELL) return;
  float tk = (float)b->t / (float)boss_tell_ticks(b->move);
  float pulse = 0.75f + 0.25f * sinf(t * 6); /* (a slow swell, under once a second) */
  switch (b->move) {
  case BM_RAIN:
    for (int i = 0; i < b->nmarks; i++) {
      cw_r2d_rect((cw_rect){ b->marks[i] - 0.45f, b->floor_y - 0.12f, 0.9f, 0.12f }, rgba(1, 0.62f, 0.3f, 0.6f * pulse));
      glow(b->marks[i], b->ay0 + 0.8f, 0.9f, rgba(1, 0.6f, 0.4f, 0.7f * tk));
    }
    break;
  case BM_PILLARS:
    for (int i = 0; i < b->nmarks; i++) glow(b->marks[i], b->floor_y, 1.4f, rgba(1, 0.55f, 0.25f, (0.3f + 0.6f * tk) * pulse));
    break;
  case BM_SWEEP_LOW: case BM_SWEEP_HIGH: {
    float yy = b->move == BM_SWEEP_LOW ? b->floor_y - 0.7f : b->floor_y - 2.75f;
    cw_r2d_rect((cw_rect){ b->ax0, yy - 0.04f, b->ax1 - b->ax0, 0.08f }, rgba(1, 0.5f, 0.9f, 0.35f + 0.5f * tk * pulse));
    break;
  }
  case BM_DIVE: {
    float dx = b->tx - b->x, dy = b->ty - b->y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
    for (int k = 1; k < 10; k++) cw_r2d_circle(v2(b->x + dx * (float)k / 10, b->y + dy * (float)k / 10), 0.08f, 6, rgba(1, 0.7f, 0.5f, 0.5f * tk));
    (void)l;
    break;
  }
  default: break;
  }
}

static void draw_shots(const sim *s, float t) {
  for (int i = 0; i < MAXSHOTS; i++) {
    const shot *h = &s->sh[i];
    if (!h->alive) continue;
    cw_color c = h->enemy ? rgba(1, 0.45f, 0.3f, 1) : rgba(0.6f, 0.95f, 1, 1);
    if (h->kind == SH_SPORE) c = rgba(0.8f, 1, 0.4f, 1);
    if (h->kind == SH_FEATHER) c = rgba(1, 0.95f, 0.75f, 1);
    if (h->kind == SH_BEAM) {
      float k = h->t < 6 ? 0.3f : 1;
      cw_r2d_rect((cw_rect){ h->x - h->w, h->y - h->h, h->w * 2, h->h * 2 }, rgba(1, 0.4f, 0.9f, 0.55f * k));
      cw_r2d_rect((cw_rect){ h->x - h->w, h->y - h->h * 0.3f, h->w * 2, h->h * 0.6f }, rgba(1, 0.9f, 1, 0.8f * k));
      continue;
    }
    if (h->kind == SH_PILLAR) {
      float k = h->t < 6 ? 0.3f : 1;
      cw_r2d_rect((cw_rect){ h->x - h->w, h->y - h->h, h->w * 2, h->h * 2 }, rgba(1, 0.55f, 0.2f, 0.5f * k));
      cw_r2d_rect((cw_rect){ h->x - h->w * 0.35f, h->y - h->h, h->w * 0.7f, h->h * 2 }, rgba(1, 0.95f, 0.7f, 0.7f * k));
      continue;
    }
    if (h->kind == SH_WAVE) {
      cw_vec2 p[3] = { v2(h->x - 0.5f, h->y + 0.5f), v2(h->x + 0.5f, h->y + 0.5f), v2(h->x + h->vx * 0.03f, h->y - 0.6f) };
      cw_r2d_polygon(p, 3, rgba(1, 0.8f, 0.5f, 0.9f));
      glow(h->x, h->y, 1.0f, rgba(1, 0.6f, 0.3f, 0.6f));
      continue;
    }
    glow(h->x, h->y, h->w * 3.5f, scalec(c, 0.8f));
    cw_r2d_sprite(&(cw_sprite){ .texture = A.spark, .pos = { h->x, h->y }, .size = { h->w * 2.2f, h->w * 2.2f }, .pivot = { 0.5f, 0.5f }, .color = c });
    (void)t;
  }
}

static void shot_lights(const sim *s) {
  for (int i = 0; i < MAXSHOTS; i++) {
    const shot *h = &s->sh[i];
    if (!h->alive || h->kind == SH_BEAM) continue;
    cw_color c = h->enemy ? rgba(1, 0.5f, 0.3f, 1) : rgba(0.5f, 0.9f, 1, 1);
    light(h->x, h->y, h->kind == SH_PILLAR ? 6 : 4, c, 0.7f, false);
  }
}

/* a map stone or a tablet of the story: a carved slab with a glowing inlay (scenery.c), the map stone green, a tablet
 * warm; the shapes below stand in under LANTERNFALL_PROPS_FLAT */
static void draw_tablet(const ent *e, float t) {
  bool map = e->sub == PK_MAPSTONE;
  float x = e->x, y = e->y, w = map ? 1.1f : 0.8f, hgt = map ? 1.5f : 1.0f;
  cw_color glow = map ? rgba(0.55f, 1, 0.7f, 1) : rgba(1, 0.85f, 0.55f, 1);
  if (!flat_props() && scenery_tablet(map, x, y, t)) { /* (painted: scenery.c) */
    light(x, y - hgt * 0.6f, 4.5f, glow, 0.7f + 0.15f * sinf(t * 3 + x), false);
    return;
  }
  cw_r2d_round_rect((cw_rect){ x - w * 0.5f, y - hgt, w, hgt }, 0.15f, 4, rgba(0.55f, 0.53f, 0.5f, 1));
  glowing(2.2f);
  for (int k = 0; k < 3; k++) cw_r2d_rect((cw_rect){ x - w * 0.32f, y - hgt * (0.78f - 0.22f * (float)k), w * (k == 1 ? 0.5f : 0.64f), 0.07f }, glow);
  glowing(1);
  light(x, y - hgt * 0.5f, 4.5f, glow, 0.7f + 0.15f * sinf(t * 3 + x), false);
}

static void draw_pickups(const sim *s, float t, float x0, float x1, float y0, float y1) {
  for (int i = 0; i < s->w->nents; i++) {
    const ent *e = &s->w->ents[i];
    if (e->x < x0 - 2 || e->x > x1 + 2 || e->y < y0 - 3 || e->y > y1 + 3) continue;
    if (e->kind == EK_PICKUP && !sim_got(s, e->id) && w_in((int)floorf(e->x), (int)roundf(e->y) - 1) && s->t[(int)roundf(e->y) - 1][(int)floorf(e->x)] == T_SECRET) continue; /* (still inside hidden rock) */
    if (e->kind == EK_PICKUP && !sim_got(s, e->id) && (e->sub == PK_MAPSTONE || e->sub == PK_LORE)) { draw_tablet(e, t); continue; }
    if (e->kind == EK_PICKUP && !sim_got(s, e->id)) {
      float bob = sinf(t * 2.5f + e->x) * 0.12f, y = e->y - 0.9f + bob;
      cw_color c = e->sub == PK_ABILITY ? rgba(1, 0.85f, 0.4f, 1) : e->sub == PK_HEALTH ? rgba(1, 0.45f, 0.5f, 1) : e->sub == PK_ENERGY ? rgba(0.45f, 0.85f, 1, 1) : rgba(0.85f, 0.6f, 1, 1);
      float spin = t * 1.5f;
      cw_vec2 d[4] = { v2(e->x, y - 0.42f), v2(e->x + 0.3f * cosf(spin), y), v2(e->x, y + 0.42f), v2(e->x - 0.3f * cosf(spin), y) };
      glowing(2.6f);
      cw_r2d_polygon(d, 4, c);
      glowing(1);
      cw_r2d_circle(v2(e->x, y), 0.12f, 8, rgba(1, 1, 1, 1));
      light(e->x, y, 6, c, 0.9f, false);
    }
    if (e->kind == EK_SAVE) { /* a shrine: a stone with a ring that glows once lit */
      bool lit = (s->saves_lit[e->id >> 3] >> (e->id & 7)) & 1;
      cw_r2d_round_rect((cw_rect){ e->x - 0.7f, e->y - 2.2f, 1.4f, 2.2f }, 0.5f, 6, rgba(0.72f, 0.7f, 0.66f, 1));
      cw_r2d_circle_lines(v2(e->x, e->y - 1.45f), 0.38f, 0.1f, 20, lit ? rgba(0.6f, 1, 0.9f, 1) : rgba(0.4f, 0.4f, 0.42f, 1));
      if (lit) light(e->x, e->y - 1.45f, 8, rgba(0.5f, 1, 0.9f, 1), 0.8f, false);
    }
  }
}

#ifdef LANTERNFALL_R2D_V2
/* the rock casts shadows: every run of solid tiles in a row in view is an occluder (the engine makes a distance field
 * of them, so the count costs little) */
static void submit_occluders(const sim *s, float x0, float y0, float x1, float y1) {
  for (int y = (int)floorf(y0) - 2; y <= (int)ceilf(y1) + 2; y++) {
    if (y < 0 || y >= TH) continue;
    int x = (int)floorf(x0) - 4, xe = (int)ceilf(x1) + 4;
    while (x <= xe) {
      while (x <= xe && !(w_in(x, y) && t_solid(s->t[y][x]))) x++;
      int a = x;
      while (x <= xe && w_in(x, y) && t_solid(s->t[y][x])) x++;
      if (x > a) {
        cw_vec2 q[4] = { { (float)a, (float)y }, { (float)x, (float)y }, { (float)x, (float)y + 1 }, { (float)a, (float)y + 1 } };
        cw_r2d_occluder(q, 4, true);
      }
    }
  }
}

/* shockwaves: a plunge's landing, a warden's fall, a hidden wall breaking */
typedef struct wave_fx { float x, y, age, size; } wave_fx;
static wave_fx waves[8];
static void add_wave(float x, float y, float size) {
  for (int i = 0; i < 8; i++)
    if (waves[i].age <= 0 || waves[i].age > 1) { waves[i] = (wave_fx){ x, y, 0.0001f, size }; return; }
}
static void draw_waves(void) {
  for (int i = 0; i < 8; i++) {
    wave_fx *w = &waves[i];
    if (w->age <= 0 || w->age > 1) continue;
    cw_r2d_shockwave((cw_vec2){ w->x, w->y }, w->age * w->size, 1.2f + w->size * 0.12f, 1 - w->age);
  }
}

/* water pools: each body in view drawn by the engine from the screen texture (refraction, the world mirrored on the
 * surface, caustics, a lit surface line), its surface a spring per column that splashes ripple */
typedef struct pool_fx { int x0, x1, y, depth; cw_water2d *surf; int seen; } pool_fx;
static pool_fx pools[12];
static pool_fx *pool_at(int x0, int x1, int y, int depth) {
  pool_fx *free_slot = NULL, *oldest = &pools[0];
  for (int i = 0; i < 12; i++) {
    pool_fx *p = &pools[i];
    if (p->surf && p->x0 == x0 && p->y == y) { p->x1 = x1, p->depth = depth; return p; }
    if (!p->surf && !free_slot) free_slot = p;
    if (p->seen < oldest->seen) oldest = p;
  }
  pool_fx *p = free_slot ? free_slot : oldest;
  if (p->surf) cw_water2d_free(p->surf);
  *p = (pool_fx){ x0, x1, y, depth, cw_water2d_new(&(cw_water2d_desc){ .columns = (x1 - x0) * 4 < 8 ? 8 : (x1 - x0) * 4, .width = (float)(x1 - x0) }), 0 };
  return p;
}
static void draw_water_v2(const sim *s, float x0, float y0, float x1, float y1, float t) {
  static int frame;
  frame++;
  for (int y = (int)y0 - 1; y <= (int)y1 + 1; y++)
    for (int x = (int)x0 - 1; x <= (int)x1 + 1;) {
      if (!w_in(x, y) || s->t[y][x] != T_WATER || (y > 0 && s->t[y - 1][x] == T_WATER)) { x++; continue; }
      int a = x;
      while (w_in(x, y) && s->t[y][x] == T_WATER && s->t[y - 1][x] != T_WATER) x++;
      int depth = 1;
      while (w_in(a, y + depth) && s->t[y + depth][a] == T_WATER) depth++;
      pool_fx *p = pool_at(a, x, y, depth);
      p->seen = frame;
      cw_vec2 tl = view_world_to_screen((cw_vec2){ (float)a, (float)y }), br = view_world_to_screen((cw_vec2){ (float)x, (float)(y + depth) });
      cw_r2d_water(&(cw_r2d_water_desc){ .area = { tl.x, tl.y, br.x - tl.x, br.y - tl.y }, .surface = p->surf, .time = t, .wave_height = zoom * 0.05f,
                                        .tint = rgba(0.06f, 0.3f, 0.42f, 0.55f), .refraction = zoom * 0.06f, .reflection = 0.55f, .caustics = 0.5f,
                                        .surface_glow = 0.7f });
    }
}
static void water_splash(float x, float y, float speed) {
  for (int i = 0; i < 12; i++) {
    pool_fx *p = &pools[i];
    if (p->surf && x >= (float)p->x0 && x <= (float)p->x1 && y >= (float)p->y - 2 && y <= (float)(p->y + p->depth)) cw_water2d_splash(p->surf, x - (float)p->x0, speed);
  }
}
#endif

static void draw_water(const sim *s, float x0, float y0, float x1, float y1, float t) {
  int region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  cw_color deep = mixc(hexc(REGIONS[region].mid, 1), rgba(0.2f, 0.55f, 0.75f, 1), 0.6f);
  for (int y = (int)y0 - 1; y <= (int)y1 + 1; y++)
    for (int x = (int)x0 - 1; x <= (int)x1 + 1; x++) {
      if (!w_in(x, y) || s->t[y][x] != T_WATER) continue;
      bool surface = y > 0 && s->t[y - 1][x] != T_WATER;
      cw_r2d_rect((cw_rect){ (float)x, (float)y, 1, 1 }, rgba(deep.r, deep.g, deep.b, 0.5f));
      if (surface) {
        float w0 = sinf(t * 2.1f + (float)x * 0.9f) * 0.05f, w1 = sinf(t * 2.1f + (float)(x + 1) * 0.9f) * 0.05f;
        quadc(v2((float)x, (float)y + w0), v2((float)x + 1, (float)y + w1), v2((float)x + 1, (float)y + 0.12f + w1), v2((float)x, (float)y + 0.12f + w0), rgba(0.85f, 1, 1, 0.55f));
      }
    }
}

/* ── the showcase (development, native): every creature in every state in the room in view, for close-ups ──
 *   LANTERNFALL_SHOWCASE=e      the enemies: a column per kind, a row per state (idle, the tell, the act, hurt)
 *   LANTERNFALL_SHOWCASE=b      the wardens: three columns, two rows; LANTERNFALL_SHOWCASE_STATE picks rest 0, tell 1,
 *                               act 2, hurt 3 (LANTERNFALL_SHOWCASE_MOVE the move, default each warden's first)
 *   LANTERNFALL_SHOWCASE_ZOOM=k the camera k times closer (enlarged); LANTERNFALL_SHOWCASE_ROWS=a,b only rows a..b
 * Each cell gets a lantern-like light where the hero would stand. The room's own enemies, warden and heroes are hidden. */
static int showcase_mode(void) {
  static int m = -1;
  if (m < 0) {
    const char *e = getenv("LANTERNFALL_SHOWCASE");
    m = !e ? 0 : e[0] == 'b' ? 2 : e[0] == 'h' ? 3 : 1;
  }
  return m;
}
static float showcase_zoom(void) {
  const char *e = getenv("LANTERNFALL_SHOWCASE_ZOOM");
  return e ? (float)atof(e) : 1;
}
/* LANTERNFALL_SHOWCASE_EMPTY: the same frame with no creature in it (the creature check's background) */
static bool showcase_empty(void) { return getenv("LANTERNFALL_SHOWCASE_EMPTY") != NULL; }
static void draw_showcase(int region, float t) {
  int mode = showcase_mode(), r0 = 0, r1 = 3;
  const char *rows = getenv("LANTERNFALL_SHOWCASE_ROWS");
  if (rows) sscanf(rows, "%d,%d", &r0, &r1);
  int tick = (int)(t * 60);
  if (mode == 3) { /* the heroes: standing, running, rising, a strike, mending; player 1 above, player 2 below */
    for (int i = 0; i < MAXP; i++)
      for (int k = 0; k < 5; k++) {
        player p = { .active = 1, .on_ground = 1, .state = PS_NORMAL, .facing_left = (uint8_t)(k == 4) };
        p.x = g_cam.position.x + ((float)k - 2) * 3.0f, p.y = g_cam.position.y + (float)i * 3.2f;
        if (k == 1) p.vx = RUN;
        if (k == 2) p.on_ground = 0, p.vy = -12;
        if (k == 3) p.atk_t = (int16_t)(tick % 19 < 14 ? 14 - tick % 19 : 0), p.atk_dir = 0; /* (striking as fast as a player can) */
        if (k == 4) p.mend_t = 30;
        if (k == 0) p.invuln = (int16_t)(60 - tick % 59); /* (just hurt: drawn faded) */
        if (k == 0) light(p.x - 1.2f, g_cam.position.y, 9, rgba(1, 0.85f, 0.6f, 1), 0.2f, true);
        if (flat_creatures() || showcase_empty()) continue;
        creature_hero(&p, k * 2 + i, region, t); /* (slot k * 2 + i: player i's colours, its own pendulum) */
      }
    return;
  }
  if (mode == 1) {
    float sx = 3.0f, sy = 2.5f;
    int nr = r1 - r0 + 1, c0 = 0, c1 = EN_KINDS - 1; /* LANTERNFALL_SHOWCASE_COLS=a,b: only kinds a..b */
    if (getenv("LANTERNFALL_SHOWCASE_COLS")) sscanf(getenv("LANTERNFALL_SHOWCASE_COLS"), "%d,%d", &c0, &c1);
    for (int r = r0; r <= r1; r++)
      for (int k = c0; k <= c1 && k < EN_KINDS; k++) {
        enemy e = { .kind = (uint8_t)k, .alive = 1, .hp = 3, .hp_max = 3, .aux = (int16_t)(r >= 2) }; /* (aux: a burrower out of the ground) */
        e.x = g_cam.position.x + ((float)(k - c0) - (float)(c1 - c0) * 0.5f) * sx;
        e.y = g_cam.position.y + ((float)(r - r0) - (float)(nr - 1) * 0.5f) * sy + 1.0f;
        e.facing_left = (uint8_t)(k & 1);
        if (k == EN_FLYER) e.y -= 0.5f;
        e.state = r == 1 ? ES_TELL : r == 2 ? ES_ACT : ES_IDLE;
        e.t = (int16_t)(r == 1 ? 10 + tick % 20 : tick % 40);
        if (r == 3) e.flash = (int16_t)(tick % 10 < 8 ? 8 - tick % 10 : 0), e.state = ES_REST; /* (struck every 10 ticks: faster than one player can) */
        e.hx = e.x, e.hy = e.y, e.vx = e.x + 2, e.vy = e.y;
        if (r == r0) light(e.x - 1.2f, g_cam.position.y, 9, rgba(1, 0.85f, 0.6f, 1), 0.3f, true); /* (one lantern per column) */
        if (!showcase_empty()) enemy_art(&e, region, t);
        VS.enemies++;
      }
  } else {
    int st = getenv("LANTERNFALL_SHOWCASE_STATE") ? atoi(getenv("LANTERNFALL_SHOWCASE_STATE")) : 0;
    int mv = getenv("LANTERNFALL_SHOWCASE_MOVE") ? atoi(getenv("LANTERNFALL_SHOWCASE_MOVE")) : -1;
    static const uint8_t FIRST[NBOSSES] = { BM_CHARGE, BM_SWEEP_LOW, BM_SWEEP_HIGH, BM_DIVE, BM_DIVE, BM_PILLARS };
    int only = getenv("LANTERNFALL_SHOWCASE_ONLY") ? atoi(getenv("LANTERNFALL_SHOWCASE_ONLY")) : -1;
    for (int i = 0; i < NBOSSES; i++) {
      int cx = i % 3, cy = i / 3;
      if (only >= 0 ? i != only : cy < r0 || cy > r1) continue;
      boss b = { .active = true, .alive = true, .idx = (uint8_t)i, .hp = 20, .hp_max = 20 };
      b.x = g_cam.position.x + ((float)cx - 1) * 9.5f;
      b.y = g_cam.position.y + (r0 == r1 ? 2.5f : (float)cy * 8.0f - 2.0f);
      if (only >= 0) b.x = g_cam.position.x, b.y = g_cam.position.y + (i == 3 || i == 4 ? 0 : 1.2f); /* (on the floor; the fliers above it) */
      b.facing_left = (uint8_t)(cx == 2);
      b.move = (uint8_t)(mv >= 0 ? mv : FIRST[i]);
      b.state = (uint8_t)(st == 1 ? ES_TELL : st == 2 ? ES_ACT : ES_REST);
      b.t = (int16_t)(st == 1 ? boss_tell_ticks(b.move) * 2 / 3 : tick % 30);
      if (st == 3) b.flash = (int16_t)(tick % 10 < 6 ? 6 - tick % 10 : 0);
      if (st == 4) b.state = ES_HURT, b.phase = 1, b.t = (int16_t)(30 + tick % 20); /* (4: the stagger at half health) */
      if (st == 5) b.phase = 1; /* (5: resting in the second phase) */
      light(b.x - 3.5f, b.y - 2.5f, 10, rgba(1, 0.85f, 0.6f, 1), 0.3f, true);
      if (!showcase_empty()) boss_art(&b, region, t);
    }
  }
}

void view_draw(const sim *s, float t) {
  double tv0 = now_ms();
  memset(&VS, 0, sizeof VS);

  if (!rockdist || rock_dirty) build_rockdist(s), rock_dirty = false;
  static int empty = -1; /* the perf gate's control: nothing of the world drawn */
  if (empty < 0) empty = getenv("LANTERNFALL_BENCH_EMPTY") != NULL;
  if (empty || view_canvas().y < 1) {
    cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = true, .clear_color = rgba(0, 0, 0, 1) });
    cw_r2d_end();
    return;
  }
  cw_vec2 cs = view_canvas();
  int region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  const region_info *g = &REGIONS[region];
  cw_color amb = mixc(hexc(g->sky, 1), rgba(1, 1, 1, 1), 0.55f);
#ifdef LANTERNFALL_R2D_V2
  /* the HDR canvas: bloom on what glows past 1, the soft tone curve (art under its knee is untouched), a light grade
   * toward the region's accent, a soft vignette; the lit layers get bounce light (GI) from what glows */
  cw_color accent = hexc(g->accent, 1);
  static cw_r2d_post post;
  post = (cw_r2d_post){ .hud_layer = L_HUD, .bloom = true, .bloom_threshold = 1.0f, .bloom_intensity = 0.55f, .bloom_levels = 4, .tone_knee = 0.78f,
                        .saturation = 1.12f, .contrast = region == R_FORGE ? 1.11f : 1.06f, .gain = mixc(rgba(1, 1, 1, 1), accent, 0.06f), .vignette = 0.22f };
  /* (an eighth of the canvas: from engine v0.38 its source pass is the cheap one again; the bench frame costs 0.2 ms
   * less on GL and 0.6 less on WebGPU than at the engine's High quarter, and 2% of its pixels differ by more than 6%) */
  static cw_r2d_gi gi = { .intensity = 0.8f, .resolution = 0.125f };
  static int gi_env = -1; /* LANTERNFALL_GI_RES: another share (measuring) */
  if (gi_env < 0) gi_env = getenv("LANTERNFALL_GI_RES") != NULL, gi.resolution = gi_env ? (float)atof(getenv("LANTERNFALL_GI_RES")) : gi.resolution;
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = true, .clear_color = hexc(g->sky, 1), .ambient = scalec(amb, 0.92f), .time = t, .post = perf_off("post") ? NULL : &post,
                                    .gi = g_gi ? &gi : NULL });
  cw_camera2d cam = { .position = g_cam.position, .zoom = zoom };
  for (int l = L_DROP; l <= L_FRONT; l++)
    cw_r2d_layer_set(l, &(cw_r2d_layer_desc){ .has_camera = l != L_WATER, .camera = cam, .lit = l >= L_WALL && l <= L_ACTORS,
                                              .occluder_depth = l == L_WALL ? 0.9f : 0, .screen_read = l == L_WATER, .distortion = l == L_FRONT ? 10 : 0 });
#else
  cw_r2d_begin(&(cw_r2d_pass_desc){ .clear = true, .clear_color = hexc(g->sky, 1), .ambient = scalec(amb, 0.97f), .time = t });
  cw_camera2d cam = { .position = g_cam.position, .zoom = zoom };
  for (int l = L_DROP; l <= L_FRONT; l++) cw_r2d_layer_set(l, &(cw_r2d_layer_desc){ .has_camera = true, .camera = cam, .lit = l >= L_WALL && l <= L_ACTORS });
#endif
  cw_r2d_layer_set(L_SKY, NULL);
  cw_r2d_layer_set(L_HUD, NULL);
  draw_sky(s, t, region);
  if (sky_only) { /* (the grounding gate: the backdrop alone, nothing of the room over it) */
    cw_r2d_end();
    return;
  }
  float vw = cs.x / zoom, vh = cs.y / zoom;
  float x0 = g_cam.position.x - vw * 0.5f, x1 = g_cam.position.x + vw * 0.5f, y0 = g_cam.position.y - vh * 0.5f, y1 = g_cam.position.y + vh * 0.5f;
  cw_r2d_use_layer(L_DROP);
  draw_drops(s, x0, x1, y0, y1, t);
  /* back walls of every room in view */
  cw_r2d_use_layer(L_WALL);
  for (int cy = (int)(y0 / CELL_H); cy <= (int)(y1 / CELL_H) && cy < GH; cy++)
    for (int cx = (int)(x0 / CELL_W); cx <= (int)(x1 / CELL_W) && cx < GW; cx++) {
      if (cx < 0 || cy < 0) continue;
      int r = s->w->cell_room[cy][cx];
      if (r == 0xffff) continue;
      const room *rm = &s->w->rooms[r];
      if (rm->x != cx && cx != (int)(x0 / CELL_W)) continue; /* once per room in view */
      if (rm->y != cy && cy != (int)(y0 / CELL_H)) continue;
      draw_room_wall(s, r, x0, y0, x1, y1);
    }
  if (!perf_off("under")) draw_cave_shade(s, x0, y0, x1, y1, region); /* (over the back wall, under the rock) */
  cw_r2d_use_layer(L_TILES);
  draw_tiles(s, x0, y0, x1, y1, t);
#ifdef LANTERNFALL_R2D_V2
  if (!perf_off("occl")) submit_occluders(s, x0, y0, x1, y1);
#endif
  for (int i = 0; i < s->w->nents; i++) {
    const ent *e = &s->w->ents[i];
    float ey0 = e->y, ey1 = e->y; /* (a support reaches len tiles down from the rock, or up from the ground) */
    if (e->kind == EK_PROP && e->sub == PR_SUPPORT) ey0 -= (e->hold & HOLD_FLOOR) ? (float)e->arg : 0, ey1 += (e->hold & HOLD_CEIL) ? (float)e->arg : 0;
    if (e->x < x0 - 3 || e->x > x1 + 3 || ey1 < y0 - 4 || ey0 > y1 + 6) continue;
    if (showcase_plain()) continue; /* (the creature check: the room's rock and sky, none of its lamps or props) */
    int er = s->w->rooms[e->room].region;
    cw_r2d_set_z(e->kind == EK_PROP ? (e->sub == PR_SUPPORT ? Z_SUPPORT : Z_PROP) : Z_THINGS); /* (the painted props in one band, the lamps over them; supports under the ledges) */
    if (e->kind == EK_PROP) draw_prop(e, &REGIONS[er], t);
    else if (e->kind == EK_LAMP) draw_lamp(e, &REGIONS[er], t, true);
    else if (e->kind == EK_ANCHOR) {
      cw_r2d_circle_lines(v2(e->x, e->y), 0.32f, 0.1f, 16, rgba(0.95f, 0.85f, 0.55f, 1));
      limb(v2(e->x, e->y - 0.3f), v2(e->x, e->y - 1.5f), 0.05f, 0.05f, rgba(0.5f, 0.45f, 0.4f, 1));
      light(e->x, e->y, 3.5f, rgba(1, 0.9f, 0.6f, 1), 0.5f, false);
    }
  }
  cw_r2d_set_z(Z_THINGS);
  draw_pickups(s, t, x0, x1, y0, y1);
  if (s->echo && s->echo_x > x0 - 2 && s->echo_x < x1 + 2 && s->echo_y > y0 - 3 && s->echo_y < y1 + 3) { /* your flame where you fell */
    float fl = 0.9f + 0.1f * sinf(t * 3), ey = s->echo_y - 1.0f + sinf(t * 2) * 0.1f;
    glowing(3.2f);
    cw_vec2 fp[4] = { v2(s->echo_x, ey - 0.55f * fl), v2(s->echo_x + 0.22f, ey), v2(s->echo_x, ey + 0.2f), v2(s->echo_x - 0.22f, ey) };
    cw_r2d_polygon(fp, 4, rgba(0.55f, 0.9f, 1, 1));
    glowing(1);
    light(s->echo_x, ey, 6, rgba(0.5f, 0.85f, 1, 1), 0.9f * fl, false);
  }
  shot_lights(s);
  cw_r2d_set_z(0);
  cw_r2d_use_layer(L_ACTORS);
  g_scarf_dye = sim_scarf_dye(s);
  if (showcase_mode()) draw_showcase(region, t);
  for (int i = 0; i < s->nen && !showcase_mode(); i++)
    if (s->en[i].alive) enemy_art(&s->en[i], region, t), VS.enemies++;
  creatures_draw_remnants(t);
  if (!showcase_mode()) boss_art(&s->b, region, t);
  for (int i = s->players - 1; i >= 0 && !showcase_mode() && !hide_players; i--) {
    const player *p = &s->p[i];
    if (p->state == PS_GRAPPLE && p->anchor >= 0 && p->anchor < s->pw.nanchors) { /* the line */
      const ent *a = s->pw.anchors[p->anchor];
      limb(v2(p->x, p->y - 1.1f), v2(a->x, a->y), 0.04f, 0.04f, rgba(1, 0.9f, 0.6f, 1));
    }
    if (flat_creatures()) draw_hero(s, i, t);
    else creature_hero(&s->p[i], i, region, t), creature_hero_track(&s->p[i], i);
  }
  /* effects: additive glows and particles over the lit scene */
  cw_r2d_use_layer(L_FX);
  cw_r2d_set_blend(CW_BLEND_ADD);
  glowing(1.8f); /* (unlit additive: intensity alone lifts them past 1 for the bloom) */
  draw_barriers(s, x0, y0, x1, y1, t);
  for (int i = 0; i < s->w->nents; i++) { /* halos round every light source, and the shrines' warmth */
    const ent *e = &s->w->ents[i];
    if (e->kind != EK_LAMP || showcase_plain() || e->x < x0 - 3 || e->x > x1 + 3 || e->y < y0 - 4 || e->y > y1 + 6) continue;
    cw_color acc = hexc(REGIONS[s->w->rooms[e->room].region].accent, 1);
    if (acc.r - acc.b < 0.2f) acc = mixc(acc, rgba(1, 0.72f, 0.4f, 1), 0.7f); /* (as the lamp) */
    if (e->sub == 8 && e->hold == HOLD_FLOOR) acc = rgba(0.45f, 0.75f, 1, 1); /* (a pilot light: blue) */
    cw_color sk = hexc(REGIONS[s->w->rooms[e->room].region].sky, 1);
    if (e->hold == HOLD_FLOOR && (e->sub == 5 || e->sub == 6) && sk.r > sk.b + 0.05f) acc = rgba(0.42f, 0.7f, 1, 1); /* (as the lamp) */
    if (e->sub == 9 && e->hold == HOLD_FLOOR) acc = rgba(1, 0.52f, 0.14f, 1);   /* (a lantern post: amber) */
    float cy = e->hold == HOLD_CEIL ? e->y + (float)e->arg * 0.45f + 0.35f : e->sub == 7 ? e->y - 1.1f : e->sub == 8 ? e->y - 0.75f : e->sub == 9 ? e->y - 1.79f : e->y - 0.55f;
    float fl = 0.85f + 0.15f * sinf(t * 7 + e->x);
    bool tinted = e->hold == HOLD_FLOOR && (e->sub == 8 || e->sub == 9 || acc.b > acc.r + 0.3f); /* (a coloured core: the accent stays its colour) */
    glow(e->x, cy, (tinted ? 2.2f : 1.6f) * fl, scalec(acc, tinted ? 0.62f : 0.45f));
    glow(e->x, cy, 0.5f, tinted ? scalec(acc, 0.7f) : rgba(1, 1, 0.9f, 0.8f));
  }
  for (int i = 0; i < s->players && !hide_players; i++) { /* the lantern's glow and the strike's arc */
    const player *p = &s->p[i];
    if (!p->active) continue;
    glow(p->x, p->y - 1.0f, 2.6f, rgba(1, 0.8f, 0.5f, 0.12f));
    if (!flat_creatures()) creature_hero_fx(p, i); /* (the strike's ribbon, the dash smear: creatures.c) */
    if (p->atk_t > 4 && flat_creatures()) {
      float k = 1 - (float)(p->atk_t - 4) / 10.0f, f = p->facing_left ? -1.0f : 1.0f;
      float a0, a1;
      cw_vec2 c = v2(p->x, p->y - 1.0f);
      if (p->atk_dir == 1) a0 = -2.6f, a1 = -0.5f;
      else if (p->atk_dir == 2) a0 = 0.5f, a1 = 2.6f;
      else a0 = f > 0 ? -1.2f : 1.9f, a1 = f > 0 ? 1.2f : 4.3f;
      cw_r2d_arc(c, 1.2f, 2.1f, a0 + (a1 - a0) * (k - 0.5f), a0 + (a1 - a0) * k, 14, rgba(0.85f, 0.95f, 1, 0.3f * (1 - k * 0.6f))); /* (soft: strikes come three a second) */
    }
    if (p->sprint) cw_r2d_rect((cw_rect){ p->x - (p->vx > 0 ? 1.8f : -0.4f) - (p->vx > 0 ? 0 : 1.4f), p->y - 1.6f, 1.8f, 1.4f }, rgba(1, 0.75f, 0.4f, 0.18f));
    if (p->state == PS_DASH && flat_creatures()) cw_r2d_rect((cw_rect){ p->x - (p->dash_dir > 0 ? 2.5f : 0), p->y - 1.3f, 2.5f, 0.9f }, rgba(0.6f, 0.9f, 1, 0.25f));
  }
  creatures_fx(s, t);
  draw_tells(s, t);
  for (int i = 0; i < s->nen; i++) { /* an eye's charge: the line it will burn, thin then bright */
    float ex0, ex1, ey;
    if (!s->en[i].alive || !enemy_eye_line(s, &s->en[i], &ex0, &ex1, &ey)) continue;
    float k = (float)s->en[i].t / (float)enemy_tell_ticks(EN_EYE);
    cw_r2d_rect((cw_rect){ fminf(ex0, ex1), ey - 0.03f - 0.05f * k, fabsf(ex1 - ex0), 0.06f + 0.1f * k }, rgba(1, 0.5f, 0.3f, 0.25f + 0.5f * k));
  }
  glowing(3.0f);
  draw_shots(s, t);
  glowing(1.8f);
  for (int i = 0; i < np; i++) {
    const part *q = &P[i];
    float k = q->life / q->max;
    if (!q->add) continue;
    cw_color c = q->c;
    c.a *= k;
    cw_r2d_sprite(&(cw_sprite){ .texture = A.spark, .pos = { q->x, q->y }, .size = { q->size, q->size }, .pivot = { 0.5f, 0.5f }, .color = c });
  }
  cw_r2d_set_blend(CW_BLEND_ALPHA);
  glowing(1);
  for (int i = 0; i < np; i++) {
    const part *q = &P[i];
    if (q->add) continue;
    float k = q->life / q->max;
    cw_color c = q->c;
    c.a *= fminf(1, k * 3);
    cw_r2d_sprite(&(cw_sprite){ .texture = q->kind == 1 ? A.leaf : A.soft, .pos = { q->x, q->y }, .size = { q->size, q->kind == 1 ? q->size * 0.5f : q->size },
                                .pivot = { 0.5f, 0.5f }, .rotation = q->rot, .color = c });
  }
  VS.particles = np;
  cw_r2d_use_layer(L_WATER);
#ifdef LANTERNFALL_R2D_V2
  if (!perf_off("water")) draw_water_v2(s, x0, y0, x1, y1, t);
  cw_r2d_use_layer(L_FRAME);
  if (!perf_off("frame")) draw_framing(s, t);
  cw_r2d_use_layer(L_FRONT); /* the distortion layer: shockwaves */
  if (!perf_off("dist")) draw_waves();
#else
  draw_water(s, x0, y0, x1, y1, t);
  cw_r2d_use_layer(L_FRAME);
  draw_framing(s, t);
#endif
  /* (no washes of colour over the screen: nothing in this game flashes a large area; blows are felt in the pad) */
  double te0 = now_ms();
  cw_r2d_end();
  VS.end_ms = (float)(now_ms() - te0), VS.submit_ms = (float)(te0 - tv0);
  (void)cur_tint, (void)last_hp_t;
}

/* ── effects from events ── */
void view_events(const sim *s) {
  int region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  creatures_events(s, region);
  cw_color acc = hexc(REGIONS[region].accent, 1), top = hexc(REGIONS[region].top, 1);
  for (int i = 0; i < s->players; i++) {
    const player *p = &s->p[i];
    uint32_t e = p->ev;
    if (e & (PE_JUMP | PE_WALLJ))
      for (int k = 0; k < 6; k++) emit(p->x + (frand() - 0.5f) * 0.6f, p->y, (frand() - 0.5f) * 3, -frand() * 1.5f, 0.4f, 0.35f, rgba(1, 1, 1, 0.35f), 0, false, 0);
    if (e & PE_DJUMP) burst(p->x, p->y - 0.2f, 14, 4, 0.45f, 0.35f, rgba(0.7f, 0.95f, 1, 0.8f), true, 0);
    if (e & PE_LAND)
      for (int k = 0; k < (p->land_v > 18 ? 14 : 6); k++) emit(p->x + (frand() - 0.5f) * 0.8f, p->y, (frand() - 0.5f) * 6, -frand() * 2, 0.5f, 0.45f, rgba(1, 1, 1, 0.3f), 0, false, 2);
    if (e & PE_DASH) burst(p->x, p->y - 0.9f, 10, 6, 0.3f, 0.3f, rgba(0.6f, 0.9f, 1, 0.9f), true, 0);
    if (e & PE_POUND_LAND) burst(p->x, p->y, 30, 10, 0.6f, 0.5f, scalec(acc, 1), true, 6);
#ifdef LANTERNFALL_R2D_V2
    if (e & PE_POUND_LAND) add_wave(p->x, p->y - 0.3f, 7);
    if (e & PE_SPLASH) water_splash(p->x, p->y, 3.5f);
    if (p->state == PS_SWIM && (s->tick % 12) == 0) water_splash(p->x, p->y - 1.6f, 0.8f);
#endif
    if (e & PE_SPLASH)
      for (int k = 0; k < 16; k++) emit(p->x + (frand() - 0.5f), p->y - 1.2f, (frand() - 0.5f) * 5, -4 - frand() * 5, 0.7f, 0.25f, rgba(0.8f, 1, 1, 0.8f), 0, false, 25);
    if (e & PE_GRAPPLE) burst(p->x, p->y - 1.1f, 8, 3, 0.3f, 0.25f, rgba(1, 0.9f, 0.6f, 1), true, 0);
    if (p->state == PS_SWIM && (s->tick % 9) == 0) emit(p->x, p->y - 1.6f, (frand() - 0.5f) * 0.5f, -1.5f, 1.2f, 0.18f, rgba(0.85f, 1, 1, 0.7f), 0, false, -1);
    if (p->state == PS_DASH && (s->tick & 1)) emit(p->x, p->y - 0.9f, 0, 0, 0.25f, 1.2f, rgba(0.5f, 0.85f, 1, 0.35f), 0, true, 0);
    if (p->on_ground && fabsf(p->vx) > 6 && (s->tick % 7) == 0) emit(p->x, p->y, -p->vx * 0.05f, -0.6f, 0.4f, 0.3f, rgba(1, 1, 1, 0.22f), 0, false, 0);
  }
  for (int i = 0; i < s->nev; i++) {
    const event *e = &s->ev[i];
    switch (e->kind) {
    case EV_KILL:
      burst(e->x, e->y, 30, 9, 0.7f, 0.45f, rgba(1, 0.55f, 0.35f, 1), true, 4);
      emit(e->x, e->y, 0, 0, 0.22f, 2.0f, rgba(1, 0.95f, 0.8f, 0.55f), 0, true, 0);
#ifdef LANTERNFALL_R2D_V2
      add_wave(e->x, e->y, 3);
#endif
      break;
    case EV_HIT:
      burst(e->x, e->y, e->a == 0 ? 16 : 8, e->a == 0 ? 8 : 5, 0.3f, 0.3f, e->a == 2 ? rgba(0.8f, 0.85f, 1, 1) : rgba(1, 0.85f, 0.6f, 1), true, 0);
      if (e->a == 0) emit(e->x, e->y, 0, 0, 0.18f, 1.8f, rgba(1, 0.95f, 0.85f, 0.55f), 0, true, 0); /* (the impact star: small, fading) */
      break;
    case EV_PARRY: burst(e->x, e->y, 12, 7, 0.25f, 0.25f, rgba(0.9f, 0.95f, 1, 1), true, 0), emit(e->x, e->y, 0, 0, 0.1f, 1.2f, rgba(0.8f, 0.9f, 1, 1), 0, true, 0); break;
    case EV_BOSS_PHASE:
#ifdef LANTERNFALL_R2D_V2
      add_wave(e->x, e->y, 12);
#endif
      burst(e->x, e->y, 70, 10, 1.0f, 0.5f, rgba(1, 0.6f, 0.4f, 1), true, 0);
      break;
    case EV_TRIAL: rock_dirty = true; break;
    case EV_TRIAL_WAVE: burst(e->x, e->y, 30, 8, 0.8f, 0.4f, rgba(1, 0.5f, 0.35f, 1), true, 0); break;
    case EV_TRIAL_DONE: rock_dirty = true; break;
    case EV_ECHO: burst(e->x, e->y - (e->a ? 0 : 1.0f), 40, 5, 1.0f, 0.4f, rgba(0.55f, 0.9f, 1, 1), true, -1); break;
    case EV_CHARM: burst(e->x, e->y - 0.9f, 60, 7, 1.2f, 0.45f, rgba(0.85f, 0.6f, 1, 1), true, -1); break;
    case EV_BOSS_HIT: burst(e->x, e->y, 10, 6, 0.35f, 0.35f, rgba(1, 0.9f, 0.7f, 1), true, 0); break;
    case EV_BOSS_DOWN:
#ifdef LANTERNFALL_R2D_V2
      add_wave(e->x, e->y, 14);
#endif
      rock_dirty = true; burst(e->x, e->y, 120, 12, 1.4f, 0.6f, rgba(1, 0.85f, 0.5f, 1), true, 2); break;
    case EV_BOSS_TELL: break;
    case EV_PICKUP: burst(e->x, e->y - 0.9f, 50, 6, 1.0f, 0.45f, rgba(1, 0.9f, 0.55f, 1), true, -1); break;
    case EV_SAVE: burst(e->x, e->y - 1.45f, 30, 3, 1.2f, 0.4f, rgba(0.6f, 1, 0.9f, 1), true, -2); break;
    case EV_SEAL: case EV_BOSS_DOWN + 100: rock_dirty = true; break;
    case EV_BREAK: rock_dirty = true; burst(e->x, e->y, 26, 7, 0.9f, 0.4f, scalec(top, 0.8f), false, 22); break;
    case EV_SECRET:
#ifdef LANTERNFALL_R2D_V2
      add_wave(e->x + 0.5f, e->y + 0.5f, 5);
#endif
      rock_dirty = true; burst(e->x + 0.5f, e->y + 0.5f, 30, 6, 0.9f, 0.45f, rgba(0.85f, 0.75f, 0.65f, 1), false, 18); break;
    case EV_SHOT_HIT: burst(e->x, e->y, 8, 4, 0.3f, 0.3f, rgba(1, 0.8f, 0.6f, 1), true, 0); break;
    case EV_HURT: break;
    case EV_BOUNCE: burst(e->x, e->y, 10, 4, 0.3f, 0.3f, rgba(1, 1, 1, 0.9f), true, 0); break;
    default: break;
    }
  }
}

void view_tick(const sim *s, float dt) {
  creatures_tick(dt);
#ifdef LANTERNFALL_R2D_V2
  for (int i = 0; i < 8; i++) if (waves[i].age > 0 && waves[i].age <= 1) waves[i].age += dt * 1.6f;
  for (int i = 0; i < 12; i++) if (pools[i].surf) cw_water2d_step(pools[i].surf, dt > 0 ? dt : 0);
#endif
  /* ambient motes for the region: fireflies, embers, snow, bubbles, petals, spores */
  int region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  cw_vec2 cs = view_canvas();
  float vw = cs.x / zoom, vh = cs.y / zoom;
  if (frand() < 0.5f) {
    float x = g_cam.position.x + (frand() - 0.5f) * vw, y = g_cam.position.y + (frand() - 0.5f) * vh;
    cw_color acc = hexc(REGIONS[region].accent, 1);
    switch (region) {
    case R_FORGE: emit(x, g_cam.position.y + vh * 0.5f, (frand() - 0.5f) * 0.5f, -1.5f - frand(), 4, 0.18f, rgba(1, 0.6f, 0.2f, 0.9f), 0, true, -0.2f); break;
    case R_FROST: case R_SKY: emit(x, g_cam.position.y - vh * 0.5f, 0.6f, 1.2f + frand(), 7, 0.16f, rgba(1, 1, 1, 0.8f), 0, false, 0); break;
    case R_TIDAL: case R_GLASS: emit(x, y, 0, -0.6f, 4, 0.14f, rgba(0.8f, 1, 1, 0.5f), 0, true, -0.1f); break;
    case R_BLOOM: case R_ROOTWAY: emit(x, g_cam.position.y - vh * 0.5f, 0.8f, 0.9f, 7, 0.3f, scalec(acc, 1), 1, false, 0.05f); break;
    default: emit(x, y, (frand() - 0.5f) * 0.4f, (frand() - 0.5f) * 0.4f, 5, 0.15f, rgba(acc.r, acc.g, acc.b, 0.9f), 0, true, 0); break;
    }
  }
  for (int i = 0; i < np;) {
    part *q = &P[i];
    q->life -= dt;
    if (q->life <= 0) { P[i] = P[--np]; continue; }
    q->vy += q->grav * dt;
    q->x += q->vx * dt, q->y += q->vy * dt;
    q->rot += q->spin * dt;
    if (q->kind == 1) q->vx += sinf(q->life * 2 + q->x) * 0.6f * dt;
    i++;
  }
}

view_stats view_get_stats(void) { return VS; }

/* ── the grounding gate's view of the backdrop (tests/lanternfall-grounding.mjs, through main.c's debug commands) ── */
void view_lock_camera(bool lock, float x, float y) { cam_locked = lock, cam_lock = (cw_vec2){ x, y }; }
void view_sky_only(bool on) { sky_only = on; }
void view_par_only(int k) { par_only = k; }
void view_hide_players(bool on) { hide_players = on; }

/* is the sky layer all that is drawn at this canvas point: an open tile well away from the rock (no back wall), not a
 * drop's dusk at a room's edge, none of the framing's silhouettes at the room's sides or hanging from its ceiling, no
 * prop, lamp, pickup, anchor, enemy, warden or player near enough to paint over it */
static bool sky_clear_at(const sim *s, float px, float py) {
  cw_vec2 cs = view_canvas();
  float wx = (px - cs.x * 0.5f) / zoom + g_cam.position.x, wy = (py - cs.y * 0.5f) / zoom + g_cam.position.y;
  int tx = (int)floorf(wx), ty = (int)floorf(wy);
  if (!w_in(tx, ty) || !rockdist) return false;
  if (s->t[ty][tx] != T_EMPTY || rockdist[ty][tx] < 6) return false;
  int row = ty % CELL_H;
  if (row < 1 || row >= CELL_H - 1) return false; /* (a drop's dusk, a shaft's dark) */
  int r = w_room_at(s->w, wx, wy);
  if (r < 0) return false;
  const room *rm = &s->w->rooms[r];
  float X0 = (float)(rm->x * CELL_W), X1 = (float)((rm->x + rm->w) * CELL_W), Y0 = (float)(rm->y * CELL_H);
  if (wx < X0 + 5 || wx > X1 - 5 || wy < Y0 + 9) return false; /* (the framing) */
  for (int i = 0; i < s->w->nents; i++) {
    const ent *e = &s->w->ents[i];
    float reach = e->kind == EK_LAMP ? 2.8f : e->kind == EK_PROP && e->sub >= PR_PIPE ? 3.0f : 1.5f;
    float ey = e->y + (e->kind == EK_PROP && e->sub == PR_SUPPORT ? ((e->hold & HOLD_CEIL) ? (float)e->arg * 0.5f : -(float)e->arg * 0.5f) : 0);
    if (fabsf(e->x - wx) < reach && fabsf(ey - wy) < reach + 1.5f) return false;
  }
  for (int i = 0; i < s->nen; i++)
    if (s->en[i].alive && fabsf(s->en[i].x - wx) < 2.5f && fabsf(s->en[i].y - wy) < 2.5f) return false;
  if (s->b.active && fabsf(s->b.x - wx) < 8 && fabsf(s->b.y - wy) < 8) return false;
  if (!hide_players)
    for (int i = 0; i < s->players; i++)
      if (s->p[i].active && fabsf(s->p[i].x - wx) < 7 && fabsf(s->p[i].y - wy) < 7) return false;
  if (s->echo && fabsf(s->echo_x - wx) < 7 && fabsf(s->echo_y - wy) < 7) return false;
  return true;
}

/* JSON: the canvas, the camera, the room, and for each depth its place on the canvas, its colour and every standing
 * feature's foot in this view (canvas pixels: sx the foot's centre, sy the ground line, hw the half width; clear: the
 * sky layer is all that is drawn in a patch round the foot) */
void view_par_report(const sim *s, cw_reply *r) {
  cw_vec2 cs = view_canvas();
  int region = s->room >= 0 ? s->w->rooms[s->room].region : 0;
  par_layer L[3];
  par_layout(s, region, L);
  cw_reply_printf(r, "{\"canvas\":[%g,%g],\"zoom\":%g,\"cam\":[%g,%g],\"room\":%d,\"region\":%d,\"lift\":%d,\"layers\":[", (double)cs.x, (double)cs.y, (double)zoom, (double)g_cam.position.x,
                  (double)g_cam.position.y, s->room, region, art_par_lift_rows());
  for (int k = 0; k < 3; k++) {
    const par_layer *l = &L[k];
    cw_reply_printf(r, "%s{\"k\":%d,\"tex\":%d,\"y0\":%g,\"h\":%g,\"w\":%g,\"u0\":%g,\"su\":%g,\"ground\":%g,\"col\":[%g,%g,%g],\"all\":[", k ? "," : "", k, l->tex, (double)l->y0, (double)l->h,
                    (double)l->w, (double)l->u0, (double)l->su, (double)l->ground, (double)l->col.r, (double)l->col.g, (double)l->col.b);
    par_feature ft[16];
    int n = l->tex == PAR_RIDGE ? 0 : art_par_features(l->tex, ft, 16), m = 0;
    for (int i = 0; i < n; i++) /* every feature of the family, in texture shares (the gate measures them in the texture itself) */
      cw_reply_printf(r, "%s{\"id\":%d,\"x\":%g,\"hw\":%g,\"top\":%g}", i ? "," : "", ft[i].id, (double)ft[i].x, (double)ft[i].hw, (double)ft[i].top);
    cw_reply_printf(r, "],\"copies\":[");
    for (int i = 0; i < n; i++) {
      float gy = l->y0 + l->ground * l->h, hw = ft[i].hw * l->w;
      for (int c = (int)floorf(l->u0) - 1; c <= (int)ceilf(l->u0 + l->su) + 1; c++) { /* every copy of the wrapped texture that puts the foot on the canvas */
        float sx = (ft[i].x + (float)c - l->u0) * l->w;
        if (sx < -hw || sx > cs.x + hw) continue;
        bool clear = true; /* (the pixels the gate samples: under the foot and just above the ground line) */
        for (float dx = -hw; dx <= hw && clear; dx += hw > 0 ? hw : 1)
          for (float dy = -8; dy <= 8 && clear; dy += 8) clear = sky_clear_at(s, sx + dx, gy + dy);
        cw_reply_printf(r, "%s{\"id\":%d,\"x\":%g,\"top\":%g,\"sx\":%g,\"sy\":%g,\"hw\":%g,\"clear\":%d}", m++ ? "," : "", ft[i].id, (double)ft[i].x, (double)(l->y0 + ft[i].top * l->h), (double)sx,
                        (double)gy, (double)hw, clear ? 1 : 0);
      }
    }
    cw_reply_printf(r, "]}");
  }
  cw_reply_printf(r, "],\"families\":["); /* every family: its ground line and what stands on it, in texture shares */
  for (int k = 0; k < NPAR; k++) {
    par_feature ft[16];
    int n = k == PAR_RIDGE ? 0 : art_par_features(k, ft, 16);
    cw_reply_printf(r, "%s{\"tex\":%d,\"ground\":%g,\"all\":[", k ? "," : "", k, (double)(k == PAR_RIDGE ? 1.0f : art_par_ground(k)));
    for (int i = 0; i < n; i++) cw_reply_printf(r, "%s{\"id\":%d,\"x\":%g,\"hw\":%g,\"top\":%g}", i ? "," : "", ft[i].id, (double)ft[i].x, (double)ft[i].hw, (double)ft[i].top);
    cw_reply_printf(r, "]}");
  }
  cw_reply_printf(r, "]}");
}
