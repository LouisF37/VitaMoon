/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The page that updates VitaMoon (Help > About): what is new, the download, the
 * installation, then the new version starts. The moon waxes with it, as it does
 * when a game starts. ../update.h does the work.
 */
#include "games.h"
#include "guilib.h"
#include "moon.h"
#include "play.h"
#include "preview_hooks.h"
#include "say.h"
#include "shell.h"
#include "../config.h"
#include "../i18n.h"
#include "../log.h"
#include "../update.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <psp2/shellutil.h>

#include <stdio.h>
#include <string.h>

#define TEXT_X 372
#define TEXT_W (K_RIGHT - TEXT_X)
#define BUTTON_Y 420

/* " · 23 GB free", asked of the card once a second at most. */
static void add_room(char *out, size_t n) {
  static SceUInt64 asked;
  static unsigned left;
  static bool known;
  SceUInt64 now = sceKernelGetProcessTimeWide();
  if (!asked || now - asked > 1000000) {
    unsigned needed;
    known = update_room(&left, &needed);
    asked = now;
  }
  size_t at = strlen(out);
  if (known && left >= 1000)
    snprintf(out + at, n - at, tr(" \xC2\xB7 %u GB free"), left / 1000);
  else if (known)
    snprintf(out + at, n - at, tr(" \xC2\xB7 %u MB free"), left);
}

static float shown;                  /* the moon and the bar follow the real progress */

static void say_megabytes(uint32_t bytes, char *out, size_t n) {
  say_tenths((int)((bytes + 50000) / 100000), out, n);
}

/* What went wrong, and what can be done. */
static const char *failure_text(void) {
  switch (update_why()) {
    case UPDATE_NOT_SAFE:
      return tr("GitHub's identity could not be checked. Look at the date and time of the Vita first: a wrong date is the usual cause.");
    case UPDATE_ODD_ANSWER:
      return tr("Something else answered in the place of GitHub. Some Wi-Fi, in hotels for example, ask you to sign in first.");
    case UPDATE_CARD_FULL: {
      static char text[200];
      unsigned left = 0, needed = 0;
      if (!update_room(&left, &needed))
        return tr("The card could not take the new files. Nothing has changed on the Vita.");
      snprintf(text, sizeof(text), tr("The card has %u MB free, and the update needs %u for a moment. Nothing has changed on the Vita."),
               left, needed);
      return text;
    }
    case UPDATE_CUT: return tr("The download stopped on the way. Nothing has changed on the Vita.");
    case UPDATE_DAMAGED: return tr("The file received is not the one that was published: it was thrown away. Nothing has changed on the Vita.");
    case UPDATE_NOT_WRITTEN:
      return tr("Some files could not be put in place. Close VitaMoon and open it again: it finishes the update. If it does not open, install the file of ux0:data/vitamoon/update with VitaShell.");
    case UPDATE_PUT_BACK:
      return tr("Some files could not be put in place. The version you had was put back, whole. Your games and settings are unchanged.");
    default: return tr("GitHub does not answer. Check that the Vita has access to the Internet.");
  }
}

typedef struct {
  const char *label[2];
  int count, at;
} buttons;

static void draw(update_state state, const buttons *b) {
  const update_offer *o = update_offered();
  char title[128], sub[128] = "", size[32], done[32];
  const char *text = NULL;
  float want = 0;
  theme_topbar(NULL);
  switch (state) {
    case UPDATE_LATEST:
      snprintf(title, sizeof(title), "%s", tr("VitaMoon is up to date"));
      snprintf(sub, sizeof(sub), tr("%s is the latest version"), VERSION_TEXT);
      want = 1;
      break;
    case UPDATE_OFFERED:
    case UPDATE_READY:
      snprintf(title, sizeof(title), "VitaMoon %s", o->version);
      say_megabytes(o->size, size, sizeof(size));
      snprintf(sub, sizeof(sub), tr("You have %s \xC2\xB7 %s MB to download"), VERSION_TEXT, size);
      add_room(sub, sizeof(sub));
      text = o->notes;
      break;
    case UPDATE_DOWNLOADING: {
      snprintf(title, sizeof(title), "VitaMoon %s", o->version);
      float part = update_progress();
      say_megabytes((uint32_t)(part * (float)o->size), done, sizeof(done));
      say_megabytes(o->size, size, sizeof(size));
      snprintf(sub, sizeof(sub), tr("Downloading: %s of %s MB"), done, size);
      want = part * 0.7f;
      break;
    }
    case UPDATE_INSTALLING:
      snprintf(title, sizeof(title), "VitaMoon %s", o->version);
      snprintf(sub, sizeof(sub), "%s", tr("Installing. Do not turn the Vita off."));
      want = 0.7f + update_progress() * 0.3f;
      break;
    case UPDATE_INSTALLED:
      snprintf(title, sizeof(title), "VitaMoon %s", o->version);
      snprintf(sub, sizeof(sub), "%s", tr("Installed. VitaMoon opens again by itself."));
      want = 1;
      break;
    case UPDATE_FAILED:
      snprintf(title, sizeof(title), "%s", tr("The update did not go through"));
      text = failure_text();
      break;
    default:
      snprintf(title, sizeof(title), "%s", tr("Looking for a new version..."));
      snprintf(sub, sizeof(sub), "github.com/LouisF37/VitaMoon");
      break;
  }
  shown = state == UPDATE_FAILED ? 0 : config.transitions ? shown + (want - shown) * 0.2f : want;
  guilib_draw_moon(moon_phase((unsigned)(shown * 1000), 1000), 188, 198, 1.0f, 1.0f);
  theme_text_fit(TEXT_X, 176, TH_TEXT, TS_TITLE, title, TEXT_W);
  theme_text_fit(TEXT_X, 206, TH_TEXT3, TS_HINT, sub, TEXT_W);
  if (state == UPDATE_DOWNLOADING || state == UPDATE_INSTALLING || state == UPDATE_INSTALLED)
    kit_bar(TEXT_X, 236, 400, 4, shown);
  if (text)
    kit_text(TEXT_X, 206 + (sub[0] ? 32 : 0), TS_HINT, TH_TEXT2, text, TEXT_W - 24, 8, 23);

  float x = TEXT_X;
  for (int i = 0; i < b->count; i++)
    x += kit_button(i, x, BUTTON_Y, 40, NULL, b->label[i], i == b->count - 1, i == b->at) + 12;
  theme_hint_item hints[2];
  int n = 0;
  if (b->count)
    hints[n++] = (theme_hint_item){theme_confirm_glyph(), tr("Choose")};
  if (state != UPDATE_INSTALLING && state != UPDATE_INSTALLED)
    hints[n++] = (theme_hint_item){theme_cancel_glyph(), b->count ? tr("Close") : tr("Cancel")};
  kit_hints(hints, n, TEXT_X);
}

