/*
 * In-game quick menu (quickmenu.h): drawing and actions. The state machine is
 * in quickmenu_logic.h. The input thread owns the state; the display thread
 * only reads the copy published after each sample.
 */
#include "../log.h"
#include "quickmenu.h"
#include "quickmenu_logic.h"
#include "theme.h"
#include "guilib.h"
#include "gamesay.h"
#include "netwarn.h"
#include "say.h"
#include "settings.h"
#include "../config.h"
#include "../connection.h"
#include "../debug.h"
#include "../i18n.h"
#include "../keyboardsystem.h"
#include "../video/latency_test.h"
#include "../video/stream_stats.h"
#include "../video/frame_trace.h"
#include "../video/vita.h"

#include <Limelight.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/kernel/processmgr.h>

#include <stdio.h>
#include <string.h>

static qm_state st;
static qm_fingers fingers;
static uint64_t opened_us;   /* LiGetMicroseconds() when the menu opened (markers) */

/* What the display thread draws, published by the input thread. */
static volatile bool shown_open = false;
static volatile int shown_selected = 0;
static volatile bool shown_confirm_quit = false;
static volatile int shown_page = QM_PAGE_MAIN;

/* Requests for the menu thread. */
static volatile bool quit_request = false;
static volatile bool restart_request = false;
static volatile bool config_changed = false;

/* The names in the header, already cut to their width (quickmenu_set_context). */
static char host_name[64] = "";
static char game_name[128] = "";
#define NAME_W (QM_W - 40)

void quickmenu_set_context(const char *host, const char *game) {
  // Called on the menu thread before the stream: the names the menu will draw
  // over the game are cut to its width and their glyphs rendered here, so that
  // the display thread only draws them during play.
  theme_ellipsize(TS_LEAD, game && game[0] ? game : tr("Game"), NAME_W, game_name, sizeof(game_name));
  theme_ellipsize(TS_SMALL, host ? host : "", 150, host_name, sizeof(host_name));
  theme_prepare_text(TS_LEAD, game_name);
  theme_prepare_text(TS_LEAD, tr("Measuring tools"));
  // The characters of what changes during play, rendered here too. Every other
  // text of the menu uses the characters of the start-up (prewarm.h).
  char sample[200];
  snprintf(sample, sizeof(sample), "%s 0123456789 \xC2\xB7 %s %s %%:", host_name, tr("%u min"), tr("Good connection"));
  theme_prepare_text(TS_SMALL, sample);
  gamesay_prepare();
  netwarn_prepare_text();   // the connection warning, drawn over the game (video/vita.c)
  latency_test_prepare_text();
}

/* Second line of the header: the PC, how long this stream has been running,
 * how it holds. */
static void header_info(char *out, size_t n) {
  char played[32];
  say_length(stream_stats_elapsed_s(), played, sizeof(played));
  session_rating r = stream_stats_rating();
  if (r != SESSION_UNRATED)
    snprintf(out, n, "%s \xC2\xB7 %s \xC2\xB7 %s", host_name, played, say_connection(r));
  else
    snprintf(out, n, "%s \xC2\xB7 %s", host_name, played);
}

/* Battery and time, at the bottom. Display thread; read every 5 s. */
static void battery_and_time(char *out, size_t n) {
  static uint64_t read_at = 0;
  static int battery = 0;
  static SceDateTime clock;
  uint64_t now = sceKernelGetProcessTimeWide();
  if (read_at == 0 || now - read_at > 5000000) {
    read_at = now;
    battery = scePowerGetBatteryLifePercent();
    sceRtcGetCurrentClockLocalTime(&clock);
  }
  snprintf(out, n, "%d %% \xC2\xB7 %02d:%02d", battery < 0 ? 0 : battery > 100 ? 100 : battery, clock.hour, clock.minute);
}

static void publish(void) {
  shown_page = st.page;
  shown_selected = st.selected;
  shown_confirm_quit = st.confirm_quit;
  shown_open = st.open;
}

void quickmenu_reset(void) {
  /* a stream starts or resumes: what was asked for in the one before is over */
  quit_request = restart_request = false;
  memset(&st, 0, sizeof(st));
  publish();
}

