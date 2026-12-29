/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Find, pair, test; see add_pc.h.
 */
#include "add_pc.h"
#include "games.h"
#include "guilib.h"
#include "ime.h"
#include "kit.h"
#include "pcs.h"
#include "play.h"
#include "preview_hooks.h"
#include "say.h"
#include "settings.h"
#include "shell.h"
#include "../check_host.h"
#include "../config.h"
#include "../conn_test.h"
#include "../device_name.h"
#include "../i18n.h"
#include "../log.h"
#include "../net_address.h"
#include "../power/vita.h"
#include "../route.h"
#include "../text.h"
#include "../wifi_rate.h"

#include "client.h"
#include "errors.h"
#include "udp_sniffer_vita.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SERVER_DATA server;
static char server_address[256];

/* ---------------- the search on the network ---------------- */

#define SEARCH_S  12     /* one search; triangle starts another */
#define FOUND_MAX 16

static struct {
  SceUID thread;
  volatile bool stop, over;
  volatile int count;
  device_info_t pc[FOUND_MAX];
} search = {.thread = -1, .over = true};

static void on_found(int index, const char *host, const char *pc_name, const char *ip, int port) {
  (void)index;
  (void)host;
  if (search.count >= FOUND_MAX || !ip || !ip[0])
    return;
  device_info_t *d = &search.pc[search.count];
  memset(d, 0, sizeof(*d));
  TEXT_SET(d->name, pc_name);
  device_name_sanitize(d->name, sizeof(d->name), "PC");   /* it becomes a folder name */
  TEXT_SET(d->internal, ip);
  d->port = (uint16_t)port;
  for (int i = 0; i < search.count; i++)
    if (!strcmp(search.pc[i].internal, d->internal))
      return;
  LOGI("search", "%s found at %s:%d", d->name, d->internal, port);
  search.count++;
}

static int search_main(SceSize size, void *arg) {
  (void)size;
  (void)arg;
  udp_sniffer_vita_deinit();
  udp_sniffer_vita_init();
  udp_sniffer_vita_set_callback(on_found);
  for (int i = 0; i < SEARCH_S * 10 && !search.stop; i++) {
    udp_sniffer_vita_poll();
    sceKernelDelayThread(100 * 1000);
  }
  udp_sniffer_vita_deinit();   /* the multicast socket is not kept open */
  search.over = true;
  return 0;
}

static void search_stop(void) {
  if (search.thread < 0)
    return;
  search.stop = true;
  sceKernelWaitThreadEnd(search.thread, NULL, NULL);
  sceKernelDeleteThread(search.thread);
  search.thread = -1;
}

static void search_start(void) {
  search_stop();
  search.count = 0;
  search.stop = search.over = false;
  search.thread = sceKernelCreateThread("search", search_main, 0x10000100, 0x10000, 0, 0, NULL);
  if (search.thread < 0 || sceKernelStartThread(search.thread, 0, NULL) < 0) {
    if (search.thread >= 0)
      sceKernelDeleteThread(search.thread);
    search.thread = -1;
    search.over = true;
  }
}

/* ---------------- what the three steps share ---------------- */

enum { STEP_FIND, STEP_PAIR, STEP_TEST };

static void draw_steps(int step) {
  const char *const names[3] = {tr("Find"), tr("Pair"), tr("Test")};
  float x = K_PAGE_X;
  for (int i = 0; i < 3; i++) {
    theme_circle(x + 13, 79, 13, i < step ? theme_alpha(TH_OK, 46) : i == step ? TH_ACCENT : RGBA8(255, 255, 255, 26));
    if (i < step) {
      kit_icon(ICON_CHECK, x + 13, 79, ICON_SMALL, TH_OK);
    } else {
      char digit[4];
      snprintf(digit, sizeof(digit), "%d", i + 1);
      theme_text_center(x + 13, 84, i == step ? TH_INK : TH_TEXT3, TS_SMALL, digit);
    }
    theme_text(x + 36, 85, i <= step ? TH_TEXT : TH_TEXT3, TS_HINT, names[i]);
    x += 36 + theme_text_width(TS_HINT, names[i]) + 12;
    if (i < 2)
      theme_rect(x, 79, 40, 1, RGBA8(255, 255, 255, 50));
    x += 52;
  }
}

