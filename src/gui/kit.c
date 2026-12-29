/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The parts every screen is made of; see kit.h.
 */
#include "kit.h"
#include "guilib.h"
#include "preview_hooks.h"
#include "sound.h"
#include "../config.h"
#include "../i18n.h"

#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/processmgr.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------- input ---------------- */

#define ZONE_MAX 96
typedef struct {
  int id;
  float x, y, w, h;
} zone;

static unsigned frame_number = 2;
static zone zones[ZONE_MAX];
static int zone_count = 0;

static bool ghost = false;

void kit_ghost(bool on) {
  ghost = on;
}

void kit_zone(int id, float x, float y, float w, float h) {
  if (!ghost && zone_count < ZONE_MAX)
    zones[zone_count++] = (zone){id, x, y, w, h};
}

/* The one drawn last is on top. */
static int zone_at(int x, int y) {
  for (int i = zone_count - 1; i >= 0; i--)
    if (x >= zones[i].x && x < zones[i].x + zones[i].w && y >= zones[i].y && y < zones[i].y + zones[i].h)
      return zones[i].id;
  return -1;
}

#define ARROWS (SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT)
#define SLIDE_STEP 56   /* a finger that moves this far moves the selection by one row */

/* A finger sliding on the content: one arrow per SLIDE_STEP px. */
static unsigned slide(const SceTouchData *touch) {
  static bool down = false;
  static int anchor = 0;
  if (touch->reportNum != 1) {
    down = false;
    return 0;
  }
  int x = touch->report[0].x * WIDTH / 1920, y = touch->report[0].y * HEIGHT / 1088;
  if (!down) {
    down = x >= K_RULE_X;
    anchor = y;
    return 0;
  }
  if (y <= anchor - SLIDE_STEP) {
    anchor -= SLIDE_STEP;
    return SCE_CTRL_DOWN;
  }
  if (y >= anchor + SLIDE_STEP) {
    anchor += SLIDE_STEP;
    return SCE_CTRL_UP;
  }
  return 0;
}

void kit_read(kit_input *in) {
  in->tap = -1;
  in->pressed = (unsigned)read_buttons();
  if (in->pressed & SCE_CTRL_HOLD)
    in->pressed &= ARROWS;
  SceTouchData touch;
  memset(&touch, 0, sizeof(touch));
  sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
  in->pressed |= slide(&touch);
  int x, y;
  if (gui_touch_tap(&touch, &x, &y)) {
    int id = zone_at(x, y);
    if (id >= K_ZONE_HINT)
      in->pressed |= 1u << (id - K_ZONE_HINT);
    else
      in->tap = id;
  }
}

/* Asked several times for one press: heard once. */
static void press_sound(ui_sound_kind kind) {
  static unsigned heard = 0;
  if (heard != frame_number)
    ui_sound(kind);
  heard = frame_number;
}

bool kit_confirm(const kit_input *in) {
  bool yes = (in->pressed & config.btn_confirm) != 0;
  if (yes)
    press_sound(SOUND_OPEN);
  return yes;
}

/* One of the `count` first zones was touched. */
static bool tapped(const kit_input *in, int count) {
  if (in->tap < 0 || in->tap >= count)
    return false;
  press_sound(SOUND_OPEN);
  return true;
}

bool kit_cancel(const kit_input *in) {
  bool yes = (in->pressed & config.btn_cancel) != 0;
  if (yes)
    press_sound(SOUND_BACK);
  return yes;
}

/* ---------------- frames ---------------- */

static kit_page_draw page = NULL;

void kit_set_page(kit_page_draw draw) {
  page = draw;
}

kit_page_draw kit_page(void) {
  return page;
}

/* The selection's frame: where it is shown, and where it goes. */
typedef struct {
  float x, y, w, h, r;
} box;
static box shown, wanted;
static bool have_shown = false, have_wanted = false;

void kit_select(float x, float y, float w, float h, float r) {
  wanted = (box){x, y, w, h, r};
  have_wanted = true;
}

void kit_select_jump(void) {
  have_shown = false;
}

float kit_glide(float from, float to, float pace) {
  float d = to - from;
  return !config.transitions || (d > -0.6f && d < 0.6f) ? to : from + d * pace;
}

static float near_to(float from, float to) {
  return kit_glide(from, to, 0.38f);
}

