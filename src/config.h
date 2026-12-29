/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015, 2016 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <Limelight.h>

#include <stdio.h>
#include <stdbool.h>

#include <psp2/ctrl.h>

#define MAX_INPUTS 6

/* Display modes, see src/video/vita.c. DIRECT (the original path) is no longer
 * offered in the settings since 1.6.0-beta.4 (a little worse than Low latency
 * in the 1.6.0 tests: about 12 ms more on the Vita side on the test page, 4 to
 * 9 ms more in game, more frames lost); it stays as the fallback when the display
 * thread cannot start, and a saved 0 becomes Low latency (config_sanitize). */
/* How a poor or lost connection shows during a stream (Settings > General). */
enum { NET_INDICATOR_PILL = 0, NET_INDICATOR_LINE = 1, NET_INDICATOR_OFF = 2, NET_INDICATOR_COUNT };

/* What is written over the game (Settings > General). */
enum { STATS_NONE = 0, STATS_LIGHT = 1, STATS_FULL = 2 };

/* 0 was the original path of vita-moonlight, removed in 2.0.0-beta.1; 3 was Paced (each
 * picture at the cadence of the PC), removed in 2.0.0-rc.4: a saved one becomes Smooth. */
enum { DISPLAY_MODE_LOW_LATENCY = 1, DISPLAY_MODE_SMOOTH = 2 };

/* Video packet sizes offered in the settings. 1024 is Moonlight's own value. */
#define PACKET_SIZE_DEFAULT 1024
#define PACKET_SIZE_MIN 512
#define PACKET_SIZE_MAX 1392

struct input_config {
  char* path;
  char* mapping;
};

struct touchscreen_deadzone {
  int top, bottom, left, right;
};

struct special_keys {
  int size, offset;
  unsigned int nw, ne, sw, se;
};

/* Number of colour themes (THEME_COUNT in src/gui/theme.h, checked there). */
#define CONFIG_THEME_COUNT 5
/* Eclipse (THEME_ECLIPSE in gui/theme.h, checked there): the look VitaMoon is known by. */
#define CONFIG_THEME_DEFAULT 4
/* Keyboard layouts: KeyboardLayout in input/keyboardkeys.h (checked there). */
#define CONFIG_KEYBOARD_LAYOUT_COUNT 4
#define CONFIG_KEYBOARD_TEXT 3

