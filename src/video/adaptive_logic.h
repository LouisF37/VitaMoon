#ifndef ADAPTIVE_LOGIC_H
#define ADAPTIVE_LOGIC_H

/* Late frames: a frame whose first packet came ADAPT_LATE_US or more later
 * than the previous frame's, compared with the time between their captures on
 * the PC (so a frame the game did not make, a skipped frame, is not late).
 * Counted for the statistics (late_arr); kept free of Vita calls so that it is
 * tested on a PC (tools/tests/test_adaptive.c); video/vita.c uses it.
 *
 * 1.7.0-beta.4 also used them for the Adaptive Smooth test: the Smooth display
 * kept one reserve frame for 10 s after a late frame, instead of dropping it
 * after about a third of a second. No effect was measured (2 h 40 of play
 * with it, 1 h 20 without, 17 to 21 December 2026): removed in 1.7.0-rc.1. */

#include <stdbool.h>
#include <stdint.h>

#define ADAPT_LATE_US  35000u     /* a frame this much later than the previous one, compared with their captures */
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

#endif // ADAPTIVE_LOGIC_H
