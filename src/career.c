/* Career, ride-along partner and the police dog.
   - Experience comes from good police work (convictions count most, complaints cost) and gives
     ranks. Higher ranks unlock other cars at the start of a shift: unmarked car, van, dog unit.
   - The partner rides in the passenger seat, gets out with you, chases runners and talks a bit.
   - The dog unit brings a dog that can sniff people for drugs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static const int RANK_XP[5] = {0, 60, 150, 300, 500};
static const char *RANKS[5] = {"Politibetjent 1", "Politibetjent 2", "Politibetjent 3", "Politioverbetjent", "Politiforstebetjent"};

int career_xp(void) { int x = G.convictions * 10 + G.fines * 3 + G.arrests * 2 + G.reputation - G.complaints * 5; return x < 0 ? 0 : x; }
int career_rank(void) { int r = 0, x = career_xp(); while (r < 4 && x >= RANK_XP[r + 1]) r++; return r; }
const char *rank_name(int r) { return RANKS[r < 0 ? 0 : r > 4 ? 4 : r]; }
int car_unlocked(int type) { return type == 0 || career_rank() >= type; }   /* unmarked at rank 1, van at 2, dog unit at 3 */

void partner_say(const char *s) { snprintf(G.chat, sizeof G.chat, "%s", s); G.chat_t = 4.0f; }

static const char *CHAT[8] = {"Quiet one tonight.", "Fancy a waffle at the station later?", "Watch the speed on Storgata.",
  "My first shift was a stolen bike. Glamorous.", "Fredriksten looks good from here.", "Radio's quiet. Too quiet.",
  "Remember to ask for ID first.", "If they run, I've got your back."};

void partner_update(float dt) {
  float fx = fwdx(G.pc.yaw), fz = fwdz(G.pc.yaw);
  if (G.chat_t > 0) G.chat_t -= dt;
  if (!G.partner_on) {
    if (G.partner_ped >= 0 && G.peds[G.partner_ped].active && G.peds[G.partner_ped].partner) G.peds[G.partner_ped].active = 0;
    G.partner_ped = -1; G.partner_in_car = 0;
    return;
  }
  Ped *pd = G.partner_ped >= 0 ? &G.peds[G.partner_ped] : NULL;
  if (pd && (!pd->active || !pd->partner)) { pd = NULL; G.partner_ped = -1; }
  if (G.pl.in_car) {
    if (!pd) { G.partner_in_car = 1; }
    else if (dist2d(pd->p.x, pd->p.z, G.pc.p.x, G.pc.p.z) < 3.5f || dist2d(pd->p.x, pd->p.z, G.pc.p.x, G.pc.p.z) > 60) {
      pd->active = 0; G.partner_ped = -1; G.partner_in_car = 1;   /* gets in */
    }
    static float chat_wait = 40;
    if (G.partner_in_car && (chat_wait -= dt) <= 0) { partner_say(CHAT[rand() % 8]); chat_wait = 70 + rand() % 60; }
  } else if (!pd) {   /* out of the passenger door (or join you at the station) */
    float x = G.partner_in_car ? G.pc.p.x - fz * 1.7f : G.pl.p.x + 1.2f, z = G.partner_in_car ? G.pc.p.z + fx * 1.7f : G.pl.p.z + 1.2f;
    int k = ped_spawn_at(x, z, person_new(0), 0);
    if (k >= 0) {
      Ped *o = &G.peds[k];
      o->officer = 1; o->partner = 1; o->unit = -1; o->state = PS_OFFICER; o->will_flee = 0; PERS[o->person].held = 1;
      G.partner_ped = k;
    }
    G.partner_in_car = 0;
  }
}

/* dog unit: the dog walks at your side when you're out of the car */
void dog_update(float dt) {
  G.dog_on = G.car_type == 3 && !G.pl.in_car;
  if (!G.dog_on) { G.dog_p = G.pc.p; return; }
  float tx = G.pl.p.x + fwdz(G.pl.yaw) * -0.9f - fwdx(G.pl.yaw) * 0.6f, tz = G.pl.p.z - fwdx(G.pl.yaw) * -0.9f - fwdz(G.pl.yaw) * 0.6f;
  float dx = tx - G.dog_p.x, dz = tz - G.dog_p.z, d = sqrtf(dx * dx + dz * dz);
  if (d > 25) { G.dog_p = v3(tx, 0, tz); return; }
  if (d > 0.3f) {
    float sp = fminf(d * 2.5f, 7.0f) * dt;
    G.dog_p.x += dx / d * sp; G.dog_p.z += dz / d * sp;
    G.dog_yaw = yaw_to(dx, dz); G.dog_anim += sp * 8;
  }
  world_collide(&G.dog_p.x, &G.dog_p.z, 0.3f, 0.1f);
}

