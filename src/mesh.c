/* Low-poly mesh building. Every face is flat-shaded once, when it is built, from a fixed sun,
   so the GPU never has to light anything: colours go straight into the vertices. */
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "glinc.h"

static const V3 SUN = {0.42f, 0.83f, 0.37f};

void mb_free(MeshB *b) { free(b->v); b->v = NULL; b->n = b->cap = 0; }

static void push(MeshB *b, V3 p, uint8_t r, uint8_t g, uint8_t bl) {
  if (b->n >= b->cap) {
    int nc = b->cap ? b->cap * 2 : 1024;
    Vtx *nv = (Vtx *)realloc(b->v, nc * sizeof(Vtx));
    if (!nv) return;
    b->v = nv; b->cap = nc;
  }
  Vtx *v = &b->v[b->n++];
  v->x = p.x; v->y = p.y; v->z = p.z; v->r = r; v->g = g; v->b = bl; v->a = 255;
}

void mb_tri(MeshB *b, V3 p0, V3 p1, V3 p2, uint32_t rgb) {
  if (b->swap) {   /* mirror x <-> z (used to turn shapes 90 degrees); mirroring flips the winding */
    float t;
    t = p0.x; p0.x = p0.z; p0.z = t;
    t = p1.x; p1.x = p1.z; p1.z = t;
    t = p2.x; p2.x = p2.z; p2.z = t;
    V3 s = p1; p1 = p2; p2 = s;
  }
  V3 n = vnorm(vcross(vsub(p1, p0), vsub(p2, p0)));
  float d = vdot(n, SUN);
  float l = 0.62f + 0.38f * (d > 0 ? d : 0) + (n.y < -0.5f ? -0.15f : 0);
  int r = (int)(((rgb >> 16) & 255) * l), g = (int)(((rgb >> 8) & 255) * l), bl = (int)((rgb & 255) * l);
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (bl > 255) bl = 255;
  push(b, p0, r, g, bl); push(b, p1, r, g, bl); push(b, p2, r, g, bl);
}

void mb_quad(MeshB *b, V3 p0, V3 p1, V3 p2, V3 p3, uint32_t rgb) {
  mb_tri(b, p0, p1, p2, rgb);
  mb_tri(b, p0, p2, p3, rgb);
}

/* a box without its bottom (nobody sees it) */
void mb_box(MeshB *b, float x0, float y0, float z0, float x1, float y1, float z1, uint32_t rgb) {
  mb_quad(b, v3(x0, y1, z0), v3(x0, y1, z1), v3(x1, y1, z1), v3(x1, y1, z0), rgb);   /* top */
  mb_quad(b, v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), rgb);   /* +z */
  mb_quad(b, v3(x1, y0, z0), v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), rgb);   /* -z */
  mb_quad(b, v3(x1, y0, z1), v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), rgb);   /* +x */
  mb_quad(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0), rgb);   /* -x */
}

void mb_ground(MeshB *b, float x0, float z0, float x1, float z1, float y, uint32_t rgb) {
  mb_quad(b, v3(x0, y, z0), v3(x0, y, z1), v3(x1, y, z1), v3(x1, y, z0), rgb);
}

/* pitched roof; the ridge runs along x (or z with along_z), gable ends in the wall colour */
void mb_gable(MeshB *b, float x0, float z0, float x1, float z1, float y, float h, uint32_t roof, uint32_t wall, int along_z) {
  if (along_z) { b->swap = 1; float t = x0; x0 = z0; z0 = t; t = x1; x1 = z1; z1 = t; }
  float zm = (z0 + z1) * 0.5f, o = 0.35f;   /* eaves overhang */
  mb_quad(b, v3(x0 - o, y - 0.2f, z1 + o), v3(x1 + o, y - 0.2f, z1 + o), v3(x1 + o, y + h, zm), v3(x0 - o, y + h, zm), roof);
  mb_quad(b, v3(x1 + o, y - 0.2f, z0 - o), v3(x0 - o, y - 0.2f, z0 - o), v3(x0 - o, y + h, zm), v3(x1 + o, y + h, zm), roof);
  mb_tri(b, v3(x1, y, z1), v3(x1, y, z0), v3(x1, y + h, zm), wall);
  mb_tri(b, v3(x0, y, z0), v3(x0, y, z1), v3(x0, y + h, zm), wall);
  b->swap = 0;
}

/* cone (pine tiers, spires); a negative height points it down */
void mb_cone(MeshB *b, float cx, float cz, float y, float r, float h, uint32_t rgb, int sides) {
  int i;
  for (i = 0; i < sides; i++) {
    float a0 = i * 2 * PI / sides, a1 = (i + 1) * 2 * PI / sides;
    V3 p0 = v3(cx + r * cosf(a0), y, cz + r * sinf(a0)), p1 = v3(cx + r * cosf(a1), y, cz + r * sinf(a1));
    V3 ap = v3(cx, y + h, cz);
    if (h > 0) mb_tri(b, p1, p0, ap, rgb); else mb_tri(b, p0, p1, ap, rgb);
  }
}

