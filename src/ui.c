/* Everything the player reads, kept inside the world (diegetic):
   - the notebook in the officer's hand (questions, searches, fines, arrests)
   - the ID card / driving licence handed over
   - the handheld radio (dispatch, name checks, court results)
   - the radar gun's own display, the phone's map
   - in the patrol car: the speedometer, the light/siren controller and the MDT laptop
   (lean in to it to read and touch it). The MDT also does booking at the station.
   Only a small aiming dot, the pause menu and the loading screen are drawn flat. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "game.h"
#include "glinc.h"

#define INK 0x1F2A44FF
#define INK_RED 0xA01818FF
#define MDT_BG 0x0E1620FF
#define MDT_FG 0xD8E4EEFF
#define MDT_DIM 0x7F93A6FF
#define MDT_HI 0x2F6FB0FF
#define MDT_RED 0xE04848FF
#define MDT_GRN 0x58C878FF
#define MDT_AMB 0xE8B040FF

int ui_pass;
typedef struct { int valid; float sx0, sy0, sx1, sy1, cw, ch; } TouchMap;
static TouchMap tm_mdt, tm_nb, tm_radio;
static int touch_was;   /* front touch held last frame */

static void touch_map_set(TouchMap *t, M4 proj, M4 mv, float cw, float ch) {
  M4 full = m4_mul(proj, mv);
  float w0, w1;
  V3 a = m4_point(full, v3(0, 0, 0), &w0), b = m4_point(full, v3(cw, ch, 0), &w1);
  if (w0 <= 0.01f || w1 <= 0.01f) { t->valid = 0; return; }
  t->sx0 = (a.x / w0 * 0.5f + 0.5f) * SCREEN_W; t->sy0 = (0.5f - a.y / w0 * 0.5f) * SCREEN_H;
  t->sx1 = (b.x / w1 * 0.5f + 0.5f) * SCREEN_W; t->sy1 = (0.5f - b.y / w1 * 0.5f) * SCREEN_H;
  t->cw = cw; t->ch = ch; t->valid = 1;
}
/* a new tap on the front screen, in canvas units of the given screen; returns 0 if none */
static int touch_tap(const Input *in, const TouchMap *t, float *u, float *v) {
  int tap = in->front_n > 0 && !touch_was;
  if (!tap || !t->valid || t->sx1 == t->sx0 || t->sy1 == t->sy0) return 0;
  *u = (in->front_x[0] * SCREEN_W - t->sx0) / (t->sx1 - t->sx0) * t->cw;
  *v = (in->front_y[0] * SCREEN_H - t->sy0) / (t->sy1 - t->sy0) * t->ch;
  return *u >= 0 && *v >= 0 && *u <= t->cw && *v <= t->ch;
}

/* word wrap into lines of at most w characters */
static int wrap(const char *s, int w, char out[][40], int maxl) {
  int n = 0;
  while (*s && n < maxl) {
    int len = (int)strlen(s);
    if (len <= w) { strcpy(out[n++], s); break; }
    int cut = w;
    while (cut > 0 && s[cut] != ' ') cut--;
    if (cut == 0) cut = w;
    memcpy(out[n], s, cut); out[n][cut] = 0; n++;
    s += cut; while (*s == ' ') s++;
  }
  return n;
}

/* ===================== notebook ===================== */
static void nb_note(const char *fmt, ...) {
  Notebook *nb = &G.nb;
  char t[34]; va_list ap;
  va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
  if (nb->nnote == 6) { memmove(nb->note[0], nb->note[1], sizeof nb->note[0] * 5); nb->nnote = 5; }
  memcpy(nb->note[nb->nnote++], t, sizeof t);
}

static int nb_person(void) {
  if (G.nb.kind == 0) return G.peds[G.nb.target].person;
  if (G.nb.kind == 1) return G.cars[G.nb.target].driver;
  return -1;
}

static void nb_options(void) {
  Notebook *nb = &G.nb;
  nb->nopt = 0;
#define ADD(o) (nb->opt[nb->nopt++] = (o))
  if (nb->kind == 2) { ADD(OPT_PARTNER); ADD(OPT_CAR); ADD(OPT_ENDSHIFT); ADD(OPT_SAVE); ADD(OPT_CLOSE); return; }
  if (nb->mode == 1) {   /* questions */
    ADD(OPT_Q_GOING); ADD(OPT_Q_FROM); ADD(OPT_Q_ILLEGAL); ADD(OPT_Q_DRINK);
    if (G.co.state >= 2) ADD(OPT_Q_SAW);
    ADD(OPT_BACK);
    if (nb->sel >= nb->nopt) nb->sel = nb->nopt - 1;
    return;
  }
  if (nb->kind == 0) {
    Ped *pd = &G.peds[nb->target];
    if (pd->state == PS_CUFFED || pd->state == PS_ESCORT) { ADD(OPT_CLOSE); return; }
    ADD(OPT_ID); ADD(OPT_ASK);
    if (pd->role == 1) ADD(OPT_STATEMENT);
    if (pd->role == 2 && PERS[pd->person].known) ADD(OPT_RESOLVE);
    ADD(OPT_SEARCH);
    if (G.dog_on && dist2d(G.dog_p.x, G.dog_p.z, pd->p.x, pd->p.z) < 6) ADD(OPT_SNIFF);
    if (pd->state == PS_IDLE) ADD(OPT_BREATH);
    ADD(OPT_FINE); ADD(OPT_ARREST); ADD(OPT_RELEASE);
  } else {
    ADD(OPT_ID); ADD(OPT_ASK); ADD(OPT_SEARCH); ADD(OPT_BREATH); ADD(OPT_FINE); ADD(OPT_ORDER_OUT); ADD(OPT_WARN);
  }
  if (G.ticket.active && G.ticket.state == 0) {   /* a printed forelegg waiting for a signature */
    nb->nopt = 0; ADD(OPT_HANDOVER); ADD(OPT_TEAR);
  }
  ADD(OPT_CLOSE);
#undef ADD
  if (nb->sel >= nb->nopt) nb->sel = nb->nopt - 1;
}

/* answers depend on what the person really did - liars get nervous, and that is a clue */
static void nb_answer(int q) {
  int pi = nb_person();
  Person *p = &PERS[pi];
  int guilty = p->truth != 0, h = (p->id * 7 + q * 13) % 10;
  static const char *GO_OK[4] = {"\"Home.\"", "\"To work.\"", "\"Shopping.\"", "\"Visiting a friend.\""};
  static const char *FROM_OK[4] = {"\"From work.\"", "\"From the gym.\"", "\"From the harbour.\"", "\"From my sister's.\""};
  switch (q) {
  case OPT_Q_GOING:
    if (guilty && h < 5) { nb_note("\"Uh... nowhere special.\""); p->nervous = 1; }
    else nb_note("%s", GO_OK[h % 4]);
    break;
  case OPT_Q_FROM:
    if ((p->truth & (1 << CH_THEFT | 1 << CH_BURGLARY)) && h < 6) { nb_note("\"The shops. Why?\""); p->nervous = 1; }
    else nb_note("%s", FROM_OK[h % 4]);
    break;
  case OPT_Q_ILLEGAL:
    if ((p->items & IT_KNIFE) && h < 5) { nb_note("\"Just a knife. For work.\""); p->evid |= 1 << CH_KNIFE; nb_note("(admits the knife)"); }
    else if (p->items) { nb_note("\"No! Nothing!\""); p->nervous = 1; }
    else nb_note("\"No, nothing.\"");
    if (p->items && G.nb.kind == 0 && G.peds[G.nb.target].will_flee == 0 && h > 7) G.peds[G.nb.target].will_flee = 1;
    break;
  case OPT_Q_DRINK:
    if (p->drunk) { nb_note("\"Just one beer...\""); nb_note("(smells of alcohol)"); }
    else nb_note("\"No.\"");
    break;
  case OPT_Q_SAW:
    if (G.co.ped >= 0 && G.peds[G.co.ped].active && G.peds[G.co.ped].person != pi)
      nb_note("\"Someone in a %s top.\"", SHIRT_NAMES[G.peds[G.co.ped].variant]);
    else if (guilty) { nb_note("\"I didn't see anything.\""); p->nervous = 1; }
    else nb_note("\"Sorry, no.\"");
    break;
  }
  if (p->nervous && q != OPT_Q_DRINK) nb_note("(seems nervous)");
}

void notebook_open_ped(int i) {
  Ped *pd = &G.peds[i];
  Notebook *nb = &G.nb;
  memset(nb, 0, sizeof *nb);
  nb->open = 1; nb->kind = 0; nb->target = i;
  if (pd->state == PS_WALK || pd->state == PS_SURRENDER) { pd->state = PS_STOPPED; pd->timer = 0; pd->will_flee = 0; }
  ped_turn_to_player(pd);
  nb_note("Stopped on %s", world_street_at(pd->p.x, pd->p.z));
  if (pd->callout && G.co.state >= 2) nb_note("Matches the caller's description");
  voice_play(C_PROBLEM, pd->p.x, pd->p.z);
  nb_options();
}

void notebook_open_report(void) {
  Notebook *nb = &G.nb;
  memset(nb, 0, sizeof *nb);
  nb->open = 1; nb->kind = 2;
  nb_note("Day %d   Pay so far %d kr", G.day, G.money);
  nb_note("Arrests %d   Fines %d", G.arrests, G.fines);
  nb_note("Convictions %d", G.convictions);
  nb_note("Complaints %d", G.complaints);
  nb_note("Standing %d", G.reputation);
  nb_note("%s", rank_name(career_rank()));
  nb_note("Experience %d", career_xp());
  nb_options();
}

void notebook_open_driver(int c) {
  Notebook *nb = &G.nb;
  Car *car = &G.cars[c];
  memset(nb, 0, sizeof *nb);
  nb->open = 1; nb->kind = 1; nb->target = c;
  Vehicle *v = &VEH[car->veh];
  nb_note("%s %s, %s", CAR_COLOR_NAMES[v->color], CAR_MODELS[v->model], v->plate);
  v->known = 1;
  if (v->clocked) nb_note("Radar: %d km/h", v->clocked);
  if (PERS[car->driver].drunk) nb_note("Smell of alcohol");
  voice_play(C_PROBLEM, car->p.x, car->p.z);
  nb_options();
}

static void evidence_from_items(Person *p) {
  if (p->found & IT_STOLEN) p->evid |= 1 << CH_THEFT;
  if (p->found & IT_DRUGS) p->evid |= 1 << CH_DRUGS;
  if (p->found & IT_KNIFE) p->evid |= 1 << CH_KNIFE;
  if (p->found & IT_TOOLS) p->evid |= 1 << CH_BURGLARY;
  if (p->found & IT_SMUGGLE) p->evid |= 1 << CH_SMUGGLING;
}

static void call_done(int ped_or_car_callout) {
  if (ped_or_car_callout && G.co.state) { G.co.state = 0; G.callout_timer = 40; radio_say("Dispatch: copy, call closed. Thanks."); voice_play(V_CLOSED, 0, 0); }
}

