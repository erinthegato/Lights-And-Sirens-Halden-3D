/* The officer: first-person movement on foot, driving the patrol car, and what the buttons and
   rear-touch gestures do.

   On foot                         In the patrol car
   left stick   move               left stick   steer
   right stick  look               right stick  look around the cabin
   rear tap     sprint on / off    R / L        accelerate / brake, reverse
   rear swipe < >  change item     rear tap     siren on / off
   rear swipe v crouch             rear swipe ^ lights on / off
   rear swipe ^ radio              rear swipe < > siren tone
   two-finger rear tap  phone      Circle       lights,  Square horn
   X  talk / act   Triangle  car   SELECT or tap the laptop: lean in to the MDT
   R  use item (radar gun)         Triangle     get out
   L  aim                          X            book a suspect at the station bay */
#include <stdlib.h>
#include "game.h"

#define WALK 2.7f
#define SPRINT 6.0f
#define CROUCH 1.4f

static float still_t;

int player_target_ped(float range) {
  int i, best = -1; float bd = range;
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    if (!pd->active || pd->state == PS_ESCORT || pd->officer) continue;
    float dx = pd->p.x - G.pl.p.x, dz = pd->p.z - G.pl.p.z, d = sqrtf(dx * dx + dz * dz);
    if (d > bd) continue;
    if (d > 0.8f && fabsf(wrapa(yaw_to(dx, dz) - G.pl.yaw)) > 0.55f) continue;
    bd = d; best = i;
  }
  return best;
}

/* the car whose driver's window (front left) is within range */
int player_target_car(float range, int need_stopped) {
  int i, best = -1; float bd = range;
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active) continue;
    if (need_stopped && c->state != CS_STOPPED) continue;
    float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
    float wx = c->p.x + fx * 0.2f - (-fz) * 1.0f, wz = c->p.z + fz * 0.2f - fx * 1.0f;
    float d = dist2d(wx, wz, G.pl.p.x, G.pl.p.z);
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

static void push_from_car(float *x, float *z, float r, float cx, float cz, float yaw) {
  int k;
  for (k = -1; k <= 1; k++) {
    float ox = cx + fwdx(yaw) * 1.4f * k, oz = cz + fwdz(yaw) * 1.4f * k;
    float dx = *x - ox, dz = *z - oz, d = sqrtf(dx * dx + dz * dz), rr = r + 0.95f;
    if (d < rr && d > 1e-4f) { *x = ox + dx / d * rr; *z = oz + dz / d * rr; }
  }
}

void player_enter_car(void) {
  Player *pl = &G.pl;
  if (pl->escort >= 0) {
    Ped *pd = &G.peds[pl->escort];
    if (dist2d(pd->p.x, pd->p.z, G.pc.p.x, G.pc.p.z) < 6 && pl->custody < 0) {
      pl->custody = pd->person; PERS[pd->person].held = 1; pd->active = 0; pl->escort = -1;
      radio_say("Unit 31-14: one in custody, heading for the station.");
    } else return;   /* nobody leaves a prisoner on the pavement */
  }
  pl->in_car = 1; pl->equip = EQ_HANDS; pl->sprint = 0; pl->crouch = 0;
  pl->yaw = 0; pl->pitch = -0.08f;   /* inside the car: look offset from the car's heading */
}

void player_exit_car(void) {
  Player *pl = &G.pl;
  Patrol *pc = &G.pc;
  float fx = fwdx(pc->yaw), fz = fwdz(pc->yaw);
  pl->in_car = 0; pl->lean = 0; G.mdt_open = 0;
  pl->p = v3(pc->p.x + fz * 1.5f + fx * 0.1f, 0, pc->p.z - fx * 1.5f + fz * 0.1f);   /* out of the driver's door */
  pl->yaw = pc->yaw; pl->pitch = 0;
  world_collide(&pl->p.x, &pl->p.z, 0.35f, 0.1f);
}

static void use_radio(void) { radio_menu_open(); }

