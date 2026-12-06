/* erosion: Erosion's picture (port.h), after his post-processing.js, exposure.js and display-transform.js.
 *
 *   ero_meter     (POST 285) his camera's metering: a grid of 32 x 18 points of the lit frame (each read by a
 *                 fragment of its own into a 32 x 18 target, then summed), weighted to the middle, the sky and
 *                 the far sunlit rim weighing a fifth; the log average held within a stop under and .4 over the
 *                 mean; held up so the sunlit rock and sand (their cube mean, within 20 m) stand no
 *                 more than HEADROOM stops over it; the EV100 that renders it middle grey, less the compensation; a
 *                 partial grey-world white balance; both eased towards over a second or two. Into a 1 x 1 target
 *                 that the next pass reads (no readback).
 *   the exposure  (the engine's scene exposure, read from the meter's 1 x 1 target by bloom's first level, its
 *                 composite and the tone map; before, ero_expose, POST 290, a pass of its own) the frame times his
 *                 exposure (1 / (2^EV100 x 1.2)), his white balance (a camera set for 6900 K) and the metered balance: the engine's bloom (300) then glows from what is exposed, as his
 *                 does. What is exposed far past white (the pools of sun on the sand, many times white) is rolled
 *                 off from HIGHLIGHT_KNEE towards HIGHLIGHT_MAX, by its brightest channel so its colour holds,
 *                 after the metering, so the exposure and everything under the knee are his
 *   the grade     (the engine's scene grade, run by its tone map pass after bloom) his vignette and his camera response, filmicHDR (a straight line of slope 1.4 in stops
 *                 about middle grey from a little flare to a soft shoulder, each channel alike, SDR): linear display
 *                 values, which the tone map (set to NONE) then only encodes (ero_response, POST 490, as a pass of its own before) */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/gpu.h"
#include "cartwheel/pipeline.h"
#include "port.h"

/* the highlight roll-off (after the exposure): at his full exposure a pool of sun on the sand is many times white, clips and
 * glows, and with the camera rolling past them at the finish of Ember Slot the lower screen swung between sand and
 * white three times a second (the flash limit). EROSION_HIGHLIGHT=<knee>,<max> sets another (development; 0 is his). */
static const float HIGHLIGHT_KNEE = 1.5f, HIGHLIGHT_MAX = 4.0f;
/* the highlight compression (cartwheel/pipeline.h cw_pipeline_set_scene_highlight_compression and _detail): over 3 at
 * the curve's input a region keeps 5% of its stops, its rims matched within a stop, the pool of sun given the sand's
 * colour (saturation 1) and its grain six times */
static const float HIGHLIGHT_PIVOT = 3.0f, HIGHLIGHT_RATIO = 0.05f, HIGHLIGHT_EDGE_STOPS = 1.0f, HIGHLIGHT_SATURATION = 1.0f, HIGHLIGHT_DETAIL = 6.0f;
static const float COMPENSATION = 0.8f, AUTO_BALANCE = 0.1f, WHITE_BALANCE = 6900, CONTRAST = 1.4f, SATURATION = 1, VIGNETTE = 0.7f, RATE = 1.2f;

static struct {
  unsigned points, meter, rows, clip, meter2, expose, response;
  int cur, snap;
  double last;
  float balance[3];
  bool wg, expose_pass;
} P;

#define REC "vec3(0.2126, 0.7152, 0.0722)"

/* the meter's points, one fragment each into a 32 x 18 target (in parallel, where one fragment once read them all in
 * turn): the lit frame at the point (clamped as the meter clamps it) and how far away it is (-1: the sky) */
static const char *POINTS_GLSL =
  "uniform sampler2D u_scene; uniform sampler2D u_depth; uniform vec4 u_q;\n"
  "out vec4 o;\n"
  "float away(float d) { return u_q.y * u_q.z / (u_q.z - d * (u_q.z - u_q.y)); }\n"
  "void main() {\n"
  "  vec3 rgb = clamp(textureLod(u_scene, v_uv, 0.0).rgb, 1e-3, 4e3);\n"
  "  float z = textureLod(u_depth, v_uv, 0.0).r;\n"
  "  o = vec4(rgb, z < 0.99999 ? min(away(z), 6e4) : -1.0);\n"
  "}\n";
static const char *POINTS_WGSL =
  "struct U { u_q: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_scene: texture_2d<f32>;\n"
  "@group(0) @binding(2) var u_depth: texture_2d<f32>;\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  let rgb = clamp(textureSampleLevel(u_scene, cw_linear, uv, 0.0).rgb, vec3f(1e-3), vec3f(4e3));\n"
  "  let dist = cw_load(u_depth, uv).r;\n"
  "  return vec4f(rgb, select(-1.0, min(dist, 6e4), dist < 1e30));\n"
  "}\n";

