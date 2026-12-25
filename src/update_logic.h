/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * What GitHub says of the versions of VitaMoon: the one to offer, its file, its
 * sum, what it brings. No Vita code: tools/tests/test_update.c.
 */
#pragma once

#include "version_logic.h"

#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>

#ifndef UPDATE_FILES   /* the tests have a server of their own */
#define UPDATE_FILES "https://github.com/"
#endif

typedef struct {
  char version[32];          /* "2.0.0-rc.1" */
  char date[11];             /* "2026-12-25" */
  char notes[1000];          /* what it brings, in a few sentences */
  char url[256];             /* of its VPK */
  char sha256[65];           /* 64 small letters and figures; "" when not said */
  uint32_t size;
} update_offer;

/* ---------------- JSON, as much as is needed ---------------- */

static inline const char *json_space(const char *p) {
  while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')
    p++;
  return p;
}

/* p: on the opening quote. The end of the string (after its quote), NULL when
 * it is cut. */
static inline const char *json_string_end(const char *p) {
  for (p++; *p && *p != '"'; p++)
    if (*p == '\\' && !*++p)
      return NULL;
  return *p ? p + 1 : NULL;
}

/* The end of the value at p, whatever it is; NULL when it is cut. */
static inline const char *json_end(const char *p) {
  int depth = 0;
  do {
    p = json_space(p);
    if (*p == '"') {
      if (!(p = json_string_end(p)))
        return NULL;
    } else if (*p == '{' || *p == '[') {
      depth++;
      p++;
    } else if (*p == '}' || *p == ']') {
      depth--;
      p++;
    } else if (*p == ',' || *p == ':') {
      if (!depth)
        return NULL;
      p++;
    } else {
      const char *was = p;
      while (*p && !strchr(" \n\r\t,:{}[]\"", *p))
        p++;
      if (p == was)
        return NULL;
    }
  } while (depth > 0);
  return depth < 0 ? NULL : p;
}

/* The value of a key of the object at p, NULL when it has none. */
static inline const char *json_get(const char *p, const char *key) {
  size_t n = strlen(key);
  if (!p || *(p = json_space(p)) != '{')
    return NULL;
  p = json_space(p + 1);
  while (*p == '"') {
    const char *name = p + 1, *end = json_string_end(p);
    if (!end)
      return NULL;
    bool here = (size_t)(end - 1 - name) == n && strncmp(name, key, n) == 0;
    p = json_space(end);
    if (*p != ':')
      return NULL;
    p = json_space(p + 1);
    if (here)
      return p;
    if (!(p = json_end(p)))
      return NULL;
    p = json_space(p);
    if (*p == ',')
      p = json_space(p + 1);
  }
  return NULL;
}

/* The first thing of the list at p, then the next ones; NULL at its end. */
static inline const char *json_first(const char *p) {
  if (!p || *(p = json_space(p)) != '[')
    return NULL;
  p = json_space(p + 1);
  return *p && *p != ']' ? p : NULL;
}
static inline const char *json_next(const char *p) {
  if (!(p = json_end(p)))
    return NULL;
  p = json_space(p);
  return *p == ',' ? json_space(p + 1) : NULL;
}

/* Copies a string, written out; cut to n on a whole letter. False when p is
 * not a string. */
static inline bool json_text(const char *p, char *out, size_t n) {
  size_t w = 0;
  if (n)
    out[0] = 0;
  if (!p || *p != '"' || !n)
    return false;
  for (p++; *p && *p != '"'; p++) {
    char bytes[4];
    size_t count = 1;
    bytes[0] = *p;
    if (*p == '\\') {
      p++;
      if (*p == 'u') {
        unsigned code = 0;
        for (int i = 0; i < 4; i++) {
          if (!isxdigit((unsigned char)p[1]))
            return false;
          char digit[2] = {*++p, 0};
          code = code * 16 + (unsigned)strtoul(digit, NULL, 16);
        }
        if (code >= 0xD800 && code < 0xE000)
          code = ' ';   /* half of an emoji: the menus have none */
        count = code < 0x80 ? 1 : code < 0x800 ? 2 : 3;
        if (count == 1) {
          bytes[0] = (char)code;
        } else if (count == 2) {
          bytes[0] = (char)(0xC0 | code >> 6);
          bytes[1] = (char)(0x80 | (code & 0x3F));
        } else {
          bytes[0] = (char)(0xE0 | code >> 12);
          bytes[1] = (char)(0x80 | (code >> 6 & 0x3F));
          bytes[2] = (char)(0x80 | (code & 0x3F));
        }
      } else if (*p == 'n') {
        bytes[0] = '\n';
      } else if (*p == 't' || *p == 'r' || *p == 'b' || *p == 'f') {
        bytes[0] = ' ';
      } else if (*p) {
        bytes[0] = *p;
      } else {
        return false;
      }
    }
    if (w + count >= n)
      break;
    memcpy(out + w, bytes, count);
    w += count;
  }
  while (w && ((unsigned char)out[w - 1] & 0xC0) == 0x80 && ((unsigned char)*p & 0xC0) == 0x80)
    w--;   /* cut inside a letter */
  if (w && ((unsigned char)out[w - 1] & 0xC0) == 0xC0)
    w--;
  out[w] = 0;
  return true;
}

