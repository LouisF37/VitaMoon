/*
 * PC-side test of the controls (src/input/vita.c, touchabsolute.c, shortcuts.c):
 * what the PC is told is held is always released. The panels and the pad are set
 * by the test, what goes to the PC is counted.
 */
#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "connection.h"
#include "gui/quickmenu.h"
#include "input/mapping.h"
#include "input/vita.h"
#include "video/press_meter.h"

#include <Limelight.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/rtc.h>
#include <psp2/shellutil.h>

CONFIGURATION config;

/* ---------------- what the test sets, and what the PC is told ---------------- */

static SceCtrlData the_pad;
static SceTouchData the_front, the_back;
static bool menu_open;                    /* the in-game menu takes the controls */
static uint64_t clock_us = 1000000;

static bool key_down[256], mouse_down[8];
static int buttons_held, key_events, text_events;

int LiSendKeyboardEvent(short key, char action, char modifiers) {
  key_down[key & 0xFF] = action == KEY_ACTION_DOWN;
  key_events++;
  return 0;
}
int LiSendMouseButtonEvent(char action, int button) { mouse_down[button & 7] = action == BUTTON_ACTION_PRESS; return 0; }
int LiSendMultiControllerEvent(short n, short mask, int flags, unsigned char lt, unsigned char rt, short lx, short ly,
                               short rx, short ry) {
  buttons_held = flags;
  return 0;
}
int LiSendMouseMoveEvent(short x, short y) { return 0; }
int LiSendMousePositionEvent(short x, short y, short w, short h) { return 0; }
int LiSendScrollEvent(signed char clicks) { return 0; }
int LiSendTouchEvent(uint8_t type, uint32_t id, float x, float y, float p, float a, float b, uint16_t rot) { return 0; }
int LiSendControllerTouchEvent(uint8_t n, uint8_t type, uint32_t id, float x, float y, float p) { return 0; }
int LiSendControllerArrivalEvent(uint8_t n, uint16_t mask, uint8_t type, uint32_t flags, uint16_t caps) { return 0; }
int LiSendControllerBatteryEvent(uint8_t n, uint8_t state, uint8_t percent) { return 0; }
uint64_t LiGetMicroseconds(void) { return clock_us; }

/* ---------------- the rest of the Vita and of the app ---------------- */

int sceCtrlSetSamplingModeExt(SceCtrlPadInputMode mode) { return 0; }
int sceCtrlReadBufferPositiveExt2(int port, SceCtrlData *pad, int n) { *pad = the_pad; return 1; }
int sceCtrlPeekBufferPositiveExt2(int port, SceCtrlData *pad, int n) { *pad = the_pad; return 1; }
int sceTouchPeek(SceUInt32 port, SceTouchData *data, SceUInt32 n) {
  *data = port == SCE_TOUCH_PORT_FRONT ? the_front : the_back;
  return 1;
}
int sceTouchSetSamplingState(SceUInt32 port, SceTouchSamplingState state) { return 0; }
int sceShellUtilLock(SceShellUtilLockType type) { return 0; }
int sceShellUtilUnlock(SceShellUtilLockType type) { return 0; }
int sceRtcGetCurrentTick(SceRtcTick *tick) { tick->tick = clock_us; return 0; }
int sceRtcCompareTick(const SceRtcTick *a, const SceRtcTick *b) { return a->tick < b->tick ? -1 : a->tick > b->tick; }
int sceRtcTickAddMicroseconds(SceRtcTick *out, const SceRtcTick *in, SceLong64 us) { out->tick = in->tick + us; return 0; }
SceInt64 sceKernelGetSystemTimeWide(void) { return (SceInt64)clock_us; }
int sceKernelDelayThread(SceUInt us) { return 0; }
int sceKernelChangeThreadPriority(SceUID id, int priority) { return 0; }
int sceKernelGetThreadId(void) { return 1; }
void thread_place(SceUID id, int core) {}
void thread_stats_register(int slot, SceUID id) {}
void log_write(int level, const char *tag, const char *format, ...) {}
void vita_debug_log(const char *format, ...) {}
void mapping_load(char *name, struct mapping *map) {}
bool active_motion_threads;
bool keyboardsystem_is_open(void) { return false; }
void keyboardsystem_open_keyboard(void) {}
bool pause_overlay_is_open(void) { return connection_get_status() == LI_MINIMIZED; }
static int status = LI_CONNECTED;
int connection_get_status(void) { return status; }
int connection_minimize(void) { status = LI_MINIMIZED; return 0; }
void quickmenu_reset(void) {}
bool quickmenu_handle_input(uint32_t buttons, quickmenu_touch touch) { return menu_open; }
bool latency_test_running(void) { return false; }
bool latency_test_input_tick(void) { return false; }
void latency_test_on_sent(bool held, uint64_t t) {}
void press_meter_on_press(uint64_t a, uint64_t b) {}
void stream_stats_on_input_read(uint32_t us) {}
void stream_stats_on_input_sent(uint32_t us) {}

