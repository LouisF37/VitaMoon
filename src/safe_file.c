/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Files replaced without ever being empty (safe_file.h). The C library only:
 * tested on a PC with a rename() that refuses an existing name, as the Vita's
 * does (tools/tests/test_safe_file.c).
 */
#include "safe_file.h"

static void new_name(char *out, size_t n, const char *path) {
  snprintf(out, n, "%s.new", path);
}

FILE *safe_file_write(const char *path) {
  char next[700];
  new_name(next, sizeof(next), path);
  return fopen(next, "wb");
}

bool safe_file_done(FILE *f, const char *path, bool ok) {
  char next[700];
  new_name(next, sizeof(next), path);
  ok = !ferror(f) && ok;
  ok = fclose(f) == 0 && ok;   /* a full card is sometimes only said here */
  if (!ok) {
    remove(next);
    return false;
  }
  remove(path);   /* the Vita does not rename over an existing file */
  return rename(next, path) == 0;
}

void safe_file_recover(const char *path) {
  char next[700];
  FILE *f = fopen(path, "rb");
  if (f) {
    fclose(f);
    return;
  }
  new_name(next, sizeof(next), path);
  rename(next, path);   /* nothing there most of the time */
}

FILE *safe_file_read(const char *path) {
  safe_file_recover(path);
  return fopen(path, "r");
}