bool quickmenu_handle_input(uint32_t buttons, quickmenu_touch touch) {
  const qm_touch t = {touch.fingers, touch.x, touch.y, LiGetMicroseconds()};
  bool three = qm_three_fingers(&fingers, &t);
  if (!st.open && !st.wait_release && (qm_combo(buttons) || three)) {
    qm_open(&st, buttons);
    opened_us = t.now_us;
    LOGI("menu", "quick menu opened%s", three ? " (three fingers)" : "");
  }
  if (st.open) {
    qm_action action = qm_input(&st, buttons, config.btn_confirm, config.btn_cancel);
    if (action == QM_ACT_NONE)
      action = qm_touched(&st, &t);
    publish();
    switch (action) {
      case QM_ACT_CLOSE:
        LOGI("menu", "quick menu: back to the game");
        break;
      case QM_ACT_NEXT_STATS:
        config.stats_level = config.stats_level >= STATS_FULL ? STATS_NONE : config.stats_level + 1;
        config_changed = true;
        break;
      case QM_ACT_TOGGLE_DISPLAY: {
        // Smooth or Low latency, at once; marked in the statistics, so that a
        // session can compare both, and kept for the next streams.
        int mode = config.display_mode == DISPLAY_MODE_LOW_LATENCY ? DISPLAY_MODE_SMOOTH : DISPLAY_MODE_LOW_LATENCY;
        LOGI("menu", "quick menu: display %s", mode == DISPLAY_MODE_SMOOTH ? "Smooth" : "Low latency");
        config.display_mode = mode;
        config_changed = true;
        vitavideo_request_display_mode(mode);
        stream_stats_mark(LiGetMicroseconds());
        break;
      }
      case QM_ACT_KEYBOARD:
        LOGI("menu", "quick menu: keyboard");
        keyboardsystem_open_keyboard();
        break;
      case QM_ACT_LATENCY:
        latency_test_toggle();
        break;
      case QM_ACT_MARK:
        stream_stats_mark(opened_us);
        break;
      case QM_ACT_TRACE:
        frame_trace_toggle();
        break;
      case QM_ACT_RESTART:
        // The menu thread, which waits for the stream to end, starts it again.
        LOGI("menu", "quick menu: restart the connection");
        restart_request = true;
        connection_minimize();
        break;
      case QM_ACT_PAUSE:
        LOGI("menu", "quick menu: pause");
        connection_minimize();
        break;
      case QM_ACT_QUIT:
        LOGI("menu", "quick menu: quit the game");
        quit_request = true;
        connection_minimize();
        break;
      default:
        break;
    }
  }
  bool blocks = qm_blocks(&st, buttons, touch.fingers);
  publish();
  return blocks;
}

bool quickmenu_is_open(void) {
  return shown_open;
}

bool quickmenu_take_quit_request(void) {
  bool r = quit_request;
  quit_request = false;
  return r;
}

bool quickmenu_take_restart_request(void) {
  bool r = restart_request;
  restart_request = false;
  return r;
}

bool quickmenu_take_config_changed(void) {
  bool r = config_changed;
  config_changed = false;
  return r;
}

/* ---------------- drawing ---------------- */

static const char *row_label(qm_row row, bool confirm_quit, char *buf, size_t n) {
  switch (row) {
    case QM_RESUME: return tr("Resume");
    case QM_DISPLAY: return tr("Display");
    case QM_STATS: return tr("Statistics");
    case QM_KEYBOARD: return tr("Keyboard");
    case QM_RESTART: return tr("Restart the connection");
    case QM_TOOLS: return tr("Measuring tools");
    case QM_LATENCY: return latency_test_running() ? tr("Stop the delay test") : tr("Measure the delay (test page)");
    case QM_MARK: return tr("Mark this moment");
    case QM_TRACE:
      if (frame_trace_active()) {
        int left = (int)frame_trace_seconds_left();
        snprintf(buf, n, tr("Stop the trace (%d:%02d left)"), left / 60, left % 60);
        return buf;
      }
      return tr("Trace every picture for 5 min");
    case QM_PAUSE: return tr("Pause, back to the menus");
    case QM_QUIT: return confirm_quit ? tr("Press again to quit") : tr("Quit the game");
  }
  return "";
}

