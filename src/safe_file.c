/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Files replaced without ever being empty (safe_file.h). The C library only:
 * tested on a PC with a rename() that does what the one of the Vita does
 * (tools/tests/test_safe_file.c): the system refuses an existing name, so the
 * library deletes it first, even when there is nothing to put in its place.
 */
#include "safe_file.h"

#include <errno.h>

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
  return rename(next, path) == 0;   /* the former one goes just before */
}

/* Only when the file is not there and the new one is: a file that could not be
 * opened for another reason must not be touched, as rename() would delete it. */
void safe_file_recover(const char *path) {
  char next[700];
  errno = 0;
  FILE *f = fopen(path, "rb");
  if (!f && errno == ENOENT) {
    new_name(next, sizeof(next), path);
    f = fopen(next, "rb");
    if (!f)
      return;   /* nothing there most of the time */
    fclose(f);
    rename(next, path);
    return;
  }
  if (f)
    fclose(f);
}

FILE *safe_file_read(const char *path) {
  safe_file_recover(path);
  return fopen(path, "r");
}
