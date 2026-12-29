/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The PC section and how each PC answers; see pcs.h.
 */
#include "pcs.h"
#include "add_pc.h"
#include "games.h"
#include "guilib.h"
#include "ime.h"
#include "play.h"
#include "say.h"
#include "shell.h"
#include "../check_host.h"
#include "../config.h"
#include "../conn_test.h"
#include "../i18n.h"
#include "../log.h"
#include "../route.h"
#include "../sessions.h"
#include "../wake_on_lan.h"
#include "../wifi_rate.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>

#include <stdio.h>
#include <string.h>

/* A PC the scan heard at another address on the home network (check_host.c). */
int pending_ip_update_idx = -1;
char pending_ip_update[64] = "";

/* ---------------- how they answer ---------------- */

static SceUInt64 scan_since = 0;
static bool scan_settled = false;
static SceUInt64 last_update = 0;      /* of the games of the PC in use, 0: never */
#define UPDATE_EVERY_US (60 * 1000000ULL)

int pcs_state(int index) {
  if (index < 0 || index >= known_devices.count || index >= MAX_HOSTS)
    return HOST_STATE_OFFLINE;
  if (play_paused() && !strcmp(known_devices.devices[index].name, play_paused_pc()))
    return HOST_STATE_ONLINE;
  struct host_status st = g_host_status[index];
  bool pending = pending_ip_update_idx == index && pending_ip_update[0];
  int state = route_host_state(config.away, &known_devices.devices[index], st.status, st.current_ip, st.on_lan,
                               st.via_internet, pending);
  return state == HOST_STATE_OFFLINE && !scan_settled ? PC_LOOKING : state;
}

const char *pcs_state_text(int state) {
  switch (state) {
    case PC_LOOKING: return tr("Looking...");
    case HOST_STATE_ONLINE: return tr("Online");
    case HOST_STATE_MOVED: return tr("New address");
    case HOST_STATE_AT_HOME: return tr("At home");
    case HOST_STATE_NO_ADDRESS: return tr("No address");
    case HOST_STATE_AWAY_ONLY: return tr("Away");
    default: return tr("Offline");
  }
}

unsigned int pcs_state_color(int state) {
  switch (state) {
    case PC_LOOKING: return TH_TEXT3;
    case HOST_STATE_ONLINE: return TH_OK;
    case HOST_STATE_OFFLINE: return TH_ERR;
    default: return TH_WARN;
  }
}

bool pcs_answers(int state) {
  return state != HOST_STATE_OFFLINE && state != HOST_STATE_NO_ADDRESS && state != PC_LOOKING;
}

/* One sentence: what stands between the user and a game. */
static const char *state_advice(int state, const device_info_t *pc) {
  switch (state) {
    case HOST_STATE_MOVED: return tr("It answers from a new address: VitaMoon will ask you before using it.");
    case HOST_STATE_AT_HOME: return tr("It is on the same network as the Vita: choose the connection At home.");
    case HOST_STATE_NO_ADDRESS: return tr("Its Internet address is not known: play once at home, or type it in its options.");
    case HOST_STATE_AWAY_ONLY: return tr("It only answers over the Internet: choose the connection Away.");
    case HOST_STATE_OFFLINE:
      if (config.away)
        return tr("No answer over the Internet. Is it on, with its ports open on the box?");
      return pc->mac[0] ? tr("It does not answer. Starting a game wakes it up.")
                        : tr("It does not answer. Is it on, with Sunshine running?");
    default: return NULL;
  }
}

static void scan_start(void) {
  bool running = g_host_scan_thread_status == 1;
  start_host_scan_thread();
  if (!running && g_host_scan_thread_status == 1) {
    scan_since = sceKernelGetProcessTimeWide();
    scan_settled = false;
  }
}

void pcs_look_again(void) {
  stop_host_scan_thread();
  scan_settled = false;
  last_update = 0;
}

/* The box's public address, learnt by the scan while a PC answers at home,
 * becomes the Internet address of that PC. */
static void take_public_address(void) {
  char ip[16];
  if (config.away || !host_scan_public_ip(ip, sizeof(ip)))
    return;
  for (int i = 0; i < known_devices.count && i < MAX_HOSTS; i++) {
    device_info_t *d = &known_devices.devices[i];
    /* only a PC that answers at its home address now is behind this box */
    if (g_host_status[i].status != HOST_ONLINE || !route_is_private_ipv4(d->internal) ||
        strcmp(g_host_status[i].current_ip, d->internal) != 0)
      continue;
    devices_lock();
    bool changed = route_apply_public_ip(d, ip);
    devices_unlock();
    if (changed) {
      char shown[64];
      save_device_info(d);
      LOGI("route", "%s: Internet address now %s", d->name, route_address_for_log(d->external, shown, sizeof(shown)));
    }
  }
}