typedef struct _CONFIGURATION {
  // static configuration, value will be saved to config file
  STREAM_CONFIGURATION stream;
  char* app;
  char* action;
  char* address;
  char* mapping;
  char* platform;
  uint32_t model;
  char* config_file;
  char key_dir[128];        // data folder, with its last slash (check_dir.c)
  bool sops;
  bool localaudio;
  bool fullscreen;
  bool unsupported_version;
  struct touchscreen_deadzone back_deadzone;
  bool enable_front_touchzones;
  struct special_keys special_keys;
  bool disable_powersave;
  bool jp_layout;
  int stats_level;          // STATS_*
  char active_pc[128];      // the PC whose games are shown; empty: the first one paired
  bool check_versions;      // say when a new version of VitaMoon is out (src/update.h)
  bool check_betas;         // ... betas too
  bool center_region_only;
  bool save_debug_log;
  struct input_config inputs[MAX_INPUTS];
  int mouse_acceleration;
  bool enable_ref_frame_invalidation;
  bool boost_clocks;        // CPU/GPU/bus at max frequency while streaming
  bool match_refresh_rate;  // always on: tell the host the Vita's exact refresh rate
  bool low_latency_audio;   // 5 ms audio port fed from a ring buffer
  int display_mode;         // DISPLAY_MODE_*
  bool decoder_catchup;     // always on: pull pictures the hardware decoder holds back
  bool auto_bitrate;        // bitrate follows resolution and frame rate
  bool away;                // Connection: false = Home (the PC's home address), true = Away (its Internet address)
  int away_bitrate;         // bitrate of the Away connection, kbps (stream.bitrate is the Home one)
  bool away_auto_bitrate;   // ... follows resolution and frame rate (config_away_auto_bitrate)
  bool http_keepalive;      // always off: keep the menu connections to the PC open between requests
  bool ui_msaa;             // always on: 4x multisampling (read once, when the graphics start)
  bool decode_yuv;          // always on: the decoder outputs YUV and the GPU converts it (faster)
  int video_reorder_wait_ms; // wait for late video packets before giving a frame up (0 = off)
  bool continue_on_loss;    // go on with a damaged picture after a lost frame (LiVitaContinueOnLoss)
  bool thread_pinning;      // always on: place the streaming threads on fixed CPU cores
  bool input_sync;          // always on: read the controls once per controller sample instead of every 2 ms
  bool auto_reconnect;      // start a lost stream again (Wi-Fi drop, sleep), src/reconnect.h
  bool enable_motion_controls; //Metalface
  bool enable_psbutton_capture;
  bool enable_double_tap_sprint; //**
  uint32_t double_tap_sprint_step_time; //** -IN MILLISECONDS
  // runtime configuration, value will be recreated at launch
  SceCtrlButtons btn_confirm;
  SceCtrlButtons btn_cancel;
  uint16_t port;
  int keyboard_layout; // 0=EN_US, 1=ES_ES, 2=ES_LATAM, 3=text (KeyboardLayout, input/keyboardkeys.h)
  int language; // interface language: LANG_EN / LANG_FR / LANG_ES (see i18n.h)
  int theme;    // colour theme of the menus: THEME_* in src/gui/theme.h
  int touchscreen_mode; // 0=off, 1=DS4, 2=Mouse absoluto, 3=Tableta multitouch
  int controller_type; // 1: Xbox, 2: PS (default), 3: Nintendo, 4: Generic
  bool swap_shoulder_buttons; // swap R1/L1 <-> R2/L2
  bool large_text;      // "larger_text": the texts of the menus and over the game two pixels larger (theme_text_px)
  bool transitions;     // the menus fade and glide; false: they change at once
  bool menu_sounds;     // src/gui/sound.h
  bool twinkle_stars;   // the stars of the menus' background twinkle
  int sky_speed;        // the stars of the menus' background turn around the moon: SKY_STILL or a speed
  bool sky_anticlockwise;   // ... the other way round
  int tap_time_ms;      // trackpad: longest touch that is a click (TAP_TIME_MIN..MAX)
  bool rear_touch;      // the rear touch pad acts as buttons (L2/R2 top, L3/R3 bottom by default)
  int net_indicator;        // NET_INDICATOR_*: how a poor or lost connection shows during a stream
  // Advanced; the key keeps its 1.6 name so that saved settings carry over.
  bool test_immediate_flip; // Low latency display: a frame goes on screen at once
  bool kernel_waits;        // the stream's threads sleep until they are woken (LiVitaKernelWaits); false: as up to 2.0
  bool decoder_signal;      // trial: the decoder says when a picture is ready, instead of being asked again and again
  bool direct_display;      // trial: the decoder's picture goes on screen as it is, without the graphics chip
  int sound_level;          // 100, 125 or 150 %: louder than what the PC sends (audio/loud.h)
  char buttons[20];         // what each button sends (input/buttons.h); empty: the usual layout
  int stick_dead_zone;      // % of the way of the sticks that counts for nothing (0..STICK_DEAD_ZONE_MAX)
  int menu_layout;          // MENU_CLASSIC (menu on the left) or MENU_PLAIN (sections along the top)
  bool menu_hint_shown;     // the way to the in-game menu was told once, over the first game
} CONFIGURATION, *PCONFIGURATION;

/* Reference frames the decoder is created with, as in 1.0 (Tests (beta) also
 * offered 2 and 1 until 1.6.0-beta.3: removed, see docs/design/tests-1.1.md). */
#define DECODER_REF_FRAMES 4

#define STICK_DEAD_ZONE_MAX 30

enum { MENU_CLASSIC, MENU_PLAIN, MENU_LAYOUT_COUNT };

/* Trackpad tap: the settings offer 100 to 250 ms in steps of 50. */
#define TAP_TIME_MIN 100
#define TAP_TIME_MAX 250
#define TAP_TIME_STEP 50
#define TAP_TIME_DEFAULT 250

/* Moving sky: SKY_STILL, then from the slowest turn to the fastest
 * (src/gui/orbit.h gives each its time for one turn). */
#define SKY_STILL 0
#define SKY_MEDIUM 3   /* one turn in 8 min (gui/orbit.h); the default */
#define SKY_SPEED_COUNT 5

extern CONFIGURATION config;

/* Bitrate (kbps) suited to the Vita's Wi-Fi for a resolution and frame rate. */
int config_auto_bitrate(int width, int height, int fps);
/* The automatic bitrate of the Away connection: the Home one since 2.1 (it was
 * three quarters of it: 6 Mbps at 960 x 544, 60 fps, where 60 % of the pictures
 * of a session far away reached the limit and showed squares, while the
 * connection lost nothing). Kept apart: the two may differ again. */
int config_away_auto_bitrate(int width, int height, int fps);
/* Recomputes stream.bitrate and away_bitrate when their automatic bitrate is on. */
void config_apply_auto_bitrate(PCONFIGURATION config);
/* The bitrate a stream starts with: the Away one or the Home one. */
int config_stream_bitrate(const CONFIGURATION *config);
extern char *config_path;

extern bool inputAdded;

bool config_file_parse(char* filename, PCONFIGURATION config);
void config_sanitize(PCONFIGURATION config);
void config_set_defaults(PCONFIGURATION config);
void config_parse(int argc, char* argv[], PCONFIGURATION config);
void config_save(const char* filename, PCONFIGURATION config);
void update_layout();
