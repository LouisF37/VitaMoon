/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * A finger keeps the zone it was put down in until it is lifted: a thumb that
 * drifts on the rear pad goes on holding its button instead of letting it go
 * or pressing the next one, and a finger that moves the pointer does not set
 * off a corner on its way. The idea is Mauricio's, in VitaRPS5. No Vita code:
 * tools/tests/test_touch_zones.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TOUCH_ZONES_FINGERS 8

typedef struct {
  uint8_t id;      /* the panel's number for this finger, the same until it is lifted */
  int8_t zone;     /* the zone it is over (0 to 3), -1: none */
} touch_zones_finger;

typedef struct {
  touch_zones_finger held[TOUCH_ZONES_FINGERS];
  int count;
} touch_zones;

/* The fingers on the panel now, each with the zone it is over; returns the
 * zones held, one bit each. */
static inline uint32_t touch_zones_update(touch_zones *t, const touch_zones_finger *now, int n) {
  touch_zones next = {.count = 0};
  uint32_t bits = 0;
  for (int i = 0; i < n && i < TOUCH_ZONES_FINGERS; i++) {
    touch_zones_finger f = now[i];
    for (int k = 0; k < t->count; k++)
      if (t->held[k].id == f.id)
        f.zone = t->held[k].zone;   /* already down: where it was put */
    next.held[next.count++] = f;
    if (f.zone >= 0)
      bits |= 1u << f.zone;
  }
  *t = next;
  return bits;
}