/* ---------------- */

/* A finger at a place of the 960 x 544 screen; n: how many are down. */
static void finger(int i, int x, int y, int n) {
  the_front.report[i].x = (int16_t)(x * 2);
  the_front.report[i].y = (int16_t)(y * 2);
  the_front.report[i].id = (uint8_t)(i + 1);
  the_front.reportNum = (unsigned)n;
}

static void pass(int times) {
  for (int i = 0; i < times; i++) {
    clock_us += 16683;
    vitainput_process();
  }
}

static void setup(void) {
  memset(&config, 0, sizeof(config));
  config.input_sync = true;
  config.enable_front_touchzones = true;
  config.special_keys.size = 150;
  config.special_keys.nw = 27;                                /* Escape */
  config.special_keys.ne = BUTTON_RIGHT | INPUT_TYPE_MOUSE;
  config.special_keys.sw = 9;                                 /* Tab */
  config.tap_time_ms = 250;
  config.touchscreen_mode = 1;
  the_pad.lx = the_pad.ly = the_pad.rx = the_pad.ry = 128;
  vitainput_config(config);
}

int main(void) {
  TEST_BEGIN("controls released on the PC");
  setup();

  finger(0, 40, 40, 1);
  pass(3);
  CHECK(key_down[27] && key_events == 1, "a finger on a corner holds its key, sent once");
  the_front.reportNum = 0;
  pass(1);
  CHECK(!key_down[27], "lifted: released");

  /* the in-game menu opens while a finger is still on the corner */
  finger(0, 40, 40, 1);
  pass(2);
  menu_open = true;
  pass(2);
  CHECK(!key_down[27], "the in-game menu opens: the key of the corner is released");
  the_front.reportNum = 0;
  pass(2);
  menu_open = false;
  pass(2);
  CHECK(!key_down[27] && key_events == 4, "and nothing more is sent for it");

  /* two corners, one of them a mouse button */
  finger(0, 40, 40, 2);
  finger(1, 920, 40, 2);
  pass(2);
  CHECK(key_down[27] && mouse_down[BUTTON_RIGHT], "two corners at once");
  menu_open = true;
  pass(1);
  CHECK(!key_down[27] && !mouse_down[BUTTON_RIGHT], "both released");
  menu_open = false;
  the_front.reportNum = 0;
  pass(2);

  /* a button of the pad */
  the_pad.buttons = SCE_CTRL_CROSS;
  pass(1);
  CHECK(buttons_held & A_FLAG, "a button");
  menu_open = true;
  pass(1);
  CHECK(buttons_held == 0, "released too");
  menu_open = false;
  the_pad.buttons = 0;
  pass(2);
  the_pad.buttons = SCE_CTRL_TRIANGLE;
  pass(1);
  CHECK(buttons_held == Y_FLAG, "triangle alone: neither the touch pad nor the paddles");
  vitainput_buttons("ecdbfghijkpqlmno");   /* cross and triangle the other way round */
  pass(1);
  CHECK(buttons_held == A_FLAG, "the buttons chosen by the user");
  vitainput_buttons("");
  the_pad.buttons = 0;
  pass(1);

  finger(0, 40, 500, 1);
  pass(2);
  CHECK(key_down[9] && !key_down[27], "another corner works after that");
  the_front.reportNum = 0;
  pass(1);
  CHECK(!key_down[9], "and is released");
  return TEST_END();
}
