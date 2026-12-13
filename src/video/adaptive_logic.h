#ifndef ADAPTIVE_LOGIC_H
#define ADAPTIVE_LOGIC_H

/* Tests (beta) > Adaptive Smooth (1.7.0-beta.4). Kept free of Vita calls so
 * that it is tested on a PC (tools/tests/test_adaptive.c); video/vita.c uses it.
 *
 * The Smooth display shows the oldest frame waiting. When a frame comes late,
 * its refresh repeats the previous picture, and the late frame then arrives
 * with the next one: one frame is left waiting after each pick, a reserve that
 * absorbs the next late frame. Until beta.3 this reserve was always dropped
 * after SMOOTH_BACKLOG_LIMIT refreshes (about a third of a second), as it adds
 * a frame of delay. With the two-step decoder the decoder no longer keeps
 * about 2 frames of its own, which used to absorb the Wi-Fi's late frames too.
 *
 * The test keeps that one reserve frame while arrivals are irregular: from a
 * frame that came ADAPT_LATE_US or more late, until ADAPT_CALM_MS without
 * another. It costs one frame of delay (about 17 ms) only then; a second frame
 * waiting is still dropped as before. Lateness is measured against the PC's
 * capture times: a frame the game did not make (a skipped frame) is not late. */

#include <stdbool.h>
#include <stdint.h>

#define ADAPT_LATE_US  35000u     /* a frame this much later than the previous one, compared with their captures */
#define ADAPT_CALM_MS  10000u     /* the reserve is kept until this long without a late frame */
#define ADAPT_RESET_US 2000000    /* a gap this large is a pause or a clock jump, not lateness */

/* Decode thread: the arrival of the frames handed to the display. */
typedef struct {
  int64_t prev_transit_us;   /* first packet - capture of the previous frame (two clocks: only differences count) */
  int prev_frame;
  bool have_prev;
} adapt_arrivals;

static inline void adapt_arrivals_reset(adapt_arrivals *a) {
  a->prev_transit_us = 0;
  a->prev_frame = -1;
  a->have_prev = false;
}

/* A frame handed to the display: its number, when its first packet arrived
 * (Vita clock) and when the PC captured it (PC clock), in us. Returns how much
 * later than the previous frame it arrived, compared with the time between
 * their captures (0 when earlier, the same, or not comparable). */
static inline uint32_t adapt_lateness(adapt_arrivals *a, int frame, uint64_t receive_us, uint64_t capture_us) {
  if (receive_us == 0 || capture_us == 0 || frame < 0) {
    a->have_prev = false;
    return 0;
  }
  int64_t transit = (int64_t)receive_us - (int64_t)capture_us;
  bool comparable = a->have_prev && frame > a->prev_frame;
  int64_t late = comparable ? transit - a->prev_transit_us : 0;
  a->prev_transit_us = transit;
  a->prev_frame = frame;
  a->have_prev = true;
  if (late <= 0 || late >= ADAPT_RESET_US)
    return 0;
  return (uint32_t)late;
}

/* Display thread: whether the reserve frame is kept now. late_count: late
 * frames so far in the stream; late_ms: when the last one arrived, and now_ms,
 * on the same millisecond clock (32 bits, wrapping). */
static inline bool adapt_keep_reserve(bool enabled, uint32_t late_count, uint32_t late_ms, uint32_t now_ms) {
  return enabled && late_count > 0 && (uint32_t)(now_ms - late_ms) < ADAPT_CALM_MS;
}

/* SMOOTH, at each pick: frames waiting (the one picked included) from which a
 * lasting backlog is counted. 2 means a frame left after the pick; with the
 * reserve kept, only a second one counts. */
static inline int adapt_backlog_from(bool keep_reserve) {
  return keep_reserve ? 3 : 2;
}

#endif // ADAPTIVE_LOGIC_H
