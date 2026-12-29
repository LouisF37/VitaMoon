/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Sessions: what was played, how good the connection was, where it was cut,
 * and the one thing worth trying when it was not good.
 */
#include "shell.h"
#include "games.h"
#include "guilib.h"
#include "pcs.h"
#include "play.h"
#include "say.h"
#include "../config.h"
#include "../i18n.h"
#include "../log.h"
#include "../sessions.h"

#include <psp2/ctrl.h>

#include <stdio.h>
#include <string.h>

static short shown[SESSIONS_KEPT];   /* places in sessions_list(), the latest first */
static int only_game = 0;            /* the sessions of one game, 0: all of them */
static char only_name[96];
static char pill[160];
static kit_list list = {.row_h = 61, .step = 71, .x = K_X, .y = K_TOP, .w = K_LIST_W, .h = K_LIST_H};   /* six whole rows */

static void enter(void) {
  int count;
  const session_entry *all = sessions_list(&count);
  list.count = 0;
  for (int i = count - 1; i >= 0; i--)
    if (!only_game || all[i].id == only_game)
      shown[list.count++] = (short)i;
  char now[20], length[32];
  /* a total only once the list covers these days: before, it would be too low */
  bool whole = say_now(now) && sessions_cover(all, count, now, 30);
  unsigned played = whole ? sessions_played(all, count, now, 30, only_game) : 0;
  say_length(played, length, sizeof(length));
  pill[0] = 0;
  if (only_game && whole)
    snprintf(pill, sizeof(pill), "%s \xC2\xB7 %s", only_name, played ? length : tr("not lately"));
  else if (only_game)
    snprintf(pill, sizeof(pill), "%s", only_name);
  else if (played)
    snprintf(pill, sizeof(pill), tr("Last 30 days \xC2\xB7 %s"), length);
}

void sessions_show_game(int id) {
  const game_entry *g = games_find(id);
  only_game = id;
  snprintf(only_name, sizeof(only_name), "%s", g ? g->name : "");
  list.at = 0;
  list.placed = false;
  shell_go(SECTION_SESSIONS);
  shell_stale();
}

static const session_entry *selected(void) {
  int count;
  const session_entry *all = sessions_list(&count);
  return list.at < list.count && shown[list.at] < count ? &all[shown[list.at]] : NULL;
}

/* The bitrate this session suggests for its game: only from its last one, and
 * not when the game already has it or less. *has: it does. */
static int bitrate_to_try(const session_entry *s, bool *has) {
  *has = false;
  if (sessions_last_of(s->pc, s->id) != s || !games_find(s->id))
    return 0;
  int own = games_options(s->id).kbps;
  int to = session_bitrate_to_try(s, own ? own : config_stream_bitrate(&config));
  *has = to && own && own <= to;
  return *has ? 0 : to;
}

static void lower_bitrate(const session_entry *s, int kbps) {
  char rate[32];
  game_options o = games_options(s->id);
  o.kbps = kbps;
  games_set_options(&o);
  say_bitrate(kbps, rate, sizeof(rate));
  LOGI("sessions", "app %d: %d kbps from now on, on the advice of its last session", s->id, kbps);
  kit_toast(tr("%s: %s from the next time on"), s->name, rate);
}

static const char *advice(const session_entry *s, char *buf, size_t n) {
  bool lowered;
  bitrate_to_try(s, &lowered);
  if (lowered) {
    char rate[32];
    say_bitrate(games_options(s->id).kbps, rate, sizeof(rate));
    snprintf(buf, n, tr("This game now asks for %s: play it again to compare."), rate);
    return buf;
  }
  switch (session_advice(s)) {
    case SESSION_SAY_FINE: return tr("Nothing to report: the picture never stopped.");
    case SESSION_SAY_SOUND:
      snprintf(buf, n, i18n_plural((unsigned)s->sound) ? tr("The picture held, but the sound broke up %d times.")
                                                       : tr("The picture held, but the sound broke up %d time."), s->sound);
      return buf;
    case SESSION_SAY_FINE_CUTS: return tr("Nothing to worry about: only short cuts.");
    case SESSION_SAY_HELD:
      snprintf(buf, n, tr("The connection held. The bitrate limited the picture %d %% of the time: a higher one would be sharper."), s->held);
      return buf;
    case SESSION_SAY_FAR:
      snprintf(buf, n, tr("The Wi-Fi signal was weak (%d %%). Play closer to the box."), s->signal);
      return buf;
    case SESSION_SAY_AWAY: return tr("The way to the PC was irregular. A lower bitrate often helps when away.");
    case SESSION_SAY_WIFI: return tr("The Wi-Fi dropped although its signal was good. Try another channel on the box, in 2.4 GHz.");
    case SESSION_SAY_PC: return tr("The Wi-Fi held, but the PC sent few pictures. Close its other programs, or ease the game.");
    default: return tr("Played before version 2.0, which did not keep the detail of the cuts.");
  }
}

