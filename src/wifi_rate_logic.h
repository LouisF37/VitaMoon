/*
 * The bitrate of the Away connection, remembered for each Wi-Fi. The list is a
 * text, one Wi-Fi a line, "<number>\t<kbps>", the last one used first; 0 kbps
 * is "Automatic". The number is made from the name of the Wi-Fi, which is
 * written nowhere: a name can tell where one lives. No Vita code:
 * tools/tests/test_wifi_rate.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIFI_RATES 24
#define WIFI_RATES_HEADER "vitamoon-wifi 1"

typedef struct {
  uint32_t wifi;   /* 0: none */
  int kbps;        /* 0: automatic */
} wifi_rate;

typedef struct {
  wifi_rate rate[WIFI_RATES];
  int count;
} wifi_rates;

/* FNV-1a. Never 0. */
static inline uint32_t wifi_number(const char *name) {
  uint32_t h = 2166136261u;
  for (; name && *name; name++)
    h = (h ^ (unsigned char)*name) * 16777619u;
  return h ? h : 1;
}

static inline const wifi_rate *wifi_rates_find(const wifi_rates *l, uint32_t wifi) {
  for (int i = 0; i < l->count; i++)
    if (l->rate[i].wifi == wifi)
      return &l->rate[i];
  return NULL;
}

/* First in the list; the oldest one goes when it is full. True when the list
 * has changed. */
static inline bool wifi_rates_keep(wifi_rates *l, uint32_t wifi, int kbps) {
  if (!wifi || (l->count && l->rate[0].wifi == wifi && l->rate[0].kbps == kbps))
    return false;
  int at = 0;
  while (at < l->count && l->rate[at].wifi != wifi)
    at++;
  if (at == l->count) {
    if (l->count < WIFI_RATES)
      l->count++;
    else
      at--;
  }
  memmove(&l->rate[1], &l->rate[0], (size_t)at * sizeof(l->rate[0]));
  l->rate[0] = (wifi_rate){wifi, kbps};
  return true;
}

static inline bool wifi_rates_line(wifi_rates *l, const char *line) {
  char *end;
  unsigned long wifi = strtoul(line, &end, 16);
  if (end == line || *end != '\t' || !wifi || wifi > 0xFFFFFFFFul || l->count >= WIFI_RATES)
    return false;
  int kbps = atoi(end + 1);
  if (kbps != 0 && (kbps < 500 || kbps > 50000))
    return false;
  l->rate[l->count++] = (wifi_rate){(uint32_t)wifi, kbps};
  return true;
}
