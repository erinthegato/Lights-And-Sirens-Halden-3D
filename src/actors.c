/* Pedestrians and traffic. Both only exist near the player and are recycled as you move, so the
   whole town feels alive with a fixed, small number of actors (cheap on the Vita). */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static float frand(void) { return (rand() & 0xFFFF) / 65536.0f; }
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

static int ped_spawn_walking(float px, float pz) {
  int tries, i = ped_slot();
  if (i < 0) return -1;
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
      if (q->callout || q->state == PS_ESCORT || q->state == PS_CUFFED || q->state == PS_STOPPED) continue;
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
        if (sc > bs) { bs = sc; best = k; }
      }
      if (best < 0) best = (pd->fdir + 2) % 4;    /* dead end: turn round */
      pd->fdir = best; pd->fx += DIRX[best]; pd->fz += DIRZ[best];
      tx = icx(pd->fx); tz = icz(pd->fz);
    }
    float spd = pd->timer < 14 ? 5.0f : 3.6f;    /* suspects get tired too */
    ped_move(pd, tx, tz, spd, dt);
    world_collide(&pd->p.x, &pd->p.z, 0.35f, 0.1f);
    if (pdist > 130 && pd->timer > 20) {
      radio_say("Lost the suspect. They got away.");
      if (pd->callout && G.co.state) G.co.state = 0;
      p->held = 0; person_release(pd->person); pd->active = 0;
    }
    break;
  }
  case PS_DOWN:
    if (pd->timer > 4.0f) { pd->state = pd->before_down == PS_FLEE ? PS_FLEE : PS_WALK; pd->timer = 0; if (pd->state == PS_FLEE) ped_start_flee(pd); }
    break;
  case PS_CUFFED:
    if (pd->timer > 1.4f) { pd->state = PS_ESCORT; pd->timer = 0; }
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
    if (pdist < 6) ped_turn_to_player(pd);
    break;
  }
  pd->p.y = 0.15f;
}

/* ---------------- traffic ---------------- */
static float lane_x(int d) { return DIRX[(d + 1) % 4] * 2.0f; }
static float lane_z(int d) { return DIRZ[(d + 1) % 4] * 2.0f; }
static int road_limit(int ix, int iz) { return world_town(ix, iz) ? 50 : 80; }

static void car_set_target(Car *c) {
  if (c->phase == 0) { c->tx = icx(c->ix) - DIRX[c->d] * 7 + lane_x(c->d); c->tz = icz(c->iz) - DIRZ[c->d] * 7 + lane_z(c->d); }
  else { c->tx = icx(c->ix) + DIRX[c->nd] * 7 + lane_x(c->nd); c->tz = icz(c->iz) + DIRZ[c->nd] * 7 + lane_z(c->nd); }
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
  return dist2d(G.pc.p.x, G.pc.p.z, jx, jz) < 8;
}

