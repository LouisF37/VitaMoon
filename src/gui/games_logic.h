/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The games of a PC as the Vita remembers them, so that Games shows them
 * before the PC has answered: the lines of <data folder>/<PC>/games.txt, the
 * order they are shown in, and the settings kept for one game. No Vita code:
 * tools/tests/test_games.c.
 */
#pragma once

#include "library_logic.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GAMES_MAX 512
#define GAMES_HEADER "vitamoon-games 2"
/* What versions 1.1 to 1.7 left for their home screen: the first games only. */
#define GAMES_OLD_HEADER "vitamoon-home 1"

typedef struct {
  int id;
  bool favourite;
  bool hidden;             /* left out of Games on this Vita; still on the PC */
  int pc_order;            /* place in the PC's own list */
  const char *when;        /* last played, "YYYY-MM-DD HH:MM"; "" when never */
  char name[96];
} game_entry;

typedef struct {
  char covers[256];        /* folder of this PC's covers */
  int count;
  int shown;               /* those not hidden: the first ones of order[] */
  game_entry game[GAMES_MAX];
  short order[GAMES_MAX];  /* as shown: favourites, then the last played, then the PC's order;
                              the hidden ones at the end */
} games_list;

/* One tab-separated field; *p moves past it (NULL after the last one). */
static inline char *games_field(char **p) {
  char *start = *p;
  if (!start)
    return NULL;
  char *tab = strchr(start, '\t');
  if (tab)
    *tab++ = 0;
  *p = tab;
  return start;
}

static inline void games_copy(char *out, size_t n, const char *text) {
  size_t i = 0;
  for (; text && text[i] && i + 1 < n; i++)
    out[i] = text[i] == '\t' || text[i] == '\n' || text[i] == '\r' ? ' ' : text[i];
  if (n)
    out[i] = 0;
}

static inline void games_add(games_list *g, int id, const char *name) {
  if (g->count >= GAMES_MAX || id == 0)
    return;
  game_entry *e = &g->game[g->count];
  memset(e, 0, sizeof(*e));
  e->id = id;
  e->pc_order = g->count;
  e->when = "";
  games_copy(e->name, sizeof(e->name), name && *name ? name : "?");
  g->order[g->count] = (short)g->count;
  g->count++;
}

/* One line of the file (changed in place). first: it is the first one, which
 * says what file it is: false when it is another kind of file. */
static inline bool games_parse_line(games_list *g, char *line, bool first) {
  line[strcspn(line, "\r\n")] = 0;
  if (first)
    return !strcmp(line, GAMES_HEADER) || !strcmp(line, GAMES_OLD_HEADER);
  char *p = line;
  char *kind = games_field(&p);
  if (!strcmp(kind, "covers") && p) {
    games_copy(g->covers, sizeof(g->covers), p);
  } else if (!strcmp(kind, "game")) {
    char *id = games_field(&p);
    if (id && p)
      games_add(g, atoi(id), p);
  } else if (!strcmp(kind, "shelf")) {   /* old file: id, favourite, when, name */
    char *id = games_field(&p), *fav = games_field(&p), *when = games_field(&p);
    if (id && fav && when && p)
      games_add(g, atoi(id), p);
  }
  return true;
}

/* Puts order[] in the order shown (few games, already almost in order). */
static inline void games_sort(games_list *g) {
  g->shown = 0;
  for (int i = 0; i < g->count; i++) {
    g->order[i] = (short)i;
    g->shown += !g->game[i].hidden;
  }
  for (int i = 1; i < g->count; i++) {
    short moving = g->order[i];
    const game_entry *m = &g->game[moving];
    lib_sort_key key = {m->favourite, m->when, m->pc_order};
    int j = i - 1;
    for (; j >= 0; j--) {
      const game_entry *o = &g->game[g->order[j]];
      lib_sort_key other = {o->favourite, o->when, o->pc_order};
      if (o->hidden != m->hidden ? !o->hidden : lib_compare(&other, &key) <= 0)
        break;
      g->order[j + 1] = g->order[j];
    }
    g->order[j + 1] = moving;
  }
}

/* The game to go on with: the last one played, whatever the favourites. */
static inline const game_entry *games_latest(const games_list *g) {
  const game_entry *best = NULL;
  for (int i = 0; i < g->count; i++)
    if (!g->game[i].hidden && g->game[i].when[0] && (!best || strcmp(g->game[i].when, best->when) > 0))
      best = &g->game[i];
  return best;
}

/* The same games, names and covers: nothing to write. */
static inline bool games_same(const games_list *a, const games_list *b) {
  if (a->count != b->count || strcmp(a->covers, b->covers) != 0)
    return false;
  for (int i = 0; i < a->count; i++)
    if (a->game[i].id != b->game[i].id || strcmp(a->game[i].name, b->game[i].name) != 0)
      return false;
  return true;
}

/* ---------------- settings for one game ---------------- */

typedef struct {
  int id;
  int display;    /* DISPLAY_MODE_*, 0: as everywhere */
  int kbps;       /* 0: as everywhere */
  char buttons[20];   /* what each button sends (input/buttons.h, since 2.1); "": as everywhere */
} game_options;

/* Something of its own: else it is not kept. */
static inline bool game_options_any(const game_options *o) {
  return o->display || o->kbps || o->buttons[0];
}

static inline bool game_options_parse(const char *line, game_options *o) {
  memset(o, 0, sizeof(*o));
  /* the versions before read the first three alone */
  if (sscanf(line, "%d\t%d\t%d\t%19[a-z]", &o->id, &o->display, &o->kbps, o->buttons) < 3 || o->id == 0)
    return false;
  if (o->display < 0 || o->display > 2)   /* 3 was Paced, until 2.0.0-rc.3 */
    o->display = 0;
  if (o->kbps != 0 && (o->kbps < 500 || o->kbps > 50000))
    o->kbps = 0;
  return game_options_any(o);
}
