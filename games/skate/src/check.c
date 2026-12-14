/* skate_check: the simulation's checks, native, no window and no GPU (tests/skate-*.mjs run it).
 *
 *   skate_check links           rail exits, manual timing and Free Skate practice starts
 *   skate_check phys            the board controller against ramp physics: a quarter pipe's apex is v^2 / 2g and it
 *                               gives the speed back; no hop on a transition; vert air comes back down onto the ramp;
 *                               no shot passes through a landing slope at mega ramp speeds; a rail snaps the board within
 *                               reach and not past it. One JSON line per solver: "game" (substeps, swept contact, smooth
 *                               normals) and "naive" (one discrete step a tick, faceted normals, no sweep: what a rigid
 *                               body stepped once a tick on the mesh does), the control that must fail.
 *   skate_check parks [n]       every park (or park n): nothing floats (each piece stands on what is under it) and every
 *                               line is skateable (a bot skates it through the real controls and does its feature: the
 *                               grind, the gap, the air, the manual). Then the controls: a piece lifted, a wall across a
 *                               rail's approach, a kicker too short for its gap: each must fail.
 *   skate_check runout          landings on the flat: a near miss at a pace a skater can run off is run out on foot and
 *                               the rider is back on the board rolling; too fast, or the board right across the run,
 *                               is a fall; a clean one rolls away. SKATE_NO_RUNOUT=1 (the control): every miss falls.
 *   skate_check soak <min> <players> [park]
 *                               bots skate every park in turn for <min> game minutes: no NaN, nobody leaves the park or
 *                               falls through it, memory flat. SKATE_SOAK_INJECT=1 puts a NaN in a velocity (the control). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__linux__)
#include <time.h>
#include <unistd.h>
#endif

#include "cartwheel/physics3d.h"
#include "game.h"

/* ── test parks ─────────────────────────────────────────────────────────── */

static const float GREY[3] = { 0.7f, 0.7f, 0.7f };

/* flat ground and one quarter pipe facing the rider (who rides toward -z from z 0) */
static void test_quarter(park *k, float r, float h) {
  kit b;
  kit_begin(&b, k);
  kit_piece(&b);
  kit_ground(&b, -20, -40, 20, 30, NULL, 0, MAT_CONCRETE, GREY);
  kit_piece(&b);
  profile p;
  prof_quarter(&p, r, h, 14);
  ramp_opts o;
  memset(&o, 0, sizeof o);
  o.deck = 3, o.mat_face = MAT_CONCRETE, o.mat_side = MAT_PAINT, o.coping = true, o.run = -1;
  memcpy(o.face, GREY, 12), memcpy(o.side, GREY, 12), memcpy(o.deck_col, GREY, 12);
  kit_ramp(&b, 0, -10, 0, 20, &p, &o);
  park_finish(k);
}
/* a landing slope (a bank 30 degrees, 8 m high) and the ground */
static void test_slope(park *k) {
  kit b;
  kit_begin(&b, k);
  kit_piece(&b);
  kit_ground(&b, -40, -60, 40, 60, NULL, 0, MAT_CONCRETE, GREY);
  kit_piece(&b);
  profile p;
  prof_bank(&p, 14, 8, 3);
  ramp_opts o;
  memset(&o, 0, sizeof o);
  o.mat_face = MAT_CONCRETE, o.mat_side = MAT_PAINT, o.run = -1, o.no_back = false, o.deck = 4;
  memcpy(o.face, GREY, 12), memcpy(o.side, GREY, 12), memcpy(o.deck_col, GREY, 12);
  kit_ramp(&b, 0, 20, 0, 30, &p, &o); /* rises toward -z: the descent faces +z */
  park_finish(k);
}
static void test_rail(park *k) {
  kit b;
  kit_begin(&b, k);
  kit_piece(&b);
  kit_ground(&b, -30, -30, 30, 30, NULL, 0, MAT_CONCRETE, GREY);
  kit_piece(&b);
  kit_rail_on(&b, V(0, 0.5f, -8), V(0, 0.5f, 8), 0, 0, GREY);
  park_finish(k);
}

static input NOIN;

/* ride into a quarter pipe at v0, no friction, no input: the apex, the speed coming back, air ticks on the way */
static void quarter_shot(float r, float h, float v0, float *apex, float *back, int *air, int *bail, int *deck) {
  park k;
  memset(&k, 0, sizeof k);
  test_quarter(&k, r, h);
  skater s;
  memset(&s, 0, sizeof s);
  sk_place(&s, &k, V(0, 0, 0), 0, v0);
  *apex = 0, *back = 0, *air = 0, *bail = 0, *deck = 0;
  bool went_up = false;
  for (int t = 0; t < TPS * 12; t++) {
    sk_step(&s, &k, &NOIN);
    if (s.p.y > *apex) *apex = s.p.y;
    if (s.st == SK_AIR && !s.vert) (*air)++;
    if (s.st == SK_BAIL) { *bail = 1; break; }
    if (s.p.y > 0.5f) went_up = true;
    if (s.st == SK_ROLL && s.p.y > h - 0.05f && s.p.z < -10 - r - 0.1f) *deck = 1;
    if (went_up && s.st == SK_ROLL && s.p.z > -2 && s.v.z > 0) { *back = vlen(s.v); break; }
  }
  park_free(&k);
}

/* shots into a landing slope at speed: count those that end up under it */
static void slope_shots(int *through, int *total, int *bad_land) {
  park k;
  memset(&k, 0, sizeof k);
  test_slope(&k);
  *through = 0, *total = 0, *bad_land = 0;
  const float ZT[3] = { 9, 12, 15 };
  for (int a = 0; a < 6; a++)
    for (int sp = 0; sp < 6; sp++)
      for (int zt = 0; zt < 3; zt++) {
        skater s;
        memset(&s, 0, sizeof s);
        sk_place(&s, &k, V(0, 0, -40), PI_F, 0);
        /* flying down onto the slope's face from just above it, toward +z and down: 12 to 27 m/s, 10 to 55 degrees */
        float speed = 12 + 3.0f * (float)sp, ang = 0.17f + 0.15f * (float)a, sa, ca;
        cw_sincos(ang, &sa, &ca);
        phit h;
        park_ground(&k, V(0, 20, ZT[zt]), 1, 30, &h);
        v3 vd = V(0, -sa, ca);
        s.st = SK_AIR;
        s.p = vadd(vmad(h.p, vd, -1.2f), V(0, 0.6f, 0));
        s.v = vmul(vd, speed);
        s.f = V(0, 0, 1), s.u = V(0, 1, 0);
        s.flip = s.grab = -1;
        s.takeoff = s.p, s.takeoff_y = s.peak_y = s.p.y;
        (*total)++;
        bool under = false;
        for (int t = 0; t < 30 && !under; t++) {
          sk_step(&s, &k, &NOIN);
          /* a ride surface above the point, straight up: it went through */
          if (park_cast(&k, vadd(s.p, V(0, 20, 0)), V(0, -19.95f, 0), 1u << SURF_RIDE, &h) && h.p.y > s.p.y + 0.05f) under = true;
        }
        if (under) (*through)++;
        if (getenv("SKATE_DEBUG")) fprintf(stderr, "shot a%d sp%d z%d: st %d p %.2f %.2f %.2f under %d bails %d\n", a, sp, zt, s.st, (double)s.p.x, (double)s.p.y, (double)s.p.z, under, s.bails);
        if (s.bails) (*bad_land)++;
      }
  park_free(&k);
}

/* Approach the test bar from either end, lock on, flip out, land in
 * a manual, then cash out. Replay the descent with different inputs. */
