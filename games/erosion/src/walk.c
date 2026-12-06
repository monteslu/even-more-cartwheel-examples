/* erosion: Erosion's walk and its ball taken over (port.h), after his viewer.js and ball.js.
 *
 *   the walk     his walkView() and the ball's place on his walk's line, sampled by the tools every 1/30 s round the
 *                loop (the camera WALK.behind back from the ball, looking past it and a little up): played back here
 *                from where it is, at his pace
 *   taken over   the left stick pushes the ball the way it points as the camera looks (his roll(): it gathers speed
 *                and loses it in the sand, runs down the sand's slopes, is turned back off the walls); the right
 *                stick turns the view about it; the camera follows behind it as his follow() does (as far back as
 *                the walls let it, drawn in at once and let out slowly), coming round after it as it rolls on
 *                unless it was turned a moment ago. Back returns to the walk. */
#include <math.h>
#include <string.h>

#include "port.h"

#define PI_F 3.14159265f
static const float FOLLOW_DISTANCE = 4, FOLLOW_LIFT = 0.5f, FOLLOW_CLEAR = 0.3f;
static const float ROLL_PACE = 2.4f, ROLL_RUN = 5, ROLL_GRIP = 2, ROLL_DRAG = 1, ROLL_SAND = 0.6f, ROLL_BOUNCE = 0.3f, ROLL_FEEL = 0.4f;
/* the game's roll: the stick's full push his run (the walk's pace is his pushed pace), the brake taking most of the
 * speed in a second; the push never more than PUSH_MAX (m/s²: a slope steeper than about 35 degrees is climbed on
 * what speed the ball brings to it), and never holding the ball back once it goes faster than the push would take it
 * (downhill, off a chute). In the air: gravity (the roll's 7 m/s² is a rolling ball's share of it, 5/7), a quarter of
 * the push, and the landing taking the speed into the ground and keeping the rest. */
static const float GAME_ROLL = 5.2f, BRAKE = 3.5f, PUSH_MAX = 4.2f, GRAVITY = 9.8f, ROLL_G = 7, AIR_PUSH = 0.25f;
/* the quicksand's drag (s⁻¹ and m/s²), a chute's: how fast it takes the ball along (m/s), how hard (m/s²) */
static const float QUICK_DRAG = 3.2f, QUICK_SAND = 2.4f, CHUTE_SPEED = 10.5f, CHUTE_PUSH = 4.2f, CHUTE_HOLD = 6, CHUTE_SAND = 0.08f;

static struct {
  int mode;
  float tour, clock, turned, t;
  float pos[3], aim[3], focus[3];
  float yaw, pitch, arm, raised, blend, fov;
  float ball[3], vel[3], last[3];
  float quat[4];
  int knocks;
  float knock_speed;
  bool game; /* the game has the ball (no taking over from the walk; its own roll) */
  /* in the air: since when (s), and the landings so far with how hard the last (m/s into the ground) */
  bool air;
  float air_from, air_last;
  int lands;
  float land_speed;
  course_at here; /* the course's ground under the ball */
  float frees[3];   /* the camera's free reach the last three frames */
  float wall_n[2];  /* against a wall: the way into it (xz), and the frames since it was */
  int walled;
} K;

static void settle(float p[3], float *v);
static float angle_wrap(float a) { return atan2f(sinf(a), cosf(a)); }
static void facing(float yaw, float pitch, float out[3]) { out[0] = -sinf(yaw) * cosf(pitch), out[1] = sinf(pitch), out[2] = cosf(yaw) * cosf(pitch); }

static void walk_row(float time, float row[12]) {
  float f = fmodf(time, A.walk_period);
  if (f < 0) f += A.walk_period;
  f /= A.walk_dt;
  int i = (int)floorf(f) % A.walk_n, j = (i + 1) % A.walk_n;
  float a = f - floorf(f);
  const float *r0 = &A.walk[i * 12], *r1 = &A.walk[j * 12];
  for (int k = 0; k < 12; k++) row[k] = r0[k] + (r1[k] - r0[k]) * a;
  row[3] = r0[3] + angle_wrap(r1[3] - r0[3]) * a;
}

