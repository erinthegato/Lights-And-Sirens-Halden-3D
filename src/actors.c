/* Pedestrians and traffic. Both only exist near the player and are recycled as you move, so the
   whole town feels alive with a fixed, small number of actors (cheap on the Vita). */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static float frand(void) { return (rand() & 0xFFFF) / 65536.0f; }
static void service_leave(int idx);
static float spawn_t;

void actors_init(void) {
  memset(G.peds, 0, sizeof G.peds);
  memset(G.cars, 0, sizeof G.cars);
}

/* ---------------- pedestrians ---------------- */
static const float CORNER[4][2] = {{11, 11}, {65, 11}, {65, 65}, {11, 65}};

static void corner_pos(const Ped *pd, int c, float *x, float *z) {
  float sx = (c == 0 || c == 3) ? -pd->side : pd->side, sz = (c < 2) ? -pd->side : pd->side;
  *x = pd->bx * CHUNK + CORNER[c][0] + sx;
  *z = pd->bz * CHUNK + CORNER[c][1] + sz;
}

static int lot_kind(int k) { return k == K_HOUSES || k == K_FLATS || k == K_SHOPS || k == K_PARK || k == K_POLICE || k == K_CHURCH; }

static int ped_slot(void) { int i; for (i = 0; i < MAX_PEDS; i++) if (!G.peds[i].active) return i; return -1; }

static void ped_setup(Ped *pd, int person, int callout) {
  memset(pd, 0, sizeof *pd);
  pd->active = 1; pd->person = person; pd->callout = callout;
  pd->variant = rand() % PED_VARIANTS;
  pd->speed = 1.15f + frand() * 0.4f;
  pd->side = frand() * 0.6f - 0.3f;
  pd->dir = (rand() & 1) ? 1 : 3;
  Person *p = &PERS[person];
  pd->will_flee = (p->warrant >= 0 && rand() % 100 < 45) || ((p->truth & (1 << CH_BURGLARY | 1 << CH_ASSAULT)) && rand() % 100 < 35);
}

static int ped_spawn_loiter(float px, float pz) {
  int tries, i = ped_slot();
  if (i < 0) return -1;
  for (tries = 0; tries < 10; tries++) {
    int bx = cfloor(px) + rand() % 5 - 2, bz = cfloor(pz) + rand() % 5 - 2, k = world_kind(bx, bz);
    if (!world_town(bx, bz) || (k != K_SHOPS && k != K_PARK)) continue;
    float x, z; int sit = 0;
    if (k == K_SHOPS) { x = bx * CHUNK + 16 + frand() * 44; z = bz * CHUNK + 11.2f + frand() * 0.6f; }
    else { int b = rand() % 2; x = bx * CHUNK + (b ? 34.25f : 41.75f); z = bz * CHUNK + (b ? 35.6f : 40.4f); sit = 1; }
    if (dist2d(x, z, px, pz) < 25) continue;
    Ped *pd = &G.peds[i];
    ped_setup(pd, person_new(0), 0);
    pd->p = v3(x, 0.15f, z); pd->state = PS_IDLE; pd->sit = sit; pd->bx = bx; pd->bz = bz;
    pd->yaw = k == K_SHOPS ? PI : (rand() % 2 ? 0 : PI);
    if (k == K_SHOPS) pd->yaw = 0;   /* looking into the shop window */
    return i;
  }
  return -1;
}

static int ped_spawn_walking(float px, float pz) {
  int tries, i = ped_slot();
  if (i < 0) return -1;
  if (rand() % 100 < 30) return ped_spawn_loiter(px, pz);
  for (tries = 0; tries < 12; tries++) {
    int bx = cfloor(px) + rand() % 5 - 2, bz = cfloor(pz) + rand() % 5 - 2;
    if (!world_town(bx, bz) || !lot_kind(world_kind(bx, bz))) continue;
    Ped *pd = &G.peds[i];
    ped_setup(pd, person_new(0), 0);
    pd->bx = bx; pd->bz = bz;
    int c = rand() % 4; float t = frand(), ax, az, bxx, bzz;
    corner_pos(pd, c, &ax, &az); corner_pos(pd, (c + 1) % 4, &bxx, &bzz);
    pd->p = v3(ax + (bxx - ax) * t, 0.15f, az + (bzz - az) * t);
    pd->corner = pd->dir == 1 ? (c + 1) % 4 : c;
    if (dist2d(pd->p.x, pd->p.z, px, pz) < 30) { person_release(pd->person); pd->active = 0; continue; }
    return i;
  }
  return -1;
}

int ped_spawn_at(float x, float z, int person, int callout) {
  int i = ped_slot();
  if (i < 0) {   /* make room: drop the farthest ordinary pedestrian */
    float bd = -1; int k;
    for (k = 0; k < MAX_PEDS; k++) {
      Ped *q = &G.peds[k];
      if (q->officer || q->callout || q->state == PS_ESCORT || q->state == PS_CUFFED || q->state == PS_STOPPED) continue;
      float d = dist2d(q->p.x, q->p.z, G.pl.p.x, G.pl.p.z);
      if (d > bd) { bd = d; i = k; }
    }
    if (i < 0) return -1;
    person_release(G.peds[i].person);
  }
  Ped *pd = &G.peds[i];
  ped_setup(pd, person, callout);
  pd->bx = cfloor(x - 11); pd->bz = cfloor(z - 11);
  pd->p = v3(x, 0.15f, z);
  pd->corner = 0;
  return i;
}

void ped_turn_to_player(Ped *pd) { pd->yaw = yaw_to(G.pl.p.x - pd->p.x, G.pl.p.z - pd->p.z); }

static void ped_move(Ped *pd, float tx, float tz, float spd, float dt) {
  float dx = tx - pd->p.x, dz = tz - pd->p.z, d = sqrtf(dx * dx + dz * dz);
  if (d < 0.01f) return;
  float s = spd * dt; if (s > d) s = d;
  pd->p.x += dx / d * s; pd->p.z += dz / d * s;
  pd->anim += s * 2.6f; pd->moving = fminf(1, spd / 4.0f + 0.35f);
  float want = yaw_to(dx, dz);
  pd->yaw += wrapa(want - pd->yaw) * clampf(dt * 8, 0, 1);
}

