/*
 * The in-game press-to-picture meter's detector (src/video/press_logic.h)
 * against simulated streams: a still menu answering each press after a known
 * delay, the start of a stream, answers nobody asked for, presses too recent
 * for the frame on its way, two presses for one answer, presses that get no
 * answer, a full queue, lost frames and key frames, one odd frame in the quiet
 * window, presses while the screen is still moving.
 */
#include "test.h"
#include "press_logic.h"

#include <stdlib.h>

#define FRAME_US 16667u
#define QUIET 320u          /* a still menu: tiny frames */

typedef struct {
  press_det d;
  int frame;
  uint64_t t;               /* first packet of the next frame */
  press_sample last;
  int matched;
} sim;

static void sim_init(sim *s) {
  press_det_reset(&s->d);
  s->frame = 1;
  s->t = 1000000;
  s->matched = 0;
}

/* One frame of `bytes`; its packets take 2 ms to arrive. */
static bool sim_frame(sim *s, uint32_t bytes, bool key) {
  press_sample m;
  bool hit = press_det_on_frame(&s->d, s->frame, bytes, key, s->t, s->t + 2000, &m);
  if (hit) {
    s->last = m;
    s->matched++;
  }
  s->frame++;
  s->t += FRAME_US;
  return hit;
}

static void sim_quiet(sim *s, int n) {
  for (int i = 0; i < n; i++)
    sim_frame(s, QUIET + (uint32_t)(rand() % 60), false);
}

/* The answer to a press: a large frame, then the rest of the movement. */
static bool sim_answer(sim *s) {
  bool hit = sim_frame(s, 6000, false);
  sim_frame(s, 2500, false);
  sim_frame(s, 900, false);
  return hit;
}

