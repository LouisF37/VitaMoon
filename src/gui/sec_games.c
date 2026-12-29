/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Games: the one to go on with, then all of them, the favourites and the
 * last played first. Shown from what the Vita remembers (games.h), so at once,
 * whether the PC answers or not.
 */
#include "shell.h"
#include "add_pc.h"
#include "boxart.h"
#include "buttons_sheet.h"
#include "cover_look.h"
#include "cover_shape.h"
#include "games.h"
#include "guilib.h"
#include "pcs.h"
#include "play.h"
#include "say.h"
#include "settings.h"
#include "sound.h"
#include "../config.h"
#include "../i18n.h"
#include "../log.h"
#include "../route.h"
#include "../sessions.h"
#include "../update.h"

#include <psp2/ctrl.h>

#include <stdio.h>
#include <string.h>

/* ---- layout: the large card, a line of text, the covers ---- */
#define VIEW_Y     (K_TOP - 6)   /* what scrolls is cut above this and below K_BOTTOM */
#define HERO_Y     K_TOP
#define HERO_H     144
#define COLS       5
#define COVER_W    128
#define COVER_H    171
#define COL_STEP   144
#define ROW_STEP   183
#define GRID_Y     256           /* the first row, the large card showing */
#define GRID_TOP   98           /* the first row shown once it is scrolled away */

#define ZONE_HERO  900           /* the covers are 0, 1, 2... in the order shown */

static int at = -1;              /* -1: the large card; else a place in the order shown */
static int top_row = -1;         /* -1: the large card shows; else the first row shown */
static float scroll = 0;
static bool placed = false;

/* The plain layout: covers only, 12 at once, the game to go on with first. */
#define P_COLS     6
#define P_COVER_W  140
#define P_COVER_H  187
#define P_COL_STEP 154.4f
#define P_ROW_STEP 198
#define P_GRID_Y   108

static const game_entry *hero(void);
static int hero_place(void);

/* The covers of the grid: in the plain layout, the game of the large card is one
 * of them, even when it is hidden (it is open on the PC). */
static int count_shown(void) {
  return games()->shown + (K_PLAIN && hero() && hero_place() < 0 ? 1 : 0);
}

static int rows(void) {
  const int cols = K_PLAIN ? P_COLS : COLS;
  return (count_shown() + cols - 1) / cols;
}

static const game_entry *in_order(int place) {
  const games_list *g = games();
  return place >= 0 && place < g->shown ? &g->game[g->order[place]] : NULL;
}

static const game_entry *shown(int place) {
  if (!K_PLAIN)
    return in_order(place);
  if (place <= 0)
    return place == 0 ? hero() : NULL;
  int first = hero_place();
  return in_order(first >= 0 && place > first ? place : place - 1);
}

/* The place of a game in the grid, -1 when it is not there. */
static int place_of(int id) {
  for (int i = 0; i < count_shown(); i++) {
    const game_entry *g = shown(i);
    if (g && g->id == id)
      return i;
  }
  return -1;
}

/* The game of the large card: the one open on the PC, else the last played.
 * NULL when all of them are hidden. */
static const game_entry *hero(void) {
  const game_entry *open = play_open_id() ? games_find(play_open_id()) : NULL;
  if (open)
    return open;
  const game_entry *last = games_latest(games());
  return last ? last : in_order(0);
}

/* Its place in the order of the games, -1 when it is hidden. */
static int hero_place(void) {
  const game_entry *h = hero();
  for (int i = 0; h && i < games()->shown; i++)
    if (in_order(i) == h)
      return i;
  return -1;
}

static const game_entry *selected(void) {
  return at < 0 ? hero() : shown(at);
}

static void enter(void) {
  const game_entry *was = at >= 0 ? shown(at) : NULL;
  int id = was ? was->id : 0;
  games_load();
  /* the selection stays on its game, whose place may have changed */
  if (id)
    at = place_of(id);
}

static void tick(void) {
  games_covers_tick();
  if (at >= count_shown())
    at = count_shown() - 1;
  if (K_PLAIN && at < 0)
    at = 0;
}

/* ---------------- drawing ---------------- */

/* A cover, or its coloured tile with the initials and the name when the PC
 * has none (named: false where something else is written at the bottom). */