void ped_start_flee(Ped *pd) {
  /* the nearest street corner that is away from the officer */
  int ix = (int)floorf((pd->p.x - 6) / CHUNK + 0.5f), iz = (int)floorf((pd->p.z - 6) / CHUNK + 0.5f), k;
  float best = -1e9f; int bx = ix, bz = iz;
  for (k = 0; k < 4; k++) {
    int nx = ix + (k & 1), nz = iz + (k >> 1);
    float sc = dist2d(icx(nx), icz(nz), G.pl.p.x, G.pl.p.z) - dist2d(icx(nx), icz(nz), pd->p.x, pd->p.z) * 0.8f;
    if (sc > best) { best = sc; bx = nx; bz = nz; }
  }
  pd->fx = bx; pd->fz = bz; pd->fdir = 0;
  if (pd->side < 0.3f && pd->side > -0.3f) pd->side = pd->side < 0 ? -0.6f : 0.6f;
}

void ped_knock(int i, float from_x, float from_z) {
  Ped *pd = &G.peds[i];
  if (pd->state == PS_DOWN || pd->state == PS_CUFFED || pd->state == PS_ESCORT) return;
  pd->before_down = pd->state;
  pd->state = PS_DOWN; pd->timer = 0;
  pd->yaw = yaw_to(from_x - pd->p.x, from_z - pd->p.z);
  if (G.pl.escort == i) G.pl.escort = -1;
  if (G.nb.open && G.nb.kind == 0 && G.nb.target == i) G.nb.open = 0;
}

static void ped_update(Ped *pd, int idx, float dt) {
  float pdist = dist2d(pd->p.x, pd->p.z, G.pl.p.x, G.pl.p.z);
  Person *p = &PERS[pd->person];
  pd->timer += dt;
  pd->moving = approach(pd->moving, 0, dt * 3);
  switch (pd->state) {
  case PS_WALK: {
    float tx, tz;
    corner_pos(pd, pd->corner, &tx, &tz);
    if (dist2d(pd->p.x, pd->p.z, tx, tz) < 0.4f) pd->corner = (pd->corner + (pd->dir == 1 ? 1 : 3)) % 4;
    if (!G.pl.in_car && pdist < 0.9f) break;      /* let the officer pass */
    ped_move(pd, tx, tz, pd->speed, dt);
    break;
  }
  case PS_STOPPED:
    ped_turn_to_player(pd);
    if (pd->will_flee && pd->timer > 1.3f && (p->known || pd->timer > 3.0f)) {
      pd->state = PS_FLEE; pd->timer = 0;
      p->truth |= 1 << CH_FLEEING; p->evid |= 1 << CH_FLEEING;
      if (G.nb.open && G.nb.kind == 0 && G.nb.target == idx) G.nb.open = 0;
      radio_say("Suspect fleeing on foot from %s!", world_street_at(pd->p.x, pd->p.z));
      voice_play(C_GETAWAY, pd->p.x, pd->p.z);
      voice_play(V_FOOT, 0, 0);
      ped_start_flee(pd);
    }
    if (pdist > 14) { pd->state = PS_WALK; pd->timer = 0; }
    break;
  case PS_FLEE: {
    /* run along the streets from corner to corner, always picking the way that leads away */
    float tx = icx(pd->fx) + pd->side * 6, tz = icz(pd->fz) + pd->side * 6;
    if (dist2d(pd->p.x, pd->p.z, tx, tz) < 2.5f) {
      int k, best = -1; float bs = -1e9f;
      for (k = 0; k < 4; k++) {
        if (!world_exit(pd->fx, pd->fz, k)) continue;
        if (k == (pd->fdir + 2) % 4) continue;   /* not straight back */
        float nx = icx(pd->fx + DIRX[k]), nz = icz(pd->fz + DIRZ[k]);
        float sc = dist2d(nx, nz, G.pl.p.x, G.pl.p.z) + frand() * 25;
        if (pdist > 45 && frand() < 0.15f) sc = -sc;   /* now and then they double back to shake you off */
        if (sc > bs) { bs = sc; best = k; }
      }
      if (best < 0) best = (pd->fdir + 2) % 4;    /* dead end: turn round */
      pd->fdir = best; pd->fx += DIRX[best]; pd->fz += DIRZ[best];
      tx = icx(pd->fx); tz = icz(pd->fz);
    }
    float spd = pd->timer < 14 ? 5.0f : 3.6f;    /* suspects get tired too */
    ped_move(pd, tx, tz, spd, dt);
    world_collide(&pd->p.x, &pd->p.z, 0.35f, 0.1f);
    if (pdist < 3.0f) pd->close_t += dt; else pd->close_t = fmaxf(0, pd->close_t - dt);
    if (pd->close_t > 2.5f || pd->timer > 35) {   /* cornered or worn out: hands up */
      pd->state = PS_SURRENDER; pd->timer = 0; ped_turn_to_player(pd);
      radio_say("Unit 31-14: suspect has given up on %s.", world_street_at(pd->p.x, pd->p.z));
      break;
    }
    if (pdist > 32 && pd->timer > 8 && frand() < dt * 0.15f) { pd->state = PS_HIDE; pd->timer = 0; break; }   /* duck out of sight */
    if (pdist > 130 && pd->timer > 20 && G.heli_t <= 0) {
      radio_say("Lost the suspect. They got away.");
      if (pd->callout && G.co.state) G.co.state = 0;
      p->held = 0; person_release(pd->person); pd->active = 0;
    }
    break;
  }
  case PS_OFFICER: {
    int k, t = -1; float bd = 45;
    if (pd->unit >= 0 || pd->partner) for (k = 0; k < MAX_PEDS; k++) {
      Ped *q = &G.peds[k];
      if (!q->active || (q->state != PS_FLEE && q->state != PS_HIDE && q->state != PS_SURRENDER)) continue;
      float d = dist2d(q->p.x, q->p.z, pd->p.x, pd->p.z);
      if (d < bd) { bd = d; t = k; }
    }
    if (t >= 0) {   /* chase and detain */
      Ped *q = &G.peds[t];
      ped_move(pd, q->p.x, q->p.z, 5.8f, dt);
      world_collide(&pd->p.x, &pd->p.z, 0.35f, 0.1f);
      if (bd < 1.3f) {
        q->state = PS_CUFFED; q->timer = 0; PERS[q->person].held = 1;
        if (G.pl.escort < 0) G.pl.escort = t; else q->hold = 1;
        if (pd->partner) partner_say("Got them! They're all yours.");
        else radio_say("Backup 31-22: suspect detained on %s.", world_street_at(q->p.x, q->p.z));
      }
    } else if (pd->unit < 0 && !pd->partner) {   /* stood down: back to the car and away */
      int u = -1 - pd->unit;
      Car *c = &G.cars[u];
      ped_move(pd, c->p.x, c->p.z, 2.2f, dt);
      if (!c->active || dist2d(pd->p.x, pd->p.z, c->p.x, c->p.z) < 1.6f) {
        PERS[pd->person].held = 0; person_release(pd->person); pd->active = 0;
        if (c->active) service_leave(u);
      }
    } else {        /* stay near the officer */
      float tx = G.pl.p.x + fwdz(G.pl.yaw) * 2.2f - fwdx(G.pl.yaw) * 1.5f, tz = G.pl.p.z - fwdx(G.pl.yaw) * 2.2f - fwdz(G.pl.yaw) * 1.5f;
      if (G.pl.in_car) { if (pd->partner) { tx = G.pc.p.x - fwdz(G.pc.yaw) * 1.7f; tz = G.pc.p.z + fwdx(G.pc.yaw) * 1.7f; } else { tx = G.cars[pd->unit].p.x + 2; tz = G.cars[pd->unit].p.z; } }
      float d = dist2d(pd->p.x, pd->p.z, tx, tz);
      if (d > 1.0f) ped_move(pd, tx, tz, d > 8 ? 4.5f : 1.6f, dt); else ped_turn_to_player(pd);
      world_collide(&pd->p.x, &pd->p.z, 0.35f, 0.1f);
      if (!pd->partner && dist2d(pd->p.x, pd->p.z, G.pl.p.x, G.pl.p.z) > 150) { pd->unit = -1 - pd->unit; }
    }
    break;
  }
  case PS_HIDE:   /* crouched behind something; runs again if you get close */
    if (pdist < 12 || pd->timer > 25) { pd->state = PS_FLEE; pd->timer = 6; ped_start_flee(pd); }
    break;
  case PS_SURRENDER:
    ped_turn_to_player(pd);
    break;
  case PS_DOWN:
    if (pd->timer > 4.0f) { pd->state = pd->before_down == PS_FLEE ? PS_FLEE : PS_WALK; pd->timer = 0; if (pd->state == PS_FLEE) ped_start_flee(pd); }
    break;
  case PS_CUFFED:
    if (pd->timer > 1.4f && !pd->hold) { pd->state = PS_ESCORT; pd->timer = 0; }
    break;
  case PS_ESCORT: {
    float tx = G.pl.p.x - fwdx(G.pl.yaw) * 1.1f + fwdz(G.pl.yaw) * 0.4f, tz = G.pl.p.z - fwdz(G.pl.yaw) * 1.1f - fwdx(G.pl.yaw) * 0.4f;
    float d = dist2d(pd->p.x, pd->p.z, tx, tz);
    if (d > 0.15f) ped_move(pd, tx, tz, d > 4 ? 6.0f : 3.0f, dt);
    pd->yaw = G.pl.yaw;
    world_collide(&pd->p.x, &pd->p.z, 0.3f, 0.1f);
    break;
  }
  case PS_IDLE:
    if (pdist < 6 && !pd->sit) ped_turn_to_player(pd);
    if (pd->sit && pd->timer > 60 + (pd->person % 40)) { pd->sit = 0; pd->state = PS_WALK; pd->timer = 0; }   /* gets up and walks on */
    break;
  }
  pd->p.y = 0.15f;
}

