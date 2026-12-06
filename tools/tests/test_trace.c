/*
 * The frame trace's records and lines (src/video/frame_trace_logic.h) against
 * a simulated stream: frames that arrive, are decoded, drawn and flipped; two
 * flips on one refresh; frames lost on the network; pictures replaced; a
 * writer that lags a few seconds behind, then one that fell too far behind.
 */
#include "test.h"
#include "frame_trace_logic.h"

#include <stdlib.h>

#define REFRESH 16683u

typedef struct {
  char text[1 << 20];
  int len;
  int lines;
} sink;

static void collect(void *ctx, const char *line, int len) {
  sink *k = ctx;
  if (k->len + len < (int)sizeof(k->text)) {
    memcpy(k->text + k->len, line, len);
    k->len += len;
    k->text[k->len] = 0;
  }
  k->lines++;
}

/* How many times c appears before the end of the line. */
static int count_char(const char *s, char c) {
  int n = 0;
  for (; *s && *s != '\n'; s++)
    n += *s == c;
  return n;
}

/* The line of a frame in the sink, or NULL. */
static const char *line_of(const sink *k, int frame) {
  char head[16];
  snprintf(head, sizeof(head), "%d;", frame);
  const char *p = k->text;
  while (p && *p) {
    if (strncmp(p, head, strlen(head)) == 0)
      return p;
    p = strchr(p, '\n');
    if (p)
      p++;
  }
  return NULL;
}

/* Field i (from 0) of a line, as text. */
static void field(const char *line, int i, char *out, size_t n) {
  const char *p = line;
  for (int k = 0; k < i && p; k++) {
    p = strchr(p, ';');
    if (p)
      p++;
  }
  size_t len = 0;
  while (p && p[len] && p[len] != ';' && p[len] != '\n')
    len++;
  if (len >= n)
    len = n - 1;
  if (p)
    memcpy(out, p, len);
  out[len] = 0;
}

static ft_ring t;
static sink out;

