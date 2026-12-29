/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sessions played, kept in <data folder>/sessions.txt (sessions_logic.h):
 * written when a stream ends or is paused, read by the Sessions screen and by
 * Games, which shows when each game was last played.
 */
#pragma once

#include "sessions_logic.h"

/* The list, the oldest first; read from the memory card the first time. */
const session_entry *sessions_list(int *count);
/* The last session of a game of a PC (two PCs may give a game the same number),
 * NULL when it was never played from this Vita. */
const session_entry *sessions_last_of(const char *pc, int id);
/* A PC changed its name: its sessions follow it. */
void sessions_rename_pc(const char *from, const char *to);

/* A stream starts: what comes next may go on with the last session. */
void sessions_stream_begin(void);
/* What the stream has done so far (at a pause) or in all (at its end): takes
 * the place of what the same stream wrote before. */
void sessions_stream_save(const session_entry *stream);

/* Takes one off the list. */
void sessions_remove(int index);
/* The last session of a game known from a version before 2.0, which kept one
 * per game without its timeline. Not written until sessions_import_end(). */
void sessions_import(const session_entry *old);
void sessions_import_end(void);
/* Whether sessions.txt was there (nothing to import then). */
bool sessions_known(void);
