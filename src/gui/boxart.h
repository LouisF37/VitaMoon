/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Box art (game covers) for Games.
 *
 * Covers are downloaded from the host in the background, decoded, cropped and
 * scaled to BOXART_W x BOXART_H, and stored ready to upload as raw RGBA in
 * <key_dir>/boxart/<host>/<appid>.cover, so the UI never decodes a PNG while
 * scrolling. A summary of each download goes to <key_dir>/boxart/<host>/index.txt.
 */
#pragma once

#include "client.h"

#include <stdbool.h>
#include <stddef.h>
#include <vita2d.h>

#define BOXART_W 192
#define BOXART_H 256

/* Games of one PC that Games shows and whose covers are kept. */
#define LIBRARY_MAX_GAMES 512

/* Starts (or restarts) the background download of every app's cover not cached yet. */
void boxart_prefetch(PSERVER_DATA server, PAPP_LIST apps);

/* Folder of a PC's covers (games.h keeps it with the PC's games). */
void boxart_cover_dir(PSERVER_DATA server, char *out, size_t len);
/* Texture of a cover of that folder, which the caller frees. NULL if it is not
 * there yet, or if it is empty (*blank: there is no use looking again). */
vita2d_texture *boxart_load_texture(const char *dir, int app_id, bool *blank);
