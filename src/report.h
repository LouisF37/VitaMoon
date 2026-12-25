/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Gives the files of a session to a phone: a small page, on the Wi-Fi the Vita
 * is on, open only while its screen is shown (gui/report_screen.c).
 */
#pragma once

#include "sessions_logic.h"

typedef enum {
  REPORT_PREPARING,   /* the files are read and cleaned */
  REPORT_WAITING,     /* the page can be opened */
  REPORT_OPENED,      /* it was */
  REPORT_SENT,        /* a file left whole */
  REPORT_NO_FILES,    /* the Vita no longer has them */
  REPORT_NO_NETWORK,
} report_state;

/* ip: the Vita's address on its Wi-Fi. next: the start of the session after
 * this one in the list, "" when it is the last. */
bool report_start(const session_entry *s, const char *next, const char *ip);
report_state report_get_state(void);
/* What the phone opens; once REPORT_WAITING. */
const char *report_address(void);
/* Of the file that holds everything. */
size_t report_size(void);
/* Closes the page and frees everything. */
void report_stop(void);