static void draw_page(int step, int moon, const char *title, const char *text) {
  theme_topbar(NULL);
  if (step >= 0)
    draw_steps(step);
  guilib_draw_moon(moon, 60, 150, 1.0f, 1.0f);
  theme_text_fit(K_PAGE_X, 146, TH_TEXT, TS_TITLE, title, K_PAGE_W);
  kit_text(K_PAGE_X, 176, TS_HINT, TH_TEXT2, text, K_PAGE_W, 2, 22);
}

/* ---------------- 1. find ---------------- */

static device_info_t chosen;
static kit_list found_list = {.row_h = K_ROW_H, .step = K_ROW_STEP, .x = K_PAGE_X, .y = 220, .w = 480, .h = 4 * K_ROW_STEP - 8};

static int found_shown[FOUND_MAX], found_count;

static void draw_find(bool on) {
  static float turn = 0;
  turn += search.over ? 0 : 0.06f;
  int moon = (int)turn % (2 * (MOON_PHASES - 1));
  if (moon > MOON_PHASES - 1)
    moon = 2 * (MOON_PHASES - 1) - moon;
  draw_page(STEP_FIND, search.over ? 2 : moon, tr("Find your PC"),
            tr("Sunshine must be running on it, on the same network as the Vita."));
  kit_list_begin(&found_list);
  for (int i = 0; i < found_list.count; i++) {
    if (!kit_list_seen(&found_list, i))
      continue;
    kit_row_look look = {.on = on && i == found_list.at};
    if (i < found_count) {
      const device_info_t *d = &search.pc[found_shown[i]];
      const device_info_t *known = find_device(d->name);
      look.label = d->name;
      look.icon = ICON_CHECK;
      look.value = known && known->paired ? tr("already paired") : d->internal;
    } else {
      look.label = tr("Type its address");
      look.icon = ICON_PLUS;
    }
    kit_row(i, found_list.x, kit_list_y(&found_list, i), found_list.w, found_list.row_h, &look);
  }
  kit_list_end(&found_list);
  const char *state = !search.over ? tr("Looking for PCs...")
                      : found_count ? NULL
                                    : tr("No PC found. Is Sunshine running on it? Get it at app.lizardbyte.dev/Sunshine");
  if (state)
    kit_text(K_PAGE_X, 446, TS_SMALL, TH_TEXT3, state, 450, 2, 20);   /* clear of the moon */
  const theme_hint_item hints[] = {{theme_confirm_glyph(), tr("Choose")}, {GLYPH_TRIANGLE, tr("Search again")},
                                   {theme_cancel_glyph(), tr("Back")}};
  kit_hints(hints, 3, K_PAGE_X);
}

static void draw_find_under(void) {
  draw_find(false);
}

/* An address typed by hand. The name comes from the PC once it is paired. */
static bool type_address(void) {
  char typed[IME_TEXT_SIZE] = "";
  if (ime_dialog_string(typed, tr("Address of the PC (for example 192.168.1.20)"), "") != 0)
    return false;
  memset(&chosen, 0, sizeof(chosen));
  route_clean_address(typed, chosen.internal, sizeof(chosen.internal));
  if (!chosen.internal[0])
    return false;
  int port = route_typed_port(typed);
  chosen.port = (uint16_t)(port ? port : 47989);
  snprintf(chosen.name, sizeof(chosen.name), "PC");
  for (int n = 2; find_device(chosen.name) && n < 100; n++)
    snprintf(chosen.name, sizeof(chosen.name), "PC %d", n);
  return true;
}