static const char *row_value(qm_row row) {
  switch (row) {
    case QM_DISPLAY: return settings_display_name(config.display_mode);
    case QM_STATS: return config.stats_level == STATS_FULL ? tr("Full") : config.stats_level == STATS_LIGHT ? tr("Light") : tr("Off");
    default: return NULL;
  }
}

void quickmenu_draw(void) {
  if (!shown_open)
    return;
  int selected = shown_selected;
  qm_page page = shown_page;
  bool confirm_quit = shown_confirm_quit;

  theme_set_alpha(1.0f);
  theme_rect(0, 0, WIDTH, HEIGHT, theme_alpha(TH_INK, 90));   /* the game, dimmed a little */
  theme_rounded_rect(QM_X, QM_Y, QM_W, QM_H, 16, theme_alpha(th_pal.panel, 243));
  theme_rounded_outline(QM_X, QM_Y, QM_W, QM_H, 16, RGBA8(255, 255, 255, 34));
  theme_text(QM_X + 20, QM_Y + 34, TH_TEXT, TS_LEAD, page == QM_PAGE_TOOLS ? tr("Measuring tools") : game_name);
  char info[192];
  if (page == QM_PAGE_TOOLS)
    snprintf(info, sizeof(info), "%s", tr("For the figures of the stats folder"));
  else
    header_info(info, sizeof(info));
  theme_text_fit(QM_X + 20, QM_Y + 56, TH_TEXT3, TS_SMALL, info, NAME_W);

  const qm_row *rows;
  int count = qm_rows(page, &rows);
  const int x = QM_X + 12, w = QM_W - 24, right = x + w - 16;
  for (int i = 0; i < count; i++) {
    float y = qm_row_y(page, i), cy = y + QM_ROW_H / 2.0f;
    if (rows[i] == QM_PAUSE)
      theme_rect(x + 16, y - QM_GAP - 1, w - 32, 1, TH_DIVIDER);
    if (i == selected)
      theme_rounded_rect(x, y, w, QM_ROW_H, 10, RGBA8(255, 255, 255, 30));
    char buf[96];
    const char *label = row_label(rows[i], confirm_quit, buf, sizeof(buf));
    const char *value = row_value(rows[i]);
    int label_max = w - 32;
    if (value) {
      theme_text_right(right, cy + theme_text_middle(TS_HINT), TH_TEXT2, TS_HINT, value);
      label_max -= theme_text_width(TS_HINT, value) + 12;
    } else if (rows[i] == QM_TOOLS) {
      theme_chevron(right - 4, cy, 5.0f, 1, TH_TEXT3);
      label_max -= 20;
    }
    theme_text_fit(x + 16, cy + theme_text_middle(TS_BODY), rows[i] != QM_QUIT ? TH_TEXT : confirm_quit ? TH_WARN : TH_ERR, TS_BODY,
                   label, label_max);
    if (i == selected)
      theme_rounded_frame(x - 4, y - 4, w + 8, QM_ROW_H + 8, 14, 2.0f, TH_TEXT);
  }

  const float base = QM_Y + QM_H - 18;
  const theme_hint_item hints[2] = {
    {theme_confirm_glyph(), tr("Choose")},
    {theme_cancel_glyph(), page == QM_PAGE_TOOLS ? tr("Back") : tr("Close")},
  };
  float hx = QM_X + 28;
  for (int i = 0; i < 2; i++) {
    int gw = theme_glyph_width(hints[i].glyph);
    theme_glyph(hints[i].glyph, hx + gw / 2.0f, base - 5);
    theme_text(hx + gw + 8, base, TH_TEXT2, TS_SMALL, hints[i].label);
    hx += gw + 8 + theme_text_width(TS_SMALL, hints[i].label) + 18;
  }
  char status[32];
  battery_and_time(status, sizeof(status));
  theme_text_right(QM_X + QM_W - 24, base, TH_TEXT3, TS_SMALL, status);
}
