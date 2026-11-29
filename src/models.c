/* All the small models (people, cars, the cockpit, things the officer holds), built in code
   once at start-up and kept on the GPU. Cars and people face -z. */
#include "game.h"
#include "glinc.h"

PedParts PED_PARTS[PED_VARIANTS], OFFICER_PARTS;
Model M_PED[PED_VARIANTS], M_CAR[CAR_COLORS], M_POLICE, M_POD_ON, M_POD_OFF;
Model M_ARCH, M_HELI, M_ROTOR, M_BUS, M_BIKE, M_FERRY, M_UNMARKED, M_DOG, M_PRINTER, M_CROWBAR, M_EVMARKER, M_BAG, M_SPIKES, M_FORTRESS, M_OFFICER, M_VAN, M_TOW, M_COCKPIT, M_WHEEL, M_LAPTOP, M_RADAR, M_RADIO, M_PHONE, M_NOTEBOOK, M_IDCARD, M_MARKER, M_HANDS;

static Model done(MeshB *b) { Model m = model_upload(b); mb_free(b); return m; }

static void bottom(MeshB *b, float x0, float y, float z0, float x1, float z1, uint32_t c) {
  mb_quad(b, v3(x0, y, z0), v3(x1, y, z0), v3(x1, y, z1), v3(x0, y, z1), c);
}

/* a person in parts so legs and arms can swing: part 0 body, 1-2 legs, 3-4 arms, -1 = everything */
static void ped_part(MeshB *b, int part, uint32_t shirt, uint32_t pants, uint32_t skin, uint32_t hair) {
  if (part < 0 || part == 1) { mb_box(b, -0.2f, 0, -0.1f, -0.04f, 0.86f, 0.1f, pants); mb_box(b, -0.22f, 0, -0.16f, -0.03f, 0.08f, 0.1f, 0x222222); }
  if (part < 0 || part == 2) { mb_box(b, 0.04f, 0, -0.1f, 0.2f, 0.86f, 0.1f, pants); mb_box(b, 0.03f, 0, -0.16f, 0.22f, 0.08f, 0.1f, 0x222222); }
  if (part < 0 || part == 3) { mb_box(b, -0.35f, 0.82f, -0.08f, -0.25f, 1.42f, 0.08f, shirt); mb_box(b, -0.34f, 0.7f, -0.07f, -0.26f, 0.82f, 0.07f, skin); }
  if (part < 0 || part == 4) { mb_box(b, 0.25f, 0.82f, -0.08f, 0.35f, 1.42f, 0.08f, shirt); mb_box(b, 0.26f, 0.7f, -0.07f, 0.34f, 0.82f, 0.07f, skin); }
  if (part <= 0) {
    mb_box(b, -0.25f, 0.84f, -0.13f, 0.25f, 1.46f, 0.13f, shirt);
    mb_box(b, -0.06f, 1.46f, -0.06f, 0.06f, 1.53f, 0.06f, skin);
    mb_box(b, -0.115f, 1.52f, -0.12f, 0.115f, 1.78f, 0.11f, skin);
    mb_box(b, -0.125f, 1.72f, -0.13f, 0.125f, 1.83f, 0.13f, hair);
    mb_box(b, -0.125f, 1.56f, 0.09f, 0.125f, 1.75f, 0.13f, hair);
    mb_panel(b, 1, -0.121f, -0.08f, -0.03f, 1.64f, 1.68f, 0x202020);   /* eyes */
    mb_panel(b, 1, -0.121f, 0.03f, 0.08f, 1.64f, 1.68f, 0x202020);
  }
}
static void ped(MeshB *b, uint32_t shirt, uint32_t pants, uint32_t skin, uint32_t hair) { ped_part(b, -1, shirt, pants, skin, hair); }
static void officer_extras(MeshB *b) {
  mb_box(b, -0.26f, 0.95f, -0.14f, 0.26f, 1.45f, 0.14f, 0xD9E021);
  mb_box(b, -0.26f, 1.12f, -0.145f, 0.26f, 1.18f, 0.145f, 0xC8C8C8);
  mb_box(b, -0.13f, 1.8f, -0.17f, 0.13f, 1.88f, 0.13f, 0x151A26);
}

