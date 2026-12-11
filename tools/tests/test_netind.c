/*
 * The connection warning over the stream (src/video/net_indicator_logic.h):
 * a poor connection said in words then shrunk to a sign, a picture that stops,
 * a cause that gets worse, one that comes and goes, the sign kept after the
 * end, nothing before the first picture.
 */
#include "test.h"
#include "net_indicator_logic.h"

#define MS 1000u
#define FRAME 16667u

int main(void) {
  TEST_BEGIN("connection warning");
  ni_state s = {0};
  uint64_t t = 10000000;
  ni_view v;

  v = ni_update(&s, ni_cause(false, 0, t), t);
  CHECK(v.level == NI_NONE, "nothing while all is well");
  CHECK(ni_cause(false, 0, t + 5000000) == NI_NONE, "no picture yet (stream starting): not a lost picture");

  /* Poor connection: words for 3 s, then the sign; the sign 3 s after the end. */
  v = ni_update(&s, NI_POOR, t);
  CHECK(v.level == NI_POOR && v.phrase, "a poor connection is said in words");
  v = ni_update(&s, NI_POOR, t + 2900 * MS);
  CHECK(v.level == NI_POOR && v.phrase, "still in words at 2.9 s");
  v = ni_update(&s, NI_POOR, t + 3000 * MS);
  CHECK(v.level == NI_POOR && !v.phrase, "then the small sign");
  v = ni_update(&s, NI_NONE, t + 4000 * MS);
  CHECK(v.level == NI_POOR && !v.phrase, "the connection is good again: the sign stays");
  v = ni_update(&s, NI_NONE, t + 6900 * MS);
  CHECK(v.level == NI_POOR, "still there 2.9 s later");
  v = ni_update(&s, NI_NONE, t + 7000 * MS);
  CHECK(v.level == NI_NONE, "gone 3 s after the end");

  /* Coming and going: not said again while the sign is up. */
  s = (ni_state){0};
  ni_update(&s, NI_POOR, t);
  ni_update(&s, NI_POOR, t + 3500 * MS);
  ni_update(&s, NI_NONE, t + 4000 * MS);
  v = ni_update(&s, NI_POOR, t + 5000 * MS);
  CHECK(v.level == NI_POOR && !v.phrase, "poor again within 3 s: the sign, not the words");

  /* Short: good again within the 3 s of words. */
  s = (ni_state){0};
  ni_update(&s, NI_POOR, t);
  v = ni_update(&s, NI_NONE, t + 1000 * MS);
  CHECK(v.level == NI_POOR && !v.phrase, "good again after 1 s: the words give way to the sign at once");

  /* The picture stops. */
  uint64_t last = t;
  CHECK(ni_cause(false, last, t + 400 * MS) == NI_NONE, "0.4 s without a picture: nothing");
  CHECK(ni_cause(false, last, t + 600 * MS) == NI_LOST, "0.6 s: the picture is lost");
  CHECK(ni_cause(true, last, t + 600 * MS) == NI_LOST, "lost wins over poor");
  CHECK(ni_cause(true, last, t + 2 * FRAME) == NI_POOR, "pictures coming, connection poor: poor");

  /* Worse: said again. */
  s = (ni_state){0};
  ni_update(&s, NI_POOR, t);
  ni_update(&s, NI_POOR, t + 3500 * MS);
  v = ni_update(&s, NI_LOST, t + 4000 * MS);
  CHECK(v.level == NI_LOST && v.phrase, "poor, then no picture: said again, in red");
  v = ni_update(&s, NI_POOR, t + 4500 * MS);
  CHECK(v.level == NI_POOR && !v.phrase, "pictures back but still poor: the orange sign, no words");
  v = ni_update(&s, NI_LOST, t + 5000 * MS);
  CHECK(v.level == NI_LOST && v.phrase, "lost again: worse than what is shown, said again");

  return TEST_END();
}
