/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Settings: five tabs of rows on the left, what the selected one is about on
 * the right. X switches, or opens the list of the values, each with what it
 * does and the one the tests recommend. Everything applies as soon as it is
 * chosen, and is saved then.
 */
#include "settings.h"
#include "buttons_sheet.h"
#include "games.h"
#include "guilib.h"
#include "ime.h"
#include "orbit.h"
#include "pcs.h"
#include "play.h"
#include "say.h"
#include "shell.h"
#include "sound.h"
#include "../config.h"
#include "../i18n.h"
#include "../input/keyboardkeys.h"
#include "../input/touchabsolute.h"
#include "../input/vita.h"
#include "../log.h"
#include "../option_test.h"
#include "../wifi_rate.h"
#include "../video/vita.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/touch.h>
#include <psp2/videodec.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- the rows ---------------- */

enum { TAB_GENERAL, TAB_PICTURE, TAB_CONTROLS, TAB_LOOK, TAB_ADVANCED, TAB_COUNT };
static const char *const k_tabs[TAB_COUNT] = {N_("General"), N_("Picture"), N_("Controls"), N_("Look"), N_("Advanced")};

typedef enum { ROW_SWITCH, ROW_LIST, ROW_PAGE } row_kind;

enum {
  S_CONNECTION, S_LANGUAGE, S_LOUD, S_STATS, S_WARNING, S_RECONNECT,
  S_DISPLAY, S_RESOLUTION, S_FPS, S_BITRATE, S_ON_LOSS, S_FILL,
  S_CONTROLLER, S_BUTTONS, S_DEAD_ZONE, S_TOUCH, S_REAR, S_CORNERS, S_MOTION, S_KEYBOARD,
  S_THEME, S_MENUS, S_TEXT, S_TWINKLE, S_SKY, S_SKY_WAY, S_FADES, S_SOUNDS, S_CIRCLE,
  S_AUDIO, S_PC_SOUND, S_REORDER, S_PACKET, S_AT_ONCE, S_REPAIR, S_REST, S_SIGNAL, S_DIRECT, S_TRY, S_SPEED, S_PC_SCREEN, S_PS,
  S_SPRINT, S_TAP, S_ACCEL, S_EDGES, S_AWAKE, S_LOG, S_VERSIONS
};

typedef struct {
  int id, tab;
  row_kind kind;
  const char *label;
  const char *about;
} setting;