static void draw_cover(const game_entry *g, float x, float y, float w, float h, bool named) {
  float r = cover_radius(w);
  vita2d_texture *tex = games_cover(g->id);
  if (tex) {
    /* the corners of a loaded cover are already transparent (cover_shape.c) */
    vita2d_draw_texture_tint_scale(tex, x, y, w / BOXART_W, h / BOXART_H, theme_color(0xFFFFFFFF));
  } else {
    char initials[4];
    cover_initials(g->name, initials);
    theme_rounded_rect(x, y, w, h, r, cover_tint(g->id));
    theme_rounded_vgradient(x, y, w, h, r, theme_alpha(TH_INK, 0), theme_alpha(TH_INK, 130));
    theme_text_center(x + w / 2, y + h * 0.42f, RGBA8(255, 255, 255, 190), w > 100 ? TS_HERO : TS_LEAD, initials);
    if (w > 100 && named) {
      char lines[2][256];
      int n = theme_wrap(TS_SMALL, g->name, (int)w - 20, lines, 2);
      for (int i = 0; i < n; i++)
        theme_text_fit(x + 10, y + h - 14 - (n - 1 - i) * 18, TH_TEXT, TS_SMALL, lines[i], (int)w - 20);
    }
  }
}

static void draw_star(float cx, float cy) {
  theme_circle(cx, cy, 13, theme_alpha(TH_INK, 150));
  kit_icon(ICON_STAR, cx, cy, ICON_STAR_SIZE, TH_ACCENT);
}

/* "Today at 19:46 · 42 min · good connection". */
static void last_played(const game_entry *g, bool with_rating, char *out, size_t n) {
  const session_entry *s = sessions_last_of(games_pc() ? games_pc()->name : "", g->id);
  if (!s) {
    snprintf(out, n, "%s", tr("Never played on this Vita"));
    return;
  }
  char when[64], length[32];
  say_when(s->when, when, sizeof(when));
  say_length(s->seconds, length, sizeof(length));
  session_rating r = session_rate(s);
  if (with_rating && r != SESSION_UNRATED)
    snprintf(out, n, "%s \xC2\xB7 %s \xC2\xB7 %s", when, length, say_connection(r));
  else
    snprintf(out, n, "%s \xC2\xB7 %s", when, length);
}

static const char *play_word(const game_entry *g) {
  if (g->id == play_open_id())
    return tr("Resume");
  return g->when[0] ? tr("Continue") : tr("Play");
}

static void draw_hero(const game_entry *g, float y, bool on) {
  bool open = g->id == play_open_id();
  kit_panel(K_X, y, K_W, HERO_H, 14);
  vita2d_texture *tex = games_cover(g->id);
  if (tex) {
    /* the middle of the cover behind the right half, fading into the card */
    const float ax = K_X + 284, aw = K_W - 286, ah = HERO_H - 4;
    const float part = ah / (aw * BOXART_H / BOXART_W);
    theme_rounded_texture(tex, ax, y + 2, aw, ah, 12, 0.04f, 0.42f - part / 2, 0.96f, 0.42f + part / 2,
                          RGBA8(255, 255, 255, 130));
    theme_hgradient(ax - 1, y + 1, aw * 0.8f, ah + 2, theme_alpha(th_pal.panel, 255), theme_alpha(th_pal.panel, 0));
  }
  draw_cover(g, K_X + 16, y + 12, 90, 120, false);
  if (g->favourite)
    kit_icon(ICON_STAR, K_X + 16 + 78, y + 24, ICON_STAR_SIZE, TH_ACCENT);
  const float x = K_X + 124;
  const int w = 440;
  char line[200];
  bool played = g->when[0] != 0;
  theme_text_fit(x, y + 30, open ? TH_OK : TH_ACCENT, TS_SMALL,
                 open ? tr("Open on the PC") : played ? tr("Go on with") : tr("Start with"), w);
  theme_text_fit(x, y + 58, TH_TEXT, TS_LEAD, g->name, w);
  if (open && play_paused()) {
    unsigned s = play_paused_s();
    if (s < 60)
      snprintf(line, sizeof(line), "%s", tr("Just paused"));
    else
      snprintf(line, sizeof(line), tr("Paused for %u min"), s / 60);
  } else {
    last_played(g, true, line, sizeof(line));
  }
  theme_text_fit(x, y + 80, TH_TEXT3, TS_SMALL, line, w);
  kit_button(-1, x, y + 94, 38, ICON_PLAY, play_word(g), true, false);
  if (y > VIEW_Y - HERO_H + 40)
    kit_zone(ZONE_HERO, K_X, y, K_W, HERO_H);
  if (on)
    kit_select(K_X, y, K_W, HERO_H, 14);
}

