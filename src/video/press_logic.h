/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * In-game press-to-picture meter: the logic, free of Vita calls so that
 * tools/tests/test_press.c checks it on a PC. press_meter.c connects it to the
 * stream's threads.
 *
 * The idea (from VitaRPS5's PIPE/PRESS, written again here): on a quiet
 * screen, such as a game menu, the video frames are small; the PC's answer to a
 * button press (the cursor moves, a window opens) is the first frame that is
 * suddenly much larger. Each such jump is matched to the oldest press waiting
 * for an answer, which gives the delay from the press to that frame's first
 * packet, to the whole frame, to its decoded picture and to the screen.
 *
 * Rules, in the order they apply to each frame:
 *  - Presses wait in a queue of PRESS_QUEUE; one that finds it full is refused
 *    (counted). A press gets no answer after PRESS_EXPIRY_US: 0.4 s since
 *    1.6.0-beta.4 (1 s before). In the beta.3 sessions the answers matched
 *    more than 0.5 s after a press were other movements on screen, while the
 *    right ones reached their first packet 65 to 119 ms after the press at
 *    home and about 95 ms over the Internet.
 *  - The quiet reference is the second largest of the last PRESS_QUIET_WINDOW
 *    calm frames (second largest, so that one odd frame cannot hide an answer).
 *  - A frame number that does not follow the previous one (frames lost, a new
 *    stream) empties the window and ends a burst: what comes next may be a
 *    repair, not an answer. Key frames are neither calm nor jumps.
 *  - A jump: the window is full, and the frame is at least PRESS_JUMP_RATIO
 *    times the reference and PRESS_JUMP_MIN_EXTRA bytes more.
 *  - Every jump starts a burst (the rest of the movement on screen), which ends
 *    after PRESS_BURST_END_CALM calm frames in a row; calm there means under the
 *    reference frozen at the jump plus PRESS_CALM_MARGIN. No jump inside a
 *    burst; only its calm frames enter the window.
 *  - A jump is matched to the oldest press read at least PRESS_MIN_ANSWER_US
 *    before the jump frame's first packet (a frame already on its way cannot be
 *    the answer). `waiting` is how many presses could have been the cause:
 *    1 means unambiguous. A jump with none is counted as unmatched.
 *  - Since 1.7: a jump whose first packet comes more than PRESS_DOUBTFUL_US
 *    after the press, on a screen so still that its reference is under
 *    PRESS_STILL_REF bytes, is not taken as the answer (counted as doubtful;
 *    the press is dropped). In the 1.6 FF9 sessions the five such answers
 *    (224 to 313 ms to the first packet, all on a still screen of about
 *    1 KB) were other movements; the right ones took 65 to 120 ms.
 */
#ifndef VIDEO_PRESS_LOGIC_H
#define VIDEO_PRESS_LOGIC_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define PRESS_QUEUE 4
#define PRESS_EXPIRY_US 400000u
#define PRESS_MIN_ANSWER_US 8000u
#define PRESS_QUIET_WINDOW 8
#define PRESS_JUMP_RATIO 3u
#define PRESS_JUMP_MIN_EXTRA 1536u
#define PRESS_CALM_MARGIN 1024u
#define PRESS_BURST_END_CALM 8
#define PRESS_DOUBTFUL_US 200000u
#define PRESS_STILL_REF 2048u

typedef struct {
  uint32_t seq;        /* press number, from 1 */
  uint64_t read_us;    /* the controller sample that holds the press was read */
  uint64_t sent_us;    /* VitaMoon handed it to moonlight-common-c */
  bool inburst;        /* sent while a burst was running */
} press_t;

/* A press matched to its answer. Times are absolute (LiGetMicroseconds). */
typedef struct {
  press_t press;
  int frame;               /* the jump frame */
  uint32_t frame_bytes;
  uint32_t quiet_bytes;    /* the reference at that moment */
  int waiting;             /* presses that could have been the cause */
  uint64_t first_us;       /* the jump frame's first packet */
  uint64_t assembled_us;   /* the whole frame, handed to the decoder */
  uint64_t decoded_us;     /* a picture of that frame or a later one left the decoder */
  uint64_t shown_us;       /* such a picture is on screen */
  uint32_t host_us;        /* the jump frame's capture + encode time on the PC (0: not reported) */
  uint32_t rtt_ms;         /* the estimated ping when the jump frame arrived (0: unknown) */
} press_sample;

typedef struct {
  uint32_t win[PRESS_QUIET_WINDOW];
  int win_n, win_pos;
  bool burst;
  uint32_t burst_ref;
  int burst_calm;
  int last_frame;           /* -1: none yet */
  press_t q[PRESS_QUEUE];   /* oldest first */
  int qn;
  /* counters since the reset */
  uint32_t presses, full, expired, unmatched, ambiguous, inburst, jumps, doubtful;
} press_det;

static inline void press_det_reset(press_det *d) {
  memset(d, 0, sizeof(*d));
  d->last_frame = -1;
}

static inline void press_det_expire(press_det *d, uint64_t now_us) {
  while (d->qn > 0 && now_us > d->q[0].read_us && now_us - d->q[0].read_us > PRESS_EXPIRY_US) {
    memmove(&d->q[0], &d->q[1], (size_t)(d->qn - 1) * sizeof(d->q[0]));
    d->qn--;
    d->expired++;
  }
}