static const setting k_settings[] = {
  {S_CONNECTION, TAB_GENERAL, ROW_LIST, N_("Connection"),
   N_("Where you play from. VitaMoon offers to change it when the PC only answers the other way.")},
  {S_LANGUAGE, TAB_GENERAL, ROW_LIST, N_("Language"), N_("The language of the menus and of what shows over the game.")},
  {S_STATS, TAB_GENERAL, ROW_LIST, N_("Statistics on screen"),
   N_("Shown over the game. They can also be changed from the in-game menu.")},
  {S_WARNING, TAB_GENERAL, ROW_LIST, N_("Connection warning"),
   N_("What shows over the game when the Wi-Fi weakens.")},
  {S_RECONNECT, TAB_GENERAL, ROW_SWITCH, N_("Automatic reconnection"),
   N_("When the connection drops, VitaMoon waits for it for a minute and goes back into the game by itself.")},
  {S_LOUD, TAB_GENERAL, ROW_LIST, N_("Louder sound"),
   N_("For a game too quiet on the speakers of the Vita. The loudest moments are held back, so that they do not crackle.")},

  {S_DISPLAY, TAB_PICTURE, ROW_LIST, N_("Display"),
   N_("How the pictures reach the screen. Smooth keeps one in reserve, which hides the hesitations of the Wi-Fi.")},
  {S_RESOLUTION, TAB_PICTURE, ROW_LIST, N_("Resolution"),
   N_("The size of the picture the PC sends. It changes at the next game.")},
  {S_FPS, TAB_PICTURE, ROW_LIST, N_("Pictures a second"),
   N_("Fewer pictures ask less of the Wi-Fi, but the movement is less smooth. It changes at the next game.")},
  {S_BITRATE, TAB_PICTURE, ROW_LIST, N_("Bitrate"),
   N_("How much the PC sends. More is sharper, if the Wi-Fi can follow. Home has its own; away, each Wi-Fi keeps the one you chose on it.")},
  {S_ON_LOSS, TAB_PICTURE, ROW_SWITCH, N_("Go on after a loss"),
   N_("When a picture is lost, the next ones show at once, damaged for a moment, instead of a stop. To try if the picture often freezes.")},
  {S_FILL, TAB_PICTURE, ROW_SWITCH, N_("Fill the screen"),
   N_("When the picture of the PC is not 16:9, shows its middle instead of black bars.")},

  {S_CONTROLLER, TAB_CONTROLS, ROW_LIST, N_("Controller"),
   N_("What the PC believes is plugged in: the games show its symbols. It changes at the next game.")},
  {S_BUTTONS, TAB_CONTROLS, ROW_PAGE, N_("Buttons"),
   N_("What each button of the Vita sends to the games. A game can have its own: triangle on its cover.")},
  {S_DEAD_ZONE, TAB_CONTROLS, ROW_LIST, N_("Dead zone of the sticks"),
   N_("What a stick does near its centre counts for nothing: for a stick that moves the game by itself.")},
  {S_TOUCH, TAB_CONTROLS, ROW_LIST, N_("Touch screen"), N_("What a finger on the screen does during the game.")},
  {S_REAR, TAB_CONTROLS, ROW_LIST, N_("Rear touch pad"),
   N_("The four buttons the Vita does not have. Its edges can be ignored: Advanced, Edges of the rear pad.")},
  {S_CORNERS, TAB_CONTROLS, ROW_PAGE, N_("Corner shortcuts"),
   N_("Touching a corner of the screen sends a key to the PC, or pauses the game.")},
  {S_MOTION, TAB_CONTROLS, ROW_SWITCH, N_("Motion sensors"),
   N_("Sends the movements of the Vita to the games that use them. Their sensitivity is set in each game.")},
  {S_KEYBOARD, TAB_CONTROLS, ROW_LIST, N_("Keyboard"),
   N_("The Text layout suits everything you write. The others are for the games that read the keys themselves.")},

  {S_THEME, TAB_LOOK, ROW_LIST, N_("Theme"), N_("The colours and the sky of the menus. The game is not changed.")},
  {S_MENUS, TAB_LOOK, ROW_LIST, N_("Layout"),
   N_("How the menus are arranged. It changes at once. Your settings and your games stay as they are.")},
  {S_TEXT, TAB_LOOK, ROW_LIST, N_("Text size"),
   N_("The size of all the texts, in the menus and over the game.")},
  {S_TWINKLE, TAB_LOOK, ROW_SWITCH, N_("Twinkling stars"), N_("The stars of the menus shine in turn.")},
  {S_SKY, TAB_LOOK, ROW_LIST, N_("Moving sky"), N_("The stars turn around the moon, in the menus only.")},
  {S_SKY_WAY, TAB_LOOK, ROW_LIST, N_("Direction of the sky"), N_("Which way the stars turn.")},
  {S_FADES, TAB_LOOK, ROW_SWITCH, N_("Transitions"),
   N_("The sections fade into each other and the frame of the selection glides. Off: everything changes at once.")},
  {S_SOUNDS, TAB_LOOK, ROW_SWITCH, N_("Menu sounds"),
   N_("A soft sound when you move, open or go back. Never during a game.")},
  {S_CIRCLE, TAB_LOOK, ROW_SWITCH, N_("Confirm with circle"),
   N_("Circle confirms and cross goes back, as on Japanese consoles. In the menus only.")},

  {S_AUDIO, TAB_ADVANCED, ROW_SWITCH, N_("Low-latency sound"),
   N_("Sound in small blocks, with a reserve that follows the Wi-Fi. Turn it off if the sound crackles.")},
  {S_PC_SOUND, TAB_ADVANCED, ROW_SWITCH, N_("Sound on the PC too"), N_("The PC keeps playing the sound it sends to the Vita.")},
  {S_REORDER, TAB_ADVANCED, ROW_LIST, N_("Wait for late packets"),
   N_("The Wi-Fi delivers some packets out of order. Waiting for them avoids frozen pictures.")},
  {S_PACKET, TAB_ADVANCED, ROW_LIST, N_("Size of the packets"),
   N_("1024 lost the fewest packets on a Vita. Larger ones: fewer packets for each picture.")},
  {S_AT_ONCE, TAB_ADVANCED, ROW_SWITCH, N_("Pictures at once"),
   N_("Without waiting for the screen: 8 ms sooner on average, but a picture can show cut in two.")},
  {S_REPAIR, TAB_ADVANCED, ROW_SWITCH, N_("Quick repair"),
   N_("After a loss, the PC repairs the picture without sending a full one, if its encoder can (NVIDIA).")},
  {S_REST, TAB_ADVANCED, ROW_SWITCH, N_("Tasks at rest"),
   N_("The tasks of the stream sleep until there is something to do: less work for the processor. Turn it off if a game freezes.")},
  {S_SIGNAL, TAB_ADVANCED, ROW_SWITCH, N_("Decoder's signal"),
   N_("On trial. The decoder says when a picture is ready instead of being asked every half millisecond: about 0.6 ms sooner. If the Vita refuses it, the game goes on without.")},
  {S_DIRECT, TAB_ADVANCED, ROW_SWITCH, N_("Direct display"),
   N_("On trial. The pictures go to the screen without the graphics chip: about 5 ms sooner. Not while something is written over the game. Turn it off if a picture shows cut in two.")},
  {S_TRY, TAB_ADVANCED, ROW_LIST, N_("Test an option"),
   N_("At the next game: 3 minutes without it, 3 with it, 3 without. VitaMoon measures the delay and the smoothness, and says which is better when you leave the game.")},
  {S_SPEED, TAB_ADVANCED, ROW_SWITCH, N_("Full speed"),
   N_("Processor at 444 MHz during the game. It drains the battery faster, and the tests found no difference to be felt.")},
  {S_PC_SCREEN, TAB_ADVANCED, ROW_SWITCH, N_("Adapt the PC's screen"),
   N_("Lets Sunshine set the PC's screen to the size of the stream (its Display device options).")},
  {S_PS, TAB_ADVANCED, ROW_SWITCH, N_("PS button to the PC"),
   N_("One press goes to the PC, for Steam's menu for example. Two quick ones: the home screen of the Vita.")},
  {S_SPRINT, TAB_ADVANCED, ROW_LIST, N_("Double tap to sprint"),
   N_("Pushing the left stick twice in a row holds the sprint button. The longest time between the two.")},
  {S_TAP, TAB_ADVANCED, ROW_LIST, N_("Tap to click"),
   N_("Touch pad: the longest touch that still clicks. Shorter: fewer clicks by accident.")},
  {S_ACCEL, TAB_ADVANCED, ROW_LIST, N_("Pointer acceleration"),
   N_("Touch pad: how much further the pointer goes when the finger is quick.")},
  {S_EDGES, TAB_ADVANCED, ROW_PAGE, N_("Edges of the rear pad"),
   N_("The part of the rear pad that is ignored, against accidental presses.")},
  {S_AWAKE, TAB_ADVANCED, ROW_SWITCH, N_("Keep the Vita awake"),
   N_("The screen does not dim and the Vita does not go to sleep during a game.")},
  {S_LOG, TAB_ADVANCED, ROW_SWITCH, N_("Detailed log"),
   N_("Writes everything in the logs folder, to report a problem. Leave it off otherwise.")},
  {S_VERSIONS, TAB_ADVANCED, ROW_LIST, N_("New versions"),
   N_("Which ones are told, and offered in Help, About. GitHub is asked once a day; nothing is sent.")},
};
#define SETTING_COUNT ((int)(sizeof(k_settings) / sizeof(k_settings[0])))

/* ---------------- displays ---------------- */

static const struct {
  int mode;
  const char *name, *desc;
} k_displays[] = {
  {DISPLAY_MODE_SMOOTH, N_("Smooth"), N_("The most regular movement")},
  {DISPLAY_MODE_LOW_LATENCY, N_("Lowest latency"), N_("5 to 13 ms sooner, less smooth")},
};
#define DISPLAY_COUNT ((int)(sizeof(k_displays) / sizeof(k_displays[0])))

const char *settings_display_name(int mode) {
  for (int i = 0; i < DISPLAY_COUNT; i++)
    if (k_displays[i].mode == mode)
      return tr(k_displays[i].name);
  return tr(k_displays[0].name);
}

int settings_display_choices(kit_choice *out, int *modes) {
  for (int i = 0; i < DISPLAY_COUNT; i++) {
    out[i] = (kit_choice){tr(k_displays[i].name), tr(k_displays[i].desc), i == 0};
    modes[i] = k_displays[i].mode;
  }
  return DISPLAY_COUNT;
}

/* ---------------- the sizes the decoder accepts ---------------- */

static const struct {
  int w, h;
  const char *desc;
} k_sizes[] = {
  {960, 544, N_("The Vita's own: the sharpest")},
  {960, 540, N_("The same, for a 16:9 PC screen")},
  {1024, 576, N_("Reduced by the Vita")},
  {1152, 648, N_("Reduced by the Vita")},
  {1280, 540, N_("For a 21:9 screen on the PC")},
  {1280, 720, N_("Reduced by the Vita, more work for it")},
  {1366, 768, N_("Reduced by the Vita, more work for it")},
  {1600, 900, N_("Reduced by the Vita, much more work")},
  {1920, 1080, N_("Reduced by the Vita, much more work")},
};
#define SIZE_COUNT ((int)(sizeof(k_sizes) / sizeof(k_sizes[0])))
static bool size_ok[SIZE_COUNT];
static bool probed = false;
static SceUID probe_thread = -1;

/* One start and stop of the decoder per size: long enough to be felt, so it
 * runs in the background from the start-up. */