static void car_drive(Car *c, int idx, float dt, float speed_mul) {
  float dx = c->tx - c->p.x, dz = c->tz - c->p.z, d = sqrtf(dx * dx + dz * dz);
  int wait = c->phase == 0 && d < 13 && speed_mul <= 1.0f && junction_busy(c, idx);
  if (c->phase == 0 && d < 4 && !wait) {
    int opts[3], n = 0, k, straight = -1;
    for (k = 0; k < 4; k++) if (k != (c->d + 2) % 4 && world_exit(c->ix, c->iz, k)) { if (k == c->d) straight = n; opts[n++] = k; }
    if (!n) c->nd = (c->d + 2) % 4;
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
  int k;
  for (k = -2; k < MAX_CARS + MAX_PEDS; k++) {
    float ox, oz, w = 2.2f;
    if (k == -2) { if (G.pl.in_car) continue; ox = G.pl.p.x; oz = G.pl.p.z; w = 1.2f; }
    else if (k == -1) { ox = G.pc.p.x; oz = G.pc.p.z; }
    else if (k < MAX_CARS) { if (k == idx || !G.cars[k].active) continue; ox = G.cars[k].p.x; oz = G.cars[k].p.z; }
    else { const Ped *q = &G.peds[k - MAX_CARS]; if (!q->active) continue; ox = q->p.x; oz = q->p.z; w = 1.4f; }
    float ax = ox - c->p.x, az = oz - c->p.z, along = ax * fx + az * fz, lat = fabsf(ax * rx + az * rz);
    if (along > 0 && along < 16 && lat < w) ts = fminf(ts, fmaxf(0, (along - 6.5f) * 1.2f));
  }
  c->speed = approach(c->speed, ts, (ts > c->speed ? 2.6f : 8.0f) * dt);
  c->p.x += fx * c->speed * dt; c->p.z += fz * c->speed * dt;
}

static void car_update(Car *c, int idx, float dt) {
  float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
  float pdist = dist2d(c->p.x, c->p.z, G.pc.p.x, G.pc.p.z);
  switch (c->state) {
  case CS_DRIVE: {
    car_drive(c, idx, dt, 1.0f);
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
    if (d < 2.5f || c->speed < 0.3f) { c->state = CS_STOPPED; c->speed = 0; PERS[c->driver].stops++; }
    break;
  }
  case CS_STOPPED: case CS_PARKED:
    c->speed = 0;
    break;
  case CS_FLEE:
    car_drive(c, idx, dt, 1.55f);
    if (pdist < 3.6f || (pdist < 22 && c->speed < 2)) c->pull_t += dt * (pdist < 3.6f ? 4 : 1);
    if (c->pull_t > 6) {
      c->state = CS_PULLING; c->pull_t = 0;
      c->tx = c->p.x + fx * 10 + (-fz) * 1.7f; c->tz = c->p.z + fz * 10 + fx * 1.7f;
      radio_say("Suspect vehicle has stopped.");
    }
    if (pdist > 200) {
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
    int keep = pd->callout || pd->state == PS_ESCORT || pd->state == PS_CUFFED || pd->state == PS_FLEE || (G.nb.open && G.nb.kind == 0 && G.nb.target == i);
    if (pd->active && !keep && dist2d(pd->p.x, pd->p.z, px, pz) > 140) {
      if (!PERS[pd->person].held) person_release(pd->person);
      pd->active = 0;
    }
  }
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active) continue;
    car_update(c, i, dt);
    int keep = c->callout || c->state == CS_STOPPED || c->state == CS_PULLING || c->state == CS_FLEE;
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
  spawn_t -= dt;
  if (spawn_t <= 0) {
    int np = 0, nc = 0;
    for (i = 0; i < MAX_PEDS; i++) np += G.peds[i].active;
    for (i = 0; i < MAX_CARS; i++) nc += G.cars[i].active;
    if (np < MAX_PEDS - 4) ped_spawn_walking(px, pz);
    if (nc < MAX_CARS - 2) car_spawn_near(px, pz, 70, 170, 0);
    spawn_t = 0.35f;
  }
}

void actors_draw(M4 view) {
  int i;
  glMatrixMode(GL_MODELVIEW);
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    if (!pd->active || dist2d(pd->p.x, pd->p.z, G.eye.x, G.eye.z) > G.fog_end) continue;
    M4 m = m4_mul(view, m4_mul(m4_trans(pd->p.x, pd->p.y, pd->p.z), m4_roty(pd->yaw)));
    if (pd->state == PS_FLEE) m = m4_mul(m, m4_rotx(-0.25f));             /* leaning into a run */
    if (pd->state == PS_DOWN) m = m4_mul(m4_mul(m, m4_trans(0, 0.12f, 0)), m4_rotx(-1.45f)); /* knocked over */
    if (pd->state == PS_CUFFED || pd->state == PS_ESCORT) m = m4_mul(m, m4_rotx(-0.12f));
    glLoadMatrixf(m.m);
    model_draw(&M_PED[pd->variant]);
  }
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active || dist2d(c->p.x, c->p.z, G.eye.x, G.eye.z) > G.fog_end + 5) continue;
    M4 m = m4_mul(view, m4_mul(m4_trans(c->p.x, 0, c->p.z), m4_roty(c->yaw)));
    glLoadMatrixf(m.m);
    model_draw(&M_CAR[c->color]);
  }
}
