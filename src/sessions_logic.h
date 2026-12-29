/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sessions played, as the Sessions screen lists them: one line of
 * <data folder>/sessions.txt each. How a line is written and read, how two
 * streams of one evening become one session, how good a session was. No Vita
 * code: tools/tests/test_sessions.c.
 */
#pragma once

#include "gui/library_logic.h"   /* moments, days */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SESSION_MARKS 60          /* the timeline: one character per 60th of the session */
#define SESSION_CUT_MS 300        /* no picture for this long: a cut the player sees */
#define SESSION_SOUND_MARK 3      /* the sound ran out this often in a few seconds: a bad moment */
#define SESSION_JOIN_S 180        /* a stream that starts this soon after goes on with the session */
#define SESSIONS_KEPT 200
#define SESSIONS_HEADER "vitamoon-sessions 1"

typedef struct {
  char when[20];                  /* start, "YYYY-MM-DD HH:MM" */
  int id;                         /* the game's number on the PC */
  unsigned seconds;
  int fps_x10;                    /* pictures shown a second */
  int asked_fps;                  /* what the stream was asked for; 0: not known */
  int asked_kbps;                 /* ... and its bitrate (since 2.0.0-rc.1); 0: not known */
  int delay_x10;                  /* first packet to screen, ms */
  unsigned kbps;
  unsigned lost;                  /* pictures lost on the way */
  int sound;                      /* times the sound ran out (since 2.0.0-rc.4); -1: not known */
  int cuts;                       /* of SESSION_CUT_MS or more; -1: not known */
  unsigned frozen_ms;             /* all the cuts together */
  int signal;                     /* Wi-Fi signal, %; -1: not known */
  int battery;                    /* % of the battery used (since 2.1); -1: not known, or on its charger */
  int held;                       /* % of the time at the limit of the bitrate (since 2.1); -1: not known */
  int start_ms;                   /* from the press to the first picture (since 2.1); 0: not known */
  bool away;
  char marks[SESSION_MARKS + 1];  /* '.': nothing, 's': the sound only, 'c': a cut, 'C': over a second; "" when not known */
  char pc[64];
  char name[96];
} session_entry;

/* ---------------- one line ---------------- */

static inline void session_copy(char *out, size_t n, const char *text) {
  size_t i = 0;
  for (; text && text[i] && i + 1 < n; i++)
    out[i] = text[i] == '\t' || text[i] == '\n' || text[i] == '\r' ? ' ' : text[i];
  if (n)
    out[i] = 0;
}

static inline int session_format(const session_entry *s, char *out, size_t n) {
  /* "60@8000", "7+180": the versions before read the 60 and the 7, and leave the rest */
  char asked[32], lost[32], played[64];
  if (s->battery >= 0 || s->held >= 0 || s->start_ms > 0)   /* "2520;8;60;5200": the same */
    snprintf(played, sizeof(played), "%u;%d;%d;%d", s->seconds, s->battery, s->held, s->start_ms);
  else
    snprintf(played, sizeof(played), "%u", s->seconds);
  snprintf(lost, sizeof(lost), s->sound >= 0 ? "%u+%d" : "%u", s->lost, s->sound);
  snprintf(asked, sizeof(asked), s->asked_kbps > 0 ? "%d@%d" : "%d", s->asked_fps, s->asked_kbps);
  int w = snprintf(out, n, "%s\t%d\t%s\t%d\t%s\t%d\t%u\t%s\t%d\t%u\t%d\t%d\t%s\t%s\t%s\n", s->when, s->id, played,
                   s->fps_x10, asked, s->delay_x10, s->kbps, lost, s->cuts, s->frozen_ms, s->signal,
                   s->away ? 1 : 0, s->marks[0] ? s->marks : "-", s->pc[0] ? s->pc : "-", s->name);
  return w > 0 && (size_t)w < n ? w : -1;
}

