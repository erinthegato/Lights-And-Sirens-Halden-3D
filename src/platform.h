/* What each platform (PS Vita, PC, headless test) gives the game. */
#ifndef LASH_PLATFORM_H
#define LASH_PLATFORM_H
#include <stdint.h>

#define SCREEN_W 960
#define SCREEN_H 544

enum {
  BTN_CROSS = 1 << 0, BTN_CIRCLE = 1 << 1, BTN_SQUARE = 1 << 2, BTN_TRIANGLE = 1 << 3,
  BTN_L = 1 << 4, BTN_R = 1 << 5, BTN_UP = 1 << 6, BTN_DOWN = 1 << 7,
  BTN_LEFT = 1 << 8, BTN_RIGHT = 1 << 9, BTN_START = 1 << 10, BTN_SELECT = 1 << 11
};

#define MAX_TOUCH 4
typedef struct {
  float lx, ly, rx, ry;          /* sticks, -1..1 (y down = +1) */
  unsigned buttons;              /* held */
  int front_n;                   /* front touchscreen: 0..1 coords */
  float front_x[MAX_TOUCH], front_y[MAX_TOUCH];
  int back_n;                    /* rear touchpad: 0..1 coords, as seen from the front */
  float back_x[MAX_TOUCH], back_y[MAX_TOUCH];
} Input;

/* the game, called by the platform */
void game_init(const char *data_dir);
void game_frame(const Input *in, float dt);
void game_render(void);
int game_wants_quit(void);
void game_audio_mix(int16_t *stereo, int frames, int rate);   /* called from an audio thread */
#endif
