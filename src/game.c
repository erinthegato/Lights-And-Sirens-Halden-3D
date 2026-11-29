/* Game loop: update everything, then draw the world, the patrol car and what's in your hands. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "game.h"
#include "glinc.h"

Game G;
static float autosave_t;

int pressed(unsigned b) { return (G.pressed & b) != 0; }
int game_wants_quit(void) { return G.quit; }

void radio_say(const char *fmt, ...) {
  va_list ap;
  memmove(G.radio[1], G.radio[0], sizeof G.radio[0] * 3);
  va_start(ap, fmt); vsnprintf(G.radio[0], sizeof G.radio[0], fmt, ap); va_end(ap);
  G.radio_t = 6.5f;
  audio_chirp();
}

void game_init(const char *data_dir) {
  memset(&G, 0, sizeof G);
  snprintf(G.data_dir, sizeof G.data_dir, "%s", data_dir);
  srand(1234);
  hud_init();
  models_init();
  records_init();
#ifdef PLATFORM_VITA
  voice_init("app0:voice");
#else
  voice_init("voice");
#endif
  world_init();
  actors_init();
  G.pc.p = v3(45.75f, 0, 22.0f); G.pc.yaw = 0; G.pc.veh = -1;
  G.pl.p = v3(LOCKER_X, 0, LOCKER_Z - 2.2f); G.pl.yaw = 0.6f; G.pl.stamina = 1;   /* shift starts in the locker room */
  G.pl.escort = G.pl.custody = -1;
  G.check_person = G.card_person = -1;
  G.partner_ped = -1; G.day = 1;
  { char path[200]; FILE *f; snprintf(path, sizeof path, "%s/records.dat", data_dir);
    if ((f = fopen(path, "rb"))) fclose(f); else { G.tut_step = 1; G.partner_on = 1; } }   /* first shift: tutorial */
  records_load(data_dir);          /* records, cases and the saved shift (clock, weather, positions) */
  G.callout_timer = 25;
  G.mode = MODE_LOADING;
  G.set.look = 3; G.set.gesture = 2; G.set.volume = 8; G.set.voice = 8; G.set.rear = 1;
  settings_load(data_dir);
  G.quality = 2; G.fps = 30; G.fog_end = FOG_END; G.detail_dist = 95;
  world_update(G.pl.p.x, G.pl.p.z);
  radio_say("Dispatch: 31-14, you are on shift. Good luck.");
}

static void name_check_answer(void) {
  Person *p = &PERS[G.check_person];
  if (p->warrant >= 0) {
    p->evid |= 1 << CH_WARRANT | 1 << p->warrant;
    radio_say("Dispatch: %s, %s is WANTED, %s. Arrest.", p->last, p->first, CHARGES[p->warrant].name);
    voice_play(V_WANTED, 0, 0);
  } else {
    if (p->licence == LIC_SUSPENDED || p->licence == LIC_NONE) p->evid |= (p->truth & (1 << CH_NOLICENCE));
    radio_say("Dispatch: %s, no warrants. Licence %s.", p->last, licence_text(p->licence));
    voice_play(V_NOWARRANT, 0, 0);
  }
  G.check_person = -1;
}

