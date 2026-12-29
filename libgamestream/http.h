/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015 Iwan Timmer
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

#include <stdbool.h>
#include <stdlib.h>

typedef struct _HTTP_DATA {
  char *memory;
  size_t size;
} HTTP_DATA, *PHTTP_DATA;

/* Starts the requests to a PC: this Vita's certificate and key for it, as PEM
 * text (identity.h). Both are copied. */
int http_init(const char *cert_pem, const char *key_pem, int logLevel);
void http_set_reuse(bool reuse);
void http_cleanup();
PHTTP_DATA http_create_data();
/* Seconds a request may take in all, unless it asks for its own limit. */
#define HTTP_REQUEST_TIMEOUT 10
/* The longest wait for the PC to accept a connection (TCP and TLS handshake), 3 s
 * unless set: at home it takes milliseconds; far away, on a Wi-Fi that loses
 * packets, a lost one alone costs 1 s, the next 2 s more. What is given above
 * HTTP_CONNECT_HOME_S is added to the time of the whole request. For the
 * requests that follow, on every thread. */
#define HTTP_CONNECT_HOME_S 3
#define HTTP_CONNECT_AWAY_S 8
void http_set_connect_timeout(long seconds);
/* Gives up after HTTP_REQUEST_TIMEOUT seconds. */
int http_request(char* url, PHTTP_DATA data);
/* As http_request, with its own limit in seconds (0 waits for ever). */
int http_request_timeout(char* url, PHTTP_DATA data, long timeout_s);
/* As http_request_timeout, and cancel() is asked at least once a second while the
 * request waits (on the calling thread): true stops it, GS_CANCELLED. */
int http_request_cancelable(char* url, PHTTP_DATA data, long timeout_s, bool (*cancel)(void));
/* The same for every request made from the calling thread, until it is set
 * back to NULL: the start of a game, which the user can cancel at any time, or
 * the update of the games, which a start interrupts. Each thread has its own.
 * cancel() may draw: it is called on this thread. */
void http_set_cancel(bool (*cancel)(void));
/* Why the last request that failed did, on any thread. */
typedef enum {
  HTTP_SILENT,       /* nobody answered in time */
  HTTP_REFUSED,      /* something is there, and takes no connection on this port */
  HTTP_NO_WAY,       /* no network, or no way to that address */
  HTTP_BROKEN,       /* an answer that stopped, or could not be read */
} http_failure;
http_failure http_last_failure(void);
void http_free_data(PHTTP_DATA data);
