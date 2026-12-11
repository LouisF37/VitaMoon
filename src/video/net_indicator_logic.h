#ifndef VIDEO_NET_INDICATOR_LOGIC_H
#define VIDEO_NET_INDICATOR_LOGIC_H
/*
 * The connection warning drawn over the stream (General > Connection warning):
 * what to show, free of drawing and of Vita calls so that
 * tools/tests/test_netind.c checks it on a PC. src/video/vita.c draws it.
 *
 * Two causes, the worse one wins:
 *  - poor: moonlight-common-c reports a poor connection (CONN_STATUS_POOR);
 *  - lost: no new picture for more than NI_LOST_US (Sunshine sends frames
 *    even for a still screen, so a silence that long is the network or the PC).
 * A new cause, or a worse one, is said in words for NI_PHRASE_US, then the
 * warning shrinks to a small sign in the corner. Once the cause has ended the
 * sign stays NI_HIDE_AFTER_US, so that a connection going poor and back does
 * not make it come and go; a cause that comes back meanwhile is not said again
 * unless it is worse.
 */
#include <stdbool.h>
#include <stdint.h>

#define NI_LOST_US 500000u
#define NI_PHRASE_US 3000000u
#define NI_HIDE_AFTER_US 3000000u

typedef enum { NI_NONE, NI_POOR, NI_LOST } ni_level;

typedef struct {
  ni_level level;   /* what to show; NI_NONE: nothing */
  bool phrase;      /* in words (else the small sign) */
} ni_view;

typedef struct {
  ni_level shown;
  uint64_t phrase_until;
  uint64_t clear_since;   /* when the cause ended; 0 while it goes on */
} ni_state;

/* last_picture_us: when the last new picture was shown, 0 before the first. */
static inline ni_level ni_cause(bool poor, uint64_t last_picture_us, uint64_t now_us) {
  if (last_picture_us != 0 && now_us > last_picture_us && now_us - last_picture_us > NI_LOST_US)
    return NI_LOST;
  return poor ? NI_POOR : NI_NONE;
}

static inline ni_view ni_update(ni_state *s, ni_level cause, uint64_t now_us) {
  if (cause != NI_NONE) {
    if (s->shown == NI_NONE || cause > s->shown)
      s->phrase_until = now_us + NI_PHRASE_US;   /* new or worse: said in words */
    else if (cause < s->shown)
      s->phrase_until = 0;                       /* better: the sign only */
    s->shown = cause;
    s->clear_since = 0;
  } else if (s->shown != NI_NONE) {
    if (s->clear_since == 0) {
      s->clear_since = now_us;
    } else if (now_us - s->clear_since >= NI_HIDE_AFTER_US) {
      s->shown = NI_NONE;
      s->phrase_until = 0;
      s->clear_since = 0;
    }
  }
  ni_view v;
  v.level = s->shown;
  v.phrase = s->shown != NI_NONE && cause != NI_NONE && now_us < s->phrase_until;
  return v;
}

#endif
