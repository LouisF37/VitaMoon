/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * VitaMoon's one screen: the menu on the left, always there, and the section
 * chosen in it on the right.
 */
#pragma once

#include "kit.h"
#include "../sessions_logic.h"
#include "sound.h"

enum { SECTION_GAMES, SECTION_PCS, SECTION_SESSIONS, SECTION_SETTINGS, SECTION_HELP, SECTION_COUNT };

typedef struct {
  const char *key;                          /* for the log and the preview */
  /* It is shown, or shown again after a game or a full screen: reads its data. */
  void (*enter)(void);
  /* Before each of its frames; NULL: nothing. */
  void (*tick)(void);
  /* on: the selection is in it (not in the menu). */
  void (*draw)(bool on);
  /* What the user did in it; true gives the selection back to the menu.
   * first: the selection just came in with this touch, which only selects. */
  bool (*act)(const kit_input *in, bool first);
  int (*hints)(theme_hint_item *out);
} section;

extern const section section_games, section_pcs, section_sessions, section_settings, section_help;

/* Goes to a section, the selection in it. */
void shell_go(int which);
/* Something else was on screen (a game, a full screen): the section reads its
 * data again. */
void shell_stale(void);
/* Shows it all until the user quits. */
void shell_run(void);

/* Looks for a new version, downloads and installs it (update_screen.c). */
void update_screen(void);
/* Gives the files of a session to a phone (report_screen.c). */
void report_screen(const session_entry *s, const char *next);

/* The sessions of one game only (its options, in Games). */
void sessions_show_game(int id);

/* For the lists: a touch selects, a touch on what is selected acts. True when
 * it acts. */
static inline bool shell_touch(const kit_input *in, bool first, int count, int *at) {
  if (in->tap < 0 || in->tap >= count)
    return false;
  bool same = in->tap == *at && !first;
  ui_sound(same ? SOUND_OPEN : SOUND_MOVE);
  *at = in->tap;
  return same;
}
