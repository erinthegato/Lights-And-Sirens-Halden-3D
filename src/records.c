/* People, vehicles, reports and the court.
   Every person has a hidden truth (what they really did) and the evidence the officer has found.
   The court weighs each charge on both, so charging people without evidence, or for things they
   did not do, goes badly - just like the court plugins for LSPDFR this is modelled on. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"

Person PERS[MAX_PERSONS];
Vehicle VEH[MAX_VEH];
Case CASES[MAX_CASES];
int ncases;
static int next_id = 1, next_case = 1001;

/* fines are game values in kroner, loosely based on Norwegian levels; days = most prison days */
const ChargeDef CHARGES[CH_COUNT] = {
  {"Theft (shoplifting)", "Straffeloven", 0, 3000, 30, 1},
  {"Burglary", "Straffeloven", 2, 10000, 365, 0},
  {"Assault", "Straffeloven", 2, 15000, 180, 0},
  {"Narcotics possession", "Legemiddelloven", 0, 4000, 0, 1},
  {"Knife in public", "Vapenloven", 1, 6000, 30, 1},
  {"Drink driving", "Vegtrafikkloven", 2, 30000, 60, 0},
  {"Fleeing from police", "Straffeloven", 1, 8000, 21, 0},
  {"Vandalism", "Straffeloven", 0, 5000, 14, 1},
  {"Driving without licence", "Vegtrafikkloven", 0, 7000, 0, 1},
  {"Vehicle theft", "Straffeloven", 2, 12000, 120, 0},
  {"Speeding", "Vegtrafikkloven", 0, 0, 0, 1},
  {"Outstanding warrant", "Straffeprosessloven", 2, 0, 90, 0},
  {"Smuggling (customs)", "Tolloven", 1, 8000, 30, 1},
};
const char *CAR_MODELS[5] = {"Estate", "Hatchback", "Saloon", "SUV", "Small van"};
const char *CAR_COLOR_NAMES[CAR_COLORS] = {"Silver", "Black", "Red", "Blue", "White", "Green", "Grey"};

static const char *FIRST[24] = {"Ole", "Kari", "Lars", "Ingrid", "Erik", "Sofie", "Jonas", "Nora", "Magnus", "Emma", "Henrik", "Ida",
  "Anders", "Thea", "Kristian", "Maja", "Sindre", "Hanna", "Even", "Silje", "Petter", "Marte", "Odd", "Liv"};
static const char *LAST[24] = {"Hansen", "Johansen", "Olsen", "Larsen", "Andersen", "Pedersen", "Nilsen", "Kristiansen", "Jensen",
  "Karlsen", "Berg", "Haugen", "Halvorsen", "Bakken", "Solberg", "Moen", "Strand", "Lie", "Dahl", "Eriksen", "Lund", "Holm", "Iversen", "Sorensen"};
static const char *LETTERS = "ABCDEFGHJKLNPRSTUVXYZ";

static int rnd(int n) { return rand() % n; }
static float frand(void) { return (rand() & 0xFFFF) / 65536.0f; }

void records_init(void) {
  memset(PERS, 0, sizeof PERS); memset(VEH, 0, sizeof VEH); memset(CASES, 0, sizeof CASES);
  ncases = 0;
}

const char *licence_text(int l) {
  static const char *T[4] = {"VALID", "EXPIRED", "SUSPENDED", "NONE"};
  return T[l & 3];
}

static int pick_person_slot(void) {
  int i;
  for (i = 0; i < MAX_PERSONS; i++) if (!PERS[i].in_use && !PERS[i].held && !PERS[i].known) return i;
  int best = -1, bid = 1 << 30;   /* everyone is known: forget the oldest one with no case */
  for (i = 0; i < MAX_PERSONS; i++) if (!PERS[i].in_use && !PERS[i].held && PERS[i].id < bid) { bid = PERS[i].id; best = i; }
  return best < 0 ? 0 : best;
}

