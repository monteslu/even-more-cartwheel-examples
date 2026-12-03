/* narrowline: Erosion's walk and its ball taken over (port.h), after his viewer.js and ball.js.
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
 * speed in a second */
static const float GAME_ROLL = 5.2f, BRAKE = 3.5f;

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
  float low, high;
  ero_room(t, &low, &high);
  float u = (low + high) / 2;
  K.ball[0] = c.x + c.nx * u, K.ball[2] = c.z + c.nz * u, K.t = t;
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

/* the walk's line `ahead` metres past where the ball is (the bot's aim) */
void walk_line_ahead(float ahead, float out[3]) {
  cpt c;
  float t = ero_wrap(K.t + ahead);
  ero_centre(t, &c);
  float low, high;
  ero_room(t, &low, &high);
  float u = (low + high) / 2;
  out[0] = c.x + c.nx * u, out[1] = K.ball[1], out[2] = c.z + c.nz * u;
}
float walk_tour_time(void) { return fmodf(K.tour, A.walk_period); }
void walk_set_tour_time(float t) { K.tour = t, K.mode = 0; }

/* the ball kept in the slot, clear of the walls, on the sand; what of v went into a wall turned back off it */
static void settle(float p[3], float *v) {
  float u;
  cpt c;
  K.t = ero_locate(p[0], p[2], K.t, &u, &c);
  float low, high;
  ero_room(K.t, &low, &high);
  float uu = low < high ? fminf(high, fmaxf(low, u)) : (low + high) / 2, wall = (u > uu) - (u < uu);
  if (wall != 0) {
    p[0] += c.nx * (uu - u), p[2] += c.nz * (uu - u);
    float into = v ? (v[0] * c.nx + v[2] * c.nz) * wall : 0;
    if (into > 0) v[0] -= c.nx * into * wall * (1 + ROLL_BOUNCE), v[2] -= c.nz * into * wall * (1 + ROLL_BOUNCE);
    if (into > 0.25f) K.knocks++, K.knock_speed = into;
  }
  p[1] = ero_floor(K.t, uu) + BALL_RADIUS - BALL_SUNK;
}

static void roll(const float wish[2], float dt, bool run, bool brake) {
  float u;
  cpt c;
  K.t = ero_locate(K.ball[0], K.ball[2], K.t, &u, &c);
  float e = ROLL_FEEL;
  float across = (ero_floor(K.t, u + e) - ero_floor(K.t, u - e)) / (2 * e), along = (ero_floor(K.t + e, u) - ero_floor(K.t - e, u)) / (2 * e);
  K.vel[0] -= 7 * (c.nx * across + c.tx * along) * dt, K.vel[2] -= 7 * (c.nz * across + c.tz * along) * dt;
  if (brake) {
    float k = expf(-dt * BRAKE);
    K.vel[0] *= k, K.vel[2] *= k;
  } else if (wish[0] * wish[0] + wish[1] * wish[1] > 1e-6f) {
    float k = 1 - expf(-dt * ROLL_GRIP), sp = K.game ? GAME_ROLL : run ? ROLL_RUN : ROLL_PACE;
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
    if (u > low + FOLLOW_CLEAR && u < high - FOLLOW_CLEAR && p[1] < 28) inside = true;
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
    if (on > 0 && speed > 0.3f && K.clock - K.turned > 1) {
      float d = angle_wrap(atan2f(-K.vel[0], K.vel[2]) - K.yaw), c = cosf(d), s = c < 0.1f ? 0 : c > 0.6f ? 1 : (c - 0.1f) / 0.5f;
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
}