static void probe(void) {
  if (probed || vitavideo_initialized())
    return;
  SceUInt64 began = sceKernelGetProcessTimeWide();
  int count = 0;
  for (int i = 0; i < SIZE_COUNT; i++) {
    SceVideodecQueryInitInfoHwAvcdec info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    info.horizontal = VITA_DECODER_RESOLUTION(k_sizes[i].w);
    info.vertical = VITA_DECODER_RESOLUTION(k_sizes[i].h);
    info.numOfRefFrames = 5;
    info.numOfStreams = 1;
    size_ok[i] = sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC, &info) >= 0;
    sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
    count += size_ok[i];
  }
  probed = true;
  LOGI("settings", "decoder sizes probed in %u ms: %d of %d accepted",
       (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000), count, SIZE_COUNT);
}

static int probe_main(SceSize size, void *arg) {
  (void)size;
  (void)arg;
  probe();
  return 0;
}

void settings_probe_start(void) {
  if (probe_thread >= 0 || probed)
    return;
  /* below the menus' priority: the start-up screen keeps moving */
  probe_thread = sceKernelCreateThread("decoder_probe", probe_main, 191, 0x8000, 0, 0, NULL);
  if (probe_thread >= 0 && sceKernelStartThread(probe_thread, 0, NULL) < 0) {
    sceKernelDeleteThread(probe_thread);
    probe_thread = -1;
  }
  if (probe_thread < 0)
    LOGW("settings", "decoder probe not started: done when it is needed");
}

void settings_probe_wait(void) {
  if (probe_thread >= 0) {
    sceKernelWaitThreadEnd(probe_thread, NULL, NULL);
    sceKernelDeleteThread(probe_thread);
    probe_thread = -1;
  }
  probe();   /* nothing if it is done */
}

/* ---------------- the switches ---------------- */

/* Where a switch is kept; NULL: it needs more than a change of value. */
static bool *switch_of(int id) {
  switch (id) {
    case S_RECONNECT: return &config.auto_reconnect;
    case S_ON_LOSS: return &config.continue_on_loss;
    case S_FILL: return &config.center_region_only;
    case S_MOTION: return &config.enable_motion_controls;
    case S_FADES: return &config.transitions;
    case S_SOUNDS: return &config.menu_sounds;
    case S_TWINKLE: return &config.twinkle_stars;
    case S_CIRCLE: return &config.jp_layout;
    case S_AUDIO: return &config.low_latency_audio;
    case S_PC_SOUND: return &config.localaudio;
    case S_AT_ONCE: return &config.test_immediate_flip;
    case S_REPAIR: return &config.enable_ref_frame_invalidation;
    case S_REST: return &config.kernel_waits;
    case S_SIGNAL: return &config.decoder_signal;
    case S_DIRECT: return &config.direct_display;
    case S_SPEED: return &config.boost_clocks;
    case S_PC_SCREEN: return &config.sops;
    case S_PS: return &config.enable_psbutton_capture;
    case S_AWAKE: return &config.disable_powersave;
    case S_LOG: return &config.save_debug_log;
    default: return NULL;
  }
}

static bool is_on(int id) {
  const bool *b = switch_of(id);
  return b && *b;
}

static void flip(int id) {
  bool *b = switch_of(id);
  if (b)
    *b = !*b;
  switch (id) {
    case S_CIRCLE: update_layout(); break;
    case S_LOG:
      log_set_detailed(config.save_debug_log);
      LOGI("app", "detailed log %s", config.save_debug_log ? "on" : "off");
      break;
    default: break;
  }
}

/* ---------------- the lists of values ---------------- */

#define VALUES_MAX 14
typedef struct {
  int count, current;                 /* current: -1 when it is none of them */
  kit_choice choice[VALUES_MAX];
  int value[VALUES_MAX];
  char text[VALUES_MAX][64], note[VALUES_MAX][64];
} values;

static void add(values *v, int value, const char *label, const char *desc, bool recommended, int now) {
  if (v->count == VALUES_MAX)
    return;
  if (value == now)
    v->current = v->count;
  v->value[v->count] = value;
  v->choice[v->count++] = (kit_choice){label, desc, recommended};
}

#define OTHER -1000   /* a value typed by hand */