int person_new(int kind) {
  int i = pick_person_slot();
  Person *p = &PERS[i];
  memset(p, 0, sizeof *p);
  strcpy(p->first, FIRST[rnd(24)]);
  strcpy(p->last, LAST[rnd(24)]);
  p->age = 18 + rnd(60);
  p->warrant = -1;
  p->in_use = 1;
  p->id = next_id++;
  p->licence = LIC_VALID;
  int r = rnd(100);
  if (r < 7) {           /* wanted */
    static const int REASON[5] = {CH_THEFT, CH_BURGLARY, CH_ASSAULT, CH_VANDALISM, CH_DRUGS};
    int c = REASON[rnd(5)];
    p->warrant = c;
    p->truth |= 1 << CH_WARRANT | 1 << c;
    p->prior_arr = 1 + rnd(3);
  } else if (r < 18) {   /* carrying something they should not */
    int k = rnd(4);
    if (k == 0) { p->items |= IT_DRUGS; p->truth |= 1 << CH_DRUGS; }
    else if (k == 1) { p->items |= IT_KNIFE; p->truth |= 1 << CH_KNIFE; }
    else if (k == 2) { p->items |= IT_STOLEN; p->truth |= 1 << CH_THEFT; }
    else { p->items |= IT_TOOLS | IT_STOLEN; p->truth |= 1 << CH_BURGLARY; }
    p->prior_arr = rnd(2);
  }
  if (kind == 1) {
    int l = rnd(100);
    if (l < 3) p->licence = LIC_NONE; else if (l < 6) p->licence = LIC_SUSPENDED; else if (l < 10) p->licence = LIC_EXPIRED;
    if (p->licence == LIC_NONE || p->licence == LIC_SUSPENDED) p->truth |= 1 << CH_NOLICENCE;
    if (rnd(100) < 6) { p->drunk = 1; p->truth |= 1 << CH_DUI; }
    if (p->age < 18) p->age = 18;
  }
  p->prior_cit = rnd(100) < 30 ? 1 + rnd(3) : 0;
  if (kind == 1 && rnd(100) < 12) { p->items |= IT_SMUGGLE; p->truth |= 1 << CH_SMUGGLING; }   /* too much alcohol from Sweden */
  return i;
}

void person_release(int i) {
  if (i < 0 || i >= MAX_PERSONS) return;
  PERS[i].in_use = 0;
}

const char *person_name(int i) {
  static char s[2][32]; static int k;
  k ^= 1;
  if (i < 0) return "?";
  snprintf(s[k], sizeof s[k], "%s %s", PERS[i].first, PERS[i].last);
  return s[k];
}

int vehicle_new(int owner, int color, int model) {
  int i, pick = -1;
  for (i = 0; i < MAX_VEH; i++) if (!VEH[i].in_use && !VEH[i].known) { pick = i; break; }
  if (pick < 0) for (i = 0; i < MAX_VEH; i++) if (!VEH[i].in_use) { pick = i; break; }
  if (pick < 0) pick = 0;
  Vehicle *v = &VEH[pick];
  memset(v, 0, sizeof *v);
  snprintf(v->plate, sizeof v->plate, "%c%c %05d", LETTERS[rnd(21)], LETTERS[rnd(21)], 10000 + rnd(89999));
  v->owner = owner; v->color = color; v->model = model; v->in_use = 1;
  if (rnd(100) < 6) v->reg_expired = 1;
  if (rnd(100) < 4) v->uninsured = 1;
  return pick;
}

int case_file(int person, uint16_t charges, int kind) {
  if (person < 0 || !charges) return -1;
  if (ncases >= MAX_CASES) {   /* keep the newest: drop the oldest closed case */
    int i, drop = 0;
    for (i = 0; i < ncases; i++) if (CASES[i].status != CASE_PENDING) { drop = i; break; }
    memmove(&CASES[drop], &CASES[drop + 1], (ncases - drop - 1) * sizeof(Case));
    ncases--;
  }
  Case *c = &CASES[ncases++];
  memset(c, 0, sizeof *c);
  c->person = person; c->number = next_case++; c->kind = kind; c->status = CASE_PENDING;
  int k;
  for (k = 0; k < CH_COUNT && c->nch < MAX_CHG; k++) if (charges >> k & 1) c->charges[c->nch++] = k;
  c->hearing_at = G.time + 90 + rnd(120);    /* the court sits a few minutes later */
  snprintf(c->who, sizeof c->who, "%s %s", PERS[person].first, PERS[person].last);
  PERS[person].held = 1;
  return ncases - 1;
}

