/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Frame trace (Quick menu > Trace every frame, 1.6.0-beta.4): the records and
 * the lines of the file, free of Vita calls so that tools/tests/test_trace.c
 * checks them on a PC. frame_trace.c connects them to the stream's threads.
 *
 * One record per video frame, kept in a ring of FT_RING frames indexed by the
 * frame number: the decode thread claims a record when the frame reaches
 * VitaMoon and fills the decoder's times, the display thread fills the
 * display's. The statistics thread writes each record a few seconds later
 * (FT_LAG_S), when the frame is long finished, so that the file grows a few
 * kilobytes a second instead of being written at once at the end.
 *
 * A record is written once, and only by the thread that owns its field; the
 * flags are set with atomic ORs since two threads set some of them. A frame
 * number with no record (lost on the network, or a record overwritten because
 * the writer fell more than FT_RING frames behind) is counted, not written.
 */
#ifndef VIDEO_FRAME_TRACE_LOGIC_H
#define VIDEO_FRAME_TRACE_LOGIC_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FT_RING 512            /* frames kept (8.5 s at 60 fps); a power of two */
#define FT_LAG_S 3             /* a frame is written this long after it arrived */
#define FT_DURATION_S 300      /* length of a trace */

/* Which decoder call gave a frame's picture (the column "how"). */
enum { FT_FROM_DECODE = 0, FT_FROM_PULL = 1, FT_FROM_RETRY = 2 };

/* Flags of a record. */
enum {
  FT_KEY = 1,          /* a key frame */
  FT_OUT = 2,          /* its picture left the decoder (out_us, hold, how are set) */
  FT_REPLACED = 4,     /* that picture was never drawn: a newer one took its place */
  FT_SUPERSEDED = 8,   /* drawn and flipped, but a later flip landed on the same refresh */
  FT_HIDDEN = 16,      /* Tests (beta) > Skip late frames: not shown, over 100 ms late */
};

typedef struct {
  int frame;           /* -1: empty */
  uint32_t bytes;
  uint16_t host;       /* capture + encode on the PC, 0.1 ms (0: not reported) */
  uint8_t hold;        /* pictures left inside the decoder when this one came out */
  uint8_t how;         /* FT_FROM_* */
  uint8_t flags;       /* FT_*, set with atomic ORs */
  uint64_t pts;        /* the PC's capture time (its clock) */
  /* Vita times (LiGetMicroseconds), 0 = none */
  uint64_t first;      /* first packet received */
  uint64_t assembled;  /* whole frame, queued for the decoder */
  uint64_t submit;     /* handed to VitaMoon by the decode thread */
  uint64_t dec_start, dec_end;   /* the decoder call that took this frame in */
  uint64_t out;        /* its picture left the decoder */
  uint64_t pick;       /* the display took it */
  uint64_t flip;       /* the buffer flip was queued */
  uint64_t visible;    /* the refresh at which that flip shows */
} ft_rec;

typedef struct {
  ft_rec r[FT_RING];
  int base;                 /* first frame of the trace */
  int newest;               /* newest frame claimed (decode thread; atomic) */
  int next_write;           /* next frame number to write (writer) */
  uint64_t t0;              /* Vita times in the file count from this */
  uint64_t pts0;            /* capture times in the file count from this */
  uint32_t half_refresh_us; /* two flips closer than this land on the same refresh */
  int last_flip;            /* display thread: frame of the previous flip, -1 */
  uint64_t last_visible;
  uint32_t written, missing, overwritten;
} ft_ring;

/* Decode thread, first frame of a trace: everything empty. */
static inline void ft_init(ft_ring *t, int base, uint64_t t0, uint64_t pts0, uint32_t refresh_us) {
  memset(t, 0, sizeof(*t));
  for (int i = 0; i < FT_RING; i++)
    t->r[i].frame = -1;
  t->base = base;
  t->newest = base - 1;
  t->next_write = base;
  t->t0 = t0;
  t->pts0 = pts0;
  t->half_refresh_us = (refresh_us ? refresh_us : 16683) / 2;
  t->last_flip = -1;
}

/* Decode thread: the record of a frame that just arrived, emptied. NULL for a
 * frame older than the trace or than the newest one (a stream restart). */
static inline ft_rec *ft_claim(ft_ring *t, int frame) {
  if (frame < t->base || frame <= __atomic_load_n(&t->newest, __ATOMIC_RELAXED))
    return NULL;
  ft_rec *r = &t->r[(unsigned)frame & (FT_RING - 1)];
  memset(r, 0, sizeof(*r));
  r->frame = frame;
  __atomic_store_n(&t->newest, frame, __ATOMIC_RELEASE);
  return r;
}

/* Any thread: the record of a frame still in the ring, or NULL. */
static inline ft_rec *ft_get(ft_ring *t, int frame) {
  if (frame < t->base)
    return NULL;
  ft_rec *r = &t->r[(unsigned)frame & (FT_RING - 1)];
  return r->frame == frame ? r : NULL;
}

static inline void ft_flag(ft_rec *r, uint8_t flag) {
  __atomic_fetch_or(&r->flags, flag, __ATOMIC_RELAXED);
}