static void nb_do(int opt) {
  Notebook *nb = &G.nb;
  if (opt == OPT_SAVE) { records_save(G.data_dir); nb_note("Shift saved. Rested."); return; }
  if (opt == OPT_ENDSHIFT) {
    if (G.pl.custody >= 0 || G.pl.escort >= 0) { nb_note("Book your prisoner first."); return; }
    end_shift(); return;
  }
  if (opt == OPT_PARTNER) { G.partner_on = !G.partner_on; nb_note(G.partner_on ? "Partner joins you." : "Patrolling alone."); return; }
  if (opt == OPT_CAR) {
    int t = G.car_type, k;
    for (k = 0; k < 4; k++) { t = (t + 1) % 4; if (car_unlocked(t)) break; }
    G.car_type = t;
    static const char *CN[4] = {"Patrol car", "Unmarked car", "Van", "Dog unit"};
    nb_note("Car: %s", CN[t]);
    if (t != 0 && !car_unlocked(t)) G.car_type = 0;
    return;
  }
  if (opt == OPT_CLOSE) { nb->open = 0; return; }
  int pi = nb_person();
  if (pi < 0) return;
  Person *p = &PERS[pi];
  if (opt >= OPT_Q_GOING && opt <= OPT_Q_SAW) { nb_answer(opt); return; }
  switch (opt) {
  case OPT_ASK: nb->mode = 1; nb->sel = 0; break;
  case OPT_SNIFF:
    if (p->items & IT_DRUGS) { nb_note("Dog indicates: drugs!"); p->evid |= 1 << CH_DRUGS; p->found |= IT_DRUGS; }
    else nb_note("Dog shows no interest");
    break;
  case OPT_BACK: nb->mode = 0; nb->sel = 0; break;
  case OPT_STATEMENT:
    if (G.co.ped >= 0 && G.peds[G.co.ped].active) {
      Person *a = &PERS[G.peds[G.co.ped].person];
      a->evid |= a->truth & (1 << CH_ASSAULT); a->exhibits |= EXH_STATEMENT;
      nb_note("Statement: %s hit me.", a->first);
    } else nb_note("Statement taken.");
    break;
  case OPT_RESOLVE: {
    Ped *pd = &G.peds[nb->target];
    nb->open = 0; G.reputation += 5;
    radio_say("Unit 31-14: missing person found safe. Taking them home.");
    int co = pd->callout == 1; pd->active = 0; person_release(pd->person);
    call_done(co);
    return;
  }
  case OPT_ID:
    p->known = 1; p->stops++;
    G.card_person = pi; G.card_t = 7;
    nb_note("ID: %s, %d", person_name(pi), p->age);
    if (nb->kind == 1) { VEH[G.cars[nb->target].veh].known = 1; if (p->licence == LIC_NONE) nb_note("No licence to show"); }
    voice_play(C_ID, G.pl.p.x, G.pl.p.z);
    if (G.pl.in_car == 0) { G.check_person = pi; G.check_t = 3.0f; radio_say("Unit 31-14: name check, %s, %s.", p->last, p->first); voice_play(V_NAMECHECK, 0, 0); }
    break;
  case OPT_SEARCH:
    p->searched = 1; p->found = p->items;
    voice_play(p->items ? C_DIDNT : C_SEARCH, G.pl.p.x, G.pl.p.z);
    if (!p->items) nb_note("Search: nothing found");
    else {
      char t[40] = "Found:";
      if (p->items & IT_STOLEN) strcat(t, " stolen goods");
      if (p->items & IT_DRUGS) strcat(t, " drugs");
      if (p->items & IT_KNIFE) strcat(t, " knife");
      if (p->items & IT_TOOLS) strcat(t, " tools");
      if (p->items & IT_SMUGGLE) strcat(t, " crates of spirits");
      nb_note("%s", t);
      evidence_from_items(p);
    }
    break;
  case OPT_BREATH:
    p->breath = 1;
    if (p->drunk) { nb_note("Breath: 0.%d promille - OVER", 4 + rand() % 9); p->evid |= 1 << CH_DUI; p->exhibits |= EXH_BREATH; }
    else nb_note("Breath: 0.0 promille");
    break;
  case OPT_FINE: {
    uint16_t ch = 0; int k;
    for (k = 0; k < CH_COUNT; k++) if ((p->evid >> k & 1) && CHARGES[k].forelegg) ch |= 1 << k;
    if (nb->kind == 1 && p->known && (p->licence == LIC_SUSPENDED || p->licence == LIC_NONE)) { p->evid |= 1 << CH_NOLICENCE; ch |= 1 << CH_NOLICENCE; }
    if (!ch) { nb_note("Nothing you can fine for"); break; }
    G.ticket.active = 1; G.ticket.person = pi; G.ticket.charges = ch; G.ticket.fine = forelegg_amount(pi, ch);
    G.ticket.state = 0; G.ticket.t = 0;
    nb_note("Printing forelegg: %d kr", G.ticket.fine);
    break;
  }
  case OPT_HANDOVER: {
    if (!G.ticket.active || G.ticket.t < 1.5f) break;
    if (forelegg_issue(G.ticket.person, G.ticket.charges)) { G.ticket.state = 1; nb_note("Signed. Forelegg accepted."); voice_play(C_THANKS, G.pl.p.x, G.pl.p.z); }
    else { G.ticket.state = 2; nb_note("Refused to sign: goes to court"); voice_play(C_ANGRY, G.pl.p.x, G.pl.p.z); }
    G.ticket.t = 1.5f;
    break;
  }
  case OPT_TEAR: {
    G.ticket.active = 0; nb_note("Forelegg torn up");
    break;
  }
  case OPT_ARREST: {
    Ped *pd = &G.peds[nb->target];
    pd->state = PS_CUFFED; pd->timer = 0; G.pl.escort = nb->target; p->held = 1;
    nb->open = 0;
    radio_say("Unit 31-14: one under arrest on %s.", world_street_at(pd->p.x, pd->p.z));
    voice_play(C_ANGRY, pd->p.x, pd->p.z);
    return;
  }
  case OPT_ORDER_OUT: {
    Car *c = &G.cars[nb->target];
    float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
    int pidx = ped_spawn_at(c->p.x + fz * 1.6f, c->p.z - fx * 1.6f, c->driver, c->callout);
    if (pidx < 0) { nb_note("(No room)"); break; }
    G.peds[pidx].state = PS_IDLE; G.peds[pidx].will_flee = 0;
    c->state = CS_PARKED; c->callout = 0;
    nb->kind = 0; nb->target = pidx;
    nb_note("Driver steps out of the car");
    break;
  }
  case OPT_WARN: {
    Car *c = &G.cars[nb->target];
    nb->open = 0;
    int co = c->callout; c->callout = 0;
    voice_play(C_THANKS, c->p.x, c->p.z);
    car_resume(nb->target);
    call_done(co);
    return;
  }
  case OPT_RELEASE: {
    Ped *pd = &G.peds[nb->target];
    nb->open = 0;
    pd->state = pd->state == PS_IDLE ? PS_IDLE : PS_WALK;
    if (pd->state == PS_IDLE) {   /* a driver goes back to the car and drives off */
      int k;
      for (k = 0; k < MAX_CARS; k++) if (G.cars[k].active && G.cars[k].driver == pd->person && G.cars[k].state == CS_PARKED) {
        car_resume(k); pd->active = 0;
      }
      if (pd->active) pd->state = PS_WALK;
    }
    int co = pd->callout == 1; pd->callout = 0;
    voice_play(C_THANKS, pd->p.x, pd->p.z);
    call_done(co);
    return;
  }
  }
  nb_options();
}

static const char *OPT_TEXT[OPT_COUNT] = {"Ask for ID", "Search (person / car)", "Breath test", "Write forelegg (fine)", "Warn and let go",
  "Arrest", "Order out of the car", "Let them go", "Run plate", "Escort", "Close notebook", "Ask questions...",
  "Where are you going?", "Where are you coming from?", "Anything illegal on you?", "Have you been drinking?",
  "Did you see what happened?", "< Back", "Take a statement", "Take them home", "Save the shift",
  "Hand over to sign", "Tear it up", "Partner", "Car", "Dog: sniff", "End shift, go home"};

void notebook_input(const Input *in) {
  Notebook *nb = &G.nb;
  if (nb->kind == 2) {
    float u, v;
    if (pressed(BTN_UP)) nb->sel = (nb->sel + nb->nopt - 1) % nb->nopt;
    if (pressed(BTN_DOWN)) nb->sel = (nb->sel + 1) % nb->nopt;
    if (touch_tap(in, &tm_nb, &u, &v)) { int row = (int)((v - 150) / fminf(15, 108.0f / nb->nopt)); if (row >= 0 && row < nb->nopt) nb_do(nb->opt[row]); }
    if (pressed(BTN_CROSS)) nb_do(nb->opt[nb->sel]); else if (pressed(BTN_CIRCLE)) nb->open = 0;
    return;
  }
  if (nb->kind == 0 && !G.peds[nb->target].active) { nb->open = 0; return; }
  if (nb->kind == 1 && !G.cars[nb->target].active) { nb->open = 0; return; }
  if (pressed(BTN_UP)) nb->sel = (nb->sel + nb->nopt - 1) % nb->nopt;
  if (pressed(BTN_DOWN)) nb->sel = (nb->sel + 1) % nb->nopt;
  float u, v;
  if (touch_tap(in, &tm_nb, &u, &v)) {
    int row = (int)((v - 150) / fminf(15, 108.0f / nb->nopt));
    if (row >= 0 && row < nb->nopt) { nb->sel = row; nb_do(nb->opt[row]); }
  }
  if (pressed(BTN_CROSS)) nb_do(nb->opt[nb->sel]);
  else if (pressed(BTN_CIRCLE)) nb->open = 0;
  if (G.nb.kind == 0 && dist2d(G.peds[nb->target].p.x, G.peds[nb->target].p.z, G.pl.p.x, G.pl.p.z) > 4) nb->open = 0;
  if (G.pl.escort >= 0 && nb->open && nb->kind == 0 && nb->target == G.pl.escort) nb->open = 0;
}

/* ===================== MDT ===================== */
static int list_persons(int *out, int max) {
  int n = 0, i, j;
  for (i = 0; i < MAX_PERSONS && n < max; i++) if (PERS[i].known) out[n++] = i;
  for (i = 1; i < n; i++) for (j = i; j > 0 && PERS[out[j]].id > PERS[out[j - 1]].id; j--) { int t = out[j]; out[j] = out[j - 1]; out[j - 1] = t; }
  return n;
}
static int list_vehicles(int *out, int max) {
  int n = 0, i;
  for (i = MAX_VEH - 1; i >= 0 && n < max; i--) if (VEH[i].known) out[n++] = i;
  return n;
}