/* ---------------- traffic ---------------- */
static float lane_x(int d) { return DIRX[(d + 1) % 4] * 2.0f; }
static float lane_z(int d) { return DIRZ[(d + 1) % 4] * 2.0f; }
static int road_limit(int ix, int iz) { return world_town(ix, iz) ? 50 : 80; }

static float kerb(const Car *c) { return c->kind == SV_BIKE ? 1.75f : 1.0f; }
static void car_set_target(Car *c) {
  if (c->phase == 0) { c->tx = icx(c->ix) - DIRX[c->d] * 7 + lane_x(c->d) * kerb(c); c->tz = icz(c->iz) - DIRZ[c->d] * 7 + lane_z(c->d) * kerb(c); }
  else { c->tx = icx(c->ix) + DIRX[c->nd] * 7 + lane_x(c->nd) * kerb(c); c->tz = icz(c->iz) + DIRZ[c->nd] * 7 + lane_z(c->nd) * kerb(c); }
}

static int car_slot(void) { int i; for (i = 0; i < MAX_CARS; i++) if (!G.cars[i].active) return i; return -1; }

int car_spawn_near(float x, float z, float mind, float maxd, int callout) {
  int i = car_slot(), tries;
  if (i < 0) return -1;
  for (tries = 0; tries < 30; tries++) {
    int ix = cfloor(x) + rand() % 7 - 3, iz = cfloor(z) + rand() % 7 - 3, d = rand() % 4;
    if (!world_exit(ix, iz, d)) continue;
    float t = 12 + frand() * 40;
    float px = icx(ix) + DIRX[d] * t + lane_x(d), pz = icz(iz) + DIRZ[d] * t + lane_z(d);
    float dd = dist2d(px, pz, x, z);
    if (dd < mind || dd > maxd) continue;
    int k, close = 0;
    for (k = 0; k < MAX_CARS; k++) if (G.cars[k].active && dist2d(G.cars[k].p.x, G.cars[k].p.z, px, pz) < 10) close = 1;
    if (dist2d(G.pc.p.x, G.pc.p.z, px, pz) < 10) close = 1;
    if (close) continue;
    Car *c = &G.cars[i];
    memset(c, 0, sizeof *c);
    c->active = 1; c->callout = callout; c->state = CS_DRIVE;
    c->d = d; c->ix = ix + DIRX[d]; c->iz = iz + DIRZ[d]; c->phase = 0;
    c->p = v3(px, 0, pz); c->yaw = yaw_to((float)DIRX[d], (float)DIRZ[d]);
    c->color = rand() % CAR_COLORS;
    c->driver = person_new(1);
    int lim = road_limit(ix, iz);
    c->cruise = lim / 3.6f * (0.88f + frand() * 0.12f);
    if (rand() % 100 < 22) { c->cruise = (lim + 12 + rand() % 22) / 3.6f; PERS[c->driver].truth |= 1 << CH_SPEEDING; }
    c->speed = c->cruise * 0.8f;
    c->veh = vehicle_new(c->driver, c->color, rand() % 5);
    if (rand() % 100 < 3) {   /* stolen: the registered owner is someone else */
      int owner = person_new(0); person_release(owner);
      VEH[c->veh].owner = owner; VEH[c->veh].stolen = 1;
      PERS[c->driver].truth |= 1 << CH_STOLENCAR;
    }
    if (PERS[c->driver].drunk) c->weave = 1;
    car_set_target(c);
    return i;
  }
  return -1;
}