/* The line above the covers: the game selected, or how many there are. */
static void draw_line(void) {
  float y = GRID_Y - scroll - 16;
  if (y < GRID_TOP - 16)
    y = GRID_TOP - 16;
  const game_entry *g = at >= 0 ? shown(at) : NULL;
  char detail[200];
  int name_w;
  if (g) {
    last_played(g, false, detail, sizeof(detail));
    char name[96];
    theme_ellipsize(TS_BODY, g->name, 420, name, sizeof(name));
    theme_text(K_X, y, TH_TEXT, TS_BODY, name);
    name_w = theme_text_width(TS_BODY, name);
  } else {
    snprintf(detail, sizeof(detail), "%d", games()->shown);
    theme_text(K_X, y, TH_TEXT, TS_BODY, tr("All games"));
    name_w = theme_text_width(TS_BODY, tr("All games"));
  }
  theme_text_fit(K_X + name_w + 14, y, TH_TEXT3, TS_SMALL, detail, K_W - name_w - 14);
}

static void draw_games(bool on) {
  float want = top_row < 0 ? 0 : (GRID_Y - GRID_TOP) + top_row * ROW_STEP;
  scroll = placed ? kit_glide(scroll, want, 0.3f) : want;
  placed = true;

  vita2d_set_clip_rectangle(K_X - 8, VIEW_Y, 960, K_BOTTOM);
  vita2d_enable_clipping();
  if (scroll < HERO_H + 20)
    draw_hero(hero(), HERO_Y - scroll, on && at < 0);
  for (int i = 0; i < games()->shown; i++) {
    const game_entry *g = shown(i);
    float x = K_X + (i % COLS) * COL_STEP, y = GRID_Y + (i / COLS) * ROW_STEP - scroll;
    if (y > K_BOTTOM || y + COVER_H < (scroll > 1 ? GRID_TOP - 4 : VIEW_Y))
      continue;
    draw_cover(g, x, y, COVER_W, COVER_H, true);
    if (g->favourite)
      draw_star(x + COVER_W - 18, y + 18);
    if (g->id == play_open_id()) {
      int w = theme_text_width(TS_SMALL, tr("Running")) + 18;
      theme_rounded_rect(x + 8, y + 8, w, 22, 11, TH_OK);
      theme_text(x + 17, y + 24, TH_INK, TS_SMALL, tr("Running"));
    }
    if (y + 60 < K_BOTTOM)
      kit_zone(i, x, y, COVER_W, COVER_H);
    if (on && i == at)
      kit_select(x, y, COVER_W, COVER_H, cover_radius(COVER_W));
  }
  vita2d_disable_clipping();
  /* the name of the selected game is read over the row that goes away */
  draw_line();
}

/* ---- the plain layout ---- */

/* The game selected, in full, and the PC on the right. */
static void draw_plain_line(const char *pc, unsigned int dot, const char *news) {
  const float base = 86;
  float right = K_RIGHT - kit_chip(pc, dot, K_RIGHT, base - 7, 300) - 14;
  if (news) {
    int w = theme_text_width(TS_SMALL, news) + 18;
    kit_tag(right - w, base - 7, news, TH_ACCENT);
    right -= w + 14;
  }
  const game_entry *g = shown(at);
  if (!g)
    return;
  char name[128], detail[200];
  bool open = g->id == play_open_id();
  theme_ellipsize(TS_LEAD, g->name, (int)(right - K_X) - 40, name, sizeof(name));
  theme_text(K_X, base, TH_TEXT, TS_LEAD, name);
  if (open && play_paused())
    snprintf(detail, sizeof(detail), play_paused_s() < 60 ? tr("Just paused") : tr("Paused for %u min"), play_paused_s() / 60);
  else if (open)
    snprintf(detail, sizeof(detail), "%s", tr("Open on the PC"));
  else
    last_played(g, false, detail, sizeof(detail));
  float x = K_X + theme_text_width(TS_LEAD, name) + 14;
  if (right - x > 80)
    theme_text_fit(x, base, open ? TH_OK : TH_TEXT3, TS_SMALL, detail, (int)(right - x));
}