static bool find_step(void) {
  PREVIEW_SCREEN("find");
  found_list.at = 0;
  found_list.placed = false;
  search_start();
  kit_set_page(draw_find_under);
  gui_touch_reset();
  kit_select_jump();
  for (;;) {
    int before = found_count;
    found_count = search.count;
    for (int i = 0; i < found_count; i++)
      found_shown[i] = i;
    /* PCs come in above "Type its address": the selection stays on it only if
     * it was moved there */
    if (before == 0 && found_count > 0)
      found_list.at = 0;
    found_list.count = found_count + 1;
    kit_begin();
    draw_find(true);
    kit_end();
    kit_input in;
    kit_read(&in);
    kit_list_move(&found_list, in.pressed);
    bool open = kit_confirm(&in);
    if (in.tap >= 0 && in.tap < found_list.count) {
      found_list.at = in.tap;
      open = true;
    }
    if (kit_cancel(&in)) {
      search_stop();
      return false;
    }
    if (in.pressed & SCE_CTRL_TRIANGLE)
      search_start();
    if (!open)
      continue;
    if (found_list.at < found_count) {
      chosen = search.pc[found_shown[found_list.at]];
      if (!chosen.port)
        chosen.port = 47989;
    } else if (!type_address()) {
      continue;
    }
    search_stop();
    return true;
  }
}

/* ---------------- 2. pair ---------------- */

static struct {
  char title[192], code[5], page[300];
  bool cancelled, armed;
  SceUInt64 last;
  int step;
} pairing;

static void draw_pair(void) {
  draw_page(pairing.step, 5, pairing.title, tr("Type this code on the PC, once."));
  for (int i = 0; i < 4; i++) {
    float x = K_PAGE_X + i * 80;
    char digit[2] = {pairing.code[i], 0};
    kit_panel(x, 200, 68, 84, 12);
    theme_text_center(x + 34, 256, TH_TEXT, TS_HERO, digit);
  }
  char go[340];
  snprintf(go, sizeof(go), tr("Go to %s"), pairing.page);
  const char *const steps[3] = {tr("Open a web browser on the PC"), go, tr("PIN tab: type the code, then Send")};
  for (int i = 0; i < 3; i++) {
    kit_step(K_PAGE_X, 326 + i * 40, i + 1);
    theme_text_fit(K_PAGE_X + 40, 332 + i * 40, TH_TEXT, TS_BODY, steps[i], K_PAGE_W - 40);
  }
  kit_text(K_PAGE_X, 466, TS_SMALL, TH_TEXT3, tr("VitaMoon goes on by itself as soon as the PC answers."), K_PAGE_W, 1, 20);
  const theme_hint_item hint = {theme_cancel_glyph(), tr("Back")};
  kit_hints(&hint, 1, K_PAGE_X);
}

/* Asked while gs_pair() waits for the PC. */
static bool pair_waits(void) {
  if (sceKernelGetProcessTimeWide() - pairing.last > 40 * 1000) {
    kit_input in;
    kit_read(&in);
    if (kit_cancel(&in))
      pairing.cancelled = true;
    kit_begin();
    draw_pair();
    kit_end();
    pairing.last = sceKernelGetProcessTimeWide();
  }
  return pairing.cancelled;
}

/* Shows a code and waits until it has been typed on the PC (Sunshine holds the
 * request until then, 5 minutes at most). Its page is on the port after the
 * one Moonlight uses. */