static void car(MeshB *b, uint32_t col, int police) {
  uint32_t glass = 0x26313C;
  mb_box(b, -0.91f, 0.32f, -2.3f, 0.91f, 0.92f, 2.3f, col);
  mb_box(b, -0.82f, 0.92f, -0.95f, 0.82f, 1.45f, 1.45f, col);
  mb_panel(b, 1, -0.96f, -0.74f, 0.74f, 0.97f, 1.4f, glass);
  mb_panel(b, 0, 1.46f, -0.74f, 0.74f, 0.97f, 1.4f, glass);
  mb_panel(b, 2, 0.83f, -0.88f, 0.15f, 0.97f, 1.39f, glass);
  mb_panel(b, 2, 0.83f, 0.25f, 1.35f, 0.97f, 1.39f, glass);
  mb_panel(b, 3, -0.83f, -0.88f, 0.15f, 0.97f, 1.39f, glass);
  mb_panel(b, 3, -0.83f, 0.25f, 1.35f, 0.97f, 1.39f, glass);
  mb_panel(b, 1, -2.31f, -0.85f, -0.5f, 0.66f, 0.82f, 0xF4F1D8);   /* headlights */
  mb_panel(b, 1, -2.31f, 0.5f, 0.85f, 0.66f, 0.82f, 0xF4F1D8);
  mb_panel(b, 1, -2.31f, -0.35f, 0.35f, 0.4f, 0.55f, 0x222222);
  mb_panel(b, 0, 2.31f, -0.85f, -0.55f, 0.66f, 0.82f, 0xB01818);    /* tail lights */
  mb_panel(b, 0, 2.31f, 0.55f, 0.85f, 0.66f, 0.82f, 0xB01818);
  mb_panel(b, 0, 2.31f, -0.3f, 0.3f, 0.42f, 0.56f, 0xF2F2F2);       /* plate */
  mb_panel(b, 1, -2.32f, -0.3f, 0.3f, 0.36f, 0.5f, 0xF2F2F2);
  float wz[2] = {-1.45f, 1.45f}; int i;
  for (i = 0; i < 2; i++) {
    mb_box(b, -0.96f, 0, wz[i] - 0.33f, -0.7f, 0.64f, wz[i] + 0.33f, 0x1A1A1A);
    mb_box(b, 0.7f, 0, wz[i] - 0.33f, 0.96f, 0.64f, wz[i] + 0.33f, 0x1A1A1A);
  }
  if (police) {   /* Norwegian-style livery: yellow and black blocks down the sides */
    int k, row;
    for (k = 0; k < 23; k++) for (row = 0; row < 2; row++) {
      uint32_t c = ((k + row) & 1) ? 0x151515 : 0xF2C21B;
      float z0 = -2.3f + k * 0.2f;
      mb_panel(b, 2, 0.915f, z0, z0 + 0.2f, 0.56f + row * 0.14f, 0.7f + row * 0.14f, c);
      mb_panel(b, 3, -0.915f, z0, z0 + 0.2f, 0.56f + row * 0.14f, 0.7f + row * 0.14f, c);
    }
    mb_text(b, 2, 0.915f, 0.25f, 0.53f, 0.032f, "POLITI", 0x151515);
    mb_text(b, 3, -0.915f, 0.25f, 0.53f, 0.032f, "POLITI", 0x151515);
    mb_panel(b, 1, -2.315f, -0.55f, 0.55f, 0.84f, 0.91f, 0xF2C21B);
    mb_text(b, 1, -2.33f, 0, 0.905f, 0.009f, "POLITI", 0x151515);
    mb_box(b, -0.62f, 1.45f, -0.12f, 0.62f, 1.52f, 0.16f, 0x1A1A1A);   /* light bar base */
    mb_box(b, -0.86f, 0.4f, -2.42f, 0.86f, 0.62f, -2.3f, 0x1A1A1A);    /* push bumper */
  }
}

/* a wall segment between two points on the ground (any angle) */
static void wall_seg(MeshB *b, V3 a, V3 c, float y0, float h, float t, uint32_t col) {
  V3 d = vnorm(vsub(c, a)), n = v3(d.z, 0, -d.x);   /* outward is to the right of a -> c */
  V3 ao = vadd(a, vmul(n, t)), co = vadd(c, vmul(n, t));
  V3 A0 = v3(ao.x, y0, ao.z), C0 = v3(co.x, y0, co.z), A1 = v3(ao.x, y0 + h, ao.z), C1 = v3(co.x, y0 + h, co.z);
  V3 a0 = v3(a.x, y0, a.z), c0 = v3(c.x, y0, c.z), a1 = v3(a.x, y0 + h, a.z), c1 = v3(c.x, y0 + h, c.z);
  mb_quad(b, A0, C0, C1, A1, col);   /* outer face */
  mb_quad(b, c0, a0, a1, c1, col);   /* inner face */
  mb_quad(b, a1, A1, C1, c1, col);   /* top */
}

/* Fredriksten fortress on its hill: rocky slopes, star-shaped bastion walls, the commandant's
   house, the long magazine, barracks and a flag. Built once in world coordinates and always drawn. */