/* How far a sheet or a message has come in, from 0 to 1. */
static float come_in(float in) {
  return !config.transitions || in + 0.2f > 1.0f ? 1.0f : in + 0.2f;
}

static void draw_selection(void) {
  if (!have_wanted) {
    have_shown = false;
    return;
  }
  if (!have_shown) {
    shown = wanted;
    have_shown = true;
  } else {
    shown.x = near_to(shown.x, wanted.x);
    shown.y = near_to(shown.y, wanted.y);
    shown.w = near_to(shown.w, wanted.w);
    shown.h = near_to(shown.h, wanted.h);
    shown.r = wanted.r;
  }
  const float o = 5.0f;   /* the frame is 2 px thick, 3 px away */
  theme_rounded_frame(shown.x - o - 1, shown.y - o - 1, shown.w + 2 * o + 2, shown.h + 2 * o + 2, shown.r + o + 1, 1.0f,
                      theme_alpha(TH_INK, 140));
  theme_rounded_frame(shown.x - o, shown.y - o, shown.w + 2 * o, shown.h + 2 * o, shown.r + o, 2.0f, TH_TEXT);
}

#define FOLLOW_MAX 48
static struct {
  int key;
  float value;
  unsigned frame;
} followed[FOLLOW_MAX];

float kit_follow(int key, float target) {
  int slot = 0;
  for (int i = 0; i < FOLLOW_MAX; i++) {
    if (followed[i].key == key && followed[i].frame + 1 >= frame_number) {
      followed[i].frame = frame_number;
      float d = target - followed[i].value;
      followed[i].value = !config.transitions || (d > -0.01f && d < 0.01f) ? target : followed[i].value + d * 0.34f;
      return followed[i].value;
    }
    if (followed[i].frame < followed[slot].frame)
      slot = i;
  }
  followed[slot].key = key;
  followed[slot].value = target;
  followed[slot].frame = frame_number;
  return target;
}

static char toast_text[192];
static SceUInt64 toast_until = 0;

void kit_toast(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(toast_text, sizeof(toast_text), format, args);
  va_end(args);
  toast_until = sceKernelGetProcessTimeWide() + 3500 * 1000ULL;
  PREVIEW_DIALOG("toast", toast_text);
}

static bool toast_shown(void) {
  return sceKernelGetProcessTimeWide() < toast_until;
}

static void draw_toast(void) {
  SceUInt64 now = sceKernelGetProcessTimeWide();
  if (now >= toast_until)
    return;
  float left = (float)(toast_until - now) / 300000.0f;   /* fades over its last 0.3 s */
  theme_set_alpha(left > 1.0f ? 1.0f : left);
  char text[192];
  theme_ellipsize(TS_HINT, toast_text, K_W - 32, text, sizeof(text));
  int w = theme_text_width(TS_HINT, text) + 32;
  theme_rounded_rect(K_RIGHT - w, 501, w, 34, 17, theme_alpha(th_pal.panel, 250));
  theme_rounded_outline(K_RIGHT - w, 501, w, 34, 17, KC_EDGE);
  theme_text(K_RIGHT - w + 16, 524, TH_TEXT, TS_HINT, text);
  theme_set_alpha(1.0f);
}

void kit_begin(void) {
  ui_start();
  zone_count = 0;
  have_wanted = false;
}

void kit_end(void) {
  draw_toast();
  draw_selection();
  frame_number++;
  theme_prewarm_rest(2000);   /* 2 ms: the frame keeps its time */
  ui_end();
}

/* The page a sheet or a message covers: dimmed, nothing in it can be touched. */
static void draw_covered(float part) {
  if (page) {
    page();
    zone_count = 0;
    have_wanted = false;
  }
  theme_set_alpha(part);
  theme_rect(0, 0, WIDTH, HEIGHT, KC_SCRIM);
}

/* ---------------- pieces ---------------- */

void kit_panel(float x, float y, float w, float h, float r) {
  theme_rounded_rect(x, y, w, h, r, KC_PANEL);
  theme_rounded_outline(x, y, w, h, r, KC_EDGE);
}

int kit_icon_width(const char *icon, int size) {
  return font ? vita2d_font_text_width(font, size, icon) : 0;
}

void kit_icon(const char *icon, float cx, float cy, int size, unsigned int color) {
  if (font)
    vita2d_font_draw_text(font, (int)(cx - kit_icon_width(icon, size) / 2.0f + 0.5f), (int)(cy + size * 0.36f + 0.5f),
                          theme_color(color), size, icon);
}