static bool pair_step(const char *name, int step) {
  for (;;) {
    memset(&pairing, 0, sizeof(pairing));
    pairing.step = step;
    for (int i = 0; i < 4; i++)
      pairing.code[i] = (char)('0' + (unsigned)rand() % 10u);
    snprintf(pairing.title, sizeof(pairing.title), tr("Pair with %s"), name);
    snprintf(pairing.page, sizeof(pairing.page), "https://%s:%d", server.serverInfo.address, server.httpPort + 1);
    PREVIEW_SCREEN("pair");
    kit_set_page(draw_pair);
    gui_touch_reset();
    read_buttons();   /* the button that opened this screen */
    pair_waits();
    LOGI("pair", "%s: waiting for the code to be typed on the PC", name);
    vitapower_busy_begin();
    int ret = gs_pair(&server, pairing.code, pair_waits);
    vitapower_busy_end();
    if (ret == GS_OK) {
      LOGI("pair", "%s: paired", name);
      return true;
    }
    if (pairing.cancelled || ret == GS_CANCELLED) {
      LOGI("pair", "%s: cancelled on the Vita", name);
      return false;
    }
    LOGE("pair", "%s: failed (%d, PC status %d) %s", name, ret, gs_status_code, gs_error ? gs_error : "");
    char text[300];
    if (gs_status_code == 409)
      snprintf(text, sizeof(text), "%s", tr("A request from this Vita is still waiting on the PC. Cancel it on Sunshine's PIN page, or wait 5 minutes."));
    else if (gs_status_code == 408)
      snprintf(text, sizeof(text), "%s", tr("The code was not typed on the PC within 5 minutes."));
    else
      snprintf(text, sizeof(text), tr("Check the code typed on the PC. (%s)"), gs_error ? gs_error : "");
    const char *const buttons[] = {tr("Close"), tr("New code")};
    if (kit_message(MSG_WARNING, tr("Pairing did not work"), text, buttons, 2, 1) != 1)
      return false;
  }
}

/* The PC knows this Vita now: kept, with its network address for waking it. */
static void remember(device_info_t *pc) {
  pc->paired = true;
  char mac[18] = "";
  if (gs_get_server_mac(&server, mac, sizeof(mac)) == GS_OK && mac[0])
    snprintf(pc->mac, sizeof(pc->mac), "%s", mac);
  LOGI("pair", "%s kept, MAC %s", pc->name, mac[0] ? mac : "not given (no wake-up)");
  if (device_host_usable(server.hostname))
    TEXT_SET(pc->host, server.hostname);   /* heard on the network under this name */
  save_device_info(pc);
}

/* The PC chosen may be one of those of the list, added again: as it was then, so
 * that giving up leaves it so. Up to 2.0.0-rc.2 its pairing went with it. */
static bool was_known;
static device_info_t as_it_was;

/* Reaches the PC chosen; its entry is saved first, as its folder holds the
 * pairing key. */
static device_info_t *reach(void) {
  char text[300];
  snprintf(text, sizeof(text), tr("Connecting to %s..."), chosen.name);
  kit_busy(text);
  snprintf(server_address, sizeof(server_address), "%s", chosen.internal);
  if (!route_is_ipv4(server_address) && !net_resolve_ipv4(chosen.internal, server_address, sizeof(server_address))) {
    play_say_unreachable(GS_IO_ERROR, chosen.internal);
    return NULL;
  }
  int ret = play_open_pc(&server, chosen.name, server_address, chosen.port);
  if (ret != GS_OK) {
    play_say_unreachable(ret, chosen.name);
    return NULL;
  }
  device_info_t *saved = find_device(chosen.name);
  was_known = saved != NULL;
  if (was_known) {
    /* one more try over the secure way before believing it is not paired (play.c) */
    if (!server.paired && saved->paired)
      gs_update_status(&server);
    as_it_was = *saved;
    chosen.paired = saved->paired;   /* until the PC has said otherwise */
    update_device(&chosen);
  } else {
    saved = append_device(&chosen);
  }
  if (!saved) {
    kit_error(tr("This PC could not be saved"), "%s", tr("Check that there is some room left on the memory card."));
    return NULL;
  }
  save_device_info(saved);
  return saved;
}

/* ---------------- 3. test ---------------- */

static struct {
  char name[128];
  int step;                /* STEP_TEST, or -1 from the options of a PC */
  bool running;
  float part;
  conn_result result;
  bool chosen_for_you;     /* the bitrate was set from the result */
  int lower_kbps;          /* offered: 0 when there is nothing to change */
  int at;
} testing;

enum { TEST_GO, TEST_LOWER };