void mb_panel(MeshB *b, int face, float pl, float a0, float a1, float y0, float y1, uint32_t rgb) {
  switch (face) {
  case 0: mb_quad(b, v3(a0, y0, pl), v3(a1, y0, pl), v3(a1, y1, pl), v3(a0, y1, pl), rgb); break;
  case 1: mb_quad(b, v3(a1, y0, pl), v3(a0, y0, pl), v3(a0, y1, pl), v3(a1, y1, pl), rgb); break;
  case 2: mb_quad(b, v3(pl, y0, a1), v3(pl, y0, a0), v3(pl, y1, a0), v3(pl, y1, a1), rgb); break;
  default: mb_quad(b, v3(pl, y0, a0), v3(pl, y0, a1), v3(pl, y1, a1), v3(pl, y1, a0), rgb); break;
  }
}

/* readable text on a face. Pixels in a row that touch are merged into one quad. */
void mb_text(MeshB *b, int face, float pl, float a, float y, float px, const char *s, uint32_t rgb) {
  int len = (int)strlen(s), i, row, col;
  float w = len * 6 * px - px;
  float dir = (face == 0 || face == 3) ? 1.0f : -1.0f;   /* which way 'reading right' runs along the axis */
  float start = a - dir * w * 0.5f;
  float off = (face == 0 || face == 2) ? 0.012f : -0.012f;
  for (i = 0; i < len; i++) {
    int c = (unsigned char)s[i];
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c < 32 || c > 127) c = '?';
    const uint8_t *gl = FONT5X7[c - 32];
    for (row = 0; row < 7; row++) {
      for (col = 0; col < 5; col++) {
        if (!(gl[col] >> row & 1)) continue;
        int e = col;
        while (e + 1 < 5 && (gl[e + 1] >> row & 1)) e++;
        float u0 = (i * 6 + col) * px, u1 = (i * 6 + e + 1) * px;
        float p0 = start + dir * u0, p1 = start + dir * u1;
        if (p0 > p1) { float t = p0; p0 = p1; p1 = t; }
        mb_panel(b, face, pl + off, p0, p1, y - (row + 1) * px, y - row * px, rgb);
        col = e;
      }
    }
  }
}

Model model_upload(const MeshB *b) {
  Model m; GLuint id = 0;
  m.n = b->n; m.vbo = 0;
  if (!b->n) return m;
  glGenBuffers(1, &id);
  glBindBuffer(GL_ARRAY_BUFFER, id);
  glBufferData(GL_ARRAY_BUFFER, b->n * (int)sizeof(Vtx), b->v, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  m.vbo = id;
  return m;
}

void model_draw(const Model *m) {
  if (!m->n) return;
  glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
  glVertexPointer(3, GL_FLOAT, sizeof(Vtx), (void *)0);
  glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), (void *)12);
  glDrawArrays(GL_TRIANGLES, 0, m->n);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void model_free(Model *m) {
  GLuint id = m->vbo;
  if (id) glDeleteBuffers(1, &id);
  m->vbo = 0; m->n = 0;
}

/* classic 5x7 font, one byte per column, lowest bit at the top. ASCII 32..127 (127 = solid block) */
const uint8_t FONT5X7[96][5] = {
  {0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},
  {0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,5,3,0,0},{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},
  {0x08,0x2A,0x1C,0x2A,0x08},{0x08,0x08,0x3E,0x08,0x08},{0,0x50,0x30,0,0},{0x08,0x08,0x08,0x08,0x08},{0,0x60,0x60,0,0},
  {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
  {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},
  {0x06,0x49,0x49,0x29,0x1E},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{0,0x08,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
  {0x41,0x22,0x14,0x08,0},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},
  {0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x01,0x01},{0x3E,0x41,0x41,0x51,0x32},
  {0x7F,0x08,0x08,0x08,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
  {0x7F,0x02,0x04,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},
  {0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},
  {0x7F,0x20,0x18,0x20,0x7F},{0x63,0x14,0x08,0x14,0x63},{0x03,0x04,0x78,0x04,0x03},{0x61,0x51,0x49,0x45,0x43},{0,0,0x7F,0x41,0x41},
  {0x02,0x04,0x08,0x10,0x20},{0x41,0x41,0x7F,0,0},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},{0,1,2,4,0},
  /* 97..122: lowercase is drawn with the capitals; then {|}~ */
  {0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},{0},
  {0,0x08,0x36,0x41,0},{0,0,0x7F,0,0},{0,0x41,0x36,0x08,0},{0x08,0x04,0x08,0x10,0x08},
  {0x7F,0x7F,0x7F,0x7F,0x7F}
};
