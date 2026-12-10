/* erosion: the HUD (port.h): the course list, the clock, the start count, the checkpoints, the controls at the
 * start of a run, the finish card. The engine's 2D pass and button prompts: text says what a button does, the pad's
 * own glyph says which. Sizes are shares of the canvas height. */
#include <math.h>
#include <stdio.h>

#include "cartwheel/prompt.h"
#include "cartwheel/render2d.h"
#include "cartwheel/ui.h"
#include "cartwheel/shell.h"
#include "port.h"

#define TPS 60
enum { SCREEN_TITLE, SCREEN_SELECT, SCREEN_LOAD, SCREEN_COUNT, SCREEN_RUN, SCREEN_DONE };

static cw_font F;
void hud_init(cw_font font) { F = font; }

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color BG = { 0.06f, 0.035f, 0.025f, 0.62f };
static const cw_color INK = { 1.0f, 0.95f, 0.88f, 1 };
static const cw_color WARM = { 1.0f, 0.72f, 0.42f, 1 };

static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.08f, .outline_color = rgba(0.08f, 0.04f, 0.02f, 0.8f * c.a) };
  if (al != CW_ALIGN_LEFT) {
    cw_text_metrics m = cw_font_measure(F, s, &st);
    x -= al == CW_ALIGN_CENTER ? m.width * 0.5f : m.width;
  }
  cw_r2d_text(F, s, cw_v2(x, y), &st);
}
static void pill(const char *markup, float x, float y, float size) {
  cw_vec2 sz = cw_prompt_text_size(F, markup, 0, size);
  float pad = size * 0.35f, w = sz.x + pad * 2, h = sz.y + pad * 1.2f;
  cw_r2d_round_rect(cw_rect_make(x - w * 0.5f, y, w, h), h * 0.3f, 6, BG);
  cw_prompt_text(F, markup, 0, cw_v2(x - w * 0.5f + pad, y + pad * 0.6f), size, INK, CW_ALIGN_LEFT);
}
static void clock_text(int ticks, char *out, size_t cap) {
  int cs = ticks * 100 / TPS;
  snprintf(out, cap, "%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
}

static void select_screen(const hud_state *h, cw_vec2 cv, float u) {
  float w = 760 * u, ht = 330 * u, x = cv.x * 0.5f - w * 0.5f, y = cv.y * 0.26f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, ht), 24 * u, 8, BG);
  text("CHOOSE A COURSE", cv.x * 0.5f, y + 26 * u, 34 * u, rgba(1, 0.9f, 0.75f, 0.9f), CW_ALIGN_CENTER);
  char b[64];
  snprintf(b, sizeof b, "%s", h->courses[h->pick].name);
  text(b, cv.x * 0.5f, y + 86 * u, 70 * u, WARM, CW_ALIGN_CENTER);
  text("<", x + 40 * u, y + 92 * u, 60 * u, INK, CW_ALIGN_CENTER);
  text(">", x + w - 40 * u, y + 92 * u, 60 * u, INK, CW_ALIGN_CENTER);
  int best = h->bests[h->pick];
  if (best) {
    char t[24];
    clock_text(best, t, sizeof t);
    snprintf(b, sizeof b, "Best %s", t);
  } else snprintf(b, sizeof b, "No time yet");
  text(b, cv.x * 0.5f, y + 186 * u, 36 * u, INK, CW_ALIGN_CENTER);
  /* the dots: which of the courses */
  for (int i = 0; i < h->course_count; i++) {
    float dx = (float)(i - (h->course_count - 1) * 0.5f) * 30 * u;
    cw_r2d_round_rect(cw_rect_make(cv.x * 0.5f + dx - 7 * u, y + 252 * u, 14 * u, 14 * u), 7 * u, 6, i == h->pick ? WARM : rgba(1, 1, 1, 0.35f));
  }
  pill("{ui_left|ui_right} course   {ui_accept} roll   {ui_back} title", cv.x * 0.5f, y + ht + 22 * u, 28 * u);
}

