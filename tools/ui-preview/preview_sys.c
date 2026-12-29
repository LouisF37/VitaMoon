/*
 * UI preview: stand-ins for the Vita system calls the menus use, plus the
 * scripted input that drives a scenario (see preview_main.c).
 *
 * Time advances by one screen refresh per presented frame, the pad returns the
 * buttons of the current script step, and a step can save the frame as a PNG.
 */
#include <stdbool.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/rtc.h>
#include <psp2/power.h>
#include <psp2/display.h>
#include <psp2/videodec.h>
#include <psp2/net/netctl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>

#include <cairo.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "preview.h"

#define MAX_STEPS 65536

typedef struct {
  unsigned int buttons;
  int touch_x, touch_y;      /* -1: no touch */
  char snapshot[128];        /* file to write after this frame, or "" */
} step;

static step steps[MAX_STEPS];
static int step_count = 0;
static int frame = 0;
static char out_dir[512] = ".";

void preview_set_output(const char *dir) {
  snprintf(out_dir, sizeof(out_dir), "%s", dir);
}

static step *add_step(void) {
  if (step_count >= MAX_STEPS) {
    fprintf(stderr, "preview: script too long\n");
    exit(2);
  }
  step *s = &steps[step_count++];
  memset(s, 0, sizeof(*s));
  s->touch_x = s->touch_y = -1;
  return s;
}

/* Frames with no button pressed after the script, before the preview ends. */
static int idle_tail = 0;
void preview_idle_tail(int frames) {
  idle_tail = frames;
}

void preview_wait(int frames) {
  for (int i = 0; i < frames; i++)
    add_step();
}

/* One frame down, then enough frames up for the menu animations to settle. */
void preview_press(unsigned int buttons) {
  add_step()->buttons = buttons;
  preview_wait(14);
}

void preview_tap(int x, int y) {
  step *s = add_step();
  s->touch_x = x;
  s->touch_y = y;
  preview_wait(14);
}

void preview_snap(const char *name) {
  step *s = add_step();
  snprintf(s->snapshot, sizeof(s->snapshot), "%s", name);
}

static const step *current(void) {
  static const step idle = {0, -1, -1, ""};
  return frame < step_count ? &steps[frame] : &idle;
}

/* Whether the frame being drawn ends up in a file. */
bool preview_frame_shown(void) {
  return current()->snapshot[0] || getenv("PREVIEW_FRAMES");
}

/* Virtual time: each frame is one refresh, each sceKernelDelayThread() moves it
 * on as well. A wait that sleeps for long without ever drawing is a hang. */
static SceUInt64 slept_us = 0, slept_since_frame_us = 0;
#define HANG_US (15ULL * 60 * 1000000)

/* What other threads do while the menu thread sleeps (journeys.c); none here. */
__attribute__((weak)) void preview_background(void) {}
/* What the menus show (src/gui/preview_hooks.h), followed by the journeys. */
__attribute__((weak)) void preview_on_screen(const char *name) {}
__attribute__((weak)) void preview_on_dialog(const char *kind, const char *text) {}

/* Buttons pressed for the journeys, on top of the script: one entry per frame
 * from the next one on (0 is a frame with the buttons released). */
#define INJECT_MAX 1024
static unsigned inject_queue[INJECT_MAX];
static int inject_head = 0, inject_count = 0, inject_frame = -1;

void preview_inject(unsigned buttons) {
  if (inject_count + 2 > INJECT_MAX) {
    fprintf(stderr, "preview: too many buttons queued\n");
    exit(2);
  }
  inject_queue[(inject_head + inject_count++) % INJECT_MAX] = buttons;
  inject_queue[(inject_head + inject_count++) % INJECT_MAX] = 0;
}

static bool inject_read = false;   /* the current entry was read during this frame */

static unsigned injected_now(void) {
  if (inject_count == 0)
    return 0;
  if (inject_frame < 0)
    inject_frame = frame + 1;    /* starts on the next frame */
  if (frame < inject_frame)
    return 0;
  inject_read = true;
  return inject_queue[inject_head];
}

/* An entry lasts until a frame has read it: none is lost on a screen that
 * does not read the buttons. */
static void inject_advance(void) {
  if (!inject_read)
    return;
  inject_read = false;
  inject_head = (inject_head + 1) % INJECT_MAX;
  inject_count--;
  inject_frame = inject_count ? frame + 1 : -1;
}

int preview_frame_number(void) {
  return frame;
}

/* Called by the vita2d stand-in when a frame is presented. */
void preview_frame_done(cairo_surface_t *surface) {
  slept_since_frame_us = 0;
  inject_advance();
  preview_background();
  const step *s = current();
  if (s->snapshot[0]) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%s.png", out_dir, s->snapshot);
    cairo_surface_write_to_png(surface, path);
  }
  /* Every frame, numbered, for a video of an animation. */
  const char *all = getenv("PREVIEW_FRAMES");
  if (all && *all) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%04d.png", all, frame);
    cairo_surface_write_to_png(surface, path);
  }
  frame++;
  if (frame >= step_count + idle_tail)
    exit(0);   /* script finished */
}

/* ---------------- system calls ---------------- */

int sceCtrlSetSamplingMode(SceCtrlPadInputMode mode) { return 0; }
int sceCtrlSetSamplingModeExt(SceCtrlPadInputMode mode) { return 0; }
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int count) {
  memset(pad, 0, sizeof(*pad));
  pad->buttons = current()->buttons | injected_now();
  pad->lx = pad->ly = pad->rx = pad->ry = 0x80;
  return 1;
}

