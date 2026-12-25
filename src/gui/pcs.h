/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The PCs paired with this Vita: how each one answers, and the PC section.
 */
#pragma once

#include "../device.h"

#include <stdbool.h>

#define PC_LOOKING -1   /* the first look at the network is not over */

/* What the menus do in the background, once a frame: the network scan, and
 * the games of the PC in use once it answers. */
void pcs_tick(void);
/* Looks again at once (after a game, a change of connection). */
void pcs_look_again(void);

/* HOST_STATE_* (route.h) or PC_LOOKING, for the connection in use. */
int pcs_state(int index);
const char *pcs_state_text(int state);
unsigned int pcs_state_color(int state);
/* Whether it can be asked for a game now. */
bool pcs_answers(int state);
/* Sends the wake-up signal, and says so. */
void pcs_wake(const device_info_t *pc);
/* Before a game: the questions the scan raises (the PC is at another address,
 * the Vita is not where the connection says). False: the user gave up. */
bool pcs_ready(int index);
/* The other connection, saved. */
void pcs_set_away(bool away);
