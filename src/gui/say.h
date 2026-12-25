/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The same thing said the same way on every screen: when something happened,
 * how long it lasted, how good a connection was.
 */
#pragma once

#include "../sessions_logic.h"

#include <stddef.h>

/* "Today at 19:46", "Sunday at 21:30", "3 weeks ago" from "YYYY-MM-DD HH:MM"
 * ("" for a moment that cannot be read). */
void say_when(const char *when, char *out, size_t n);
/* "42 min", "1 h 05". */
void say_length(unsigned seconds, char *out, size_t n);
/* "8 Mbps", "4.1 Mbps". */
void say_bitrate(int kbps, char *out, size_t n);
/* A number with one decimal, as the language writes it. */
void say_tenths(int x10, char *out, size_t n);
/* Now, as moments are written; false when the clock is not set. */
bool say_now(char out[20]);

const char *say_rating(session_rating r);            /* "Good" */
const char *say_connection(session_rating r);        /* "Good connection" */
unsigned int say_rating_color(session_rating r);
