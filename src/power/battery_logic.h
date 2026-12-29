/*
 * When the battery is said to run low during a game: once at 15 %, once at 5 %.
 * No Vita code: tools/tests/test_misc.c.
 */
#pragma once

#include <stdbool.h>

#define BATTERY_LOW 15
#define BATTERY_VERY_LOW 5

typedef struct {
  int said;   /* the last level said; 0: none */
} battery_watch;

/* The level to say now, 0 for none. percent: -1 or 0 when it cannot be read.
 * On its charger nothing is said, and it is said again once unplugged. */
static inline int battery_to_say(battery_watch *w, int percent, bool charging) {
  if (charging || percent > BATTERY_LOW) {
    w->said = 0;
    return 0;
  }
  if (percent <= 0)
    return 0;
  int level = percent <= BATTERY_VERY_LOW ? BATTERY_VERY_LOW : BATTERY_LOW;
  if (w->said && w->said <= level)
    return 0;
  w->said = level;
  return level;
}