void car_resume(int i) {
  Car *c = &G.cars[i];
  if (!c->active) return;
  c->state = CS_DRIVE; c->pull_t = -6;   /* a few seconds before it can be stopped again */
  car_set_target(c);
}

const char *SHIRT_NAMES[PED_VARIANTS] = {"blue", "red", "green", "white", "purple", "orange", "black", "light blue"};

static void car_free(Car *c) {
  VEH[c->veh].in_use = 0;
  if (!PERS[c->driver].held) person_release(c->driver);
  c->active = 0;
}

static int car_flees(const Car *c) {
  const Person *p = &PERS[c->driver];
  int serious = p->warrant >= 0 || (p->truth & (1 << CH_STOLENCAR | 1 << CH_DUI | 1 << CH_NOLICENCE));
  return serious && rand() % 100 < 35;
}

/* someone else has the junction: a car already crossing it, a car coming from our right
   (in Norway you give way to traffic from the right) or the patrol car standing in it */
static int junction_busy(const Car *c, int idx) {
  int k;
  float jx = icx(c->ix), jz = icz(c->iz);
  for (k = 0; k < MAX_CARS; k++) {
    const Car *o = &G.cars[k];
    if (k == idx || !o->active || o->ix != c->ix || o->iz != c->iz) continue;
    if (o->phase == 1 && dist2d(o->p.x, o->p.z, jx, jz) < 12) return 1;
    if (o->phase == 0 && o->d == (c->d + 3) % 4 && o->speed > 0.5f && dist2d(o->p.x, o->p.z, o->tx, o->tz) < 14) return 1;
  }
  return fabsf(G.pc.speed) > 0.5f && dist2d(G.pc.p.x, G.pc.p.z, jx, jz) < 8;   /* a parked patrol car is driven round */
}

static void car_drive(Car *c, int idx, float dt, float speed_mul) {
  float dx = c->tx - c->p.x, dz = c->tz - c->p.z, d = sqrtf(dx * dx + dz * dz);
  int wait = c->phase == 0 && d < 13 && speed_mul <= 1.0f && c->wait_t < 6 && junction_busy(c, idx);
  if (wait && c->speed < 0.3f) c->wait_t += dt; else if (!wait) c->wait_t = 0;   /* nobody waits forever */
  if (c->phase == 0 && d < 4 && !wait) {
    int opts[3], n = 0, k, straight = -1;
    for (k = 0; k < 4; k++) if (k != (c->d + 2) % 4 && world_exit(c->ix, c->iz, k)) { if (k == c->d) straight = n; opts[n++] = k; }
    if (!n) c->nd = (c->d + 2) % 4;
    else if (IS_SERVICE(c) && c->svc_state == SVS_DRIVING) {   /* a unit on its way: the exit that gets closest */
      float bd = 1e9f; int j;
      for (j = 0; j < n; j++) {
        float dd = dist2d(icx(c->ix + DIRX[opts[j]]), icz(c->iz + DIRZ[opts[j]]), c->dest_x, c->dest_z);
        if (dd < bd) { bd = dd; c->nd = opts[j]; }
      }
    }
    else if (straight >= 0 && rand() % 100 < 55) c->nd = c->d;
    else c->nd = opts[rand() % n];
    c->phase = 1; car_set_target(c);
  } else if (c->phase == 1 && d < 3) {
    c->d = c->nd; c->ix += DIRX[c->d]; c->iz += DIRZ[c->d]; c->phase = 0; car_set_target(c);
  }
  dx = c->tx - c->p.x; dz = c->tz - c->p.z;
  float want = yaw_to(dx, dz), rate = 1.6f * clampf(c->speed / 4.0f, 0.2f, 1.2f);
  float diff = wrapa(want - c->yaw);
  c->yaw += clampf(diff, -rate * dt, rate * dt);
  if (c->weave) c->yaw += sinf(G.time * 0.8f + idx) * 0.12f * dt;
  float ts = c->cruise * speed_mul;
  if (c->phase == 1 && c->nd != c->d) ts = fminf(ts, 6.5f * speed_mul);
  if (fabsf(diff) > 0.6f) ts = fminf(ts, 4.0f);
  if (wait) ts = fminf(ts, fmaxf(0, (d - 4.6f) * 1.4f));
  /* keep a gap to whatever is ahead: other cars, the patrol car, the officer, people */
  float fx = fwdx(c->yaw), fz = fwdz(c->yaw), rx = -fz, rz = fx;
  int k, dodge = 0;
  for (k = -2; k < MAX_CARS + MAX_PEDS; k++) {
    float ox, oz, w = 2.2f;
    if (k == -2) { if (G.pl.in_car) continue; ox = G.pl.p.x; oz = G.pl.p.z; w = 1.2f; }
    else if (k == -1) { ox = G.pc.p.x; oz = G.pc.p.z; }
    else if (k < MAX_CARS) { if (k == idx || !G.cars[k].active) continue; ox = G.cars[k].p.x; oz = G.cars[k].p.z; }
    else { const Ped *q = &G.peds[k - MAX_CARS]; if (!q->active) continue; ox = q->p.x; oz = q->p.z; w = 1.4f; }
    int still = (k == -1 && fabsf(G.pc.speed) < 0.5f) || (k >= 0 && k < MAX_CARS && (G.cars[k].state == CS_PARKED || G.cars[k].state == CS_STOPPED));
    float ax = ox - c->p.x, az = oz - c->p.z, along = ax * fx + az * fz, lat = fabsf(ax * rx + az * rz);
    if (k >= 0 && k < MAX_CARS && G.cars[k].kind == SV_BUS) along -= 4.5f;
    if (c->kind == SV_BIKE) w = 1.0f;
    if (along > 0 && along < 16 && lat < w) {
      if (speed_mul > 1.0f && along > 4.5f) dodge = 1;   /* running from the police: go round it */
      else if ((still && along > 4.0f) || (c->stuck_t > 4 && along > 1.2f)) { dodge = 1; ts = fminf(ts, c->stuck_t > 4 ? 2.5f : 5.0f); }   /* pass a parked car (or anything blocking for long) */
      else ts = fminf(ts, fmaxf(0, (along - 6.5f) * 1.2f));
    }
  }
  if (dodge) c->yaw += 1.1f * dt;                            /* swerve into the other lane */
  if (ts < 0.3f && !wait) c->stuck_t += dt; else if (c->speed > 2) c->stuck_t = 0;
  if (c->yield_t > 0) { ts = fminf(ts, 1.5f); c->yaw -= 0.5f * dt * (c->speed > 1); }   /* make way for the siren */
  if (c->flat) { ts = fminf(ts, 4.0f); c->yaw += sinf(G.time * 9 + idx) * 0.5f * dt; }
  c->speed = approach(c->speed, ts, (ts > c->speed ? 2.6f : 8.0f) * dt);
  c->p.x += fx * c->speed * dt; c->p.z += fz * c->speed * dt;
}