void kit_title(const char *title) {
  theme_text(K_X, K_TITLE_BASE, TH_TEXT, TS_LEAD, title);
}

int kit_chip(const char *text, unsigned int dot, float right, float cy, int max_w) {
  char cut[96];
  int extra = 24 + (dot ? 16 : 0);
  theme_ellipsize(TS_SMALL, text, max_w - extra, cut, sizeof(cut));
  int w = theme_text_width(TS_SMALL, cut) + extra;
  float x = right - w;
  theme_rounded_rect(x, cy - 13, w, 26, 13, RGBA8(255, 255, 255, 22));
  if (dot)
    theme_circle(x + 16, cy, 4.5f, dot);
  theme_text(x + 12 + (dot ? 16 : 0), cy + theme_text_middle(TS_SMALL), TH_TEXT2, TS_SMALL, cut);
  return w;
}

void kit_pill(const char *text, unsigned int dot, float from) {
  if (K_PLAIN) {   /* the top bar has the tabs: at the end of the hints */
    kit_chip(text, dot, K_RIGHT, K_HINT_BASE - 6, 330);
    return;
  }
  float right = theme_topbar_status_x() - 14;
  if (from <= 0)
    from = K_X;
  kit_chip(text, dot, right, 33, (int)(right - from));
}

void kit_card(float y, float bottom) {
  float h = bottom - y, soft = kit_follow(0xCA4D, h);
#ifdef UI_PREVIEW
  if (bottom > K_BOTTOM + 8)
    fprintf(stderr, "CARD TOO TALL (%d px over)\n", (int)(bottom - K_BOTTOM));
#endif
  if (!K_PLAIN)
    kit_panel(K_CARD_X, y, K_CARD_W, soft > h ? soft : h, 14);
}

int kit_tag(float x, float cy, const char *text, unsigned int color) {
  int w = theme_text_width(TS_SMALL, text) + 18;
  float half = theme_text_px(TS_SMALL) > 16 ? 11 : 10;
  theme_rounded_rect(x, cy - half, w, 2 * half, half, theme_alpha(color, 38));
  theme_text(x + 9, cy + theme_text_middle(TS_SMALL) - 0.5f, color, TS_SMALL, text);
  return w;
}

int kit_button_width(const char *icon, const char *label) {
  return theme_text_width(TS_HINT, label) + 40 + (icon ? kit_icon_width(icon, ICON_SMALL) + 10 : 0);
}

int kit_button(int zone_id, float x, float y, float h, const char *icon, const char *label, bool main, bool on) {
  int w = kit_button_width(icon, label);
  unsigned int ink = main ? TH_INK : TH_TEXT;
  theme_rounded_rect(x, y, w, h, h / 2, main ? TH_ACCENT : RGBA8(255, 255, 255, 30));
  float tx = x + 20;
  if (icon) {
    int iw = kit_icon_width(icon, ICON_SMALL);
    kit_icon(icon, tx + iw / 2.0f, y + h / 2, ICON_SMALL, ink);
    tx += iw + 10;
  }
  theme_text(tx, y + h / 2 + theme_text_middle(TS_HINT), ink, TS_HINT, label);
  if (zone_id >= 0)
    kit_zone(zone_id, x, y, w, h);
  if (on)
    kit_select(x, y, w, h, h / 2);
  return w;
}

void kit_step(float x, float cy, int number) {
  char digit[8];
  snprintf(digit, sizeof(digit), "%d", number);
  theme_circle(x + 13, cy, 13, theme_alpha(TH_ACCENT, 42));
  theme_text_center(x + 13, cy + 5, TH_ACCENT, TS_SMALL, digit);
}

#define TEXT_LINES 12

static float line_of(int size, float line) {
  return line < theme_text_px(size) + 4 ? theme_text_px(size) + 4 : line;
}

float kit_text(float x, float base, int size, unsigned int color, const char *text, int max_w, int max_lines, float line) {
  char lines[TEXT_LINES][256];
  if (max_lines > TEXT_LINES)
    max_lines = TEXT_LINES;
#ifdef UI_PREVIEW
  /* the preview says when a text needs more lines than its place has */
  char all[TEXT_LINES + 4][256];
  if (theme_wrap(size, text, max_w, all, TEXT_LINES + 4) > max_lines)
    fprintf(stderr, "TOO MANY LINES (over %d): %s\n", max_lines, text);
#endif
  int n = theme_wrap(size, text, max_w, lines, max_lines);
  line = line_of(size, line);
  for (int i = 0; i < n; i++)
    theme_text_fit(x, base + i * line, color, size, lines[i], max_w);
  return base + n * line;
}

