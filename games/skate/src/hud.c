/* skate HUD: each player's corner of the screen (their split view), drawn with the engine's 2D pass and button
 * prompts. The score, the clock, the combo building up (its tricks, its points times the multiplier), the balance
 * meter of a grind (across) or a manual (up and down), the line a landed combo leaves ("+12,400"), the goals of a score
 * attack, the controls at the start of a run. Then the setup screen (mode, park, skaters) and the results.
 * Text sizes are shares of the canvas height (26 px at 1080 lines and up for body text). */
#include <stdio.h>
#include <string.h>

#include "cartwheel/prompt.h"
#include "cartwheel/shell.h"
#include "view.h"

static cw_font F, display;
typedef struct popup { char text[48]; int points, kind, t; } popup;
static popup POP[MAXP][4];

void hud_init(cw_font font) {
  F = font;
  display = cw_font_load("fonts/Bungee-Regular.ttf", &(cw_font_desc){ .mode = CW_FONT_SDF, .sdf_padding = 10 });
}

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static cw_text_style tstyle(float size, cw_color c) { return (cw_text_style){ .size = size, .color = c, .outline_width = size * 0.1f, .outline_color = rgba(0, 0, 0, 0.85f) }; }
static cw_text_metrics measure(const char *s, float size) {
  cw_text_style st = tstyle(size, rgba(1, 1, 1, 1));
  return cw_font_measure(F, s, &st);
}
static cw_text_metrics text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = tstyle(size, c);
  if (al != CW_ALIGN_LEFT) {
    cw_text_metrics m = cw_font_measure(F, s, &st);
    x -= al == CW_ALIGN_CENTER ? m.width * 0.5f : m.width;
  }
  return cw_r2d_text(F, s, cw_v2(x, y), &st);
}
static cw_text_metrics text_wrap(const char *s, float x, float y, float w, float size, cw_color c) {
  cw_text_style st = tstyle(size, c);
  st.wrap_width = w;
  st.align = CW_ALIGN_CENTER;
  return cw_r2d_text(F, s, cw_v2(x, y), &st);
}
/* a pill of text with prompts, anchored at (ax, ay) of itself */
static cw_vec2 pill(const char *markup, int player, float x, float y, float ax, float ay, float size, cw_color c, cw_color bg) {
  cw_vec2 sz = cw_prompt_text_size(F, markup, player, size);
  float pad = size * 0.3f, w = sz.x + pad * 2, h = sz.y + pad * 1.2f;
  float l = x - w * ax, t = y - h * ay;
  cw_r2d_round_rect(cw_rect_make(l, t, w, h), h * 0.3f, 6, bg);
  cw_prompt_text(F, markup, player, cw_v2(l + pad, t + pad * 0.6f), size, c, CW_ALIGN_LEFT);
  return (cw_vec2){ w, h };
}
static void commas(int v, char *out, size_t cap) {
  char raw[24];
  snprintf(raw, sizeof raw, "%d", v < 0 ? -v : v);
  int n = (int)strlen(raw), o = 0;
  if (v < 0 && o < (int)cap - 1) out[o++] = '-';
  for (int i = 0; i < n && o < (int)cap - 2; i++) {
    out[o++] = raw[i];
    if ((n - i - 1) % 3 == 0 && i < n - 1) out[o++] = ',';
  }
  out[o] = 0;
}

void hud_popup(int player, const char *t, int points, int kind) {
  popup *p = POP[player];
  memmove(&p[1], &p[0], sizeof *p * 3);
  snprintf(p[0].text, sizeof p[0].text, "%s", t);
  p[0].points = points, p[0].kind = kind, p[0].t = 110;
}

static cw_color pcol(int i, float a) { return rgba(0.55f + 0.45f * PLAYER_COL[i][0], 0.55f + 0.45f * PLAYER_COL[i][1], 0.55f + 0.45f * PLAYER_COL[i][2], a); }
static const cw_color BG = { 0.03f, 0.04f, 0.08f, 0.62f };

/* Sloped tags echo the paint marks on the ramps. */
static void tag(float x,float y,float w,float h,float rake,cw_color color) {
  cw_vec2 v[] = {{x+rake,y},{x+w+rake,y},{x+w,y+h},{x,y+h}};
  cw_r2d_polygon(v,4,color);
}

static cw_text_metrics digits(const char *s,float size) {
  return cw_font_measure(display,s,&(cw_text_style){.size=size});
}
static void number(const char *s,float x,float y,float size,cw_color c) {
  cw_text_style style = {.size=size,.color=c};
  cw_r2d_text(display,s,cw_v2(x,y),&style);
}

/* Mirror the scale for manuals so a positive balance moves up the screen.
 * The centre notch and the end marks stay legible without colour. */