/* A press was sent to the PC. */
static inline void press_det_add_press(press_det *d, uint32_t seq, uint64_t read_us, uint64_t sent_us) {
  d->presses++;
  press_det_expire(d, read_us);
  if (d->burst)
    d->inburst++;
  if (d->qn >= PRESS_QUEUE) {
    d->full++;
    return;
  }
  press_t *p = &d->q[d->qn++];
  p->seq = seq;
  p->read_us = read_us;
  p->sent_us = sent_us;
  p->inburst = d->burst;
}

/* Second largest of the calm window; 0 while it is not full. */
static inline uint32_t press_det_reference(const press_det *d) {
  if (d->win_n < PRESS_QUIET_WINDOW)
    return 0;
  uint32_t a = 0, b = 0;
  for (int i = 0; i < PRESS_QUIET_WINDOW; i++) {
    uint32_t v = d->win[i];
    if (v >= a) {
      b = a;
      a = v;
    } else if (v > b) {
      b = v;
    }
  }
  return b;
}

static inline void press_det_push_calm(press_det *d, uint32_t bytes) {
  d->win[d->win_pos] = bytes;
  d->win_pos = (d->win_pos + 1) % PRESS_QUIET_WINDOW;
  if (d->win_n < PRESS_QUIET_WINDOW)
    d->win_n++;
}

/* One frame, in order. Returns true and fills out (frame, sizes, first and
 * assembled times, the press) when the frame is the answer to a press. */
static inline bool press_det_on_frame(press_det *d, int frame, uint32_t bytes, bool key_frame,
                                      uint64_t first_us, uint64_t assembled_us, press_sample *out) {
  press_det_expire(d, first_us);
  bool follows = d->last_frame < 0 || frame == d->last_frame + 1;
  d->last_frame = frame;
  if (!follows) {
    d->win_n = 0;
    d->win_pos = 0;
    d->burst = false;
  }
  if (key_frame)
    return false;

  if (d->burst) {
    if (bytes < d->burst_ref + PRESS_CALM_MARGIN) {
      press_det_push_calm(d, bytes);
      if (++d->burst_calm >= PRESS_BURST_END_CALM)
        d->burst = false;
    } else {
      d->burst_calm = 0;
    }
    return false;
  }

  uint32_t ref = press_det_reference(d);
  bool full = d->win_n >= PRESS_QUIET_WINDOW;
  if (!full || bytes < ref * PRESS_JUMP_RATIO || bytes < ref + PRESS_JUMP_MIN_EXTRA) {
    press_det_push_calm(d, bytes);
    return false;
  }

  d->jumps++;
  d->burst = true;
  d->burst_ref = ref;
  d->burst_calm = 0;

  int eligible = 0;
  while (eligible < d->qn && d->q[eligible].read_us + PRESS_MIN_ANSWER_US <= first_us)
    eligible++;
  if (eligible == 0) {
    d->unmatched++;
    return false;
  }
  if (first_us - d->q[0].read_us > PRESS_DOUBTFUL_US && ref < PRESS_STILL_REF) {
    d->doubtful++;
    memmove(&d->q[0], &d->q[1], (size_t)(d->qn - 1) * sizeof(d->q[0]));
    d->qn--;
    return false;
  }
  memset(out, 0, sizeof(*out));
  out->press = d->q[0];
  out->frame = frame;
  out->frame_bytes = bytes;
  out->quiet_bytes = ref;
  out->waiting = eligible;
  out->first_us = first_us;
  out->assembled_us = assembled_us;
  if (eligible > 1)
    d->ambiguous++;
  memmove(&d->q[0], &d->q[1], (size_t)(d->qn - 1) * sizeof(d->q[0]));
  d->qn--;
  return true;
}

/* True when the four points are in order after the press. */
static inline bool press_sample_ordered(const press_sample *s) {
  return s->press.read_us <= s->first_us && s->first_us <= s->assembled_us &&
         s->assembled_us <= s->decoded_us && s->decoded_us <= s->shown_us;
}

/* A sample the totals rely on: in order, one press only could be the cause,
 * and that press was not made while the screen was still moving (its answer
 * could only be seen once the movement ended). */
static inline bool press_sample_reliable(const press_sample *s) {
  return press_sample_ordered(s) && s->waiting == 1 && !s->press.inburst;
}

/* What the PC took to react: from the press leaving the Vita to the first
 * packet of its answer, minus the network both ways (the ping) and the
 * capture and encoding of that frame. The game's own delay and the wait for
 * the next capture are what remains. Can be slightly negative: the ping is an
 * average. INT32_MIN when the ping is not known. */
static inline int32_t press_sample_pc_react_us(const press_sample *s) {
  if (s->rtt_ms == 0)
    return INT32_MIN;
  int64_t v = (int64_t)s->first_us - (int64_t)s->press.sent_us - (int64_t)s->rtt_ms * 1000 - (int64_t)s->host_us;
  return v < INT32_MIN + 1 ? INT32_MIN + 1 : v > INT32_MAX ? INT32_MAX : (int32_t)v;
}

#endif
