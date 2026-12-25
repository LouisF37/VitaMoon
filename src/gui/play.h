/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * From a game chosen in the menus to the end of its stream: the PC is found
 * (and woken up), the game started, the stream prepared, each step shown and
 * the whole thing cancelled with O; then the pause, the reconnection, the end.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Starts a game of the PC in use (games_pc), or goes back into it when it is
 * already open. Returns once the stream is paused or over, or if it could not
 * start (said on screen). */
void play_game(int id, const char *name);
/* Quits the game open on the PC. True when it is closed. */
bool play_quit(void);

/* The game open on the PC, as far as is known (0: none), and its name. */
int play_open_id(void);
/* What the update of the games learnt (games_update_done). */
void play_note_open(int id, const char *name);

/* A stream is paused: the PC's name, and for how many seconds. */
bool play_paused(void);
const char *play_paused_pc(void);
unsigned play_paused_s(void);
/* Ends the paused stream, if any, leaving its game open: before VitaMoon
 * closes or another PC is used. */
void play_leave(void);

/* Opens a session with a PC that is not saved as paired yet: shared with the
 * pairing (add_pc.c). Returns a GS_* code. */
struct _SERVER_DATA;
int play_open_pc(struct _SERVER_DATA *server, const char *name, char *address, unsigned short port);
/* Says why a PC could not be reached (a GS_* code). */
void play_say_unreachable(int code, const char *pc);

#ifdef UI_PREVIEW
void play_preview_steps(const char *game, const char *pc, int step, float part, const char *note);
void play_preview_reconnect(const char *pc, int seconds);
void play_preview_paused(const char *pc, int id, const char *name);
#endif