static void meter(float cx, float cy, float len, float th, float v, bool vertical, float u) {
  float a = fabsf(v);
  cw_color safe=rgba(.36f,.96f,.77f,1), warn=rgba(1,.74f,.16f,1), danger=rgba(1,.26f,.22f,1);
  cw_color ink=rgba(.034f,.041f,.08f,.94f);
  float w=vertical ? th : len, h=vertical ? len : th;
  cw_r2d_round_rect(cw_rect_make(cx-w*.5f-3*u,cy-h*.5f-3*u,w+6*u,h+6*u),th*.5f,6,ink);
  float step=len*.046f;
  for(int k=-10;k<=10;k++){
    float x=cx+(vertical ? 0 : k*step), y=cy-(vertical ? k*step : 0);
    int d=k<0 ? -k : k;
    float thickness=d==0 ? 1.55f*th : d>=8 ? th : th*.64f;
    float span=step*.78f;
    w=vertical ? thickness : span;
    h=vertical ? span : thickness;
    cw_color c=d==0 ? rgba(1,1,1,1) : d>=8 ? danger : d>=5 ? warn : safe;
    cw_r2d_rect(cw_rect_make(x-w*.5f,y-h*.5f,w,h),c);
  }
  cw_vec2 p=cw_v2(cx+(vertical ? 0 : v*10*step),cy-(vertical ? v*10*step : 0));
  cw_r2d_circle(p,th,20,ink);
  cw_r2d_circle(p,th*.78f,20,rgba(1,1,1,1));
  cw_r2d_circle(p,th*.55f,20,a<.5f ? safe : a<.8f ? warn : danger);
}

static void goal_mark(float x,float y,float size,bool done,cw_color color) {
  float r=size*.23f;
  cw_vec2 center=cw_v2(x+r,y);
  cw_r2d_circle(center,r,12,done ? color : rgba(.7f,.76f,.85f,1));
  if(done){
    cw_vec2 corner=cw_v2(x+.84f*r,y+.44f*r);
    cw_r2d_line(cw_v2(x+.38f*r,y),corner,.32f*r,BG);
    cw_r2d_line(corner,cw_v2(x+1.66f*r,y-.45f*r),.32f*r,BG);
  } else cw_r2d_circle(center,.69f*r,12,rgba(.04f,.055f,.095f,1));
}

/* A shared score row leaves the course goals clear of the rider. Keep
 * each threshold independently ticked and show the current token count. */
static cw_rect goals_panel(const sim *S,int i,float x,float y,float width,float u) {
  float size=26*u, row=measure("Score",size).height;
  float inset=row*.67f;
  cw_color col=pcol(i,1), white=rgba(1,1,1,.96f);
  char scores[3][24], label[GOAL_COUNT][80];
  float score_w=measure("Score",size).width, longest=0;
  for(int j=0;j<3;j++){
    commas(S->goal_score[j],scores[j],sizeof scores[j]);
    score_w+=inset+measure(scores[j],size).width+row*.36f;
  }
  for(int g=GOAL_TOKENS;g<GOAL_COUNT;g++){
    if(g==GOAL_TOKENS){
      int found=sk_token_count(&S->s[i],&S->k);
      snprintf(label[g],sizeof label[g],"Tokens  %d / %d",found,S->k.ntoken);
    } else sim_goal_text(S,g,label[g],sizeof label[g]);
    longest=fmaxf(longest,measure(label[g],size).width+inset);
  }
  /* Stack score thresholds if the player's text setting needs it. */
  bool stack=score_w>width;
  float panel_w=fminf(width,fmaxf(longest,stack ? 0 : score_w));
  float panel_h=row*(GOAL_COUNT-(stack ? 0 : 2));
  cw_rect bounds=cw_rect_make(x,y,panel_w+18*u,panel_h+12*u);
  cw_r2d_round_rect(bounds,6*u,4,rgba(.018f,.026f,.055f,.68f));
  x+=9*u; y+=6*u;
  float sx=x;
  if(!stack) sx+=text("Score",x,y,size,white,CW_ALIGN_LEFT).width;
  for(int j=0;j<3;j++){
    bool done=S->goals[i] & (1u<<(GOAL_SCORE1+j));
    if(!stack) sx+=row*.36f;
    goal_mark(sx,y+row*.5f,row,done,col);
    if(stack) sx+=text("Score ",sx+inset,y,size,white,CW_ALIGN_LEFT).width;
    sx+=inset+text(scores[j],sx+inset,y,size,done ? col : white,CW_ALIGN_LEFT).width;
    if(stack) { y+=row; sx=x; }
  }
  if(!stack) y+=row;
  for(int g=GOAL_TOKENS;g<GOAL_COUNT;g++){
    bool done=S->goals[i] & (1u<<g);
    goal_mark(x,y+row*.5f,row,done,col);
    text(label[g],x+inset,y,size,done ? col : white,CW_ALIGN_LEFT);
    y+=row;
  }
  return bounds;
}