static void run_plate_ahead(void) {
  int i, best = -1; float bd = 40;
  float fx = fwdx(G.pc.yaw), fz = fwdz(G.pc.yaw);
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active) continue;
    float ax = c->p.x - G.pc.p.x, az = c->p.z - G.pc.p.z, along = ax * fx + az * fz, lat = fabsf(ax * -fz + az * fx);
    if (along > 2 && along < bd && lat < 4) { bd = along; best = i; }
  }
  if (best < 0) { radio_say("Dispatch: no plate given, unit 31-14."); return; }
  Car *c = &G.cars[best];
  Vehicle *v = &VEH[c->veh];
  v->known = 1;
  if (v->stolen) { PERS[c->driver].evid |= 1 << CH_STOLENCAR; radio_say("Dispatch: %s is reported STOLEN. Use caution.", v->plate); }
  else radio_say("Dispatch: %s, %s %s, owner %s.", v->plate, CAR_COLOR_NAMES[v->color], CAR_MODELS[v->model], PERS[v->owner].last);
  G.mdt_page = MDT_VEHICLES; G.mdt_sel = 1;
}

static void booking_file(int release) {
  int pi = G.pl.custody;
  if (pi < 0) return;
  Person *p = &PERS[pi];
  if (release || !G.book_sel) {
    if (!p->truth) G.reputation -= 3;
    radio_say("Booking: %s released without charge.", p->last);
    p->held = 0;
  } else {
    int ci = case_file(pi, G.book_sel, 0);
    G.arrests++;
    radio_say("Booking: %s held. Case %d goes to court.", p->last, ci >= 0 ? CASES[ci].number : 0);
  }
  int k;
  for (k = 0; k < MAX_PEDS; k++) if (G.peds[k].active && G.peds[k].person == pi) G.peds[k].active = 0;
  if (G.co.state && G.co.ped >= 0) call_done(1);
  G.pl.custody = -1; G.custody_remote = 0;
  G.mdt_page = MDT_REPORTS; G.mdt_sel = 0;
  records_save(G.data_dir);
}

void mdt_input(const Input *in) {
  int pages = booking_available() ? MDT_PAGES : MDT_PAGES - 1;
  if (pressed(BTN_CIRCLE) || pressed(BTN_SELECT)) { G.mdt_open = 0; return; }
  if (pressed(BTN_R)) { G.mdt_page = (G.mdt_page + 1) % pages; G.mdt_sel = 0; }
  if (pressed(BTN_L)) { G.mdt_page = (G.mdt_page + pages - 1) % pages; G.mdt_sel = 0; }
  if (G.mdt_page >= pages) G.mdt_page = MDT_HOME;
  int rows = 0, ids[64];
  switch (G.mdt_page) {
  case MDT_PERSONS: rows = list_persons(ids, 64); break;
  case MDT_VEHICLES: rows = list_vehicles(ids, 64) + 1; break;
  case MDT_REPORTS: case MDT_COURT: rows = ncases; break;
  case MDT_BOOKING: rows = CH_COUNT + 2; break;
  default: rows = 1; break;
  }
  if (pressed(BTN_UP) && G.mdt_sel > 0) G.mdt_sel--;
  if (pressed(BTN_DOWN) && G.mdt_sel < rows - 1) G.mdt_sel++;
  float u, v; int act = pressed(BTN_CROSS);
  if (touch_tap(in, &tm_mdt, &u, &v)) {
    if (u < 74 && v > 26) { int t = (int)((v - 28) / 30); if (t >= 0 && t < pages) { G.mdt_page = t; G.mdt_sel = 0; } }
    else if (v > 40) {
      int row = (int)((v - 42) / 13) + G.mdt_scroll;
      if (G.mdt_page == MDT_BOOKING) row = (int)((v - 88) / 11);
      if (row >= 0 && row < rows) { if (G.mdt_sel == row || G.mdt_page == MDT_BOOKING) act = 1; G.mdt_sel = row; }
    }
  }
  if (act) {
    if (G.mdt_page == MDT_VEHICLES && G.mdt_sel == 0) run_plate_ahead();
    if (G.mdt_page == MDT_HOME && G.co.state == 1) callout_accept();
    if (G.mdt_page == MDT_BOOKING) {
      if (G.mdt_sel < CH_COUNT) G.book_sel ^= 1 << G.mdt_sel;
      else booking_file(G.mdt_sel == CH_COUNT + 1);
    }
  }
}

/* ===================== radio menu ===================== */
enum { R_CALL, R_BACKUP, R_STANDDOWN, R_TRANSPORT, R_TOW, R_CLOSE, R_SPIKES, R_HELI };

static const char *radio_opt_text(int o) {
  switch (o) {
  case R_CALL: return G.co.state == 1 ? ">ACCEPT CALL" : G.co.state == 0 ? ">READY FOR CALL" : ">CODE 4, END CALL";
  case R_BACKUP: return ">BACKUP";
  case R_STANDDOWN: return ">STAND DOWN BKUP";
  case R_TRANSPORT: return ">PRISONER VAN";
  case R_TOW: return ">TOW TRUCK";
  case R_SPIKES: return ">SPIKE STRIP";
  case R_HELI: return ">HELICOPTER";
  default: return ">CLOSE";
  }
}

int booking_available(void) {
  return G.pl.custody >= 0 && (G.custody_remote || near_desk() || (G.pl.in_car && dist2d(G.pc.p.x, G.pc.p.z, STATION_X, STATION_Z) < 6));
}

void radio_menu_open(void) {
  int k, parked = 0;
  float px = G.pl.p.x, pz = G.pl.p.z;
  for (k = 0; k < MAX_CARS; k++) if (G.cars[k].active && !IS_SERVICE(&G.cars[k]) && G.cars[k].state == CS_PARKED && dist2d(G.cars[k].p.x, G.cars[k].p.z, px, pz) < 40) parked = 1;
  G.rmenu_n = 0;
  if (pursuit_car() >= 0 && !G.spike.active) G.rmenu_opt[G.rmenu_n++] = R_SPIKES;
  G.rmenu_opt[G.rmenu_n++] = R_CALL;
  G.rmenu_opt[G.rmenu_n++] = service_active(SV_BACKUP) >= 0 ? R_STANDDOWN : R_BACKUP;
  if (G.pl.escort >= 0 && service_active(SV_VAN) < 0 && G.pl.custody < 0) G.rmenu_opt[G.rmenu_n++] = R_TRANSPORT;
  if (parked && service_active(SV_TOW) < 0) G.rmenu_opt[G.rmenu_n++] = R_TOW;
  if (G.heli_t <= 0 && G.rmenu_n < 5) G.rmenu_opt[G.rmenu_n++] = R_HELI;
  G.rmenu_opt[G.rmenu_n++] = R_CLOSE;
  G.rmenu_open = 1; G.rmenu_sel = 0;
}

static void radio_do(int o) {
  G.rmenu_open = 0; G.radio_t = fmaxf(G.radio_t, 0.4f);
  switch (o) {
  case R_CALL:
    if (G.co.state == 1) callout_accept();
    else if (G.co.state == 0) { radio_say("Unit 31-14: available for calls."); G.callout_timer = 5; }
    else { radio_say("Unit 31-14: code 4, clearing the call."); G.co.state = 0; G.callout_timer = 60; voice_play(V_CLOSED, 0, 0); }
    break;
  case R_BACKUP: service_call(SV_BACKUP); break;
  case R_STANDDOWN: service_dismiss(SV_BACKUP); break;
  case R_TRANSPORT: service_call(SV_VAN); break;
  case R_TOW: service_call(SV_TOW); break;
  case R_SPIKES: spikes_deploy(); break;
  case R_HELI: heli_call(); break;
  default: break;
  }
}

void radio_menu_input(const Input *in) {
  float u, v;
  if (pressed(BTN_UP)) G.rmenu_sel = (G.rmenu_sel + G.rmenu_n - 1) % G.rmenu_n;
  if (pressed(BTN_DOWN)) G.rmenu_sel = (G.rmenu_sel + 1) % G.rmenu_n;
  if (touch_tap(in, &tm_radio, &u, &v)) { int row = (int)((v - 11) / fminf(10, 53.0f / G.rmenu_n)); if (row >= 0 && row < G.rmenu_n) { radio_do(G.rmenu_opt[row]); return; } }
  if (pressed(BTN_CROSS)) radio_do(G.rmenu_opt[G.rmenu_sel]);
  else if (pressed(BTN_CIRCLE) || G.last_gesture == G_SWIPE_U) G.rmenu_open = 0;
}

/* ===================== drawing helpers ===================== */
static void draw_map(float x, float y, float w, float h, float cxw, float czw, float scale, int dark) {
  int ix, iz, pcx = cfloor(cxw), pcz = cfloor(czw);
  cv_rect(x, y, w, h, dark ? 0x1B2A1EFF : 0x9DB48AFF);
  float x1 = x + w, y1 = y + h;
#define MX(wx) (x + w * 0.5f + ((wx) - cxw) * scale)
#define MY(wz) (y + h * 0.5f + ((wz) - czw) * scale)
  for (iz = pcz - 4; iz <= pcz + 4; iz++) for (ix = pcx - 4; ix <= pcx + 4; ix++) {
    float rx0, ry0, rx1, ry1;
    struct { float a, b, c, d; uint32_t col; int on; } R[5] = {
      {ix * CHUNK, iz * CHUNK, ix * CHUNK + 12, iz * CHUNK + 64, dark ? 0x56606AFF : 0xE8E6DEFF, world_ns(ix, iz)},
      {ix * CHUNK, iz * CHUNK, ix * CHUNK + 64, iz * CHUNK + 12, dark ? 0x56606AFF : 0xE8E6DEFF, world_ew(ix, iz)},
      {ix * CHUNK, iz * CHUNK + (world_ew(ix, iz) ? 14 : 0), ix * CHUNK + 64, iz * CHUNK + 64, dark ? 0x1E3E5AFF : 0x7FAFD0FF, iz >= WATER_Z},
      {ix * CHUNK + 16, iz * CHUNK + (world_ew(ix, iz) ? 12 : 0), ix * CHUNK + 60, iz * CHUNK + 64, dark ? 0x1E3E5AFF : 0x7FAFD0FF, world_kind(ix, iz) == K_RIVER},
      {ix * CHUNK + 14, iz * CHUNK + 14, ix * CHUNK + 64, iz * CHUNK + 64, dark ? 0x3A3A30FF : 0x8C8C78FF, world_kind(ix, iz) == K_FORTRESS}};
    int k;
    for (k = 4; k >= 0; k--) {
      if (!R[k].on) continue;
      rx0 = clampf(MX(R[k].a), x, x1); ry0 = clampf(MY(R[k].b), y, y1);
      rx1 = clampf(MX(R[k].c), x, x1); ry1 = clampf(MY(R[k].d), y, y1);
      if (rx1 > rx0 && ry1 > ry0) cv_rect(rx0, ry0, rx1 - rx0, ry1 - ry0, R[k].col);
    }
  }
  float sx = MX(STATION_X), sz = MY(STATION_Z + 20);
  if (sx > x && sx < x1 - 6 && sz > y && sz < y1 - 6) cv_rect(sx - 3, sz - 3, 6, 6, 0x1B3A6BFF);
  if (G.co.state >= 1) {   /* the call's search area */
    float r = 26 * scale, ax = MX(G.co.x), az = MY(G.co.z);
    ax = clampf(ax, x + 3, x1 - 3); az = clampf(az, y + 3, y1 - 3);
    cv_rect(ax - r, az - 1, r * 2, 2, 0xE8B040FF); cv_rect(ax - 1, az - r, 2, r * 2, 0xE8B040FF);
    cv_rect(clampf(ax - 3, x, x1), clampf(az - 3, y, y1), 6, 6, 0xE04848FF);
  }
  if (G.heli_t > 0) {   /* the helicopter sees exactly where they are */
    float hx = MX(G.heli_p.x), hz = MY(G.heli_p.z);
    if (hx > x && hx < x1 && hz > y && hz < y1) cv_rect(hx - 2, hz - 2, 4, 4, 0x58C878FF);
    if (G.heli_kind == 1 && G.heli_idx >= 0) { float ax = clampf(MX(G.peds[G.heli_idx].p.x), x, x1 - 4), az = clampf(MY(G.peds[G.heli_idx].p.z), y, y1 - 4); cv_rect(ax, az, 4, 4, 0xE04848FF); }
    if (G.heli_kind == 2 && G.heli_idx >= 0) { float ax = clampf(MX(G.cars[G.heli_idx].p.x), x, x1 - 4), az = clampf(MY(G.cars[G.heli_idx].p.z), y, y1 - 4); cv_rect(ax, az, 4, 4, 0xE04848FF); }
  }
#undef MX
#undef MY
  float yaw = G.pl.in_car ? G.pc.yaw : G.pl.yaw;
  float px = x + w * 0.5f, py = y + h * 0.5f;
  cv_rect(px - 2.5f, py - 2.5f, 5, 5, 0x2F6FFFFF);
  cv_rect(px + fwdx(yaw) * 6 - 1.5f, py + fwdz(yaw) * 6 - 1.5f, 3, 3, 0x2F6FFFFF);
  cv_text(x + 3, y + 3, 1, dark ? 0xD8E4EEFF : 0x1F2A44FF, "N");
}

