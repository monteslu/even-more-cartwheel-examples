/* emberthrone: how the rules look. Each actor has a rig: its glTF instance (the geometry shared with every other of
 * its kind), an AnimationPlayer with the shared clip library, a FootPlacement3D that plants the feet on the slopes
 * and stairs it walks (the legs solved onto the physics ground, the pelvis dropped to the lower foot), its weapon
 * hung on the right hand bone, the tonic flask in the left while it drinks, a light that flares through a foe's
 * wind-up. The clip follows the rules' state each fixed tick (cross-faded, an attack's clip timed so its blow lands
 * on the rules' hit frame). The dead fall as ragdolls (cartwheel/ragdoll.h) on the world's own collision and lie
 * there; that is presentation only, the rules never read it. Rings on the ground warn of area blows and shockwaves
 * (they fade in and out). A blade leaves a ribbon through the arc where its blow is live (the rules' hit window), the
 * heroes' and the bosses'. A blow's hit-stop stops every clip with the world. A shield bearer carries its shield up in
 * front while it holds and drops it when it is knocked aside; a slinger's stones fly with a short streak; a marsh
 * lurker waits in a pool, head and shoulders above the water, and rises. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/anim.h"
#include "cartwheel/cloth.h"
#include "cartwheel/water.h"
#include "cartwheel/debug.h"
#include "cartwheel/foliage.h"
#include "cartwheel/ik.h"
#include "cartwheel/ragdoll.h"
#include "cartwheel/profile.h"
#include "cartwheel/render3d.h"
#include "cartwheel/resource.h"
#include "cartwheel/retarget.h"
#include "cartwheel/rim_light.h"
#include "cartwheel/scene_file.h"
#include "../common/coplanar.h"
#include "game.h"
#include "tale.h"

bool g_hide_hud;

typedef struct rig {
  bool made;
  int kind, region; /* region: the foe's colours (tint_outfit) */
  cw_node root, model, anim, tree, feet, light, flask, trail, shield, look[3], cape, swing[3];
  float court_pose;
  bool hair_on;      /* its springs (hair, beard: view.c SWING) running (near the camera) */
  int role;
  t3_object *inst;
  /* the bones read every tick (the director's subjects, the weapon in hand), looked up once when the rig is made
   * (rig_bones), and each hand's and the head's joints below the chest, top down (view_subject) */
  t3_object *b_head, *b_chest, *b_hand_l, *b_hand_r, *b_maul, *b_flask;
  t3_object *foot[2];
  t3_object *b_path[3][8];
  int b_npath[3];
  const char *clip;
  int clip_tick;     /* the tick the current clip started */
  int last_state, last_atk, last_st_t;
  cw_pose pose;
  bool bound;
  cw_ragdoll *rd;
  int rd_t;
  float rd_yaw;
  bool still;        /* the dead, settled: the pose is kept and nothing more runs */
  int shadow;        /* casting the sun's shadow now (-1 unknown) */
  bool fresh;        /* made this tick: placed at once where its actor stands */
  int act;           /* the action playing over the locomotion (ACT index), -1 none */
  float free_run, look_lead;
  cw_blend_id gait;  /* restart the player's legs independently of actions */
  float lean_s, lean_f, last_speed, last_yaw, look_w, armed, guard, carry, bx, by, bs, feet_w; /* bx, by, bs: the blend space's place, eased */ /* smoothed leans, the last tick's speed and facing, the look's weight */
  t3_vec3 cape_at;   /* where the cape's top edge hangs (model frame, the figure at rest) */
  t3_vec3 last_pos;  /* the last tick's place (a jump re-hangs the cape) */
  t3_vec3 look_at;   /* the point the look turns to (glides between faces) */
  bool adv_due;      /* the tree advances by adv_dt at the end of this tick's view_fixed (anim_advance) */
  float adv_dt;
  bool root_due;     /* and the root is placed there, at root_at turned root_yaw */
  t3_vec3 root_at;
  float root_yaw;
  t3_vec3 drawn_at;  /* where the root stands now (placed by anim_advance): what the recorders measure against */
  float drawn_yaw;
  bool sleeping;
  int pivot_ticks;
  bool pivot_left;
  float pivot_yaw;
  t3_vec3 pivot_at;
  float pivot_dx, pivot_dz;
  float gv[5];       /* ground speed of walk, run, back, strafe left, strafe right (m/s, from the clips' planted feet) */
} rig;
static rig RIG[MAXA];
static void tree_make(rig *r, int kind);
static int act_index(const char *c);
static t3_vec3 (*mrec_cape_fn)(int actor, const cw_pose *p, int chest, bool *ok);
static float LEAN_FORCE[2];
static void cmd_framing(int argc, const char **argv, cw_reply *rp);
/* each kind's clips and their lengths (seconds), read from its model's library: an action is timed by its clip's own length */
#define MAXCLIPS 48
static struct { int n; char name[MAXCLIPS][16]; float len[MAXCLIPS]; } CLIPS[K_KINDS];
static float clip_len(int kind, const char *c) {
  for (int k = 0; k < CLIPS[kind].n; k++) if (!strcmp(CLIPS[kind].name[k], c)) return CLIPS[kind].len[k];
  return 1;
}
static cw_node V_water, V_world, V_figures[RG_COUNT], V_ring[8], V_shock[4], V_stone[MAXSTONE], V_stone_trail[MAXSTONE];
static t3_material *RING_MAT[8], *SHOCK_MAT[4];
static t3_mesh *SHIELD_MESH, *STONE_MESH;
static cw_res RES_KIND[K_KINDS], RES_WEAP[8], RES_FLASK;
static view_stats VST;
static int rag_live;
view_stats view_get_stats(void) { return VST; }

static const cw_ragdoll_part PARTS[] = {
  { .bone = "Hips", .tip = "Spine", .radius = 0.14f, .density_scale = 1.2f },
  { .bone = "Spine", .tip = "Chest", .radius = 0.13f, .joint = CW_RAGDOLL_BALL, .swing = 0.45f, .lower = -0.35f, .upper = 0.35f },
  { .bone = "Chest", .tip = "Neck", .radius = 0.15f, .joint = CW_RAGDOLL_BALL, .swing = 0.35f, .lower = -0.3f, .upper = 0.3f },
  { .bone = "Head", .tip_offset = { 0, 0.2f, 0.02f }, .radius = 0.09f, .joint = CW_RAGDOLL_BALL, .swing = 0.75f, .lower = -0.7f, .upper = 0.7f },
  { .bone = "UpperArmL", .tip = "LowerArmL", .radius = 0.055f, .joint = CW_RAGDOLL_BALL, .swing = 1.7f, .lower = -0.7f, .upper = 0.7f },
  { .bone = "LowerArmL", .tip = "HandL", .radius = 0.048f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -2.4f, .upper = 0.05f },
  { .bone = "UpperArmR", .tip = "LowerArmR", .radius = 0.055f, .joint = CW_RAGDOLL_BALL, .swing = 1.7f, .lower = -0.7f, .upper = 0.7f },
  { .bone = "LowerArmR", .tip = "HandR", .radius = 0.048f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -2.4f, .upper = 0.05f },
  { .bone = "UpperLegL", .tip = "LowerLegL", .radius = 0.085f, .joint = CW_RAGDOLL_BALL, .swing = 1.25f, .lower = -0.45f, .upper = 0.45f },
  { .bone = "LowerLegL", .tip = "FootL", .radius = 0.065f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -0.05f, .upper = 2.4f },
  { .bone = "FootL", .tip_offset = { 0, -0.06f, 0.15f }, .radius = 0.045f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -0.6f, .upper = 0.7f },
  { .bone = "UpperLegR", .tip = "LowerLegR", .radius = 0.085f, .joint = CW_RAGDOLL_BALL, .swing = 1.25f, .lower = -0.45f, .upper = 0.45f },
  { .bone = "LowerLegR", .tip = "FootR", .radius = 0.065f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -0.05f, .upper = 2.4f },
  { .bone = "FootR", .tip_offset = { 0, -0.06f, 0.15f }, .radius = 0.045f, .joint = CW_RAGDOLL_HINGE, .axis = { 1, 0, 0 }, .lower = -0.6f, .upper = 0.7f },
};
#define NPARTS ((int)(sizeof PARTS / sizeof *PARTS))
#define RAG_MAX 8

/* the scale each model was generated at (tools/chars/make-characters.mjs SPECS scale): ragdoll radii follow it */
static const float GEN_SCALE[K_KINDS] = { 1.02f, 1.06f, 1.0f, 1.3f, 1.08f, 1.75f, 1.5f, 1.95f };
/* the ankle above the sole at that scale's 1 (tools/chars/out/real/<name>.json, ankle: the boots' soles on the ground):
 * the feet sit on the ground */
static const float ANKLE[K_KINDS] = { 0.078f, 0.087f, 0.086f, 0.087f, 0.088f, 0.087f, 0.080f, 0.087f };

static void shadows(t3_object *o) {
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) o->cast_shadow = !(o->name && !strncmp(o->name, "Hair", 4)), o->receive_shadow = true;
  for (int i = 0; i < o->child_count; i++) shadows(o->children[i]);
}
/* every double-sided material of a figure: the side it casts the sun's shadow with (-1: its own, both) */
static int cloth_shadow_side(t3_object *o, int v) {
  int n = 0;
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *mat = m->materials[k];
      if (!mat || mat->side != T3_DOUBLE_SIDE) continue;
      mat->shadow_side = v;
      mat->version++;
      n++;
    }
  }
  for (int i = 0; i < o->child_count; i++) n += cloth_shadow_side(o->children[i], v);
  return n;
}
/* Debug replay of the skirt with pronounced relief. Only the named
 * material changes, even on a mesh shared with the rest of the outfit. */
static int robe_relief(t3_object *o, float scale) {
  int n = 0;
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *mat = m->materials[k];
      if (!mat || !mat->name || strcmp(mat->name, "robe_robe")) continue;
      mat->normal_scale = (t3_vec2){ scale, scale };
      mat->version++;
      n++;
    }
  }
  for (int i = 0; i < o->child_count; i++) n += robe_relief(o->children[i], scale);
  return n;
}
static void cast_shadows(t3_object *o, bool on) {
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) o->cast_shadow = on && !(o->name && !strncmp(o->name, "Hair", 4));
  for (int i = 0; i < o->child_count; i++) cast_shadows(o->children[i], on);
}
/* the foes wear their region's colours: the painted outfit tinted (one material per kind and region, cloned from the
 * file's), so a raider of the marsh is not a raider of the canyon */
static const t3_color REGION_TINT[RG_COUNT] = {
  [RG_MEADOW] = { 1.0f, 1.0f, 1.0f }, [RG_CANYON] = { 1.18f, 0.92f, 0.68f }, [RG_MARSH] = { 0.7f, 1.0f, 1.08f },
  [RG_KEEP] = { 1.22f, 0.72f, 0.66f }, [RG_HEIGHTS] = { 0.84f, 0.96f, 1.2f }, [RG_UNDER] = { 1.08f, 0.9f, 0.74f },
  [RG_SPIRE] = { 0.96f, 1.06f, 0.88f }, [RG_WOOD] = { 0.9f, 0.82f, 1.18f },
};
static t3_material *TINTED[K_KINDS][RG_COUNT];
static void tint_outfit(t3_object *o, int kind, int region) {
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *mat = m->materials[k];
      if (!mat || !mat->name || strcmp(mat->name, "outfit_outfit")) continue;
      t3_material **t = &TINTED[kind][region];
      if (!*t) {
        *t = t3_material_clone(mat);
        t3_color c = REGION_TINT[region];
        if (kind == K_RAIDER) c.r *= 1.55f, c.g *= 1.63f, c.b *= 1.57f;
        (*t)->color = (t3_color){ mat->color.r * c.r, mat->color.g * c.g, mat->color.b * c.b };
      }
      t3_retain(*t);
      t3_release(m->materials[k]);
      m->materials[k] = *t;
    }
  }
  for (int i = 0; i < o->child_count; i++) tint_outfit(o->children[i], kind, region);
}
/* a thin rim of light round each figure (cartwheel/rim_light.h, on every preset): it separates them from busy ground
 * at play distance and fades at arm's length; warm on the heroes, a cold edge on the foes, the bosses' their own
 * colour. Per material: the file's materials are shared by every instance of a kind (and the foes' tinted clones),
 * so each gets its rim once. */
static void rim(t3_object *o, int kind) {
  /* Animated heads and hands can leave their bind-pose bounds
   * in a portrait. The rig already has a distance visibility check. */
  if ((kind == K_EMBER || kind == K_TIDE) && o->type == T3_SKINNED_MESH) o->frustum_culled = false;
  static const t3_color C[K_KINDS] = { { 1, 0.82f, 0.55f }, { 1, 0.82f, 0.55f }, { 0.75f, 0.85f, 1 }, { 0.75f, 0.85f, 1 }, { 0.75f, 0.85f, 1 },
                                       { 0.6f, 0.85f, 0.45f }, { 0.75f, 0.6f, 1 }, { 1, 0.55f, 0.25f } };
  if (o->type == T3_MESH || o->type == T3_SKINNED_MESH) {
    t3_mesh *m = (t3_mesh *)o;
    for (int k = 0; k < m->material_count; k++) {
      t3_material *mat = m->materials[k];
      if (!mat || cw_rim_light_get(mat, NULL)) continue;
      if (mat->name && !strncmp(mat->name, "eye", 3)) {
        if (kind == K_WAYFARER) {
          mat->color = (t3_color){ .36f, .30f, .285f };
          mat->clearcoat = .36f;
        }
        continue;
      }
      /* Leave headroom in the sunlit skin texture across the brow and cheeks. */
      if (kind == K_WAYFARER && mat->name && !strcmp(mat->name, "skin_skin")) {
        mat->color = (t3_color){ .495f, .413f, .375f };
      }
      /* The Tidecaller's silver hair and skin sit in the open court's
       * reflected skylight. Preserve the face against the pale arch. */
      if (kind == K_TIDE && mat->name) {
        if (!strcmp(mat->name, "skin_skin")) mat->color = (t3_color){ .34f, .25f, .18f };
        if (!strcmp(mat->name, "hair_hair")) mat->color = (t3_color){ .16f, .21f, .24f };
        /* The cool court lighting pushes the violet atlas toward blue.
         * Keep the weave in the dark sleeves and the folds below the belt. */
        if (!strcmp(mat->name, "robe_robe")) mat->color = (t3_color){ 1.36f, 1.74f, .29f };
        if (!strcmp(mat->name, "outfit_outfit")) {
          mat->color = (t3_color){ 1.8f, 2.15f, .49f };
          mat->normal_scale = (t3_vec2){ .28f, .28f };
        }
      }
      /* Broad plate catches the entire sky. Keep separation between the
       * embossed border and the crown even at noon, once per shared material. */
      if (mat->name && !strcmp(mat->name, "metal_metal")) {
        mat->color = kind == K_EMBER ? (t3_color){ .36f, .258f, .18f } : (t3_color){ .44f, .47f, .52f };
        mat->metalness = .68f;
        mat->roughness = 1.23f;
      }
      cw_rim_light_desc d = cw_rim_light_default();
      d.color = C[kind], d.strength = kind <= K_WARDEN ? 0.32f : kind >= K_THORN ? 0.28f : 0.25f, d.power = 4.1f, d.near = 3, d.far = 12, d.close = 0.55f; /* (half on at the play camera's 4 m: the rim reads round the hero too) */
      /* The clothing atlas carries baked creases. Leave room for the
       * moving sky light and screen-space occlusion on top of them. */
      if (kind <= K_WARDEN && mat->name) {
        if (kind == K_WAYFARER && !strcmp(mat->name, "skin_skin")) d.strength = .105f;
        if (kind == K_WAYFARER && !strcmp(mat->name, "hair_hair")) {
          mat->color = (t3_color){ .77f, .81f, .84f };
          d.strength = .15f;
        }
        bool leather = !strncmp(mat->name, "leather_", 8);
        bool cloth = !strcmp(mat->name, "outfit_outfit");
        if (kind == K_WAYFARER && cloth) mat->color = (t3_color){ .62f, .61f, .72f };
        if (leather || cloth) {
          mat->ao_map_intensity = .52f;
          mat->normal_scale = (t3_vec2){ .67f, .67f };
          d.color = (t3_color){ .62f, .77f, 1 };
          d.strength = leather ? .085f : .125f;
          d.power = 1.65f;
          d.close = .74f;
          if (kind == K_WAYFARER && !strcmp(mat->name, "leather_leather"))
            mat->color = (t3_color){ .63f, .52f, .41f };
        }
      }
      if (kind == K_RAIDER && mat->name && !strcmp(mat->name, "outfit_outfit")) {
        mat->normal_scale = (t3_vec2){ .6f, .6f };
        d.strength = .029f;
      }
      /* The bright character rim caught the inside faces at the wrist
       * and belt. Keep the leather grain visible against the tunic. */
      if (kind == K_RAIDER && mat->name && !strncmp(mat->name, "leather_", 8)) {
        d.strength = .025f;
        if (!strcmp(mat->name, "leather_leather")) {
          mat->color = (t3_color){ 2.1f, 1.82f, 1.48f };
          mat->normal_scale = (t3_vec2){ .45f, .45f };
          mat->roughness = 1.5f;
        }
      }
      cw_rim_light_apply(mat, &d);
    }
  }
  for (int i = 0; i < o->child_count; i++) rim(o->children[i], kind);
}
static t3_object *weapon_obj(const char *name) {
  static const char *const W[] = { "sword", "maul", "cleaver", "spear", "bigaxe" };
  for (int k = 0; k < 5; k++)
    if (!strcmp(W[k], name)) {
      if (!RES_WEAP[k].id) {
        char p[48];
        snprintf(p, sizeof p, "models/%s.glb", W[k]);
        RES_WEAP[k] = cw_res_load(p, CW_RES_GLTF);
      }
      t3_object *o = cw_gltf_instantiate(RES_WEAP[k]);
      if (o) {
        if (k == 1) t3_object_set_scale(o, 0.73f, 0.73f, 0.93f);
        shadows(o);
      }
      return o;
    }
  return NULL;
}

/* capes: cloth (cartwheel/cloth.h, a Cloth3D pinned along its top edge to the chest bone) that swings with the
 * body and settles when it stops, kept near the back it hangs on (skin_distance) so it never goes through the legs.
 * Matte wool: no sheen to speak of. Sizes in the figure's own metres (the kind's scale applied). */
static const struct { bool on; float w, h, back; t3_color c; } CAPE[K_KINDS] = {
  /* (the heroes wear none: the lock-on camera sits at their shoulder, where a cape would fill the view) */
  [K_EMBER] = { true, 0.35f, 0.81f, 0.225f, { 0.155f, 0.009f, 0.015f } },
};
static void cape_free(rig *r) {
  if (r->cape.id && cw_node_valid(r->cape)) cw_node_free(r->cape);
  r->cape = (cw_node){ 0 };
}
static bool CAPE_TEST; /* "motion cape 1": the first player wears the Ember King's cape, for tests/emberthrone-motion.mjs (the King never
                        * stands still in a fight, so his cape's settle is measured on the player's scripted stops) */
static void cape_make(rig *r) {
  const bool test = CAPE_TEST && r == &RIG[0];
  const int kind = r->kind, spec = test ? K_EMBER : kind;
  if (!CAPE[spec].on || r->cape.id) return;
  float g = GEN_SCALE[kind], w = CAPE[spec].w * g;
  r->cape = cw_node_new("Cloth3D", "Cape");
  cw_node_add_child(r->root, r->cape);
  cw_node3d_set_position(r->cape, (t3_vec3){ -w / 2, (r->cape_at.y - .18f) * g, (r->cape_at.z - CAPE[spec].back) * g });
  cw_node_set(r->cape, "width", cw_val_float(w));
  cw_node_set(r->cape, "height", cw_val_float(CAPE[spec].h * g));
  cw_node_set(r->cape, "columns", cw_val_int(8));
  cw_node_set(r->cape, "rows", cw_val_int(12));
  cw_node_set(r->cape, "attach_to", cw_val_string("../Model"));
  cw_node_set(r->cape, "bone", cw_val_string("Chest"));
  cw_node_set(r->cape, "skin_distance", cw_val_float(0.24f * g));
  cw_node_set(r->cape, "wind", cw_val_vec3(1.2f, 0.14f, -0.65f));
  cw_node_set(r->cape, "turbulence", cw_val_float(0.55f));
  cw_node_set(r->cape, "mass", cw_val_float(0.8f * g));
  cw_node_set(r->cape, "bend_compliance", cw_val_float(0.04f));
  cw_node_set(r->cape, "damping", cw_val_float(2.5f));
  cw_node_set(r->cape, "thickness", cw_val_float(0.02f));
  cw_node_set(r->cape, "collision_mask", cw_val_int(0));
  cw_node_set(r->cape, "quality_scaled", cw_val_bool(true));
  cw_node_set(r->cape, "color", cw_val_color(CAPE[spec].c.r, CAPE[spec].c.g, CAPE[spec].c.b, 1));
  cw_node_set(r->cape, "roughness", cw_val_float(0.95f));
  cw_node_set(r->cape, "sheen", cw_val_float(0.15f));
}
/* the recorder's cape point: the middle of the cape's hem, in the chest's frame */
static t3_vec3 cape_point(int i, const cw_pose *p, int chest, bool *ok) {
  rig *r = &RIG[i];
  *ok = false;
  if (!r->cape.id || chest < 0) return (t3_vec3){ 0 };
  cw_cloth c = cw_cloth3d_get(r->cape);
  int n = 0;
  const t3_vec3 *x = c.id ? cw_cloth_positions(c, &n) : NULL;
  if (!x || n < 13 * 9) return (t3_vec3){ 0 };
  t3_vec3 w = x[4 + 12 * 9];
  const actor *a = &S.a[i];
  float dx = w.x - r->drawn_at.x, dy = w.y - r->drawn_at.y, dz = w.z - r->drawn_at.z, cy = cw_cos(-r->drawn_yaw), sy = cw_sin(-r->drawn_yaw);
  t3_vec3 m = { dx * cy + dz * sy, dy, -dx * sy + dz * cy }; /* the model frame (yaw only) */
  t3_vec3 o = cw_pose_model_position(p, chest);
  t3_quat q = cw_pose_model_rotation(p, chest);
  t3_vec3 d = { m.x - o.x, m.y - o.y, m.z - o.z };
  /* by the inverse of the chest's turn */
  t3_quat iq = { -q.x, -q.y, -q.z, q.w };
  float tx = 2 * (iq.y * d.z - iq.z * d.y), ty = 2 * (iq.z * d.x - iq.x * d.z), tz = 2 * (iq.x * d.y - iq.y * d.x);
  *ok = true;
  return (t3_vec3){ d.x + iq.w * tx + (iq.y * tz - iq.z * ty), d.y + iq.w * ty + (iq.z * tx - iq.x * tz), d.z + iq.w * tz + (iq.x * ty - iq.y * tx) };
}


