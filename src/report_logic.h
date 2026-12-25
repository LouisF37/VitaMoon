/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The report of a session, sent to a phone: which files it is made of, what is
 * taken out of them, what a browser asks for. A report is made to be shown to
 * someone else, so nothing in it may tell where or on what one plays: every
 * address, and the names of the PCs, are replaced. No Vita code:
 * tools/tests/test_report.c.
 */
#pragma once

#include "sessions_logic.h"
#include "video/stats_prune.h"

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ---------------- which streams ---------------- */

/* Whether a stream (the stamp of its files, "YYYYMMDD-HHMMSS") is part of a
 * session: started in its minute, or later and before it ended. next: the
 * start of the session that follows in the list ("" for none), which has its
 * own streams. */
static inline bool report_has_stream(const session_entry *s, const char *next, const char *stamp) {
  session_entry at;
  memset(&at, 0, sizeof(at));
  if (strlen(stamp) < STATS_STAMP_LEN)
    return false;
  snprintf(at.when, sizeof(at.when), "%.4s-%.2s-%.2s %.2s:%.2s", stamp, stamp + 4, stamp + 6, stamp + 9, stamp + 11);
  long since = session_between(s, &at);
  if (since < 0 || since > (long)s->seconds + SESSION_JOIN_S)
    return false;
  /* the minutes sort as text */
  return !next[0] || strcmp(at.when, next) < 0 || strcmp(at.when, s->when) == 0;
}

/* ---------------- what is taken out ---------------- */

#define REPORT_NAMES 32
typedef struct {
  char name[REPORT_NAMES][128];   /* names of PCs, Internet names typed by the user */
  int count;
  /* the addresses met, so that the same one always gets the same word */
  char seen[REPORT_NAMES][48];
  int seen_count;
} report_private;

/* A name to take out, with or without ".local"; short ones would take words
 * out with them. */
static inline void report_add_name(report_private *p, const char *name) {
  size_t n = name ? strlen(name) : 0;
  if (n > 6 && strcmp(name + n - 6, ".local") == 0)
    n -= 6;
  if (n < 3 || n >= sizeof(p->name[0]) || p->count == REPORT_NAMES)
    return;
  memcpy(p->name[p->count], name, n);
  p->name[p->count++][n] = 0;
}

static inline bool report_same_text(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  return true;
}

/* Length of the dotted address at p ("1.2.3.4", or cut as "1.2.x.x"), 0 when
 * there is none. */
static inline size_t report_ipv4(const char *p, const char *end) {
  const char *at = p;
  for (int part = 0; part < 4; part++) {
    int digits = 0;
    if (part && (at >= end || *at++ != '.'))
      return 0;
    if (part >= 2 && at < end && *at == 'x') {
      at++;
      continue;
    }
    while (at < end && *at >= '0' && *at <= '9' && digits < 4) {
      at++;
      digits++;
    }
    if (digits == 0 || digits > 3)
      return 0;
  }
  /* "1.2.3.4.5" or "1.2.3.45a" is something else */
  if (at < end && (isalnum((unsigned char)*at) || (*at == '.' && at + 1 < end && isdigit((unsigned char)at[1]))))
    return 0;
  return (size_t)(at - p);
}

/* Length of the MAC or IPv6 address at p, 0 when there is none: hexadecimal
 * groups with four colons or more (a time has two), or "::". */
static inline size_t report_colons(const char *p, const char *end, bool *mac) {
  const char *at = p;
  int colons = 0, dashes = 0;
  bool twice = false, pairs = true;
  int run = 0;
  for (; at < end && (isxdigit((unsigned char)*at) || *at == ':' || *at == '-'); at++) {
    if (*at == ':' || *at == '-') {
      pairs &= run == 2;
      twice |= *at == ':' && at + 1 < end && at[1] == ':';
      colons += *at == ':';
      dashes += *at == '-';
      run = 0;
    } else {
      run++;
    }
  }
  *mac = false;
  if (at < end && isalnum((unsigned char)*at))
    return 0;
  pairs &= run == 2;
  *mac = pairs && ((colons == 5 && !dashes) || (dashes == 5 && !colons));
  if (at - p >= 3 && (*mac || (!dashes && (colons >= 4 || (twice && colons >= 2)))))
    return (size_t)(at - p);
  return 0;
}

