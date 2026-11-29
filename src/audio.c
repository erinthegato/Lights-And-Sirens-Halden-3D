/* Sound made in code (no files to load): siren (wail / yelp / hi-lo), horn, engine,
   radio chirp and the officer's breathing after sprinting. */
#include <stdlib.h>
#include "game.h"

static volatile int a_siren, a_tone, a_horn, a_engine_on, a_chirp;
static volatile float a_speed, a_breath, a_rain, a_master = 1, a_voice = 1;
void audio_set_volume(float master, float voice) { a_master = master; a_voice = voice; }
float audio_voice_volume(void) { return a_voice * a_master; }
static float ph_siren, ph_siren_lfo, ph_horn, ph_eng, ph_breath, chirp_t, noise_lp;

void audio_set_siren(int on, int tone) { a_siren = on; a_tone = tone; }
void audio_set_engine(float speed, int on) { a_speed = speed; a_engine_on = on; }
void audio_set_breath(float amount) { a_breath = amount; }
void audio_chirp(void) { a_chirp = 1; }
void audio_horn(int on) { a_horn = on; }
void audio_set_rain(float amount) { a_rain = amount; }
static volatile float a_birds, a_gulls, a_hum, a_skid;
void audio_set_skid(float a) { a_skid = a; }
static volatile float a_heli; static float heli_ph, heli_lp;
void audio_set_heli(float a) { a_heli = a; }
static float skid_ph;
void audio_set_ambient(float birds, float gulls, float hum) { a_birds = birds; a_gulls = gulls; a_hum = hum; }
static float bird_t, bird_ph, bird_f, gull_t, gull_ph, hum_lp;
static float rain_lp;

void game_audio_mix(int16_t *out, int frames, int rate) {
  int i;
  float dt = 1.0f / rate;
  if (a_chirp) { chirp_t = 0.0f; a_chirp = 0; }
  for (i = 0; i < frames; i++) {
    float s = 0;
    if (a_siren) {
      float f;
      if (a_tone == 0) { ph_siren_lfo += dt / 4.2f; f = 650 + 650 * (0.5f - 0.5f * cosf(ph_siren_lfo * 2 * PI)); }   /* wail */
      else if (a_tone == 1) { ph_siren_lfo += dt / 0.28f; f = 700 + 700 * (ph_siren_lfo - floorf(ph_siren_lfo)); }   /* yelp */
      else { ph_siren_lfo += dt / 1.3f; f = (ph_siren_lfo - floorf(ph_siren_lfo)) < 0.5f ? 1000 : 750; }            /* hi-lo */
      ph_siren += f * dt;
      float x = ph_siren - floorf(ph_siren);
      s += (x < 0.5f ? 1 : -1) * 0.11f + sinf(ph_siren * 2 * PI) * 0.12f;
    }
    if (a_horn) { ph_horn += 420 * dt; float x = ph_horn - floorf(ph_horn); s += (x < 0.5f ? 0.16f : -0.16f); }
    if (a_engine_on) {
      float f = 38 + fabsf(a_speed) * 4.2f;
      ph_eng += f * dt;
      float x = ph_eng - floorf(ph_eng);
      s += (x * 2 - 1) * 0.05f + sinf(ph_eng * PI) * 0.04f;
    }
    if (a_breath > 0.02f) {   /* noise shaped into slow breaths */
      ph_breath += dt * (0.6f + a_breath * 0.9f);
      float env = sinf(ph_breath * 2 * PI); env = env > 0 ? env : -env * 0.6f;
      float n = (rand() & 0xFFFF) / 32768.0f - 1.0f;
      noise_lp += (n - noise_lp) * 0.25f;
      s += noise_lp * env * a_breath * 0.18f;
    }
    if (a_rain > 0.02f) {   /* rain: soft filtered noise */
      float n = (rand() & 0xFFFF) / 32768.0f - 1.0f;
      rain_lp += (n - rain_lp) * 0.08f;
      s += rain_lp * a_rain * 0.22f;
    }
    if (a_birds > 0.02f) {   /* birdsong: short rising chirps now and then */
      bird_t -= dt;
      if (bird_t < -0.8f - (rand() % 100) * 0.03f) { bird_t = 0.08f + (rand() % 10) * 0.01f; bird_f = 2600 + rand() % 1800; }
      if (bird_t > 0) { bird_f += 9000 * dt; bird_ph += bird_f * dt; s += sinf(bird_ph * 2 * PI) * 0.03f * a_birds; }
    }
    if (a_gulls > 0.02f) {   /* seagulls by the harbour */
      gull_t -= dt;
      if (gull_t < -3.0f - (rand() % 100) * 0.05f) gull_t = 0.5f;
      if (gull_t > 0) { float f = 900 + 500 * gull_t + 60 * sinf(gull_t * 70); gull_ph += f * dt; s += sinf(gull_ph * 2 * PI) * 0.035f * a_gulls * gull_t * 2; }
    }
    if (a_skid > 0.02f) { skid_ph += (620 + (rand() % 120)) * dt; s += sinf(skid_ph * 2 * PI) * 0.07f * a_skid; if (skid_ph > 1000) skid_ph -= 1000; }   /* tyre squeal */
    if (a_heli > 0.02f) {   /* rotor thump: noise pulsed about 18 times a second */
      float n = (rand() & 0xFFFF) / 32768.0f - 1.0f; heli_lp += (n - heli_lp) * 0.06f;
      heli_ph += 18 * dt; float env = heli_ph - floorf(heli_ph); env = env < 0.3f ? 1 - env / 0.3f : 0;
      s += heli_lp * env * a_heli * 0.5f; if (heli_ph > 1000) heli_ph -= 1000;
    }
    if (a_hum > 0.02f) { float n = (rand() & 0xFFFF) / 32768.0f - 1.0f; hum_lp += (n - hum_lp) * 0.01f; s += hum_lp * 0.25f * a_hum; }   /* distant traffic */
    if (bird_ph > 1000) bird_ph -= 1000;
    if (gull_ph > 1000) gull_ph -= 1000;
    if (chirp_t < 0.22f) {
      float f = chirp_t < 0.09f ? 1700 : (chirp_t > 0.13f ? 1250 : 0);
      if (f > 0) s += sinf(chirp_t * f * 2 * PI) * 0.12f;
      chirp_t += dt;
    }
    if (ph_siren > 1000) ph_siren -= 1000;
    if (ph_eng > 1000) ph_eng -= 1000;
    if (ph_horn > 1000) ph_horn -= 1000;
    if (ph_siren_lfo > 1000) ph_siren_lfo -= 1000;
    if (ph_breath > 1000) ph_breath -= 1000;
    s = clampf(s * a_master, -1, 1);
    out[i * 2] = out[i * 2 + 1] = (int16_t)(s * 26000);
  }
  voice_mix(out, frames, rate);
}
