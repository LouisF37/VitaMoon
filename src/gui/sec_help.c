/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Help: six topics, each a few numbered steps.
 */
#include "shell.h"
#include "guilib.h"
#include "../config.h"
#include "../i18n.h"
#include "../update.h"
#include "../power/vita.h"

#include <psp2/ctrl.h>

#include <stdio.h>
#include <string.h>

typedef struct {
  const char *title;
  const char *text;
} step;

typedef struct {
  const char *name;
  step steps[5];
} topic;

static const topic k_topics[] = {
  {N_("Add a PC"), {
    {N_("Sunshine on the PC"), N_("Free, left running: app.lizardbyte.dev/Sunshine")},
    {N_("PC, then Add a PC"), N_("VitaMoon finds it by itself, or type its address.")},
    {N_("The code"), N_("Type it in Sunshine's page on the PC, PIN tab. Once is enough.")},
    {N_("The test"), N_("VitaMoon measures it and chooses the settings.")}}},
  {N_("Add games"), {
    {N_("Sunshine's page"), N_("https://localhost:47990 on the PC, Applications, Add New.")},
    {N_("The game"), N_("Detached Commands: steam://rungameid/number (from its Steam page)")},
    {N_("Its cover"), N_("Find Cover, then Save")},
    {N_("On the Vita"), N_("It shows up in Games by itself, within a minute.")}}},
  {N_("During the game"), {
    {N_("In-game menu"), N_("L + R + SELECT, or three fingers on the screen")},
    {N_("Pause"), N_("START + L + R. The game stays open on the PC.")},
    {N_("Keyboard"), N_("START + left, or from the in-game menu")},
    {N_("Quit the game"), N_("In-game menu, then Quit the game")}}},
  {N_("Play away"), {
    {N_("At home first"), N_("Play once at home: VitaMoon keeps the address of your PC.")},
    {N_("Open on the box"), N_("TCP 47984, 47989, 48010 and UDP 47998 to 48000.")},
    {N_("Away"), N_("Settings, Connection: Away. VitaMoon offers it if needed.")},
    {N_("A PC that stays on"), N_("It cannot be woken up from the Internet.")}}},
  {N_("Stutter and delay"), {
    {N_("The Wi-Fi"), N_("In 2.4 GHz: play close to the box, on a quiet channel.")},
    {N_("The PC"), N_("Connect it to the box with a cable if you can.")},
    {N_("The Vita"), NULL},   /* depends on its settings: vita_text() */
    {N_("Sessions"), N_("They say what went wrong. A lower bitrate often helps.")}}},
  {N_("About"), {{NULL, NULL}}},
};
#define TOPIC_COUNT ((int)(sizeof(k_topics) / sizeof(k_topics[0])))
#define TOPIC_ABOUT (TOPIC_COUNT - 1)

static int wifi_power_save = -1, bluetooth = -1;   /* 1 on, 0 off, -1 not known */
static kit_list list = {.count = TOPIC_COUNT, .row_h = K_ROW_H, .step = K_ROW_STEP, .x = K_X, .y = K_TOP, .w = K_LIST_W,
                        .h = K_LIST_H};

static void enter(void) {
  wifi_power_save = vitapower_wifi_power_save();
  bluetooth = vitapower_bluetooth();
}

/* What to change in the Vita's own settings, if anything. */
static const char *vita_text(bool *warn) {
  *warn = true;
  if (wifi_power_save == 1)
    return tr("Its Wi-Fi power save is on and adds delay: Settings, Power Save Settings.");
  if (bluetooth == 1)
    return tr("Its Bluetooth is on and can disturb the Wi-Fi: turn it off if you do not use it.");
  *warn = false;
  return tr("Nothing to change: Wi-Fi power save and Bluetooth are off.");
}

#define ZONE_UPDATE 100

