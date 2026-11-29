/* Canvas: text and boxes batched into one draw call, with the font in a small texture.
   The same canvas is drawn flat on the screen (pause/loading) or onto in-world screens
   (the MDT laptop, the radio, the radar gun, the phone, the notebook, the ID card). */
#include <string.h>
#include "game.h"
#include "glinc.h"

typedef struct { float x, y, u, v; uint8_t r, g, b, a; } CV;
#define CV_MAX 24000
static CV buf[CV_MAX];
static int nv;
static GLuint font_tex;
#define TW 128
#define TH 64

void hud_init(void) {
  static uint8_t px[TW * TH * 4];
  int c, col, row;
  memset(px, 0, sizeof px);
  for (c = 32; c < 128; c++) {
    int g = c;
    if (c >= 'a' && c <= 'z') g = c - 32;
    int cx = ((c - 32) % 16) * 8, cy = ((c - 32) / 16) * 8;
    for (col = 0; col < 5; col++) for (row = 0; row < 7; row++) {
      if (!(FONT5X7[g - 32][col] >> row & 1)) continue;
      uint8_t *p = &px[((cy + row) * TW + cx + col) * 4];
      p[0] = p[1] = p[2] = p[3] = 255;
    }
    if (c == 127) for (row = 0; row < 8; row++) for (col = 0; col < 8; col++) {   /* solid cell for boxes */
      uint8_t *p = &px[((cy + row) * TW + cx + col) * 4];
      p[0] = p[1] = p[2] = p[3] = 255;
    }
  }
  glGenTextures(1, &font_tex);
  glBindTexture(GL_TEXTURE_2D, font_tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

void cv_begin(void) { nv = 0; }

static void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c) {
  if (nv + 6 > CV_MAX) return;
  uint8_t r = c >> 24, g = c >> 16, b = c >> 8, a = c;
  CV q[4] = {{x0, y0, u0, v0, r, g, b, a}, {x1, y0, u1, v0, r, g, b, a}, {x1, y1, u1, v1, r, g, b, a}, {x0, y1, u0, v1, r, g, b, a}};
  buf[nv++] = q[0]; buf[nv++] = q[1]; buf[nv++] = q[2];
  buf[nv++] = q[0]; buf[nv++] = q[2]; buf[nv++] = q[3];
}

void cv_rect(float x, float y, float w, float h, uint32_t rgba) {
  float u = (15 * 8 + 3.5f) / TW, v = (5 * 8 + 3.5f) / TH;   /* middle of the solid cell (char 127) */
  quad(x, y, x + w, y + h, u, v, u, v, rgba);
}

float cv_text(float x, float y, float s, uint32_t rgba, const char *t) {
  for (; *t; t++) {
    int c = (unsigned char)*t;
    if (c == '\n') continue;
    if (c < 32 || c > 126) c = '?';
    if (c != ' ') {
      float u0 = ((c - 32) % 16) * 8.0f / TW, v0 = ((c - 32) / 16) * 8.0f / TH;
      quad(x, y, x + 6 * s, y + 8 * s, u0, v0, u0 + 6.0f / TW, v0 + 8.0f / TH, rgba);
    }
    x += 6 * s;
  }
  return x;
}

float cv_text_w(float s, const char *t) { return (float)strlen(t) * 6 * s; }

void cv_flush(M4 proj, M4 mv) {
  if (!nv) return;
  glMatrixMode(GL_PROJECTION); glLoadMatrixf(proj.m);
  glMatrixMode(GL_MODELVIEW); glLoadMatrixf(mv.m);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_FALSE);   /* text over its own background must never z-fight */
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, font_tex);
  glEnableClientState(GL_TEXTURE_COORD_ARRAY);
  glVertexPointer(2, GL_FLOAT, sizeof(CV), &buf[0].x);
  glTexCoordPointer(2, GL_FLOAT, sizeof(CV), &buf[0].u);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(CV), &buf[0].r);
  glDrawArrays(GL_TRIANGLES, 0, nv);
  glDisableClientState(GL_TEXTURE_COORD_ARRAY);
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  glEnable(GL_CULL_FACE);
  nv = 0;
}

M4 panel_matrix(M4 base, float w, float h, float cw, float ch) {
  return m4_mul(base, m4_mul(m4_trans(-w * 0.5f, h * 0.5f, 0), m4_scale(w / cw, -h / ch, 1)));
}
