/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The menu and the section beside it; see shell.h.
 */
#include "shell.h"
#include "add_pc.h"
#include "games.h"
#include "guilib.h"
#include "pcs.h"
#include "play.h"
#include "preview_hooks.h"
#include "settings.h"
#include "splash.h"
#include "../config.h"
#include "../i18n.h"
#include "../log.h"
#include "../option_test.h"
#include "../update.h"

#include <psp2/ctrl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const section *const k_sections[SECTION_COUNT] = {&section_games, &section_pcs, &section_sessions, &section_settings,
                                                          &section_help};
#define MENU_QUIT SECTION_COUNT
static const char *const k_icons[SECTION_COUNT + 1] = {ICON_GAMEPAD, ICON_DESKTOP, ICON_HISTORY, ICON_COG, ICON_HELP,
                                                        ICON_POWER};
static const char *const k_names[SECTION_COUNT + 1] = {N_("Games"), N_("PC"), N_("Sessions"), N_("Settings"), N_("Help"),
                                                        N_("Quit")};

static int at = SECTION_GAMES;       /* the entry of the menu; the section shown, except on Quit */
static bool inside = true;           /* the selection is in the section */
static bool stale = true;            /* its data must be read again */
static float seen = 1.0f;            /* the section fades in when it changes... */
static int before = -1;              /* ... over this one, which fades away; -1: none */
static float intro = 1.0f;           /* all of it, after the start-up screen */

static float menu_y(int entry) {
  return entry == MENU_QUIT ? K_BOTTOM - K_MENU_H : K_MENU_Y + entry * K_MENU_STEP;
}

static void draw_menu(bool on) {
  for (int i = 0; i <= MENU_QUIT; i++) {
    float y = menu_y(i), cy = y + K_MENU_H / 2.0f;
    bool here = i == at;
    if (here)
      theme_rounded_rect(K_MENU_X, y, K_MENU_W, K_MENU_H, 10, RGBA8(255, 255, 255, 28));
    kit_icon(k_icons[i], K_MENU_X + 28, cy, ICON_SIZE, here ? TH_ACCENT : TH_TEXT3);
    theme_text_fit(K_MENU_X + 54, cy + theme_text_middle(TS_BODY), here ? TH_TEXT : TH_TEXT2, TS_BODY, tr(k_names[i]), K_MENU_W - 62);
    kit_zone(K_ZONE_MENU + i, K_MENU_X, y, K_MENU_W, K_MENU_H);
    if (here && on)
      kit_select(K_MENU_X, y, K_MENU_W, K_MENU_H, 10);
  }
  theme_rect(K_RULE_X, K_MENU_Y, 1, K_BOTTOM - K_MENU_Y, KC_LINE);
}

/* ---- the plain layout: the sections as tabs ---- */

static float tab_x[SECTION_COUNT], tab_w[SECTION_COUNT];

static float draw_key(float x, const char *name) {
  const float w = 26, cy = 32;
  theme_rounded_outline(x, cy - 11, w, 22, 6, TH_TEXT3);
  theme_text_center(x + w / 2, cy + theme_text_middle(TS_MICRO), TH_TEXT2, TS_MICRO, name);
  return x + w;
}

static void draw_top_tabs(void) {
  const float cy = 32;
  float x = draw_key(TH_NAME_X + 8, "L") + 6;
  for (int i = 0; i < SECTION_COUNT; i++) {
    tab_x[i] = x;
    tab_w[i] = theme_text_width(TS_BODY, tr(k_names[i])) + 28;
    theme_text(x + 14, cy + theme_text_middle(TS_BODY), i == at ? TH_TEXT : TH_TEXT3, TS_BODY, tr(k_names[i]));
    kit_zone(K_ZONE_MENU + i, x, 4, tab_w[i], 54);
    x += tab_w[i];
  }
  draw_key(x + 6, "R");
  float bar = kit_follow(0x7AC0, tab_x[at]), bar_w = kit_follow(0x7AC1, tab_w[at]);
  theme_rounded_rect(bar + 14, 49, bar_w - 28, 3, 1.5f, TH_ACCENT);
}

/* The moon is dimmed behind the texts; the covers hide it by themselves. */
static void draw_veil(void) {
  float part = kit_follow(0x7AC2, at == SECTION_GAMES ? 0.0f : 1.0f);
  if (part > 0.01f)
    theme_rect(0, 0, 960, 544, theme_alpha(TH_INK, (unsigned int)(part * 150.0f)));
}

static void draw_quit(void) {
  const char *text = play_paused() ? tr("VitaMoon closes. The game stays open on the PC: you will find it where you left it.")
                                   : tr("VitaMoon closes.");
  kit_text(K_X, K_TOP + 30, TS_BODY, TH_TEXT2, text, 520, 3, 26);
}

static void draw_entry(int entry, bool on) {
  if (entry == MENU_QUIT)
    draw_quit();
  else
    k_sections[entry]->draw(on);
}

/* All of it, the selection shown or not (a sheet or a message is over it). */
static void draw_all(bool on) {
  if (K_PLAIN) {
    draw_veil();
    theme_topbar_mark();
    theme_set_alpha(intro);
    draw_top_tabs();
  } else {
    theme_topbar(NULL);
    theme_set_alpha(intro);
    draw_menu(on && !inside);
  }
  float in = seen;
  if (before >= 0 && seen < 1.0f) {
    /* the one that goes away leaves first: two texts are hardly read over each other */
    if (seen < 0.5f) {
      theme_set_alpha(intro * (1.0f - seen / 0.5f));
      kit_ghost(true);
      draw_entry(before, false);
      kit_ghost(false);
    }
    in = seen < 0.3f ? 0.0f : (seen - 0.3f) / 0.7f;
  }
  theme_set_alpha(intro * in);
  draw_entry(at, on && inside);
  theme_set_alpha(intro);
}