/* Progress and the scoring window are fractions of the strip width. */
static void timing_strip(float mid,float y,float span,float progress,float window,float u,cw_color ink) {
  float x=mid-span*.5f;
  cw_r2d_rect(cw_rect_make(x-2*u,y-2*u,span+4*u,10*u),ink);
  cw_r2d_rect(cw_rect_make(x,y,span,6*u),rgba(.38f,.49f,.59f,1));
  if (window>0)
    cw_r2d_rect(cw_rect_make(x+span*(1-window),y-2*u,span*window,10*u),rgba(1,.72f,.07f,1));
  float cursor=x+span*clampf(progress,0,1);
  cw_r2d_rect(cw_rect_make(cursor-3*u,y-4*u,6*u,14*u),rgba(1,1,1,1));
}

static void player_hud(const sim *S, int i, cw_rect R, float u, int players, float t) {
  const skater *s = &S->s[i];
  char b[160], n[32];
  float pad = 16 * u, big = 44 * u, body = 30 * u;
  float x = R.x + pad, y = R.y + pad;
  /* the score: P1 and the points */
  commas(s->score, n, sizeof n);
  snprintf(b, sizeof b, "P%d", i + 1);
  cw_text_metrics pm = digits(b,body), sm = digits(n,big);
  float h=sm.height+10*u, rake=h*.16f, seat=pm.width+24*u;
  float w=seat+sm.width+32*u;
  cw_color ink=rgba(.026f,.032f,.068f,.92f);
  cw_color paint=rgba(PLAYER_COL[i][0],PLAYER_COL[i][1],PLAYER_COL[i][2],1);
  tag(x,y,w,h,rake,ink);
  tag(x,y,seat,h,rake,paint);
  number(b,x+12*u+rake*.5f,y+(h-pm.height)*.5f,body,ink);
  number(n,x+seat+16*u+rake*.5f,y+5*u,big,rgba(1,.98f,.92f,1));
  y += h + 6 * u;
  /* Let the clock slide right when a long score or larger type needs room. */
  if (S->mode != MODE_FREE) {
    int secs = (S->clock + TPS - 1) / TPS;
    snprintf(b, sizeof b, "%d:%02d", secs / 60, secs % 60);
    float size = big;
    if (S->last_line) {
      size = body;
      if (!(S->last_line & (1u << i))) strcpy(b,"DONE");
      else if (S->link_left) snprintf(b,sizeof b,"LAST LINE %d",(S->link_left+TPS-1)/TPS);
      else strcpy(b,"LAND IT");
    }
    cw_text_metrics cm=digits(b,size);
    float room=R.w-w-2*pad-2*rake-44*u;
    if (S->last_line && cm.width>room) {
      size *= fmaxf(.5f,room/cm.width);
      cm=digits(b,size);
    }
    float tw=cm.width+32*u;
    float left=fmaxf(R.x+(R.w-tw-rake)*.5f,x+w+rake+12*u);
    left=fminf(left,R.x+R.w-pad-tw-rake);
    cw_color time=secs<=10 ? rgba(1,.43f,.29f,1) : rgba(1,1,1,1);
    tag(left,R.y+pad,tw,h,rake,ink);
    number(b,left+16*u+rake*.5f,R.y+pad+(S->last_line ? (h-cm.height)*.5f : 5*u),size,time);
    float remain=clampf((float)S->clock/RUN_TICKS,0,1);
    if (S->last_line & (1u << i)) remain=(float)S->link_left/LAST_LINE_TICKS;
    if(remain>0) tag(left,R.y+pad+h-4*u,tw*remain,4*u,0,secs<=10 ? time : paint);
  }
  /* the best combo, under the score */
  if (s->mark.active) {
    if (s->mark.best) {
      commas(s->mark.best, n, sizeof n);
      snprintf(b, sizeof b, "spot best %s", n);
    } else strcpy(b, "bank a line to set a spot best");
    y += text(b, x + 4 * u, y, body * .9f, rgba(1,.84f,.44f,1), CW_ALIGN_LEFT).height;
  } else if (s->best_combo > 0) {
    commas(s->best_combo, n, sizeof n);
    snprintf(b, sizeof b, "best combo %s", n);
    y += text(b, x + 4 * u, y, body * .9f, rgba(.92f,.95f,1,1), CW_ALIGN_LEFT).height;
  }
  /* the goals (score attack): ticked off as they go */
  cw_rect goals={0};
  if (S->mode == MODE_ATTACK && players <= 2) {
    goals=goals_panel(S,i,x,y+6*u,R.w-2*pad-18*u,u);
  } else if (S->mode == MODE_ATTACK) {
    int k = 0;
    for (int g = 0; g < GOAL_COUNT; g++) k += (S->goals[i] >> g) & 1;
    snprintf(b, sizeof b, "goals %d of %d", k, GOAL_COUNT);
    text(b, x + 4 * u, y, 26 * u, rgba(0.85f, 1, 0.85f, 1), CW_ALIGN_LEFT);
  }
  /* the combo under way: its tricks, then points x multiplier */
  float cx = R.x + R.w * 0.5f, cy = R.y + R.h - pad;
  /* Teach the first push and jump, then the tricks. Keep one line below
   * the wheels, leaving the shoulders and feet clear in split screen. */
  bool rail = s->st == SK_GRIND;
  bool done = S->last_line && !(S->last_line & (1u << i));
  int flip_len = s->st == SK_AIR && s->flip >= 0 ? FLIPS[s->flip].len : 0;
  bool catching = flip_len && s->flip_t < flip_len;
  /* A relay can finish only a few ticks before re-entry. Switch to
   * the pump cue on descent if a grab would leave less than the full
   * release window after its minimum hold. */
  float drop = s->st == SK_AIR && s->vert && s->peak_y - s->takeoff_y > DROP_HEIGHT ?
               sk_drop_eta(s,&S->k) : -1;
  if (catching && s->relay && drop >= 0 && drop <= (flip_len-s->flip_t+GRAB_HOLD_TICKS+GRAB_RELEASE_TICKS)*TICK_DT)
    catching = false;
  bool grabbing = s->st == SK_AIR && s->grab >= 0;
  bool link = s->st == SK_AIR && (s->vert ? s->peak_y - s->takeoff_y > DROP_HEIGHT : s->cb.n && S->tick < TPS*20);
  float scrub = !catching ? sk_scrub_eta(s,&S->k) : -1;
  bool practice = s->mark.enabled && S->tick >= TPS*9 && S->tick < TPS*15;
  bool start = s->start_hint_t && s->st == SK_ROLL && !s->manual && !s->cb.n;
  if (!done && (scrub >= 0 || start || S->tick < TPS * 9 || rail || s->rail_pop || link || catching || grabbing || practice || s->manual) && S->state == RUN_PLAY && cw_shell_screen_now() != CW_SHELL_PAUSE && cw_shell_prompts_shown()) {
    int split = TPS * 9 / 2;
    bool basic = S->tick < split;
    const char *line = basic ? "{steer_up} push   {ollie} hold, let go: pop   {grind} near a rail: grind" :
                               "{flip} flip   {grab} grab   {manual} manual   {reset} start point, hold: setup";
    float a = clampf(fabsf((float)S->tick - split) / 12, 0, 1) * clampf((float)(TPS * 9 - S->tick) / 40, 0, 1);
    if (practice) {
      line = "{grab} + {reset} save start    {grind} + {reset} retry";
      a = clampf((TPS*15-S->tick)/24.f,0,1);
    }
    if (start) {
      const char *tip = "{steer_up} push   {ollie} pop";
      for (int j=0; j<S->k.nline; j++) {
        const pline *l = &S->k.line[j];
        if (l->spawn != s->spawn_i) continue;
        switch (l->kind) {
        case LINE_RAIL: case LINE_LEDGE: tip = "{ollie} pop   {grind} on descent"; break;
        case LINE_MANUAL: tip = "{manual} balance   {flip} pop out"; break;
        case LINE_QUARTER: case LINE_BOWL: tip = "{grab} hold in air, release on gold"; break;
        default: tip = "{steer_up} build speed   {flip} in air"; break;
        }
        break;
      }
      snprintf(b,sizeof b,"%d/%d   %s   %s   {reset} next",s->spawn_i+1,S->k.nspawn,S->k.spawn[s->spawn_i].name,tip);
      line = b;
      a = clampf(s->start_hint_t/18.f,0,1);
    }
    if (link) {
      line = s->vert ? "{manual} press on gold, hold to manual" :
                       "{manual} tap just before landing to pump";
      a = 1;
    }
    float transfer = sk_transfer_eta(s,&S->k);
    if (transfer < 1.5f) {
      line = transfer <= .22f ? "{grind} catch now" : "{grind} catch the other rail on descent";
      a = 1;
    }
    if (catching) {
      /* Offer the longer route only with room for another rotation
       * above the launch height. A short hop keeps the catch hint. */
      int next = s->flip == 2 ? 0 : 2;
      float dt = (flip_len - s->flip_t + FLIPS[next].len) * TICK_DT;
      bool room = s->p.y + s->v.y*dt - .5f*GRAV*dt*dt > s->takeoff_y + .05f;
      line = "{grab} hold on gold for Snap Catch";
      if (room) line = next ? "On gold   {steer_down} + {flip} relay   {grab} catch" :
                              "On gold   neutral + {flip} relay   {grab} catch";
      a = 1;
    }
    if (scrub >= 0) {
      line = "{grind} on gold for Scrub Slide";
      a = 1;
    }
    float grab_eta = grabbing && s->grab_t >= GRAB_HOLD_TICKS ? sk_grab_eta(s,&S->k) : -1;
    if (grabbing) {
      line = grab_eta >= 0 ? "{grab} release on gold" : "{grab} let go before landing";
      a = 1;
    }
    if (s->manual) {
      line = s->spring_t == SPRING_TICKS ? "{flip} Spring Pop   {manual} bank" :
                                          "Balance near centre for Spring Pop";
      a = 1;
    }
    if (rail) {
      line = sk_rail_exit(s,&S->k) < 0 ? "{flip} flip out   {ollie} pop" :
          "{flip} flip out   {ollie} pop   Aim for gold";
      int routes = sk_rail_routes(s,&S->k);
      if (routes & HOP_STRAIGHT) line = "{ollie} straight across   {grind} catch";
      else if (routes == (HOP_LEFT | HOP_RIGHT)) line = "Either side + {ollie}   {grind} catch";
      else if (routes & HOP_LEFT) line = "Full {steer_left} + {ollie}   {grind} catch";
      else if (routes & HOP_RIGHT) line = "Full {steer_right} + {ollie}   {grind} catch";
      else if (S->k.e[s->edge].kind == EDGE_RAIL && s->grind_kind != 3 &&
          (s->trucks_used & 6) != 6 && sk_rail_exit(s,&S->k) > .45f)
        line = (s->trucks_used & 2) ? "{steer_down} + {grind} Tail Drag   {flip} flip out" :
               (s->trucks_used & 4) ? "{steer_up} + {grind} Nose Run   {flip} flip out" :
               "{steer_up} / {steer_down} + {grind} shift trucks   {flip} flip out";
      a = 1;
    }
    float size = 26 * u;
    float fit = (R.w - 2 * pad) / (cw_prompt_text_size(F,line,i,size).x + size*.6f);
    cw_vec2 help = pill(line, i, cx, cy, .5f, 1, size * fminf(1,fit), rgba(1,1,1,a), rgba(BG.r,BG.g,BG.b,BG.a*a));
    cy -= help.y + 6*u;
    if (catching) {
      timing_strip(cx,cy-7*u,help.x*.8f,(float)s->flip_t/flip_len,(float)GRAB_BUFFER_TICKS/flip_len,u,ink);
      cy -= 14*u;
    } else if (scrub >= 0 || grabbing || (link && s->vert)) {
      float left = scrub >= 0 ? scrub : grabbing ? grab_eta : drop;
      int window = scrub >= 0 ? SCRUB_TICKS : grabbing ? GRAB_RELEASE_TICKS : PUMP_TICKS;
      if (left >= 0) {
        timing_strip(cx,cy-7*u,help.x*.8f,1-left/.5f,window*TICK_DT/.5f,u,ink);
        cy -= 14*u;
      }
    }
  }
  /* Quarter views reserve the middle for the rider, even at 200% type. */
  bool compact=players>=3;
  float meter_y=cy-32*u;
  if (s->cb.n > 0 && s->st != SK_BAIL) {
    int base = 0;
    for (int k = 0; k < s->cb.n; k++) base += s->cb.it[k].points;
    commas(base, n, sizeof n);
    snprintf(b, sizeof b, "%s x %d", n, s->cb.n);
    float amount=compact ? 32*u : big;
    cw_text_metrics m = digits(b,amount);
    cy -= m.height+6*u;
    float nx=compact ? x+20*u : cx-m.width*.5f;
    tag(nx-20*u,cy,m.width+30*u,m.height+6*u,10*u,ink);
    number(b,nx,cy+3*u,amount,rgba(1,.82f,.22f,1));
    if(compact) {
      meter_y=cy+m.height*.5f;
      const char *latest=s->cb.it[s->cb.n-1].name;
      cy-=measure(latest,26*u).height+2*u;
      text(latest,x+4*u,cy,26*u,rgba(1,1,1,1),CW_ALIGN_LEFT);
    } else {
      char line[400];
      sk_combo_text(s, line, sizeof line);
      /* the newest tricks (the line keeps its end) */
      const char *show = line;
      while (strlen(show) > 90) { const char *p = strstr(show + 1, " + "); if (!p) break; show = p + 3; }
      cw_text_style st = tstyle(body, rgba(1, 1, 1, 1));
      st.wrap_width = R.w - pad * 4;
      cw_text_metrics lm = cw_font_measure(F, show, &st);
      cy -= lm.height + 2 * u;
      text_wrap(show, R.x + pad * 2, cy, R.w - pad * 4, body, rgba(1, 1, 1, 1));
    }
  }
  /* the balance meter */
  if (s->st == SK_GRIND) {
    /* Keep the rail contact and both feet visible in the chase view. */
    float span=fminf(R.w*(compact ? .4f : .31f),360*u);
    float mid=compact ? R.x+R.w-pad-span*.5f-12*u : cx+R.w*.255f;
    float y = compact ? meter_y : fminf(cy-40*u,R.y+R.h*.74f);
    meter(mid,y,span,16*u,clampf(s->bal,-1,1),false,u);
    /* The final second on a dead end. The white cursor enters the
     * gold zone just as a pop can earn Last Bolt. */
    float left = sk_rail_exit(s,&S->k);
    if (left >= 0) {
      timing_strip(mid,y+22*u,span,1-left,s->grind_t >= 15 ? RAIL_POP_WINDOW : 0,u,ink);
    }
  }
  else if (s->manual) {
    float x=cx+fminf(R.w*.22f,220*u), y=R.y+R.h*.55f, span=fminf(R.h*.35f,260*u);
    meter(x,y,span,16*u,clampf(s->mbal,-1,1),true,u);
    /* Brackets match the centre ticks. Fill from both ends toward the cursor. */
    float zone=span*.46f*SPRING_CENTER, charge=(float)s->spring_t/SPRING_TICKS;
    cw_color gold=rgba(1,.78f,.22f,1);
    for(int side=-1;side<=1;side+=2) {
      float bx=x+side*22*u;
      cw_r2d_rect(cw_rect_make(bx-4*u,y-zone-2*u,8*u,2*zone+4*u),ink);
      for(int end=-1;end<=1;end+=2) {
        float by=y+end*zone;
        cw_r2d_rect(cw_rect_make(bx-2*u,by-(end>0 ? zone*charge : 0)-u,4*u,zone*charge+2*u),gold);
      }
    }
  }
  /* what a combo left when it banked, or the bail */
  float next_y=R.y+R.h, left_y=goals.y+goals.h+6*u;
  float right_y=R.y+pad+h+6*u;
  for (int k = 0; k < 4; k++) {
    popup *p = &POP[i][k];
    if (p->t <= 0) continue;
    p->t--;
    float a = clampf((float)p->t / 30.0f, 0, 1), rise = (float)(110 - p->t) * 0.4f * u;
    float size=p->kind==0 ? big : body*1.1f;
    cw_text_metrics m=measure(p->text,size);
    float py=fminf(R.y+R.h*.38f-rise,next_y-m.height-4*u);
    float px=cx;
    /* At large text sizes the goal card can span the popup lane.
     * Stack awards at its lower left so they clear the rider. */
    /* Pickups often happen at the apex. Keep their labels clear of
     * the board and the timing strip while the rider is upside down. */
    if (p->kind==2 && m.width+40*u<R.w*.4f &&
        (!goals.w || goals.x+goals.w<R.x+R.w-pad-m.width-40*u)) {
      float end=R.x+R.w-pad, width=m.width+32*u;
      if (right_y+m.height+8*u>R.y+R.h*.5f) continue;
      tag(end-width,right_y,width-8*u,m.height+8*u,8*u,rgba(.026f,.032f,.068f,.9f*a));
      px=end-width*.5f;
      py=right_y+4*u;
      right_y=py+m.height+10*u;
    } else if(compact){
      px=R.x+R.w-pad-m.width*.5f;
      py=right_y;
      if(py+m.height>R.y+R.h*.5f) continue;
      right_y=py+m.height+4*u;
    } else if(goals.w && cx-m.width*.5f<goals.x+goals.w && py<goals.y+goals.h){
      px=x+m.width*.5f;
      py=left_y;
      left_y+=m.height+4*u;
      if(py+m.height>=cy) continue;
    } else {
      if(py<y) continue;
      next_y=py;
    }
    cw_color c = p->kind == 1 ? rgba(1, 0.4f, 0.35f, a) : p->kind == 2 ? rgba(0.6f, 1, 0.7f, a) : rgba(1, 0.92f, 0.45f, a);
    text(p->text,px,py,size,c,CW_ALIGN_CENTER);
  }

  (void)t;
}

