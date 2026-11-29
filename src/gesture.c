/* Rear touchpad gestures. Fingers rest on the rear pad while holding a Vita, so only quick,
   clear movements count: a short tap, a short two-finger tap, or a fast swipe. Long touches
   (just holding the console) are ignored. Coordinates are 0..1 as seen from the front. */
#include "game.h"

#define TAP_TIME 0.28f
#define TAP_MOVE 0.05f
#define SWIPE_TIME 0.45f
#define SWIPE_MOVE 0.2f

int gesture_update(Gesture *g, int n, const float *xs, const float *ys, float dt) {
  int ev = G_NONE;
  if (n > 0) {
    if (!g->down) { g->down = 1; g->maxf = n; g->sx = g->x = xs[0]; g->sy = g->y = ys[0]; g->t = 0; }
    else { g->x = xs[0]; g->y = ys[0]; g->t += dt; if (n > g->maxf) g->maxf = n; }
  } else if (g->down) {
    float dx = g->x - g->sx, dy = (g->y - g->sy) * 0.56f;   /* the pad is wider than it is tall */
    float d = sqrtf(dx * dx + dy * dy);
    if (g->t < TAP_TIME && d < TAP_MOVE) ev = g->maxf >= 2 ? G_TWO_TAP : G_TAP;
    else if (g->t < SWIPE_TIME && d > SWIPE_MOVE * (1.2f - 0.2f * G.set.gesture)) {   /* sensitivity 1..3 */
      if (fabsf(dx) > fabsf(dy)) ev = dx > 0 ? G_SWIPE_R : G_SWIPE_L;
      else ev = dy > 0 ? G_SWIPE_D : G_SWIPE_U;
    }
    g->down = 0;
  }
  return ev;
}

const char *gesture_name(int g) {
  static const char *N[7] = {"", "tap", "two-finger tap", "swipe left", "swipe right", "swipe up", "swipe down"};
  return N[g < 0 || g > 6 ? 0 : g];
}
