/* The connection test (src/conn_test_logic.h): what the round trips say. */
#include "test.h"
#include "conn_test_logic.h"

static conn_result judge(int base, int swing, int lost, bool away) {
  int t[CONN_TRIPS];
  conn_result r;
  memset(&r, 0, sizeof(r));
  r.away = away;
  for (int i = 0; i < CONN_TRIPS; i++)
    t[i] = i < lost ? CONN_LOST : base + (i % 5 - 2) * swing / 2;
  conn_judge(t, CONN_TRIPS, &r);
  return r;
}

int main(void) {
  TEST_BEGIN("connection test");
  conn_result r = judge(50, 20, 0, false), s;
  THAT(r.verdict == CONN_GOOD && r.trip_x10 == 50 && r.spread_x10 == 20 && r.lost == 0);
  THAT(judge(50, 20, 1, false).verdict == CONN_FAIR);
  THAT(judge(200, 20, 0, false).verdict == CONN_FAIR);
  THAT(judge(200, 20, 0, true).verdict == CONN_GOOD);
  THAT(judge(600, 20, 0, false).verdict == CONN_POOR);
  THAT(judge(300, 100, 0, true).verdict == CONN_FAIR);
  THAT(judge(500, 240, 0, true).verdict == CONN_POOR);
  THAT(judge(50, 20, 5, false).verdict == CONN_POOR);
  THAT(judge(50, 20, CONN_TRIPS, false).verdict == CONN_NO_ANSWER);
  THAT(judge(50, 20, CONN_TRIPS - 2, false).verdict == CONN_NO_ANSWER);
  /* a test cut short, or with nothing in it */
  int one[1] = {40};
  memset(&s, 0, sizeof(s));
  conn_judge(one, 1, &s);
  THAT(s.verdict == CONN_GOOD && s.trip_x10 == 40 && s.spread_x10 == 0);
  conn_judge(one, 0, &s);
  THAT(s.verdict == CONN_NO_ANSWER);

  r.verdict = CONN_GOOD;
  THAT(conn_bitrate(&r, 8000) == 0);
  r.verdict = CONN_FAIR;
  THAT(conn_bitrate(&r, 8000) == 6000);
  r.verdict = CONN_POOR;
  THAT(conn_bitrate(&r, 8000) == 4000);

  char line[128];
  snprintf(r.when, sizeof(r.when), "2026-12-25 19:46");
  r.signal = -1;
  conn_format(&r, line, sizeof(line));
  THAT(conn_parse(line, &s) && memcmp(&r, &s, sizeof(r)) == 0);
  THAT(!conn_parse("", &s) && s.verdict == CONN_NONE);
  THAT(!conn_parse("2026-12-25 19:46\t0\t50\t20\t0\t64\t9\n", &s));
  return TEST_END();
}