static void radar_aim(float dt) {
  Player *pl = &G.pl;
  int i, best = -1; float bd = 200;
  V3 f = v3(fwdx(pl->yaw) * cosf(pl->pitch), sinf(pl->pitch), fwdz(pl->yaw) * cosf(pl->pitch));
  for (i = 0; i < MAX_CARS; i++) {
    Car *c = &G.cars[i];
    if (!c->active) continue;
    V3 d = vsub(v3(c->p.x, 0.8f, c->p.z), v3(pl->p.x, pl->crouch ? 1.05f : 1.68f, pl->p.z));
    float l = vlen(d);
    if (l > bd || l < 3) continue;
    if (vdot(d, f) / l < 0.9985f - 1.2f / (l * l + 30)) continue;   /* a narrow beam, a bit wider up close */
    bd = l; best = i;
  }
  (void)dt;
  if (best >= 0) {
    Car *c = &G.cars[best];
    int kmh = (int)(c->speed * 3.6f + 0.5f);
    pl->radar_kmh = kmh; pl->radar_t = 4;
    int lim = world_town(cfloor(c->p.x), cfloor(c->p.z)) ? 50 : 80;
    if (kmh > VEH[c->veh].clocked) VEH[c->veh].clocked = kmh;
    if (kmh > lim + 3) { PERS[c->driver].truth |= 1 << CH_SPEEDING; PERS[c->driver].evid |= 1 << CH_SPEEDING; }
  }
}

