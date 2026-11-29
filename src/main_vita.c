/* PS Vita: vitaGL for drawing, sceCtrl for buttons and sticks, sceTouch for the front screen and
   the rear touchpad, an audio thread for the synthesised sound. Vsync on, CPU and GPU at full clock. */
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <pthread.h>
#include <string.h>
#include <vitaGL.h>
#include "game.h"

#define DATA_DIR "ux0:data/LASH3D"
#define AUDIO_RATE 48000
#define AUDIO_FRAMES 1024

static volatile int audio_run = 1;
static void *audio_main(void *arg) {
  static int16_t buf[2][AUDIO_FRAMES * 2];
  int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, AUDIO_FRAMES, AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
  int k = 0;
  (void)arg;
  if (port < 0) return NULL;
  while (audio_run) {
    game_audio_mix(buf[k], AUDIO_FRAMES, AUDIO_RATE);
    sceAudioOutOutput(port, buf[k]);   /* blocks until the buffer is playing */
    k ^= 1;
  }
  sceAudioOutReleasePort(port);
  return NULL;
}

static float stick(unsigned char v) {
  float f = (v - 128) / 127.0f;
  if (f > -0.16f && f < 0.16f) return 0;
  return f > 1 ? 1 : (f < -1 ? -1 : f);
}

static SceTouchPanelInfo pinfo[2];
static void read_touch(int port, int *n, float *xs, float *ys) {
  SceTouchData td;
  int i;
  *n = 0;
  if (sceTouchPeek(port, &td, 1) < 1) return;
  for (i = 0; i < (int)td.reportNum && i < MAX_TOUCH; i++) {
    float w = (float)(pinfo[port].maxAaX - pinfo[port].minAaX), h = (float)(pinfo[port].maxAaY - pinfo[port].minAaY);
    xs[i] = (td.report[i].x - pinfo[port].minAaX) / (w > 0 ? w : 1920);
    ys[i] = (td.report[i].y - pinfo[port].minAaY) / (h > 0 ? h : 1088);
    (*n)++;
  }
}

int main(void) {
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);
  sceIoMkdir(DATA_DIR, 0777);

  vglInit(0x800000);
  vglWaitVblankStart(GL_TRUE);

  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
  sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &pinfo[SCE_TOUCH_PORT_FRONT]);
  sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &pinfo[SCE_TOUCH_PORT_BACK]);

  game_init(DATA_DIR);
  pthread_t at;
  pthread_create(&at, NULL, audio_main, NULL);

  SceUInt64 last = sceKernelGetProcessTimeWide();
  while (!game_wants_quit()) {
    SceCtrlData pad;
    Input in;
    memset(&in, 0, sizeof in);
    sceCtrlPeekBufferPositive(0, &pad, 1);
    in.lx = stick(pad.lx); in.ly = stick(pad.ly); in.rx = stick(pad.rx); in.ry = stick(pad.ry);
    if (pad.buttons & SCE_CTRL_CROSS) in.buttons |= BTN_CROSS;
    if (pad.buttons & SCE_CTRL_CIRCLE) in.buttons |= BTN_CIRCLE;
    if (pad.buttons & SCE_CTRL_SQUARE) in.buttons |= BTN_SQUARE;
    if (pad.buttons & SCE_CTRL_TRIANGLE) in.buttons |= BTN_TRIANGLE;
    if (pad.buttons & SCE_CTRL_LTRIGGER) in.buttons |= BTN_L;
    if (pad.buttons & SCE_CTRL_RTRIGGER) in.buttons |= BTN_R;
    if (pad.buttons & SCE_CTRL_UP) in.buttons |= BTN_UP;
    if (pad.buttons & SCE_CTRL_DOWN) in.buttons |= BTN_DOWN;
    if (pad.buttons & SCE_CTRL_LEFT) in.buttons |= BTN_LEFT;
    if (pad.buttons & SCE_CTRL_RIGHT) in.buttons |= BTN_RIGHT;
    if (pad.buttons & SCE_CTRL_START) in.buttons |= BTN_START;
    if (pad.buttons & SCE_CTRL_SELECT) in.buttons |= BTN_SELECT;
    read_touch(SCE_TOUCH_PORT_FRONT, &in.front_n, in.front_x, in.front_y);
    read_touch(SCE_TOUCH_PORT_BACK, &in.back_n, in.back_x, in.back_y);

    SceUInt64 now = sceKernelGetProcessTimeWide();
    float dt = (now - last) / 1000000.0f;
    last = now;
    game_frame(&in, dt);
    game_render();
    vglSwapBuffers(GL_FALSE);
  }
  audio_run = 0;
  pthread_join(at, NULL);
  world_shutdown();
  vglEnd();
  sceKernelExitProcess(0);
  return 0;
}
