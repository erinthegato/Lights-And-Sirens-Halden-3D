/* Voice lines (recorded with ElevenLabs). Clips are raw 16-bit mono PCM at 22050 Hz in voice/,
   cut from two takes by tools/split_voice.py. Dispatch plays through a radio filter (thin and a
   little crunchy, like it comes out of the handheld); people's lines get quieter with distance.
   If the files are missing the game simply stays silent. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
float audio_voice_volume(void);

#define VRATE 22050
typedef struct { int16_t *pcm; int n; } Clip;
static Clip clips[V_COUNT];
typedef struct { volatile int clip; volatile float pos, vol; int radio; float hp, lp, lp2; } Chan;
static Chan ch[2];   /* 0 = radio, 1 = person in front of you */

void voice_init(const char *dir) {
  int i;
  for (i = 0; i < V_COUNT; i++) {
    char path[200];
    snprintf(path, sizeof path, "%s/v%02d.raw", dir, i);
    FILE *f = fopen(path, "rb");
    if (!f) continue;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz > 0 && sz < 4 * 1024 * 1024) {
      clips[i].pcm = (int16_t *)malloc(sz);
      if (clips[i].pcm && fread(clips[i].pcm, 1, sz, f) == (size_t)sz) clips[i].n = (int)(sz / 2);
      else { free(clips[i].pcm); clips[i].pcm = NULL; }
    }
    fclose(f);
  }
  ch[0].clip = ch[1].clip = -1;
  ch[0].radio = 1;
}

int voice_loaded(void) { int i, n = 0; for (i = 0; i < V_COUNT; i++) n += clips[i].n > 0; return n; }

void voice_play(int id, float x, float z) {
  if (id < 0 || id >= V_COUNT || !clips[id].n) return;
  int c = id < V_CIV_FIRST ? 0 : 1;
  float vol = 1.0f;
  if (c == 1) vol = clampf(1.2f - dist2d(x, z, G.pl.p.x, G.pl.p.z) / 12.0f, 0.15f, 1.0f);
  ch[c].clip = -1; ch[c].pos = 0; ch[c].vol = vol; ch[c].clip = id;
}

/* mixed into the stereo buffer by game_audio_mix */
void voice_mix(int16_t *out, int frames, int rate) {
  int k, i;
  float step = (float)VRATE / rate;
  for (k = 0; k < 2; k++) {
    Chan *c = &ch[k];
    int id = c->clip;
    if (id < 0) continue;
    const Clip *cl = &clips[id];
    for (i = 0; i < frames; i++) {
      int p = (int)c->pos;
      if (p >= cl->n - 1) { c->clip = -1; break; }
      float fr = c->pos - p, s = (cl->pcm[p] * (1 - fr) + cl->pcm[p + 1] * fr) / 32768.0f;
      if (c->radio) {   /* band-pass 300 Hz - 3 kHz plus a little clipping: a handheld radio */
        c->lp += (s - c->lp) * 0.33f;
        c->hp += (c->lp - c->hp) * 0.04f;
        s = (c->lp - c->hp) * 1.8f;
        s = s > 0.6f ? 0.6f : (s < -0.6f ? -0.6f : s);
      }
      s *= c->vol * 0.9f * audio_voice_volume();
      int o = out[i * 2] + (int)(s * 26000);
      o = o > 32767 ? 32767 : (o < -32768 ? -32768 : o);
      out[i * 2] = out[i * 2 + 1] = (int16_t)o;
      c->pos += step;
    }
  }
}