static void values_of(int id, values *v) {
  memset(v, 0, sizeof(*v));
  v->current = -1;
  switch (id) {
    case S_CONNECTION:
      add(v, 0, tr("At home"), tr("On the same network as the PC"), false, config.away);
      add(v, 1, tr("Away"), tr("By Internet, lower bitrate"), false, config.away);
      break;
    case S_LOUD: {
      static const int k_levels[] = {100, 125, 150};
      for (int i = 0; i < 3; i++) {
        snprintf(v->text[i], sizeof(v->text[0]), "%d %%", k_levels[i]);
        add(v, k_levels[i], i ? v->text[i] : tr("Off"), i ? NULL : tr("As the PC sends it"), false, config.sound_level);
      }
      break;
    }
    case S_TRY:
      for (int i = 0; i < TRY_COUNT; i++)
        add(v, i, option_test_name(i), NULL, false, option_test_asked());
      break;
    case S_DEAD_ZONE:
      for (int i = 0; i <= STICK_DEAD_ZONE_MAX / 5; i++) {
        snprintf(v->text[i], sizeof(v->text[0]), "%d %%", i * 5);
        add(v, i * 5, i ? v->text[i] : tr("Off"), NULL, i == 0, config.stick_dead_zone);
      }
      break;
    case S_LANGUAGE:
      for (int i = 0; i < LANG_COUNT; i++)
        add(v, i, i18n_language_name(i), NULL, false, i18n_language());
      break;
    case S_STATS:
      add(v, STATS_NONE, tr("Off"), tr("Nothing over the game"), false, config.stats_level);
      add(v, STATS_LIGHT, tr("Light"), tr("Pictures a second, delay, bitrate"), false, config.stats_level);
      add(v, STATS_FULL, tr("Full"), tr("Also the network and the losses"), false, config.stats_level);
      break;
    case S_WARNING:
      add(v, NET_INDICATOR_PILL, tr("Message"), tr("A few words at the top of the screen"), true, config.net_indicator);
      add(v, NET_INDICATOR_LINE, tr("Line"), tr("A thin line in colour"), false, config.net_indicator);
      add(v, NET_INDICATOR_OFF, tr("Off"), tr("Nothing over the game"), false, config.net_indicator);
      break;
    case S_DISPLAY:
      v->count = settings_display_choices(v->choice, v->value);
      for (int i = 0; i < v->count; i++)
        if (v->value[i] == config.display_mode)
          v->current = i;
      break;
    case S_RESOLUTION:
      for (int i = 0; i < SIZE_COUNT; i++) {
        if (!size_ok[i])
          continue;
        snprintf(v->text[v->count], sizeof(v->text[0]), "%d x %d", k_sizes[i].w, k_sizes[i].h);
        add(v, i, v->text[v->count], tr(k_sizes[i].desc), i == 0,
            k_sizes[i].w == config.stream.width && k_sizes[i].h == config.stream.height ? i : -1);
      }
      break;
    case S_FPS: {
      static const int k_rates[] = {60, 50, 40, 30, 24};
      for (int i = 0; i < 5; i++) {
        snprintf(v->text[i], sizeof(v->text[0]), "%d", k_rates[i]);
        add(v, k_rates[i], v->text[i], NULL, i == 0, config.stream.fps);
      }
      break;
    }
    case S_BITRATE: {
      static const int k_rates[] = {3000, 4000, 5000, 6000, 8000, 10000, 12000, 15000, 20000};
      bool automatic = config.away ? config.away_auto_bitrate : config.auto_bitrate;
      int now = config_stream_bitrate(&config);
      int suits = config.away ? config_away_auto_bitrate(config.stream.width, config.stream.height, config.stream.fps)
                              : config_auto_bitrate(config.stream.width, config.stream.height, config.stream.fps);
      char rate[32];
      say_bitrate(suits, rate, sizeof(rate));
      snprintf(v->text[0], sizeof(v->text[0]), tr("Automatic \xC2\xB7 %s"), rate);
      add(v, 0, v->text[0], NULL, true, automatic ? 0 : -1);
      for (int i = 0; i < 9; i++) {
        say_bitrate(k_rates[i], v->text[i + 1], sizeof(v->text[0]));
        add(v, k_rates[i], v->text[i + 1], NULL, false, automatic ? -1 : now);
      }
      if (!automatic && v->current < 0) {
        say_bitrate(now, rate, sizeof(rate));
        snprintf(v->text[10], sizeof(v->text[0]), tr("Other \xC2\xB7 %s"), rate);
        add(v, OTHER, v->text[10], NULL, false, OTHER);
      } else {
        add(v, OTHER, tr("Other..."), NULL, false, 0);
      }
      break;
    }
    case S_CONTROLLER:
      add(v, 2, "PlayStation", tr("With the touch pad and the motion sensors"), true, config.controller_type);
      add(v, 1, "Xbox", tr("For the games that only know this one"), false, config.controller_type);
      break;
    case S_TOUCH:
      add(v, 0, tr("Touch pad"), tr("Slide to move the pointer, tap to click"), true, config.touchscreen_mode);
      add(v, 1, tr("PlayStation touch pad"), tr("The one of the PlayStation controller"), false, config.touchscreen_mode);
      add(v, 2, tr("Direct"), tr("The pointer goes where you touch"), false, config.touchscreen_mode);
      add(v, 3, tr("Pen tablet"), tr("For drawing (Sunshine only)"), false, config.touchscreen_mode);
      break;
    case S_REAR:
      add(v, 1, "L2 R2 L3 R3", tr("L2 and R2 at the top, L3 and R3 below"), true, config.rear_touch);
      add(v, 0, tr("Off"), tr("The back of the Vita is ignored"), false, config.rear_touch);
      break;
    case S_KEYBOARD:
      add(v, 3, tr("Text"), tr("What you type arrives as it is"), true, config.keyboard_layout);
      add(v, 0, tr("English (US)"), tr("Keys, for the games that read them"), false, config.keyboard_layout);
      add(v, 1, tr("Spanish (Spain)"), tr("Keys, for the games that read them"), false, config.keyboard_layout);
      add(v, 2, tr("Spanish (Latin America)"), tr("Keys, for the games that read them"), false, config.keyboard_layout);
      break;
    case S_THEME: {
      static const struct { int theme; const char *desc; } k_themes[] = {
        {THEME_ECLIPSE, N_("Black and gold")}, {THEME_NIGHT, N_("Deep blue")}, {THEME_DAWN, N_("Copper red")},
        {THEME_AURORA, N_("Green lights")}, {THEME_TWILIGHT, N_("Violet")}};
      for (int i = 0; i < 5; i++)
        add(v, k_themes[i].theme, tr(theme_name(k_themes[i].theme)), tr(k_themes[i].desc), false, config.theme);
      break;
    }
    case S_MENUS:
      add(v, MENU_CLASSIC, tr("Classic"), tr("The menu on the left"), false, config.menu_layout);
      add(v, MENU_PLAIN, tr("Plain"), tr("Tabs at the top, with L and R"), false, config.menu_layout);
      break;
    case S_TEXT:
      add(v, 0, tr("Normal"), tr("More on the screen at once"), false, config.large_text);
      add(v, 1, tr("Large"), tr("All the texts, menus and game"), false, config.large_text);
      break;
    case S_SKY: {
      static const char *const k_names[SKY_SPEED_COUNT] = {N_("Still"), N_("Very slow"), N_("Slow"), N_("Medium"), N_("Fast")};
      for (int i = 0; i < SKY_SPEED_COUNT; i++) {
        if (i == SKY_STILL)
          snprintf(v->note[i], sizeof(v->note[0]), "%s", tr("The stars stay in place"));
        else
          snprintf(v->note[i], sizeof(v->note[0]), tr("One turn in %u min"), (unsigned)(k_orbit_turn_s[i] / 60));
        add(v, i, tr(k_names[i]), v->note[i], false, config.sky_speed);
      }
      break;
    }
    case S_SKY_WAY:
      add(v, 0, tr("Clockwise"), NULL, false, config.sky_anticlockwise);
      add(v, 1, tr("Anticlockwise"), NULL, false, config.sky_anticlockwise);
      break;
    case S_REORDER: {
      static const int k_waits[] = {0, 10, 20, 30};
      for (int i = 0; i < 4; i++) {
        if (k_waits[i])
          snprintf(v->text[i], sizeof(v->text[0]), "%d ms", k_waits[i]);
        else
          snprintf(v->text[i], sizeof(v->text[0]), "%s", tr("No"));
        add(v, k_waits[i], v->text[i], NULL, k_waits[i] == 20, config.video_reorder_wait_ms);
      }
      break;
    }
    case S_PACKET: {
      static const int k_packets[] = {1024, 1200, 1392};
      for (int i = 0; i < 3; i++) {
        snprintf(v->text[i], sizeof(v->text[0]), tr("%d bytes"), k_packets[i]);
        add(v, k_packets[i], v->text[i], NULL, i == 0, config.stream.packetSize);
      }
      break;
    }
    case S_SPRINT: {
      static const int k_times[] = {150, 200, 250, 300, 400, 500};
      int now = config.enable_double_tap_sprint ? (int)config.double_tap_sprint_step_time : 0;
      add(v, 0, tr("No"), NULL, false, now);
      for (int i = 0; i < 6; i++) {
        snprintf(v->text[i + 1], sizeof(v->text[0]), "%d ms", k_times[i]);
        add(v, k_times[i], v->text[i + 1], NULL, false, now);
      }
      break;
    }
    case S_TAP:
      for (int ms = TAP_TIME_MIN, i = 0; ms <= TAP_TIME_MAX; ms += TAP_TIME_STEP, i++) {
        snprintf(v->text[i], sizeof(v->text[0]), "%d ms", ms);
        add(v, ms, v->text[i], NULL, ms == TAP_TIME_DEFAULT, config.tap_time_ms);
      }
      break;
    case S_VERSIONS: {
      int now = !config.check_versions ? 0 : config.check_betas ? 2 : 1;
      add(v, 1, tr("Final versions"), tr("Those that were tried first"), true, now);
      add(v, 2, tr("Betas too"), tr("To try what comes, and report it"), false, now);
      add(v, 0, tr("None"), tr("GitHub is not asked"), false, now);
      break;
    }
    case S_ACCEL:
      add(v, 0, tr("Off"), NULL, false, config.mouse_acceleration);
      add(v, 75, tr("Low"), NULL, false, config.mouse_acceleration);
      add(v, 150, tr("Medium"), NULL, true, config.mouse_acceleration);
      add(v, 225, tr("High"), NULL, false, config.mouse_acceleration);
      add(v, 300, tr("Very high"), NULL, false, config.mouse_acceleration);
      break;
    default: break;
  }
}

