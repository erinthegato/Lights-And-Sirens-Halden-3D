/* Lights And Sirens Halden 3D - shared types and functions. */
#ifndef LASH_GAME_H
#define LASH_GAME_H
#include <stdint.h>
#include "mathx.h"
#include "platform.h"

/* ---------------- world layout ----------------
   The world is a grid of 64 m chunks. Each chunk has a north-south road along its west edge
   and an east-west road along its north edge (12 m wide each), so road centre lines sit at
   chunk*64 + 6. The rest of the chunk (52 x 52 m) is a city block, park, forest or fjord. */
#define CHUNK 64.0f
#define ROADW 12.0f
#define VIEW_R 3              /* chunks loaded around the player: a 7 x 7 square */
#define FOG_START 60.0f
#define FOG_END 170.0f
#define SKY_RGB 0xA9C4D8
#define WATER_Z 4             /* chunk rows from here south are the fjord (Iddefjorden) */

enum { K_WATER, K_FOREST, K_FIELD, K_HOUSES, K_FLATS, K_SHOPS, K_PARK, K_POLICE, K_CHURCH, K_RIVER, K_FORTRESS, K_CUSTOMS };
/* Svinesund: the E6 leaves town at the east edge (chunk column 6), crosses the fjord on a bridge and reaches
   the Swedish side at chunk row 10, where the customs station is */
#define BORDER_CX 6
#define SWEDEN_Z 10
#define BOOTH_X (BORDER_CX * CHUNK + 6.0f)
#define BOOTH_Z (SWEDEN_Z * CHUNK + 33.0f)
/* Halden landmarks: the Tista river runs south through one column of chunks into the fjord,
   crossed by a bridge on every east-west road; Fredriksten fortress sits on its hill east of the centre */
#define RIVER_CX (-2)
#define FORT_X 320.0f
#define FORT_Z (-128.0f)
#define FORT_R 54.0f
static inline int cfloor(float v) { return (int)floorf(v / CHUNK); }
static inline float icx(int ix) { return ix * CHUNK + 6.0f; }     /* intersection centre x */
static inline float icz(int iz) { return iz * CHUNK + 6.0f; }
extern const int DIRX[4], DIRZ[4];                                  /* 0 N, 1 E, 2 S, 3 W */

int world_kind(int cx, int cz);
int world_ns(int cx, int cz);          /* chunk has its north-south road */
int world_ew(int cx, int cz);          /* chunk has its east-west road */
int world_exit(int ix, int iz, int d); /* a road leaves intersection (ix,iz) in direction d */
int world_town(int cx, int cz);
const char *world_ns_name(int cx);
const char *world_ew_name(int cz);
const char *world_street_at(float x, float z);
void world_init(void);
void world_update(float px, float pz);
void world_draw(M4 view, V3 eye, float yaw, float hfov);
void world_draw_night(M4 view, V3 eye, float yaw, float hfov);
void world_draw_lod(M4 view);
int world_lod_verts(void);
#define HAZE_END 480.0f      /* the visible distance; the far outline fills in beyond the loaded chunks */
void quality_update(float dt);
void world_flush(void);                /* wait until every queued chunk is built (loading / tests) */
int world_ready_around(float px, float pz);
int world_live(void);
int world_verts(void);             /* vertices on the GPU for the loaded chunks */
int world_collide(float *x, float *z, float r, float feet);
void world_shutdown(void);
#define STATION_X (0 * CHUNK + 30.0f)  /* booking bay at the police station */
#define STATION_Z (0 * CHUNK + 20.0f)
#define DESK_X 23.0f               /* booking desk inside the station (the terminal faces +z) */
#define DESK_Z 39.4f
#define LOCKER_X 49.0f
#define LOCKER_Z 53.5f
static inline int in_station(float x, float z) { return x > 16 && x < 60 && z > 34 && z < 56; }

