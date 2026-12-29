/*
 * Direct display: which of the decoder's pictures the screen may still be
 * reading. A picture given to the screen shows from the next refresh on, and
 * until the refresh after another one was given: the decoder must not write in
 * it meanwhile, or the picture tears. No Vita code: tools/tests/test_scan_out.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SCAN_LEAVING 4

typedef struct {
  int shown;                     /* on the screen, or about to be; -1: one of vita2d's buffers */
  int count;
  struct { int slot; uint16_t at; uint8_t refreshes; } leaving[SCAN_LEAVING];
} scan_out;

static inline void scan_reset(scan_out *s) {
  *s = (scan_out){.shown = -1};
}

static inline void scan_leave(scan_out *s, uint16_t refresh, uint8_t refreshes) {
  if (s->shown < 0 || s->count == SCAN_LEAVING)
    return;
  s->leaving[s->count].slot = s->shown;
  s->leaving[s->count].at = refresh;
  s->leaving[s->count++].refreshes = refreshes;
  s->shown = -1;
}

/* A picture was given to the screen. refresh: the count of refreshes, read after
 * that: read before, a refresh in between would let the old picture go while the
 * screen still reads it. */
static inline void scan_show(scan_out *s, int slot, uint16_t refresh) {
  if (s->shown == slot)
    return;
  scan_leave(s, refresh, 1);
  s->shown = slot;
}

/* A picture was drawn by the graphics chip instead: vita2d gives it to the screen
 * from a thread of its own, one refresh later at worst. */
static inline void scan_drawn(scan_out *s, uint16_t refresh) {
  scan_leave(s, refresh, 2);
}

/* A picture the screen no longer reads, -1 when there is none: called until then. */
static inline int scan_gone(scan_out *s, uint16_t refresh) {
  for (int i = 0; i < s->count; i++) {
    if ((uint16_t)(refresh - s->leaving[i].at) < s->leaving[i].refreshes)
      continue;
    int slot = s->leaving[i].slot;
    s->leaving[i] = s->leaving[--s->count];
    return slot;
  }
  return -1;
}