static float fx_of(const Car *c) { return fwdx(c->yaw); }
static float fz_of(const Car *c) { return fwdz(c->yaw); }
static void car_free(Car *c);

/* ---------------- backup, prisoner van and tow truck ---------------- */
static const char *UNIT_NAME[4] = {"", "Backup 31-22", "Transport 31-90", "Tow truck"};

/* a spot on the nearest road lane to (x, z), where a unit can park */
static void snap_to_road(float x, float z, float *rx, float *rz) {
  int cx = cfloor(x), cz = cfloor(z), k;
  float best = 1e9f;
  *rx = x; *rz = z;
  for (k = 0; k < 4; k++) {
    int ccx = cx + (k & 1), ccz = cz + (k >> 1);
    float nx = icx(ccx), nz = icz(ccz);
    if (world_ns(ccx, cz) || world_ns(ccx, cz - 1)) {        /* north-south road at x = nx */
      float d = fabsf(x - nx);
      if (d < best) { best = d; *rx = nx + (x > nx ? 3.6f : -3.6f); *rz = z; }
    }
    if (world_ew(cx, ccz) || world_ew(cx - 1, ccz)) {        /* east-west road at z = nz */
      float d = fabsf(z - nz);
      if (d < best) { best = d; *rx = x; *rz = nz + (z > nz ? 3.6f : -3.6f); }
    }
  }
}

int service_active(int kind) {
  int i;
  for (i = 0; i < MAX_CARS; i++) if (G.cars[i].active && G.cars[i].kind == kind && G.cars[i].svc_state != SVS_LEAVING) return i;
  return -1;
}

int service_call(int kind) {
  if (service_active(kind) >= 0) { radio_say("Dispatch: %s is already on the way.", UNIT_NAME[kind]); return 0; }
  float px = G.pl.in_car ? G.pc.p.x : G.pl.p.x, pz = G.pl.in_car ? G.pc.p.z : G.pl.p.z, dx, dz;
  snap_to_road(px, pz, &dx, &dz);
  int i = car_slot();
  if (i < 0) {   /* make room: drop the farthest ordinary car */
    float bd = -1; int k;
    for (k = 0; k < MAX_CARS; k++) {
      Car *o = &G.cars[k];
      if (IS_SERVICE(o) || o->callout || o->state != CS_DRIVE) continue;
      float d = dist2d(o->p.x, o->p.z, px, pz);
      if (d > bd) { bd = d; i = k; }
    }
    if (i < 0) { radio_say("Dispatch: no units free right now."); return 0; }
    car_free(&G.cars[i]);
  }
  i = car_spawn_near(dx, dz, 120, 260, 0);
  if (i < 0) i = car_spawn_near(dx, dz, 60, 400, 0);
  if (i < 0) { radio_say("Dispatch: no units free right now."); return 0; }
  Car *c = &G.cars[i];
  person_release(c->driver); VEH[c->veh].in_use = 0;
  c->kind = kind; c->svc_state = SVS_DRIVING; c->dest_x = dx; c->dest_z = dz; c->svc_t = 0;
  c->cruise = kind == SV_BACKUP ? 16 : 13; c->weave = 0; c->lights = kind == SV_BACKUP;
  radio_say("Dispatch: %s on the way to %s.", UNIT_NAME[kind], world_street_at(dx, dz));
  voice_play(kind == SV_BACKUP ? V_BACKUP : kind == SV_VAN ? V_TRANSPORT : V_TOW, 0, 0);
  return 1;
}

static void service_leave(int idx) {
  Car *c = &G.cars[idx];
  c->svc_state = SVS_LEAVING; c->lights = 0;
  car_resume(idx);
}

void service_dismiss(int kind) {
  int i = service_active(kind), k;
  if (i < 0) return;
  for (k = 0; k < MAX_PEDS; k++) if (G.peds[k].active && G.peds[k].officer && G.peds[k].unit == i) { G.peds[k].unit = -1 - i; }   /* walk back */
  if (kind != SV_BACKUP) service_leave(i);
  radio_say("%s: copy, clearing.", UNIT_NAME[kind]);
}

static void service_arrived(int idx) {
  Car *c = &G.cars[idx];
  c->svc_state = SVS_ON_SCENE; c->svc_t = 0;
  if (c->kind == SV_BACKUP) {
    int pi = person_new(0);
    int k = ped_spawn_at(c->p.x + fz_of(c) * 1.6f, c->p.z - fx_of(c) * 1.6f, pi, 0);
    if (k >= 0) { Ped *o = &G.peds[k]; o->officer = 1; o->unit = idx; o->state = PS_OFFICER; o->will_flee = 0; PERS[pi].held = 1; }
    radio_say("Backup 31-22: on scene.");
  } else if (c->kind == SV_VAN) radio_say("Transport 31-90: on scene. Bring the prisoner to the back doors.");
  else radio_say("Tow truck on scene.");
}