/* ---------------- meshes ---------------- */
typedef struct { float x, y, z; uint8_t r, g, b, a; } Vtx;
typedef struct { Vtx *v; int n, cap; int swap; } MeshB;
void mb_free(MeshB *b);
void mb_tri(MeshB *b, V3 p0, V3 p1, V3 p2, uint32_t rgb);
void mb_quad(MeshB *b, V3 p0, V3 p1, V3 p2, V3 p3, uint32_t rgb);
void mb_box(MeshB *b, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb);
void mb_ground(MeshB *b, float x0, float z0, float x1, float z1, float y, uint32_t rgb);
void mb_gable(MeshB *b, float x0, float z0, float x1, float z1, float y, float h, uint32_t roof, uint32_t wall, int along_z);
void mb_cone(MeshB *b, float cx, float cz, float y, float r, float h, uint32_t rgb, int sides);
/* face: 0 = +z, 1 = -z, 2 = +x, 3 = -x. a0..a1 run along the face (x for z faces, z for x faces) */
void mb_panel(MeshB *b, int face, float plane, float a0, float a1, float y0, float y1, uint32_t rgb);
/* text made of little quads on a face, centred at 'a', top at y, px = size of one font pixel */
void mb_text(MeshB *b, int face, float plane, float a, float y, float px, const char *s, uint32_t rgb);
typedef struct { unsigned vbo; int n; } Model;
Model model_upload(const MeshB *b);
void model_draw(const Model *m);
void model_free(Model *m);
extern const uint8_t FONT5X7[96][5];

/* ---------------- canvas: 2D text and boxes, drawn flat or onto an in-world screen ---------------- */
void hud_init(void);
void cv_begin(void);
void cv_rect(float x, float y, float w, float h, uint32_t rgba);
float cv_text(float x, float y, float scale, uint32_t rgba, const char *s);
float cv_text_w(float scale, const char *s);
void cv_flush(M4 proj, M4 mv);
/* matrix that maps a canvas of cw x ch units onto a w x h metre panel centred on 'base' (facing +z) */
M4 panel_matrix(M4 base, float w, float h, float cw, float ch);

/* ---------------- models ---------------- */
#define PED_VARIANTS 8
#define CAR_COLORS 7
typedef struct { Model part[5]; } PedParts;   /* body, left leg, right leg, left arm, right arm */
extern PedParts PED_PARTS[PED_VARIANTS], OFFICER_PARTS;
extern Model M_PED[PED_VARIANTS], M_CAR[CAR_COLORS], M_POLICE, M_POD_ON, M_POD_OFF;
extern Model M_ARCH, M_HELI, M_ROTOR, M_BUS, M_BIKE, M_FERRY, M_UNMARKED, M_DOG, M_PRINTER, M_CROWBAR, M_EVMARKER, M_BAG, M_SPIKES, M_FORTRESS, M_OFFICER, M_VAN, M_TOW, M_COCKPIT, M_WHEEL, M_LAPTOP, M_RADAR, M_RADIO, M_PHONE, M_NOTEBOOK, M_IDCARD, M_MARKER, M_HANDS;
void models_init(void);

/* ---------------- people, vehicles, reports and court (records.c) ---------------- */
enum { CH_THEFT, CH_BURGLARY, CH_ASSAULT, CH_DRUGS, CH_KNIFE, CH_DUI, CH_FLEEING,
       CH_VANDALISM, CH_NOLICENCE, CH_STOLENCAR, CH_SPEEDING, CH_WARRANT, CH_SMUGGLING, CH_COUNT };
typedef struct { const char *name; const char *law; int severity; int fine; int max_days; int forelegg; } ChargeDef;
extern const ChargeDef CHARGES[CH_COUNT];
enum { IT_STOLEN = 1, IT_DRUGS = 2, IT_KNIFE = 4, IT_TOOLS = 8, IT_SMUGGLE = 16 };
enum { LIC_VALID, LIC_EXPIRED, LIC_SUSPENDED, LIC_NONE };