static void mdt_header(const char *title) {
  char t[64];
  int mins = (int)(env_hours() * 60);
  cv_rect(0, 0, 480, 272, MDT_BG);
  cv_rect(0, 0, 480, 20, 0x1B3A6BFF);
  cv_text(6, 6, 1, 0xFFFFFFFF, "POLITI  MDT");
  static const char *RS[5] = {"PB1", "PB2", "PB3", "POB", "PFB"};
  snprintf(t, sizeof t, "31-14 %s  %02d:%02d", RS[career_rank()], (mins / 60) % 24, mins % 60);
  cv_text(480 - cv_text_w(1, t) - 6, 6, 1, 0xFFFFFFFF, t);
  cv_text(84, 26, 1, MDT_AMB, title);
}

static void mdt_tabs(int pages) {
  static const char *TABS[MDT_PAGES] = {"HOME", "PERSONS", "VEHICLE", "REPORTS", "COURT", "BOOKING"};
  int i;
  for (i = 0; i < pages; i++) {
    int on = G.mdt_page == i;
    cv_rect(4, 28 + i * 30, 68, 26, on ? MDT_HI : 0x1A2634FF);
    cv_text(10, 37 + i * 30, 1, on ? 0xFFFFFFFF : MDT_DIM, TABS[i]);
  }
  cv_text(6, 260, 1, MDT_DIM, "L/R PAGE");
  if (G.radio[0][0] && G.mdt_page != MDT_BOOKING) { char r[66]; snprintf(r, sizeof r, "%.65s", G.radio[0]); cv_rect(80, 256, 400, 14, 0x16202BFF); cv_text(84, 259, 1, MDT_DIM, r); }
}

static void row_bg(int i, float y) { if (G.mdt_sel == i) cv_rect(80, y - 2, 170, 12, MDT_HI); }

static void mdt_draw(void) {
  char t[80];
  int pages = booking_available() ? MDT_PAGES : MDT_PAGES - 1;
  int i, n, ids[64];
  static const char *TITLES[MDT_PAGES] = {"SHIFT", "PERSON LOOKUP", "VEHICLE LOOKUP", "REPORTS", "COURT DOCKET", "BOOKING"};
  mdt_header(TITLES[G.mdt_page]);
  mdt_tabs(pages);
  float dx = 258, y;
  /* scroll the list so the selection stays visible */
  if (G.mdt_sel < G.mdt_scroll) G.mdt_scroll = G.mdt_sel;
  if (G.mdt_sel > G.mdt_scroll + 16) G.mdt_scroll = G.mdt_sel - 16;
  switch (G.mdt_page) {
  case MDT_HOME:
    y = 42;
    if (G.co.state == 1) { cv_text(84, y, 1, MDT_AMB, "NEW CALL - X / TAP TO ACCEPT"); y += 12; }
    if (G.co.state >= 1) {
      char l[3][40]; int k, m = wrap(G.co.text, 28, l, 3);
      for (k = 0; k < m; k++) { cv_text(84, y, 1, MDT_FG, l[k]); y += 11; }
      snprintf(t, sizeof t, "%s  %dm", G.co.where, (int)dist2d(G.pc.p.x, G.pc.p.z, G.co.x, G.co.z));
      cv_text(84, y, 1, MDT_DIM, t); y += 14;
    } else { cv_text(84, y, 1, MDT_DIM, "No active call. Patrol."); y += 14; }
    if (G.pl.custody >= 0) { snprintf(t, sizeof t, "CUSTODY: %s", person_name(G.pl.custody)); cv_text(84, y, 1, MDT_AMB, t); y += 11; cv_text(84, y, 1, MDT_DIM, G.custody_remote ? "With transport: book now" : "Book at the station bay"); y += 14; }
    { static const char *UN[4] = {"", "Backup", "Transport", "Tow truck"}; int k;
      for (k = 1; k <= 3; k++) { int u = service_active(k); if (u < 0) continue;
        snprintf(t, sizeof t, "%s: %s", UN[k], G.cars[u].svc_state == SVS_ON_SCENE ? "on scene" : "on the way"); cv_text(84, y, 1, MDT_GRN, t); y += 11; } }
    snprintf(t, sizeof t, "Arrests %d  Fines %d", G.arrests, G.fines); cv_text(84, y, 1, MDT_FG, t); y += 11;
    snprintf(t, sizeof t, "Convicted %d  Complaints %d", G.convictions, G.complaints); cv_text(84, y, 1, MDT_FG, t); y += 11;
    snprintf(t, sizeof t, "Standing %d", G.reputation); cv_text(84, y, 1, G.reputation < 0 ? MDT_RED : MDT_GRN, t); y += 16;
    cv_text(84, y, 1, MDT_DIM, "RADIO LOG"); y += 11;
    for (i = 0; i < 4 && y < 262; i++) {
      char l[3][40]; int k, m = wrap(G.radio[i], 28, l, i ? 2 : 3);
      for (k = 0; k < m && y < 262; k++) { cv_text(84, y, 1, i ? MDT_DIM : MDT_FG, l[k]); y += 10; }
    }
    draw_map(282, 30, 192, 236, G.pc.p.x, G.pc.p.z, 0.45f, 1);
    break;
  case MDT_PERSONS:
    n = list_persons(ids, 64);
    if (!n) cv_text(84, 42, 1, MDT_DIM, "Nobody checked yet.");
    for (i = G.mdt_scroll; i < n && i < G.mdt_scroll + 17; i++) {
      y = 42 + (i - G.mdt_scroll) * 13; row_bg(i, y);
      Person *p = &PERS[ids[i]];
      cv_text(84, y, 1, G.mdt_sel == i ? 0xFFFFFFFF : p->warrant >= 0 ? MDT_RED : MDT_FG, person_name(ids[i]));
    }
    if (n && G.mdt_sel < n) {
      Person *p = &PERS[ids[G.mdt_sel]];
      y = 42;
      cv_text(dx, y, 2, MDT_FG, p->last); y += 20;
      snprintf(t, sizeof t, "%s, born %d", p->first, 2026 - p->age); cv_text(dx, y, 1, MDT_FG, t); y += 12;
      snprintf(t, sizeof t, "Licence: %s", licence_text(p->licence));
      cv_text(dx, y, 1, p->licence == LIC_VALID ? MDT_GRN : p->licence == LIC_EXPIRED ? MDT_AMB : MDT_RED, t); y += 12;
      if (p->warrant >= 0) { cv_text(dx, y, 1, MDT_RED, "WANTED - ARREST WARRANT"); y += 11; cv_text(dx, y, 1, MDT_RED, CHARGES[p->warrant].name); y += 12; }
      else { cv_text(dx, y, 1, MDT_GRN, "No warrants"); y += 12; }
      snprintf(t, sizeof t, "Stops %d  Fines %d  Arrests %d", p->stops, p->prior_cit, p->prior_arr); cv_text(dx, y, 1, MDT_DIM, t); y += 14;
      if (p->found) { cv_text(dx, y, 1, MDT_AMB, "Items seized on search"); y += 12; }
      if (p->exhibits) { snprintf(t, sizeof t, "Exhibits:%s%s%s%s%s%s", p->exhibits & EXH_CROWBAR ? " crowbar" : "", p->exhibits & EXH_PRINTS ? " prints" : "",
                          p->exhibits & EXH_GOODS ? " goods" : "", p->exhibits & EXH_STATEMENT ? " statement" : "", p->exhibits & EXH_BREATH ? " breath" : "", p->exhibits & EXH_PHOTO ? " photo" : "");
                          cv_text(dx, y, 1, MDT_AMB, t); y += 12; }
      if (p->breath && p->drunk) { cv_text(dx, y, 1, MDT_AMB, "Breath test: over limit"); y += 12; }
      int k;
      for (k = 0; k < ncases && y < 250; k++) if (CASES[k].person == ids[G.mdt_sel]) {
        static const char *ST[5] = {"PENDING", "CONVICTED", "ACQUITTED", "DISMISSED", "FINE PAID"};
        snprintf(t, sizeof t, "Case %d: %s", CASES[k].number, ST[CASES[k].status]); cv_text(dx, y, 1, MDT_FG, t); y += 11;
      }
    }
    break;
  case MDT_VEHICLES:
    n = list_vehicles(ids, 63);
    row_bg(0, 42); cv_text(84, 42, 1, MDT_AMB, "[ RUN PLATE AHEAD ]");
    for (i = 0; i < n && i < 16; i++) {
      y = 42 + (i + 1) * 13; row_bg(i + 1, y);
      cv_text(84, y, 1, G.mdt_sel == i + 1 ? 0xFFFFFFFF : VEH[ids[i]].stolen ? MDT_RED : MDT_FG, VEH[ids[i]].plate);
    }
    if (G.mdt_sel > 0 && G.mdt_sel <= n) {
      Vehicle *v = &VEH[ids[G.mdt_sel - 1]];
      y = 42;
      cv_text(dx, y, 2, MDT_FG, v->plate); y += 20;
      snprintf(t, sizeof t, "%s %s", CAR_COLOR_NAMES[v->color], CAR_MODELS[v->model]); cv_text(dx, y, 1, MDT_FG, t); y += 12;
      snprintf(t, sizeof t, "Owner: %s", person_name(v->owner)); cv_text(dx, y, 1, MDT_FG, t); y += 12;
      cv_text(dx, y, 1, v->reg_expired ? MDT_AMB : MDT_GRN, v->reg_expired ? "Registration: EXPIRED" : "Registration: valid"); y += 12;
      cv_text(dx, y, 1, v->uninsured ? MDT_RED : MDT_GRN, v->uninsured ? "Insurance: NONE" : "Insurance: valid"); y += 12;
      if (v->stolen) { cv_text(dx, y, 2, MDT_RED, "STOLEN"); y += 20; }
      if (v->impounded) { cv_text(dx, y, 1, MDT_AMB, "IMPOUNDED"); y += 12; }
      if (v->clocked) { snprintf(t, sizeof t, "Radar: %d km/h", v->clocked); cv_text(dx, y, 1, MDT_AMB, t); y += 12; }
    } else cv_text(dx, 42, 1, MDT_DIM, "Drive behind a car, then run its plate.");
    break;
  case MDT_REPORTS: case MDT_COURT:
    if (!ncases) cv_text(84, 42, 1, MDT_DIM, G.mdt_page == MDT_REPORTS ? "No reports this shift." : "No cases.");
    for (i = G.mdt_scroll; i < ncases && i < G.mdt_scroll + 17; i++) {
      Case *c = &CASES[ncases - 1 - i];
      y = 42 + (i - G.mdt_scroll) * 13; row_bg(i, y);
      uint32_t col = MDT_FG;
      if (G.mdt_page == MDT_COURT) col = c->status == CASE_PENDING ? MDT_DIM : c->status == CASE_CONVICTED || c->status == CASE_FINE_PAID ? MDT_GRN : MDT_RED;
      snprintf(t, sizeof t, "%d %s", c->number, PERS[c->person].last);
      cv_text(84, y, 1, G.mdt_sel == i ? 0xFFFFFFFF : col, t);
    }
    if (ncases && G.mdt_sel < ncases) {
      Case *c = &CASES[ncases - 1 - G.mdt_sel];
      Person *p = &PERS[c->person];
      y = 42;
      snprintf(t, sizeof t, "%s %d", c->kind ? "FORELEGG" : "ARREST REPORT", c->number); cv_text(dx, y, 1, MDT_AMB, t); y += 12;
      cv_text(dx, y, 1, MDT_FG, c->who); y += 14;
      int k;
      for (k = 0; k < c->nch; k++) {
        int ch = c->charges[k];
        cv_text(dx, y, 1, MDT_FG, CHARGES[ch].name); y += 10;
        if (G.mdt_page == MDT_REPORTS) {
          snprintf(t, sizeof t, "  %s - %s", CHARGES[ch].law, (p->evid >> ch & 1) ? "evidence" : "NO EVIDENCE");
          cv_text(dx, y, 1, (p->evid >> ch & 1) ? MDT_DIM : MDT_AMB, t);
        } else {
          static const char *OUT[4] = {"  awaiting hearing", "  GUILTY", "  not guilty", "  dropped"};
          cv_text(dx, y, 1, c->outcome[k] == OUT_GUILTY ? MDT_GRN : c->outcome[k] == OUT_NONE ? MDT_DIM : MDT_RED, OUT[c->outcome[k]]);
        }
        y += 12;
      }
      y += 4;
      if (G.mdt_page == MDT_COURT) {
        if (c->status == CASE_PENDING) { snprintf(t, sizeof t, "Hearing in %d s", (int)fmaxf(0, c->hearing_at - G.time)); cv_text(dx, y, 1, MDT_DIM, t); }
        else if (c->status == CASE_FINE_PAID) { snprintf(t, sizeof t, "Fine paid: %d kr", c->fine); cv_text(dx, y, 1, MDT_GRN, t); }
        else if (c->status == CASE_CONVICTED) {
          snprintf(t, sizeof t, "Sentence: %d days, %d kr", c->days, c->fine); cv_text(dx, y, 1, MDT_GRN, t); y += 11;
          if (c->plea) cv_text(dx, y, 1, MDT_DIM, "Pleaded guilty: 1/3 off");
        } else cv_text(dx, y, 1, MDT_RED, c->status == CASE_DISMISSED ? "Dismissed: no offence" : "Acquitted");
      }
    }
    break;
  case MDT_BOOKING: {
    int pi = G.pl.custody;
    if (pi < 0) { cv_text(84, 42, 1, MDT_DIM, "Nobody in custody."); break; }
    Person *p = &PERS[pi];
    y = 42;
    snprintf(t, sizeof t, "%s, %d", person_name(pi), p->age); cv_text(84, y, 1, MDT_FG, t); y += 12;
    snprintf(t, sizeof t, "%s%s%s%s%s", p->warrant >= 0 && p->known ? "Warrant. " : "", p->found ? "Items seized. " : "", p->exhibits ? "Exhibits. " : "",
             (p->evid >> CH_FLEEING & 1) ? "Fled. " : "", p->breath && p->drunk ? "Breath over. " : "");
    cv_text(84, y, 1, MDT_AMB, t[0] ? t : "No findings recorded."); y += 14;
    cv_text(84, y, 1, MDT_DIM, "Charges (* = you have evidence):");
    int k;
    for (k = 0; k < CH_COUNT; k++) {
      y = 90 + k * 11;
      if (G.mdt_sel == k) cv_rect(80, y - 2, 390, 11, MDT_HI);
      snprintf(t, sizeof t, "[%c] %s%s", (G.book_sel >> k & 1) ? 'X' : ' ', CHARGES[k].name, (p->evid >> k & 1) ? " *" : "");
      cv_text(84, y, 1, MDT_FG, t);
      cv_text(360, y, 1, MDT_DIM, CHARGES[k].law);
    }
    y = 90 + CH_COUNT * 11;
    if (G.mdt_sel == CH_COUNT) cv_rect(80, y - 2, 390, 11, MDT_HI);
    cv_text(84, y, 1, MDT_GRN, "> FILE CASE AND HOLD FOR COURT");
    y += 11;
    if (G.mdt_sel == CH_COUNT + 1) cv_rect(80, y - 2, 390, 11, MDT_HI);
    cv_text(84, y, 1, MDT_AMB, "> RELEASE WITHOUT CHARGE");
    break;
  }
  }
}

