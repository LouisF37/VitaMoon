/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Which of two version numbers is the later one. No Vita code:
 * tools/tests/test_version.c.
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
  int major, minor, patch;
  int stage;      /* 1: beta, 2: rc, 3: final */
  int number;     /* of the beta or the rc */
} version;

/* "v2.0.0-beta.2", "2.0.0-rc.1", "v2.0.0". */
static inline bool version_parse(const char *text, version *v) {
  int used = 0;
  memset(v, 0, sizeof(*v));
  if (!text)
    return false;
  if (*text == 'v')
    text++;
  if (sscanf(text, "%4d.%4d.%4d%n", &v->major, &v->minor, &v->patch, &used) != 3 || used == 0)
    return false;
  text += used;
  if (!*text) {
    v->stage = 3;
    return true;
  }
  if (sscanf(text, "-beta.%4d%n", &v->number, &used) == 1 && !text[used])
    v->stage = 1;
  else if (sscanf(text, "-rc.%4d%n", &v->number, &used) == 1 && !text[used])
    v->stage = 2;
  else
    return false;
  return true;
}

/* Below 0: a is older than b; 0: the same; above 0: newer. */
static inline int version_compare(const version *a, const version *b) {
  const int x[5] = {a->major, a->minor, a->patch, a->stage, a->number};
  const int y[5] = {b->major, b->minor, b->patch, b->stage, b->number};
  for (int i = 0; i < 5; i++)
    if (x[i] != y[i])
      return x[i] - y[i];
  return 0;
}

/* The value of "tag_name" in GitHub's answer; false when it is not there or
 * is not a version. */
static inline bool version_from_answer(const char *json, char *out, size_t n) {
  const char *key = json ? strstr(json, "\"tag_name\"") : NULL;
  const char *start = key ? strchr(key + 10, '"') : NULL;
  const char *end = start ? strchr(start + 1, '"') : NULL;
  version v;
  if (!end || (size_t)(end - start) > n || end - start > 32)
    return false;
  start++;
  if (*start == 'v')
    start++;
  snprintf(out, n, "%.*s", (int)(end - start), start);
  return version_parse(out, &v);
}
