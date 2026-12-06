/* erosion: the canyon's sound (port.h), after the parts of Erosion's soundscape.js, on the engine's mixer: every sound
 * made here in code at start (no recordings). Soft and dark: the energy sits under 1 kHz, nothing hisses all the time,
 * and the bus never drives its limiter (it only catches a hard knock).
 *
 *   the slot     a narrow corridor of hard stone: what is heard in it rings in a reverb zone over the canyon (a
 *                feedback network of short lines, as quick echoes between walls a metre or two apart, dying in under
 *                two seconds and darkening as it fades)
 *   the wind     a low breath down the crack (brown noise under 300 Hz) and a softer, wider moan through the slot
 *                (noise round 400 Hz), both swelling and falling in slow gusts, the moan rising in pitch as a gust
 *                strengthens; now and then a faint whistle from the crack high overhead in the strongest gusts
 *   the sand     a sparse trickle in each beam: single grains falling (each a short dull tick under 2 kHz, never a
 *                hiss), heard only close by, in swells
 *   the ball     as it rolls, the crunch of sand under it (grains packed and pressed out under steel: clicks a few
 *                hundred a second, dull, under 1.6 kHz) over a low rumble, both louder, and the crunch quicker and a
 *                little brighter, the faster it goes; silent at rest. The knock of steel on rock when it strikes a
 *                wall (a dull clack, a thump under it, the ball's own ring of three partials out of tune, a little
 *                sand shaken loose), as hard as it hit; its landing from the air the same knock, its thump deeper
 *   the course   a stone about to fall: a crack high up and a trickle of grit coming down ahead of it; its landing a
 *                heavy, dull thud of stone on sand and a patter of what it throws up; the ball falling into a sinkhole
 *                a slide of sand going down with it
 * Every loop is made to loop by a crossfade of its ends, so it never steps where it starts again. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "port.h"

#define RATE 48000
#define LEVEL 1.0f
#define KNOCKS 4
#define POURS 16

static struct {
  bool on;
  cw_sound breath_s, moan_s, whistle_s, pour_s, rumble_s, crunch_s, knock_s[KNOCKS], warn_s, thud_s, slide_s;
  int lands;
  cw_voice breath, moan, whistle, pours[POURS], rumble, crunch;
  int pour_n;
  float pour_phase[POURS];
  float gust_next, gust, gust_to, whistle_level, whistle_to, whistle_pitch, whistle_pitch_to;
  float rumble_level, crunch_level, crunch_pitch;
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

/* n samples of x (n + fade made) as a loop: its last `fade` samples crossfaded (equal power) into its first, scaled
 * so its RMS is `rms` */
static cw_sound looped(float *x, int n, int fade, float rms) {
  for (int i = 0; i < fade; i++) {
    float k = (float)i / fade, a = sinf(k * 1.5707963f), b = cosf(k * 1.5707963f);
    x[i] = x[i] * a + x[n + i] * b;
  }
  double sq = 0;
  for (int i = 0; i < n; i++) sq += (double)x[i] * x[i];
  float g = sq > 0 ? rms / (float)sqrt(sq / n) : 0;
  for (int i = 0; i < n; i++) x[i] *= g;
  cw_sound s = cw_sound_from_pcm(x, n, 1, RATE, NULL);
  return s;
}

/* seconds of noise, white or brown, through one or two filters, as a loop at that RMS */
static cw_sound noise(float seconds, bool brown, band type, float f, float q, float lowpass, float rms) {
  int n = (int)(seconds * RATE), fade = RATE / 4;
  float *x = malloc(sizeof(float) * (size_t)(n + fade));
  float last = 0;
  for (int i = 0; i < n + fade; i++) {
    float white = rnd() * 2 - 1;
    x[i] = brown ? (last = (last + 0.02f * white) / 1.02f) * 3.5f : white;
  }
  if (f > 0) biquad(x, n + fade, type, f, q);
  if (lowpass > 0) biquad(x, n + fade, LOWPASS, lowpass, 0.7071f), biquad(x, n + fade, LOWPASS, lowpass, 0.7071f);
  cw_sound s = looped(x, n, fade, rms);
  free(x);
  return s;
}