static int cmd_links(void) {
  park k = {0};
  int errors = 0;
#define EXPECT(x) do { if (!(x)) { fprintf(stderr,"links line %d: %s\n",__LINE__,#x); errors++; } } while(0)
  park_build(&k,0,PARKV_GAME);
  /* Same Sunnyside pad line as skate-landings.mjs. Replay each descent
   * with a fresh grind press at each edge of the window. */
  for (int dir=-1;dir<=1;dir+=2) {
    skater air={0};
    sk_spawn(&air,&k,0);
    for (int t=0;t<140;t++)
      sk_step(&air,&k,&(input){.sy=t<73,.ollie=t>=73 && t<96,.sx=t>=102 && t<111 ? dir : 0});
    skater miss=air;
    int ticks=0;
    while (ticks<40 && miss.st==SK_AIR) { sk_step(&miss,&k,&NOIN); ticks++; }
    EXPECT(miss.st==SK_BAIL && ticks>GRIND_BUFFER && ticks<40);
    for (int lead=0;lead<=GRIND_BUFFER;lead++) {
      skater r=air;
      for (int t=ticks-1;t>=0;t--) {
        if (t==lead) {
          float eta=sk_scrub_eta(&r,&k);
          EXPECT(eta>=0 && (eta<=SCRUB_TICKS*TICK_DT)==(lead<SCRUB_TICKS));
        }
        sk_step(&r,&k,&(input){.grind=t<=lead});
      }
      if (lead>=SCRUB_TICKS) { EXPECT(r.st==SK_BAIL && !r.cb.n); continue; }
      EXPECT(r.st==SK_ROLL && (r.ev&EV_TIMED) && !r.buf_grind);
      EXPECT(r.cb.n==2 && !strcmp(r.cb.it[1].name,"Scrub Slide"));
      skater link=r;
      sk_step(&link,&k,&(input){.manual=true});
      EXPECT(link.manual && link.cb.n==3 && !(link.ev&EV_TIMED));
      if (lead==3) {
        for(int i=0;i<SPRING_TICKS;i++) sk_step(&link,&k,&NOIN);
        EXPECT(link.spring_t==SPRING_TICKS);
        sk_step(&link,&k,&(input){.flip=true});
        for(int i=0;i<120 && !(link.ev&EV_LAND);i++) sk_step(&link,&k,&NOIN);
        char text[180];
        sk_combo_text(&link,text,sizeof text);
        printf("Sunnyside %+d: %s = %d\n",dir,text,sk_combo_value(&link.cb));
        EXPECT(link.st==SK_ROLL && link.cb.n==5);
        for(int i=0;i<60;i++) sk_step(&link,&k,&NOIN);
        EXPECT(link.score>=2000 && !link.cb.n);
      }
      for(int i=0;i<60;i++) sk_step(&r,&k,&NOIN);
      EXPECT(r.score==200 && !r.cb.n);
    }
  }
  /* Sunnyside red to gold and back, including the longer Last Bolt arc.
     Neutral pops can re-lock the same bar but must never earn a transfer. */
  for (int dir=-1;dir<=1;dir+=2) for (int timed=0;timed<=1;timed++) {
    skater r={0};
    sk_place(&r,&k,V(-14,0,31),0,0);
    r.st=SK_AIR;
    r.p=r.takeoff=V(-14-dir*7,1,dir>0 ? 31 : 33.1f);
    r.v=V(6*dir,-1,0);
    r.f=V(dir,0,0);
    r.air_t=5;
    sk_step(&r,&k,&(input){.grind=true});
    for(int i=0;i<2*TPS && sk_rail_exit(&r,&k)>(timed ? .18f : 1.3f);i++) sk_step(&r,&k,&NOIN);
    EXPECT(r.st==SK_GRIND);
    int start=r.grind_run;
    for (int across=0;across<=1;across++) {
      skater hop=r;
      sk_step(&hop,&k,&(input){.ollie=true,.sx=across});
      EXPECT(hop.st==SK_AIR && !!(hop.ev&EV_TIMED)==timed);
      EXPECT((sk_transfer_eta(&hop,&k)<1.5f)==across);
      for(int i=0;i<70 && hop.st==SK_AIR;i++)
        sk_step(&hop,&k,&(input){.grind=i==(timed ? 49 : 37)});
      EXPECT(!(hop.rail_pop));
      EXPECT(!!(hop.ev&EV_TIMED)==across);
      if (across) {
        EXPECT(hop.st==SK_GRIND && hop.grind_run!=start);
        EXPECT(hop.cb.n==3+timed && !strcmp(hop.cb.it[1+timed].name,"Rail Transfer"));
      } else if (!timed) EXPECT(hop.st==SK_GRIND && hop.grind_run==start && hop.cb.n==2);
    }
  }
  skater wall_start={0};
  sk_place(&wall_start,&k,V(30,0,-16),0,8.5f);
  skater coast_wall=wall_start;
  int touch=0, pickups=0;
  while (touch<4*TPS && !(coast_wall.ev&EV_LAND)) {
    sk_step(&coast_wall,&k,&(input){.sy=1});
    if (coast_wall.ev&EV_TOKEN) pickups++;
    touch++;
  }
  printf("North Quarter tick %d, height %.3f, speed %.3f, combo %d\n",touch,(double)coast_wall.max_air,(double)vlen(coast_wall.v),coast_wall.cb.n);
  EXPECT(touch<4*TPS && coast_wall.cb.n);
  EXPECT(pickups==1 && coast_wall.tokens==(1<<1));
  /* Same approach with another player, a repeat and a parallel miss. */
  for (int pass=0;pass<3;pass++) {
    skater rider=wall_start;
    if (pass==1) rider.tokens=coast_wall.tokens;
    if (pass==2) rider.p.x+=1.6f;
    int events=0;
    for (int t=0;t<touch;t++) {
      sk_step(&rider,&k,&(input){.sy=1});
      if (rider.ev&EV_TOKEN) events++;
    }
    EXPECT(events==(pass==0) && sk_token_count(&rider,&k)==(pass!=2));
  }
  /* Same quarter pipe, varying only the release. Include a late tap
   * and holding through contact, neither of which earns the bonus. */
  for (int lead=-1;lead<=GRAB_RELEASE_TICKS+1;lead++) {
    skater rider=wall_start;
    bool tap=lead>GRAB_RELEASE_TICKS;
    int start=touch-(tap ? 4 : 24), release=tap ? touch : touch-lead;
    for (int t=1;t<=touch;t++) {
      bool grab=t>=start && t<release;
      sk_step(&rider,&k,&(input){.sy=1,.grab=grab});
    }
    if (lead<0) { EXPECT(rider.st==SK_BAIL); continue; }
    EXPECT(rider.st==SK_ROLL && !!(rider.ev&EV_TIMED)==(lead<GRAB_RELEASE_TICKS));
    if (lead<GRAB_RELEASE_TICKS) EXPECT(rider.cb.n>=2 && !strcmp(rider.cb.it[1].name,"Late Release"));
  }
  /* Press grab at both edges of the strip and one tick outside each.
   * Even an early hold or a late press should still grab the board. */
  for (int lead=-1;lead<=GRAB_BUFFER_TICKS;lead++) {
    skater r=wall_start;
    sk_step(&r,&k,&NOIN);
    for (int t=0;t<18;t++) sk_step(&r,&k,&(input){.ollie=true});
    sk_step(&r,&k,&(input){.flip=true});
    for (int t=0;t<5 && r.flip<0;t++) sk_step(&r,&k,&NOIN);
    EXPECT(r.flip>=0);
    if (r.flip<0) continue;
    int left=FLIPS[r.flip].len-r.flip_t, catches=0;
    for (int t=1;t<=left+2;t++) {
      sk_step(&r,&k,&(input){.grab=t>=left-lead});
      if (r.ev&EV_TIMED) catches++;
    }
    bool hit=lead>=0 && lead<GRAB_BUFFER_TICKS;
    EXPECT(r.grab>=0 && catches==hit);
    if (hit) EXPECT(r.cb.n>=2 && !strcmp(r.cb.it[r.cb.n-1].name,"Snap Catch"));
    for (int t=0;t<TPS && r.st==SK_AIR;t++) sk_step(&r,&k,&NOIN);
    EXPECT(r.st==SK_ROLL);
  }
  /* North Quarter from rest. Compare a different flip
   * with a repeat and test both edges of the gold catch window. */
  for (int lead=-1;lead<=GRAB_BUFFER_TICKS;lead++) for (int change=0;change<=1;change++) {
    skater r={0};
    sk_spawn(&r,&k,3);
    EXPECT(!strcmp(k.spawn[r.spawn_i].name,"North Quarter"));
    int approach=0;
    while (approach<10*TPS && r.st==SK_ROLL) {
      sk_step(&r,&k,&(input){.sy=1});
      approach++;
    }
    if (lead==0 && change) printf("North Quarter launch %d, speed %.2f\n",approach,vlen(r.v));
    EXPECT(r.st==SK_AIR);
    sk_step(&r,&k,&(input){.flip=true});
    for (int t=0;t<5 && r.flip<0;t++) sk_step(&r,&k,&NOIN);
    EXPECT(r.flip==0);
    if (r.flip<0) continue;
    int left=FLIPS[r.flip].len-r.flip_t, hits=0;
    for (int t=1;t<touch && r.st==SK_AIR;t++) {
      bool tap=t==left-lead;
      sk_step(&r,&k,&(input){.flip=tap,.sy=tap && change ? -1 : 0});
      if (r.ev&EV_TIMED) {
        hits++;
        EXPECT(r.flip==2 && r.flip_t==FLIPS[2].len);
        EXPECT(r.cb.n>=3 && !strcmp(r.cb.it[r.cb.n-1].name,"Flip Relay"));
      }
    }
    EXPECT(hits==(change && lead>=0 && lead<GRAB_BUFFER_TICKS));
    EXPECT(r.st==SK_ROLL && r.cb.n>=1+(lead<GRAB_BUFFER_TICKS));
    int value=sk_combo_value(&r.cb);
    for (int t=0;t<TPS && r.cb.n;t++) sk_step(&r,&k,&NOIN);
    EXPECT(r.last_banked==value && value>0);
  }
  /* Follow the timing strip all the way out of the quarter and across
   * flat ground. The last flip must bank the original relay, not start over. */
  {
    skater r={0};
    sk_spawn(&r,&k,3);
    bool pump=false, spring=false;
    char line[256]={0};
    for (int t=0;t<12*TPS && !r.last_banked && !r.bails;t++) {
      input pad={0};
      if (!r.airs && r.st==SK_ROLL) pad.sy=1;
      if (r.st==SK_AIR && !spring) {
        if (r.flip<0) pad.flip=true;
        if (r.flip==0 && r.flip_t==FLIPS[0].len-3) pad.flip=true,pad.sy=-1;
        float eta=sk_drop_eta(&r,&k);
        if (eta>=0 && eta<=PUMP_TICKS*TICK_DT) pump=true;
      }
      pad.manual=pump && !r.manual && !spring;
      if (r.manual && r.spring_t==SPRING_TICKS) pad.flip=true,spring=true;
      sk_step(&r,&k,&pad);
      if (r.cb.n) sk_combo_text(&r,line,sizeof line);
    }
    printf("North Quarter: %s = %d\n",line,r.last_banked);
    EXPECT(spring && !r.bails && r.last_banked>=6000);
    EXPECT(strstr(line,"Flip Relay") && strstr(line,"Drop Pump") && strstr(line,"Spring Pop"));
  }
  /* A flat flip runs out of air before Double Heelroll finishes. */
  {
    skater r=wall_start;
    sk_step(&r,&k,&(input){.flip=true});
    for (int t=0;t<TPS && r.st!=SK_BAIL;t++) {
      bool tap=r.flip==0 && r.flip_t==FLIPS[0].len-3;
      sk_step(&r,&k,&(input){.sx=tap ? 1 : 0,.flip=tap,.sy=tap ? -1 : 0});
      EXPECT(!(r.ev&EV_TIMED));
    }
    EXPECT(r.st==SK_BAIL && !r.cb.n && !r.last_banked);
  }
  /* Follow the HUD on flat ground and link the release into a manual. */
  skater flat=wall_start;
  sk_step(&flat,&k,&NOIN);
  for (int t=0;t<18;t++) sk_step(&flat,&k,&(input){.ollie=true});
  sk_step(&flat,&k,&NOIN);
  bool released=false;
  for (int t=0;t<TPS && flat.st==SK_AIR;t++) {
    float eta=sk_grab_eta(&flat,&k);
    if (eta>=0 && eta<=GRAB_RELEASE_TICKS*TICK_DT) released=true;
    sk_step(&flat,&k,&(input){.grab=!released,.manual=released});
  }
  char summary[256];
  sk_combo_text(&flat,summary,sizeof summary);
  printf("Flat ground: %s\n",summary);
  EXPECT(released && flat.manual && flat.cb.n==4 && !strcmp(flat.cb.it[2].name,"Late Release"));
  for (int lead=0;lead<=6;lead++) {
    skater rider=wall_start;
    for (int t=1;t<=touch;t++) {
      if (t==touch-lead) {
        float eta=sk_drop_eta(&rider,&k);
        EXPECT(eta>0 && (eta<=PUMP_TICKS*TICK_DT)==(lead<6));
      }
      sk_step(&rider,&k,&(input){.sy=1,.manual=t>=touch-lead});
    }
    EXPECT(!rider.manual && !!(rider.ev&EV_TIMED)==(lead<6));
    if (lead==6) continue;
    EXPECT(rider.cb.n==coast_wall.cb.n+1 && vlen(rider.v)>vlen(coast_wall.v)+1);
    skater release=rider;
    for (int t=0;t<TPS && !rider.manual;t++) {
      sk_step(&rider,&k,&(input){.manual=true});
      sk_step(&release,&k,&NOIN);
    }
    EXPECT(rider.manual && rider.cb.n==coast_wall.cb.n+2 && !rider.score);
    EXPECT(!release.manual && release.cb.n);
    for (int t=0;t<15;t++) sk_step(&release,&k,&NOIN);
    EXPECT(release.score>0 && !release.cb.n);
  }
  park_free(&k);
  /* Ride from a named start at rest. Tap grind once per catch, using the
     same direction and descent cues the player gets. Roll away to bank. */
  static const struct { int park, side; const char *name; } lines[] = {
    {0,1,"Flat Bar"}, {1,-1,"Flat Bar"}, {2,-1,"Practice Rail"},
    {2,1,"Practice Rail"}, {3,1,"Roof Rail"}, {4,1,"Yard Rail"}
  };
  for (size_t j=0;j<sizeof lines/sizeof lines[0];j++) {
    memset(&k,0,sizeof k);
    park_build(&k,lines[j].park,PARKV_GAME);
    /* First follow the live hint. Then jump on each pair of painted
     * marks, even if a later park edit moves the hint elsewhere. */
    bool roof=lines[j].park==PARK_ROOFS;
    for (int mark=-1;mark<(roof ? ROOF_MARKS*ROOF_MARKS : 0);mark++) {
      skater r={0};
      sk_spawn(&r,&k,0);
      for (int i=0;i<k.nspawn && strcmp(k.spawn[r.spawn_i].name,lines[j].name);i++) {
        sk_step(&r,&k,&(input){.reset=true});
        sk_step(&r,&k,&NOIN);
      }
      EXPECT(!strcmp(k.spawn[r.spawn_i].name,lines[j].name) && r.start_hint_t>0);
      int want=roof ? 2 : 1;
      int hops=0, wait=0, transfers=0;
      bool tapped=false;
      for (int t=0;t<9*TPS && !r.score;t++) {
        input pad={0};
        if (t<2*TPS) {
          pad.sy=1;
          pad.ollie=t>=2*TPS-11;
        } else if (r.st==SK_AIR) {
          pad.grind = !hops ? t==2*TPS+26 : !tapped && sk_transfer_eta(&r,&k)<=.22f;
          if (pad.grind) tapped=true;
        } else if (r.st==SK_GRIND && hops<want) {
          int routes=sk_rail_routes(&r,&k);
          int route=hops ? HOP_STRAIGHT : lines[j].side<0 ? HOP_LEFT : HOP_RIGHT;
          if (mark>=0) {
            float x=hops ? roof_launch_x(mark%ROOF_MARKS) : roof_switch_x(mark/ROOF_MARKS);
            pad.ollie=r.p.x>=x;
            if (pad.ollie) EXPECT((routes & route) && r.p.x-x<.2f);
          } else if (routes & route) {
            pad.ollie=hops ? sk_rail_exit(&r,&k)<.17f : ++wait>=5;
          }
          if (pad.ollie && !hops) pad.sx=lines[j].side;
          if (pad.ollie) { hops++; tapped=false; }
        }
        sk_step(&r,&k,&pad);
        int count=0;
        for(int i=0;i<r.cb.n;i++) if(!strcmp(r.cb.it[i].name,"Rail Transfer")) count++;
        if (count>transfers) transfers=count;
      }
      if (mark>=0) printf("marks %d/%d ",mark/ROOF_MARKS+1,mark%ROOF_MARKS+1);
      printf("%s %s %+d: %d transfers, %d banked\n",k.name,lines[j].name,lines[j].side,transfers,r.score);
      EXPECT(transfers==want && r.score>0 && !r.bails && !r.start_hint_t);
    }
    park_free(&k);
  }
  /* Start on a descending approach to each original bar. Use the same
     button sequence a player sees in the hint, including both fork exits. */
  static const struct { int park; float x,y,z,side; int hints; } jumps[] = {
    {1, 12, 0, 32, -1, HOP_LEFT},
    {2, 22, 0, 36, -1, HOP_LEFT|HOP_RIGHT},
    {2, 22, 0, 36,  1, HOP_LEFT|HOP_RIGHT},
    {3,-40,10, -6,  1, HOP_RIGHT},
    {4,-26, 0, 10,  1, HOP_RIGHT},
  };
  for (size_t j=0; j<sizeof jumps/sizeof jumps[0]; j++) {
    memset(&k,0,sizeof k);
    park_build(&k,jumps[j].park,PARKV_GAME);
    skater r={0};
    sk_place(&r,&k,V(jumps[j].x,jumps[j].y,jumps[j].z),0,0);
    r.st=SK_AIR;
    r.p=r.takeoff=V(jumps[j].x,jumps[j].y+1,jumps[j].z);
    r.v=V(7,-1,0);
    r.f=V(1,0,0);
    r.air_t=5;
    sk_step(&r,&k,&(input){.grind=true});
    EXPECT(r.st==SK_GRIND && sk_rail_routes(&r,&k)==jumps[j].hints);
    int first=r.grind_run;
    sk_step(&r,&k,&(input){.ollie=true,.sx=jumps[j].side});
    EXPECT(sk_transfer_eta(&r,&k)<1);
    for(int i=0;i<60 && r.st==SK_AIR;i++)
      sk_step(&r,&k,&(input){.grind=sk_transfer_eta(&r,&k)<=.22f});
    EXPECT(r.st==SK_GRIND && r.grind_run!=first && r.cb.n==3 && !strcmp(r.cb.it[1].name,"Rail Transfer"));
    EXPECT(fabsf(r.p.z-jumps[j].z-2.1f*jumps[j].side)<.02f);
    if (jumps[j].park==3) {
      for(int i=0;i<180 && sk_rail_exit(&r,&k)>.17f;i++) sk_step(&r,&k,&NOIN);
      EXPECT(sk_rail_routes(&r,&k)==HOP_STRAIGHT);
      sk_step(&r,&k,&(input){.ollie=true});
      EXPECT(sk_transfer_eta(&r,&k)>1 && sk_transfer_eta(&r,&k)<1.5f);
      for(int i=0;i<85 && r.st==SK_AIR;i++)
        sk_step(&r,&k,&(input){.grind=sk_transfer_eta(&r,&k)<=.22f});
      EXPECT(r.st==SK_GRIND && r.p.x>-16 && fabsf(r.p.y-8.45f)<.01f);
      EXPECT(r.cb.n==6 && !strcmp(r.cb.it[3].name,"Last Bolt") && !strcmp(r.cb.it[4].name,"Rail Transfer"));
    }
    park_free(&k);
  }
  memset(&k,0,sizeof k);
  test_rail(&k);
  for (int dir=-1; dir<=1; dir+=2) {
    skater ride = {0};
    sk_place(&ride,&k,V(0,0,0),0,0);
    ride.st = SK_AIR;
    ride.p = ride.takeoff = V(0,1,0);
    ride.v = V(0,-1,6*dir);
    ride.f = V(0,0,dir);
    ride.air_t = 5;
    sk_step(&ride,&k,&(input){.grind=true});
    EXPECT(ride.st==SK_GRIND);
    skater rock=ride, steady=ride;
    for (int t=0;t<55;t++) {
      input shift={.sy=t<30 ? 1 : -1,.grind=t==6 || t==12 || t==30 || t==48};
      sk_step(&rock,&k,&shift);
      sk_step(&steady,&k,&NOIN);
      EXPECT(rock.st==SK_GRIND && rock.gv==steady.gv && rock.bal==steady.bal);
      EXPECT(rock.cb.n==1+(t>=23)+(t>=41));
      if (t==22) {
        skater out=rock;
        sk_step(&out,&k,&(input){.ollie=true});
        EXPECT(out.st==SK_AIR && out.cb.n==1);
      }
    }
    EXPECT(!strcmp(rock.cb.it[1].name,"Nose Run") && !strcmp(rock.cb.it[2].name,"Tail Drag"));
    EXPECT(rock.grind_kind==2 && rock.grind_t==55 && rock.grinds==1);
    sk_step(&rock,&k,&(input){.sy=1,.grind=true});
    EXPECT(!rock.rock_left && rock.grind_kind==2 && rock.cb.n==3);
    for(int i=0; i<2*TPS && sk_rail_exit(&ride,&k)>.21f; i++) sk_step(&ride,&k,&NOIN);
    EXPECT(sk_rail_exit(&ride,&k)>.20f && sk_rail_exit(&ride,&k)<.22f);
    skater early=ride;
    sk_step(&early,&k,&(input){.flip=true});
    EXPECT(early.st==SK_AIR && !(early.ev&EV_TIMED));
    sk_step(&ride,&k,&NOIN);
    EXPECT(sk_rail_exit(&ride,&k)>0 && sk_rail_exit(&ride,&k)<=RAIL_POP_WINDOW);
    if (ride.st!=SK_GRIND) continue;
    pedge *e=&k.e[ride.edge];
    int *join=ride.gv>0 ? &e->next : &e->prev;
    *join=ride.edge;
    EXPECT(sk_rail_exit(&ride,&k)<0);
    *join=-1;
    skater tip=ride;
    tip.grind_t=3;
    sk_step(&tip,&k,&(input){.flip=true});
    EXPECT(tip.st==SK_AIR && !(tip.ev&EV_TIMED));
    skater jump=ride;
    sk_step(&jump,&k,&(input){.ollie=true});
    EXPECT(jump.st==SK_AIR && (jump.ev&EV_TIMED) && jump.v.y>early.v.y+.8f);
    skater late=ride;
    for(int i=0;i<20 && late.st==SK_GRIND;i++) sk_step(&late,&k,&NOIN);
    EXPECT(late.st==SK_AIR && late.cb.n==1);
    sk_step(&ride,&k,&(input){.flip=true,.sy=1});
    EXPECT(ride.st==SK_AIR && (ride.ev&EV_TIMED) && ride.cb.n==2);
    skater coast=ride;
    int air=0;
    while(coast.st==SK_AIR && air<2*TPS) { sk_step(&coast,&k,&NOIN); air++; }
    EXPECT(coast.st==SK_ROLL && coast.cb.n==3 && !strcmp(coast.cb.it[2].name,"Corkscrew"));
    skater landing=ride;
    for (int t=1;t<air;t++) sk_step(&landing,&k,&NOIN);
    for (int speed=8;speed<=11;speed+=3) {
      skater fast=landing;
      fast.v.z=dir*speed;
      sk_step(&fast,&k,&(input){.manual=true,.sy=-1});
      EXPECT(fast.manual && fast.manual_kind==1 && (fast.ev&EV_TIMED));
      EXPECT(fabsf(vlen(fast.v)-(speed==8 ? 9 : 11))<.02f);
    }
    /* Both seats cross zero mid flip. One misses the landing, the other
     * can still win. A finished seat cannot restart or repeat its events. */
    static sim duel;
    duel = (sim){.k=k,.mode=MODE_BATTLE,.clock=1,.players=2,.winner=-1};
    duel.s[0]=duel.s[1]=ride;
    duel.s[1].score=100;
    input pads[MAXP]={0};
    sim_step(&duel,pads);
    EXPECT(duel.state==RUN_PLAY && duel.last_line==3 && !duel.s[0].score && duel.winner==-1);
    duel.s[1].f=V(1,0,0);
    for (int t=1;t<air;t++) sim_step(&duel,pads);
    EXPECT(duel.last_line==1 && duel.s[1].st==SK_BAIL && duel.s[1].score==100);
    pads[1].flip=true;
    for (int t=0;t<24;t++) sim_step(&duel,pads);
    EXPECT(duel.state==RUN_OVER && duel.winner==0 && duel.s[0].score==sk_combo_value(&coast.cb));
    EXPECT(!duel.s[1].ev && duel.s[1].score==100);
    duel = (sim){.k=k,.mode=MODE_ATTACK,.clock=1,.players=1};
    duel.s[0]=ride;
    sim_step(&duel,pads);
    duel.link_left=1;
    pads[0].manual=true;
    for (int t=1;t<air;t++) sim_step(&duel,pads);
    EXPECT(duel.state==RUN_OVER && duel.s[0].score==sk_combo_value(&coast.cb) && !duel.s[0].manual);
    /* A tap cannot rescue a board turned fully across the line or
     * score a free slide on a straight landing. */
    skater across=landing, straight=landing;
    across.f=V(1,0,0);
    sk_step(&across,&k,&(input){.grind=true});
    sk_step(&straight,&k,&(input){.grind=true});
    EXPECT(across.st==SK_BAIL && !across.cb.n);
    EXPECT(straight.st==SK_ROLL && straight.cb.n==coast.cb.n && !(straight.ev&EV_TIMED));
    skater sketch=landing;
    sketch.f=V(.6f,0,dir*.8f);
    skater slide=sketch;
    sk_step(&slide,&k,&(input){.grind=true});
    EXPECT(slide.st==SK_ROLL && (slide.ev&EV_TIMED) && fabsf(vlen(slide.v)-.85f*vlen(coast.v))<.01f);
    sk_step(&sketch,&k,&(input){.manual=true});
    EXPECT(sketch.manual && sketch.land_kind && !(sketch.ev&EV_TIMED));
    for(int lead=0; lead<=7; lead++) {
      skater s=ride;
      for(int t=1;t<=air;t++) sk_step(&s,&k,&(input){.manual=t>=air-lead});
      EXPECT(s.st==SK_ROLL && s.manual && s.cb.n==4);
      EXPECT(!!(s.ev&EV_TIMED)==(lead<6));
      EXPECT(fabsf(vlen(s.v)-vlen(coast.v)-(lead<6?1.25f:0))<.01f);
      EXPECT(s.cb.it[3].points==(lead<6?150:60));
      if(!lead) {
        char line[256];
        sk_combo_text(&s,line,sizeof line);
        printf("%+d %s = %d, %.2f m/s\n",dir,line,sk_combo_value(&s.cb),vlen(s.v));
        /* Same rail line, same flip, one tick either side of the charge. */
        skater held=s;
        for(int t=1;t<SPRING_TICKS;t++) sk_step(&held,&k,&NOIN);
        EXPECT(held.manual && held.spring_t==SPRING_TICKS-1);
        skater early=held;
        sk_step(&early,&k,&(input){.flip=true});
        EXPECT(early.st==SK_AIR && !(early.ev&EV_TIMED));
        sk_step(&held,&k,&NOIN);
        EXPECT(held.spring_t==SPRING_TICKS);
        skater drift=held;
        drift.mbal=.35f;
        sk_step(&drift,&k,&NOIN);
        EXPECT(drift.spring_t==SPRING_TICKS-2);
        sk_step(&drift,&k,&(input){.flip=true});
        EXPECT(!(drift.ev&EV_TIMED));
        sk_step(&held,&k,&(input){.flip=true});
        EXPECT(held.st==SK_AIR && !held.manual && (held.ev&EV_TIMED));
        EXPECT(held.v.y>early.v.y+.6f && held.cb.n==early.cb.n);
        EXPECT(!strcmp(held.cb.it[4].name,"Spring Pop"));
        EXPECT(held.cb.it[4].points==early.cb.it[4].points+100);
        for(int t=0;t<2*TPS && held.st==SK_AIR;t++) sk_step(&held,&k,&NOIN);
        EXPECT(held.st==SK_ROLL && held.cb.n==6 && !held.bails);
        for(int t=0;t<2*TPS && early.st==SK_AIR;t++) sk_step(&early,&k,&NOIN);
        EXPECT(early.st==SK_ROLL && held.peak_y>early.peak_y+.25f);
        printf("Spring Pop %.3f m, ordinary flip %.3f m\n",held.peak_y-held.takeoff_y,early.peak_y-early.takeoff_y);
        skater bail=s;
        sk_force_bail(&bail);
        EXPECT(bail.score==0 && bail.cb.n==0);
      }
      for(int t=0;t<24;t++) sk_step(&s,&k,&(input){.manual=t==12});
      EXPECT(s.score>0 && !s.cb.n && !s.bails);
    }
  }
  /* Mark a moving approach, then retry during a bail. Only the rider's
   * position and motion should come back. A second player stays put. */
  static sim run;
  sim_init(&run, PARK_SUNNY, MODE_FREE, 2);
  input pad[MAXP] = {0};
  skater *p=&run.s[0];
  pad[0].sy=1;
  for (int i=0;i<40;i++) sim_step(&run,pad);
  v3 start=p->p, speed=p->v, nose=p->f;
  EXPECT(vlen(speed)>1);
  pad[0]=(input){.grab=true,.reset=true};
  sim_step(&run,pad);
  EXPECT((p->ev&EV_MARK) && p->mark.saved && !run.s[1].mark.saved);
  pad[0]=NOIN;
  for (int i=0;i<24;i++) sim_step(&run,pad);
  EXPECT(vlen(vsub(p->p,start))>.4f);
  sk_force_bail(p);
  pad[0]=(input){.grab=true,.reset=true};
  sim_step(&run,pad);
  EXPECT((p->ev&EV_BAD_MARK) && vlen(vsub(p->mark.p,start))<.0001f);
  pad[0]=NOIN;
  sim_step(&run,pad);
  p->score=321;
  p->tokens=3;
  pad[0]=(input){.grind=true,.reset=true};
  sim_step(&run,pad);
  EXPECT(p->st==SK_ROLL && (p->ev&EV_RETRY) && !p->cb.n);
  EXPECT(p->ollie_armed);
  EXPECT(p->bails==1 && p->score==321 && p->tokens==3);
  EXPECT(vlen(vsub(p->p,start))<.0001f && vlen(vsub(p->v,speed))<.0001f && vlen(vsub(p->f,nose))<.0001f);
  sim_step(&run,pad);
  EXPECT(!(p->ev&EV_RETRY) && !p->buf_grind);
  EXPECT(p->mark.active && !p->mark.best);
  /* A short line, an unrelated bigger one, then three retries. */
  int scores[] = {400, 900, 250, 400, 650};
  int best[] = {400, 400, 400, 400, 650};
  for (int j=0;j<5;j++) {
    pad[0]=NOIN;
    sim_step(&run,pad);
    if (j>=2) {
      pad[0]=(input){.grind=true,.reset=true};
      sim_step(&run,pad);
      EXPECT(p->mark.active && p->mark.best==400);
    }
    p->cb.n=1;
    p->cb.it[0].points=scores[j];
    sk_combo_bank(p);
    EXPECT(!!(p->ev&EV_SPOT)==(j!=1));
    EXPECT(!p->mark.active && p->mark.best==best[j]);
    EXPECT(p->mark.previous==(j>=2 ? 400 : 0));
  }
  EXPECT(p->best_combo==900 && !run.s[1].mark.best);
  pad[0]=NOIN;
  sim_step(&run,pad);
  pad[0]=(input){.grab=true,.reset=true};
  sim_step(&run,pad);
  EXPECT(p->mark.active && !p->mark.best);
  sk_force_bail(p);
  EXPECT(!p->mark.active);
  /* tools/pads/spot-best.txt. Start crouching immediately after retry.
   * Missing that edge skips the ollie and changes the entire second line. */
  sim_init(&run,PARK_SUNNY,MODE_FREE,2);
  for (int t=0;t<430;t++) {
    int a=t>=215 ? t-143 : t;
    pad[0]=(input){
      .sy=t<72, .grab=t==72, .reset=t==72 || t==215,
      .ollie=a>=73 && a<96, .flip=t==102 || t==335,
      .sx=t>=245 && t<254, .grind=t==215 || t==294, .manual=t==298
    };
    sim_step(&run,pad);
    if (t==190) EXPECT(p->mark.best==350);
    if (t==216) EXPECT(p->crouch_t==1 && p->mark.active);
  }
  EXPECT(p->mark.previous==350 && p->mark.best==2415 && p->score==2765);
  EXPECT(!run.s[1].score && !run.s[1].mark.saved);
  pad[0]=(input){.ollie=true,.grind=true,.reset=true};
  sim_step(&run,pad);
  pad[0]=(input){.ollie=true};
  sim_step(&run,pad);
  EXPECT(!p->crouch_t && !p->ollie_armed);

  sim_init(&run,PARK_SUNNY,MODE_ATTACK,1);
  pad[0]=(input){.grab=true,.reset=true};
  sim_step(&run,pad);
  EXPECT(!p->mark.saved && p->spawn_i==1);
  run.clock=1;
  sim_step(&run,pad);
  EXPECT(run.state==RUN_OVER && !run.last_line);
  sim_free(&run);
#undef EXPECT
  park_free(&k);
  return errors!=0;
}

