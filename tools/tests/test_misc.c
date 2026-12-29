/*
 * Small helpers: URL encoding of the pairing name (libgamestream/url.c), the
 * percentiles of the session summary (src/video/histogram.h) and the
 * decisions of the automatic reconnection (src/reconnect.h), on the clock of
 * the pictures as the app keeps it (src/video/picture_clock.h).
 */
#include "test.h"
#include "wake_logic.h"
#include "url.h"
#include "histogram.h"
#include "reconnect.h"
#include "picture_clock.h"
#include "power/battery_logic.h"
#include "device_name.h"
#include "stats_prune.h"

#include <stdlib.h>
#include <string.h>

/* A game played on one clock, in microseconds: the display marks its pictures,
 * the watch looks ten times a second, each with its own delays, as in vita.c
 * and play.c. The pictures stop at frozen_us, 0: never. */
typedef struct { int asks, relaunches; uint64_t asked_us, relaunched_us; uint32_t longest_ms; } watched;

static watched watch_a_game(unsigned seed, uint64_t start_us, uint64_t length_us, uint64_t frozen_us) {
  watched r = {0};
  stall_watch w = {0};
  srand(seed);
  uint64_t end = start_us + length_us, picture = start_us + (uint64_t)(rand() % 16683);
  uint32_t mark = 0;
  for (uint64_t look = start_us; look < end; look += 100000 + (uint64_t)(rand() % 300)) {
    while (picture <= look && (!frozen_us || picture < frozen_us)) {
      mark = picture_mark(picture);
      picture += 16683;
    }
    uint32_t silent = picture_silent_ms(mark, look);
    if (silent > r.longest_ms)
      r.longest_ms = silent;
    switch (stall_look(&w, silent, 100)) {
      case STALL_ASK:
        r.asks++;
        r.asked_us = look;
        break;
      case STALL_RELAUNCH:
        r.relaunches++;
        r.relaunched_us = look;
        break;
      default: break;
    }
  }
  return r;
}

static void test_picture_clock(void) {
  const uint64_t minute = 60000000ull;
  int wrong = 0, late = 0;
  uint32_t longest = 0;
  for (unsigned g = 0; g < 200; g++) {
    watched r = watch_a_game(g + 1, 5000000, 20 * minute, 0);
    wrong += r.asks + r.relaunches;
    if (r.longest_ms > longest)
      longest = r.longest_ms;
  }
  printf("    200 games of 20 minutes: %d wrong steps, %u ms without a picture at most\n", wrong, longest);
  CHECK(wrong == 0 && longest <= 18, "pictures that never stop: nothing asked for, nothing started again (2.1.0-beta.1 did)");
  for (unsigned g = 0; g < 200; g++) {
    uint64_t frozen = 5000000 + 3 * minute + g * 7919;
    watched r = watch_a_game(g + 1, 5000000, 4 * minute, frozen);
    late += r.asks != 2 || r.relaunches != 1 || r.relaunched_us < frozen + 9900000 || r.relaunched_us > frozen + 10300000;
  }
  CHECK(late == 0, "pictures that stop: started again once, 10 s later");
  const uint64_t turn = 4294967296ull * 1000;   /* the 32 bits start again from 0 after 49 days */
  watched r = watch_a_game(1, turn - minute, 2 * minute, 0);
  CHECK(r.asks + r.relaunches == 0, "nor when the count of milliseconds starts again");
  CHECK(picture_mark(0) != 0 && picture_mark(turn) != 0, "a picture is never taken for none");
  CHECK(picture_silent_ms(0, 5000000) == 0, "none yet: no silence");
  CHECK(picture_silent_ms(picture_mark(5001000), 5000000) == 0, "a picture a moment ahead of the reader: no silence");
}

