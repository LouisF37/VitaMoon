/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The connection test: what a few dozen short round trips to the PC say about
 * the link, and the settings that suit it. No Vita code:
 * tools/tests/test_conn_test.c.
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define CONN_TRIPS 30              /* round trips of one test */
#define CONN_LOST  -1              /* no answer in time */

typedef enum { CONN_NONE, CONN_GOOD, CONN_FAIR, CONN_POOR, CONN_NO_ANSWER } conn_verdict;

typedef struct {
  char when[20];                   /* "YYYY-MM-DD HH:MM" */
  bool away;
  int trip_x10;                    /* median round trip, ms x10 */
  int spread_x10;                  /* how much it varies: half of the 10th to 90th percentile gap */
  int lost;                        /* trips with no answer */
  int signal;                      /* Wi-Fi signal, %; -1: not known */
  conn_verdict verdict;
} conn_result;

/* From the trips measured, in tenths of a millisecond (CONN_LOST: none). */
static inline void conn_judge(const int *trips_x10, int count, conn_result *r) {
  int sorted[CONN_TRIPS], n = 0;
  r->lost = 0;
  for (int i = 0; i < count && i < CONN_TRIPS; i++) {
    if (trips_x10[i] < 0) {
      r->lost++;
      continue;
    }
    int at = n++;
    for (; at > 0 && sorted[at - 1] > trips_x10[i]; at--)
      sorted[at] = sorted[at - 1];
    sorted[at] = trips_x10[i];
  }
  r->trip_x10 = r->spread_x10 = 0;
  if (n < count / 3 || n == 0) {
    r->verdict = CONN_NO_ANSWER;
    return;
  }
  r->trip_x10 = sorted[n / 2];
  r->spread_x10 = (sorted[n * 9 / 10 < n ? n * 9 / 10 : n - 1] - sorted[n / 10]) / 2;
  /* Over the Internet the way is longer: what matters is that it is regular. */
  int far_x10 = r->away ? 700 : 150, farther_x10 = r->away ? 1200 : 400;
  if (r->lost * 10 > count || r->trip_x10 > farther_x10 || r->spread_x10 > 200)
    r->verdict = CONN_POOR;
  else if (r->lost || r->trip_x10 > far_x10 || r->spread_x10 > 60)
    r->verdict = CONN_FAIR;
  else
    r->verdict = CONN_GOOD;
}

/* The bitrate (kbps) that suits the link; 0: the automatic one. */
static inline int conn_bitrate(const conn_result *r, int automatic) {
  if (r->verdict == CONN_FAIR)
    return automatic * 3 / 4 / 500 * 500;
  if (r->verdict == CONN_POOR)
    return automatic / 2 / 500 * 500;
  return 0;
}

static inline int conn_format(const conn_result *r, char *out, size_t n) {
  return snprintf(out, n, "%s\t%d\t%d\t%d\t%d\t%d\t%d\n", r->when, r->away ? 1 : 0, r->trip_x10, r->spread_x10, r->lost,
                  r->signal, (int)r->verdict);
}

static inline bool conn_parse(const char *line, conn_result *r) {
  int away, verdict;
  memset(r, 0, sizeof(*r));
  if (sscanf(line, "%16[0-9: -]\t%d\t%d\t%d\t%d\t%d\t%d", r->when, &away, &r->trip_x10, &r->spread_x10, &r->lost,
             &r->signal, &verdict) != 7 || verdict <= CONN_NONE || verdict > CONN_NO_ANSWER) {
    memset(r, 0, sizeof(*r));
    return false;
  }
  r->away = away != 0;
  r->verdict = (conn_verdict)verdict;
  return true;
}
