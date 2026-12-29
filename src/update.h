/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * New versions of VitaMoon: told once a day at most, asked for at any time in
 * Help > About, downloaded and installed from there.
 *
 * GitHub is asked for its list of versions; nothing is sent. The package is
 * checked against the sum GitHub gives, unpacked next to the files of the app,
 * and takes their place once all of it is written. It stays on the memory card,
 * in the update folder of the data folder, until the new version has started:
 * if anything goes wrong, VitaShell can install it from there.
 */
#pragma once

#include "update_logic.h"

typedef enum {
  UPDATE_IDLE,
  UPDATE_ASKING,
  UPDATE_LATEST,        /* nothing newer than this version */
  UPDATE_OFFERED,       /* update_offered() */
  UPDATE_DOWNLOADING,
  UPDATE_READY,         /* on the card, whole and checked */
  UPDATE_INSTALLING,
  UPDATE_INSTALLED,     /* update_restart() */
  UPDATE_FAILED,        /* update_why() */
} update_state;

typedef enum {
  UPDATE_NO_ANSWER,     /* GitHub was not reached */
  UPDATE_NOT_SAFE,      /* its certificate was refused: the date of the Vita, often */
  UPDATE_ODD_ANSWER,    /* it answered something else */
  UPDATE_CARD_FULL,
  UPDATE_CUT,           /* the download stopped */
  UPDATE_DAMAGED,       /* the file is not the one published */
  UPDATE_NOT_WRITTEN,   /* the files could not be put in place */
  UPDATE_PUT_BACK,      /* ... and this version was put back whole */
} update_failure;

/* ---- once a day ---- */

/* Asks in the background, if a day has passed since the last time. */
void update_daily(void);
/* The number of a newer version ("2.1.0"), NULL when there is none known. */
const char *update_known(void);

/* ---- from Help > About ---- */

/* Each goes on in the background; update_get_state() follows it. */
void update_ask(void);
void update_download(void);
void update_install(void);

update_state update_get_state(void);
update_failure update_why(void);
const update_offer *update_offered(void);
/* The room on the card and what the update needs, in MB; false when the card
 * does not say. */
bool update_room(unsigned *free_mb, unsigned *needed_mb);
/* 0 to 1, of the download or of the installation. */
float update_progress(void);
/* Stops asking or downloading. An installation is never stopped. */
void update_stop(void);
/* Starts the installed version in the place of this one. False: it could not. */
bool update_restart(void);

/* ---- at start-up ---- */

/* Ends an update that was interrupted, or puts its files away once the new
 * version runs. True when the app was just updated. */
bool update_settle(void);
/* What update_settle() returned, once: for the menus to say it. */
bool update_just_done(void);
/* The new version could not start and this one was put back: once too. */
bool update_just_back(void);
/* The first screen of the menus is there: the version before is no longer
 * needed. Without it, the second start in a row puts that one back. */
void update_confirm(void);
