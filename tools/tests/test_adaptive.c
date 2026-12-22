/* Late frames (src/video/adaptive_logic.h), counted for the statistics
 * (late_arr): which frames count as late against the PC's capture times. The
 * Adaptive Smooth test of 1.7.0-beta.4 that used them (keeping a reserve frame
 * while frames came late) was removed in 1.7.0-rc.1, with its checks. */
#include "test.h"
#include "adaptive_logic.h"

int main(void) {
  TEST_BEGIN("late frames");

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

  return TEST_END();
}