void pcs_tick(void) {
  SceUInt64 now = sceKernelGetProcessTimeWide();
  int running;
  if (games_update_done(&running)) {
    const game_entry *g = games_find(running);
    play_note_open(running, g ? g->name : "");
  }
  if (play_paused())
    return;
  /* A scan asked to stop may still be ending (a ping in flight): it is
   * started again once it has, trying every second. */
  static SceUInt64 last_try = 0;
  if (g_host_scan_thread_status != 1) {
    if (now - last_try < 1000000)
      return;
    last_try = now;
    scan_start();
    return;
  }
  if (g_host_status_changed) {
    g_host_status_changed = 0;
    scan_settled = true;
  }
  int paired = 0;
  for (int i = 0; i < known_devices.count; i++)
    paired += known_devices.devices[i].paired;
  /* about one second of mDNS and one ping per PC, a longer one over the Internet */
  const SceUInt64 each_ms = config.away ? 4500 : 1500;
  if (!scan_settled && now - scan_since > (2500 + each_ms * (SceUInt64)(paired > 4 ? 4 : paired)) * 1000)
    scan_settled = true;
  take_public_address();
  if (pcs_state(games_pc_index()) == HOST_STATE_ONLINE && (last_update == 0 || now - last_update > UPDATE_EVERY_US)) {
    last_update = now;
    games_update_start();
  }
}

/* ---------------- what is done with them ---------------- */

void pcs_set_away(bool away) {
  if (config.away == away)
    return;
  games_update_stop();
  config.away = away;
  wifi_rate_follow();
  config_save(config_path, &config);
  LOGI("route", "connection switched to %s", away ? "Away" : "Home");
  pcs_look_again();
}

void pcs_wake(const device_info_t *pc) {
  if (!pc->mac[0])
    kit_error(tr("Its network address is not known"), "%s", tr("Start a game once while the PC is on: VitaMoon will then be able to wake it up."));
  else if (wake_pc_start(pc->mac, pc->internal))
    kit_toast("%s", tr("Wake-up signal sent: the PC needs about a minute"));
  else
    kit_error(tr("The signal could not be sent"), "%s", tr("Check that the Vita is connected to the Wi-Fi."));
}

bool pcs_ready(int index) {
  int state = pcs_state(index);
  device_info_t *pc = &known_devices.devices[index];
  char title[192];
  if (state == HOST_STATE_AWAY_ONLY) {
    snprintf(title, sizeof(title), tr("%s only answers over the Internet"), pc->name);
    if (!kit_ask(title, tr("You are away from home: the connection Away uses its Internet address and a lower bitrate."),
                 tr("Play away"), false))
      return false;
    pcs_set_away(true);
  } else if (state == HOST_STATE_AT_HOME) {
    snprintf(title, sizeof(title), tr("%s is on the same network as the Vita"), pc->name);
    if (kit_ask(title, tr("You are at home: the connection At home is quicker and sharper."), tr("Play at home"), false))
      pcs_set_away(false);
  } else if (state == HOST_STATE_MOVED && pending_ip_update_idx == index) {
    char text[400];
    snprintf(title, sizeof(title), tr("%s has a new address"), pc->name);
    snprintf(text, sizeof(text), tr("It was %s, it now answers from %s. Use this one from now on?"), pc->internal,
             pending_ip_update);
    if (!kit_ask(title, text, tr("Use it"), false))
      return false;
    route_set_home_address(pc, pending_ip_update);
    save_device_info(pc);
    pending_ip_update_idx = -1;
    pending_ip_update[0] = 0;
  }
  return true;
}

/* ---------------- the section ---------------- */

static int shown[MAX_HOSTS];           /* the paired ones, as indexes in known_devices */
static int shown_count = 0;
static conn_result tests[MAX_HOSTS];   /* the last connection test of each */
static kit_list list = {.row_h = K_ROW_H, .step = K_ROW_STEP, .page = true, .y = K_TOP, .h = K_LIST_H};

static void enter(void) {
  shown_count = 0;
  for (int i = 0; i < known_devices.count && i < MAX_HOSTS; i++) {
    if (!known_devices.devices[i].paired)
      continue;
    conn_test_load(known_devices.devices[i].name, &tests[shown_count]);
    shown[shown_count++] = i;
  }
  list.count = shown_count + 1;   /* then "Add a PC" */
}