/* A bitrate typed in kbps. */
static bool type_bitrate(int *kbps) {
  char typed[IME_TEXT_SIZE] = "";
  if (ime_dialog_number(typed, tr("Bitrate in kbps (for example 7000)"), "") != 0)
    return false;
  int value = atoi(typed);
  if (value < 500 || value > 50000) {   /* what the settings file keeps (config_sanitize) */
    kit_error(tr("This bitrate cannot be used"), "%s", tr("Type a number from 500 to 50000."));
    return false;
  }
  *kbps = value;
  return true;
}

static const char *direct_needs(void);

static void set_value(int id, int value) {
  switch (id) {
    case S_CONNECTION: pcs_set_away(value != 0); break;
    case S_LANGUAGE:
      config.language = value;
      i18n_set_language(value);
      break;
    case S_LOUD: config.sound_level = value; break;
    case S_DEAD_ZONE: config.stick_dead_zone = value; break;
    case S_TRY:
      if (value == TRY_DIRECT && direct_needs()) {
        kit_toast("%s", direct_needs());
        break;
      }
      option_test_ask((tried_option)value);
      if (value)
        kit_toast("%s", tr("The test starts with the next game."));
      break;
    case S_STATS: config.stats_level = value; break;
    case S_WARNING: config.net_indicator = value; break;
    case S_DISPLAY: config.display_mode = value; break;
    case S_RESOLUTION:
      config.stream.width = k_sizes[value].w;
      config.stream.height = k_sizes[value].h;
      config_apply_auto_bitrate(&config);
      break;
    case S_FPS:
      config.stream.fps = value;
      config_apply_auto_bitrate(&config);
      break;
    case S_BITRATE: {
      int *kbps = config.away ? &config.away_bitrate : &config.stream.bitrate;
      bool *automatic = config.away ? &config.away_auto_bitrate : &config.auto_bitrate;
      if (value == OTHER && !type_bitrate(&value))
        return;
      *automatic = value == 0;
      if (*automatic)
        config_apply_auto_bitrate(&config);
      else
        *kbps = value;
      if (config.away)
        wifi_rate_keep();
      break;
    }
    case S_CONTROLLER: config.controller_type = value; break;
    case S_TOUCH:
      config.touchscreen_mode = value;
      touchabsolute_enable(value == 2);
      break;
    case S_REAR: config.rear_touch = value != 0; break;
    case S_KEYBOARD:
      config.keyboard_layout = value;
      keyboardsystem_set_layout((KeyboardLayout)value);
      break;
    case S_THEME:
      config.theme = value;
      theme_select(value);
      break;
    case S_MENUS: config.menu_layout = value; break;
    case S_TEXT:
      config.large_text = value != 0;
      theme_text_size_changed();
      break;
    case S_SKY:
      config.sky_speed = value;
      theme_select(config.theme);   /* still: the picture with its stars; moving: without */
      break;
    case S_SKY_WAY: config.sky_anticlockwise = value != 0; break;
    case S_REORDER: config.video_reorder_wait_ms = value; break;
    case S_PACKET: config.stream.packetSize = value; break;
    case S_SPRINT:
      config.enable_double_tap_sprint = value != 0;
      if (value)
        config.double_tap_sprint_step_time = (uint32_t)value;
      break;
    case S_TAP: config.tap_time_ms = value; break;
    case S_ACCEL: config.mouse_acceleration = value; break;
    case S_VERSIONS:
      config.check_versions = value != 0;
      config.check_betas = value == 2;
      break;
    default: break;
  }
}

/* ---------------- what each row says ---------------- */

/* What the direct display misses, NULL when it can work. */
static const char *direct_needs(void) {
  return config.display_mode == DISPLAY_MODE_SMOOTH && config.stream.width == 960 && config.stream.height == 544 &&
         config.stats_level == STATS_NONE ? NULL : tr("It needs the Smooth display, 960 x 544, and no statistics on the screen.");
}

/* Why a row cannot be changed now, NULL when it can. */
static const char *blocked(int id) {
  switch (id) {
    case S_RESOLUTION: return play_paused() ? tr("It cannot change while a game is paused.") : NULL;
    case S_SKY_WAY: return config.sky_speed == SKY_STILL ? tr("The sky is still: choose a speed first.") : NULL;
    case S_DIRECT: return config.direct_display ? NULL : direct_needs();
    case S_AT_ONCE:
      return config.display_mode == DISPLAY_MODE_LOW_LATENCY ? NULL : tr("Only for the Lowest latency display.");
    case S_TAP:
    case S_ACCEL: return config.touchscreen_mode == 0 ? NULL : tr("Only when the touch screen is a touch pad.");
    case S_EDGES: return config.rear_touch ? NULL : tr("The rear touch pad is off.");
    default: return NULL;
  }
}

/* The value of a list or a page, in a few words. */
static void value_text(int id, char *out, size_t n) {
  if (id == S_CORNERS) {
    snprintf(out, n, "%s", config.enable_front_touchzones ? tr("On") : tr("Off"));
    return;
  }
  if (id == S_BUTTONS) {
    snprintf(out, n, "%s", buttons_all_name());
    return;
  }
  if (id == S_EDGES) {
    const struct touchscreen_deadzone *d = &config.back_deadzone;
    snprintf(out, n, "%s", d->top || d->left || d->right || d->bottom ? tr("Some") : tr("None"));
    return;
  }
  static values v;   /* the menus' thread only */
  values_of(id, &v);
  if (id == S_RESOLUTION)
    snprintf(out, n, "%d x %d", config.stream.width, config.stream.height);
  else if (v.current >= 0)
    snprintf(out, n, "%s", v.choice[v.current].label);
  else
    snprintf(out, n, "%s", tr("Custom"));
}

/* What the tests recommend for a switch: -1 when they have no say. */
static int recommended_switch(int id) {
  switch (id) {
    case S_RECONNECT:
    case S_AUDIO: return 1;
    case S_AT_ONCE:
    case S_SPEED: return 0;
    default: return -1;
  }
}

/* ---------------- two pages with a drawing ---------------- */

/* The corner shortcuts and the edges of the rear pad: rows on the left, the
 * screen (or the pad) drawn to scale on the right. */