/* "Continue" at the bottom of the first cover. */
static void draw_go_on(const game_entry *g, float x, float y) {
  const float w = P_COVER_W - 16, h = 30, top = y + P_COVER_H - h - 8;
  char word[64];
  const int icon = 12;
  theme_ellipsize(TS_SMALL, play_word(g), (int)w - icon - 20, word, sizeof(word));
  float in = (w - icon - 6 - theme_text_width(TS_SMALL, word)) / 2;
  theme_rounded_rect(x + 8, top, w, h, h / 2, TH_ACCENT);
  kit_icon(ICON_PLAY, x + 8 + in + icon / 2.0f, top + h / 2, ICON_SMALL - 4, TH_INK);
  theme_text(x + 8 + in + icon + 6, top + h / 2 + theme_text_middle(TS_SMALL), TH_INK, TS_SMALL, word);
}

static void draw_plain(bool on) {
  float want = (top_row > 0 ? top_row : 0) * P_ROW_STEP;
  scroll = placed ? kit_glide(scroll, want, 0.3f) : want;
  placed = true;
  vita2d_set_clip_rectangle(0, P_GRID_Y - 8, 960, P_GRID_Y + P_ROW_STEP + P_COVER_H + 8);
  vita2d_enable_clipping();
  for (int i = 0; i < count_shown(); i++) {
    const game_entry *g = shown(i);
    float x = (int)(K_X + (i % P_COLS) * P_COL_STEP + 0.5f), y = P_GRID_Y + (i / P_COLS) * P_ROW_STEP - scroll;
    if (!g || y > P_GRID_Y + P_ROW_STEP + P_COVER_H || y + P_COVER_H < P_GRID_Y - 8)
      continue;
    bool go_on = i == 0 && (g->when[0] || g->id == play_open_id());
    draw_cover(g, x, y, P_COVER_W, P_COVER_H, !go_on);
    if (g->favourite)
      draw_star(x + P_COVER_W - 18, y + 18);
    if (go_on)
      draw_go_on(g, x, y);
    kit_zone(i, x, y, P_COVER_W, P_COVER_H);
    if (on && i == at)
      kit_select(x, y, P_COVER_W, P_COVER_H, cover_radius(P_COVER_W));
  }
  vita2d_disable_clipping();
  if (rows() > 2) {
    const float all = P_ROW_STEP + P_COVER_H, bar = all * 2 / rows();
    theme_rounded_rect(948, P_GRID_Y + (all - bar) * scroll / ((rows() - 2) * P_ROW_STEP), 3, bar, 1.5f,
                       RGBA8(255, 255, 255, 70));
  }
}

static void draw_welcome(bool on, const char *title, const char *text, const char *button) {
  theme_text(K_X, K_TOP + 44, TH_TEXT, TS_TITLE, title);
  kit_text(K_X, K_TOP + 80, TS_BODY, TH_TEXT2, text, 600, 4, 28);
  kit_button(ZONE_HERO, K_X, K_TOP + 196, 40, NULL, button, true, on);
}

