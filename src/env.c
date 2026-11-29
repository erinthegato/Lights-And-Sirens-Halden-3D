/* Time of day and weather.
   - One real minute is 12 game minutes, so a full day takes two hours. The shift starts at 08:00.
   - Night is one full-screen multiply over the finished world (cheap: no lighting maths), after
     which lights are added on top: street lamps, headlights, tail lights and the blue lights.
     Glows are little fans whose edges fade to nothing, so they look soft without any texture.
   - Weather: clear, cloudy, rain or snow, changing every 7-14 minutes. Rain and snow are a few
     hundred streaks or flakes kept in a box around the camera; they also shorten the view. */
#include <stdlib.h>
#include "game.h"
#include "glinc.h"

enum { W_CLEAR, W_CLOUDY, W_RAIN, W_SNOW };
static int weather = W_CLEAR;
static float weather_t = 480, precip, cloud;

typedef struct { float x, y, z; uint8_t r, g, b, a; } EV;
#define EV_MAX 9000
static EV ev[EV_MAX];
static int nev;

float env_hours(void) { return fmodf(8.0f + G.time * 12.0f / 3600.0f, 24.0f); }
static float daylight(void) { float s = sinf((env_hours() - 5.5f) / 15.5f * PI); return clampf(s * 2.5f, 0, 1); }
float env_ambient(void) { return (0.28f + 0.72f * daylight()) * (1.0f - 0.16f * cloud); }
float env_fog_mult(void) { return 1.0f - (weather == W_SNOW ? 0.4f : 0.25f) * precip; }
int env_weather(void) { return weather; }
const char *env_weather_name(void) { static const char *N[4] = {"Clear", "Cloudy", "Rain", "Snow"}; return N[weather]; }

void env_update(float dt) {
  weather_t -= dt;
  if (weather_t <= 0) {
    int r = rand() % 100;
    weather = r < 45 ? W_CLEAR : r < 70 ? W_CLOUDY : r < 88 ? W_RAIN : W_SNOW;
    weather_t = 420 + rand() % 420;
  }
  precip = approach(precip, (weather == W_RAIN || weather == W_SNOW) ? 1.0f : 0.0f, dt * 0.04f);
  cloud = approach(cloud, weather == W_CLEAR ? 0.0f : 1.0f, dt * 0.04f);
  audio_set_rain(weather == W_RAIN ? precip : 0);
}

void env_set(int w, float hours) {   /* for tests and debugging */
  weather = w; precip = cloud = (w == W_CLEAR ? 0 : 1); if (w == W_CLOUDY) precip = 0;
  G.time = (hours - 8.0f + (hours < 8 ? 24 : 0)) * 3600.0f / 12.0f;
}

/* the colour the sky should end up; the clear colour is this divided by the night multiply */
void env_sky(float *rgb) {
  float l = daylight();
  float day[3] = {0.66f, 0.77f, 0.85f}, grey[3] = {0.58f, 0.62f, 0.66f}, snow[3] = {0.80f, 0.83f, 0.86f}, night[3] = {0.05f, 0.08f, 0.14f};
  int i;
  for (i = 0; i < 3; i++) {
    float d = day[i] + ((weather == W_SNOW ? snow[i] : grey[i]) - day[i]) * cloud;
    rgb[i] = night[i] + (d - night[i]) * l;
  }
  float dusk = (l > 0 && l < 0.7f) ? sinf(l / 0.7f * PI) * (1 - cloud) : 0;   /* orange evenings */
  rgb[0] += 0.28f * dusk; rgb[1] += 0.07f * dusk; rgb[2] -= 0.05f * dusk;
  float a = env_ambient();
  for (i = 0; i < 3; i++) rgb[i] = clampf(rgb[i] / a, 0, 1);
}

void env_draw_darken(void) {
  float a = env_ambient();
  if (a > 0.985f) return;
  float r = clampf(a * 0.92f, 0, 1), g = clampf(a * 0.97f, 0, 1), b = clampf(a * 1.12f, 0, 1);
  float q[12] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
  uint8_t c[16]; int i;
  for (i = 0; i < 4; i++) { c[i * 4] = (uint8_t)(r * 255); c[i * 4 + 1] = (uint8_t)(g * 255); c[i * 4 + 2] = (uint8_t)(b * 255); c[i * 4 + 3] = 255; }
  M4 id = m4_id();
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(id.m);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(id.m);
  glDisable(GL_DEPTH_TEST); glDisable(GL_FOG); glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND); glBlendFunc(GL_ZERO, GL_SRC_COLOR);   /* framebuffer x colour */
  glVertexPointer(3, GL_FLOAT, 0, q);
  glColorPointer(4, GL_UNSIGNED_BYTE, 0, c);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m);
}

