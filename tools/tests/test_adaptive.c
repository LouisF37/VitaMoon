/* Tests (beta) > Adaptive Smooth (src/video/adaptive_logic.h): which frames
 * count as late, when the reserve frame is kept, and what the Smooth display
 * then does with a run of frames, one of them late (a small model of its pick:
 * the oldest frame waiting, a lasting backlog dropped after 20 refreshes). */
#include "test.h"
#include "adaptive_logic.h"

/* The Smooth display over `n` refreshes of 16.7 ms: frame i is captured at
 * i * 16.7 ms and arrives 5 ms later, except `late` (arrives late_ms later
 * than it should). Returns the refreshes that showed no new frame after the
 * first frame was shown; *dropped gets the frames dropped by the backlog limit
 * and *delay_avg the average refreshes between arrival and display. */
static int smooth_run(int n, const int *late, int late_count, int late_ms, bool test_on, int *dropped,
                      double *delay_avg) {
  enum { MAX = 4000, LIMIT = 20 };
  static uint64_t arrive[MAX];
  const uint64_t period = 16683;
  for (int i = 0; i < n && i < MAX; i++) {
    arrive[i] = 100000 + (uint64_t)i * period + 5000;
    for (int k = 0; k < late_count; k++)
      if (i == late[k])
        arrive[i] += (uint64_t)late_ms * 1000;
  }
  adapt_arrivals arr;
  adapt_arrivals_reset(&arr);
  uint32_t late_n = 0, late_at_ms = 0;
  int next_in = 0, next_out = 0, backlog = 0, repeats = 0, shown_any = 0;
  long delay_sum = 0, shown = 0;
  *dropped = 0;
  int queue[64], q_len = 0;
  for (int r = 0; r < n + 40; r++) {
    uint64_t latch = 100000 + (uint64_t)r * period + 12000;   /* the pick, 4.7 ms before the blank */
    while (next_in < n && arrive[next_in] <= latch) {          /* frames ready by the pick */
      if (adapt_lateness(&arr, next_in, arrive[next_in], 1000000 + (uint64_t)next_in * period) >= ADAPT_LATE_US) {
        late_n++;
        late_at_ms = (uint32_t)(arrive[next_in] / 1000);
      }
      queue[q_len++] = next_in++;
    }
    bool keep = adapt_keep_reserve(test_on, late_n, late_at_ms, (uint32_t)(latch / 1000));
    if (q_len == 0) {
      if (shown_any && next_out < n)
        repeats++;
      continue;
    }
    int ready = q_len;
    int pick = queue[0];
    for (int k = 1; k < q_len; k++)
      queue[k - 1] = queue[k];
    q_len--;
    backlog = ready >= adapt_backlog_from(keep) ? backlog + 1 : 0;
    if (backlog > LIMIT && q_len > 0) {                         /* drop the oldest still waiting */
      for (int k = 1; k < q_len; k++)
        queue[k - 1] = queue[k];
      q_len--;
      (*dropped)++;
      backlog = 0;
    }
    shown_any = 1;
    next_out = pick + 1;
    delay_sum += (long)((latch - arrive[pick]) / period);
    shown++;
  }
  *delay_avg = shown ? (double)delay_sum / shown : 0;
  return repeats;
}