/* air toward a rail from the side at offset off and angle ang: did it lock on? */
static bool rail_shot(float off, float ang) {
  park k;
  memset(&k, 0, sizeof k);
  test_rail(&k);
  skater s;
  memset(&s, 0, sizeof s);
  sk_place(&s, &k, V(off, 0, 10), 0, 0);
  float sa, ca;
  cw_sincos(ang, &sa, &ca);
  s.st = SK_AIR;
  s.p = V(off + 2.0f * sa, 1.2f, -2 + 2.0f * ca);
  s.v = V(-6 * sa, 1.5f, -6 * ca);
  s.f = vnorm(V(s.v.x, 0, s.v.z)), s.u = V(0, 1, 0);
  s.flip = s.grab = -1;
  s.air_t = 5;
  s.takeoff = s.p;
  input in = NOIN;
  in.grind = true;
  bool locked = false;
  for (int t = 0; t < TPS; t++) {
    in.grind = (t & 1) == 0; /* pressed every other tick: a fresh press each time */
    sk_step(&s, &k, &in);
    if (s.st == SK_GRIND) { locked = true; break; }
    if (s.st == SK_ROLL) break;
  }
  park_free(&k);
  return locked;
}

/* ── the engine's Box3D, for the record: a frictionless sphere (a wheel's size) on the same meshes, stepped as the
 * engine steps a world (60 Hz, 4 substeps). Reported beside the solvers, not judged: the answer to "would the engine's
 * physics do for a board?" ── */