static void draw(bool on) {
  const device_info_t *pc = games_pc();
  if (!pc) {
    draw_welcome(on, tr("Welcome"),
                 tr("VitaMoon shows here the games of your PC. Add it first: it takes a minute, once."), tr("Add a PC"));
    return;
  }
  char pill[320];
  int state = pcs_state(games_pc_index());
  const char *news = update_known();
  snprintf(pill, sizeof(pill), "%s \xC2\xB7 %s", pc->name,
           state == HOST_STATE_ONLINE ? (config.away ? tr("Away") : tr("At home")) : pcs_state_text(state));
  char text[96] = "";
  if (news)
    snprintf(text, sizeof(text), tr("VitaMoon %s is out"), news);
  if (K_PLAIN && games()->count && hero()) {
    draw_plain_line(pill, pcs_state_color(state), news ? text : NULL);
    draw_plain(on);
    return;
  }
  float from = 0;
  if (news && !K_PLAIN)
    from = K_X + kit_tag(K_X, 33, text, TH_ACCENT) + 14;
  kit_pill(pill, pcs_state_color(state), from);
  if (games()->count == 0) {
    char title[192];
    bool there = state == HOST_STATE_ONLINE || state == PC_LOOKING;
    snprintf(title, sizeof(title), there ? tr("Reading the games of %s...") : tr("%s does not answer"), pc->name);
    draw_welcome(on, title,
                 there ? tr("Its games show up here in a few seconds, and stay, even when it is off.")
                       : tr("VitaMoon has not seen its games yet. Turn it on, with Sunshine running."),
                 tr("Look again"));
    return;
  }
  if (!hero()) {
    draw_welcome(on, tr("All the games are hidden"),
                 tr("They are still on the PC. To show them one by one: PC, Options, Hidden games."), tr("Show them all"));
    return;
  }
  draw_games(on);
}

/* ---------------- the options of a game ---------------- */

enum { OPT_PLAY = 1, OPT_FAVOURITE, OPT_DISPLAY, OPT_BITRATE, OPT_BUTTONS, OPT_SESSIONS, OPT_HIDE, OPT_QUIT };

/* The settings of this game only; "As everywhere" is the first choice. */
static void pick_display(game_options *o) {
  kit_choice choices[4];
  int modes[4];
  char usual[96];
  snprintf(usual, sizeof(usual), tr("Now: %s"), settings_display_name(config.display_mode));
  choices[0] = (kit_choice){tr("As everywhere"), usual, false};
  modes[0] = 0;
  int n = 1 + settings_display_choices(choices + 1, modes + 1);
  int current = 0;
  for (int i = 0; i < n; i++)
    if (modes[i] == o->display)
      current = i;
  int chosen = kit_pick(tr("Display"), tr("For this game only"), choices, n, current);
  if (chosen >= 0) {
    o->display = modes[chosen];
    games_set_options(o);
  }
}

static void pick_bitrate(game_options *o) {
  static const int k_kbps[] = {0, 3000, 4000, 5000, 6000, 8000, 10000, 12000, 15000, 20000};
  enum { COUNT = sizeof(k_kbps) / sizeof(k_kbps[0]) };
  kit_choice choices[COUNT];
  char names[COUNT][48];
  int current = 0;
  for (int i = 0; i < COUNT; i++) {
    if (i == 0)
      snprintf(names[i], sizeof(names[i]), "%s", tr("As everywhere"));
    else
      say_bitrate(k_kbps[i], names[i], sizeof(names[i]));
    choices[i] = (kit_choice){names[i], NULL, false};
    if (k_kbps[i] == o->kbps)
      current = i;
  }
  int chosen = kit_pick(tr("Bitrate"), tr("For this game only"), choices, COUNT, current);
  if (chosen >= 0) {
    o->kbps = k_kbps[chosen];
    games_set_options(o);
  }
}

static const char *buttons_name(const game_options *o) {
  return !o->buttons[0] ? tr("As everywhere") : strcmp(o->buttons, buttons_swapped_text()) == 0 ? tr("L and R swapped") : tr("Its own");
}

static void pick_buttons(game_options *o) {
  char usual[96];
  snprintf(usual, sizeof(usual), tr("Now: %s"), buttons_all_name());
  bool swapped = o->buttons[0] && strcmp(o->buttons, buttons_swapped_text()) == 0;
  const kit_choice choices[] = {{tr("As everywhere"), usual, false},
                                {tr("L and R swapped"), tr("L and R send L2 and R2, the rear pad L1 and R1"), false},
                                {tr("Its own"), tr("One button after the other"), false}};
  int chosen = kit_pick(tr("Buttons"), tr("For this game only"), choices, 3, swapped ? 1 : o->buttons[0] ? 2 : 0);
  if (chosen < 0)
    return;
  if (chosen == 0)
    o->buttons[0] = 0;
  else if (chosen == 1)
    snprintf(o->buttons, sizeof(o->buttons), "%s", buttons_swapped_text());
  else
    buttons_sheet(tr("Buttons"), tr("For this game only"), o->buttons, sizeof(o->buttons));
  games_set_options(o);
}

