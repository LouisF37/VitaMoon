/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moments, lengths and ratings in words; see say.h.
 */
#include "say.h"
#include "theme.h"
#include "../i18n.h"

#include <psp2/rtc.h>

bool say_now(char out[20]) {
  SceDateTime now;
  out[0] = 0;
  if (sceRtcGetCurrentClockLocalTime(&now) < 0)
    return false;
  snprintf(out, 20, "%04u-%02u-%02u %02u:%02u", now.year % 10000u, now.month % 100u, now.day % 100u, now.hour % 100u,
           now.minute % 100u);
  return true;
}

void say_when(const char *when, char *out, size_t n) {
  static const char *const k_days[7] = {N_("Thursday at %02d:%02d"), N_("Friday at %02d:%02d"), N_("Saturday at %02d:%02d"),
                                        N_("Sunday at %02d:%02d"), N_("Monday at %02d:%02d"), N_("Tuesday at %02d:%02d"),
                                        N_("Wednesday at %02d:%02d")};   /* 1970-01-01 was a Thursday */
  lib_moment then, today;
  char now[20];
  out[0] = 0;
  if (!lib_parse_moment(when, &then))
    return;
  int days = 0;
  lib_when_kind kind = LIB_WHEN_DATE;
  if (say_now(now) && lib_parse_moment(now, &today))
    kind = lib_when(&then, &today, &days);
  switch (kind) {
    case LIB_WHEN_TODAY: snprintf(out, n, tr("Today at %02d:%02d"), then.hour, then.minute); return;
    case LIB_WHEN_YESTERDAY: snprintf(out, n, tr("Yesterday at %02d:%02d"), then.hour, then.minute); return;
    case LIB_WHEN_DAYS_AGO:
      snprintf(out, n, tr(k_days[lib_days(then.year, then.month, then.day) % 7]), then.hour, then.minute);
      return;
    default: break;
  }
  if (days >= 7 && days < 14)
    snprintf(out, n, "%s", tr("A week ago"));
  else if (days >= 14 && days < 60)
    snprintf(out, n, tr("%d weeks ago"), days / 7);
  else
    snprintf(out, n, tr("On %02d/%02d/%04d"), then.day, then.month, then.year);
}

void say_length(unsigned seconds, char *out, size_t n) {
  unsigned hours, minutes;
  lib_duration_parts(seconds, &hours, &minutes);
  if (hours)
    snprintf(out, n, tr("%u h %02u"), hours, minutes);
  else
    snprintf(out, n, tr("%u min"), minutes);
}

void say_tenths(int x10, char *out, size_t n) {
  snprintf(out, n, tr("%d.%d"), x10 / 10, x10 % 10);
}

void say_bitrate(int kbps, char *out, size_t n) {
  char number[16];
  int x10 = (kbps + 50) / 100;
  if (x10 % 10 == 0)
    snprintf(number, sizeof(number), "%d", x10 / 10);
  else
    say_tenths(x10, number, sizeof(number));
  snprintf(out, n, tr("%s Mbps"), number);
}

const char *say_rating(session_rating r) {
  switch (r) {
    case SESSION_GOOD: return tr("Good");
    case SESSION_AVERAGE: return tr("Average");
    case SESSION_BAD: return tr("Poor");
    default: return "";
  }
}

const char *say_connection(session_rating r) {
  switch (r) {
    case SESSION_GOOD: return tr("Good connection");
    case SESSION_AVERAGE: return tr("Average connection");
    case SESSION_BAD: return tr("Poor connection");
    default: return tr("Session");
  }
}

unsigned int say_rating_color(session_rating r) {
  switch (r) {
    case SESSION_GOOD: return TH_OK;
    case SESSION_AVERAGE: return TH_WARN;
    case SESSION_BAD: return TH_ERR;
    default: return TH_TEXT3;
  }
}