float kit_text_end(float base, int size, const char *text, int max_w, int max_lines, float line) {
  char lines[TEXT_LINES][256];
  return base + theme_wrap(size, text, max_w, lines, max_lines > TEXT_LINES ? TEXT_LINES : max_lines) * line_of(size, line);
}

void kit_pair(float x, float y, float w, const char *label, const char *value) {
  theme_text(x, y + 23, TH_TEXT3, TS_HINT, label);
  int left = theme_text_width(TS_HINT, label) + 16;
  theme_text_fit_right(x + w, y + 23, TH_TEXT, TS_HINT, value, (int)w - left);
  theme_rect(x, y + 35, w, 1, KC_LINE);
}

void kit_bar(float x, float y, float w, float h, float part) {
  if (part < 0.0f) part = 0.0f;
  if (part > 1.0f) part = 1.0f;
  theme_rounded_rect(x, y, w, h, h / 2, RGBA8(255, 255, 255, 30));
  if (part * w >= h)
    theme_rounded_rect(x, y, part * w, h, h / 2, TH_ACCENT);
}

/* The button a hint stands for. */
static unsigned glyph_button(int glyph) {
  switch (glyph) {
    case GLYPH_CROSS: return SCE_CTRL_CROSS;
    case GLYPH_CIRCLE: return SCE_CTRL_CIRCLE;
    case GLYPH_TRIANGLE: return SCE_CTRL_TRIANGLE;
    case GLYPH_SQUARE: return SCE_CTRL_SQUARE;
    default: return 0;
  }
}

static int bit_of(unsigned button) {
  int bit = 0;
  while (button > 1) {
    button >>= 1;
    bit++;
  }
  return bit;
}

void kit_hints(const theme_hint_item *items, int count, float x) {
  for (int i = 0; i < count; i++) {
    int gw = theme_glyph_width(items[i].glyph);
    int tw = theme_text_width(TS_HINT, items[i].label);
    theme_glyph(items[i].glyph, x + gw / 2.0f, K_HINT_BASE - 6);
    theme_text(x + gw + 9, K_HINT_BASE, TH_TEXT2, TS_HINT, items[i].label);
    if (glyph_button(items[i].glyph)) {
      kit_zone(K_ZONE_HINT + bit_of(glyph_button(items[i].glyph)), x - 10, 498, gw + tw + 9 + 20, 46);
    }
    x += gw + 9 + tw + 24;
  }
}

/* ---------------- rows and lists ---------------- */

/* Plain layout: no frame, a thin line between two rows, none next to the one
 * selected. The rows of a list are drawn from top to bottom. */
static void plain_row(float x, float y, float w, float h, bool on) {
  static float last_x, last_end;
  static bool last_on;
  if (on)
    theme_rounded_rect(x, y, w, h, 10, KC_ROW_ON);
  else if (!last_on && last_x == x && y >= last_end && y - last_end < 24)
    theme_rect(x + 16, (int)((last_end + y) / 2), w - 32, 1, KC_LINE);
  last_x = x;
  last_end = y + h;
  last_on = on;
}