/* ---------------- the version to offer ---------------- */

/* The sentences of a page meant for the app: "<!-- vitamoon:fr ... -->" in the
 * user's language, else in English, else what the page says it brought. */
static inline void update_notes(const char *page, const char *lang, char *out, size_t n) {
  const char *start = NULL, *end = NULL;
  char mark[24];
  for (int i = 0; i < 2 && !start; i++) {
    snprintf(mark, sizeof(mark), "<!-- vitamoon:%.2s ", i ? "en" : lang);
    if ((start = strstr(page, mark)) != NULL) {
      start += strlen(mark);
      end = strstr(start, " -->");
    }
  }
  if (!start && (start = strstr(page, "**What it brought.** ")) != NULL) {
    start += 21;
    end = strstr(start, "\n\n");
    if (!end)
      end = strstr(start, "\n \n");
  }
  out[0] = 0;
  if (!start)
    return;
  size_t l = end ? (size_t)(end - start) : strlen(start), w = 0;
  for (size_t i = 0; i < l && w + 4 < n; i++)
    if (start[i] != '*' && start[i] != '`')   /* the page's bold and code marks */
      out[w++] = start[i] == '\n' ? ' ' : start[i];
  while (w && out[w - 1] == ' ')
    w--;
  out[w] = 0;
}

/* The VPK among the files of a version. */
static inline bool update_file(const char *assets, update_offer *o) {
  for (const char *a = json_first(assets); a; a = json_next(a)) {
    char name[96], digest[96];
    if (!json_text(json_get(a, "name"), name, sizeof(name)) || strlen(name) < 5 ||
        strcmp(name + strlen(name) - 4, ".vpk") != 0)
      continue;
    const char *size = json_get(a, "size");
    if (!json_text(json_get(a, "browser_download_url"), o->url, sizeof(o->url)) || !size)
      continue;
    /* nothing but GitHub, and nothing but encrypted */
    if (strncmp(o->url, UPDATE_FILES, strlen(UPDATE_FILES)) != 0)
      continue;
    o->size = (uint32_t)strtoul(size, NULL, 10);
    o->sha256[0] = 0;
    if (json_text(json_get(a, "digest"), digest, sizeof(digest)) && strncmp(digest, "sha256:", 7) == 0 &&
        strlen(digest) == 7 + 64)
      memcpy(o->sha256, digest + 7, 65);
    return o->size > 100 * 1000 && o->size < 64u * 1000 * 1000;
  }
  return false;
}

/* The latest version of GitHub's answer (a version, or a list of them) that
 * has a VPK. betas: those to try count too. */
static inline bool update_choose(const char *json, bool betas, const char *lang, update_offer *best) {
  version top;
  const char *page = NULL;
  memset(best, 0, sizeof(*best));
  memset(&top, 0, sizeof(top));
  const char *p = json_space(json);
  bool list = *p == '[';
  if (list)
    p = json_first(p);
  for (; p; p = list ? json_next(p) : NULL) {
    update_offer o;
    version v;
    char tag[40];
    memset(&o, 0, sizeof(o));
    const char *draft = json_get(p, "draft");
    if (!json_text(json_get(p, "tag_name"), tag, sizeof(tag)) || tag[0] != 'v' || !version_parse(tag, &v) ||
        (draft && *draft == 't') || (!betas && v.stage != 3) || (page && version_compare(&v, &top) <= 0) ||
        !update_file(json_get(p, "assets"), &o))
      continue;
    snprintf(o.version, sizeof(o.version), "%.31s", tag + 1);
    json_text(json_get(p, "published_at"), o.date, sizeof(o.date));
    *best = o;
    top = v;
    page = json_get(p, "body");
  }
  if (!best->version[0])
    return false;
  best->notes[0] = 0;
  if (page && *page == '"') {
    size_t room = 32 * 1024;
    char *text = malloc(room);
    if (text && json_text(page, text, room))
      update_notes(text, lang, best->notes, sizeof(best->notes));
    free(text);
  }
  return true;
}