/* canvases only go out in the second pass, after the night darkening, so screens stay bright */
static void ui_flush(M4 mv) { if (ui_pass == 1) cv_flush(G.proj, mv); else cv_begin(); }

/* ===================== in-world screens (patrol car) ===================== */
static M4 car_m(void) { return m4_mul(m4_trans(G.pc.p.x, 0, G.pc.p.z), m4_roty(G.pc.yaw)); }
M4 laptop_local(void) { return m4_mul(m4_trans(0.25f, 1.13f, -0.52f), m4_mul(m4_roty(-0.68f), m4_rotx(-0.22f))); }
M4 terminal_world(void) {
  if (G.pl.in_car) return m4_mul(car_m(), laptop_local());
  return m4_mul(m4_trans(DESK_X, 1.42f, DESK_Z), m4_rotx(-0.12f));   /* booking desk monitor */
}
int near_desk(void) { return !G.pl.in_car && dist2d(G.pl.p.x, G.pl.p.z, DESK_X, DESK_Z + 1.7f) < 1.6f; }

void ui_draw_world_screens(M4 view) {
  char t[32];
  M4 car = m4_mul(view, car_m());
  /* the MDT: laptop lid in the car, or the booking desk monitor in the station */
  M4 lid = m4_mul(view, terminal_world());
  if (ui_pass == 0) { glMatrixMode(GL_MODELVIEW); glLoadMatrixf(lid.m); model_draw(&M_LAPTOP); }
  cv_begin(); mdt_draw();
  M4 lp = panel_matrix(m4_mul(lid, m4_trans(0, 0, 0.003f)), 0.42f, 0.238f, 480, 272);
  ui_flush(lp);
  touch_map_set(&tm_mdt, G.proj, lp, 480, 272);
  if (!G.pl.in_car) return;

  /* speedometer in the instrument cluster */
  cv_begin();
  cv_rect(0, 0, 240, 90, 0x05080CFF);
  int kmh = (int)(fabsf(G.pc.speed) * 3.6f + 0.5f);
  snprintf(t, sizeof t, "%3d", kmh);
  cv_text(56, 18, 6, 0xE8F2FFFF, t);
  cv_text(176, 56, 1, 0x7F93A6FF, "KM/H");
  cv_text(10, 8, 1, G.pc.speed < -0.2f ? 0xE8B040FF : 0x3A4A5AFF, "R");
  cv_text(22, 8, 1, G.pc.speed >= -0.2f ? 0x58C878FF : 0x3A4A5AFF, "D");
  if (G.pl.custody >= 0) cv_text(10, 74, 1, 0xE8B040FF, "REAR DOOR LOCK");
  if (G.pc.damage > 0.3f) cv_text(150, 8, 1, G.pc.damage > 0.7f ? 0xE04848FF : 0xE8B040FF, "ENGINE");
  if (G.pc.repair_t > 0) cv_text(110, 74, 1, 0x58C878FF, "REPAIRING");
  if (G.pc.lights) cv_rect(214, 8, 16, 8, ((int)(G.time * 6) & 1) ? 0x4FA2FFFF : 0x1B3A6BFF);
  M4 sp = panel_matrix(m4_mul(car, m4_trans(-0.37f, 1.055f, -0.718f)), 0.26f, 0.0975f, 240, 90);
  ui_flush(sp);

  /* light and siren controller on the dash */
  cv_begin();
  static const char *TONE[3] = {"WAIL", "YELP", "HI-LO"};
  cv_rect(0, 0, 200, 100, 0x111418FF);
  cv_rect(6, 8, 88, 38, G.pc.lights ? 0x2F6FFFFF : 0x2A2E34FF);
  cv_text(16, 21, 2, G.pc.lights ? 0xFFFFFFFF : 0x7F93A6FF, "BLA");
  cv_rect(106, 8, 88, 38, G.pc.siren ? 0xD03030FF : 0x2A2E34FF);
  cv_text(114, 21, 2, G.pc.siren ? 0xFFFFFFFF : 0x7F93A6FF, "SIREN");
  int k;
  for (k = 0; k < 3; k++) {
    cv_rect(6 + k * 64, 56, 60, 34, G.pc.tone == k ? 0x58C878FF : 0x2A2E34FF);
    cv_text(12 + k * 64, 68, 1, G.pc.tone == k ? 0x0B0F12FF : 0x7F93A6FF, TONE[k]);
  }
  M4 sw = panel_matrix(m4_mul(car, m4_mul(m4_trans(0.0f, 0.8f, -0.617f), m4_rotx(-0.25f))), 0.2f, 0.1f, 200, 100);
  ui_flush(sw);
}

/* ===================== things in hand ===================== */
static void draw_held(Model *m, M4 local) {
  if (ui_pass != 0) return;
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(local.m);
  model_draw(m);
}