/* hair, beards and coats on spring bones (cartwheel/ik.h SpringBone3D). The long hair (the lancers', the Tidecaller's), the
 * wayfarer's two locks and the warden's and the Ember King's beards hang on bone chains
 * (tools/chars/blender/build_chars.py swing_chains: down the middle of the part's own shell, the part weighted along
 * them) that lag behind the head on a turn, a start or a stop, sway and settle back to the pose the clips give them.
 * Each group is one SpringBone3D after the look (modifiers run in child order), kept out of the body by capsules on its
 * bones (SWING_SHAPE: the skull, the jaw, the neck and the tops of the shoulders for the hair, the neck for a beard; the
 * figures' own skin measured on the MakeHuman heads, whose head joint sits at the mouth's height, scaled with each figure). The springs run on the figures near the camera; a
 * far one's hang as animated (a spring that comes back on starts from the animated pose: no whip). The lancers' coats
 * are garments: five chains of three bones round the coat's sides and back, from a seam at the waist clear of the
 * thighs, linked across into one cloth (cartwheel's skirt mode, OPEN) that a stride spreads (it stretches up to twice
 * its length across) and the legs and feet stay inside. The Tidecaller's robe is one too, to the floor and open down the
 * front: seven chains of four bones (OPEN), five round its sides and back and
 * one down each front panel (tools/chars/robe-front.mjs: the panels once rode the thighs as stiff boards); a stride
 * steps out through the opening and a raised knee lifts the front panel, which falls from it (DESIGN.md). */
enum { HS_SKULL, HS_JAW, HS_NECK, HS_SHOULDERS, HS_THIGH_L, HS_THIGH_R, HS_SHIN_L, HS_SHIN_R, HS_FOOT_L, HS_FOOT_R, HS_N };
#define HSB(k) (1u << (k))
#define SWING_MAXG 3
#define SWING_MAXC 16
typedef struct { const char *node; int n, bones; const char *chain[8]; float stiffness, damping, gravity, radius; unsigned shapes; const char *skirt; } swing_def; /* skirt: RING (a robe), OPEN (a coat), NULL (chains) */
#define HAIR_SHAPES (HSB(HS_SKULL) | HSB(HS_JAW) | HSB(HS_NECK) | HSB(HS_SHOULDERS))
#define LEG_SHAPES (HSB(HS_THIGH_L) | HSB(HS_THIGH_R) | HSB(HS_SHIN_L) | HSB(HS_SHIN_R) | HSB(HS_FOOT_L) | HSB(HS_FOOT_R))
#define LONG_HAIR { "Hair", 5, 3, { "HairBack", "HairBackL", "HairBackR", "HairSideL", "HairSideR" }, 1500, 25, 2.0f, 0.012f, HAIR_SHAPES }
#define BEARD { "Beard", 1, 2, { "Beard" }, 1800, 25, 1.0f, 0.006f, HSB(HS_NECK) }
static const swing_def SWING[K_KINDS][SWING_MAXG] = {
  [K_WAYFARER] = { { "Hair", 2, 2, { "HairLockL", "HairLockR" }, 1500, 25, 1.0f, 0.008f, HAIR_SHAPES } },
  [K_WARDEN] = { BEARD },
  /* The shorter coat needs drag to stop it wrapping around a knee on
   * reversal. The full skirt needs more clearance and a stronger return
   * to bring the long rear panels down when a raised foot lands. */
  [K_LANCER] = { LONG_HAIR, { "Coat", 5, 3, { "CoatL", "CoatBL", "CoatB", "CoatBR", "CoatR" }, 330, 27, 3.0f, 0.04f, LEG_SHAPES, "OPEN" } },
  [K_TIDE] = { LONG_HAIR, { "Robe", 7, 4, { "RobeFL", "RobeL", "RobeBL", "RobeB", "RobeBR", "RobeR", "RobeFR" }, 1050, 15, 12.0f, 0.075f, LEG_SHAPES, "OPEN" } },
  [K_EMBER] = { BEARD },
};
/* the body the parts stay out of, in the figure's own metres before its kind's scale: a capsule from a to b round the
 * named bone, along the model's axes at rest (y up, z forward). The neck runs from its joint to the head's, a thigh from
 * a little below the hip to the knee, a shin to the ankle, a foot from the ankle to the toes (a little fatter than the
 * mesh: a robe's surface keeps out of them, the feet below its hem too); the shoulders' ends are the upper arms' joints drawn a quarter in, the capsule's top at the tops of the shoulders. The
 * springs and the recorder use the same shapes. */
static const struct { const char *name, *bone, *to; t3_vec3 a, b; float r; } SWING_SHAPE[HS_N] = {
  [HS_SKULL] = { "Skull", "Head", NULL, { 0, 0.05f, -0.005f }, { 0, 0.05f, 0.025f }, 0.078f },
  [HS_JAW] = { "Jaw", "Head", NULL, { 0, -0.03f, 0 }, { 0, -0.03f, 0.05f }, 0.045f },
  [HS_NECK] = { "Neck", "Neck", "Head", { 0, 0, 0 }, { 0, 0, 0 }, 0.05f },
  [HS_SHOULDERS] = { "Shoulders", "Chest", NULL, { 0, 0, 0 }, { 0, 0, 0 }, 0.045f },
  [HS_THIGH_L] = { "ThighL", "UpperLegL", "LowerLegL", { 0, -0.06f, 0 }, { 0, 0, 0 }, 0.085f },
  [HS_THIGH_R] = { "ThighR", "UpperLegR", "LowerLegR", { 0, -0.06f, 0 }, { 0, 0, 0 }, 0.085f },
  [HS_SHIN_L] = { "ShinL", "LowerLegL", "FootL", { 0, -0.02f, 0 }, { 0, 0, 0 }, 0.07f },
  [HS_SHIN_R] = { "ShinR", "LowerLegR", "FootR", { 0, -0.02f, 0 }, { 0, 0, 0 }, 0.07f },
  [HS_FOOT_L] = { "FootL", "FootL", "ToesL", { 0, -0.01f, -0.02f }, { 0, 0, 0 }, 0.05f },
  [HS_FOOT_R] = { "FootR", "FootR", "ToesR", { 0, -0.01f, -0.02f }, { 0, 0, 0 }, 0.05f },
};
static int HAIR_WEAR = -1;      /* "hair wear <kind>": the first player wears that kind's figure (the long hair on the pad script) */
static bool HAIR_OFF;           /* "hair springs 0": the old rig, every part carried by its bone as it hangs (a control) */
static int HAIR_COLLIDE = 1;    /* "hair collide 0": the springs go through the body (a control) */
static float HAIR_DAMP = -1;    /* "hair damping <1/s>": every chain's drag (-1: each group's own) */
static bool HAIR_SKIRT = true; /* "hair skirt 0": a robe's and a coat's chains on their own, not linked into one cloth (a control) */
static bool HAIR_SOFT;          /* "hair soft 1": every chain slack and undamped (stiffness 30, no drag: a control that never settles) */

static struct { bool ok; t3_vec3 a[HS_N], b[HS_N]; float r[HS_N]; } SWING_GEO[K_KINDS]; /* the shapes as made, model metres */
static int swing_chains(int kind) { int n = 0; for (int g = 0; g < SWING_MAXG && SWING[kind][g].node; g++) n += SWING[kind][g].n; return n; }
/* a group's settings onto its SpringBone3D and its chains (at the make and on every switch) */
static void swing_settings(cw_node sb, const swing_def *h) {
  const bool gar = h->skirt != NULL;
  cw_node_set(sb, "collisions", cw_val_bool(HAIR_COLLIDE != 0));
  for (int c = 0; c < cw_node_child_count(sb); c++) {
    cw_node ch = cw_node_child(sb, c);
    if (!cw_node_type_is(cw_node_get_type(ch), "SpringBoneChain3D")) continue;
    cw_node_set(ch, "stiffness", cw_val_float(HAIR_SOFT ? 30 : h->stiffness));
    cw_node_set(ch, "damping", cw_val_float(HAIR_SOFT ? 0 : HAIR_DAMP >= 0 ? HAIR_DAMP : h->damping));
    cw_node_set(ch, "gravity_strength", cw_val_float(h->gravity));
  }
  if (gar) { /* a garment: its chains linked across into one cloth (cartwheel/ik.h skirt mode), stretching to let a stride through */
    cw_node_set(sb, "skirt", cw_val_enum(HAIR_SKIRT ? h->skirt : "OFF"));
    cw_node_set(sb, "skirt_stretch", cw_val_float(1.0f));
    /* eight passes a tick, not the default four: on cartwheel-engine 0.78 the coat's left panel came 70 mm into the
     * right thigh on the turn about with four (tests/emberthrone-hair.mjs), 1.4 mm with eight */
    cw_node_set(sb, "skirt_iterations", cw_val_int(8));
  }
}
static void hair_make(rig *r, int kind) {
  if (!SWING[kind][0].node || r->swing[0].id) return;
  const float g = GEN_SCALE[kind];
  cw_pose pz = { 0 };
  if (!cw_pose_bind(&pz, r->inst)) return;
  cw_pose_update_model(&pz);
  bool ok = true;
  for (int k = 0; k < HS_N && ok; k++) ok = cw_pose_find(&pz, SWING_SHAPE[k].bone) >= 0 && (!SWING_SHAPE[k].to || cw_pose_find(&pz, SWING_SHAPE[k].to) >= 0);
  for (int gi = 0; gi < SWING_MAXG && SWING[kind][gi].node && ok; gi++)
    for (int c = 0; c < SWING[kind][gi].n && ok; c++) {
      char nm[24];
      snprintf(nm, sizeof nm, "%s_end", SWING[kind][gi].chain[c]);
      ok = cw_pose_find(&pz, nm) >= 0; /* (an older figure without its chains: no springs) */
    }
  if (!ok) { cw_pose_free(&pz); return; }
  if (!SWING_GEO[kind].ok) {
    t3_vec3 chest = cw_pose_model_position(&pz, cw_pose_find(&pz, "Chest")), arm = cw_pose_model_position(&pz, cw_pose_find(&pz, "UpperArmL"));
    for (int k = 0; k < HS_N; k++) {
      t3_vec3 a = { SWING_SHAPE[k].a.x * g, SWING_SHAPE[k].a.y * g, SWING_SHAPE[k].a.z * g }, b = { SWING_SHAPE[k].b.x * g, SWING_SHAPE[k].b.y * g, SWING_SHAPE[k].b.z * g };
      if (SWING_SHAPE[k].to) { /* from the bone's joint to the next one's */
        t3_vec3 p0 = cw_pose_model_position(&pz, cw_pose_find(&pz, SWING_SHAPE[k].bone)), p1 = cw_pose_model_position(&pz, cw_pose_find(&pz, SWING_SHAPE[k].to));
        b = (t3_vec3){ p1.x - p0.x, p1.y - p0.y, p1.z - p0.z };
      }
      if (k == HS_SHOULDERS) {
        float x = 0.75f * arm.x, y = arm.y - 0.005f * g - chest.y, z = arm.z - chest.z - 0.01f * g;
        a = (t3_vec3){ x, y, z }, b = (t3_vec3){ -x, y, z };
      }
      float rr = SWING_SHAPE[k].r;
      /* the Tidecaller's outfit is fuller in the leg than the others' (its thighs and boot tops reach 3 to 5 cm past the
       * shared capsules): her robe keeps out of bigger ones. Not the outfit's full size (12 cm): her robe's side chains
       * then rest on a knee raised on a stair and shake with it at a stand (tests/emberthrone-hair.mjs rest) */
      static const float TIDE_LEG[3] = { 0.10f, 0.10f, 0.07f };
      if (k >= HS_THIGH_L && kind == K_TIDE) rr = TIDE_LEG[(k - HS_THIGH_L) / 2];
      SWING_GEO[kind].a[k] = a, SWING_GEO[kind].b[k] = b, SWING_GEO[kind].r[k] = rr * g;
    }
    SWING_GEO[kind].ok = true;
  }
  cw_pose_free(&pz);
  for (int gi = 0; gi < SWING_MAXG && SWING[kind][gi].node; gi++) {
    const swing_def *h = &SWING[kind][gi];
    cw_node sb = r->swing[gi] = cw_node_new("SpringBone3D", h->node);
    cw_node_add_child(r->model, sb); /* (after the feet and the look: modifiers run in child order) */
    for (int c = 0; c < h->n; c++) {
      char a[24], b[24];
      snprintf(a, sizeof a, "%s0", h->chain[c]);
      snprintf(b, sizeof b, "%s%d", h->chain[c], h->bones - 1);
      cw_node n = cw_node_new("SpringBoneChain3D", h->chain[c]);
      cw_node_add_child(sb, n);
      cw_node_set(n, "root_bone", cw_val_string(a));
      cw_node_set(n, "end_bone", cw_val_string(b));
      cw_node_set(n, "radius", cw_val_float(h->radius)); /* (absolute: a big figure's hair is no thicker) */
    }
    for (int k = 0; k < HS_N; k++) {
      if (!(h->shapes & HSB(k))) continue;
      t3_vec3 a = SWING_GEO[kind].a[k], b = SWING_GEO[kind].b[k];
      cw_node n = cw_node_new("SpringBoneCollision3D", SWING_SHAPE[k].name);
      cw_node_add_child(sb, n);
      cw_node_set(n, "bone", cw_val_string(SWING_SHAPE[k].bone));
      cw_node_set(n, "shape", cw_val_enum("CAPSULE"));
      cw_node_set(n, "radius", cw_val_float(SWING_GEO[kind].r[k]));
      cw_node_set(n, "offset", cw_val_vec3(a.x, a.y, a.z));
      cw_node_set(n, "tail", cw_val_vec3(b.x, b.y, b.z));
    }
    swing_settings(sb, h);
  }
  r->hair_on = true;
}

/* ADV_PROBE_BONES_OLD=1 (a perf probe and a control): the bones looked up by name and their whole subtrees walked each
 * tick, as before (read once, after the first frame: a cart host delivers the env request by then) */
static int bones_old = -1;
bool view_bones_old(void) {
  if (bones_old < 0 && cw_frame_index() > 0) bones_old = cw_test_env("ADV_PROBE_BONES_OLD") != NULL;
  return bones_old > 0;
}
/* the bones a tick reads, once: a lookup by name searches the whole figure (a hundred objects and more) */
static void rig_bones(rig *r) {
  t3_object *in = r->inst;
  r->foot[0] = t3_object_get_by_name(in, "FootL"), r->foot[1] = t3_object_get_by_name(in, "FootR");
  r->b_head = t3_object_get_by_name(in, "Head"), r->b_chest = t3_object_get_by_name(in, "Chest");
  r->b_hand_l = t3_object_get_by_name(in, "HandL"), r->b_hand_r = t3_object_get_by_name(in, "HandR");
  r->b_maul = t3_object_get_by_name(in, "Maul"), r->b_flask = t3_object_get_by_name(in, "Flask");
  t3_object *to[3] = { r->b_head, r->b_hand_l, r->b_hand_r };
  for (int k = 0; k < 3; k++) { /* (none when it is not below the chest: then its whole chain is walked) */
    int n = 0;
    t3_object *o = to[k];
    while (o && o != r->b_chest && n < 8) r->b_path[k][n++] = o, o = o->parent;
    r->b_npath[k] = o && o == r->b_chest ? n : 0;
  }
}
/* A scene object can have only one parent. Each node owns its mesh,
 * sharing the template's geometry and single material. */
static void attach_mesh_copy(cw_node node, t3_mesh *source) {
  t3_mesh *copy = t3_mesh_new(source->geometry, source->materials[0]);
  if (!cw_mesh3d_set_procedural(node, copy)) cw_error("emberthrone: could not attach mesh instance");
  t3_release(copy);
}
static void rig_make(int i, int kind) {
  rig *r = &RIG[i];
  memset(r, 0, sizeof *r);
  r->kind = kind;
  r->region = S.a[i].region;
  if (!RES_KIND[kind].id) {
    char p[48];
    snprintf(p, sizeof p, "models/%s.glb", KIND[kind].model);
    RES_KIND[kind] = cw_res_load(p, CW_RES_GLTF);
  }
  const cw_gltf *g = cw_res_gltf(RES_KIND[kind]);
  if (!g) { cw_error("emberthrone: %s did not load", KIND[kind].model); return; }
  t3_object *inst = cw_gltf_instantiate(RES_KIND[kind]);
  if (!inst) return;
  shadows(inst);
  /* the figures' double-sided cloth (the robe, the coats: a thin shell) casts the sun's shadow from its back faces only,
   * as a closed mesh does: drawn both ways round into the shadow map it lay at the very depth of the cloth it shades,
   * and fell on it in fine dark streaks (shadow acne; with the sun's normal bias, assets/scenes/main.cwscene) */
  cloth_shadow_side(inst, T3_BACK_SIDE);
  if (kind >= K_RAIDER && kind <= K_LANCER) tint_outfit(inst, kind, CW_CLAMP(S.a[i].region, 0, RG_COUNT - 1));
  rim(inst, kind);
  char nm[24];
  snprintf(nm, sizeof nm, "Rig%d", i);
  r->root = cw_node_new("Node3D", nm);
  cw_node_add_child(V_figures[kind >= K_RAIDER && kind <= K_LANCER ? CW_CLAMP(S.a[i].region, 0, RG_COUNT - 1) : RG_MEADOW], r->root);
  r->model = cw_node_new("Node3D", "Model");
  cw_node_add_child(r->root, r->model);
  cw_node3d_set_object(r->model, inst);
  r->inst = inst;
  r->anim = cw_node_new("AnimationPlayer", "Anim");
  cw_node_add_child(r->root, r->anim);
  for (int k = 0; k < g->gltf->animation_count; k++) {
    cw_anim a = cw_anim_from_t3_clip(g->gltf->animations[k], "Model");
    cw_anim_set_stored(a, false);
    if (act_index(g->gltf->animations[k]->name) >= 0) cw_anim_set_loop(a, CW_LOOP_NONE); /* an action plays once (glTF clips load looping) */
    if (CLIPS[kind].n < MAXCLIPS && k == CLIPS[kind].n) {
      snprintf(CLIPS[kind].name[k], sizeof CLIPS[kind].name[k], "%s", g->gltf->animations[k]->name);
      CLIPS[kind].len[k] = cw_anim_length(a), CLIPS[kind].n++;
    }
    cw_anim_player_add(r->anim, g->gltf->animations[k]->name, a);
    cw_anim_release(a);
  }
  tree_make(r, kind);
  { /* the cape hangs from the top of the back: the neck's height, the chest's depth (the figure at rest, unscaled) */
    cw_pose pz = { 0 };
    if (cw_pose_bind(&pz, inst)) {
      int nk = cw_pose_find(&pz, "Neck"), ch = cw_pose_find(&pz, "Chest");
      cw_pose_update_model(&pz);
      t3_vec3 pn = cw_pose_model_position(&pz, nk), pc = cw_pose_model_position(&pz, ch);
      r->cape_at = (t3_vec3){ 0, (pn.y - 0.06f * GEN_SCALE[kind]) / GEN_SCALE[kind], pc.z / GEN_SCALE[kind] };
      cw_pose_free(&pz);
    }
  }
  mrec_cape_fn = cape_point;
  /* feet on the ground: rays against the world's layer only (never a ragdoll) */
  r->feet = cw_node_new("FootPlacement3D", "Feet");
  cw_node_add_child(r->model, r->feet);
  cw_node_set(r->feet, "legs", cw_val_string("UpperLegL,LowerLegL,FootL;UpperLegR,LowerLegR,FootR"));
  cw_node_set(r->feet, "pelvis", cw_val_string("Hips"));
  cw_node_set(r->feet, "collision_mask", cw_val_int(1));
  cw_node_set(r->feet, "foot_height", cw_val_float(ANKLE[kind] * GEN_SCALE[kind]));
  cw_node_set(r->feet, "max_step_down", cw_val_float(0.55f * GEN_SCALE[kind]));
  cw_node_set(r->feet, "ray_up", cw_val_float(0.6f * GEN_SCALE[kind]));
  /* the chest, the neck and the head turn toward what it fights (after the feet; weights by state, view_fixed) */
  {
    static const char *const LB[3] = { "Chest", "Neck", "Head" };
    static const float LIM[3] = { 0.45f, 0.6f, 0.9f };
    for (int k = 0; k < 3; k++) {
      r->look[k] = cw_node_new("LookAtModifier3D", LB[k]);
      cw_node_add_child(r->model, r->look[k]);
      cw_node_set(r->look[k], "bone", cw_val_string(LB[k]));
      cw_node_set(r->look[k], "limit_angle", cw_val_float(LIM[k]));
      cw_node_set(r->look[k], "influence", cw_val_float(0));
    }
  }
  hair_make(r, kind); /* (after the look: the hair follows the head where it turns) */
  /* the weapon in the right fist */
  t3_object *hand = t3_object_get_by_name(inst, "HandR");
  t3_object *w = weapon_obj(KIND[kind].weapon);
  if (hand && w) {
    t3_object_set_position(w, 0, -0.075f, 0.015f);
    t3_object_add(hand, w);
  }
  if (w) t3_release(w);
  if (kind <= K_WARDEN) { /* the maul, hidden until it is carried; the flask in the left hand */
    t3_object *m = weapon_obj("maul");
    if (hand && m) { t3_object_set_position(m, 0, -0.075f, 0.015f); m->name = "Maul"; m->visible = false; t3_object_add(hand, m); }
    if (m) t3_release(m);
    if (!RES_FLASK.id) RES_FLASK = cw_res_load("models/tonic.glb", CW_RES_GLTF);
    t3_object *f = cw_gltf_instantiate(RES_FLASK);
    t3_object *lh = t3_object_get_by_name(inst, "HandL");
    if (f && lh) { t3_object_set_position(f, 0, -0.1f, 0.03f); f->name = "Flask"; f->visible = false; t3_object_add(lh, f); }
    if (f) t3_release(f);
  }
  /* a foe's tell: a warm light that flares through its wind-up */
  if (kind > K_WARDEN) {
    r->light = cw_node_new("OmniLight3D", "Tell");
    cw_node_add_child(r->root, r->light);
    cw_node_set(r->light, "fog_energy", cw_val_float(0));
    cw_node_set(r->light, "color", cw_val_color(1, 0.45f, 0.15f, 1));
    cw_node_set(r->light, "energy", cw_val_float(0));
    cw_node_set(r->light, "range", cw_val_float(4 * GEN_SCALE[kind]));
    cw_node3d_set_position(r->light, (t3_vec3){ 0.78f * GEN_SCALE[kind], 1.94f * GEN_SCALE[kind], 0.68f * GEN_SCALE[kind] });
  }
  /* the blade's ribbon: the heroes and the bosses */
  if (kind <= K_WARDEN || IS_BOSS(kind)) {
    r->trail = cw_node_new("Trail3D", "Blade");
    cw_node_add_child(V_world, r->trail);
    bool boss = IS_BOSS(kind);
    cw_node_set(r->trail, "length", cw_val_int(boss ? 12 : 10));
    cw_node_set(r->trail, "width", cw_val_float(kind == K_TIDE ? .20f : boss ? 0.45f : 0.115f)); /* (round the tip's path) */
    /* The warm arcs fade over bright sand. A narrow silver-blue
     * crest follows the Tidecaller's swing over the pale court. */
    const char *ramp = kind == K_TIDE ? "0 0.55 0.88 1 0.3, 0.24 0.24 0.62 0.9 0.16, 1 0.16 0.43 0.8 0" :
                       boss ? "0 1 0.62 0.3 0.45, 0.3 1 0.45 0.18 0.2, 1 0.9 0.3 0.1 0" :
                              "0 1 0.82 0.54 0.32, 0.28 1 0.58 0.23 0.12, 1 1 0.38 0.12 0";
    cw_node_set(r->trail, "color_ramp", cw_val_string(ramp));
    cw_node_set(r->trail, "energy", cw_val_float(kind == K_TIDE ? .53f : boss ? 0.9f : 0.61f));
    cw_node_set(r->trail, "emitting", cw_val_bool(false));
  }
  /* a shield bearer's shield: held up in front of it */
  r->role = S.a[i].role;
  if (r->role == R_SHIELD && SHIELD_MESH) {
    r->shield = cw_node_new("MeshInstance3D", "Shield");
    cw_node_add_child(r->root, r->shield);
    attach_mesh_copy(r->shield, SHIELD_MESH);
  }
  cop_separate(inst, 0.002f, NULL); /* the model's rigid parts laid flush on each other 2 mm apart (games/common/coplanar.h) */
  rig_bones(r);
  t3_release(inst);
  r->made = true, r->shadow = -1, r->fresh = true;
}