static void put(V3 p, float r, float g, float b, float a) {
  if (nev >= EV_MAX) return;
  EV *e = &ev[nev++];
  e->x = p.x; e->y = p.y; e->z = p.z;
  e->r = (uint8_t)(clampf(r, 0, 1) * 255); e->g = (uint8_t)(clampf(g, 0, 1) * 255); e->b = (uint8_t)(clampf(b, 0, 1) * 255); e->a = (uint8_t)(clampf(a, 0, 1) * 255);
}
/* a soft round glow: bright middle, see-through edge. ax/ay are the two directions of its plane */
static void glow(V3 c, V3 ax, V3 ay, float rad, float r, float g, float b, float a) {
  int i;
  if (a < 0.01f) return;
  float fade = 1.0f - clampf(dist2d(c.x, c.z, G.eye.x, G.eye.z) / G.fog_end, 0, 1);
  a *= fade;
  for (i = 0; i < 8; i++) {
    float a0 = i * PI / 4, a1 = (i + 1) * PI / 4;
    put(c, r, g, b, a);
    put(vadd(c, vadd(vmul(ax, cosf(a0) * rad), vmul(ay, sinf(a0) * rad))), r, g, b, 0);
    put(vadd(c, vadd(vmul(ax, cosf(a1) * rad), vmul(ay, sinf(a1) * rad))), r, g, b, 0);
  }
}

static V3 car_point(V3 p, float yaw, float lx, float ly, float lz) {
  float fx = fwdx(yaw), fz = fwdz(yaw), rx = -fz, rz = fx;
  return v3(p.x + rx * lx - fx * lz, ly, p.z + rz * lx - fz * lz);
}

static void car_lights(V3 p, float yaw, float night, V3 cr, V3 cu, int own) {
  V3 gx = v3(1, 0, 0), gz = v3(0, 0, 1);
  if (night < 0.05f) return;
  if (!own) {
    glow(car_point(p, yaw, -0.66f, 0.74f, -2.4f), cr, cu, 0.45f, 1, 0.95f, 0.8f, night);
    glow(car_point(p, yaw, 0.66f, 0.74f, -2.4f), cr, cu, 0.45f, 1, 0.95f, 0.8f, night);
    glow(car_point(p, yaw, -0.7f, 0.74f, 2.4f), cr, cu, 0.3f, 1, 0.1f, 0.08f, night * 0.8f);
    glow(car_point(p, yaw, 0.7f, 0.74f, 2.4f), cr, cu, 0.3f, 1, 0.1f, 0.08f, night * 0.8f);
  }
  V3 f = v3(fwdx(yaw), 0, fwdz(yaw)), s = v3(-f.z, 0, f.x);
  glow(car_point(p, yaw, 0, 0.06f, -9.0f), vmul(f, 1.4f), s, 5.0f, 0.9f, 0.85f, 0.7f, night * 0.28f);   /* beam on the road */
  (void)gx; (void)gz;
}