static void draw_measure(float x, const char *label, const char *value, const char *word, unsigned int color) {
  kit_panel(x, 204, 200, 112, 14);
  theme_text_fit(x + 16, 230, TH_TEXT3, TS_SMALL, label, 172);
  theme_text_fit(x + 16, 268, TH_TEXT, TS_TITLE, value, 172);
  theme_text_fit(x + 16, 300, color, TS_SMALL, word, 172);
}

static void grade(int value, int good, int fair, const char **word, unsigned int *color) {
  *word = value <= good ? tr("very good") : value <= fair ? tr("fair") : tr("poor");
  *color = value <= good ? TH_OK : value <= fair ? TH_WARN : TH_ERR;
}

static void draw_test_page(bool on) {
  const conn_result *r = &testing.result;
  if (testing.running) {
    draw_page(testing.step, moon_phase((unsigned)(testing.part * 100), 100), tr("Testing the connection"),
              tr("A few seconds: VitaMoon measures the way to the PC and back."));
    kit_bar(K_PAGE_X, 230, 400, 4, testing.part);
    const theme_hint_item hint = {theme_cancel_glyph(), tr("Cancel")};
    kit_hints(&hint, 1, K_PAGE_X);
    return;
  }
  const char *title, *text;
  switch (r->verdict) {
    case CONN_GOOD:
      title = tr("Good connection");
      text = tr("You can play at 60 pictures a second.");
      break;
    case CONN_FAIR:
      title = tr("Average connection");
      text = tr("It is playable. Closer to the box, it would be better.");
      break;
    case CONN_POOR:
      title = tr("Poor connection");
      text = tr("Expect cuts. Come closer to the box, or connect the PC to it with a cable.");
      break;
    default:
      title = tr("The PC did not answer the test");
      text = tr("Check that it is on, with Sunshine running, and that the Vita is on the same network.");
      break;
  }
  draw_page(testing.step, r->verdict == CONN_GOOD ? MOON_PHASES - 1 : r->verdict == CONN_FAIR ? 7 : 3, title, text);
  if (r->verdict != CONN_NO_ANSWER) {
    char trip[24], spread[24], number[16], signal[16];
    const char *word;
    unsigned int color;
    say_tenths(r->trip_x10, number, sizeof(number));
    snprintf(trip, sizeof(trip), "%s ms", number);
    grade(r->trip_x10, r->away ? 700 : 150, r->away ? 1200 : 400, &word, &color);
    draw_measure(K_PAGE_X, tr("There and back"), trip, word, color);
    say_tenths(r->spread_x10, number, sizeof(number));
    snprintf(spread, sizeof(spread), "\xC2\xB1 %s ms", number);
    grade(r->spread_x10, 60, 200, &word, &color);
    draw_measure(K_PAGE_X + 216, tr("Regularity"), spread, word, color);
    if (r->signal >= 0) {
      snprintf(signal, sizeof(signal), "%d %%", r->signal);
      grade(-r->signal, -65, -45, &word, &color);
    } else {
      snprintf(signal, sizeof(signal), "-");
      word = "";
      color = TH_TEXT3;
    }
    draw_measure(K_PAGE_X + 432, tr("Wi-Fi signal"), signal, word, color);
    char line[200], rate[32];
    say_bitrate(config_stream_bitrate(&config), rate, sizeof(rate));
    snprintf(line, sizeof(line), tr("Display %s, %d x %d, %s"), settings_display_name(config.display_mode),
             config.stream.width, config.stream.height, rate);
    kit_panel(K_PAGE_X, 332, 632, 56, 14);
    theme_text_fit(K_PAGE_X + 16, 366, TH_TEXT, TS_HINT, line, 440);
    int lw = theme_text_width(TS_HINT, line);
    kit_tag(K_PAGE_X + 16 + (lw > 440 ? 440 : lw) + 12, 360, testing.chosen_for_you ? tr("Chosen for you") : tr("Your settings"),
            TH_OK);
  }
  float x = K_PAGE_X;
  x += kit_button(TEST_GO, x, 412, 40, ICON_PLAY, tr("See my games"), true, on && testing.at == TEST_GO) + 14;
  if (testing.lower_kbps) {
    char rate[32], label[96];
    say_bitrate(testing.lower_kbps, rate, sizeof(rate));
    snprintf(label, sizeof(label), tr("Lower the bitrate to %s"), rate);
    kit_button(TEST_LOWER, x, 412, 40, NULL, label, false, on && testing.at == TEST_LOWER);
  }
  const theme_hint_item hints[] = {{theme_confirm_glyph(), tr("Choose")}, {GLYPH_SQUARE, tr("Test again")},
                                   {theme_cancel_glyph(), tr("Back")}};
  kit_hints(hints, 3, K_PAGE_X);
}

