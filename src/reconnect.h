#ifndef RECONNECT_H
#define RECONNECT_H

/* Automatic reconnection after a lost stream (Wi-Fi drop, Vita put to sleep):
 * the decisions, kept free of Vita calls so that they are tested on a PC
 * (tools/tests/test_misc.c). The screen and the retries are in
 * src/gui/play.c. */

#include <stdbool.h>
#include <Limelight.h>

/* How long the Wi-Fi and the PC are waited for before giving up, and the time
 * between two tries. */
#define RECONNECT_GIVE_UP_MS 60000
#define RECONNECT_RETRY_MS 3000

/* A stream lost again sooner than this after it started counts as a failed
 * reconnection; after RECONNECT_MAX_QUICK_LOSSES of them in a row, VitaMoon stops
 * reconnecting (the link is not good enough to hold a stream). */
#define RECONNECT_QUICK_LOSS_MS 20000
#define RECONNECT_MAX_QUICK_LOSSES 3

/* True when a stream that ended with this moonlight-common-c error was lost on
 * the way (network, sleep), false when the PC or the user ended it, or when the
 * PC reported a problem that a new stream would meet again. */
static inline bool reconnect_after_error(int error_code) {
  switch (error_code) {
    case ML_ERROR_GRACEFUL_TERMINATION:          /* ended by the PC or by the user */
    case ML_ERROR_UNEXPECTED_EARLY_TERMINATION:  /* capture error on the PC */
    case ML_ERROR_PROTECTED_CONTENT:             /* DRM content on the PC */
    case ML_ERROR_FRAME_CONVERSION:              /* the PC cannot convert the picture */
      return false;
    default:                                     /* timeouts, socket errors */
      return true;
  }
}

/* Called when a stream has been lost after running stream_ms milliseconds:
 * counts the streams lost soon after they started (in *quick_losses) and
 * returns false once reconnecting should stop. */
static inline bool reconnect_should_retry(int *quick_losses, unsigned stream_ms) {
  if (stream_ms < RECONNECT_QUICK_LOSS_MS)
    (*quick_losses)++;
  else
    *quick_losses = 0;
  return *quick_losses < RECONNECT_MAX_QUICK_LOSSES;
}

/* The connection holds but no picture comes any more (seen when a key frame got
 * lost, or when the PC's capture stopped): a whole picture is asked for after
 * STALL_ASK_MS, then the connection is started again, once, after
 * STALL_RELAUNCH_MS; GreenVita waits 4 and 8 s. Not again before the pictures
 * have come for STALL_CALM_MS: a PC that sends nothing would otherwise make it
 * go round in circles. */
#define STALL_ASK_MS 4000
#define STALL_RELAUNCH_MS 10000
#define STALL_CALM_MS 60000

typedef struct {
  bool asked, relaunched;
  unsigned calm_ms;      /* pictures have come for this long */
} stall_watch;

typedef enum { STALL_NOTHING, STALL_ASK, STALL_RELAUNCH } stall_step;

/* silent_ms: since the last picture (0: none yet, or paused); step_ms: since
 * the last call. */
static inline stall_step stall_look(stall_watch *w, unsigned silent_ms, unsigned step_ms) {
  if (silent_ms < 1000) {
    w->asked = false;
    if (w->calm_ms < STALL_CALM_MS)
      w->calm_ms += step_ms;
    if (w->calm_ms >= STALL_CALM_MS)
      w->relaunched = false;
    return STALL_NOTHING;
  }
  w->calm_ms = 0;
  if (silent_ms >= STALL_RELAUNCH_MS && !w->relaunched) {
    w->relaunched = true;
    w->asked = false;
    return STALL_RELAUNCH;
  }
  if (silent_ms >= STALL_ASK_MS && !w->asked) {
    w->asked = true;
    return STALL_ASK;
  }
  return STALL_NOTHING;
}

#endif // RECONNECT_H
