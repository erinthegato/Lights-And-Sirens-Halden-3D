/* All the small models (people, cars, the cockpit, things the officer holds), built in code
   once at start-up and kept on the GPU. Cars and people face -z. */
#include "game.h"
#include "glinc.h"

Model M_PED[PED_VARIANTS], M_CAR[CAR_COLORS], M_POLICE, M_POD_ON, M_POD_OFF;
Model M_COCKPIT, M_WHEEL, M_LAPTOP, M_RADAR, M_RADIO, M_PHONE, M_NOTEBOOK, M_IDCARD, M_MARKER, M_HANDS;

static Model done(MeshB *b) { Model m = model_upload(b); mb_free(b); return m; }

static void bottom(MeshB *b, float x0, float y, float z0, float x1, float z1, uint32_t c) {
  mb_quad(b, v3(x0, y, z0), v3(x1, y, z0), v3(x1, y, z1), v3(x0, y, z1), c);
}

static void ped(MeshB *b, uint32_t shirt, uint32_t pants, uint32_t skin, uint32_t hair) {
  mb_box(b, -0.2f, 0, -0.1f, -0.04f, 0.86f, 0.1f, pants);
  mb_box(b, 0.04f, 0, -0.1f, 0.2f, 0.86f, 0.1f, pants);
  mb_box(b, -0.22f, 0, -0.16f, -0.03f, 0.08f, 0.1f, 0x222222);
  mb_box(b, 0.03f, 0, -0.16f, 0.22f, 0.08f, 0.1f, 0x222222);
  mb_box(b, -0.25f, 0.84f, -0.13f, 0.25f, 1.46f, 0.13f, shirt);
  mb_box(b, -0.35f, 0.82f, -0.08f, -0.25f, 1.42f, 0.08f, shirt);
  mb_box(b, 0.25f, 0.82f, -0.08f, 0.35f, 1.42f, 0.08f, shirt);
  mb_box(b, -0.34f, 0.7f, -0.07f, -0.26f, 0.82f, 0.07f, skin);
  mb_box(b, 0.26f, 0.7f, -0.07f, 0.34f, 0.82f, 0.07f, skin);
  mb_box(b, -0.06f, 1.46f, -0.06f, 0.06f, 1.53f, 0.06f, skin);
  mb_box(b, -0.115f, 1.52f, -0.12f, 0.115f, 1.78f, 0.11f, skin);
  mb_box(b, -0.125f, 1.72f, -0.13f, 0.125f, 1.83f, 0.13f, hair);
  mb_box(b, -0.125f, 1.56f, 0.09f, 0.125f, 1.75f, 0.13f, hair);
  mb_panel(b, 1, -0.121f, -0.08f, -0.03f, 1.64f, 1.68f, 0x202020);   /* eyes */
  mb_panel(b, 1, -0.121f, 0.03f, 0.08f, 1.64f, 1.68f, 0x202020);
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

void models_init(void) {
  MeshB b = {0};
  static const uint32_t SHIRT[PED_VARIANTS] = {0x2F5D8A, 0xA83232, 0x3F7A47, 0xD8D2C0, 0x5A4A7A, 0xC9862C, 0x333333, 0x7FA6C9};
  static const uint32_t PANTS[4] = {0x2A3442, 0x3A3A3A, 0x5C4A36, 0x1F2A3A};
  static const uint32_t SKIN[4] = {0xE9C6A5, 0xD4A27E, 0xB07B57, 0x7A5038};
  static const uint32_t HAIR[4] = {0x2B1E14, 0xC9A35A, 0x5A3A22, 0x8A8A8A};
  int i;
  for (i = 0; i < PED_VARIANTS; i++) { ped(&b, SHIRT[i], PANTS[i % 4], SKIN[(i * 3) % 4], HAIR[(i * 5 + 1) % 4]); M_PED[i] = done(&b); }

  static const uint32_t CARC[CAR_COLORS] = {0xC9CCD1, 0x1E1F22, 0x8E1B1B, 0x1E3F73, 0xE9E7E1, 0x4F6B4C, 0x6A6E75};
  for (i = 0; i < CAR_COLORS; i++) { car(&b, CARC[i], 0); M_CAR[i] = done(&b); }
  car(&b, 0xF4F4F2, 1); M_POLICE = done(&b);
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

  mb_cone(&b, 0, 0, 0, 0.45f, -0.9f, 0xF2C21B, 4);
  mb_cone(&b, 0, 0, 0, 0.45f, 0.12f, 0xF2C21B, 4);
  M_MARKER = done(&b);
}