void kit_row(int zone_id, float x, float y, float w, float h, const kit_row_look *k) {
  if (K_PLAIN) {
    plain_row(x, y, w, h, k->on);
  } else {
    theme_rounded_rect(x, y, w, h, 10, KC_PANEL);
    if (k->on)
      theme_rounded_rect(x, y, w, h, 10, KC_ROW_ON);
    theme_rounded_outline(x, y, w, h, 10, KC_EDGE);
  }

  float cy = y + h / 2, left = x + 16, right = x + w - 16;
  if (k->dot) {
    theme_circle(left + 4.5f, cy, 4.5f, k->dot);
    left += 21;
  }
  if (k->radio) {
    if (k->radio == 2)
      theme_circle(left + 5.5f, cy, 5.5f, TH_ACCENT);
    else
      theme_ring(left + 5.5f, cy, 5.0f, 1.5f, TH_TEXT3);
    left += 24;
  }
  if (k->icon) {
    int iw = kit_icon_width(k->icon, ICON_SMALL);
    kit_icon(k->icon, left + iw / 2.0f, cy, ICON_SMALL, TH_ACCENT);
    left += iw + 10;
  }
  if (k->toggle) {
    /* one key per place: the switch slides when its row changes */
    float knob = kit_follow(0x10000 + (int)(x) * 7 + (int)(zone_id) * 131, k->toggle == 2 ? 1.0f : 0.0f);
    theme_toggle(right - 44, cy, knob);
    right -= 58;
  }
  if (k->chevron) {
    theme_chevron(right - 4, cy, 5.0f, 1, k->disabled ? TH_TEXT_OFF : TH_TEXT3);
    right -= 20;
  }
  unsigned int label_color = k->disabled ? TH_TEXT_OFF : k->danger ? TH_ERR : TH_TEXT;
  int apart = theme_text_px(TS_SMALL) > 16 ? 1 : 0;   /* between the two lines, one pixel more each way */
  float base = k->sub ? cy - 5 - apart : cy + theme_text_middle(TS_BODY);
  /* the label has priority: the value takes what is left, a few words at least */
  int label_w = theme_text_width(TS_BODY, k->label ? k->label : "");
  if (k->value && k->value[0]) {
    int room = (int)(right - left) - label_w - 16;
    const int least = theme_text_px(TS_HINT) > 16 ? 126 : 112;
    if (room < least)
      room = least;
    char value[128];
    theme_ellipsize(TS_HINT, k->value, room, value, sizeof(value));
    theme_text_right(right, cy + theme_text_middle(TS_HINT),
                     k->disabled ? TH_TEXT_OFF : k->value_color ? k->value_color : TH_TEXT3, TS_HINT, value);
    right -= theme_text_width(TS_HINT, value) + 10;
  }
  theme_text_fit(left, base, label_color, TS_BODY, k->label, (int)(right - left));
  if (k->tag && left + label_w + 10 + theme_text_width(TS_SMALL, k->tag) + 18 <= right + 1)
    kit_tag(left + label_w + 10, base - 6, k->tag, TH_OK);
  if (k->sub)
    theme_text_fit(left, cy + 18 + apart, k->disabled ? TH_TEXT_OFF : TH_TEXT3, TS_SMALL, k->sub, (int)(right - left));
  if (zone_id >= 0)
    kit_zone(zone_id, x, y, w, h);
  if (k->on)
    kit_select(x, y, w, h, 10);
}

bool kit_list_move(kit_list *l, unsigned pressed) {
  int before = l->at;
  if ((pressed & SCE_CTRL_DOWN) && l->at < l->count - 1)
    l->at++;
  if ((pressed & SCE_CTRL_UP) && l->at > 0)
    l->at--;
  if (l->at != before)
    ui_sound(SOUND_MOVE);
  return l->at != before;
}

/* Whole rows only: the first one shown is always complete. */
static float list_scroll(const kit_list *l) {
  int visible = (int)((l->h - l->row_h) / l->step + 0.001f) + 1;
  int first = (int)(l->scroll / l->step + 0.5f);
  if (!l->placed)
    first = 0;
  if (l->at < first)
    first = l->at;
  if (l->at > first + visible - 1)
    first = l->at - visible + 1;
  if (first > l->count - visible)
    first = l->count - visible;
  return (first < 0 ? 0 : first) * l->step;
}

void kit_list_begin(kit_list *l) {
  if (l->page) {
    l->x = K_X;
    l->w = K_LIST_W;
  }
  if (l->at >= l->count) l->at = l->count - 1;
  if (l->at < 0) l->at = 0;
  float target = list_scroll(l);
  l->scroll = l->placed ? near_to(l->scroll, target) : target;
  l->placed = true;
  if (l->count * l->step - (l->step - l->row_h) > l->h + 1) {
    vita2d_set_clip_rectangle((int)l->x - 8, (int)l->y - 6, (int)(l->x + l->w) + 8, (int)(l->y + l->h) + 6);
    vita2d_enable_clipping();
  }
}

float kit_list_y(const kit_list *l, int i) {
  return l->y + i * l->step - l->scroll;
}

bool kit_list_seen(const kit_list *l, int i) {
  float y = kit_list_y(l, i);
  return y + l->row_h > l->y - 6 && y < l->y + l->h + 6;
}