void career_draw(M4 view) {
  glMatrixMode(GL_MODELVIEW);
  if (G.dog_on) {
    M4 m = m4_mul(view, m4_mul(m4_trans(G.dog_p.x, fabsf(sinf(G.dog_anim)) * 0.04f, G.dog_p.z), m4_roty(G.dog_yaw)));
    glLoadMatrixf(m.m); model_draw(&M_DOG);
  }
  if (G.partner_on && G.partner_in_car) {   /* sitting in the passenger seat */
    M4 car = m4_mul(view, m4_mul(m4_trans(G.pc.p.x, 0, G.pc.p.z), m4_roty(G.pc.yaw)));
    M4 m = m4_mul(car, m4_trans(0.43f, -0.08f, 0.52f));
    float rot[5] = {0, 1.45f, 1.45f, 0.5f, 0.5f}, piv[5] = {0, 0.86f, 0.86f, 1.42f, 1.42f};
    int k;
    for (k = 0; k < 5; k++) {
      M4 pm = k ? m4_mul(m, m4_mul(m4_trans(0, piv[k], 0), m4_mul(m4_rotx(rot[k]), m4_trans(0, -piv[k], 0)))) : m;
      glLoadMatrixf(pm.m); model_draw(&OFFICER_PARTS.part[k]);
    }
  }
}

/* ---------- first shift: your partner shows you the ropes, in the world ---------- */
static const char *TUT[9] = {"", "Morning! Walk out to the car with the left stick.", "Tap the back of the Vita to sprint. Tap again to stop.",
  "Get in with Triangle, I'll take the passenger seat.", "Circle for the blue lights, tap the back for the siren.",
  "Good. Lights off, then SELECT to use the laptop.", "That's the MDT. L and R change page. Circle to sit back.",
  "Swipe up on the back for the radio. Tell dispatch we're ready.", "There's our call! Accept it on the radio. Let's go."};

void tutorial_update(float dt) {
  int s = G.tut_step;
  if (s <= 0) return;
  G.tut_t -= dt;
  int next = 0;
  switch (s) {
  case 1: next = dist2d(G.pl.p.x, G.pl.p.z, G.pc.p.x, G.pc.p.z) < 14 || !in_station(G.pl.p.x, G.pl.p.z); break;
  case 2: next = G.pl.sprint || G.last_gesture == G_TAP || G.pl.in_car; break;
  case 3: next = G.pl.in_car; break;
  case 4: next = G.pc.lights && G.pc.siren; break;
  case 5: next = G.mdt_open; break;
  case 6: next = !G.mdt_open; break;
  case 7: next = G.co.state >= 1; if (G.rmenu_open == 0 && G.co.state == 0 && G.callout_timer > 20) G.callout_timer = 20; break;
  case 8: next = G.co.state >= 2 || G.co.state == 0; break;
  }
  if (next) { G.tut_step = s + 1 > 8 ? 0 : s + 1; G.tut_t = 0; if (!G.tut_step) partner_say("You're a natural. I'll stay quiet now."); return; }
  if (G.tut_t <= 0) { partner_say(TUT[s]); G.tut_t = 7; }
}

/* ---------- police helicopter: follows a runner or a fleeing car, searchlight at night ---------- */
void heli_call(void) {
  if (G.heli_t > 0) { radio_say("Helicopter: already overhead."); return; }
  if (G.heli_cool > 0) { radio_say("Dispatch: helicopter is refuelling. Try later."); return; }
  float px = G.pl.in_car ? G.pc.p.x : G.pl.p.x, pz = G.pl.in_car ? G.pc.p.z : G.pl.p.z;
  G.heli_t = 120; G.heli_p = v3(px + 350, 70, pz - 250); G.heli_kind = 0; G.heli_idx = -1;
  radio_say("Dispatch: helicopter Politi 01 is on the way.");
}

void heli_update(float dt) {
  int k;
  if (G.heli_cool > 0) G.heli_cool -= dt;
  if (G.heli_t <= 0) { audio_set_heli(0); return; }
  G.heli_t -= dt;
  if (G.heli_t <= 0) { radio_say("Helicopter: low on fuel, leaving."); G.heli_cool = 240; return; }
  /* pick something to follow: a pursuit, someone running or hiding, else circle the officer */
  float tx = G.pl.in_car ? G.pc.p.x : G.pl.p.x, tz = G.pl.in_car ? G.pc.p.z : G.pl.p.z;
  int kind = 0, idx = -1, c = pursuit_car();
  if (c >= 0) { kind = 2; idx = c; tx = G.cars[c].p.x; tz = G.cars[c].p.z; }
  else for (k = 0; k < MAX_PEDS; k++) if (G.peds[k].active && (G.peds[k].state == PS_FLEE || G.peds[k].state == PS_HIDE)) { kind = 1; idx = k; tx = G.peds[k].p.x; tz = G.peds[k].p.z; break; }
  if (kind && (kind != G.heli_kind || idx != G.heli_idx)) {
    radio_say(kind == 2 ? "Helicopter: we have the vehicle, heading %s." : "Helicopter: suspect seen on %s.", world_street_at(tx, tz));
    if (kind == 1 && G.peds[idx].state == PS_HIDE) G.peds[idx].timer = 20;   /* spotted: they bolt again soon */
  }
  G.heli_kind = kind; G.heli_idx = idx;
  float orbit = G.time * 0.25f;
  tx += cosf(orbit) * 40; tz += sinf(orbit) * 40;
  float dx = tx - G.heli_p.x, dz = tz - G.heli_p.z, d = sqrtf(dx * dx + dz * dz);
  if (d > 0.5f) { float sp = fminf(d, 45.0f * dt); G.heli_p.x += dx / d * sp; G.heli_p.z += dz / d * sp; }
  float hear = clampf(1.0f - dist2d(G.heli_p.x, G.heli_p.z, G.eye.x, G.eye.z) / 400.0f, 0, 1);
  audio_set_heli(hear);
}

