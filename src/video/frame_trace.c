/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Frame trace: see frame_trace.h (threads) and frame_trace_logic.h (records).
 *
 * States: IDLE -> ARMED (asked from the quick menu) -> STARTING (the decode
 * thread fills the ring for the first frame) -> RUNNING -> ENDING (time up, or
 * asked) -> IDLE (the statistics thread wrote the last lines, a second later,
 * once the display has finished with the last frames).
 */
#include "frame_trace.h"
#include "frame_trace_logic.h"
#include "../log.h"

#include <Limelight.h>
#include <psp2/io/fcntl.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { ST_IDLE, ST_ARMED, ST_STARTING, ST_RUNNING, ST_ENDING };

static ft_ring s_ring;                 /* about 48 KB */
static int s_state = ST_IDLE;          /* atomic */
static uint64_t s_end_us;              /* RUNNING: when the trace ends (decode thread) */
static uint64_t s_started_us;          /* RUNNING: when it began */
static int s_fps = 60;
static uint32_t s_refresh_us = 16683;

/* Statistics thread */
static char s_base[600];
static int s_count;                    /* traces of this stream */
static SceUID s_fd = -1;
static char s_path[640];
static int s_ending_polls;
static char s_buf[16384];
static int s_buf_n;

static int state(void) {
  return __atomic_load_n(&s_state, __ATOMIC_ACQUIRE);
}