/* grains: `per_s` a second at random (some in little clusters, as sand gives way), each a tick of noise `tick_ms`
 * long dying away, its strength at random (most faint, a few firm), then darkened under `lowpass` and lifted above
 * `highpass`: a trickle or a crunch, never a hiss */
static cw_sound grains(float seconds, float per_s, float tick_ms, float lowpass, float highpass, float rms) {
  int n = (int)(seconds * RATE), fade = RATE / 10, total = n + fade;
  float *x = calloc((size_t)total, sizeof(float));
  int tick = (int)(tick_ms * RATE / 1000);
  float mean_gap = RATE / per_s;
  for (float at = 0; at < total;) {
    float r = rnd(), strength = 0.25f + 0.75f * r * r * r;
    int clump = rnd() < 0.2f ? 2 + (int)(rnd() * 3) : 1;
    for (int c = 0; c < clump; c++) {
      int from = (int)at + c * (int)(RATE * (0.002f + 0.004f * rnd()));
      float decay = 4.0f / tick, sign = rnd() < 0.5f ? -1.f : 1.f;
      for (int i = 0; i < tick * 2 && from + i < total; i++) x[from + i] += sign * strength * (rnd() * 2 - 1) * expf(-decay * i) * (i < 24 ? i / 24.f : 1);
    }
    at += -logf(fmaxf(rnd(), 1e-6f)) * mean_gap;
  }
  biquad(x, total, LOWPASS, lowpass, 0.7071f);
  biquad(x, total, LOWPASS, lowpass, 0.7071f);
  biquad(x, total, HIGHPASS, highpass, 0.7071f);
  cw_sound s = looped(x, n, fade, rms);
  free(x);
  return s;
}

/* the knock at full strength: a dull clack, a thump, the ring, the sand */
static cw_sound knock(void) {
  int n = RATE * 6 / 10;
  float *out = calloc((size_t)n, sizeof(float)), *tmp = malloc(sizeof(float) * (size_t)n);
  /* an envelope: up to peak over rise, then down by 1e-4 at fall */
  #define ENV(t, peak, rise, fall) ((t) < (rise) ? (peak) * (t) / (rise) : (t) > (fall) ? 0 : (peak) * powf(1e-4f, ((t) - (rise)) / ((fall) - (rise))))
  /* the clack: noise round 2.2 kHz, 30 ms */
  for (int i = 0; i < n; i++) tmp[i] = rnd() * 2 - 1;
  biquad(tmp, n, BANDPASS, 2200, 0.9f);
  for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += tmp[i] * ENV(t, 0.3f, 0.001f, 0.03f) * 3; }
  /* the thump: 150 Hz falling to 85 */
  float ph = 0;
  for (int i = 0; i < n; i++) {
    float t = (float)i / RATE, f = 150 * powf(85.0f / 150, fminf(1, t / (0.14f * 0.6f)));
    ph += 2 * 3.14159265f * f / RATE;
    out[i] += sinf(ph) * ENV(t, 0.2f, 0.002f, 0.16f);
  }
  /* the ring: three partials out of tune with one another */
  const float parts[3][3] = { { 640, 0.04f, 0.55f }, { 1180, 0.024f, 0.4f }, { 1870, 0.014f, 0.3f } };
  for (int k = 0; k < 3; k++) {
    float f = parts[k][0] * (1 + (rnd() - 0.5f) * 0.02f);
    for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += sinf(2 * 3.14159265f * f * t) * ENV(t, parts[k][1], 0.003f, parts[k][2]); }
  }
  /* the sand shaken loose: a patter of grains, dull */
  memset(tmp, 0, sizeof(float) * (size_t)n);
  for (int g = 0; g < 40; g++) {
    int at = (int)(RATE * (0.01f + 0.35f * rnd() * rnd()));
    float s = (0.3f + 0.7f * rnd()) * (rnd() < 0.5f ? -1 : 1);
    for (int i = 0; i < 96 && at + i < n; i++) tmp[at + i] += s * (rnd() * 2 - 1) * expf(-i / 20.f);
  }
  biquad(tmp, n, LOWPASS, 2400, 0.7071f);
  for (int i = 0; i < n; i++) out[i] += tmp[i] * 0.05f;
  #undef ENV
  cw_sound s = cw_sound_from_pcm(out, n, 1, RATE, NULL);
  free(out), free(tmp);
  return s;
}