void ui_draw_viewmodel(void) {
  char t[64];
  Player *pl = &G.pl;
  float bob = sinf(pl->bob) * 0.012f * clampf(pl->speed_now / 3, 0, 1.5f), bobx = cosf(pl->bob * 0.5f) * 0.01f * clampf(pl->speed_now / 3, 0, 1.5f);

  /* radar gun: lowered in the right hand, brought up to the eye with R */
  if (!pl->in_car && pl->equip == EQ_RADAR && pl->lean < 0.2f) {
    float r = pl->raise;
    M4 m = m4_trans(0.17f * (1 - r) + bobx, -0.21f + 0.17f * r + bob, -0.36f + 0.1f * r);
    m = m4_mul(m, m4_rotx(-0.5f * (1 - r)));
    draw_held(&M_RADAR, m);
    draw_held(&M_HANDS, m4_mul(m, m4_trans(0, -0.04f, 0.01f)));
    cv_begin();
    cv_rect(0, 0, 140, 90, 0x0A1A0EFF);
    if (pl->radar_t > 0) snprintf(t, sizeof t, "%3d", pl->radar_kmh); else strcpy(t, "---");
    cv_text(12, 14, 6, pl->radar_t > 0 ? 0xFF5A3AFF : 0x5A2A20FF, t);
    cv_text(104, 70, 1, 0x58C878FF, "KM/H");
    cv_text(6, 4, 1, 0x58C878FF, (pl->raise > 0.8f) ? "LOCK" : "HOLD R");
    M4 lcd = panel_matrix(m4_mul(m, m4_trans(0, 0.006f, 0.021f)), 0.07f, 0.045f, 140, 90);
    ui_flush(lcd);
  }

  /* phone: map of the area, the street you are on and the active call */
  if (!pl->in_car && pl->equip == EQ_PHONE && pl->raise > 0.05f && pl->lean < 0.2f) {
    float r = pl->raise;
    M4 m = m4_mul(m4_trans(0.05f + bobx, -0.28f + 0.255f * r + bob, -0.24f), m4_mul(m4_rotx(-0.1f), m4_roty(-0.1f)));
    draw_held(&M_PHONE, m);
    draw_held(&M_HANDS, m4_mul(m, m4_trans(0.01f, -0.03f, 0.02f)));
    cv_begin();
    cv_rect(0, 0, 150, 300, 0x0B0F12FF);
    cv_text(6, 6, 1, 0xD8E4EEFF, "KART");
    int mins = (int)(env_hours() * 60);
    snprintf(t, sizeof t, "%02d:%02d", (mins / 60) % 24, mins % 60); cv_text(114, 6, 1, 0xD8E4EEFF, t);
    draw_map(4, 18, 142, 230, pl->p.x, pl->p.z, 0.55f, 0);
    char l[2][40]; int k, n = wrap(world_street_at(pl->p.x, pl->p.z), 22, l, 2);
    for (k = 0; k < n; k++) cv_text(6, 254 + k * 10, 1, 0xFFFFFFFF, l[k]);
    if (G.co.state >= 2) { snprintf(t, sizeof t, "CALL %dm", (int)dist2d(pl->p.x, pl->p.z, G.co.x, G.co.z)); cv_text(6, 280, 1, 0xE8B040FF, t); }
    snprintf(t, sizeof t, "R: PHOTO  %d", G.photos); cv_text(84, 290, 1, 0x7F93A6FF, t);
    M4 scr = panel_matrix(m4_mul(m, m4_trans(0, 0, 0.001f)), 0.072f, 0.144f, 150, 300);
    ui_flush(scr);
  }

  /* notebook: what you know and what you can do next */
  if (G.nb.open && !pl->in_car) {
    Notebook *nb = &G.nb;
    M4 m = m4_mul(m4_trans(0.125f, -0.045f, -0.34f), m4_mul(m4_roty(-0.18f), m4_rotx(-0.2f)));
    draw_held(&M_NOTEBOOK, m);
    draw_held(&M_HANDS, m4_mul(m, m4_trans(0.06f, -0.1f, 0.02f)));
    cv_begin();
    cv_rect(0, 0, 200, 260, 0xF6EED8FF);
    int pi = nb_person(), i;
    Person *p = &PERS[pi < 0 ? 0 : pi];
    if (nb->kind == 2) strcpy(t, "Shift report");
    else if (p->known) snprintf(t, sizeof t, "%s", person_name(pi)); else strcpy(t, nb->kind ? "Driver" : "Unknown person");
    cv_text(10, 8, 2, INK, t);
    cv_rect(10, 26, 180, 1, INK);
    for (i = 0; i < nb->nnote; i++) cv_text(10, 32 + i * 12, 1, INK, nb->note[i]);
    cv_rect(10, 144, 180, 1, 0x8FA4C0FF);
    float rh = fminf(15, 108.0f / nb->nopt);
    for (i = 0; i < nb->nopt; i++) {
      float y = 150 + i * rh + (rh - 8) * 0.5f;
      if (i == nb->sel) cv_text(4, y, 1, INK_RED, ">");
      const char *lab = OPT_TEXT[nb->opt[i]];
      char lb[40];
      static const char *CN[4] = {"Patrol car", "Unmarked car", "Van", "Dog unit"};
      if (nb->opt[i] == OPT_PARTNER) { snprintf(lb, sizeof lb, "Partner: %s", G.partner_on ? "yes" : "alone"); lab = lb; }
      if (nb->opt[i] == OPT_CAR) { snprintf(lb, sizeof lb, "Car: %s", CN[G.car_type & 3]); lab = lb; }
      cv_text(14, y, 1, i == nb->sel ? INK_RED : INK, lab);
    }
    M4 pg = panel_matrix(m4_mul(m, m4_trans(0, 0, 0.001f)), 0.2f, 0.26f, 200, 260);
    ui_flush(pg);
    touch_map_set(&tm_nb, G.proj, pg, 200, 260);
  } else tm_nb.valid = 0;

  /* forelegg printer: the slip comes out, then gets signed (or stamped refused) */
  if (G.ticket.active && !pl->in_car) {
    Person *tp = &PERS[G.ticket.person];
    float pr = clampf(G.ticket.t / 1.5f, 0, 1);
    M4 m = m4_mul(m4_trans(-0.13f, -0.1f, -0.25f), m4_mul(m4_roty(0.3f), m4_rotx(-0.15f)));
    draw_held(&M_PRINTER, m);
    draw_held(&M_HANDS, m4_mul(m, m4_trans(0, -0.06f, 0.02f)));
    cv_begin();
    float ch = 190 * pr;   /* how much paper is out */
    cv_rect(0, 190 - ch, 100, ch, 0xF7F5EEFF);
    if (pr > 0.3f) {
      float y0 = 190 - ch + 4; int k, n = 0;
      cv_text(4, y0, 1, 0x1B3A6BFF, "POLITIET"); cv_text(4, y0 + 10, 1, INK, "FORELEGG");
      cv_rect(4, y0 + 20, 92, 1, INK);
      cv_text(4, y0 + 24, 1, INK, tp->last); cv_text(4, y0 + 34, 1, INK, tp->first);
      for (k = 0; k < CH_COUNT && n < 3; k++) if (G.ticket.charges >> k & 1) { char t2[20]; snprintf(t2, sizeof t2, "%.16s", CHARGES[k].name); cv_text(4, y0 + 48 + n * 10, 1, INK, t2); n++; }
      snprintf(t, sizeof t, "KR %d", G.ticket.fine); cv_text(4, y0 + 84, 2, INK, t);
      cv_text(4, y0 + 110, 1, 0x7F93A6FF, "Signature:"); cv_rect(4, y0 + 132, 92, 1, INK);
      if (G.ticket.state == 1) for (k = 0; k < 9; k++) cv_rect(8 + k * 8, y0 + 124 + ((k * 5) % 7), 9, 2, 0x1F3A8AFF);   /* scribble */
      if (G.ticket.state == 2) { cv_rect(10, y0 + 116, 80, 18, 0xC02020C0); cv_text(16, y0 + 121, 1, 0xFFFFFFFF, "REFUSED"); }
    }
    M4 slip = panel_matrix(m4_mul(m, m4_trans(0, 0.05f + 0.063f * pr, 0.001f)), 0.07f, 0.133f, 100, 190);
    ui_flush(slip);
  }

  /* ID card or driving licence, held in the left hand */
  if (G.card_t > 0 && G.card_person >= 0 && !pl->in_car && !G.ticket.active) {
    Person *p = &PERS[G.card_person];
    int drv = G.nb.open && G.nb.kind == 1;
    float slide = clampf(G.card_t, 0, 0.4f) / 0.4f;
    M4 m = m4_mul(m4_trans(-0.15f, 0.01f - 0.1f * (1 - slide), -0.26f), m4_mul(m4_roty(0.3f), m4_rotx(-0.05f)));
    draw_held(&M_IDCARD, m);
    cv_begin();
    cv_rect(0, 0, 172, 108, drv ? 0xF2D9E0FF : 0xD7E3ECFF);
    cv_rect(0, 0, 172, 16, drv ? 0xB0425EFF : 0x1B3A6BFF);
    cv_text(6, 4, 1, 0xFFFFFFFF, drv ? "NORGE  FORERKORT" : "NORGE  ID-KORT");
    cv_rect(8, 24, 44, 56, 0x9AA8B4FF);
    cv_rect(20, 32, 20, 22, 0x5A6672FF); cv_rect(14, 56, 32, 20, 0x5A6672FF);
    cv_text(58, 24, 1, INK, p->last);
    cv_text(58, 36, 1, INK, p->first);
    snprintf(t, sizeof t, "Born %d", 2026 - p->age); cv_text(58, 50, 1, INK, t);
    snprintf(t, sizeof t, "No. %05d", 10000 + p->id * 37 % 89999); cv_text(58, 62, 1, INK, t);
    if (drv) {
      if (p->licence == LIC_NONE) cv_text(58, 78, 1, INK_RED, "(no licence shown)");
      else { cv_text(58, 78, 1, INK, "Class B"); cv_text(58, 90, 1, p->licence == LIC_EXPIRED ? INK_RED : INK, p->licence == LIC_EXPIRED ? "Valid to 2024" : "Valid to 2031"); }
    }
    M4 cd = panel_matrix(m4_mul(m, m4_trans(0, 0, 0.001f)), 0.086f, 0.054f, 172, 108);
    ui_flush(cd);
  }

  /* handheld radio: comes up on the left when dispatch talks; its menu asks for units */
  if ((G.radio_t > 0 || G.rmenu_open) && pl->lean < 0.2f) {
    float s = G.rmenu_open ? 1.0f : clampf(G.radio_t, 0, 0.35f) / 0.35f;
    int busy = !G.rmenu_open && (G.nb.open || G.card_t > 0 || pl->in_car);
    M4 m = busy ? m4_trans(-0.2f, -0.2f + 0.08f * s, -0.27f) : m4_trans(-0.125f, -0.2f + 0.1f * s, -0.2f);
    m = m4_mul(m, m4_mul(m4_roty(0.3f), m4_rotz(0.06f)));
    draw_held(&M_RADIO, m);
    draw_held(&M_HANDS, m4_mul(m, m4_trans(0.0f, -0.035f, 0.03f)));
    cv_begin();
    cv_rect(0, 0, 96, 64, 0x9BB07AFF);
    cv_rect(0, 0, 96, 10, 0x7E9460FF);
    if (G.rmenu_open) {
      int k;
      cv_text(2, 1, 1, 0x1E2A14FF, "CH1  REQUEST");
      float rh = fminf(10, 53.0f / G.rmenu_n);
      for (k = 0; k < G.rmenu_n; k++) {
        if (k == G.rmenu_sel) cv_rect(0, 11 + k * rh, 96, rh, 0x1E2A14FF);
        cv_text(2, 11 + k * rh + (rh - 8) * 0.5f, 1, k == G.rmenu_sel ? 0x9BB07AFF : 0x1E2A14FF, radio_opt_text(G.rmenu_opt[k]));
      }
    } else {
      cv_text(2, 1, 1, 0x1E2A14FF, "CH1 HALDEN");
      char l[5][40]; int k, n = wrap(G.radio[0], 16, l, 5);
      for (k = 0; k < n; k++) cv_text(1, 12 + k * 10, 1, 0x1E2A14FF, l[k]);
    }
    M4 lcd = panel_matrix(m4_mul(m, m4_trans(0, 0.04f, 0.001f)), 0.06f, 0.04f, 96, 64);
    if (ui_pass == 1) touch_map_set(&tm_radio, G.proj, lcd, 96, 64);
    ui_flush(lcd);
  } else if (ui_pass == 1) tm_radio.valid = 0;
}

