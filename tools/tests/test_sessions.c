/* The sessions played (src/sessions_logic.h): lines, timeline, joined
 * streams, rating, advice, totals. */
#include "test.h"
#include "sessions_logic.h"

static session_entry make(const char *when, int id, unsigned seconds, int cuts) {
  session_entry s;
  memset(&s, 0, sizeof(s));
  snprintf(s.when, sizeof(s.when), "%s", when);
  s.id = id;
  s.seconds = seconds;
  s.fps_x10 = 585;
  s.asked_fps = 60;
  s.asked_kbps = 8000;
  s.delay_x10 = 412;
  s.kbps = 5900;
  s.lost = 3;
  s.sound = 4;
  s.battery = s.held = -1;
  s.cuts = cuts;
  s.frozen_ms = (unsigned)cuts * 400;
  s.signal = 64;
  memset(s.marks, '.', SESSION_MARKS);
  snprintf(s.pc, sizeof(s.pc), "MINI-PC");
  snprintf(s.name, sizeof(s.name), "Final Fantasy IX");
  return s;
}

static void test_lines(void) {
  session_entry a = make("2026-12-25 19:46", 1000, 2520, 1), b;
  a.marks[25] = 'c';
  char line[512];
  THAT(session_format(&a, line, sizeof(line)) > 0);
  THAT(session_parse(line, &b));
  THAT(memcmp(&a, &b, sizeof(a)) == 0);
  /* an older session: no timeline, no PC */
  a.marks[0] = 0;
  memset(a.marks, 0, sizeof(a.marks));
  memset(a.pc, 0, sizeof(a.pc));
  a.cuts = -1;
  session_format(&a, line, sizeof(line));
  THAT(session_parse(line, &b));
  THAT(b.marks[0] == 0 && b.pc[0] == 0 && b.cuts == -1);
  /* not a session */
  char bad1[] = "hello", bad2[] = "2026-13-01 10:00\t1\t2\t3\t4\t5\t6\t7\t8\t9\t10\t0\t-\t-\tX\n";
  THAT(!session_parse(bad1, &b));
  THAT(!session_parse(bad2, &b));
  /* a name with a tab stays on one line */
  char name[16];
  session_copy(name, sizeof(name), "a\tb\nc");
  THAT(strcmp(name, "a b c") == 0);
  /* the bitrate asked for: in the field of the pictures asked, which the versions before read alone */
  a = make("2026-12-25 19:46", 1000, 2520, 1);
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, "\t60@8000\t") != NULL && atoi(strstr(line, "60@8000")) == 60);
  a.asked_kbps = 0;
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, "@") == NULL && session_parse(line, &b) && b.asked_fps == 60 && b.asked_kbps == 0);
  /* the sound: after the pictures lost, which the versions before read alone */
  a = make("2026-12-27 11:54", 1000, 2880, 0);
  a.lost = 7;
  a.sound = 180;
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, "\t7+180\t") != NULL && strtoul(strstr(line, "7+180"), NULL, 10) == 7);
  THAT(session_parse(line, &b) && b.lost == 7 && b.sound == 180);
  a.sound = -1;
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, "+") == NULL && session_parse(line, &b) && b.lost == 7 && b.sound == -1);
  /* the battery, the limit of the bitrate, the start: after the length, which
   * the versions before read alone */
  a.battery = 8;
  a.held = 60;
  a.start_ms = 5200;
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, "\t2880;8;60;5200\t") != NULL && strtoul(strstr(line, "2880;"), NULL, 10) == 2880);
  THAT(session_parse(line, &b) && b.seconds == 2880 && b.battery == 8 && b.held == 60 && b.start_ms == 5200);
  a.battery = -1;   /* on its charger */
  session_format(&a, line, sizeof(line));
  THAT(session_parse(line, &b) && b.battery == -1 && b.held == 60 && b.start_ms == 5200);
  a.held = -1;
  a.start_ms = 0;
  session_format(&a, line, sizeof(line));
  THAT(strstr(line, ";") == NULL && session_parse(line, &b) && b.battery == -1 && b.held == -1 && b.start_ms == 0);
  char small[20];
  THAT(session_format(&a, small, sizeof(small)) == -1);
}

