/*
 * The dead zone of a stick: near its centre it says "at rest", for the sticks
 * that drift. Round, and what is left is stretched, so that the slowest and the
 * fastest movements stay within reach. No Vita code: tools/tests/test_buttons.c.
 */
#pragma once

#include <math.h>

#define STICK_MAX 32767

/* percent: of the way to the edge; 0: nothing is changed. */
static inline void stick_dead_zone(short *x, short *y, int percent) {
  if (percent <= 0)
    return;
  float dx = *x, dy = *y, far = sqrtf(dx * dx + dy * dy), dead = STICK_MAX * percent / 100.0f;
  if (far <= dead) {
    *x = *y = 0;
    return;
  }
  float to = (far - dead) / (STICK_MAX - dead) * STICK_MAX / far;
  dx *= to;
  dy *= to;
  /* the corners go past the circle: the edge is the limit of each axis */
  *x = (short)(dx > STICK_MAX ? STICK_MAX : dx < -STICK_MAX ? -STICK_MAX : dx);
  *y = (short)(dy > STICK_MAX ? STICK_MAX : dy < -STICK_MAX ? -STICK_MAX : dy);
}