static device_info_t *selected(void) {
  return list.at < shown_count ? &known_devices.devices[shown[list.at]] : NULL;
}

#define TEST_H 100
static const char *not_tested(void) {
  return tr("The connection has not been tested yet: triangle, then Test the connection.");
}

static float test_height(const conn_result *r) {
  return r->verdict == CONN_NONE ? kit_text_end(20, TS_SMALL, not_tested(), K_CARD_W - 2 * K_CARD_PAD, 3, 20) - 16 : TEST_H;
}

static void draw_test(const conn_result *r, float y) {
  const float x = K_CARD_X + K_CARD_PAD, w = K_CARD_W - 2 * K_CARD_PAD;
  char text[200];
  if (r->verdict == CONN_NONE) {
    kit_text(x, y + 20, TS_SMALL, TH_TEXT3, not_tested(), (int)w, 3, 20);
    return;
  }
  unsigned int color = r->verdict == CONN_GOOD ? TH_OK : r->verdict == CONN_FAIR ? TH_WARN : TH_ERR;
  theme_rounded_rect(x, y, w, TEST_H, 10, theme_alpha(color, 24));
  kit_icon(r->verdict == CONN_GOOD ? ICON_CHECK : ICON_WARN, x + 22, y + 24, r->verdict == CONN_GOOD ? ICON_SMALL : ICON_SIZE,
           color);
  theme_text_fit(x + 42, y + 30, color, TS_HINT,
                 r->verdict == CONN_GOOD ? tr("Good connection") : r->verdict == CONN_FAIR ? tr("Average connection")
                 : r->verdict == CONN_POOR ? tr("Poor connection") : tr("No answer to the test"), (int)w - 54);
  char when[64], trip[16], spread[16];
  say_when(r->when, when, sizeof(when));
  say_tenths(r->trip_x10, trip, sizeof(trip));
  say_tenths(r->spread_x10, spread, sizeof(spread));
  if (r->verdict == CONN_NO_ANSWER)
    snprintf(text, sizeof(text), "%s", when);
  else
    snprintf(text, sizeof(text), tr("%s: %s ms, give or take %s ms, %s."), when, trip, spread,
             r->away ? tr("away") : tr("at home"));
  kit_text(x + 14, y + 56, TS_SMALL, TH_TEXT2, text, (int)w - 28, 2, 20);
}

static void draw_card(void) {
  const float x = K_CARD_X + K_CARD_PAD, w = K_CARD_W - 2 * K_CARD_PAD;
  const device_info_t *pc = selected();
  if (!pc) {
    const char *what =
        tr("VitaMoon finds the PCs of your network that run Sunshine, pairs with the one you choose, then tests the connection.");
    kit_card(K_TOP, kit_text_end(K_TOP + 72, TS_HINT, what, (int)w, 6, 24));
    theme_text_fit(x, K_TOP + 38, TH_TEXT, TS_LEAD, tr("Add a PC"), (int)w);
    kit_text(x, K_TOP + 72, TS_HINT, TH_TEXT2, what, (int)w, 6, 24);
    return;
  }
  int index = shown[list.at], state = pcs_state(index);
  const char *advice = state_advice(state, pc);
  const conn_result *test = &tests[list.at];
  kit_card(K_TOP, advice ? kit_text_end(K_TOP + 272, TS_HINT, advice, (int)w, 5, 23) : K_TOP + 260 + test_height(test) + K_CARD_PAD);
  bool in_use = index == games_pc_index();
  theme_text_fit(x, K_TOP + 38, TH_TEXT, TS_LEAD, pc->name, (int)w);
  char line[160];
  if (in_use && games()->count)
    snprintf(line, sizeof(line), i18n_plural((unsigned)games()->count) ? tr("%s \xC2\xB7 %d games") : tr("%s \xC2\xB7 %d game"),
             pcs_state_text(state), games()->count);
  else
    snprintf(line, sizeof(line), "%s", pcs_state_text(state));
  theme_circle(x + 4.5f, K_TOP + 59, 4.5f, pcs_state_color(state));
  theme_text_fit(x + 18, K_TOP + 64, TH_TEXT2, TS_HINT, line, (int)w - 18);

  const char *address = route_address(pc, config.away);
  char value[280];
  if (config.away && !route_internet_address_usable(address))
    snprintf(value, sizeof(value), "%s", tr("Not known"));
  else if (pc->port && pc->port != 47989)
    snprintf(value, sizeof(value), "%s:%d", address, pc->port);
  else
    snprintf(value, sizeof(value), "%s", address);
  kit_pair(x, K_TOP + 84, w, tr("Address"), value);
  kit_pair(x, K_TOP + 122, w, tr("Connection"), config.away ? tr("Away") : tr("At home"));
  kit_pair(x, K_TOP + 160, w, tr("Wake-up"), config.away ? tr("At home only") : pc->mac[0] ? tr("Ready") : tr("Not ready yet"));
  int count;
  const session_entry *sessions = sessions_list(&count);
  const char *last = tr("None yet");
  for (int i = count - 1; i >= 0; i--) {
    if (!strcmp(sessions[i].pc, pc->name)) {
      last = sessions[i].name;
      break;
    }
  }
  kit_pair(x, K_TOP + 198, w, tr("Last game"), last);
  if (advice)
    kit_text(x, K_TOP + 272, TS_HINT, state == HOST_STATE_OFFLINE ? TH_TEXT2 : TH_WARN, advice, (int)w, 5, 23);
  else
    draw_test(test, K_TOP + 260);
}