static void test_timeline(void) {
  char out[SESSION_MARKS + 1], in[2000];
  memset(in, '.', sizeof(in));
  session_squeeze(in, 0, out);
  THAT(strlen(out) == SESSION_MARKS && strspn(out, ".") == SESSION_MARKS);
  /* one cut in a long session still shows, at its place */
  in[1000] = 'c';
  session_squeeze(in, 2000, out);
  THAT(out[30] == 'c' && strspn(out, ".") == 30);
  in[1001] = 'C';
  session_squeeze(in, 2000, out);
  THAT(out[30] == 'C');
  /* the sound alone is the least of them; each stretch counts once */
  in[1000] = in[1001] = 's';
  in[500] = 'c';
  session_squeeze(in, 2000, out);
  THAT(out[30] == 's' && out[15] == 'c' && session_moments(out) == 2);
  THAT(session_worse('s', '.') == 's' && session_worse('s', 'c') == 'c' && session_worse('C', 's') == 'C');
  THAT(session_moments("") == 0 && session_moments("ss.s") == 2);
  /* shorter than the line */
  session_squeeze("c..", 3, out);
  THAT(out[0] == 'c' && out[1] == '.' && strlen(out) == SESSION_MARKS);
}

static void test_join(void) {
  session_entry a = make("2026-12-25 19:46", 1000, 1200, 2), b = make("2026-12-25 20:07", 1000, 1200, 4), r;
  a.marks[0] = 'c';
  b.marks[59] = 'C';
  THAT(session_follows(&a, &b));
  session_join(&a, &b, &r);
  THAT(r.sound == 8);
  THAT(r.seconds == 2400 && r.cuts == 6 && r.lost == 6 && r.frozen_ms == 2400);
  THAT(strcmp(r.when, a.when) == 0 && r.fps_x10 == 585);
  THAT(r.marks[0] == 'c' && r.marks[59] == 'C' && strlen(r.marks) == SESSION_MARKS);
  /* later, another game, another PC: another session */
  session_entry later = make("2026-12-25 20:15", 1000, 60, 0), other = make("2026-12-25 20:07", 1001, 60, 0), pc = b;
  snprintf(pc.pc, sizeof(pc.pc), "SALON");
  THAT(!session_follows(&a, &later));
  THAT(!session_follows(&a, &other));
  THAT(!session_follows(&a, &pc));
  /* across midnight */
  session_entry night = make("2026-12-31 23:50", 1, 600, 0), year = make("2027-01-01 00:01", 1, 600, 0);
  THAT(session_follows(&night, &year));
  THAT(!session_follows(&year, &night));
}

static void test_rating(void) {
  session_entry s = make("2026-12-25 19:46", 1000, 2520, 0);
  THAT(session_rate(&s) == SESSION_GOOD && session_advice(&s) == SESSION_SAY_FINE);
  s.cuts = 3;
  s.frozen_ms = 1300;
  THAT(session_rate(&s) == SESSION_GOOD && session_advice(&s) == SESSION_SAY_FINE_CUTS);
  s.cuts = 12;
  s.frozen_ms = 6000;
  THAT(session_rate(&s) == SESSION_AVERAGE && session_advice(&s) == SESSION_SAY_WIFI);
  s.signal = 32;
  THAT(session_advice(&s) == SESSION_SAY_FAR);
  s.signal = 70;
  s.away = true;
  THAT(session_advice(&s) == SESSION_SAY_AWAY);
  s.cuts = 60;
  THAT(session_rate(&s) == SESSION_BAD);
  /* a short session with one cut is not a bad one */
  s = make("2026-12-25 19:46", 1000, 60, 1);
  s.frozen_ms = 350;
  THAT(session_rate(&s) == SESSION_GOOD);
  /* a good picture, a sound that broke up more than once a minute */
  s = make("2026-12-27 11:54", 1000, 2880, 0);
  s.sound = 180;
  THAT(session_rate(&s) == SESSION_GOOD && session_advice(&s) == SESSION_SAY_SOUND);
  s.sound = 20;
  THAT(session_advice(&s) == SESSION_SAY_FINE);
  /* the connection held, and the bitrate held the picture back */
  s.held = SESSION_HELD_PCT;
  THAT(session_advice(&s) == SESSION_SAY_HELD);
  s.held = SESSION_HELD_PCT - 1;
  THAT(session_advice(&s) == SESSION_SAY_FINE);
  s.held = 90;
  s.asked_kbps = SESSION_HELD_MAX_KBPS + 1;   /* enough already */
  THAT(session_advice(&s) == SESSION_SAY_FINE);
  /* the PC did not keep up: few pictures, no cuts */
  s = make("2026-12-25 19:46", 1000, 1200, 0);
  s.fps_x10 = 410;
  THAT(session_rate(&s) == SESSION_BAD && session_advice(&s) == SESSION_SAY_PC);
  s.cuts = -1;
  THAT(session_rate(&s) == SESSION_UNRATED && session_advice(&s) == SESSION_SAY_NOTHING_KNOWN);
}