static bool ask_quit(const char *name) {
  char title[192];
  snprintf(title, sizeof(title), tr("Quit %s?"), name);
  return kit_ask(title, tr("It closes on the PC. Anything not saved in it would be lost."), tr("Quit the game"), true);
}

static void play(const game_entry *g) {
  int index = games_pc_index();
  char name[96];
  int id = g->id;
  snprintf(name, sizeof(name), "%s", g->name);
  if (!play_paused() && !pcs_ready(index))
    return;
  play_game(id, name);
  pcs_look_again();
}

static void hide(int id, const char *name) {
  games_set_hidden(id, true);
  tick();   /* it may have been the last one */
  LOGI("games", "game %d hidden", id);
  kit_toast(tr("%s is hidden. To see it again: PC, Options."), name);
}

static void options(const game_entry *g) {
  int opt = 0, id = g->id;
  bool again = false;
  char name[96], sub[200];
  snprintf(name, sizeof(name), "%s", g->name);
  for (;;) {
    g = games_find(id);
    if (!g)
      return;
    bool open = id == play_open_id();
    game_options o = games_options(id);
    if (open)
      snprintf(sub, sizeof(sub), tr("Open on %s"), play_paused() ? play_paused_pc() : games_pc()->name);
    else
      last_played(g, false, sub, sizeof(sub));
    sheet_row rows[11];
    int n = 0;
    memset(rows, 0, sizeof(rows));
    rows[n++] = (sheet_row){.id = OPT_PLAY, .label = play_word(g)};
    rows[n++] = (sheet_row){.id = OPT_FAVOURITE, .kind = SHEET_TOGGLE, .label = tr("Favourite"), .on = g->favourite};
    rows[n++] = (sheet_row){.kind = SHEET_HEADING, .label = tr("For this game only")};
    rows[n] = (sheet_row){.id = OPT_DISPLAY, .kind = SHEET_VALUE, .label = tr("Display")};
    snprintf(rows[n++].value, sizeof(rows[0].value), "%s", o.display ? settings_display_name(o.display) : tr("As everywhere"));
    rows[n] = (sheet_row){.id = OPT_BITRATE, .kind = SHEET_VALUE, .label = tr("Bitrate")};
    if (o.kbps)
      say_bitrate(o.kbps, rows[n].value, sizeof(rows[0].value));
    else
      snprintf(rows[n].value, sizeof(rows[0].value), "%s", tr("As everywhere"));
    n++;
    rows[n] = (sheet_row){.id = OPT_BUTTONS, .kind = SHEET_VALUE, .label = tr("Buttons")};
    snprintf(rows[n++].value, sizeof(rows[0].value), "%s", buttons_name(&o));
    rows[n++] = (sheet_row){.kind = SHEET_GAP};
    if (open)
      rows[n++] = (sheet_row){.id = OPT_QUIT, .kind = SHEET_DANGER, .label = tr("Quit the game")};
    else
      rows[n++] = (sheet_row){.id = OPT_SESSIONS, .label = tr("See its sessions")};
    if (!open)
      rows[n++] = (sheet_row){.id = OPT_HIDE, .label = tr("Hide this game")};
    opt = kit_sheet(name, sub, rows, n, opt, again);
    again = true;
    switch (opt) {
      case OPT_PLAY: play(g); return;
      case OPT_FAVOURITE:
        games_set_favourite(id, !g->favourite);
        if (at >= 0)   /* it has moved in the order: the selection follows it */
          at = place_of(id);
        break;
      case OPT_DISPLAY: pick_display(&o); break;
      case OPT_BITRATE: pick_bitrate(&o); break;
      case OPT_BUTTONS: pick_buttons(&o); break;
      case OPT_SESSIONS: sessions_show_game(id); return;
      case OPT_HIDE: hide(id, name); return;
      case OPT_QUIT:
        if (ask_quit(name) && play_quit())
          kit_toast(tr("%s is closed"), name);
        pcs_look_again();
        return;
      default: return;
    }
  }
}

/* ---------------- what the user does ---------------- */