static void spin(const float from[3], const float to[3]) {
  float dx = to[0] - from[0], dz = to[2] - from[2], moved = sqrtf(dx * dx + dz * dz);
  if (moved < 1e-6f || moved > 2) return;
  float ax = dz / moved, az = -dx / moved, h = moved / BALL_RADIUS * 0.5f, s = sinf(h);
  float q[4] = { ax * s, 0, az * s, cosf(h) }, *p = K.quat;
  /* premultiply: q * p */
  float r[4] = { q[3] * p[0] + q[0] * p[3] + q[1] * p[2] - q[2] * p[1], q[3] * p[1] - q[0] * p[2] + q[1] * p[3] + q[2] * p[0],
                 q[3] * p[2] + q[0] * p[1] - q[1] * p[0] + q[2] * p[3], q[3] * p[3] - q[0] * p[0] - q[1] * p[1] - q[2] * p[2] };
  float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
  for (int k = 0; k < 4; k++) p[k] = r[k] / l;
}

void walk_init(float start) {
  int knocks = K.knocks;
  memset(&K, 0, sizeof K);
  K.knocks = knocks;
  K.tour = start;
  K.quat[3] = 1;
  K.fov = 52, K.blend = 1;
  float row[12];
  walk_row(start, row);
  memcpy(K.pos, row, 12), K.yaw = row[3], K.pitch = row[4], memcpy(K.ball, row + 5, 12), memcpy(K.last, K.ball, 12);
  K.t = row[9];
}

int walk_mode(void) { return K.mode; }
float walk_ball_t(void) { return K.t; }
float walk_yaw(void) { return K.yaw; }
/* where the walk's table starts its loop: the start line of a course */
float walk_start_t(void) { return A.walk[9]; }

/* the ball put down on the course at t (in the middle of the room it has there, at rest), the camera behind it looking
 * along the canyon; the game has it from now on. snap: the camera there at once */
void walk_place(float t, bool snap) {
  K.game = true, K.mode = 1;
  cpt c;
  ero_centre(t, &c);
  /* (on the safe line: on a course the room's middle may be a sinkhole) */
  float u = ero_safe(t);
  K.ball[0] = c.x + c.nx * u, K.ball[2] = c.z + c.nz * u, K.t = t;
  K.air = false, K.air_last = 0;
  settle(K.ball, NULL);
  memcpy(K.last, K.ball, 12);
  memset(K.vel, 0, sizeof K.vel);
  K.yaw = atan2f(-c.tx, c.tz), K.pitch = -0.12f;
  K.focus[0] = K.ball[0], K.focus[1] = K.ball[1] + FOLLOW_LIFT, K.focus[2] = K.ball[2];
  K.turned = K.clock;
  if (snap) {
    float f[3];
    facing(K.yaw, K.pitch, f);
    K.arm = FOLLOW_DISTANCE, K.raised = 0;
    for (int i = 0; i < 3; i++) K.pos[i] = K.focus[i] - f[i] * K.arm, K.aim[i] = K.focus[i] + f[i] * 12;
    K.blend = 1;
  } else K.blend = 0.3f;
}

/* the safe line `ahead` metres past where the ball is (the bot's aim: the walk's line, round what the course has in
 * the way; the room's middle on his canyon) */
void walk_line_ahead(float ahead, float out[3]) {
  cpt c;
  float t = ero_wrap(K.t + ahead);
  ero_centre(t, &c);
  float u = ero_safe(t);
  out[0] = c.x + c.nx * u, out[1] = K.ball[1], out[2] = c.z + c.nz * u;
}