void game_frame(const Input *in, float dt) {
  if (dt > 0.1f) dt = 0.1f;
  G.dt = dt;
  G.pressed = in->buttons & ~G.held;
  G.held = in->buttons;
  if (G.mode == MODE_LOADING) {
    world_update(G.pl.p.x, G.pl.p.z);
    if (world_ready_around(G.pl.p.x, G.pl.p.z)) G.mode = MODE_PLAY;
    return;
  }
  if (pressed(BTN_START) && (G.held & BTN_L) && (G.held & BTN_R)) { G.show_stats = !G.show_stats; G.pressed &= ~BTN_START; }   /* hidden stats */
  if (pressed(BTN_START)) { G.mode = G.mode == MODE_PAUSE ? MODE_PLAY : MODE_PAUSE; if (G.mode == MODE_PAUSE) records_save(G.data_dir); else settings_save(G.data_dir); }
  if (G.mode == MODE_PAUSE) { audio_set_engine(0, 0); audio_set_breath(0); settings_input(); return; }
  audio_set_volume(G.set.volume / 10.0f, G.set.voice / 10.0f);
  G.time += dt;
  quality_update(dt);
  if (G.set.quality) { static const float F[3] = {130, 170, 230}, D[3] = {45, 70, 95}; G.quality = G.set.quality - 1; G.fog_end = F[G.quality]; G.detail_dist = D[G.quality]; }
  env_update(dt);

  G.last_gesture = gesture_update(&G.gest, G.set.rear ? in->back_n : 0, in->back_x, in->back_y, dt);
  if (G.mdt_open) {
    mdt_input(in);
    if (G.pl.in_car) {
      G.pc.speed = approach(G.pc.speed, 0, 8 * dt);
      G.pc.p.x += fwdx(G.pc.yaw) * G.pc.speed * dt; G.pc.p.z += fwdz(G.pc.yaw) * G.pc.speed * dt;
      G.pl.p = G.pc.p;
    }
  } else if (G.rmenu_open) {
    radio_menu_input(in);
  } else if (G.nb.open) {
    notebook_input(in);
  } else {
    if (G.pl.in_car) ui_car_touch(in);
    player_update(in, dt);
  }
  if (!G.pl.in_car) { audio_set_engine(0, 0); audio_horn(0); audio_set_siren(G.pc.siren, G.pc.tone); }
  G.pl.lean = approach(G.pl.lean, G.mdt_open ? 1.0f : 0.0f, dt * 3.0f);

  if (G.radio_t > 0) G.radio_t -= dt;
  if (G.rmenu_open && G.radio_t < 0.5f) G.radio_t = 0.5f;
  if (G.card_t > 0) G.card_t -= dt;
  if (G.ticket.active) { G.ticket.t += dt; if (G.ticket.state && G.ticket.t > 4.0f) { G.ticket.active = 0; if (G.nb.open) G.nb.sel = 0; } if (!G.nb.open && G.ticket.state == 0) G.ticket.active = 0; }
  if (G.status_t > 0) G.status_t -= dt;
  if (G.day_t > 0) G.day_t -= dt;
  if (G.cam_shake > 0) G.cam_shake = fmaxf(0, G.cam_shake - dt * 1.5f);
  if (G.check_person >= 0 && (G.check_t -= dt) <= 0) name_check_answer();
  G.pc.flash += dt;

  callout_update(dt);
  actors_update(dt);
  partner_update(dt);
  { int k, nc = 0; float day = env_ambient(), inside = in_station(G.pl.p.x, G.pl.p.z) ? 0.2f : 1.0f;
    for (k = 0; k < MAX_CARS; k++) nc += G.cars[k].active;
    audio_set_ambient(G.pl.in_car ? 0 : clampf((day - 0.6f) * 2.5f, 0, 1) * (env_weather() >= 2 ? 0.2f : 1.0f) * inside,
                      G.pl.in_car ? 0 : clampf((G.pl.p.z - 180) / 80, 0, 1) * inside, nc * 0.04f * inside); }
  dog_update(dt);
  tutorial_update(dt);
  heli_update(dt);
  if (G.flash_t > 0) G.flash_t -= dt;
  court_update(G.time);
  world_update(G.pl.p.x, G.pl.p.z);
  ui_touch_end_frame(in);

  autosave_t += dt;
  if (autosave_t > 120) { autosave_t = 0; records_save(G.data_dir); }
}

static float smooth(float t) { return t * t * (3 - 2 * t); }