/* the metering, from the points */
static const char *METER_GLSL =
  "uniform sampler2D u_pts; uniform sampler2D u_prev;\n"
  "uniform vec4 u_p; uniform vec4 u_q;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  vec3 sum = vec3(0.0); float weight = 0.0, cubes = 0.0;\n"
  "  for (int j = 0; j < 18; j++) for (int i = 0; i < 32; i++) {\n"
  "    vec4 pt = texelFetch(u_pts, ivec2(i, j), 0);\n"
  "    vec2 at = vec2((float(i) + 0.5) / 32.0, (float(j) + 0.5) / 18.0);\n"
  "    vec3 rgb = pt.rgb;\n"
  "    vec2 d = (at - 0.5) * vec2(1.1, 1.3); float w = exp(-dot(d, d));\n"
  "    float dist = pt.a < 0.0 ? 1e6 : pt.a;\n"
  "    float sky = 1.0 - 0.8 * smoothstep(18.0, 26.0, dist);\n"
  "    sum += log2(rgb) * w * sky; weight += w * sky;\n"
  "    float l = dot(rgb, " REC ");\n"
  "    float h = l * (1.0 - smoothstep(12.0, 16.0, dist)) * (pt.a < 0.0 ? 0.0 : 1.0);\n"
  "    cubes += h * h * h * w;\n"
  "  }\n"
  "  vec3 logs = sum / weight;\n"
  "  float mean = log2(dot(exp2(logs), " REC "));\n"
  "  float clipped = 0.0, cw = 0.0;\n"
  "  for (int j = 0; j < 18; j++) for (int i = 0; i < 32; i++) {\n"
  "    vec2 at = vec2((float(i) + 0.5) / 32.0, (float(j) + 0.5) / 18.0);\n"
  "    float l = log2(dot(texelFetch(u_pts, ivec2(i, j), 0).rgb, " REC "));\n"
  "    vec2 d = (at - 0.5) * vec2(1.1, 1.3); float w = exp(-dot(d, d));\n"
  "    clipped += clamp(l, mean - 1.0, mean + 0.4) * w; cw += w;\n"
  "  }\n"
  "  float logL = clipped / cw, highlights = log2(max(cubes / weight, 1e-9)) / 3.0;\n"
  "  float held = max(logL, highlights - 3.9);\n"
  "  float tgt = held + 3.0 - u_p.z;\n"
  "  vec3 gains = exp2((logL - logs) * u_p.w); gains /= dot(gains, " REC ");\n"
  "  float k = u_q.x > 0.5 ? 1.0 : 1.0 - exp(-u_p.x * u_p.y);\n"
  "  vec4 prev = texelFetch(u_prev, ivec2(0), 0);\n"
  "  o = u_q.x > 0.5 ? vec4(tgt, gains) : mix(prev, vec4(tgt, gains), k);\n"
  "}\n";

static const char *METER_WGSL =
  "struct U { u_p: vec4f, u_q: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_pts: texture_2d<f32>;\n"
  "@group(0) @binding(2) var u_prev: texture_2d<f32>;\n"
  "const REC = vec3f(0.2126, 0.7152, 0.0722);\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  var sum = vec3f(0.0); var weight = 0.0; var cubes = 0.0;\n"
  "  for (var j = 0; j < 18; j++) { for (var i = 0; i < 32; i++) {\n"
  "    let pt = textureLoad(u_pts, vec2i(i, j), 0);\n"
  "    let at = vec2f((f32(i) + 0.5) / 32.0, (f32(j) + 0.5) / 18.0);\n"
  "    let rgb = pt.rgb;\n"
  "    let d = (at - 0.5) * vec2f(1.1, 1.3); let w = exp(-dot(d, d));\n"
  "    let dist = select(pt.a, 1e6, pt.a < 0.0);\n"
  "    let sky = 1.0 - 0.8 * smoothstep(18.0, 26.0, dist);\n"
  "    sum += log2(rgb) * w * sky; weight += w * sky;\n"
  "    let l = dot(rgb, REC);\n"
  "    let h = l * (1.0 - smoothstep(12.0, 16.0, dist)) * select(1.0, 0.0, pt.a < 0.0);\n"
  "    cubes += h * h * h * w;\n"
  "  } }\n"
  "  let logs = sum / weight;\n"
  "  let mean = log2(dot(exp2(logs), REC));\n"
  "  var clipped = 0.0; var cw = 0.0;\n"
  "  for (var j = 0; j < 18; j++) { for (var i = 0; i < 32; i++) {\n"
  "    let at = vec2f((f32(i) + 0.5) / 32.0, (f32(j) + 0.5) / 18.0);\n"
  "    let l = log2(dot(textureLoad(u_pts, vec2i(i, j), 0).rgb, REC));\n"
  "    let d = (at - 0.5) * vec2f(1.1, 1.3); let w = exp(-dot(d, d));\n"
  "    clipped += clamp(l, mean - 1.0, mean + 0.4) * w; cw += w;\n"
  "  } }\n"
  "  let logL = clipped / cw; let highlights = log2(max(cubes / weight, 1e-9)) / 3.0;\n"
  "  let held = max(logL, highlights - 3.9);\n"
  "  let tgt = held + 3.0 - u.u_p.z;\n"
  "  var gains = exp2((logL - logs) * u.u_p.w); gains /= dot(gains, REC);\n"
  "  let k = select(1.0 - exp(-u.u_p.x * u.u_p.y), 1.0, u.u_q.x > 0.5);\n"
  "  let prev = textureLoad(u_prev, vec2i(0), 0);\n"
  "  return select(mix(prev, vec4f(tgt, gains), k), vec4f(tgt, gains), u.u_q.x > 0.5);\n"
  "}\n";