void hud_draw(const hud_state *h) {
  cw_vec2 cv = cw_r2d_canvas_size();
  float u = cv.y / 1080.0f;
  char b[64];
  if (h->loading || h->screen == SCREEN_LOAD) {
    /* (on a page of its own: the course is built and its reflections baked by the frames under it) */
    cw_r2d_rect(cw_rect_make(0, 0, cv.x, cv.y), rgba(0.063f, 0.075f, 0.102f, 1));
    text("Carving the canyon", cv.x * 0.5f, cv.y * 0.45f, 44 * u, INK, CW_ALIGN_CENTER);
    return;
  }
  if (h->screen == SCREEN_SELECT) { select_screen(h, cv, u); return; }
  if (h->screen < SCREEN_COUNT) return;
  /* a fall: the picture dimmed and brought back (it swells and fades over a third of a second and more: never a flash) */
  if (h->veil > 0) cw_r2d_rect(cw_rect_make(0, 0, cv.x, cv.y), rgba(0.05f, 0.03f, 0.02f, 0.92f * h->veil));
  /* the clock, top middle, and how far round the loop under it */
  clock_text(h->clock, b, sizeof b);
  text(b, cv.x * 0.5f, 34 * u, 54 * u, INK, CW_ALIGN_CENTER);
  float frac = h->progress < 0 ? 0 : h->progress > 1 ? 1 : h->progress;
  float w = 360 * u, x = cv.x * 0.5f - w * 0.5f, y = 100 * u;
  cw_r2d_round_rect(cw_rect_make(x, y, w, 6 * u), 3 * u, 4, BG);
  cw_r2d_round_rect(cw_rect_make(x, y, w * frac, 6 * u), 3 * u, 4, rgba(1.0f, 0.62f, 0.32f, 0.95f));
  for (int i = 1; i < h->checkpoints; i++) {
    float cx = x + w * (float)i / h->checkpoints;
    cw_r2d_round_rect(cw_rect_make(cx - 4 * u, y - 3 * u, 8 * u, 12 * u), 3 * u, 4, i <= h->checkpoint ? WARM : rgba(1, 1, 1, 0.5f));
  }
  /* the course, top left */
  text(h->course_name, 40 * u, 34 * u, 30 * u, rgba(1, 0.9f, 0.75f, 0.85f), CW_ALIGN_LEFT);
  /* a checkpoint passed: its number, swelling in over a fifth of a second and fading (no flash) */
  if (h->cp_flash > 0 && h->screen == SCREEN_RUN) {
    snprintf(b, sizeof b, "Checkpoint %d / %d", h->checkpoint, h->checkpoints - 1);
    float a = h->cp_flash * fminf(1, (1 - h->cp_flash) / 0.16f);
    text(b, cv.x * 0.5f, 130 * u, 34 * u, rgba(1, 0.85f, 0.6f, a), CW_ALIGN_CENTER);
  }
  /* taken back after a fall */
  if (h->fell_note > 0 && h->screen == SCREEN_RUN) {
    float a = fminf(1, h->fell_note * 2.5f) * fminf(1, (1 - h->fell_note) / 0.12f + 0.0f);
    a = fmaxf(0, fminf(1, a));
    snprintf(b, sizeof b, h->checkpoint ? "Fell in: back to checkpoint %d" : "Fell in: back to the start line", h->checkpoint);
    text(b, cv.x * 0.5f, cv.y * 0.3f, 40 * u, rgba(1, 0.85f, 0.6f, a), CW_ALIGN_CENTER);
  }
  /* the count */
  if (h->screen == SCREEN_COUNT) {
    int n = (h->count + TPS - 1) / TPS;
    snprintf(b, sizeof b, "%d", n < 1 ? 1 : n);
    float f = (float)(h->count % TPS) / TPS;
    text(b, cv.x * 0.5f, cv.y * 0.36f, (120 + 40 * f) * u, INK, CW_ALIGN_CENTER);
  } else if (h->screen == SCREEN_RUN && h->clock < TPS) {
    text("GO", cv.x * 0.5f, cv.y * 0.36f, 130 * u, rgba(1, 0.8f, 0.5f, 1 - (float)h->clock / TPS), CW_ALIGN_CENTER);
  }
  /* the controls, the first seconds of a run */
  if (cw_shell_prompts_shown() && (h->screen == SCREEN_COUNT || (h->screen == SCREEN_RUN && h->clock < TPS * 6)))
    pill("{roll_left|roll_right|roll_up|roll_down} roll   {look_left|look_right} look   {brake} brake   {checkpoint} checkpoint   {restart} restart",
         cv.x * 0.5f, cv.y - 110 * u, 28 * u);
  /* the finish: the card swells in over half a second (no flash) */
  if (h->screen == SCREEN_DONE) {
    float in = fminf(1, (float)h->done / (TPS * 0.5f)), a = in * in * (3 - 2 * in);
    float fw = 620 * u, fh = 300 * u, fx = cv.x * 0.5f - fw * 0.5f, fy = cv.y * 0.3f;
    cw_r2d_round_rect(cw_rect_make(fx, fy, fw, fh), 24 * u, 8, rgba(BG.r, BG.g, BG.b, BG.a * a));
    text("FINISH", cv.x * 0.5f, fy + 26 * u, 64 * u, rgba(WARM.r, WARM.g, WARM.b, a), CW_ALIGN_CENTER);
    clock_text(h->clock, b, sizeof b);
    text(b, cv.x * 0.5f, fy + 106 * u, 72 * u, rgba(INK.r, INK.g, INK.b, a), CW_ALIGN_CENTER);
    char bt[24];
    clock_text(h->best, bt, sizeof bt);
    snprintf(b, sizeof b, h->new_best ? "New best!" : "Best %s", bt);
    text(b, cv.x * 0.5f, fy + 192 * u, 34 * u, rgba(1, 0.9f, 0.75f, 0.9f * a), CW_ALIGN_CENTER);
    if (a >= 1) pill("{brake} roll again   {restart} the start line", cv.x * 0.5f, fy + fh + 20 * u, 28 * u);
  }
}