static void draw_patrol_car(M4 view) {
  M4 car = m4_mul(view, m4_mul(m4_trans(G.pc.p.x, 0, G.pc.p.z), m4_roty(G.pc.yaw)));
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(car.m);
  model_draw(G.car_type == 1 ? &M_UNMARKED : G.car_type == 2 ? &M_VAN : &M_POLICE);
  /* blue lights: left and right pods take turns, each with a double flash */
  float ph = fmodf(G.pc.flash * 1.6f, 1.0f), fl = fmodf(G.pc.flash * 12.0f, 1.0f);
  int on_l = G.pc.lights && ph < 0.5f && fl < 0.55f, on_r = G.pc.lights && ph >= 0.5f && fl < 0.55f;
  float py = G.car_type == 2 ? 0.86f : 0.0f, pz = G.car_type == 2 ? -1.25f : 0.0f;
  M4 l = m4_mul(car, m4_trans(-0.33f, py, pz)), r = m4_mul(car, m4_trans(0.33f, py, pz));
  if (G.car_type != 1) {   /* the unmarked car has its lights hidden in the grille */
    glLoadMatrixf(l.m); model_draw(on_l ? &M_POD_ON : &M_POD_OFF);
    glLoadMatrixf(r.m); model_draw(on_r ? &M_POD_ON : &M_POD_OFF);
  }
  if (G.pl.in_car) {
    glLoadMatrixf(car.m);
    model_draw(&M_COCKPIT);
    M4 w = m4_mul(car, m4_mul(m4_trans(-0.37f, 0.86f, -0.56f), m4_mul(m4_rotx(-0.42f), m4_rotz(-G.pc.steer * 1.6f))));
    glLoadMatrixf(w.m);
    model_draw(&M_WHEEL);
  }
}

void game_render(void) {
  Player *pl = &G.pl;
  float sky[3];
  env_sky(sky);
  glViewport(0, 0, SCREEN_W, SCREEN_H);
  glClearColor(sky[0], sky[1], sky[2], 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (G.mode == MODE_LOADING) { ui_draw_overlay(); return; }

  /* camera */
  V3 eye; float yaw, pitch, vfov = 58 * PI / 180, nearz = 0.05f;
  if (pl->in_car) {
    M4 car = m4_mul(m4_trans(G.pc.p.x, 0, G.pc.p.z), m4_roty(G.pc.yaw));
    eye = m4_point(car, v3(-0.37f, 1.15f, 0.05f), NULL);
    yaw = G.pc.yaw + pl->yaw; pitch = pl->pitch;
    nearz = 0.02f;
  } else {
    float h = pl->crouch ? 1.05f : 1.68f;
    h += sinf(pl->bob) * 0.035f * clampf(pl->speed_now / 3, 0, 1.6f);
    eye = v3(pl->p.x, h, pl->p.z);
    yaw = pl->yaw; pitch = pl->pitch;
    if ((G.held & BTN_L) && !G.nb.open) vfov = 40 * PI / 180;
  }
  if (pl->lean > 0) {   /* lean in towards the MDT: the car laptop or the booking desk */
    M4 lid = terminal_world();
    V3 c = m4_point(lid, v3(0, 0, 0), NULL), n = vsub(m4_point(lid, v3(0, 0, 1), NULL), c);
    V3 le = vadd(c, vmul(n, 0.27f));
    float ly = yaw_to(-n.x, -n.z), lp = asinf(clampf(-n.y, -1, 1));
    float k = smooth(pl->lean);
    eye = vadd(vmul(eye, 1 - k), vmul(le, k));
    yaw = yaw + wrapa(ly - yaw) * k; pitch = pitch + (lp - pitch) * k;
    nearz = 0.02f;
  }
  if (G.cam_shake > 0) { yaw += (rand() % 100 - 50) * 0.0004f * G.cam_shake; pitch += (rand() % 100 - 50) * 0.0004f * G.cam_shake; }
  float aspect = (float)SCREEN_W / SCREEN_H;
  float fog_end = G.fog_end * env_fog_mult();
  float haze = HAZE_END * env_fog_mult() * (0.6f + 0.2f * G.quality);
  G.proj = m4_persp(vfov, aspect, nearz, fog_end + 60);
  G.view = m4_mul(m4_rotx(-pitch), m4_mul(m4_roty(-yaw), m4_trans(-eye.x, -eye.y, -eye.z)));
  G.eye = eye; G.cam_yaw = yaw; G.hfov = 2 * atanf(tanf(vfov * 0.5f) * aspect);

  glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);
  glFrontFace(GL_CCW);
  glEnableClientState(GL_VERTEX_ARRAY);
  glEnableClientState(GL_COLOR_ARRAY);
  float fogc[4] = {sky[0], sky[1], sky[2], 1};
  glEnable(GL_FOG);
  glFogi(GL_FOG_MODE, GL_LINEAR);
  glFogf(GL_FOG_START, FOG_START * env_fog_mult());
  glFogf(GL_FOG_END, haze);
  glFogfv(GL_FOG_COLOR, fogc);

  /* world first (depth 0.01..1), things in hand in front of everything (depth 0..0.01) */
  /* the far outline: its own projection starting where the loaded chunks end, at the back of the depth range */
  glDepthRange(0.9, 1.0);
  { M4 lp = m4_persp(vfov, aspect, fog_end * 0.95f, haze + 80); glMatrixMode(GL_PROJECTION); glLoadMatrixf(lp.m);
    world_draw_lod(G.view); glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m); }
  glDepthRange(0.01, 0.9);
  world_draw(G.view, eye, yaw, G.hfov);
  actors_draw(G.view);
  draw_patrol_car(G.view);
  career_draw(G.view);
  heli_draw(G.view);
  ui_pass = 0;
  int screens = pl->in_car || dist2d(pl->p.x, pl->p.z, DESK_X, DESK_Z) < 30;
  if (screens) ui_draw_world_screens(G.view);
  glDepthRange(0.0, 0.01);
  ui_draw_viewmodel();
  glDepthRange(0.01, 0.9);
  env_draw_darken();                 /* night: darken everything drawn so far */
  if (env_ambient() < 0.62f) world_draw_night(G.view, eye, yaw, G.hfov);   /* lit windows */
  env_draw_lights(G.view);           /* then add lamps, headlights and blue lights */
  env_draw_smoke(G.view);
  env_draw_precip(G.view);
  ui_pass = 1;                       /* screens are lit from inside: drawn after the darkening */
  if (screens) ui_draw_world_screens(G.view);
  glDepthRange(0.0, 0.01);
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(G.proj.m);
  ui_draw_viewmodel();
  glDepthRange(0.0, 1.0);
  glDisable(GL_FOG);
  ui_draw_overlay();
}