/* The plain layout: from one end of a row to the next, never out of the grid. */
static void move_plain(unsigned pressed) {
  int count = count_shown();
  if ((pressed & SCE_CTRL_LEFT) && at > 0)
    at--;
  if ((pressed & SCE_CTRL_RIGHT) && at + 1 < count)
    at++;
  if ((pressed & SCE_CTRL_DOWN) && at / P_COLS < rows() - 1)
    at = at + P_COLS < count ? at + P_COLS : count - 1;
  if ((pressed & SCE_CTRL_UP) && at >= P_COLS)
    at -= P_COLS;
}

/* True when the selection leaves for the menu. */
static bool move(unsigned pressed) {
  if (K_PLAIN) {
    move_plain(pressed);
    return false;
  }
  int count = games()->shown;
  if (pressed & SCE_CTRL_LEFT) {
    if (at < 0 || at % COLS == 0)
      return true;
    at--;
  }
  if ((pressed & SCE_CTRL_RIGHT) && at >= 0 && at % COLS < COLS - 1 && at + 1 < count)
    at++;
  if (pressed & SCE_CTRL_DOWN) {
    if (at < 0)
      at = 0;
    else if (at / COLS < rows() - 1)
      at = at + COLS < count ? at + COLS : count - 1;
  }
  if (pressed & SCE_CTRL_UP)
    at = at < 0 ? -1 : at < COLS ? -1 : at - COLS;
  if (pressed & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) {   /* two rows at a time in a long list */
    int step = (pressed & SCE_CTRL_RTRIGGER) ? 2 * COLS : -2 * COLS;
    at = at < 0 ? (step > 0 ? 0 : -1) : at + step;
    if (at >= count) at = count - 1;
    if (at < 0) at = -1;
  }
  return false;
}

/* Two rows show once the large card is scrolled away; the list moves as
 * little as it can. */
static void follow(void) {
  if (K_PLAIN) {
    int row = at / P_COLS;
    if (top_row < 0)
      top_row = 0;
    top_row = row < top_row ? row : row > top_row + 1 ? row - 1 : top_row;
    return;
  }
  if (at < 0) {
    top_row = -1;
    return;
  }
  int row = at / COLS;
  if (row < top_row || (top_row < 0 && row > 0))
    top_row = row < top_row ? row : row - 1;
  else if (top_row >= 0 && row > top_row + 1)
    top_row = row - 1;
}

static bool act(const kit_input *in, bool first) {
  if (!games_pc()) {
    if (kit_confirm(in) || (in->tap == ZONE_HERO)) {
      add_pc();
      enter();
    }
    return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
  }
  if (games()->count == 0) {
    if (kit_confirm(in) || in->tap == ZONE_HERO)
      pcs_look_again();
    return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
  }
  if (!hero()) {
    if (kit_confirm(in) || in->tap == ZONE_HERO)
      for (int i = 0; i < games()->count; i++)
        games_set_hidden(games()->game[i].id, false);
    return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
  }
  int was = at;
  if (move(in->pressed))
    return true;
  if (at != was)
    ui_sound(SOUND_MOVE);
  bool open = kit_confirm(in);
  if (in->tap >= 0) {
    int place = in->tap == ZONE_HERO ? -1 : in->tap;
    open = place == at && !first;
    at = place;
    ui_sound(open ? SOUND_OPEN : SOUND_MOVE);
  }
  follow();
  const game_entry *g = selected();
  if (!g)
    return kit_cancel(in);
  if (open)
    play(g);
  else if (in->pressed & SCE_CTRL_TRIANGLE)
    options(g);
  return kit_cancel(in);
}

static int hints(theme_hint_item *out) {
  int n = 0;
  const game_entry *g = games_pc() && games()->count && hero() ? selected() : NULL;
  if (g) {
    out[n++] = (theme_hint_item){theme_confirm_glyph(), play_word(g)};
    out[n++] = (theme_hint_item){GLYPH_TRIANGLE, tr("Options")};
  } else {
    out[n++] = (theme_hint_item){theme_confirm_glyph(), !games_pc() ? tr("Add a PC") : games()->count ? tr("Show them all") : tr("Look again")};
  }
  out[n++] = (theme_hint_item){theme_cancel_glyph(), tr("Menu")};
  return n;
}

const section section_games = {"games", enter, tick, draw, act, hints};