static void draw_timeline(const session_entry *s, float x, float y, float w) {
  theme_rounded_rect(x, y, w, 26, 6, theme_alpha(s->marks[0] ? TH_OK : TH_TEXT3, 56));
  for (int i = 0; s->marks[i]; i++) {
    if (s->marks[i] == '.')
      continue;
    bool long_one = s->marks[i] == 'C';
    float cw = w / SESSION_MARKS, top = s->marks[i] == 's' ? 13 : 0;   /* the sound only: half as tall */
    theme_rect(x + i * cw, y + top, long_one ? cw + 1 : cw * 0.6f, 26 - top, long_one ? TH_ERR : TH_WARN);
  }
}

static void draw_card(const session_entry *s) {
  const float x = K_CARD_X + K_CARD_PAD, w = K_CARD_W - 2 * K_CARD_PAD;
  char text[200], length[32], value[48], buf[200];
  const char *say = advice(s, buf, sizeof(buf));
  bool sound = s->sound >= 0;
  float after = K_TOP + (sound ? 290 : 252);   /* the last line of figures */
  kit_card(K_TOP, kit_text_end(after + 64, TS_SMALL, say, (int)w, 3, 21));
  session_rating r = session_rate(s);
  theme_text_fit(x, K_TOP + 38, TH_TEXT, TS_LEAD, say_connection(r), (int)w);
  say_length(s->seconds, length, sizeof(length));
  char battery[48] = "";
  if (s->battery > 0)
    snprintf(battery, sizeof(battery), tr("%d %% of the battery"), s->battery);
  snprintf(text, sizeof(text), "%s%s%s%s%s", length, s->away ? " \xC2\xB7 " : "", s->away ? tr("away") : "",
           battery[0] ? " \xC2\xB7 " : "", battery);
  theme_text_fit(x, K_TOP + 62, TH_TEXT3, TS_SMALL, text, (int)w);
  draw_timeline(s, x, K_TOP + 80, w);
  if (s->start_ms > 0) {
    char tenths[16];
    say_tenths((s->start_ms + 50) / 100, tenths, sizeof(tenths));
    snprintf(text, sizeof(text), tr("Connected in %s s"), tenths);
    theme_text(x, K_TOP + 126, TH_TEXT3, TS_SMALL, text);
  } else {
    theme_text(x, K_TOP + 126, TH_TEXT3, TS_SMALL, tr("Start"));
  }
  if (s->cuts >= 0) {
    int moments = session_moments(s->marks);
    if (s->cuts > 0)
      snprintf(text, sizeof(text), i18n_plural((unsigned)s->cuts) ? tr("%d cuts") : tr("%d cut"), s->cuts);
    else if (moments > 0)
      snprintf(text, sizeof(text), i18n_plural((unsigned)moments) ? tr("%d bad moments") : tr("%d bad moment"), moments);
    else
      snprintf(text, sizeof(text), "%s", tr("no cut"));
    theme_text_right(x + w, K_TOP + 126, TH_TEXT3, TS_SMALL, text);
  }
  snprintf(value, sizeof(value), "%d ms", (s->delay_x10 + 5) / 10);
  kit_pair(x, K_TOP + 138, w, tr("Delay on the Vita"), value);
  snprintf(value, sizeof(value), "%d", (s->fps_x10 + 5) / 10);
  kit_pair(x, K_TOP + 176, w, tr("Pictures a second"), value);
  if (s->kbps)
    say_bitrate((int)s->kbps, value, sizeof(value));
  else
    snprintf(value, sizeof(value), "-");
  kit_pair(x, K_TOP + 214, w, tr("Average bitrate"), value);
  snprintf(value, sizeof(value), "%u", s->lost);
  kit_pair(x, K_TOP + 252, w, tr("Pictures lost"), value);
  if (sound) {
    snprintf(value, sizeof(value), "%d", s->sound);
    kit_pair(x, K_TOP + 290, w, tr("Gaps in the sound"), value);
  }
  kit_text(x, after + 64, TS_SMALL, TH_TEXT2, say, (int)w, 3, 21);
}

static void draw(bool on) {
  if (pill[0])
    kit_pill(pill, 0, 0);
  if (list.count == 0) {
    theme_text(K_X, K_TOP + 32, TH_TEXT, TS_LEAD, tr("Nothing played yet"));
    kit_text(K_X, K_TOP + 64, TS_BODY, TH_TEXT2,
             tr("After each game you will see here how good the connection was, and what to try when it was not."), 620, 3, 28);
    return;
  }
  int count;
  const session_entry *all = sessions_list(&count);
  kit_list_begin(&list);
  for (int i = 0; i < list.count; i++) {
    if (!kit_list_seen(&list, i) || shown[i] >= count)
      continue;
    const session_entry *s = &all[shown[i]];
    char when[64];
    say_when(s->when, when, sizeof(when));
    session_rating r = session_rate(s);
    kit_row_look look = {.label = s->name, .sub = when, .dot = say_rating_color(r), .value = say_rating(r),
                         .value_color = say_rating_color(r), .on = on && i == list.at};
    kit_row(i, list.x, kit_list_y(&list, i), list.w, list.row_h, &look);
  }
  kit_list_end(&list);
  if (selected())
    draw_card(selected());
}