static cw_world3d b3_world(const park *k, cw_mesh3d *mesh) {
  cw_world3d_def wd = cw_world3d_default_def();
  wd.gravity = V(0, -GRAV, 0);
  wd.workers = 1;
  wd.substeps = 4;
  cw_world3d w = cw_world3d_create(&wd);
  int n = 0;
  for (int i = 0; i < k->nt; i++) n += k->t[i].surf != SURF_NONE;
  v3 *vs = malloc(sizeof *vs * (size_t)n * 3);
  int32_t *ix = malloc(sizeof *ix * (size_t)n * 3);
  int m = 0;
  for (int i = 0; i < k->nt; i++) {
    const ptri *t = &k->t[i];
    if (t->surf == SURF_NONE) continue;
    vs[m * 3] = t->a, vs[m * 3 + 1] = t->b, vs[m * 3 + 2] = t->c;
    ix[m * 3] = m * 3, ix[m * 3 + 1] = m * 3 + 1, ix[m * 3 + 2] = m * 3 + 2;
    m++;
  }
  *mesh = cw_mesh3d_create(vs, m * 3, ix, m);
  free(vs), free(ix);
  cw_body3d_def bd = cw_body3d_default_def();
  bd.type = CW_BODY_STATIC;
  cw_body3d g = cw_body3d_create(w, &bd);
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material.friction = 0;
  cw_shape3d_mesh(g, &sd, *mesh, V(1, 1, 1));
  return w;
}
static cw_body3d b3_ball(cw_world3d w, v3 p, v3 v) {
  cw_body3d_def bd = cw_body3d_default_def();
  bd.position = p;
  bd.linear_velocity = v;
  bd.bullet = true;
  bd.sleep = false;
  cw_body3d b = cw_body3d_create(w, &bd);
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material.friction = 0;
  sd.material.restitution = 0;
  cw_shape3d_sphere(b, &sd, V(0, 0, 0), 0.12f);
  return b;
}
static void box3d_report(void) {
  /* the quarter pipe: apex against v^2 / 2g, and ticks the ball spent off the ramp it should hug */
  float worst = 0;
  int hops = 0;
  const float SP[5] = { 5, 7, 9, 11, 13 };
  for (int i = 0; i < 5; i++) {
    park k;
    memset(&k, 0, sizeof k);
    test_quarter(&k, 3.0f, 10.0f);
    cw_mesh3d mesh;
    cw_world3d w = b3_world(&k, &mesh);
    cw_body3d b = b3_ball(w, V(0, 0.121f, 0), V(0, 0, -SP[i]));
    float apex = 0;
    for (int t = 0; t < TPS * 6; t++) {
      cw_world3d_step(w, TICK_DT);
      v3 p = cw_body3d_transform(b).p;
      if (p.y - 0.12f > apex) apex = p.y - 0.12f;
      phit h;
      /* off the surface: more than 3 cm between the ball and the ramp under it, along the ramp's normal */
      if (park_cast(&k, p, V(0, -1.0f, 0), 1u << SURF_RIDE, &h) && h.n.y > 0.3f && vdot(vsub(p, h.p), h.n) > 0.12f + 0.03f) hops++;
      if (cw_body3d_velocity(b).z > 0 && p.z > -1) break;
    }
    float want = SP[i] * SP[i] / (2 * GRAV), e = fabsf(apex / want - 1);
    if (e > worst) worst = e;
    cw_world3d_destroy(w);
    cw_mesh3d_destroy(mesh);
    park_free(&k);
  }
  /* the landing slope at speed */
  int through = 0, total = 0;
  {
    park k;
    memset(&k, 0, sizeof k);
    test_slope(&k);
    const float ZT[3] = { 9, 12, 15 };
    for (int a = 0; a < 6; a++)
      for (int sp = 0; sp < 6; sp++)
        for (int zt = 0; zt < 3; zt++) {
          cw_mesh3d mesh;
          cw_world3d w = b3_world(&k, &mesh);
          float speed = 12 + 3.0f * (float)sp, ang = 0.17f + 0.15f * (float)a, sa, ca;
          cw_sincos(ang, &sa, &ca);
          phit h;
          park_ground(&k, V(0, 20, ZT[zt]), 1, 30, &h);
          v3 vd = V(0, -sa, ca);
          cw_body3d b = b3_ball(w, vadd(vmad(h.p, vd, -1.2f), V(0, 0.75f, 0)), vmul(vd, speed));
          bool under = false;
          for (int t = 0; t < 30 && !under; t++) {
            cw_world3d_step(w, TICK_DT);
            v3 p = cw_body3d_transform(b).p;
            if (park_cast(&k, vadd(p, V(0, 20, 0)), V(0, -19.95f, 0), 1u << SURF_RIDE, &h) && h.p.y > p.y + 0.05f) under = true;
          }
          through += under, total++;
          cw_world3d_destroy(w);
          cw_mesh3d_destroy(mesh);
        }
    park_free(&k);
  }
  printf("{\"solver\":\"box3d\",\"apex_err\":%.4f,\"off_ramp_ticks\":%d,\"slope\":{\"through\":%d,\"total\":%d}}\n", (double)worst, hops, through, total);
}

