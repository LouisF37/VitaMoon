/*
 * How long ago the last picture was shown, told from one thread to another in
 * 32 bits, which are written in one go. The watch of a game (reconnect.h)
 * decides on it: a picture must never seem to come from the future, which would
 * read as one that stopped 49 days ago. No Vita code: tools/tests/test_misc.c.
 */
#pragma once

#include <stdint.h>

/* The time of a picture, in ms; never 0, which means that there is none yet. */
static inline uint32_t picture_mark(uint64_t now_us) {
  uint32_t ms = (uint32_t)(now_us / 1000);
  return ms ? ms : 1;
}

/* 0 without a picture, and when the clock of the reader is a little behind. */
static inline uint32_t picture_silent_ms(uint32_t mark, uint64_t now_us) {
  int32_t ms = (int32_t)((uint32_t)(now_us / 1000) - mark);
  return mark && ms > 0 ? (uint32_t)ms : 0;
}