int main(void) {
  TEST_BEGIN("adaptive");

  /* Lateness against the captures. */
  adapt_arrivals a;
  adapt_arrivals_reset(&a);
  CHECK(adapt_lateness(&a, 1, 100000, 1000000) == 0, "first frame: nothing to compare with");
  CHECK(adapt_lateness(&a, 2, 116683, 1016683) == 0, "on time: not late");
  CHECK(adapt_lateness(&a, 3, 133366 + 40000, 1033366) == 40000, "40 ms later than its capture spacing: 40 ms late");
  CHECK(adapt_lateness(&a, 4, 150049 + 40000, 1050049) == 0, "the next one, as late as it: not late again");
  CHECK(adapt_lateness(&a, 5, 166732, 1066732) == 0, "earlier than the previous one: not late");
  CHECK(adapt_lateness(&a, 7, 200098 + 20000, 1100098) == 20000, "a frame skipped in between: still compared");
  CHECK(adapt_lateness(&a, 6, 300000, 1083415) == 0, "a frame number going back: not compared");
  CHECK(adapt_lateness(&a, 8, 400000, 0) == 0, "no capture time: not compared");
  CHECK(adapt_lateness(&a, 9, 9000000, 1133464) == 0, "after an unknown one: not compared");
  CHECK(adapt_lateness(&a, 10, 9000000 + 16683 + 3000000, 1150147) == 0, "a pause (3 s): not lateness");
  /* A game that skips frames: the gap is in the captures too, so it is not late. */
  adapt_arrivals_reset(&a);
  adapt_lateness(&a, 1, 100000, 1000000);
  CHECK(adapt_lateness(&a, 2, 150049, 1050049) == 0, "the PC captured 50 ms later: arriving 50 ms later is not late");

  /* When the reserve is kept. */
  CHECK(!adapt_keep_reserve(false, 3, 1000, 1500), "test off: never");
  CHECK(!adapt_keep_reserve(true, 0, 0, 1500), "no late frame yet: no reserve");
  CHECK(adapt_keep_reserve(true, 1, 1000, 1000 + ADAPT_CALM_MS - 1), "within 10 s of a late frame: kept");
  CHECK(!adapt_keep_reserve(true, 1, 1000, 1000 + ADAPT_CALM_MS), "10 s of calm: back to the usual Smooth");
  CHECK(adapt_keep_reserve(true, 1, 0xFFFFFF00u, 0x00000100u), "the millisecond clock wrapping");
  CHECK(adapt_backlog_from(false) == 2 && adapt_backlog_from(true) == 3, "backlog counted from 2 frames, 3 with the reserve");

  /* The Smooth display, 2000 refreshes (33 s), a frame 40 ms late every 2 s
   * from frame 300 (the frames behind it wait for it: they are decoded in
   * order). The usual Smooth drops the reserve the first late frame builds, so
   * every late frame repeats two pictures; with the test the reserve stays and
   * takes one of the two (a frame this late would need two). */
  int lates[16];
  for (int k = 0; k < 16; k++)
    lates[k] = 300 + k * 120;
  int dropped_off, dropped_on;
  double delay_off, delay_on;
  int rep_off = smooth_run(2000, lates, 16, 40, false, &dropped_off, &delay_off);
  int rep_on = smooth_run(2000, lates, 16, 40, true, &dropped_on, &delay_on);
  printf("    16 frames 40 ms late: repeats %d (test off) / %d (on); dropped %d / %d; delay %.2f / %.2f refreshes\n",
         rep_off, rep_on, dropped_off, dropped_on, delay_off, delay_on);
  CHECK(rep_off >= 2 * 16 - 2, "test off: each late frame repeats two pictures");
  CHECK(rep_on <= rep_off - 16 + 2, "test on: one picture fewer repeated for each late frame but the first");
  CHECK(dropped_on < dropped_off, "test on: the reserve is dropped less often");
  CHECK(delay_on > delay_off, "the reserve costs delay");
  CHECK(delay_on - delay_off < 1.0, "less than a frame of delay on average");
  /* Frames 20 ms late (under ADAPT_LATE_US): not irregular enough, no reserve. */
  int rep_c, rep_d, d_c, d_d;
  double l_c, l_d;
  rep_c = smooth_run(2000, lates, 16, 20, false, &d_c, &l_c);
  rep_d = smooth_run(2000, lates, 16, 20, true, &d_d, &l_d);
  CHECK(rep_c == rep_d && l_c == l_d, "frames 20 ms late: the test does not start");
  /* No late frame: the test changes nothing. */
  int none[1] = {-1};
  int rep_a, rep_b, d_a, d_b;
  double l_a, l_b;
  rep_a = smooth_run(600, none, 0, 0, false, &d_a, &l_a);
  rep_b = smooth_run(600, none, 0, 0, true, &d_b, &l_b);
  CHECK(rep_a == rep_b && d_a == d_b && l_a == l_b, "no late frame: the same with the test on or off");

  return TEST_END();
}