static void on_foot(const Input *in, float dt, int gest) {
  Player *pl = &G.pl;
  float aim = ((in->buttons & BTN_L) ? 0.45f : 1.0f) * (0.4f + 0.2f * G.set.look);
  pl->yaw = wrapa(pl->yaw - in->rx * 2.7f * aim * dt);
  pl->pitch = clampf(pl->pitch - in->ry * (G.set.invert ? -2.0f : 2.0f) * aim * dt, -1.3f, 1.3f);

  if (gest == G_TAP) pl->sprint = !pl->sprint && pl->stamina > 0.15f;
  if (gest == G_SWIPE_R || pressed(BTN_RIGHT)) pl->equip = (pl->equip + 1) % EQ_COUNT;
  if (gest == G_SWIPE_L || pressed(BTN_LEFT)) pl->equip = (pl->equip + EQ_COUNT - 1) % EQ_COUNT;
  if (gest == G_SWIPE_D || pressed(BTN_DOWN)) { pl->crouch = !pl->crouch; if (pl->crouch) pl->sprint = 0; }
  if (gest == G_SWIPE_U || pressed(BTN_UP)) use_radio();
  if (gest == G_TWO_TAP) pl->equip = pl->equip == EQ_PHONE ? EQ_HANDS : EQ_PHONE;

  float mf = -in->ly, ms = in->lx, mag = sqrtf(mf * mf + ms * ms);
  if (mag > 1) { mf /= mag; ms /= mag; mag = 1; }
  if (mag < 0.1f) { still_t += dt; if (still_t > 1.0f) pl->sprint = 0; } else still_t = 0;
  int sprinting = pl->sprint && mf > 0.3f && !pl->crouch;
  float spd = pl->crouch ? CROUCH : (sprinting ? SPRINT : WALK);
  if (pl->stamina < 0.05f) { pl->sprint = 0; sprinting = 0; }
  if (pl->stamina < 0.3f && !sprinting) spd = fminf(spd, 2.0f);   /* out of breath */
  pl->stamina = clampf(pl->stamina + (sprinting ? -dt / 10.0f : dt / (mag > 0.1f ? 9.0f : 5.0f)), 0, 1);
  audio_set_breath(clampf((0.85f - pl->stamina) * 1.4f, 0, 1));

  float fx = fwdx(pl->yaw), fz = fwdz(pl->yaw), rx = -fz, rz = fx;
  float vx = (fx * mf + rx * ms) * spd, vz = (fz * mf + rz * ms) * spd;
  pl->p.x += vx * dt; pl->p.z += vz * dt;
  world_collide(&pl->p.x, &pl->p.z, 0.35f, 0.1f);
  push_from_car(&pl->p.x, &pl->p.z, 0.35f, G.pc.p.x, G.pc.p.z, G.pc.yaw);
  int i;
  for (i = 0; i < MAX_PEDS; i++) {
    Ped *pd = &G.peds[i];
    if (!pd->active || i == pl->escort || pd->state == PS_DOWN) continue;
    float dx = pl->p.x - pd->p.x, dz = pl->p.z - pd->p.z, d = sqrtf(dx * dx + dz * dz);
    if (d < 0.6f && d > 1e-4f) { pl->p.x = pd->p.x + dx / d * 0.6f; pl->p.z = pd->p.z + dz / d * 0.6f; }
  }
  for (i = 0; i < MAX_CARS; i++) if (G.cars[i].active) push_from_car(&pl->p.x, &pl->p.z, 0.35f, G.cars[i].p.x, G.cars[i].p.z, G.cars[i].yaw);
  pl->speed_now = sqrtf(vx * vx + vz * vz) * mag;
  pl->bob += pl->speed_now * dt * 2.1f;

  /* items */
  int want_raise = (pl->equip == EQ_RADAR && (in->buttons & BTN_R)) || pl->equip == EQ_PHONE;
  pl->raise = approach(pl->raise, want_raise ? 1 : 0, dt * 4);
  if (pl->equip == EQ_RADAR && (in->buttons & BTN_R) && pl->raise > 0.8f) radar_aim(dt);
  if (pl->equip == EQ_PHONE && pressed(BTN_R) && pl->raise > 0.8f) take_photo();
  if (pl->radar_t > 0) pl->radar_t -= dt;

  /* acting on the world */
  float dcar = dist2d(pl->p.x, pl->p.z, G.pc.p.x, G.pc.p.z);
  if (pressed(BTN_SQUARE) || pressed(BTN_CROSS)) {
    int t = player_target_ped(1.9f);
    if (t >= 0 && (G.peds[t].state == PS_FLEE || G.peds[t].state == PS_HIDE)) {   /* tackle */
      Ped *pd = &G.peds[t];
      pd->state = PS_CUFFED; pd->timer = 0; pl->escort = t; PERS[pd->person].held = 1;
      radio_say("Unit 31-14: suspect detained on %s.", world_street_at(pd->p.x, pd->p.z));
      G.cam_shake = 0.4f;
      return;
    }
  }
  if (pressed(BTN_CROSS)) {
    int van = service_active(SV_VAN);
    if (pl->escort >= 0 && van >= 0 && G.cars[van].svc_state == SVS_ON_SCENE && pl->custody < 0 &&
        dist2d(pl->p.x, pl->p.z, G.cars[van].p.x, G.cars[van].p.z) < 4.5f) {   /* hand the prisoner to the van */
      Ped *pd = &G.peds[pl->escort];
      pl->custody = pd->person; G.custody_remote = 1; pd->active = 0; pl->escort = -1;
      radio_say("Transport 31-90: prisoner received. Book them on your MDT.");
      service_dismiss(SV_VAN);
      return;
    }
    if (pl->escort < 0) {   /* take over a prisoner your backup is holding */
      int t = player_target_ped(2.6f);
      if (t >= 0 && G.peds[t].state == PS_CUFFED && G.peds[t].hold) { G.peds[t].hold = 0; G.peds[t].state = PS_ESCORT; pl->escort = t; return; }
    }
    if (near_desk()) {   /* booking desk: a prisoner goes to the cells and onto the booking screen */
      if (pl->escort >= 0 && pl->custody < 0) {
        Ped *pd = &G.peds[pl->escort];
        pl->custody = pd->person; pl->escort = -1;
        pd->p = v3(19.5f, 0.15f, 53.0f); pd->state = PS_IDLE; pd->hold = 1; pd->yaw = 0;
        radio_say("Unit 31-14: prisoner in cell 1. Booking now.");
      }
      G.mdt_open = 1;
      if (booking_available()) { G.mdt_page = MDT_BOOKING; G.book_sel = 0; G.mdt_sel = 0; } else if (G.mdt_page == MDT_BOOKING) G.mdt_page = MDT_HOME;
      return;
    }
    if (dist2d(pl->p.x, pl->p.z, LOCKER_X, LOCKER_Z) < 2.2f) { notebook_open_report(); return; }
    int ex = exhibit_target();
    if (ex >= 0 && player_target_ped(1.5f) < 0) { exhibit_collect(ex); return; }
    if (pl->escort >= 0 && dcar < 3.4f) { player_enter_car(); pl->in_car = 0; pl->yaw = G.pc.yaw; return; }   /* seat the prisoner, stay outside */
    int t = player_target_ped(2.6f);
    if (t >= 0 && G.peds[t].state != PS_FLEE) { notebook_open_ped(t); return; }
    int c = player_target_car(2.4f, 1);
    if (c >= 0) { notebook_open_driver(c); return; }
    if (dcar < 2.8f) { player_enter_car(); return; }
  }
  if (pressed(BTN_TRIANGLE) && dcar < 3.4f) player_enter_car();
}

