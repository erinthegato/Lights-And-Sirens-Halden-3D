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