static void draw_test_under(void) {
  draw_test_page(false);
}

static void set_bitrate(int kbps) {
  if (config.away) {
    config.away_bitrate = kbps;
    config.away_auto_bitrate = false;
    wifi_rate_keep();
  } else {
    config.stream.bitrate = kbps;
    config.auto_bitrate = false;
  }
  config_save(config_path, &config);
}

static void test_over(bool choose) {
  const conn_result *r = &testing.result;
  bool automatic = config.away ? config.away_auto_bitrate : config.auto_bitrate;
  int suits = conn_bitrate(r, config_stream_bitrate(&config));
  conn_test_save(testing.name, r);
  testing.lower_kbps = 0;
  if (choose && automatic && r->verdict != CONN_NO_ANSWER) {
    if (suits)
      set_bitrate(suits);
    testing.chosen_for_you = true;
  } else if (automatic && suits) {
    testing.lower_kbps = suits;
  }
}

/* choose: the settings are set from the result (the first PC). True: on to
 * the games. */
static bool test_step(const device_info_t *pc, int step, bool choose) {
  char address[256];
  memset(&testing, 0, sizeof(testing));
  testing.step = step;
  TEXT_SET(testing.name, pc->name);
  const char *saved = route_address(pc, config.away);
  if (!route_is_ipv4(saved)) {
    if (!saved[0] || !net_resolve_ipv4(saved, address, sizeof(address)))
      address[0] = 0;
  } else {
    snprintf(address, sizeof(address), "%s", saved);
  }
  PREVIEW_SCREEN("test");
  kit_set_page(draw_test_under);
  gui_touch_reset();
  kit_select_jump();
  testing.running = conn_test_start(address, pc->port ? pc->port : 47989, config.away);
  if (!testing.running)
    testing.result.verdict = CONN_NO_ANSWER;
  for (;;) {
    if (testing.running) {
      float part = conn_test_progress(&testing.result);
      testing.part += (part - testing.part) * 0.2f;
      if (part >= 1.0f) {
        testing.running = false;
        test_over(choose);
        ui_sound(testing.result.verdict == CONN_GOOD || testing.result.verdict == CONN_FAIR ? SOUND_DONE : SOUND_WARN);
        kit_select_jump();
      }
    }
    kit_begin();
    draw_test_page(true);
    kit_end();
    kit_input in;
    kit_read(&in);
    if (kit_cancel(&in)) {
      conn_test_stop();
      return false;
    }
    if (testing.running)
      continue;
    if ((in.pressed & SCE_CTRL_RIGHT) && testing.lower_kbps)
      testing.at = TEST_LOWER;
    if (in.pressed & SCE_CTRL_LEFT)
      testing.at = TEST_GO;
    int act = kit_confirm(&in) ? testing.at : in.tap;
    if (act == TEST_GO)
      return true;
    if (act == TEST_LOWER) {
      set_bitrate(testing.lower_kbps);
      testing.lower_kbps = 0;
      testing.chosen_for_you = true;
      testing.at = TEST_GO;
    }
    if (in.pressed & SCE_CTRL_SQUARE) {
      testing.part = 0;
      testing.running = conn_test_start(address, pc->port ? pc->port : 47989, config.away);
    }
  }
}