/* forelegg: an on-the-spot fine the person can accept (case closed) or refuse (goes to court) */
int forelegg_amount(int person, uint16_t charges) {
  int k, fine = 0;
  for (k = 0; k < CH_COUNT; k++) if (charges >> k & 1) fine += CHARGES[k].fine;
  if (charges & (1 << CH_SPEEDING)) {
    int over = 0, v;
    for (v = 0; v < MAX_VEH; v++) if (VEH[v].owner == person && VEH[v].clocked) { over = VEH[v].clocked - 50; break; }
    fine += over > 0 ? 2000 + over * 260 : 1500;
  }
  return fine;
}

int forelegg_issue(int person, uint16_t charges) {
  Person *p = &PERS[person];
  int fine = forelegg_amount(person, charges);
  p->prior_cit++;
  int guilty = (p->truth & charges) == charges;
  if (guilty && rnd(100) < 85) {
    int i = case_file(person, charges, 1);
    if (i >= 0) { CASES[i].status = CASE_FINE_PAID; CASES[i].fine = fine; CASES[i].seen = 1; }
    p->held = 0;
    G.fines++; G.reputation += 3;
    return 1;
  }
  case_file(person, charges, 1);   /* refused: the prosecutor takes it to court */
  return 0;
}

void court_update(float now) {
  int i, k;
  for (i = 0; i < ncases; i++) {
    Case *c = &CASES[i];
    if (c->status != CASE_PENDING || now < c->hearing_at) continue;
    Person *p = &PERS[c->person];
    int guilty_n = 0, true_n = 0, all_proven = 1;
    for (k = 0; k < c->nch; k++) {
      int ch = c->charges[k], bit = 1 << ch;
      if (p->truth & bit) true_n++;
      if (!(p->evid & bit)) all_proven = 0;
    }
    c->plea = all_proven && rnd(100) < 40;    /* a guilty plea gets a third off (tilstaelsesrabatt) */
    for (k = 0; k < c->nch; k++) {
      int ch = c->charges[k], bit = 1 << ch;
      float pc;
      if (!(p->truth & bit)) pc = 0.0f;   /* the court never convicts for something that did not happen */
      else if (p->evid & bit) pc = 0.88f;
      else pc = 0.3f;
      if (c->plea && (p->truth & bit)) pc = 1.0f;
      if (frand() < pc) {
        c->outcome[k] = OUT_GUILTY; guilty_n++;
        c->fine += (int)(CHARGES[ch].fine * (0.6f + 0.4f * frand()));
        if (CHARGES[ch].max_days) c->days += (int)(CHARGES[ch].max_days * (0.15f + 0.45f * frand()));
      } else c->outcome[k] = (p->evid & bit) ? OUT_NOT_GUILTY : OUT_DROPPED;
    }
    if (c->plea) { c->fine = c->fine * 2 / 3; c->days = c->days * 2 / 3; }
    if (guilty_n) { c->status = CASE_CONVICTED; G.convictions++; G.reputation += 4 + 3 * guilty_n; p->prior_arr++; }
    else if (true_n == 0) { c->status = CASE_DISMISSED; G.complaints++; G.reputation -= 15; }
    else { c->status = CASE_ACQUITTED; G.reputation -= 4; }
    p->held = 0;
    for (k = 0; k < ncases; k++) if (CASES[k].person == c->person && CASES[k].status == CASE_PENDING) p->held = 1;
    voice_play(V_COURT, 0, 0);
    if (c->status == CASE_CONVICTED) {
      if (c->days) radio_say("Court: case %d, %s guilty. %d days, %d kr.", c->number, p->last, c->days, c->fine);
      else radio_say("Court: case %d, %s guilty. Fine %d kr.", c->number, p->last, c->fine);
    } else if (c->status == CASE_DISMISSED) radio_say("Court: case %d dismissed. Complaint filed against you.", c->number);
    else radio_say("Court: case %d, %s acquitted.", c->number, p->last);
  }
}