/* the grass bends round whoever walks through it (cartwheel/foliage.h movers): the players and the meadow's foes, the
 * only grass a fight crosses. A mover is added the tick its actor is up in the world (in actor order: the player, the
 * second player, then the foes, so the first ones keep their place when more than 16 bend at once), moved every tick,
 * and removed when it dies or leaves (its last place recovers); a reset (a start, a jump ahead) clears them all. */
static int MOVER[MAXA];
static bool movers_ready;
/* movers: what bends the grass now (the movers, the discs the shaders get, the push at the player's feet) */
static void cmd_movers(int argc, const char **argv, cw_reply *rp) {
  (void)argc, (void)argv;
  float d[CW_FOLIAGE_MOVER_SLOTS * 4];
  int n = cw_foliage_mover_slots(d, CW_FOLIAGE_MOVER_SLOTS * 4);
  const actor *a = &S.a[0];
  cw_reply_printf(rp, "{\"movers\":%d,\"slots\":%d,\"push_at_player\":%.3f,\"ids\":[", cw_foliage_mover_count(), n,
                  cw_foliage_push_at(a->mv.position.x, a->mv.position.z, NULL, NULL));
  for (int i = 0; i < MAXA; i++) cw_reply_printf(rp, "%s%d", i ? "," : "", MOVER[i]);
  cw_reply_printf(rp, "]}");
}
static void movers_tick(void) {
  static bool cmd;
  if (!cmd) cw_debug_command("movers", "movers: the grass's movers (count, shader discs, the push at the player, each actor's id)", cmd_movers), cmd = true;
  if (!movers_ready) {
    cw_foliage_movers_clear();
    for (int i = 0; i < MAXA; i++) MOVER[i] = -1;
    movers_ready = true;
  }
  for (int i = 0; i < MAXA; i++) {
    const actor *a = &S.a[i];
    bool want = a->used && a->active && a->state != ST_DEAD && (i < MAXP || a->region == RG_MEADOW);
    if (!want) {
      if (MOVER[i] >= 0) cw_foliage_mover_remove(MOVER[i]), MOVER[i] = -1;
      continue;
    }
    if (MOVER[i] < 0)
      MOVER[i] = cw_foliage_mover_add(&(cw_foliage_mover){ .x = a->mv.position.x, .z = a->mv.position.z, .radius = 0.6f, .strength = 1, .recover = 1.5f });
    else cw_foliage_mover_update(MOVER[i], a->mv.position.x, a->mv.position.z);
  }
}

void view_reset(void) {
  movers_ready = false;
  for (int i = 0; i < MAXA; i++) {
    if (RIG[i].rd) cw_ragdoll_destroy(RIG[i].rd);
    cw_pose_free(&RIG[i].pose);
    if (RIG[i].made && RIG[i].trail.id && cw_node_valid(RIG[i].trail)) cw_node_free(RIG[i].trail); /* (the ribbons hang off the world, not the rig) */
    if (RIG[i].made && RIG[i].root.id && cw_node_valid(RIG[i].root)) cw_node_free(RIG[i].root); /* (a jump ahead keeps the world: no figure left standing) */
  }
  memset(RIG, 0, sizeof RIG);
  rag_live = 0;
}

/* The wardens' sun disc. The eight long rays and shorter intervening
 * points share the ring vertices. A single indexed surface turns over
 * the rolled edge onto the back, using the buildings' vertex tint. */
static t3_geometry *sun_disc(void) {
  enum { SEG = 64 };
  /* radius, relief, ray length, linear tint */
  static const float bands[][6] = {
    {0, .123f, 0, 1, .74f, .33f}, {.05f, .114f, 0, .88f, .47f, .16f},
    {.082f, .078f, 0, .54f, .22f, .08f}, {.095f, .075f, 0, 1, .74f, .36f},
    {.099f, .065f, 0, .2f, .08f, .04f}, {.116f, .07f, 0, 1, .66f, .22f},
    {.14f, .056f, .133f, .88f, .41f, .11f}, {.143f, .044f, .133f, .13f, .05f, .02f},
    {.158f, .044f, .123f, .12f, .19f, .24f}, {.29f, .029f, 0, .07f, .12f, .16f},
    {.295f, .033f, 0, .97f, .62f, .23f}, {.302f, .033f, 0, .96f, .58f, .18f},
    {.31f, .02f, 0, .06f, .13f, .18f}, {.325f, .021f, 0, .17f, .30f, .36f},
    {.34f, .02f, 0, .075f, .15f, .18f},
    {.347f, .032f, 0, .95f, .53f, .19f}, {.362f, .031f, 0, 1, .74f, .38f},
    {.371f, .019f, 0, .54f, .32f, .16f}, {.371f, -.018f, 0, .35f, .23f, .13f},
    {.35f, -.028f, 0, .45f, .29f, .16f}, {.33f, -.027f, 0, .4f, .21f, .09f},
    {.319f, -.02f, 0, .05f, .075f, .09f}, {0, -.004f, 0, .08f, .11f, .15f}
  };
  enum { ROWS = CW_ARRAY_LEN(bands), NV = SEG * ROWS };
  float p[3*NV], n[3*NV], uv[2*NV], col[3*NV];
  uint32_t ix[6*NV];
  int count = 0;
  for (int j = 0; j < ROWS; j++) {
    const float *b = bands[j];
    float dr = bands[j+1 < ROWS ? j+1 : j][0] - bands[j ? j-1 : j][0];
    float dy = bands[j+1 < ROWS ? j+1 : j][1] - bands[j ? j-1 : j][1];
    float inv = 1 / sqrtf(dr*dr + dy*dy);
    for (int i = 0; i < SEG; i++) {
      int v = j*SEG + i;
      float a = CW_TAU*i/SEG, c = cw_cos(a), s = cw_sin(a);
      float r = b[0] + b[2] * (i%4 ? 0 : i%8 ? .52f : 1);
      p[3*v] = r*c, p[3*v+1] = b[1], p[3*v+2] = r*s;
      n[3*v] = -dy*c*inv, n[3*v+1] = dr*inv, n[3*v+2] = -dy*s*inv;
      /* Keep the full emblem inside one weathered iron panel. */
      uv[2*v] = .25f + .57f*r*c, uv[2*v+1] = .25f + .57f*r*s;
      for (int k = 0; k < 3; k++) col[3*v+k] = b[3+k];
      /* Alternate gilt studs and blue-green enamel on the outer band. */
      if (j == 13 && i%4 == 2) {
        p[3*v+1] += .011f;
        col[3*v] = 1, col[3*v+1] = .74f, col[3*v+2] = .32f;
      }
      if (j == ROWS-1) continue;
      int u = j*SEG + (i+1)%SEG;
      if (j) ix[count++] = v, ix[count++] = u, ix[count++] = v+SEG;
      if (j+2 < ROWS) ix[count++] = u, ix[count++] = u+SEG, ix[count++] = v+SEG;
    }
  }
  t3_geometry *g = t3_geometry_new();
  t3_geometry_set_attribute(g, T3_ATTR_POSITION, t3_attribute_new(T3_FLOAT32, p, NV, 3));
  t3_geometry_set_attribute(g, T3_ATTR_NORMAL, t3_attribute_new(T3_FLOAT32, n, NV, 3));
  t3_geometry_set_attribute(g, T3_ATTR_UV, t3_attribute_new(T3_FLOAT32, uv, NV, 2));
  t3_geometry_set_attribute(g, T3_ATTR_COLOR, t3_attribute_new(T3_FLOAT32, col, NV, 3));
  t3_geometry_set_index(g, t3_attribute_new(T3_UINT32, ix, count, 1));
  return g;
}

static t3_mesh *ring_mesh(float inner, float outer, t3_color c, float e) {
  t3_geometry *g = t3_ring_geometry_new(inner, outer, 48, 1);
  t3_material *m = t3_mesh_basic_material_new(0xffffff);
  m->color = (t3_color){ c.r * e, c.g * e, c.b * e };
  m->transparent = true, m->opacity = 0.75f, m->depth_write = false, m->blending = 2, m->side = T3_DOUBLE_SIDE;
  m->tone_mapped = false;
  t3_mesh *mesh = t3_mesh_new(g, m);
  t3_release(g), t3_release(m);
  return mesh;
}

static t3_mesh *ring_mesh(float inner, float outer, t3_color c, float e);
/* Broad occlusion from the body and a smaller contact under each boot.
 * Project onto the depth buffer so the falloff follows slopes and stairs.
 * Eight nearby rigs share one set of multiply decals, even after a jump. */
enum { CONTACTS = 8 };
static cw_node contact[CONTACTS][3];
static int active_contacts;

static void contact_init(cw_node root) {
  active_contacts=0;
  for (int i=0; i<CONTACTS; i++) for (int j=0; j<3; j++) {
    char name[32];
    snprintf(name,sizeof name,"Contact%d_%d",i,j);
    cw_node n=contact[i][j]=cw_node_new("Decal3D",name);
    cw_node_add_child(root,n);
    cw_node_set(n,"texture",cw_val_string("textures/fx/contact.png"));
    cw_node_set(n,"blend",cw_val_enum("MULTIPLY"));
    cw_node_set(n,"normal_fade",cw_val_float(.34f));
    cw_node_set(n,"edge_fade",cw_val_float(.38f));
    cw_node_set(n,"color",cw_val_color(0,0,0,0));
    cw_node3d_set_rotation(n,(t3_vec3){-CW_PI/2,0,0});
  }
}

static void contact_place(cw_node n, t3_vec3 p, float width, float depth, float opacity) {
  /* The scene nodes have already run. Set the projector on the same
   * interpolated frame as the bones, before the decal pass reads it. */
  t3_object *o=cw_node3d_object(n);
  if (o) t3_object_set_position(o,p.x,p.y,p.z);
  cw_node_set(n,"size",cw_val_vec3(width,width,depth));
  cw_node_set(n,"color",cw_val_color(.027f,.047f,.09f,opacity));
}

static void contacts_update(void) {
  int used=0;
  for (int i=0; i<MAXA && used<CONTACTS; i++) {
    const rig *r=&RIG[i];
    if (!S.a[i].used || !r->made || !cw_node_valid(r->root) || r->rd || r->still || S.a[i].state==ST_DEAD) continue;
    t3_object *root=cw_node3d_object(r->root);
    if (!root || !root->visible) continue;
    t3_vec3 p=t3_mat4_get_position(&root->matrix_world);
    float d2=dist2(p.x,p.z,S.cam_pos.x,S.cam_pos.z);
    if (d2>=225) continue;
    float fade=cw_clampf((225-d2)/125,0,1), g=GEN_SCALE[r->kind];
    contact_place(contact[used][0],p,2.05f*g,.78f*g,.365f*fade);
    for (int j=0;j<2;j++) {
      t3_object *foot=r->foot[j];
      t3_vec3 f=foot ? t3_vec3_apply_mat4((t3_vec3){0,-ANKLE[r->kind],.068f},&foot->matrix_world) : p;
      float weight=foot ? cw_clampf(1-(f.y-p.y)/(.45f*g),0,1) : 0;
      contact_place(contact[used][j+1],f,.68f*g,.54f*g,.655f*fade*weight);
    }
    used++;
  }
  for (int i=used;i<active_contacts;i++) for (int j=0;j<3;j++)
    cw_node_set(contact[i][j],"color",cw_val_color(0,0,0,0));
  active_contacts=used;
}

/* The figures (the actors' rigs, the guide and the keepers) hang off top nodes of their own, one per region
 * ("Figures0" to "Figures7": a region's raiders under its own, the rest under the meadow's), whose world matrices the
 * game keeps (cw_render3d_set_world_static): the engine's once-a-view update of the scene's world
 * matrices walked every bone of every figure, about a hundred objects each and dozens of figures, most of them hidden
 * (out of range, not yet met). After the nodes write their objects each frame (pre_render, after every node), each
 * shown figure is brought up to date, its bones as the animation and the modifiers left them; a hidden one waits
 * until it is shown again. Eight nodes, not one: a far figure samples its clips every 2nd, 4th or 8th tick on a phase
 * its animation nodes' index gives (cw_anim_lod_divisor); eight nodes made ahead of the figures move every later
 * index by eight, a multiple of each of those, so every figure keeps the phase it had (one node moved them by one:
 * the far raiders posed a tick apart from before). */
static void figures_hook(cw_tree *t, double alpha, void *u) {
  (void)t, (void)alpha, (void)u;
  /* ADV_PROBE_FIGURES_ENGINE=1 (a perf probe and a control): the engine's update walks the figures again, as before
   * (read once, after the first frame: a cart host delivers the env request by then) */
  static int engine = -1;
  if (engine < 0 && cw_frame_index() > 0) {
    engine = cw_test_env("ADV_PROBE_FIGURES_ENGINE") != NULL;
    for (int g = 0; engine && g < RG_COUNT; g++) cw_render3d_set_world_static(V_figures[g], false);
  }
  /* the world's still parts likewise (world_still), from the first frame after the world is built and drawn once */
  static int world_engine = -1;
  if (world_engine < 0 && cw_frame_index() > 0) world_engine = cw_test_env("ADV_PROBE_WORLD_ENGINE") != NULL, world_still(!world_engine);
  if (engine > 0) return;
  for (int i = 0; i < MAXA; i++) {
    const rig *r = &RIG[i];
    if (!r->made || !cw_node_valid(r->root)) continue;
    t3_object *o = cw_node3d_object(r->root);
    if (o && o->visible) t3_object_update_matrix_world(o, false);
  }
  contacts_update();
  tale_figures_update();
}
cw_node view_figures(void) { return V_figures[RG_MEADOW]; }
static void figures_init(cw_node root) {
  for (int g = 0; g < RG_COUNT; g++) {
    char nm[16];
    snprintf(nm, sizeof nm, "Figures%d", g);
    V_figures[g] = cw_node_new("Node3D", nm);
    cw_node_add_child(root, V_figures[g]);
    cw_render3d_set_world_static(V_figures[g], true);
  }
  contact_init(root);
  cw_tree_add_hook(cw_node_tree(V_figures[0]), 2, 1 << 19, figures_hook, NULL);
}
static int init_stage;
bool g_build_now; /* the world is wanted whole in this call: nothing may wait for a later frame */
bool view_init_step(cw_node root, int *done, int *total) {
  /* the world's stages first (world_build_step: a stage a call, the bar moving with them), then the rest */
  static int wdone, wtotal;
  static bool figures;
  if (init_stage == 0) {
    if (!figures) {
      V_world = cw_node_get(root, "World");
      V_water = cw_node_get(root, "World/Water");
      figures_init(root);
      figures = true;
    }
    if (world_build_step(cw_scene_app_tree(), &wdone, &wtotal)) init_stage++;
    *done = wdone, *total = wtotal + 2 + K_KINDS;
    return false;
  }
  *total = wtotal + 2 + K_KINDS;
  if (init_stage <= K_KINDS) { /* load each model up front (the first fight does not stall on it) */
    int k = init_stage - 1;
    CW_PROFILE_SCOPE("et.kind_model");
    /* all asked for up front (one a call) so they decode side by side on the workers and are finished one after another, in
     * this order (a deterministic run, which runs the steps in one frame, loads each whole instead) */
    const bool now = g_build_now || cw_is_deterministic_run();
    static int asked; /* (asking reads the file, so one a call) */
    static cw_res guide; /* (the shrines' guide, the last: tale_build's) */
    if (now) {
      char p[48];
      snprintf(p, sizeof p, "models/%s.glb", KIND[k].model);
      if (!RES_KIND[k].id) RES_KIND[k] = cw_res_load(p, CW_RES_GLTF);
      cw_res_wait(RES_KIND[k]);
      init_stage++;
    } else if (asked < K_KINDS) {
      char p[48];
      snprintf(p, sizeof p, "models/%s.glb", KIND[asked].model);
      if (!RES_KIND[asked].id) RES_KIND[asked] = cw_res_load_async(p, CW_RES_GLTF, NULL, NULL);
      asked++;
    } else if (!guide.id) guide = cw_res_load_async("models/guide.glb", CW_RES_GLTF, NULL, NULL);
    else if (cw_res_get_state(guide) != CW_RES_STATE_LOADING)
      while (init_stage <= K_KINDS && cw_res_get_state(RES_KIND[init_stage - 1]) != CW_RES_STATE_LOADING) init_stage++;
  } else if (init_stage == K_KINDS + 1) {
    CW_PROFILE_SCOPE("et.rings");
    for (int i = 0; i < 8; i++) {
      char nm[16];
      snprintf(nm, sizeof nm, "Ring%d", i);
      V_ring[i] = cw_node_new("MeshInstance3D", nm);
      cw_node_add_child(V_world, V_ring[i]);
      t3_mesh *m = ring_mesh(0.86f, 1.0f, (t3_color){ 1, 0.35f, 0.1f }, 2.2f);
      RING_MAT[i] = m->materials[0], t3_retain(RING_MAT[i]);
      cw_mesh3d_set_procedural(V_ring[i], m);
      t3_release(m);
      cw_node_set(V_ring[i], "visible", cw_val_bool(false));
    }
    for (int i = 0; i < 4; i++) {
      char nm[16];
      snprintf(nm, sizeof nm, "Shock%d", i);
      V_shock[i] = cw_node_new("MeshInstance3D", nm);
      cw_node_add_child(V_world, V_shock[i]);
      t3_mesh *m = ring_mesh(0.92f, 1.0f, (t3_color){ 0.5f, 0.9f, 1 }, 3.0f);
      SHOCK_MAT[i] = m->materials[0], t3_retain(SHOCK_MAT[i]);
      cw_mesh3d_set_procedural(V_shock[i], m);
      t3_release(m);
      cw_node_set(V_shock[i], "visible", cw_val_bool(false));
    }
    { /* the shield (a chased disc facing forward) and the slingers' stones */
      /* (the world's own wood and stone: the programs the gates and doors already draw with) */
      extern t3_material *world_material(int mt, float tint);
      t3_geometry *g = sun_disc();
      t3_material *metal = t3_material_clone(world_material(MT_IRON, 1));
      metal->vertex_colors = true;
      metal->metalness = .20f;
      metal->roughness = 1.36f;
      /* The dark gate texture averages .037 in linear red. Lift the
       * gilt to about .33 before the vertex tints, including in shade. */
      metal->color = (t3_color){ 8.8f, 7.1f, 6.4f };
      SHIELD_MESH = t3_mesh_new(g, metal);
      t3_release(metal);
      t3_release(g);
      g = t3_box_geometry_new(0.15f, 0.13f, 0.14f, 1, 1, 1);
      STONE_MESH = t3_mesh_new(g, world_material(MT_STONE, 1));
      t3_release(g);
      for (int i = 0; i < MAXSTONE; i++) {
        char nm[16];
        snprintf(nm, sizeof nm, "Stone%d", i);
        V_stone[i] = cw_node_new("MeshInstance3D", nm);
        cw_node_add_child(V_world, V_stone[i]);
        attach_mesh_copy(V_stone[i], STONE_MESH);
        cw_node_set(V_stone[i], "visible", cw_val_bool(false));
        V_stone_trail[i] = cw_node_new("Trail3D", "StoneTrail");
        cw_node_add_child(V_stone[i], V_stone_trail[i]);
        cw_node_set(V_stone_trail[i], "length", cw_val_int(6));
        cw_node_set(V_stone_trail[i], "width", cw_val_float(0.14f));
        cw_node_set(V_stone_trail[i], "color_ramp", cw_val_string("0 0.9 0.85 0.75 0.6, 1 0.7 0.65 0.55 0"));
        cw_node_set(V_stone_trail[i], "blend", cw_val_enum("ALPHA"));
        cw_node_set(V_stone_trail[i], "emitting", cw_val_bool(false));
      }
    }
    init_stage++;
  } else {
    *done = *total;
    return true;
  }
  *done = wtotal + init_stage;
  return false;
}

