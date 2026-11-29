/* Small maths helpers: vectors and 4x4 matrices (column-major, like OpenGL). */
#ifndef LASH_MATHX_H
#define LASH_MATHX_H
#include <math.h>
#include <string.h>

#define PI 3.14159265f
#define DEG(r) ((r) * 57.2957795f)

typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 vmul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static inline V3 vnorm(V3 a) { float l = vlen(a); return l > 1e-6f ? vmul(a, 1.0f / l) : a; }
static inline float dist2d(float ax, float az, float bx, float bz) { float dx = ax - bx, dz = az - bz; return sqrtf(dx * dx + dz * dz); }
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float wrapa(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
static inline float approach(float v, float target, float step) {
  if (v < target) { v += step; if (v > target) v = target; }
  else { v -= step; if (v < target) v = target; }
  return v;
}
/* yaw 0 looks north (-z); positive yaw turns left (counter-clockwise from above) */
static inline float fwdx(float yaw) { return -sinf(yaw); }
static inline float fwdz(float yaw) { return -cosf(yaw); }
static inline float yaw_to(float dx, float dz) { return atan2f(-dx, -dz); }

typedef struct { float m[16]; } M4;
static inline M4 m4_id(void) { M4 r; memset(&r, 0, sizeof r); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static inline M4 m4_mul(M4 a, M4 b) {
  M4 r; int i, j, k;
  for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) {
    float s = 0; for (k = 0; k < 4; k++) s += a.m[k * 4 + j] * b.m[i * 4 + k];
    r.m[i * 4 + j] = s;
  }
  return r;
}
static inline M4 m4_trans(float x, float y, float z) { M4 r = m4_id(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
static inline M4 m4_scale(float x, float y, float z) { M4 r = m4_id(); r.m[0] = x; r.m[5] = y; r.m[10] = z; return r; }
static inline M4 m4_roty(float a) { M4 r = m4_id(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
static inline M4 m4_rotx(float a) { M4 r = m4_id(); float c = cosf(a), s = sinf(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
static inline M4 m4_rotz(float a) { M4 r = m4_id(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
static inline M4 m4_persp(float vfov, float aspect, float n, float f) {
  M4 r; float t = 1.0f / tanf(vfov * 0.5f);
  memset(&r, 0, sizeof r);
  r.m[0] = t / aspect; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
  return r;
}
static inline M4 m4_ortho(float l, float rr, float b, float t, float n, float f) {
  M4 r = m4_id();
  r.m[0] = 2 / (rr - l); r.m[5] = 2 / (t - b); r.m[10] = -2 / (f - n);
  r.m[12] = -(rr + l) / (rr - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n);
  return r;
}
/* transform a point (w = 1); returns w in *w if given */
static inline V3 m4_point(M4 a, V3 p, float *w) {
  V3 r = v3(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
            a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]);
  if (w) *w = a.m[3] * p.x + a.m[7] * p.y + a.m[11] * p.z + a.m[15];
  return r;
}
#endif