static int cmd_phys(void) {
  box3d_report();
  for (int solver = 0; solver < 2; solver++) {
    physparams keep = g_phys;
    g_phys.no_friction = true;
    if (solver == 1) g_phys.no_substeps = g_phys.no_sweep = g_phys.no_smooth = true;
    /* energy: tall quarter (no lip), apex and return at several speeds */
    float worst_apex = 0, worst_back = 0;
    int hops = 0, bails = 0;
    char apexes[256] = "";
    size_t u = 0;
    const float SP[5] = { 5, 7, 9, 11, 13 };
    for (int i = 0; i < 5; i++) {
      float apex, back;
      int air, bail, deck;
      quarter_shot(3.0f, 10.0f, SP[i], &apex, &back, &air, &bail, &deck);
      float want = SP[i] * SP[i] / (2 * GRAV);
      float ea = fabsf(apex / want - 1), eb = back > 0 ? fabsf(back / SP[i] - 1) : 1;
      if (ea > worst_apex) worst_apex = ea;
      if (eb > worst_back) worst_back = eb;
      hops += air, bails += bail;
      u += (size_t)snprintf(apexes + u, sizeof apexes - u, "%s[%.2f,%.3f,%.3f]", i ? "," : "", (double)SP[i], (double)apex, (double)want);
    }
    /* vert: a 3.5 m quarter with vert at 10 m/s: out over the coping and back onto the ramp */
    float vapex, vback;
    int vair, vbail, vdeck;
    quarter_shot(3.0f, 3.5f, 10.0f, &vapex, &vback, &vair, &vbail, &vdeck);
    float vwant = 100.0f / (2 * GRAV);
    int through, total, bad_land;
    slope_shots(&through, &total, &bad_land);
    int lock_in = 0, lock_n = 0, lock_out = 0;
    const float OFF[4] = { 0, 0.2f, 0.35f, 0.5f }, ANG[4] = { 0, 0.3f, 0.6f, 0.9f };
    for (int a = 0; a < 4; a++)
      for (int o = 0; o < 4; o++) lock_n++, lock_in += rail_shot(OFF[o], ANG[a]);
    lock_out += rail_shot(0.9f, 0) + rail_shot(1.2f, 0.3f);
    printf("{\"solver\":\"%s\",\"apex_err\":%.4f,\"back_err\":%.4f,\"hop_ticks\":%d,\"bails\":%d,\"apexes\":[%s],\"vert\":{\"apex\":%.3f,\"want\":%.3f,\"back\":%.3f,"
           "\"bail\":%d,\"deck\":%d},\"slope\":{\"through\":%d,\"total\":%d,\"bails\":%d},\"rail\":{\"locked\":%d,\"of\":%d,\"wrong\":%d}}\n",
           solver ? "naive" : "game", (double)worst_apex, (double)worst_back, hops, bails, apexes, (double)vapex, (double)vwant, (double)vback, vbail, vdeck, through,
           total, bad_land, lock_in, lock_n, lock_out);
    g_phys = keep;
  }
  return 0;
}