/* the metering in stages (each a few dozen reads, where the one-pass meter above reads its 576 points twice in one
 * fragment): the rows' sums (a fragment a row: the weighted log light, its weight, the log of its weighted cubes), the
 * rows' clipped means (each row's fragment takes the mean from the rows' sums), then the sum of the rows. Each row
 * keeps its means and its weight (half floats hold a mean far closer than a sum). The same metering in another order
 * of adding. EROSION_METER1=1 runs the one-pass meter (development: the side by sides) */
#define ROW_PT \
  "    vec2 at = vec2((float(i) + 0.5) / 32.0, (float(j) + 0.5) / 18.0);\n" \
  "    vec2 d = (at - 0.5) * vec2(1.1, 1.3); float w = exp(-dot(d, d)) * u_q.x;\n"
static const char *ROWS_GLSL =
  "uniform sampler2D u_pts; uniform vec4 u_q;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  int j = int(gl_FragCoord.y); vec3 sum = vec3(0.0); float weight = 0.0, cubes = 0.0;\n"
  "  for (int i = 0; i < 32; i++) {\n"
  "    vec4 pt = texelFetch(u_pts, ivec2(i, j), 0);\n"
  ROW_PT
  "    float dist = pt.a < 0.0 ? 1e6 : pt.a;\n"
  "    float sky = 1.0 - 0.8 * smoothstep(18.0, 26.0, dist);\n"
  "    sum += log2(pt.rgb) * w * sky; weight += w * sky;\n"
  "    float h = dot(pt.rgb, " REC ") * (1.0 - smoothstep(12.0, 16.0, dist)) * (pt.a < 0.0 ? 0.0 : 1.0);\n"
  "    cubes += h * h * h * w;\n"
  "  }\n"
  "  o = int(gl_FragCoord.x) == 0 ? vec4(sum / weight, weight) : vec4(log2(max(cubes, 1e-30)), 0.0, 0.0, 1.0);\n"
  "}\n";
static const char *ROWS_WGSL =
  "struct U { u_q: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_pts: texture_2d<f32>;\n"
  "const REC = vec3f(0.2126, 0.7152, 0.0722);\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  let j = i32(pos.y); var sum = vec3f(0.0); var weight = 0.0; var cubes = 0.0;\n"
  "  for (var i = 0; i < 32; i++) {\n"
  "    let pt = textureLoad(u_pts, vec2i(i, j), 0);\n"
  "    let at = vec2f((f32(i) + 0.5) / 32.0, (f32(j) + 0.5) / 18.0);\n"
  "    let d = (at - 0.5) * vec2f(1.1, 1.3); let w = exp(-dot(d, d)) * u.u_q.x;\n"
  "    let dist = select(pt.a, 1e6, pt.a < 0.0);\n"
  "    let sky = 1.0 - 0.8 * smoothstep(18.0, 26.0, dist);\n"
  "    sum += log2(pt.rgb) * w * sky; weight += w * sky;\n"
  "    let h = dot(pt.rgb, REC) * (1.0 - smoothstep(12.0, 16.0, dist)) * select(1.0, 0.0, pt.a < 0.0);\n"
  "    cubes += h * h * h * w;\n"
  "  }\n"
  "  return select(vec4f(log2(max(cubes, 1e-30)), 0.0, 0.0, 1.0), vec4f(sum / weight, weight), i32(pos.x) == 0);\n"
  "}\n";
static const char *CLIP_GLSL =
  "uniform sampler2D u_pts; uniform sampler2D u_rows; uniform vec4 u_q;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  vec4 tot = vec4(0.0);\n"
  "  for (int r = 0; r < 18; r++) { vec4 t = texelFetch(u_rows, ivec2(0, r), 0); tot += vec4(t.rgb * t.a, t.a); }\n"
  "  float mean = log2(dot(exp2(tot.rgb / tot.a), " REC "));\n"
  "  int j = int(gl_FragCoord.y); float clipped = 0.0, cw = 0.0;\n"
  "  for (int i = 0; i < 32; i++) {\n"
  ROW_PT
  "    float l = log2(dot(texelFetch(u_pts, ivec2(i, j), 0).rgb, " REC "));\n"
  "    clipped += clamp(l, mean - 1.0, mean + 0.4) * w; cw += w;\n"
  "  }\n"
  "  o = vec4(clipped / cw, cw, 0.0, 1.0);\n"
  "}\n";
