/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The report of a session on a phone: a QR code that opens a small page of the
 * Vita (../report.h), closed with this screen.
 */
#include "guilib.h"
#include "preview_hooks.h"
#include "say.h"
#include "shell.h"
#include "../i18n.h"
#include "../log.h"
#include "../report.h"

#include "qrcodegen.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/net/netctl.h>

#include <stdio.h>
#include <string.h>

#define QR_VERSION 6                 /* the largest: 41 squares; an address takes 29 */
#define QR_BOX     280
#define QR_X       (K_RIGHT - QR_BOX)
#define QR_Y       136

static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
static bool have_code;
static char title[160], when[128];

static void make_code(const char *text) {
  uint8_t work[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION)];
  have_code = qrcodegen_encodeText(text, work, code, qrcodegen_Ecc_MEDIUM, 1, QR_VERSION, qrcodegen_Mask_AUTO, true);
}

/* Dark on white, whatever the theme: what a camera reads best. */
static void draw_code(void) {
  theme_rounded_rect(QR_X, QR_Y, QR_BOX, QR_BOX, 14, RGBA8(255, 255, 255, 255));
  if (!have_code)
    return;
  int size = qrcodegen_getSize(code), dot = QR_BOX / (size + 6);   /* whole pixels, three squares of margin at least */
  float left = QR_X + (QR_BOX - size * dot) / 2, top = QR_Y + (QR_BOX - size * dot) / 2;
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      int run = 0;
      while (x + run < size && qrcodegen_getModule(code, x + run, y))
        run++;
      if (run)
        theme_rect(left + x * dot, top + y * dot, run * dot, dot, RGBA8(12, 12, 14, 255));
      x += run;
    }
  }
}

static void draw_steps(report_state state) {
  const char *const steps[3] = {tr("The phone on the Vita's Wi-Fi"), tr("Point its camera at the code"),
                                tr("On the page, Download the report")};
  int done = state == REPORT_SENT ? 3 : state == REPORT_OPENED ? 2 : 0;
  for (int i = 0; i < 3; i++) {
    float cy = 176 + i * 46;
    if (i < done)
      kit_icon(ICON_CHECK, K_PAGE_X + 13, cy, ICON_SMALL, TH_OK);
    else
      kit_step(K_PAGE_X, cy, i + 1);
    theme_text_fit(K_PAGE_X + 40, cy + 6, TH_TEXT, TS_BODY, steps[i], QR_X - K_PAGE_X - 64);
  }
  const char *note = state == REPORT_SENT ? tr("Sent. You can take it again, or close this page.")
                                          : tr("Some Wi-Fi, in hotels for example, keep the devices apart. The page then does not open: "
                                               "connect the Vita to the phone's hotspot.");
  kit_text(K_PAGE_X, 330, TS_SMALL, state == REPORT_SENT ? TH_OK : TH_TEXT3, note, QR_X - K_PAGE_X - 30, 4, 20);
  theme_text_center(QR_X + QR_BOX / 2.0f, QR_Y + QR_BOX + 26, TH_TEXT3, TS_SMALL, report_address() + strlen("http://"));
}

static void draw_page(report_state state) {
  theme_topbar(NULL);
  theme_text_fit(K_PAGE_X, 84, TH_TEXT, TS_LEAD, title, K_PAGE_W);
  theme_text_fit(K_PAGE_X, 108, TH_TEXT3, TS_HINT, when, K_PAGE_W);
  if (state == REPORT_PREPARING) {
    theme_text(K_PAGE_X, 176, TH_TEXT2, TS_BODY, tr("Preparing the report..."));
  } else {
    draw_steps(state);
    draw_code();
  }
  const theme_hint_item hint = {theme_cancel_glyph(), tr("Close")};
  kit_hints(&hint, 1, K_PAGE_X);
}

void report_screen(const session_entry *s, const char *next) {
  SceNetCtlInfo own;
  int state = 0;
  if (sceNetCtlInetGetState(&state) < 0 || state != SCE_NETCTL_STATE_CONNECTED ||
      sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &own) < 0) {
    kit_error(tr("The Vita is not on a Wi-Fi"), "%s", tr("Connect it, then try again: the phone reads the report over the Wi-Fi."));
    return;
  }
  char day[64];
  say_when(s->when, day, sizeof(day));
  snprintf(title, sizeof(title), "%s", tr("The report on your phone"));
  snprintf(when, sizeof(when), "%.60s \xC2\xB7 %.60s", s->name, day);
  have_code = false;
  if (!report_start(s, next, own.ip_address)) {
    kit_error(tr("The report could not be prepared"), "%s", tr("The Vita is short of memory: close VitaMoon and open it again."));
    return;
  }
  PREVIEW_SCREEN("report");
  gui_touch_reset();
  for (;;) {
    report_state now = report_get_state();
    if (now == REPORT_NO_FILES || now == REPORT_NO_NETWORK)
      break;
    if (now != REPORT_PREPARING && !have_code)
      make_code(report_address());
    kit_begin();
    draw_page(now);
    kit_end();
    kit_input in;
    kit_read(&in);
    if (kit_cancel(&in))
      break;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);   /* awake while the phone is being taken out */
  }
  report_state last = report_get_state();
  report_stop();
  if (last == REPORT_NO_FILES)
    kit_error(tr("This session has no files any more"), "%s", tr("The Vita keeps those of the last 100 streams."));
  else if (last == REPORT_NO_NETWORK)
    kit_error(tr("The report could not be prepared"), "%s", tr("No port is free on the Vita: close VitaMoon and open it again."));
  gui_touch_reset();
}