/* Reads one line (changed in place, with or without its line break). */
static inline bool session_parse(char *line, session_entry *s) {
  char *field[15];
  int n = 0;
  line[strcspn(line, "\r\n")] = 0;
  for (char *p = line; p && n < 15; n++) {
    field[n] = p;
    p = n < 14 ? strchr(p, '\t') : NULL;
    if (p)
      *p++ = 0;
  }
  if (n < 15)
    return false;
  memset(s, 0, sizeof(*s));
  lib_moment m;
  if (!lib_parse_moment(field[0], &m))
    return false;
  session_copy(s->when, sizeof(s->when), field[0]);
  s->id = atoi(field[1]);
  s->seconds = (unsigned)strtoul(field[2], NULL, 10);
  s->battery = s->held = -1;
  if (sscanf(field[2], "%*u;%d;%d;%d", &s->battery, &s->held, &s->start_ms) != 3) {
    s->battery = s->held = -1;
    s->start_ms = 0;
  }
  s->fps_x10 = atoi(field[3]);
  s->asked_fps = atoi(field[4]);
  const char *kbps = strchr(field[4], '@');
  s->asked_kbps = kbps ? atoi(kbps + 1) : 0;
  s->delay_x10 = atoi(field[5]);
  s->kbps = (unsigned)strtoul(field[6], NULL, 10);
  s->lost = (unsigned)strtoul(field[7], NULL, 10);
  const char *sound = strchr(field[7], '+');
  s->sound = sound ? atoi(sound + 1) : -1;
  s->cuts = atoi(field[8]);
  s->frozen_ms = (unsigned)strtoul(field[9], NULL, 10);
  s->signal = atoi(field[10]);
  s->away = field[11][0] == '1';
  if (strcmp(field[12], "-") != 0 && strlen(field[12]) == SESSION_MARKS)
    session_copy(s->marks, sizeof(s->marks), field[12]);
  session_copy(s->pc, sizeof(s->pc), strcmp(field[13], "-") ? field[13] : "");
  session_copy(s->name, sizeof(s->name), field[14]);
  return s->id != 0;
}

/* The PC's name is cut to its place in the list: compared as it is kept there. */
static inline bool session_same_pc(const session_entry *s, const char *pc) {
  char kept[sizeof(s->pc)];
  session_copy(kept, sizeof(kept), pc);
  return strcmp(s->pc, kept) == 0;
}

/* Of this game, on this PC; a session of the first versions names no PC. */
static inline bool session_is_of(const session_entry *s, const char *pc, int id) {
  return s->id == id && (!pc || !pc[0] || !s->pc[0] || session_same_pc(s, pc));
}

static inline int session_rename_pc(session_entry *s, const char *from, const char *to) {
  if (!from || !from[0] || !session_same_pc(s, from))
    return 0;
  session_copy(s->pc, sizeof(s->pc), to);
  return 1;
}

/* ---------------- the timeline ---------------- */

static inline char session_worse(char a, char b) {
  static const char k_worst_first[] = "Ccs";
  for (const char *m = k_worst_first; *m; m++)
    if (a == *m || b == *m)
      return *m;
  return '.';
}

/* Fits `count` marks (one per fixed length of time) into SESSION_MARKS: a cut
 * is never lost, whatever the length of the session. */
static inline void session_squeeze(const char *marks, int count, char out[SESSION_MARKS + 1]) {
  for (int i = 0; i < SESSION_MARKS; i++)
    out[i] = '.';
  out[SESSION_MARKS] = 0;
  if (count <= 0)
    return;
  for (int i = 0; i < count; i++) {
    int at = (int)((long long)i * SESSION_MARKS / count);
    out[at] = session_worse(out[at], marks[i]);
  }
}

/* How many stretches of the timeline had something. */
static inline int session_moments(const char *marks) {
  int n = 0;
  for (int i = 0; marks[i]; i++)
    if (marks[i] != '.' && (i == 0 || marks[i - 1] == '.'))
      n++;
  return n;
}

/* ---------------- one evening, one session ---------------- */

/* Seconds from the start of a to the start of b (their minutes are known). */
static inline long session_between(const session_entry *a, const session_entry *b) {
  lib_moment x, y;
  if (!lib_parse_moment(a->when, &x) || !lib_parse_moment(b->when, &y))
    return -1;
  return (lib_days(y.year, y.month, y.day) - lib_days(x.year, x.month, x.day)) * 86400L +
         (y.hour - x.hour) * 3600L + (y.minute - x.minute) * 60L;
}

/* b goes on with a: the same game on the same PC, soon after a ended (the
 * connection was lost and came back, or was started again from the menu). */
static inline bool session_follows(const session_entry *a, const session_entry *b) {
  if (a->id != b->id || strcmp(a->pc, b->pc) != 0)
    return false;
  long gap = session_between(a, b);
  return gap >= 0 && gap <= (long)a->seconds + SESSION_JOIN_S;
}

static inline int session_mean(int a, unsigned sa, int b, unsigned sb) {
  return sa + sb ? (int)(((long long)a * sa + (long long)b * sb) / (sa + sb)) : 0;
}