/* ── the animation tree ─────────────────────────────────────────────── */
/* Each rig's AnimationTree (cartwheel/anim.h): the locomotion is a 2D blend space of the stand, walk, run, back walk
 * and the two sidesteps by the velocity in the body's frame (each clip placed at its own ground speed, so the feet
 * keep pace with the ground; synced, so a walk becomes a sidestep without a skipped step), or a 1D one of the
 * unarmed stand, walk and run for a foe that has not seen you; the rest at a shrine and the lying of the dead are
 * blended in by weight; two additive leans (into a turn, into a start or a stop) on the spine; and every action
 * (a cut, a roll, a hit, the flask...) a one-shot over all of it, faded in and out, timed by its own rate. An action
 * plays to its end after the rules let go (the follow-through and the settle of a cut while the body stands) unless
 * the body moves off or another action starts. The tree advances by hand each fixed tick, by nothing through a
 * blow's hit-stop. */
static const char *const ACTS[] = { "slash1", "slash2", "slash3", "heavy", "swing", "slam", "stab", "bash", "haymaker", "lariat",
                                    "roar", "roll", "backstep", "hit", "hit_hard", "knockdown", "getup", "kneel", "rise", "drink", "pickup", "push" };
#define NACT ((int)(sizeof ACTS / sizeof *ACTS))
#define ACT_ATTACKS 10 /* the first ACT_ATTACKS are blows: they follow through while the body stands */
static cw_blend_id ACT_NODE[K_KINDS][NACT], ACT_CLIP[K_KINDS][NACT];
static int act_index(const char *c) {
  for (int k = 0; k < NACT; k++) if (!strcmp(ACTS[k], c)) return k;
  return -1;
}
/* a one-frame additive pose: turns about model axes on the spine (the rest rotations are identity) */
static cw_anim lean_clip(const char *name, t3_vec3 axis, float deg) {
  static const char *const B[] = { "Hips", "Spine", "Spine2", "Chest" };
  static const float SHARE[] = { 0.2f, 0.25f, 0.3f, 0.25f };
  cw_anim a = cw_anim_new(name, 1, CW_LOOP_LINEAR);
  cw_anim_set_stored(a, false);
  for (int b = 0; b < 4; b++) {
    char p[48];
    snprintf(p, sizeof p, "Model@%s:quaternion", B[b]);
    int k = cw_anim_add_value_track(a, p, CW_INTERP_LINEAR);
    float s, c;
    cw_sincos(deg * SHARE[b] * CW_PI / 360.0f, &s, &c);
    cw_value v = { CW_T_QUAT };
    v.v[0] = axis.x * s, v.v[1] = axis.y * s, v.v[2] = axis.z * s, v.v[3] = c;
    cw_anim_add_key(a, k, 0, v);
  }
  return a;
}
/* The unladen jog twists the chest through 84 degrees. Blend the
 * torso and carrying arm toward their own mid-stride pose, leaving
 * the hips, feet and free arm on the original tracks. Sample once
 * on load, aligning quaternion signs before averaging a full cycle. */
static void carry_clip(rig *r) {
  static const char *const bones[] = { "Spine2", "Chest", "Neck", "Head", "ShoulderR", "UpperArmR", "LowerArmR", "HandR" };
  cw_anim run = cw_anim_player_get(r->anim, "run_w");
  float duration = cw_anim_length(run);
  cw_anim pose = cw_anim_new("carry_pose", 1, CW_LOOP_LINEAR);
  cw_anim_set_stored(pose, false);
  for (int i = 0; i < CW_ARRAY_LEN(bones); i++) {
    char path[64];
    snprintf(path, sizeof path, "Model@%s:quaternion", bones[i]);
    int track = cw_anim_track_find(run, path);
    if (track < 0) continue;
    cw_value mean = { CW_T_QUAT };
    for (int j = 0; j < 16; j++) {
      cw_value q;
      if (!cw_anim_sample(run, track, duration * j / 16, &q)) continue;
      float dot = 0;
      for (int k = 0; k < 4; k++) dot += mean.v[k]*q.v[k];
      for (int k = 0; k < 4; k++) mean.v[k] += dot < 0 ? -q.v[k] : q.v[k];
    }
    float n = 0;
    for (int k = 0; k < 4; k++) n += mean.v[k]*mean.v[k];
    if (n < 1e-6f) continue;
    float scale = 1/sqrtf(n);
    for (int k = 0; k < 4; k++) mean.v[k] *= scale;
    /* Turn the wrist slightly out and down to keep the silhouette
     * clear of the face when viewed over the shoulder. */
    if (!strcmp(bones[i], "HandR")) {
      t3_quat q = { mean.v[0], mean.v[1], mean.v[2], mean.v[3] };
      q = t3_quat_multiply(q, t3_quat_from_axis_angle((t3_vec3){ .6f, -.8f, 0 }, .61f));
      mean.v[0] = q.x, mean.v[1] = q.y, mean.v[2] = q.z, mean.v[3] = q.w;
    }
    cw_anim_add_key(pose, cw_anim_add_value_track(pose, path, CW_INTERP_LINEAR), 0, mean);
  }
  cw_anim_player_add(r->anim, "carry_pose", pose);
  cw_anim_release(pose);
}
static void tree_make(rig *r, int kind) {
  if (kind <= K_WARDEN) carry_clip(r);
  /* the leans, one clip a way (an additive's weight is 0 to 1): into a turn to the left (+x) or the right, forward or back */
  static const struct { const char *n; t3_vec3 ax; float deg; } LEANS[4] = { { "lean_l", { 0, 0, -1 }, 12 }, { "lean_r", { 0, 0, 1 }, 12 },
                                                                            { "lean_fw", { 1, 0, 0 }, 9 }, { "lean_bk", { -1, 0, 0 }, 7 } };
  for (int k = 0; k < 4; k++) {
    cw_anim l = lean_clip(LEANS[k].n, LEANS[k].ax, LEANS[k].deg);
    cw_anim_player_add(r->anim, LEANS[k].n, l);
    cw_anim_release(l);
  }
  r->tree = cw_node_new("AnimationTree", "Tree");
  cw_node_add_child(r->root, r->tree);
  cw_node_set(r->tree, "player", cw_val_string("../Anim"));
  cw_node_set(r->tree, "process", cw_val_enum("MANUAL"));
  cw_node t = r->tree;
  /* the clips' own ground speeds (retargeted to this figure's legs at pack time) */
  static const char *const LOCO[] = { "walk_w", "run_w", "walk_back", "strafe_l", "strafe_r" };
  static const float FALLBACK[] = { 1.5f, 4.2f, 1.4f, 1.4f, 1.4f };
  cw_pose pz = { 0 };
  bool posed = r->inst && cw_pose_bind(&pz, r->inst);
  int lf = posed ? cw_pose_find(&pz, "FootL") : -1, rf = posed ? cw_pose_find(&pz, "FootR") : -1;
  for (int k = 0; k < 5; k++) {
    cw_anim a = cw_anim_player_get(r->anim, LOCO[k]);
    t3_vec3 v = posed && lf >= 0 && rf >= 0 && a.id ? cw_anim_ground_velocity(a, &pz, lf, rf, true) : (t3_vec3){ 0 };
    float g = sqrtf(v.x * v.x + v.z * v.z);
    r->gv[k] = g > 0.3f && g < 9 ? g : FALLBACK[k];
  }
  if (posed) cw_pose_free(&pz);
  cw_blend_id lw = cw_animtree_blend2d(t, "mx", "my");
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "idle_w"), 0, 0);
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "walk_w"), 0, r->gv[0]);
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "run_w"), 0, r->gv[1]);
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "walk_back"), 0, -r->gv[2]);
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "strafe_l"), r->gv[3], 0);
  cw_animtree_blend2d_add(t, lw, cw_animtree_clip(t, "strafe_r"), -r->gv[4], 0);
  cw_animtree_set_sync(t, lw, true);
  cw_blend_id lu = cw_animtree_blend1d(t, "speed");
  cw_animtree_blend1d_add(t, lu, cw_animtree_clip(t, "idle"), 0);
  cw_animtree_blend1d_add(t, lu, cw_animtree_clip(t, "walk_w"), r->gv[0]);
  cw_animtree_blend1d_add(t, lu, cw_animtree_clip(t, "run_w"), r->gv[1]);
  cw_animtree_set_sync(t, lu, true);
  cw_blend_id loco = cw_animtree_time_scale(t, cw_animtree_blend2(t, lu, lw, "armed"), "rate");
  if (kind <= K_WARDEN) {
    /* Keep the directional blend ticking through free runs. Lock-on
     * strafes and actions keep their timing when the first step resets. */
    cw_blend_id forward = cw_animtree_blend1d(t, "speed");
    cw_animtree_blend1d_add(t, forward, cw_animtree_clip(t, "idle_w"), 0);
    cw_animtree_blend1d_add(t, forward, cw_animtree_clip(t, "walk_w"), r->gv[0]);
    cw_animtree_blend1d_add(t, forward, cw_animtree_clip(t, "run_w"), r->gv[1]);
    cw_animtree_set_sync(t, forward, true);
    r->gait = cw_animtree_state_machine(t);
    cw_animtree_sm_add_state(t, r->gait, "stride", cw_animtree_time_scale(t, forward, "free_rate"));
    loco = cw_animtree_blend2(t, loco, r->gait, "free_run");
  }
  /* the guard: the sword stand's arms over the walks (the walks are the library's unarmed ones, arms swinging), so a figure
   * that fights keeps its weapon up as it moves and comes back to its guard out of a roll, a hit or a cut, not to a
   * stroll */
  cw_blend_id guard = cw_animtree_layer(t, loco, cw_animtree_clip(t, "idle_w"), "guard");
  {
    static const char *const ARMS[] = { "ShoulderR+", "ShoulderL+" };
    cw_animtree_set_filter(t, guard, ARMS, 2);
    if (kind <= K_WARDEN)
      guard = cw_animtree_layer(t, guard, cw_animtree_clip(t, "carry_pose"), "carry");
  }
  cw_blend_id base = cw_animtree_blend2(t, guard, cw_animtree_clip(t, "rest"), "resting");
  base = cw_animtree_blend2(t, base, cw_animtree_clip(t, "lying"), "lying");
  base = cw_animtree_add(t, base, cw_animtree_clip(t, "lean_l"), "lean_l");
  base = cw_animtree_add(t, base, cw_animtree_clip(t, "lean_r"), "lean_r");
  base = cw_animtree_add(t, base, cw_animtree_clip(t, "lean_fw"), "lean_fw");
  base = cw_animtree_add(t, base, cw_animtree_clip(t, "lean_bk"), "lean_bk");
  for (int k = 0; k < NACT; k++) {
    ACT_NODE[kind][k] = ACT_CLIP[kind][k] = -1;
    if (!cw_anim_player_get(r->anim, ACTS[k]).id) continue; /* (each kind carries only the clips it plays: the .cwimport lists them) */
    /* the big blows wind up from far off their first pose: a longer fade in (the rules' hit is at least half a second away) */
    bool big = k == act_index("heavy") || k == act_index("lariat") || k == act_index("slam") || k == act_index("haymaker");
    float in = big ? 0.2f : k < ACT_ATTACKS ? 0.12f : k == act_index("hit") || k == act_index("hit_hard") ? 0.1f : 0.15f;
    float out = k < ACT_ATTACKS ? 0.3f : 0.2f;
    cw_blend_id shot = ACT_CLIP[kind][k] = cw_animtree_clip(t, ACTS[k]); /* its rate set as it fires (act_play) */
    base = ACT_NODE[kind][k] = cw_animtree_oneshot(t, base, shot, ACTS[k], in, out);
  }
  /* Leave the head, chest and free hand expressive while the king
   * speaks. Keep his right arm at rest clear of the lens. */
  if (kind == K_EMBER) {
    static const char *const ARM[] = { "ShoulderR+" };
    base = cw_animtree_layer(t, base, cw_animtree_clip(t, "idle"), "court_pose");
    cw_animtree_set_filter(t, base, ARM, 1);
  }
  cw_animtree_set_root(t, base);
  cw_animtree_set_param(t, "rate", 1);
  r->free_run = r->look_lead = 0;
  r->act = -1, r->armed = -1;
}
static void act_play(rig *r, const char *c, float rate) {
  int k = act_index(c);
  if (k < 0 || !r->tree.id || ACT_NODE[r->kind][k] < 0) return;
  if (r->act >= 0 && r->act != k) cw_animtree_set_param(r->tree, ACTS[r->act], -1); /* the last one fades out under it */
  cw_animtree_clip_set_speed(r->tree, ACT_CLIP[r->kind][k], rate);
  cw_animtree_set_param(r->tree, c, 1);
  r->act = k, r->clip = ACTS[k];
}
static void act_rate(rig *r, float rate) {
  if (r->act >= 0) cw_animtree_clip_set_speed(r->tree, ACT_CLIP[r->kind][r->act], rate);
}
static void act_stop(rig *r) {
  if (r->act >= 0) cw_animtree_set_param(r->tree, ACTS[r->act], -1);
  r->act = -1;
}
static bool act_on(const rig *r) { return r->act >= 0 && ACT_NODE[r->kind][r->act] >= 0 && cw_animtree_oneshot_active(r->tree, ACT_NODE[r->kind][r->act]); }

/* ── clips ─────────────────────────────────────────────────────────── */
/* where the blow lands in each clip (seconds): an attack's clip runs at the speed that puts this on the hit frame */
static float strike_time(const char *clip) {
  static const struct { const char *c; float t; } T[] = { { "slash1", 0.25f }, { "slash2", 0.27f }, { "slash3", 0.65f }, { "heavy", 0.27f }, { "swing", 0.15f },
                                                          { "slam", 0.38f }, { "stab", 0.3f }, { "haymaker", 0.27f }, { "lariat", 0.27f },
                                                          { "roar", 0.43f }, { "bash", 0.1f } };
  for (int i = 0; i < (int)(sizeof T / sizeof *T); i++) if (!strcmp(T[i].c, clip)) return T[i].t;
  return 0.2f;
}
/* an action by the rules' state: started on a new state (restart), else only its rate follows */
static void play(rig *r, const char *clip, float blend, float speed, bool restart) {
  (void)blend;
  if (!r->made) return;
  int k = act_index(clip);
  if (k < 0) return;
  if (restart || r->act != k) act_play(r, clip, speed);
  else act_rate(r, speed);
}

static t3_mat4 model_to_world(t3_vec3 at, float yaw) {
  t3_mat4 m;
  float s = cw_sin(yaw * 0.5f), c = cw_cos(yaw * 0.5f);
  t3_mat4_compose(&m, at, (t3_quat){ 0, s, 0, c }, (t3_vec3){ 1, 1, 1 });
  return m;
}

/* the fall of the dead: a ragdoll from the pose it had, pushed away from the blow */
static void rag_start(rig *r, const actor *a, float away) {
  if (rag_live >= RAG_MAX) return;
  if (!r->bound) {
    t3_object *o = cw_node3d_object(r->model);
    if (!o || !cw_pose_bind(&r->pose, o)) return;
    r->bound = true;
  }
  cw_pose_capture(&r->pose);
  t3_mat4 m = model_to_world(a->mv.position, a->yaw);
  cw_ragdoll_part parts[NPARTS];
  float k = GEN_SCALE[a->kind];
  for (int p = 0; p < NPARTS; p++) parts[p] = PARTS[p], parts[p].radius *= k;
  cw_ragdoll_def def = cw_ragdoll_default_def(parts, NPARTS);
  def.joint_friction = 3.0f * k * k;
  def.angular_damping = 0.8f;
  def.layer = 2, def.mask = 1u;
  r->rd = cw_ragdoll_create(world_phys(), &def, &r->pose, &m);
  if (!r->rd) return;
  rag_live++;
  r->rd_t = 0;
  t3_vec3 v = { cw_sin(away) * 2.5f, 1.5f, cw_cos(away) * 2.5f };
  cw_ragdoll_set_velocity(r->rd, v, (t3_vec3){ cw_cos(away) * 3, 0, -cw_sin(away) * 3 });
  cw_node_set(r->feet, "active", cw_val_bool(false));
}

/* where the blade is through the live part of a blow (from three ticks before the rules' hit window to one after):
 * when the ribbon draws (the rules' window, so it shows when the blow can land; view_fixed puts it on the tip of the
 * weapon in the hand), and a point on an arc round the body by the blow's shape (a sweep left or right, a full spin, an
 * overhead, a thrust). */
static bool blade_at(const actor *a, t3_vec3 *out) {
  if (a->state != ST_ATTACK || a->atk == A_THROW) return false;
  const attack_def *d = &ATK[a->atk];
  int t0 = d->on - 3, t1 = d->off + 1;
  if (a->st_t < t0 || a->st_t > t1) return false;
  float u = (float)(a->st_t - t0) / (float)(t1 - t0), g = GEN_SCALE[a->kind];
  float r = fmaxf(1.0f, d->reach * 0.75f) * g, h = 1.15f * g, th = 0;
  switch (a->atk) {
  case A_SLASH1: case A_CLEAVE: case A_HAY: th = lerpf(1.3f, -1.3f, u); break;
  case A_SLASH2: th = lerpf(-1.3f, 1.3f, u); break;
  case A_HEAVY: case A_SPIN: th = u * CW_TAU; break;
  case A_LARIAT: th = u * CW_TAU * 3; break;
  case A_STAB: case A_BASH: r *= lerpf(0.5f, 1.0f, u); h = 1.2f * g; break;
  case A_WAVE: return false;
  default: h = lerpf(2.2f, 0.35f, u) * g, r *= 0.7f + 0.3f * cw_sin(u * CW_PI); break; /* overheads and slams */
  }
  float yw = a->yaw + th;
  *out = (t3_vec3){ a->mv.position.x + cw_sin(yw) * r, a->mv.position.y + h, a->mv.position.z + cw_cos(yw) * r };
  return true;
}


/* ── the motion recorder (debug channel): what tests/emberthrone-motion.mjs measures ──────────────────
 * "motion rec <ticks> [actor]" records the next <ticks> fixed ticks of one actor (the player by default): its state,
 * clip, speed, facing, place and its lock target, every measured bone in the model frame (rotation and origin) and the
 * cape point (the lowest middle point of its cloth, else a point carried rigidly by the chest as a skinned cape is),
 * relative to the chest. "motion get <from> <n>" returns rows; "motion info" the bone list and the row count. */
static const char *const MREC_BONES[] = { "Hips", "Spine", "Chest", "Neck", "Head", "UpperArmR", "LowerArmR", "HandR", "UpperArmL", "LowerArmL", "HandL",
                                          "UpperLegL", "LowerLegL", "FootL", "UpperLegR", "LowerLegR", "FootR" };