static float about_text(float x, float w, bool shown) {
  static const struct { const char *text; int lines; } k_about[] = {
    {N_("Free software (GPL): github.com/LouisF37/VitaMoon"), 2},
    {N_("From vita-moonlight (xyzz) and Moonlight Embedded (Iwan Timmer)."), 3},
    {N_("Ideas from VitaRPS5 (Mauricio), juanjsebgarcia, dubleyu, NowaLone and alex4580."), 4},
    {N_("Not affiliated with Moonlight, Sunshine or Sony."), 2},
  };
  float y = K_TOP + 152 - 9;
  for (int i = 0; i < 4; i++) {
    const char *text = tr(k_about[i].text);
    if (shown)
      kit_text(x, y + 9, TS_SMALL, i < 3 ? TH_TEXT2 : TH_TEXT3, text, (int)w, k_about[i].lines, 20);
    y = kit_text_end(y + 9, TS_SMALL, text, (int)w, k_about[i].lines, 20);
  }
  return y;
}

static void draw_about(float x, float w) {
  char line[96];
  theme_text(x, K_TOP + 68, TH_ACCENT, TS_BODY, VERSION_TEXT);
  const char *news = update_known();
  if (news)
    snprintf(line, sizeof(line), tr("Update to %s"), news);
  else
    snprintf(line, sizeof(line), "%s", tr("Look for an update"));
  kit_button(ZONE_UPDATE, x, K_TOP + 84, 38, NULL, line, true, false);
  about_text(x, w, true);
}

/* The steps of an explanation, one under the other; returns the baseline that
 * would come after the last. */
static float steps_text(const topic *t, float x, float w, bool shown) {
  float y = K_TOP + 64, end = y;
  for (int i = 0; i < 5 && t->steps[i].title; i++) {
    bool warn = false;
    const char *text = t->steps[i].text ? tr(t->steps[i].text) : vita_text(&warn);
    if (shown) {
      kit_step(x, y + 13, i + 1);
      theme_text_fit(x + 38, y + 18, TH_TEXT, TS_HINT, tr(t->steps[i].title), (int)w - 38);
      kit_text(x + 38, y + 38, TS_SMALL, warn ? TH_WARN : TH_TEXT3, text, (int)w - 38, 3, 18);
    }
    end = kit_text_end(y + 38, TS_SMALL, text, (int)w - 38, 3, 18);
    y = end + 1;
  }
  return end;
}

static void draw(bool on) {
  kit_list_begin(&list);
  for (int i = 0; i < list.count; i++) {
    kit_row_look look = {.label = tr(k_topics[i].name), .on = on && i == list.at};
    kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
  }
  kit_list_end(&list);

  const float x = K_CARD_X + K_CARD_PAD, w = K_CARD_W - 2 * K_CARD_PAD;
  const topic *t = &k_topics[list.at];
  bool about = list.at == TOPIC_ABOUT;
  kit_card(K_TOP, about ? about_text(x, w, false) : steps_text(t, x, w, false));
  theme_text_fit(x, K_TOP + 38, TH_TEXT, TS_LEAD, tr(t->name), (int)w);
  if (about)
    draw_about(x, w);
  else
    steps_text(t, x, w, true);
}

static bool act(const kit_input *in, bool first) {
  kit_list_move(&list, in->pressed);
  bool again = shell_touch(in, first, list.count, &list.at);
  if (list.at == TOPIC_ABOUT && (again || in->tap == ZONE_UPDATE || kit_confirm(in)))
    update_screen();
  return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
}

static int hints(theme_hint_item *out) {
  int n = 0;
  out[n++] = (theme_hint_item){theme_cancel_glyph(), tr("Menu")};
  if (list.at == TOPIC_ABOUT)   /* last: the other one keeps its place */
    out[n++] = (theme_hint_item){theme_confirm_glyph(), update_known() ? tr("Update") : tr("Look for an update")};
  return n;
}

const section section_help = {"help", enter, NULL, draw, act, hints};