int main(void) {
  TEST_BEGIN("url, percentiles, reconnection and PC names");

  char out[64];
  gs_url_encode("PS Vita", out, sizeof(out));
  CHECK(strcmp(out, "PS%20Vita") == 0, "space encoded");
  gs_url_encode("Louis-Vita_2.0~", out, sizeof(out));
  CHECK(strcmp(out, "Louis-Vita_2.0~") == 0, "unreserved characters kept");
  gs_url_encode("Am\xc3\xa9lie&co", out, sizeof(out));
  CHECK(strcmp(out, "Am%C3%A9lie%26co") == 0, "UTF-8 bytes and & encoded");
  size_t n = gs_url_encode("a b", out, 4);
  CHECK(n == 1 && strcmp(out, "a") == 0, "never ends in the middle of an escape");
  n = gs_url_encode(NULL, out, sizeof(out));
  CHECK(n == 0 && out[0] == 0, "NULL gives an empty string");

  static hist_t h = {.step_us = 500};
  hist_reset(&h);
  CHECK(hist_percentile(&h, 50) == 0, "empty histogram: 0");
  for (int i = 1; i <= 100; i++)
    hist_add(&h, (uint32_t)i * 1000);   /* 1..100 ms */
  CHECK(h.n == 100 && h.max == 100000, "count and maximum");
  uint32_t p50 = hist_percentile(&h, 50), p95 = hist_percentile(&h, 95), p99 = hist_percentile(&h, 99);
  printf("    1..100 ms: p50 %u, p95 %u, p99 %u us\n", p50, p95, p99);
  CHECK(p50 == 50500, "p50 is the bucket of 50 ms");
  CHECK(p95 == 95500, "p95 is the bucket of 95 ms");
  CHECK(p99 == 99500, "p99 is the bucket of 99 ms");
  char line[160];
  hist_format(line, sizeof(line), "test", &h);
  CHECK(strstr(line, "p50 50.50 ms, p95 95.50 ms, p99 99.50 ms, max 100.00 ms") != NULL,
        "formatted in milliseconds");
  hist_add(&h, 10000000);   /* 10 s: above the range */
  CHECK(hist_percentile(&h, 100) == UINT32_MAX, "values above the range reported as such");
  hist_format(line, sizeof(line), "test", &h);
  CHECK(strstr(line, "max 10000.00 ms (101 values)") != NULL, "maximum kept beyond the range");

  /* reconnection: which ends are a lost connection */
  CHECK(!reconnect_after_error(ML_ERROR_GRACEFUL_TERMINATION), "ended by the PC or the user: no reconnection");
  CHECK(!reconnect_after_error(ML_ERROR_PROTECTED_CONTENT), "DRM content: no reconnection");
  CHECK(!reconnect_after_error(ML_ERROR_UNEXPECTED_EARLY_TERMINATION), "capture error on the PC: no reconnection");
  CHECK(!reconnect_after_error(ML_ERROR_FRAME_CONVERSION), "picture conversion error: no reconnection");
  CHECK(reconnect_after_error(ML_ERROR_NO_VIDEO_TRAFFIC), "no video traffic: reconnection");
  CHECK(reconnect_after_error(ML_ERROR_NO_VIDEO_FRAME), "no video frame: reconnection");
  CHECK(reconnect_after_error(-1), "control stream lost: reconnection");
  CHECK(reconnect_after_error(110), "socket error: reconnection");

  /* reconnection: streams lost again soon after starting */
  int quick = 0;
  CHECK(reconnect_should_retry(&quick, 600000) && quick == 0, "lost after 10 min: retry, no quick loss");
  CHECK(reconnect_should_retry(&quick, 5000) && quick == 1, "lost after 5 s: retry, 1 quick loss");
  CHECK(reconnect_should_retry(&quick, 2000) && quick == 2, "lost again after 2 s: retry, 2 quick losses");
  CHECK(!reconnect_should_retry(&quick, 1000) && quick == 3, "third quick loss in a row: stop");
  quick = 2;
  CHECK(reconnect_should_retry(&quick, RECONNECT_QUICK_LOSS_MS) && quick == 0,
        "a stream that held 20 s resets the count");

  /* PC names are folder names (device_name.h). */
  CHECK(device_name_valid("MINI-PC") && device_name_valid("Salon PC 2"), "plain names accepted");
  CHECK(!device_name_valid("") && !device_name_valid(".") && !device_name_valid(".."),
        "empty, . and .. refused");
  CHECK(!device_name_valid("a/b") && !device_name_valid("..\\x") && !device_name_valid("pc:1"),
        "path separators and drive colons refused");
  char name[16] = "my/pc:*";
  device_name_sanitize(name, sizeof(name), "PC");
  CHECK(strcmp(name, "my-pc--") == 0, "announced name: forbidden characters become '-'");
  char dots[16] = "..";
  device_name_sanitize(dots, sizeof(dots), "PC");
  CHECK(strcmp(dots, "PC") == 0, "announced name '..' replaced");

  /* Statistics files: the newest STATS_KEEP_SESSIONS streams are kept
   * (stats_prune.h); nothing else in the folder is ever chosen. */
  static char names[330][40];
  static const char *list[330];
  static bool del[330];
  int files = 0;
  for (int s = 0; s < 105; s++) {   /* 105 streams, written in no order */
    int k = (s * 17) % 105;
    snprintf(names[files], sizeof(names[files]), "session-202611%02d-%06d.txt", 1 + k / 10, k);
    list[files] = names[files]; files++;
    snprintf(names[files], sizeof(names[files]), "session-202611%02d-%06d.csv", 1 + k / 10, k);
    list[files] = names[files]; files++;
    if (k % 3 == 0) {   /* the in-game presses file, only when a press was measured */
      snprintf(names[files], sizeof(names[files]), "session-202611%02d-%06d-presses.csv", 1 + k / 10, k);
      list[files] = names[files]; files++;
    }
    if (k % 7 == 0) {   /* a frame trace (Quick menu), and sometimes a second one */
      snprintf(names[files], sizeof(names[files]), "session-202611%02d-%06d-trace.csv", 1 + k / 10, k);
      list[files] = names[files]; files++;
      if (k % 14 == 0) {
        snprintf(names[files], sizeof(names[files]), "session-202611%02d-%06d-trace-2.csv", 1 + k / 10, k);
        list[files] = names[files]; files++;
      }
    }
  }
  snprintf(names[files], sizeof(names[files]), "last_1005.txt"); list[files] = names[files]; files++;
  snprintf(names[files], sizeof(names[files]), "session-notes.txt"); list[files] = names[files]; files++;
  snprintf(names[files], sizeof(names[files]), "session-20261101-000000.log"); list[files] = names[files]; files++;
  snprintf(names[files], sizeof(names[files]), "session-20261101-000000-notes.csv"); list[files] = names[files]; files++;
  snprintf(names[files], sizeof(names[files]), "latency-20261101-000000.txt"); list[files] = names[files]; files++;
  CHECK(stats_session_stamp("session-20261101-000003-presses.csv") != NULL, "a presses file has the stamp of its stream");
  CHECK(stats_session_stamp("session-20261101-000003-trace.csv") != NULL, "a frame trace has the stamp of its stream");
  CHECK(stats_session_stamp("session-20261101-000003-trace-2.csv") != NULL, "so has a second trace of the same stream");
  CHECK(stats_session_stamp("session-20261101-000003-trace-1.csv") == NULL, "a trace numbered 1 is not one of them");
  CHECK(stats_session_stamp("session-20261101-000003-trace-x.csv") == NULL, "nor one with a letter");
  CHECK(stats_session_stamp("session-20261101-000003-tracer.csv") == NULL, "nor another name of the same length");
  int marked = stats_prune_choose(list, files, STATS_KEEP_SESSIONS, del);
  CHECK(STATS_KEEP_SESSIONS == 100, "the last 100 streams are kept");
  CHECK(marked == 14, "105 streams: the files of the 5 oldest are chosen (10 files, 2 presses files, 2 traces)");
  bool oldest_only = true, others_kept = true;
  for (int i = 0; i < files; i++) {
    const char *stamp = stats_session_stamp(list[i]);
    if (del[i] && (!stamp || strcmp(stamp, "20261101-000005") >= 0))
      oldest_only = false;
    if (!stamp && del[i])
      others_kept = false;
  }
  CHECK(oldest_only, "only the 5 oldest streams are chosen");
  CHECK(others_kept, "per-game summaries, delay test results and other files are never chosen");
  CHECK(stats_prune_choose(list, 4, STATS_KEEP_SESSIONS, del) == 0, "fewer than 100 streams: nothing chosen");
  /* Wake-on-LAN (src/wake_logic.h) */
  uint8_t mac[6], magic[WOL_PACKET_SIZE];
  char broadcast[32];
  CHECK(wol_parse_mac("a4:BB:6d:00:1f:09", mac) && mac[0] == 0xA4 && mac[5] == 0x09, "network address read");
  CHECK(!wol_parse_mac("00:00:00:00:00:00", mac), "Sunshine's unknown address is refused");
  CHECK(!wol_parse_mac("a4:bb:6d:00:1f", mac) && !wol_parse_mac("", mac) && !wol_parse_mac(NULL, mac) &&
        !wol_parse_mac("a4:bb:6d:00:1f:09:11", mac), "and so is anything else");
  wol_parse_mac("a4:bb:6d:00:1f:09", mac);
  wol_build_packet(mac, magic);
  CHECK(magic[0] == 0xFF && magic[5] == 0xFF && memcmp(magic + 6, mac, 6) == 0 && memcmp(magic + 96, mac, 6) == 0,
        "wake-up packet: six FF, then the address sixteen times");
  CHECK(wol_broadcast_address("192.168.1.24", broadcast, sizeof(broadcast)) && strcmp(broadcast, "192.168.1.255") == 0,
        "sent to the whole network of the PC");
  CHECK(!wol_broadcast_address("my-pc.example", broadcast, sizeof(broadcast)) &&
        !wol_broadcast_address("192.168.1.300", broadcast, sizeof(broadcast)) &&
        !wol_broadcast_address("", broadcast, sizeof(broadcast)), "not without an address at home");

  /* the connection holds, no picture comes */
  stall_watch w = {0};
  int asks = 0, relaunches = 0;
  unsigned again_at = 0;
  for (unsigned ms = 0; ms <= 60000; ms += 100) {
    stall_step s = stall_look(&w, ms, 100);
    asks += s == STALL_ASK;
    if (s == STALL_RELAUNCH) {
      relaunches++;
      again_at = ms;
    }
  }
  CHECK(relaunches == 1 && again_at == STALL_RELAUNCH_MS, "a minute without a picture: started again once, not twice");
  CHECK(asks == 2, "a whole picture is asked for before, and once after");
  int bad = 0;
  for (unsigned ms = 0; ms < 30000; ms += 100)
    bad += stall_look(&w, 16, 100) != STALL_NOTHING;
  asks = 0;
  for (unsigned ms = 0; ms <= 20000; ms += 100) {
    stall_step s = stall_look(&w, ms, 100);
    asks += s == STALL_ASK;
    bad += s == STALL_RELAUNCH;
  }
  CHECK(bad == 0 && asks == 1, "again after 30 s of pictures: asked for, not started again");
  for (unsigned ms = 0; ms <= STALL_CALM_MS; ms += 100)
    stall_look(&w, 16, 100);
  relaunches = 0;
  for (unsigned ms = 0; ms <= 20000; ms += 100)
    relaunches += stall_look(&w, ms, 100) == STALL_RELAUNCH;
  CHECK(relaunches == 1, "after a minute of pictures it may start again");
  stall_watch q = {0};
  for (int i = 0; i < 1000; i++)
    bad += stall_look(&q, (unsigned)(i % 39) * 100, 100) != STALL_NOTHING;
  CHECK(bad == 0, "gaps under 4 s: nothing");

  test_picture_clock();

  /* the battery */
  battery_watch b = {0};
  int said[101] = {0}, count = 0;
  for (int p = 100; p >= 1; p--)
    for (int k = 0; k < 6; k++) {
      int level = battery_to_say(&b, p, false);
      if (level) {
        said[p] = level;
        count++;
      }
    }
  CHECK(said[15] == 15 && said[5] == 5 && count == 2, "said once at 15 % and once at 5 %");
  CHECK(battery_to_say(&b, 4, true) == 0 && battery_to_say(&b, 4, false) == 5, "unplugged again: said again");
  battery_watch low = {0};
  CHECK(battery_to_say(&low, 3, false) == 5 && battery_to_say(&low, 3, false) == 0, "started under 5 %: one word, not two");
  battery_watch odd = {0};
  CHECK(battery_to_say(&odd, -1, false) == 0 && battery_to_say(&odd, 0, false) == 0, "not known: nothing");

  return TEST_END();
}
