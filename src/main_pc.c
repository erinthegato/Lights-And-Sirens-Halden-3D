/* PC build (SDL2 + OpenGL) for testing without a Vita.
   Keys: WASD move, mouse look, Enter/F = X, Backspace = Circle, G = Square, T = Triangle,
   left mouse = R, right mouse = L, arrows = d-pad, Esc = START, M = SELECT.
   Rear touchpad: Shift = tap, Q / E = swipe left / right, R = swipe up, C = swipe down, Tab = two-finger tap.
   Hold Alt to free the mouse; left click then touches the front screen. */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <sys/stat.h>
#include "game.h"
#include "glinc.h"

typedef struct { int frames, total, fingers; float x0, y0, x1, y1; } FakeTouch;
static FakeTouch ft;
static void fake(int fingers, float x0, float y0, float x1, float y1, int frames) {
  ft.frames = ft.total = frames; ft.fingers = fingers; ft.x0 = x0; ft.y0 = y0; ft.x1 = x1; ft.y1 = y1;
}

static void audio_cb(void *u, Uint8 *stream, int len) { (void)u; game_audio_mix((int16_t *)stream, len / 4, 48000); }

int main(int argc, char **argv) {
  (void)argc; (void)argv;
  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_Window *win = SDL_CreateWindow("Lights And Sirens Halden 3D", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_W, SCREEN_H, SDL_WINDOW_OPENGL);
  SDL_GLContext ctx = SDL_GL_CreateContext(win);
  (void)ctx;
  SDL_GL_SetSwapInterval(1);
  SDL_AudioSpec want = {0};
  want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
  mkdir("save", 0755);
  game_init("save");
  if (dev) SDL_PauseAudioDevice(dev, 0);
  SDL_SetRelativeMouseMode(SDL_TRUE);
  SDL_GameController *pad = NULL;
  Uint64 last = SDL_GetPerformanceCounter();
  float mdx = 0, mdy = 0;
  while (!game_wants_quit()) {
    SDL_Event e;
    mdx = mdy = 0;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) goto done;
      if (e.type == SDL_MOUSEMOTION && SDL_GetRelativeMouseMode()) { mdx += e.motion.xrel; mdy += e.motion.yrel; }
      if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
      if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        switch (e.key.keysym.sym) {
        case SDLK_LSHIFT: fake(1, 0.5f, 0.5f, 0.5f, 0.5f, 3); break;
        case SDLK_TAB: fake(2, 0.5f, 0.5f, 0.5f, 0.5f, 3); break;
        case SDLK_q: fake(1, 0.65f, 0.5f, 0.3f, 0.5f, 8); break;
        case SDLK_e: fake(1, 0.35f, 0.5f, 0.7f, 0.5f, 8); break;
        case SDLK_r: fake(1, 0.5f, 0.8f, 0.5f, 0.2f, 8); break;
        case SDLK_c: fake(1, 0.5f, 0.2f, 0.5f, 0.8f, 8); break;
        default: break;
        }
      }
    }
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    Uint32 mb = SDL_GetMouseState(NULL, NULL);
    SDL_SetRelativeMouseMode((k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT]) ? SDL_FALSE : SDL_TRUE);
    Input in = {0};
    in.lx = (float)(k[SDL_SCANCODE_D] - k[SDL_SCANCODE_A]);
    in.ly = (float)(k[SDL_SCANCODE_S] - k[SDL_SCANCODE_W]);
    in.rx = clampf(mdx * 0.08f, -1.5f, 1.5f);
    in.ry = clampf(mdy * 0.08f, -1.5f, 1.5f);
    if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_F]) in.buttons |= BTN_CROSS;
    if (k[SDL_SCANCODE_BACKSPACE]) in.buttons |= BTN_CIRCLE;
    if (k[SDL_SCANCODE_G]) in.buttons |= BTN_SQUARE;
    if (k[SDL_SCANCODE_T]) in.buttons |= BTN_TRIANGLE;
    if (k[SDL_SCANCODE_UP]) in.buttons |= BTN_UP;
    if (k[SDL_SCANCODE_DOWN]) in.buttons |= BTN_DOWN;
    if (k[SDL_SCANCODE_LEFT]) in.buttons |= BTN_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) in.buttons |= BTN_RIGHT;
    if (k[SDL_SCANCODE_ESCAPE]) in.buttons |= BTN_START;
    if (k[SDL_SCANCODE_M]) in.buttons |= BTN_SELECT;
    if (SDL_GetRelativeMouseMode()) {
      if (mb & SDL_BUTTON(SDL_BUTTON_LEFT)) in.buttons |= BTN_R;
      if (mb & SDL_BUTTON(SDL_BUTTON_RIGHT)) in.buttons |= BTN_L;
    } else if (mb & SDL_BUTTON(SDL_BUTTON_LEFT)) {
      int mx, my; SDL_GetMouseState(&mx, &my);
      in.front_n = 1; in.front_x[0] = mx / (float)SCREEN_W; in.front_y[0] = my / (float)SCREEN_H;
    }
    if (pad) {
      float dz = 0.15f;
#define AX(a) (fabsf(SDL_GameControllerGetAxis(pad, a) / 32767.0f) > dz ? SDL_GameControllerGetAxis(pad, a) / 32767.0f : 0)
      in.lx += AX(SDL_CONTROLLER_AXIS_LEFTX); in.ly += AX(SDL_CONTROLLER_AXIS_LEFTY);
      in.rx += AX(SDL_CONTROLLER_AXIS_RIGHTX); in.ry += AX(SDL_CONTROLLER_AXIS_RIGHTY);
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) in.buttons |= BTN_CROSS;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) in.buttons |= BTN_CIRCLE;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X)) in.buttons |= BTN_SQUARE;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_Y)) in.buttons |= BTN_TRIANGLE;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) in.buttons |= BTN_START;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK)) in.buttons |= BTN_SELECT;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) in.buttons |= BTN_UP;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) in.buttons |= BTN_DOWN;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) in.buttons |= BTN_LEFT;
      if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) in.buttons |= BTN_RIGHT;
      if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000 || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) in.buttons |= BTN_R;
      if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000 || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) in.buttons |= BTN_L;
    }
    in.lx = clampf(in.lx, -1, 1); in.ly = clampf(in.ly, -1, 1);
    if (ft.frames > 0) {
      float t = 1.0f - (float)(ft.frames - 1) / (ft.total > 1 ? ft.total - 1 : 1);
      int f;
      in.back_n = ft.fingers;
      for (f = 0; f < ft.fingers; f++) { in.back_x[f] = ft.x0 + (ft.x1 - ft.x0) * t + f * 0.1f; in.back_y[f] = ft.y0 + (ft.y1 - ft.y0) * t; }
      ft.frames--;
    }
    Uint64 now = SDL_GetPerformanceCounter();
    float dt = (float)(now - last) / SDL_GetPerformanceFrequency();
    last = now;
    game_frame(&in, dt);
    game_render();
    SDL_GL_SwapWindow(win);
  }
done:
  SDL_Quit();
  return 0;
}