/* ---------- settings (pause menu) ---------- */
void settings_load(const char *dir) {
  char path[200]; FILE *f; Settings st;
  snprintf(path, sizeof path, "%s/settings.dat", dir);
  if (!(f = fopen(path, "rb"))) return;
  if (fread(&st, sizeof st, 1, f) == 1 && st.look >= 1 && st.look <= 5) G.set = st;
  fclose(f);
}
void settings_save(const char *dir) {
  char path[200]; FILE *f;
  snprintf(path, sizeof path, "%s/settings.dat", dir);
  if (!(f = fopen(path, "wb"))) return;
  fwrite(&G.set, sizeof G.set, 1, f);
  fclose(f);
}
void settings_input(void) {
  int *v[SET_COUNT] = {&G.set.invert, &G.set.look, &G.set.gesture, &G.set.volume, &G.set.voice, &G.set.quality, &G.set.rear};
  static const int lo[SET_COUNT] = {0, 1, 1, 0, 0, 0, 0}, hi[SET_COUNT] = {1, 5, 3, 10, 10, 3, 1};
  if (pressed(BTN_UP)) G.set_sel = (G.set_sel + SET_COUNT - 1) % SET_COUNT;
  if (pressed(BTN_DOWN)) G.set_sel = (G.set_sel + 1) % SET_COUNT;
  int k = G.set_sel;
  if (pressed(BTN_RIGHT) || pressed(BTN_CROSS)) *v[k] = *v[k] >= hi[k] ? (pressed(BTN_CROSS) ? lo[k] : hi[k]) : *v[k] + 1;
  if (pressed(BTN_LEFT)) *v[k] = *v[k] <= lo[k] ? lo[k] : *v[k] - 1;
}