static void fortress(MeshB *b) {
  const float cx = FORT_X, cz = FORT_Z, r0 = FORT_R, r1 = 40, h = 17;
  int i, n = 10;
  V3 ring0[10], ring1[10];
  for (i = 0; i < n; i++) {
    float a = i * 2 * PI / n + 0.2f, wob = (i & 1) ? 1.0f : 0.92f;
    ring0[i] = v3(cx + cosf(a) * r0 * wob, 0, cz + sinf(a) * r0 * wob);
    ring1[i] = v3(cx + cosf(a) * r1, h, cz + sinf(a) * r1);
  }
  for (i = 0; i < n; i++) {   /* slopes: rock below, grass above */
    int j = (i + 1) % n;
    V3 m0 = vmul(vadd(ring0[i], ring1[i]), 0.5f), m1 = vmul(vadd(ring0[j], ring1[j]), 0.5f);
    mb_quad(b, ring0[j], ring0[i], m0, m1, (i & 1) ? 0x6F7066 : 0x7A7A70);
    mb_quad(b, m1, m0, ring1[i], ring1[j], 0x5F8A48);
    mb_tri(b, v3(cx, h, cz), ring1[j], ring1[i], 0x6E9A4E);
  }
  /* bastion walls: a ten-pointed star around the top */
  V3 star[20];
  for (i = 0; i < 20; i++) {
    float a = i * 2 * PI / 20 + 0.2f, rr = (i & 1) ? 33 : 39.5f;
    star[i] = v3(cx + cosf(a) * rr, 0, cz + sinf(a) * rr);
  }
  for (i = 0; i < 20; i++) wall_seg(b, star[(i + 1) % 20], star[i], h - 0.5f, 5.5f, 1.4f, 0x9A958A);
  /* buildings inside the walls */
  float y = h;
  mb_box(b, cx - 12, y, cz - 6, cx + 8, y + 8, cz + 4, 0xE9DFC4);              /* commandant's house */
  mb_gable(b, cx - 12, cz - 6, cx + 8, cz + 4, y + 8, 4.5f, 0x8E2F26, 0xE9DFC4, 0);
  for (i = 0; i < 6; i++) {
    mb_panel(b, 0, cz + 4.03f, cx - 10.5f + i * 3.2f, cx - 9.3f + i * 3.2f, y + 1.2f, y + 2.8f, 0x34475A);
    mb_panel(b, 0, cz + 4.03f, cx - 10.5f + i * 3.2f, cx - 9.3f + i * 3.2f, y + 4.6f, y + 6.2f, 0x34475A);
  }
  mb_box(b, cx + 12, y, cz - 18, cx + 20, y + 6, cz + 10, 0xB8A98C);           /* magazine */
  mb_gable(b, cx + 12, cz - 18, cx + 20, cz + 10, y + 6, 3.0f, 0x4A4F57, 0xB8A98C, 1);
  mb_box(b, cx - 20, y, cz + 10, cx + 2, y + 6, cz + 17, 0xC9B79A);            /* barracks */
  mb_gable(b, cx - 20, cz + 10, cx + 2, cz + 17, y + 6, 3.0f, 0x6B2E26, 0xC9B79A, 0);
  mb_box(b, cx - 4, y, cz - 22, cx + 2, y + 13, cz - 16, 0xD6CDB8);            /* tower */
  mb_cone(b, cx - 1, cz - 19, y + 13, 4.4f, 6, 0x2F3A33, 4);
  float fx = cx + 25, fz = cz - 8;                                             /* flag */
  mb_box(b, fx - 0.1f, y, fz - 0.1f, fx + 0.1f, y + 14, fz + 0.1f, 0xDADADA);
  mb_box(b, fx + 0.1f, y + 11.4f, fz - 0.04f, fx + 5.2f, y + 13.9f, fz + 0.04f, 0xBA0C2F);
  mb_box(b, fx + 1.5f, y + 11.4f, fz - 0.05f, fx + 2.2f, y + 13.9f, fz + 0.05f, 0xFFFFFF);
  mb_box(b, fx + 0.1f, y + 12.3f, fz - 0.05f, fx + 5.2f, y + 13.0f, fz + 0.05f, 0xFFFFFF);
  mb_box(b, fx + 1.7f, y + 11.4f, fz - 0.06f, fx + 2.0f, y + 13.9f, fz + 0.06f, 0x00205B);
  mb_box(b, fx + 0.1f, y + 12.5f, fz - 0.06f, fx + 5.2f, y + 12.8f, fz + 0.06f, 0x00205B);
  /* a path zig-zagging up the west slope (just paint, the hill is too steep to walk) */
  for (i = 0; i < 4; i++) {
    float t0 = i / 4.0f, t1 = (i + 1) / 4.0f, a0 = PI + (i & 1 ? 0.25f : -0.25f), a1 = PI + (i & 1 ? -0.25f : 0.25f);
    V3 p0 = v3(cx + cosf(a0) * (r0 - (r0 - r1) * t0), h * t0 + 0.15f, cz + sinf(a0) * (r0 - (r0 - r1) * t0));
    V3 p1 = v3(cx + cosf(a1) * (r0 - (r0 - r1) * t1), h * t1 + 0.15f, cz + sinf(a1) * (r0 - (r0 - r1) * t1));
    wall_seg(b, p1, p0, fminf(p0.y, p1.y) - 0.3f, 0.35f, 1.6f, 0xB9A982);
  }
}

