/*
 * The test of an option: off, on, off again, the same time each, in the same
 * game. The two parts without it say how much the figures change by themselves;
 * only what goes past that is the option's doing. No Vita code:
 * tools/tests/test_option_test.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define OPTION_TEST_WARM_MS    20000    /* the start of a game is not like the rest */
#define OPTION_TEST_SETTLE_MS  10000    /* after each change, not counted */
#define OPTION_TEST_PART_MS    170000
#define OPTION_TEST_PARTS      3

/* All since the start of the stream (stream_stats_totals). */
typedef struct {
  uint64_t ms, pictures;          /* time measured, new pictures on the screen */
  uint64_t delay_us, delay_n;     /* from the first packet to the screen */
} stream_totals;

typedef struct {
  float fps, delay_ms;
  bool known;
} option_part;

static inline option_part option_part_of(const stream_totals *from, const stream_totals *to) {
  option_part p = {0, 0, false};
  if (to->ms < from->ms + OPTION_TEST_PART_MS / 2 || to->delay_n <= from->delay_n)
    return p;
  p.fps = (float)(to->pictures - from->pictures) * 1000.0f / (float)(to->ms - from->ms);
  p.delay_ms = (float)(to->delay_us - from->delay_us) / (float)(to->delay_n - from->delay_n) / 1000.0f;
  p.known = true;
  return p;
}

typedef enum {
  OPTION_CUT_SHORT,        /* not the three parts */
  OPTION_SAME,             /* nothing past what changes by itself */
  OPTION_QUICKER,          /* and as smooth */
  OPTION_QUICKER_ROUGHER,
  OPTION_SLOWER,
  OPTION_ROUGHER,          /* no quicker, less smooth */
  OPTION_SMOOTHER,         /* no slower */
} option_verdict;

typedef struct {
  option_part off, on;     /* off: the mean of the two */
  float delay_noise, fps_noise;
  option_verdict verdict;
} option_result;

static inline float option_gap(float a, float b) {
  return a > b ? a - b : b - a;
}

static inline option_result option_judge(const option_part part[OPTION_TEST_PARTS]) {
  option_result r;
  r.off = (option_part){(part[0].fps + part[2].fps) / 2, (part[0].delay_ms + part[2].delay_ms) / 2, true};
  r.on = part[1];
  r.delay_noise = option_gap(part[0].delay_ms, part[2].delay_ms);
  r.fps_noise = option_gap(part[0].fps, part[2].fps);
  r.verdict = OPTION_CUT_SHORT;
  if (!part[0].known || !part[1].known || !part[2].known)
    return r;
  float delay_least = r.delay_noise > 0.3f ? r.delay_noise : 0.3f, fps_least = r.fps_noise > 0.4f ? r.fps_noise : 0.4f;
  float delay = r.on.delay_ms - r.off.delay_ms, fps = r.on.fps - r.off.fps;
  bool quicker = delay < -delay_least, slower = delay > delay_least;
  bool rougher = fps < -fps_least, smoother = fps > fps_least;
  r.verdict = quicker ? (rougher ? OPTION_QUICKER_ROUGHER : OPTION_QUICKER)
              : slower ? OPTION_SLOWER
              : rougher ? OPTION_ROUGHER
              : smoother ? OPTION_SMOOTHER : OPTION_SAME;
  return r;
}

/* ---- the course of the test ---- */

typedef struct {
  int part;                 /* -1: warming up; OPTION_TEST_PARTS: over */
  bool settled;
  uint64_t since_ms;        /* the stream's time when this began */
  stream_totals from;
  option_part done[OPTION_TEST_PARTS];
} option_course;

typedef enum { COURSE_NOTHING, COURSE_PART, COURSE_OVER } course_step;

static inline void course_begin(option_course *c) {
  *c = (option_course){.part = -1};
}

/* Whether the option is on in this part. */
static inline bool course_on(const option_course *c) {
  return c->part == 1;
}

/* Called now and then with the totals of the stream. A stream started again
 * counts from nothing: the part under way is done again. */
static inline course_step course_look(option_course *c, const stream_totals *now) {
  if (c->part >= OPTION_TEST_PARTS)
    return COURSE_NOTHING;
  if (now->ms < c->since_ms) {
    c->since_ms = now->ms;
    c->settled = false;
  }
  uint64_t since = now->ms - c->since_ms;
  if (c->part < 0) {
    if (since < OPTION_TEST_WARM_MS)
      return COURSE_NOTHING;
  } else if (!c->settled) {
    if (since >= OPTION_TEST_SETTLE_MS) {
      c->settled = true;
      c->from = *now;
      c->since_ms = now->ms;
    }
    return COURSE_NOTHING;
  } else {
    if (since < OPTION_TEST_PART_MS)
      return COURSE_NOTHING;
    c->done[c->part] = option_part_of(&c->from, now);
  }
  c->part++;
  c->settled = false;
  c->since_ms = now->ms;
  return c->part == OPTION_TEST_PARTS ? COURSE_OVER : COURSE_PART;
}