static bool swap_state(int from, int to) {
  return __atomic_compare_exchange_n(&s_state, &from, to, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

static bool tracing(void) {
  int st = state();
  return st == ST_RUNNING || st == ST_ENDING;
}

void frame_trace_session_start(const char *path_base, int fps, uint32_t refresh_us) {
  snprintf(s_base, sizeof(s_base), "%s", path_base ? path_base : "");
  s_fps = fps > 0 ? fps : 60;
  s_refresh_us = refresh_us ? refresh_us : 16683;
  s_count = 0;
  s_fd = -1;
  s_buf_n = 0;
  s_ending_polls = 0;
  __atomic_store_n(&s_state, ST_IDLE, __ATOMIC_RELEASE);
}

void frame_trace_toggle(void) {
  if (swap_state(ST_IDLE, ST_ARMED)) {
    LOGI("trace", "frame trace asked: it starts with the next frame, for %d s", FT_DURATION_S);
  } else if (swap_state(ST_ARMED, ST_IDLE)) {
    LOGI("trace", "frame trace cancelled before its first frame");
  } else if (swap_state(ST_RUNNING, ST_ENDING)) {
    LOGI("trace", "frame trace ended from the quick menu after %u s",
         (unsigned)((LiGetMicroseconds() - s_started_us) / 1000000u));
  }
}

bool frame_trace_active(void) {
  int st = state();
  return st == ST_ARMED || st == ST_STARTING || st == ST_RUNNING;
}

uint32_t frame_trace_seconds_left(void) {
  if (state() != ST_RUNNING)
    return FT_DURATION_S;
  uint64_t now = LiGetMicroseconds();
  return now >= s_end_us ? 0 : (uint32_t)((s_end_us - now + 999999u) / 1000000u);
}

/* ---- decode thread ---- */

void frame_trace_on_frame(int frame, bool key, uint32_t bytes, uint16_t host_tenth_ms, uint64_t pts_us,
                          uint64_t first_us, uint64_t assembled_us, uint64_t submit_us) {
  int st = state();
  if (st == ST_ARMED && swap_state(ST_ARMED, ST_STARTING)) {
    ft_init(&s_ring, frame, submit_us, pts_us, s_refresh_us);
    s_started_us = submit_us;
    s_end_us = submit_us + (uint64_t)FT_DURATION_S * 1000000u;
    __atomic_store_n(&s_state, ST_RUNNING, __ATOMIC_RELEASE);
    LOGI("trace", "frame trace started at frame %d", frame);
    st = ST_RUNNING;
  }
  if (st != ST_RUNNING)
    return;
  if (submit_us >= s_end_us) {
    if (swap_state(ST_RUNNING, ST_ENDING))
      LOGI("trace", "frame trace: %d s done", FT_DURATION_S);
    return;
  }
  ft_rec *r = ft_claim(&s_ring, frame);
  if (!r)
    return;
  r->bytes = bytes;
  r->host = host_tenth_ms;
  r->pts = pts_us;
  r->first = first_us;
  r->assembled = assembled_us;
  r->submit = submit_us;
  if (key)
    ft_flag(r, FT_KEY);
}

void frame_trace_on_decode(int frame, uint64_t start_us, uint64_t end_us) {
  if (!tracing())
    return;
  ft_rec *r = ft_get(&s_ring, frame);
  if (r) {
    r->dec_start = start_us;
    r->dec_end = end_us;
  }
}

void frame_trace_on_picture(int frame, uint64_t out_us, uint32_t hold, int how) {
  if (tracing())
    ft_picture(&s_ring, frame, out_us, hold, how);
}

void frame_trace_on_hidden(int frame) {
  if (!tracing())
    return;
  ft_rec *r = ft_get(&s_ring, frame);
  if (r)
    ft_flag(r, FT_HIDDEN);
}

void frame_trace_on_replaced(int frame) {
  if (!tracing())
    return;
  ft_rec *r = ft_get(&s_ring, frame);
  if (r)
    ft_flag(r, FT_REPLACED);
}

/* ---- display thread ---- */

void frame_trace_on_pick(int frame, uint64_t t_us) {
  if (!tracing())
    return;
  ft_rec *r = ft_get(&s_ring, frame);
  if (r)
    r->pick = t_us;
}

void frame_trace_on_flip(int frame, uint64_t flip_us, uint64_t visible_us, bool on_vblank) {
  if (tracing())
    ft_flip(&s_ring, frame, flip_us, visible_us, on_vblank);
}

/* ---- statistics thread ---- */

static void buf_flush(void) {
  if (s_fd >= 0 && s_buf_n > 0)
    sceIoWrite(s_fd, s_buf, s_buf_n);
  s_buf_n = 0;
}

static void emit(void *ctx, const char *line, int len) {
  (void)ctx;
  if (s_buf_n + len > (int)sizeof(s_buf))
    buf_flush();
  memcpy(s_buf + s_buf_n, line, len);
  s_buf_n += len;
}

static bool open_file(void) {
  if (s_fd >= 0)
    return true;
  if (!s_base[0] || s_count >= 9)
    return false;
  s_count++;
  if (s_count == 1)
    snprintf(s_path, sizeof(s_path), "%s-trace.csv", s_base);
  else
    snprintf(s_path, sizeof(s_path), "%s-trace-%d.csv", s_base, s_count);
  s_fd = sceIoOpen(s_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (s_fd < 0) {
    LOGW("trace", "cannot open %s (0x%08x)", s_path, (unsigned)s_fd);
    return false;
  }
  s_buf_n = 0;
  emit(NULL, FT_HEADER, (int)strlen(FT_HEADER));
  return true;
}

static void finish(void) {
  ft_write_upto(&s_ring, INT_MAX, emit, NULL);
  buf_flush();
  if (s_fd >= 0) {
    sceIoClose(s_fd);
    s_fd = -1;
    LOGI("trace", "frame trace: %u frames written to %s; %u frame numbers with no record (lost on the network), "
         "%u records reused before they were written", (unsigned)s_ring.written, s_path, (unsigned)s_ring.missing,
         (unsigned)s_ring.overwritten);
  }
  s_ending_polls = 0;
  __atomic_store_n(&s_state, ST_IDLE, __ATOMIC_RELEASE);
}

void frame_trace_poll(void) {
  int st = state();
  if (st != ST_RUNNING && st != ST_ENDING)
    return;
  if (!open_file()) {
    // No file for it: the trace is dropped (the decode thread stops at the next frame).
    if (swap_state(ST_RUNNING, ST_IDLE) || swap_state(ST_ENDING, ST_IDLE))
      LOGW("trace", "frame trace dropped: no file for it");
    return;
  }
  int newest = __atomic_load_n(&s_ring.newest, __ATOMIC_ACQUIRE);
  if (st == ST_RUNNING) {
    ft_write_upto(&s_ring, newest - FT_LAG_S * s_fps, emit, NULL);
    buf_flush();
  } else if (++s_ending_polls >= 2) {
    finish();   /* a second after the end: the display is done with the last frames */
  } else {
    ft_write_upto(&s_ring, newest - FT_LAG_S * s_fps, emit, NULL);
    buf_flush();
  }
}

void frame_trace_session_end(void) {
  int st = state();
  if (st == ST_ARMED || st == ST_STARTING) {
    __atomic_store_n(&s_state, ST_IDLE, __ATOMIC_RELEASE);
    return;
  }
  if (st != ST_RUNNING && st != ST_ENDING)
    return;
  if (open_file())
    finish();
  else
    __atomic_store_n(&s_state, ST_IDLE, __ATOMIC_RELEASE);
}