/* ---------- saves ---------- */
#define SAVE_MAGIC 0x4C415334   /* "LAS4" */
void records_save(const char *dir) {
  char path[200]; FILE *f;
  snprintf(path, sizeof path, "%s/records.dat", dir);
  f = fopen(path, "wb");
  if (!f) return;
  int magic = SAVE_MAGIC, stats[6] = {G.arrests, G.fines, G.convictions, G.complaints, G.reputation, 0};
  fwrite(&magic, 4, 1, f);
  fwrite(&next_id, 4, 1, f); fwrite(&next_case, 4, 1, f); fwrite(stats, 4, 6, f);
  fwrite(PERS, sizeof PERS, 1, f); fwrite(VEH, sizeof VEH, 1, f);
  fwrite(&ncases, 4, 1, f); fwrite(CASES, sizeof CASES, 1, f);
  /* the shift: clock, weather, where you and the car are */
  float sh[16];
  env_get(sh);
  sh[4] = G.time; sh[5] = G.pl.p.x; sh[6] = G.pl.p.z; sh[7] = G.pl.yaw; sh[8] = (float)G.pl.in_car;
  sh[9] = G.pc.p.x; sh[10] = G.pc.p.z; sh[11] = G.pc.yaw; sh[12] = (float)G.partner_on; sh[13] = (float)G.car_type; sh[14] = (float)G.day; sh[15] = (float)G.money;
  fwrite(sh, 4, 16, f);
  fclose(f);
}

void records_load(const char *dir) {
  char path[200]; FILE *f; int magic = 0, stats[6], i;
  snprintf(path, sizeof path, "%s/records.dat", dir);
  f = fopen(path, "rb");
  if (!f) return;
  if (fread(&magic, 4, 1, f) != 1 || magic != SAVE_MAGIC) { fclose(f); return; }
  int ok = fread(&next_id, 4, 1, f) == 1 && fread(&next_case, 4, 1, f) == 1 && fread(stats, 4, 6, f) == 6 &&
           fread(PERS, sizeof PERS, 1, f) == 1 && fread(VEH, sizeof VEH, 1, f) == 1 &&
           fread(&ncases, 4, 1, f) == 1 && fread(CASES, sizeof CASES, 1, f) == 1;
  float sh[16];
  int shift = ok && fread(sh, 4, 16, f) == 16;
  fclose(f);
  if (!ok || ncases < 0 || ncases > MAX_CASES) { records_init(); return; }
  G.arrests = stats[0]; G.fines = stats[1]; G.convictions = stats[2]; G.complaints = stats[3]; G.reputation = stats[4];
  for (i = 0; i < MAX_PERSONS; i++) PERS[i].in_use = 0;
  for (i = 0; i < MAX_VEH; i++) VEH[i].in_use = 0;
  if (shift && sh[4] >= 0 && sh[4] < 1e7f) {
    env_put(sh);
    G.time = sh[4];
    G.pl.p = v3(sh[5], 0, sh[6]); G.pl.yaw = sh[7];
    G.pc.p = v3(sh[9], 0, sh[10]); G.pc.yaw = sh[11];
    G.partner_on = sh[12] > 0.5f; G.car_type = (int)sh[13] & 3;
    if (sh[14] >= 1) { G.day = (int)sh[14]; G.money = (int)sh[15]; }
    if (sh[8] > 0.5f) { G.pl.in_car = 1; G.pl.yaw = 0; G.pl.p = G.pc.p; }
  }
  for (i = 0; i < ncases; i++) if (CASES[i].status == CASE_PENDING && CASES[i].hearing_at > G.time + 400) CASES[i].hearing_at = G.time + 60 + i * 20;
}
