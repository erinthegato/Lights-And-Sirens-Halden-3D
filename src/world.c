/* The open world: Halden built from 64 m chunks.
   - Chunks are generated from a hash of their grid position, so the town is the same every time
     and nothing has to be stored on the memory card.
   - A worker thread builds chunk meshes in the background (asset streaming); the main thread only
     uploads finished meshes to the GPU, a few per frame, so walking or driving never stutters.
   - Only chunks within VIEW_R of the player are kept; fog hides the edge of the loaded area.
   - Chunks behind the camera are skipped when drawing. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include "game.h"
#include "glinc.h"

const int DIRX[4] = {0, 1, 0, -1};
const int DIRZ[4] = {-1, 0, 1, 0};

/* ---------- layout rules ---------- */
static uint32_t hash2(int x, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + 1442695041u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
typedef struct { uint32_t s; } Rng;
static uint32_t rnext(Rng *r) { r->s ^= r->s << 13; r->s ^= r->s >> 17; r->s ^= r->s << 5; return r->s; }
static float rf(Rng *r) { return (rnext(r) & 0xFFFFFF) / 16777216.0f; }
static float rr(Rng *r, float a, float b) { return a + (b - a) * rf(r); }
static int mod3(int v) { return ((v % 3) + 3) % 3; }

int world_sweden(int cx, int cz) { return cz >= SWEDEN_Z && cz <= SWEDEN_Z + 6 && cx >= 2 && cx <= 11; }
int world_town(int cx, int cz) { return cx >= -6 && cx <= 6 && cz >= -6 && cz < WATER_Z; }

int world_kind(int cx, int cz) {
  if (cx == BORDER_CX && cz == SWEDEN_Z) return K_CUSTOMS;
  if (world_sweden(cx, cz)) return (hash2(cx, cz) % 3 == 0) ? K_FIELD : K_FOREST;
  if (cz >= WATER_Z) return K_WATER;
  if (cx == 0 && cz == 0) return K_POLICE;
  if (cx == 2 && cz == -2) return K_CHURCH;
  if (cx == RIVER_CX && cz >= -14) return K_RIVER;
  if (cx >= 4 && cx <= 5 && cz >= -3 && cz <= -2) return K_FORTRESS;
  uint32_t h = hash2(cx, cz);
  if (!world_town(cx, cz)) return (h % 4 == 0) ? K_FIELD : K_FOREST;
  int d = abs(cx) + abs(cz), r = (h >> 8) % 10;
  if (d <= 3) return r < 4 ? K_SHOPS : r < 7 ? K_FLATS : r < 9 ? K_HOUSES : K_PARK;
  return r < 6 ? K_HOUSES : r < 8 ? K_FLATS : K_PARK;
}
int world_ns(int cx, int cz) {
  if (cx == BORDER_CX && cz >= WATER_Z && cz <= SWEDEN_Z + 6) return 1;   /* the E6 over Svinesund */
  if (world_sweden(cx, cz)) return mod3(cx) == 0;
  if (cz >= WATER_Z) return 0;
  if (cx == 5 && (cz == -3 || cz == -2)) return 0;      /* the fortress hill */
  if (world_town(cx, cz)) return 1;
  return mod3(cx) == 0;
}
int world_ew(int cx, int cz) {
  if (world_sweden(cx, cz)) return mod3(cz) == 0 && cz > SWEDEN_Z;
  if (cz > WATER_Z) return 0;
  if (cz == WATER_Z) return cx >= -6 && cx <= 6;      /* the harbour front */
  if (cz == -2 && (cx == 4 || cx == 5)) return 0;      /* the fortress hill */
  if (world_town(cx, cz)) return 1;
  return mod3(cz) == 0;
}
int world_exit(int ix, int iz, int d) {
  switch (d) {
  case 0: return world_ns(ix, iz - 1);
  case 1: return world_ew(ix, iz);
  case 2: return world_ns(ix, iz);
  default: return world_ew(ix - 1, iz);
  }
}

/* street names (made up for the game, Halden-flavoured) */
static const char *NS_NAMES[13] = {"Rokkeveien", "Busterudgata", "Festningsgata", "Kirkegata", "Walkers gate",
  "Torggata", "Storgata", "Jernbanegata", "Kongens gate", "Prinsens gate", "Os alle", "Tistedalsgata", "Brattsbergveien"};
static const char *EW_NAMES[11] = {"Torpumveien", "Iddeveien", "Gimleveien", "Saugbrugsveien", "Svinesundsveien",
  "Kongsveien", "Tollbugata", "Sorhalden", "Langbrygga", "Strandgata", "Kongens brygge"};
const char *world_ns_name(int cx) { if (cx >= -6 && cx <= 6) return NS_NAMES[cx + 6]; return (mod3(cx) == 0 && (cx / 3) % 2) ? "Fylkesvei 21" : "Skogveien"; }
const char *world_ew_name(int cz) { if (cz >= -6 && cz <= WATER_Z) return EW_NAMES[cz + 6]; return "Bygdeveien"; }
const char *world_street_at(float x, float z) {
  int cx = cfloor(x), cz = cfloor(z);
  float lx = x - cx * CHUNK, lz = z - cz * CHUNK;
  float dns = fabsf(lx - 6.0f), dew = fabsf(lz - 6.0f);
  if (lx > 38) dns = fabsf(lx - 70.0f);
  if (lz > 38) dew = fabsf(lz - 70.0f);
  int nx = lx > 38 ? cx + 1 : cx, nz = lz > 38 ? cz + 1 : cz;
  return dns < dew ? world_ns_name(nx) : world_ew_name(nz);
}

/* ---------- chunk building ---------- */
#define MAX_BOX 56
typedef struct { float x0, z0, x1, z1, h; } Box;
enum { SL_FREE, SL_QUEUED, SL_BUILDING, SL_READY, SL_LIVE };
typedef struct { int cx, cz, state, nbox; MeshB mb, mbd, mbn; Model model, detail, night; Box box[MAX_BOX]; } Slot;
/* small details (windows, signs, text, lane paint, parked cars) go in a second mesh that is only
   drawn up close: the worker thread is the only one building meshes, so a plain pointer will do */
static MeshB *DET, *NIGHT;   /* NIGHT: windows that light up after dark, drawn after the darkening */
#define NSLOT 100
static Slot slots[NSLOT];

static void add_box(Slot *s, float x0, float z0, float x1, float z1, float h) {
  if (s->nbox >= MAX_BOX) return;
  Box *b = &s->box[s->nbox++];
  b->x0 = x0; b->z0 = z0; b->x1 = x1; b->z1 = z1; b->h = h;
}

#define ASPH 0x46494E
#define LINE 0xE6E6DC
#define CURB 0xB2B0A8
#define GRASS 0x6E9A4E

static const uint32_t WOOD[6] = {0xA83A2C, 0xE2BE58, 0xF0EDE4, 0xC99D56, 0x7F9BA6, 0x6E8B5B};
static const uint32_t ROOF[4] = {0x3B3B3E, 0x6B2E26, 0x4A4F57, 0x2F3A33};

static void tree_pine(MeshB *b, Slot *s, float x, float z, float k, Rng *r) {
  uint32_t g = (rnext(r) & 1) ? 0x2E5A33 : 0x3A6B3A;
  mb_box(b, x - 0.2f * k, 0, z - 0.2f * k, x + 0.2f * k, 1.6f * k, z + 0.2f * k, 0x5C4030);
  mb_cone(b, x, z, 1.1f * k, 2.1f * k, 3.0f * k, g, 6);
  mb_cone(b, x, z, 2.9f * k, 1.6f * k, 2.7f * k, g, 6);
  mb_cone(b, x, z, 4.6f * k, 1.0f * k, 2.3f * k, g, 5);
  add_box(s, x - 0.35f, z - 0.35f, x + 0.35f, z + 0.35f, 6);
}
static void tree_round(MeshB *b, Slot *s, float x, float z, float k, int birch) {
  mb_box(b, x - 0.17f * k, 0, z - 0.17f * k, x + 0.17f * k, 2.4f * k, z + 0.17f * k, birch ? 0xE4E1D8 : 0x6A4A34);
  uint32_t g = birch ? 0x8DB45A : 0x5E8F3F;
  mb_cone(b, x, z, 2.3f * k, 1.9f * k, 2.4f * k, g, 7);
  mb_cone(b, x, z, 2.3f * k, 1.9f * k, -1.3f * k, g, 7);
  add_box(s, x - 0.3f, z - 0.3f, x + 0.3f, z + 0.3f, 6);
}
static void parked_car(MeshB *b_unused, Slot *s, float x, float z, int along_x, uint32_t col) {
  MeshB *b = DET; (void)b_unused;
  float hl = 2.2f, hw = 0.9f;
  float ax = along_x ? hl : hw, az = along_x ? hw : hl;
  mb_box(b, x - ax, 0.3f, z - az, x + ax, 0.9f, z + az, col);
  float cx = along_x ? 1.25f : 0.8f, cz = along_x ? 0.8f : 1.25f;
  mb_box(b, x - cx, 0.9f, z - cz, x + cx, 1.42f, z + cz, 0x2C3540);
  mb_box(b, x - ax + 0.1f, 0, z - az + 0.1f, x + ax - 0.1f, 0.3f, z + az - 0.1f, 0x1C1C1C);
  add_box(s, x - ax, z - az, x + ax, z + az, 1.5f);
}
/* windows in a row on one face of a box */
static void window_row(MeshB *b_unused, int face, float plane, float a0, float a1, float y, float h, float spacing, uint32_t pane, int frame) {
  int n = (int)((a1 - a0) / spacing), k;
  (void)b_unused;
  if (n < 1) return;
  float step = (a1 - a0) / n, off = (face == 0 || face == 2) ? 0.02f : -0.02f;
  for (k = 0; k < n; k++) {
    float c = a0 + step * (k + 0.5f);
    if (frame) mb_panel(DET, face, plane + off, c - 0.68f, c + 0.68f, y - 0.1f, y + h + 0.1f, 0xF4F2EC);
    mb_panel(DET, face, plane + off * 2, c - 0.55f, c + 0.55f, y, y + h, pane);
    uint32_t hh = (uint32_t)(int)(c * 7.3f + y * 13.1f + plane * 3.7f) * 2654435761u;
    if ((hh >> 24) % 100 < 38)   /* about a third of the windows have the lights on */
      mb_panel(NIGHT, face, plane + off * 3, c - 0.55f, c + 0.55f, y, y + h, (hh >> 8) % 3 ? 0xFFD98C : 0xC8D8FF);
  }
}

static void gen_houses(Slot *s, MeshB *b, float x0, float z0, Rng *r) {
  int i, j;
  for (j = 0; j < 2; j++) for (i = 0; i < 2; i++) {
    float px = x0 + 12 + i * 26, pz = z0 + 12 + j * 26;
    if (rf(r) < 0.12f) { tree_round(b, s, px + 13, pz + 13, rr(r, 0.9f, 1.3f), rf(r) < 0.4f); continue; }
    float w = rr(r, 8, 12), d = rr(r, 7, 9.5f), wh = rr(r, 5.2f, 6.4f);
    float hx = px + (26 - w) * 0.5f + rr(r, -2, 2);
    float hz = j == 0 ? pz + 4 : pz + 26 - 4 - d;
    uint32_t wall = WOOD[rnext(r) % 6], roof = ROOF[rnext(r) % 4];
    mb_box(b, hx, 0, hz, hx + w, wh, hz + d, wall);
    mb_gable(b, hx, hz, hx + w, hz + d, wh, rr(r, 2.3f, 3.1f), roof, wall, 0);
    mb_box(b, hx + w * 0.7f, wh + 1.0f, hz + d * 0.4f, hx + w * 0.7f + 0.7f, wh + 2.8f, hz + d * 0.4f + 0.7f, 0x7A3B30);
    int sf = j == 0 ? 1 : 0, bf = j == 0 ? 0 : 1;
    float spl = j == 0 ? hz : hz + d, bpl = j == 0 ? hz + d : hz;
    window_row(b, sf, spl, hx + 0.5f, hx + w - 0.5f, 1.0f, 1.2f, 2.8f, 0x324456, 1);
    if (wh > 5.5f) window_row(b, sf, spl, hx + 0.5f, hx + w - 0.5f, 3.5f, 1.1f, 2.8f, 0x324456, 1);
    window_row(b, bf, bpl, hx + 1, hx + w - 1, 1.0f, 1.2f, 3.5f, 0x324456, 1);
    window_row(b, 2, hx + w, hz + 1, hz + d - 1, 1.0f, 1.2f, 4.0f, 0x324456, 1);
    window_row(b, 3, hx, hz + 1, hz + d - 1, 3.4f, 1.1f, 4.0f, 0x324456, 1);
    float dc = hx + w * 0.3f, off = sf == 0 ? 0.03f : -0.03f;
    mb_panel(b, sf, spl + off, dc - 0.55f, dc + 0.55f, 0, 2.1f, 0x5A3A28);
    add_box(s, hx, hz, hx + w, hz + d, wh + 3);
    /* hedge along the street, with a gap for the path */
    float ez = j == 0 ? pz + 0.6f : pz + 25.4f;
    mb_box(b, px + 1, 0, ez - 0.4f, dc - 1.2f, 0.9f, ez + 0.4f, 0x3F6E36);
    mb_box(b, dc + 1.2f, 0, ez - 0.4f, px + 25, 0.9f, ez + 0.4f, 0x3F6E36);
    if (rf(r) < 0.6f) tree_round(b, s, px + (i ? 4 : 22), pz + (j ? 4 : 22), rr(r, 0.8f, 1.2f), rf(r) < 0.5f);
    if (rf(r) < 0.35f) parked_car(b, s, hx + w + 2.5f > px + 24 ? hx - 2.5f : hx + w + 2.5f, hz + d * 0.5f, 0, WOOD[rnext(r) % 6]);
  }
}

static void gen_flats(Slot *s, MeshB *b, float x0, float z0, Rng *r) {
  static const uint32_t WALL[4] = {0xD8D2C4, 0xB9B3A8, 0xB8664A, 0x8E9AA3};
  int towers = rf(r) < 0.5f, t;
  mb_ground(b, x0 + 13, z0 + 13, x0 + 63, z0 + 63, 0.01f, 0x8F8D86);
  for (t = 0; t < (towers ? 2 : 1); t++) {
    float bx0, bz0, bx1, bz1;
    if (towers) { bx0 = x0 + (t ? 40 : 16); bz0 = z0 + (t ? 40 : 16); bx1 = bx0 + 18; bz1 = bz0 + 18; }
    else { bx0 = x0 + 16; bz0 = z0 + 17; bx1 = x0 + 60; bz1 = z0 + 31; }
    int floors = 3 + rnext(r) % 3, f;
    float h = floors * 3.0f;
    uint32_t wall = WALL[rnext(r) % 4];
    mb_box(b, bx0, 0, bz0, bx1, h, bz1, wall);
    mb_box(b, bx0 - 0.2f, h, bz0 - 0.2f, bx1 + 0.2f, h + 0.5f, bz1 + 0.2f, 0x5B5B5B);
    for (f = 0; f < floors; f++) {
      float y = f * 3.0f + 1.0f;
      uint32_t pane = (f + t) % 3 == 1 ? 0x6F879B : 0x34475A;
      window_row(b, 0, bz1, bx0 + 1, bx1 - 1, y, 1.4f, 3.0f, pane, 0);
      window_row(b, 1, bz0, bx0 + 1, bx1 - 1, y, 1.4f, 3.0f, pane, 0);
      window_row(b, 2, bx1, bz0 + 1, bz1 - 1, y, 1.4f, 3.0f, pane, 0);
      window_row(b, 3, bx0, bz0 + 1, bz1 - 1, y, 1.4f, 3.0f, pane, 0);
    }
    float dc = (bx0 + bx1) * 0.5f;
    mb_panel(b, 1, bz0 - 0.05f, dc - 1.0f, dc + 1.0f, 0, 2.3f, 0x2A2F35);
    add_box(s, bx0, bz0, bx1, bz1, h + 1);
  }
  if (!towers) {
    int k;
    for (k = 0; k < 5; k++) if (rf(r) < 0.55f) parked_car(b, s, x0 + 18 + k * 9, z0 + 44, 0, WOOD[rnext(r) % 6]);
    tree_round(b, s, x0 + 20, z0 + 58, 1.1f, 1);
    tree_round(b, s, x0 + 52, z0 + 57, 1.0f, 0);
  }
}

static void gen_shops(Slot *s, MeshB *b, float x0, float z0, Rng *r) {
  static const char *NAMES[10] = {"BAKERI", "KIOSK", "APOTEK", "KAFE", "SPORT", "BLOMSTER", "BOKHANDEL", "FRISOR", "BUTIKK", "PIZZA"};
  static const uint32_t AWN[5] = {0xB8312F, 0x2F6A8C, 0x3E7B47, 0xC9862C, 0x5E3B78};
  static const uint32_t WALL[5] = {0xE7DCC4, 0xC9B79A, 0xA9553F, 0xD9C27A, 0x8FA7B0};
  int row;
  mb_ground(b, x0 + 12, z0 + 12, x0 + 64, z0 + 64, 0.01f, 0x9C9A92);
  for (row = 0; row < 2; row++) {
    if (row == 1 && rf(r) < 0.4f) break;
    float x = x0 + 13, bz0 = row ? z0 + 49 : z0 + 13, bz1 = row ? z0 + 63 : z0 + 27;
    int face = row ? 0 : 1;
    float pl = row ? bz1 : bz0, off = row ? 0.03f : -0.03f;
    while (x < x0 + 60) {
      float w = rr(r, 11, 16);
      if (x + w > x0 + 63) w = x0 + 63 - x;
      if (w < 6) break;
      int floors = 2 + rnext(r) % 2;
      float h = floors * 3.2f;
      uint32_t wall = WALL[rnext(r) % 5], awn = AWN[rnext(r) % 5];
      mb_box(b, x, 0, bz0, x + w, h, bz1, wall);
      mb_box(b, x - 0.1f, h, bz0 - 0.1f, x + w + 0.1f, h + 0.6f, bz1 + 0.1f, 0x5A5A5A);
      mb_panel(b, face, pl + off, x + 0.8f, x + w - 0.8f, 0.4f, 2.7f, 0x6F8796);          /* shop window */
      float az0 = row ? bz1 : bz0 - 1.4f, az1 = row ? bz1 + 1.4f : bz0;                  /* awning */
      mb_box(b, x + 0.5f, 2.8f, az0, x + w - 0.5f, 3.1f, az1, awn);
      mb_panel(b, face, pl + off, x + 1.0f, x + w - 1.0f, 3.25f, 4.05f, 0x2B2B2B);       /* name board */
      mb_text(DET, face, pl + off * 2, x + w * 0.5f, 3.95f, 0.1f, NAMES[rnext(r) % 10], 0xF2E7C9);
      int f;
      for (f = 1; f < floors; f++) window_row(b, face, pl, x + 0.5f, x + w - 0.5f, f * 3.2f + 0.9f, 1.4f, 2.6f, 0x34475A, 1);
      add_box(s, x, bz0, x + w, bz1, h + 1);
      x += w;
    }
  }
  tree_round(b, s, x0 + 24, z0 + 38, 1.0f, 0);
  tree_round(b, s, x0 + 50, z0 + 38, 1.0f, 1);
  mb_box(b, x0 + 33, 0, z0 + 37.6f, x0 + 37, 0.5f, z0 + 38.4f, 0x6A4A34);   /* bench */
}

static void gen_park(Slot *s, MeshB *b, float x0, float z0, Rng *r) {
  int k;
  mb_ground(b, x0 + 36.5f, z0 + 12, x0 + 39.5f, z0 + 64, 0.012f, 0xC9B98F);
  mb_ground(b, x0 + 12, z0 + 36.5f, x0 + 64, z0 + 39.5f, 0.012f, 0xC9B98F);
  mb_cone(b, x0 + 38, z0 + 38, 0, 3.4f, 0.6f, 0x9E9C94, 8);                   /* fountain */
  mb_box(b, x0 + 37.6f, 0, z0 + 37.6f, x0 + 38.4f, 2.0f, z0 + 38.4f, 0xA9A79F);
  add_box(s, x0 + 35, z0 + 35, x0 + 41, z0 + 41, 1);
  for (k = 0; k < 14; k++) {
    float x = rr(r, x0 + 15, x0 + 61), z = rr(r, z0 + 15, z0 + 61);
    if (fabsf(x - (x0 + 38)) < 4 || fabsf(z - (z0 + 38)) < 4) continue;
    if (rf(r) < 0.35f) tree_pine(b, s, x, z, rr(r, 0.8f, 1.2f), r); else tree_round(b, s, x, z, rr(r, 0.8f, 1.3f), rf(r) < 0.4f);
  }
  mb_box(b, x0 + 33, 0, z0 + 35.3f, x0 + 35.5f, 0.5f, z0 + 35.9f, 0x6A4A34);
  mb_box(b, x0 + 40.5f, 0, z0 + 40.1f, x0 + 43, 0.5f, z0 + 40.7f, 0x6A4A34);
}

static void gen_police(Slot *s, MeshB *b, float x0, float z0) {
  int f;
  mb_ground(b, x0 + 12, z0 + 12, x0 + 64, z0 + 34, 0.02f, ASPH);
  for (f = 0; f < 6; f++) mb_ground(b, x0 + 40 + f * 3.5f, z0 + 14, x0 + 40.15f + f * 3.5f, z0 + 20, 0.03f, LINE);
  /* booking bay: yellow box, under the station's sally port */
  float bx = STATION_X, bz = STATION_Z;
  mb_ground(b, bx - 3, bz - 5, bx + 3, bz - 4.8f, 0.03f, 0xE8C21E);
  mb_ground(b, bx - 3, bz + 4.8f, bx + 3, bz + 5, 0.03f, 0xE8C21E);
  mb_ground(b, bx - 3, bz - 5, bx - 2.8f, bz + 5, 0.03f, 0xE8C21E);
  mb_ground(b, bx + 2.8f, bz - 5, bx + 3, bz + 5, 0.03f, 0xE8C21E);
  mb_box(b, bx - 3.5f, 4.2f, bz - 6, bx + 3.5f, 4.6f, z0 + 34, 0x5B5F66);                  /* sally port roof */
  mb_box(b, bx - 3.5f, 0, bz - 6, bx - 3.2f, 4.2f, bz - 5.7f, 0x5B5F66);
  mb_box(b, bx + 3.2f, 0, bz - 6, bx + 3.5f, 4.2f, bz - 5.7f, 0x5B5F66);
  float sx0 = x0 + 16, sz0 = z0 + 34, sx1 = x0 + 60, sz1 = z0 + 56, h = 9.6f;
  mb_box(b, sx0, 0, sz0, sx1, h, sz1, 0xEDEDE8);
  mb_box(b, sx0 - 0.2f, h, sz0 - 0.2f, sx1 + 0.2f, h + 0.5f, sz1 + 0.2f, 0x4A4D52);
  mb_panel(b, 1, sz0 - 0.03f, sx0, sx1, 6.6f, 7.4f, 0x1B3A6B);                           /* blue band */
  mb_panel(b, 0, sz1 + 0.03f, sx0, sx1, 6.6f, 7.4f, 0x1B3A6B);
  mb_panel(b, 1, sz0 - 0.04f, x0 + 41, x0 + 54, 7.75f, 9.45f, 0x1B3A6B);
  mb_text(b, 1, sz0 - 0.05f, x0 + 47.5f, 9.3f, 0.2f, "POLITI", 0xFFFFFF);
  mb_text(DET, 1, sz0 - 0.05f, x0 + 47.5f, 3.1f, 0.06f, "HALDEN POLITISTASJON", 0x1B3A6B);
  for (f = 0; f < 3; f++) {
    window_row(b, 1, sz0, sx0 + 1, sx0 + 11, f * 3.2f + 1.0f, 1.4f, 2.8f, 0x34475A, 0);
    window_row(b, 1, sz0, x0 + 36, sx1 - 1, f * 3.2f + 1.0f, 1.4f, 2.8f, 0x34475A, 0);
    window_row(b, 0, sz1, sx0 + 1, sx1 - 1, f * 3.2f + 1.0f, 1.4f, 3.0f, 0x34475A, 0);
  }
  mb_panel(b, 1, sz0 - 0.04f, x0 + 44, x0 + 51, 0, 2.6f, 0x5C7A8E);                      /* glass doors */
  mb_panel(b, 1, sz0 - 0.04f, bx - 2.5f, bx + 2.5f, 0, 3.8f, 0x3B3F44);                  /* garage door */

  /* ---- inside: lobby, booking room, cells, locker room. The outer box faces outwards, so from
     inside it is invisible and these rooms show instead; walls are separate boxes you can't pass. */
  const uint32_t WALL = 0xE4E1D8, FLOOR = 0xB9B4A8, TRIM = 0x1B3A6B;
  float ih = 3.2f, t = 0.3f;
  mb_ground(b, sx0 + t, sz0 + t, sx1 - t, sz1 - t, 0.012f, FLOOR);
  mb_quad(b, v3(sx0, ih, sz0), v3(sx1, ih, sz0), v3(sx1, ih, sz1), v3(sx0, ih, sz1), 0xD8D6D0);     /* ceiling, seen from below */
#define IWALL(ax0, az0, ax1, az1) do { mb_box(b, x0 + (ax0), 0, z0 + (az0), x0 + (ax1), ih, z0 + (az1), WALL); add_box(s, x0 + (ax0), z0 + (az0), x0 + (ax1), z0 + (az1), 10); } while (0)
  /* outer walls from the inside, with the front door and the garage door open */
  IWALL(16, 34, 27.5f, 34.3f); IWALL(32.5f, 34, 44, 34.3f); IWALL(51, 34, 60, 34.3f);
  mb_box(b, bx - 2.5f, 2.6f, sz0, bx + 2.5f, ih, sz0 + t, WALL); mb_box(b, x0 + 44, 2.6f, sz0, x0 + 51, ih, sz0 + t, WALL);
  IWALL(16, 55.7f, 60, 56); IWALL(16, 34, 16.3f, 56); IWALL(59.7f, 34, 60, 56);
  /* rooms */
  IWALL(36, 34.3f, 36.2f, 40); IWALL(36, 42, 36.2f, 45);                       /* booking | lobby, door at z 40-42 */
  mb_box(b, x0 + 36, 2.3f, z0 + 40, x0 + 36.2f, ih, z0 + 42, WALL);
  IWALL(16.3f, 45, 26, 45.2f); IWALL(28, 45, 50, 45.2f); IWALL(52, 45, 59.7f, 45.2f);   /* doors to cells and lockers */
  mb_box(b, x0 + 26, 2.3f, z0 + 45, x0 + 28, ih, z0 + 45.2f, WALL); mb_box(b, x0 + 50, 2.3f, z0 + 45, x0 + 52, ih, z0 + 45.2f, WALL);
  IWALL(36, 45.2f, 36.2f, 55.7f);
  mb_panel(b, 0, z0 + 34.31f, x0 + 16.3f, x0 + 59.7f, 1.0f, 1.12f, TRIM);         /* blue stripe round the walls */
  mb_panel(b, 1, z0 + 55.69f, x0 + 16.3f, x0 + 59.7f, 1.0f, 1.12f, TRIM);
  /* booking desk and its terminal (the screen is drawn by the MDT code) */
  mb_box(b, x0 + 20, 0, z0 + 39, x0 + 26, 1.1f, z0 + 40.2f, 0x6B5B4A);
  add_box(s, x0 + 20, z0 + 39, x0 + 26, z0 + 40.2f, 1.1f);
  mb_box(b, DESK_X - 0.04f, 1.1f, DESK_Z - 0.25f, DESK_X + 0.04f, 1.3f, DESK_Z - 0.15f, 0x1A1A1A);
  mb_panel(DET, 0, z0 + 34.32f, x0 + 18.5f, x0 + 27.5f, 1.6f, 2.5f, TRIM);
  mb_text(DET, 0, z0 + 34.34f, x0 + 23, 2.35f, 0.07f, "ARRESTASJON", 0xFFFFFF);
  /* lobby: front counter and waiting chairs */
  mb_box(b, x0 + 46, 0, z0 + 38.5f, x0 + 56, 1.1f, z0 + 39.3f, 0x8A7A68);
  add_box(s, x0 + 46, z0 + 38.5f, x0 + 56, z0 + 39.3f, 1.1f);
  mb_text(DET, 0, z0 + 34.32f, x0 + 51, 2.6f, 0.09f, "POLITI", TRIM);
  for (f = 0; f < 4; f++) mb_box(b, x0 + 38 + f * 1.0f, 0, z0 + 43.6f, x0 + 38.7f + f * 1.0f, 0.45f, z0 + 44.4f, 0x2F5D8A);
  /* cells: bars along z = 50, two dividers, a bunk in each */
  for (f = 0; f < 66; f++) { float bx2 = x0 + 16.6f + f * 0.29f; mb_box(DET, bx2, 0, z0 + 50, bx2 + 0.05f, ih, z0 + 50.05f, 0x55585C); }
  mb_box(b, x0 + 16.3f, 2.9f, z0 + 49.95f, x0 + 36, ih, z0 + 50.1f, 0x55585C);
  add_box(s, x0 + 16.3f, z0 + 49.95f, x0 + 36, z0 + 50.1f, 10);
  for (f = 0; f < 2; f++) { float dxw = x0 + 22.8f + f * 6.5f; mb_box(b, dxw, 0, z0 + 50.1f, dxw + 0.2f, ih, z0 + 55.7f, WALL); }
  for (f = 0; f < 3; f++) mb_box(b, x0 + 17 + f * 6.5f, 0, z0 + 54.5f, x0 + 21 + f * 6.5f, 0.5f, z0 + 55.6f, 0x8C8C88);
  /* locker room: lockers along the back wall and a bench */
  for (f = 0; f < 18; f++) {
    float lx = x0 + 40 + f * 1.05f;
    mb_box(b, lx, 0, z0 + 54.7f, lx + 1.0f, 2.0f, z0 + 55.7f, f & 1 ? 0x6F7F8E : 0x60707E);
    mb_panel(DET, 0, z0 + 54.69f - 0.0f, lx + 0.15f, lx + 0.85f, 1.6f, 1.7f, 0x2A2C30);
  }
  add_box(s, x0 + 40, z0 + 54.7f, x0 + 59, z0 + 55.7f, 2.0f);
  mb_box(b, x0 + 44, 0, z0 + 50, x0 + 54, 0.45f, z0 + 50.5f, 0x8A6A44);
  add_box(s, x0 + 44, z0 + 50, x0 + 54, z0 + 50.5f, 0.45f);
  /* ceiling lights (they glow at night) */
  for (f = 0; f < 8; f++) {
    float lx = x0 + 20 + (f % 4) * 11, lz = z0 + 38 + (f / 4) * 11;
    mb_quad(NIGHT, v3(lx - 1, ih - 0.02f, lz - 0.3f), v3(lx + 1, ih - 0.02f, lz - 0.3f), v3(lx + 1, ih - 0.02f, lz + 0.3f), v3(lx - 1, ih - 0.02f, lz + 0.3f), 0xFFF6E0);
    mb_quad(b, v3(lx - 1, ih - 0.01f, lz - 0.3f), v3(lx + 1, ih - 0.01f, lz - 0.3f), v3(lx + 1, ih - 0.01f, lz + 0.3f), v3(lx - 1, ih - 0.01f, lz + 0.3f), 0xF4F0E6);
  }
#undef IWALL
  /* flag pole with the Norwegian flag */
  float fx = x0 + 58, fz = z0 + 31;
  mb_box(b, fx - 0.06f, 0, fz - 0.06f, fx + 0.06f, 9, fz + 0.06f, 0xDADADA);
  mb_box(b, fx + 0.06f, 7.3f, fz - 0.02f, fx + 2.8f, 8.9f, fz + 0.02f, 0xBA0C2F);
  mb_box(b, fx + 0.8f, 7.3f, fz - 0.03f, fx + 1.2f, 8.9f, fz + 0.03f, 0xFFFFFF);
  mb_box(b, fx + 0.06f, 7.9f, fz - 0.03f, fx + 2.8f, 8.3f, fz + 0.03f, 0xFFFFFF);
  mb_box(b, fx + 0.9f, 7.3f, fz - 0.04f, fx + 1.1f, 8.9f, fz + 0.04f, 0x00205B);
  mb_box(b, fx + 0.06f, 8.0f, fz - 0.04f, fx + 2.8f, 8.2f, fz + 0.04f, 0x00205B);
  add_box(s, fx - 0.2f, fz - 0.2f, fx + 0.2f, fz + 0.2f, 9);
}

static void gen_church(Slot *s, MeshB *b, float x0, float z0, Rng *r) {
  float nx0 = x0 + 24, nz0 = z0 + 26, nx1 = x0 + 52, nz1 = z0 + 40;
  uint32_t brick = 0xA8553E;
  mb_box(b, nx0, 0, nz0, nx1, 8, nz1, brick);
  mb_gable(b, nx0, nz0, nx1, nz1, 8, 5.5f, 0x3B3B3E, brick, 0);
  window_row(b, 0, nz1, nx0 + 2, nx1 - 2, 2.5f, 4.0f, 4.0f, 0x3D5A73, 0);
  window_row(b, 1, nz0, nx0 + 2, nx1 - 2, 2.5f, 4.0f, 4.0f, 0x3D5A73, 0);
  mb_box(b, x0 + 17, 0, z0 + 29, x0 + 24, 19, z0 + 37, brick);
  mb_cone(b, x0 + 20.5f, z0 + 33, 19, 4.9f, 12, 0x4E7C6B, 4);
  mb_panel(b, 3, x0 + 16.97f, z0 + 31.5f, z0 + 34.5f, 0, 3.8f, 0x4A3226);
  add_box(s, nx0, nz0, nx1, nz1, 13);
  add_box(s, x0 + 17, z0 + 29, x0 + 24, z0 + 37, 30);
  int k;
  for (k = 0; k < 18; k++) {   /* graveyard */
    float gx = x0 + 28 + (k % 6) * 3.5f, gz = z0 + 46 + (k / 6) * 4.0f;
    mb_box(DET, gx, 0, gz, gx + 0.7f, 0.9f, gz + 0.25f, 0x8C8C88);
  }
  tree_round(b, s, x0 + 56, z0 + 20, 1.2f, 1);
  tree_pine(b, s, x0 + 18, z0 + 54, 1.0f, r);
}

static void gen_nature(Slot *s, MeshB *b, int cx, int cz, float x0, float z0, int field, Rng *r) {
  int ns = world_ns(cx, cz), ew = world_ew(cx, cz), k, n = field ? 4 : 18;
  for (k = 0; k < n; k++) {
    float x = rr(r, x0 + 1, x0 + 63), z = rr(r, z0 + 1, z0 + 63);
    if ((ns || world_ns(cx, cz - 1) || ew) && x < x0 + 15 && z < z0 + 15) continue;
    if (ns && x < x0 + 15) continue;
    if (ew && z < z0 + 15) continue;
    if (rf(r) < 0.25f) tree_round(b, s, x, z, rr(r, 0.8f, 1.2f), 1); else tree_pine(b, s, x, z, rr(r, 0.8f, 1.5f), r);
  }
  if (field && (hash2(cx, cz) >> 4) % 3 == 0) {
    mb_box(b, x0 + 30, 0, z0 + 30, x0 + 46, 6, z0 + 40, 0x9E2F25);
    mb_gable(b, x0 + 30, z0 + 30, x0 + 46, z0 + 40, 6, 3.5f, 0x3B3B3E, 0x9E2F25, 0);
    mb_panel(b, 1, z0 + 29.97f, x0 + 36, x0 + 40, 0, 4, 0xEDE6D6);
    add_box(s, x0 + 30, z0 + 30, x0 + 46, z0 + 40, 10);
  }
  if (!field) for (k = 0; k < 3; k++) {
    float x = rr(r, x0 + 16, x0 + 60), z = rr(r, z0 + 16, z0 + 60), sz = rr(r, 0.5f, 1.4f);
    mb_box(b, x - sz, 0, z - sz * 0.8f, x + sz, sz * 0.9f, z + sz * 0.8f, 0x7C7D78);
  }
}

static void gen_river(Slot *s, MeshB *b, int cx, int cz, float x0, float z0, Rng *r) {
  int ew = world_ew(cx, cz), k;
  float wz0 = ew ? z0 + 12 : z0, rx0 = x0 + 16, rx1 = x0 + 60;
  mb_ground(b, x0, z0, rx0, z0 + 64, 0, GRASS);                 /* banks */
  mb_ground(b, rx1, z0, x0 + 64, z0 + 64, 0, GRASS);
  if (ew) mb_ground(b, rx0, z0, rx1, z0 + 12, 0, GRASS);
  mb_ground(b, rx0, wz0, rx1, z0 + 64, -1.7f, 0x3F6A7E);        /* the Tista */
  mb_panel(b, 2, rx0, wz0, z0 + 64, -1.7f, 0, 0x77746C);       /* stone embankments */
  mb_panel(b, 3, rx1, wz0, z0 + 64, -1.7f, 0, 0x77746C);
  mb_box(b, rx0 - 0.6f, 0, wz0, rx0, 0.9f, z0 + 64, 0x5E5B55);  /* low walls on the banks */
  mb_box(b, rx1, 0, wz0, rx1 + 0.6f, 0.9f, z0 + 64, 0x5E5B55);
  add_box(s, rx0 - 0.6f, wz0, rx1 + 0.6f, z0 + 64, 100);
  if (ew) {   /* bridge: the road is the deck; add railings and the arch face over the water */
    mb_box(b, rx0, 0, z0 + 0.1f, rx1, 1.05f, z0 + 0.4f, 0x9A9A96);
    mb_box(b, rx0, 0, z0 + 11.6f, rx1, 1.05f, z0 + 11.9f, 0x9A9A96);
    mb_panel(b, 0, z0 + 12, rx0, rx1, -1.7f, 0.02f, 0x8A877F);
    mb_panel(b, 1, z0 + 0.0f, rx0, rx1, -1.7f, 0.02f, 0x8A877F);
    mb_panel(DET, 0, z0 + 12.02f, x0 + 30, x0 + 46, -1.7f, -0.6f, 0x2E3B40);   /* arch shadow */
    add_box(s, rx0, z0 + 0.1f, rx1, z0 + 0.4f, 1.05f);
    add_box(s, rx0, z0 + 11.6f, rx1, z0 + 11.9f, 1.05f);
  }
  for (k = 0; k < 3; k++) {   /* trees on the east bank */
    float z = z0 + 18 + k * 16 + rr(r, -3, 3);
    tree_round(b, s, x0 + 62, z, rr(r, 0.8f, 1.1f), rf(r) < 0.5f);
  }
}

static void street_sign(MeshB *pole, float x, float z, const char *ns_name, const char *ew_name) {
  MeshB *b = DET;
  mb_box(pole, x - 0.05f, 0, z - 0.05f, x + 0.05f, 3.4f, z + 0.05f, 0x9A9A9A);
  float px = 0.045f;
  if (ns_name) {   /* board along z: name of the north-south street */
    float w = strlen(ns_name) * 6 * px + 0.3f;
    mb_box(b, x - 0.03f, 2.42f, z - w * 0.5f, x + 0.03f, 2.86f, z + w * 0.5f, 0x1F4E8C);
    mb_text(b, 2, x + 0.03f, z, 2.79f, px, ns_name, 0xFFFFFF);
    mb_text(b, 3, x - 0.03f, z, 2.79f, px, ns_name, 0xFFFFFF);
  }
  if (ew_name) {   /* board along x: name of the east-west street */
    float w = strlen(ew_name) * 6 * px + 0.3f;
    mb_box(b, x - w * 0.5f, 2.92f, z - 0.03f, x + w * 0.5f, 3.36f, z + 0.03f, 0x1F4E8C);
    mb_text(b, 0, z + 0.03f, x, 3.29f, px, ew_name, 0xFFFFFF);
    mb_text(b, 1, z - 0.03f, x, 3.29f, px, ew_name, 0xFFFFFF);
  }
}

static void gen_customs(Slot *s, MeshB *b, float x0, float z0) {
  float cz0 = z0 + 30, cz1 = z0 + 36;
  mb_ground(b, x0 + 12, z0 + 12, x0 + 64, z0 + 64, 0.01f, 0x8E8C84);
  mb_box(b, x0 - 6, 5.5f, cz0, x0 + 18, 6.2f, cz1, 0xE8E6DE);                    /* canopy over the lanes */
  int k;
  for (k = 0; k < 3; k++) { float px = x0 - 5 + k * 11; mb_box(b, px, 0, cz0 + 2.6f, px + 0.6f, 5.5f, cz0 + 3.4f, 0x9A9A96); add_box(s, px, cz0 + 2.6f, px + 0.6f, cz0 + 3.4f, 6); }
  mb_box(b, BOOTH_X - 0.8f, 0, BOOTH_Z - 1.5f, BOOTH_X + 0.8f, 2.6f, BOOTH_Z + 1.5f, 0xF2C21B);   /* booth on the middle island */
  mb_panel(b, 2, BOOTH_X + 0.81f, BOOTH_Z - 1.2f, BOOTH_Z + 1.2f, 1.1f, 2.2f, 0x26313C);
  mb_panel(b, 3, BOOTH_X - 0.81f, BOOTH_Z - 1.2f, BOOTH_Z + 1.2f, 1.1f, 2.2f, 0x26313C);
  add_box(s, BOOTH_X - 0.8f, BOOTH_Z - 1.5f, BOOTH_X + 0.8f, BOOTH_Z + 1.5f, 3);
  mb_panel(DET, 1, cz0 - 0.01f, x0 - 4, x0 + 16, 5.6f, 6.1f, 0x1F4E8C);
  mb_text(DET, 1, cz0 - 0.02f, x0 + 6, 6.05f, 0.07f, "TULL  -  SVERIGE", 0xF2C21B);
  mb_box(b, x0 + 20, 0, z0 + 22, x0 + 40, 5, z0 + 40, 0xE2BE58);                 /* Swedish customs office */
  mb_gable(b, x0 + 20, z0 + 22, x0 + 40, z0 + 40, 5, 2.5f, 0x3B3B3E, 0xE2BE58, 1);
  mb_text(DET, 3, x0 + 19.98f, z0 + 31, 4.2f, 0.12f, "TULLVERKET", 0x1F4E8C);
  add_box(s, x0 + 20, z0 + 22, x0 + 40, z0 + 40, 8);
  float fx = x0 + 16, fz = z0 + 20;                                               /* Swedish flag */
  mb_box(b, fx - 0.06f, 0, fz - 0.06f, fx + 0.06f, 9, fz + 0.06f, 0xDADADA);
  mb_box(b, fx + 0.06f, 7.3f, fz - 0.02f, fx + 2.8f, 8.9f, fz + 0.02f, 0x006AA7);
  mb_box(b, fx + 0.9f, 7.3f, fz - 0.03f, fx + 1.3f, 8.9f, fz + 0.03f, 0xFECC00);
  mb_box(b, fx + 0.06f, 7.9f, fz - 0.03f, fx + 2.8f, 8.3f, fz + 0.03f, 0xFECC00);
  mb_box(b, x0 - 6, 0, z0 + 14, x0 - 5.8f, 2.6f, z0 + 14.2f, 0x9A9A96);
  mb_box(b, x0 - 6, 2.0f, z0 + 14, x0 - 1, 2.8f, z0 + 14.1f, 0x1F4E8C);
  mb_text(DET, 1, z0 + 13.98f, x0 - 3.5f, 2.7f, 0.035f, "SVERIGE", 0xFECC00);
}

static void lamp_post(MeshB *b, Slot *s, float x, float z, float hx, float hz) {
  mb_box(b, x - 0.07f, 0, z - 0.07f, x + 0.07f, 4.2f, z + 0.07f, 0x55585C);
  mb_box(b, fminf(x, hx) - 0.05f, 4.1f, fminf(z, hz) - 0.05f, fmaxf(x, hx) + 0.05f, 4.2f, fmaxf(z, hz) + 0.05f, 0x55585C);
  mb_box(DET, hx - 0.25f, 3.95f, hz - 0.25f, hx + 0.25f, 4.1f, hz + 0.25f, 0xF3EBCF);
  add_box(s, x - 0.1f, z - 0.1f, x + 0.1f, z + 0.1f, 4.2f);
}

static void gen_chunk(Slot *s) {
  MeshB *b = &s->mb;
  int cx = s->cx, cz = s->cz, k = world_kind(cx, cz), i;
  float x0 = cx * CHUNK, z0 = cz * CHUNK;
  Rng r; r.s = hash2(cx * 7 + 3, cz * 13 + 5) | 1;
  b->n = 0; s->mbd.n = 0; s->mbn.n = 0; s->nbox = 0;
  DET = &s->mbd; NIGHT = &s->mbn;
  int ns = world_ns(cx, cz), ew = world_ew(cx, cz);
  int sq = ns || ew || world_ns(cx, cz - 1) || world_ew(cx - 1, cz);
  int town = world_town(cx, cz) || (cz == WATER_Z && ew);

  if (k == K_WATER) {
    if (ew) {
      mb_ground(b, x0, z0 + 12, x0 + 64, z0 + 14, 0, 0x9C9A92);
      mb_ground(b, x0, z0 + 14, x0 + 64, z0 + 64, -0.8f, 0x3C6E8F);
      mb_panel(b, 0, z0 + 14, x0, x0 + 64, -0.8f, 0.0f, 0x6F6E68);
      for (i = 0; i < 4; i++) mb_box(b, x0 + 8 + i * 16, 0, z0 + 13, x0 + 8.5f + i * 16, 0.6f, z0 + 13.5f, 0x2B2B2B);
      if (hash2(cx, cz) % 3 == 0) {   /* a wooden pier with a little boat */
        mb_box(b, x0 + 30, -0.3f, z0 + 14, x0 + 33, 0.1f, z0 + 40, 0x8A6A44);
        mb_box(b, x0 + 35, -0.8f, z0 + 24, x0 + 37.4f, 0.1f, z0 + 31, 0xE9E6DD);
        mb_box(b, x0 + 35.5f, 0.1f, z0 + 26, x0 + 36.9f, 0.9f, z0 + 28, 0x2F5A7A);
      }
      add_box(s, ns ? x0 + 12 : x0, z0 + 14, x0 + 64, z0 + 64, 100);
    } else {
      mb_ground(b, x0, z0, x0 + 64, z0 + 64, -0.8f, 0x3C6E8F);
      add_box(s, ns ? x0 + 12 : x0, z0, x0 + 64, z0 + 64, 100);
    }
    if (ns && cz > WATER_Z) {   /* Svinesund bridge deck: railings and piers */
      mb_box(b, x0 + 0.1f, 0, z0, x0 + 0.4f, 1.1f, z0 + 64, 0x9A9A96); mb_box(b, x0 + 11.6f, 0, z0, x0 + 11.9f, 1.1f, z0 + 64, 0x9A9A96);
      mb_box(b, x0, -0.6f, z0, x0 + 12, 0.0f, z0 + 64, 0x8A877F);
      mb_box(b, x0 + 4, -3, z0 + 30, x0 + 8, -0.6f, z0 + 34, 0x77746C);
      add_box(s, x0 - 1, z0, x0 + 0.4f, z0 + 64, 1.1f); add_box(s, x0 + 11.6f, z0, x0 + 13, z0 + 64, 1.1f);
    }
  } else if (k == K_CUSTOMS) {
    mb_ground(b, x0, z0, x0 + 64, z0 + 64, 0, GRASS);
  } else if (k == K_RIVER) {
    gen_river(s, b, cx, cz, x0, z0, &r);
  } else {
    uint32_t g = GRASS;
    if (k == K_PARK) g = 0x5F9445;
    else if (k == K_FOREST) g = 0x527D3E;
    else if (k == K_FIELD) g = 0xA2A655;
    mb_ground(b, x0, z0, x0 + 64, z0 + 64, 0, g);
  }

  /* roads, lane markings, pavements, zebra crossings and street signs */
  if (sq) mb_ground(b, x0, z0, x0 + 12, z0 + 12, 0.02f, ASPH);
  if (ns) {
    mb_ground(b, x0, z0 + 12, x0 + 12, z0 + 64, 0.02f, ASPH);
    for (float z = z0 + 17; z < z0 + 62; z += 8) mb_ground(DET, x0 + 5.88f, z, x0 + 6.12f, z + 3.5f, 0.03f, LINE);
  }
  if (ew) {
    mb_ground(b, x0 + 12, z0, x0 + 64, z0 + 12, 0.02f, ASPH);
    for (float x = x0 + 17; x < x0 + 62; x += 8) mb_ground(DET, x, z0 + 5.88f, x + 3.5f, z0 + 6.12f, 0.03f, LINE);
  }
  if (town) {
    if (ns) { mb_box(b, x0, 0, z0 + 12, x0 + 2, 0.15f, z0 + 64, CURB); mb_box(b, x0 + 10, 0, z0 + 12, x0 + 12, 0.15f, z0 + 64, CURB); }
    if (ew) { mb_box(b, x0 + 12, 0, z0, x0 + 64, 0.15f, z0 + 2, CURB); mb_box(b, x0 + 12, 0, z0 + 10, x0 + 64, 0.15f, z0 + 12, CURB); }
    if (world_town(cx, cz)) {   /* street lamps (their light is added at night in env.c) */
      if (ns) lamp_post(b, s, x0 + 11.3f, z0 + 30, x0 + 9.9f, z0 + 30);
      if (ew) lamp_post(b, s, x0 + 30, z0 + 11.3f, x0 + 30, z0 + 9.9f);
    }
    if (sq) {
      mb_box(b, x0, 0, z0, x0 + 2, 0.15f, z0 + 2, CURB); mb_box(b, x0 + 10, 0, z0, x0 + 12, 0.15f, z0 + 2, CURB);
      mb_box(b, x0, 0, z0 + 10, x0 + 2, 0.15f, z0 + 12, CURB); mb_box(b, x0 + 10, 0, z0 + 10, x0 + 12, 0.15f, z0 + 12, CURB);
      for (i = 0; i < 5; i++) {
        if (ns) mb_ground(DET, x0 + 2.4f + i * 1.6f, z0 + 12.4f, x0 + 3.2f + i * 1.6f, z0 + 15.4f, 0.03f, LINE);
        if (ew) mb_ground(DET, x0 + 12.4f, z0 + 2.4f + i * 1.6f, x0 + 15.4f, z0 + 3.2f + i * 1.6f, 0.03f, LINE);
      }
      int has_ns = ns || world_ns(cx, cz - 1), has_ew = ew || world_ew(cx - 1, cz);
      street_sign(b, x0 + 11, z0 + 11, has_ns ? world_ns_name(cx) : NULL, has_ew ? world_ew_name(cz) : NULL);
      add_box(s, x0 + 10.85f, z0 + 10.85f, x0 + 11.15f, z0 + 11.15f, 3.4f);
    }
  }

  switch (k) {
  case K_HOUSES: gen_houses(s, b, x0, z0, &r); break;
  case K_FLATS: gen_flats(s, b, x0, z0, &r); break;
  case K_SHOPS: gen_shops(s, b, x0, z0, &r); break;
  case K_PARK: gen_park(s, b, x0, z0, &r); break;
  case K_POLICE: gen_police(s, b, x0, z0); break;
  case K_CHURCH: gen_church(s, b, x0, z0, &r); break;
  case K_CUSTOMS: gen_customs(s, b, x0, z0); break;
  case K_FOREST: gen_nature(s, b, cx, cz, x0, z0, 0, &r); break;
  case K_FIELD: gen_nature(s, b, cx, cz, x0, z0, 1, &r); break;
  default: break;
  }
}

/* ---------- streaming ---------- */
static pthread_t worker;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv_job = PTHREAD_COND_INITIALIZER, cv_done = PTHREAD_COND_INITIALIZER;
static int running;
static float focus_x, focus_z;

static void *worker_main(void *arg) {
  (void)arg;
  pthread_mutex_lock(&mx);
  while (running) {
    Slot *best = NULL; float bd = 1e9f; int i;
    for (i = 0; i < NSLOT; i++) if (slots[i].state == SL_QUEUED) {   /* nearest chunk first */
      float d = dist2d(slots[i].cx * CHUNK + 32, slots[i].cz * CHUNK + 32, focus_x, focus_z);
      if (d < bd) { bd = d; best = &slots[i]; }
    }
    if (!best) { pthread_cond_wait(&cv_job, &mx); continue; }
    best->state = SL_BUILDING;
    pthread_mutex_unlock(&mx);
    gen_chunk(best);
    pthread_mutex_lock(&mx);
    best->state = SL_READY;
    pthread_cond_broadcast(&cv_done);
  }
  pthread_mutex_unlock(&mx);
  return NULL;
}

/* ---------- far outline of the town: one cheap mesh drawn beyond the loaded chunks ---------- */
static Model lod;
#define LOD_R 12
static void build_lod(void) {
  MeshB b = {0};
  int cx, cz;
  static const uint32_t WC[6] = {0xA83A2C, 0xE2BE58, 0xF0EDE4, 0xC99D56, 0x7F9BA6, 0x6E8B5B};
  for (cz = -LOD_R; cz <= SWEDEN_Z + 6; cz++) for (cx = -LOD_R; cx <= LOD_R; cx++) {
    float x0 = cx * CHUNK, z0 = cz * CHUNK;
    int k = world_kind(cx, cz);
    uint32_t h = hash2(cx * 3 + 1, cz * 5 + 2);
    if (k == K_WATER) { mb_ground(&b, x0, z0, x0 + 64, z0 + 64, -0.8f, 0x3C6E8F); if (world_ns(cx, cz)) mb_box(&b, x0, -0.6f, z0, x0 + 12, 0.03f, z0 + 64, 0x8A877F); continue; }
    uint32_t g = k == K_FOREST ? 0x46703A : k == K_FIELD ? 0xA2A655 : (k == K_SHOPS || k == K_FLATS || k == K_POLICE) ? 0x8E8C84 : 0x6E9A4E;
    mb_ground(&b, x0, z0, x0 + 64, z0 + 64, 0, g);
    if (world_ns(cx, cz)) mb_ground(&b, x0, z0, x0 + 12, z0 + 64, 0.03f, 0x4A4D52);
    if (world_ew(cx, cz)) mb_ground(&b, x0, z0, x0 + 64, z0 + 12, 0.03f, 0x4A4D52);
    switch (k) {
    case K_HOUSES: { int i; for (i = 0; i < 4; i++) { float px = x0 + 20 + (i & 1) * 26, pz = z0 + 18 + (i >> 1) * 26;
        uint32_t c = WC[(h >> (i * 3)) % 6]; mb_box(&b, px, 0, pz, px + 10, 6, pz + 8, c); mb_gable(&b, px, pz, px + 10, pz + 8, 6, 2.8f, 0x3B3B3E, c, 0); } break; }
    case K_FLATS: mb_box(&b, x0 + 16, 0, z0 + 17, x0 + 60, 9 + (h % 3) * 3, z0 + 31, 0xC8C2B4); break;
    case K_SHOPS: mb_box(&b, x0 + 13, 0, z0 + 13, x0 + 63, 7, z0 + 27, 0xD9C9A4); break;
    case K_POLICE: mb_box(&b, x0 + 16, 0, z0 + 34, x0 + 60, 9.6f, z0 + 56, 0xEDEDE8); break;
    case K_CHURCH: mb_box(&b, x0 + 24, 0, z0 + 26, x0 + 52, 8, z0 + 40, 0xA8553E); mb_box(&b, x0 + 17, 0, z0 + 29, x0 + 24, 19, z0 + 37, 0xA8553E); mb_cone(&b, x0 + 20.5f, z0 + 33, 19, 4.9f, 12, 0x4E7C6B, 4); break;
    case K_PARK: mb_cone(&b, x0 + 25, z0 + 25, 0, 6, 9, 0x5E8F3F, 6); mb_cone(&b, x0 + 50, z0 + 48, 0, 6, 8, 0x5E8F3F, 6); break;
    case K_FOREST: { int i; for (i = 0; i < 4; i++) mb_cone(&b, x0 + 22 + (i & 1) * 26, z0 + 22 + (i >> 1) * 26, 0, 11, 13 + (h >> i) % 5, 0x2E5A33, 5); break; }
    case K_RIVER: mb_ground(&b, x0 + 16, z0 + 12, x0 + 60, z0 + 64, -1.0f, 0x3F6A7E); break;
    default: break;
    }
  }
  lod = model_upload(&b);
  mb_free(&b);
}

void world_draw_lod(M4 view) {
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(view.m);
  model_draw(&lod);
  model_draw(&M_FORTRESS);   /* landmarks far away too */
  glDisable(GL_CULL_FACE); model_draw(&M_ARCH); glEnable(GL_CULL_FACE);
}
int world_lod_verts(void) { return lod.n; }

void world_init(void) {
  memset(slots, 0, sizeof slots);
  build_lod();
  running = 1;
  pthread_create(&worker, NULL, worker_main, NULL);
}

void world_shutdown(void) {
  int i;
  pthread_mutex_lock(&mx); running = 0; pthread_cond_broadcast(&cv_job); pthread_mutex_unlock(&mx);
  pthread_join(worker, NULL);
  for (i = 0; i < NSLOT; i++) { mb_free(&slots[i].mb); mb_free(&slots[i].mbd); mb_free(&slots[i].mbn); if (slots[i].state == SL_LIVE) { model_free(&slots[i].model); model_free(&slots[i].detail); model_free(&slots[i].night); } }
}

static Slot *find(int cx, int cz) {
  int i;
  for (i = 0; i < NSLOT; i++) if (slots[i].state != SL_FREE && slots[i].cx == cx && slots[i].cz == cz) return &slots[i];
  return NULL;
}

static void upload_ready(int max) {   /* call with the lock held */
  int i, n = 0;
  for (i = 0; i < NSLOT && n < max; i++) if (slots[i].state == SL_READY) {
    slots[i].model = model_upload(&slots[i].mb);
    slots[i].detail = model_upload(&slots[i].mbd);
    slots[i].night = model_upload(&slots[i].mbn);
    mb_free(&slots[i].mb);              /* the GPU has its copy now */
    mb_free(&slots[i].mbd);
    mb_free(&slots[i].mbn);
    slots[i].state = SL_LIVE;
    n++;
  }
}

void world_update(float px, float pz) {
  int pcx = cfloor(px), pcz = cfloor(pz), i, dx, dz, signal = 0;
  pthread_mutex_lock(&mx);
  focus_x = px; focus_z = pz;
  for (i = 0; i < NSLOT; i++) {
    Slot *s = &slots[i];
    if (s->state == SL_FREE || s->state == SL_BUILDING) continue;
    if (abs(s->cx - pcx) > VIEW_R + 1 || abs(s->cz - pcz) > VIEW_R + 1) {   /* one chunk of slack */
      if (s->state == SL_LIVE) { model_free(&s->model); model_free(&s->detail); model_free(&s->night); }
      if (s->state == SL_READY) { mb_free(&s->mb); mb_free(&s->mbd); mb_free(&s->mbn); }
      s->state = SL_FREE;
    }
  }
  for (dz = -VIEW_R; dz <= VIEW_R; dz++) for (dx = -VIEW_R; dx <= VIEW_R; dx++) {
    if (find(pcx + dx, pcz + dz)) continue;
    for (i = 0; i < NSLOT; i++) if (slots[i].state == SL_FREE) break;
    if (i == NSLOT) break;
    slots[i].cx = pcx + dx; slots[i].cz = pcz + dz; slots[i].state = SL_QUEUED; slots[i].nbox = 0;
    signal = 1;
  }
  if (signal) pthread_cond_signal(&cv_job);
  upload_ready(3);
  pthread_mutex_unlock(&mx);
}

void world_flush(void) {
  int i, pending;
  pthread_mutex_lock(&mx);
  for (;;) {
    pending = 0;
    for (i = 0; i < NSLOT; i++) if (slots[i].state == SL_QUEUED || slots[i].state == SL_BUILDING) pending++;
    if (!pending) break;
    pthread_cond_wait(&cv_done, &mx);
  }
  upload_ready(NSLOT);
  pthread_mutex_unlock(&mx);
}

int world_ready_around(float px, float pz) {
  int pcx = cfloor(px), pcz = cfloor(pz), dx, dz, ok = 1;
  pthread_mutex_lock(&mx);
  for (dz = -1; dz <= 1; dz++) for (dx = -1; dx <= 1; dx++) { Slot *s = find(pcx + dx, pcz + dz); if (!s || s->state != SL_LIVE) ok = 0; }
  pthread_mutex_unlock(&mx);
  return ok;
}

int world_live(void) { int i, n = 0; for (i = 0; i < NSLOT; i++) n += slots[i].state == SL_LIVE; return n; }

void world_draw(M4 view, V3 eye, float yaw, float hfov) {
  int i;
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(view.m);
  if (dist2d(FORT_X, FORT_Z, eye.x, eye.z) < G.fog_end + FORT_R + 40) model_draw(&M_FORTRESS);   /* always loaded: it's a landmark */
  glDisable(GL_CULL_FACE); model_draw(&M_ARCH); glEnable(GL_CULL_FACE);   /* Svinesund bridge arch, seen from all over town */
  for (i = 0; i < NSLOT; i++) {
    Slot *s = &slots[i];
    if (s->state != SL_LIVE) continue;
    float dx = s->cx * CHUNK + 32 - eye.x, dz = s->cz * CHUNK + 32 - eye.z, d = sqrtf(dx * dx + dz * dz);
    if (d > G.fog_end + 46) continue;
    if (d > 60) {
      float ang = fabsf(wrapa(yaw_to(dx, dz) - yaw));
      if (ang > hfov * 0.5f + asinf(46.0f / d) + 0.05f) continue;
    }
    model_draw(&s->model);
    if (d < G.detail_dist) model_draw(&s->detail);
  }
}

/* lit windows: drawn after the night darkening so they glow */
void world_draw_night(M4 view, V3 eye, float yaw, float hfov) {
  int i;
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(view.m);
  for (i = 0; i < NSLOT; i++) {
    Slot *s = &slots[i];
    if (s->state != SL_LIVE || !s->night.n) continue;
    float dx = s->cx * CHUNK + 32 - eye.x, dz = s->cz * CHUNK + 32 - eye.z, d = sqrtf(dx * dx + dz * dz);
    if (d > G.fog_end + 46) continue;
    if (d > 60 && fabsf(wrapa(yaw_to(dx, dz) - yaw)) > hfov * 0.5f + asinf(46.0f / d) + 0.05f) continue;
    model_draw(&s->night);
  }
}

/* push a circle (x, z, radius r) out of buildings, trees and the fjord. Only chunks that are
   live (set by this thread) are used, so the worker thread can never be half way through one. */
int world_collide(float *x, float *z, float r, float feet) {
  int hits = 0, dx, dz, i, pcx = cfloor(*x), pcz = cfloor(*z);
  {   /* Fredriksten's hill */
    float dx = *x - FORT_X, dz = *z - FORT_Z, d = sqrtf(dx * dx + dz * dz), rr = FORT_R + r;
    if (d < rr && d > 1e-4f) { *x = FORT_X + dx / d * rr; *z = FORT_Z + dz / d * rr; hits++; }
  }
  for (dz = -1; dz <= 1; dz++) for (dx = -1; dx <= 1; dx++) {
    Slot *s = find(pcx + dx, pcz + dz);
    if (!s || s->state != SL_LIVE) continue;
    for (i = 0; i < s->nbox; i++) {
      Box *b = &s->box[i];
      if (feet > b->h) continue;
      float nx = clampf(*x, b->x0, b->x1), nz = clampf(*z, b->z0, b->z1);
      float ex = *x - nx, ez = *z - nz, d2 = ex * ex + ez * ez;
      if (d2 >= r * r) continue;
      if (d2 > 1e-8f) {
        float d = sqrtf(d2), push = (r - d) / d;
        *x += ex * push; *z += ez * push;
      } else {   /* centre is inside: leave by the nearest side */
        float l = *x - b->x0, rt = b->x1 - *x, t = *z - b->z0, bt = b->z1 - *z;
        float m = fminf(fminf(l, rt), fminf(t, bt));
        if (m == l) *x = b->x0 - r; else if (m == rt) *x = b->x1 + r; else if (m == t) *z = b->z0 - r; else *z = b->z1 + r;
      }
      hits++;
    }
  }
  return hits;
}

int world_verts(void) { int i, n = 0; for (i = 0; i < NSLOT; i++) if (slots[i].state == SL_LIVE) n += slots[i].model.n + slots[i].detail.n; return n; }

/* automatic quality: if frames get slow for a few seconds, draw less far and fewer details;
   when there is headroom again, step back up. 2 = full, 1 = medium, 0 = low. */
void quality_update(float dt) {
  static const float FOG[3] = {115, 140, FOG_END}, DET[3] = {45, 70, 95};
  G.fps = G.fps * 0.95f + (dt > 0 ? 1.0f / dt : 60) * 0.05f;
  if (G.fps < 27) { G.slow_t += dt; G.fast_t = 0; } else if (G.fps > 40) { G.fast_t += dt; G.slow_t = 0; } else G.slow_t = G.fast_t = 0;
  if (G.slow_t > 3 && G.quality > 0) { G.quality--; G.slow_t = 0; }
  if (G.fast_t > 10 && G.quality < 2) { G.quality++; G.fast_t = 0; }
  G.fog_end = FOG[G.quality]; G.detail_dist = DET[G.quality];
}