/* ===================== flat overlay: only the aiming dot, pause and loading ===================== */
void ui_draw_overlay(void) {
  M4 o = m4_ortho(0, SCREEN_W, SCREEN_H, 0, -1, 1);
  cv_begin();
  if (G.day_t > 0 && G.mode == MODE_PLAY) {   /* going home and coming back the next morning */
    char t2[32]; snprintf(t2, sizeof t2, "DAY %d", G.day);
    cv_rect(0, 0, SCREEN_W, SCREEN_H, 0x0E162000 | (uint32_t)(clampf(G.day_t, 0, 1) * 255));
    cv_text(480 - cv_text_w(4, t2) / 2, 240, 4, 0xFFFFFFFF, t2);
  }
  if (G.mode == MODE_LOADING) {
    cv_rect(0, 0, SCREEN_W, SCREEN_H, 0x0E1620FF);
    cv_text(330, 220, 4, 0xFFFFFFFF, "POLITI");
    cv_text(290, 270, 2, 0x7F93A6FF, "Starting shift in Halden...");
  } else if (G.mode == MODE_PAUSE) {
    static const char *HELP[] = {
      "#ON FOOT", "Left stick move, right stick look", "Rear pad tap: sprint on/off", "Rear swipe left/right: radar gun, phone",
      "Rear swipe down: crouch   up: radio menu", "Two-finger rear tap: phone map", "X talk, act   Triangle get in car", "R use radar gun   L aim",
      "", "#IN THE CAR", "R / L drive, brake   Circle lights", "Rear tap: siren   swipe up: lights", "Rear swipe left/right: siren tone   Square: handbrake",
      "Two-finger rear tap: horn",
      "SELECT or tap laptop: MDT   D-pad down: radio", "X at station bay or desk: book suspect", "Triangle: get out", "", "#START: back to patrol", NULL};
    int i;
    cv_rect(0, 0, SCREEN_W, SCREEN_H, 0x000000B0);
    cv_text(40, 24, 3, 0xFFFFFFFF, "PAUSED");
    for (i = 0; HELP[i]; i++) cv_text(40, 70 + i * 24, 2, HELP[i][0] == '#' ? 0xE8B040FF : 0xD8E4EEFF, HELP[i][0] == '#' ? HELP[i] + 1 : HELP[i]);
    char t[64];
    snprintf(t, sizeof t, "Standing %d   Arrests %d   Convictions %d", G.reputation, G.arrests, G.convictions);
    cv_text(40, 510, 2, 0x7F93A6FF, t);
    /* settings */
    static const char *NAMES[SET_COUNT] = {"Invert look", "Look speed", "Swipe sensitivity", "Volume", "Voice volume", "Quality", "Rear touchpad"};
    static const char *Q[4] = {"Auto", "Low", "Medium", "High"};
    int vals[SET_COUNT] = {G.set.invert, G.set.look, G.set.gesture, G.set.volume, G.set.voice, G.set.quality, G.set.rear};
    cv_rect(560, 60, 370, 30 + SET_COUNT * 30, 0x0E1620E0);
    cv_text(576, 70, 2, 0xE8B040FF, "SETTINGS");
    for (i = 0; i < SET_COUNT; i++) {
      float y = 100 + i * 30;
      if (i == G.set_sel) cv_rect(566, y - 6, 358, 28, 0x2F6FB0FF);
      cv_text(576, y, 2, 0xFFFFFFFF, NAMES[i]);
      if (i == SET_INVERT || i == SET_REAR) snprintf(t, sizeof t, "%s", vals[i] ? "On" : "Off");
      else if (i == SET_QUALITY) snprintf(t, sizeof t, "%s", Q[vals[i] & 3]);
      else snprintf(t, sizeof t, "< %d >", vals[i]);
      cv_text(910 - cv_text_w(2, t), y, 2, 0xD8E4EEFF, t);
    }
    cv_text(576, 112 + SET_COUNT * 30, 1, 0x7F93A6FF, "D-pad: choose and change");
  } else if (!G.pl.in_car && !G.nb.open && !G.mdt_open && !(G.pl.equip == EQ_PHONE && G.pl.raise > 0.5f)) {
    int can = near_desk() || dist2d(G.pl.p.x, G.pl.p.z, LOCKER_X, LOCKER_Z) < 2.2f || exhibit_target() >= 0 || player_target_ped(2.6f) >= 0 || player_target_car(2.4f, 1) >= 0 || dist2d(G.pl.p.x, G.pl.p.z, G.pc.p.x, G.pc.p.z) < 2.8f;
    if (can) { cv_rect(476, 268, 8, 2, 0xFFFFFFC0); cv_rect(476, 274, 8, 2, 0xFFFFFFC0); cv_rect(476, 268, 2, 8, 0xFFFFFFC0); cv_rect(482, 268, 2, 8, 0xFFFFFFC0); }
    else cv_rect(479, 271, 3, 3, 0xFFFFFF90);
  }
  if (G.flash_t > 0) cv_rect(0, 0, SCREEN_W, SCREEN_H, ((uint32_t)(G.flash_t / 0.15f * 200) & 255) | 0xFFFFFF00);   /* camera flash */
  if (G.status_t > 0) cv_text(12, SCREEN_H - 20, 1, 0xFFFFFF90, G.status);
  if (G.chat_t > 0 && G.mode == MODE_PLAY) {   /* what your partner says */
    char t2[64]; snprintf(t2, sizeof t2, "Partner: %s", G.chat);
    float w = cv_text_w(2, t2);
    cv_rect(480 - w / 2 - 8, 500, w + 16, 26, 0x00000080);
    cv_text(480 - w / 2, 505, 2, 0xF2E7C9FF, t2);
  }
  if (G.show_stats) {   /* hidden developer stats: hold L + R and press START */
    char t[80]; int i, np = 0, nc = 0;
    for (i = 0; i < MAX_PEDS; i++) np += G.peds[i].active;
    for (i = 0; i < MAX_CARS; i++) nc += G.cars[i].active;
    cv_rect(6, 6, 250, 66, 0x000000A0);
    snprintf(t, sizeof t, "FPS %.0f  (%.1f ms)", G.fps, G.fps > 0 ? 1000 / G.fps : 0); cv_text(12, 12, 1, 0x7CFF7CFF, t);
    snprintf(t, sizeof t, "Quality %d  fog %.0f m  detail %.0f m", G.quality, G.fog_end, G.detail_dist); cv_text(12, 24, 1, 0xFFFFFFFF, t);
    snprintf(t, sizeof t, "Chunks %d  vertices %dk", world_live(), world_verts() / 1000); cv_text(12, 36, 1, 0xFFFFFFFF, t);
    snprintf(t, sizeof t, "People %d  cars %d", np, nc); cv_text(12, 48, 1, 0xFFFFFFFF, t);
    snprintf(t, sizeof t, "Pos %.0f %.0f  %s %02d:%02d", G.pl.p.x, G.pl.p.z, env_weather_name(), (int)env_hours(), (int)(env_hours() * 60) % 60); cv_text(12, 60, 1, 0xFFFFFFFF, t);
  }
  glDisable(GL_DEPTH_TEST); glDisable(GL_FOG);
  cv_flush(o, m4_id());
  glEnable(GL_DEPTH_TEST);
}

void ui_touch_end_frame(const Input *in) { touch_was = in->front_n > 0; }
void ui_car_touch(const Input *in) { float u, v; if (touch_tap(in, &tm_mdt, &u, &v)) G.mdt_open = 1; }

/* ===================== callouts ===================== */
static const char *CO_TEXT[CO_TYPES] = {"", "Shoplifting reported. Suspect left on foot", "Assault in progress. Victim injured",
  "Suspicious person reported looking into cars", "Speeding vehicle reported", "Stolen vehicle seen driving", "Possible drunk driver, vehicle weaving",
  "Burglary at a house. Neighbour saw someone", "Domestic dispute, shouting heard", "Traffic accident, two cars", "Missing person reported"};

void callout_offer(void) {
  Callout *co = &G.co;
  int tries, type = 1 + rand() % (CO_TYPES - 1);
  float px = G.pl.p.x, pz = G.pl.p.z;
  for (tries = 0; tries < 60; tries++) {
    int bx = cfloor(px) + rand() % 9 - 4, bz = cfloor(pz) + rand() % 9 - 4;
    if (!world_town(bx, bz)) continue;
    int k = world_kind(bx, bz);
    if (k == K_WATER || k == K_POLICE || k == K_RIVER || k == K_FORTRESS) continue;
    if ((type == CO_BURGLARY && k != K_HOUSES) || (type == CO_DOMESTIC && k != K_HOUSES && k != K_FLATS)) continue;
    if (type == CO_ACCIDENT && !(world_ns(bx, bz) && world_ew(bx, bz) && world_ns(bx, bz - 1) && world_ew(bx - 1, bz))) continue;
    float x = bx * CHUNK + 11, z = bz * CHUNK + 11 + (rand() % 50);
    if (type == CO_BURGLARY) { x = bx * CHUNK + 25; z = bz * CHUNK + 16; }
    if (type == CO_DOMESTIC) { x = bx * CHUNK + 11.5f; z = bz * CHUNK + 29; }
    if (type == CO_ACCIDENT) { x = icx(bx); z = icz(bz); }
    float d = dist2d(x, z, px, pz);
    if (d < 120 || d > 320) continue;
    memset(co, 0, sizeof *co);
    co->state = 1; co->type = type; co->x = x; co->z = z; co->t = 30; co->ped = co->car = co->ped2 = co->car2 = -1;
    snprintf(co->text, sizeof co->text, "%s", CO_TEXT[co->type]);
    snprintf(co->where, sizeof co->where, "%s", world_street_at(x, z));
    radio_say("Dispatch to 31-14: %s, %s. Respond?", co->text, co->where);
    voice_play(V_NEWCALL, 0, 0);
    return;
  }
}