/* ── run-outs ───────────────────────────────────────────────────────────── */

/* one landing on flat ground: the board turned `off` radians from the way it flies at `speed` m/s, coming down from
   0.6 m. What became of it: 0 rolled away, 1 ran it out (on foot, then back on the board rolling), 2 fell */
static int landing_shot(float speed, float off, int *back_on, float *on_speed) {
  park k;
  memset(&k, 0, sizeof k);
  test_rail(&k); /* (its flat ground; the rail is far off the line) */
  skater s;
  memset(&s, 0, sizeof s);
  sk_place(&s, &k, V(-12, 0, 0), 0, 0);
  s.st = SK_AIR;
  s.p.y += 0.6f;
  v3 dir = V(1, 0, 0);
  s.v = vmul(dir, speed);
  s.v.y = 0;
  s.f = V(cw_cos(off), 0, cw_sin(off));
  s.u = V(0, 1, 0);
  s.takeoff = s.p, s.takeoff_y = s.p.y;
  int what = -1, t_bail = -1;
  *back_on = 0, *on_speed = 0;
  for (int t = 0; t < TPS * 4; t++) {
    sk_step(&s, &k, &NOIN);
    if (what < 0 && s.st == SK_ROLL) { what = 0; break; }
    if (what < 0 && s.st == SK_BAIL) what = s.runout ? 1 : 2, t_bail = t;
    if (what > 0 && s.st == SK_ROLL) { *back_on = t - t_bail, *on_speed = vlen(s.v); break; }
  }
  park_free(&k);
  return what;
}
static int cmd_runout(void) {
  /* near misses at a pace that can be run off (sideways by a little past what rolls away), the same too fast, a board
     right across the run, and a clean one */
  int near_slow = 0, near_n = 0, fast_fell = 0, fast_n = 0, across_fell = 0, clean = 0, back_max = 0;
  float on_max = 0;
  const float SLOW[3] = { 3.0f, 4.5f, 6.0f }, NEAR[3] = { 0.9f, 1.0f, 1.15f };
  for (int a = 0; a < 3; a++)
    for (int b = 0; b < 3; b++) {
      int back;
      float on;
      int w = landing_shot(SLOW[a], NEAR[b], &back, &on);
      near_n++, near_slow += w == 1;
      if (w == 1 && back > back_max) back_max = back;
      if (w == 1 && on > on_max) on_max = on;
      int b2;
      float o2;
      fast_n++, fast_fell += landing_shot(9.0f + 2.0f * (float)a, NEAR[b], &b2, &o2) == 2;
    }
  int b3;
  float o3;
  across_fell = landing_shot(4.0f, 1.5f, &b3, &o3) == 2;
  clean = landing_shot(5.0f, 0.15f, &b3, &o3) == 0;
  printf("{\"near\":%d,\"near_n\":%d,\"fast_fell\":%d,\"fast_n\":%d,\"across_fell\":%d,\"clean\":%d,\"back_ticks\":%d,\"on_speed\":%.2f,\"runout_ticks\":%d}\n", near_slow,
         near_n, fast_fell, fast_n, across_fell, clean, back_max, (double)on_max, RUNOUT_TICKS);
  return 0;
}

/* ── parks ──────────────────────────────────────────────────────────────── */

/* a bot on one line: up to `tries` goes (each a different trick plan); 1 when one did the feature */
static int line_ok(int park_id, int variant, int line, int tries, int *ticks) {
  for (int t = 0; t < tries; t++) {
    static sim S;
    memset(&S, 0, sizeof S);
    S.park_id = park_id;
    S.players = 1;
    park_build(&S.k, park_id, variant);
    S.s[0].rng = 777u + (uint32_t)t * 31u;
    sk_spawn(&S.s[0], &S.k, 0);
    S.state = RUN_PLAY;
    bot b;
    bot_init(&b, 99u + (uint32_t)t * 7919u + (uint32_t)line * 13u, 2);
    b.want_line = line;
    input in[MAXP];
    memset(in, 0, sizeof in);
    int ok = 0;
    bool trace = getenv("SKATE_TRACE") != NULL;
    for (int tk = 0; tk < TPS * 40; tk++) {
      bot_tick(&b, &S, 0, &in[0]);
      sim_step(&S, in);
      const skater *s = &S.s[0];
      if (trace && (tk % 4 == 0 || s->ev))
        printf("    t%4d ph%d %-5s p(%6.2f %5.2f %6.2f) v%5.2f vy%5.2f u.y%5.2f in(%4.1f %4.1f %c%c%c%c%c%c) ev%x cb%d air%d spin%.2f\n", tk, b.phase, sk_state_name(s->st), (double)s->p.x,
               (double)s->p.y, (double)s->p.z, (double)vlen(s->v), (double)s->v.y, (double)s->u.y, (double)in[0].sx, (double)in[0].sy, in[0].ollie ? 'O' : '.', in[0].flip ? 'F' : '.',
               in[0].grab ? 'G' : '.', in[0].grind ? 'R' : '.', in[0].manual ? 'M' : '.', in[0].reset ? 'B' : '.', s->ev, s->cb.n, s->air_t, (double)s->spin);
      if (b.lines_done) { ok = 1; *ticks = tk; break; }
      if (b.lines_failed) break;
    }
    park_free(&S.k);
    if (ok) return 1;
  }
  return 0;
}

/* the bots' routes between lines: two sharp bots skate the park freely for three minutes (as the auto cart does); how
   many line starts they reached on the board, walked to, and gave up on */
static void routes(int park_id, int *rides, int *hikes, int *given_up, int *lines) {
  static sim S;
  memset(&S, 0, sizeof S);
  sim_init(&S, park_id, MODE_FREE, 2);
  bot B[2];
  for (int i = 0; i < 2; i++) bot_init(&B[i], 4242u + (uint32_t)i * 77u + (uint32_t)park_id * 13u, 2);
  for (int t = 0; t < TPS * 180; t++) {
    input in[MAXP];
    memset(in, 0, sizeof in);
    for (int i = 0; i < 2; i++) bot_tick(&B[i], &S, i, &in[i]);
    sim_step(&S, in);
  }
  *rides = B[0].rides + B[1].rides, *hikes = B[0].hikes + B[1].hikes, *given_up = B[0].route_fails + B[1].route_fails, *lines = B[0].lines_done + B[1].lines_done;
  sim_free(&S);
}

static int cmd_parks(int only) {
  int bad = 0, ctl_gu = 0, ctl_parks = 0;
  for (int p = 0; p < PARK_COUNT; p++) {
    if (only >= 0 && p != only) continue;
    park k;
    memset(&k, 0, sizeof k);
    park_build(&k, p, PARKV_GAME);
    char why[4096];
    int fl = park_check_floats(&k, why, sizeof why);
    printf("park %d %s: %d triangles, %d edges, %d lines, %d gaps, %d tokens, %d start points, %d rest points: %d floating\n", p, k.name, k.nt, k.ne, k.nline, k.ngap,
           k.ntoken, k.nspawn, k.nrest, fl);
    if (fl) printf("%s", why), bad++;
    for (int l = 0; l < k.nline; l++) {
      int ticks = 0;
      int ok = line_ok(p, PARKV_GAME, l, 4, &ticks);
      printf("  line %-2d %-16s %s%s (%.1f s)\n", l, k.line[l].name, ok ? "ok" : "FAIL", ok ? "" : ": not skated", (double)ticks / TPS);
      if (!ok) bad++;
    }
    /* the controls */
    park c;
    memset(&c, 0, sizeof c);
    park_build(&c, p, PARKV_FLOAT);
    int cf = park_check_floats(&c, NULL, 0);
    printf("  control float: %d floating %s\n", cf, cf ? "(fails as it must)" : "CONTROL PASSED (a failure)");
    if (!cf) bad++;
    park_free(&c);
    /* the blocked line (a wall across its approach) and the short kicker's gap: each must not be skated */
    int rl = k.ctl_block_line, gl = k.ctl_short_line;
    if (rl >= 0) {
      int ticks;
      int ok = line_ok(p, PARKV_BLOCK, rl, 4, &ticks);
      printf("  control block (%s): %s\n", k.line[rl].name, ok ? "CONTROL PASSED (a failure)" : "fails as it must");
      if (ok) bad++;
    }
    if (gl >= 0) {
      int ticks;
      int ok = line_ok(p, PARKV_SHORT, gl, 4, &ticks);
      printf("  control short kicker (%s): %s\n", k.line[gl].name, ok ? "CONTROL PASSED (a failure)" : "fails as it must");
      if (ok) bad++;
    }
    /* the routes: every one the bots set off on reached its start, on the board (the planner's grid true to the park);
       the control plans blind to the park (a straight line through whatever is in the way): its routes must run into
       things and be given up */
    {
      int rides, hikes, gu, lines;
      routes(p, &rides, &hikes, &gu, &lines);
      bool ok = gu == 0 && rides >= 4;
      printf("  routes: %d starts reached on the board, %d walked to (none there on wheels), %d given up, %d lines skated: %s\n", rides, hikes, gu, lines, ok ? "ok" : "FAIL");
      if (!ok) bad++;
      g_nav_ignore_walls = true;
      routes(p, &rides, &hikes, &gu, &lines);
      g_nav_ignore_walls = false;
      printf("  control blind routes: %d reached, %d given up\n", rides, gu);
      ctl_gu += gu, ctl_parks += gu > 0;
    }
    park_free(&k);
  }
  /* (an open park can be crossed in a straight line: the control must fail on most of them, not each) */
  int ran = only >= 0 ? 1 : PARK_COUNT;
  if (ctl_parks * 2 > ran) printf("control blind routes: %d given up in %d of %d parks (fails as it must)\n", ctl_gu, ctl_parks, ran);
  else printf("control blind routes: %d given up in %d of %d parks: CONTROL PASSED (a failure)\n", ctl_gu, ctl_parks, ran), bad++;
  printf(bad ? "parks FAIL: %d problems\n" : "parks ok\n", bad);
  return bad ? 1 : 0;
}