int sceTouchPeek(SceUInt32 port, SceTouchData *data, SceUInt32 count) {
  memset(data, 0, sizeof(*data));
  const step *s = current();
  if (port == SCE_TOUCH_PORT_FRONT && s->touch_x >= 0) {
    data->reportNum = 1;
    data->report[0].x = s->touch_x * 2;
    data->report[0].y = s->touch_y * 2;
  }
  return 1;
}
int sceTouchSetSamplingState(SceUInt32 port, SceTouchSamplingState state) { return 0; }

/* PREVIEW_TIME_SCALE=<n>: time runs n times faster (a sped-up video of a slow
 * animation, such as the moving sky). */
static SceUInt64 time_scale(void) {
  static SceUInt64 scale = 0;
  if (!scale) {
    const char *v = getenv("PREVIEW_TIME_SCALE");
    scale = v && atoi(v) > 0 ? (SceUInt64)atoi(v) : 1;
  }
  return scale;
}
SceUInt64 sceKernelGetProcessTimeWide(void) { return ((SceUInt64)frame * 16683 + slept_us) * time_scale(); }
unsigned int preview_glyph_cost_us = 0;
void preview_spend(unsigned int us) {
  slept_us += us;
}

int sceKernelDelayThread(SceUInt delay) {
  slept_us += delay;
  slept_since_frame_us += delay;
  if (slept_since_frame_us > HANG_US) {
    fprintf(stderr, "preview: the menu thread waited 15 minutes without drawing anything (hang)\n");
    exit(3);
  }
  preview_background();
  return 0;
}

int sceRtcGetCurrentClockLocalTime(SceDateTime *time) {
  memset(time, 0, sizeof(*time));
  time->year = 2026; time->month = 11; time->day = 15;
  time->hour = 21; time->minute = 42;
  return 0;
}
int sceRtcGetCurrentTick(SceRtcTick *tick) { tick->tick = (SceUInt64)frame * 16683; return 0; }

int scePowerGetBatteryLifePercent(void) { return 73; }
SceBool scePowerIsBatteryCharging(void) { return 0; }
int scePowerGetBatteryLifeTime(void) { return 130; }

bool preview_wifi_off;
int sceNetCtlInetGetState(int *state) { *state = preview_wifi_off ? 0 : SCE_NETCTL_STATE_CONNECTED; return 0; }

const char *preview_vita_ip = "192.168.1.40";

int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info) {
  memset(info, 0, sizeof(*info));
  if (code == SCE_NETCTL_INFO_GET_SSID)
    return preview_wifi_off ? -1 : 0;
  if (code == SCE_NETCTL_INFO_GET_IP_ADDRESS)
    snprintf(info->ip_address, sizeof(info->ip_address), "%s", preview_vita_ip);
  else if (code == SCE_NETCTL_INFO_GET_NETMASK)
    snprintf(info->netmask, sizeof(info->netmask), "%s", "255.255.255.0");
  else
    info->rssi_percentage = 82;
  return 0;
}

int sceDisplayWaitVblankStart(void) { return 0; }

/* The hardware decoder accepts up to 1280x720 here, as on a real Vita. */
int sceVideodecInitLibrary(SceVideodecType type, const SceVideodecQueryInitInfoHwAvcdec *info) {
  return info->horizontal <= 1280 && info->vertical <= 720 ? 0 : -1;
}
int sceVideodecTermLibrary(SceVideodecType type) { return 0; }

/* Threads of the menus (the decoder probe): run to the end when started. */
#define FAKE_THREADS 8
static struct { SceKernelThreadEntry entry; bool used; } fake_threads[FAKE_THREADS];
SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int initPriority, SceSize stackSize,
                             SceUInt attr, int cpuAffinityMask, const SceKernelThreadOptParam *option) {
  for (int i = 0; i < FAKE_THREADS; i++) {
    if (!fake_threads[i].used) {
      fake_threads[i].used = true;
      fake_threads[i].entry = entry;
      return 0x4000 + i;
    }
  }
  return -1;
}
int sceKernelStartThread(SceUID thid, SceSize arglen, void *argp) {
  int i = thid - 0x4000;
  if (i < 0 || i >= FAKE_THREADS || !fake_threads[i].used)
    return -1;
  fake_threads[i].entry(arglen, argp);
  return 0;
}
int sceKernelWaitThreadEnd(SceUID thid, int *stat, SceUInt *timeout) { return 0; }
int sceKernelDeleteThread(SceUID thid) {
  int i = thid - 0x4000;
  if (i >= 0 && i < FAKE_THREADS)
    fake_threads[i].used = false;
  return 0;
}

int sceClibPrintf(const char *fmt, ...) { return 0; }

/* The log (src/log.c) is not part of the preview: lines go nowhere. */
#include "log.h"
void log_write(log_level level, const char *tag, const char *fmt, ...) {}
void log_vwrite(log_level level, const char *tag, const char *fmt, va_list va) {}
void log_set_detailed(bool on) {}
bool log_detailed(void) { return false; }
void log_flush(void) {}
void log_session_mark(void) {}
uint32_t log_copy_session(int out) { return 0; }
void log_system_state(const char *when) {}
void log_mcc(const char *fmt, ...) {}

/* The console identifier the pairing key is encrypted with (libgamestream/identity.c). */
#include <psp2/kernel/openpsid.h>
int sceKernelGetOpenPsId(SceKernelOpenPsId *id) {
  memset(id->id, 7, sizeof(id->id));
  return 0;
}

/* pthreads (build.sh): run at once, when they are started. */
#include <pthread.h>
int preview_thread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*run)(void *), void *arg) {
  run(arg);
  return 0;
}
int preview_thread_join(pthread_t thread, void **result) { return 0; }
int sceKernelGetThreadId(void) { return 1; }
int sceKernelChangeThreadPriority(SceUID thread, int priority) { return 0; }