/* a then b as one session. */
static inline void session_join(const session_entry *a, const session_entry *b, session_entry *out) {
  session_entry r = *a;
  r.seconds = a->seconds + b->seconds;
  r.fps_x10 = session_mean(a->fps_x10, a->seconds, b->fps_x10, b->seconds);
  r.asked_fps = b->asked_fps ? b->asked_fps : a->asked_fps;
  r.asked_kbps = b->asked_kbps ? b->asked_kbps : a->asked_kbps;
  r.delay_x10 = session_mean(a->delay_x10, a->seconds, b->delay_x10, b->seconds);
  r.kbps = (unsigned)session_mean((int)a->kbps, a->seconds, (int)b->kbps, b->seconds);
  r.lost = a->lost + b->lost;
  r.sound = a->sound < 0 || b->sound < 0 ? -1 : a->sound + b->sound;
  r.cuts = a->cuts < 0 || b->cuts < 0 ? -1 : a->cuts + b->cuts;
  r.frozen_ms = a->frozen_ms + b->frozen_ms;
  r.battery = a->battery < 0 || b->battery < 0 ? -1 : a->battery + b->battery;
  r.held = a->held < 0 ? b->held : b->held < 0 ? a->held : session_mean(a->held, a->seconds, b->held, b->seconds);
  r.signal = a->signal < 0 ? b->signal : b->signal < 0 ? a->signal : session_mean(a->signal, a->seconds, b->signal, b->seconds);
  r.marks[0] = 0;
  if (a->marks[0] && b->marks[0] && r.seconds) {
    /* each half takes the part of the line that its length gives it */
    int first = (int)((long long)SESSION_MARKS * a->seconds / r.seconds);
    if (first < 1) first = 1;
    if (first > SESSION_MARKS - 1) first = SESSION_MARKS - 1;
    memset(r.marks, '.', SESSION_MARKS);
    r.marks[SESSION_MARKS] = 0;
    for (int i = 0; i < SESSION_MARKS; i++) {
      int p = i * first / SESSION_MARKS, q = first + i * (SESSION_MARKS - first) / SESSION_MARKS;
      r.marks[p] = session_worse(r.marks[p], a->marks[i]);
      r.marks[q] = session_worse(r.marks[q], b->marks[i]);
    }
  }
  *out = r;
}

/* ---------------- how good it was ---------------- */

typedef enum { SESSION_UNRATED, SESSION_GOOD, SESSION_AVERAGE, SESSION_BAD } session_rating;

/* From what the player sees: how often the picture stopped, for how long in
 * all, and how many of the pictures asked for were shown. A short session is
 * judged as ten minutes would be, so that one cut does not make it a bad one. */
static inline session_rating session_rate(const session_entry *s) {
  if (s->seconds == 0 || s->cuts < 0 || s->asked_fps <= 0)
    return SESSION_UNRATED;
  unsigned over = s->seconds > 600 ? s->seconds : 600;
  int per_ten_min_x10 = (int)((long long)s->cuts * 6000 / over);
  int frozen_x1000 = (int)((long long)s->frozen_ms / s->seconds);
  int shown_pct = s->fps_x10 * 10 / s->asked_fps;
  if (per_ten_min_x10 > 80 || frozen_x1000 > 30 || shown_pct < 70)
    return SESSION_BAD;
  if (per_ten_min_x10 > 20 || frozen_x1000 > 6 || shown_pct < 88)
    return SESSION_AVERAGE;
  return SESSION_GOOD;
}

/* What Sunshine leaves to the pictures of the bitrate it is asked for: the
 * error correction (20 %), the sound and the rest are taken off (its
 * src/nvhttp.cpp and src/stream.cpp). */
static inline unsigned session_picture_kbps(unsigned asked) {
  unsigned k = asked * 4 / 5;
  k -= k / 5 < 96 ? k / 5 : 96;
  k -= k / 10 < 500 ? k / 10 : 500;
  return k;
}

/* A second that used nearly all of it: the pictures could have been sharper.
 * On the recordings of December 2026 a fight or a walk stays there, a still
 * menu far below. */
static inline bool session_second_held(unsigned kbps, unsigned asked) {
  return asked > 0 && kbps * 10ull >= session_picture_kbps(asked) * 9ull;
}

#define SESSION_HELD_PCT 40           /* from there on, worth saying */
#define SESSION_HELD_MAX_KBPS 12000   /* more brought nothing visible on the Vita's screen */

