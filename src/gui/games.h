/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The games of the PC in use: what the Vita remembers of them, brought up to
 * date in the background as soon as the PC answers. Menu thread only, except
 * the update itself, which works on its own copy.
 */
#pragma once

#include "games_logic.h"
#include "../device.h"

#include <vita2d.h>

/* The PC in use: the one whose games are shown (config.active_pc, else the
 * first one paired). NULL when no PC is paired. */
device_info_t *games_pc(void);
int games_pc_index(void);
void games_use_pc(const char *name);

/* Reads the games of the PC in use, with their last sessions and favourites. */
void games_load(void);
const games_list *games(void);
const game_entry *games_find(int id);
void games_set_favourite(int id, bool on);
/* Leaves a game out of Games, or puts it back. */
void games_set_hidden(int id, bool on);

game_options games_options(int id);
void games_set_options(const game_options *o);

/* ---- the update ---- */

/* Asks the PC, in the background, for its games and what is running. Nothing
 * if an update is under way. */
void games_update_start(void);
/* Ends it, waiting for the request in progress: before anything else talks to
 * a PC. */
void games_update_stop(void);
/* The same without waiting: it ends within a second or so, and is no longer
 * running then. games_update_stop() is still to be called. */
void games_update_cancel(void);
bool games_update_running(void);
/* A game is being started: the update ends as soon as the PC has said how it is,
 * without asking for its games. games_update_stop() is still to be called. */
void games_update_hurry(void);
/* What the PC in use said less than SERVER_FRESH_MS ago at this address, once:
 * the caller's then (its serverInfo.address is to be set). False: to be asked. */
#define SERVER_FRESH_MS 30000
struct _SERVER_DATA;
/* What it said no longer holds: a game was started or quit since. */
void games_forget_server(void);
bool games_take_server(struct _SERVER_DATA *to, const char *pc, const char *address, uint16_t port);
/* Once after each update that got an answer: true, and *running is the game
 * open on the PC (0: none). The list is already the new one. */
bool games_update_done(int *running);

/* ---- covers ---- */

/* The cover of a game, NULL until it is loaded (or if there is none). Asks
 * for it: games_covers_tick() loads one a frame. */
vita2d_texture *games_cover(int id);
void games_covers_tick(void);
/* Frees them all, before a stream. */
void games_covers_free(void);