static void exhibit_add(int type, float x, float z, int person) {
  int i;
  for (i = 0; i < MAX_EXHIBITS; i++) if (!G.ex[i].active) {
    G.ex[i].active = 1; G.ex[i].type = type; G.ex[i].x = x; G.ex[i].z = z; G.ex[i].person = person; G.ex[i].yaw = (rand() % 628) / 100.0f;
    return;
  }
}

int exhibit_target(void) {
  int i, best = -1; float bd = 2.0f;
  for (i = 0; i < MAX_EXHIBITS; i++) {
    Exhibit *e = &G.ex[i];
    if (!e->active) continue;
    float dx = e->x - G.pl.p.x, dz = e->z - G.pl.p.z, d = sqrtf(dx * dx + dz * dz);
    if (d < bd && (d < 0.7f || fabsf(wrapa(yaw_to(dx, dz) - G.pl.yaw)) < 0.8f)) { bd = d; best = i; }
  }
  return best;
}

void exhibit_collect(int i) {
  Exhibit *e = &G.ex[i];
  Person *p = &PERS[e->person];
  e->active = 0;
  PERS[e->person].held = 1;
  if (e->type == EXH_CROWBAR) { p->exhibits |= EXH_CROWBAR; p->evid |= p->truth & (1 << CH_BURGLARY); radio_say("Unit 31-14: crowbar bagged as evidence."); }
  if (e->type == EXH_GOODS) { p->exhibits |= EXH_GOODS; p->evid |= p->truth & (1 << CH_THEFT | 1 << CH_BURGLARY); radio_say("Unit 31-14: stolen goods recovered."); }
  if (e->type == EXH_PRINTS) { p->exhibits |= EXH_PRINTS; G.lab_person = e->person; G.lab_t = 45; radio_say("Unit 31-14: prints lifted from the window, sending to the lab."); }
}

void callout_accept(void) {
  Callout *co = &G.co;
  if (co->state != 1) return;
  co->state = 2; co->t = 0;
  voice_play(V_ENROUTE, 0, 0);
  if (co->type >= CO_BURGLARY) {
    /* handled below */
  } else if (co->type <= CO_SUSPICIOUS) {
    int pi = person_new(2);
    Person *p = &PERS[pi];
    p->warrant = -1; p->truth = 0; p->items = 0;
    if (co->type == CO_SHOPLIFT) { p->items = IT_STOLEN; p->truth = 1 << CH_THEFT; }
    if (co->type == CO_ASSAULT) { p->truth = 1 << CH_ASSAULT; if (rand() % 2) { p->items = IT_KNIFE; p->truth |= 1 << CH_KNIFE; } }
    if (co->type == CO_SUSPICIOUS) { int r = rand() % 3; if (r == 0) { p->items = IT_TOOLS | IT_STOLEN; p->truth = 1 << CH_BURGLARY; } else if (r == 1) { p->items = IT_DRUGS; p->truth = 1 << CH_DRUGS; } }
    co->ped = ped_spawn_at(co->x, co->z, pi, 1);
    if (co->ped >= 0) {
      Ped *pd = &G.peds[co->ped];
      if (co->type == CO_ASSAULT) pd->will_flee = rand() % 100 < 65;
      radio_say("Dispatch: suspect wears a %s top. Last seen %s.", SHIRT_NAMES[pd->variant], co->where);
    }
  } else {
    co->car = car_spawn_near(co->x, co->z, 0, 120, 1);
    if (co->car >= 0) {
      Car *c = &G.cars[co->car];
      Person *p = &PERS[c->driver];
      Vehicle *v = &VEH[c->veh];
      if (co->type == CO_SPEEDER) { c->cruise = (60 + rand() % 25) / 3.6f; p->truth |= 1 << CH_SPEEDING; }
      if (co->type == CO_STOLEN) { int owner = person_new(0); person_release(owner); v->owner = owner; v->stolen = 1; p->truth |= 1 << CH_STOLENCAR; }
      if (co->type == CO_DUI) { p->drunk = 1; p->truth |= 1 << CH_DUI; c->weave = 1; }
      v->known = 1;
      radio_say("Dispatch: %s %s, plate %s.", CAR_COLOR_NAMES[v->color], CAR_MODELS[v->model], v->plate);
    }
  }
  if (co->type == CO_BURGLARY) {
    int pi = person_new(2); Person *p = &PERS[pi];
    p->warrant = -1; p->items = IT_TOOLS | IT_STOLEN; p->truth = 1 << CH_BURGLARY;
    co->ped = ped_spawn_at(co->x - 14, co->z + 4, pi, 1);
    if (co->ped >= 0) G.peds[co->ped].will_flee = rand() % 2;
    exhibit_add(EXH_CROWBAR, co->x - 1, co->z - 1.5f, pi);
    exhibit_add(EXH_PRINTS, co->x + 2.5f, co->z - 0.6f, pi);
    if (rand() % 2) exhibit_add(EXH_GOODS, co->x - 6, co->z - 2.5f, pi);
    radio_say("Dispatch: neighbour says a person in a %s top ran from the house.", co->ped >= 0 ? SHIRT_NAMES[G.peds[co->ped].variant] : "dark");
  } else if (co->type == CO_DOMESTIC) {
    int a = person_new(2), v = person_new(0);
    PERS[a].warrant = -1; PERS[a].items = 0; PERS[a].truth = 1 << CH_ASSAULT; if (rand() % 3 == 0) PERS[a].drunk = 1;
    PERS[v].truth = 0; PERS[v].items = 0; PERS[v].warrant = -1;
    co->ped = ped_spawn_at(co->x, co->z - 1.2f, a, 1);
    co->ped2 = ped_spawn_at(co->x, co->z + 1.2f, v, 2);
    if (co->ped >= 0) { G.peds[co->ped].state = PS_IDLE; G.peds[co->ped].will_flee = rand() % 4 == 0; }
    if (co->ped2 >= 0) { G.peds[co->ped2].state = PS_IDLE; G.peds[co->ped2].role = 1; G.peds[co->ped2].will_flee = 0; }
    radio_say("Dispatch: two people arguing outside, %s. Find out who did what.", co->where);
  } else if (co->type == CO_ACCIDENT) {
    int k;
    for (k = 0; k < 2; k++) {
      int c = car_spawn_near(co->x, co->z, 0, 600, 0);
      if (c < 0) continue;
      Car *car = &G.cars[c];
      car->p = v3(co->x + (k ? 1.4f : -1.6f), 0, co->z + (k ? -1.8f : 1.5f));
      car->yaw = k ? 0.4f : PI / 2 + 0.3f;
      car->state = CS_PARKED; car->speed = 0; car->ix = car->iz = 9999; car->phase = 0; car->callout = 1;
      int drv = ped_spawn_at(co->x + (k ? 5.2f : -5.2f), co->z + (k ? 5.2f : -5.2f), car->driver, k ? 2 : 1);
      if (drv >= 0) { G.peds[drv].state = PS_IDLE; G.peds[drv].role = 3; G.peds[drv].will_flee = 0; }
      if (k == 0) { co->car = c; co->ped = drv; if (rand() % 100 < 45) { PERS[car->driver].drunk = 1; PERS[car->driver].truth |= 1 << CH_DUI; } }
      else { co->car2 = c; co->ped2 = drv; }
    }
    radio_say("Dispatch: no injuries reported. Check both drivers, clear the road.");
  } else if (co->type == CO_MISSING) {
    int pi = person_new(0); Person *p = &PERS[pi];
    p->truth = 0; p->items = 0; p->warrant = -1; p->age = 70 + rand() % 15;
    co->ped = ped_spawn_at(co->x + (rand() % 60) - 30, co->z + (rand() % 60) - 30, pi, 1);
    if (co->ped >= 0) {
      G.peds[co->ped].role = 2; G.peds[co->ped].will_flee = 0; G.peds[co->ped].speed = 0.8f;
      radio_say("Dispatch: %s, %d, has dementia, wearing a %s top. Last seen near %s.", person_name(pi), p->age, SHIRT_NAMES[G.peds[co->ped].variant], co->where);
    }
  }
  if (co->ped < 0 && co->car < 0) { co->state = 0; radio_say("Dispatch: disregard, caller hung up."); }
}

void callout_update(float dt) {
  Callout *co = &G.co;
  if (G.lab_t > 0 && (G.lab_t -= dt) <= 0) {   /* fingerprint result */
    Person *p = &PERS[G.lab_person];
    p->evid |= p->truth & (1 << CH_BURGLARY); p->known = 1; p->held = 1;
    int k, around = 0;
    for (k = 0; k < MAX_PEDS; k++) if (G.peds[k].active && G.peds[k].person == G.lab_person) around = 1;
    if (!around && G.pl.custody != G.lab_person && p->warrant < 0 && p->truth) p->warrant = CH_BURGLARY;
    radio_say("Lab: prints match %s, %d. %s", person_name(G.lab_person), p->age, p->warrant >= 0 && !around ? "Now wanted." : "On the MDT.");
  }
  { int k; for (k = 0; k < MAX_EXHIBITS; k++) if (G.ex[k].active && dist2d(G.ex[k].x, G.ex[k].z, G.pl.p.x, G.pl.p.z) > 250) G.ex[k].active = 0; }
  if (co->state == 0) {
    G.callout_timer -= dt;
    if (G.callout_timer <= 0) { callout_offer(); G.callout_timer = 90 + rand() % 60; }
    return;
  }
  if (co->state == 1) { co->t -= dt; if (co->t <= 0) { co->state = 0; radio_say("Dispatch: other unit taking the call."); G.callout_timer = 60; } return; }
  co->t += dt;
  float px = G.pl.in_car ? G.pc.p.x : G.pl.p.x, pz = G.pl.in_car ? G.pc.p.z : G.pl.p.z;
  if (co->ped >= 0 && G.peds[co->ped].active) {   /* follow the suspect's area loosely */
    Ped *pd = &G.peds[co->ped];
    if (co->state == 2 && dist2d(px, pz, pd->p.x, pd->p.z) < 30) {
      co->state = 3;
      Person *p = &PERS[pd->person];
      if (co->type == CO_SHOPLIFT || co->type == CO_ASSAULT) {   /* a witness points them out: that statement is evidence */
        p->evid |= p->truth & (1 << CH_THEFT | 1 << CH_ASSAULT);
        radio_say("Caller: that's them, in the %s top!", SHIRT_NAMES[pd->variant]);
      } else if (co->type == CO_SUSPICIOUS) radio_say("Caller: the person in %s. Not sure what they were doing.", SHIRT_NAMES[pd->variant]);
    }
    if (co->state == 2 && co->type != CO_BURGLARY && co->type != CO_DOMESTIC) { co->x = pd->p.x + sinf(co->t * 0.05f) * 15; co->z = pd->p.z + cosf(co->t * 0.05f) * 15; }
  } else if (co->car >= 0 && G.cars[co->car].active) {
    Car *c = &G.cars[co->car];
    co->x = c->p.x; co->z = c->p.z;
    if (co->state == 2 && dist2d(px, pz, c->p.x, c->p.z) < 40) co->state = 3;
  }
}
