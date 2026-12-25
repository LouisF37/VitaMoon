/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Whether a newer version of VitaMoon is out; see new_version.h.
 */
#include "new_version.h"
#include "config.h"
#include "log.h"
#include "version_logic.h"

#include <curl/curl.h>
#include <pthread.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

#include <stdlib.h>

#define ASK_URL "https://api.github.com/repos/LouisF37/VitaMoon/releases/latest"
#define ANSWER_MAX 65536   /* the notes of the version come with its number */

static char newest[32] = "";          /* of the file, or of the answer */
static volatile bool answered = false;
static char answer_version[32];
static char today[16];

static void file_path(char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%.400s%snew_version.txt", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/");
}

static struct {
  char *text;
  size_t size;
} body;

static size_t take(void *data, size_t size, size_t count, void *user) {
  (void)user;
  size_t n = size * count;
  if (body.size + n >= ANSWER_MAX)
    return 0;   /* not what was asked for: the request stops */
  memcpy(body.text + body.size, data, n);
  body.size += n;
  body.text[body.size] = 0;
  return n;
}

static void *ask(void *arg) {
  (void)arg;
  sceKernelChangeThreadPriority(sceKernelGetThreadId(), 180);
  sceKernelDelayThread(5 * 1000 * 1000);   /* the menus and the PC come first */
  body.text = malloc(ANSWER_MAX);
  CURL *curl = body.text ? curl_easy_init() : NULL;
  if (curl) {
    body.size = 0;
    body.text[0] = 0;
    /* The certificate is checked, with the Vita's own list (curl's default). */
    curl_easy_setopt(curl, CURLOPT_URL, ASK_URL);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "VitaMoon");
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, take);
    CURLcode ret = curl_easy_perform(curl);
    if (ret != CURLE_OK)
      LOGI("version", "GitHub not asked for the last version: %s", curl_easy_strerror(ret));
    else if (version_from_answer(body.text, answer_version, sizeof(answer_version)))
      answered = true;
    curl_easy_cleanup(curl);
  }
  free(body.text);
  body.text = NULL;
  return NULL;
}

void new_version_check(void) {
  if (!config.check_versions)
    return;
  char path[512], line[64] = "", day[16] = "";
  file_path(path, sizeof(path));
  FILE *f = fopen(path, "r");
  if (f) {
    if (fgets(line, sizeof(line), f))
      sscanf(line, "%15[0-9-]\t%31[^\r\n]", day, newest);
    fclose(f);
  }
  SceDateTime now;
  if (sceRtcGetCurrentClockLocalTime(&now) < 0)
    return;
  snprintf(today, sizeof(today), "%04u-%02u-%02u", now.year % 10000u, now.month % 100u, now.day % 100u);
  if (!strcmp(day, today))
    return;
  pthread_t thread;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x20000);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_create(&thread, &attr, ask, NULL);
  pthread_attr_destroy(&attr);
}

const char *new_version_available(void) {
  if (answered) {   /* taken on the menus' thread, written for the rest of the day */
    answered = false;
    snprintf(newest, sizeof(newest), "%s", answer_version);
    char path[512];
    file_path(path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (f) {
      fprintf(f, "%s\t%s\n", today, newest);
      fclose(f);
    }
    LOGI("version", "last version published: %s", newest);
  }
  version last, mine;
  return config.check_versions && version_parse(newest, &last) && version_parse(VERSION_TEXT, &mine) &&
         version_compare(&last, &mine) > 0 ? newest : NULL;
}
