/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015-2017 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "xml.h"

#include <Limelight.h>

#include <stdbool.h>
#include <stddef.h>

#define MIN_SUPPORTED_GFE_VERSION 3
#define MAX_SUPPORTED_GFE_VERSION 7

typedef struct _SERVER_DATA {
  char* gpuType;
  bool paired;
  bool unsupported;
  bool isNvidiaSoftware;
  int currentGame;
  int serverMajorVersion;
  char* gsVersion;
  PDISPLAY_MODE modes;
  SERVER_INFORMATION serverInfo;
  char mac[18];
  char hostname[64];   /* the name the PC gives itself, "" when it gives none */
  unsigned short httpPort;
  unsigned short httpsPort;
} SERVER_DATA, *PSERVER_DATA;

/* What a PC answered goes from one place to another, which owns it from then on;
 * what was there is freed. serverInfo.address still points to the old one's. */
void gs_move_server(PSERVER_DATA to, PSERVER_DATA from);
/* How many times a PC was opened with gs_init(): the requests go out with the
 * certificate of the last one, so an answer kept aside only serves while it has
 * not changed. */
unsigned gs_opened(void);
int gs_init(PSERVER_DATA server, char* address, unsigned short httpPort, const char *keyDirectory, int logLevel, bool unsupported);
int gs_start_app(PSERVER_DATA server, PSTREAM_CONFIGURATION config, int appId, bool sops, bool localaudio, int gamepad_mask);
int gs_applist(PSERVER_DATA server, PAPP_LIST *app_list);
/* Reads again what the PC is doing (pairing, game running: currentGame) over
 * HTTPS, as gs_init() did. GS_OK when it answered. */
int gs_update_status(PSERVER_DATA server);
int gs_app_boxart(PSERVER_DATA server, int appId, char **png, size_t *size);
int gs_unpair(PSERVER_DATA server);
/* Pairs with the PIN the user types on the PC. cancel (may be NULL) is asked
 * at least once a second while the PC waits for the PIN: true gives up,
 * GS_CANCELLED. */
int gs_pair(PSERVER_DATA server, char* pin, bool (*cancel)(void));
int gs_quit_app(PSERVER_DATA server);
int gs_get_server_mac(PSERVER_DATA server, char *mac, unsigned int size);
// Name sent to the PC when pairing (plain text, URL-encoded here). Empty or
// NULL: "PS Vita".
void gs_set_device_name(const char *name);