void env_draw_lights(M4 view) {
  float night = 1.0f - daylight();
  night = clampf(night + cloud * 0.25f - 0.05f, 0, 1);
  V3 cr = v3(view.m[0], view.m[4], view.m[8]), cu = v3(view.m[1], view.m[5], view.m[9]);
  V3 gx = v3(1, 0, 0), gz = v3(0, 0, 1);
  int i, dx, dz, pcx = cfloor(G.eye.x), pcz = cfloor(G.eye.z);
  nev = 0;
  if (night > 0.05f) {
    for (dz = -VIEW_R; dz <= VIEW_R; dz++) for (dx = -VIEW_R; dx <= VIEW_R; dx++) {   /* street lamps */
      int cx = pcx + dx, cz = pcz + dz;
      if (!world_town(cx, cz)) continue;
      float x0 = cx * CHUNK, z0 = cz * CHUNK;
      if (world_ns(cx, cz)) {
        glow(v3(x0 + 9.9f, 4.02f, z0 + 30), cr, cu, 0.7f, 1, 0.85f, 0.55f, night);
        glow(v3(x0 + 8.5f, 0.06f, z0 + 30), gx, gz, 7.0f, 1, 0.8f, 0.5f, night * 0.26f);
      }
      if (world_ew(cx, cz)) {
        glow(v3(x0 + 30, 4.02f, z0 + 9.9f), cr, cu, 0.7f, 1, 0.85f, 0.55f, night);
        glow(v3(x0 + 30, 0.06f, z0 + 8.5f), gx, gz, 7.0f, 1, 0.8f, 0.5f, night * 0.26f);
      }
    }
    for (i = 0; i < MAX_CARS; i++) if (G.cars[i].active && G.cars[i].state != CS_PARKED) car_lights(G.cars[i].p, G.cars[i].yaw, night, cr, cu, 0);
    car_lights(G.pc.p, G.pc.yaw, night, cr, cu, G.pl.in_car);
  }
  for (i = 0; i < MAX_CARS; i++) {   /* backup unit's blue lights */
    Car *c = &G.cars[i];
    if (!c->active || c->kind != SV_BACKUP || !c->lights) continue;
    float ph = fmodf(G.time * 1.6f + i * 0.3f, 1.0f), fl = fmodf(G.time * 12.0f, 1.0f), k = 0.35f + 0.65f * night;
    if (fl < 0.55f) glow(car_point(c->p, c->yaw, ph < 0.5f ? -0.33f : 0.33f, 1.6f, 0.02f), cr, cu, 1.3f, 0.3f, 0.55f, 1, k);
  }
  for (i = 0; i < MAX_CARS; i++) {   /* indicators when turning, hazards when stopped */
    Car *c = &G.cars[i];
    if (!c->active || fmodf(G.time * 1.7f, 1.0f) > 0.5f) continue;
    int haz = c->state == CS_STOPPED || c->state == CS_PARKED || c->yield_t > 0, right = c->phase == 1 && c->nd == (c->d + 1) % 4, left = c->phase == 1 && c->nd == (c->d + 3) % 4;
    if (c->kind && c->kind != SV_BUS) haz = 0;
    if (c->kind == SV_BUS && c->stop_t > 0) haz = 1;
    if (right || haz) { glow(car_point(c->p, c->yaw, 0.85f, 0.78f, -2.3f), cr, cu, 0.25f, 1, 0.55f, 0.05f, 0.9f); glow(car_point(c->p, c->yaw, 0.85f, 0.78f, 2.3f), cr, cu, 0.25f, 1, 0.55f, 0.05f, 0.9f); }
    if (left || haz) { glow(car_point(c->p, c->yaw, -0.85f, 0.78f, -2.3f), cr, cu, 0.25f, 1, 0.55f, 0.05f, 0.9f); glow(car_point(c->p, c->yaw, -0.85f, 0.78f, 2.3f), cr, cu, 0.25f, 1, 0.55f, 0.05f, 0.9f); }
  }
  if (G.heli_t > 0 && night > 0.2f) {   /* helicopter searchlight */
    float tx = G.heli_p.x, tz = G.heli_p.z;
    if (G.heli_kind == 1 && G.heli_idx >= 0) { tx = G.peds[G.heli_idx].p.x; tz = G.peds[G.heli_idx].p.z; }
    if (G.heli_kind == 2 && G.heli_idx >= 0) { tx = G.cars[G.heli_idx].p.x; tz = G.cars[G.heli_idx].p.z; }
    glow(v3(tx, 0.08f, tz), gx, gz, 9.0f, 0.95f, 0.97f, 1, 0.45f * night);
    glow(G.heli_p, cr, cu, 1.2f, 1, 1, 1, night);
  }
  if (G.pc.lights) {   /* blue lights, also visible by day */
    float ph = fmodf(G.pc.flash * 1.6f, 1.0f), fl = fmodf(G.pc.flash * 12.0f, 1.0f);
    int on_l = ph < 0.5f && fl < 0.55f, on_r = ph >= 0.5f && fl < 0.55f;
    float k = 0.35f + 0.65f * night;
    float ly = G.car_type == 2 ? 2.46f : G.car_type == 1 ? 0.65f : 1.6f, lz = G.car_type == 2 ? 1.25f : G.car_type == 1 ? 2.36f : -0.02f;
    if (on_l) glow(car_point(G.pc.p, G.pc.yaw, -0.33f, ly, -lz), cr, cu, 1.3f, 0.3f, 0.55f, 1, k);
    if (on_r) glow(car_point(G.pc.p, G.pc.yaw, 0.33f, ly, -lz), cr, cu, 1.3f, 0.3f, 0.55f, 1, k);
    if (on_l || on_r) glow(v3(G.pc.p.x, 0.07f, G.pc.p.z), gx, gz, 10.0f, 0.2f, 0.4f, 1, 0.08f + 0.22f * night);
  }
  if (!nev) return;
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(view.m);
  glDisable(GL_CULL_FACE); glDisable(GL_FOG); glDepthMask(GL_FALSE);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);   /* light adds up */
  glVertexPointer(3, GL_FLOAT, sizeof(EV), &ev[0].x);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(EV), &ev[0].r);
  glDrawArrays(GL_TRIANGLES, 0, nev);
  glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_FOG); glEnable(GL_CULL_FACE);
}

static float h01(int i, int k) { uint32_t h = (uint32_t)i * 2654435761u + (uint32_t)k * 40503u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (h & 0xFFFF) / 65536.0f; }