int main(void) {
  TEST_BEGIN("frame trace");

  const uint64_t t0 = 10000000;
  ft_init(&t, 100, t0, 5000000, REFRESH);
  CHECK(ft_get(&t, 100) == NULL, "nothing recorded yet");
  CHECK(count_char(FT_HEADER, ';') == 18, "19 columns");

  /* 400 frames: arrive every 16.7 ms, decoded 3 ms later, picture out at once,
   * drawn and flipped 5 ms later, shown at the next refresh. Frames 150-152
   * never arrive; frame 200 is a key frame; frames 250 and 251 are flipped on
   * the same refresh; frame 300's picture is replaced. */
  bool all_claimed = true;
  for (int f = 100; f < 500; f++) {
    if (f >= 150 && f <= 152)
      continue;
    uint64_t first = t0 - 2000 + (uint64_t)(f - 100) * 16667;
    ft_rec *r = ft_claim(&t, f);
    if (!r) {
      all_claimed = false;
      break;
    }
    r->bytes = 3000;
    r->host = 55;   /* 5.5 ms */
    r->pts = 5000000 + (uint64_t)(f - 100) * 16667;
    r->first = first;
    r->assembled = first + 1500;
    r->submit = first + 1700;
    r->dec_start = first + 1800;
    r->dec_end = first + 4800;
    if (f == 200)
      ft_flag(r, FT_KEY);
    ft_picture(&t, f, first + 4900, 2, f == 260 ? FT_FROM_PULL : FT_FROM_DECODE);
    if (f == 300) {
      ft_flag(r, FT_REPLACED);
      continue;
    }
    r->pick = first + 9000;
    uint64_t flip = first + 14000;
    uint64_t visible = t0 + ((flip - t0) / REFRESH + 1) * REFRESH;
    if (f == 251)
      visible = t.last_visible;   /* lands on the refresh of frame 250 */
    ft_flip(&t, f, flip, visible, true);
  }
  CHECK(all_claimed, "each new frame gets a record");
  CHECK(t.newest == 499, "the newest frame is known");
  CHECK(ft_claim(&t, 450) == NULL, "an older frame number is refused (a stream restart)");
  CHECK(ft_claim(&t, 99) == NULL, "so is a frame from before the trace");

  /* The writer, three seconds behind: frames up to 499 - 180 */
  ft_write_upto(&t, t.newest - FT_LAG_S * 60, collect, &out);
  CHECK(t.next_write == 320, "written up to the frame three seconds back");
  CHECK(out.lines == 217 && t.written == 217 && t.missing == 3,
        "220 frame numbers: 217 lines, 3 with no record (lost)");
  ft_write_upto(&t, 1000000, collect, &out);
  CHECK(t.next_write == 500 && out.lines == 397, "the rest, at the end");
  ft_write_upto(&t, 1000000, collect, &out);
  CHECK(out.lines == 397, "nothing is written twice");

  char v[32];
  const char *l100 = line_of(&out, 100);
  CHECK(l100 != NULL && count_char(l100, ';') == 18, "frame 100: a full line");
  field(l100, 3, v, sizeof(v));
  CHECK(strcmp(v, "5500") == 0, "host time in microseconds");
  field(l100, 4, v, sizeof(v));
  CHECK(strcmp(v, "0") == 0, "capture time counts from the first frame's");
  field(l100, 5, v, sizeof(v));
  CHECK(strcmp(v, "-2000") == 0, "a first packet before the trace began is negative");
  field(l100, 10, v, sizeof(v));
  CHECK(strcmp(v, "2900") == 0, "picture out of the decoder");
  field(l100, 11, v, sizeof(v));
  CHECK(strcmp(v, "2") == 0, "pictures left inside then");
  field(l100, 12, v, sizeof(v));
  CHECK(strcmp(v, "0") == 0, "from the decode call");
  field(l100, 16, v, sizeof(v));
  CHECK(atoi(v) == 16683, "visible at the refresh after the flip");
  field(line_of(&out, 200), 1, v, sizeof(v));
  CHECK(strcmp(v, "1") == 0, "the key frame is marked");
  field(line_of(&out, 260), 12, v, sizeof(v));
  CHECK(strcmp(v, "1") == 0, "a picture from the catch-up is marked");
  field(line_of(&out, 250), 17, v, sizeof(v));
  CHECK(strcmp(v, "1") == 0, "a flip followed by another on the same refresh was never seen");
  field(line_of(&out, 251), 17, v, sizeof(v));
  CHECK(strcmp(v, "0") == 0, "the later one was");
  field(line_of(&out, 249), 17, v, sizeof(v));
  CHECK(strcmp(v, "0") == 0, "flips on their own refresh are seen");
  const char *l300 = line_of(&out, 300);
  field(l300, 13, v, sizeof(v));
  CHECK(strcmp(v, "1") == 0, "a replaced picture is marked");
  field(l300, 14, v, sizeof(v));
  CHECK(v[0] == 0, "and has no display times");
  CHECK(line_of(&out, 151) == NULL, "a lost frame has no line");

  /* Flips that do not wait for the refresh (Show frames at once): two in one
   * refresh are both partly seen */
  ft_init(&t, 1, t0, 0, REFRESH);
  ft_claim(&t, 1);
  ft_claim(&t, 2);
  ft_flip(&t, 1, t0 + 1000, t0 + 1000, false);
  ft_flip(&t, 2, t0 + 5000, t0 + 5000, false);
  CHECK(!(ft_get(&t, 1)->flags & FT_SUPERSEDED), "without the wait for the refresh, no flip is marked never seen");

  /* A writer that fell more than FT_RING frames behind */
  memset(&out, 0, sizeof(out));
  ft_init(&t, 1, t0, 0, REFRESH);
  for (int f = 1; f <= 1000; f++) {
    ft_rec *r = ft_claim(&t, f);
    r->first = t0 + (uint64_t)f * 16667;
  }
  ft_write_upto(&t, 1000, collect, &out);
  CHECK(t.overwritten == 1000 - FT_RING && out.lines == FT_RING,
        "records reused before they were written are counted, the rest written");
  const char *first_line = out.text;
  CHECK(atoi(first_line) == 1000 - FT_RING + 1, "starting from the oldest record still there");

  /* A record with no decoder or display step: empty fields */
  memset(&out, 0, sizeof(out));
  ft_init(&t, 7, t0, 0, REFRESH);
  ft_rec *r = ft_claim(&t, 7);
  r->first = t0 + 100;
  ft_write_upto(&t, 7, collect, &out);
  CHECK(strcmp(out.text, "7;0;0;;;100;;;;;;;;0;;;;0;0\n") == 0, "steps that did not happen are empty");

  return TEST_END();
}
