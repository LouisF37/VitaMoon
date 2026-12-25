/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * A PC, from the search to its first game, in three steps on the whole
 * screen: find it, pair with it, test the connection.
 */
#pragma once

#include "../device.h"

#include <stdbool.h>

/* The three steps. True when a PC was added; it is then the one in use. */
bool add_pc(void);
/* The second step alone, for a PC that no longer knows this Vita. */
bool add_pc_pair_again(device_info_t *pc);
/* The third step alone, from the options of a PC. */
void add_pc_test(device_info_t *pc);