void hud_draw(const sim *S, int players, int phase, float t) {
  cw_vec2 cs = cw_r2d_canvas_size();
  float u = cs.y / 1080.0f;
  if (phase != 1) return;
  for (int i = 0; i < players; i++) {
    cw_rect R = cw_shell_player_rect(i);
    player_hud(S, i, R, u, players, t);
  }
  /* three players: the fourth quarter is the scoreboard */
  if (players == 3) {
    cw_rect R = cw_shell_shared_rect();
    cw_r2d_rect(R, rgba(0.05f, 0.07f, 0.14f, 1));
    float cx=R.x+R.w*.5f, width=R.w*.76f, row=R.h*.195f;
    const char *title=S->mode==MODE_FREE ? PARK_NAMES[S->park_id] : MODE_NAMES[S->mode];
    float title_size=36*u;
    title_size*=fminf(1,width/measure(title,title_size).width);
    text(title,cx,R.y+R.h*.14f-measure(title,title_size).height*.5f,title_size,
         rgba(1,.82f,.3f,1),CW_ALIGN_CENTER);
    for(int i=0;i<3;i++){
      char seat[8], score[24];
      snprintf(seat,sizeof seat,"P%d",i+1);
      commas(S->s[i].score,score,sizeof score);
      float x=cx-width*.5f, y=R.y+R.h*.285f+row*i;
      float size=32*u, h=row-10*u;
      cw_text_metrics pm=digits(seat,size), sm=digits(score,size);
      cw_color paint=rgba(PLAYER_COL[i][0],PLAYER_COL[i][1],PLAYER_COL[i][2],1);
      tag(x,y,width,h,12*u,rgba(.025f,.032f,.065f,1));
      tag(x,y,pm.width+36*u,h,12*u,paint);
      number(seat,x+24*u,y+(h-pm.height)*.5f,size,BG);
      number(score,x+width-sm.width-18*u,y+(h-sm.height)*.5f,size,rgba(1,.98f,.92f,1));
    }
  }
  /* split lines between the views */
  if (players > 1) {
    cw_r2d_rect(cw_rect_make(cs.x * 0.5f - 2 * u, 0, 4 * u, cs.y), rgba(0.02f, 0.02f, 0.04f, 1));
    if (players > 2) cw_r2d_rect(cw_rect_make(0, cs.y * 0.5f - 2 * u, cs.x, 4 * u), rgba(0.02f, 0.02f, 0.04f, 1));
  }
}