int main(void) {
  TEST_BEGIN("press meter");
  srand(7);
  sim s;

  /* A still menu, a press every ~700 ms, each answered 120 ms after it was read. */
  sim_init(&s);
  sim_quiet(&s, 20);
  int presses = 0, ok_delay = 0, unambiguous = 0;
  for (int k = 0; k < 40; k++) {
    uint64_t read = s.t + (uint64_t)(rand() % FRAME_US);   /* any moment inside a frame */
    press_det_add_press(&s.d, (uint32_t)(k + 1), read, read + 300);
    presses++;
    // frames until the PC's answer is due: the first frame starting 120 ms after the read
    while (s.t < read + 120000)
      sim_quiet(&s, 1);
    int before = s.matched;
    sim_answer(&s);
    if (s.matched == before + 1) {
      int64_t first = (int64_t)s.last.first_us - (int64_t)read;
      if (first >= 120000 && first < 120000 + FRAME_US)
        ok_delay++;
      if (s.last.waiting == 1 && s.last.press.seq == (uint32_t)(k + 1))
        unambiguous++;
    }
    sim_quiet(&s, 30 + rand() % 10);
  }
  CHECK(s.matched == presses, "every press of a still menu is measured");
  CHECK(ok_delay == presses, "the delay found is the simulated one, to the frame");
  CHECK(unambiguous == presses, "one press waiting each time: every sample unambiguous, in press order");
  CHECK(s.d.unmatched == 0 && s.d.expired == 0 && s.d.full == 0, "no answer without a press, none expired or refused");

  /* The start: the window must fill first. */
  sim_init(&s);
  sim_quiet(&s, PRESS_QUIET_WINDOW - 1);
  press_det_add_press(&s.d, 1, s.t - 50000, s.t - 49000);
  CHECK(!sim_frame(&s, 6000, false) && s.d.jumps == 0, "nothing is a jump before the quiet window is full");

  /* An answer nobody asked for (a menu animation) */
  sim_init(&s);
  sim_quiet(&s, 12);
  CHECK(!sim_answer(&s) && s.d.unmatched == 1, "a jump with no press waiting is counted, not measured");

  /* A press read 3 ms before the frame on its way cannot be its cause. */
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t - 3000, s.t - 2800);
  CHECK(!sim_answer(&s) && s.d.unmatched == 1 && s.d.qn == 1, "a frame already on its way is not an answer");
  sim_quiet(&s, 7);   /* the burst ends; the answer then comes 170 ms after the press */
  CHECK(sim_answer(&s) && s.last.press.seq == 1, "the press is measured by the next jump");

  /* Two presses, one answer: matched to the oldest, flagged */
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t - 200000, s.t - 199000);
  press_det_add_press(&s.d, 2, s.t - 100000, s.t - 99000);
  CHECK(sim_answer(&s) && s.last.press.seq == 1 && s.last.waiting == 2 && s.d.ambiguous == 1,
        "two presses could be the cause: the oldest, marked ambiguous");

  /* No answer within 0.4 s */
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t, s.t + 300);
  sim_quiet(&s, 70);   /* 1.17 s */
  CHECK(s.d.expired == 1 && s.d.qn == 0, "a press with no answer expires");
  CHECK(PRESS_EXPIRY_US == 400000u, "the answer must come within 0.4 s");
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t, s.t + 300);
  sim_quiet(&s, 21);   /* 350 ms */
  CHECK(!sim_answer(&s) && s.d.doubtful == 1 && s.d.qn == 0 && s.d.expired == 0 && s.d.unmatched == 0,
        "an answer 350 ms after the press on a still screen is doubtful: not taken, the press dropped");
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t, s.t + 300);
  sim_quiet(&s, 11);   /* 183 ms */
  CHECK(sim_answer(&s) && s.last.press.seq == 1 && s.d.doubtful == 0,
        "an answer 183 ms after the press on a still screen is measured");
  sim_init(&s);
  for (int k = 0; k < 12; k++)
    sim_frame(&s, 2600 + (uint32_t)(rand() % 60), false);
  press_det_add_press(&s.d, 1, s.t, s.t + 300);
  for (int k = 0; k < 21; k++)   /* 350 ms */
    sim_frame(&s, 2600 + (uint32_t)(rand() % 60), false);
  CHECK(sim_frame(&s, 9000, false) && s.last.press.seq == 1 && s.d.doubtful == 0,
        "an answer 350 ms after the press on a busier screen (2.6 KB frames) is measured");
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t, s.t + 300);
  sim_quiet(&s, 27);   /* 450 ms */
  CHECK(!sim_answer(&s) && s.d.expired == 1 && s.d.unmatched == 1,
        "a jump 450 ms after the press is not taken as its answer (late answers are rejected)");

  /* A full queue */
  sim_init(&s);
  sim_quiet(&s, 12);
  for (int k = 0; k < PRESS_QUEUE + 1; k++)
    press_det_add_press(&s.d, (uint32_t)(k + 1), s.t + (uint64_t)k * 1000, s.t + (uint64_t)k * 1000 + 300);
  CHECK(s.d.full == 1 && s.d.qn == PRESS_QUEUE, "a press finding the queue full is refused and counted");

  /* Lost frames: what comes next may be a repair */
  sim_init(&s);
  sim_quiet(&s, 12);
  s.frame += 3;   /* three frames never arrived */
  press_det_add_press(&s.d, 1, s.t - 10000, s.t - 9000);
  CHECK(!sim_answer(&s), "after lost frames the window starts again: no jump yet");
  sim_quiet(&s, 8);   /* the window full again; the answer 193 ms after the press */
  CHECK(sim_answer(&s), "once the window is full again, the answer is measured");

  /* Key frames are neither calm nor jumps */
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t - 60000, s.t - 59000);
  CHECK(!sim_frame(&s, 40000, true) && s.d.jumps == 0, "a key frame is not an answer");
  CHECK(sim_answer(&s), "the next large frame is");

  /* One odd frame in the window does not raise the reference */
  sim_init(&s);
  sim_quiet(&s, 6);
  sim_frame(&s, 3000, false);   /* not a jump (window not full), enters the window */
  sim_quiet(&s, 4);
  CHECK(press_det_reference(&s.d) < 400, "the reference is the second largest: one odd frame is ignored");
  press_det_add_press(&s.d, 1, s.t - 60000, s.t - 59000);
  CHECK(sim_answer(&s), "so the answer still stands out");

  /* A press while the screen is still moving */
  sim_init(&s);
  sim_quiet(&s, 12);
  press_det_add_press(&s.d, 1, s.t - 60000, s.t - 59000);
  sim_frame(&s, 6000, false);           /* answer to press 1: a burst starts */
  press_det_add_press(&s.d, 2, s.t, s.t + 300);
  CHECK(s.d.inburst == 1 && s.d.q[0].inburst, "a press during a burst is counted and marked");
  for (int i = 0; i < 3; i++)
    sim_frame(&s, 3000, false);         /* the movement goes on */
  CHECK(s.matched == 1 && s.d.burst, "no jump inside a burst");
  sim_quiet(&s, PRESS_BURST_END_CALM);
  CHECK(!s.d.burst, "the burst ends after enough calm frames");
  CHECK(sim_answer(&s) && s.last.press.seq == 2 && s.last.press.inburst, "the press made during it is then measured");

  /* Order of the four points */
  press_sample p;
  memset(&p, 0, sizeof(p));
  p.press.read_us = 100;
  p.first_us = 200;
  p.assembled_us = 300;
  p.decoded_us = 400;
  p.shown_us = 500;
  CHECK(press_sample_ordered(&p), "points in order");
  p.decoded_us = 250;
  CHECK(!press_sample_ordered(&p), "a picture decoded before its frame was complete is flagged");

  /* Which samples the totals keep, and the PC's reaction */
  p.decoded_us = 400;
  p.waiting = 1;
  p.press.inburst = false;
  CHECK(press_sample_reliable(&p), "in order, unambiguous, screen still: reliable");
  p.waiting = 2;
  CHECK(!press_sample_reliable(&p), "two presses could be the cause: not reliable");
  p.waiting = 1;
  p.press.inburst = true;
  CHECK(!press_sample_reliable(&p), "pressed while the screen was moving: not reliable");
  p.press.inburst = false;
  p.decoded_us = 250;
  CHECK(!press_sample_reliable(&p), "out of order: not reliable");
  memset(&p, 0, sizeof(p));
  p.press.sent_us = 1000000;
  p.first_us = 1090000;   /* 90 ms after it left */
  p.host_us = 6000;
  p.rtt_ms = 10;
  CHECK(press_sample_pc_react_us(&p) == 74000, "PC reaction: 90 ms - 10 ms of ping - 6 ms of capture and encoding");
  p.rtt_ms = 0;
  CHECK(press_sample_pc_react_us(&p) == INT32_MIN, "unknown ping: no reaction time");

  return TEST_END();
}