static void in_car(const Input *in, float dt, int gest) {
  Player *pl = &G.pl;
  Patrol *pc = &G.pc;
  /* looking around the cabin; springs back to the road ahead */
  if (fabsf(in->rx) > 0.05f || fabsf(in->ry) > 0.05f) {
    pl->yaw = clampf(pl->yaw - in->rx * 2.4f * dt, -1.7f, 1.7f);
    pl->pitch = clampf(pl->pitch - in->ry * 1.8f * dt, -0.7f, 0.5f);
  } else { pl->yaw = approach(pl->yaw, 0, dt * 1.6f); pl->pitch = approach(pl->pitch, -0.08f, dt * 1.2f); }

  if (pressed(BTN_CIRCLE) || gest == G_SWIPE_U) pc->lights = !pc->lights;
  if (gest == G_TAP || pressed(BTN_UP)) { pc->siren = !pc->siren; if (pc->siren) pc->lights = 1; }
  if (gest == G_SWIPE_L || pressed(BTN_LEFT)) pc->tone = (pc->tone + 2) % 3;
  if (gest == G_SWIPE_R || pressed(BTN_RIGHT)) pc->tone = (pc->tone + 1) % 3;
  if (!pc->lights) pc->siren = 0;
  if (gest == G_TWO_TAP) pc->horn_t = 0.6f;
  if (pc->horn_t > 0) pc->horn_t -= dt;
  audio_horn(pc->horn_t > 0);
  int hand = (in->buttons & BTN_SQUARE) != 0;   /* handbrake */
  audio_set_siren(pc->siren, pc->tone);
  audio_set_engine(pc->speed, 1);
  audio_set_breath(0);

  float thr = (in->buttons & BTN_R) ? 1.0f : 0.0f, brk = (in->buttons & BTN_L) ? 1.0f : 0.0f;
  if (pc->speed > 0.5f) pc->speed -= brk * 10.0f * dt;
  else if (brk) pc->speed = approach(pc->speed, -8.0f, 3.5f * dt);
  if (thr) {
    if (pc->speed < -0.5f) pc->speed += 10.0f * dt;
    else pc->speed += 5.2f * (1.0f - pc->damage * 0.45f) * (1.0f - pc->speed / (55.0f * (1.0f - pc->damage * 0.5f))) * dt;
  }
  pc->speed -= pc->speed * (0.05f + fabsf(pc->speed) * 0.0012f) * dt;   /* rolling and air drag */
  if (!thr && !brk && fabsf(pc->speed) < 0.3f) pc->speed = 0;
  pc->steer = approach(pc->steer, clampf(in->lx + (pc->damage > 0.6f ? 0.08f : 0), -1, 1), dt * (fabsf(in->lx) > fabsf(pc->steer) ? 3.0f : 5.0f));   /* a bent car pulls to one side */
  if (hand) pc->speed = approach(pc->speed, 0, 6.0f * dt);
  float ang = pc->steer * 0.6f / (1.0f + fabsf(pc->speed) * 0.04f);
  float turn = pc->speed * tanf(ang) / 2.7f;
  /* grip: the tyres can only push the car sideways so hard; more with the handbrake on and at speed */
  float want_slide = -turn * fabsf(pc->speed) * 0.08f * (hand ? 3.0f : 1.0f);
  float grip = hand ? 1.2f : (fabsf(pc->speed) > 20 ? 4.0f : 7.0f);
  pc->slide += (want_slide - pc->slide) * clampf(grip * dt, 0, 1);
  if (hand && fabsf(pc->speed) > 4) turn *= 1.6f;                           /* handbrake turn: the back steps out */
  pc->yaw = wrapa(pc->yaw - turn * dt);
  float fx = fwdx(pc->yaw), fz = fwdz(pc->yaw), rx = -fz, rz = fx;
  pc->p.x += (fx * pc->speed + rx * pc->slide) * dt; pc->p.z += (fz * pc->speed + rz * pc->slide) * dt;
  audio_set_skid(clampf((fabsf(pc->slide) - 1.5f) / 4.0f + (hand && fabsf(pc->speed) > 3 ? 0.5f : 0), 0, 1));

  /* bumps: buildings, trees and other cars */
  int k, hit = 0;
  for (k = -1; k <= 1; k += 2) {
    float cx = pc->p.x + fx * 1.4f * k, cz = pc->p.z + fz * 1.4f * k, ox = cx, oz = cz;
    if (world_collide(&cx, &cz, 0.95f, 0.3f)) { pc->p.x += cx - ox; pc->p.z += cz - oz; hit = 1; }
  }
  for (k = 0; k < MAX_CARS; k++) {
    Car *c = &G.cars[k];
    if (!c->active) continue;
    float cpx = c->p.x, cpz = c->p.z;
    if (c->kind == SV_BUS) {   /* a bus is long: test against the nearest point along it */
      float t = clampf((pc->p.x - c->p.x) * fwdx(c->yaw) + (pc->p.z - c->p.z) * fwdz(c->yaw), -4.5f, 4.5f);
      cpx += fwdx(c->yaw) * t; cpz += fwdz(c->yaw) * t;
    }
    float dx = pc->p.x - cpx, dz = pc->p.z - cpz, d = sqrtf(dx * dx + dz * dz);
    if (d < 2.6f && d > 1e-3f) {
      /* PIT: nudge a fleeing car's back corner while alongside it, at speed */
      float cfx = fwdx(c->yaw), cfz = fwdz(c->yaw), along = dx * cfx + dz * cfz, lat = fabsf(dx * -cfz + dz * cfx);
      if (c->state == CS_FLEE && along < 0.3f && lat > 0.6f && pc->speed > 6 && fabsf(wrapa(pc->yaw - c->yaw)) < 0.8f) car_pit(k);
      pc->p.x = cpx + dx / d * 2.6f; pc->p.z = cpz + dz / d * 2.6f; hit = 1;
      if (fabsf(pc->speed) > 4) c->damage = fminf(1, c->damage + fabsf(pc->speed) * 0.03f);
    }
  }
  for (k = 0; k < MAX_PEDS; k++) {
    Ped *pd = &G.peds[k];
    if (!pd->active || pd->state == PS_DOWN) continue;
    int j;
    for (j = -1; j <= 1; j++) {
      float ox = pc->p.x + fx * 1.4f * j, oz = pc->p.z + fz * 1.4f * j;
      if (dist2d(ox, oz, pd->p.x, pd->p.z) > 1.25f) continue;
      if (fabsf(pc->speed) > 2.5f) {
        ped_knock(k, pc->p.x, pc->p.z);
        G.reputation -= 10; G.complaints++;
        pc->speed *= 0.5f; G.cam_shake = 0.5f;
        radio_say("Dispatch: 31-14, a pedestrian was hit by your car. Ambulance sent. Drive carefully.");
      }
      break;
    }
  }
  if (hit) pc->slide *= 0.3f;
  if (hit && fabsf(pc->speed) > 3) {
    G.cam_shake = fminf(0.6f, fabsf(pc->speed) * 0.03f);
    pc->damage = fminf(1, pc->damage + fabsf(pc->speed) * 0.012f);
    pc->speed *= 0.45f;
  }
  /* the station's garage fixes the car if you stop in the bay for a few seconds */
  if (pc->damage > 0 && fabsf(pc->speed) < 0.5f && dist2d(pc->p.x, pc->p.z, STATION_X, STATION_Z) < 5) {
    pc->repair_t += dt;
    if (pc->repair_t > 4) { pc->damage = 0; pc->repair_t = 0; radio_say("Garage: 31-14 is fixed. Drive carefully."); }
  } else pc->repair_t = 0;

  if (pressed(BTN_SELECT)) { G.mdt_open = 1; if (G.mdt_page == MDT_BOOKING && pl->custody < 0) G.mdt_page = MDT_HOME; }
  if (pressed(BTN_DOWN)) radio_menu_open();
  if (pressed(BTN_CROSS) && booking_available() && fabsf(pc->speed) < 1) {
    G.mdt_open = 1; G.mdt_page = MDT_BOOKING; G.book_sel = 0; G.book_cursor = 0;
  }
  if (pressed(BTN_TRIANGLE) && fabsf(pc->speed) < 1.5f) { audio_horn(0); audio_set_engine(0, 0); audio_set_skid(0); pc->slide = 0; player_exit_car(); }
  pl->p = pc->p;
}

void player_update(const Input *in, float dt) {
  int gest = G.last_gesture;
  if (G.pl.in_car) in_car(in, dt, gest); else on_foot(in, dt, gest);
}