void heli_draw(M4 view) {
  if (G.heli_t <= 0) return;
  float yaw = yaw_to(G.heli_p.x - G.eye.x, G.heli_p.z - G.eye.z) + PI / 2;
  M4 m = m4_mul(view, m4_mul(m4_trans(G.heli_p.x, G.heli_p.y, G.heli_p.z), m4_mul(m4_roty(yaw), m4_rotx(0.12f))));
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(m.m); model_draw(&M_HELI);
  M4 r = m4_mul(m, m4_roty(G.time * 25));
  glLoadMatrixf(r.m); model_draw(&M_ROTOR);
}

/* ---------- phone camera: photos of evidence, suspects and plates count as exhibits ---------- */
void take_photo(void) {
  int k, got = 0;
  V3 eye = v3(G.pl.p.x, 1.6f, G.pl.p.z), f = v3(fwdx(G.pl.yaw) * cosf(G.pl.pitch), sinf(G.pl.pitch), fwdz(G.pl.yaw) * cosf(G.pl.pitch));
  G.flash_t = 0.15f; G.photos++;
  audio_chirp();
  for (k = 0; k < MAX_EXHIBITS; k++) {
    Exhibit *e = &G.ex[k];
    V3 d = vsub(v3(e->x, 0.1f, e->z), eye); float l = vlen(d);
    if (!e->active || e->photo || l > 12 || vdot(d, f) / l < 0.93f) continue;
    Person *p = &PERS[e->person];
    e->photo = 1; p->exhibits |= EXH_PHOTO; p->held = 1;
    if (e->type == EXH_CROWBAR) p->evid |= p->truth & (1 << CH_BURGLARY);
    if (e->type == EXH_GOODS) p->evid |= p->truth & (1 << CH_THEFT | 1 << CH_BURGLARY);
    got = 1;
  }
  for (k = 0; k < MAX_PEDS && !got; k++) {
    Ped *pd = &G.peds[k];
    V3 d = vsub(v3(pd->p.x, 1.2f, pd->p.z), eye); float l = vlen(d);
    if (!pd->active || pd->officer || l > 25 || vdot(d, f) / l < 0.95f) continue;
    Person *p = &PERS[pd->person];
    p->exhibits |= EXH_PHOTO;
    if (pd->callout && G.co.state >= 2) { p->known = 1; p->held = 1; radio_say("Unit 31-14: photo of the suspect sent to the MDT."); }
    got = 1;
  }
  for (k = 0; k < MAX_CARS && !got; k++) {
    Car *c = &G.cars[k];
    V3 d = vsub(v3(c->p.x, 0.7f, c->p.z), eye); float l = vlen(d);
    if (!c->active || IS_SERVICE(c) || l > 30 || vdot(d, f) / l < 0.96f) continue;
    VEH[c->veh].known = 1; got = 1;
  }
}

/* ---------- the working week: end the shift at the lockers, get paid, come back next morning ---------- */
void end_shift(void) {
  int r = career_rank(), conv = G.convictions - G.shift_start_conv, fines = G.fines - G.shift_start_fines, k;
  int pay = 2200 + r * 350 + conv * 150 + fines * 40;
  G.money += pay;
  int off = (G.day % 7 == 5) ? 2 : 0;                     /* five days on, two off */
  float h = env_hours(), to8 = (h < 8 ? 8 - h : 32 - h) + off * 24;
  G.time += to8 * 3600.0f / 12.0f;
  G.day += 1 + off;
  G.shift_start_conv = G.convictions; G.shift_start_fines = G.fines;
  for (k = 0; k < MAX_PEDS; k++) if (G.peds[k].active && !G.peds[k].partner) { person_release(G.peds[k].person); G.peds[k].active = 0; }
  for (k = 0; k < MAX_CARS; k++) G.cars[k].active = 0;
  for (k = 0; k < MAX_EXHIBITS; k++) G.ex[k].active = 0;
  G.co.state = 0; G.callout_timer = 40; G.spike.active = 0; G.heli_t = 0; G.ticket.active = 0;
  G.pc.p = v3(45.75f, 0, 22.0f); G.pc.yaw = 0; G.pc.damage = 0; G.pc.lights = G.pc.siren = 0; G.pc.speed = 0;
  G.pl.p = v3(LOCKER_X, 0, LOCKER_Z - 2.2f); G.pl.in_car = 0;
  G.nb.open = 0; G.day_t = 3.0f;
  snprintf(G.status, sizeof G.status, "Paid %d kr. %sDay %d, 08:00.", pay, off ? "Two days off. " : "", G.day);
  G.status_t = 6;
  records_save(G.data_dir);
}