static buttons buttons_of(update_state state) {
  buttons b = {.count = 0};
  if (state == UPDATE_LATEST)
    b = (buttons){{tr("Close")}, 1, 0};
  else if (state == UPDATE_OFFERED)
    b = (buttons){{tr("Later"), tr("Update")}, 2, 1};
  else if (state == UPDATE_FAILED)
    b = (buttons){{tr("Close"), tr("Try again")}, 2, 1};
  return b;
}

/* Whether the installation can start now; says why when it cannot. */
static bool can_install(void) {
  if (play_paused()) {
    kit_error(tr("A game is paused"), "%s", tr("VitaMoon closes for a moment to update. Quit the game first, then come back here."));
    return false;
  }
  if (scePowerGetBatteryLifePercent() < 10 && !scePowerIsBatteryCharging()) {
    kit_error(tr("The battery is too low"), "%s", tr("Plug the Vita in first: it must not go off during the update."));
    return false;
  }
  return true;
}

void update_screen(void) {
  update_ask();
  PREVIEW_SCREEN("update");
  LOGI("update", "asked for from the menus");
  update_state state = UPDATE_ASKING;
  buttons b = buttons_of(state);
  bool locked = false;
  shown = 0;
  gui_touch_reset();
  kit_select_jump();
  for (;;) {
    update_state now = update_get_state();
    if (now == UPDATE_READY) {   /* straight on: the user has said yes already */
      sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
      locked = true;
      update_install();
      now = UPDATE_INSTALLING;
    }
    if (now != state) {
      state = now;
      b = buttons_of(state);
      kit_select_jump();
      if (state == UPDATE_OFFERED || state == UPDATE_LATEST || state == UPDATE_INSTALLED)
        ui_sound(SOUND_DONE);
      else if (state == UPDATE_FAILED)
        ui_sound(SOUND_WARN);
    }
    if (locked && state != UPDATE_INSTALLING && state != UPDATE_INSTALLED) {
      sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
      locked = false;
    }
    kit_begin();
    draw(state, &b);
    kit_end();
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    if (state == UPDATE_INSTALLED) {
      static int frames = 0;
      if (++frames < 45)   /* long enough to be read */
        continue;
      ui_sound_stop();
      games_update_stop();   /* nothing half written when the program changes */
      update_restart();
      sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
      kit_error(tr("The new version is installed"), "%s", tr("Close VitaMoon and open it again to use it."));
      break;
    }
    kit_input in;
    kit_read(&in);
    if (state == UPDATE_INSTALLING)
      continue;
    if ((in.pressed & SCE_CTRL_LEFT) && b.at > 0) b.at--;
    if ((in.pressed & SCE_CTRL_RIGHT) && b.at < b.count - 1) b.at++;
    int chosen = in.tap >= 0 && in.tap < b.count ? in.tap : b.count && kit_confirm(&in) ? b.at : -1;
    if (kit_cancel(&in) || (chosen >= 0 && chosen < b.count - 1) || (chosen == 0 && state == UPDATE_LATEST))
      break;
    if (chosen < 0)
      continue;
    if (state == UPDATE_FAILED)
      update_ask();
    else if (can_install())
      update_download();
    gui_touch_reset();
  }
  update_stop();
  gui_touch_reset();
}