/* ── soak ───────────────────────────────────────────────────────────────── */

static long rss_kb(void) {
#if defined(__linux__)
  FILE *f = fopen("/proc/self/statm", "r");
  long pages = 0, res = 0;
  if (f) {
    if (fscanf(f, "%ld %ld", &pages, &res) != 2) res = 0;
    fclose(f);
  }
  return res * (sysconf(_SC_PAGESIZE) / 1024);
#else
  return 0;
#endif
}
static bool finite3(v3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

static int cmd_soak(int minutes, int players, int park0) {
  static sim S;
  bot B[MAXP];
  long first = 0;
  int parks_done = 0, lines_done = 0, lines_failed = 0, bails = 0, tricks = 0, grinds = 0, manuals = 0, lost = 0, rides = 0, hikes = 0, given_up = 0;
  long long score = 0;
  bool inject = getenv("SKATE_SOAK_INJECT") != NULL;
  int per_park = TPS * 60 * 2, total = TPS * 60 * minutes;
  int park_id = park0 >= 0 ? park0 : 0;
  memset(&S, 0, sizeof S);
  sim_init(&S, park_id, MODE_FREE, players);
  for (int i = 0; i < MAXP; i++) bot_init(&B[i], 1000u + (uint32_t)i, i % 3);
  for (int t = 0; t < total; t++) {
    input in[MAXP];
    memset(in, 0, sizeof in);
    for (int i = 0; i < S.players; i++) bot_tick(&B[i], &S, i, &in[i]);
    if (getenv("SKATE_TRACEP") && t > atoi(getenv("SKATE_TRACEP")) - 400 && t <= atoi(getenv("SKATE_TRACEP"))) { int ti = getenv("SKATE_TRACEI") ? atoi(getenv("SKATE_TRACEI")) : 0; const skater *s = &S.s[ti]; printf("  t%d ph%d line %d st %d p(%.2f %.2f %.2f) v(%.2f %.2f %.2f) u(%.2f %.2f %.2f) in(%.2f %.2f %c%c%c%c%c) ri %d/%d\n", t, B[ti].phase, B[ti].line, s->st, (double)s->p.x, (double)s->p.y, (double)s->p.z, (double)s->v.x, (double)s->v.y, (double)s->v.z, (double)s->u.x, (double)s->u.y, (double)s->u.z, (double)in[ti].sx, (double)in[ti].sy, in[ti].ollie ? 79 : 46, in[ti].flip ? 70 : 46, in[ti].grab ? 71 : 46, in[ti].grind ? 82 : 46, in[ti].manual ? 77 : 46, B[ti].route_i, B[ti].route_n); }
    int pv[MAXP], pf[MAXP];
    for (int i = 0; i < MAXP; i++) pv[i] = S.s[i].vert, pf[i] = S.s[i].flip;
    sim_step(&S, in);
    if (inject && t == TPS * 30) S.s[0].v.x = NAN;
    if (getenv("SKATE_BAILS")) for (int i = 0; i < S.players; i++) if (S.s[i].ev & EV_BAIL) printf("bail p%d park %d skill %d: %s (line %d phase %d, p %.1f %.1f %.1f, v %.1f %.1f %.1f, vert %d, flip %d)\n", i, S.park_id, B[i].skill, S.s[i].bail_why ? S.s[i].bail_why : "?", B[i].line, B[i].phase, (double)S.s[i].p.x, (double)S.s[i].p.y, (double)S.s[i].p.z, (double)S.s[i].bail_v.x, (double)S.s[i].bail_v.y, (double)S.s[i].bail_v.z, pv[i], pf[i]);
    for (int i = 0; i < S.players; i++) {
      const skater *s = &S.s[i];
      if (!finite3(s->p) || !finite3(s->v) || !finite3(s->f) || !finite3(s->u)) {
        printf("soak FAIL: skater %d not finite at tick %d (park %d)\n", i, t, S.park_id);
        return 1;
      }
      if (s->p.x < S.k.lo.x - 1 || s->p.x > S.k.hi.x + 1 || s->p.z < S.k.lo.z - 1 || s->p.z > S.k.hi.z + 1 || s->p.y < S.k.lo.y - 1) {
        printf("soak FAIL: skater %d left the park at (%.2f %.2f %.2f) tick %d (park %d)\n", i, (double)s->p.x, (double)s->p.y, (double)s->p.z, t, S.park_id);
        return 1;
      }
      if (s->st == SK_ROLL) { /* on a surface: never under one */
        phit h;
        if (park_cast(&S.k, vadd(s->p, V(0, -0.08f, 0)), V(0, 3, 0), 1u << SURF_RIDE, &h) && h.p.y > s->p.y + 0.05f && h.fn.y > 0.5f) {
          printf("soak FAIL: skater %d under a surface at (%.2f %.2f %.2f) tick %d (park %d)\n", i, (double)s->p.x, (double)s->p.y, (double)s->p.z, t, S.park_id);
          return 1;
        }
      }
    }
    if ((t + 1) % per_park == 0 || t + 1 == total) {
      for (int i = 0; i < S.players; i++) {
        const skater *s = &S.s[i];
        bails += s->bails, tricks += s->tricks, grinds += s->grinds, manuals += s->manuals, lost += s->lost, score += s->score;
        lines_done += B[i].lines_done, lines_failed += B[i].lines_failed, rides += B[i].rides, hikes += B[i].hikes, given_up += B[i].route_fails;
        B[i].lines_done = B[i].lines_failed = B[i].rides = B[i].hikes = B[i].route_fails = 0;
      }
      printf("park %d done (cycle %d): rss %ld kB\n", S.park_id, parks_done / PARK_COUNT, rss_kb());
      parks_done++;
      if (park0 < 0) park_id = (park_id + 1) % PARK_COUNT;
      sim_init(&S, park_id, MODE_FREE, players);
      for (int i = 0; i < MAXP; i++) B[i].phase = 0;
    }
    if ((t + 1) % (TPS * 60) == 0) {
      long r = rss_kb();
      if (!first) first = r;
      printf("minute %d: rss %ld kB (first minute %ld)\n", (t + 1) / (TPS * 60), r, first);
      fflush(stdout);
    }
  }
  printf("soak stats: %d parks, %d lines skated, %d missed, %d tricks, %d grinds, %d manuals, %d bails, %lld points, %d lost\n", parks_done, lines_done, lines_failed, tricks,
         grinds, manuals, bails, score, lost);
  printf("soak routes: %d starts reached on the board, %d walked to (no way there on wheels), %d routes given up\n", rides, hikes, given_up);
  if (lost) { printf("soak FAIL: %d falls out of the world\n", lost); return 1; }
  printf("soak ok: %d minutes, %d players\n", minutes, players);
  return 0;
}

/* ── a pad script, played on the simulation alone (tuning tests/skate-feel.json without a GPU) ──
 * stdin: lines "frame lx ly buttons..." (node turns the JSON into them); the run starts at frame `start` (the frame its
 * setup screen was confirmed on, plus one), park 0, free skate, one player */
static int cmd_script(int start) {
  static sim S;
  memset(&S, 0, sizeof S);
  sim_init(&S, PARK_SUNNY, MODE_FREE, 1);
  int fr[256];
  input in[256];
  int n = 0;
  char line[512];
  while (n < 256 && fgets(line, sizeof line, stdin)) {
    float lx = 0, ly = 0;
    int off = 0;
    if (sscanf(line, "%d %f %f%n", &fr[n], &lx, &ly, &off) < 3) continue;
    memset(&in[n], 0, sizeof in[n]);
    in[n].sx = lx, in[n].sy = -ly;
    const char *b = line + off;
    in[n].ollie = strstr(b, "south") != NULL, in[n].flip = strstr(b, "west") != NULL, in[n].grab = strstr(b, "east") != NULL;
    in[n].grind = strstr(b, "north") != NULL, in[n].manual = strstr(b, " l") != NULL || strstr(b, " r") != NULL, in[n].reset = strstr(b, "back") != NULL;
    n++;
  }
  int k = 0;
  input cur;
  memset(&cur, 0, sizeof cur);
  for (int f = start; f < 720; f++) {
    while (k < n && fr[k] <= f) cur = in[k++];
    input ins[MAXP];
    memset(ins, 0, sizeof ins);
    ins[0] = cur;
    sim_step(&S, ins);
    const skater *s = &S.s[0];
    if (s->ev) printf("f%d %-5s p(%.1f %.1f %.1f) v%.1f ev%x cb%d %s%s\n", f, sk_state_name(s->st), (double)s->p.x, (double)s->p.y, (double)s->p.z, (double)vlen(s->v), s->ev, s->cb.n,
                      s->ev & EV_BAIL ? "BAIL " : "", s->ev & EV_BAIL && s->bail_why ? s->bail_why : "");
  }
  printf("tricks %d bails %d score %d tick %d hash %u\n", S.s[0].tricks, S.s[0].bails, S.s[0].score, S.tick, S.hash);
  return 0;
}

/* ── the auto cart's run, simulation only: the same bots and seeds as main.c's skate_auto (tuning) ── */
static int cmd_auto(int park_id, int players, int ticks) {
  static sim S;
  memset(&S, 0, sizeof S);
  sim_init(&S, park_id, players > 1 ? MODE_BATTLE : MODE_ATTACK, players);
  bot B[MAXP];
  for (int i = 0; i < MAXP; i++) bot_init(&B[i], 1000u + (uint32_t)i * 77u + (uint32_t)park_id * 13u, 2);
  for (int t = 0; t < ticks; t++) {
    static int ph_was[MAXP] = { -1, -1, -1, -1 };
    if (getenv("SKATE_ROUTES"))
      for (int i = 0; i < S.players; i++)
        if (B[i].phase != ph_was[i]) {
          ph_was[i] = B[i].phase;
          printf("t%d p%d phase %d line %d %s at (%.1f %.1f %.1f) v %.1f st %d rides %d hikes %d given up %d\n", t, i, B[i].phase, B[i].line, B[i].line >= 0 ? S.k.line[B[i].line].name : "-", (double)S.s[i].p.x, (double)S.s[i].p.y, (double)S.s[i].p.z, (double)vlen(S.s[i].v), S.s[i].st, B[i].rides, B[i].hikes, B[i].route_fails);
        }
    input in[MAXP];
    memset(in, 0, sizeof in);
    for (int i = 0; i < S.players; i++) bot_tick(&B[i], &S, i, &in[i]);
    if (getenv("SKATE_TRACEP") && t % 6 == 0) { int i = atoi(getenv("SKATE_TRACEP")); const skater *s = &S.s[i]; printf("  t%d ph%d p(%.2f %.2f %.2f) v(%.2f %.2f %.2f) u.y %.2f in(%.2f %.2f) ri %d/%d\n", t, B[i].phase, (double)s->p.x, (double)s->p.y, (double)s->p.z, (double)s->v.x, (double)s->v.y, (double)s->v.z, (double)s->u.y, (double)in[i].sx, (double)in[i].sy, B[i].route_i, B[i].route_n); }
    sim_step(&S, in);
    for (int i = 0; i < S.players; i++) {
      if (getenv("SKATE_SCAN")) {
        if (i != 0 || t % 10) continue;
        printf("t%d", t);
        for (int j = 0; j < S.players; j++) printf(" %c%c%d", "RAGB"[S.s[j].st], S.s[j].grab >= 0 ? 'g' : S.s[j].flip >= 0 ? 'f' : S.s[j].manual ? 'm' : '.', (int)S.s[j].p.y);
        printf("\n");
        continue;
      }
      if (S.s[i].ev & (EV_BAIL | EV_COMBO) || t % 120 == 0)
        printf("t%d p%d ph%d line %d %-5s p(%.1f %.1f %.1f) v%.1f score %d%s%s\n", t, i, B[i].phase, B[i].line, sk_state_name(S.s[i].st), (double)S.s[i].p.x, (double)S.s[i].p.y,
               (double)S.s[i].p.z, (double)vlen(S.s[i].v), S.s[i].score, S.s[i].ev & EV_BAIL ? " BAIL " : "", S.s[i].ev & EV_BAIL && S.s[i].bail_why ? S.s[i].bail_why : "");
    }
  }
  printf("final tick %d clock %d hash %u score [%d,%d,%d,%d] tricks [%d,%d,%d,%d] bails [%d,%d,%d,%d] grinds [%d,%d,%d,%d] manuals [%d,%d,%d,%d] tokens [%d,%d,%d,%d] best_combo [%d,%d,%d,%d] lines [%d,%d,%d,%d] state [%d,%d,%d,%d]\n", S.tick, S.clock, S.hash,
         S.s[0].score, S.s[1].score, S.s[2].score, S.s[3].score, S.s[0].tricks, S.s[1].tricks, S.s[2].tricks, S.s[3].tricks, S.s[0].bails, S.s[1].bails, S.s[2].bails, S.s[3].bails,
         S.s[0].grinds, S.s[1].grinds, S.s[2].grinds, S.s[3].grinds, S.s[0].manuals, S.s[1].manuals, S.s[2].manuals, S.s[3].manuals, S.s[0].tokens, S.s[1].tokens, S.s[2].tokens, S.s[3].tokens,
         S.s[0].best_combo, S.s[1].best_combo, S.s[2].best_combo, S.s[3].best_combo, B[0].lines_done, B[1].lines_done, B[2].lines_done, B[3].lines_done, S.s[0].st, S.s[1].st, S.s[2].st, S.s[3].st);
  printf("routes: rides [%d,%d,%d,%d] hikes [%d,%d,%d,%d] given up [%d,%d,%d,%d] lines missed [%d,%d,%d,%d]\n", B[0].rides, B[1].rides, B[2].rides, B[3].rides, B[0].hikes, B[1].hikes, B[2].hikes, B[3].hikes, B[0].route_fails, B[1].route_fails, B[2].route_fails, B[3].route_fails, B[0].lines_failed, B[1].lines_failed, B[2].lines_failed, B[3].lines_failed);
  return 0;
}

/* ── the route planner's map: from each start point, which lines' starts it can skate to (tuning) ── */
static int cmd_nav(void) {
  if (getenv("SKATE_NAVROUTE")) { /* park,x,y,z,x,y,z: the route between two points, a cell a line */
    int p;
    v3 a, e;
    if (sscanf(getenv("SKATE_NAVROUTE"), "%d,%f,%f,%f,%f,%f,%f", &p, &a.x, &a.y, &a.z, &e.x, &e.y, &e.z) != 7) return 2;
    park k;
    memset(&k, 0, sizeof k);
    park_build(&k, p, PARKV_GAME);
    nav_flood(&k, nav_cell(&k, a));
    int r[2000], n = nav_route(&k, nav_cell(&k, e), r, 2000);
    for (int i = 0; i < n; i++) {
      v3 q = nav_point(&k, r[i]);
      printf("%d (%.2f %.2f %.2f) cost %.2f\n", i, (double)q.x, (double)q.y, (double)q.z, (double)nav_dist(&k, r[i]));
    }
    return 0;
  }
  for (int p = 0; p < PARK_COUNT; p++) {
    park k;
    memset(&k, 0, sizeof k);
    park_build(&k, p, PARKV_GAME);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int c0 = nav_cell(&k, k.spawn[0].p);
    nav_flood(&k, c0);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    printf("park %d %s: first flood %.1f ms\n", p, k.name, (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-6);
    for (int a = -1; a < k.nline; a++) {
      v3 from = a < 0 ? k.spawn[0].p : k.line[a].start;
      int c = nav_cell(&k, from);
      clock_gettime(CLOCK_MONOTONIC, &t0);
      nav_flood(&k, c);
      clock_gettime(CLOCK_MONOTONIC, &t1);
      printf("  %-16s cell %6d (%.1f ms):", a < 0 ? "spawn 0" : k.line[a].name, c, (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-6);
      for (int b = 0; b < k.nline; b++) {
        float d = nav_dist(&k, nav_cell(&k, k.line[b].start));
        if (d < 1e29f) printf(" %d:%.0f", b, (double)d);
        else printf(" %d:-", b);
      }
      printf("\n");
      int mp = -9, ml = -9;
      if (getenv("SKATE_NAVMAP")) sscanf(getenv("SKATE_NAVMAP"), "%d,%d", &mp, &ml);
      if (mp == p && ml == a) /* a metre a character: '.' reached, ':' a reached slope, 'o' skateable but not reached, ' ' not skateable */
        for (float z = k.lo.z; z < k.hi.z; z += 1.0f) {
          for (float x = k.lo.x; x < k.hi.x; x += 1.0f) {
            phit h;
            bool w = park_ground(&k, V(x, k.hi.y + 1, z), 0, k.hi.y - k.lo.y + 3, &h) && h.n.y >= 0.85f;
            int c = nav_cell(&k, V(x, w ? h.p.y : 0, z));
            float d = nav_dist(&k, c);
            putchar(!w ? ' ' : d < 1e29f ? (h.n.y < 0.985f ? ':' : '.') : 'o');
          }
          putchar('\n');
        }
    }
    park_free(&k);
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 2 && !strcmp(argv[1], "nav")) return cmd_nav();
  if (argc >= 6 && !strcmp(argv[1], "ground")) { /* skate_check ground <park> x y z: the ride surfaces under a point (development) */
    park k;
    memset(&k, 0, sizeof k);
    park_build(&k, atoi(argv[2]), 0);
    v3 p = V((float)atof(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]));
    for (float y = p.y + 0.5f; y > p.y - 1.0f; y -= 0.25f) {
      phit h;
      bool g = park_cast(&k, V(p.x, y, p.z), V(0, -0.3f, 0), 1u << SURF_RIDE, &h);
      printf("from %.2f: %s", (double)y, g ? "hit" : "none");
      if (g) printf(" y %.3f n %.2f %.2f %.2f tri %d piece %d", (double)h.p.y, (double)h.n.x, (double)h.n.y, (double)h.n.z, h.tri, k.t[h.tri].piece);
      printf("\n");
    }
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "links")) return cmd_links();
  if (argc >= 2 && !strcmp(argv[1], "phys")) return cmd_phys();
  if (argc >= 2 && !strcmp(argv[1], "runout")) { g_no_runout = getenv("SKATE_NO_RUNOUT") != NULL; return cmd_runout(); }
  if (argc >= 2 && !strcmp(argv[1], "auto")) return cmd_auto(argc > 2 ? atoi(argv[2]) : 0, argc > 3 ? atoi(argv[3]) : 2, argc > 4 ? atoi(argv[4]) : 1500);
  if (argc >= 2 && !strcmp(argv[1], "script")) return cmd_script(argc > 2 ? atoi(argv[2]) : 71);
  if (argc >= 2 && !strcmp(argv[1], "parks")) return cmd_parks(argc > 2 ? atoi(argv[2]) : -1);
  if (argc >= 4 && !strcmp(argv[1], "line")) { /* skate_check line <park> <line> [variant] [tries]: one line, traced with SKATE_TRACE */
    int ticks = 0;
    int ok = line_ok(atoi(argv[2]), argc > 4 ? atoi(argv[4]) : 0, atoi(argv[3]), argc > 5 ? atoi(argv[5]) : 1, &ticks);
    printf("line %s %s: %s\n", argv[2], argv[3], ok ? "ok" : "FAIL");
    return !ok;
  }
  if (argc >= 2 && !strcmp(argv[1], "bakehash")) { /* each park's drawn shape: its bake must have been made for it */
    for (int n = 0; n < PARK_COUNT; n++) {
      park k;
      memset(&k, 0, sizeof k);
      park_build(&k, n, argc > 2 ? atoi(argv[2]) : 0);
      printf("park %d %08x\n", n, park_geom_hash(&k));
      park_free(&k);
    }
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "soak")) return cmd_soak(argc > 2 ? atoi(argv[2]) : 5, argc > 3 ? atoi(argv[3]) : 2, argc > 4 ? atoi(argv[4]) : -1);
  fprintf(stderr, "usage: skate_check phys | parks [n] | soak <minutes> <players> [park]\n");
  return 2;
}