/* a stone's sounds: the warning (a crack, then grit trickling down), its landing (a thud and a patter), the slide of
 * sand into a sinkhole */
static cw_sound stone_sound(int which) {
  int n = which == 0 ? RATE * 13 / 10 : which == 1 ? RATE * 7 / 10 : RATE;
  float *out = calloc((size_t)n, sizeof(float)), *tmp = malloc(sizeof(float) * (size_t)n);
  #define ENV(t, peak, rise, fall) ((t) < (rise) ? (peak) * (t) / (rise) : (t) > (fall) ? 0 : (peak) * powf(1e-4f, ((t) - (rise)) / ((fall) - (rise))))
  if (which == 0) {
    /* the crack: a short burst of low noise round 900 Hz */
    for (int i = 0; i < n; i++) tmp[i] = rnd() * 2 - 1;
    biquad(tmp, n, BANDPASS, 900, 1.2f);
    for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += tmp[i] * ENV(t, 0.5f, 0.002f, 0.09f); }
    /* the grit: grains falling, thinning out over a second */
    memset(tmp, 0, sizeof(float) * (size_t)n);
    for (int g = 0; g < 160; g++) {
      float r = rnd();
      int at = (int)(RATE * (0.05f + 1.1f * r * r));
      float st = (0.2f + 0.8f * rnd()) * (1 - r * 0.7f) * (rnd() < 0.5f ? -1 : 1);
      for (int i = 0; i < 90 && at + i < n; i++) tmp[at + i] += st * (rnd() * 2 - 1) * expf(-i / 14.f);
    }
    biquad(tmp, n, LOWPASS, 2200, 0.7071f), biquad(tmp, n, HIGHPASS, 300, 0.7071f);
    for (int i = 0; i < n; i++) out[i] += tmp[i] * 0.22f;
  } else if (which == 1) {
    /* the thud: 95 Hz falling to 48, and a dull clack under 700 Hz */
    float ph = 0;
    for (int i = 0; i < n; i++) {
      float t = (float)i / RATE, f = 95 * powf(48.0f / 95, fminf(1, t / 0.12f));
      ph += 2 * 3.14159265f * f / RATE;
      out[i] += sinf(ph) * ENV(t, 0.6f, 0.003f, 0.32f);
    }
    for (int i = 0; i < n; i++) tmp[i] = rnd() * 2 - 1;
    biquad(tmp, n, LOWPASS, 700, 0.7071f), biquad(tmp, n, LOWPASS, 700, 0.7071f);
    for (int i = 0; i < n; i++) { float t = (float)i / RATE; out[i] += tmp[i] * ENV(t, 0.9f, 0.002f, 0.07f); }
    memset(tmp, 0, sizeof(float) * (size_t)n);
    for (int g = 0; g < 90; g++) {
      int at = (int)(RATE * (0.02f + 0.45f * rnd() * rnd()));
      float st = (0.3f + 0.7f * rnd()) * (rnd() < 0.5f ? -1 : 1);
      for (int i = 0; i < 110 && at + i < n; i++) tmp[at + i] += st * (rnd() * 2 - 1) * expf(-i / 22.f);
    }
    biquad(tmp, n, LOWPASS, 1800, 0.7071f);
    for (int i = 0; i < n; i++) out[i] += tmp[i] * 0.12f;
  } else {
    /* the slide: brown noise swelling and dying, darkening as it goes */
    float last = 0;
    for (int i = 0; i < n; i++) { last = (last + 0.02f * (rnd() * 2 - 1)) / 1.02f; tmp[i] = last * 3.5f; }
    biquad(tmp, n, LOWPASS, 500, 0.7071f);
    for (int i = 0; i < n; i++) { float t = (float)i / n; out[i] = tmp[i] * 0.9f * sinf(3.14159265f * fminf(1, t * 1.6f)) * (1 - t); }
  }
  #undef ENV
  cw_sound snd = cw_sound_from_pcm(out, n, 1, RATE, NULL);
  free(out), free(tmp);
  return snd;
}