static void draw(bool on) {
  if (!K_PLAIN)   /* the detail says it */
    kit_pill(config.away ? tr("Away") : tr("At home"), 0, 0);
  kit_list_begin(&list);
  for (int i = 0; i < list.count; i++) {
    if (!kit_list_seen(&list, i))
      continue;
    kit_row_look look = {.on = on && i == list.at};
    if (i < shown_count) {
      int state = pcs_state(shown[i]);
      look.label = known_devices.devices[shown[i]].name;
      look.dot = pcs_state_color(state);
      look.value = pcs_state_text(state);
    } else {
      look.label = tr("Add a PC");
      look.icon = ICON_PLUS;
    }
    kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
  }
  kit_list_end(&list);
  draw_card();
}

/* ---- the options of a PC ---- */

enum { OPT_GAMES = 1, OPT_WAKE, OPT_TEST, OPT_CONNECTION, OPT_ADDRESS, OPT_NAME, OPT_HIDDEN, OPT_FORGET };

/* An address typed by the user: spaces dropped, ":port" understood. */
static void change_address(device_info_t *pc) {
  char typed[256] = "", now[280], address[256];
  const char *was = route_address(pc, config.away);
  if (pc->port && pc->port != 47989 && was[0])
    snprintf(now, sizeof(now), "%s:%d", was, pc->port);
  else
    snprintf(now, sizeof(now), "%s", was);
  if (ime_dialog_string(typed, config.away ? tr("Internet address of the PC (IP or name)") : tr("Address of the PC at home"), now) != 0)
    return;
  route_clean_address(typed, address, sizeof(address));
  if (!address[0] && !config.away)
    return;
  int port = route_typed_port(typed);
  games_update_stop();
  if (config.away)
    route_set_internet_address(pc, address);   /* empty: forgotten */
  else
    route_set_home_address(pc, address);
  if (port)
    pc->port = (uint16_t)port;
  save_device_info(pc);
  pcs_look_again();
  kit_toast("%s", tr("Address changed"));
}

static void change_name(device_info_t *pc) {
  char typed[IME_TEXT_SIZE] = "";
  if (ime_dialog_string(typed, tr("Name of this PC"), pc->name) != 0 || !typed[0] || !strcmp(typed, pc->name))
    return;
  games_update_stop();
  bool in_use = games_pc() == pc;
  char before[256];
  snprintf(before, sizeof(before), "%s", pc->name);
  if (!rename_device(pc, typed)) {
    kit_error(tr("This name cannot be used"), "%s", tr("It is taken, or it contains one of these signs: / : * ? < > |"));
    return;
  }
  sessions_rename_pc(before, typed);
  if (in_use)
    games_use_pc(typed);
}

static bool forget(device_info_t *pc) {
  char title[192];
  snprintf(title, sizeof(title), tr("Forget %s?"), pc->name);
  if (!kit_ask(title, tr("Its pairing is removed from this Vita. Your sessions stay in the list."), tr("Forget"), true))
    return false;
  games_update_stop();
  stop_host_scan_thread();
  if (play_paused() && !strcmp(play_paused_pc(), pc->name))
    play_leave();
  remove_device(pc->name);
  config.active_pc[0] = 0;
  config_save(config_path, &config);
  games_load();
  pcs_look_again();
  return true;
}