static const char *CLIP_WGSL =
  "struct U { u_q: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_pts: texture_2d<f32>;\n"
  "@group(0) @binding(2) var u_rows: texture_2d<f32>;\n"
  "const REC = vec3f(0.2126, 0.7152, 0.0722);\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  var tot = vec4f(0.0);\n"
  "  for (var r = 0; r < 18; r++) { let t = textureLoad(u_rows, vec2i(0, r), 0); tot += vec4f(t.rgb * t.a, t.a); }\n"
  "  let mean = log2(dot(exp2(tot.rgb / tot.a), REC));\n"
  "  let j = i32(pos.y); var clipped = 0.0; var cw = 0.0;\n"
  "  for (var i = 0; i < 32; i++) {\n"
  "    let at = vec2f((f32(i) + 0.5) / 32.0, (f32(j) + 0.5) / 18.0);\n"
  "    let d = (at - 0.5) * vec2f(1.1, 1.3); let w = exp(-dot(d, d)) * u.u_q.x;\n"
  "    let l = log2(dot(textureLoad(u_pts, vec2i(i, j), 0).rgb, REC));\n"
  "    clipped += clamp(l, mean - 1.0, mean + 0.4) * w; cw += w;\n"
  "  }\n"
  "  return vec4f(clipped / cw, cw, 0.0, 1.0);\n"
  "}\n";
static const char *METER2_GLSL =
  "uniform sampler2D u_rows; uniform sampler2D u_clip; uniform sampler2D u_prev;\n"
  "uniform vec4 u_p; uniform vec4 u_q;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  vec4 tot = vec4(0.0), cl = vec4(0.0); float cubes = 0.0;\n"
  "  for (int r = 0; r < 18; r++) {\n"
  "    vec4 t = texelFetch(u_rows, ivec2(0, r), 0); tot += vec4(t.rgb * t.a, t.a); cubes += exp2(texelFetch(u_rows, ivec2(1, r), 0).r);\n"
  "    vec4 c = texelFetch(u_clip, ivec2(0, r), 0); cl += vec4(c.r * c.g, c.g, 0.0, 0.0);\n"
  "  }\n"
  "  vec3 logs = tot.rgb / tot.a;\n"
  "  float logL = cl.r / cl.g, highlights = log2(max(cubes / tot.a, 1e-9)) / 3.0;\n"
  "  float held = max(logL, highlights - 3.9);\n"
  "  float tgt = held + 3.0 - u_p.z;\n"
  "  vec3 gains = exp2((logL - logs) * u_p.w); gains /= dot(gains, " REC ");\n"
  "  float k = u_q.x > 0.5 ? 1.0 : 1.0 - exp(-u_p.x * u_p.y);\n"
  "  vec4 prev = texelFetch(u_prev, ivec2(0), 0);\n"
  "  o = u_q.x > 0.5 ? vec4(tgt, gains) : mix(prev, vec4(tgt, gains), k);\n"
  "}\n";
static const char *METER2_WGSL =
  "struct U { u_p: vec4f, u_q: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_rows: texture_2d<f32>;\n"
  "@group(0) @binding(2) var u_clip: texture_2d<f32>;\n"
  "@group(0) @binding(3) var u_prev: texture_2d<f32>;\n"
  "const REC = vec3f(0.2126, 0.7152, 0.0722);\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  var tot = vec4f(0.0); var cl = vec4f(0.0); var cubes = 0.0;\n"
  "  for (var r = 0; r < 18; r++) {\n"
  "    let t = textureLoad(u_rows, vec2i(0, r), 0); tot += vec4f(t.rgb * t.a, t.a); cubes += exp2(textureLoad(u_rows, vec2i(1, r), 0).r);\n"
  "    let c = textureLoad(u_clip, vec2i(0, r), 0); cl += vec4f(c.r * c.g, c.g, 0.0, 0.0);\n"
  "  }\n"
  "  let logs = tot.rgb / tot.a;\n"
  "  let logL = cl.r / cl.g; let highlights = log2(max(cubes / tot.a, 1e-9)) / 3.0;\n"
  "  let held = max(logL, highlights - 3.9);\n"
  "  let tgt = held + 3.0 - u.u_p.z;\n"
  "  var gains = exp2((logL - logs) * u.u_p.w); gains /= dot(gains, REC);\n"
  "  let k = select(1.0 - exp(-u.u_p.x * u.u_p.y), 1.0, u.u_q.x > 0.5);\n"
  "  let prev = textureLoad(u_prev, vec2i(0), 0);\n"
  "  return select(mix(prev, vec4f(tgt, gains), k), vec4f(tgt, gains), u.u_q.x > 0.5);\n"
  "}\n";