#define MREC_NB ((int)(sizeof MREC_BONES / sizeof *MREC_BONES))
#define MREC_MAX 1800
typedef struct { int tick, state, atk, st_t, target; char clip[16]; float speed, yaw, x, y, z, tx, ty, tz, cape[3]; float q[MREC_NB][4], p[MREC_NB][3]; } mrec_row;
static mrec_row *MREC;
static int mrec_n, mrec_want, mrec_actor, mrec_tick;
static cw_pose MREC_POSE[2];
static bool MREC_BOUND[2];
static t3_vec3 (*mrec_cape_fn)(int actor, const cw_pose *p, int chest, bool *ok);
static void mrec_sample(int i) {
  if (!MREC || mrec_n >= mrec_want) return;
  if (mrec_actor == -2) { /* the first live boss */
    int b = -1;
    for (int k = 0; k < MAXA && b < 0; k++) if (S.a[k].used && S.a[k].active && S.a[k].boss) b = k;
    if (i != b) return;
  } else if (i != mrec_actor) return;
  const actor *a = &S.a[i];
  rig *r = &RIG[i];
  if (!r->made || !r->inst) return;
  /* bound again whenever the rig is made again (a freed model's memory can come back at the same address) */
  static uint32_t bound_root;
  cw_pose *p = &MREC_POSE[0];
  if (MREC_BOUND[0] && bound_root != r->root.id) cw_pose_free(p), MREC_BOUND[0] = false;
  if (!MREC_BOUND[0]) { if (!cw_pose_bind(p, r->inst)) return; MREC_BOUND[0] = true, bound_root = r->root.id; }
  cw_pose_capture(p);
  cw_pose_update_model(p);
  mrec_row *w = &MREC[mrec_n++];
  memset(w, 0, sizeof *w);
  /* the state that chose the pose drawn: the clips advance at the end of each tick's view_fixed (anim_advance), so the
   * pose read now is the one the last tick's state asked for */
  static struct { int state, atk, st_t, target; char clip[sizeof w->clip]; bool ok; } was;
  w->tick = mrec_tick, w->state = was.ok ? was.state : a->state, w->atk = was.ok ? was.atk : a->atk, w->st_t = was.ok ? was.st_t : a->st_t;
  w->target = a->target;
  snprintf(w->clip, sizeof w->clip, "%s", was.ok ? was.clip : r->clip ? r->clip : "");
  was.state = a->state, was.atk = a->atk, was.st_t = a->st_t, was.target = a->target, was.ok = mrec_n > 1;
  snprintf(was.clip, sizeof was.clip, "%s", r->clip ? r->clip : "");
  w->speed = a->speed, w->yaw = r->drawn_yaw, w->x = r->drawn_at.x, w->y = r->drawn_at.y, w->z = r->drawn_at.z; /* (where the pose drawn stands) */
  if (a->target >= 0) { const actor *t = &S.a[a->target]; w->tx = t->mv.position.x, w->ty = t->mv.position.y + 1.5f * GEN_SCALE[t->kind], w->tz = t->mv.position.z; }
  else { /* free: the nearest foe on the hunt within 9 m and 1.8 rad of its facing (the threat; the aim measure's free look) */
    float best = 81;
    for (int k = MAXP; k < MAXA; k++) {
      const actor *o = &S.a[k];
      if (!o->used || !o->active || o->state == ST_DEAD || !o->aggro) continue;
      float dx = o->mv.position.x - a->mv.position.x, dz = o->mv.position.z - a->mv.position.z, d = dx * dx + dz * dz;
      if (d < best && fabsf(wrapf(cw_atan2(dx, dz) - a->yaw)) <= 1.8f) best = d, w->tx = o->mv.position.x, w->ty = o->mv.position.y + 1.5f * GEN_SCALE[o->kind], w->tz = o->mv.position.z;
    }
  }
  for (int b = 0; b < MREC_NB; b++) {
    int k = cw_pose_find(p, MREC_BONES[b]);
    if (k < 0) { w->q[b][3] = 1; continue; }
    t3_quat q = cw_pose_model_rotation(p, k);
    t3_vec3 o = cw_pose_model_position(p, k);
    w->q[b][0] = q.x, w->q[b][1] = q.y, w->q[b][2] = q.z, w->q[b][3] = q.w;
    w->p[b][0] = o.x, w->p[b][1] = o.y, w->p[b][2] = o.z;
  }
  int chest = cw_pose_find(p, "Chest");
  bool ok = false;
  t3_vec3 c = { 0 };
  if (mrec_cape_fn) c = mrec_cape_fn(i, p, chest, &ok);
  if (!ok && chest >= 0) { /* a skinned cape: carried by the chest */
    c = (t3_vec3){ 0, -0.6f, -0.22f };
    w->cape[0] = c.x, w->cape[1] = c.y, w->cape[2] = c.z;
  } else w->cape[0] = c.x, w->cape[1] = c.y, w->cape[2] = c.z;
}
static float LEAN_FORCE[2] = { 99, 99 }; /* "motion lean <side> <fwd>": held leans for a test (99: off) */
static float LOOK_FORCE = 999; /* "motion look <deg>": the player looks at a point that far round from its facing, fully (999: off; a test of the look) */
static bool mrec_due[MAXA]; /* sampled in view_sync, after the tick's skeleton modifiers (foot placement, the look) */
static void cmd_motion(int argc, const char **argv, cw_reply *rp) {
  if (argc >= 3 && !strcmp(argv[1], "cape")) { CAPE_TEST = atoi(argv[2]) != 0; if (!CAPE_TEST) cape_free(&RIG[0]); cw_reply_printf(rp, "{\"cape\":%d}", CAPE_TEST); return; }
  if (argc >= 4 && !strcmp(argv[1], "lean")) { LEAN_FORCE[0] = (float)atof(argv[2]), LEAN_FORCE[1] = (float)atof(argv[3]); cw_reply_printf(rp, "{\"lean\":[%g,%g]}", LEAN_FORCE[0], LEAN_FORCE[1]); return; }
  if (argc >= 3 && !strcmp(argv[1], "look")) { LOOK_FORCE = (float)atof(argv[2]); cw_reply_printf(rp, "{\"look\":%g}", LOOK_FORCE); return; }
  if (argc >= 2 && !strcmp(argv[1], "rec")) {
    mrec_want = argc >= 3 ? CW_CLAMP(atoi(argv[2]), 1, MREC_MAX) : 600;
    mrec_actor = argc >= 4 ? (!strcmp(argv[3], "boss") ? -2 : atoi(argv[3])) : 0; /* "boss": the first boss in the fight */
    if (!MREC) MREC = (mrec_row *)calloc(MREC_MAX, sizeof *MREC);
    mrec_n = 0;
    cw_reply_printf(rp, "{\"recording\":%d,\"actor\":%d}", mrec_want, mrec_actor);
    return;
  }
  if (argc >= 2 && !strcmp(argv[1], "info")) {
    cw_reply_printf(rp, "{\"rows\":%d,\"want\":%d,\"bones\":[", mrec_n, mrec_want);
    for (int b = 0; b < MREC_NB; b++) cw_reply_printf(rp, "%s\"%s\"", b ? "," : "", MREC_BONES[b]);
    cw_reply_printf(rp, "]}");
    return;
  }
  if (argc >= 4 && !strcmp(argv[1], "get")) {
    int from = CW_CLAMP(atoi(argv[2]), 0, mrec_n), n = CW_CLAMP(atoi(argv[3]), 0, mrec_n - from);
    cw_reply_printf(rp, "[");
    for (int k = 0; k < n; k++) {
      const mrec_row *w = &MREC[from + k];
      cw_reply_printf(rp, "%s[%d,%d,%d,%d,%d,\"%s\",%.4f,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f", k ? "," : "", w->tick, w->state, w->atk, w->st_t, w->target, w->clip,
                      w->speed, w->yaw, w->x, w->y, w->z, w->tx, w->ty, w->tz, w->cape[0], w->cape[1], w->cape[2]);
      for (int b = 0; b < MREC_NB; b++) cw_reply_printf(rp, ",%.5f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f", w->q[b][0], w->q[b][1], w->q[b][2], w->q[b][3], w->p[b][0], w->p[b][1], w->p[b][2]);
      cw_reply_printf(rp, "]");
    }
    cw_reply_printf(rp, "]");
    return;
  }
  cw_reply_error(rp, "motion rec <ticks> [actor] | motion info | motion get <from> <n>");
}

/* ── the blade trail recorder (debug channel): what tests/emberthrone-trail.mjs measures ──────────────────
 * "trail rec <ticks>" checks, each frame after a fixed tick the lead player's ribbon was emitting, how far the ribbon's
 * head (the point its Trail3D sampled that tick, where the ribbon is drawn from) is from the tip of the blade as the
 * frame draws it: the tip from the skeleton as drawn (after the clips advanced and the skeleton modifiers solved; the
 * right hand's model transform, the weapon where it hangs in the hand, its length along the weapon), placed in the world
 * by the figure's place and facing. (It used to read the skeleton in the same tick step that placed the ribbon, before the
 * clips advanced: the two read the same pose and agreed to the millimetre whatever the ribbon did.) "trail get" returns
 * the ticks, the mean and the largest distance (m).
 * Controls: "trail lag <n>" places the ribbon where the tip was that many frames before; "trail offset <m>" moves it
 * that far along the blade (tests/emberthrone-trail.mjs --control-cmd). */
#define TRL_LAG_MAX 8
static struct { int want, n; double sum, max; uint32_t root; bool bound; cw_pose pose; bool due; t3_vec3 head, pre; double msum, mmax; int kind, weapon, lag; float offset; int run; t3_vec3 hist[TRL_LAG_MAX + 1]; int hn; } TRL;
static float weapon_tip(int kind, int weapon) { /* the blade's tip along the weapon's +z (models/<weapon>.glb), a little in */
  const char *w = kind <= K_WARDEN && weapon == 1 ? "maul" : KIND[kind].weapon;
  return !strcmp(w, "maul") ? 0.88f : !strcmp(w, "bigaxe") ? 1.2f : !strcmp(w, "spear") ? 1.75f : !strcmp(w, "cleaver") ? 0.6f : 0.95f;
}
/* the ribbon's head this tick (the tick step; its Trail3D samples it after) */
static void trail_sample(int i, const actor *a, rig *r, bool on) {
  if (i != 0) return;
  TRL.run = on ? TRL.run + 1 : 0;
  TRL.due = TRL.run >= 2 && TRL.n < TRL.want && r->inst; /* (a ribbon of two samples or more is drawn) */
  if (TRL.due) TRL.kind = a->kind, TRL.weapon = a->weapon;
}
/* every frame: the blade's tip as this frame draws it, against the head the ribbon sampled */
static void trail_measure(void) {
  if (!TRL.due) return;
  TRL.due = false;
  rig *r = &RIG[0];
  if (!r->inst || !r->trail.id) return;
  if (TRL.bound && TRL.root != r->root.id) cw_pose_free(&TRL.pose), TRL.bound = false;
  if (!TRL.bound) { if (!cw_pose_bind(&TRL.pose, r->inst)) return; TRL.bound = true, TRL.root = r->root.id; }
  cw_pose_capture(&TRL.pose);
  cw_pose_update_model(&TRL.pose);
  int h = cw_pose_find(&TRL.pose, "HandR");
  if (h < 0) return;
  t3_vec3 m = t3_vec3_apply_mat4((t3_vec3){ 0, -0.075f, 0.015f + weapon_tip(TRL.kind, TRL.weapon) }, &TRL.pose.model[h]);
  t3_mat4 w = model_to_world(r->drawn_at, r->drawn_yaw); /* (where the pose drawn stands) */
  t3_vec3 tip = t3_vec3_apply_mat4(m, &w);
  /* the ribbon's head as its draw takes it (trail3d.c: the node's rendered world position) */
  t3_object *o = cw_node3d_object(r->trail);
  if (!o) return;
  t3_object_update_world_matrix(o, true, false);
  t3_vec3 hd = t3_mat4_get_position(&o->matrix_world), pre = TRL.pre;
  float d = sqrtf((tip.x - hd.x) * (tip.x - hd.x) + (tip.y - hd.y) * (tip.y - hd.y) + (tip.z - hd.z) * (tip.z - hd.z));
  float dm = sqrtf((tip.x - pre.x) * (tip.x - pre.x) + (tip.y - pre.y) * (tip.y - pre.y) + (tip.z - pre.z) * (tip.z - pre.z));
  TRL.n++, TRL.sum += d, TRL.max = fmax(TRL.max, d), TRL.msum += dm, TRL.mmax = fmax(TRL.mmax, dm);
}
static void cmd_trail(int argc, const char **argv, cw_reply *rp) {
  if (argc >= 3 && !strcmp(argv[1], "lag")) { TRL.lag = CW_CLAMP(atoi(argv[2]), 0, TRL_LAG_MAX), TRL.hn = 0; cw_reply_printf(rp, "{\"lag\":%d}", TRL.lag); return; }
  if (argc >= 3 && !strcmp(argv[1], "offset")) { TRL.offset = (float)atof(argv[2]); cw_reply_printf(rp, "{\"offset\":%.3f}", TRL.offset); return; }
  if (argc >= 2 && !strcmp(argv[1], "rec")) { TRL.want = argc >= 3 ? atoi(argv[2]) : 600, TRL.n = 0, TRL.sum = TRL.max = TRL.msum = TRL.mmax = 0; cw_reply_printf(rp, "{\"recording\":%d}", TRL.want); return; }
  /* (solve_*: how far the skeleton modifiers moved the tip after the ribbon was placed, reported) */
  cw_reply_printf(rp, "{\"ticks\":%d,\"mean_m\":%.3f,\"max_m\":%.3f,\"solve_mean_m\":%.3f,\"solve_max_m\":%.3f}", TRL.n, TRL.n ? TRL.sum / TRL.n : 0, TRL.max, TRL.n ? TRL.msum / TRL.n : 0, TRL.mmax);
}

/* A free reversal can put the body in reverse before the leading
 * foot lands. Shorten that step and pivot over it for a few ticks.
 * Work on the animated pose before terrain placement and spring bones. */
static void pivot_step(rig *r) {
  int tick = 13 - r->pivot_ticks;
  if (r->pivot_ticks > 0) r->pivot_ticks--;
  if (!r->bound) {
    if (!cw_pose_bind(&r->pose, cw_node3d_object(r->model))) { r->pivot_ticks = 0; return; }
    r->bound = true;
  }
  cw_pose *p = &r->pose;
  cw_pose_capture(p);
  int left = cw_pose_find(p,"FootL"), right = cw_pose_find(p,"FootR");
  if (left < 0 || right < 0) { r->pivot_ticks = 0; return; }
  if (tick == 1) {
    t3_vec3 l = cw_pose_model_position(p,left), right_pos = cw_pose_model_position(p,right);
    r->pivot_left = l.z > right_pos.z;
    t3_vec3 foot = r->pivot_left ? l : right_pos;
    /* Only redirect a descending step. Once the ankle is down, a
     * new landing point would pull the planted leg out of stance. */
    if (foot.z < .36f || foot.y < .14f || foot.y > .27f) { r->pivot_ticks = 0; return; }
    /* Aim just outside the original track. The inside foot needs
     * less lateral reach as the hip turns past the support foot. */
    bool outside = (wrapf(r->drawn_yaw-r->pivot_yaw) < 0) == r->pivot_left;
    float side = (r->pivot_left ? 1 : -1) * (outside ? .12f : .045f);
    float c = cw_cos(r->pivot_yaw), s = cw_sin(r->pivot_yaw);
    r->pivot_at.x += c*side;
    r->pivot_at.z -= s*side;
  }
  int hip = cw_pose_find(p,r->pivot_left ? "UpperLegL" : "UpperLegR");
  int knee = cw_pose_find(p,r->pivot_left ? "LowerLegL" : "LowerLegR");
  int foot = r->pivot_left ? left : right;
  if (hip < 0 || knee < 0) return;
  t3_vec3 a = cw_pose_model_position(p,foot);
  float c = cw_cos(r->drawn_yaw), s = cw_sin(r->drawn_yaw);
  float dx = r->pivot_at.x-r->drawn_at.x, dz = r->pivot_at.z-r->drawn_at.z;
  float x = c*dx-s*dz, z = s*dx+c*dz;
  x = r->pivot_left ? cw_clampf(x,.085f,.32f) : cw_clampf(x,-.32f,-.085f);
  float k = cw_clampf(tick/5.f,0,1)*cw_clampf((13-tick)/6.f,0,1);
  k *= .65f+.35f*k;
  /* An interrupted turn must also unwind without a one-frame snap. */
  float tx = (x-a.x)*k, tz = (cw_clampf(z,-.48f,.48f)-a.z)*k;
  r->pivot_dx += cw_clampf(tx-r->pivot_dx,-.11f,.11f);
  r->pivot_dz += cw_clampf(tz-r->pivot_dz,-.11f,.11f);
  if (!r->pivot_ticks && k == 0 && r->pivot_dx == 0 && r->pivot_dz == 0) return;
  t3_vec3 target = { a.x+r->pivot_dx, a.y, a.z+r->pivot_dz };
  cw_ik2_opts opts = CW_IK2_OPTS_DEFAULT;
  opts.use_end_rotation = true;
  opts.end_rotation = cw_pose_model_rotation(p,foot);
  cw_ik_two_bone(p,hip,knee,foot,target,&opts);
  cw_pose_flush(p);
}

/* the clips advance and the figures are placed at the end of the app's fixed_update (view_fixed's last step); the engine's
 * scene runner then solves the skeleton modifiers again on what they wrote (cw_skeleton_modifiers_refresh, cartwheel/ik.h
 * PIPELINE), so the look, the feet and the rest adjust this tick's pose and that is what is drawn */
static void anim_advance(void) {
  for (int i = 0; i < MAXA; i++) {
    rig *r = &RIG[i];
    if (r->root_due && r->made && r->root.id && cw_node_valid(r->root) && !r->rd && !r->still)
      cw_node3d_set_position(r->root, r->root_at), cw_node3d_set_rotation(r->root, (t3_vec3){ 0, r->root_yaw, 0 }), r->drawn_at = r->root_at, r->drawn_yaw = r->root_yaw;
    r->root_due = false;
    if (!r->adv_due) continue;
    r->adv_due = false;
    if (r->made && r->tree.id && cw_node_valid(r->tree)) {
      cw_animtree_advance(r->tree, r->adv_dt);
      if (r->pivot_ticks || r->pivot_dx || r->pivot_dz) pivot_step(r);
    }
  }
}


/* ── the hair recorder (debug channel): what tests/emberthrone-hair.mjs measures ──────────────────
 * Each tick, for one figure, from its pose as drawn (after the springs): each chain's lag, the tip from where the head
 * alone would carry it (the tip's place at rest turned and moved with the head: the old rig, whose hair was skinned to
 * the head), in the model's frame; and how deep any of the chain's moving joints, or the point halfway between two of
 * them, is inside the skull, the jaw, the neck or the shoulders (the same capsules the springs keep it out of, placed
 * from the pose; negative: clear by that much). "hair rec <ticks> [actor]", "hair get <from> <n>", "hair info" (the
 * chains, each one's clearance at rest); the test switches: "hair wear <kind>", "hair springs 0|1", "hair collide 0|1",
 * "hair damping <1/s>" (-1: each kind's own). */
#define HREC_MAX 1800
typedef struct { int tick, state; float speed, yaw, hyaw; float lag[SWING_MAXC][3], depth[SWING_MAXC], rigid[SWING_MAXC]; t3_vec3 at, head; float us; int deep[SWING_MAXC]; } hrec_row; /* us: the figure's skeleton modifiers' time that tick (host clock, a profile only); head: the head's joint in the model (the figure's own idle motion, which the hair hangs from) */
static hrec_row *HREC;
static int hrec_n, hrec_want, hrec_actor = -1;
/* the whole skeleton as drawn (each bone's model-space matrix, its first three rows), every hpose_every-th recorded tick
 * ("hair rec <ticks> <actor> <every>"; 0: none): the figure's own meshes skinned from it outside the cart
 * (tests/emberthrone-hair.mjs measures the visible legs against the robe's cloth that way) */
#define HPOSE_MAXB 128
static float *HPREC;
static int hpose_every, hpose_n, hpose_nb, hpose_tick[HREC_MAX];
static cw_pose HPOSE;
static uint32_t HPOSE_ROOT;
static bool HPOSE_BOUND;
static t3_vec3 qv(t3_quat q, t3_vec3 v) {
  float tx = 2 * (q.y * v.z - q.z * v.y), ty = 2 * (q.z * v.x - q.x * v.z), tz = 2 * (q.x * v.y - q.y * v.x);
  return (t3_vec3){ v.x + q.w * tx + (q.y * tz - q.z * ty), v.y + q.w * ty + (q.z * tx - q.x * tz), v.z + q.w * tz + (q.x * ty - q.y * tx) };
}
static float seg_depth(t3_vec3 x, t3_vec3 a, t3_vec3 b, float r) {
  t3_vec3 ab = { b.x - a.x, b.y - a.y, b.z - a.z };
  float ll = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z, t = ll > 0 ? ((x.x - a.x) * ab.x + (x.y - a.y) * ab.y + (x.z - a.z) * ab.z) / ll : 0;
  t = cw_clampf(t, 0, 1);
  float dx = x.x - a.x - ab.x * t, dy = x.y - a.y - ab.y * t, dz = x.z - a.z - ab.z * t;
  return r - sqrtf(dx * dx + dy * dy + dz * dz);
}
static int HAIR_DEEP_SHAPE[SWING_MAXC]; /* which shape each chain went deepest into on the last probe (HS_* x 10 + the point) */
static void chain_bone(char *nm, size_t n, const char *chain, int j, int bones) {
  if (j == bones) snprintf(nm, n, "%s_end", chain); else snprintf(nm, n, "%s%d", chain, j);
}
/* every chain of a figure posed as p (model space), in SWING order: each tip's lag from where its parent bone alone
 * carries it (a chain's bones have no turn of their own at rest, so the carried chain is its bones' own offsets in the
 * parent's frame), and each chain's depth in its group's shapes as posed and as carried (the old rig's). A chain's depth
 * is its moving joints' and the points halfway between them; a garment's (skirt) is its surface: the panel from the
 * chain to the next one sampled five by five between each two levels of joints (the last chain of an open coat, its
 * own line). */