static void draw_under(void) {
  draw_all(false);
  theme_set_alpha(1.0f);
}

static void draw_hints(void) {
  theme_hint_item hints[5];
  int n = 0;
  if (inside && at != MENU_QUIT)
    n = k_sections[at]->hints(hints);
  else
    hints[n++] = (theme_hint_item){theme_confirm_glyph(), at == MENU_QUIT ? tr("Quit") : tr("Open")};
  if (K_PLAIN) {   /* there is no menu to go back to: the way out */
    const char *menu = tr("Menu");
    for (int i = 0; i < n; i++)
      if (hints[i].glyph == theme_cancel_glyph() && strcmp(hints[i].label, menu) == 0)
        hints[i].label = tr("Quit");
  }
  kit_hints(hints, n, K_X);
  if (!inside)
    theme_text(K_MENU_X, K_HINT_BASE, TH_TEXT3, TS_MICRO, VERSION_TEXT);
}

static void show(int entry) {
  if (entry == at)
    return;
  before = config.transitions ? at : -1;
  at = entry;
  stale = true;
  seen = config.transitions ? 0.0f : 1.0f;
}

void shell_go(int which) {
  show(which);
  inside = true;
}

static void quit(void) {
  LOGI("app", "quit from the menu");
  kit_busy(tr("See you soon"));
  gui_perf_page(NULL);
  games_update_stop();
  play_leave();
  exit(0);
}

static void act_menu(const kit_input *in) {
  int was = at;
  if ((in->pressed & SCE_CTRL_DOWN) && at < MENU_QUIT)
    show(at + 1);
  if ((in->pressed & SCE_CTRL_UP) && at > 0)
    show(at - 1);
  if (at != was)
    ui_sound(SOUND_MOVE);
  if (at == MENU_QUIT) {
    if (kit_confirm(in))
      quit();
  } else if (kit_confirm(in) || (in->pressed & SCE_CTRL_RIGHT)) {
    ui_sound(SOUND_OPEN);
    inside = true;
  }
}

static void act_plain(const kit_input *in) {
  int to = in->tap >= K_ZONE_MENU && in->tap < K_ZONE_MENU + SECTION_COUNT ? in->tap - K_ZONE_MENU
           : (in->pressed & SCE_CTRL_RTRIGGER) ? (at + 1) % SECTION_COUNT
           : (in->pressed & SCE_CTRL_LTRIGGER) ? (at + SECTION_COUNT - 1) % SECTION_COUNT : -1;
  if (to >= 0) {
    if (to != at)
      ui_sound(SOUND_MOVE);
    show(to);
    return;
  }
  if (k_sections[at]->act(in, false) && kit_cancel(in) &&   /* the left arrow leads nowhere here */
      kit_ask(tr("Quit VitaMoon?"),
              play_paused() ? tr("VitaMoon closes. The game stays open on the PC: you will find it where you left it.")
                            : tr("VitaMoon closes."), tr("Quit"), false))
    quit();
}

static void act(const kit_input *in) {
  if (K_PLAIN) {
    inside = true;
    if (at == MENU_QUIT)
      show(SECTION_GAMES);
    act_plain(in);
    return;
  }
  if (in->tap >= K_ZONE_MENU && in->tap <= K_ZONE_MENU + MENU_QUIT) {
    int entry = in->tap - K_ZONE_MENU;
    if (entry == MENU_QUIT && at == MENU_QUIT)
      quit();
    ui_sound(SOUND_OPEN);
    show(entry);
    inside = entry != MENU_QUIT;
    return;
  }
  bool first = false;
  if (!inside) {
    if (in->tap < 0 || at == MENU_QUIT) {
      act_menu(in);
      return;
    }
    inside = first = true;
  }
  if (k_sections[at]->act(in, first)) {
    ui_sound(SOUND_BACK);
    inside = false;
  }
}

void shell_run(void) {
  kit_set_page(draw_under);
  if (!games_pc())
    add_pc();   /* the first launch: the guided way in */
  intro = splash_take_intro() && config.transitions ? 0.0f : 1.0f;
  gui_touch_reset();
  update_daily();
  if (trial_failed())
    kit_message(MSG_WARNING, tr("The last game ended badly"),
                tr("An option on trial was in use: they have been turned off."), (const char *const[]){tr("Close")}, 1, 0);
  if (update_just_done())
    kit_toast(tr("VitaMoon is now %s"), VERSION_TEXT);
  if (update_just_back())
    kit_message(MSG_WARNING, tr("The new version did not start"),
                tr("The one you had is back, whole. Your games and settings are unchanged."), (const char *const[]){tr("Close")}, 1, 0);
  for (;;) {
    if (at != MENU_QUIT) {
      if (stale) {
        stale = false;
        gui_perf_page(k_sections[at]->key);
        k_sections[at]->enter();
        PREVIEW_SCREEN(k_sections[at]->key);
      }
      if (k_sections[at]->tick)
        k_sections[at]->tick();
    }
    pcs_tick();
    seen = seen + 0.12f > 1.0f ? 1.0f : seen + 0.12f;
    intro = intro + 0.08f > 1.0f ? 1.0f : intro + 0.08f;
    kit_begin();
    draw_all(true);
    draw_hints();
    theme_set_alpha(1.0f);
    kit_end();
    update_confirm();   /* the first screen is there: nothing to go back to */
    kit_input in;
    kit_read(&in);
    act(&in);
  }
}

void shell_stale(void) {
  stale = true;
}