/* The games left out of Games: choosing one shows it again. */
static void hidden_games(void) {
  enum { ROWS = 14 };
  bool again = false;
  for (;;) {
    const games_list *g = games();
    sheet_row rows[ROWS];
    int n = 0;
    memset(rows, 0, sizeof(rows));
    for (int i = g->shown; i < g->count && n < ROWS; i++, n++) {
      const game_entry *e = &g->game[g->order[i]];
      rows[n] = (sheet_row){.id = i + 1, .label = e->name};
      snprintf(rows[n].value, sizeof(rows[n].value), "%s", tr("Show"));
    }
    int chosen = n ? kit_sheet(tr("Hidden games"), tr("Choose one to see it again in Games"), rows, n, 0, again) : 0;
    if (chosen <= 0)
      return;
    again = true;
    games_set_hidden(g->game[g->order[chosen - 1]].id, false);
  }
}

static void options(void) {
  int at = 0;
  bool again = false;
  while (selected()) {
    device_info_t *pc = selected();
    int state = pcs_state(shown[list.at]);
    sheet_row rows[10];
    int n = 0;
    memset(rows, 0, sizeof(rows));
    rows[n++] = (sheet_row){.id = OPT_GAMES, .label = tr("See its games")};
    if (!config.away && !pcs_answers(state))
      rows[n++] = (sheet_row){.id = OPT_WAKE, .label = tr("Wake the PC up")};
    rows[n++] = (sheet_row){.id = OPT_TEST, .label = tr("Test the connection")};
    rows[n] = (sheet_row){.id = OPT_CONNECTION, .kind = SHEET_VALUE, .label = tr("Connection")};
    snprintf(rows[n++].value, sizeof(rows[0].value), "%s", config.away ? tr("Away") : tr("At home"));
    rows[n] = (sheet_row){.id = OPT_ADDRESS, .kind = SHEET_VALUE, .label = tr("Address")};
    snprintf(rows[n++].value, sizeof(rows[0].value), "%.60s", route_address(pc, config.away));
    rows[n++] = (sheet_row){.id = OPT_NAME, .label = tr("Rename")};
    int hidden = shown[list.at] == games_pc_index() ? games()->count - games()->shown : 0;
    if (hidden) {
      rows[n] = (sheet_row){.id = OPT_HIDDEN, .kind = SHEET_VALUE, .label = tr("Hidden games")};
      snprintf(rows[n++].value, sizeof(rows[0].value), "%d", hidden);
    }
    rows[n++] = (sheet_row){.kind = SHEET_GAP};
    rows[n++] = (sheet_row){.id = OPT_FORGET, .kind = SHEET_DANGER, .label = tr("Forget this PC")};
    at = kit_sheet(pc->name, pcs_state_text(state), rows, n, at, again);
    again = true;
    switch (at) {
      case OPT_GAMES:
        games_use_pc(pc->name);
        shell_go(SECTION_GAMES);
        return;
      case OPT_WAKE: pcs_wake(pc); return;
      case OPT_TEST:
        add_pc_test(pc);
        enter();
        return;
      case OPT_CONNECTION: {
        const kit_choice choices[] = {{tr("At home"), tr("On the same network as the PC"), false},
                                      {tr("Away"), tr("By Internet, lower bitrate"), false}};
        int chosen = kit_pick(tr("Connection"), tr("Where you play from"), choices, 2, config.away);
        if (chosen >= 0)
          pcs_set_away(chosen == 1);
        break;
      }
      case OPT_ADDRESS: change_address(pc); break;
      case OPT_NAME: change_name(pc); break;
      case OPT_HIDDEN: hidden_games(); break;
      case OPT_FORGET:
        if (forget(pc))
          enter();
        return;
      default: return;
    }
  }
}

static void open_selected(void) {
  device_info_t *pc = selected();
  if (pc) {
    games_use_pc(pc->name);
    shell_go(SECTION_GAMES);
  } else if (add_pc()) {
    shell_go(SECTION_GAMES);
  } else {
    enter();
  }
}

static bool act(const kit_input *in, bool first) {
  kit_list_move(&list, in->pressed);
  if (shell_touch(in, first, list.count, &list.at) || kit_confirm(in))
    open_selected();
  else if (in->pressed & SCE_CTRL_TRIANGLE)
    options();
  return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
}

static int hints(theme_hint_item *out) {
  int n = 0;
  out[n++] = (theme_hint_item){theme_confirm_glyph(), selected() ? tr("See its games") : tr("Add")};
  if (selected())
    out[n++] = (theme_hint_item){GLYPH_TRIANGLE, tr("Options")};
  out[n++] = (theme_hint_item){theme_cancel_glyph(), tr("Menu")};
  return n;
}

const section section_pcs = {"pc", enter, NULL, draw, act, hints};