static cw_voice loop_at(cw_sound s, bool spatial, float ref, float rolloff, float x, float y, float z, float reverb) {
  cw_play_desc d = { .volume = 1, .loop = true, .bus = S.bus, .spatial = spatial };
  if (spatial)
    d.space = (cw_voice_3d){ .position = { x, y, z }, .model = CW_ATTEN_INVERSE, .ref_distance = ref, .rolloff = rolloff, .max_distance = 10000, .reverb_send = reverb };
  cw_voice v = cw_audio_play(s, &d);
  cw_voice_set_volume(v, 0);
  return v;
}

static void pours_start(void) {
  S.pour_n = A.beam_count < POURS ? A.beam_count : POURS;
  for (int i = 0; i < S.pour_n; i++) {
    S.pours[i] = loop_at(S.pour_s, true, 1, 2.2f, A.beams[i * 8 + 5], 1.5f, A.beams[i * 8 + 6], 0.3f);
    S.pour_phase[i] = rnd() * 100;
    /* (each beam's trickle at its own pace, so no two tick together) */
    cw_voice_set_pitch(S.pours[i], 0.85f + 0.3f * rnd());
  }
}

void sound_build(void) {
  memset(&S, 0, sizeof S);
  S.rnd = 77;
  S.bus = cw_bus_create("canyon", CW_AUDIO_MASTER);
  if (S.bus < 0) S.bus = CW_AUDIO_MASTER;
  cw_bus_add_fx(S.bus, &(cw_fx_desc){ .type = CW_FX_HIGHPASS, .filter = { 35, 0.5f } });
  /* dark: nothing over about 6 kHz carries in the slot */
  cw_bus_add_fx(S.bus, &(cw_fx_desc){ .type = CW_FX_LOWPASS, .filter = { 6000, 0.6f } });
  cw_bus_add_fx(S.bus, &(cw_fx_desc){ .type = CW_FX_LIMITER, .limiter = { -3, 0.3f } });
  cw_bus_set_volume(S.bus, LEVEL);
  /* the slot: the whole canyon one zone of short lines, about 1.8 s, darkening */
  cw_audio_add_reverb_zone(&(cw_reverb_zone_desc){ .shape = CW_ZONE_BOX, .center = { 0, 15, 0 }, .half_extents = { 200, 40, 200 }, .level = 0.8f,
                                                    .bus = S.bus, .decay_s = 1.8f, .hf_damp_hz = 1400, .predelay_s = 0.006f, .size = 0.05f });
  S.breath_s = noise(9, true, LOWPASS, 300, 0.5f, 0, 1);
  S.moan_s = noise(7, true, BANDPASS, 420, 0.8f, 900, 1);
  S.whistle_s = noise(6, false, BANDPASS, 520, 22, 0, 1);
  S.pour_s = grains(4, 55, 3, 1800, 250, 1);
  S.rumble_s = noise(6, true, LOWPASS, 110, 0.7f, 0, 1);
  S.crunch_s = grains(3, 420, 2.5f, 1600, 160, 1);
  for (int k = 0; k < KNOCKS; k++) S.knock_s[k] = knock();
  S.warn_s = stone_sound(0), S.thud_s = stone_sound(1), S.slide_s = stone_sound(2);
  S.breath = loop_at(S.breath_s, false, 0, 0, 0, 0, 0, 0);
  S.moan = loop_at(S.moan_s, false, 0, 0, 0, 0, 0, 0);
  S.whistle = loop_at(S.whistle_s, true, 20, 1, 0, 24, 0, 0.5f);
  pours_start();
  S.rumble = loop_at(S.rumble_s, true, 2, 1, 0, 0, 0, 0.1f);
  S.crunch = loop_at(S.crunch_s, true, 2, 1, 0, 0, 0, 0.1f);
  S.gust = S.gust_to = 0.4f;
  S.whistle_pitch = S.whistle_pitch_to = 1;
  S.on = true;
}