static const char *EXPOSE_GLSL =
  "uniform sampler2D u_src; uniform sampler2D u_state; uniform vec4 u_bal; uniform vec4 u_cap;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  vec4 s = texelFetch(u_state, ivec2(0), 0);\n"
  "  float exposure = 1.0 / (exp2(s.x) * 1.2);\n"
  "  vec3 c = texture(u_src, v_uv).rgb * exposure * u_bal.rgb * s.gba;\n"
  "  float m = max(c.r, max(c.g, c.b)), r = u_cap.y - u_cap.x;\n"
  "  if (r > 0.0 && m > u_cap.x) c *= (u_cap.x + r * (1.0 - exp((u_cap.x - m) / r))) / m;\n"
  "  o = vec4(c, 1.0);\n"
  "}\n";
static const char *EXPOSE_WGSL =
  "struct U { u_bal: vec4f, u_cap: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_src: texture_2d<f32>;\n"
  "@group(0) @binding(2) var u_state: texture_2d<f32>;\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  let s = textureLoad(u_state, vec2i(0), 0);\n"
  "  let exposure = 1.0 / (exp2(s.x) * 1.2);\n"
  "  var c = textureSampleLevel(u_src, cw_linear, uv, 0.0).rgb * exposure * u.u_bal.rgb * s.yzw;\n"
  "  let m = max(c.r, max(c.g, c.b)); let r = u.u_cap.y - u.u_cap.x;\n"
  "  if (r > 0.0 && m > u.u_cap.x) { c = c * ((u.u_cap.x + r * (1.0 - exp((u.u_cap.x - m) / r))) / m); }\n"
  "  return vec4f(c, 1.0);\n"
  "}\n";

/* display-transform.js filmicHDR at a headroom of 1 (SDR), with his vignette */
static const char *RESPONSE_GLSL =
  "uniform sampler2D u_src; uniform vec4 u_p;\n"
  "out vec4 o;\n"
  "void main() {\n"
  "  float vignette = 1.0 - smoothstep(0.3, 0.9, length(v_uv - 0.5)) * u_p.z * 0.3;\n"
  "  vec3 light = max(texture(u_src, v_uv).rgb * vignette, 0.0);\n"
  "  float lum = dot(light, " REC ");\n"
  "  vec3 x = pow((max(mix(vec3(lum), light, u_p.x), 0.0) + 0.006) / (0.006 + 0.18), vec3(u_p.y)) * 0.18;\n"
  "  o = vec4(x / pow(pow(x, vec3(1.6)) + 1.0, vec3(1.0 / 1.6)), 1.0);\n"
  "}\n";
static const char *RESPONSE_WGSL =
  "struct U { u_p: vec4f };\n"
  "@group(0) @binding(0) var<uniform> u: U;\n"
  "@group(0) @binding(1) var u_src: texture_2d<f32>;\n"
  "const REC = vec3f(0.2126, 0.7152, 0.0722);\n"
  "@fragment fn fs(@builtin(position) pos: vec4f, @location(0) uv: vec2f) -> @location(0) vec4f {\n"
  "  let vignette = 1.0 - smoothstep(0.3, 0.9, length(uv - 0.5)) * u.u_p.z * 0.3;\n"
  "  let light = max(textureSampleLevel(u_src, cw_linear, uv, 0.0).rgb * vignette, vec3f(0.0));\n"
  "  let lum = dot(light, REC);\n"
  "  let x = pow((max(mix(vec3f(lum), light, u.u_p.x), vec3f(0.0)) + 0.006) / (0.006 + 0.18), vec3f(u.u_p.y)) * 0.18;\n"
  "  return vec4f(x / pow(pow(x, vec3f(1.6)) + 1.0, vec3f(1.0 / 1.6)), 1.0);\n"
  "}\n";

/* the same response as the engine's scene grade (cartwheel/pipeline.h cw_pipeline_set_scene_grade): run by the tone
 * map pass on each pixel, after bloom, one full-frame pass fewer than ero_response; u_sg0 = saturation, contrast,
 * vignette. The picture is the same (the graded value is rounded as ero_response's RGBA16F target held it) */
static const char *GRADE_GLSL =
  "vec3 cw_scene_grade(vec3 c, vec2 uv) {\n"
  "  float vignette = 1.0 - smoothstep(0.3, 0.9, length(uv - 0.5)) * u_sg0.z * 0.3;\n"
  "  vec3 light = max(c * vignette, 0.0);\n"
  "  float lum = dot(light, " REC ");\n"
  "  vec3 x = pow((max(mix(vec3(lum), light, u_sg0.x), 0.0) + 0.006) / (0.006 + 0.18), vec3(u_sg0.y)) * 0.18;\n"
  "  return x / pow(pow(x, vec3(1.6)) + 1.0, vec3(1.0 / 1.6));\n"
  "}\n";