/* the ball knocked (a rock that hit it): its speed scaled by `keep`, then (vx, vy, vz) added; up into the air if vy */
void walk_kick(float vx, float vy, float vz, float keep) {
  for (int i = 0; i < 3; i++) K.vel[i] *= keep;
  K.vel[0] += vx, K.vel[2] += vz;
  if (vy > 0) K.vel[1] = (K.air ? K.vel[1] : 0) + vy, K.air = true, K.air_from = K.clock;
}
bool walk_in_air(void) { return K.air; }
/* the ball moved aside (dx, dz) where it stands, kept in the slot (the course's checks) */
void walk_shift(float dx, float dz) {
  K.ball[0] += dx, K.ball[2] += dz;
  settle(K.ball, NULL);
  memcpy(K.last, K.ball, 12);
  K.focus[0] = K.ball[0], K.focus[2] = K.ball[2];
}
float walk_air_last(void) { return K.air_last; }
float walk_tour_time(void) { return fmodf(K.tour, A.walk_period); }
void walk_set_tour_time(float t) { K.tour = t, K.mode = 0; }

/* the ball kept in the slot, clear of the walls, on the sand; what of v went into a wall turned back off it */
/* the height the ball's middle rests at over (t, u): the highest of the sand under it and round it (its own curve
 * over the sand's ripples and a sinkhole's rim), less what it sinks in */
static float rest_y(float t, float u) {
  static const float R = 0.22f, DROP = 0.0574f; /* (the ball's curve 22 cm off its lowest point: BALL_RADIUS - sqrt(r² - R²)) */
  float y = ero_floor(t, u);
  float a = ero_floor(t + R, u) - DROP, b = ero_floor(t - R, u) - DROP, c = ero_floor(t, u + R) - DROP, d = ero_floor(t, u - R) - DROP;
  y = fmaxf(y, fmaxf(fmaxf(a, b), fmaxf(c, d)));
  return y + BALL_RADIUS - BALL_SUNK;
}

static void settle(float p[3], float *v) {
  float u;
  cpt c;
  K.t = ero_locate(p[0], p[2], K.t, &u, &c);
  float low, high;
  ero_room(K.t, &low, &high);
  if (K.air) {
    /* (in the air: the slot from 60 cm over the sand up as well, where the ball is that high and the slot there has
     * room for it) */
    float al, ah;
    ero_room_air(K.t, &al, &ah);
    if (p[1] - rest_y(K.t, u) > 0.3f && al < ah) low = fmaxf(low, al), high = fminf(high, ah);
  }
  float uu = low < high ? fminf(high, fmaxf(low, u)) : (low + high) / 2, wall = (u > uu) - (u < uu);
  K.walled++;
  if (wall != 0) {
    K.wall_n[0] = c.nx * wall, K.wall_n[1] = c.nz * wall, K.walled = 0;
    p[0] += c.nx * (uu - u), p[2] += c.nz * (uu - u);
    float into = v ? (v[0] * c.nx + v[2] * c.nz) * wall : 0;
    if (into > 0) v[0] -= c.nx * into * wall * (1 + ROLL_BOUNCE), v[2] -= c.nz * into * wall * (1 + ROLL_BOUNCE);
    if (into > 0.25f) K.knocks++, K.knock_speed = into;
  }
  if (!v) p[1] = rest_y(K.t, uu);
}

/* the sand's slope under the ball, world x and z (its rest height's, over a fifth of a metre each way: what the ball
 * feels, not each ripple) */
static void slope_at(float t, float u, const cpt *c, float g[2]) {
  float e = K.game ? 0.2f : ROLL_FEEL;
  float across = (rest_y(t, u + e) - rest_y(t, u - e)) / (2 * e), along = (rest_y(t + e, u) - rest_y(t - e, u)) / (2 * e);
  g[0] = c->nx * across + c->tx * along, g[1] = c->nz * across + c->tz * along;
}