bool sound_ready(void) { return S.on; }

/* a new course: its beams' sand where they are */
void sound_course(void) {
  if (!S.on) return;
  for (int i = 0; i < S.pour_n; i++) cw_voice_stop(S.pours[i], 0.5f);
  pours_start();
}

static float ease(float from, float to, float dt, float tau) { return to + (from - to) * expf(-dt / fmaxf(tau, 1e-3f)); }

void sound_frame(const world_view *v, const float forward[3], float dt) {
  if (!S.on) return;
  cw_audio_set_listener((t3_vec3){ v->cam[0], v->cam[1], v->cam[2] }, (t3_vec3){ 0, 0, 0 }, (t3_vec3){ forward[0], forward[1], forward[2] }, (t3_vec3){ 0, 1, 0 });
  float time = v->clock;
  /* gusts: every few seconds a new strength, eased into */
  if (time >= S.gust_next) {
    float r = rnd();
    S.gust_to = 0.2f + 0.8f * powf(r, 1.4f);
    S.whistle_to = S.gust_to > 0.75f ? 0.0025f * (S.gust_to - 0.75f) * 4 : 0;
    S.whistle_pitch_to = (440 + 300 * S.gust_to + 40 * rnd()) / 520;
    S.gust_next = time + 5 + rnd() * 8;
  }
  S.gust = ease(S.gust, S.gust_to, dt, 3);
  S.whistle_level = ease(S.whistle_level, S.whistle_to, dt, 2.5f);
  S.whistle_pitch = ease(S.whistle_pitch, S.whistle_pitch_to, dt, 2);
  cw_voice_set_volume(S.breath, 0.035f + 0.045f * S.gust);
  cw_voice_set_volume(S.moan, 0.01f + 0.035f * S.gust * S.gust);
  cw_voice_set_pitch(S.moan, 0.8f + 0.45f * S.gust);
  cw_voice_set_volume(S.whistle, S.whistle_level);
  cw_voice_set_pitch(S.whistle, S.whistle_pitch);
  cw_voice_set_position(S.whistle, (t3_vec3){ v->cam[0], v->cam[1] + 24, v->cam[2] }, (t3_vec3){ 0, 0, 0 });
  /* the sand in each beam, pouring in swells */
  for (int i = 0; i < S.pour_n; i++) {
    float swell = 0.5f + 0.5f * sinf(time * 0.37f + S.pour_phase[i]) * sinf(time * 0.13f + S.pour_phase[i] * 1.7f);
    cw_voice_set_volume(S.pours[i], 0.012f + 0.03f * swell * swell);
  }
  /* the ball rolling, by its speed: louder, and the crunch quicker and a little brighter, the faster; nothing at rest */
  float metres = v->ball_on && !v->air ? v->speed : 0, f = fminf(1, fmaxf(0, (metres - 0.08f) / 1.6f)), loud = f * f * (3 - 2 * f);
  float r = fminf(1, fmaxf(0, (metres - 2.3f) / 2.5f)), run = r * r * (3 - 2 * r);
  t3_vec3 at = { v->ball[0], v->ball[1] - 0.3f, v->ball[2] };
  cw_voice_set_position(S.rumble, at, (t3_vec3){ 0, 0, 0 });
  cw_voice_set_position(S.crunch, at, (t3_vec3){ 0, 0, 0 });
  S.rumble_level = ease(S.rumble_level, 0.09f * loud * (1 + 0.8f * run), dt, 0.04f);
  S.crunch_level = ease(S.crunch_level, 0.07f * loud * (1 + 0.5f * run), dt, 0.04f);
  if (S.rumble_level < 1e-4f && loud == 0) S.rumble_level = 0;
  if (S.crunch_level < 1e-4f && loud == 0) S.crunch_level = 0;
  /* (in quicksand the crunch is a slow, soft squelch) */
  S.crunch_pitch = ease(S.crunch_pitch ? S.crunch_pitch : 0.6f, (0.6f + 0.45f * loud + 0.3f * run) * (1 - 0.45f * v->in_quick), dt, 0.08f);
  cw_voice_set_volume(S.rumble, S.rumble_level);
  cw_voice_set_pitch(S.rumble, 0.7f + 0.5f * loud + 0.4f * run);
  cw_voice_set_volume(S.crunch, S.crunch_level);
  cw_voice_set_pitch(S.crunch, S.crunch_pitch);
  /* a landing from the air: the knock, as hard as it came down (a soft one, off a ripple, unheard) */
  if (v->lands != S.lands) {
    S.lands = v->lands;
    if (v->ball_on && v->land_speed > 0.8f) {
      float strength = fminf(1, v->land_speed / 5);
      cw_play_desc d = { .volume = 0.9f * strength, .pitch = 0.8f + 0.1f * strength, .bus = S.bus, .spatial = true,
                         .space = { .position = at, .model = CW_ATTEN_INVERSE, .ref_distance = 2, .rolloff = 1, .max_distance = 10000, .reverb_send = 0.15f } };
      cw_audio_play(S.knock_s[(int)(rnd() * KNOCKS) % KNOCKS], &d);
    }
  }
  /* a knock against a wall */
  if (v->knocks != S.knocks) {
    S.knocks = v->knocks;
    if (v->ball_on) {
      float strength = fminf(1, v->knock_speed / 2);
      cw_play_desc d = { .volume = 0.8f * strength, .pitch = 0.95f + 0.1f * strength, .bus = S.bus, .spatial = true,
                         .space = { .position = at, .model = CW_ATTEN_INVERSE, .ref_distance = 2, .rolloff = 1, .max_distance = 10000, .reverb_send = 0.12f } };
      cw_audio_play(S.knock_s[(int)(rnd() * KNOCKS) % KNOCKS], &d);
    }
  }
}

/* the course's sounds, where they happen */
void sound_event(int kind, float strength, const float at[3]) {
  if (!S.on) return;
  cw_sound snd = kind == SOUND_ROCK_WARN ? S.warn_s : kind == SOUND_ROCK_LAND ? S.thud_s : kind == SOUND_FALL ? S.slide_s : S.knock_s[0];
  float vol = (kind == SOUND_ROCK_WARN ? 0.5f : kind == SOUND_ROCK_LAND ? 0.7f : kind == SOUND_FALL ? 0.45f : 0.9f) * strength;
  cw_play_desc d = { .volume = vol, .pitch = 0.95f + 0.1f * rnd(), .bus = S.bus, .spatial = true,
                     .space = { .position = { at[0], at[1], at[2] }, .model = CW_ATTEN_INVERSE, .ref_distance = 3, .rolloff = 1, .max_distance = 10000, .reverb_send = 0.25f } };
  cw_audio_play(snd, &d);
}
