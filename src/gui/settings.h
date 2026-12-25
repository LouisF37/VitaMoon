/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The Settings section, and what the other screens need to know of it.
 */
#pragma once

#include "kit.h"

/* The name of a display (DISPLAY_MODE_*), and the three of them to choose
 * from: returns how many, their modes in `modes`. */
const char *settings_display_name(int mode);
int settings_display_choices(kit_choice *out, int *modes);

/* Finds the stream sizes the Vita's decoder accepts, in the background from
 * the start-up. Settings and the start of a stream wait for it: both use the
 * decoder. */
void settings_probe_start(void);
void settings_probe_wait(void);