enum { OPT_AGAIN = 1, OPT_BITRATE, OPT_REPORT, OPT_ONLY, OPT_ALL, OPT_REMOVE };

static void play_again(const session_entry *s) {
  const game_entry *g = games_find(s->id);
  if (!g) {
    kit_error(tr("This game is not on the PC in use"), "%s",
              tr("Choose its PC in the PC section, or add the game in Sunshine."));
    return;
  }
  char name[96];
  int id = g->id;
  snprintf(name, sizeof(name), "%s", g->name);
  if (play_paused() || pcs_ready(games_pc_index()))
    play_game(id, name);
  pcs_look_again();
}

static void options(const session_entry *s) {
  char when[64];
  say_when(s->when, when, sizeof(when));
  sheet_row rows[6];
  bool lowered;
  int to = bitrate_to_try(s, &lowered);
  int n = 0;
  memset(rows, 0, sizeof(rows));
  rows[n++] = (sheet_row){.id = OPT_AGAIN, .label = tr("Play again")};
  if (to) {
    rows[n] = (sheet_row){.id = OPT_BITRATE, .label = tr("Lower the bitrate")};
    say_bitrate(to, rows[n++].value, sizeof(rows[0].value));
  }
  if (only_game)
    rows[n++] = (sheet_row){.id = OPT_ALL, .label = tr("See all the sessions")};
  else
    rows[n++] = (sheet_row){.id = OPT_ONLY, .label = tr("Only this game")};
  rows[n++] = (sheet_row){.id = OPT_REPORT, .label = tr("Report on a phone")};
  rows[n++] = (sheet_row){.kind = SHEET_GAP};
  rows[n++] = (sheet_row){.id = OPT_REMOVE, .kind = SHEET_DANGER, .label = tr("Remove from the list")};
  switch (kit_sheet(s->name, when, rows, n, 0, false)) {
    case OPT_AGAIN: play_again(s); break;
    case OPT_BITRATE: lower_bitrate(s, to); break;
    case OPT_REPORT: {
      int count, place = shown[list.at];
      const session_entry *all = sessions_list(&count);
      report_screen(s, place + 1 < count ? all[place + 1].when : "");
      break;
    }
    case OPT_ONLY:
      snprintf(only_name, sizeof(only_name), "%s", s->name);
      only_game = s->id;
      list.at = 0;
      enter();
      break;
    case OPT_ALL:
      only_game = 0;
      list.at = 0;
      enter();
      break;
    case OPT_REMOVE:
      sessions_remove(shown[list.at]);
      enter();
      break;
    default: break;
  }
}

static bool act(const kit_input *in, bool first) {
  kit_list_move(&list, in->pressed);
  const session_entry *s = selected();
  if (shell_touch(in, first, list.count, &list.at) || kit_confirm(in)) {
    if (s)
      play_again(s);
  } else if ((in->pressed & SCE_CTRL_SQUARE) && s) {
    bool lowered;
    int to = bitrate_to_try(s, &lowered);
    if (to)
      lower_bitrate(s, to);
  } else if ((in->pressed & SCE_CTRL_TRIANGLE) && s) {
    options(s);
  } else if (kit_cancel(in) && only_game) {   /* back to all of them first */
    only_game = 0;
    list.at = 0;
    enter();
    return false;
  }
  return kit_cancel(in) || (in->pressed & SCE_CTRL_LEFT);
}

static int hints(theme_hint_item *out) {
  int n = 0;
  if (list.count) {
    out[n++] = (theme_hint_item){theme_confirm_glyph(), tr("Play again")};
    out[n++] = (theme_hint_item){GLYPH_TRIANGLE, tr("Options")};
  }
  out[n++] = (theme_hint_item){theme_cancel_glyph(), only_game ? tr("All the sessions") : tr("Menu")};
  bool lowered;
  int to = list.count && selected() ? bitrate_to_try(selected(), &lowered) : 0;
  if (to) {   /* not always there: last, so that the others stay where they are */
    static char to_try[64];
    char rate[32];
    say_bitrate(to, rate, sizeof(rate));
    snprintf(to_try, sizeof(to_try), tr("Lower to %s"), rate);
    out[n++] = (theme_hint_item){GLYPH_SQUARE, to_try};
  }
  return n;
}

const section section_sessions = {"sessions", enter, NULL, draw, act, hints};
