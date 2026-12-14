/* skate pose: the rider's body and the board under it, from the board's state, every frame. No clips: a few targets
 * per state (where each foot stands on the deck and how it turns, how far the knees bend, where the hips sit, how far
 * the pelvis, chest and head open toward the nose, where the arms hang) are eased toward what the board is doing; the
 * hips' height is solved from the knee bend wanted, and the legs and the grabbing hand with two-bone IK so the feet
 * stay planted on the deck wherever it is (tilted in a carve or a manual, popped nose up in an ollie, lifted to the
 * knees in a tuck). The numbers come from how skaters ride (internal research notes: coaching guides, ollie studies
 * and an open motion-capture set of a skater):
 *
 *   stance   body side on, feet about shoulder width: the front foot just behind the front bolts turned 40 degrees
 *            toward the nose, the back foot across the back bolts; knees bent about 45 degrees; the pelvis open
 *            25 degrees toward the nose, the chest a little more, the head turned on to look down the run; arms loose,
 *            the front one toward the nose, the back one toward the tail.
 *   push     the front foot turns along the board over the front bolts and the body turns with it; the back foot steps
 *            down beside the deck on the toe side, drives back past the tail on a bending front knee (to 80 degrees),
 *            lifts and swings forward again; arms swing against the legs. After the last push the back foot comes back
 *            across the tail and the front foot turns back across.
 *   carve    the body leans into the turn as far as v w / g asks: the knees drive over the toes for a toe side turn,
 *            the hips sit back over the heels for a heel side one; the chest and head lead the turn.
 *   pump     a curving transition loads the legs: they bend under it and stretch out of it.
 *   ollie    the crouch winds up (knees to 100 degrees, the back foot onto the tail, the front foot back toward the
 *            middle, arms down); the pop snaps the tail down (the board noses up to 26 degrees about its back wheels,
 *            the tail kept to the ground for a few frames) while the body springs up; the front foot drags up the grip
 *            to the nose and levels the board by about a fifth of a second; the knees pull up to the chest at the top;
 *            the legs stretch down for the landing, which the knees take (deeper the harder it came down).
 *   flips    the same pop; the front foot flicks off the nose (out over the heel edge for a kickflip, the toe edge for a
 *            heelflip) and both feet lift off while the board turns under them, the body kept centred over it; the
 *            back foot catches first, then the front.
 *   grabs    the knees pull the board up to the hand rather than the hand reaching down; the free arm out for balance.
 *   grinds   knees bent over the truck that grinds, arms wide and seesawing with the balance, the head down the rail.
 *   manuals  the hips over the truck it rolls on, that knee bent and the other leg straighter, arms out.
 *
 * The rider's model space: x along the board's nose (the left foot leads: regular stance), y up from the deck's top,
 * z toward the toe edge, where the rider faces. Presentation only: nothing here feeds the simulation. */
#include <stdlib.h>
#include <string.h>

#include "view.h"
#include "cartwheel/morph.h"

