/* narrowline: the canyon's sound (port.h), after Erosion's soundscape.js, on the engine's mixer: every sound made
 * here from noise at start (no recordings).
 *
 *   the slot     a narrow corridor of hard stone: what is heard in it rings in a reverb zone over the canyon (a
 *                feedback network of short lines, as his flutter of quick echoes between walls a metre or two
 *                apart, dying in under two seconds and darkening as it fades)
 *   the wind     a soft low breath down the crack that swells and falls in slow gusts, and a faint whistle from the
 *                crack high overhead, its pitch drifting with the gusts
 *   the sand     a fine trickle pouring in each beam, heard from where it lands, in swells
 *   the ball     as it rolls, the hiss of the sand under it over a quiet low rumble, louder, brighter and quicker the
 *                faster it goes; and the knock of steel on rock when it strikes a wall (a clack, a thump under it,
 *                the ball's own ring of three partials out of tune, a little sand shaken loose), as hard as it hit */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "port.h"

#define RATE 48000
#define LEVEL 2.5f
#define KNOCKS 4

static struct {
  bool on;
  cw_sound breath_s, whistle_s, pour_s, rumble_s, hiss_s, knock_s[KNOCKS];
  cw_voice breath, whistle, pours[16], rumble, hiss;
  int pour_n;
  float pour_phase[16];
  float gust_next, breath_level, breath_to, whistle_level, whistle_to, whistle_pitch, whistle_pitch_to;
  float rumble_level, hiss_level, hiss_pitch;
  int knocks;
  uint32_t rnd;
  cw_bus bus;
} S;

static float rnd(void) {
  S.rnd = S.rnd * 1664525u + 1013904223u;
  return (float)(S.rnd >> 8) / 16777216.0f;
}

/* an RBJ biquad over a buffer, in place */
typedef enum { LOWPASS, HIGHPASS, BANDPASS } band;
static void biquad(float *x, int n, band type, float f, float q) {
  float w = 2 * 3.14159265f * f / RATE, c = cosf(w), a = sinf(w) / (2 * q);
  float b0, b1, b2, a0 = 1 + a, a1 = -2 * c, a2 = 1 - a;
  if (type == LOWPASS) b0 = (1 - c) / 2, b1 = 1 - c, b2 = (1 - c) / 2;
  else if (type == HIGHPASS) b0 = (1 + c) / 2, b1 = -(1 + c), b2 = (1 + c) / 2;
  else b0 = a, b1 = 0, b2 = -a;
  float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (int i = 0; i < n; i++) {
    float y = (b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
    x2 = x1, x1 = x[i], y2 = y1, y1 = y, x[i] = y;
  }
}

/* seconds of noise, white or brown (his noise()); filtered, then made to loop by a short crossfade of its ends */
static cw_sound noise(float seconds, bool brown, band type, float f, float q, float scale) {
  int n = (int)(seconds * RATE), fade = RATE / 20;
  float *x = malloc(sizeof(float) * (size_t)(n + fade));
  float last = 0;
  for (int i = 0; i < n + fade; i++) {
    float white = rnd() * 2 - 1;
    x[i] = brown ? (last = (last + 0.02f * white) / 1.02f) * 3.5f : white;
  }
  if (f > 0) biquad(x, n + fade, type, f, q);
  for (int i = 0; i < fade; i++) {
    float k = (float)i / fade;
    x[i] = x[i] * k + x[n + i] * (1 - k);
  }
  for (int i = 0; i < n; i++) x[i] *= scale;
  cw_sound s = cw_sound_from_pcm(x, n, 1, RATE, NULL);
  free(x);
  return s;
}

/* his knockAt() at full strength: a clack, a thump, the ring, the sand */
static cw_sound knock(void) {
  int n = RATE * 6 / 10;
  float *out = calloc((size_t)n, sizeof(float)), *tmp = malloc(sizeof(float) * (size_t)n);
  /* an envelope: up to peak over rise, then down by 1e-4 at fall */
  #define ENV(t, peak, rise, fall) ((t) < (rise) ? (peak) * (t) / (rise) : (t) > (fall) ? 0 : (peak) * powf(1e-4f, ((t) - (rise)) / ((fall) - (rise))))
  /* the clack: noise round 4 kHz, 35 ms */
  for (int i = 0; i < n; i++) tmp[i] = rnd() * 2 - 1;
  biquad(tmp, n, BANDPASS, 4000, 0.9f);
  for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += tmp[i] * ENV(t, 0.4f, 0.001f, 0.035f) * 3; }
  /* the thump: 150 Hz falling to 85 */
  float ph = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, f = 150 * powf(85.0f / 150, fminf(1, t / (0.14f * 0.6f)));
    ph += 2 * 3.14159265f * f / RATE;
    out[i] += sinf(ph) * ENV(t, 0.16f, 0.002f, 0.14f);
  }
  /* the ring: three partials out of tune with one another */
  const float parts[3][3] = { { 640, 0.045f, 0.55f }, { 1180, 0.03f, 0.4f }, { 1870, 0.02f, 0.3f } };
  for (int k = 0; k < 3; k++) {
    float f = parts[k][0] * (1 + (rnd() - 0.5f) * 0.02f);
    for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += sinf(2 * 3.14159265f * f * t) * ENV(t, parts[k][1], 0.003f, parts[k][2]); }
  }
  /* the sand shaken loose */
  for (int i = 0; i < n; i++) tmp[i] = rnd() * 2 - 1;
  biquad(tmp, n, HIGHPASS, 4000, 0.7f);
  for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += tmp[i] * ENV(t, 0.05f, 0.012f, 0.45f); }
  #undef ENV
  cw_sound s = cw_sound_from_pcm(out, n, 1, RATE, NULL);
  free(out), free(tmp);
  return s;
}