static void service_on_scene(int idx, float dt) {
  Car *c = &G.cars[idx];
  if (c->svc_state != SVS_ON_SCENE) return;
  c->svc_t += dt;
  if (c->kind == SV_VAN && c->svc_t > 120) { radio_say("Transport 31-90: leaving, nobody to collect."); service_leave(idx); }
  if (c->kind == SV_TOW && c->svc_t > 4) {
    int k, best = -1; float bd = 35;
    for (k = 0; k < MAX_CARS; k++) {
      Car *o = &G.cars[k];
      if (!o->active || IS_SERVICE(o) || o->state != CS_PARKED) continue;
      float d = dist2d(o->p.x, o->p.z, c->p.x, c->p.z);
      if (d < bd) { bd = d; best = k; }
    }
    if (best >= 0) {
      VEH[G.cars[best].veh].impounded = 1; VEH[G.cars[best].veh].known = 1;
      radio_say("Tow truck: %s loaded, going to the impound lot.", VEH[G.cars[best].veh].plate);
      car_free(&G.cars[best]);
    } else radio_say("Tow truck: no vehicle to take. Clearing.");
    service_leave(idx);
  }
}

static void car_update(Car *c, int idx, float dt) {
  float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
  float pdist = dist2d(c->p.x, c->p.z, G.pc.p.x, G.pc.p.z);
  switch (c->state) {
  case CS_DRIVE: {
    if (c->yield_t > 0) c->yield_t -= dt;
    if (c->kind != SV_BACKUP && c->kind != SV_VAN && c->kind != SV_TOW && G.pc.siren && G.pl.in_car && c->yield_t <= 0) {   /* siren coming up behind: pull aside */
      float ax = G.pc.p.x - c->p.x, az = G.pc.p.z - c->p.z, along = ax * fx + az * fz;
      if (along < -3 && along > -40 && fabsf(ax * -fz + az * fx) < 4 && G.pc.speed > 5) c->yield_t = 3.5f;
    }
    if (c->kind == SV_BUS && c->stop_t > 0) break;
    car_drive(c, idx, dt, c->kind == SV_BACKUP && c->svc_state == SVS_DRIVING ? 1.3f : 1.0f);
    if (c->kind == SV_BUS) {   /* buses wait at stops now and then */
      c->stop_t -= dt;
      if (c->stop_t < -40) c->stop_t = 7;
      if (c->stop_t > 0) { c->speed = approach(c->speed, 0, 6 * dt); }
    }
    if (c->kind >= SV_BUS) break;
    /* customs: with the officer at the booth, cars crossing the border stop for a check */
    if (!G.pl.in_car && dist2d(G.pl.p.x, G.pl.p.z, BOOTH_X, BOOTH_Z) < 9 && fabsf(c->p.x - BOOTH_X) < 6 && fabsf(c->p.z - (BOOTH_Z - 9)) < 3 && c->speed > 1 && c->pull_t >= 0) {
      c->state = CS_PULLING; c->tx = c->p.x; c->tz = BOOTH_Z - 5.5f;
      break;
    }
    if (c->kind) {
      if (c->svc_state == SVS_DRIVING && dist2d(c->p.x, c->p.z, c->dest_x, c->dest_z) < 30) {
        c->state = CS_PULLING; c->tx = c->dest_x; c->tz = c->dest_z;
      }
      break;
    }
    /* lights on, right behind it: pull over (or run) */
    if (G.pl.in_car && G.pc.lights) {
      float ax = c->p.x - G.pc.p.x, az = c->p.z - G.pc.p.z;
      float pfx = fwdx(G.pc.yaw), pfz = fwdz(G.pc.yaw), along = ax * pfx + az * pfz, lat = fabsf(ax * -pfz + az * pfx);
      if (along > 3 && along < 28 && lat < 3.5f && fabsf(G.pc.speed) > 2) c->pull_t += dt; else c->pull_t = fmaxf(0, c->pull_t - dt * 0.5f);
      if (c->pull_t > 2.0f) {
        c->pull_t = 0;
        if (car_flees(c)) {
          c->state = CS_FLEE; PERS[c->driver].truth |= 1 << CH_FLEEING; PERS[c->driver].evid |= 1 << CH_FLEEING;
          radio_say("Vehicle failing to stop on %s! Pursuit.", world_street_at(c->p.x, c->p.z));
          voice_play(V_PURSUIT, 0, 0);
        } else {
          c->state = CS_PULLING;
          c->tx = c->p.x + fx * 18 + (-fz) * 1.7f; c->tz = c->p.z + fz * 18 + fx * 1.7f;
        }
      }
    }
    break;
  }
  case CS_PULLING: {
    float dx = c->tx - c->p.x, dz = c->tz - c->p.z, d = sqrtf(dx * dx + dz * dz);
    c->yaw += clampf(wrapa(yaw_to(dx, dz) - c->yaw), -1.2f * dt, 1.2f * dt);
    c->speed = approach(c->speed, fminf(c->speed, d * 0.7f), 6 * dt);
    c->p.x += fwdx(c->yaw) * c->speed * dt; c->p.z += fwdz(c->yaw) * c->speed * dt;
    if (d < 2.5f || c->speed < 0.3f) {
      c->state = CS_STOPPED; c->speed = 0;
      if (IS_SERVICE(c)) service_arrived(idx); else PERS[c->driver].stops++;
    }
    break;
  }
  case CS_STOPPED: case CS_PARKED:
    c->speed = 0;
    if (IS_SERVICE(c)) service_on_scene(idx, dt);
    break;
  case CS_SPIN:   /* PIT: spins round and slides to a stop */
    c->spin_t += dt;
    c->yaw += dt * 3.2f * fmaxf(0, 1.2f - c->spin_t);
    c->speed = approach(c->speed, 0, 9 * dt);
    c->p.x += fx * c->speed * dt; c->p.z += fz * c->speed * dt;
    world_collide(&c->p.x, &c->p.z, 1.0f, 0.3f);
    if (c->spin_t > 1.6f) { c->state = CS_STOPPED; c->speed = 0; }
    break;
  case CS_FLEE:
    car_drive(c, idx, dt, c->flat ? 1.0f : 1.55f);
    if (G.spike.active && !c->flat && dist2d(c->p.x, c->p.z, G.spike.x, G.spike.z) < 2.6f) {
      c->flat = 1; c->pull_t = 0;
      radio_say("Spikes hit! Suspect vehicle has flat tyres.");
    }
    if (c->flat) { c->pull_t += dt * 0.25f; }
    if (pdist < 3.6f || (pdist < 22 && c->speed < 2)) c->pull_t += dt * (pdist < 3.6f ? 4 : 1);
    if (c->pull_t > 6) {
      c->state = CS_PULLING; c->pull_t = 0;
      c->tx = c->p.x + fx * 10 + (-fz) * 1.7f; c->tz = c->p.z + fz * 10 + fx * 1.7f;
      radio_say("Suspect vehicle has stopped.");
    }
    if (pdist > 200 && G.heli_t <= 0) {
      radio_say("Lost the vehicle. Pursuit ended.");
      if (c->callout) G.co.state = 0;
      car_free(c);
    }
    break;
  }
}