static void roll(const float wish[2], float dt, bool run, bool brake) {
  float u;
  cpt c;
  K.t = ero_locate(K.ball[0], K.ball[2], K.t, &u, &c);
  course_ground(K.t, u, &K.here);
  float g[2];
  slope_at(K.t, u, &c, g);
  bool push = wish[0] * wish[0] + wish[1] * wish[1] > 1e-6f;
  if (!K.game) {
    /* (his roll, the title's ball taken over: on the sand, never in the air) */
    K.vel[0] -= ROLL_G * g[0] * dt, K.vel[2] -= ROLL_G * g[1] * dt;
    if (brake) {
      float k = expf(-dt * BRAKE);
      K.vel[0] *= k, K.vel[2] *= k;
    } else if (push) {
      float k = 1 - expf(-dt * ROLL_GRIP), sp = run ? ROLL_RUN : ROLL_PACE;
      K.vel[0] += (wish[0] * sp - K.vel[0]) * k, K.vel[2] += (wish[1] * sp - K.vel[2]) * k;
    } else {
      float k = expf(-dt * ROLL_DRAG);
      K.vel[0] *= k, K.vel[2] *= k;
    }
    float speed = sqrtf(K.vel[0] * K.vel[0] + K.vel[2] * K.vel[2]);
    if (speed > 0) { float k = fmaxf(0, speed - ROLL_SAND * dt) / speed; K.vel[0] *= k, K.vel[2] *= k; }
    K.vel[1] = 0;
    K.ball[0] += K.vel[0] * dt, K.ball[2] += K.vel[2] * dt;
    settle(K.ball, K.vel);
    float uu;
    K.t = ero_locate(K.ball[0], K.ball[2], K.t, &uu, NULL);
    K.ball[1] = rest_y(K.t, uu);
    return;
  }
  if (!K.air) {
    /* down the slope: a rolling ball's share of gravity along it, as it goes across the ground */
    float gg = 1 + g[0] * g[0] + g[1] * g[1];
    K.vel[0] -= ROLL_G * g[0] / gg * dt, K.vel[2] -= ROLL_G * g[1] / gg * dt;
  } else K.vel[1] -= GRAVITY * dt;
  float sand = ROLL_SAND;
  if (brake && !K.air) {
    float k = expf(-dt * BRAKE);
    K.vel[0] *= k, K.vel[2] *= k;
  } else if (push) {
    /* the push: up to the stick's speed the way it points (never past it, never holding back what is past it), and
     * what goes aside of the push taken off as his grip turns the ball */
    float wl = sqrtf(wish[0] * wish[0] + wish[1] * wish[1]), wx = wish[0] / wl, wz = wish[1] / wl, sp = GAME_ROLL * fminf(1, wl);
    /* (pushed into a wall it is against: along it, the way round the course if straight into it, as a ball pressed to
     * a wall rolls along it) */
    float into = wx * K.wall_n[0] + wz * K.wall_n[1];
    if (K.walled < 3 && into > 0 && !K.air) {
      wx -= K.wall_n[0] * into, wz -= K.wall_n[1] * into;
      float l = sqrtf(wx * wx + wz * wz);
      if (l < 0.25f) wx = c.tx, wz = c.tz;
      else wx /= l, wz /= l;
    }
    float was = sqrtf(K.vel[0] * K.vel[0] + K.vel[2] * K.vel[2]);
    float on = K.vel[0] * wx + K.vel[2] * wz, sx = K.vel[0] - on * wx, sz = K.vel[2] - on * wz;
    float k = 1 - expf(-dt * ROLL_GRIP), share = K.air ? AIR_PUSH : 1;
    if (on < sp) on += fminf((sp - on) * k / dt, PUSH_MAX) * dt * share;
    sx *= 1 - k * share, sz *= 1 - k * share;
    K.vel[0] = on * wx + sx, K.vel[2] = on * wz + sz;
    /* (turned, not slowed: steered while it rolls the way the stick points, more or less, it keeps its speed, as a
     * ball rolling on sand turns on its grip) */
    float now = sqrtf(K.vel[0] * K.vel[0] + K.vel[2] * K.vel[2]);
    if (on > 0.3f * was && now < was && now > 1e-3f) { float s = was / now; K.vel[0] *= s, K.vel[2] *= s; }
  } else if (!K.air) {
    float k = expf(-dt * ROLL_DRAG);
    K.vel[0] *= k, K.vel[2] *= k;
  }
  if (!K.air) {
    /* the quicksand drags; a chute takes the ball along, the polished rock hardly holding it */
    if (K.here.quick > 0) {
      float k = expf(-dt * QUICK_DRAG * K.here.quick);
      K.vel[0] *= k, K.vel[2] *= k;
      sand += QUICK_SAND * K.here.quick;
    }
    if (K.here.chute > 0) {
      float on = K.vel[0] * K.here.way[0] + K.vel[2] * K.here.way[1];
      if (on < CHUTE_SPEED) { float a = fminf(CHUTE_PUSH, CHUTE_SPEED - on) * K.here.chute * dt; K.vel[0] += K.here.way[0] * a, K.vel[2] += K.here.way[1] * a; }
      /* (held to the channel: pulled back towards its middle, more the farther off it, the speed across it eased) */
      float cx = K.here.centre[0], cz = K.here.centre[1], cl = sqrtf(cx * cx + cz * cz);
      if (cl > 1e-4f) {
        float pull = fminf(CHUTE_HOLD * cl, 3.5f) * K.here.chute * dt, nx = cx / cl, nz = cz / cl;
        K.vel[0] += nx * pull, K.vel[2] += nz * pull;
        float across = K.vel[0] * K.here.way[1] - K.vel[2] * K.here.way[0], k = 1 - expf(-dt * 2.5f * K.here.chute);
        K.vel[0] -= K.here.way[1] * across * k, K.vel[2] += K.here.way[0] * across * k;
      }
      sand += (CHUTE_SAND - sand) * K.here.chute;
    }
    float speed = sqrtf(K.vel[0] * K.vel[0] + K.vel[2] * K.vel[2]);
    if (speed > 0) { float k = fmaxf(0, speed - sand * dt) / speed; K.vel[0] *= k, K.vel[2] *= k; }
  }
  float was_y = K.ball[1];
  K.ball[0] += K.vel[0] * dt, K.ball[2] += K.vel[2] * dt;
  settle(K.ball, K.vel);
  float uu;
  cpt cc;
  K.t = ero_locate(K.ball[0], K.ball[2], K.t, &uu, &cc);
  float ground = rest_y(K.t, uu);
  if (!K.air) {
    /* off the ground where it falls away faster than the ball would fall: a lip, a drop, a crest taken fast */
    float flown = was_y + K.vel[1] * dt - 0.5f * GRAVITY * dt * dt;
    if (flown > ground + 0.015f) {
      K.air = true, K.air_from = K.clock;
      K.ball[1] = flown;
      K.vel[1] -= GRAVITY * dt;
    } else {
      /* (on the ground the ball goes up and down as the ground under it does: its rate the frame's, so a lip throws it
       * up as fast as the ramp was lifting it) */
      /* (on the ground the ball goes up and down with it, at the rate of the ground's slope where it now is, the way it
       * goes: what a lip or a crest taken fast throws it up with; the ground's slope, not each step of the sand under
       * it, which would throw it off every ripple) */
      float ng[2];
      slope_at(K.t, uu, &cc, ng);
      K.vel[1] = ng[0] * K.vel[0] + ng[1] * K.vel[2];
      K.ball[1] = ground;
    }
  } else {
    K.ball[1] += K.vel[1] * dt;
    if (K.ball[1] <= ground) {
      /* the landing: what goes into the ground taken (a thud through the pad), what goes along it kept */
      float ng[2];
      slope_at(K.t, uu, &cc, ng);
      float l = sqrtf(1 + ng[0] * ng[0] + ng[1] * ng[1]), n[3] = { -ng[0] / l, 1 / l, -ng[1] / l };
      float vn = K.vel[0] * n[0] + K.vel[1] * n[1] + K.vel[2] * n[2];
      if (vn < 0) {
        for (int i = 0; i < 3; i++) K.vel[i] -= n[i] * vn;
        K.land_speed = -vn, K.lands++;
        /* (a hard landing loses a little of the rest too) */
        float keep = 1 - fminf(0.15f, -vn * 0.02f);
        K.vel[0] *= keep, K.vel[2] *= keep;
      }
      K.ball[1] = ground, K.air = false, K.air_last = K.clock - K.air_from;
    }
  }
}