static cw_voice loop_at(cw_sound s, bool spatial, float ref, float rolloff, float x, float y, float z, float reverb) {
  cw_play_desc d = { .volume = 1, .loop = true, .bus = S.bus, .spatial = spatial };
  if (spatial)
    d.space = (cw_voice_3d){ .position = { x, y, z }, .model = CW_ATTEN_INVERSE, .ref_distance = ref, .rolloff = rolloff, .max_distance = 10000, .reverb_send = reverb };
  cw_voice v = cw_audio_play(s, &d);
  cw_voice_set_volume(v, 0);
  return v;
}

void sound_build(void) {
  memset(&S, 0, sizeof S);
  S.rnd = 77;
  S.bus = cw_bus_create("canyon", CW_AUDIO_MASTER);
  if (S.bus < 0) S.bus = CW_AUDIO_MASTER;
  cw_bus_add_fx(S.bus, &(cw_fx_desc){ .type = CW_FX_HIGHPASS, .filter = { 35, 0.5f } });
  cw_bus_add_fx(S.bus, &(cw_fx_desc){ .type = CW_FX_LIMITER, .limiter = { -8, 0.3f } });
  cw_bus_set_volume(S.bus, LEVEL);
  /* the slot: the whole canyon one zone of short lines, about 1.8 s, darkening */
  cw_audio_add_reverb_zone(&(cw_reverb_zone_desc){ .shape = CW_ZONE_BOX, .center = { 0, 15, 0 }, .half_extents = { 200, 40, 200 }, .level = 0.9f,
                                                    .bus = S.bus, .decay_s = 1.8f, .hf_damp_hz = 1800, .predelay_s = 0.006f, .size = 0.05f });
  S.breath_s = noise(7, true, LOWPASS, 320, 0.4f, 1);
  S.whistle_s = noise(5, false, BANDPASS, 560, 28, 6);
  S.pour_s = noise(3, false, BANDPASS, 5200, 0.7f, 1);
  S.rumble_s = noise(6, true, LOWPASS, 120, 0.7f, 1);
  /* the hiss, its flutter (noise smoothed to a dozen times a second, a quarter either way) in it */
  {
    int n = 3 * RATE;
    float *x = malloc(sizeof(float) * (size_t)n), *w = malloc(sizeof(float) * (size_t)n);
    for (int i = 0; i < n; i++) x[i] = rnd() * 2 - 1, w[i] = rnd() * 2 - 1;
    biquad(x, n, BANDPASS, 5000, 0.7f);
    biquad(w, n, LOWPASS, 12, 0.7f);
    for (int i = 0; i < n; i++) x[i] *= fmaxf(0, 1 + w[i] * 18);
    S.hiss_s = cw_sound_from_pcm(x, n, 1, RATE, NULL);
    free(x), free(w);
  }
  for (int k = 0; k < KNOCKS; k++) S.knock_s[k] = knock();
  S.breath = loop_at(S.breath_s, false, 0, 0, 0, 0, 0, 0);
  S.whistle = loop_at(S.whistle_s, true, 20, 1, 0, 24, 0, 0.5f);
  S.pour_n = A.beam_count < 16 ? A.beam_count : 16;
  for (int i = 0; i < S.pour_n; i++) {
    S.pours[i] = loop_at(S.pour_s, true, 1.5f, 1.6f, A.beams[i * 8 + 5], 1.5f, A.beams[i * 8 + 6], 0.35f);
    S.pour_phase[i] = rnd() * 100;
  }
  S.rumble = loop_at(S.rumble_s, true, 2, 1, 0, 0, 0, 0.12f);
  S.hiss = loop_at(S.hiss_s, true, 2, 1, 0, 0, 0, 0.12f);
  S.breath_level = S.breath_to = 0.008f;
  S.whistle_pitch = S.whistle_pitch_to = 1;
  S.on = true;
}

bool sound_ready(void) { return S.on; }