/* ── setup and results ─────────────────────────────────────────────────── */

void hud_setup(const ui_state *ui, int players) {
  cw_vec2 cs = cw_r2d_canvas_size();
  float u = cs.y / 1080.0f, body = 32 * u, big = 54 * u;
  char b[128];
  float y = cs.y * 0.08f;
  text("SKATE", cs.x * 0.5f, y, 96 * u, rgba(1, 0.82f, 0.3f, 1), CW_ALIGN_CENTER);
  y += 110 * u;
  float pw = fminf(cs.x * 0.6f, 900 * u), px = cs.x * 0.5f - pw * 0.5f;
  const char *labels[ROWS] = { "MODE", "PARK", "SKATER", "STANCE" };
  char vals[ROWS][64];
  snprintf(vals[ROW_MODE], sizeof vals[0], "%s", MODE_NAMES[ui->mode]);
  snprintf(vals[ROW_PARK], sizeof vals[0], "%s", PARK_NAMES[ui->park]);
  snprintf(vals[ROW_SKATER], sizeof vals[0], "%s", SKIN_NAMES[ui->skin[0]]);
  snprintf(vals[ROW_STANCE], sizeof vals[0], "%s", ui->goofy[0] ? "goofy" : "regular");
  for (int r = 0; r < ROWS; r++) {
    bool sel = ui->row == r;
    float h = big + 24 * u;
    cw_r2d_round_rect(cw_rect_make(px, y, pw, h), 14 * u, 6, sel ? rgba(0.1f, 0.12f, 0.2f, 0.85f) : BG);
    if (sel) cw_r2d_round_rect_lines(cw_rect_make(px, y, pw, h), 14 * u, 3 * u, 6, rgba(1, 0.82f, 0.3f, 1));
    text(labels[r], px + 30 * u, y + (h - measure(labels[r], body).height) * 0.5f, body, rgba(0.8f, 0.85f, 1, 1), CW_ALIGN_LEFT);
    snprintf(b, sizeof b, "%s", vals[r]);
    text(b, px + pw - 30 * u, y + 12 * u, big, sel ? rgba(1, 1, 1, 1) : rgba(0.9f, 0.9f, 0.9f, 1), CW_ALIGN_RIGHT);
    y += h + 12 * u;
  }
  /* what the mode and the park are */
  const char *mode_line = ui->mode == MODE_FREE ? "no clock: skate the park, find its lines" : ui->mode == MODE_ATTACK ? "two minutes: the park's goals, a high score to beat" : "two minutes: the most points wins";
  text(mode_line, cs.x * 0.5f, y + 6 * u, body, rgba(1, 1, 1, 0.95f), CW_ALIGN_CENTER);
  y += body * 1.4f;
  if (ui->mode == MODE_ATTACK && ui->best > 0) {
    char n[32];
    commas(ui->best, n, sizeof n);
    snprintf(b, sizeof b, "high score here: %s", n);
    text(b, cs.x * 0.5f, y + 6 * u, body, rgba(1, 0.85f, 0.4f, 1), CW_ALIGN_CENTER);
    y += body * 1.4f;
  }
  /* the other players pick their own skater */
  if (players > 1) {
    float cw = fminf(cs.x / (float)players, 420 * u), x0 = cs.x * 0.5f - cw * (float)players * 0.5f;
    for (int i = 0; i < players; i++) {
      float x = x0 + cw * (float)i + 8 * u, w = cw - 16 * u, h = 150 * u;
      cw_r2d_round_rect(cw_rect_make(x, y + 20 * u, w, h), 12 * u, 6, BG);
      snprintf(b, sizeof b, "P%d", i + 1);
      text(b, x + w * 0.5f, y + 28 * u, body, pcol(i, 1), CW_ALIGN_CENTER);
      text(SKIN_NAMES[ui->skin[i]], x + w * 0.5f, y + 28 * u + body * 1.2f, body * 1.2f, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
      text(ui->goofy[i] ? "goofy" : "regular", x + w * 0.5f, y + 28 * u + body * 2.5f, body, rgba(0.8f, 0.85f, 1, 1), CW_ALIGN_CENTER);
    }
    y += 180 * u;
    pill("{steer_left|steer_right} each player: your skater   {steer_up|steer_down} your stance", -1, cs.x * 0.5f, y, 0.5f, 0, 28 * u, rgba(1, 1, 1, 1), BG);
    y += 50 * u;
  }
  pill("{ui_up|ui_down} choose   {ui_left|ui_right} change   {ui_accept} skate", 0, cs.x * 0.5f, cs.y - 90 * u, 0.5f, 0, 30 * u, rgba(1, 1, 1, 1), BG);
}

void hud_results(const sim *S, int players, int best, bool new_best) {
  cw_vec2 cs = cw_r2d_canvas_size();
  float u = cs.y / 1080.0f, body = 32 * u, big = 60 * u;
  char b[128], n[32];
  cw_r2d_rect(cw_rect_make(0, 0, cs.x, cs.y), rgba(0.02f, 0.03f, 0.06f, 0.55f));
  float y = cs.y * 0.16f;
  if (S->mode == MODE_BATTLE && players > 1 && S->winner >= 0) snprintf(b, sizeof b, "P%d WINS", S->winner + 1);
  else snprintf(b, sizeof b, "TIME");
  y += text(b, cs.x * 0.5f, y, big * 1.4f, S->mode == MODE_BATTLE && S->winner >= 0 ? pcol(S->winner, 1) : rgba(1, 0.85f, 0.35f, 1), CW_ALIGN_CENTER).height + 20 * u;
  /* the scores, best first */
  int order[MAXP];
  for (int i = 0; i < players; i++) order[i] = i;
  for (int i = 0; i < players; i++)
    for (int j = i + 1; j < players; j++)
      if (S->s[order[j]].score > S->s[order[i]].score) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  for (int r = 0; r < players; r++) {
    int i = order[r];
    commas(S->s[i].score, n, sizeof n);
    snprintf(b, sizeof b, "P%d  %s", i + 1, n);
    y += text(b, cs.x * 0.5f, y, big, pcol(i, 1), CW_ALIGN_CENTER).height;
    commas(S->s[i].best_combo, n, sizeof n);
    int k = 0;
    for (int g = 0; g < GOAL_COUNT; g++) k += (S->goals[i] >> g) & 1;
    if (S->mode == MODE_ATTACK) snprintf(b, sizeof b, "best combo %s   goals %d of %d", n, k, GOAL_COUNT);
    else snprintf(b, sizeof b, "best combo %s   %d tricks   %d bails", n, S->s[i].tricks, S->s[i].bails);
    y += text(b, cs.x * 0.5f, y, body, rgba(1, 1, 1, 0.9f), CW_ALIGN_CENTER).height + 14 * u;
  }
  if (S->mode == MODE_ATTACK) {
    commas(best, n, sizeof n);
    snprintf(b, sizeof b, new_best ? "a new high score for %s: %s" : "high score for %s: %s", PARK_NAMES[S->park_id], n);
    text(b, cs.x * 0.5f, y + 10 * u, body, new_best ? rgba(0.6f, 1, 0.6f, 1) : rgba(1, 0.85f, 0.4f, 1), CW_ALIGN_CENTER);
  }
  pill("{ui_accept} again   {ui_back} change the run", -1, cs.x * 0.5f, cs.y - 100 * u, 0.5f, 0, 30 * u, rgba(1, 1, 1, 1), BG);
}