/* ---------------- the ways in ---------------- */

bool add_pc(void) {
  kit_page_draw before = kit_page();
  games_update_stop();
  stop_host_scan_thread();
  bool first = games_pc() == NULL;
  bool added = false;
  while (!added && find_step()) {
    device_info_t *pc = reach();
    if (!pc)
      continue;
    if (!server.paired && !pair_step(pc->name, STEP_PAIR)) {
      if (was_known) {
        *pc = as_it_was;
        save_device_info(pc);
      } else {
        remove_device(pc->name);   /* nothing is kept of a PC that was not paired */
      }
      continue;
    }
    remember(pc);
    /* an address typed by hand has no name yet: the PC's own */
    char name[64];
    snprintf(name, sizeof(name), "%s", server.hostname);
    device_name_sanitize(name, sizeof(name), "");
    if (!strncmp(pc->name, "PC", 2) && name[0] && strcmp(name, pc->name) != 0)
      rename_device(pc, name);
    config.away = false;   /* it has just answered on this network */
    games_use_pc(pc->name);
    test_step(pc, STEP_TEST, first);
    added = true;
  }
  guilib_free_moon();
  kit_set_page(before);
  gui_touch_reset();
  shell_stale();
  pcs_look_again();
  return added;
}

bool add_pc_pair_again(device_info_t *pc) {
  kit_page_draw before = kit_page();
  snprintf(server_address, sizeof(server_address), "%s", pc->internal);
  int ret = play_open_pc(&server, pc->name, server_address, pc->port);
  bool ok = ret == GS_OK;
  if (!ok)
    play_say_unreachable(ret == GS_BAD_KEY ? GS_BAD_KEY : GS_IO_ERROR, pc->name);
  else
    ok = server.paired || pair_step(pc->name, -1);
  if (ok)
    remember(pc);
  guilib_free_moon();
  kit_set_page(before);
  return ok;
}

void add_pc_test(device_info_t *pc) {
  kit_page_draw before = kit_page();
  games_update_stop();
  stop_host_scan_thread();
  char name[256];
  snprintf(name, sizeof(name), "%s", pc->name);
  bool go = test_step(pc, -1, false);
  guilib_free_moon();
  kit_set_page(before);
  gui_touch_reset();
  shell_stale();
  pcs_look_again();
  if (go) {
    games_use_pc(name);
    shell_go(SECTION_GAMES);
  }
}

#ifdef UI_PREVIEW
void add_pc_preview_found(const char *const names[], const char *const addresses[], int count, bool over) {
  search.over = over;
  search.count = count;
  for (int i = 0; i < count; i++) {
    memset(&search.pc[i], 0, sizeof(search.pc[i]));
    snprintf(search.pc[i].name, sizeof(search.pc[i].name), "%s", names[i]);
    snprintf(search.pc[i].internal, sizeof(search.pc[i].internal), "%s", addresses[i]);
  }
  found_count = count;
  for (int i = 0; i < count; i++)
    found_shown[i] = i;
  found_list.count = count + 1;
  kit_begin();
  draw_find(true);
  kit_end();
}

void add_pc_preview_pair(const char *name, const char *address, const char *code) {
  pairing.step = STEP_PAIR;
  snprintf(pairing.code, sizeof(pairing.code), "%s", code);
  snprintf(pairing.title, sizeof(pairing.title), tr("Pair with %s"), name);
  snprintf(pairing.page, sizeof(pairing.page), "https://%s:47990", address);
  kit_begin();
  draw_pair();
  kit_end();
}

void add_pc_preview_test(const conn_result *r, float part, bool for_you, int lower_kbps) {
  memset(&testing, 0, sizeof(testing));
  testing.step = STEP_TEST;
  testing.running = r == NULL;
  testing.part = part;
  if (r)
    testing.result = *r;
  testing.chosen_for_you = for_you;
  testing.lower_kbps = lower_kbps;
  kit_begin();
  draw_test_page(true);
  kit_end();
}
#endif
