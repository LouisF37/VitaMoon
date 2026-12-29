/* Direct display: the decoder never writes in what the screen reads
 * (src/video/scan_out.h). The screen, the chip's queue, the decoder and the
 * display thread are played on one clock, with the rules of src/video/vita.c. */
#include "test.h"
#include "scan_out.h"

#include <stdlib.h>
#include <string.h>

#define SLOTS 4
#define REFRESH 16683
enum { FREE, DECODING, READY, DRAWING, ON_SCREEN };

typedef struct {
  int state[SLOTS], seq[SLOTS];
  scan_out scan;
  uint16_t count;          /* refreshes */
  int on_screen;           /* what the screen reads: a slot, or -1: a buffer of vita2d */
  int next;                /* given for the next refresh, -2: nothing new */
  int chip_flip_in;        /* a flip of vita2d on its way, in microseconds; -1: none */
  int torn, waits, shown, dropped, starved;
} world;

static int uniform(int a, int b) { return a + rand() % (b - a + 1); }

static void free_gone(world *w) {
  int s;
  while ((s = scan_gone(&w->scan, w->count)) >= 0)
    w->state[s] = FREE;
}

/* early: the count is read before the picture is given, the fault to avoid. */
static world play(int seconds, int jitter, int chip_percent, bool early, unsigned seed) {
  world w;
  memset(&w, 0, sizeof(w));
  srand(seed);
  scan_reset(&w.scan);
  w.on_screen = -1;
  w.next = -2;
  w.chip_flip_in = -1;
  int decoding = -1, decode_left = 0, arrive_in = 5000, queue = 0, seq = 0, latch_in = -1, give_in = -1, give = -1;
  uint16_t count_before = 0;
  bool chip = false;
  int blank_in = REFRESH;
  const int step = 50;
  for (long t = 0; t < seconds * 1000000L; t += step) {
    /* the screen */
    if ((blank_in -= step) <= 0) {
      blank_in += REFRESH;
      w.count++;
      if (w.next != -2) {
        w.on_screen = w.next;
        w.next = -2;
      }
      chip = rand() % 100 < chip_percent;
      latch_in = REFRESH - (chip ? 7000 : 2000) + uniform(-200, chip ? 200 : 1900);   /* now and then after the refresh */
    }
    if (w.chip_flip_in >= 0 && (w.chip_flip_in -= step) < 0)
      w.next = -1;
    /* the display thread */
    if (latch_in >= 0 && (latch_in -= step) < 0 && give < 0) {
      free_gone(&w);
      for (int i = 0; i < SLOTS; i++)
        if (w.state[i] == READY && (give < 0 || w.seq[i] < w.seq[give]))
          give = i;
      if (give >= 0) {
        w.state[give] = DRAWING;
        give_in = chip ? uniform(3000, 9000) : uniform(0, 300);
        count_before = w.count;
      }
    }
    if (give >= 0 && (give_in -= step) < 0) {
      w.shown++;
      if (chip) {
        w.chip_flip_in = uniform(0, 3000);   /* vita2d's own thread */
        scan_drawn(&w.scan, early ? count_before : w.count);
        w.state[give] = FREE;
      } else {
        w.chip_flip_in = -1;                 /* sceGxmDisplayQueueFinish() before the first one */
        w.next = give;
        w.state[give] = ON_SCREEN;
        scan_show(&w.scan, give, early ? count_before : w.count);
      }
      give = -1;
    }
    /* the pictures come, are decoded, wait */
    if ((arrive_in -= step) <= 0) {
      arrive_in += REFRESH + uniform(-jitter, jitter);
      queue++;
    }
    if (decoding < 0 && queue > 0) {
      free_gone(&w);
      int pick = -1, oldest = -1;
      for (int i = 0; i < SLOTS; i++) {
        if (w.state[i] == FREE && pick < 0)
          pick = i;
        if (w.state[i] == READY && (oldest < 0 || w.seq[i] < w.seq[oldest]))
          oldest = i;
      }
      if (pick < 0 && oldest >= 0) {
        pick = oldest;
        w.dropped++;
      }
      if (pick < 0) {
        w.waits++;
      } else {
        decoding = pick;
        w.state[pick] = DECODING;
        decode_left = uniform(8000, 13000);
        queue--;
      }
    }
    if (decoding >= 0) {
      if (w.on_screen == decoding || w.next == decoding)
        w.torn++;
      if ((decode_left -= step) <= 0) {
        w.state[decoding] = READY;
        w.seq[decoding] = ++seq;
        decoding = -1;
      }
    }
    w.starved = queue > w.starved ? queue : w.starved;
  }
  return w;
}

int main(void) {
  TEST_BEGIN("direct display: what the screen reads");
  int torn = 0, shown = 0, waits = 0, starved = 0;
  for (unsigned s = 1; s <= 12; s++) {
    world w = play(300, (int)(s % 4) * 4000, 0, false, s);
    torn += w.torn; shown += w.shown; waits += w.waits; starved = w.starved > starved ? w.starved : starved;
  }
  printf("    an hour, %d pictures shown, %d steps written on screen, %d steps waited for a buffer, %d pictures waiting at most\n",
         shown, torn, waits, starved);
  CHECK(torn == 0 && shown > 200000, "an hour of it, up to 12 ms of jitter: never");
  torn = shown = 0;
  for (unsigned s = 1; s <= 12; s++) {
    world w = play(300, 8000, 5 + (int)s * 7, false, 100 + s);
    torn += w.torn;
    shown += w.shown;
  }
  CHECK(torn == 0 && shown > 150000, "pictures drawn by the chip in between, 12 to 89 %: never");
  torn = 0;
  for (unsigned s = 1; s <= 12; s++)
    torn += play(300, 8000, 20, true, s).torn;
  printf("    with the count read before: %d steps written on screen\n", torn);
  CHECK(torn > 0, "the fault it avoids is one that this test sees");

  scan_out s;
  scan_reset(&s);
  THAT(scan_gone(&s, 5) == -1);
  scan_show(&s, 2, 65535);
  THAT(scan_gone(&s, 0) == -1);
  scan_show(&s, 1, 65535);
  THAT(scan_gone(&s, 65535) == -1 && scan_gone(&s, 0) == 2 && scan_gone(&s, 0) == -1);   /* the count wraps */
  scan_show(&s, 1, 3);
  THAT(s.shown == 1 && s.count == 0);
  scan_drawn(&s, 10);
  THAT(s.shown == -1 && scan_gone(&s, 11) == -1 && scan_gone(&s, 12) == 1);
  scan_drawn(&s, 12);
  THAT(s.count == 0);
  return TEST_END();
}