static const char *GRADE_WGSL =
  "fn cw_scene_grade(c: vec3f, uv: vec2f) -> vec3f {\n"
  "  let vignette = 1.0 - smoothstep(0.3, 0.9, length(uv - 0.5)) * u.u_sg0.z * 0.3;\n"
  "  let light = max(c * vignette, vec3f(0.0));\n"
  "  let lum = dot(light, vec3f(0.2126, 0.7152, 0.0722));\n"
  "  let x = pow((max(mix(vec3f(lum), light, u.u_sg0.x), vec3f(0.0)) + 0.006) / (0.006 + 0.18), vec3f(u.u_sg0.y)) * 0.18;\n"
  "  return x / pow(pow(x, vec3f(1.6)) + 1.0, vec3f(1.0 / 1.6));\n"
  "}\n";

static void kelvin(float k, float out[3]) {
  float T = fmaxf(1667, fminf(25000, k)), t = 1e3f / T, t2 = t * t, t3 = t2 * t;
  float x = T <= 4000 ? -.2661239f * t3 - .234358f * t2 + .8776956f * t + .17991f : -3.0258469f * t3 + 2.1070379f * t2 + .2226347f * t + .24039f;
  float x2 = x * x, x3 = x2 * x;
  float y = T <= 2222 ? -1.1063814f * x3 - 1.3481102f * x2 + 2.18555832f * x - .20219683f
          : T <= 4000 ? -.9549476f * x3 - 1.37418593f * x2 + 2.09137015f * x - .16748867f
                      : 3.081758f * x3 - 5.8733867f * x2 + 3.75112997f * x - .37001483f;
  float X = x / y, Z = (1 - x - y) / y;
  float r = 3.2404542f * X - 1.5371385f - .4985314f * Z, g = -.969266f * X + 1.8760108f + .041556f * Z, b = .0556434f * X - .2040259f + 1.0572252f * Z;
  float l = .2126f * r + .7152f * g + .0722f * b;
  out[0] = fmaxf(0, r) / l, out[1] = fmaxf(0, g) / l, out[2] = fmaxf(0, b) / l;
}

static unsigned prog(const char *name, const char *glsl, const char *wgsl) {
  return P.wg ? cw_pass_program_wgsl(name, wgsl) : cw_pass_program(name, glsl);
}

static void meter_exec(cw_pass_ctx *ctx, void *user) {
  (void)user;
  if (!P.points) P.points = prog("ero_meter_points", POINTS_GLSL, POINTS_WGSL);
  if (!P.meter) P.meter = prog("ero_meter", METER_GLSL, METER_WGSL);
  if (!P.points || !P.meter || !ctx->depth_tex) return;
  bool fresh0, fresh1;
  const cw_rt *a = cw_pipeline_rt_persistent(ctx->pipeline, "ero.meter0", 1, 1, CW_RT_RGBA16F, &fresh0);
  const cw_rt *b = cw_pipeline_rt_persistent(ctx->pipeline, "ero.meter1", 1, 1, CW_RT_RGBA16F, &fresh1);
  if (fresh0 || fresh1) P.snap = 3;
  const cw_rt *prev = P.cur ? b : a, *next = P.cur ? a : b;
  double dt = P.last > 0 ? ctx->time - P.last : 1.0 / 60;
  P.last = ctx->time;
  float lin[3];
  cw_pass_linear_depth_params(ctx, lin);
  bool fresh;
  const cw_rt *pts = cw_pipeline_rt_persistent(ctx->pipeline, "ero.points", 32, 18, CW_RT_RGBA16F, &fresh);
  cw_pass_bind_target(ctx, pts);
  cw_pass_use(P.points);
  cw_pass_bind_texture(0, ctx->src->tex);
  cw_pass_bind_texture(1, ctx->depth_tex);
  if (!P.wg) cw_pass_uniform1i(P.points, "u_scene", 0), cw_pass_uniform1i(P.points, "u_depth", 1);
  cw_pass_uniform4f(P.points, "u_q", 0, lin[0], lin[1], 0);
  cw_pass_fullscreen();
  static int one = -1;
  if (one < 0) one = getenv("EROSION_METER1") && atoi(getenv("EROSION_METER1"));
  if (!one) {
    if (!P.rows) P.rows = prog("ero_meter_rows", ROWS_GLSL, ROWS_WGSL);
    if (!P.clip) P.clip = prog("ero_meter_clip", CLIP_GLSL, CLIP_WGSL);
    if (!P.meter2) P.meter2 = prog("ero_meter_sum", METER2_GLSL, METER2_WGSL);
  }
  if (!one && P.rows && P.clip && P.meter2) {
    const cw_rt *rows = cw_pipeline_rt_persistent(ctx->pipeline, "ero.rows", 2, 18, CW_RT_RGBA16F, &fresh);
    const cw_rt *clip = cw_pipeline_rt_persistent(ctx->pipeline, "ero.clip", 1, 18, CW_RT_RGBA16F, &fresh);
    cw_pass_bind_target(ctx, rows);
    cw_pass_use(P.rows);
    cw_pass_bind_texture(0, pts->tex);
    if (!P.wg) cw_pass_uniform1i(P.rows, "u_pts", 0);
    cw_pass_uniform4f(P.rows, "u_q", 1, 0, 0, 0); /* (a weight on every point: 1) */
    cw_pass_fullscreen();
    cw_pass_bind_target(ctx, clip);
    cw_pass_use(P.clip);
    cw_pass_bind_texture(0, pts->tex);
    cw_pass_bind_texture(1, rows->tex);
    if (!P.wg) cw_pass_uniform1i(P.clip, "u_pts", 0), cw_pass_uniform1i(P.clip, "u_rows", 1);
    cw_pass_uniform4f(P.clip, "u_q", 1, 0, 0, 0);
    cw_pass_fullscreen();
    cw_pass_bind_target(ctx, next);
    cw_pass_use(P.meter2);
    cw_pass_bind_texture(0, rows->tex);
    cw_pass_bind_texture(1, clip->tex);
    cw_pass_bind_texture(2, prev->tex);
    if (!P.wg) cw_pass_uniform1i(P.meter2, "u_rows", 0), cw_pass_uniform1i(P.meter2, "u_clip", 1), cw_pass_uniform1i(P.meter2, "u_prev", 2);
    cw_pass_uniform4f(P.meter2, "u_p", (float)fmin(dt, 0.1), RATE, COMPENSATION, AUTO_BALANCE);
    cw_pass_uniform4f(P.meter2, "u_q", P.snap > 0 ? 1.f : 0.f, lin[0], lin[1], 0);
    cw_pass_fullscreen();
  } else {
    cw_pass_bind_target(ctx, next);
    cw_pass_use(P.meter);
    cw_pass_bind_texture(0, pts->tex);
    cw_pass_bind_texture(1, prev->tex);
    if (!P.wg) cw_pass_uniform1i(P.meter, "u_pts", 0), cw_pass_uniform1i(P.meter, "u_prev", 1);
    cw_pass_uniform4f(P.meter, "u_p", (float)fmin(dt, 0.1), RATE, COMPENSATION, AUTO_BALANCE);
    cw_pass_uniform4f(P.meter, "u_q", P.snap > 0 ? 1.f : 0.f, lin[0], lin[1], 0);
    cw_pass_fullscreen();
  }
  /* (the engine applies what was just metered: 1 / (1.2 x 2^EV100) and the balance in g, b, a, as ero_expose did) */
  if (!P.expose_pass) cw_pipeline_set_scene_exposure_texture(ctx->pipeline, next, CW_EXPOSURE_TEXEL_EV100);
  P.cur = !P.cur;
  if (P.snap > 0) P.snap--;
}