typedef enum { PAGE_TABS, PAGE_CORNERS, PAGE_EDGES } page_kind;
static page_kind shown_page = PAGE_TABS;

static kit_list list = {.row_h = K_TIGHT_H, .step = K_TIGHT_STEP, .page = true, .y = K_TOP_UNDER, .h = K_TIGHT_LIST};
static kit_list page_list = {.row_h = K_TIGHT_H, .step = K_TIGHT_STEP, .page = true, .y = K_TOP_UNDER, .h = K_TIGHT_LIST};

#define DRAW_W 292
#define DRAW_H (DRAW_W * HEIGHT / WIDTH)
#define SCALE  (DRAW_W / (float)WIDTH)

/* What a corner can do. */
static const struct {
  unsigned int code;
  const char *name;
} k_actions[] = {
  {0, N_("Nothing")},
  {INPUT_SPECIAL_KEY_PAUSE | INPUT_TYPE_SPECIAL, N_("Pause the game")},
  {INPUT_SPECIAL_KEY_KEYBOARD | INPUT_TYPE_SPECIAL, N_("Open the keyboard")},
  {SPECIAL_FLAG | INPUT_TYPE_GAMEPAD, N_("Home button")},
  {LB_FLAG | INPUT_TYPE_GAMEPAD, "L1"},
  {RB_FLAG | INPUT_TYPE_GAMEPAD, "R1"},
  {LEFT_TRIGGER | INPUT_TYPE_ANALOG, "L2"},
  {RIGHT_TRIGGER | INPUT_TYPE_ANALOG, "R2"},
  {LS_CLK_FLAG | INPUT_TYPE_GAMEPAD, "L3"},
  {RS_CLK_FLAG | INPUT_TYPE_GAMEPAD, "R3"},
  {BUTTON_LEFT | INPUT_TYPE_MOUSE, N_("Left click")},
  {BUTTON_RIGHT | INPUT_TYPE_MOUSE, N_("Right click")},
  {BUTTON_MIDDLE | INPUT_TYPE_MOUSE, N_("Middle click")},
  {27, N_("Escape key")},
  {9, N_("Tab key")},
  {73, N_("I key")},
  {77, N_("M key")},
  {112, "F1"}, {113, "F2"}, {114, "F3"}, {115, "F4"}, {116, "F5"}, {117, "F6"},
  {118, "F7"}, {119, "F8"}, {120, "F9"}, {121, "F10"}, {122, "F11"}, {123, "F12"},
};
#define ACTION_COUNT ((int)(sizeof(k_actions) / sizeof(k_actions[0])))

static const char *action_name(unsigned int code, char *buf, size_t n) {
  for (int i = 0; i < ACTION_COUNT; i++)
    if (k_actions[i].code == code)
      return tr(k_actions[i].name);
  snprintf(buf, n, tr("Key %u"), code);
  return buf;
}

enum { C_ON, C_NW, C_NE, C_SW, C_SE, C_SIZE, C_OFFSET, C_COUNT };

static unsigned int *corner_code(int row) {
  switch (row) {
    case C_NW: return &config.special_keys.nw;
    case C_NE: return &config.special_keys.ne;
    case C_SW: return &config.special_keys.sw;
    default: return &config.special_keys.se;
  }
}

static void pick_corner(int row, const char *title) {
  kit_choice choices[ACTION_COUNT + 1];
  unsigned int *code = corner_code(row);
  int current = -1;
  for (int i = 0; i < ACTION_COUNT; i++) {
    choices[i] = (kit_choice){tr(k_actions[i].name), NULL, false};
    if (k_actions[i].code == *code)
      current = i;
  }
  choices[ACTION_COUNT] = (kit_choice){tr("Another key..."), NULL, false};
  if (current < 0)
    current = ACTION_COUNT;
  int chosen = kit_pick(title, tr("What this corner does"), choices, ACTION_COUNT + 1, current);
  if (chosen >= 0 && chosen < ACTION_COUNT) {
    *code = k_actions[chosen].code;
  } else if (chosen == ACTION_COUNT) {
    char typed[IME_TEXT_SIZE] = "";
    if (ime_dialog_number(typed, tr("Number of the key (Windows virtual-key code)"), "") == 0 && atoi(typed) > 0 &&
        atoi(typed) < 256)
      *code = (unsigned)atoi(typed);
  }
}

/* A length on the screen, in pixels. */
static void pick_pixels(const char *title, const char *sub, int *value, const int *sizes, int count) {
  kit_choice choices[10];
  char names[10][24];
  int current = -1;
  for (int i = 0; i < count; i++) {
    if (sizes[i])
      snprintf(names[i], sizeof(names[i]), "%d px", sizes[i]);
    else
      snprintf(names[i], sizeof(names[i]), "%s", tr("None"));
    choices[i] = (kit_choice){names[i], NULL, false};
    if (sizes[i] == *value)
      current = i;
  }
  int chosen = kit_pick(title, sub, choices, count, current);
  if (chosen >= 0)
    *value = sizes[chosen];
}

static int *edge(int row) {
  switch (row) {
    case 0: return &config.back_deadzone.top;
    case 1: return &config.back_deadzone.bottom;
    case 2: return &config.back_deadzone.left;
    default: return &config.back_deadzone.right;
  }
}

static const char *page_row(int row, char *value, size_t n) {
  value[0] = 0;
  if (shown_page == PAGE_EDGES) {
    int px = *edge(row);
    if (px)
      snprintf(value, n, "%d px", px);
    else
      snprintf(value, n, "%s", tr("None"));
    return row == 0 ? tr("Top") : row == 1 ? tr("Bottom") : row == 2 ? tr("Left") : tr("Right");
  }
  char buf[48];
  switch (row) {
    case C_ON: return tr("Use the corners");
    case C_SIZE: snprintf(value, n, "%d px", config.special_keys.size); return tr("Size");
    case C_OFFSET:
      if (config.special_keys.offset)
        snprintf(value, n, "%d px", config.special_keys.offset);
      else
        snprintf(value, n, "%s", tr("None"));
      return tr("Gap from the edge");
    default:
      snprintf(value, n, "%s", action_name(*corner_code(row), buf, sizeof(buf)));
      return row == C_NW ? tr("Top left") : row == C_NE ? tr("Top right") : row == C_SW ? tr("Bottom left") : tr("Bottom right");
  }
}

static void page_open(page_kind page) {
  shown_page = page;
  page_list.count = page == PAGE_CORNERS ? C_COUNT : 4;
  page_list.at = 0;
  page_list.placed = false;
  if (page == PAGE_EDGES)
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
}

static void page_choose(void) {
  int row = page_list.at;
  char value[64];
  const char *name = page_row(row, value, sizeof(value));
  if (shown_page == PAGE_EDGES) {
    static const int k_edges[] = {0, 30, 60, 90, 120, 150, 180, 210};
    /* the two sides together always leave a part that works */
    pick_pixels(name, tr("Edges of the rear pad"), edge(row), k_edges, 8);
  } else if (row == C_ON) {
    config.enable_front_touchzones = !config.enable_front_touchzones;
  } else if (row == C_SIZE) {
    static const int k_sides[] = {60, 90, 120, 150, 180, 210, 240};
    pick_pixels(name, tr("Corner shortcuts"), &config.special_keys.size, k_sides, 7);
  } else if (row == C_OFFSET) {
    static const int k_gaps[] = {0, 15, 30, 45, 60, 90, 120};
    pick_pixels(name, tr("Corner shortcuts"), &config.special_keys.offset, k_gaps, 7);
  } else {
    pick_corner(row, name);
  }
  config_save(config_path, &config);
}

