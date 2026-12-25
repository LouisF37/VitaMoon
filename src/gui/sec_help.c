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
#include "../new_version.h"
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
    {N_("Sunshine on the PC"), N_("Free: app.lizardbyte.dev/Sunshine. Install it and leave it running.")},
    {N_("PC, then Add a PC"), N_("VitaMoon finds it on your network. You can also type its address.")},
    {N_("The code"), N_("Type it in Sunshine's page on the PC, PIN tab. Once is enough.")},
    {N_("The test"), N_("VitaMoon measures the connection and chooses the settings.")}}},
  {N_("Add games"), {
    {N_("Sunshine's page"), N_("On the PC: https://localhost:47990, Applications, Add New.")},
    {N_("The game"), N_("Its name, then steam://rungameid/ and its number in Detached Commands.")},
    {N_("Its cover"), N_("Find Cover, then Save. The number is in the address of its Steam page.")},
    {N_("On the Vita"), N_("The game shows up in Games by itself, within a minute.")}}},
  {N_("During the game"), {
    {N_("In-game menu"), N_("L + R + SELECT, or three fingers on the screen")},
    {N_("Pause"), N_("START + L + R. The game stays open on the PC.")},
    {N_("Keyboard"), N_("START + left, or from the in-game menu")},
    {N_("Quit the game"), N_("In-game menu, then Quit the game")}}},
  {N_("Play away"), {
    {N_("At home first"), N_("Play once at home: VitaMoon keeps the Internet address of your PC.")},
    {N_("The box"), N_("Open to the PC: TCP 47984, 47989, 48010 and UDP 47998 to 48000.")},
    {N_("Away"), N_("Settings, General, Connection: Away. VitaMoon offers it when needed.")},
    {N_("A PC that stays on"), N_("It cannot be woken up from the Internet.")}}},
  {N_("Stutter and delay"), {
    {N_("The Wi-Fi"), N_("The Vita only knows 2.4 GHz: play close to the box, on a quiet channel.")},
    {N_("The PC"), N_("Connect it to the box with a cable if you can.")},
    {N_("The Vita"), NULL},   /* depends on its settings: vita_text() */
    {N_("Sessions"), N_("They say what went wrong. A lower bitrate often helps.")}}},
  {N_("About"), {{NULL, NULL}}},
};
#define TOPIC_COUNT ((int)(sizeof(k_topics) / sizeof(k_topics[0])))
#define TOPIC_ABOUT (TOPIC_COUNT - 1)

static int wifi_power_save = -1, bluetooth = -1;   /* 1 on, 0 off, -1 not known */
static kit_list list = {.count = TOPIC_COUNT, .row_h = K_ROW_H, .step = K_ROW_STEP, .x = K_X, .y = K_TOP, .w = K_LIST_W,
                        .h = K_CARD_H};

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

static void draw_about(float x, float w) {
  char line[96];
  snprintf(line, sizeof(line), "%s", VERSION_TEXT);
  theme_text(x, K_TOP + 70, TH_ACCENT, TS_BODY, line);
  const char *news = new_version_available();
  if (news) {
    snprintf(line, sizeof(line), tr("Version %s is out"), news);
    kit_tag(x + theme_text_width(TS_BODY, VERSION_TEXT) + 12, K_TOP + 64, line, TH_ACCENT);
  }
  float y = kit_text(x, K_TOP + 104, TS_SMALL, TH_TEXT2,
                     tr("Free software (GPL). Every version and its story: github.com/LouisF37/VitaMoon"),
                     (int)w, 4, 21);
  y = kit_text(x, y + 12, TS_SMALL, TH_TEXT2,
               tr("Born from vita-moonlight, by xyzz and its contributors, and from Moonlight Embedded, by Iwan Timmer."),
               (int)w, 4, 21);
  y = kit_text(x, y + 12, TS_SMALL, TH_TEXT2,
               tr("With ideas from VitaRPS5 (Mauricio), and from the versions by juanjsebgarcia, dubleyu, NowaLone and alex4580."),
               (int)w, 4, 21);
  kit_text(x, y + 12, TS_SMALL, TH_TEXT3, tr("Not affiliated with Moonlight, Sunshine or Sony."), (int)w, 2, 21);
}

static void draw(bool on) {
  kit_title(tr("Help"));
  kit_list_begin(&list);
  for (int i = 0; i < list.count; i++) {
    kit_row_look look = {.label = tr(k_topics[i].name), .on = on && i == list.at};
    kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
  }
  kit_list_end(&list);

  const float x = K_CARD_X + 20, w = K_CARD_W - 40;
  const topic *t = &k_topics[list.at];
  kit_panel(K_CARD_X, K_TOP, K_CARD_W, K_CARD_H, 14);
  theme_text_fit(x, K_TOP + 38, TH_TEXT, TS_LEAD, tr(t->name), (int)w);
  if (list.at == TOPIC_ABOUT) {
    draw_about(x, w);
    return;
  }
  for (int i = 0; i < 5 && t->steps[i].title; i++) {
    float y = K_TOP + 64 + i * 79;
    bool warn = false;
    const char *text = t->steps[i].text ? tr(t->steps[i].text) : vita_text(&warn);
    kit_step(x, y + 13, i + 1);
    theme_text_fit(x + 38, y + 18, TH_TEXT, TS_HINT, tr(t->steps[i].title), (int)w - 38);
    kit_text(x + 38, y + 38, TS_SMALL, warn ? TH_WARN : TH_TEXT3, text, (int)w - 38, 2, 18);
  }
}

static bool act(const kit_input *in, bool first) {
  kit_list_move(&list, in->pressed);
  shell_touch(in, first, list.count, &list.at);
  return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
}

static int hints(theme_hint_item *out) {
  out[0] = (theme_hint_item){theme_cancel_glyph(), tr("Menu")};
  return 1;
}

const section section_help = {"help", enter, NULL, draw, act, hints};