static bool hair_probe(int kind, const cw_pose *p, float lag[][3], float depth[], float rigid[], float *hyaw) {
  if (!SWING[kind][0].node || !SWING_GEO[kind].ok) return false;
  int ih = cw_pose_find(p, "Head");
  if (ih < 0) return false;
  if (hyaw) { t3_vec3 f = qv(cw_pose_model_rotation(p, ih), (t3_vec3){ 0, 0, 1 }); *hyaw = cw_atan2(f.x, f.z); }
  t3_vec3 sa[HS_N], sb[HS_N];
  for (int k = 0; k < HS_N; k++) {
    int b = cw_pose_find(p, SWING_SHAPE[k].bone);
    if (b < 0) return false;
    t3_quat q = cw_pose_model_rotation(p, b);
    t3_vec3 o = cw_pose_model_position(p, b), va = qv(q, SWING_GEO[kind].a[k]), vb = qv(q, SWING_GEO[kind].b[k]);
    sa[k] = (t3_vec3){ o.x + va.x, o.y + va.y, o.z + va.z }, sb[k] = (t3_vec3){ o.x + vb.x, o.y + vb.y, o.z + vb.z };
  }
  int ci = 0;
  for (int gi = 0; gi < SWING_MAXG && SWING[kind][gi].node; gi++) {
    const swing_def *h = &SWING[kind][gi];
    static t3_vec3 PT[2][8][6]; /* [posed, carried][chain][joint 0 (the root's head) .. bones (the tip)] */
    const int nj = h->bones + 1;
    for (int c = 0; c < h->n; c++) {
      char nm[24];
      t3_vec3 off = { 0, 0, 0 };
      int par = -1;
      for (int j = 0; j < nj && j < 6; j++) {
        chain_bone(nm, sizeof nm, h->chain[c], j, h->bones);
        int b = cw_pose_find(p, nm);
        if (b < 0) return false;
        if (!j) par = p->parent[b];
        off.x += p->pos[b].x, off.y += p->pos[b].y, off.z += p->pos[b].z;
        PT[0][c][j] = cw_pose_model_position(p, b), PT[1][c][j] = t3_vec3_apply_mat4(off, &p->model[par]);
      }
    }
    for (int c = 0; c < h->n && ci < SWING_MAXC; c++, ci++) {
      const t3_vec3 *tp = PT[0][c], *tr = PT[1][c];
      if (lag) lag[ci][0] = tp[nj - 1].x - tr[nj - 1].x, lag[ci][1] = tp[nj - 1].y - tr[nj - 1].y, lag[ci][2] = tp[nj - 1].z - tr[nj - 1].z;
      const int nx = h->skirt && (h->skirt[0] == 'R' || c + 1 < h->n) ? (c + 1) % h->n : -1; /* the next chain across the panel */
      for (int pass = 0; pass < 2; pass++) {
        const t3_vec3 *q = PT[pass][c], *q2 = nx >= 0 ? PT[pass][nx] : NULL;
        float d = -1;
        for (int j = h->skirt ? 0 : 1; j + (h->skirt ? 1 : 0) < nj; j++) {
          const int nu = h->skirt ? 5 : (j + 1 < nj ? 2 : 1), nv = q2 ? 5 : 1;
          for (int u = 0; u < nu; u++)
            for (int v = 0; v < nv; v++) {
              float s = h->skirt ? (float)u / 4 : (float)u / 2, t = nv > 1 ? (float)v / 4 : 0;
              t3_vec3 a = q[j], b = j + 1 < nj ? q[j + 1] : q[j];
              t3_vec3 x = { a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s };
              if (q2) {
                t3_vec3 a2 = q2[j], b2 = q2[j + 1], y = { a2.x + (b2.x - a2.x) * s, a2.y + (b2.y - a2.y) * s, a2.z + (b2.z - a2.z) * s };
                x = (t3_vec3){ x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t };
              }
              if (h->skirt && j == 0 && s == 0) continue; /* (the hips' ring, where the garment is sewn on) */
              for (int k = 0; k < HS_N; k++) {
                if (!(h->shapes & HSB(k))) continue;
                float e = seg_depth(x, sa[k], sb[k], SWING_GEO[kind].r[k]);
                if (e > d) { d = e; if (!pass) HAIR_DEEP_SHAPE[ci] = k * 10 + (j < 9 ? j : 9); }
              }
            }
        }
        if (pass && rigid) rigid[ci] = d;
        if (!pass && depth) depth[ci] = d;
      }
    }
  }
  return true;
}
static float hair_lag_of(const float l[3]) { return sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]); }
static void hair_sample(int i) {
  rig *r = &RIG[i];
  if (!r->made || !r->inst || !r->swing[0].id) return;
  if (HPOSE_BOUND && HPOSE_ROOT != r->root.id) cw_pose_free(&HPOSE), HPOSE_BOUND = false;
  if (!HPOSE_BOUND) { if (!cw_pose_bind(&HPOSE, r->inst)) return; HPOSE_BOUND = true, HPOSE_ROOT = r->root.id; }
  cw_pose_capture(&HPOSE);
  cw_pose_update_model(&HPOSE);
  float lag[SWING_MAXC][3] = { { 0 } }, depth[SWING_MAXC] = { 0 }, rigid[SWING_MAXC] = { 0 }, hy = 0;
  if (!hair_probe(r->kind, &HPOSE, lag, depth, rigid, &hy)) return;
  float worst = 0, deep = -1;
  for (int c = 0; c < swing_chains(r->kind); c++) worst = fmaxf(worst, hair_lag_of(lag[c])), deep = fmaxf(deep, depth[c]);
  VST.hair_lag = worst * 1000, VST.hair_clip = deep * 1000;
  if (!HREC || hrec_n >= hrec_want || i != hrec_actor) return;
  const actor *a = &S.a[i];
  hrec_row *w = &HREC[hrec_n++];
  memset(w, 0, sizeof *w);
  w->tick = mrec_tick, w->state = a->state, w->speed = a->speed, w->yaw = r->drawn_yaw, w->hyaw = wrapf(r->drawn_yaw + hy), w->at = r->drawn_at, w->us = cw_skeleton_last_us(r->model);
  { int ih = cw_pose_find(&HPOSE, "Head"); if (ih >= 0) w->head = cw_pose_model_position(&HPOSE, ih); }
  memcpy(w->deep, HAIR_DEEP_SHAPE, sizeof w->deep);
  memcpy(w->lag, lag, sizeof lag), memcpy(w->depth, depth, sizeof depth), memcpy(w->rigid, rigid, sizeof rigid);
  if (hpose_every > 0 && (hrec_n - 1) % hpose_every == 0 && hpose_n < HREC_MAX) {
    if (!HPREC) HPREC = (float *)calloc((size_t)HREC_MAX * HPOSE_MAXB * 12, sizeof *HPREC);
    hpose_nb = HPOSE.count < HPOSE_MAXB ? HPOSE.count : HPOSE_MAXB;
    float *o = HPREC + (size_t)hpose_n * HPOSE_MAXB * 12;
    for (int b = 0; b < hpose_nb; b++)
      for (int row = 0; row < 3; row++)
        for (int col = 0; col < 4; col++) o[b * 12 + row * 4 + col] = HPOSE.model[b].e[col * 4 + row];
    hpose_tick[hpose_n++] = w->tick;
  }
}
static void hair_apply(void) { /* the switches onto every figure's springs as they are */
  for (int i = 0; i < MAXA; i++) {
    rig *r = &RIG[i];
    if (!r->made) continue;
    for (int gi = 0; gi < SWING_MAXG; gi++) {
      cw_node sb = r->swing[gi];
      if (!sb.id || !cw_node_valid(sb)) continue;
      swing_settings(sb, &SWING[r->kind][gi]);
    }
  }
}
static void cmd_hair(int argc, const char **argv, cw_reply *rp) {
  if (argc >= 3 && !strcmp(argv[1], "wear")) { HAIR_WEAR = atoi(argv[2]) >= 0 && atoi(argv[2]) < K_KINDS ? atoi(argv[2]) : -1; cw_reply_printf(rp, "{\"wear\":%d}", HAIR_WEAR); return; }
  if (argc >= 3 && !strcmp(argv[1], "springs")) { HAIR_OFF = atoi(argv[2]) == 0; cw_reply_printf(rp, "{\"springs\":%d}", !HAIR_OFF); return; }
  if (argc >= 3 && !strcmp(argv[1], "collide")) { HAIR_COLLIDE = atoi(argv[2]) != 0; hair_apply(); cw_reply_printf(rp, "{\"collide\":%d}", HAIR_COLLIDE); return; }
  if (argc >= 3 && !strcmp(argv[1], "skirt")) { HAIR_SKIRT = atoi(argv[2]) != 0; hair_apply(); cw_reply_printf(rp, "{\"skirt\":%d}", HAIR_SKIRT); return; }
  if (argc >= 3 && !strcmp(argv[1], "soft")) { HAIR_SOFT = atoi(argv[2]) != 0; hair_apply(); cw_reply_printf(rp, "{\"soft\":%d}", HAIR_SOFT); return; }
  if (argc >= 3 && !strcmp(argv[1], "relief")) {
    float scale = (float)atof(argv[2]);
    int n = 0;
    for (int i = 0; i < MAXA; i++) if (RIG[i].made && RIG[i].inst) n += robe_relief(RIG[i].inst, scale);
    cw_reply_printf(rp, "{\"relief\":%g,\"materials\":%d}", scale, n);
    return;
  }
  if (argc >= 3 && !strcmp(argv[1], "clothshadow")) { /* every figure's double-sided material's shadow side (-1 its own: both, 0 front, 1 back, 2 both; shadow2: -1) */
    int v = atoi(argv[2]), n = 0;
    for (int i = 0; i < MAXA; i++) if (RIG[i].made && RIG[i].inst) n += cloth_shadow_side(RIG[i].inst, v);
    cw_reply_printf(rp, "{\"clothshadow\":%d,\"materials\":%d}", v, n);
    return;
  }
  if (argc >= 4 && !strcmp(argv[1], "sunbias")) { /* the sun's shadow bias and normal bias (tests/emberthrone-hair.mjs shadow2: 0 0) */
    cw_node sun = cw_node_get(V_world, "Sun");
    cw_node_set(sun, "shadow_bias", cw_val_float((float)atof(argv[2])));
    cw_node_set(sun, "shadow_normal_bias", cw_val_float((float)atof(argv[3])));
    cw_reply_printf(rp, "{\"sunbias\":[%g,%g]}", atof(argv[2]), atof(argv[3]));
    return;
  }
  if (argc >= 3 && !strcmp(argv[1], "damping")) { HAIR_DAMP = (float)atof(argv[2]); hair_apply(); cw_reply_printf(rp, "{\"damping\":%g}", HAIR_DAMP); return; }
  if (argc >= 2 && !strcmp(argv[1], "rec")) {
    hrec_want = argc >= 3 ? CW_CLAMP(atoi(argv[2]), 1, HREC_MAX) : 600;
    hrec_actor = argc >= 4 ? atoi(argv[3]) : 0;
    if (!HREC) HREC = (hrec_row *)calloc(HREC_MAX, sizeof *HREC);
    hrec_n = 0, hpose_n = 0, hpose_every = argc >= 5 ? CW_CLAMP(atoi(argv[4]), 0, 60) : 0;
    cw_reply_printf(rp, "{\"recording\":%d,\"actor\":%d}", hrec_want, hrec_actor);
    return;
  }
  if (argc >= 2 && !strcmp(argv[1], "info")) {
    int a = hrec_actor >= 0 ? hrec_actor : 0, kind = RIG[a].made ? RIG[a].kind : -1, n = 0;
    cw_reply_printf(rp, "{\"rows\":%d,\"want\":%d,\"kind\":%d,\"springs\":%d,\"collide\":%d,\"damping\":%g,\"chains\":[", hrec_n, hrec_want, kind, !HAIR_OFF, HAIR_COLLIDE, HAIR_DAMP);
    for (int gi = 0; kind >= 0 && gi < SWING_MAXG && SWING[kind][gi].node; gi++)
      for (int c = 0; c < SWING[kind][gi].n; c++) cw_reply_printf(rp, "%s{\"name\":\"%s\",\"group\":\"%s\",\"bones\":%d}", n++ ? "," : "", SWING[kind][gi].chain[c], SWING[kind][gi].node, SWING[kind][gi].bones);
    cw_reply_printf(rp, "],\"shapes\":[");
    for (int k = 0; k < HS_N; k++) cw_reply_printf(rp, "%s\"%s\"", k ? "," : "", SWING_SHAPE[k].name);
    cw_value v;
    int resets = 0;
    for (int gi = 0; gi < SWING_MAXG; gi++) if (RIG[a].made && RIG[a].swing[gi].id && cw_node_get_prop(RIG[a].swing[gi], "resets", &v)) resets += (int)v.i;
    cw_reply_printf(rp, "],\"active\":%d,\"resets\":%d}", RIG[a].made ? RIG[a].hair_on : 0, resets);
    return;
  }
  if (argc >= 4 && !strcmp(argv[1], "get")) {
    int from = CW_CLAMP(atoi(argv[2]), 0, hrec_n), n = CW_CLAMP(atoi(argv[3]), 0, hrec_n - from);
    int a = hrec_actor >= 0 ? hrec_actor : 0, nc = RIG[a].made ? swing_chains(RIG[a].kind) : 0;
    cw_reply_printf(rp, "[");
    for (int k = 0; k < n; k++) {
      const hrec_row *w = &HREC[from + k];
      cw_reply_printf(rp, "%s[%d,%d,%.4f,%.5f,%.5f,%.4f,%.4f,%.4f,%.2f", k ? "," : "", w->tick, w->state, w->speed, w->yaw, w->hyaw, w->at.x, w->at.y, w->at.z, w->us);
      for (int c = 0; c < nc; c++) cw_reply_printf(rp, ",%.5f,%.5f,%.5f,%.5f,%.5f,%d", w->lag[c][0], w->lag[c][1], w->lag[c][2], w->depth[c], w->rigid[c], w->deep[c]);
      cw_reply_printf(rp, ",%.6f,%.6f,%.6f]", w->head.x, w->head.y, w->head.z); /* (after the chains) */
    }
    cw_reply_printf(rp, "]");
    return;
  }
  if (argc >= 2 && !strcmp(argv[1], "bones")) { /* the recorded skeleton's bone names, in the order "hair pose" gives them */
    int a = hrec_actor >= 0 ? hrec_actor : 0;
    cw_reply_printf(rp, "{\"poses\":%d,\"every\":%d,\"bones\":[", hpose_n, hpose_every);
    for (int b = 0; RIG[a].made && HPOSE_BOUND && b < hpose_nb; b++) cw_reply_printf(rp, "%s\"%s\"", b ? "," : "", HPOSE.name[b] ? HPOSE.name[b] : "");
    cw_reply_printf(rp, "]}");
    return;
  }
  if (argc >= 3 && !strcmp(argv[1], "pose")) { /* "hair pose <row>": [tick, then each bone's 3x4 model matrix by rows] */
    int k = atoi(argv[2]);
    if (k < 0 || k >= hpose_n) { cw_reply_error(rp, "hair pose: no such row"); return; }
    const float *o = HPREC + (size_t)k * HPOSE_MAXB * 12;
    cw_reply_printf(rp, "[%d", hpose_tick[k]);
    for (int q = 0; q < hpose_nb * 12; q++) cw_reply_printf(rp, ",%.5f", o[q]);
    cw_reply_printf(rp, "]");
    return;
  }
  cw_reply_error(rp, "hair rec <ticks> [actor] [pose every] | bones | pose <row> | info | get <from> <n> | wear <kind> | springs 0|1 | collide 0|1 | damping <1/s> | soft 0|1 | skirt 0|1");
}

/* the rig follows its actor, once per fixed tick (main.c calls it after the rules) */
/* the blade's ribbon: from the tip of the weapon in the hand as the tick draws it, through the live part of the blow
 * (the rules' hit window, a few ticks either side). Placed at the end of the tick step, after the clips advanced and the
 * skeleton modifiers solved. (Placed before the clips advanced, it trailed the drawn blade by a tick, up to a metre and a
 * half in a fast cut; placed after the clips but before the modifiers, by 13 cm on average.) */
static bool trail_on[MAXA];
static void trail_place(void) {
  for (int i = 0; i < MAXA; i++) {
    rig *r = &RIG[i];
    const actor *a = &S.a[i];
    if (!r->trail.id) continue;
    bool on = trail_on[i];
    t3_object *hand = on && r->inst ? (view_bones_old() ? t3_object_get_by_name(r->inst, "HandR") : r->b_hand_r) : NULL, *wp = NULL;
    if (hand) for (int c = 0; c < hand->child_count; c++) if (hand->children[c]->visible) wp = hand->children[c];
    t3_vec3 bp = { 0 };
    if (wp) {
      t3_object_update_world_matrix(wp, true, false);
      bp = t3_vec3_apply_mat4((t3_vec3){ 0, 0, weapon_tip(a->kind, a->weapon) + (i == 0 ? TRL.offset : 0) }, &wp->matrix_world);
      if (i == 0) TRL.pre = bp;
      if (i == 0 && TRL.lag) { /* the control: where the tip was TRL.lag ticks before */
        for (int k = TRL_LAG_MAX; k > 0; k--) TRL.hist[k] = TRL.hist[k - 1];
        TRL.hist[0] = bp;
        if (TRL.hn < TRL_LAG_MAX + 1) TRL.hn++;
        bp = TRL.hist[CW_MIN(TRL.lag, TRL.hn - 1)];
      }
    }
    on = on && wp;
    if (on) cw_node3d_set_position(r->trail, bp);
    cw_node_set(r->trail, "emitting", cw_val_bool(on));
    trail_sample(i, a, r, on);
  }
}

/* The figures' detail levels (the engine's pick for each mesh by its size on screen, cw_gltf_instance_auto_lod) are
 * picked once a frame after the scene is drawn (view_lod: the app draws over it), for the next frame's picture. The
 * pick brings every bone of the figure up to date first, about a hundred objects, and most figures are hidden (out
 * of range, not yet met): only the shown ones are picked each frame, and a hidden one the tick it is shown again,
 * from the camera and the figure as the last frame's pick would have read them (nothing has written either since:
 * the nodes write their objects after the tick), so it shows at the level it would have had.
 * ADV_PROBE_LOD_ALL=1 (a perf probe and a control): every made figure every frame, as before. */
static cw_node LOD_CAM;
static int LOD_HEIGHT;
int view_lod_picks; /* view.lod_picks: the figures picked since the start (tests/emberthrone-lod.mjs) */
static bool lod_all(void) {
  static int all = -1;
  if (all < 0 && cw_frame_index() > 0) all = cw_test_env("ADV_PROBE_LOD_ALL") != NULL; /* (a cart host delivers the env request by then) */
  return all != 0;
}
/* Model owns the skeleton modifiers. The animation tree is a sibling:
 * keep its state, the controller and combat timing independent of drawing.
 * Wake beyond the 45 m draw distance so foot placement can settle. */
int view_sleeping;
static void rig_sleep(rig *r, bool sleep) {
  static int always = -1;
  if (always < 0 && cw_frame_index() > 0) always = cw_test_env("ADV_PROBE_ALL_IK") != NULL;
  if (always) sleep = false;
  if (r->sleeping != sleep) {
    cw_node_set_pause_mode(r->model, sleep ? CW_PAUSE_DISABLED : CW_PAUSE_INHERIT);
    r->sleeping = sleep;
  }
  view_sleeping += sleep;
}
static void lod_shown(const rig *r) {
  if (lod_all() || !r->inst || !LOD_CAM.id || !cw_node_valid(LOD_CAM) || !cw_node_valid(r->root)) return;
  const t3_object *o = cw_node3d_object(r->root);
  const t3_camera *c = cw_camera3d_t3(LOD_CAM);
  if (!o || o->visible || !c) return; /* (shown already: the frame's pick has it) */
  cw_gltf_instance_auto_lod(r->inst, c, (float)LOD_HEIGHT, 1.5f);
  view_lod_picks++;
}
/* Keep a small, high-detail patch around the crossing. Only actors
 * intersecting the water line disturb it, once per fixed tick. */
