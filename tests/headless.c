/* Headless test: runs the real game code with OSMesa (software OpenGL, no window), plays a scripted
   shift with fake buttons and rear-touch gestures, checks the results and saves screenshots.
   Usage: lash_test <screenshot dir>     exit code 0 = every check passed */
#include <GL/osmesa.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../src/game.h"
#include "../src/glinc.h"

static unsigned char fb[SCREEN_W * SCREEN_H * 4];
static const char *shots = ".";
static int fails;
static Input in;

#define CHECK(c, ...) do { if (c) { printf("ok   "); } else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

static void shot(const char *name) {
  char path[256];
  int y;
  game_render();
  glFinish();
  snprintf(path, sizeof path, "%s/%s.ppm", shots, name);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
  for (y = SCREEN_H - 1; y >= 0; y--) {
    int x;
    for (x = 0; x < SCREEN_W; x++) fwrite(&fb[(y * SCREEN_W + x) * 4], 1, 3, f);
  }
  fclose(f);
}

static void frames(int n) { int i; for (i = 0; i < n; i++) { game_frame(&in, 1.0f / 30); world_flush(); } }   /* same result on any machine */
static void press(unsigned b) { in.buttons |= b; frames(1); in.buttons &= ~b; frames(1); }
static void back_tap(int fingers) {
  int i;
  in.back_n = fingers;
  for (i = 0; i < fingers; i++) { in.back_x[i] = 0.5f + i * 0.1f; in.back_y[i] = 0.5f; }
  frames(3); in.back_n = 0; frames(1);
}
static void back_swipe(float x0, float y0, float x1, float y1) {
  int i;
  in.back_n = 1;
  for (i = 0; i <= 7; i++) { in.back_x[0] = x0 + (x1 - x0) * i / 7; in.back_y[0] = y0 + (y1 - y0) * i / 7; frames(1); }
  in.back_n = 0; frames(1);
}
static void front_tap(float x, float y) { in.front_n = 1; in.front_x[0] = x; in.front_y[0] = y; frames(1); in.front_n = 0; frames(1); }
static void face(float x, float z) { G.pl.yaw = yaw_to(x - G.pl.p.x, z - G.pl.p.z); G.pl.pitch = 0; }

static void ensure_loaded(void) { world_update(G.pl.p.x, G.pl.p.z); world_flush(); frames(2); }
static int select_opt(int opt) {
  int i;
  for (i = 0; i < G.nb.nopt; i++) if (G.nb.opt[i] == opt) { G.nb.sel = i; return 1; }
  return 0;
}