static const cw_rt *meter_state(cw_pass_ctx *ctx) {
  bool fresh;
  return cw_pipeline_rt_persistent(ctx->pipeline, P.cur ? "ero.meter1" : "ero.meter0", 1, 1, CW_RT_RGBA16F, &fresh);
}

static void expose_exec(cw_pass_ctx *ctx, void *user) {
  (void)user;
  if (!P.expose) P.expose = prog("ero_expose", EXPOSE_GLSL, EXPOSE_WGSL);
  cw_pass_bind_target(ctx, ctx->dst);
  cw_pass_use(P.expose);
  cw_pass_bind_texture(0, ctx->src->tex);
  cw_pass_bind_texture(1, meter_state(ctx)->tex);
  if (!P.wg) cw_pass_uniform1i(P.expose, "u_src", 0), cw_pass_uniform1i(P.expose, "u_state", 1);
  cw_pass_uniform4f(P.expose, "u_bal", P.balance[0], P.balance[1], P.balance[2], 1);
  float knee = HIGHLIGHT_KNEE, top = HIGHLIGHT_MAX;
  const char *hl = getenv("EROSION_HIGHLIGHT");
  if (hl) { char *end; knee = strtof(hl, &end); top = *end == ',' ? strtof(end + 1, NULL) : 0; }
  cw_pass_uniform4f(P.expose, "u_cap", knee, top, 0, 0);
  cw_pass_fullscreen();
}

static void response_exec(cw_pass_ctx *ctx, void *user) {
  (void)user;
  if (!P.response) P.response = prog("ero_response", RESPONSE_GLSL, RESPONSE_WGSL);
  cw_pass_bind_target(ctx, ctx->dst);
  cw_pass_use(P.response);
  cw_pass_bind_texture(0, ctx->src->tex);
  if (!P.wg) cw_pass_uniform1i(P.response, "u_src", 0);
  cw_pass_uniform4f(P.response, "u_p", SATURATION, CONTRAST, VIGNETTE, 0);
  cw_pass_fullscreen();
}

void post_snap(void) { P.snap = 3; }
float post_ev100(void) { return 0; }