static void marsh_wakes(void) {
  if (!V_water.id || S.region != RG_MARSH || S.state != GS_PLAY) return;
  t3_vec3 eye = S.a[0].mv.position;
  cw_water_ripple_follow(V_water, eye.x, eye.z);
  for (int i = 0; i < MAXA; i++) {
    const actor *a = &S.a[i];
    if (!a->used || !a->active || a->state == ST_DEAD) continue;
    t3_vec3 p = a->mv.position, v = a->mv.velocity;
    if (p.y > MARSH_WATER || p.y < MARSH_WATER-1.85f || dist2(p.x,p.z,eye.x,eye.z) > 121) continue;
    float speed = sqrtf(v.x*v.x+v.z*v.z);
    if (speed < .2f) continue;
    float strength = cw_clampf(speed*.2f,0,1);
    float radius = .28f + cw_clampf(MARSH_WATER-p.y,0,1)*.15f;
    float foot = cw_sin((S.tick+i*7)*.17f);
    float dx = v.z/speed*.14f*foot, dz = -v.x/speed*.14f*foot;
    cw_water_wake(V_water,p.x+dx,p.z+dz,v.x,v.z,radius,.009f*strength,.085f*strength*foot*foot);
  }
}

void view_fixed(void) {
  static bool mrec_cmd;
  if (!mrec_cmd) {
    cw_debug_command("motion", "motion rec <ticks> [actor] | info | get <from> <n>: the motion recorder (tests/emberthrone-motion.mjs)", cmd_motion);
    cw_debug_command("hair", "hair rec <ticks> [actor] | info | get <from> <n> | wear <kind> | springs 0|1 | collide 0|1 | damping <1/s> | soft 0|1 | skirt 0|1 | relief <scale> | clothshadow <side> | sunbias <bias> <normal>: the hair's springs, the cloth's shadow (tests/emberthrone-hair.mjs)", cmd_hair);
    mrec_cmd = true;
  }
  static bool frm_cmd;
  if (!frm_cmd) cw_debug_command("framing", "framing rec <frames> | get | off 0|1: the lock-on framing recorder (tests/emberthrone-lockon.mjs); off 1, its control: the lock-on camera without its framing", cmd_framing), frm_cmd = true;
  static bool trl_cmd;
  if (!trl_cmd) cw_debug_command("trail", "trail rec <ticks> | get | lag <ticks> | offset <m>: the blade trail recorder (tests/emberthrone-trail.mjs); lag and offset, its controls: the ribbon behind or off the tip", cmd_trail), trl_cmd = true;
  mrec_tick++;
  movers_tick();
  marsh_wakes();
  VST.rigs = VST.drawn = view_sleeping = 0;
  memset(trail_on, 0, sizeof trail_on);
  for (int i = 0; i < MAXA; i++) {
    const actor *a = &S.a[i];
    rig *r = &RIG[i];
    if (!a->used || (!a->active && i >= MAXP)) {
      if (r->made && cw_node_valid(r->root)) {
        rig_sleep(r, true);
        cw_node_set(r->root, "visible", cw_val_bool(false));
      }
      if (r->made) cape_free(r);
      if (r->made && r->trail.id) cw_node_set(r->trail, "emitting", cw_val_bool(false));
      if (r->rd && (!a->used || !a->active)) cw_ragdoll_destroy(r->rd), r->rd = NULL, rag_live--;
      if (r->made && !a->used) r->still = false;
      continue;
    }
    const int want = i == 0 && HAIR_WEAR >= 0 ? HAIR_WEAR : a->kind; /* (a test's figure: "hair wear") */
    bool made_now = false;
    if (!r->made || r->kind != want || r->role != a->role || (a->kind >= K_RAIDER && a->kind <= K_LANCER && r->region != a->region)) {
      if (r->made && cw_node_valid(r->root)) cw_node_free(r->root);
      if (r->made && r->trail.id && cw_node_valid(r->trail)) cw_node_free(r->trail);
      rig_make(i, want);
      if (!r->made) continue;
      made_now = true;
    }
    VST.rigs++;
    static int nochars = -1;
    if (nochars < 0) nochars = getenv("ADV_PROBE_NOCHARS") != NULL;
    float range2 = dist2(a->mv.position.x, a->mv.position.z, S.cam_pos.x, S.cam_pos.z);
    rig_sleep(r, i >= MAXP && range2 > 50 * 50);
    bool near = !nochars && (i < MAXP || range2 < 45 * 45); /* farther than 45 m a foe is a few pixels in the haze */
    bool lurk = a->role == R_LURKER && (a->state == ST_IDLE_HOME || a->state == ST_ROAR);
    /* a lurker waiting in a pool: only its head and shoulders above the water, still (it cannot be locked or struck
     * until it rises: the rules say so; the player sees what waits there) */
    const float sunk = 1.35f * GEN_SCALE[a->kind];
    if (near && !made_now) lod_shown(r); /* (before the node shows it: view_lod) */
    cw_node_set(r->root, "visible", cw_val_bool(near));
    { /* the cape only while it is seen, hung again after a jump (a respawn, a teleport) */
      t3_vec3 p = a->mv.position;
      float j = dist2(p.x, p.z, r->last_pos.x, r->last_pos.z);
      if (!near || j > 3 * 3) cape_free(r);
      if (near) cape_make(r);
      r->last_pos = p;
    }
    VST.drawn += near;
    { /* a foe casts the sun's shadow only near the camera (the cascades reach 40 m; a far caster redraws them for a
       * shadow a few pixels long) */
      int sh = i < MAXP || range2 < 24 * 24;
      if (r->inst && sh != r->shadow) cast_shadows(r->inst, sh), r->shadow = sh;
    }
    /* The Guide is outside the combat roster. Listen while the rules
     * are paused, then blend back into guard as control returns. */
    t3_vec3 guide_eye;
    bool listening = i == 0 && tale_intro_guide(&guide_eye);
    bool newst = a->state != r->last_state || a->st_t < r->last_st_t || (a->state == ST_ATTACK && a->atk != r->last_atk);
    if (a->state != ST_DEAD && (r->rd || r->still)) { /* back up (a rest, a respawn) */
      if (r->rd) cw_ragdoll_destroy(r->rd), r->rd = NULL, rag_live--;
      r->still = false;
      cw_node_set(r->feet, "active", cw_val_bool(true));
    }
    if (!r->rd && !r->still) {
      t3_vec3 at = a->mv.position;
      if (lurk && a->state == ST_IDLE_HOME) at.y -= sunk;
      if (lurk && a->state == ST_ROAR) { float k = 1 - (float)a->st_t / (float)CW_MAX(1, a->st_len); at.y -= sunk * k * k; } /* rising out of the water */
      /* placed with its pose at the end of the tick (anim_advance): the figure's place and its pose change together; a figure
       * just made is placed now */
      /* the facing drawn turns at most half a radian a tick: the rules turn a body at once (a roll's way, a cut's foe), the
       * figure swings round over two or three ticks rather than in one */
      float facing_yaw = a->yaw;
      if (listening) {
        float toward = cw_atan2(guide_eye.x - at.x, guide_eye.z - at.z);
        facing_yaw += .45f * wrapf(toward - facing_yaw);
      }
      float dy = wrapf(facing_yaw - r->drawn_yaw);
      r->root_at = at, r->root_yaw = wrapf(r->drawn_yaw + cw_clampf(dy, -0.5f, 0.5f)), r->root_due = true;
      if (r->fresh) cw_node3d_set_position(r->root, at), cw_node3d_set_rotation(r->root, (t3_vec3){ 0, a->yaw, 0 }), r->drawn_at = at, r->drawn_yaw = a->yaw;
    }
    float sc = 1;
    float sp = a->speed;
    bool resting = false, lying = false;
    switch (a->state) {
    case ST_MOVE: case ST_IDLE_HOME:
      /* a blow plays out (its follow-through and settle) while the body stands; moving off fades it */
      if (r->act >= 0 && (r->act >= ACT_ATTACKS || sp > 0.6f || !act_on(r)) && r->act != act_index("rise")) act_stop(r);
      if (r->act == act_index("rise") && sp > 0.6f) act_stop(r);
      break;
    case ST_ATTACK: {
      const attack_def *d = &ATK[a->atk];
      /* the shield bearer's shove has its own clip (the rules share the lunge's); the overheads share one (the slinger's
       * throw, the bosses' hammer), and the bosses' spin is the heavy */
      const char *c = a->atk == A_BASH ? "bash" : a->atk == A_THROW || !strcmp(d->clip, "hammer") ? "slam" : !strcmp(d->clip, "spin") ? "heavy" : d->clip;
      float st = strike_time(c);
      sc = st / ((float)d->on / TPS);
      play(r, c, 0.08f, sc, newst);
      break;
    }
    case ST_DODGE: { const char *c = a->dodge_dir ? "backstep" : "roll"; play(r, c, 0.06f, clip_len(a->kind, c) / ((float)CW_MAX(1, a->st_len) / TPS), newst); break; }
    case ST_HURT: play(r, a->st_len > 24 ? "hit_hard" : "hit", 0.06f, 1, newst); break;
    case ST_DOWN: {
      /* the fall fills the time before the get-up, the get-up its 54 ticks */
      int fall = CW_MAX(1, a->st_len - 54);
      bool up = a->st_t >= fall;
      play(r, up ? "getup" : "knockdown", 0.12f, clip_len(a->kind, up ? "getup" : "knockdown") / ((float)(up ? 54 : fall) / TPS), newst || (up && r->act != act_index("getup")));
      lying = !up;
      break;
    }
    case ST_DRINK: play(r, "drink", 0.15f, clip_len(a->kind, "drink") / (54.0f / TPS), newst); break;
    case ST_ACT: {
      const char *c = a->atk < 0 ? "rise" : g_obj[a->atk].kind == OB_CHEST ? "pickup" : "push";
      play(r, c, 0.15f, clip_len(a->kind, c) / ((float)CW_MAX(1, a->st_len) / TPS), newst);
      break;
    }
    case ST_REST:
      if (a->st_t < 36) play(r, "kneel", 0.2f, clip_len(a->kind, "kneel") / (36.0f / TPS), newst);
      resting = true;
      break;
    case ST_ROAR: if (lurk) play(r, "getup", 0.15f, 1, newst); else play(r, "roar", 0.15f, clip_len(a->kind, "roar") / ((float)CW_MAX(1, a->st_len) / TPS), newst); break;
    case ST_DEAD:
      if (newst && !r->rd && !r->still) {
        rag_start(r, a, a->last_hit_by >= 0 ? cw_atan2(a->mv.position.x - S.a[a->last_hit_by].mv.position.x, a->mv.position.z - S.a[a->last_hit_by].mv.position.z) : a->yaw + CW_PI);
        if (!r->rd) play(r, "knockdown", 0.1f, 1, true);
      }
      lying = !r->rd;
      break;
    }
    if (r->tree.id) {
      cw_node t = r->tree;
      /* the locomotion: the velocity in the body's frame (x its left), the stand-to-run speed, armed or not */
      float cy = cw_cos(a->yaw), sy = cw_sin(a->yaw), vx = a->mv.velocity.x, vz = a->mv.velocity.z;
      float lx = vx * cy - vz * sy, lz = vx * sy + vz * cy;
      float lsp = sqrtf(lx * lx + lz * lz);
      if (lsp > 1e-3f && sp > 0) lx *= sp / lsp, lz *= sp / lsp; else lx = lz = 0;
      if (a->state != ST_MOVE && a->state != ST_IDLE_HOME) lx = lz = 0, sp = 0;
      bool facing = (i < MAXP && a->target >= 0) || (i >= MAXP && a->aggro && !a->token);
      if (!facing) lz = sp, lx = 0; /* running free it faces the way it goes */
      /* Player movement responds on the first tick. Pass through the
       * walk over a few ticks instead of spending a second catching up.
       * Ease away from the planted stand, then catch up on the first
       * stride. Preserve lateral steps and action recoveries. */
      static int slow_blend = -1;
      if (slow_blend < 0) slow_blend = getenv("ADV_PROBE_SLOWBLEND") != NULL;
      bool quick = i < MAXP && !slow_blend && !facing && a->state == ST_MOVE;
      /* Synced walks advance even at zero weight. Leave a settled stand
       * on the same foot regardless of how long the player waited. */
      static int no_phase = -1;
      if (no_phase < 0) no_phase = getenv("ADV_PROBE_NOPHASE") != NULL;
      bool launch = quick && !no_phase && r->bs < .025f && sp > .5f && r->last_state == ST_MOVE;
      if (launch) cw_animtree_sm_start(t, r->gait, "stride");
      float k = quick ? .30f : .2f;
      float up = quick ? .14f + .54f * cw_clampf((r->bs - .7f) / .85f, 0, 1) : .08f;
      float dn = quick ? .58f : .2f;
      float tx = (lx - r->bx) * k, ty = (lz - r->by) * k, ts = (sp - r->bs) * k;
      bool faster = fabsf(lx) + fabsf(lz) > fabsf(r->bx) + fabsf(r->by);
      r->bx += cw_clampf(tx, faster ? -up : -dn, faster ? up : dn), r->by += cw_clampf(ty, faster ? -up : -dn, faster ? up : dn);
      r->bs += cw_clampf(ts, -dn, up);
      cw_animtree_set_param(t, "mx", r->bx);
      cw_animtree_set_param(t, "my", r->by);
      cw_animtree_set_param(t, "speed", r->bs);
      /* past the run's own speed the cycle runs faster (no sliding feet) */
      float rate = r->bs > r->gv[1] ? cw_clampf(r->bs / r->gv[1], 1, 1.6f) : 1;
      cw_animtree_set_param(t, "rate", rate);
      if (i < MAXP) {
        /* Start the first push-off 12 ticks ahead. Fade back to the
         * directional cycle over ten ticks when entering lock-on. */
        if (launch) r->free_run = 1;
        else if (facing) r->free_run = fmaxf(0, r->free_run - .1f);
        cw_animtree_set_param(t, "free_rate", launch ? rate + 12.0f : rate);
        cw_animtree_set_param(t, "free_run", r->free_run);
      }
      float armed = !listening && (a->idx < MAXP || a->aggro) ? 1.0f : 0.0f;
      r->armed = r->armed < 0 ? armed : r->armed + (armed - r->armed) * 0.08f;
      cw_animtree_set_param(t, "armed", r->armed);
      /* the guard over the walks while it fights (locked on, a foe on the hunt) or walks; running free swings the arms */
      float gw = r->armed * (facing ? 1 : cw_clampf((r->gv[1] - r->bs) / fmaxf(0.5f, r->gv[1] - r->gv[0]), 0, 1));
      r->guard += (gw - r->guard) * 0.1f;
      cw_animtree_set_param(t, "guard", r->guard);
      if (a->kind <= K_WARDEN) {
        static int no_carry = -1;
        if (no_carry < 0) no_carry = getenv("ADV_PROBE_NOCARRY") != NULL;
        float hold = listening ? 0 : (a->weapon == 1 ? .64f : .45f);
        r->carry += (hold * (1 - gw) - r->carry) * .1f;
        cw_animtree_set_param(t, "carry", no_carry ? 0 : r->carry);
      }
      if (a->kind == K_EMBER) {
        float target = tale_king_portrait() ? 1 : 0;
        r->court_pose += cw_clampf(target - r->court_pose, -.08f, .08f);
        cw_animtree_set_param(t, "court_pose", r->court_pose);
      }
      cw_animtree_set_param(t, "resting", resting ? 1 : 0);
      cw_animtree_set_param(t, "lying", lying ? 1 : 0);
      /* the leans: into a turn by its sideways pull (speed x turn rate), forward into a start and back into a stop */
      float yr = wrapf(a->yaw - r->last_yaw) * TPS, acc = (a->speed - r->last_speed) * TPS;
      bool moving = a->state == ST_MOVE && !newst;
      /* Only a running player reversing freely on the ground. Project
       * the landing a little under two ticks into the new direction. */
      if (!moving || !a->mv.on_floor || facing || r->fresh || sp < 4) r->pivot_ticks = 0;
      else if (i < MAXP && !r->pivot_ticks && sp > 4 && r->last_speed > 4 &&
               vx*cw_sin(r->last_yaw)+vz*cw_cos(r->last_yaw) < -.85f*sp &&
               !getenv("ADV_PROBE_NOPIVOT")) {
        r->pivot_ticks = 12;
        r->pivot_yaw = r->last_yaw;
        r->pivot_at = a->mv.position;
        r->pivot_at.x += 1.7f*vx/TPS;
        r->pivot_at.z += 1.7f*vz/TPS;
      }
      float ws = moving ? cw_clampf(yr * a->speed / 8.0f, -1, 1) : 0, wf = moving ? cw_clampf(acc / 16.0f, -1, 1) : 0;
      r->lean_s += (ws - r->lean_s) * 0.12f, r->lean_f += (wf - r->lean_f) * 0.1f;
      float ls = i == 0 && LEAN_FORCE[0] < 98 ? LEAN_FORCE[0] : r->lean_s, lf = i == 0 && LEAN_FORCE[1] < 98 ? LEAN_FORCE[1] : r->lean_f;
      cw_animtree_set_param(t, "lean_l", fmaxf(0, ls));
      cw_animtree_set_param(t, "lean_r", fmaxf(0, -ls));
      cw_animtree_set_param(t, "lean_fw", fmaxf(0, lf));
      cw_animtree_set_param(t, "lean_bk", fmaxf(0, -lf));
      r->last_yaw = a->yaw, r->last_speed = a->speed;
      /* the look: the chest, the neck and the head toward what it fights, eased in and out. A hero locked on looks at
       * its foe; free, at the threat it can see (a foe winding up a blow at it first, else the nearest foe on the hunt,
       * within 9 m and within the turn the chest, neck and head can make together); a foe at whom it hunts. Full in a
       * stand or a walk, most of the way through a hit or the flask, half through a blow (the cut's own twist leads),
       * none in a roll, a fall or a rest. The point looked at glides from one face to the next. */
      int tg = a->target;
      bool threat = false;
      if (i < MAXP && (tg < 0 || !S.a[tg].used || S.a[tg].state == ST_DEAD)) {
        tg = -1;
        float best = 1e9f;
        for (int k = MAXP; k < MAXA; k++) {
          const actor *o = &S.a[k];
          if (!o->used || !o->active || o->state == ST_DEAD || !o->aggro) continue;
          float dx = o->mv.position.x - a->mv.position.x, dz = o->mv.position.z - a->mv.position.z, d = sqrtf(dx * dx + dz * dz);
          if (d > 9 || fabsf(wrapf(cw_atan2(dx, dz) - a->yaw)) > 1.8f) continue;
          if (o->state == ST_ATTACK && o->target == i && o->st_t < ATK[o->atk].on) d -= 6; /* winding up at it: first */
          if (d < best) best = d, tg = k;
        }
        threat = tg >= 0;
      }
      /* Look 80 ms into a free turn, capped just under 49 degrees.
       * A visible threat or a lock always takes priority. */
      static int no_lead = -1;
      if (no_lead < 0) no_lead = getenv("ADV_PROBE_NOLEAD") != NULL;
      bool turning = !no_lead && tg < 0 && quick && moving && sp > 2;
      /* Filter brief corrections in facing before aiming the head. */
      float lead = turning ? cw_clampf(yr * .08f, -.85f, .85f) : 0;
      r->look_lead += (lead - r->look_lead) * .25f;
      float want = 0;
      if (listening) {
        want = 1;
        r->look_at = guide_eye;
        for (int k = 0; k < 3; k++) cw_node_set(r->look[k], "target_position", cw_val_vec3(guide_eye.x, guide_eye.y, guide_eye.z));
      } else if (tg >= 0 && tg < MAXA && S.a[tg].used && S.a[tg].state != ST_DEAD) {
        want = a->state == ST_MOVE || a->state == ST_IDLE_HOME ? 1 : a->state == ST_ATTACK ? 0.5f : a->state == ST_HURT || a->state == ST_DRINK ? 0.7f : 0;
        if (threat) want *= 0.85f;
        const actor *o = &S.a[tg];
        t3_vec3 hp = { o->mv.position.x, o->mv.position.y + KIND[o->kind].height * KIND[o->kind].scale * 0.9f, o->mv.position.z };
        if (r->look_w < 0.02f) r->look_at = hp; /* (from nothing: straight there) */
        float g = 0.25f;
        r->look_at = (t3_vec3){ r->look_at.x + (hp.x - r->look_at.x) * g, r->look_at.y + (hp.y - r->look_at.y) * g, r->look_at.z + (hp.z - r->look_at.z) * g };
        for (int k = 0; k < 3; k++) cw_node_set(r->look[k], "target_position", cw_val_vec3(r->look_at.x, r->look_at.y, r->look_at.z));
      } else if (turning && fabsf(r->look_lead) > .02f) {
        float yaw = a->yaw + r->look_lead;
        t3_vec3 at = { a->mv.position.x + cw_sin(yaw) * 5,
                       a->mv.position.y + 1.6f, a->mv.position.z + cw_cos(yaw) * 5 };
        float g = r->look_w < .02f ? 1 : .65f;
        r->look_at.x += (at.x - r->look_at.x) * g;
        r->look_at.y += (at.y - r->look_at.y) * g;
        r->look_at.z += (at.z - r->look_at.z) * g;
        for (int k = 0; k < 3; k++) cw_node_set(r->look[k], "target_position", cw_val_vec3(r->look_at.x, r->look_at.y, r->look_at.z));
        want = .85f;
      }
      if (i == 0 && LOOK_FORCE < 998) { /* (the test of the look: a point 5 m off, that far round) */
        float yw = a->yaw + LOOK_FORCE * CW_PI / 180;
        r->look_at = (t3_vec3){ a->mv.position.x + cw_sin(yw) * 5, a->mv.position.y + 1.6f, a->mv.position.z + cw_cos(yw) * 5 };
        for (int k = 0; k < 3; k++) cw_node_set(r->look[k], "target_position", cw_val_vec3(r->look_at.x, r->look_at.y, r->look_at.z));
        want = 1;
      }
      r->look_w += (want - r->look_w) * 0.15f;
      if (a->state == ST_DODGE || a->state == ST_DOWN) r->look_w *= 0.6f; /* (a roll turns the body round: the head goes with it within a few ticks, not held on the foe past its limit) */
      static const float SHARE[3] = { 0.4f, 0.65f, 1.0f };
      for (int k = 0; k < 3; k++) cw_node_set(r->look[k], "influence", cw_val_float(r->look_w * SHARE[k]));
      /* the far ones sample their clips less often; a blow's hit-stop holds every clip with the world */
      float d2 = dist2(a->mv.position.x, a->mv.position.z, S.cam_pos.x, S.cam_pos.z);
      cw_animtree_set_update_divisor(t, i < MAXP ? 1 : cw_anim_lod_divisor(sqrtf(d2), 18));
      bool held = (g_held_now || S.hitstop > 0) && a->state != ST_DEAD;
      /* a figure just made poses this tick too (the modifiers take their rest from the skin's bind pose whenever they bind):
       * held a tick, a jump ahead or a respawn drew every figure for one frame in its rest pose */
      r->fresh = false;
      if (near && !r->rd && !r->still) r->adv_due = true, r->adv_dt = held ? 0 : 1.0f / TPS;
    }
    /* the weapon in hand, the flask while drinking */
    if (i < MAXP && r->inst) {
      bool old = view_bones_old();
      t3_object *sw = NULL, *mu = old ? t3_object_get_by_name(r->inst, "Maul") : r->b_maul, *fl = old ? t3_object_get_by_name(r->inst, "Flask") : r->b_flask;
      t3_object *hand = old ? t3_object_get_by_name(r->inst, "HandR") : r->b_hand_r;
      if (hand) for (int c = 0; c < hand->child_count; c++) if (hand->children[c] != mu) sw = hand->children[c];
      if (sw) sw->visible = !listening && a->weapon == 0;
      if (mu) mu->visible = !listening && a->weapon == 1;
      if (fl) fl->visible = a->state == ST_DRINK;
    }
    /* the feet: planted while standing and walking; free in the air, the roll, a fall */
    bool plant = !lurk && a->mv.on_floor && (a->state == ST_MOVE || a->state == ST_IDLE_HOME || a->state == ST_ATTACK || a->state == ST_HURT || a->state == ST_DRINK || a->state == ST_ACT || a->state == ST_ROAR);
    /* eased in and out, so the legs never snap onto the ground or off it (a roll's end, a get-up); at every pace, a run's
     * included (cartwheel-engine 0.77.0 limits each leg bone's turn a tick and keeps a raised ankle below the hip) */
    r->feet_w += ((plant ? 1.0f : 0.0f) - r->feet_w) * 0.2f;
    cw_node_set(r->feet, "active", cw_val_bool(!r->rd && !r->still && r->feet_w > 0.01f));
    cw_node_set(r->feet, "influence", cw_val_float(cw_clampf(r->feet_w, 0, 1)));
    if (r->swing[0].id) { /* the springs: a figure near the camera, not a ragdoll (a far one's parts hang as animated) */
      bool on = !HAIR_OFF && near && !r->rd && !r->still && (i < MAXP || dist2(a->mv.position.x, a->mv.position.z, S.cam_pos.x, S.cam_pos.z) < 25 * 25);
      if (on != r->hair_on) {
        for (int gi = 0; gi < SWING_MAXG; gi++) if (r->swing[gi].id) cw_node_set(r->swing[gi], "active", cw_val_bool(on));
        r->hair_on = on;
      }
    }
    if (plant && i == 0) {
      cw_foot_state fs;
      VST.feet = 0, VST.foot_err = 0;
      for (int l = 0; l < 2 && cw_foot_placement_leg(r->feet, l, &fs); l++) VST.feet += fs.hit;
    }
    /* the tell: the light swells through the wind-up and fades over the blow (never cut off) */
    if (r->light.id) {
      float e = 0;
      if (a->state == ST_ATTACK) {
        const attack_def *d = &ATK[a->atk];
        if (a->st_t < d->on) e = 18 * cw_clampf((float)a->st_t / (float)d->on, 0, 1);
        else { float k = cw_clampf(1 - (float)(a->st_t - d->on) / 12.0f, 0, 1); e = 18 * k * k; }
      }
      cw_node_set(r->light, "energy", cw_val_float(e * 0.43f * GEN_SCALE[r->kind] * GEN_SCALE[r->kind]));
      cw_node_set(r->light, "visible", cw_val_bool(e > 0.01f)); /* an unlit light still costs the clusters */
    }
    /* the ragdoll: the pose follows the bodies; when it settles it is kept as it lies */
    if (r->rd) {
      cw_pose_capture(&r->pose);
      t3_mat4 m = model_to_world(a->mv.position, a->yaw);
      cw_node3d_set_position(r->root, a->mv.position);
      cw_ragdoll_blend_pose(r->rd, &r->pose, &m, 1);
      cw_pose_flush(&r->pose);
      if (cw_ragdoll_resting(r->rd, 0.1f) || ++r->rd_t > 200) {
        cw_ragdoll_destroy(r->rd), r->rd = NULL, rag_live--;
        r->still = true;
      }
    } else if (r->still && r->bound) cw_pose_flush(&r->pose);
    /* the blade's ribbon: placed as the frame draws it (trail_place) */
    trail_on[i] = r->trail.id && near && blade_at(a, &(t3_vec3){ 0 });
    /* the shield: up in front while it holds, down at the side once it is knocked aside */
    if (r->shield.id) {
      bool up = a->guard > 0 && a->state != ST_DEAD;
      float g = GEN_SCALE[a->kind];
      cw_node3d_set_position(r->shield, up ? (t3_vec3){ -0.2f * g, 1.12f * g, 0.42f * g } : (t3_vec3){ -0.42f * g, 0.75f * g, 0.05f * g });
      cw_node3d_set_rotation(r->shield, up ? (t3_vec3){ CW_PI / 2, 0, 0 } : (t3_vec3){ CW_PI / 2, -CW_PI / 2 + 0.3f, 0.2f });
      cw_node_set(r->shield, "visible", cw_val_bool(near && a->state != ST_DEAD)); /* (dropped with the body) */
    }
    mrec_due[i] = true;
    r->last_state = a->state, r->last_st_t = a->st_t, r->last_atk = a->atk;
  }
  anim_advance();
  /* the skeleton modifiers (the look at the foe, the feet, ik.h) solve this tick's pose now, not after the app's
   * fixed_update as the scene runner would (its call is then a no-op, once per phase): the ribbon is placed on the blade as
   * it is drawn */
  cw_skeleton_modifiers_refresh(cw_current_tree());
  trail_place();
}

