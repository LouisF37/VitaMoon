/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sessions played; see sessions.h. The list is changed at the end of a
 * stream (whatever thread ends it) and read by the menus, which are waiting
 * for that end: never both at once.
 */
#include "sessions.h"
#include "config.h"
#include "log.h"
#include "safe_file.h"

#include <stdio.h>
#include <string.h>

static session_entry list[SESSIONS_KEPT];
static int count = 0;
static bool loaded = false, had_file = false;

/* The stream in progress: the session it goes on with (if any) and where its
 * entry is in the list. */
static session_entry base;
static bool has_base = false;
static int current = -1;

static void file_path(char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%.400s%ssessions.txt", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/");
}

static void load(void) {
  if (loaded)
    return;
  loaded = true;
  char path[512], line[512];
  file_path(path, sizeof(path));
  FILE *f = safe_file_read(path);
  if (!f)
    return;
  if (fgets(line, sizeof(line), f) && strncmp(line, SESSIONS_HEADER, strlen(SESSIONS_HEADER)) == 0) {
    had_file = true;
    while (fgets(line, sizeof(line), f)) {
      if (count == SESSIONS_KEPT) {   /* a file written by hand: the oldest go */
        memmove(list, list + 1, sizeof(list[0]) * (SESSIONS_KEPT - 1));
        count--;
      }
      if (session_parse(line, &list[count]))
        count++;
    }
  }
  fclose(f);
}

static void save(void) {
  char path[512], line[512];
  file_path(path, sizeof(path));
  FILE *f = safe_file_write(path);
  if (!f) {
    LOGW("sessions", "%s cannot be written", path);
    return;
  }
  bool ok = fprintf(f, "%s\n", SESSIONS_HEADER) > 0;
  for (int i = 0; i < count && ok; i++)
    ok = session_format(&list[i], line, sizeof(line)) < 0 || fputs(line, f) >= 0;
  if (!safe_file_done(f, path, ok))
    LOGW("sessions", "%s not fully written", path);
  had_file = true;
}

static void drop(int index) {
  memmove(list + index, list + index + 1, sizeof(list[0]) * (size_t)(count - index - 1));
  count--;
}

const session_entry *sessions_list(int *n) {
  load();
  *n = count;
  return list;
}

const session_entry *sessions_last_of(const char *pc, int id) {
  load();
  for (int i = count - 1; i >= 0; i--)
    if (session_is_of(&list[i], pc, id))
      return &list[i];
  return NULL;
}

void sessions_rename_pc(const char *from, const char *to) {
  load();
  int changed = 0;
  for (int i = 0; i < count; i++)
    changed += session_rename_pc(&list[i], from, to);
  if (changed)
    save();
  LOGI("sessions", "PC renamed: %d sessions follow it", changed);
}

void sessions_stream_begin(void) {
  load();
  current = -1;
  has_base = false;
}

void sessions_stream_save(const session_entry *stream) {
  load();
  if (current < 0) {
    if (count > 0 && session_follows(&list[count - 1], stream)) {
      base = list[count - 1];
      has_base = true;
      current = count - 1;
    } else {
      if (count == SESSIONS_KEPT)
        drop(sessions_to_drop(list, count));
      current = count++;
    }
  }
  if (has_base)
    session_join(&base, stream, &list[current]);
  else
    list[current] = *stream;
  save();
}

void sessions_remove(int index) {
  load();
  if (index < 0 || index >= count)
    return;
  drop(index);
  current = -1;
  has_base = false;
  save();
}

bool sessions_known(void) {
  load();
  return had_file;
}

void sessions_import(const session_entry *old) {
  load();
  if (count == SESSIONS_KEPT)
    return;
  int at = count;
  while (at > 0 && strcmp(list[at - 1].when, old->when) > 0)
    at--;
  memmove(list + at + 1, list + at, sizeof(list[0]) * (size_t)(count - at));
  list[at] = *old;
  count++;
}

void sessions_import_end(void) {
  save();
}