static void test_bitrate(void) {
  session_entry s = make("2026-12-25 19:46", 1000, 1200, 12);
  s.frozen_ms = 6000;
  THAT(session_bitrate_to_try(&s, 20000) == 6000);   /* what it had counts, not what is set now */
  s.asked_kbps = 6000;
  THAT(session_bitrate_to_try(&s, 0) == 4000);
  s.asked_kbps = 4000;
  THAT(session_bitrate_to_try(&s, 0) == 3000);
  s.asked_kbps = 3000;
  THAT(session_bitrate_to_try(&s, 0) == 0);
  s.asked_kbps = 0;   /* a session of 2.0.0-beta.2 */
  THAT(session_bitrate_to_try(&s, 8000) == 6000);
  /* a good session, or one that the PC spoiled: nothing to lower */
  s = make("2026-12-25 19:46", 1000, 1200, 1);
  THAT(session_bitrate_to_try(&s, 8000) == 0);
  s = make("2026-12-25 19:46", 1000, 1200, 0);
  s.fps_x10 = 410;
  THAT(session_bitrate_to_try(&s, 8000) == 0);
}

static void test_list(void) {
  session_entry l[4] = {make("2026-11-01 10:00", 1, 100, 0), make("2026-12-20 10:00", 2, 200, 0),
                        make("2026-12-21 10:00", 1, 300, 0), make("2026-12-25 10:00", 3, 400, 0)};
  THAT(sessions_played(l, 4, "2026-12-25 21:00", 30, 0) == 900);
  THAT(sessions_played(l, 4, "2026-12-25 21:00", 30, 1) == 300);
  THAT(sessions_played(l, 4, "2026-12-25 21:00", 365, 1) == 400);
  THAT(sessions_played(l, 4, "?", 30, 0) == 0);
  /* the total of 30 days needs a list that is 30 days old, by what 2.0 kept */
  THAT(sessions_cover(l, 4, "2026-12-25 21:00", 30));
  l[0].cuts = -1;
  THAT(!sessions_cover(l, 4, "2026-12-25 21:00", 30) && sessions_cover(l, 4, "2027-01-19 08:00", 30));
  THAT(!sessions_cover(l, 0, "2026-12-25 21:00", 30));
  l[0].cuts = 0;
  /* game 1 has a later session: its first one goes */
  THAT(sessions_to_drop(l, 4) == 0);
  l[0].id = 9;
  l[2].id = 3;
  THAT(sessions_to_drop(l, 4) == 2);
  l[2].id = 7;
  THAT(sessions_to_drop(l, 4) == 0);
}

static void test_pcs(void) {
  session_entry s = {.id = 7};
  snprintf(s.pc, sizeof(s.pc), "MINI-PC");
  THAT(session_is_of(&s, "MINI-PC", 7) && !session_is_of(&s, "OFFICE", 7) && !session_is_of(&s, "MINI-PC", 8));
  THAT(session_is_of(&s, "", 7) && session_is_of(&s, NULL, 7));
  THAT(!session_rename_pc(&s, "OFFICE", "Home") && !session_rename_pc(&s, "", "Home") && !strcmp(s.pc, "MINI-PC"));
  THAT(session_rename_pc(&s, "MINI-PC", "Home\tPC") && !strcmp(s.pc, "Home PC") && session_is_of(&s, "Home\tPC", 7));
  char longer[100];
  memset(longer, 'x', 90);
  longer[90] = 0;
  session_rename_pc(&s, "Home PC", longer);
  THAT(strlen(s.pc) == sizeof(s.pc) - 1 && session_is_of(&s, longer, 7));
  s.pc[0] = 0;                /* the first versions did not say which PC */
  THAT(session_is_of(&s, "OFFICE", 7));
}

int main(void) {
  TEST_BEGIN("sessions");
  test_lines();
  test_timeline();
  test_join();
  test_rating();
  test_bitrate();
  test_list();
  test_pcs();
  return TEST_END();
}