/* The one sentence worth saying about it. */
typedef enum {
  SESSION_SAY_NOTHING_KNOWN,   /* an older session: no timeline was kept */
  SESSION_SAY_FINE,            /* no cut at all */
  SESSION_SAY_SOUND,           /* the picture was good, the sound was not */
  SESSION_SAY_FINE_CUTS,       /* good, with a few short cuts */
  SESSION_SAY_HELD,            /* good, but the bitrate kept the picture from being sharper */
  SESSION_SAY_FAR,             /* the signal was weak: closer to the box */
  SESSION_SAY_AWAY,            /* away: a lower bitrate */
  SESSION_SAY_WIFI,            /* cuts with a good signal: another channel */
  SESSION_SAY_PC,              /* no cuts, pictures missing: the PC did not keep up */
} session_say;

static inline session_say session_advice(const session_entry *s) {
  session_rating r = session_rate(s);
  if (r == SESSION_UNRATED)
    return SESSION_SAY_NOTHING_KNOWN;
  unsigned over = s->seconds > 600 ? s->seconds : 600;
  if (r == SESSION_GOOD) {
    if (s->sound > 0 && (long long)s->sound * 600 / over >= 10)   /* once a minute: it is heard */
      return SESSION_SAY_SOUND;
    if (s->held >= SESSION_HELD_PCT && s->asked_kbps > 0 && s->asked_kbps < SESSION_HELD_MAX_KBPS)
      return SESSION_SAY_HELD;
    return s->cuts ? SESSION_SAY_FINE_CUTS : SESSION_SAY_FINE;
  }
  bool cut_often = (long long)s->cuts * 6000 / over > 20 || s->frozen_ms / s->seconds > 6;
  if (!cut_often && s->lost * 50ull < (unsigned long long)s->seconds * (unsigned)s->asked_fps)
    return SESSION_SAY_PC;
  if (s->signal >= 0 && s->signal < 50)
    return SESSION_SAY_FAR;
  return s->away ? SESSION_SAY_AWAY : SESSION_SAY_WIFI;
}

/* The bitrate to try after a session that the network spoiled: about three
 * quarters of the one it had, among those the settings offer. 0: none, the
 * advice is another one or it is already the lowest. now: what the game would
 * have today, for a session that does not say. */
static inline int session_bitrate_to_try(const session_entry *s, int now) {
  static const int k_steps[] = {15000, 12000, 10000, 8000, 6000, 5000, 4000, 3000};
  session_say why = session_advice(s);
  if (why != SESSION_SAY_FAR && why != SESSION_SAY_AWAY && why != SESSION_SAY_WIFI)
    return 0;
  int had = s->asked_kbps > 0 ? s->asked_kbps : now;
  for (int i = 0; i < (int)(sizeof(k_steps) / sizeof(k_steps[0])); i++)
    if ((long long)k_steps[i] * 100 <= (long long)had * 78)
      return k_steps[i];
  return 0;
}

/* ---------------- the list ---------------- */

/* Seconds played in the last `days` days, for one game (id) or all (0). */
static inline unsigned sessions_played(const session_entry *list, int count, const char *today, int days, int id) {
  lib_moment now, m;
  unsigned total = 0;
  if (!lib_parse_moment(today, &now))
    return 0;
  for (int i = 0; i < count; i++) {
    if ((id && list[i].id != id) || !lib_parse_moment(list[i].when, &m))
      continue;
    long ago = lib_days(now.year, now.month, now.day) - lib_days(m.year, m.month, m.day);
    if (ago >= 0 && ago < days)
      total += list[i].seconds;
  }
  return total;
}

/* Whether the list tells all that was played in the last `days` days: it was
 * already kept before them. What 1.x left (cuts < 0) is only the last session
 * of each game. */
static inline bool sessions_cover(const session_entry *list, int count, const char *today, int days) {
  lib_moment now, m;
  if (!lib_parse_moment(today, &now))
    return false;
  for (int i = 0; i < count; i++)
    if (list[i].cuts >= 0 && lib_parse_moment(list[i].when, &m))
      return lib_days(now.year, now.month, now.day) - lib_days(m.year, m.month, m.day) >= days;
  return false;
}

/* The entry to drop to make room in a list in order of time: the oldest one
 * that is not the last session of its game (Games says when each was played),
 * else the oldest. */
static inline int sessions_to_drop(const session_entry *list, int count) {
  for (int i = 0; i < count; i++)
    for (int j = i + 1; j < count; j++)
      if (list[j].id == list[i].id)
        return i;
  return 0;
}