/* ── per frame ─────────────────────────────────────────────────────── */
static t3_vec3 CAM_P, CAM_F;
static float CAM_FOV = 60, CAM_ASPECT = 16.0f / 9;
void view_camera(cw_node cam, float alpha, float aspect) {
  t3_vec3 p = { lerpf(S.cam_pos_prev.x, S.cam_pos.x, alpha), lerpf(S.cam_pos_prev.y, S.cam_pos.y, alpha), lerpf(S.cam_pos_prev.z, S.cam_pos.z, alpha) };
  t3_vec3 t = { lerpf(S.cam_target_prev.x, S.cam_target.x, alpha), lerpf(S.cam_target_prev.y, S.cam_target.y, alpha), lerpf(S.cam_target_prev.z, S.cam_target.z, alpha) };
  cw_node3d_set_position(cam, p);
  cw_node3d_look_at(cam, t, (t3_vec3){ 0, 1, 0 });
  float dx = t.x - p.x, dy = t.y - p.y, dz = t.z - p.z, l = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-6f;
  CAM_P = p, CAM_F = (t3_vec3){ dx / l, dy / l, dz / l };
  /* the camera's place for the debug channel (tests/emberthrone-steady.mjs: the camera never shakes) */
  static float cam_dbg[3], facing[3];
  static bool cam_dbg_on;
  if (!cam_dbg_on) {
    cw_debug_field("cam.pos", cam_dbg, CW_DBG_F32, 3);
    cw_debug_field("cam.forward", facing, CW_DBG_F32, 3);
    cam_dbg_on = true;
  }
  facing[0] = CAM_F.x, facing[1] = CAM_F.y, facing[2] = CAM_F.z;
  cam_dbg[0] = p.x, cam_dbg[1] = p.y, cam_dbg[2] = p.z;
  CAM_ASPECT = aspect;
  cw_value v;
  CAM_FOV = cw_node_get_prop(cam, "fov", &v) && v.f > 1 ? (float)v.f : 60;
}
/* the figures' level of detail: cwpack simplifies each mesh (half and a quarter of the triangles); a figure draws the
 * coarsest level whose error stays under a pixel and a half on the screen (a foe across a courtyard, a boss from the
 * far side of its ring) */
void view_lod(cw_node cam, int height) {
  const t3_camera *c = cw_camera3d_t3(cam);
  if (!c) return;
  LOD_CAM = cam, LOD_HEIGHT = height;
  const bool all = lod_all();
  for (int i = 0; i < MAXA; i++) {
    if (!RIG[i].made || !RIG[i].inst) continue;
    if (!all && cw_node_valid(RIG[i].root)) { /* a hidden figure draws nothing: its levels wait until it is shown (lod_shown) */
      const t3_object *o = cw_node3d_object(RIG[i].root);
      if (o && !o->visible) continue;
    }
    cw_gltf_instance_auto_lod(RIG[i].inst, c, (float)height, 1.5f);
    view_lod_picks++;
  }
}
bool view_screen(t3_vec3 w, float *u, float *v) {
  t3_vec3 f = CAM_F, up = { 0, 1, 0 };
  t3_vec3 rt = { f.y * up.z - f.z * up.y, f.z * up.x - f.x * up.z, f.x * up.y - f.y * up.x };
  float rl = sqrtf(rt.x * rt.x + rt.y * rt.y + rt.z * rt.z) + 1e-6f;
  rt.x /= rl, rt.y /= rl, rt.z /= rl;
  t3_vec3 uu = { rt.y * f.z - rt.z * f.y, rt.z * f.x - rt.x * f.z, rt.x * f.y - rt.y * f.x };
  float dx = w.x - CAM_P.x, dy = w.y - CAM_P.y, dz = w.z - CAM_P.z;
  float z = dx * f.x + dy * f.y + dz * f.z;
  if (z < 0.2f) return false;
  float th = tanf(CAM_FOV * 0.5f * CW_PI / 180);
  float x = (dx * rt.x + dy * rt.y + dz * rt.z) / (z * th * CAM_ASPECT), y = (dx * uu.x + dy * uu.y + dz * uu.z) / (z * th);
  *u = 0.5f + x * 0.5f, *v = 0.5f - y * 0.5f;
  return *u > -0.1f && *u < 1.1f && *v > -0.1f && *v < 1.1f;
}

/* ── the lock-on framing recorder (debug channel): what tests/emberthrone-lockon.mjs measures ──────────────────
 * "framing rec <frames>" samples each drawn frame while the lead player is locked on: the hero's and the target's
 * screen boxes (an upright box round each body: its feet to the top of its head, its shoulders' width), projected by
 * the camera as drawn. "framing get" returns the counts: samples, the hero's mean and largest height (share of the
 * frame), the target's smallest share inside the frame, the largest share of the target's box the hero covers, and how
 * many samples had the target cut by an edge or covered more than a quarter by the hero. */
static struct { int want, n, cut, hidden; double hero_h, hero_hmax, tgt_h, vis_min, occ_max, occ_sum, dist_sum; } FRM;
static bool body_box(const actor *a, float b[4]) {
  float r = fmaxf(0.32f, KIND[a->kind].radius) * KIND[a->kind].scale, top = KIND[a->kind].height * KIND[a->kind].scale;
  b[0] = b[1] = 1e9f, b[2] = b[3] = -1e9f;
  for (int k = 0; k < 8; k++) {
    t3_vec3 w = { a->mv.position.x + (k & 1 ? r : -r), a->mv.position.y + (k & 2 ? top : 0), a->mv.position.z + (k & 4 ? r : -r) };
    float u, v;
    t3_vec3 f = CAM_F;
    float z = (w.x - CAM_P.x) * f.x + (w.y - CAM_P.y) * f.y + (w.z - CAM_P.z) * f.z;
    if (z < 0.2f) return false;
    view_screen(w, &u, &v);
    b[0] = fminf(b[0], u), b[1] = fminf(b[1], v), b[2] = fmaxf(b[2], u), b[3] = fmaxf(b[3], v);
  }
  return true;
}
static void framing_sample(void) {
  if (FRM.n >= FRM.want) return;
  const actor *p = &S.a[0];
  if (!p->used || p->target < 0) return;
  const actor *t = &S.a[p->target];
  if (!t->used || t->state == ST_DEAD) return;
  float hb[4], tb[4];
  bool hv = body_box(p, hb), tv = body_box(t, tb);
  float ta = (tb[2] - tb[0]) * (tb[3] - tb[1]);
  float vis = 0, occ = 0;
  if (tv && ta > 1e-6f) {
    float ix = fmaxf(0, fminf(tb[2], 1) - fmaxf(tb[0], 0)), iy = fmaxf(0, fminf(tb[3], 1) - fmaxf(tb[1], 0));
    vis = ix * iy / ta;
    if (hv) {
      float ox = fmaxf(0, fminf(tb[2], hb[2]) - fmaxf(tb[0], hb[0])), oy = fmaxf(0, fminf(tb[3], hb[3]) - fmaxf(tb[1], hb[1]));
      occ = ox * oy / ta;
    }
  }
  float hh = hv ? hb[3] - hb[1] : 1;
  FRM.n++;
  FRM.hero_h += hh, FRM.hero_hmax = fmax(FRM.hero_hmax, hh), FRM.tgt_h += tv ? tb[3] - tb[1] : 0;
  FRM.vis_min = fmin(FRM.vis_min, vis), FRM.occ_max = fmax(FRM.occ_max, occ), FRM.occ_sum += occ;
  FRM.cut += vis < 0.98f, FRM.hidden += occ > 0.25f;
  FRM.dist_sum += sqrtf(dist2(p->mv.position.x, p->mv.position.z, t->mv.position.x, t->mv.position.z));
}
static void cmd_framing(int argc, const char **argv, cw_reply *rp) {
  if (argc >= 3 && !strcmp(argv[1], "off")) { g_cam_no_framing = atoi(argv[2]) != 0; cw_reply_printf(rp, "{\"off\":%d}", g_cam_no_framing); return; }
  if (argc >= 2 && !strcmp(argv[1], "rec")) {
    memset(&FRM, 0, sizeof FRM);
    FRM.want = argc >= 3 ? atoi(argv[2]) : 600, FRM.vis_min = 1;
    cw_reply_printf(rp, "{\"recording\":%d}", FRM.want);
    return;
  }
  double n = FRM.n ? FRM.n : 1;
  cw_reply_printf(rp, "{\"samples\":%d,\"hero_h\":%.3f,\"hero_h_max\":%.3f,\"target_h\":%.3f,\"target_vis_min\":%.3f,\"occ_mean\":%.3f,\"occ_max\":%.3f,\"cut\":%d,\"hidden\":%d,\"dist\":%.2f}",
                  FRM.n, FRM.hero_h / n, FRM.hero_hmax, FRM.tgt_h / n, FRM.vis_min, FRM.occ_sum / n, FRM.occ_max, FRM.cut, FRM.hidden, FRM.dist_sum / n);
}

void view_sync(float alpha) {
  (void)alpha;
  framing_sample();
  trail_measure();
  for (int i = 0; i < MAXA; i++) {
    if (mrec_due[i] && (i == 0 || i == hrec_actor)) hair_sample(i);
    if (mrec_due[i]) mrec_due[i] = false, mrec_sample(i);
  }
  /* warning rings under the area blows, through their wind-up */
  int n = 0;
  for (int i = MAXP; i < MAXA && n < 8; i++) {
    const actor *a = &S.a[i];
    if (!a->used || !a->active || a->state != ST_ATTACK || !ATK[a->atk].ring) continue;
    const attack_def *d = &ATK[a->atk];
    if (a->st_t > d->off + 10) continue;
    /* in over 8 ticks, out over 10 after the blow: no ring pops */
    float op = cw_clampf((float)a->st_t / 8.0f, 0, 1) * cw_clampf(1 - (float)(a->st_t - d->off) / 10.0f, 0, 1);
    RING_MAT[n]->opacity = 0.75f * op;
    float sc = KIND[a->kind].scale, r = d->ring_r * sc * 1.0f;
    float fwd = d->arc > -1 ? 1.4f * sc : 0;
    float x = a->mv.position.x + cw_sin(a->yaw) * fwd, z = a->mv.position.z + cw_cos(a->yaw) * fwd;
    float k = cw_clampf((float)a->st_t / (float)d->on, 0, 1);
    cw_node_set(V_ring[n], "visible", cw_val_bool(true));
    cw_node3d_set_position(V_ring[n], (t3_vec3){ x, world_ground(x, z, a->mv.position.y + 1.5f) + 0.06f, z });
    cw_node3d_set_rotation(V_ring[n], (t3_vec3){ -CW_PI / 2, 0, 0 });
    float s = r * (0.35f + 0.65f * k);
    cw_node3d_set_scale(V_ring[n], (t3_vec3){ s, s, s });
    n++;
  }
  for (; n < 8; n++) cw_node_set(V_ring[n], "visible", cw_val_bool(false));
  for (int k = 0; k < 4; k++) {
    const shock *s = &S.sh[k];
    cw_node_set(V_shock[k], "visible", cw_val_bool(s->on));
    if (!s->on) continue;
    SHOCK_MAT[k]->opacity = 0.75f * cw_clampf(s->r / 1.5f, 0, 1) * cw_clampf((18 - s->r) / 4.0f, 0, 1);
    cw_node3d_set_position(V_shock[k], (t3_vec3){ s->x, s->y + 0.15f, s->z });
    cw_node3d_set_rotation(V_shock[k], (t3_vec3){ -CW_PI / 2, 0, 0 });
    cw_node3d_set_scale(V_shock[k], (t3_vec3){ s->r, s->r, s->r });
  }
  for (int k = 0; k < MAXSTONE; k++) { /* the stones in flight */
    const stone *st = &S.st[k];
    cw_node_set(V_stone[k], "visible", cw_val_bool(st->on));
    cw_node_set(V_stone_trail[k], "emitting", cw_val_bool(st->on));
    if (st->on) cw_node3d_set_position(V_stone[k], (t3_vec3){ st->x, st->y, st->z });
  }
}

/* ── the story's view of the figures (tale.c): where each one's face, chest and hands are, for the director, and its
 * model, for the face's morph targets ─────────────────────────────────────────────────────────────────────────── */
t3_object *view_inst(int i) { return i >= 0 && i < MAXA && RIG[i].made ? RIG[i].inst : NULL; }
static t3_vec3 bone_at(t3_object *inst, const char *name, t3_vec3 fallback) {
  t3_object *b = inst ? t3_object_get_by_name(inst, name) : NULL;
  if (!b) return fallback;
  t3_object_update_matrix_world(b, false);
  return t3_object_get_world_position(b);
}
/* a joint below the chest as drawn this tick, the chest brought up to date first: only its own chain (top down), each
 * matrix the same that t3_object_get_world_position's walk from the root computes */
static t3_vec3 bone_below(const rig *r, int k, t3_object *b, t3_vec3 fallback) {
  if (!b) return fallback;
  if (!r->b_npath[k]) return t3_object_get_world_position(b);
  for (int j = r->b_npath[k] - 1; j >= 0; j--) t3_object_update_world_matrix(r->b_path[k][j], false, false);
  return t3_mat4_get_position(&b->matrix_world);
}
bool view_subject(int i, t3_vec3 out[5], float *yaw) {
  if (i < 0 || i >= MAXA || !S.a[i].used) return false;
  const actor *a = &S.a[i];
  float h = KIND[a->kind].height * GEN_SCALE[a->kind] / GEN_SCALE[K_WAYFARER];
  t3_vec3 p = a->mv.position;
  t3_vec3 head = { p.x, p.y + h * 0.92f, p.z }, chest = { p.x, p.y + h * 0.72f, p.z };
  t3_object *inst = RIG[i].made ? RIG[i].inst : NULL;
  /* each joint where this tick's pose puts it (a walk from the root: none of last frame's matrices) */
  if (!inst || view_bones_old()) {
    out[0] = bone_at(inst, "Head", head);
    out[1] = bone_at(inst, "Chest", chest);
    out[3] = bone_at(inst, "HandL", chest);
    out[4] = bone_at(inst, "HandR", chest);
  } else {
    const rig *r = &RIG[i];
    out[1] = r->b_chest ? t3_object_get_world_position(r->b_chest) : chest;
    out[0] = bone_below(r, 0, r->b_head, head);
    out[3] = bone_below(r, 1, r->b_hand_l, chest);
    out[4] = bone_below(r, 2, r->b_hand_r, chest);
  }
  out[0].y += 0.07f * GEN_SCALE[a->kind]; /* the eyes, over the head joint */
  out[0].x += cw_sin(a->yaw) * 0.08f * GEN_SCALE[a->kind], out[0].z += cw_cos(a->yaw) * 0.08f * GEN_SCALE[a->kind];
  out[2] = p;
  *yaw = a->yaw;
  return true;
}
