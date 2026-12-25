/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Says when a newer version of VitaMoon is out: GitHub is asked once a day at
 * most, in the background, for the number of the last final version. Nothing
 * is sent, nothing is downloaded, and it can be turned off (Settings,
 * Advanced).
 */
#pragma once

/* Asks, if a day has passed since the last time. */
void new_version_check(void);
/* The number of a newer version ("2.1.0"), NULL when there is none known. */
const char *new_version_available(void);