static inline int report_word(report_private *p, const char *kind, const char *text, size_t n, char *out, size_t cap) {
  int i = 0;
  while (i < p->seen_count && !(strlen(p->seen[i]) == n && report_same_text(p->seen[i], text, n)))
    i++;
  if (i == p->seen_count && i < REPORT_NAMES && n < sizeof(p->seen[0])) {
    memcpy(p->seen[i], text, n);
    p->seen[i][n] = 0;
    p->seen_count++;
  }
  return snprintf(out, cap, "[%s %d]", kind, i + 1);
}

/* Copies text, n bytes, without what is private. out must hold
 * report_clean_room(n); returns the length written. */
static inline size_t report_clean(report_private *p, const char *in, size_t n, char *out) {
  const char *at = in, *end = in + n;
  char *to = out;
  while (at < end) {
    unsigned char before = at > in ? (unsigned char)at[-1] : ' ';
    bool word_start = !isalnum(before) && before != '_';
    size_t taken = 0;
    char word[40] = "";
    if (word_start) {
      for (int i = 0; i < p->count && !taken; i++) {
        size_t l = strlen(p->name[i]);
        if ((size_t)(end - at) >= l && report_same_text(at, p->name[i], l) &&
            (at + l == end || !isalnum((unsigned char)at[l]))) {
          taken = l;
          if ((size_t)(end - at) >= l + 6 && report_same_text(at + l, ".local", 6))
            taken += 6;
          snprintf(word, sizeof(word), "[PC %d]", i + 1);
        }
      }
      bool mac = false;
      if (!taken && before != '.' && isdigit((unsigned char)*at) && (taken = report_ipv4(at, end)) != 0)
        report_word(p, "address", at, taken, word, sizeof(word));
      if (!taken && before != ':' && (isxdigit((unsigned char)*at) || *at == ':') && (taken = report_colons(at, end, &mac)) != 0)
        report_word(p, mac ? "card" : "address", at, taken, word, sizeof(word));
      if (!taken && isalnum((unsigned char)*at)) {
        /* any other name of the home network */
        size_t l = 0;
        while (at + l < end && (isalnum((unsigned char)at[l]) || at[l] == '-' || at[l] == '_'))
          l++;
        if ((size_t)(end - at) >= l + 6 && report_same_text(at + l, ".local", 6) &&
            (at + l + 6 == end || !isalnum((unsigned char)at[l + 6]))) {
          taken = l + 6;
          report_word(p, "device", at, taken, word, sizeof(word));
        }
      }
    }
    if (taken) {
      size_t l = strlen(word);
      memcpy(to, word, l);
      to += l;
      at += taken;
    } else {
      *to++ = *at++;
    }
  }
  return (size_t)(to - out);
}

/* The room report_clean needs: a word it writes can be longer than what it
 * takes out ("::1", 3 letters, "[address 12]", 12). */
static inline size_t report_clean_room(size_t n) {
  return n * 4 + 32;
}

/* ---------------- what a browser asks ---------------- */

typedef enum { REPORT_ASK_MORE, REPORT_ASK_BAD, REPORT_ASK_OTHER, REPORT_ASK_PAGE, REPORT_ASK_FILE } report_ask;

/* Reads the request received so far (a string). Everything lives under
 * "/<token>/": nobody else on the network can guess it. name: the file asked
 * for. head: only the headers are wanted. */
static inline report_ask report_read_request(const char *request, const char *token, char *name, size_t n, bool *head) {
  if (!strstr(request, "\r\n\r\n") && !strstr(request, "\n\n"))
    return REPORT_ASK_MORE;
  *head = strncmp(request, "HEAD ", 5) == 0;
  if (!*head && strncmp(request, "GET ", 4) != 0)
    return REPORT_ASK_BAD;
  const char *path = strchr(request, ' ') + 1;
  size_t l = strcspn(path, " ?\r\n"), t = strlen(token);
  if (path[0] != '/' || l < t + 1 || strncmp(path + 1, token, t) != 0)
    return REPORT_ASK_OTHER;
  if (l == t + 1 || (l == t + 2 && path[t + 1] == '/'))
    return REPORT_ASK_PAGE;
  if (path[t + 1] != '/' || l - t - 2 >= n)
    return REPORT_ASK_OTHER;
  memcpy(name, path + t + 2, l - t - 2);
  name[l - t - 2] = 0;
  return REPORT_ASK_FILE;
}
