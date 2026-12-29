/*
 * Where the app's own pictures, fonts and certificates are: app0:assets/, and
 * their folder on the card once an update has let go of app0: (update.c).
 */
#pragma once

#include <stdbool.h>

/* With its last slash. */
const char *assets_folder(void);
/* The path of one, in `out`; returns `out`. */
const char *assets_path(char *out, unsigned size, const char *file);
/* app0: can no longer be read (true), or never stopped being there. */
void assets_moved(bool moved);