typedef struct {
  char first[12], last[16];
  int16_t age, warrant;            /* warrant: charge, or -1 */
  uint16_t truth, evid;            /* what they really did / what the officer can prove (bit = 1 << charge) */
  uint8_t licence, items, found, drunk, searched, known, breath;
  uint8_t stops, prior_cit, prior_arr, in_use, held;
  int16_t id;
  uint8_t exhibits, nervous;        /* evidence bagged against them (EXH_ bits); asked questions made them nervous */
} Person;
enum { EXH_CROWBAR = 1, EXH_PRINTS = 2, EXH_GOODS = 4, EXH_STATEMENT = 8, EXH_BREATH = 16, EXH_RADAR = 32, EXH_PHOTO = 64 };
typedef struct {
  char plate[10];
  int16_t model, color, owner;     /* owner = person */
  uint8_t reg_expired, uninsured, stolen, known, in_use, impounded;
  int16_t clocked;                 /* radar speed, km/h (0 = not clocked) */
} Vehicle;
enum { CASE_PENDING, CASE_CONVICTED, CASE_ACQUITTED, CASE_DISMISSED, CASE_FINE_PAID };
enum { OUT_NONE, OUT_GUILTY, OUT_NOT_GUILTY, OUT_DROPPED };
#define MAX_CHG 6
typedef struct {
  int16_t person, number, nch, status, kind;     /* kind: 0 arrest report, 1 forelegg (fine) */
  int16_t charges[MAX_CHG], outcome[MAX_CHG];
  float hearing_at;                              /* game time the court gives its verdict */
  int32_t fine, days; uint8_t plea, seen;
  char who[30];
} Case;
#define MAX_PERSONS 220
#define MAX_VEH 120
#define MAX_CASES 64
extern Person PERS[MAX_PERSONS];
extern Vehicle VEH[MAX_VEH];
extern Case CASES[MAX_CASES];
extern int ncases;
void records_init(void);
int person_new(int kind);          /* 0 pedestrian, 1 driver, 2 callout suspect */
int vehicle_new(int owner, int color, int model);
void person_release(int p);        /* a stranger walked off: the slot can be reused unless known */
const char *person_name(int p);
int case_file(int person, uint16_t charges, int kind);
void court_update(float now);      /* gives verdicts when hearings come up; tells the radio */
int forelegg_issue(int person, uint16_t charges);   /* returns 1 if accepted on the spot */
int forelegg_amount(int person, uint16_t charges);
void records_save(const char *dir);
void records_load(const char *dir);
const char *licence_text(int l);
extern const char *CAR_MODELS[5];
extern const char *CAR_COLOR_NAMES[CAR_COLORS];

/* ---------------- actors ---------------- */
enum { PS_WALK, PS_STOPPED, PS_FLEE, PS_CUFFED, PS_ESCORT, PS_IDLE, PS_DOWN, PS_OFFICER, PS_HIDE, PS_SURRENDER };
typedef struct {
  int active, state, person, variant, callout;
  V3 p; float yaw, speed, timer, side;
  int bx, bz, corner, dir, will_flee;
  int fx, fz, fdir, before_down;      /* fleeing: next street corner, direction we came from */
  int officer, unit, hold;            /* backup officer (and their car); hold: kept cuffed by backup */
  float anim, moving;                 /* walk cycle */
  int role;                           /* 0 none, 1 victim, 2 missing person, 3 driver at an accident */
  int partner;                        /* your ride-along partner */
  int sit;                            /* sitting on a bench (town life) */
  float close_t;                      /* fleeing: how long the officer has been right on them */
} Ped;
enum { CS_DRIVE, CS_PULLING, CS_STOPPED, CS_PARKED, CS_FLEE, CS_SPIN };
typedef struct {
  int active, state, veh, driver, color, callout;
  V3 p; float yaw, speed, cruise, pull_t, weave;
  int ix, iz, d, nd, phase; float tx, tz;
  int kind, svc_state, lights;        /* kind: 0 traffic, 1 backup, 2 prisoner van, 3 tow truck */
  float dest_x, dest_z, svc_t;
  int flat; float spin_t, wait_t;     /* tyres shredded by a spike strip; PIT spin; time waiting at a junction */
  float yield_t, damage, stuck_t, stop_t;   /* stop_t: bus waiting at a stop */
  float _pad;
      /* pulling aside for a siren; crash damage 0..1; time stuck behind something */
} Car;
typedef struct { int active; float x, z, yaw, t; } Spike;
enum { SV_NONE, SV_BACKUP, SV_VAN, SV_TOW, SV_BUS, SV_BIKE };   /* 1-3 come when called; buses and bikes are town life */
#define IS_SERVICE(c) ((c)->kind >= SV_BACKUP && (c)->kind <= SV_TOW)
enum { SVS_DRIVING, SVS_ON_SCENE, SVS_LEAVING };
#define MAX_PEDS 28
#define MAX_CARS 12
void actors_init(void);
void actors_update(float dt);
void actors_draw(M4 view);
int ped_spawn_at(float x, float z, int person, int callout);
int car_spawn_near(float x, float z, float mind, float maxd, int callout);
void ped_turn_to_player(Ped *pd);
void car_resume(int i);
int service_call(int kind);
int service_active(int kind);   /* index of that unit on its way or on scene, or -1 */
void service_dismiss(int kind);
int pursuit_car(void);          /* a car in a pursuit right now, or -1 */
void spikes_deploy(void);
void car_pit(int i);
void ped_knock(int i, float from_x, float from_z);
void ped_start_flee(Ped *pd);
extern const char *SHIRT_NAMES[PED_VARIANTS];

