/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The connection test: about two seconds of short connections to the PC, on a
 * thread of its own so that the menus go on moving.
 */
#pragma once

#include "conn_test_logic.h"
#include "device.h"

/* Starts a test of the way to `address` (an IP). */
bool conn_test_start(const char *address, uint16_t port, bool away);
/* 0 to 1 while it runs; 1 when the result is there (*out is then filled). */
float conn_test_progress(conn_result *out);
void conn_test_stop(void);

/* The last test of a PC, kept in its folder. False when there is none. */
bool conn_test_load(const char *pc, conn_result *out);
void conn_test_save(const char *pc, const conn_result *r);