int main(int argc, char **argv) {
  if (argc > 1) shots = argv[1];
  mkdir(shots, 0755);
  mkdir("save_test", 0755);
  remove("save_test/records.dat");
  OSMesaContext ctx = OSMesaCreateContextExt(OSMESA_RGBA, 24, 0, 0, NULL);
  if (!ctx || !OSMesaMakeCurrent(ctx, fb, GL_UNSIGNED_BYTE, SCREEN_W, SCREEN_H)) { printf("no OSMesa\n"); return 2; }

  clock_t t0 = clock();
  game_init("save_test");
  CHECK(G.tut_step == 1 && G.partner_on, "first shift starts the tutorial with a partner");
  CHECK(voice_loaded() == V_COUNT, "all %d voice clips load", voice_loaded());
  G.tut_step = 0; G.partner_on = 0;
  world_flush();
  frames(3);
  CHECK(G.mode == MODE_PLAY, "loads into the shift (%d chunks live)", world_live());
  CHECK(world_live() >= 49, "7x7 chunks streamed in around the player");
  printf("     chunk build + upload time: %.0f ms, %d vertices loaded\n", (clock() - t0) * 1000.0 / CLOCKS_PER_SEC, world_verts());
  shot("01_station");
  face(STATION_X + 18, 0 * CHUNK + 40); G.pl.pitch = 0.12f; shot("02_station_front");

  /* sprint toggle with a rear tap, walking down Storgata */
  G.pl.p = v3(16, 0, 20); face(16, -60);
  back_tap(1);
  CHECK(G.pl.sprint == 1, "rear tap turns sprint on");
  float z0 = G.pl.p.z;
  in.ly = -1; frames(60); in.ly = 0;
  CHECK(z0 - G.pl.p.z > 10, "sprinting covers ground (%.1f m in 2 s)", z0 - G.pl.p.z);
  CHECK(G.pl.stamina < 1, "sprinting uses stamina (%.2f)", G.pl.stamina);
  shot("03_street");
  back_tap(1);
  CHECK(G.pl.sprint == 0, "second rear tap turns sprint off");
  back_swipe(0.5f, 0.2f, 0.5f, 0.8f);
  CHECK(G.pl.crouch == 1, "rear swipe down crouches");
  back_swipe(0.5f, 0.2f, 0.5f, 0.8f);
  in.back_n = 1; in.back_x[0] = 0.3f; in.back_y[0] = 0.4f; frames(45); in.back_n = 0; frames(1);
  CHECK(G.pl.sprint == 0 && G.pl.crouch == 0 && G.pl.equip == EQ_HANDS, "resting fingers on the rear pad do nothing");

  /* items: radar gun and phone */
  back_swipe(0.3f, 0.5f, 0.75f, 0.5f);
  CHECK(G.pl.equip == EQ_RADAR, "rear swipe right takes the radar gun");
  int ci = -1, tries;
  for (tries = 0; tries < 20 && ci < 0; tries++) ci = car_spawn_near(G.pl.p.x, G.pl.p.z, 10, 150, 0);
  CHECK(ci >= 0, "a car to clock");
  if (ci >= 0) {
    Car *c = &G.cars[ci];
    c->speed = c->cruise;
    G.pl.p = v3(c->p.x + fwdx(c->yaw) * 40 + fwdz(c->yaw) * 6, 0, c->p.z + fwdz(c->yaw) * 40 - fwdx(c->yaw) * 6);
    in.buttons |= BTN_R;
    int k; for (k = 0; k < 20; k++) { G.pl.yaw = yaw_to(c->p.x - G.pl.p.x, c->p.z - G.pl.p.z); G.pl.pitch = atan2f(0.8f - 1.68f, dist2d(c->p.x, c->p.z, G.pl.p.x, G.pl.p.z)); frames(1); }
    CHECK(G.pl.radar_t > 0 && G.pl.radar_kmh > 10, "radar gun clocks a car (%d km/h)", G.pl.radar_kmh);
    shot("04_radar");
    in.buttons &= ~BTN_R; frames(10);
  }
  back_tap(2);
  CHECK(G.pl.equip == EQ_PHONE, "two-finger rear tap brings out the phone");
  frames(20); shot("05_phone");
  back_tap(2);

  /* stop a pedestrian: notebook, ID card, name check over the radio, search, arrest */
  G.pl.p = v3(20, 0, -20);
  ensure_loaded();
  int pi = person_new(0);
  PERS[pi].warrant = CH_BURGLARY; PERS[pi].truth = 1 << CH_WARRANT | 1 << CH_BURGLARY; PERS[pi].items = IT_TOOLS | IT_STOLEN;
  int ped = ped_spawn_at(G.pl.p.x, G.pl.p.z - 1.6f, pi, 0);
  G.peds[ped].will_flee = 0;
  face(G.peds[ped].p.x, G.peds[ped].p.z); G.pl.pitch = -0.1f;
  press(BTN_CROSS);
  CHECK(G.nb.open && G.peds[ped].state == PS_STOPPED, "X stops the person and opens the notebook");
  select_opt(OPT_ID); press(BTN_CROSS);
  CHECK(PERS[pi].known && G.card_t > 0, "asking for ID hands over the ID card");
  frames(10); shot("06_notebook_id");
  frames(90);
  CHECK(PERS[pi].evid & (1 << CH_WARRANT), "radio name check finds the warrant");
  shot("07_radio");
  select_opt(OPT_SEARCH); press(BTN_CROSS);
  CHECK(PERS[pi].evid & (1 << CH_BURGLARY), "search finds burglary tools");
  /* tap the notebook on the front screen: arrest */
  int row = -1, k;
  for (k = 0; k < G.nb.nopt; k++) if (G.nb.opt[k] == OPT_ARREST) row = k;
  shot("08_notebook_search");
  select_opt(OPT_ARREST); press(BTN_CROSS);
  CHECK(G.pl.escort == ped, "arrest: suspect cuffed and escorted");
  (void)row;
  frames(60);
  CHECK(G.peds[ped].state == PS_ESCORT, "suspect follows the officer");

  /* walk the suspect to the car, seat them, get in */
  G.pl.p = v3(G.pc.p.x - 1.6f, 0, G.pc.p.z); G.peds[ped].p = v3(G.pc.p.x - 2.5f, 0.15f, G.pc.p.z + 1);
  ensure_loaded();
  face(G.pc.p.x, G.pc.p.z);
  press(BTN_CROSS);
  CHECK(G.pl.custody == pi && !G.pl.in_car, "X by the car puts the prisoner in the back");
  press(BTN_TRIANGLE);
  CHECK(G.pl.in_car, "Triangle gets in the patrol car");
  frames(10); shot("09_cockpit");
  press(BTN_CIRCLE);
  CHECK(G.pc.lights, "Circle: blue lights on");
  back_tap(1);
  CHECK(G.pc.siren, "rear tap in the car: siren on");
  back_swipe(0.3f, 0.5f, 0.75f, 0.5f);
  CHECK(G.pc.tone == 1, "rear swipe right: next siren tone (yelp)");
  frames(8); shot("10_lights");
  { int k3; for (k3 = 0; k3 < MAX_CARS; k3++) G.cars[k3].active = 0; }
  in.buttons |= BTN_R; frames(90); in.buttons &= ~BTN_R;
  CHECK(G.pc.speed > 10, "the patrol car drives (%.0f km/h)", G.pc.speed * 3.6f);
  shot("11_driving");
  in.buttons |= BTN_L; frames(60); in.buttons &= ~BTN_L;

  /* booking at the station bay, on the MDT */
  G.pc.p = v3(STATION_X, 0, STATION_Z); G.pc.yaw = 0; G.pc.speed = 0; G.pc.siren = 0; G.pc.lights = 0;
  ensure_loaded();
  press(BTN_CROSS);
  CHECK(G.mdt_open && G.mdt_page == MDT_BOOKING, "X at the booking bay opens booking on the MDT");
  frames(30); shot("12_booking");
  G.mdt_sel = CH_BURGLARY; press(BTN_CROSS);
  G.mdt_sel = CH_WARRANT; press(BTN_CROSS);
  G.mdt_sel = CH_ASSAULT; press(BTN_CROSS);    /* a charge with no basis: the court should drop it */
  CHECK(G.book_sel == (1 << CH_BURGLARY | 1 << CH_WARRANT | 1 << CH_ASSAULT), "charges ticked");
  G.mdt_sel = CH_COUNT; press(BTN_CROSS);
  CHECK(ncases == 1 && CASES[0].status == CASE_PENDING && G.pl.custody < 0, "case filed, prisoner booked");
  frames(10); shot("13_reports");
  press(BTN_R); frames(10);
  CHECK(G.mdt_page == MDT_COURT, "R flips the MDT to the court docket");
  { int t; for (t = 0; t < 2400; t++) game_frame(&in, 0.1f); }
  CHECK(CASES[0].status != CASE_PENDING, "court gives a verdict (status %d)", CASES[0].status);
  int assault_k = -1;
  for (k = 0; k < CASES[0].nch; k++) if (CASES[0].charges[k] == CH_ASSAULT) assault_k = k;
  CHECK(assault_k >= 0 && CASES[0].outcome[assault_k] != OUT_GUILTY, "charge with no basis is not upheld");
  frames(5); shot("14_court");
  G.mdt_page = MDT_PERSONS; G.mdt_sel = 0; frames(5); shot("15_persons");
  press(BTN_CIRCLE);
  CHECK(!G.mdt_open, "Circle leans back from the MDT");
  frames(30);
  front_tap(0.62f, 0.5f);
  frames(30);
  printf("     (tapping the laptop on screen: mdt_open = %d)\n", G.mdt_open);
  if (G.mdt_open) press(BTN_CIRCLE);
  frames(30);

  /* traffic stop and a forelegg */
  press(BTN_TRIANGLE);
  CHECK(!G.pl.in_car, "Triangle gets out of the car");
  G.pl.p = v3(-20, 0, -60); ensure_loaded();
  int c2 = car_spawn_near(G.pl.p.x, G.pl.p.z, 5, 80, 0);
  CHECK(c2 >= 0, "traffic spawns on the roads");
  if (c2 >= 0) {
    Car *c = &G.cars[c2];
    c->state = CS_STOPPED; c->speed = 0;
    VEH[c->veh].clocked = 74;
    PERS[c->driver].truth |= 1 << CH_SPEEDING; PERS[c->driver].evid |= 1 << CH_SPEEDING;
    float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
    G.pl.p = v3(c->p.x + fz * 1.9f + fx * 0.6f, 0, c->p.z - fx * 1.9f + fz * 0.6f);
    face(c->p.x + fz * 1.0f, c->p.z - fx * 1.0f); G.pl.pitch = -0.25f;
    press(BTN_CROSS);
    CHECK(G.nb.open && G.nb.kind == 1, "X at the driver's window starts the traffic stop");
    select_opt(OPT_ID); press(BTN_CROSS); frames(10);
    shot("16_traffic_stop");
    select_opt(OPT_FINE); press(BTN_CROSS);
    CHECK(G.ticket.active, "the forelegg printer prints a ticket");
    frames(50); shot("16b_ticket");
    CHECK(select_opt(OPT_HANDOVER), "hand the ticket over to sign");
    press(BTN_CROSS); frames(20); shot("16c_ticket_signed");
    CHECK(ncases == 2, "forelegg for speeding written");
    select_opt(OPT_WARN); press(BTN_CROSS); frames(30);
    CHECK(c->state == CS_DRIVE, "driver drives on");
  }

  /* ---- fixes: junctions, hitting people, fleeing along streets, hidden stats ---- */
  {
    int k2; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.p = v3(icx(-1) + 30, 0, icz(-1) + 30); ensure_loaded();
    /* two cars reach junction (-1,-1) together: A going north, B going west (B comes from A's right) */
    int a = car_spawn_near(G.pl.p.x, G.pl.p.z, 0, 400, 0), b = car_spawn_near(G.pl.p.x, G.pl.p.z, 0, 400, 0);
    CHECK(a >= 0 && b >= 0, "junction test cars");
    if (a >= 0 && b >= 0) {
      Car *A = &G.cars[a], *B = &G.cars[b];
      A->d = 0; A->ix = -1; A->iz = -1; A->phase = 0; A->p = v3(icx(-1) + 2, 0, icz(-1) + 30); A->yaw = 0; A->speed = A->cruise = 12;
      B->d = 3; B->ix = -1; B->iz = -1; B->phase = 0; B->p = v3(icx(-1) + 30, 0, icz(-1) - 2); B->yaw = PI / 2; B->speed = B->cruise = 12;
      A->tx = icx(-1) + 2; A->tz = icz(-1) + 7; B->tx = icx(-1) + 7; B->tz = icz(-1) - 2;
      A->weave = B->weave = 0;
      float closest = 1e9f; int t;
      G.pl.p = v3(icx(-1) - 40, 0, icz(-1) + 40);
      for (t = 0; t < 300; t++) {
        frames(1);
        if (A->active && B->active) { float d = dist2d(A->p.x, A->p.z, B->p.x, B->p.z); if (d < closest) closest = d; }
      }
      CHECK(closest > 3.0f, "cars give way at the junction (closest %.1f m)", closest);
    }
    /* drive into a pedestrian */
    for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    G.pl.custody = -1; G.pl.escort = -1;
    G.pl.p = v3(STATION_X + 20, 0, -30); ensure_loaded();
    G.pc.p = v3(icx(0) + 2, 0, -20); G.pc.yaw = 0; G.pc.speed = 12;
    player_enter_car();
    int victim = ped_spawn_at(icx(0) + 2, -34, person_new(0), 0);
    G.peds[victim].state = PS_IDLE; G.peds[victim].p = v3(icx(0) + 2, 0.15f, -34);
    int rep = G.reputation;
    frames(40);
    CHECK(G.peds[victim].state == PS_DOWN && G.reputation < rep, "hitting a person knocks them down and costs standing");
    frames(150);
    CHECK(G.peds[victim].state != PS_DOWN, "they get back up");
    G.pc.speed = 0; frames(2); press(BTN_TRIANGLE);
    /* a runner follows the streets and doesn't get stuck */
    G.pl.p = v3(icx(1) + 20, 0, icz(-2) + 20); ensure_loaded();
    int run = ped_spawn_at(G.pl.p.x + 3, G.pl.p.z, person_new(0), 0);
    G.peds[run].state = PS_FLEE; ped_start_flee(&G.peds[run]);
    V3 st = G.peds[run].p; int t, stuck = 0; V3 last = st;
    for (t = 0; t < 30 * 10; t++) {
      frames(1);
      world_update(G.peds[run].p.x, G.peds[run].p.z); world_flush();
      if (t % 30 == 29) { if (dist2d(last.x, last.z, G.peds[run].p.x, G.peds[run].p.z) < 1.5f) stuck++; last = G.peds[run].p; }
    }
    CHECK(G.peds[run].active && dist2d(st.x, st.z, G.peds[run].p.x, G.peds[run].p.z) > 30 && stuck == 0, "fleeing suspect runs along the streets (%.0f m, stuck %d s)", dist2d(st.x, st.z, G.peds[run].p.x, G.peds[run].p.z), stuck);
    G.peds[run].active = 0;
    in.buttons = BTN_L | BTN_R; frames(1); in.buttons |= BTN_START; frames(1); in.buttons = 0; frames(1);
    CHECK(G.show_stats && G.mode == MODE_PLAY, "L + R + START shows the hidden stats, no pause");
    shot("21_stats");
    in.buttons = BTN_L | BTN_R; frames(1); in.buttons |= BTN_START; frames(1); in.buttons = 0; frames(1);
  }

  /* streaming far away: forest, fjord, church */
  int pass;
  for (pass = 0; pass < 3; pass++) {
    float X[3] = {700, 300, 2 * CHUNK + 60}, Z[3] = {-700, 236, -2 * CHUNK + 4};
    G.pl.p = v3(X[pass], 0, Z[pass]);
    clock_t s = clock();
    ensure_loaded();
    printf("     streamed %d chunks in %.0f ms, %d vertices\n", world_live(), (clock() - s) * 1000.0 / CLOCKS_PER_SEC, world_verts());
    if (pass == 1) face(G.pl.p.x + 10, G.pl.p.z + 30);
    if (pass == 2) { face(2 * CHUNK + 30, -2 * CHUNK + 32); G.pl.pitch = 0.25f; }
    char nm[32]; snprintf(nm, sizeof nm, "%02d_%s", 17 + pass, pass == 0 ? "forest" : pass == 1 ? "harbour" : "church");
    frames(2); shot(nm);
  }
  CHECK(world_live() <= 81, "old chunks are dropped as you move (%d live)", world_live());

  /* landmarks: the Tista and its bridge, Fredriksten fortress */
  G.pl.p = v3(-92, 0, -58); ensure_loaded(); face(-92, 10); G.pl.pitch = -0.25f; frames(1); shot("22_tista_bridge");
  CHECK(world_kind(RIVER_CX, -1) == K_RIVER && world_ew(RIVER_CX, -1), "the river has a bridge on the east-west road");
  float bx = -100, bz = -58;
  CHECK(world_collide(&bx, &bz, 0.35f, 0.1f) == 0, "the bridge deck can be crossed");
  bx = -100; bz = -30;
  CHECK(world_collide(&bx, &bz, 0.35f, 0.1f) > 0, "you can't walk into the river");
  G.pl.p = v3(icx(4), 0, icz(-3)); ensure_loaded(); face(FORT_X, FORT_Z); G.pl.pitch = 0.1f; frames(1); shot("23_fredriksten");
  bx = FORT_X + 10; bz = FORT_Z;
  CHECK(world_collide(&bx, &bz, 0.35f, 0.1f) > 0 && dist2d(bx, bz, FORT_X, FORT_Z) >= FORT_R, "the fortress hill is solid");

  /* radio: backup, prisoner van, tow truck */
  {
    int k2, t; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.escort = G.pl.custody = -1; G.pl.in_car = 0; G.co.state = 0; G.callout_timer = 999;
    G.pl.p = v3(icx(1) + 2.5f, 0, icz(-1) + 30); ensure_loaded(); face(G.pl.p.x, G.pl.p.z - 20);
    back_swipe(0.5f, 0.8f, 0.5f, 0.2f);
    CHECK(G.rmenu_open, "rear swipe up opens the radio menu");
    frames(5); shot("28_radio_menu");
    G.rmenu_sel = 1; press(BTN_CROSS);
    int bu = service_active(SV_BACKUP);
    CHECK(bu >= 0, "backup requested");
    for (t = 0; t < 30 * 90 && bu >= 0 && G.cars[bu].svc_state != SVS_ON_SCENE; t++) { frames(1); if (t % 30 == 0) { world_update(G.pl.p.x, G.pl.p.z); } }
    printf("     backup arrived after %.0f s, %.0f m away\n", t / 30.0f, bu >= 0 ? dist2d(G.cars[bu].p.x, G.cars[bu].p.z, G.pl.p.x, G.pl.p.z) : -1);
    int off = -1; for (k2 = 0; k2 < MAX_PEDS; k2++) if (G.peds[k2].active && G.peds[k2].officer) off = k2;
    CHECK(bu >= 0 && G.cars[bu].svc_state == SVS_ON_SCENE && off >= 0, "backup drives to you and an officer gets out");
    frames(90);
    face(G.cars[bu].p.x, G.cars[bu].p.z); frames(2); shot("29_backup");
    int runner = ped_spawn_at(G.pl.p.x + 6, G.pl.p.z - 4, person_new(0), 0);
    PERS[G.peds[runner].person].truth = 1 << CH_THEFT;
    G.peds[runner].state = PS_FLEE; ped_start_flee(&G.peds[runner]);
    for (t = 0; t < 30 * 25 && G.peds[runner].state == PS_FLEE; t++) frames(1);
    CHECK(G.peds[runner].state == PS_CUFFED || G.peds[runner].state == PS_ESCORT, "backup officer catches a runner");
    frames(60);
    CHECK(G.pl.escort == runner, "the caught suspect is handed to you");
    radio_menu_open();
    int vi = -1; for (k2 = 0; k2 < G.rmenu_n; k2++) if (G.rmenu_opt[k2] == 3) vi = k2;
    CHECK(vi >= 0, "radio offers a prisoner van while escorting");
    G.rmenu_sel = vi; press(BTN_CROSS);
    int van = service_active(SV_VAN);
    for (t = 0; t < 30 * 90 && van >= 0 && G.cars[van].svc_state != SVS_ON_SCENE; t++) frames(1);
    CHECK(van >= 0 && G.cars[van].svc_state == SVS_ON_SCENE, "prisoner van arrives");
    if (van >= 0) {
      G.pl.p = v3(G.cars[van].p.x + fwdx(G.cars[van].yaw) * -3.0f, 0, G.cars[van].p.z + fwdz(G.cars[van].yaw) * -3.0f);
      face(G.cars[van].p.x, G.cars[van].p.z); frames(30); shot("30_van");
      press(BTN_CROSS);
      CHECK(G.pl.custody >= 0 && G.custody_remote && booking_available(), "prisoner handed to the van, booking from the MDT anywhere");
    }
    /* tow a parked car */
    int pc2 = car_spawn_near(G.pl.p.x, G.pl.p.z, 5, 60, 0);
    if (pc2 >= 0) {
      G.cars[pc2].state = CS_PARKED; G.cars[pc2].speed = 0;
      int plate_veh = G.cars[pc2].veh;
      G.pl.p = v3(G.cars[pc2].p.x + 4, 0, G.cars[pc2].p.z);
      radio_menu_open();
      int ti = -1; for (k2 = 0; k2 < G.rmenu_n; k2++) if (G.rmenu_opt[k2] == 4) ti = k2;
      CHECK(ti >= 0, "radio offers a tow truck next to a parked car");
      G.rmenu_sel = ti; press(BTN_CROSS);
      { int tw = service_active(SV_TOW); for (t = 0; t < 30 * 120 && G.cars[pc2].active; t++) { frames(1); if (t % 300 == 0 && tw >= 0) printf("     tow: state %d svc %d pos %.0f %.0f spd %.1f dest %.0f %.0f\n", G.cars[tw].state, G.cars[tw].svc_state, G.cars[tw].p.x, G.cars[tw].p.z, G.cars[tw].speed, G.cars[tw].dest_x, G.cars[tw].dest_z); } }
      CHECK(!G.cars[pc2].active && VEH[plate_veh].impounded, "tow truck takes the car to the impound lot (%.0f s)", t / 30.0f);
    }
    radio_menu_open(); for (k2 = 0; k2 < G.rmenu_n; k2++) if (G.rmenu_opt[k2] == 2) G.rmenu_sel = k2; press(BTN_CROSS);
    for (t = 0; t < 30 * 30 && off >= 0 && G.peds[off].active; t++) frames(1);
    CHECK(off >= 0 && !G.peds[off].active, "backup stands down and leaves");
    G.pl.custody = -1; G.custody_remote = 0;
  }

  /* inside the station: lockers, booking desk, cells */
  {
    int k2; for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.escort = G.pl.custody = -1; G.pl.in_car = 0; G.mdt_open = 0; G.pl.lean = 0; G.nb.open = 0;
    G.pl.p = v3(LOCKER_X, 0, LOCKER_Z - 1.5f); ensure_loaded(); face(LOCKER_X, LOCKER_Z + 2);
    float sx = G.pl.p.x, sz = G.pl.p.z;
    press(BTN_CROSS);
    CHECK(G.nb.open && G.nb.kind == 2, "X at the lockers shows the shift report");
    frames(10); shot("34_lockers");
    G.nb.open = 0;
    G.pl.p = v3(48, 0, 37); face(30, 50); frames(2); shot("35_lobby");
    G.pl.p = v3(30, 0, 47); face(20, 53); frames(2); shot("36_cells");
    /* walking out of the front door works, walls block */
    G.pl.p = v3(47.5f, 0, 36); face(47.5f, 20); in.ly = -1; frames(45); in.ly = 0;
    CHECK(G.pl.p.z < 33, "out through the front door (z %.1f)", G.pl.p.z);
    G.pl.p = v3(40, 0, 36); face(40, 20); in.ly = -1; frames(45); in.ly = 0;
    CHECK(G.pl.p.z > 34.2f, "the front wall is solid (z %.1f)", G.pl.p.z);
    (void)sx; (void)sz;
    /* walk a prisoner to the booking desk */
    int pi = person_new(0); PERS[pi].truth = 1 << CH_THEFT; PERS[pi].items = IT_STOLEN; PERS[pi].found = IT_STOLEN; PERS[pi].evid = 1 << CH_THEFT;
    int pr = ped_spawn_at(DESK_X + 1, DESK_Z + 3, pi, 0);
    G.peds[pr].state = PS_ESCORT; G.pl.escort = pr; PERS[pi].held = 1;
    G.pl.p = v3(DESK_X, 0, DESK_Z + 1.7f); face(DESK_X, DESK_Z);
    int before = ncases;
    press(BTN_CROSS);
    CHECK(G.pl.custody == pi && G.mdt_open && G.mdt_page == MDT_BOOKING, "X at the desk: prisoner to the cells, booking screen");
    frames(40); shot("37_desk_booking");
    G.mdt_sel = CH_THEFT; press(BTN_CROSS); G.mdt_sel = CH_COUNT; press(BTN_CROSS);
    CHECK(ncases == before + 1 && G.pl.custody < 0, "booked at the desk");
    press(BTN_CIRCLE); frames(30);
  }

  /* partner, ranks and cars, dog, town life, damage, settings */
  {
    int k2, t; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.escort = G.pl.custody = -1; G.pl.in_car = 0;
    G.pl.p = v3(LOCKER_X, 0, LOCKER_Z - 1.5f); ensure_loaded(); face(LOCKER_X, LOCKER_Z + 2);
    press(BTN_CROSS);
    CHECK(select_opt(OPT_PARTNER), "shift report: partner option");
    press(BTN_CROSS); frames(5);
    CHECK(G.partner_on && G.partner_ped >= 0, "a partner joins you");
    int conv = G.convictions; G.convictions = 40;
    CHECK(car_unlocked(3) && career_rank() >= 3, "experience gives rank (%s)", rank_name(career_rank()));
    select_opt(OPT_CAR); press(BTN_CROSS);
    CHECK(G.car_type == 1, "unmarked car unlocked and chosen");
    press(BTN_CROSS); press(BTN_CROSS);
    CHECK(G.car_type == 3, "dog unit chosen");
    press(BTN_CIRCLE);
    G.convictions = conv;
    frames(20);
    CHECK(G.dog_on, "the dog walks with you");
    /* dog sniffs someone with drugs */
    G.pl.p = v3(icx(1) + 2, 0, icz(-1) + 30); G.dog_p = G.pl.p; ensure_loaded();
    int pi = person_new(0); PERS[pi].items = IT_DRUGS; PERS[pi].truth = 1 << CH_DRUGS; PERS[pi].warrant = -1;
    int q = ped_spawn_at(G.pl.p.x, G.pl.p.z - 1.6f, pi, 0); G.peds[q].will_flee = 0;
    frames(30);
    face(G.peds[q].p.x, G.peds[q].p.z); press(BTN_CROSS);
    CHECK(select_opt(OPT_SNIFF), "notebook offers the dog sniff");
    press(BTN_CROSS);
    CHECK(PERS[pi].evid & (1 << CH_DRUGS), "the dog finds the drugs");
    G.pl.pitch = -0.3f; frames(3); shot("38_dog");
    select_opt(OPT_RELEASE); press(BTN_CROSS);
    /* get in: the partner takes the passenger seat */
    G.pc.p = v3(G.pl.p.x + 2.5f, 0, G.pl.p.z); G.pc.yaw = 0; G.car_type = 0;
    G.pl.p = v3(G.pc.p.x - 1.6f, 0, G.pc.p.z); frames(2);
    press(BTN_TRIANGLE); frames(60);
    CHECK(G.pl.in_car && G.partner_in_car, "partner gets in with you");
    G.pl.yaw = -0.9f; G.pl.pitch = -0.1f; frames(1); shot("39_partner_seat");
    G.pl.yaw = 0;
    /* damage and the garage */
    G.pc.damage = 0.8f; frames(2);
    G.pc.p = v3(STATION_X, 0, STATION_Z); G.pc.speed = 0; ensure_loaded();
    for (t = 0; t < 30 * 6; t++) frames(1);
    CHECK(G.pc.damage == 0, "garage at the station bay repairs the car");
    /* siren: traffic pulls aside */
    G.pc.p = v3(icx(0) + 2, 0, icz(-2) + 40); G.pc.yaw = 0; ensure_loaded();
    int c = car_spawn_near(G.pc.p.x, G.pc.p.z, 0, 400, 0);
    if (c >= 0) {
      Car *cc = &G.cars[c]; cc->d = 0; cc->ix = 0; cc->iz = -2; cc->phase = 0; cc->p = v3(icx(0) + 2, 0, icz(-2) + 22); cc->yaw = 0; cc->kind = 0;
      cc->tx = icx(0) + 2; cc->tz = icz(-2) + 7;
      G.pc.lights = G.pc.siren = 1; G.pc.speed = 10;
      for (t = 0; t < 20; t++) { G.pc.speed = 10; frames(1); }
      CHECK(cc->yield_t > 0, "a car ahead pulls aside for the siren");
      G.pc.siren = G.pc.lights = 0; G.pc.speed = 0;
    }
    /* town life: a bus and a cyclist, the ferry */
    int bus = car_spawn_near(G.pc.p.x, G.pc.p.z, 10, 200, 0), bike = car_spawn_near(G.pc.p.x, G.pc.p.z, 10, 200, 0);
    if (bus >= 0) { G.cars[bus].kind = SV_BUS; G.cars[bus].cruise = 10.5f; }
    if (bike >= 0) { G.cars[bike].kind = SV_BIKE; G.cars[bike].cruise = 5; }
    press(BTN_TRIANGLE);
    if (bus >= 0) { G.pl.p = v3(G.cars[bus].p.x + fwdx(G.cars[bus].yaw) * 16 + fwdz(G.cars[bus].yaw) * 5, 0, G.cars[bus].p.z + fwdz(G.cars[bus].yaw) * 16 - fwdx(G.cars[bus].yaw) * 5); face(G.cars[bus].p.x, G.cars[bus].p.z); frames(2); shot("40_bus"); }
    G.pl.p = v3(40, 0, 262); ensure_loaded(); G.ferry_x = 30; face(30, 330); G.pl.pitch = 0; frames(2); shot("41_ferry");
    CHECK(fabsf(G.ferry_x - 30) < 5, "the ferry is crossing the harbour");
    /* settings */
    in.buttons = BTN_START; frames(1); in.buttons = 0; frames(1);
    CHECK(G.mode == MODE_PAUSE, "START pauses");
    G.set_sel = SET_INVERT; press(BTN_RIGHT);
    CHECK(G.set.invert == 1, "settings: invert look on");
    frames(2); shot("42_settings");
    press(BTN_LEFT);
    in.buttons = BTN_START; frames(1); in.buttons = 0; frames(1);
    G.partner_on = 0; G.car_type = 0; frames(2);
  }

  /* driving feel, suspects, helicopter, photos, Svinesund customs, the working week */
  {
    int k2, t; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.escort = G.pl.custody = -1;
    /* handbrake turn */
    G.pc.p = v3(icx(1) + 4, 0, icz(-1) + 50); G.pc.yaw = 0; G.pc.speed = 15; G.pc.slide = 0; G.pl.p = G.pc.p; G.pl.in_car = 1; G.pl.yaw = 0;
    ensure_loaded();
    in.lx = 1; in.buttons = BTN_SQUARE; float maxs = 0;
    for (t = 0; t < 30; t++) { frames(1); if (fabsf(G.pc.slide) > maxs) maxs = fabsf(G.pc.slide); }
    in.lx = 0; in.buttons = 0;
    CHECK(maxs > 2.0f, "handbrake + steering slides the car (%.1f m/s sideways)", maxs);
    G.pc.speed = 0; G.pc.slide = 0; frames(2); press(BTN_TRIANGLE);
    /* a runner who is caught up with gives up */
    G.pl.p = v3(icx(1) + 2, 0, icz(-1) + 30); ensure_loaded();
    int r = ped_spawn_at(G.pl.p.x + 1.5f, G.pl.p.z, person_new(0), 0);
    G.peds[r].state = PS_FLEE; ped_start_flee(&G.peds[r]);
    for (t = 0; t < 30 * 6 && G.peds[r].state == PS_FLEE; t++) { G.pl.p = v3(G.peds[r].p.x - 1.5f, 0, G.peds[r].p.z); frames(1); }
    CHECK(G.peds[r].state == PS_SURRENDER, "a runner you stay right behind gives up");
    face(G.peds[r].p.x, G.peds[r].p.z); frames(2); shot("43_surrender");
    G.peds[r].active = 0;
    /* town is busier: people loiter at shops and sit in parks */
    for (t = 0; t < 30 * 20; t++) frames(1);
    int loit = 0; for (k2 = 0; k2 < MAX_PEDS; k2++) loit += G.peds[k2].active && G.peds[k2].state == PS_IDLE;
    CHECK(loit > 0, "people stand around at shops and sit on benches (%d)", loit);
    /* helicopter follows a runner */
    r = ped_spawn_at(G.pl.p.x + 30, G.pl.p.z, person_new(0), 0);
    G.peds[r].state = PS_FLEE; ped_start_flee(&G.peds[r]);
    heli_call();
    for (t = 0; t < 30 * 12; t++) { frames(1); G.peds[r].close_t = 0; }
    CHECK(G.heli_t > 0 && G.heli_kind == 1, "the helicopter follows the runner (heli %.0f kind %d, runner state %d active %d)", G.heli_t, G.heli_kind, G.peds[r].state, G.peds[r].active);
    G.pl.pitch = 0.5f; face(G.heli_p.x, G.heli_p.z); G.pl.pitch = 0.45f; frames(1); shot("44_helicopter");
    G.heli_t = 0; G.peds[r].active = 0;
    /* phone camera */
    int pc0 = G.photos; G.pl.equip = EQ_PHONE; frames(20);
    press(BTN_R);
    CHECK(G.photos == pc0 + 1, "R with the phone up takes a photo");
    G.pl.equip = EQ_HANDS;
    /* Svinesund: customs check on a smuggler */
    G.pl.p = v3(BOOTH_X + 2, 0, BOOTH_Z); ensure_loaded();
    CHECK(world_kind(BORDER_CX, SWEDEN_Z) == K_CUSTOMS && world_ns(BORDER_CX, 7), "E6 bridge over Svinesund to the customs station");
    int sm = car_spawn_near(BOOTH_X, BOOTH_Z, 0, 900, 0);
    if (sm >= 0) {
      Car *c = &G.cars[sm];
      c->d = 2; c->ix = BORDER_CX; c->iz = SWEDEN_Z + 1; c->phase = 0; c->yaw = PI; c->kind = 0; c->pull_t = 0;
      c->p = v3(BOOTH_X - 2, 0, BOOTH_Z - 30); c->speed = c->cruise = 10;
      c->tx = icx(BORDER_CX) - 2; c->tz = icz(SWEDEN_Z + 1) - 7;
      PERS[c->driver].items |= IT_SMUGGLE; PERS[c->driver].truth |= 1 << CH_SMUGGLING;
      for (t = 0; t < 30 * 10 && c->state != CS_STOPPED; t++) frames(1);
      CHECK(c->state == CS_STOPPED, "border traffic stops at the booth for a check");
      float fx = fwdx(c->yaw), fz = fwdz(c->yaw);
      G.pl.p = v3(c->p.x + fz * 1.9f, 0, c->p.z - fx * 1.9f); face(c->p.x, c->p.z); frames(2);
      press(BTN_CROSS);
      select_opt(OPT_SEARCH); press(BTN_CROSS);
      CHECK(PERS[c->driver].evid & (1 << CH_SMUGGLING), "searching the car finds smuggled spirits");
      frames(3); shot("45_customs");
      select_opt(OPT_WARN); press(BTN_CROSS);
    }
    G.pl.p = v3(BOOTH_X - 10, 0, (WATER_Z + 2) * CHUNK); ensure_loaded(); face(BOOTH_X - 2, (WATER_Z + 4) * CHUNK); G.pl.pitch = 0.25f; frames(1); shot("46_svinesund");
    G.pl.p = v3(BOOTH_X - 260, 0, 470); world_update(G.pl.p.x, G.pl.p.z); world_flush(); face(BOOTH_X, 470); G.pl.pitch = 0.12f; G.quality = 2; G.fps = 30; frames(1); shot("47_arch_side");
    /* tutorial: steps move on as you do them */
    G.tut_step = 1; G.pl.in_car = 0; G.pl.p = v3(G.pc.p.x - 3, 0, G.pc.p.z); frames(3);
    CHECK(G.tut_step == 2, "tutorial: walked out to the car");
    back_tap(1); frames(2);
    CHECK(G.tut_step == 3, "tutorial: sprint");
    G.pl.p = v3(G.pc.p.x - 1.6f, 0, G.pc.p.z); press(BTN_TRIANGLE); frames(2);
    CHECK(G.tut_step == 4 && G.chat_t > 0, "tutorial: in the car, partner explains the lights");
    G.tut_step = 0; G.pc.lights = 0; press(BTN_TRIANGLE); G.partner_on = 0; frames(2);
    /* end the shift: paid, next morning */
    int day0 = G.day, money0 = G.money;
    G.pl.p = v3(LOCKER_X, 0, LOCKER_Z - 1.5f); ensure_loaded(); face(LOCKER_X, LOCKER_Z + 2);
    press(BTN_CROSS); select_opt(OPT_ENDSHIFT); press(BTN_CROSS);
    CHECK(G.day > day0 && G.money > money0 && (int)env_hours() == 8, "end of shift: paid %d kr, day %d at 08:00", G.money - money0, G.day);
    frames(100);
  }

  /* conversations, new callouts, evidence */
  {
    int k2, t; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    for (k2 = 0; k2 < MAX_PEDS; k2++) G.peds[k2].active = 0;
    G.pl.escort = G.pl.custody = -1; G.co.state = 0;
    G.pl.p = v3(icx(1) + 2, 0, icz(-1) + 30); ensure_loaded();
    int pi = person_new(0); PERS[pi].items = IT_KNIFE; PERS[pi].truth = 1 << CH_KNIFE; PERS[pi].warrant = -1; PERS[pi].id = 5;
    int q = ped_spawn_at(G.pl.p.x, G.pl.p.z - 1.6f, pi, 0); G.peds[q].will_flee = 0;
    face(G.peds[q].p.x, G.peds[q].p.z); press(BTN_CROSS);
    select_opt(OPT_ASK); press(BTN_CROSS);
    CHECK(G.nb.mode == 1, "notebook: questions page");
    select_opt(OPT_Q_ILLEGAL); press(BTN_CROSS);
    printf("     answer: %s\n", G.nb.note[G.nb.nnote - 1]);
    CHECK(G.nb.nnote >= 2, "the person answers");
    frames(5); shot("31_questions");
    select_opt(OPT_BACK); press(BTN_CROSS); select_opt(OPT_RELEASE); press(BTN_CROSS);
    /* each new callout type spawns what it should */
    int types[4] = {CO_BURGLARY, CO_DOMESTIC, CO_ACCIDENT, CO_MISSING}, ok[4] = {0};
    for (k2 = 0; k2 < 4; k2++) {
      int tries;
      for (tries = 0; tries < 30 && !ok[k2]; tries++) {
        G.co.state = 0; callout_offer();
        if (G.co.state != 1) continue;
        G.co.type = types[k2];
        /* re-pick a fitting place for this type */
        G.co.state = 0; { int r; for (r = 0; r < 50 && G.co.state != 1; r++) { srand(r * 77 + k2); callout_offer(); if (G.co.type != types[k2]) G.co.state = 0; } }
        if (G.co.state != 1) continue;
        callout_accept();
        ok[k2] = G.co.state == 2 && G.co.ped >= 0;
      }
      CHECK(ok[k2], "callout type %d spawns its people", types[k2]);
      if (types[k2] == CO_BURGLARY && ok[k2]) {
        int e, n = 0; for (e = 0; e < MAX_EXHIBITS; e++) n += G.ex[e].active;
        CHECK(n >= 2, "burglary scene has evidence lying around (%d)", n);
        int sus = G.peds[G.co.ped].person;
        for (e = 0; e < MAX_EXHIBITS; e++) if (G.ex[e].active) {
          G.pl.p = v3(G.ex[e].x + 0.6f, 0, G.ex[e].z); face(G.ex[e].x, G.ex[e].z); G.pl.pitch = -0.7f;
          world_update(G.pl.p.x, G.pl.p.z); world_flush(); frames(1);
          if (G.ex[e].type == EXH_PRINTS) shot("32_evidence");
          press(BTN_CROSS);
        }
        CHECK(PERS[sus].exhibits & EXH_CROWBAR, "crowbar bagged");
        G.peds[G.co.ped].active = 0;   /* the burglar got away */
        for (t = 0; t < 30 * 50; t++) frames(1);
        CHECK(PERS[sus].known && PERS[sus].warrant == CH_BURGLARY && (PERS[sus].evid & (1 << CH_BURGLARY)), "lab matches the prints: suspect named and wanted");
      }
      if (types[k2] == CO_DOMESTIC && ok[k2] && G.co.ped2 >= 0) {
        int v = G.co.ped2, a = G.peds[G.co.ped].person;
        G.pl.p = v3(G.peds[v].p.x + 1.5f, 0, G.peds[v].p.z); world_update(G.pl.p.x, G.pl.p.z); world_flush();
        face(G.peds[v].p.x, G.peds[v].p.z); press(BTN_CROSS);
        CHECK(select_opt(OPT_STATEMENT), "the victim can give a statement");
        press(BTN_CROSS);
        CHECK(PERS[a].evid & (1 << CH_ASSAULT), "statement is evidence against the other person");
        G.nb.open = 0;
      }
      if (types[k2] == CO_ACCIDENT && ok[k2]) {
        CHECK(G.co.car >= 0 && G.cars[G.co.car].state == CS_PARKED, "two crashed cars at the junction");
        G.pl.p = v3(G.co.x + 9, 0, G.co.z + 9); world_update(G.pl.p.x, G.pl.p.z); world_flush(); face(G.co.x, G.co.z); frames(2); shot("33_accident");
      }
      if (types[k2] == CO_MISSING && ok[k2]) {
        int m = G.co.ped;
        G.pl.p = v3(G.peds[m].p.x + 1.4f, 0, G.peds[m].p.z); world_update(G.pl.p.x, G.pl.p.z); world_flush();
        face(G.peds[m].p.x, G.peds[m].p.z); press(BTN_CROSS);
        select_opt(OPT_ID); press(BTN_CROSS);
        CHECK(select_opt(OPT_RESOLVE), "missing person found: take them home");
        press(BTN_CROSS);
        CHECK(G.co.state == 0, "call closed");
      }
      for (t = 0; t < MAX_PEDS; t++) G.peds[t].active = 0;
      for (t = 0; t < MAX_CARS; t++) G.cars[t].active = 0;
      for (t = 0; t < MAX_EXHIBITS; t++) G.ex[t].active = 0;
      G.co.state = 0; G.nb.open = 0;
    }
  }

  /* pursuits: dodging, spikes, PIT */
  {
    int k2, t; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    G.pl.p = v3(icx(0) + 30, 0, icz(-3) + 30); ensure_loaded();
    int f = car_spawn_near(G.pl.p.x, G.pl.p.z, 20, 120, 0);
    CHECK(f >= 0, "pursuit car");
    if (f >= 0) {
      G.cars[f].state = CS_FLEE;
      G.pc.p = v3(G.cars[f].p.x - fwdx(G.cars[f].yaw) * 25, 0, G.cars[f].p.z - fwdz(G.cars[f].yaw) * 25); G.pc.speed = 0;
      CHECK(pursuit_car() == f, "pursuit detected");
      radio_menu_open();
      CHECK(G.rmenu_opt[0] == 6, "radio offers a spike strip during a pursuit");
      press(BTN_CROSS);
      CHECK(G.spike.active, "spike strip laid ahead of the fleeing car");
      for (t = 0; t < 30 * 40 && !G.cars[f].flat && G.cars[f].active; t++) { Car *fc = &G.cars[f]; G.pc.p = v3(fc->p.x - fwdx(fc->yaw) * 25, 0, fc->p.z - fwdz(fc->yaw) * 25); G.pl.p = G.pc.p; frames(1); world_update(G.pl.p.x, G.pl.p.z); }
      CHECK(G.cars[f].flat, "fleeing car drives over the spikes (%.0f s)", t / 30.0f);
      for (t = 0; t < 30 * 40 && G.cars[f].state == CS_FLEE; t++) { Car *fc = &G.cars[f]; G.pc.p = v3(fc->p.x - fwdx(fc->yaw) * 25, 0, fc->p.z - fwdz(fc->yaw) * 25); G.pl.p = G.pc.p; frames(1); }
      CHECK(G.cars[f].state != CS_FLEE, "with flat tyres it gives up");
      G.cars[f].state = CS_FLEE; car_pit(f);
      CHECK(G.cars[f].state == CS_SPIN, "PIT makes it spin");
      frames(60);
      CHECK(G.cars[f].state == CS_STOPPED, "and stop");
      G.spike.active = 0;
    }
  }

  /* night and weather */
  {
    int k2; for (k2 = 0; k2 < MAX_CARS; k2++) G.cars[k2].active = 0;
    G.pl.p = v3(STATION_X + 10, 0, 36); ensure_loaded();
    G.pc.p = v3(icx(0) + 2, 0, 40); G.pc.yaw = 0; G.pc.lights = 1;
    car_spawn_near(G.pl.p.x, G.pl.p.z, 20, 90, 0); car_spawn_near(G.pl.p.x, G.pl.p.z, 20, 90, 0);
    env_set(0, 23.0f); frames(3);
    CHECK(env_ambient() < 0.5f, "night falls (ambient %.2f at %02d:00)", env_ambient(), (int)env_hours());
    G.pl.p = v3(icx(0) + 9, 0, 52); face(icx(0) + 2, 30); frames(2); shot("24_night_lights");
    env_set(2, 13.0f); frames(3);
    G.pl.p = v3(icx(0) + 6, 0, 30); face(icx(0) + 6, -40); frames(2); shot("25_rain");
    env_set(3, 17.0f); frames(3); shot("26_snow_dusk");
    G.pl.p = v3(G.pc.p.x - 1.6f, 0, G.pc.p.z); env_set(0, 1.0f); press(BTN_TRIANGLE); frames(10); shot("27_night_cockpit");
    press(BTN_TRIANGLE);
    G.pc.lights = 0; env_set(0, 12.0f); frames(2);
  }

  /* street sign close up */
  G.pl.p = v3(8, 0, 8); ensure_loaded(); face(11, 11); G.pl.pitch = 0.45f; G.pl.p = v3(8.5f, 0, 8.5f); frames(1); shot("20_street_sign");

  records_save("save_test");
  world_shutdown();
  printf("%s: %d failed\n", fails ? "FAILED" : "PASSED", fails);
  return fails ? 1 : 0;
}