void post_install(cw_tree *tree) {
  /* EROSION_POST=0: the engine's own exposure and tone map instead (development) */
  if (getenv("EROSION_POST") && !atoi(getenv("EROSION_POST"))) {
    cw_post_settings *s = cw_pipeline_settings(cw_pipeline_of(tree));
    s->hdr = true, s->tonemap = CW_TONEMAP_ACES_FILMIC, s->auto_exposure = true, s->auto_exposure_min_ev = -20, s->auto_exposure_max_ev = 20;
    return;
  }
  memset(&P, 0, sizeof P);
  P.wg = cw_gpu_backend() == CW_GPU_WEBGPU;
  P.snap = 3;
  /* a camera balanced for WHITE_BALANCE kelvin: neutral there (post-processing.js apply()) */
  float day[3], white[3];
  kelvin(6500, day), kelvin(WHITE_BALANCE, white);
  for (int k = 0; k < 3; k++) P.balance[k] = day[k] / white[k];
  float l = P.balance[0] * .2126f + P.balance[1] * .7152f + P.balance[2] * .0722f;
  for (int k = 0; k < 3; k++) P.balance[k] /= l;
  cw_pipeline *p = cw_pipeline_of(tree);
  cw_post_settings *s = cw_pipeline_settings(p);
  s->hdr = true;
  s->tonemap = CW_TONEMAP_NONE;
  s->exposure = 1, s->exposure_ev = 0;
  s->auto_exposure = false;
  s->taa = true;
  /* a depth-only pass first: the sandstone and the sand are dear to work out, and the slot's walls stand behind one
   * another, so each pixel is worked out once, for the surface in front */
  s->depth_prepass = true;
  s->depth_prepass_layers = 1; /* the walls, the sand and the ball (src/world.c LAYER_MAIN): not the stones */
  s->bloom = true, s->bloom_intensity = 0.07f, s->bloom_threshold = 1.2f;
  s->vignette = false;
  cw_pipeline_add_pass(p, &(cw_pass_desc){ .name = "ero_meter", .phase = CW_PHASE_POST, .order = 285, .reads = CW_RES_COLOR | CW_RES_DEPTH, .execute = meter_exec, .webgpu = true });
  /* the exposure: the engine's scene exposure from the meter (above), his white balance and his highlight roll-off;
   * EROSION_EXPOSE_PASS=1 applies it in a pass of its own, as before (development: the side by sides) */
  P.expose_pass = getenv("EROSION_EXPOSE_PASS") && atoi(getenv("EROSION_EXPOSE_PASS"));
  if (P.expose_pass)
    cw_pipeline_add_pass(p, &(cw_pass_desc){ .name = "ero_expose", .phase = CW_PHASE_POST, .order = 290, .reads = CW_RES_COLOR, .writes = CW_RES_COLOR, .execute = expose_exec, .webgpu = true });
  else {
    float knee = HIGHLIGHT_KNEE, top = HIGHLIGHT_MAX;
    const char *hl = getenv("EROSION_HIGHLIGHT");
    if (hl) { char *end; knee = strtof(hl, &end); top = *end == ',' ? strtof(end + 1, NULL) : 0; }
    cw_pipeline_set_scene_exposure(p, P.balance);
    cw_pipeline_set_scene_highlight_rolloff(p, knee, top);
  }
  /* the highlight compression (in the tone map pass, before the roll-off above): a pool of sun many times white on the
   * sand is brought down toward the curve as a region, its grain kept (raised by HIGHLIGHT_DETAIL, as the response
   * flattens what it leaves near white) and its colour the sand's, where it read as a flat white decal; a sunlit wall,
   * just over the pivot, keeps its own. EROSION_HIGHLIGHT_COMPRESSION=0 leaves it off (development: the side by
   * sides). */
  if (!getenv("EROSION_HIGHLIGHT_COMPRESSION") || atoi(getenv("EROSION_HIGHLIGHT_COMPRESSION"))) {
    cw_pipeline_set_scene_highlight_compression(p, HIGHLIGHT_PIVOT, HIGHLIGHT_RATIO, HIGHLIGHT_EDGE_STOPS, HIGHLIGHT_SATURATION);
    cw_pipeline_set_scene_highlight_detail(p, HIGHLIGHT_DETAIL);
  }
  /* his response in the tone map pass (the scene grade); EROSION_RESPONSE_PASS=1 runs it as a pass of its own, as
   * before (development: the side by sides) */
  if (getenv("EROSION_RESPONSE_PASS") && atoi(getenv("EROSION_RESPONSE_PASS")))
    cw_pipeline_add_pass(p, &(cw_pass_desc){ .name = "ero_response", .phase = CW_PHASE_POST, .order = 490, .reads = CW_RES_COLOR, .writes = CW_RES_COLOR, .execute = response_exec, .webgpu = true });
  else {
    cw_pipeline_set_scene_grade(p, GRADE_GLSL, GRADE_WGSL);
    const float sg[4] = { SATURATION, CONTRAST, VIGNETTE, 0 };
    cw_pipeline_set_scene_grade_params(p, sg, NULL);
  }
}