/* smoke from damaged cars: grey puffs rising from the bonnet (normal blending) */
void env_draw_smoke(M4 view) {
  int i, k;
  V3 cr = v3(view.m[0], view.m[4], view.m[8]), cu = v3(view.m[1], view.m[5], view.m[9]);
  float a = env_ambient();
  nev = 0;
  for (i = -1; i < MAX_CARS; i++) {
    V3 p; float yaw, dmg;
    if (i < 0) { p = G.pc.p; yaw = G.pc.yaw; dmg = G.pc.damage; } else { if (!G.cars[i].active) continue; p = G.cars[i].p; yaw = G.cars[i].yaw; dmg = G.cars[i].damage; }
    if (dmg < 0.5f) continue;
    for (k = 0; k < 6; k++) {
      float t = fmodf(G.time * 0.7f + k / 6.0f + i * 0.13f, 1.0f);
      V3 c = car_point(p, yaw, sinf(k * 2.1f + G.time) * 0.3f, 1.0f + t * 2.5f, -1.8f);
      float g = (dmg > 0.8f ? 0.25f : 0.55f) * a;
      glow(c, cr, cu, 0.4f + t * 0.9f, g, g, g, (1 - t) * 0.5f);
    }
  }
  if (!nev) return;
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(view.m);
  glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glVertexPointer(3, GL_FLOAT, sizeof(EV), &ev[0].x);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(EV), &ev[0].r);
  glDrawArrays(GL_TRIANGLES, 0, nev);
  glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_CULL_FACE);
}

void env_draw_precip(M4 view) {
  if (precip < 0.03f || in_station(G.eye.x, G.eye.z)) return;   /* dry indoors */
  int snow = weather == W_SNOW, n = (int)((snow ? 600 : 750) * precip), i;
  float a = env_ambient(), t = G.time;
  V3 cr = v3(view.m[0], view.m[4], view.m[8]), cu = v3(view.m[1], view.m[5], view.m[9]);
  nev = 0;
  for (i = 0; i < n; i++) {
    float bx = h01(i, 1) * 30, bz = h01(i, 2) * 30, by = h01(i, 3) * 16;
    float x = fmodf(bx - G.eye.x, 30); if (x < 0) x += 30; x = G.eye.x + 15 - x;
    float z = fmodf(bz - G.eye.z, 30); if (z < 0) z += 30; z = G.eye.z + 15 - z;
    float fall = snow ? 1.3f : 10.0f;
    float y = fmodf(by - t * fall * (0.8f + h01(i, 4) * 0.4f), 16); if (y < 0) y += 16; y += G.eye.y - 5;
    if (snow) { x += sinf(t * 0.8f + i) * 0.4f; }
    if (G.pl.in_car) {   /* not inside the patrol car */
      float lx = x - G.pc.p.x, lz = z - G.pc.p.z;
      if (lx * lx + lz * lz < 7 && y < 1.6f) continue;
    }
    V3 p = v3(x, y, z);
    if (snow) {
      float s = 0.035f;
      V3 a0 = vsub(vsub(p, vmul(cr, s)), vmul(cu, s)), a1 = vadd(vsub(p, vmul(cu, s)), vmul(cr, s)), a2 = vadd(vadd(p, vmul(cr, s)), vmul(cu, s)), a3 = vsub(vadd(p, vmul(cu, s)), vmul(cr, s));
      float c = 0.95f * a + 0.05f;
      put(a0, c, c, c, 0.9f); put(a1, c, c, c, 0.9f); put(a2, c, c, c, 0.9f);
      put(a0, c, c, c, 0.9f); put(a2, c, c, c, 0.9f); put(a3, c, c, c, 0.9f);
    } else {
      V3 top = v3(x + 0.05f, y + 0.55f, z), w = vmul(cr, 0.012f);
      float c = 0.75f * a + 0.1f;
      put(vsub(p, w), c, c, c * 1.1f, 0.0f); put(vadd(p, w), c, c, c * 1.1f, 0.0f); put(vadd(top, w), c, c, c * 1.1f, 0.4f);
      put(vsub(p, w), c, c, c * 1.1f, 0.0f); put(vadd(top, w), c, c, c * 1.1f, 0.55f); put(vsub(top, w), c, c, c * 1.1f, 0.55f);
    }
  }
  if (!nev) return;
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(view.m);
  glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glVertexPointer(3, GL_FLOAT, sizeof(EV), &ev[0].x);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(EV), &ev[0].r);
  glDrawArrays(GL_TRIANGLES, 0, nev);
  glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_CULL_FACE);
}

/* the shift's weather, for the save file */
void env_get(float *v) { v[0] = (float)weather; v[1] = weather_t; v[2] = precip; v[3] = cloud; }
void env_put(const float *v) { weather = (int)v[0] & 3; weather_t = v[1]; precip = v[2]; cloud = v[3]; }