/* a new course: its beams' sand where they are */
void sound_course(void) {
  if (!S.on) return;
  for (int i = 0; i < S.pour_n; i++) cw_voice_stop(S.pours[i], 0.5f);
  S.pour_n = A.beam_count < 16 ? A.beam_count : 16;
  for (int i = 0; i < S.pour_n; i++) S.pours[i] = loop_at(S.pour_s, true, 1.5f, 1.6f, A.beams[i * 8 + 5], 1.5f, A.beams[i * 8 + 6], 0.35f);
}

static float ease(float from, float to, float dt, float tau) { return to + (from - to) * expf(-dt / fmaxf(tau, 1e-3f)); }

void sound_frame(const world_view *v, const float forward[3], float dt) {
  if (!S.on) return;
  cw_audio_set_listener((t3_vec3){ v->cam[0], v->cam[1], v->cam[2] }, (t3_vec3){ 0, 0, 0 }, (t3_vec3){ forward[0], forward[1], forward[2] }, (t3_vec3){ 0, 1, 0 });
  float time = v->clock;
  /* gusts: every few seconds a new strength, eased into */
  if (time >= S.gust_next) {
    float strength = 0.3f + 0.7f * powf(rnd(), 1.6f), length = 5 + rnd() * 7;
    S.breath_to = 0.004f + 0.01f * strength;
    S.whistle_to = 0.002f + 0.008f * strength * strength;
    S.whistle_pitch_to = (430 + 380 * strength + 60 * rnd()) / 560;
    S.gust_next = time + length;
    S.whistle_pitch = S.whistle_pitch ? S.whistle_pitch : 1;
  }
  S.breath_level = ease(S.breath_level, S.breath_to, dt, 3);
  S.whistle_level = ease(S.whistle_level, S.whistle_to, dt, 2.5f);
  S.whistle_pitch = ease(S.whistle_pitch, S.whistle_pitch_to, dt, 2);
  cw_voice_set_volume(S.breath, S.breath_level * 1.3f);
  cw_voice_set_volume(S.whistle, S.whistle_level);
  cw_voice_set_pitch(S.whistle, S.whistle_pitch);
  cw_voice_set_position(S.whistle, (t3_vec3){ v->cam[0], v->cam[1] + 24, v->cam[2] }, (t3_vec3){ 0, 0, 0 });
  /* the sand in each beam, pouring in swells */
  for (int i = 0; i < S.pour_n; i++) {
    float swell = 0.5f + 0.5f * sinf(time * 0.37f + S.pour_phase[i]) * sinf(time * 0.13f + S.pour_phase[i] * 1.7f);
    cw_voice_set_volume(S.pours[i], 0.04f + 0.1f * swell * swell);
  }
  /* the ball rolling, by its speed: louder, brighter and the grains quicker the faster */
  float metres = v->ball_on ? v->speed : 0, f = fminf(1, fmaxf(0, (metres - 0.15f) / 1.45f)), loud = f * f * (3 - 2 * f);
  float r = fminf(1, fmaxf(0, (metres - 2.3f) / 2.2f)), run = r * r * (3 - 2 * r);
  t3_vec3 at = { v->ball[0], v->ball[1] - 0.3f, v->ball[2] };
  cw_voice_set_position(S.rumble, at, (t3_vec3){ 0, 0, 0 });
  cw_voice_set_position(S.hiss, at, (t3_vec3){ 0, 0, 0 });
  S.rumble_level = ease(S.rumble_level, 0.025f * loud * (1 + 2 * run), dt, 0.02f);
  S.hiss_level = ease(S.hiss_level, 0.08f * loud * (1 + run), dt, 0.02f);
  S.hiss_pitch = ease(S.hiss_pitch ? S.hiss_pitch : 1, (4200 + 1200 * loud + 1800 * run) / 5000, dt, 0.05f);
  cw_voice_set_volume(S.rumble, S.rumble_level);
  cw_voice_set_pitch(S.rumble, (120 + 180 * loud + 180 * run) / 120 * 0.5f + 0.5f);
  cw_voice_set_volume(S.hiss, S.hiss_level);
  cw_voice_set_pitch(S.hiss, S.hiss_pitch);
  /* a knock against a wall */
  if (v->knocks != S.knocks) {
    S.knocks = v->knocks;
    if (v->ball_on) {
      float strength = fminf(1, v->knock_speed / 2);
      cw_play_desc d = { .volume = strength, .pitch = 0.95f + 0.1f * strength, .bus = S.bus, .spatial = true,
                         .space = { .position = at, .model = CW_ATTEN_INVERSE, .ref_distance = 2, .rolloff = 1, .max_distance = 10000, .reverb_send = 0.12f } };
      cw_audio_play(S.knock_s[(int)(rnd() * KNOCKS) % KNOCKS], &d);
    }
  }
}
