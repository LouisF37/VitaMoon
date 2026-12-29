/* The test of an option, off, on, off (src/option_test_logic.h). */
#include "test.h"
#include "option_test_logic.h"

static option_result judge(float d0, float d1, float d2, float f0, float f1, float f2) {
  option_part p[3] = {{f0, d0, true}, {f1, d1, true}, {f2, d2, true}};
  return option_judge(p);
}

int main(void) {
  TEST_BEGIN("test of an option");
  THAT(judge(29.1f, 28.4f, 29.0f, 58.7f, 58.7f, 58.6f).verdict == OPTION_QUICKER);
  THAT(judge(29.1f, 24.0f, 29.0f, 58.7f, 56.0f, 58.6f).verdict == OPTION_QUICKER_ROUGHER);
  THAT(judge(29.1f, 28.9f, 29.0f, 58.7f, 58.8f, 58.6f).verdict == OPTION_SAME);
  /* the evening changes more by itself than the option does */
  THAT(judge(29.0f, 27.5f, 32.0f, 58.7f, 58.7f, 58.6f).verdict == OPTION_SAME);
  THAT(judge(29.1f, 31.0f, 29.0f, 58.7f, 58.7f, 58.6f).verdict == OPTION_SLOWER);
  THAT(judge(29.1f, 29.1f, 29.0f, 58.7f, 55.0f, 58.6f).verdict == OPTION_ROUGHER);
  THAT(judge(29.1f, 29.1f, 29.0f, 56.0f, 58.9f, 56.1f).verdict == OPTION_SMOOTHER);

  /* its course, one look a second: 28 ms without, 24 with, 60 pictures a second */
  option_course c;
  stream_totals t = {0, 0, 0, 0};
  int parts = 0, over_at = 0, on_s = 0;
  course_begin(&c);
  for (int s = 1; s <= 700 && !over_at; s++) {
    bool on = course_on(&c);
    on_s += on;
    t.ms += 1000;
    t.pictures += 59;
    t.delay_n += 60;
    t.delay_us += 60 * (on ? 24000 : 28000);
    course_step step = course_look(&c, &t);
    parts += step == COURSE_PART;
    if (step == COURSE_OVER)
      over_at = s;
  }
  printf("    over after %d s, %d s with the option\n", over_at, on_s);
  CHECK(parts == 3 && over_at == 560 && on_s == 180, "20 s to warm up, then 3 parts of 3 minutes");
  option_result r = option_judge(c.done);
  CHECK(r.verdict == OPTION_QUICKER && option_gap(r.on.delay_ms, 24.0f) < 0.01f && option_gap(r.off.delay_ms, 28.0f) < 0.01f,
        "each part has its own figures only");
  THAT(course_look(&c, &t) == COURSE_NOTHING && !course_on(&c));

  /* the connection drops in the second part: that part is done again, in full */
  course_begin(&c);
  t = (stream_totals){0, 0, 0, 0};
  int s, again = 0;
  for (s = 1; s <= 1500; s++) {
    if (s == 300) {
      t = (stream_totals){0, 0, 0, 0};
      again = c.part;
    }
    t.ms += 1000;
    t.pictures += 59;
    t.delay_n += 60;
    t.delay_us += 60 * (course_on(&c) ? 24000 : 28000);
    if (course_look(&c, &t) == COURSE_OVER)
      break;
  }
  r = option_judge(c.done);
  CHECK(again == 1 && s > 560 && s < 800 && r.verdict == OPTION_QUICKER && option_gap(r.on.delay_ms, 24.0f) < 0.01f,
        "a stream started again: the part under way is done again");
  /* cut short */
  option_part none[3] = {{58, 28, true}, {0, 0, false}, {0, 0, false}};
  THAT(option_judge(none).verdict == OPTION_CUT_SHORT);
  return TEST_END();
}