static t3_quat qeuler(float x, float y, float z) {
  float sx, cx, sy, cy, sz, cz;
  cw_sincos(x * 0.5f, &sx, &cx), cw_sincos(y * 0.5f, &sy, &cy), cw_sincos(z * 0.5f, &sz, &cz);
  /* XYZ order, as the generator writes its offsets */
  return (t3_quat){ sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz };
}
static t3_quat qm(t3_quat a, t3_quat b) { return t3_quat_multiply(a, b); }
static t3_quat qax(v3 ax, float a) { return cw_quat_axis_angle_det(ax, a); }
static t3_quat qconj(t3_quat q) { return (t3_quat){ -q.x, -q.y, -q.z, q.w }; }
static v3 qv(t3_quat q, v3 v) { return t3_vec3_apply_quat(v, q); }
/* turn a bone from its rest rotation by an offset (x forward swing / lean, y twist, z out) */
static void rot(rig *r, int b, float x, float y, float z) {
  if (b < 0) return;
  r->pose.rot[b] = qm(r->pose.rest_rot[b], qeuler(x, y, z));
}
static float sstep(float a, float b, float x) {
  float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
static float ease(float cur, float want, float rate, float dt) { return cur + (want - cur) * (1 - cw_exp(-rate * dt)); }

/* the kicktails (view.c's board): the deck bends up over its last 15 cm, from flat to 19 degrees over the first 7 cm
   of that (a smoothstep in the slope), then straight to the end: the tail's tip 4 cm over the flat between the trucks.
   (SKATE_BOARD_CONTROL=1, the measure's control in tests/skate-board.mjs: the earlier board's tails, 6 cm over 13.) */
#define KICK_X0 0.255f
#define KICK_LEN 0.15f
#define KICK_TAN 0.3443f /* tan 19 degrees */
float deck_rise(float x, float *slope) {
  float ax = fabsf(x), sg = x < 0 ? -1.0f : 1.0f;
  static int control = -1;
  if (control < 0) control = getenv("SKATE_BOARD_CONTROL") != NULL;
  if (control) {
    float u = clampf((ax - 0.27f) / 0.13f, 0, 1);
    if (slope) *slope = u > 0 && u < 1 ? sg * 0.06f * 1.6f * cw_pow(u, 0.6f) / 0.13f : 0;
    return 0.06f * cw_pow(u, 1.6f);
  }
  float u = clampf((ax - KICK_X0) / KICK_LEN, 0, 1), b = 0.45f, s = u < b ? u / b : 1;
  if (slope) *slope = ax >= KICK_X0 + KICK_LEN ? sg * KICK_TAN : sg * KICK_TAN * s * s * (3 - 2 * s);
  /* the slope's integral: over the bend b * (s^3 - s^4 / 2), then straight */
  float r = u < b ? b * (s * s * s - 0.5f * s * s * s * s) : b * 0.5f + (u - b);
  return KICK_LEN * KICK_TAN * r;
}
/* the deck's top over the trucks' plane at x along it */
float deck_top(float x) { return DECK_Y + deck_rise(x, NULL); }

#define FOOT_C 0.05f /* the sole's middle ahead of the ankle */

bool rig_bind(rig *r, t3_object *model) {
  memset(r, 0, sizeof *r);
  if (!model || !cw_pose_bind(&r->pose, model)) return false;
  cw_pose *p = &r->pose;
  r->model = model;
  static const char *const bones[2][4] = {
    { "ClavicleL", "FingL1", "FingL2", "ThumbL" },
    { "ClavicleR", "FingR1", "FingR2", "ThumbR" }
  };
  for (int i = 0; i < 2; i++) {
    r->clavicle[i] = cw_pose_find(p, bones[i][0]);
    r->knuckle[i] = cw_pose_find(p, bones[i][1]);
    r->tip[i] = cw_pose_find(p, bones[i][2]);
    r->thumb[i] = cw_pose_find(p, bones[i][3]);
  }
  r->hips = cw_pose_find(p, "Hips"), r->spine = cw_pose_find(p, "Spine"), r->chest = cw_pose_find(p, "Chest"), r->neck = cw_pose_find(p, "Neck"), r->head = cw_pose_find(p, "Head");
  r->ua_l = cw_pose_find(p, "UpperArmL"), r->la_l = cw_pose_find(p, "LowerArmL"), r->h_l = cw_pose_find(p, "HandL");
  r->ua_r = cw_pose_find(p, "UpperArmR"), r->la_r = cw_pose_find(p, "LowerArmR"), r->h_r = cw_pose_find(p, "HandR");
  r->ul_l = cw_pose_find(p, "UpperLegL"), r->ll_l = cw_pose_find(p, "LowerLegL"), r->f_l = cw_pose_find(p, "FootL");
  r->ul_r = cw_pose_find(p, "UpperLegR"), r->ll_r = cw_pose_find(p, "LowerLegR"), r->f_r = cw_pose_find(p, "FootR");
  if (r->hips < 0 || r->ul_l < 0 || r->ll_l < 0 || r->f_l < 0 || r->ul_r < 0 || r->ll_r < 0 || r->f_r < 0) return false;
  cw_pose_update_model(p);
  r->foot_rest_l = cw_pose_model_position(p, r->f_l);
  r->foot_rest_r = cw_pose_model_position(p, r->f_r);
  r->foot_rot_l = cw_pose_model_rotation(p, r->f_l);
  r->foot_rot_r = cw_pose_model_rotation(p, r->f_r);
  r->hip_rest = cw_pose_model_position(p, r->hips);
  v3 a = cw_pose_model_position(p, r->ul_l), k = cw_pose_model_position(p, r->ll_l);
  r->thigh = vlen(vsub(a, k)), r->shin = vlen(vsub(k, r->foot_rest_l));
  r->leg_len = r->thigh + r->shin;
  r->ankle_h = 0.5f * (r->foot_rest_l.y + r->foot_rest_r.y);
  r->s.knee = 0.75f, r->s.open = 0.45f, r->s.front_yaw = 0.7f, r->s.front_x = 0.17f, r->s.back_x = -0.22f, r->s.drop_air = 0.1f;
  r->board_q = (t3_quat){ 0, 0, 0, 1 };
  r->last_st = -1;
  /* the mirror's partners (a bone named ...L and one named ...R) and the rest pose in model space */
  r->nb = p->count < RIG_MAXB ? p->count : 0;
  for (int i = 0; i < r->nb; i++) {
    r->mate[i] = i;
    r->rest_mrot[i] = cw_pose_model_rotation(p, i), r->rest_mpos[i] = cw_pose_model_position(p, i);
    const char *n = p->name ? p->name[i] : NULL;
    size_t l = n ? strlen(n) : 0;
    if (l < 2 || (n[l - 1] != 'L' && n[l - 1] != 'R')) continue;
    char o[64];
    if (l >= sizeof o) continue;
    memcpy(o, n, l + 1);
    o[l - 1] = n[l - 1] == 'L' ? 'R' : 'L';
    int j = cw_pose_find(p, o);
    if (j >= 0) r->mate[i] = j;
  }
  /* The digit suffix follows the side in the finger joint names. */
  for (int i=0; i<2; i++) {
    if (r->knuckle[i]>=0 && r->knuckle[i]<r->nb && r->knuckle[1-i]>=0) r->mate[r->knuckle[i]] = r->knuckle[1-i];
    if (r->tip[i]>=0 && r->tip[i]<r->nb && r->tip[1-i]>=0) r->mate[r->tip[i]] = r->tip[1-i];
  }
  r->bound = true;
  return true;
}

/* goofy: the pose mirrored. Each bone takes its partner's turn from rest, reflected across the body's middle (the
   rider's model is side on: its left and right lie along x), and its partner's place reflected the same way; then the
   whole turns half round about the vertical, so the rider faces the heel edge with the right foot toward the nose. The
   board's placement is reflected across its own middle line to match (toe and heel edges swap). Parents first, each
   set in model space (cw_pose keeps the children with it until their own turn comes). */
static void rig_mirror(rig *r) {
  cw_pose *p = &r->pose;
  if (!r->nb) return;
  cw_pose_update_model(p);
  static t3_quat Q[RIG_MAXB];
  static t3_vec3 X[RIG_MAXB];
  for (int i = 0; i < r->nb; i++) Q[i] = cw_pose_model_rotation(p, i), X[i] = cw_pose_model_position(p, i);
  const t3_quat ry = { 0, 1, 0, 0 }; /* half a turn about y */
  for (int i = 0; i < r->nb; i++) {
    int j = r->mate[i];
    t3_quat d = qm(Q[j], qconj(r->rest_mrot[j])); /* the partner's turn from rest, model space */
    t3_quat dm = { d.x, -d.y, -d.z, d.w };         /* reflected across x = 0 */
    cw_pose_set_model_rotation(p, i, qm(qm(ry, dm), r->rest_mrot[i]));
    t3_vec3 want = { X[j].x, X[j].y, -X[j].z }, at = cw_pose_model_position(p, i);
    cw_pose_translate_model(p, i, vsub(want, at));
  }
  cw_pose_update_model(p);
  /* the board: reflected across its middle line (z = 0) */
  r->board_q = (t3_quat){ -r->board_q.x, -r->board_q.y, r->board_q.z, r->board_q.w }, r->board_p.z = -r->board_p.z;
  r->deck_q = (t3_quat){ -r->deck_q.x, -r->deck_q.y, r->deck_q.z, r->deck_q.w }, r->deck_p.z = -r->deck_p.z;
}

/* the leg's length (hip joint to ankle) at a knee bend of k radians */
static float leg_at(const rig *r, float k) {
  float c = cw_cos(k);
  return sqrtf(r->thigh * r->thigh + r->shin * r->shin + 2 * r->thigh * r->shin * c);
}

/* the board's own placement under the rider (root space: the board's contact frame, x nose, y up, z toe), without the
   flip's turn (feet stand on this) and with it (drawn) */
static void board_frame(rig *r, const skater *k, t3_quat *q_base, v3 *p_base, t3_quat *q_draw, v3 *p_draw) {
  rider_pose *s = &r->s;
  t3_quat q = { 0, 0, 0, 1 };
  v3 p = V(0, 0, 0);
  if (k->st == SK_GRIND && r->on_bar) {
    /* Settle onto the low edge of the loaded hanger. In a boardslide
     * both trucks straddle the bar and the maple itself carries the load. */
    float load = sstep(0,BAR_CATCH,k->grind_t);
    float tip = k->grind_kind == 1 ? -1 : k->grind_kind == 2 ? 1 : 0;
    float tilt = tip;
    if (k->rock_left) {
      float from = k->rock_from == 1 ? -1 : k->rock_from == 2 ? 1 : 0;
      tilt += (from-tip)*sstep(0,ROCK_TICKS,k->rock_left);
      /* Switch pivots as the other hanger touches the steel. */
      tip = tilt < 0 ? -1 : 1;
    }
    float angle = tilt*load*(.25f+.04f*s->bal);
    q = qax(V(0,0,1),angle);
    v3 contact = k->grind_kind == 3 ? V(0,DECK_Y-BOARD_THICKNESS,0) :
                 V(-tip*(BOARD_AXLE_X+HANGER_HALF),BOARD_WHEEL_R-HANGER_DROP,0);
    p.y = fmaxf(0,r->bar_entry+contact.y)*(1-load) - qv(q,contact).y;
  } else if (s->manual != 0) {
    /* Load the truck before lifting. The free axle travels in an arc
     * around the supporting hub, including the ticks after release. */
    float side = s->manual > 0 ? 1 : -1;
    float lift = sstep(.12f,1,fabsf(s->manual));
    float a = side*lift*(.20f+.052f*s->bal);
    /* A quick pop can leave the ground before the weight transfer ends. */
    if (k->st == SK_AIR) a = s->board_pitch + a*(1-sstep(0,.06f,r->air_time));
    v3 hub = V(a < 0 ? BOARD_AXLE_X : -BOARD_AXLE_X,BOARD_WHEEL_R,0);
    q = qax(V(0,0,1),a);
    p = vsub(hub,qv(q,hub));
  } else if (k->st == SK_GRIND) {
    /* the trucks on the rail: a nose or a tail run tips it */
    if (k->grind_kind == 1) q = qax(V(0, 0, 1), -0.25f), p = V(0, 0.06f, 0);
    if (k->grind_kind == 2) q = qax(V(0, 0, 1), 0.25f), p = V(0, 0.06f, 0);
    p.y -= 0.03f;
  } else {
    /* the ollie's pitch: nose up about the back wheels (the tail snapped to the ground), levelled by the front foot */
    if (fabsf(s->board_pitch) > 1e-4f) {
      v3 c = V(-BOARD_AXLE_X, BOARD_WHEEL_R, 0);
      q = qax(V(0, 0, 1), s->board_pitch);
      p = vsub(c, qv(q, c));
    }
    /* a carve tips the deck onto its edge, the way the rider leans (the trucks let it go about 10 degrees) */
    if (k->st == SK_ROLL) {
      /* Rock about the line between the two hubs. The axles stay
       * level under this moving deck, including in mirrored stance. */
      v3 hub = V(0,BOARD_WHEEL_R,0);
      q = qax(V(1,0,0),clampf(s->lean,-.6f,.6f)*.32f);
      p = vsub(hub,qv(q,hub));
    }
  }
  p.y += s->tuck + s->tail_drop;
  if (r->on_bar && k->st == SK_AIR && k->air_t < BAR_CATCH) {
    float release = sstep(0,BAR_CATCH,k->air_t);
    p.y += (r->bar_exit-p.y)*(1-release);
    q = qm(q,qax(V(0,0,1),r->bar_pitch*(1-release)));
  }
  *q_base = q, *p_base = p;
  *q_draw = q, *p_draw = p;
  if (k->st == SK_AIR && k->flip >= 0 && k->flip_t < FLIPS[k->flip].len) {
    float e = (float)k->flip_t / (float)FLIPS[k->flip].len;
    /* Leave the last three ticks for the catch, when a landing is legal. */
    e = sstep(.035f, 1 - 3.0f / FLIPS[k->flip].len, e);
    const trick_def *d = &FLIPS[k->flip];
    /* a kickflip turns the grip toward the heel edge first (about +x, negative): the game's roll +1 is that */
    /* Compose the yaw with a roll about the turning deck's
     * long axis. Reversing the order swings the nose through the legs. */
    t3_quat lq = qm(qm(qax(V(0, 1, 0), d->yaw * 2 * PI_F * e), qax(V(1, 0, 0), -d->roll * 2 * PI_F * e)), qax(V(0, 0, 1), d->pitch * 2 * PI_F * e));
    /* The pop already carries the board up with the knees. Let it
     * separate, especially when a whole kicktail passes under a sole. */
    float drop = d->pitch ? .20f : d->roll ? .043f : .012f;
    v3 lp = V(0, -drop * cw_sin(e * PI_F), 0);
    v3 c = V(0, 0.07f, 0); /* about the deck's middle, not its wheels' line */
    lp = vadd(lp, vsub(c, qv(lq, c)));
    *q_draw = qm(q, lq);
    *p_draw = vadd(p, qv(q, lp));
  }
}

/* Roll the ankle about the middle of the sole, keeping the IK
 * contact point fixed. Positive pitch points the toes down. */
static void flick_ankle(const rig *r, t3_quat rest, float pitch, float bank, v3 *ankle, t3_quat *rot) {
  t3_quat foot = qm(*rot,qconj(rest));
  t3_quat bent = qm(foot,qm(qax(V(1,0,0),pitch),qax(V(0,0,1),bank)));
  v3 offset = V(0,-r->ankle_h,FOOT_C);
  *ankle = vadd(*ankle,vsub(qv(foot,offset),qv(bent,offset)));
  *rot = qm(bent,rest);
}

/* a foot's ankle target and its rotation (model space) for the sole's middle at board point (x, z) turned yaw toward
   the nose, hovering h over the deck */
static void foot_on_deck(const rig *r, t3_quat bq, v3 bp, float x, float z, float yaw, float h, t3_quat rest, v3 *ankle, t3_quat *frot) {
  float sy, cy;
  cw_sincos(yaw, &sy, &cy);
  v3 sole = vadd(bp, qv(bq, V(x, deck_top(x) + h, z)));
  sole.y -= DECK_Y; /* root space to the rider's model space (the rider stands DECK_Y up the board's normal) */
  v3 fwd = qv(bq, V(sy, 0, cy)), up = qv(bq, V(0, 1, 0));
  *ankle = vadd(vsub(sole, vmul(fwd, FOOT_C)), vmul(up, r->ankle_h));
  *frot = qm(qm(bq, qax(V(0, 1, 0), yaw)), rest);
}

/* Four alternating contacts in a 54-tick recovery. Keep the ball of
 * each shoe fixed in world space, then pivot up through the heel and
 * recover the leg beside the deck. The front foot gets back on first. */
static void run_foot(rig *r, int rear, float tick, float speed, v3 origin, v3 forward,
                     v3 *ankle, t3_quat *rotation) {
  float first = rear ? 15 : 6, release = rear ? 28 : 15, second = rear ? 39 : 28;
  float last = rear ? 46 : 39;
  float weight = sstep(rear ? 2 : 0,first,tick)*(1-sstep(last,last+7,tick));
  int plant = tick >= second ? 2 : tick >= first ? 1 : 0;
  float duration = plant == 2 ? last-second : release-first;
  float lead = .12f + clampf(.41f*duration*TICK_DT*speed,.065f,.32f);
  if (plant && r->run_plant[rear] != plant)
    r->run_anchor[rear] = vadd(origin,vmul(forward,lead));
  r->run_plant[rear] = plant;
  float x = plant ? vdot(vsub(r->run_anchor[rear],origin),forward) : lead;
  float lift = 0, toe = .35f*sstep(last-3,last,tick);
  if (tick < second) {
    float swing = clampf((tick-release)/(second-release),0,1);
    float arc = cw_sin(PI_F*swing);
    x += (lead-x)*sstep(0,1,swing);
    /* The heel folds behind the hip before the knee drives through. */
    x -= .105f*cw_sin(2*PI_F*swing)*arc;
    lift = .21f*arc;
    toe = .35f*sstep(release-3,release,tick)*(1-sstep(0,1,swing)) + .39f*arc;
  }
  float sn, cs;
  cw_sincos(toe,&sn,&cs);
  const float pivot = FOOT_C+.106f;
  v3 step = V(x-pivot*cs+r->ankle_h*sn, -DECK_Y+pivot*sn+r->ankle_h*cs+lift, rear ? .37f : .18f);
  *ankle = vlerp(*ankle,step,weight);
  ankle->y += .14f*cw_sin(PI_F*weight);
  t3_quat rest = rear ? r->foot_rot_r : r->foot_rot_l;
  t3_quat q = qm(qm(qax(V(0,1,0),PI_F*.5f),qax(V(1,0,0),toe)),rest);
  *rotation = t3_quat_slerp(*rotation,q,weight);
}

/* A planted forefoot stays in the same spot on the pavement as the
 * board accelerates under the rider. Work in the rendered board frame
 * so an interpolated camera frame doesn't move the sole between ticks.
 * Return the signed distance behind the plant for the arm swing. */
static float push_step(rig *r, const skater *k, v3 origin, v3 forward, v3 normal, float ph) {
  const float contact = .22f;
  float dir = k->fakie ? -1 : 1;
  float plant = k->fakie ? -.30f : .065f;
  float lead = plant + dir*.10f;
  v3 side = vmul(vcross(forward,normal), r->goofy ? -1 : 1);
  if (ph < contact) {
    float u = sstep(0,contact,ph);
    r->step = V(lead + (plant-lead)*u, .113f*(1-u), .246f);
    r->toe = 0;
    r->planted = false;
    r->release = 0;
    return (plant-r->step.x)*dir;
  }
  if (!r->planted) {
    r->anchor = vmad(vmad(origin,forward,plant+.106f),side,.246f);
    r->planted = true;
    r->release = 0;
  }
  if (!r->release) {
    v3 d = vsub(r->anchor,origin);
    float x = vdot(d,forward)-.106f, z = vdot(d,side);
    float distance = (plant-x)*dir;
    r->step = V(clampf(x,-.48f,.24f),0,clampf(z,.20f,.31f));
    r->toe = .66f*sstep(.24f,.51f,distance);
    /* Roll off before a sharp carve would take the leg across the deck. */
    if (ph >= .67f || fabsf(vdot(d,normal)) > .025f || distance >= .49f || z < .20f || z > .31f) {
      r->release = fminf(.97f,ph);
      r->off = r->step;
      r->off_toe = r->toe;
    }
  } else {
    float u = sstep(r->release,1,ph);
    float arc = cw_sin(PI_F*u);
    r->step = vlerp(r->off,V(lead,.113f,.246f),u);
    r->step.x -= dir*.19f*arc*(1-u);
    r->step.y += .24f*arc;
    r->step.z += .032f*arc;
    r->toe = (1-u)*r->off_toe + .57f*arc;
  }
  return (plant-r->step.x)*dir;
}

void rig_pose(rig *r, const skater *k, float dt, float t, float run_tick, v3 origin, v3 forward, v3 normal) {
  if (!r->bound) return;
  r->push_err = -1;
  /* Close quickly, open more slowly. Offset the cycle for each build. */
  float cycle = t + .81f*r->style + 13*r->hip_rest.y;
  cycle -= floorf(cycle/4.35f)*4.35f;
  float blink = sstep(0,.048f,cycle)*(1-sstep(.06f,.153f,cycle));
  float effort = clampf(.12f+.29f*r->s.push_w+.32f*r->s.air_w+.26f*fabsf(r->s.lean),0,.73f);
  cw_morph_set(r->model,"blink",blink);
  cw_morph_set(r->model,"effort",effort*(1-blink));
  cw_morph_set(r->model,"wince",k->st == SK_BAIL ? .48f : .28f*r->impact*(1-sstep(.04f,.23f,r->land_time)));
  bool run = k->st == SK_BAIL && k->runout;
  if (run && r->last_st != SK_BAIL) r->run_plant[0] = r->run_plant[1] = 0;
  cw_pose *p = &r->pose;
  rider_pose *s = &r->s;
  float sp = vlen(k->v);
  bool first_pose = r->last_st < 0;
  bool flipping = k->st == SK_AIR && k->flip >= 0 && k->flip_t < FLIPS[k->flip].len;
  float fe = flipping ? (float)k->flip_t / (float)FLIPS[k->flip].len : 0;

  /* ── timers: the air since takeoff (and whether it was popped), the landing since touchdown ── */
  if (k->st != r->last_st) {
    if (k->st == SK_AIR) {
      r->air_time = 0;
      r->popped = (k->ev & EV_POP) || (k->cb.n > 0 && !strcmp(k->cb.it[k->cb.n - 1].name, "Pop"));
      r->from_grind = r->last_st == SK_GRIND;
      if (r->from_grind && r->on_bar) {
        r->bar_exit = r->deck_p.y;
        r->bar_pitch = 2*cw_atan2(r->deck_q.z,r->deck_q.w);
      }
    }
    if (k->st == SK_GRIND) r->bar_entry = r->deck_p.y;
    if (k->st == SK_BAIL) r->air_time = 0;
    if ((k->st == SK_ROLL || k->st == SK_GRIND) && r->last_st == SK_AIR) {
      r->land_time = 0;
      r->impact = clampf(-vdot(r->air_v, k->u) / 5.0f, 0, 1.4f); /* how hard it came down, into the surface */
    }
    r->last_st = k->st;
  }
  r->air_time += dt, r->land_time += dt;
  if (k->st == SK_AIR) r->air_v = k->v;
  /* the carve's lean: the heading's turn rate times the speed (the lean a turn needs, atan(v w / g)); > 0 toward the toes */
  float yawv = cw_atan2(-k->f.x, -k->f.z), lean = 0, pump = 0;
  if (!first_pose && k->st == SK_ROLL && sp > 1 && dt > 0) {
    /* Aligning the wheels on landing is not a carve. */
    float dy = (k->ev & EV_LAND) ? 0 : wrap_pi(yawv - r->last_yaw) / dt;
    lean = cw_atan(clampf(-dy * sp / GRAV, -1.2f, 1.2f)) * (k->fakie ? -1.0f : 1.0f) * (r->goofy ? -1.0f : 1.0f); /* (goofy: posed as regular, then mirrored) */
    /* a transition's curve loads the legs: the surface's normal turning back against the run (concave) */
    v3 du = vmul(vsub(k->u, r->last_u), 1.0f / dt);
    pump = clampf(-vdot(du, vmul(k->v, 1.0f / sp)) * sp / GRAV, -0.6f, 1.2f);
  }
  r->last_yaw = yawv, r->last_u = k->u;

  /* ── what the state asks for ─────────────────────────────────────────────────────────────────────────── */
  rider_pose w = { .knee = 0.92f, .hx = -0.03f, .hz = -0.03f, .open = 0.36f, .pitch = 0.18f, .chest = 0.1f, .look = k->fakie ? -0.85f : 1.0f, .head_pitch = 0.085f,
             .front_x = 0.17f, .front_z = 0.0f, .front_yaw = 0.7f, .back_x = -0.22f, .back_z = 0.0f, .back_yaw = 0.12f,
             .arm_out = 0.32f, .arm_fwd = -0.12f, .arm_back = 0.08f, .elbow = -0.38f, .drop_air = 0.12f };
  /* Sink over the forward truck at speed, turn the shoulders into the
   * line and let the chin stay up while the torso folds. */
  float speed = sstep(2,14,sp);
  if (k->st == SK_ROLL) {
    w.knee += .30f*speed;
    w.pitch += .19f*speed;
    w.hx += .054f*speed;
    w.hz -= .035f*speed;
    w.head_pitch -= .19f*speed;
    w.chest += .15f*speed;
    w.arm_back += .32f*speed;
    w.arm_fwd -= .18f*speed;
  }
  /* Wind up over ten ticks and lower the wheels over seven. Track
   * the signed phase so a quick reversal passes through a flat deck. */
  float target = k->manual ? (k->manual_kind ? -1 : 1) : 0;
  float unwind = sstep(.12f,.86f,k->crouch);
  float goal = target*(1-unwind);
  float rate = fabsf(goal) < fabsf(s->manual) ? TPS/7.f : TPS/10.f;
  if (k->st == SK_ROLL) s->manual += clampf(goal-s->manual,-rate*dt,rate*dt);
  else if (k->st != SK_AIR || r->air_time >= .06f) s->manual = 0;
  float transfer = fabsf(s->manual);
  float press = 4*transfer*(1-transfer);
  if (k->st == SK_ROLL) {
    /* the wind up for a pop: knees to 100 degrees, the back foot onto the tail, the front foot back toward the middle */
    float c = k->crouch;
    w.knee += 1.0f * c, w.pitch += 0.45f * c, w.hz -= 0.06f * c, w.head_pitch += 0.15f * c;
    w.back_x += -0.085f * c, w.back_yaw += 0.12f * c, w.front_x -= 0.04f * c, w.front_yaw += 0.12f * c;
    w.arm_fwd += 0.4f * c, w.arm_back += 0.35f * c, w.arm_out -= 0.1f * c;
    /* a carve: lean into it, the knees over the toes or the hips back over the heels; the chest and head lead */
    float ln = s->lean;
    /* Sit back over the heel edge. On the toes, let the rib cage
     * carry more of the lean instead of folding the shins forward. */
    float toe = fmaxf(ln,0), heel_edge = fmaxf(-ln,0);
    w.hz += .46f*cw_sin(ln) - .088f*heel_edge;
    w.knee += .46f*fabsf(ln);
    w.pitch += .23f*toe + .12f*heel_edge;
    w.head_pitch -= .18f*toe + .09f*heel_edge;
    w.chest -= .33f*ln + .19f*lean;
    /* Spot the exit first. The shoulders start to unwind while the
     * pelvis and knees are still carrying the last turn. */
    w.look -= .42f*lean + .11f*ln;
    /* Lead with the inside shoulder. Widen the arms while the
     * board changes edges and let the rear hand follow the hips. */
    float change = fminf(1,fabsf(lean-ln));
    w.arm_out += .64f*fabsf(ln) + .25f*change;
    w.arm_fwd -= .41f*toe + .1f*change;
    w.arm_back += .43f*toe - .2f*heel_edge;
    w.elbow -= .23f*heel_edge + .13f*change;
    /* a transition's load */
    w.knee += 0.35f * clampf(pump, 0, 1);
    /* riding up a wall: knees bent into it */
    if (k->u.y < 0.8f) w.knee += 0.25f, w.pitch += 0.1f;
    /* Drag briefly drops speed below the push limit every few ticks.
     * Let an ongoing stroke finish, but keep both feet on the deck
     * through those one-tick acceleration pulses at cruising speed. */
    bool stride = sp < PUSH_MAX-.35f || r->s.push_w >= .999f;
    if (stride && (k->push_t > 0 || (k->ev & EV_PUSH)) && !k->manual && !k->crouch_t) w.push_w = 1;
    if (k->manual) {
      float m = target; /* 1: on the back wheels */
      w.manual = m;
      /* Counter a falling nose with the hips before the arms catch up. */
      float correction = clampf(.58f*k->mbal+.29f*k->mbal_v,-1,1);
      w.hx = m*(-.19f+.073f*correction);
      w.support = -m;
      w.knee = 1.02f+.15f*fabsf(correction)+.65f*c;
      w.pitch = .23f-.075f*m+.22f*c;
      w.open = .42f+.095f*m;
      w.chest += .18f*m-.14f*correction;
      w.head_pitch += .09f*press;
      if (m > 0) w.front_x = 0.15f, w.back_x = -0.25f, w.back_yaw = 0.2f;
      else w.front_x = 0.27f, w.front_yaw = 0.55f, w.back_x = -0.19f;
      /* A charged ollie needs the rear shoe on the tail, even from a nose manual. */
      w.back_x += (-.305f-w.back_x)*unwind;
      w.front_x += (.13f-w.front_x)*unwind;
      w.hx += (-.04f-w.hx)*unwind;
      w.support *= 1-unwind;
      w.arm_out = .94f+.14f*fabsf(correction)-.31f*unwind;
      w.arm_fwd = -.42f-.21f*m;
      w.arm_back = -.22f+.21f*m;
      w.elbow = -.5f;
    }
    if (transfer > 0) {
      /* Compression on entry and when the free wheels touch down. */
      w.knee += press*(k->manual ? .38f : .47f);
      w.pitch += .12f*press;
    }
    /* Spot the line as the trucks skid. The shoulders turn against
     * the board first, then the trailing arm swings back past neutral.
     * The pose is mirrored after IK, so reverse the local turn for goofy. */
    if (k->land_yaw && k->land_t < 20) {
      float turn = k->land_yaw*(r->goofy ? -1 : 1);
      float brace = turn*(1-sstep(2,9,k->land_t));
      float catch = turn*sstep(3,8,k->land_t)*(1-sstep(9,20,k->land_t));
      w.chest += -.98f*brace+.46f*catch;
      w.look -= .52f*brace;
      w.arm_fwd += .84f*brace-.54f*catch;
      w.arm_back -= .71f*brace-.62f*catch;
      w.arm_out += .75f*fabsf(brace)+.34f*fabsf(catch);
      w.elbow -= .34f*fabsf(brace);
    }
    /* the landing: the knees take it, deeper the harder it came down, then come back up */
    float lt = r->land_time, ab = r->impact * sstep(0, 0.07f, lt) * (1 - sstep(0.1f, 0.45f, lt));
    w.knee += 1.0f * ab, w.pitch += 0.3f * ab, w.arm_out += 0.4f * ab, w.hz -= 0.04f * ab;
  } else if (k->st == SK_AIR) {
    float at = r->air_time;
    w.air_w = 1;
    w.arm_out = 0.55f, w.arm_fwd = -0.2f, w.arm_back = 0.1f, w.elbow = -0.8f, w.pitch = 0.22f, w.head_pitch = 0.35f;
    /* the legs stretch for the landing as it falls (about a fifth of a second before it lands) */
    float ext = clampf((k->v.y + 3.4f) / 2.2f, 0, 1);
    if (k->vert) ext = 1;
    if (r->popped) {
      /* the pop: the body springs up out of the crouch while the front foot drags up the grip to the nose and the
         knees pull up to the chest; the board leads the rider up (its top comes before the rider's) */
      float drag = sstep(0.03f, 0.16f, at);
      w.tuck = (r->from_grind ? 0.14f : 0.24f) * sstep(0.03f, 0.2f, at) * ext;
      w.front_x = 0.13f + 0.13f * drag * ext + 0.04f * (1 - ext), w.front_yaw = 0.8f - 0.25f * drag * ext;
      w.back_x = -0.30f + 0.06f * (1 - ext), w.back_yaw = 0.25f;
      w.drop_air = 0.1f + 0.06f * (1 - ext);
      w.arm_out = 0.45f + 0.4f * sstep(0.0f, 0.15f, at), w.arm_fwd = -0.75f + 0.3f * sstep(0.05f, 0.25f, at);
      w.head_pitch = 0.45f; /* eyes on the board */
    } else {
      w.tuck = (k->vert ? 0.16f : 0.1f) * sstep(0.0f, 0.25f, at) * ext;
      w.drop_air = 0.12f;
    }
    /* Lead the transfer with the shoulders. Pull both knees clear,
     * then open the stance again as the trucks reach the next bar. */
    if (r->hop_side && !flipping && k->grab < 0) {
      float load = fabsf(r->hop_side)*sstep(0,.14f,at)*ext;
      float side = r->hop_side*(r->goofy ? -1 : 1)*(1-sstep(.2f,1.2f,fabsf(k->spin)));
      w.tuck += .083f*load;
      w.drop_air += .056f*load;
      w.hz += .11f*side*ext;
      w.pitch += (side < 0 ? .065f : .24f)*load;
      w.look -= .46f*side;
      w.chest -= .38f*side*ext;
      w.arm_fwd += .48f*side;
      w.arm_back -= .48f*side;
      w.arm_out += .26f*load;
    }
    if (k->grab >= 0) {
      w.tuck = .40f, w.pitch = .79f, w.head_pitch = .42f, w.drop_air = .215f;
      /* Leave room for the hand beyond the shoe on end grabs. */
      if (k->grab == 0 || k->grab == 1) w.front_x = .165f;
      if (k->grab == 2 || k->grab == 8) w.back_x = -.165f;
    }
    if (flipping) {
      w.tuck = fmaxf(w.tuck, 0.14f), w.pitch = 0.24f, w.head_pitch = 0.55f;
      w.arm_out = 0.9f, w.elbow = -0.7f;
      /* Oppose the tail scoop with the shoulders. Open the arms
       * through the rotation and bring them down into the catch. */
      const trick_def *trick = &FLIPS[k->flip];
      float spread = sstep(0,.24f,fe)*(1-sstep(.51f,.9f,fe));
      float wind = trick->yaw ? sstep(0,.2f,fe)-1.55f*sstep(.2f,.65f,fe)+.55f*sstep(.65f,.96f,fe) : 0;
      w.chest -= .31f*wind;
      w.arm_fwd -= .4f*wind;
      w.arm_back += .4f*wind;
      w.arm_out += .34f*spread;
      /* Watch the front bolts, then pick up the landing before
       * the shoes come down. A vert air keeps its coping sightline. */
      if (!k->vert) {
        float glance = sstep(0,.15f,fe)*(1-sstep(.44f,.75f,fe));
        w.look += (.33f-w.look)*glance;
        w.head_pitch += .36f*glance;
        w.pitch += .14f*spread;
      }
    }
    if (k->vert) w.head_pitch = 0.2f + 0.5f * sstep(0.0f, -3.0f, k->v.y); /* down to the coping on the way back */
  } else if (k->st == SK_GRIND) {
    w.grind_w = 1, w.knee = 0.95f, w.pitch = 0.22f, w.head_pitch = 0.3f;
    w.arm_out = 0.95f, w.arm_fwd = -0.35f, w.arm_back = -0.3f, w.elbow = -0.45f;
    w.back_x = -0.25f, w.back_yaw = 0.2f;
    if (k->grind_kind == 1) w.hx = 0.12f, w.support = 1, w.front_x = 0.2f, w.back_x = -0.2f;   /* the front truck */
    if (k->grind_kind == 2) w.hx = -0.14f, w.support = -1, w.front_x = 0.14f, w.back_x = -0.26f; /* the back truck */
    if (k->grind_kind == 3) w.front_x = 0.19f, w.back_x = -0.21f, w.open = 0.3f;               /* across the rail */
    if (r->on_bar) {
      /* Catch the weight on bent knees, then open up to balance. */
      float catch_w = sstep(2,8,k->grind_t)*(1-sstep(9,23,k->grind_t));
      if (k->rock_left) {
        float shift = cw_sin(PI_F*k->rock_left/ROCK_TICKS);
        w.knee += .42f*shift;
        w.arm_out += .24f*shift;
        w.chest += (k->grind_kind == 1 ? .18f : -.18f)*shift;
      }
      float drift = r->hop_side*(r->goofy ? -1 : 1)*catch_w;
      w.hz += .075f*drift;
      w.chest += .32f*drift;
      w.arm_fwd -= .36f*drift;
      w.arm_back += .36f*drift;
      w.knee += .65f*catch_w;
      w.pitch += .23f*catch_w;
      w.arm_out += .26f*catch_w;
      w.head_pitch -= .18f*catch_w;
      if (k->grind_kind == 3) {
        w.look = 0;
        w.chest = -.2f;
      }
    }
    /* the balance: the hips over the rail's side it tips to, the arms against it */
    if (k->grind_kind == 3) w.hx += 0.06f * k->bal; else w.hz += 0.06f * k->bal;
  } else if (run) {
    float stride = sstep(0,7,run_tick)*(1-sstep(36,50,run_tick));
    float drive = cw_cos((run_tick-4)*PI_F/11);
    w.open += 1.19f*stride;
    w.look = 1+.22f*stride;
    w.pitch += .16f*stride;
    w.hz += (.31f-.035f*drive)*stride;
    w.hx += .055f*stride;
    w.knee += (.36f*drive*drive-.22f)*stride;
    w.support = stride*drive;
    w.chest -= (.11f+.20f*drive)*stride;
    w.arm_fwd += .95f*drive*stride;
    w.arm_back -= .95f*drive*stride;
    w.elbow -= .79f*stride;
    w.head_pitch += .28f*sstep(31,40,run_tick)*(1-sstep(42,52,run_tick));
  } else if (k->st == SK_BAIL) {
    /* a bail: the body braces as it goes (the ragdoll starts from this pose): knees bent, the chin tucked, the arms in
       and forward, not thrown out straight */
    w.knee = 1.3f, w.pitch = 0.55f, w.head_pitch = 0.6f, w.arm_out = 0.35f, w.arm_fwd = -1.1f, w.arm_back = -1.0f, w.elbow = -1.2f;
  }
  /* Foot brake on gentle grades. Keep both feet aboard on transitions,
   * when winding up, and when the tail is leading. */
  bool brake = k->st == SK_ROLL && k->brake > 0 && !k->manual && !k->crouch_t &&
               !k->fakie && normal.y > .92f && transfer < .05f;
  if (brake) {
    float pressure = k->brake * sstep(.2f,5,sp);
    w.front_x = .19f, w.front_yaw = 1.36f, w.support = 1;
    w.open = 1.03f, w.chest = .14f-.19f*pressure;
    w.hx = .12f-.035f*pressure, w.hz = .025f+.08f*s->lean;
    w.knee = 1.14f+.24f*pressure, w.pitch = .25f+.09f*pressure;
    w.head_pitch = -.08f, w.arm_out = .44f+.18f*pressure;
    w.arm_fwd = -.52f, w.arm_back = .35f, w.elbow = -.52f;
  }
  float ph = clampf(k->push_t/.55f,0,1);
  if (w.push_w > 0) {
    /* the push: the front foot along the board over the front bolts, the body turned to the nose and over the front
       knee, which carries the hips' height (it bends to 80 degrees while the back foot is down) */
    w.front_x = 0.19f, w.front_yaw = 1.42f, w.open = 1.15f, w.chest = 0.12f, w.pitch = 0.45f, w.support = 1, w.hx = 0.07f, w.hz = 0.0f;
    float travel = push_step(r,k,origin,forward,normal,ph);
    float end = r->release > 0 ? r->release : .67f;
    float down = sstep(0,.22f,ph) * (1-sstep(end,end+.19f,ph));
    w.knee = 0.9f + 0.6f * down;
    /* The faster the board rolls, the earlier the heel lifts. Drive the
     * same-side hand forward as that leg extends behind the pelvis.
     * Reverse the stroke when pushing tail first. */
    float reach = sstep(-.09f,.39f,travel);
    w.push_drive = (k->fakie ? -1 : 1)*(-.74f+2.13f*reach);
    w.chest += .23f*w.push_drive;
    w.hx += k->fakie ? -.075f : .043f*down;
    w.pitch += k->fakie ? -.1f : .19f*down+.10f*reach;
    w.look = k->fakie ? -.85f : .93f, w.head_pitch = -.12f;
    w.arm_out = .19f, w.elbow = -.77f;
    w.arm_fwd = -.10f;
    w.arm_back = -.12f;
  }

  /* Kai leads with a low shoulder. Nova opens the chest and balances
   * with her arms. Dex stays compressed. Marlo rides more upright and
   * twists into turns. Keep the board, feet and hand targets common. */
  static const struct { float crouch, chest, pitch, arms, lead; } style[NSKINS] = {
    { .035f, .04f, .035f, .00f, -.07f },
    { -.05f, .14f, -.04f, .14f, -.19f },
    { .18f, -.08f, .08f, .045f, .055f },
    { -.09f, .08f, -.06f, .06f, .12f },
  };
  float relaxed = brake ? 0 : (1 - w.push_w)*(1 - w.air_w)*(1 - fabsf(w.manual));
  if (k->st != SK_BAIL) {
    w.knee += style[r->style].crouch*relaxed;
    w.pitch += style[r->style].pitch*relaxed;
    w.chest += style[r->style].chest*relaxed;
    w.arm_out += style[r->style].arms;
    w.arm_fwd += style[r->style].lead;
    w.arm_back -= style[r->style].lead;
    w.head_pitch -= style[r->style].pitch*relaxed;
  }

  /* A newly bound rider has no preceding shoulder turn or gaze.
   * Start in this rider's rolling stance even at zero simulation time.
   * A push or a stunt still needs the normal foot transfer. */
  if (first_pose && k->st == SK_ROLL && !brake && !w.push_w && !k->manual) *s = w;

  /* ── ease toward it (a quick blend; the pop and the landing quicker) ── */
  float fast = k->st == SK_AIR && r->air_time < 0.15f ? 26.0f : 14.0f;
  s->knee = ease(s->knee, w.knee, r->land_time < 0.12f ? 30.0f : fast, dt);
  s->hx = ease(s->hx, w.hx, 10, dt), s->hz = ease(s->hz, w.hz, 12, dt);
  s->open = ease(s->open, w.open, 9, dt), s->pitch = ease(s->pitch, w.pitch, 12, dt), s->chest = ease(s->chest, w.chest, 9, dt);
  s->look = ease(s->look, w.look, 13, dt), s->head_pitch = ease(s->head_pitch, w.head_pitch, 8, dt);
  float fr = w.push_w > 0 || s->push_w > 0.5f ? 14.0f : 18.0f;
  s->front_x = ease(s->front_x, w.front_x, fr, dt), s->front_z = ease(s->front_z, w.front_z, fr, dt), s->front_yaw = ease(s->front_yaw, w.front_yaw, w.push_w > 0 ? 12.0f : 8.0f, dt);
  s->back_x = ease(s->back_x, w.back_x, fr, dt), s->back_z = ease(s->back_z, w.back_z, fr, dt), s->back_yaw = ease(s->back_yaw, w.back_yaw, fr, dt);
  s->arm_out = ease(s->arm_out, w.arm_out, 9, dt), s->arm_fwd = ease(s->arm_fwd, w.arm_fwd, 9, dt), s->arm_back = ease(s->arm_back, w.arm_back, 9, dt), s->elbow = ease(s->elbow, w.elbow, 9, dt);
  if (!w.push_w) r->planted = false;
  /* Transfer directly between a push and a foot drag without a frame
   * back on the tail. A pop needs both soles home before takeoff. */
  float return_rate = k->st == SK_ROLL && !k->crouch_t && !k->manual ? 6 : 15;
  float stride_rate = TPS/8.f; /* the first plant is eight ticks into the stroke */
  s->brake_w = clampf(s->brake_w + dt*(brake ? 6 : w.push_w ? -stride_rate : -return_rate),0,1);
  s->push_w = clampf(s->push_w + dt*(w.push_w ? stride_rate : k->st == SK_ROLL ? -6 : -15),0,1-s->brake_w);
  s->grind_w = ease(s->grind_w, w.grind_w, 12, dt);
  s->tuck = r->on_bar && k->st == SK_GRIND ? 0 : ease(s->tuck, w.tuck, 18, dt);
  s->air_w = ease(s->air_w, w.air_w, 20, dt);
  s->drop_air = ease(s->drop_air, w.drop_air, 16, dt);
  s->support = ease(s->support, w.support, 10, dt);
  s->bal = ease(s->bal, k->st == SK_GRIND ? k->bal : k->manual ? k->mbal : 0, 18, dt);
  s->lean = ease(s->lean, lean, 6, dt);
  if (k->st == SK_AIR && k->grab >= 0) s->grab = k->grab;
  s->grab_w = ease(s->grab_w, k->st == SK_AIR && k->grab >= 0 ? 1.0f : 0.0f, k->grab >= 0 ? 22.0f : 12.0f, dt);
  if (!run && k->st == SK_BAIL && r->air_time <= dt) /* the brace at once: the ragdoll takes this frame's pose */
    s->knee = w.knee, s->pitch = w.pitch, s->head_pitch = w.head_pitch, s->arm_out = w.arm_out, s->arm_fwd = w.arm_fwd, s->arm_back = w.arm_back, s->elbow = w.elbow;
  /* the ollie's board pitch: the tail snaps down (26 degrees nose up in 60 ms), the front foot levels it by 0.22 s */
  float bpitch = 0, tail = 0;
  if (k->st == SK_AIR && r->popped && !k->vert && !r->from_grind) {
    float at = r->air_time;
    bpitch = 0.45f * sstep(0.0f, 0.06f, at) * (1 - sstep(0.07f, 0.22f, at));
    tail = -fminf(k->p.y - k->takeoff_y, 0.2f) * (1 - sstep(0.03f, 0.09f, at)); /* the tail on the ground a few frames */
  } else if (k->st == SK_AIR && r->hop_side && !flipping && k->grab < 0) {
    bpitch = .29f*fabsf(r->hop_side)*sstep(0,.09f,r->air_time)*(1-sstep(.1f,.25f,r->air_time));
  }
  /* Nose and tail holds move the deck and shoulders in opposite directions. */
  float hold = sstep(0,1,s->grab_w);
  float end = (s->grab == 0 || s->grab == 1) ? hold :
              (s->grab == 2 || s->grab == 8) ? -hold : 0;
  /* Side grabs roll the near edge into the palm. The lead hand also
   * needs the chest turned across the deck and the knees drawn up. */
  float edge_hold = s->grab >= 3 && s->grab <= 7 ? hold : 0;
  float across = s->grab == 3 || s->grab == 5 || s->grab == 7 ? edge_hold : 0;
  bool heel = s->grab == 3 || s->grab == 6;
  s->board_pitch = bpitch, s->tail_drop = tail;

  /* ── the board under the feet ── */
  t3_quat bq, dq;
  v3 bpos, dpos;
  board_frame(r, k, &bq, &bpos, &dq, &dpos);
  if (end != 0 && k->st == SK_AIR) {
    /* Rotate about the deck centre as the initial ollie levels out. */
    t3_quat tip = qax(V(0,0,1), .32f*end*sstep(.10f,.23f,r->air_time));
    bq = qm(bq,tip);
    dq = qm(dq,tip);
  }
  if (edge_hold > 0 && k->st == SK_AIR) {
    bpos.y += .042f*across;
    dpos.y += .042f*across;
    t3_quat roll = qax(V(1,0,0), (heel ? .36f : -.29f)*edge_hold);
    bq = qm(bq,roll);
    dq = qm(dq,roll);
  }
  r->board_q = dq, r->board_p = dpos;
  r->deck_q = bq, r->deck_p = bpos;

  /* ── rest, then the body ── */
  for (int i = 0; i < p->count; i++) p->pos[i] = p->rest_pos[i], p->rot[i] = p->rest_rot[i];
  float bal = s->bal;
  /* Lower the grabbing shoulder toward the end of the board. Leave
   * the pelvis level so the feet keep their independent IK targets. */
  float dip = -.65f*end + edge_hold*(s->grab == 7 ? -.19f : s->grab == 3 || s->grab == 5 ? -.76f : .72f);
  float fold = edge_hold*(s->grab == 7 ? .64f : .32f);
  /* During a push the pelvis turns almost a quarter turn. Hinge over
   * the supporting knee in that turned frame. */
  float hinge = k->fakie ? 0 : s->push_w;
  rot(r, r->hips, .5f*s->pitch*(1-hinge), s->open, .1f*bal*s->grind_w);
  if (hinge>0) p->rot[r->hips] = qm(p->rot[r->hips],qax(V(1,0,0),.5f*s->pitch*hinge));
  v3 hp = p->rest_pos[r->hips];
  p->pos[r->hips] = V(hp.x + s->hx, hp.y, hp.z + s->hz - edge_hold*(heel ? .18f : s->grab == 7 ? .18f : .09f));
  /* the spine and chest: the rest of the forward lean, a little more turn, the balance's sway */
  rot(r, r->spine, s->pitch * 0.35f + fold*.58f - 0.1f * s->manual * (s->manual > 0 ? 1.0f : 0.0f), 0.08f + 0.5f * s->chest - .33f*across, 0.18f * bal + .58f*dip);
  rot(r, r->chest, s->pitch * 0.25f + fold*.42f, 0.08f + 0.5f * s->chest - .33f*across - 0.1f * s->push_w, 0.1f * bal - .15f*s->lean - .064f*s->push_w + .42f*dip);
  /* the head: turned on round to look down the run (the body's turn so far taken off), eyes a few metres ahead */
  float body_turn = s->open + 0.16f + s->chest - .66f*across, head = s->look * 1.25f - body_turn * (s->look > 0 ? 1.0f : 0.6f);
  head = clampf(head, -1.6f, 1.3f);
  rot(r, r->neck, -0.3f * s->pitch - .32f*fold + 0.4f * s->head_pitch, 0.4f * head, -0.05f * bal - .48f*dip);
  rot(r, r->head, -0.3f * s->pitch - .32f*fold + 0.6f * s->head_pitch, 0.6f * head, .09f*s->lean);
  /* Hip motion reaches the shoulder girdle before the wrists. A landing
   * drives the shoulders forward, then the arms swing past on rebound. */
  s->push_drive = ease(s->push_drive,w.push_drive,w.push_w ? 25 : 7,dt);
  float drive = s->push_w*s->push_drive;
  float rebound = clampf(r->impact,0,1) * sstep(.065f,.17f,r->land_time) * (1-sstep(.18f,.43f,r->land_time));
  float load = sstep(1.19f,1.95f,s->knee);
  float reach = s->air_w * sstep(.04f,.18f,r->air_time) * (1-s->grab_w);
  float idle = .056f*cw_sin(t*1.83f)*(1-s->air_w)*(1-s->grind_w);
  float seesaw = .55f*bal*s->grind_w+s->manual*(.24f-.47f*bal);
  float counter = s->manual*(.2f+.4f*press);
  float sweep = counter + .6f*drive + .31f*s->lean + .17f*rebound + idle;
  /* On a fast reversal the hand trails the clavicle, then catches up. */
  s->trail = ease(s->trail,sweep,14,dt);
  float lag = (s->trail-sweep)*(1-s->grab_w);
  float lift = .13f*reach + .105f*s->grind_w + .075f*load;
  for (int i=0; i<2; i++) {
    float side = i ? -1 : 1;
    float roll = seesaw + .15f*s->lean + .065f*drive;
    /* The free arm unfolds from the current flight pose. Delay elbow
     * extension until the shoulder has started lifting. */
    float high = (s->grab == (i ? 1 : 6)) ? hold : 0;
    rot(r,r->clavicle[i],0,side*(-.08f-.12f*load)+.25f*sweep,side*(lift+.24f*high) + (i ? (s->grab == 7 ? .62f*hold : 0) : -.48f*across)+.24f*roll);
    float swing = i ? s->arm_back-sweep+.23f*load : s->arm_fwd+sweep-.12f*reach;
    float out = s->arm_out + (i ? .085f : .16f) + .12f*reach;
    swing += (-.48f-swing)*high;
    out += (2.09f-out)*high;
    rot(r,i ? r->ua_r : r->ua_l,swing,side*.17f,side*out+roll);
    rot(r,i ? r->la_r : r->la_l,(s->elbow+side*.46f*lag-.17f*side*drive-(i ? -.06f : .10f)-.14f*load)*(1-.72f*high*high),0,0);
    rot(r,i ? r->h_r : r->h_l,side*(.14f*sweep+.72f*lag),side*(.24f+.28f*reach),-side*(.16f+.12f*lift));
    float curl = .31f+.13f*load+.06f*side*drive-.15f*reach-.1f*s->grind_w;
    rot(r,r->knuckle[i],0,0,-side*curl);
    rot(r,r->tip[i],0,0,-side*curl*1.33f);
    rot(r,r->thumb[i],-.12f,side*.24f,-side*.23f);
  }
  cw_pose_update_model(p);

  /* ── the feet: where they stand on the deck (or the ground, pushing; or off it, flicking a flip) ── */
  v3 al, ar;
  t3_quat ql, qr;
  foot_on_deck(r, bq, bpos, s->front_x, s->front_z, s->front_yaw, 0, r->foot_rot_l, &al, &ql);
  foot_on_deck(r, bq, bpos, s->back_x, s->back_z, s->back_yaw, 0, r->foot_rot_r, &ar, &qr);
  r->free_l = r->free_r = 0;
  if (flipping) {
    /* Match the board clock even on a chained flip. The flick is a
     * quick outward stroke, then the shoes draw back over the bolts
     * before the rear foot catches and the front foot settles. */
    const trick_def *d = &FLIPS[k->flip];
    float catch_at = 1 - 3.0f / d->len;
    float lift = d->pitch ? .30f : d->roll ? .16f : .108f;
    float front = sstep(0,.20f,fe) * (1 - sstep(catch_at-.17f,1,fe));
    float rear = sstep(0,.16f,fe) * (1 - sstep(catch_at-.19f,catch_at,fe));
    float flick = sstep(0,.23f,fe) * (1 - sstep(.24f,.72f,fe));
    float side = d->roll > 0 ? -1 : d->roll < 0 ? 1 : 0;
    float snap = sstep(.02f,.2f,fe)*(1-sstep(.22f,.54f,fe));
    // Lift the lead knee a little further while the toes point down.
    float toe_lift = side < 0 ? .013f*snap : 0;
    float scoop = d->yaw ? sstep(0,.16f,fe) * (1 - sstep(.17f,.58f,fe)) : 0;
    foot_on_deck(r, bq, bpos, s->front_x + (d->roll ? .108f : .04f)*flick,
                 s->front_z + .155f*side*flick, s->front_yaw + .32f*flick, lift*front+toe_lift, r->foot_rot_l, &al, &ql);
    foot_on_deck(r, bq, bpos, s->back_x + .043f*rear, s->back_z + .124f*scoop,
                 s->back_yaw - .31f*scoop, (lift-.012f)*rear, r->foot_rot_r, &ar, &qr);
    /* Toe flick and heel flick roll in opposite directions. Let
     * the shoe flatten over the bolts before the catch. */
    float draw = sstep(.18f,.44f,fe)*(1-sstep(.44f,.76f,fe));
    float pitch = side < 0 ? .39f : side > 0 ? -.31f : .095f;
    flick_ankle(r,r->foot_rot_l,pitch*snap-.12f*draw,-.22f*side*snap,&al,&ql);
    flick_ankle(r,r->foot_rot_r,.17f*scoop+.09f*draw,.14f*scoop,&ar,&qr);
    r->free_l = front, r->free_r = rear;
  }
  float off_board = s->push_w + s->brake_w;
  if (off_board > .01f) {
    /* Pivot about the ball of the foot. The shoe clears the deck edge
     * on both the way out and the return, even on a cancelled push. */
    float w = sstep(0,1,off_board);
    float drag = s->brake_w/off_board;
    float toe = r->toe*(1-drag);
    float sn, cs;
    cw_sincos(toe,&sn,&cs);
    const float pivot = FOOT_C + .106f;
    /* Set the whole sole down beside the deck. As speed bleeds off the
     * trailing leg comes back under the hip. */
    v3 push = vlerp(r->step,V(-.085f-.13f*sstep(.2f,6,sp),0,.242f),drag);
    push.x += pivot*(1-cs) + r->ankle_h*sn - FOOT_C;
    push.y += -DECK_Y + pivot*sn + r->ankle_h*cs;
    ar = vlerp(ar,push,w);
    ar.y += .135f*cw_sin(w*PI_F);
    t3_quat qp = qm(qm(qax(V(0,1,0),PI_F*.5f), qax(V(1,0,0),toe)),r->foot_rot_r);
    qr = t3_quat_slerp(qr,qp,w);
  }
  if (run) {
    run_foot(r,0,run_tick,sp,origin,forward,&al,&ql);
    run_foot(r,1,run_tick,sp,origin,forward,&ar,&qr);
  }
  if (getenv("SKATE_FEET_CONTROL")) { /* the foot placement check's control: the feet together in the deck's middle */
    foot_on_deck(r, bq, bpos, 0.04f, 0, 0.3f, 0, r->foot_rot_l, &al, &ql);
    foot_on_deck(r, bq, bpos, -0.04f, 0, 0.1f, 0, r->foot_rot_r, &ar, &qr);
  }

  /* ── the hips' height: from the knee bend wanted (the supporting leg's, or both), in reach of both feet; in the air
     the body keeps its height and the legs fold under it ── */
  {
    v3 jl = cw_pose_model_position(p, r->ul_l), jr = cw_pose_model_position(p, r->ul_r);
    float L = leg_at(r, s->knee);
    float hl = sqrtf((jl.x - al.x) * (jl.x - al.x) + (jl.z - al.z) * (jl.z - al.z)), hr = sqrtf((jr.x - ar.x) * (jr.x - ar.x) + (jr.z - ar.z) * (jr.z - ar.z));
    float yl = al.y + sqrtf(fmaxf(L * L - hl * hl, 0.01f)), yr = ar.y + sqrtf(fmaxf(L * L - hr * hr, 0.01f));
    float sup = clampf(s->support, -1, 1);
    float want_j = yl * (0.5f + 0.5f * sup) + yr * (0.5f - 0.5f * sup); /* the supporting leg's height, or both legs' mean */
    float d_ground = jl.y - want_j; /* both joints sit at one height near enough: the pelvis is level */
    float d = d_ground + (s->drop_air - d_ground) * s->air_w;
    /* never further than either leg reaches (the pushing foot on the ground too: the standing knee bends for it) */
    float reach = r->leg_len * 0.985f;
    float maxl = al.y + sqrtf(fmaxf(reach * reach - hl * hl, 0.01f)), maxr = ar.y + sqrtf(fmaxf(reach * reach - hr * hr, 0.01f));
    float lowest = fminf(maxl, maxr);
    if (jl.y - d > lowest) d = jl.y - lowest;
    p->pos[r->hips].y = hp.y - d + 0.004f * cw_sin(t * 2.3f) * (1 - s->air_w);
    cw_pose_update_model(p);
  }

  /* ── the legs: two-bone IK, the knees over the toes ── */
  cw_ik2_opts o = CW_IK2_OPTS_DEFAULT;
  o.use_pole = true;
  o.use_end_rotation = true;
  v3 up = qv(bq, V(0, 1, 0));
  v3 fwl = qv(ql, qv(qconj(r->foot_rot_l), V(0, 0, 1))), fwr = qv(qr, qv(qconj(r->foot_rot_r), V(0, 0, 1)));
  o.pole = vadd(vadd(al, vmul(fwl, 0.6f)), vmul(up, 0.45f));
  o.end_rotation = ql;
  cw_ik_two_bone(p, r->ul_l, r->ll_l, r->f_l, al, &o);
  o.pole = vadd(vadd(ar, vmul(fwr, 0.6f)), vmul(up, 0.45f));
  o.end_rotation = qr;
  cw_ik_two_bone(p, r->ul_r, r->ll_r, r->f_r, ar, &o);
  if (r->planted && !r->release && s->push_w >= .999f) {
    /* Check the posed shoe against the original contact in the pavement plane. */
    t3_quat rel = qm(cw_pose_model_rotation(p,r->f_r),qconj(r->foot_rot_r));
    v3 ball = vadd(cw_pose_model_position(p,r->f_r),qv(rel,V(0,-r->ankle_h,FOOT_C+.106f)));
    v3 d = vsub(r->anchor,origin);
    v3 target = V(vdot(d,forward),-DECK_Y,vdot(d,vcross(forward,normal))*(r->goofy ? -1 : 1));
    r->push_err = vlen(vsub(ball,target));
  }
  /* how far the feet are from where they belong (the deck, the ground for a push): a reach the legs cannot make */
  r->foot_err = fmaxf(vlen(vsub(cw_pose_model_position(p, r->f_l), al)), vlen(vsub(cw_pose_model_position(p, r->f_r), ar)));
#ifdef SKATE_AUTOPILOT
  if (k->st == SK_ROLL && getenv("SKATE_MANUALLOG")) {
    v3 front = vadd(dpos,qv(dq,V(BOARD_AXLE_X,BOARD_WHEEL_R,0)));
    v3 rear = vadd(dpos,qv(dq,V(-BOARD_AXLE_X,BOARD_WHEEL_R,0)));
    fprintf(stderr,"manual-pose %.5f %.0f %.6f %.6f %.5f %.5f %.5f\n",t,target,
      front.y-BOARD_WHEEL_R,rear.y-BOARD_WHEEL_R,s->hx,p->pos[r->hips].y,
      r->foot_err);
  }
#endif
  if (getenv("SKATE_POSELOG")) { /* development: the knees as posed */
    v3 hl = cw_pose_model_position(p, r->ul_l), kl = cw_pose_model_position(p, r->ll_l), fl = cw_pose_model_position(p, r->f_l);
    v3 hr = cw_pose_model_position(p, r->ul_r), kr = cw_pose_model_position(p, r->ll_r), fr2 = cw_pose_model_position(p, r->f_r);
    float kal = cw_acos(clampf(vdot(vnorm(vsub(kl, hl)), vnorm(vsub(fl, kl))), -1, 1)), kar = cw_acos(clampf(vdot(vnorm(vsub(kr, hr)), vnorm(vsub(fr2, kr))), -1, 1));
    fprintf(stderr, "pose land %.2f impact %.2f airw %.2f st %d knee want %.2f got %.2f %.2f hips y %.3f (rest %.3f) ankles %.3f %.3f %.3f / %.3f %.3f %.3f thigh %.3f shin %.3f ankle_h %.3f\n", r->land_time, r->impact, s->air_w, k->st, s->knee, kal, kar,
            p->pos[r->hips].y, r->hip_rest.y, al.x, al.y, al.z, ar.x, ar.y, ar.z, r->thigh, r->shin, r->ankle_h);
    v3 cf = qv(qm(cw_pose_model_rotation(p, r->chest), qconj(p->rest_rot[r->chest])), V(0, 0, 1)), hf = qv(cw_pose_model_rotation(p, r->head), V(0, 0, 1)), pf = qv(cw_pose_model_rotation(p, r->hips), V(0, 0, 1));
    fprintf(stderr, "  facing (deg toward the nose from the toe side): hips %.0f chest %.0f head %.0f; rest hips rot %.2f %.2f %.2f %.2f\n", cw_atan2(pf.x, pf.z) * 57.3f, cw_atan2(cf.x, cf.z) * 57.3f, cw_atan2(hf.x, hf.z) * 57.3f, p->rest_rot[r->hips].x, p->rest_rot[r->hips].y, p->rest_rot[r->hips].z, p->rest_rot[r->hips].w);
  }

  /* ── a grab's hands: on the board where the grab is, the board pulled up to them ── */
#ifdef SKATE_AUTOPILOT
  v3 grip_target[2];
  int grips = 0;
#endif
  if (s->grab_w > 0.02f && s->grab >= 0 && r->ua_l >= 0 && r->ua_r >= 0) {
    static const struct { float x, z; int hand; } G[] = {
      { 0.385f, 0.0f, 0 },   /* nose: the front hand */
      { 0.385f, 0.04f, 0 },  /* nose, the other arm up */
      { -0.385f, 0.0f, 1 },  /* tail: the back hand behind */
      { 0.03f, -0.11f, 0 }, /* the heel edge between the feet: the front hand */
      { -0.03f, 0.11f, 1 }, /* the toe edge between the feet: the back hand */
      { 0.05f, 0.11f, 0 },  /* the front hand across to the toe edge */
      { 0.0f, -0.11f, 1 },  /* the heel edge, the back hand round the back leg; the front arm up */
      { 0.06f, 0.11f, 2 },  /* both hands, the toe edge */
      { -0.385f, 0.03f, 1 }, /* the tail, kicked out */
    };
    int g = s->grab < 9 ? s->grab : 8;
    cw_ik2_opts a = CW_IK2_OPTS_DEFAULT;
    a.use_pole = true;
    a.weight = clampf(s->grab_w * 1.2f, 0, 1);
    float H = r->hip_rest.y;
    for (int hnd = 0; hnd < 2; hnd++) {
      if (!(G[g].hand == hnd || G[g].hand == 2)) continue;
      float x = G[g].x + (G[g].hand == 2 ? (hnd ? -0.1f : 0.1f) : 0);
      float side = hnd ? -1 : 1;
      /* Place the knuckles just outside the maple, palm facing in. Derive
       * the wrist from the rider's hand length so the fingers can hook
       * underneath without burying the palm in the board. */
      float z = G[g].z;
      bool on_tip = fabsf(x) > .3f;
      float nz = on_tip ? z / BOARD_HALF_WIDTH : copysignf(1, z);
      float nx = on_tip ? copysignf(sqrtf(1 - nz*nz), x) : 0;
      if (on_tip) x = copysignf(BOARD_HALF_LENGTH-BOARD_HALF_WIDTH, x) + nx*BOARD_HALF_WIDTH;
      z = BOARD_HALF_WIDTH*nz;
      float yaw = cw_atan2(-side*nz, side*nx);
      t3_quat palm = qm(qax(V(0,1,0), yaw), qax(V(0,0,1), side*.43f));
      a.use_end_rotation = true;
      a.end_rotation = qm(bq, palm);
      v3 edge = V(x+.026f*nx, deck_top(x)+BOARD_CONCAVE*nz*nz+.013f, z+.026f*nz);
      v3 knuckle = r->knuckle[hnd] >= 0 ? p->rest_pos[r->knuckle[hnd]] : V(0,-.08f,0);
      v3 hpt = vadd(bpos, qv(bq, vsub(edge, qv(palm, knuckle))));
      hpt.y -= DECK_Y;
      float close = sstep(.58f,.96f,s->grab_w);
      rot(r,r->knuckle[hnd],0,0,-side*(.22f+.59f*close));
      rot(r,r->tip[hnd],0,0,-side*(.31f+1.07f*close));
      rot(r,r->thumb[hnd],.29f*close,side*(.24f+.37f*close),-side*(.23f+.53f*close));
      if (hnd == 0) a.pole = V(0.6f, H, 0.3f), cw_ik_two_bone(p, r->ua_l, r->la_l, r->h_l, hpt, &a);
      else a.pole = V(-0.6f, H, 0.3f), cw_ik_two_bone(p, r->ua_r, r->la_r, r->h_r, hpt, &a);
#ifdef SKATE_AUTOPILOT
      if (s->grab_w > .97f && getenv("SKATE_GRABLOG") && r->knuckle[hnd] >= 0) {
        grip_target[hnd] = edge;
        grips |= 1 << hnd;
      }
#endif
    }
  }
  if (r->goofy) rig_mirror(r);
#ifdef SKATE_AUTOPILOT
  if (flipping && getenv("SKATE_FLIPLOG")) {
    /* Sample the final pose after mirroring. Project both shoe ends
     * onto the deck normal and compare with the rotating board. */
    v3 normal = qv(r->deck_q,V(0,1,0));
    v3 axis = qv(qconj(r->board_q),normal);
    float high = vdot(vsub(r->board_p,r->deck_p),normal) + fmaxf(
      .405f*fabsf(axis.x) + .102f*fabsf(axis.z) + (axis.y > 0 ? .150f : .094f)*axis.y,
      BOARD_AXLE_X*fabsf(axis.x) + .102f*fabsf(axis.z) + BOARD_WHEEL_R*(axis.y+1));
    float sole[2], contact[2], slope[2], clearance[2];
    for (int i=0; i<2; i++) {
      bool right = (i!=0) != r->goofy;
      int bone = right ? r->f_r : r->f_l;
      t3_quat rel = qm(cw_pose_model_rotation(p,bone),qconj(right ? r->foot_rot_r : r->foot_rot_l));
      v3 pt = vadd(cw_pose_model_position(p,bone),qv(rel,V(0,-r->ankle_h,FOOT_C)));
      pt.y += DECK_Y;
      sole[i] = vdot(vsub(pt,r->deck_p),normal)-high;
      v3 local = qv(qconj(r->board_q),vsub(pt,r->board_p));
      contact[i] = local.y - deck_top(local.x);
      slope[i] = vdot(qv(rel,V(0,0,1)),normal);
      // Enclose the largest shoe with a 32 by 16 cm footprint.
      clearance[i] = sole[i]-.16f*fabsf(slope[i])-.08f*fabsf(vdot(qv(rel,V(1,0,0)),normal));
    }
    fprintf(stderr,"flip-gap %d %d %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n",k->flip,k->flip_t,
      FLIPS[k->flip].len,sole[0],sole[1],contact[0],contact[1],slope[0],slope[1],clearance[0],clearance[1]);
  }
  if (run && getenv("SKATE_RUNLOG")) for (int h = 0; h < 2; h++) {
    bool right = h != r->goofy;
    int foot = right ? r->f_r : r->f_l;
    t3_quat rel = qm(cw_pose_model_rotation(p,foot),qconj(right ? r->foot_rot_r : r->foot_rot_l));
    v3 ball = vadd(cw_pose_model_position(p,foot),qv(rel,V(0,-r->ankle_h,FOOT_C+.106f)));
    fprintf(stderr,"run-shoe %.4f %d %.6f %.6f %.6f\n",run_tick,h,
            vdot(origin,forward)+ball.x,ball.y+DECK_Y,ball.z);
  }
  for (int h = 0; h < 2; h++) {
    if (!(grips & (1 << h))) continue;
    v3 actual = cw_pose_model_position(p, r->knuckle[r->goofy ? 1-h : h]);
    actual.y += DECK_Y;
    v3 local = qv(qconj(r->board_q), vsub(actual,r->board_p));
    if (r->goofy) local.z = -local.z;
    v3 delta = vsub(local, grip_target[h]);
    fprintf(stderr,"grab-gap %d %d %d %.5f %.5f %.5f\n",s->grab,h,k->grab_t,delta.x,delta.y,delta.z);
  }
  if (getenv("SKATE_PUSHLOG")) {
    v3 hand = cw_pose_model_position(p,r->goofy ? r->h_l : r->h_r);
    v3 other = cw_pose_model_position(p,r->goofy ? r->h_r : r->h_l);
    v3 foot = cw_pose_model_position(p,r->goofy ? r->f_l : r->f_r);
    fprintf(stderr,"push-pose %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n",
            t,sp,k->push_t,s->push_w,foot.x,foot.y,foot.z,hand.x,other.x,r->push_err);
  }
  if (getenv("SKATE_BRAKELOG")) {
    int foot = r->goofy ? r->f_l : r->f_r;
    t3_quat rel = qm(cw_pose_model_rotation(p,foot),qconj(r->goofy ? r->foot_rot_l : r->foot_rot_r));
    v3 sole = vadd(cw_pose_model_position(p,foot),qv(rel,V(0,-r->ankle_h,FOOT_C)));
    fprintf(stderr,"brake-pose %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f\n",
            t,k->brake,s->brake_w,sole.x,sole.y+DECK_Y,sole.z,s->hx,r->foot_err);
  }
#endif
}

/* where the feet stand, measured on the posed skeleton against the board as drawn: each sole's middle (the ankle plus
   the foot's own turn) in the board's frame, and how far it is outside where a skater's feet go (the front foot over
   the front truck's bolts to the nose's kick, the back foot over the back bolts to the tail, across the deck's
   middle, on its top). The feet off the deck on purpose (a flip's flick, a push or foot brake) are left out.
   *which: 1 the front foot, 2 the back. */
float rig_foot_place(const rig *r, int *which) {
  *which = 0;
  if (!r->bound) return 0;
  const cw_pose *p = &r->pose;
  float worst = 0;
  for (int f = 0; f < 2; f++) {
    if (f == 0 && r->free_l > 0.02f) continue;
    if (f == 1 && (r->free_r > 0.02f || r->s.push_w + r->s.brake_w > 0.02f)) continue;
    bool left = (f == 0) != r->goofy; /* the front foot is the left one (goofy: the right) */
    int b = left ? r->f_l : r->f_r;
    t3_quat rest = left ? r->foot_rot_l : r->foot_rot_r, mr = cw_pose_model_rotation(p, b);
    t3_quat rel = qm(mr, qconj(rest));
    v3 ank = cw_pose_model_position(p, b);
    v3 sole = vsub(vadd(ank, vmul(qv(rel, V(0, 0, 1)), FOOT_C)), vmul(qv(rel, V(0, 1, 0)), r->ankle_h));
    sole.y += DECK_Y;
    v3 lb = qv(qconj(r->deck_q), vsub(sole, r->deck_p)); /* into the board's frame */
    float x0 = f ? -0.37f : 0.08f, x1 = f ? -0.13f : 0.32f;
    float out = fmaxf(fmaxf(x0 - lb.x, lb.x - x1), 0);
    out = fmaxf(out, fabsf(lb.z) - 0.08f);
    out = fmaxf(out, fabsf(lb.y - deck_top(lb.x)) - 0.03f);
    if (out > worst) worst = out, *which = f + 1;
  }
  return worst;
}