/* ---------------- shared ---------------- */
void actors_update(float dt) {
  int i;
  float px = G.pl.in_car ? G.pc.p.x : G.pl.p.x, pz = G.pl.in_car ? G.pc.p.z : G.pl.p.z;
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    if (!pd->active) continue;
    ped_update(pd, i, dt);
    int keep = pd->officer || pd->hold || pd->callout || pd->state == PS_ESCORT || pd->state == PS_CUFFED || pd->state == PS_FLEE || (G.nb.open && G.nb.kind == 0 && G.nb.target == i);
    if (pd->active && !keep && dist2d(pd->p.x, pd->p.z, px, pz) > 140) {
      if (!PERS[pd->person].held) person_release(pd->person);
      pd->active = 0;
    }
  }
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active) continue;
    car_update(c, i, dt);
    int keep = c->state == CS_SPIN || (IS_SERVICE(c) && c->svc_state != SVS_LEAVING) || c->callout || c->state == CS_STOPPED || c->state == CS_PULLING || c->state == CS_FLEE;
    if (c->active && !keep && dist2d(c->p.x, c->p.z, px, pz) > 200) car_free(c);
    if (c->active && c->state == CS_PARKED && dist2d(c->p.x, c->p.z, px, pz) > 160) car_free(c);
  }
  /* nobody stands inside a car or inside another person */
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    int k;
    if (!pd->active || pd->state == PS_DOWN) continue;
    for (k = -1; k < MAX_CARS; k++) {
      float cx, cz, cy;
      if (k < 0) { cx = G.pc.p.x; cz = G.pc.p.z; cy = G.pc.yaw; } else { if (!G.cars[k].active) continue; cx = G.cars[k].p.x; cz = G.cars[k].p.z; cy = G.cars[k].yaw; }
      int j;
      for (j = -1; j <= 1; j++) {
        float ox = cx + fwdx(cy) * 1.4f * j, oz = cz + fwdz(cy) * 1.4f * j, dx = pd->p.x - ox, dz = pd->p.z - oz, d = sqrtf(dx * dx + dz * dz);
        if (d < 1.25f && d > 1e-4f) { pd->p.x = ox + dx / d * 1.25f; pd->p.z = oz + dz / d * 1.25f; }
      }
    }
    for (k = i + 1; k < MAX_PEDS; k++) {
      Ped *q = &G.peds[k];
      if (!q->active || q->state == PS_DOWN) continue;
      float dx = q->p.x - pd->p.x, dz = q->p.z - pd->p.z, d = sqrtf(dx * dx + dz * dz);
      if (d < 0.55f && d > 1e-4f) { float m = (0.55f - d) * 0.5f / d; q->p.x += dx * m; q->p.z += dz * m; pd->p.x -= dx * m; pd->p.z -= dz * m; }
    }
  }
  if (G.spike.active && (G.spike.t -= dt) <= 0) G.spike.active = 0;
  /* the harbour ferry crosses back and forth */
  if (G.ferry_dir == 0) G.ferry_dir = 1;
  G.ferry_x += G.ferry_dir * 4.0f * dt;
  if (G.ferry_x > 260 || G.ferry_x < -260) G.ferry_dir = -G.ferry_dir;
  spawn_t -= dt;
  if (spawn_t <= 0) {
    int np = 0, nc = 0;
    for (i = 0; i < MAX_PEDS; i++) np += G.peds[i].active;
    for (i = 0; i < MAX_CARS; i++) nc += G.cars[i].active;
    if (np < MAX_PEDS - 4) ped_spawn_walking(px, pz);
    if (nc < MAX_CARS - 2) {
      int i2 = car_spawn_near(px, pz, 70, 170, 0), nb = 0, nk = 0, j;
      for (j = 0; j < MAX_CARS; j++) if (G.cars[j].active) { nb += G.cars[j].kind == SV_BUS; nk += G.cars[j].kind == SV_BIKE; }
      if (i2 >= 0 && world_town(cfloor(G.cars[i2].p.x), cfloor(G.cars[i2].p.z))) {
        Car *nc2 = &G.cars[i2];
        int r = rand() % 100;
        if (r < 12 && nb < 1) { nc2->kind = SV_BUS; nc2->cruise = 10.5f; nc2->stop_t = -(rand() % 30); PERS[nc2->driver].truth = 0; PERS[nc2->driver].drunk = 0; nc2->weave = 0; }
        else if (r < 30 && nk < 2) { nc2->kind = SV_BIKE; nc2->cruise = 5.0f; nc2->speed = 4; PERS[nc2->driver].truth = 0; nc2->weave = 0; car_set_target(nc2); }
      }
    }
    spawn_t = 0.35f;
  }
}

