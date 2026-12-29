/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Per-second streaming statistics.
 *
 * Hot-path hooks only touch lock-free counters. A low-priority thread snapshots
 * them once per second, appends one CSV line to <key_dir>/stats/session-*.csv
 * and refreshes the on-screen overlay text, so measuring never blocks the
 * video, audio or input paths.
 */
#pragma once

#include "../option_test_logic.h"
#include <stdbool.h>
#include <stdint.h>

#define STREAM_STATS_HOLD_UNKNOWN 0xFFFFFFFFu

/* refresh_us: the Vita screen's refresh period (to tell flips that land on
 * the same refresh). */
void stream_stats_session_start(int width, int height, int fps, uint32_t refresh_us);
void stream_stats_session_end(void);
void stream_stats_on_pause(void);   /* writes the summaries now, in case VitaMoon is closed while paused */

/* Video thread. pts_us: the PC's capture time of the frame (decode unit). */
void stream_stats_on_frame(int frame_number, int frame_type, int length,
                           uint64_t receive_us, uint64_t enqueue_us,
                           uint16_t host_latency_tenth_ms, uint64_t submit_us, uint64_t pts_us);
void stream_stats_on_decode(uint32_t decode_us, int result, bool has_output, uint32_t hold_frames);
/* flip_us: when the buffer flip was queued; visible_us: when the frame becomes
 * visible (the vertical blank after the flip). on_vblank: false when the flip
 * does not wait for the vertical blank (Tests (beta) > Show frames at once),
 * where two flips in one refresh are both partly seen. */
void stream_stats_on_present(uint32_t render_us, uint32_t swap_us, uint64_t receive_us, uint64_t flip_us,
                             uint64_t visible_us, bool on_vblank);
void stream_stats_on_decoder_pull(bool got_picture);  /* decoder catch-up attempt */
void stream_stats_on_late_arrival(void);             /* a frame arrived 35 ms or more late (adaptive_logic.h) */
/* First-packet time of a frame recently seen by stream_stats_on_frame (0 if unknown). Receive thread only. */
uint64_t stream_stats_receive_time(int frame_number);
/* Display thread (LOW_LATENCY / SMOOTH modes) */
void stream_stats_on_frame_replaced(void);           /* decoded but never shown */
void stream_stats_on_display_idle(void);             /* SMOOTH: a refresh with no new frame */
void stream_stats_on_display_queue(uint32_t ready);  /* frames waiting when the display picked one */
void stream_stats_on_display_late(void);             /* SMOOTH: a flip missed its vertical blank */
void stream_stats_on_latch_budget(uint32_t budget_us); /* SMOOTH: time kept for drawing */
void stream_stats_on_late_hidden(void);                /* Tests (beta): decoded, not shown (late) */

/* Connection callbacks */
void stream_stats_on_conn_status(bool poor);

/* Input thread: gap since the previous controller read (each read while
 * streaming), and time from the read to the hand-off to moonlight-common-c
 * (each controller state sent). The hand-off to the network is measured by
 * moonlight-common-c's LiVitaInputSent hook (stream_stats.c). */
void stream_stats_on_input_read(uint32_t gap_us);
void stream_stats_on_input_sent(uint32_t read_to_send_us);

/* Quick menu > Mark this moment: t_us is when the quick menu was opened. */
void stream_stats_mark(uint64_t t_us);

/* Audio thread */
void stream_stats_on_audio_packet(bool ok);
void stream_stats_on_audio_output(uint32_t block_us);
void stream_stats_on_audio_fill(uint32_t buffered_us, uint32_t target_us);  /* low-latency mode */
void stream_stats_on_audio_underrun(void);
void stream_stats_on_audio_skip(uint32_t dropped_us);
void stream_stats_on_audio_arrival(uint32_t since_previous_us);  /* time since the previous packet */

/* How good the current stream has been so far (sessions_logic.h). */
#include "../sessions_logic.h"
session_rating stream_stats_rating(void);
/* Seconds since the current stream started (0 when none). */
uint32_t stream_stats_elapsed_s(void);

/* The last session of a game, as versions 1.1 to 1.7 kept it. */
typedef struct {
  int shown_fps_x10;     /* average frames shown per second, x10 */
  int r2p_ms_x10;        /* average first packet -> screen, ms x10 */
  unsigned lost;         /* frames lost on the network during the session */
  unsigned seconds;      /* session length */
  char when[20];         /* "YYYY-MM-DD HH:MM" */
} stream_last_session;

/* The game being streamed and its PC: the session goes to the list of the
 * sessions (src/sessions.h) when the stream ends or is paused. */
void stream_stats_set_app(int app_id, const char *name, const char *pc, int kbps);
void stream_stats_on_resume(void);
/* From the press on the game to its first picture, ms: the whole, then its
 * parts. For the session, and for <data>/stats/starts.csv: one line a stream,
 * to see whether some starts of the PC give a longer delay than others. */
typedef struct {
  unsigned all, found, started, running, picture;
  bool told_before;      /* the PC had just answered: not asked again */
  bool resumed;          /* the game was already open on the PC */
  bool away;
} start_times;
void stream_stats_set_start(const start_times *t);
/* Since the start of the stream, once a second; false when none runs. */
bool stream_stats_totals(stream_totals *out);
bool stream_stats_read_last(int app_id, stream_last_session *out);

/* Draws the figures of the last second, in the top right corner: one line, or
 * four with `full`. Between vita2d_start/end_drawing. */
void stream_stats_draw_overlay(bool full);
