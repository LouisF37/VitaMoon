/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Frame trace (Quick menu > Trace every frame, 1.6.0-beta.4): for five
 * minutes, one line per video frame in session-<date>-trace.csv with the time
 * of each step of its way from the PC to the screen (columns in the session's
 * .txt). Records and lines: frame_trace_logic.h.
 *
 * Threads: the quick menu (input thread) asks a start or an end; the decode
 * thread starts the trace at the next frame and fills the decoder's steps; the
 * display thread fills the display's; the statistics thread writes the
 * finished lines once a second. A trace ends after FT_DURATION_S, when asked,
 * or with the stream.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define FRAME_TRACE_FROM_DECODE 0
#define FRAME_TRACE_FROM_PULL 1
#define FRAME_TRACE_FROM_RETRY 2
#define FRAME_TRACE_FROM_POLL 3   /* Tests (beta) > Two-step decoder: a later read */

/* Statistics thread setup, start of a stream: where the traces of this stream
 * go (path without ".csv": ".../session-<date>"), the stream's frame rate and
 * the screen's refresh period. Forgets a trace of the previous stream. */
void frame_trace_session_start(const char *path_base, int fps, uint32_t refresh_us);

/* End of a stream, once the decode and display threads have stopped: a trace
 * in progress is written to the end. */
void frame_trace_session_end(void);

/* Quick menu (input thread): starts a trace, or ends the one in progress. */
void frame_trace_toggle(void);

/* A trace is asked or in progress; seconds it has left (FT_DURATION_S while it
 * waits for its first frame). */
bool frame_trace_active(void);
uint32_t frame_trace_seconds_left(void);

/* Statistics thread, once a second: writes the finished lines, and closes the
 * file of a trace that ended. */
void frame_trace_poll(void);

/* Decode thread */
void frame_trace_on_frame(int frame, bool key, uint32_t bytes, uint16_t host_tenth_ms, uint64_t pts_us,
                          uint64_t first_us, uint64_t assembled_us, uint64_t submit_us);
void frame_trace_on_decode(int frame, uint64_t start_us, uint64_t end_us);
void frame_trace_on_picture(int frame, uint64_t out_us, uint32_t hold, int how);
void frame_trace_on_hidden(int frame);

/* Decode or display thread: a picture of `frame` was dropped for a newer one. */
void frame_trace_on_replaced(int frame);

/* Display thread (the decode thread in the Direct display) */
void frame_trace_on_pick(int frame, uint64_t t_us);
/* on_vblank: false with Tests (beta) > Show frames at once, where two flips in
 * one refresh are both partly seen (none is marked superseded). */
void frame_trace_on_flip(int frame, uint64_t flip_us, uint64_t visible_us, bool on_vblank);