/* Decode thread: a picture of `frame` left the decoder. */
static inline void ft_picture(ft_ring *t, int frame, uint64_t out_us, uint32_t hold, int how) {
  ft_rec *r = ft_get(t, frame);
  if (!r)
    return;
  r->out = out_us;
  r->hold = hold > 255 ? 255 : (uint8_t)hold;
  r->how = (uint8_t)how;
  ft_flag(r, FT_OUT);
}

/* Display thread: `frame` was flipped at flip_us and shows at visible_us. A
 * previous flip that shows at the same refresh was never seen, unless flips
 * do not wait for the refresh (on_vblank false): then both were partly seen. */
static inline void ft_flip(ft_ring *t, int frame, uint64_t flip_us, uint64_t visible_us, bool on_vblank) {
  if (on_vblank && t->last_flip >= 0) {
    uint64_t d = visible_us > t->last_visible ? visible_us - t->last_visible : t->last_visible - visible_us;
    if (d < t->half_refresh_us) {
      ft_rec *prev = ft_get(t, t->last_flip);
      if (prev)
        ft_flag(prev, FT_SUPERSEDED);
    }
  }
  t->last_flip = frame;
  t->last_visible = visible_us;
  ft_rec *r = ft_get(t, frame);
  if (!r)
    return;
  r->flip = flip_us;
  r->visible = visible_us;
}

#define FT_HEADER "frame;key;bytes;host_us;pc_capture_us;first_us;assembled_us;submit_us;dec_start_us;dec_end_us;" \
                  "picture_us;hold;how;replaced;pick_us;flip_us;visible_us;superseded;hidden\n"

/* A Vita time as written: microseconds since t0, empty when not set. */
static inline int ft_time(char *out, size_t n, uint64_t t, uint64_t t0) {
  if (t == 0)
    return snprintf(out, n, ";");
  return snprintf(out, n, "%lld;", (long long)((int64_t)t - (int64_t)t0));
}

/* One line of the file. Returns its length (0 if it did not fit). */
static inline int ft_format(const ft_ring *t, const ft_rec *r, char *line, size_t n) {
  uint8_t flags = __atomic_load_n(&r->flags, __ATOMIC_RELAXED);
  bool out = flags & FT_OUT;
  int len = snprintf(line, n, "%d;%d;%u;", r->frame, (flags & FT_KEY) ? 1 : 0, (unsigned)r->bytes);
  if (len <= 0 || (size_t)len >= n)
    return 0;
  len += r->host ? snprintf(line + len, n - len, "%u;", (unsigned)r->host * 100u) : snprintf(line + len, n - len, ";");
  len += r->pts ? snprintf(line + len, n - len, "%lld;", (long long)((int64_t)r->pts - (int64_t)t->pts0))
                : snprintf(line + len, n - len, ";");
  const uint64_t before[] = {r->first, r->assembled, r->submit, r->dec_start, r->dec_end, out ? r->out : 0};
  for (int i = 0; i < 6 && (size_t)len < n; i++)
    len += ft_time(line + len, n - len, before[i], t->t0);
  if ((size_t)len < n) {
    if (out)
      len += snprintf(line + len, n - len, "%u;%u;", (unsigned)r->hold, (unsigned)r->how);
    else
      len += snprintf(line + len, n - len, ";;");
  }
  if ((size_t)len < n)
    len += snprintf(line + len, n - len, "%d;", (flags & FT_REPLACED) ? 1 : 0);
  const uint64_t after[] = {r->pick, r->flip, r->visible};
  for (int i = 0; i < 3 && (size_t)len < n; i++)
    len += ft_time(line + len, n - len, after[i], t->t0);
  if ((size_t)len < n)
    len += snprintf(line + len, n - len, "%d;%d\n", (flags & FT_SUPERSEDED) ? 1 : 0, (flags & FT_HIDDEN) ? 1 : 0);
  return (size_t)len < n ? len : 0;
}

/* Writer: hands every frame up to `upto` (included) not written yet to emit(),
 * one line each, oldest first. Frame numbers with no record are counted. */
typedef void (*ft_emit_fn)(void *ctx, const char *line, int len);
static inline void ft_write_upto(ft_ring *t, int upto, ft_emit_fn emit, void *ctx) {
  int newest = __atomic_load_n(&t->newest, __ATOMIC_ACQUIRE);
  if (upto > newest)
    upto = newest;
  if (newest - t->next_write >= FT_RING) {
    /* the writer fell behind: those records were reused */
    int first_kept = newest - FT_RING + 1;
    t->overwritten += (uint32_t)(first_kept - t->next_write);
    t->next_write = first_kept;
  }
  char line[320];
  for (; t->next_write <= upto; t->next_write++) {
    const ft_rec *r = ft_get(t, t->next_write);
    if (!r) {
      t->missing++;
      continue;
    }
    int len = ft_format(t, r, line, sizeof(line));
    if (len > 0) {
      emit(ctx, line, len);
      t->written++;
    }
  }
}

#endif