void actors_draw(M4 view) {
  int i;
  glMatrixMode(GL_MODELVIEW);
  for (i = 0; i < MAX_EXHIBITS; i++) if (G.ex[i].active) {
    M4 em = m4_mul(view, m4_mul(m4_trans(G.ex[i].x, 0.02f, G.ex[i].z), m4_roty(G.ex[i].yaw))); glLoadMatrixf(em.m);
    model_draw(G.ex[i].type == EXH_CROWBAR ? &M_CROWBAR : G.ex[i].type == EXH_PRINTS ? &M_EVMARKER : &M_BAG);
  }
  if (dist2d(G.ferry_x, 330, G.eye.x, G.eye.z) < 500) {
    M4 fm = m4_mul(view, m4_mul(m4_trans(G.ferry_x, 0, 330), m4_roty(G.ferry_dir > 0 ? -PI / 2 : PI / 2))); glLoadMatrixf(fm.m); model_draw(&M_FERRY);
  }
  if (G.spike.active) { M4 sm = m4_mul(view, m4_mul(m4_trans(G.spike.x, 0.02f, G.spike.z), m4_roty(G.spike.yaw))); glLoadMatrixf(sm.m); model_draw(&M_SPIKES); }
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    if (!pd->active || dist2d(pd->p.x, pd->p.z, G.eye.x, G.eye.z) > G.fog_end) continue;
    M4 m = m4_mul(view, m4_mul(m4_trans(pd->p.x, pd->p.y, pd->p.z), m4_roty(pd->yaw)));
    if (pd->state == PS_FLEE) m = m4_mul(m, m4_rotx(-0.25f));             /* leaning into a run */
    if (pd->state == PS_DOWN) m = m4_mul(m4_mul(m, m4_trans(0, 0.12f, 0)), m4_rotx(-1.45f)); /* knocked over */
    if (pd->state == PS_CUFFED || pd->state == PS_ESCORT) m = m4_mul(m, m4_rotx(-0.12f));
    if (pd->state == PS_HIDE) m = m4_mul(m4_mul(m, m4_trans(0, -0.45f, 0)), m4_rotx(0.3f));   /* crouching */
    if (pd->sit) m = m4_mul(m, m4_trans(0, -0.4f, 0.15f));
    float dist = dist2d(pd->p.x, pd->p.z, G.eye.x, G.eye.z);
    if (dist > 40 || pd->state == PS_DOWN) { glLoadMatrixf(m.m); model_draw(pd->officer ? &M_OFFICER : &M_PED[pd->variant]); continue; }
    /* close by: swing the legs and arms */
    const PedParts *pp = pd->officer ? &OFFICER_PARTS : &PED_PARTS[pd->variant];
    float sw = sinf(pd->anim) * 0.6f * pd->moving, arm = -sw * 0.8f;
    float armr = arm, arml = -arm;
    if (pd->state == PS_CUFFED || pd->state == PS_ESCORT) { arml = armr = 0.45f; }   /* hands behind the back */
    if (pd->state == PS_SURRENDER) { arml = armr = -2.9f; sw = 0; }                    /* hands up */
    float rot[5] = {0, sw, -sw, arml, armr}, piv[5] = {0, 0.86f, 0.86f, 1.42f, 1.42f};
    if (pd->sit) { rot[1] = rot[2] = -1.45f; rot[3] = rot[4] = -0.3f; }
    int k;
    for (k = 0; k < 5; k++) {
      M4 pm = k ? m4_mul(m, m4_mul(m4_trans(0, piv[k], 0), m4_mul(m4_rotx(rot[k]), m4_trans(0, -piv[k], 0)))) : m;
      glLoadMatrixf(pm.m);
      model_draw(&pp->part[k]);
    }
  }
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active || dist2d(c->p.x, c->p.z, G.eye.x, G.eye.z) > G.fog_end + 5) continue;
    M4 m = m4_mul(view, m4_mul(m4_trans(c->p.x, 0, c->p.z), m4_roty(c->yaw)));
    glLoadMatrixf(m.m);
    if (c->kind == SV_BACKUP) {
      model_draw(&M_POLICE);
      float ph = fmodf(G.time * 1.6f + i * 0.3f, 1.0f), fl = fmodf(G.time * 12.0f, 1.0f);
      M4 l = m4_mul(m, m4_trans(-0.33f, 0, 0)), r = m4_mul(m, m4_trans(0.33f, 0, 0));
      glLoadMatrixf(l.m); model_draw(c->lights && ph < 0.5f && fl < 0.55f ? &M_POD_ON : &M_POD_OFF);
      glLoadMatrixf(r.m); model_draw(c->lights && ph >= 0.5f && fl < 0.55f ? &M_POD_ON : &M_POD_OFF);
    } else if (c->kind == SV_VAN) model_draw(&M_VAN);
    else if (c->kind == SV_TOW) model_draw(&M_TOW);
    else if (c->kind == SV_BUS) model_draw(&M_BUS);
    else if (c->kind == SV_BIKE) model_draw(&M_BIKE);
    else model_draw(&M_CAR[c->color]);
  }
}

int pursuit_car(void) { int i; for (i = 0; i < MAX_CARS; i++) if (G.cars[i].active && G.cars[i].state == CS_FLEE) return i; return -1; }

/* a unit lays a spike strip across the lane the fleeing car will come down */
void spikes_deploy(void) {
  int i = pursuit_car();
  if (i < 0) { radio_say("Dispatch: no pursuit in progress."); return; }
  Car *c = &G.cars[i];
  int d = c->phase == 1 ? c->nd : c->d, ix = c->ix + (c->phase == 1 ? DIRX[d] : 0), iz = c->iz + (c->phase == 1 ? DIRZ[d] : 0);
  G.spike.active = 1; G.spike.t = 90;
  G.spike.x = icx(ix) - DIRX[d] * 10 + lane_x(d); G.spike.z = icz(iz) - DIRZ[d] * 10 + lane_z(d);
  G.spike.yaw = yaw_to((float)DIRX[d], (float)DIRZ[d]);
  radio_say("Dispatch: spikes going down at %s.", world_street_at(G.spike.x, G.spike.z));
}

void car_pit(int i) {
  Car *c = &G.cars[i];
  if (c->state != CS_FLEE) return;
  c->state = CS_SPIN; c->spin_t = 0;
  radio_say("Unit 31-14: PIT done, vehicle stopped on %s.", world_street_at(c->p.x, c->p.z));
}