void models_init(void) {
  MeshB b = {0};
  static const uint32_t SHIRT[PED_VARIANTS] = {0x2F5D8A, 0xA83232, 0x3F7A47, 0xD8D2C0, 0x5A4A7A, 0xC9862C, 0x333333, 0x7FA6C9};
  static const uint32_t PANTS[4] = {0x2A3442, 0x3A3A3A, 0x5C4A36, 0x1F2A3A};
  static const uint32_t SKIN[4] = {0xE9C6A5, 0xD4A27E, 0xB07B57, 0x7A5038};
  static const uint32_t HAIR[4] = {0x2B1E14, 0xC9A35A, 0x5A3A22, 0x8A8A8A};
  int i;
  for (i = 0; i < PED_VARIANTS; i++) {
    uint32_t sh = SHIRT[i], pa = PANTS[i % 4], sk = SKIN[(i * 3) % 4], ha = HAIR[(i * 5 + 1) % 4];
    ped(&b, sh, pa, sk, ha); M_PED[i] = done(&b);
    ped_part(&b, 0, sh, pa, sk, ha); PED_PARTS[i].part[0] = done(&b);
    int k; for (k = 1; k < 5; k++) { ped_part(&b, k, sh, pa, sk, ha); PED_PARTS[i].part[k] = done(&b); }
  }

  static const uint32_t CARC[CAR_COLORS] = {0xC9CCD1, 0x1E1F22, 0x8E1B1B, 0x1E3F73, 0xE9E7E1, 0x4F6B4C, 0x6A6E75};
  for (i = 0; i < CAR_COLORS; i++) { car(&b, CARC[i], 0); M_CAR[i] = done(&b); }
  car(&b, 0xF4F4F2, 1); M_POLICE = done(&b);
  car(&b, 0x3A3D42, 0);   /* unmarked: dark saloon, blue lights hidden in the grille */
  mb_panel(&b, 1, -2.33f, -0.45f, -0.2f, 0.6f, 0.7f, 0x203A5C); mb_panel(&b, 1, -2.33f, 0.2f, 0.45f, 0.6f, 0.7f, 0x203A5C);
  M_UNMARKED = done(&b);
  /* police dog (German shepherd colours) */
  mb_box(&b, -0.14f, 0.32f, -0.42f, 0.14f, 0.6f, 0.38f, 0x6A4A2A); mb_box(&b, -0.1f, 0.5f, -0.62f, 0.1f, 0.72f, -0.4f, 0x2A2018);
  mb_box(&b, -0.05f, 0.5f, -0.74f, 0.05f, 0.6f, -0.6f, 0x2A2018); mb_box(&b, -0.09f, 0.72f, -0.5f, -0.03f, 0.82f, -0.46f, 0x2A2018); mb_box(&b, 0.03f, 0.72f, -0.5f, 0.09f, 0.82f, -0.46f, 0x2A2018);
  { int k; for (k = 0; k < 4; k++) { float lx = k & 1 ? 0.07f : -0.12f, lz = k & 2 ? 0.28f : -0.32f; mb_box(&b, lx, 0, lz, lx + 0.05f, 0.34f, lz + 0.06f, 0x4A3420); } }
  mb_box(&b, -0.03f, 0.45f, 0.38f, 0.03f, 0.52f, 0.62f, 0x2A2018);
  M_DOG = done(&b);
  { /* town bus: green and white, 12 m */
    int k;
    mb_box(&b, -1.25f, 0.35f, -6, 1.25f, 1.4f, 6, 0x2E7D4F);
    mb_box(&b, -1.25f, 1.4f, -6, 1.25f, 3.1f, 6, 0xF0F0EC);
    mb_panel(&b, 2, 1.255f, -5.6f, 5.2f, 1.55f, 2.6f, 0x26313C); mb_panel(&b, 3, -1.255f, -5.6f, 5.2f, 1.55f, 2.6f, 0x26313C);
    mb_panel(&b, 1, -6.01f, -1.1f, 1.1f, 1.2f, 2.8f, 0x26313C); mb_panel(&b, 0, 6.01f, -1.0f, 1.0f, 1.7f, 2.7f, 0x26313C);
    mb_panel(&b, 1, -6.02f, -0.9f, 0.9f, 2.82f, 3.05f, 0x151515); mb_text(&b, 1, -6.03f, 0, 3.0f, 0.03f, "1 SENTRUM", 0xF2C21B);
    mb_text(&b, 2, 1.26f, 0, 1.25f, 0.06f, "OSTFOLD", 0xFFFFFF); mb_text(&b, 3, -1.26f, 0, 1.25f, 0.06f, "OSTFOLD", 0xFFFFFF);
    for (k = 0; k < 2; k++) { float z = k ? 4.2f : -4.0f; mb_box(&b, -1.3f, 0, z - 0.5f, -1.0f, 0.9f, z + 0.5f, 0x1A1A1A); mb_box(&b, 1.0f, 0, z - 0.5f, 1.3f, 0.9f, z + 0.5f, 0x1A1A1A); }
    M_BUS = done(&b);
    /* cyclist */
    mb_box(&b, -0.02f, 0, -0.8f, 0.02f, 0.66f, -0.3f, 0x1A1A1A); mb_box(&b, -0.02f, 0, 0.3f, 0.02f, 0.66f, 0.8f, 0x1A1A1A);
    mb_box(&b, -0.025f, 0.5f, -0.6f, 0.025f, 0.56f, 0.6f, 0xB82020); mb_box(&b, -0.025f, 0.56f, 0.25f, 0.025f, 0.85f, 0.3f, 0xB82020);
    mb_box(&b, -0.2f, 0.95f, -0.6f, 0.2f, 0.99f, -0.55f, 0x2A2A2A);
    mb_box(&b, -0.18f, 0.9f, -0.2f, 0.18f, 1.45f, 0.25f, 0x2F6A8C); mb_box(&b, -0.11f, 1.45f, -0.25f, 0.11f, 1.7f, -0.03f, 0xE9C6A5);
    mb_box(&b, -0.13f, 1.62f, -0.27f, 0.13f, 1.78f, 0.0f, 0xE04848);
    mb_box(&b, -0.15f, 0.4f, -0.15f, -0.05f, 0.95f, 0.05f, 0x2A3442); mb_box(&b, 0.05f, 0.4f, -0.15f, 0.15f, 0.95f, 0.05f, 0x2A3442);
    M_BIKE = done(&b);
    /* harbour ferry */
    mb_box(&b, -4.5f, -0.8f, -15, 4.5f, 1.4f, 15, 0xF2F2EE);
    mb_panel(&b, 2, 4.51f, -15, 15, 0.2f, 0.8f, 0x1F4E8C); mb_panel(&b, 3, -4.51f, -15, 15, 0.2f, 0.8f, 0x1F4E8C);
    mb_box(&b, -3.5f, 1.4f, -9, 3.5f, 4.0f, 7, 0xE8E6DE);
    mb_panel(&b, 2, 3.51f, -8.5f, 6.5f, 2.6f, 3.5f, 0x26313C); mb_panel(&b, 3, -3.51f, -8.5f, 6.5f, 2.6f, 3.5f, 0x26313C);
    mb_box(&b, -0.8f, 4.0f, 1, 0.8f, 6.5f, 3, 0x1F4E8C);
    mb_text(&b, 2, 4.52f, 0, 1.3f, 0.09f, "HALDEN", 0x1F4E8C); mb_text(&b, 3, -4.52f, 0, 1.3f, 0.09f, "HALDEN", 0x1F4E8C);
    M_FERRY = done(&b);
    /* police helicopter */
    mb_box(&b, -0.9f, -0.9f, -2.2f, 0.9f, 0.6f, 1.2f, 0x1B3A6B); mb_box(&b, -0.85f, -0.3f, -2.6f, 0.85f, 0.5f, -2.2f, 0x26313C);
    mb_box(&b, -0.25f, -0.2f, 1.2f, 0.25f, 0.3f, 6.0f, 0xF2F2EE); mb_box(&b, -0.05f, 0.3f, 5.4f, 0.05f, 1.4f, 6.0f, 0x1B3A6B);
    mb_box(&b, -1.0f, -1.3f, -1.6f, -0.9f, -1.2f, 1.0f, 0x2A2C30); mb_box(&b, 0.9f, -1.3f, -1.6f, 1.0f, -1.2f, 1.0f, 0x2A2C30);
    mb_box(&b, -0.2f, 0.6f, -0.3f, 0.2f, 0.9f, 0.3f, 0x2A2C30);
    mb_text(&b, 2, 0.91f, -0.5f, 0.2f, 0.05f, "POLITI", 0xF2C21B); mb_text(&b, 3, -0.91f, -0.5f, 0.2f, 0.05f, "POLITI", 0xF2C21B);
    M_HELI = done(&b);
    mb_box(&b, -5.5f, 0.9f, -0.15f, 5.5f, 0.95f, 0.15f, 0x2A2C30); mb_box(&b, -0.15f, 0.9f, -5.5f, 0.15f, 0.95f, 5.5f, 0x2A2C30);
    M_ROTOR = done(&b);
  }
  /* police officer: dark uniform, yellow high-vis vest, cap */
  ped(&b, 0x1F2533, 0x1F2533, 0xE2BC98, 0x2B1E14); officer_extras(&b); M_OFFICER = done(&b);
  ped_part(&b, 0, 0x1F2533, 0x1F2533, 0xE2BC98, 0x2B1E14); officer_extras(&b); OFFICER_PARTS.part[0] = done(&b);
  { int k; for (k = 1; k < 5; k++) { ped_part(&b, k, 0x1F2533, 0x1F2533, 0xE2BC98, 0x2B1E14); OFFICER_PARTS.part[k] = done(&b); } }
  { /* prisoner transport van */
    int k, row;
    mb_box(&b, -0.98f, 0.35f, -1.5f, 0.98f, 2.35f, 2.7f, 0xF4F4F2);
    mb_box(&b, -0.98f, 0.35f, -2.7f, 0.98f, 1.15f, -1.5f, 0xF4F4F2);
    mb_quad(&b, v3(-0.98f, 1.15f, -2.7f), v3(-0.98f, 2.2f, -1.5f), v3(0.98f, 2.2f, -1.5f), v3(0.98f, 1.15f, -2.7f), 0x26313C);
    for (k = 0; k < 26; k++) for (row = 0; row < 2; row++) {
      uint32_t c = ((k + row) & 1) ? 0x151515 : 0xF2C21B; float z0 = -2.7f + k * 0.207f;
      mb_panel(&b, 2, 0.985f, z0, z0 + 0.207f, 0.75f + row * 0.16f, 0.91f + row * 0.16f, c);
      mb_panel(&b, 3, -0.985f, z0, z0 + 0.207f, 0.75f + row * 0.16f, 0.91f + row * 0.16f, c);
    }
    mb_text(&b, 2, 0.985f, 0.6f, 1.75f, 0.05f, "POLITI", 0x151515);
    mb_text(&b, 3, -0.985f, 0.6f, 1.75f, 0.05f, "POLITI", 0x151515);
    mb_panel(&b, 0, 2.71f, -0.9f, 0.9f, 0.5f, 2.2f, 0xDCDCD8);
    mb_box(&b, -0.5f, 2.35f, -1.4f, 0.5f, 2.45f, -1.1f, 0x2A6BFF);
    for (k = 0; k < 2; k++) { float z = k ? 1.9f : -1.9f; mb_box(&b, -1.02f, 0, z - 0.35f, -0.74f, 0.68f, z + 0.35f, 0x1A1A1A); mb_box(&b, 0.74f, 0, z - 0.35f, 1.02f, 0.68f, z + 0.35f, 0x1A1A1A); }
    M_VAN = done(&b);
    /* tow truck: yellow cab, flatbed, orange beacon */
    mb_box(&b, -1.05f, 0.45f, -3.1f, 1.05f, 2.4f, -1.3f, 0xE8B01C);
    mb_panel(&b, 1, -3.11f, -0.9f, 0.9f, 1.5f, 2.25f, 0x26313C);
    mb_box(&b, -1.05f, 0.9f, -1.3f, 1.05f, 1.15f, 3.4f, 0x3A3C40);
    mb_box(&b, -1.05f, 1.15f, 3.1f, 1.05f, 1.55f, 3.4f, 0x2A2C30);
    mb_box(&b, -0.35f, 2.4f, -2.4f, 0.35f, 2.55f, -2.1f, 0xFF8A1E);
    mb_text(&b, 2, 1.055f, -2.2f, 1.6f, 0.035f, "BERGING", 0x151515);
    mb_text(&b, 3, -1.055f, -2.2f, 1.6f, 0.035f, "BERGING", 0x151515);
    for (k = 0; k < 3; k++) { float z = k == 0 ? -2.4f : (k == 1 ? 1.6f : 2.7f); mb_box(&b, -1.08f, 0, z - 0.4f, -0.78f, 0.8f, z + 0.4f, 0x1A1A1A); mb_box(&b, 0.78f, 0, z - 0.4f, 1.08f, 0.8f, z + 0.4f, 0x1A1A1A); }
    M_TOW = done(&b);
  }
  mb_box(&b, -0.26f, 1.52f, -0.09f, 0.26f, 1.67f, 0.13f, 0x4FA2FF); M_POD_ON = done(&b);
  mb_box(&b, -0.26f, 1.52f, -0.09f, 0.26f, 1.67f, 0.13f, 0x203A5C); M_POD_OFF = done(&b);

  /* cockpit, seen from the driver's seat (driver on the left, eye at about -0.37, 1.15, 0.1) */
  mb_box(&b, -0.9f, 0.62f, -1.05f, 0.9f, 0.97f, -0.62f, 0x2A2C30);
  mb_box(&b, -0.52f, 0.97f, -0.9f, -0.22f, 1.13f, -0.72f, 0x222427);   /* instrument cluster */
  mb_box(&b, -0.86f, 0.92f, -0.66f, 0.86f, 0.935f, 1.42f, 0x26282B);  /* interior: covers the body's top */
  mb_box(&b, -0.16f, 0.3f, -0.95f, 0.16f, 0.96f, 0.25f, 0x303236);    /* centre console */
  mb_box(&b, -0.66f, 0.935f, -0.1f, -0.08f, 1.0f, 0.5f, 0x2E3034);    /* driver's legs and seat */
  mb_box(&b, -0.9f, 0.3f, -0.95f, -0.84f, 0.98f, 1.3f, 0x3A3C40);     /* doors */
  mb_box(&b, 0.84f, 0.3f, -0.95f, 0.9f, 0.98f, 1.3f, 0x3A3C40);
  mb_box(&b, -0.86f, 0.95f, -0.96f, -0.78f, 1.45f, -0.86f, 0x3A3C40);  /* A-pillars */
  mb_box(&b, 0.78f, 0.95f, -0.96f, 0.86f, 1.45f, -0.86f, 0x3A3C40);
  bottom(&b, -0.86f, 1.42f, -0.95f, 0.86f, 1.4f, 0x6A6C70);            /* roof lining */
  mb_box(&b, -0.07f, 1.3f, -0.84f, 0.07f, 1.36f, -0.8f, 0x1A1A1A);     /* mirror */
  mb_box(&b, 0.1f, 0.3f, 0.25f, 0.75f, 0.75f, 0.85f, 0x2E3034);        /* passenger seat */
  mb_box(&b, 0.22f, 1.05f, 0.62f, 0.62f, 1.3f, 0.74f, 0x2E3034);
  mb_box(&b, 0.21f, 0.75f, -0.58f, 0.25f, 0.98f, -0.54f, 0x111111);    /* laptop mount */
  mb_box(&b, 0.02f, 0.98f, -0.66f, 0.46f, 1.0f, -0.4f, 0x2B2D31);      /* laptop keyboard */
  M_COCKPIT = done(&b);
  for (i = 0; i < 12; i++) {   /* steering wheel ring, facing +z (the driver) */
    float a0 = i * 2 * PI / 12, a1 = (i + 1) * 2 * PI / 12, ri = 0.16f, ro = 0.195f;
    mb_quad(&b, v3(ri * cosf(a0), ri * sinf(a0), 0), v3(ro * cosf(a0), ro * sinf(a0), 0), v3(ro * cosf(a1), ro * sinf(a1), 0), v3(ri * cosf(a1), ri * sinf(a1), 0), 0x1B1B1D);
  }
  mb_box(&b, -0.16f, -0.02f, -0.03f, 0.16f, 0.02f, 0.0f, 0x1B1B1D);
  mb_box(&b, -0.02f, -0.16f, -0.03f, 0.02f, 0.0f, 0.0f, 0x1B1B1D);
  mb_box(&b, -0.05f, -0.05f, -0.04f, 0.05f, 0.05f, 0.005f, 0x26282C);
  M_WHEEL = done(&b);
  mb_box(&b, -0.22f, -0.15f, -0.02f, 0.22f, 0.15f, 0.0f, 0x2B2D31); M_LAPTOP = done(&b);

  /* things in hand (camera space: camera looks down -z) */
  mb_box(&b, -0.04f, -0.035f, -0.22f, 0.04f, 0.05f, 0.02f, 0x3A3D42);
  mb_box(&b, -0.033f, -0.028f, -0.27f, 0.033f, 0.043f, -0.22f, 0x111111);
  mb_box(&b, -0.022f, -0.17f, -0.05f, 0.022f, -0.035f, 0.0f, 0x2A2C30);
  M_RADAR = done(&b);
  mb_box(&b, -0.036f, -0.09f, -0.022f, 0.036f, 0.066f, 0.0f, 0x1B1C1E);
  mb_box(&b, 0.014f, 0.066f, -0.016f, 0.024f, 0.14f, -0.006f, 0x111111);
  mb_box(&b, -0.022f, 0.066f, -0.015f, -0.006f, 0.08f, -0.005f, 0xB52020);
  M_RADIO = done(&b);
  mb_box(&b, -0.04f, -0.082f, -0.008f, 0.04f, 0.082f, 0.0f, 0x111214); M_PHONE = done(&b);
  mb_box(&b, -0.108f, -0.138f, -0.012f, 0.108f, 0.138f, -0.004f, 0x1C1C1C);
  mb_box(&b, -0.1f, -0.13f, -0.006f, 0.1f, 0.13f, 0.0f, 0xF3EBD2);
  M_NOTEBOOK = done(&b);
  mb_box(&b, -0.043f, -0.027f, -0.002f, 0.043f, 0.027f, 0.0f, 0xD7E3EC); M_IDCARD = done(&b);
  mb_box(&b, -0.045f, -0.2f, 0.02f, 0.045f, -0.06f, 0.4f, 0x1E2A44);   /* sleeve */
  mb_box(&b, -0.04f, -0.1f, -0.03f, 0.04f, -0.02f, 0.04f, 0xE2BC98);    /* hand */
  M_HANDS = done(&b);
  mb_box(&b, -0.045f, -0.07f, -0.03f, 0.045f, 0.05f, 0.0f, 0x2A2C30); mb_box(&b, -0.038f, 0.05f, -0.02f, 0.038f, 0.056f, -0.01f, 0x111111); M_PRINTER = done(&b);

  mb_cone(&b, 0, 0, 0, 0.45f, -0.9f, 0xF2C21B, 4);
  mb_cone(&b, 0, 0, 0, 0.45f, 0.12f, 0xF2C21B, 4);
  M_MARKER = done(&b);
  fortress(&b); M_FORTRESS = done(&b);
  { /* the Svinesund bridge arch: a concrete arch springing from both shores, over the deck */
    int k; float cx = BORDER_CX * CHUNK + 6, z0 = WATER_Z * CHUNK + 40, z1 = SWEDEN_Z * CHUNK - 10, zm = (z0 + z1) * 0.5f, span = (z1 - z0) * 0.5f;
    for (k = 0; k < 24; k++) {
      float a0 = PI * k / 24, a1 = PI * (k + 1) / 24;
      float za = zm - cosf(a0) * span, zb = zm - cosf(a1) * span, ya = sinf(a0) * 62 - 8, yb = sinf(a1) * 62 - 8;
      V3 p0 = v3(cx - 3.0f, ya, za), p1 = v3(cx - 3.0f, yb, zb), q0 = v3(cx + 3.0f, ya, za), q1 = v3(cx + 3.0f, yb, zb);
      V3 u0 = v3(cx - 3.0f, ya + 5, za), u1 = v3(cx - 3.0f, yb + 5, zb), w0 = v3(cx + 3.0f, ya + 5, za), w1 = v3(cx + 3.0f, yb + 5, zb);
      mb_quad(&b, u0, u1, w1, w0, 0xC9C6BE);   /* top */
      mb_quad(&b, p0, q0, q1, p1, 0xA9A69E);   /* underside */
      mb_quad(&b, q0, w0, w1, q1, 0xBDBAB2);   /* east face */
      mb_quad(&b, p1, u1, u0, p0, 0xBDBAB2);   /* west face */
      if (k % 3 == 1 && ya > 4) mb_box(&b, cx - 0.3f, 0.0f, za - 0.3f, cx + 0.3f, ya, za + 0.3f, 0xA9A69E);   /* hangers to the deck */
    }
  }
  M_ARCH = done(&b);
  { int k; mb_box(&b, -2.2f, 0, -0.2f, 2.2f, 0.06f, 0.2f, 0x1A1A1A);   /* spike strip across a lane */
    for (k = 0; k < 22; k++) mb_cone(&b, -2.1f + k * 0.2f, 0, 0.06f, 0.05f, 0.1f, 0x9A9A9A, 3);
    M_SPIKES = done(&b); }
  mb_box(&b, -0.35f, 0, -0.02f, 0.35f, 0.04f, 0.02f, 0xB82020); mb_box(&b, 0.3f, 0, -0.02f, 0.38f, 0.04f, 0.1f, 0xB82020); M_CROWBAR = done(&b);
  mb_cone(&b, 0, 0, 0, 0.14f, 0.28f, 0xF2C21B, 4); mb_text(&b, 0, 0.06f, 0, 0.2f, 0.018f, "1", 0x151515); M_EVMARKER = done(&b);
  mb_box(&b, -0.2f, 0, -0.15f, 0.2f, 0.3f, 0.15f, 0x3A6A3A); mb_box(&b, -0.05f, 0.3f, -0.02f, 0.05f, 0.4f, 0.02f, 0x2A4A2A); M_BAG = done(&b);
}
