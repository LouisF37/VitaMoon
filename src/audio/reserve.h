/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * How much sound is kept ahead (low-latency sound, vita.c): enough for the
 * longest wait between two packets of the last quarter of an hour. Kept free
 * of Vita calls: tested on a PC, alone and in the real output
 * (tools/tests/test_audio.c).
 *
 * Why a quarter of an hour: the sound was held up for 40 to 70 ms, about 45
 * times in 10 s, every ten minutes, in every session it was looked for in
 * (December 2026). Until 2.0.0-rc.3 the reserve grew by 5 ms a
 * gap, to 50 ms at most, and lost 1 ms every 30 s: each of these moments was
 * heard as some forty gaps.
 *
 * Why 80 ms: docs/design/streaming.md, Audio.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RESERVE_START_US     30000   /* a stream begins with this much... */
#define RESERVE_MIN_US        5000   /* ... never less than this... */
#define RESERVE_MAX_US       80000   /* ... nor more than that */
#define RESERVE_STEP_US       5000   /* a gap that no wait explains: this much more */
#define RESERVE_MARGIN_US     6000   /* over the longest wait */
#define RESERVE_HOPELESS_US 100000   /* a longer wait is a cut that no reserve would cover: not remembered */
#define RESERVE_MINUTES         16   /* the current minute and the 15 before it */
#define RESERVE_LOWER_US  10000000   /* 1 ms less every 10 s when less is enough */

typedef struct {
  uint32_t target_us;                 /* what is kept ahead now */
  uint32_t need_us[RESERVE_MINUTES];  /* what each of the last minutes asked for */
  uint64_t minute;                    /* the current one, counted from the clock's zero */
  uint64_t lowered_us;                /* when it was last lowered */
} sound_reserve;

/* Forgets the minutes that are too old. */
static inline void reserve_time(sound_reserve *r, uint64_t now_us) {
  uint64_t minute = now_us / 60000000u;
  if (minute < r->minute || minute - r->minute >= RESERVE_MINUTES) {
    for (int i = 0; i < RESERVE_MINUTES; i++)
      r->need_us[i] = 0;
  } else {
    for (uint64_t m = r->minute + 1; m <= minute; m++)
      r->need_us[m % RESERVE_MINUTES] = 0;
  }
  r->minute = minute;
}

/* What the last quarter of an hour asked for. */
static inline uint32_t reserve_need(const sound_reserve *r) {
  uint32_t most = RESERVE_MIN_US;
  for (int i = 0; i < RESERVE_MINUTES; i++)
    if (r->need_us[i] > most)
      most = r->need_us[i];
  return most;
}

static inline void reserve_ask(sound_reserve *r, uint32_t us) {
  if (us > RESERVE_MAX_US)
    us = RESERVE_MAX_US;
  uint32_t *now = &r->need_us[r->minute % RESERVE_MINUTES];
  if (us > *now)
    *now = us;
}

/* A stream begins. What was learned less than a quarter of an hour ago still
 * counts: a connection started again does not have to learn it again. */
static inline void reserve_begin(sound_reserve *r, uint64_t now_us) {
  reserve_time(r, now_us);
  reserve_ask(r, RESERVE_START_US);
  r->target_us = reserve_need(r);
  r->lowered_us = now_us;
}

/* The longest wait between two packets since the last call: the reserve goes up
 * to what it asks for, before a longer one empties it. */
static inline void reserve_wait(sound_reserve *r, uint64_t now_us, uint32_t wait_us) {
  reserve_time(r, now_us);
  if (wait_us > RESERVE_HOPELESS_US)
    return;
  reserve_ask(r, wait_us + RESERVE_MARGIN_US);
  uint32_t need = reserve_need(r);
  if (need > r->target_us) {
    r->target_us = need;
    r->lowered_us = now_us;
  }
}

/* The sound ran out and no wait explains it: packets that came too slowly, or
 * a cut. */
static inline void reserve_more(sound_reserve *r, uint64_t now_us) {
  r->target_us += RESERVE_STEP_US;
  if (r->target_us > RESERVE_MAX_US)
    r->target_us = RESERVE_MAX_US;
  r->lowered_us = now_us;
}

/* While the sound plays: down slowly to what is needed. */
static inline void reserve_play(sound_reserve *r, uint64_t now_us) {
  if (now_us - r->lowered_us < RESERVE_LOWER_US)
    return;
  r->lowered_us = now_us;
  reserve_time(r, now_us);
  uint32_t need = reserve_need(r);
  if (r->target_us > need)
    r->target_us = r->target_us - need > 1000 ? r->target_us - 1000 : need;
}