/* ---------------- rear touchpad gestures ---------------- */
enum { G_NONE, G_TAP, G_TWO_TAP, G_SWIPE_L, G_SWIPE_R, G_SWIPE_U, G_SWIPE_D };
typedef struct { int down, maxf; float sx, sy, x, y, t; } Gesture;
int gesture_update(Gesture *g, int n, const float *xs, const float *ys, float dt);
const char *gesture_name(int g);

/* ---------------- audio ---------------- */
void audio_set_siren(int on, int tone);
void audio_set_engine(float speed, int on);
void audio_set_breath(float amount);
void audio_chirp(void);
void audio_horn(int on);
void audio_set_rain(float amount);
void audio_set_ambient(float birds, float gulls, float hum);
void audio_set_skid(float amount);
void tutorial_update(float dt);
void heli_call(void);
void heli_update(float dt);
void heli_draw(M4 view);
void audio_set_heli(float amount);
void take_photo(void);
void audio_set_volume(float master, float voice);
void settings_load(const char *dir);
void settings_save(const char *dir);
void settings_input(void);

/* ---------------- voice lines (voice.c) ---------------- */
enum { V_NEWCALL, V_ENROUTE, V_NAMECHECK, V_WANTED, V_NOWARRANT, V_BACKUP, V_TRANSPORT, V_TOW, V_PURSUIT, V_FOOT,
       V_CLOSED, V_COURT,                                                     /* dispatcher, over the radio */
       V_CIV_FIRST, C_PROBLEM = V_CIV_FIRST, C_ID, C_DIDNT, C_SEARCH, C_THANKS, C_ANGRY, C_GETAWAY,
       V_COUNT };
void voice_init(const char *dir);
void voice_play(int id, float x, float z);
void voice_mix(int16_t *out, int frames, int rate);
int voice_loaded(void);

/* ---------------- time of day and weather (env.c) ---------------- */
float env_hours(void);
float env_ambient(void);
float env_fog_mult(void);
int env_weather(void);
const char *env_weather_name(void);
void env_update(float dt);
void env_set(int weather, float hours);
void env_get(float *v4);
void env_put(const float *v4);
void env_sky(float *rgb);
void env_draw_darken(void);
void env_draw_lights(M4 view);
void env_draw_precip(M4 view);
void env_draw_smoke(M4 view);
extern int ui_pass;   /* 0 = draw the models of screens/items, 1 = draw what is on the screens */

/* ---------------- game state ---------------- */
enum { MODE_LOADING, MODE_PLAY, MODE_PAUSE };
enum { EQ_HANDS, EQ_RADAR, EQ_PHONE, EQ_COUNT };
enum { OPT_ID, OPT_SEARCH, OPT_BREATH, OPT_FINE, OPT_WARN, OPT_ARREST, OPT_ORDER_OUT,
       OPT_RELEASE, OPT_PLATE, OPT_ESCORT, OPT_CLOSE, OPT_ASK, OPT_Q_GOING, OPT_Q_FROM, OPT_Q_ILLEGAL,
       OPT_Q_DRINK, OPT_Q_SAW, OPT_BACK, OPT_STATEMENT, OPT_RESOLVE, OPT_SAVE, OPT_HANDOVER, OPT_TEAR, OPT_PARTNER, OPT_CAR, OPT_SNIFF, OPT_ENDSHIFT, OPT_COUNT };
enum { MDT_HOME, MDT_PERSONS, MDT_VEHICLES, MDT_REPORTS, MDT_COURT, MDT_BOOKING, MDT_PAGES };
enum { CO_NONE, CO_SHOPLIFT, CO_ASSAULT, CO_SUSPICIOUS, CO_SPEEDER, CO_STOLEN, CO_DUI,
       CO_BURGLARY, CO_DOMESTIC, CO_ACCIDENT, CO_MISSING, CO_TYPES };

typedef struct {
  V3 p; float yaw, pitch;
  int crouch, sprint; float stamina, bob, speed_now;
  int equip; float raise;                 /* raise: equipment brought up to the eyes (0..1) */
  int in_car; float lean;                 /* lean: leaning in to the MDT (0..1) */
  int escort, custody;                    /* ped being walked in cuffs / person on the back seat */
  float radar_t; int radar_kmh;
} Player;
typedef struct { V3 p; float yaw, speed, steer; int lights, siren, tone; int veh; float flash, damage, repair_t, slide, horn_t; } Patrol;   /* slide: sideways speed */
typedef struct {
  int open, kind, target, mode;           /* kind 0 = pedestrian, 1 = driver, 2 = shift report; mode 1 = questions */
  int nopt, opt[OPT_COUNT], sel;
  char note[6][34]; int nnote;
} Notebook;
typedef struct { int state, type, ped, car, ped2, car2; float x, z, t; char text[48]; char where[28]; } Callout;
typedef struct { int active, type, person, photo; float x, z, yaw; } Exhibit;   /* evidence lying at a scene */
#define MAX_EXHIBITS 6