void kit_list_end(kit_list *l) {
  vita2d_disable_clipping();
  float all = l->count * l->step - (l->step - l->row_h);
  if (all <= l->h + 1)
    return;
  float bar = l->h * l->h / all, room = all - l->h;
  float part = l->scroll / room;
  if (part > 1.0f) part = 1.0f;
  /* halfway to the card, or to the edge of the sheet */
  float space = l->x + l->w < K_CARD_X ? K_CARD_X - l->x - l->w : K_SHEET_X + K_SHEET_W - l->x - l->w;
  theme_rounded_rect(l->x + l->w + (space - 3) / 2, l->y + (l->h - bar) * part, 3, bar, 1.5f, RGBA8(255, 255, 255, 70));
}

/* ---------------- the side sheet ---------------- */

#define SHEET_HEAD    80
#define SHEET_TOP     (K_SHEET_Y + SHEET_HEAD)
#define SHEET_VIEW    (K_BOTTOM - SHEET_TOP - 16)   /* the rows that can be seen */

/* As tall as its rows. */
static void sheet_frame(const char *title, const char *sub, float rows_h, float slide_x) {
  float x = K_SHEET_X + slide_x, h = SHEET_HEAD + rows_h + 16;
  theme_rounded_rect(x, K_SHEET_Y, K_SHEET_W, h, 16, theme_alpha(th_pal.panel, 255));
  theme_rounded_rect(x, K_SHEET_Y, K_SHEET_W, h, 16, RGBA8(255, 255, 255, 8));
  theme_rounded_outline(x, K_SHEET_Y, K_SHEET_W, h, 16, RGBA8(255, 255, 255, 34));
  theme_text_fit(x + 20, K_SHEET_Y + 36, TH_TEXT, TS_LEAD, title, K_SHEET_W - 40);
  if (sub && *sub)
    theme_text_fit(x + 20, K_SHEET_Y + 58, TH_TEXT3, TS_SMALL, sub, K_SHEET_W - 40);
}

/* A notice takes their place for a moment. */
static void sheet_hints(void) {
  if (toast_shown())
    return;
  const theme_hint_item hints[] = {{theme_confirm_glyph(), tr("Choose")}, {theme_cancel_glyph(), tr("Close")}};
  kit_hints(hints, 2, K_SHEET_X + 20);
}

#define SHEET_HEAD_H  28
#define SHEET_ROWS    20

static bool sheet_takes(sheet_kind k) {
  return k != SHEET_HEADING && k != SHEET_GAP;
}