static void draw_corners(float ox, float oy) {
  const float size = config.special_keys.size * SCALE, gap = config.special_keys.offset * SCALE;
  for (int i = 0; i < 4; i++) {
    int row = C_NW + i;
    float x = i % 2 == 0 ? ox + gap : ox + DRAW_W - gap - size, y = i < 2 ? oy + gap : oy + DRAW_H - gap - size;
    bool here = page_list.at == row;
    theme_rounded_rect(x, y, size, size, 5, theme_alpha(TH_ACCENT, here ? 200 : *corner_code(row) ? 90 : 26));
    theme_rounded_outline(x, y, size, size, 5, TH_ACCENT);
  }
}

static void draw_edges(float ox, float oy) {
  const struct touchscreen_deadzone *d = &config.back_deadzone;
  float x = ox + d->left * SCALE, y = oy + d->top * SCALE;
  float w = (WIDTH - d->left - d->right) * SCALE, h = (HEIGHT - d->top - d->bottom) * SCALE;
  theme_rect(x, y, w, h, theme_alpha(TH_ACCENT, 60));
  theme_rect(x + w / 2, y, 1, h, RGBA8(255, 255, 255, 90));
  theme_rect(x, y + h / 2, w, 1, RGBA8(255, 255, 255, 90));
  static const char *const k_buttons[4] = {"L2", "R2", "L3", "R3"};
  for (int i = 0; i < 4; i++)
    theme_text_center(x + w * (i % 2 ? 0.75f : 0.25f), y + h * (i < 2 ? 0.25f : 0.75f) + 5, TH_TEXT, TS_SMALL, k_buttons[i]);
  SceTouchData touch;
  memset(&touch, 0, sizeof(touch));
  sceTouchPeek(SCE_TOUCH_PORT_BACK, &touch, 1);
  for (int i = 0; i < (int)touch.reportNum && i < SCE_TOUCH_MAX_REPORT; i++) {
    float tx = touch.report[i].x / 1920.0f * WIDTH, ty = touch.report[i].y / 1088.0f * HEIGHT;
    bool counts = tx >= d->left && tx <= WIDTH - d->right && ty >= d->top && ty <= HEIGHT - d->bottom;
    theme_circle(ox + tx * SCALE, oy + ty * SCALE, 7, counts ? TH_TEXT : TH_ERR);
  }
}

static void draw_page(bool on) {
  bool corners = shown_page == PAGE_CORNERS;
  kit_title(corners ? tr("Corner shortcuts") : tr("Edges of the rear pad"));
  kit_list_begin(&page_list);
  for (int i = 0; i < page_list.count; i++) {
    if (!kit_list_seen(&page_list, i))
      continue;
    char value[64];
    kit_row_look look = {.label = page_row(i, value, sizeof(value)), .value = value, .on = on && i == page_list.at};
    if (corners && i == C_ON)
      look.toggle = 1 + config.enable_front_touchzones;
    else
      look.chevron = true;
    look.disabled = corners && i != C_ON && !config.enable_front_touchzones;
    kit_row(i, page_list.x, kit_list_y(&page_list, i), page_list.w, page_list.row_h, &look);
  }
  kit_list_end(&page_list);

  const float ox = K_CARD_X + K_CARD_PAD, oy = K_TOP_UNDER + K_CARD_PAD;
  const char *about = corners ? tr("The corners of the front screen, during the game. A finger that slides out of a corner keeps its shortcut until it is lifted.")
                              : tr("Touch the back of the Vita: a white dot is a touch that counts, a red one is ignored.");
  kit_card(K_TOP_UNDER, kit_text_end(oy + DRAW_H + 32, TS_HINT, about, DRAW_W, 6, 23));
  theme_rounded_rect(ox, oy, DRAW_W, DRAW_H, 8, theme_alpha(TH_INK, 170));
  theme_rounded_outline(ox, oy, DRAW_W, DRAW_H, 8, RGBA8(255, 255, 255, 60));
  if (corners)
    draw_corners(ox, oy);
  else
    draw_edges(ox, oy);
  kit_text(ox, oy + DRAW_H + 32, TS_HINT, TH_TEXT2, about, DRAW_W, 6, 23);
}

/* ---------------- the section ---------------- */

static int tab = TAB_GENERAL;
static int tab_at[TAB_COUNT];              /* the row left in each tab */
static int rows[SETTING_COUNT];            /* of the tab, as indexes in k_settings */
static float tab_x[TAB_COUNT], tab_w[TAB_COUNT];
#define ZONE_TAB 800

static void open_tab(int which) {
  tab_at[tab] = list.at;
  tab = which;
  list.count = 0;
  for (int i = 0; i < SETTING_COUNT; i++)
    if (k_settings[i].tab == tab)
      rows[list.count++] = i;
  list.at = tab_at[tab];
  list.placed = false;
}

static void enter(void) {
  settings_probe_wait();
  wifi_rate_follow();
  open_tab(tab);
}

static const setting *selected(void) {
  return &k_settings[rows[list.at]];
}

/* L and R stand at both ends of the tabs they turn: the hints do not repeat them. */
static float draw_tab_key(float x, const char *key) {
  const float w = 24, cy = 78;
  theme_rounded_outline(x, cy - 10, w, 20, 6, TH_TEXT2);
  theme_text_center(x + w / 2, cy + theme_text_middle(TS_MICRO), TH_TEXT2, TS_MICRO, key);
  return x + w;
}

/* The plain layout: L and R turn the pages, the arrows turn these. */
static float draw_tab_arrow(float x, int way) {
  const float w = 24, cy = 78;
  theme_rounded_outline(x, cy - 10, w, 20, 6, TH_TEXT2);
  theme_chevron(x + w / 2, cy, 4.0f, way, TH_TEXT2);
  return x + w;
}

static void draw_tabs(void) {
  const float cy = 78;
  float x = K_PLAIN ? draw_tab_arrow(K_X, -1) + 6 : draw_tab_key(K_X, "L") + 6;
  for (int i = 0; i < TAB_COUNT; i++) {
    tab_x[i] = x;
    tab_w[i] = theme_text_width(TS_HINT, tr(k_tabs[i])) + 26;
    x += tab_w[i];
  }
  float px = kit_follow(0x7AB0, tab_x[tab]), pw = kit_follow(0x7AB1, tab_w[tab]);
  theme_rounded_rect(px, cy - 16, pw, 32, 16, RGBA8(255, 255, 255, 36));
  for (int i = 0; i < TAB_COUNT; i++) {
    theme_text_center(tab_x[i] + tab_w[i] / 2, cy + theme_text_middle(TS_HINT), i == tab ? TH_TEXT : TH_TEXT3, TS_HINT,
                      tr(k_tabs[i]));
    kit_zone(ZONE_TAB + i, tab_x[i], 54, tab_w[i], 48);
  }
  if (K_PLAIN)
    draw_tab_arrow(x + 6, 1);
  else
    draw_tab_key(x + 6, "R");
}

