/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sounds of the menus (Settings > Look > Menu sounds).
 */
#pragma once

#include "sound_synth.h"

/* Plays it now, over what is playing; nothing when they are turned off. */
void ui_sound(ui_sound_kind kind);
/* Gives the sound output back: before a stream. */
void ui_sound_stop(void);