int kit_sheet(const char *title, const char *sub, const sheet_row *rows, int count, int at, bool again) {
  PREVIEW_SCREEN("sheet");
  if (count > SHEET_ROWS)
    count = SHEET_ROWS;
  float top[SHEET_ROWS + 1];
  float row_h = 0, all = 0;
  /* a little tighter rather than a row cut in two */
  for (int tight = 0; tight < 2 && (tight == 0 || all > SHEET_VIEW); tight++) {
    const float step = tight ? 52 : K_ROW_STEP, gap = tight ? 14 : 18;
    float y = 0;
    row_h = tight ? 46 : K_ROW_H;
    for (int i = 0; i < count; i++) {
      top[i] = y;
      y += rows[i].kind == SHEET_HEADING ? SHEET_HEAD_H : rows[i].kind == SHEET_GAP ? gap : step;
    }
    top[count] = y;
    all = y - (step - row_h);
  }
  int sel = -1;
  for (int i = 0; i < count; i++)
    if (sheet_takes(rows[i].kind) && (sel < 0 || rows[i].id == at))
      sel = i;
  float room = all - SHEET_VIEW, scroll = 0;
  if (room < 0)
    room = 0;
  float in = again ? 1.0f : 0.0f;
  int chosen = -1;
  if (!again) {
    toast_until = 0;
    gui_touch_reset();
    kit_select_jump();
  }

  while (chosen < 0) {
    kit_input input;
    kit_read(&input);
    int step = (input.pressed & SCE_CTRL_DOWN) ? 1 : (input.pressed & SCE_CTRL_UP) ? -1 : 0;
    for (int n = 0, i = sel; step && n < count; n++) {   /* from one end to the other, too */
      i = (i + step + count) % count;
      if (sheet_takes(rows[i].kind)) {
        sel = i;
        ui_sound(SOUND_MOVE);
        break;
      }
    }
    if (kit_cancel(&input))
      chosen = 0;
    else if (tapped(&input, count))
      chosen = rows[sel = input.tap].id;
    else if (kit_confirm(&input) && sel >= 0)
      chosen = rows[sel].id;

    float want = scroll;
    if (sel >= 0) {
      if (top[sel] < want) want = top[sel];
      if (top[sel] + row_h > want + SHEET_VIEW) want = top[sel] + row_h - SHEET_VIEW;
      if (sel == 0) want = 0;
    }
    if (want > room) want = room;
    scroll = near_to(scroll, want);
    in = come_in(in);

    kit_begin();
    draw_covered(in);
    float dx = 24.0f * (1.0f - in) * (1.0f - in);
    sheet_frame(title, sub, room > 0 ? SHEET_VIEW : all, dx);
    float x = K_SHEET_X + 16 + dx;
    for (int i = 0; i < count; i++) {
      float ry = SHEET_TOP + top[i] - scroll;
      if (ry < SHEET_TOP - 2 || ry + (rows[i].kind == SHEET_HEADING ? 20 : row_h) > SHEET_TOP + SHEET_VIEW + 2)
        continue;   /* whole rows only */
      if (rows[i].kind == SHEET_HEADING) {
        theme_text(x + 4, ry + 16, TH_TEXT3, TS_SMALL, rows[i].label);
      } else if (rows[i].kind != SHEET_GAP) {
        kit_row_look look = {.label = rows[i].label, .value = rows[i].value, .on = i == sel,
                             .chevron = rows[i].kind == SHEET_VALUE, .danger = rows[i].kind == SHEET_DANGER,
                             .toggle = rows[i].kind == SHEET_TOGGLE ? 1 + rows[i].on : 0};
        kit_row(i, x, ry, K_SHEET_W - 32, row_h, &look);
      }
    }
    if (room > 0) {
      float bar = SHEET_VIEW * SHEET_VIEW / all;
      theme_rounded_rect(K_SHEET_X + dx + K_SHEET_W - 16 + 6.5f, SHEET_TOP + (SHEET_VIEW - bar) * scroll / room, 3, bar, 1.5f,
                         RGBA8(255, 255, 255, 70));
    }
    sheet_hints();
    kit_end();
    theme_set_alpha(1.0f);
  }
  return chosen;
}

int kit_pick(const char *title, const char *sub, const kit_choice *choices, int count, int current) {
  PREVIEW_SCREEN("pick");
  bool tall = false;
  for (int i = 0; i < count; i++)
    tall |= choices[i].desc != NULL;
  kit_list list = {.count = count, .at = current < 0 ? 0 : current, .row_h = tall ? 72 : K_ROW_H,
                   .step = tall ? 80 : K_ROW_STEP, .y = SHEET_TOP, .w = K_SHEET_W - 32};
  /* whole rows, as many as there is room for */
  int seen = (int)((SHEET_VIEW - list.row_h) / list.step) + 1;
  list.h = ((count < seen ? count : seen) - 1) * list.step + list.row_h;
  float in = 0.0f;
  int chosen = -2;
  toast_until = 0;
  gui_touch_reset();
  kit_select_jump();
  while (chosen == -2) {
    kit_input input;
    kit_read(&input);
    kit_list_move(&list, input.pressed);
    if (kit_cancel(&input))
      chosen = -1;
    else if (tapped(&input, count))
      chosen = input.tap;
    else if (kit_confirm(&input))
      chosen = list.at;
    in = come_in(in);

    kit_begin();
    draw_covered(in);
    float dx = 24.0f * (1.0f - in) * (1.0f - in);
    sheet_frame(title, sub, list.h, dx);
    list.x = K_SHEET_X + 16 + dx;
    kit_list_begin(&list);
    for (int i = 0; i < count; i++) {
      if (!kit_list_seen(&list, i))
        continue;
      kit_row_look look = {.label = choices[i].label, .sub = choices[i].desc, .radio = 1 + (i == current),
                           .tag = choices[i].recommended ? tr("Recommended") : NULL, .on = i == list.at};
      kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
    }
    kit_list_end(&list);
    sheet_hints();
    kit_end();
    theme_set_alpha(1.0f);
  }
  return chosen;
}

/* ---------------- messages ---------------- */

#define MSG_LINES 8
static bool asking = false;   /* the preview tells questions from messages */