/* how far from `from` along `dir` the camera can go, up to `length`, before it comes within FOLLOW.clear of a wall
 * (the ball's room widened back by its half, as the walls' gap) */
static float clear_along(const float from[3], const float dir[3], float length) {
  float guess = K.t;
  bool inside = false;
  for (float d = 0.15f; d < length; d += 0.15f) {
    float p[3] = { from[0] + dir[0] * d, from[1] + dir[1] * d, from[2] + dir[2] * d }, u;
    guess = ero_locate(p[0], p[2], guess, &u, NULL);
    float low, high;
    ero_room(guess, &low, &high);
    low -= 0.45f, high += 0.45f;
    if (u > low + FOLLOW_CLEAR && u < high - FOLLOW_CLEAR && p[1] - ero_floor(guess, u) < 28) inside = true;
    else if (inside) return d - 0.15f;
  }
  return inside ? length : fminf(length, 1.5f);
}

static void follow(float dt) {
  float k = 1 - expf(-dt * 4);
  K.focus[0] = K.ball[0], K.focus[2] = K.ball[2], K.focus[1] += (K.ball[1] + FOLLOW_LIFT - K.focus[1]) * k;
  float level = fminf(K.pitch, 0), best = 0, need = 0, back[3];
  const float raises[4] = { 0, 0.35f, 0.7f, 1 };
  for (int i = 0; i < 4; i++) {
    float f[3];
    facing(K.yaw, fmaxf(level - raises[i], -1.3f), f);
    back[0] = -f[0], back[1] = -f[1], back[2] = -f[2];
    float r = clear_along(K.focus, back, FOLLOW_DISTANCE);
    if (r > best + 0.2f || i == 0) best = r, need = raises[i];
    if (best >= fminf(FOLLOW_DISTANCE, 1.6f) || level - raises[i] <= -1.3f) break;
  }
  K.raised = fabsf(need - K.raised) < 1e-3f ? need : K.raised + (need - K.raised) * k;
  float f[3];
  facing(K.yaw, fmaxf(level - K.raised, -1.3f), f);
  back[0] = -f[0], back[1] = -f[1], back[2] = -f[2];
  float free_ = fmaxf(K.raised == need ? best : clear_along(K.focus, back, FOLLOW_DISTANCE), 0.9f);
  /* (the middle of the last three: a single frame's shorter reach, where the ray grazes a wall's edge between two of its
   * samples, does not pull the camera in and let it out again, a shake) */
  K.frees[2] = K.frees[1], K.frees[1] = K.frees[0], K.frees[0] = free_;
  if (K.frees[2] > 0) {
    float a = K.frees[0], b = K.frees[1], c = K.frees[2];
    free_ = fmaxf(fminf(a, b), fminf(fmaxf(a, b), c));
  }
  K.arm = free_ < K.arm ? free_ : K.arm + (free_ - K.arm) * (1 - expf(-dt * 1.5f));
  float want[3] = { K.focus[0] + back[0] * K.arm, K.focus[1] + back[1] * K.arm, K.focus[2] + back[2] * K.arm };
  float b = K.blend < 1 ? 1 - expf(-dt * (3 + 9 * K.blend)) : 1;
  for (int i = 0; i < 3; i++) K.pos[i] += (want[i] - K.pos[i]) * b;
  float reach[3];
  facing(K.yaw, K.pitch, reach);
  float a = K.blend < 1 ? 1 - expf(-dt * (3 + 12 * K.blend)) : 1;
  for (int i = 0; i < 3; i++) K.aim[i] += (K.focus[i] + reach[i] * 12 - K.aim[i]) * a;
}