typedef struct { int invert, look, gesture, volume, voice, quality, rear; } Settings;   /* pause menu */
enum { SET_INVERT, SET_LOOK, SET_GESTURE, SET_VOLUME, SET_VOICE, SET_QUALITY, SET_REAR, SET_COUNT };

typedef struct {
  int mode; float time; float dt;
  Player pl; Patrol pc;
  Ped peds[MAX_PEDS]; Car cars[MAX_CARS];
  Notebook nb; Callout co; Spike spike;
  Exhibit ex[MAX_EXHIBITS]; int lab_person; float lab_t;
  struct { int active, person, fine, state; uint16_t charges; float t; } ticket;   /* state 0 printing/ready, 1 signed, 2 refused */
  Gesture gest; int last_gesture; float gesture_t;
  int mdt_open, mdt_page, mdt_sel, mdt_scroll; uint16_t book_sel; int book_cursor;
  char radio[4][80]; float radio_t;
  int card_person; float card_t;
  int arrests, fines, convictions, complaints, reputation;
  int check_person; float check_t;
  int custody_remote;                     /* prisoner went with the transport van: book from any MDT */
  int rmenu_open, rmenu_sel, rmenu_n, rmenu_opt[6];        /* name check over the radio, answer comes after a moment */
  float callout_timer;
  unsigned held, pressed;
  float cam_shake;
  Settings set; int set_sel;
  int partner_on, partner_ped, partner_in_car; float chat_t; char chat[48];   /* ride-along partner and what they say */
  float ferry_x, ferry_dir;
  int tut_step; float tut_t;
  int day, money, shift_start_conv, shift_start_fines; float day_t;     /* multi-day career: pay, days off */
  float heli_t, heli_cool; V3 heli_p; int heli_kind, heli_idx;            /* helicopter: what it follows (1 ped, 2 car) */
  int photos; float flash_t;                                            /* phone camera */                             /* police helicopter overhead */                                            /* tutorial shift (first day) */
  int car_type, dog_on; V3 dog_p; float dog_yaw, dog_anim;               /* 0 patrol, 1 unmarked, 2 van, 3 dog unit */
  int show_stats, quality; float fps, slow_t, fast_t;
  float fog_end, detail_dist;             /* lowered automatically if the Vita can't keep up */
  M4 proj, view; V3 eye; float cam_yaw, hfov;
  int quit;
  char data_dir[160];
  char status[64]; float status_t;        /* only for things nothing in the world can show (saves) */
} Game;
extern Game G;

/* game.c */
void radio_say(const char *fmt, ...);
int pressed(unsigned b);
/* player.c */
void player_update(const Input *in, float dt);
void player_enter_car(void);
void player_exit_car(void);
int player_target_ped(float range);
int player_target_car(float range, int need_stopped);
/* ui.c */
void notebook_open_ped(int ped);
void notebook_open_driver(int car);
void notebook_input(const Input *in);
void mdt_input(const Input *in);
void ui_draw_world_screens(M4 view);   /* laptop, speedo, switch panel, street-level screens */
void ui_draw_viewmodel(void);          /* radio, radar gun, phone, notebook, ID card in hand */
void ui_draw_overlay(void);            /* crosshair dot, pause help, loading */
void ui_touch_end_frame(const Input *in);
void ui_car_touch(const Input *in);
M4 laptop_local(void);
M4 terminal_world(void);          /* the MDT in use: car laptop, or the booking desk terminal */
int near_desk(void);
void notebook_open_report(void);
void end_shift(void);
int world_sweden(int cx, int cz);
void callout_update(float dt);
int exhibit_target(void);
void exhibit_collect(int i);
void radio_menu_open(void);
void radio_menu_input(const Input *in);
int booking_available(void);
int career_xp(void);
int career_rank(void);
const char *rank_name(int r);
int car_unlocked(int type);
void partner_say(const char *s);
void partner_update(float dt);
void dog_update(float dt);
void career_draw(M4 view);
void callout_offer(void);
void callout_accept(void);
#endif