int kit_message(kit_msg kind, const char *title, const char *text, const char *const buttons[], int count, int at) {
  PREVIEW_DIALOG(kind == MSG_QUESTION || asking ? "confirm" : "alert", title);
  asking = false;
  int total = 0;
  for (int i = 0; i < count; i++)
    total += kit_button_width(NULL, buttons[i]) + (i ? 12 : 0);
  int w = total + 48 > 480 ? total + 48 : 480;
  const int left = 64, text_w = w - left - 24;
  char head[2][256], lines[MSG_LINES][256];
  int heads = theme_wrap(TS_LEAD, title, text_w, head, 2);
  int n = text && *text ? theme_wrap(TS_HINT, text, text_w, lines, MSG_LINES) : 0;
  int h = 24 + heads * 28 + (n ? 10 + n * 22 : 0) + 26 + 40 + 22;
  float x = (WIDTH - w) / 2, y = (HEIGHT - h) / 2;
  if (at < 0 || at >= count)
    at = count - 1;
  float in = 0.0f;
  int chosen = -2;
  toast_until = 0;
  gui_touch_reset();
  kit_select_jump();
  if (kind == MSG_WARNING)
    ui_sound(SOUND_WARN);
  while (chosen == -2) {
    kit_input input;
    kit_read(&input);
    int was = at;
    if ((input.pressed & SCE_CTRL_LEFT) && at > 0) at--;
    if ((input.pressed & SCE_CTRL_RIGHT) && at < count - 1) at++;
    if (at != was)
      ui_sound(SOUND_MOVE);
    if (kit_cancel(&input))
      chosen = -1;
    else if (tapped(&input, count))
      chosen = input.tap;
    else if (kit_confirm(&input))
      chosen = at;
    in = come_in(in);

    kit_begin();
    draw_covered(in);
    theme_rounded_rect(x, y, w, h, 16, theme_alpha(th_pal.panel, 255));
    theme_rounded_rect(x, y, w, h, 16, RGBA8(255, 255, 255, 8));
    theme_rounded_outline(x, y, w, h, 16, RGBA8(255, 255, 255, 34));
    kit_icon(kind == MSG_WARNING ? ICON_WARN : kind == MSG_QUESTION ? ICON_HELP : ICON_INFO, x + 36, y + 36, ICON_SIZE,
             kind == MSG_WARNING ? TH_WARN : TH_ACCENT);
    float ty = y + 44;
    for (int i = 0; i < heads; i++, ty += 28)
      theme_text(x + left, ty, TH_TEXT, TS_LEAD, head[i]);
    ty += 2;
    for (int i = 0; i < n; i++, ty += 22)
      theme_text(x + left, ty, TH_TEXT2, TS_HINT, lines[i]);
    float bx = x + w - 24 - total;
    for (int i = 0; i < count; i++)
      bx += kit_button(i, bx, y + h - 62, 40, NULL, buttons[i], i == count - 1, i == at) + 12;
    const theme_hint_item hints[] = {{theme_confirm_glyph(), tr("Choose")}, {theme_cancel_glyph(), tr("Close")}};
    kit_hints(hints, 2, x);
    kit_end();
    theme_set_alpha(1.0f);
  }
  gui_touch_reset();
  return chosen;
}

void kit_error(const char *title, const char *format, ...) {
  char text[1024];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  const char *const close[] = {tr("Close")};
  kit_message(MSG_WARNING, title, text, close, 1, 0);
}

bool kit_ask(const char *title, const char *text, const char *yes, bool careful) {
  const char *const buttons[] = {tr("Cancel"), yes};
  asking = true;
  return kit_message(careful ? MSG_WARNING : MSG_QUESTION, title, text, buttons, 2, careful ? 0 : 1) == 1;
}

void kit_busy(const char *text) {
  PREVIEW_DIALOG("flash", text);
  char lines[3][256];
  int n = theme_wrap(TS_BODY, text, 392, lines, 3);
  int h = 56 + n * 26;
  float x = (WIDTH - 440) / 2.0f, y = (HEIGHT - h) / 2.0f;
  kit_begin();
  draw_covered(1.0f);
  theme_rounded_rect(x, y, 440, h, 16, theme_alpha(th_pal.panel, 255));
  theme_rounded_outline(x, y, 440, h, 16, RGBA8(255, 255, 255, 34));
  for (int i = 0; i < n; i++)
    theme_text_center(WIDTH / 2.0f, y + 47 + i * 26, TH_TEXT, TS_BODY, lines[i]);
  kit_end();
}