static void draw_card(void) {
  const setting *s = selected();
  const float x = K_CARD_X + K_CARD_PAD, w = K_CARD_W - 2 * K_CARD_PAD;
  char value[64];
  const char *desc = NULL;
  bool recommended = false;
  if (s->kind == ROW_SWITCH) {
    snprintf(value, sizeof(value), "%s", is_on(s->id) ? tr("On") : tr("Off"));
    recommended = recommended_switch(s->id) == (is_on(s->id) ? 1 : 0);
  } else {
    value_text(s->id, value, sizeof(value));
    if (s->kind == ROW_LIST) {
      static values v;
      values_of(s->id, &v);
      if (v.current >= 0) {
        desc = v.choice[v.current].desc;
        recommended = v.choice[v.current].recommended;
      }
    }
  }
  const char *about = tr(s->about), *why = blocked(s->id);
  const float top = K_TOP_UNDER, value_y = top + 70;
  float rule = desc ? kit_text_end(value_y + 30, TS_HINT, desc, (int)w, 2, 23) - 23 : value_y;
  float bottom = kit_text_end(rule + 50, TS_HINT, about, (int)w, 7, 23);
  kit_card(top, why ? kit_text_end(bottom + 10, TS_HINT, why, (int)w, 3, 23) : bottom);

  theme_text_fit(x, top + 38, TH_TEXT, TS_LEAD, tr(s->label), (int)w + 8);   /* a little into the margin */
  char cut[64];
  theme_ellipsize(TS_BODY, value, (int)w, cut, sizeof(cut));
  theme_text(x, value_y, TH_ACCENT, TS_BODY, cut);
  int value_w = theme_text_width(TS_BODY, cut), tag_w = theme_text_width(TS_SMALL, tr("Recommended")) + 18;
  if (recommended && value_w + 12 + tag_w <= w)
    kit_tag(x + value_w + 12, value_y - 6, tr("Recommended"), TH_OK);
  if (desc)
    kit_text(x, value_y + 30, TS_HINT, TH_TEXT2, desc, (int)w, 2, 23);
  theme_rect(x, rule + 20, w, 1, KC_LINE);
  kit_text(x, rule + 50, TS_HINT, TH_TEXT2, about, (int)w, 7, 23);
  if (why)
    kit_text(x, bottom + 10, TS_HINT, TH_WARN, why, (int)w, 3, 23);
}

static void draw(bool on) {
  if (shown_page != PAGE_TABS) {
    draw_page(on);
    return;
  }
  draw_tabs();
  kit_list_begin(&list);
  for (int i = 0; i < list.count; i++) {
    if (!kit_list_seen(&list, i))
      continue;
    const setting *s = &k_settings[rows[i]];
    char value[64] = "";
    kit_row_look look = {.label = tr(s->label), .on = on && i == list.at, .disabled = blocked(s->id) != NULL};
    if (s->kind == ROW_SWITCH) {
      look.toggle = 1 + is_on(s->id);
    } else {
      value_text(s->id, value, sizeof(value));
      look.value = value;
      look.chevron = true;
    }
    kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
  }
  kit_list_end(&list);
  draw_card();
}

static void choose(void) {
  const setting *s = selected();
  if (blocked(s->id)) {
    kit_toast("%s", blocked(s->id));
    return;
  }
  if (s->kind == ROW_SWITCH) {
    flip(s->id);
  } else if (s->id == S_BUTTONS) {
    buttons_sheet_all();
  } else if (s->kind == ROW_PAGE) {
    page_open(s->id == S_CORNERS ? PAGE_CORNERS : PAGE_EDGES);
    return;
  } else {
    static values v;
    values_of(s->id, &v);
    const char *sub = s->id == S_DISPLAY ? tr("Applies at once, even during a game")
                      : s->id == S_BITRATE ? (config.away ? tr("When away") : tr("At home")) : NULL;
    int chosen = kit_pick(tr(s->label), sub, v.choice, v.count, v.current);
    if (chosen < 0)
      return;
    set_value(s->id, v.value[chosen]);
  }
  config_save(config_path, &config);
}

static bool act(const kit_input *in, bool first) {
  if (shown_page != PAGE_TABS) {
    kit_list_move(&page_list, in->pressed);
    if (shell_touch(in, first, page_list.count, &page_list.at) || kit_confirm(in)) {
      if (shown_page == PAGE_CORNERS && page_list.at != C_ON && !config.enable_front_touchzones)
        kit_toast("%s", tr("Turn the corners on first."));
      else
        page_choose();
    }
    if (kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT))
      shown_page = PAGE_TABS;
    return false;
  }
  const unsigned next = K_PLAIN ? SCE_CTRL_RIGHT : SCE_CTRL_RTRIGGER, back = K_PLAIN ? SCE_CTRL_LEFT : SCE_CTRL_LTRIGGER;
  if ((in->pressed & (next | back)) || (in->tap >= ZONE_TAB && in->tap < ZONE_TAB + TAB_COUNT))
    ui_sound(SOUND_MOVE);
  if (in->pressed & next)
    open_tab((tab + 1) % TAB_COUNT);
  else if (in->pressed & back)
    open_tab((tab + TAB_COUNT - 1) % TAB_COUNT);
  else if (in->tap >= ZONE_TAB && in->tap < ZONE_TAB + TAB_COUNT)
    open_tab(in->tap - ZONE_TAB);
  kit_list_move(&list, in->pressed);
  if (shell_touch(in, first, list.count, &list.at) || kit_confirm(in))
    choose();
  return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
}

static int hints(theme_hint_item *out) {
  int n = 0;
  if (shown_page != PAGE_TABS) {
    out[n++] = (theme_hint_item){theme_confirm_glyph(), tr("Change")};
    out[n++] = (theme_hint_item){theme_cancel_glyph(), tr("Back")};
    return n;
  }
  /* one word for the switches and the lists: nothing moves from row to row */
  out[n++] = (theme_hint_item){theme_confirm_glyph(), tr("Change")};
  if (K_PLAIN)
    out[n++] = (theme_hint_item){GLYPH_DPAD_LR, tr("Tab")};
  out[n++] = (theme_hint_item){theme_cancel_glyph(), tr("Menu")};
  return n;
}

const section section_settings = {"settings", enter, NULL, draw, act, hints};

#ifdef UI_PREVIEW
/* The preview shows every row's card and list of values, to find the texts
 * that do not fit. */
int settings_preview_rows(int which_tab) {
  open_tab(which_tab);
  return list.count;
}
void settings_preview_all_sizes(void) {
  for (int i = 0; i < SIZE_COUNT; i++)
    size_ok[i] = true;
  probed = true;
}
#endif