void walk_update(float dt, const walk_input *in, bool advance, world_view *out) {
  K.clock += dt;
  bool pushed = in && (fabsf(in->x) > 0.2f || fabsf(in->y) > 0.2f);
  if (K.mode == 0 && pushed && !K.game) {
    /* taking over from the walk: the camera onto the rig behind the ball, from where it is */
    K.mode = 1, K.blend = 0;
    K.focus[0] = K.ball[0], K.focus[1] = K.ball[1] + FOLLOW_LIFT, K.focus[2] = K.ball[2];
    float dx = K.pos[0] - K.focus[0], dy = K.pos[1] - K.focus[1], dz = K.pos[2] - K.focus[2];
    K.arm = fminf(sqrtf(dx * dx + dy * dy + dz * dz), 9);
    memset(K.vel, 0, sizeof K.vel);
  }
  if (K.mode == 1 && in && in->reset) K.mode = 0, K.blend = 0;
  memcpy(K.last, K.ball, 12);
  if (K.mode == 0) {
    if (advance) K.tour += dt;
    float row[12];
    walk_row(K.tour, row);
    K.blend = fminf(1, K.blend + dt / 3);
    float k = K.blend < 1 ? 1 - expf(-dt * 2.5f) : 1;
    for (int i = 0; i < 3; i++) K.pos[i] += (row[i] - K.pos[i]) * k;
    K.yaw += angle_wrap(row[3] - K.yaw) * k, K.pitch += (row[4] - K.pitch) * k;
    memcpy(K.ball, row + 5, 12);
    K.t = row[9];
    float f[3];
    facing(K.yaw, K.pitch, f);
    for (int i = 0; i < 3; i++) K.aim[i] = K.pos[i] + f[i];
  } else {
    K.blend = fminf(1, K.blend + dt / 1.2f);
    if (in) {
      K.yaw += in->look_x * 2.2f * dt;
      K.pitch = fmaxf(-1.2f, fminf(1.1f, K.pitch - in->look_y * 1.6f * dt));
      if (fabsf(in->look_x) + fabsf(in->look_y) > 0.1f) K.turned = K.clock;
    }
    float fw[3];
    facing(K.yaw, 0, fw);
    float on = in ? in->y : 0, side = in ? in->x : 0;
    float wish[2] = { fw[0] * on - fw[2] * side, fw[2] * on + fw[0] * side }, wl = sqrtf(wish[0] * wish[0] + wish[1] * wish[1]);
    if (wl > 1) wish[0] /= wl, wish[1] /= wl;
    roll(wish, dt, in && in->run, in && in->brake);
    float speed = sqrtf(K.vel[0] * K.vel[0] + K.vel[2] * K.vel[2]);
    if ((K.game ? fabsf(on) + fabsf(side) > 0.2f : on > 0) && speed > 0.3f && K.clock - K.turned > 1) {
      /* (in the game it comes round from as far as a right angle and more: a chute or a jump can turn the ball faster
       * than it followed, and a view left side-on reached for the walls and shook) */
      float lo = K.game ? -0.35f : 0.1f;
      float d = angle_wrap(atan2f(-K.vel[0], K.vel[2]) - K.yaw), c = cosf(d), s = c < lo ? 0 : c > 0.6f ? 1 : (c - lo) / (0.6f - lo);
      s = s * s * (3 - 2 * s);
      K.yaw += d * (1 - expf(-dt * 1.6f * fminf(1, speed / 2) * s));
    }
    follow(dt);
  }
  spin(K.last, K.ball);
  memcpy(out->cam, K.pos, 12), memcpy(out->aim, K.aim, 12), memcpy(out->ball, K.ball, 12), memcpy(out->ball_quat, K.quat, 16);
  out->fov = K.fov, out->ball_on = true;
  out->clock = K.clock, out->walking = K.mode == 0, out->tour = K.tour;
  float mx = K.ball[0] - K.last[0], mz = K.ball[2] - K.last[2], m = sqrtf(mx * mx + mz * mz);
  out->speed = dt > 0 && m < 2 ? m / dt : 0;
  out->knocks = K.knocks, out->knock_speed = K.knock_speed;
  out->air = K.air, out->lands = K.lands, out->land_speed = K.land_speed;
  out->vel[0] = K.vel[0], out->vel[1] = K.vel[1], out->vel[2] = K.vel[2];
  out->in_quick = K.here.quick, out->on_chute = K.here.chute;
}
