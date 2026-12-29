/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Per-second streaming statistics; see stream_stats.h.
 */
#include "stream_stats.h"
#include "../sessions.h"
#include "stats_prune.h"
#include "histogram.h"
#include "../app_info.h"
#include "../config.h"
#include "../debug.h"
#include "../log.h"
#include "../gui/guilib.h"
#include "../gui/theme.h"
#include "../power/vita.h"
#include "../thread_policy.h"

#include <Limelight.h>

#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <vita2d.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../i18n.h"
#include "latency_test.h"
#include "press_meter.h"
#include "thread_stats.h"
#include "frame_trace.h"

#ifndef BUILD_ID
#define BUILD_ID "unknown"
#endif

#define OVERLAY_LINES 4      /* the first one alone, or all of them (Settings, Statistics on screen) */
#define OVERLAY_LINE_LEN 96
#define RX_RING 64
#define STALL_MIN_US 100000   /* no frame for this long: a stall, logged */
#define WIFI_DBM_UNKNOWN -999

/* ---- lock-free accumulators (one writer thread, reset by the stats thread) ---- */

typedef struct {
  uint32_t sum;
  uint32_t max;
  uint32_t n;
} acc_t;

typedef struct {
  uint32_t avg;
  uint32_t avg_x100;
  uint32_t max;
  uint32_t n;
} acc_snap_t;

static inline void cnt_add(uint32_t *c, uint32_t v) {
  __atomic_fetch_add(c, v, __ATOMIC_RELAXED);
}

static inline uint32_t cnt_take(uint32_t *c) {
  return __atomic_exchange_n(c, 0, __ATOMIC_RELAXED);
}

static void acc_add(acc_t *a, uint32_t v) {
  __atomic_fetch_add(&a->sum, v, __ATOMIC_RELAXED);
  __atomic_fetch_add(&a->n, 1, __ATOMIC_RELAXED);
  uint32_t cur = __atomic_load_n(&a->max, __ATOMIC_RELAXED);
  while (v > cur &&
         !__atomic_compare_exchange_n(&a->max, &cur, v, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
  }
}

/* Smallest value of the second; UINT32_MAX when none (min_take gives 0 then). */
static void min_add(uint32_t *m, uint32_t v) {
  uint32_t cur = __atomic_load_n(m, __ATOMIC_RELAXED);
  while (v < cur && !__atomic_compare_exchange_n(m, &cur, v, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
  }
}

static uint32_t min_take(uint32_t *m) {
  uint32_t v = __atomic_exchange_n(m, UINT32_MAX, __ATOMIC_RELAXED);
  return v == UINT32_MAX ? 0 : v;
}

static acc_snap_t acc_take(acc_t *a) {
  acc_snap_t s;
  uint32_t sum = __atomic_exchange_n(&a->sum, 0, __ATOMIC_RELAXED);
  s.n = __atomic_exchange_n(&a->n, 0, __ATOMIC_RELAXED);
  s.max = __atomic_exchange_n(&a->max, 0, __ATOMIC_RELAXED);
  s.avg = s.n ? sum / s.n : 0;
  s.avg_x100 = s.n ? (uint32_t)(((uint64_t)sum * 100) / s.n) : 0;
  return s;
}

/* ---- whole-session distributions (histogram.h), for the summary ---- */
static hist_t h_r2p = {.step_us = 500};        /* first packet -> visible: 0-256 ms */
static hist_t h_interval = {.step_us = 250};   /* between two shown frames: 0-128 ms */
static hist_t h_decode = {.step_us = 50};      /* hardware decode: 0-25.6 ms */
static hist_t h_input = {.step_us = 100};      /* between two controller reads: 0-51.2 ms (1.7.0-rc.1) */
static uint64_t last_visible_us;               /* display thread */
static uint32_t interval_over;                 /* intervals over 1.5 frame times */
/* In-game presses (press_meter.h): press -> first packet, press -> visible.
 * Unambiguous samples in order only. Statistics thread. */
static hist_t h_press_first = {.step_us = 1000};   /* 0-512 ms */
static hist_t h_press_shown = {.step_us = 1000};
static hist_t h_press_react = {.step_us = 1000};   /* the PC's reaction (press_sample_pc_react_us), negatives as 0 */
/* Flip queued -> the refresh it shows at (display thread). */
static hist_t h_slack = {.step_us = 100};          /* 0-51.2 ms */
static uint64_t last_flip_visible_us;              /* display thread: refresh of the previous flip */
static uint32_t s_half_refresh_us = 8341;
/* Stalls (decode thread writes, statistics thread reads at the end) */
static uint32_t sess_stalls, sess_stall_ms, sess_stall_lost, sess_stall_max_ms;

/* First packet -> visible of the current second, 1 ms buckets (the last holds
 * 256 ms and more), for the per-second median and 95th percentile. */
#define R2P_SEC_BUCKETS 256
static uint32_t r2p_sec[R2P_SEC_BUCKETS + 1];
/* Flip -> visible of the current second, 0.25 ms buckets (the last holds 25 ms
 * and more), for its 10th percentile and median. */
#define SLACK_SEC_BUCKETS 100
#define SLACK_SEC_STEP_US 250
static uint32_t slack_sec[SLACK_SEC_BUCKETS + 1];

static struct {
  uint32_t recv;       /* decode units handed to the renderer */
  uint32_t lost;       /* gaps in frame numbers (never reached the renderer) */
  uint32_t ooo;        /* frame number went backwards (reset / reorder) */
  uint32_t idr;
  uint32_t bytes;
  uint32_t dec_err;    /* sceAvcdecDecode < 0 */
  uint32_t dec_noout;  /* decode accepted, no picture out (held by decoder) */
  uint32_t dropped;    /* always 0 since 2.0: kept so that the columns do not move */
  uint32_t shown;      /* presented (swap) */
  uint32_t poor;       /* "poor connection" notifications */
  uint32_t aud_pkts;
  uint32_t aud_err;
  acc_t rx_us;         /* enqueue - first packet: time to receive the whole frame */
  acc_t queue_us;      /* submit - enqueue */
  acc_t host_us;       /* host capture+encode latency reported by the host */
  acc_t dec_us;        /* sceAvcdecDecode call */
  acc_t hold;          /* decoder retention, in frames */
  acc_t render_us;     /* draw + wait_rendering_done */
  acc_t swap_us;       /* vita2d_swap_buffers */
  acc_t r2p_us;        /* first packet of the shown frame -> visible on screen */
  acc_t aud_out_us;    /* sceAudioOutOutput blocking time */
  acc_t aud_buf_us;    /* audio buffered before output (low-latency mode) */
  uint32_t aud_underrun;
  uint32_t aud_skip_us;
  uint32_t replaced;     /* decoded frames never shown (display modes) */
  uint32_t idle;         /* SMOOTH: refreshes without a new frame */
  acc_t queue_depth;     /* frames waiting when the display picked one */
  uint32_t late;         /* SMOOTH: flips that missed their vertical blank */
  acc_t budget_us;       /* SMOOTH: time kept for drawing before the blank */
  uint32_t pull_try;     /* decoder catch-up attempts */
  uint32_t pull_got;     /* ... that returned a picture */
  acc_t aud_target_us;   /* audio cushion wanted (low-latency mode) */
  uint32_t late_hidden;  /* Tests (beta): frames over 100 ms late, decoded but not shown */
  acc_t aud_wait_us;     /* time between two audio packets handed to the renderer */
  uint32_t host_min_us;  /* smallest capture + encode time (UINT32_MAX: none) */
  acc_t fbytes;          /* size of each frame */
  uint32_t rate_bytes;   /* frames of RATE_MIN_BYTES or more: their bytes... */
  uint32_t rate_us;      /* ... and the time their packets took to arrive */
  acc_t pc_int_us;       /* between the PC's capture times of two frames in a row */
  uint32_t pc_int_over;  /* ... over 1.5 frame times */
  acc_t net_jit_us;      /* |arrival gap - capture gap| of two frames in a row */
  acc_t in_gap_us;       /* between two controller reads */
  acc_t in_proc_us;      /* controller read -> handed to moonlight-common-c */
  acc_t in_wire_us;      /* handed to moonlight-common-c -> sent (LiVitaInputSent) */
  uint32_t marks;        /* Quick menu > Mark this moment, whole stream */
  uint32_t new_vis;      /* screen refreshes that showed a new frame */
  uint32_t superseded;   /* flips never seen: a later flip landed on the same refresh */
  uint32_t late_arr;     /* frames that arrived 35 ms or more later than the previous one (vita.c) */
  uint32_t stall_max_ms; /* longest stall that ended during the second (0: none) */
} c;

/* Frames this large (about three packets) give the speed at which a frame's
 * packets arrive: bytes over the time from the first packet to the last. */
#define RATE_MIN_BYTES 4096

/* moonlight-common-c's video packet counters at the previous second (stats thread) */
static RTP_VIDEO_STATS rtp_prev;

/* Video-thread-only state */
static int last_frame_number = -1;
static uint64_t stall_prev_receive_us;   /* first packet of the previous frame */
static uint64_t last_pts_us, last_receive_us;   /* of last_frame_number */
static uint64_t rx_ring_us[RX_RING];
static int rx_ring_fn[RX_RING];

/* Statistics-thread-only state */
static press_counters press_prev;     /* counters at the previous second */
static uint32_t marks_written;        /* markers already in the CSV */
static uint64_t mark_us;              /* when the last marker's quick menu opened (input thread, atomic) */
static SceUID s_press_fd = -1;        /* session-<date>-presses.csv, opened at the first sample */
static char s_press_path[640];
static char s_trace_base[600];        /* <stats>/session-<date>, for the frame traces */
static uint32_t sess_presses, sess_samples, sess_clean;
static uint64_t sess_vblanks, sess_new_vis, sess_superseded;
static uint32_t sess_late_arr;     /* frames 35 ms or more late (vita.c) */
/* Where the summary written at a pause starts in the .txt (0: none): the next
 * summary, at the next pause or at the end of the stream, replaces it, so that
 * the file ends with one summary (1.7.0-beta.4; before, quitting the game from
 * the pause gave two almost alike). */
static uint32_t s_summary_at = 0;

/* Session state */
static volatile bool s_running = false;
static pthread_t s_thread;
static bool s_thread_created = false;
static SceUID s_fd = -1;
static int s_asked_kbps = 0;    /* the bitrate asked for, the game's own or the usual one */
static int s_width, s_height, s_fps;

static char s_overlay[2][OVERLAY_LINES][OVERLAY_LINE_LEN];

/* Whole-session totals (stats thread only), saved per app at the end. */
static int s_app_id = 0;
static SceDateTime s_start_time;
static volatile uint64_t s_start_us = 0;   /* process clock at the start of the stream */
static uint64_t s_start_li_us = 0;         /* LiGetMicroseconds() then */
static uint64_t sess_host_sum, sess_host_n;
static uint64_t sess_ms, sess_shown, sess_lost, sess_r2p_sum, sess_r2p_n;
static char s_info_path[640];   /* the session's .txt, completed at the end */

/* The same session for the list of the sessions (src/sessions.h): only the
 * time played, a pause does not count. The cuts come from the receive thread. */
#define MARK_S 5                          /* one mark of the timeline per 5 s */
#define MARKS_MAX (4 * 3600 / MARK_S)     /* four hours; what comes after adds to the last one */
static char s_app_name[96], s_app_pc[64];
static volatile bool s_paused = false;
static uint32_t play_seconds, play_held;          /* seconds counted, those at the limit of the bitrate */
static int battery_from = -1, battery_used = 0;   /* since the start or the resume; before the last pause */
static bool battery_known = false;
static int s_start_ms = 0;
static start_times s_start;                /* .all 0: none to write */
static uint64_t play_ms, play_shown, play_r2p_sum, play_r2p_n, play_bytes, play_lost, play_signal_sum, play_signal_n;
static uint32_t play_sound;                /* the sound ran out this many times... */
static uint32_t mark_sound;                /* ... and in the current mark */
static bool play_sound_known;              /* only the low-latency sound knows */
static volatile uint32_t play_cuts, play_cut_ms;
static volatile char cut_seen = '.';
static char play_marks[MARKS_MAX];
static int play_mark_count;

static volatile int s_overlay_idx = 0;
static volatile bool s_overlay_valid = false;
static int s_overlay_measured = -1;   /* display thread: which text s_overlay_width belongs to */
static int s_overlay_width = 0;

/* ---- hooks ---- */

/* A gap in the pictures that the player sees. */
static void note_cut(uint32_t gap_ms) {
  if (gap_ms < SESSION_CUT_MS || s_paused)
    return;
  play_cuts++;
  play_cut_ms += gap_ms;
  if (gap_ms >= 1000)
    cut_seen = 'C';
  else if (cut_seen == '.')
    cut_seen = 'c';
}

void stream_stats_on_frame(int frame_number, int frame_type, int length,
                           uint64_t receive_us, uint64_t enqueue_us,
                           uint16_t host_latency_tenth_ms, uint64_t submit_us, uint64_t pts_us) {
  cnt_add(&c.recv, 1);
  if (length > 0) {
    cnt_add(&c.bytes, (uint32_t)length);
    acc_add(&c.fbytes, (uint32_t)length);
  }
  if (frame_type == FRAME_TYPE_IDR)
    cnt_add(&c.idr, 1);

  // A stall: no frame for STALL_MIN_US or more. Logged when the next one
  // arrives, with the frames that never came and those that arrived with it.
  if (receive_us != 0) {
    if (stall_prev_receive_us != 0 && receive_us > stall_prev_receive_us &&
        receive_us - stall_prev_receive_us >= STALL_MIN_US) {
      uint32_t gap_ms = (uint32_t)((receive_us - stall_prev_receive_us) / 1000);
      int lost = last_frame_number >= 0 && frame_number > last_frame_number + 1
                 ? frame_number - last_frame_number - 1 : 0;
      int behind = LiGetPendingVideoFrames();
      uint32_t ping_ms = 0;
      if (!LiGetEstimatedRttInfo(&ping_ms, NULL))
        ping_ms = 0;
      LOGW("stall", "%u ms without a frame until frame %d: %d frame%s lost, %d more waiting behind it, ping %u ms",
           (unsigned)gap_ms, frame_number, lost, lost == 1 ? "" : "s", behind, (unsigned)ping_ms);
      sess_stalls++;
      sess_stall_ms += gap_ms;
      sess_stall_lost += (uint32_t)lost;
      note_cut(gap_ms);
      if (gap_ms > sess_stall_max_ms)
        sess_stall_max_ms = gap_ms;
      uint32_t cur = __atomic_load_n(&c.stall_max_ms, __ATOMIC_RELAXED);
      while (gap_ms > cur &&
             !__atomic_compare_exchange_n(&c.stall_max_ms, &cur, gap_ms, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
      }
    }
    stall_prev_receive_us = receive_us;
  }

  bool follows = last_frame_number >= 0 && frame_number == last_frame_number + 1;
  if (last_frame_number >= 0) {
    if (frame_number > last_frame_number + 1)
      cnt_add(&c.lost, (uint32_t)(frame_number - last_frame_number - 1));
    else if (frame_number <= last_frame_number)
      cnt_add(&c.ooo, 1);
  }
  // Cadence of two frames in a row: the gap between the PC's capture times,
  // and how much the gap between their first packets differs from it (what
  // the network and the PC's sending added or took away).
  if (follows && pts_us > last_pts_us && last_pts_us != 0 && receive_us != 0 && last_receive_us != 0) {
    uint64_t d_pts = pts_us - last_pts_us;
    uint32_t pc_gap = d_pts > UINT32_MAX ? UINT32_MAX : (uint32_t)d_pts;
    acc_add(&c.pc_int_us, pc_gap);
    if (s_fps > 0 && (uint64_t)pc_gap * 2 > 3ull * (1000000u / (uint32_t)s_fps))
      cnt_add(&c.pc_int_over, 1);
    int64_t d_arr = (int64_t)receive_us - (int64_t)last_receive_us;
    int64_t jit = d_arr - (int64_t)d_pts;
    if (jit < 0)
      jit = -jit;
    acc_add(&c.net_jit_us, jit > UINT32_MAX ? UINT32_MAX : (uint32_t)jit);
  }
  last_frame_number = frame_number;
  last_pts_us = pts_us;
  last_receive_us = receive_us;

  rx_ring_us[frame_number & (RX_RING - 1)] = receive_us;
  rx_ring_fn[frame_number & (RX_RING - 1)] = frame_number;

  if (enqueue_us >= receive_us && receive_us != 0) {
    uint32_t rx = (uint32_t)(enqueue_us - receive_us);
    acc_add(&c.rx_us, rx);
    if (length >= RATE_MIN_BYTES && rx > 0) {
      cnt_add(&c.rate_bytes, (uint32_t)length);
      cnt_add(&c.rate_us, rx);
    }
  }
  if (submit_us >= enqueue_us && enqueue_us != 0)
    acc_add(&c.queue_us, (uint32_t)(submit_us - enqueue_us));
  if (host_latency_tenth_ms != 0) {
    acc_add(&c.host_us, (uint32_t)host_latency_tenth_ms * 100);
    min_add(&c.host_min_us, (uint32_t)host_latency_tenth_ms * 100);
  }

  uint32_t rtt_ms = 0;
  if (!LiGetEstimatedRttInfo(&rtt_ms, NULL))
    rtt_ms = 0;
  press_meter_on_frame(frame_number, length > 0 ? (uint32_t)length : 0, frame_type == FRAME_TYPE_IDR,
                       receive_us, enqueue_us, (uint32_t)host_latency_tenth_ms * 100u, rtt_ms);
}

void stream_stats_on_input_read(uint32_t gap_us) {
  acc_add(&c.in_gap_us, gap_us);
  // The rate at which the controls are really read, for the summary (a gap of
  // a second or more is a pause, as for the shown frames).
  if (s_running && gap_us < HIST_GAP_US)
    hist_add(&h_input, gap_us);
}

void stream_stats_on_input_sent(uint32_t read_to_send_us) {
  acc_add(&c.in_proc_us, read_to_send_us);
}

/* moonlight-common-c's input thread, after each controller packet went out. */
void LiVitaInputSent(uint64_t queuedUs, uint64_t sentUs) {
  if (queuedUs != 0 && sentUs >= queuedUs)
    acc_add(&c.in_wire_us, (uint32_t)(sentUs - queuedUs > UINT32_MAX ? UINT32_MAX : sentUs - queuedUs));
}

void stream_stats_mark(uint64_t t_us) {
  __atomic_store_n(&mark_us, t_us, __ATOMIC_RELAXED);
  __atomic_fetch_add(&c.marks, 1, __ATOMIC_RELEASE);
}

void stream_stats_on_decode(uint32_t decode_us, int result, bool has_output, uint32_t hold_frames) {
  acc_add(&c.dec_us, decode_us);
  hist_add(&h_decode, decode_us);
  if (result < 0) {
    cnt_add(&c.dec_err, 1);
    return;
  }
  if (!has_output)
    cnt_add(&c.dec_noout, 1);
  if (hold_frames != STREAM_STATS_HOLD_UNKNOWN)
    acc_add(&c.hold, hold_frames);
}

uint64_t stream_stats_receive_time(int frame_number) {
  int slot = frame_number & (RX_RING - 1);
  return rx_ring_fn[slot] == frame_number ? rx_ring_us[slot] : 0;
}

void stream_stats_on_present(uint32_t render_us, uint32_t swap_us, uint64_t receive_us, uint64_t flip_us,
                             uint64_t visible_us, bool on_vblank) {
  cnt_add(&c.shown, 1);
  // A new frame on screen, or a flip never seen: the previous flip shows at
  // the same refresh as this one (two flips queued before one vertical blank,
  // Low latency display), so that refresh shows only this one.
  if (on_vblank && last_flip_visible_us != 0 &&
      (visible_us > last_flip_visible_us ? visible_us - last_flip_visible_us
                                         : last_flip_visible_us - visible_us) < s_half_refresh_us)
    cnt_add(&c.superseded, 1);
  else
    cnt_add(&c.new_vis, 1);
  last_flip_visible_us = visible_us;
  // How long before the refresh that shows it the flip was queued.
  if (visible_us >= flip_us && flip_us != 0) {
    uint32_t slack = visible_us - flip_us > UINT32_MAX ? UINT32_MAX : (uint32_t)(visible_us - flip_us);
    hist_add(&h_slack, slack);
    uint32_t b = slack / SLACK_SEC_STEP_US;
    __atomic_fetch_add(&slack_sec[b > SLACK_SEC_BUCKETS ? SLACK_SEC_BUCKETS : b], 1, __ATOMIC_RELAXED);
  }
  acc_add(&c.render_us, render_us);
  acc_add(&c.swap_us, swap_us);
  if (receive_us != 0 && visible_us >= receive_us) {
    uint32_t r2p = (uint32_t)(visible_us - receive_us);
    acc_add(&c.r2p_us, r2p);
    hist_add(&h_r2p, r2p);
    uint32_t b = r2p / 1000;
    __atomic_fetch_add(&r2p_sec[b > R2P_SEC_BUCKETS ? R2P_SEC_BUCKETS : b], 1, __ATOMIC_RELAXED);
  }
  if (last_visible_us != 0 && visible_us > last_visible_us && visible_us - last_visible_us < HIST_GAP_US) {
    uint32_t interval = (uint32_t)(visible_us - last_visible_us);
    hist_add(&h_interval, interval);
    if (s_fps > 0 && interval * 2 > 3 * (1000000u / (uint32_t)s_fps))
      __atomic_fetch_add(&interval_over, 1, __ATOMIC_RELAXED);
  }
  last_visible_us = visible_us;
}

void stream_stats_on_decoder_pull(bool got_picture) {
  cnt_add(&c.pull_try, 1);
  if (got_picture)
    cnt_add(&c.pull_got, 1);
}

void stream_stats_on_late_arrival(void) {
  cnt_add(&c.late_arr, 1);
}

void stream_stats_on_display_late(void) {
  cnt_add(&c.late, 1);
}

void stream_stats_on_latch_budget(uint32_t budget_us) {
  acc_add(&c.budget_us, budget_us);
}

void stream_stats_on_late_hidden(void) {
  cnt_add(&c.late_hidden, 1);
}

void stream_stats_on_audio_arrival(uint32_t since_previous_us) {
  acc_add(&c.aud_wait_us, since_previous_us);
}

void stream_stats_on_frame_replaced(void) {
  cnt_add(&c.replaced, 1);
}

void stream_stats_on_display_idle(void) {
  cnt_add(&c.idle, 1);
}

void stream_stats_on_display_queue(uint32_t ready) {
  acc_add(&c.queue_depth, ready);
}

void stream_stats_on_conn_status(bool poor) {
  if (poor)
    cnt_add(&c.poor, 1);
}

void stream_stats_on_audio_packet(bool ok) {
  cnt_add(ok ? &c.aud_pkts : &c.aud_err, 1);
}

void stream_stats_on_audio_output(uint32_t block_us) {
  acc_add(&c.aud_out_us, block_us);
}

void stream_stats_on_audio_fill(uint32_t buffered_us, uint32_t target_us) {
  acc_add(&c.aud_buf_us, buffered_us);
  acc_add(&c.aud_target_us, target_us);
}

void stream_stats_on_audio_underrun(void) {
  cnt_add(&c.aud_underrun, 1);
}

void stream_stats_on_audio_skip(uint32_t dropped_us) {
  cnt_add(&c.aud_skip_us, dropped_us);
}

/* ---- output ---- */

static void write_fd(SceUID fd, const char *s) {
  if (fd >= 0)
    sceIoWrite(fd, s, strlen(s));
}

/* Column legend written next to each session. */
static const char *k_legend =
  "CSV columns (one line per second; times in microseconds unless stated):\n"
  "  t_ms            time since the start of the session, in ms\n"
  "  win_ms          actual length of the measurement window (~1000 ms)\n"
  "  vblank          Vita screen refreshes during the window\n"
  "  recv            frames received from the PC\n"
  "  shown           frames shown\n"
  "  lost            frames that never arrived (gaps in frame numbers)\n"
  "  dropped         always 0 since 2.0 (frames skipped by the original frame pacer)\n"
  "  idr             full (key) frames received\n"
  "  dec_err         decoder errors\n"
  "  dec_noout       frames accepted by the decoder with no picture out\n"
  "  ooo             frame numbers going backwards (stream restart)\n"
  "  kbps            video bitrate received\n"
  "  rx_*            time to receive a whole frame (first -> last packet)\n"
  "  queue_*         wait between end of reception and decoding\n"
  "  host_*          capture + encode time on the PC (reported by Sunshine)\n"
  "  dec_*           duration of the decoder call\n"
  "  hold_avg_x100   pictures still inside the decoder after each frame, average x100 (150 = 1.5)\n"
  "  hold_max        pictures inside the decoder, maximum\n"
  "  render_*        drawing the frame (until the GPU is done)\n"
  "  swap_*          queuing the screen buffer flip\n"
  "  r2p_*           first packet received -> frame visible on screen, i.e. the\n"
  "                  vertical blank after the flip (Vita-side latency)\n"
  "  rtt_ms, rtt_var_ms  estimated ping and its variation\n"
  "  poor            \"poor connection\" warnings\n"
  "  pend_vid, pend_aud  video frames / audio packets waiting\n"
  "  aud_pkts, aud_err   audio packets decoded / lost or failed (concealed)\n"
  "  aud_out_*       time blocked in the audio output\n"
  "  cpu_mhz, gpu_mhz    CPU and GPU clock frequencies\n"
  "  aud_buf_*       audio buffered before output (low-latency audio)\n"
  "  aud_underrun    audio gaps: buffer ran empty (low-latency audio)\n"
  "  aud_skip_us     audio trimmed to bring the delay back (low-latency audio)\n"
  "  replaced        frames decoded but never shown (low latency / smooth display)\n"
  "  idle            screen refreshes with no new frame (smooth display)\n"
  "  disp_q_avg_x100, disp_q_max  frames waiting when the display picks one (average x100)\n"
  "  late            flips that missed their vertical blank (smooth display)\n"
  "  budget_avg_us   time kept for drawing before the vertical blank (smooth display)\n"
  "  pull_try, pull_got  decoder catch-up: extra reads tried / that returned a picture\n"
  "                  (with the two-step decoder: its later reads)\n"
  "  aud_target_us   audio cushion wanted by the adaptive buffer (low-latency audio)\n"
  "  wifi_pct        Wi-Fi signal strength reported by the Vita, in percent (-1 = unknown)\n"
  "  pace_delay_us   always 0 since 2.0.0-rc.4 (margin of the Paced display, removed)\n"
  "  fec_saved       video packets rebuilt by error correction\n"
  "  fec_failed      video frames given up: too many packets missing\n"
  "  pkt_ooo         video packets that arrived out of order\n"
  "  reorder_held    packets of the next frame held back, waiting for late ones\n"
  "  reorder_saved   frames completed by late packets thanks to that wait\n"
  "  late_hidden     frames that arrived over 100 ms late, decoded but not shown\n"
  "                  (Tests (beta) > Skip late frames)\n"
  "  aud_wait_max_us longest time between two sound packets handed to VitaMoon\n"
  "  host_min_us     smallest capture + encode time on the PC\n"
  "  r2p_p50_us, r2p_p95_us  median and 95th percentile of r2p over the second\n"
  "                  (upper bound of 1 ms buckets; 257000 = over 256 ms)\n"
  "  fbytes_*        size of the frames, in bytes (tiny frames: a still picture)\n"
  "  rx_rate_kbps    speed at which the packets of frames of 4 KB or more arrived\n"
  "                  (their bytes over first -> last packet): the Wi-Fi's real pace\n"
  "  pc_int_max_us   longest gap between the PC's capture times of two frames in a row\n"
  "  pc_int_over     such gaps over 1.5 frame times (the game or Sunshine skipped)\n"
  "  net_jit_*       |gap between two arrivals - gap between their captures|: what\n"
  "                  the network (and the PC's sending) made irregular\n"
  "  pkts            video packets received (data and error correction)\n"
  "  pkt_gaps        packets skipped in the sequence; pkt_late: packets that filled\n"
  "                  a gap later. Lost packets = pkt_gaps - pkt_late\n"
  "  in_sends        controller states sent to the PC\n"
  "  in_proc_*       controller read -> handed to moonlight-common-c\n"
  "  in_wire_*       handed to moonlight-common-c -> sent on the network\n"
  "  in_gap_max_us   longest gap between two controller reads\n"
  "  presses         button presses sent; press_n: reliable presses matched to the\n"
  "                  frame that answered them (in-game delay meter, see below);\n"
  "                  press_avg_us: their average press -> visible\n"
  "  new_vis         screen refreshes that showed a new frame (every display)\n"
  "  no_new          refreshes that showed no new frame (vblank - new_vis): the\n"
  "                  picture stayed the same\n"
  "  superseded      frames flipped but never seen: a later flip landed on the same\n"
  "                  refresh (Low latency display)\n"
  "  slack_p10_us, slack_p50_us  flip queued -> the refresh that shows it: 10th\n"
  "                  percentile and median (upper bound of 0.25 ms buckets)\n"
  "  wifi_dbm        Wi-Fi signal in dBm as the Vita gives it (SCE_NETCTL_INFO_GET_\n"
  "                  RSSI_DBM), written as read; -999 = not readable\n"
  "  stall_ms        longest wait without a frame that ended during the second, when\n"
  "                  100 ms or more (each one is in the log with the frames lost)\n"
  "  late_arr        frames whose first packet came 35 ms or more later than the\n"
  "                  previous frame's, compared with the time between their\n"
  "                  captures on the PC, whatever the display (before it, until\n"
  "                  1.7.0-beta.4: adapt_on, the Adaptive Smooth test, removed)\n"
  "  trace           1 while a frame trace runs (see the end of this file)\n"
  "  cpu_<thread>_us time the thread ran during the second; pre_<thread>: times it\n"
  "                  was interrupted or pushed aside. vrecv/vdec: video reception and\n"
  "                  decoding, disp: display, arecv/adec: sound reception and\n"
  "                  decoding, aout: low-latency sound output, input: controls,\n"
  "                  isend: sending them, ctrl: control stream\n"
  "  mark            number of the marker set during the second (Quick menu > Mark\n"
  "                  this moment); the log gives when its quick menu was opened\n"
  "  clock           the Vita's clock at the end of the second\n"
  "  *_avg = average over the second, *_max = maximum over the second\n"
  "When the stream is paused, a summary of the session so far is written (in case\n"
  "VitaMoon is closed while paused); the next pause or the end of the stream\n"
  "replaces it, so that there is one summary. The end of this file gives\n"
  "percentiles over the whole session: half of the values are below p50, 95 %\n"
  "below p95, 99 %\n"
  "below p99. Intervals between shown frames over 1.5 frame times are frames\n"
  "shown late or repeated. After the summary comes the log of the stream, from\n"
  "its launch (since 1.7.0-rc.1): this .txt alone tells what happened, the .csv\n"
  "adds the figures of every second.\n"
  "\n"
  "In-game delay meter: on a quiet screen (a game menu), the PC's answer to a\n"
  "button press is the first frame much larger than the ones before it. Each such\n"
  "frame is matched to the oldest press waiting for an answer; best on a still\n"
  "menu at one or two presses a second. session-<date>-presses.csv has one line\n"
  "per measured press (times in microseconds after the controller read):\n"
  "  press           press number in the stream\n"
  "  t_ms            when it was read, since the start of the session\n"
  "  sent_us         handed to moonlight-common-c\n"
  "  first_us        first packet of the frame that answered it (the PC's part:\n"
  "                  network both ways, the game's reaction, capture, encoding)\n"
  "  assembled_us    that frame complete; decoded_us: a picture of it out of the\n"
  "                  decoder; shown_us: on screen\n"
  "  frame, frame_bytes, quiet_bytes  that frame, its size, the quiet reference\n"
  "  waiting         presses that could have been the cause (1 = unambiguous)\n"
  "  inburst         1 if pressed while the screen was still moving\n"
  "  ordered         1 if the points are in order\n"
  "  rtt_ms          estimated ping when the answer's first packet arrived\n"
  "  host_us         capture + encode time of the answering frame on the PC\n"
  "  pc_react_us     first_us - sent_us - ping - host_us: what the PC took to react\n"
  "                  (the game, and the wait for its next capture); empty when the\n"
  "                  ping is not known\n"
  "  reliable        1 if ordered, waiting=1 and inburst=0: the only presses in the\n"
  "                  totals of the CSV, the log and the end of this file\n"
  "An answer must start within 0.4 s of the press (1 s until 1.6.0-beta.3): a\n"
  "later jump is another movement on screen.\n"
  "\n"
  "Frame trace (Quick menu > Trace every frame): session-<date>-trace.csv, one line\n"
  "per frame for 5 minutes (-trace-2.csv and so on for the next ones). Vita times\n"
  "in microseconds since the trace began; empty when the step did not happen:\n"
  "  frame, key, bytes  frame number, 1 for a key frame, its size\n"
  "  host_us         capture + encode on the PC\n"
  "  pc_capture_us   capture time on the PC's clock, since the trace's first frame\n"
  "  first_us, assembled_us  first packet received; whole frame queued\n"
  "  submit_us       handed to VitaMoon for decoding\n"
  "  dec_start_us, dec_end_us  the decoder call that took the frame in\n"
  "  picture_us      its picture left the decoder; hold: pictures still inside then;\n"
  "                  how: 0 that call, 1 the catch-up right after, 3 a later read\n"
  "                  of the two-step decoder (2: the stronger catch-up, removed in\n"
  "                  1.7.0-beta.4)\n"
  "  replaced        1 if that picture was dropped for a newer one before drawing\n"
  "  pick_us, flip_us  the display took it; its buffer flip was queued\n"
  "  visible_us      the refresh at which it shows\n"
  "  superseded      1 if a later flip landed on the same refresh: never seen\n"
  "  hidden          1 if not shown, over 100 ms late (Tests (beta) > Skip late frames)\n";

/* One line in the log each minute of stream: the CSV has every second, the
 * log keeps the shape of the session (src/log.h). */
typedef struct {
  uint32_t seconds, shown, recv, lost, idr, dec_err, late, aud_underrun, poor_s;
  uint64_t kbps, rtt, host_us, dec_us, r2p_us;
  uint32_t r2p_max_us;
  int wifi_min;
  uint32_t pkts, pkt_lost, presses, press_n;
  uint64_t press_us;
} minute_acc;
static minute_acc s_min;

static void minute_log(const char *what) {
  minute_acc *m = &s_min;
  if (m->seconds == 0)
    return;
  uint32_t n = m->seconds;
  LOGI("health", "%s %u s: %.1f fps shown of %.1f received, %u lost, %u key frames, %u decode errors, %u late, "
       "%u Mbps, ping %u ms, PC %.1f ms, decode %.1f ms, to screen %.1f ms (max %.1f), sound gaps %u, "
       "poor link %u s, Wi-Fi min %d %%, packets lost %u of %u, presses %u (reliable %u, to screen %.0f ms)",
       what, n, m->shown / (float)n, m->recv / (float)n, m->lost, m->idr, m->dec_err, m->late,
       (unsigned)((m->kbps / n + 500) / 1000), (unsigned)(m->rtt / n), m->host_us / (float)n / 1000.0f,
       m->dec_us / (float)n / 1000.0f, m->r2p_us / (float)n / 1000.0f, m->r2p_max_us / 1000.0f,
       m->aud_underrun, m->poor_s, m->wifi_min, m->pkt_lost, m->pkts, m->presses, m->press_n,
       m->press_n ? (float)(m->press_us / m->press_n) / 1000.0f : 0.0f);
  memset(m, 0, sizeof(*m));
  m->wifi_min = 100;
}

/* Creates <data>/stats/session-<date>.csv (integers only, ';' separated so that
 * Excel in a French locale opens it with a double click) and session-<date>.txt
 * (settings of the session + column legend). */
/* Deletes the session files of all but the newest STATS_KEEP_SESSIONS streams
 * (stats_prune.h), the running one included. The per-game summaries
 * (last_<app>.txt) are not touched. */
static void prune_session_files(const char *dir) {
  enum { MAX_NAMES = 512 };
  static char names[MAX_NAMES][64];
  static const char *list[MAX_NAMES];
  static bool del[MAX_NAMES];
  int count = 0;
  SceUID d = sceIoDopen(dir);
  if (d < 0)
    return;
  SceIoDirent ent;
  memset(&ent, 0, sizeof(ent));
  while (count < MAX_NAMES && sceIoDread(d, &ent) > 0) {
    if (stats_session_stamp(ent.d_name)) {
      snprintf(names[count], sizeof(names[count]), "%s", ent.d_name);
      list[count] = names[count];
      count++;
    }
    memset(&ent, 0, sizeof(ent));
  }
  sceIoDclose(d);
  int marked = stats_prune_choose(list, count, STATS_KEEP_SESSIONS, del);
  char path[640];
  for (int i = 0; i < count; i++) {
    if (del[i]) {
      snprintf(path, sizeof(path), "%s/%s", dir, list[i]);
      sceIoRemove(path);
    }
  }
  if (marked)
    LOGI("stats", "%d old statistics files deleted (the last %d streams are kept)", marked, STATS_KEEP_SESSIONS);
}

/* The names of this stream's files, known at once: opening them waits for the
 * memory card (0.3 s, and 0.3 s more to look for old ones), so the statistics
 * thread does it once the stream runs. */
static char s_dir[512];
static char s_stamp[32];

static void name_session_files(void) {
  SceDateTime t = s_start_time;
  snprintf(s_dir, sizeof(s_dir), "%.400s/stats", config.key_dir);
  snprintf(s_stamp, sizeof(s_stamp), "%04d%02d%02d-%02d%02d%02d",
           t.year, t.month, t.day, t.hour, t.minute, t.second);
  snprintf(s_info_path, sizeof(s_info_path), "%s/session-%s.txt", s_dir, s_stamp);
  // The in-game presses file: its name only, opened at the first measured press.
  snprintf(s_press_path, sizeof(s_press_path), "%s/session-%s-presses.csv", s_dir, s_stamp);
  // Frame traces (Quick menu): "-trace.csv" and so on, opened when one starts.
  snprintf(s_trace_base, sizeof(s_trace_base), "%s/session-%s", s_dir, s_stamp);
}

/* Statistics thread. */
static void open_session_files(void) {
  char path[640];
  SceDateTime t = s_start_time;

  sceIoMkdir(s_dir, 0777); /* ignore "already exists" */

  /* Session description */
  SceUID info = sceIoOpen(s_info_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (info < 0) {
    LOGW("stats", "cannot open %s (0x%08x)", s_info_path, (unsigned)info);
  } else {
    float refresh = 0.0f;
    sceDisplayGetRefreshRate(&refresh);
    char line[768];
    snprintf(line, sizeof(line),
             APP_NAME " stream statistics\n"
             "build: %s\n"
             "date: %04d-%02d-%02d %02d:%02d:%02d\n"
             "stream: %dx%d @ %d fps, requested bitrate %d kbps, packets %d bytes, %s connection\n",
             BUILD_ID, t.year, t.month, t.day, t.hour, t.minute, t.second,
             s_width, s_height, s_fps, s_asked_kbps, config.stream.packetSize,
             config.away ? "Away" : "Home");
    write_fd(info, line);
    snprintf(line, sizeof(line),
             "settings: ref_frame_invalidation=%d center_region_only=%d\n"
             "display and clocks: boost_clocks=%d match_refresh_rate=%d (sent to host: %d) low_latency_audio=%d display_mode=%d (1 low latency, 2 smooth)\n"
             "Vita screen: %.4f Hz (rate reported by the system)\n"
             "clocks: cpu %d MHz, gpu %d MHz, bus %d MHz, xbar %d MHz\n\n",
             config.enable_ref_frame_invalidation, config.center_region_only,
             config.boost_clocks, config.match_refresh_rate, config.stream.clientRefreshRateX100,
             config.low_latency_audio, config.display_mode,
             refresh, scePowerGetArmClockFrequency(), scePowerGetGpuClockFrequency(),
             scePowerGetBusClockFrequency(), scePowerGetGpuXbarClockFrequency());
    write_fd(info, line);
    SceNetCtlInfo net;
    int signal = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &net) >= 0 ? (int)net.rssi_percentage : -1;
    int dbm = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_DBM, &net) >= 0 ? (int)net.rssi_dbm : WIFI_DBM_UNKNOWN;
    int channel = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_CHANNEL, &net) >= 0 ? (int)net.channel : -1;
    snprintf(line, sizeof(line),
             "this build: decoder_catchup=%d auto_bitrate=%d keep_link_open=%d smooth_edges=%d (4x multisampling of the menus in use: %d; not of the game since 2.0)\n"
             "performance: yuv_decode=%d reorder_wait_ms=%d continue_on_loss=%d thread_pinning=%d\n"
             "controls: read in step with the controller=%d\n"
             "Wi-Fi: signal %d %%, %d dBm as read (-999 = not readable), channel %d, power-save registry value %d "
             "(-1 = not readable; 1 is assumed to mean on)\n"
             "Bluetooth: %d (1 on, 0 off, -1 not readable)\n\n",
             config.decoder_catchup, config.auto_bitrate, config.http_keepalive, config.ui_msaa,
             gui_msaa_active(), config.decode_yuv, config.video_reorder_wait_ms, config.continue_on_loss, config.thread_pinning,
             config.input_sync, signal, dbm, channel, vitapower_wifi_power_save(), vitapower_bluetooth());
    write_fd(info, line);
    snprintf(line, sizeof(line),
             "decoder: %d reference frames, delay mode not set (both fixed since 1.6.0-beta.4)\n"
             "immediate_flip=%d (low latency display only), frames waiting for the decoder: 60 (since 1.7)\n"
             "decode_spacing=%d (at least 10 ms between decoder calls) two_step_decoder=%d (asked; the log\n"
             "says whether the Vita took it): always on since 1.7.0-rc.1\n"
             "rear_touch=%d\n\n",
             DECODER_REF_FRAMES, config.test_immediate_flip, 1, 1, config.rear_touch);
    write_fd(info, line);
    write_fd(info, k_legend);
    sceIoClose(info);
  }

  /* Per-second data */
  snprintf(path, sizeof(path), "%s/session-%s.csv", s_dir, s_stamp);
  s_fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (s_fd < 0) {
    vita_debug_log("stream_stats: cannot open %s (0x%08x)\n", path, s_fd);
    return;
  }
  write_fd(s_fd, "t_ms;win_ms;vblank;recv;shown;lost;dropped;idr;dec_err;dec_noout;ooo;kbps;"
                 "rx_avg_us;rx_max_us;queue_avg_us;queue_max_us;host_avg_us;host_max_us;"
                 "dec_avg_us;dec_max_us;hold_avg_x100;hold_max;render_avg_us;render_max_us;"
                 "swap_avg_us;swap_max_us;r2p_avg_us;r2p_max_us;rtt_ms;rtt_var_ms;poor;"
                 "pend_vid;pend_aud;aud_pkts;aud_err;aud_out_avg_us;aud_out_max_us;cpu_mhz;gpu_mhz;"
                 "aud_buf_avg_us;aud_buf_max_us;aud_underrun;aud_skip_us;replaced;idle;disp_q_avg_x100;disp_q_max;"
                 "late;budget_avg_us;pull_try;pull_got;aud_target_us;wifi_pct;"
                 "pace_delay_us;fec_saved;fec_failed;pkt_ooo;reorder_held;reorder_saved;"
                 "late_hidden;aud_wait_max_us;"
                 "host_min_us;r2p_p50_us;r2p_p95_us;fbytes_avg;fbytes_max;rx_rate_kbps;"
                 "pc_int_max_us;pc_int_over;net_jit_avg_us;net_jit_max_us;pkts;pkt_gaps;pkt_late;"
                 "in_sends;in_proc_avg_us;in_proc_max_us;in_wire_avg_us;in_wire_max_us;in_gap_max_us;"
                 "presses;press_n;press_avg_us;"
                 "new_vis;no_new;superseded;slack_p10_us;slack_p50_us;wifi_dbm;stall_ms;late_arr;trace;");
  char cols[256] = "";
  for (int i = 0; i < TS_COUNT; i++) {
    size_t used = strlen(cols);
    snprintf(cols + used, sizeof(cols) - used, "cpu_%s_us;", thread_stats_names[i]);
  }
  for (int i = 0; i < TS_COUNT; i++) {
    size_t used = strlen(cols);
    snprintf(cols + used, sizeof(cols) - used, "pre_%s;", thread_stats_names[i]);
  }
  write_fd(s_fd, cols);
  write_fd(s_fd, "mark;clock\n");
}

/* Writes the presses measured since the previous second (press_meter.h) to
 * session-<date>-presses.csv, and their totals for the CSV line. Statistics
 * thread. */
static void take_presses(uint32_t *n_out, uint32_t *avg_us_out) {
  press_sample s[16];
  uint64_t sum = 0;
  uint32_t n = 0;
  int got;
  while ((got = press_meter_take(s, 16)) > 0) {
    for (int i = 0; i < got; i++) {
      const press_sample *p = &s[i];
      bool ordered = press_sample_ordered(p);
      if (s_press_fd < 0 && s_press_path[0]) {
        s_press_fd = sceIoOpen(s_press_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
        if (s_press_fd < 0) {
          LOGW("stats", "cannot open %s (0x%08x)", s_press_path, (unsigned)s_press_fd);
          s_press_path[0] = 0;   /* not tried again for this stream */
        }
        write_fd(s_press_fd, "press;t_ms;sent_us;first_us;assembled_us;decoded_us;shown_us;"
                             "frame;frame_bytes;quiet_bytes;waiting;inburst;ordered;"
                             "rtt_ms;host_us;pc_react_us;reliable\n");
      }
      // The press times are on moonlight-common-c's clock (LiGetMicroseconds),
      // so t_ms counts from that clock's reading at the start of the session.
      int64_t t_ms = ((int64_t)p->press.read_us - (int64_t)s_start_li_us) / 1000;
      bool reliable = press_sample_reliable(p);
      int32_t react = press_sample_pc_react_us(p);
      char react_text[16] = "";
      if (react != INT32_MIN)
        snprintf(react_text, sizeof(react_text), "%ld", (long)react);
      char line[320];
      snprintf(line, sizeof(line), "%u;%lld;%lld;%lld;%lld;%lld;%lld;%d;%u;%u;%d;%d;%d;%u;%u;%s;%d\n",
               (unsigned)p->press.seq, (long long)t_ms,
               (long long)((int64_t)p->press.sent_us - (int64_t)p->press.read_us),
               (long long)((int64_t)p->first_us - (int64_t)p->press.read_us),
               (long long)((int64_t)p->assembled_us - (int64_t)p->press.read_us),
               (long long)((int64_t)p->decoded_us - (int64_t)p->press.read_us),
               (long long)((int64_t)p->shown_us - (int64_t)p->press.read_us),
               p->frame, (unsigned)p->frame_bytes, (unsigned)p->quiet_bytes, p->waiting,
               p->press.inburst ? 1 : 0, ordered ? 1 : 0, (unsigned)p->rtt_ms, (unsigned)p->host_us, react_text,
               reliable ? 1 : 0);
      write_fd(s_press_fd, line);
      sess_samples++;
      // Only the reliable presses count, in the CSV line, the log and the
      // session's summary (1.6.0-beta.3 also counted presses with two
      // possible causes or made while the screen was moving).
      if (reliable) {
        uint64_t shown = p->shown_us - p->press.read_us;
        sum += shown;
        n++;
        sess_clean++;
        hist_add(&h_press_first, (uint32_t)(p->first_us - p->press.read_us));
        hist_add(&h_press_shown, shown > UINT32_MAX ? UINT32_MAX : (uint32_t)shown);
        if (react != INT32_MIN)
          hist_add(&h_press_react, react > 0 ? (uint32_t)react : 0);
      }
    }
  }
  *n_out = n;
  *avg_us_out = n ? (uint32_t)(sum / n) : 0;
}

/* Takes (and resets) a histogram of the second: two of its percentiles, low
 * then high, as the top of the bucket they fall in; 0 when it is empty. The
 * last bucket holds everything longer. */
static void take_percentiles(uint32_t *buckets, int count, uint32_t step_us, unsigned low, uint32_t *low_us,
                             unsigned high, uint32_t *high_us) {
  uint32_t counts[R2P_SEC_BUCKETS + 1], total = 0, seen = 0;   /* the longest of them */
  *low_us = *high_us = 0;
  for (int b = 0; b <= count; b++) {
    counts[b] = __atomic_exchange_n(&buckets[b], 0, __ATOMIC_RELAXED);
    total += counts[b];
  }
  uint32_t low_rank = (total * low + 99) / 100, high_rank = (total * high + 99) / 100;
  for (int b = 0; b <= count && total > 0; b++) {
    seen += counts[b];
    if (*low_us == 0 && seen >= low_rank)
      *low_us = (uint32_t)(b + 1) * step_us;
    if (seen >= high_rank) {
      *high_us = (uint32_t)(b + 1) * step_us;
      break;
    }
  }
}

/* Quick menu > Measuring tools > Mark this moment: the number of the marker set
 * during the second, 0 for none. */
static uint32_t take_marker(void) {
  uint32_t marks = __atomic_load_n(&c.marks, __ATOMIC_ACQUIRE);
  if (marks == marks_written)
    return 0;
  marks_written = marks;
  uint64_t at = __atomic_load_n(&mark_us, __ATOMIC_RELAXED);
  uint64_t now = LiGetMicroseconds();
  uint32_t ago_ms = now > at ? (uint32_t)((now - at) / 1000) : 0;
  uint64_t at_session = at > s_start_li_us ? at - s_start_li_us : 0;
  LOGI("stats", "marker %u: quick menu opened at %u.%03u s of the stream (%u ms before this second's line)",
       (unsigned)marks, (unsigned)(at_session / 1000000), (unsigned)(at_session / 1000 % 1000), (unsigned)ago_ms);
  return marks;
}

/* What is shown over the game, once a second: pictures a second, first packet
 * to screen, bitrate, then the network, the Vita's own work and the losses.
 * Every figure of the second is in the CSV. */
typedef struct {
  uint32_t fps, r2p_us, kbps, rtt_ms, rtt_var_ms, decode_us, draw_us, lost, late;
  int signal;
} overlay_figures;

static void update_overlay(const overlay_figures *f) {
  int next = s_overlay_idx ^ 1;
  char mbps[16], rate[32], frames[32], decode[16], drawing[16];
  snprintf(mbps, sizeof(mbps), tr("%d.%d"), (int)(f->kbps / 1000), (int)(f->kbps % 1000 / 100));
  snprintf(rate, sizeof(rate), tr("%s Mbps"), mbps);
  snprintf(frames, sizeof(frames), tr("%d fps"), (int)f->fps);
  snprintf(decode, sizeof(decode), tr("%d.%d"), (int)(f->decode_us / 1000), (int)(f->decode_us % 1000 / 100));
  snprintf(drawing, sizeof(drawing), tr("%d.%d"), (int)(f->draw_us / 1000), (int)(f->draw_us % 1000 / 100));
  snprintf(s_overlay[next][0], OVERLAY_LINE_LEN, "%s  \xC2\xB7  %u ms  \xC2\xB7  %s", frames,
           (unsigned)((f->r2p_us + 500) / 1000), rate);
  if (f->signal >= 0)
    snprintf(s_overlay[next][1], OVERLAY_LINE_LEN, tr("Network %u ms \xC2\xB1 %u, Wi-Fi %d %%"), (unsigned)f->rtt_ms,
             (unsigned)f->rtt_var_ms, f->signal);
  else
    snprintf(s_overlay[next][1], OVERLAY_LINE_LEN, tr("Network %u ms \xC2\xB1 %u"), (unsigned)f->rtt_ms, (unsigned)f->rtt_var_ms);
  snprintf(s_overlay[next][2], OVERLAY_LINE_LEN, tr("Vita: decoding %s ms, drawing %s ms"), decode, drawing);
  snprintf(s_overlay[next][3], OVERLAY_LINE_LEN, tr("Lost %u, late %u, cuts %u"), (unsigned)f->lost, (unsigned)f->late,
           (unsigned)play_cuts);
  s_overlay_idx = next;
  s_overlay_valid = true;
}

/* The second that just ended, for the list of the sessions. */
static void add_played(uint32_t win_ms, uint32_t shown, uint32_t lost, uint64_t r2p_sum, uint32_t r2p_n, uint32_t bytes,
                       int signal, uint32_t sound) {
  if (s_paused)
    return;
  int mark = (int)(play_ms / 1000 / MARK_S);
  if (mark >= MARKS_MAX)
    mark = MARKS_MAX - 1;
  while (play_mark_count <= mark) {
    play_marks[play_mark_count++] = '.';
    mark_sound = 0;
  }
  mark_sound += sound;
  play_sound += sound;
  play_marks[mark] = session_worse(session_worse(play_marks[mark], cut_seen), mark_sound >= SESSION_SOUND_MARK ? 's' : '.');
  cut_seen = '.';
  play_ms += win_ms;
  play_shown += shown;
  play_lost += lost;
  play_r2p_sum += r2p_sum;
  play_r2p_n += r2p_n;
  play_bytes += bytes;
  if (win_ms > 0) {
    play_seconds++;
    play_held += session_second_held((unsigned)((uint64_t)bytes * 8 / win_ms), (unsigned)s_asked_kbps);
  }
  if (scePowerIsBatteryCharging())
    battery_known = false;
  if (signal >= 0) {
    play_signal_sum += (unsigned)signal;
    play_signal_n++;
  }
}

/* The charge used so far; -1 once the Vita was on its charger. */
static int battery_so_far(void) {
  if (!battery_known)
    return -1;
  int now = scePowerGetBatteryLifePercent();
  int used = battery_used + (battery_from >= 0 && now >= 0 && !s_paused ? battery_from - now : 0);
  return used < 0 ? 0 : used;
}

static void battery_count_from_now(void) {
  battery_from = scePowerGetBatteryLifePercent();
}

session_rating stream_stats_rating(void) {
  session_entry s;
  memset(&s, 0, sizeof(s));
  if (play_ms < 10000)
    return SESSION_UNRATED;
  s.seconds = (unsigned)(play_ms / 1000);
  s.fps_x10 = (int)(play_shown * 10000 / play_ms);
  s.asked_fps = s_fps;
  s.cuts = (int)play_cuts;
  s.frozen_ms = play_cut_ms;
  return session_rate(&s);
}

/* Writes the stream, so far or in all, into the list of the sessions. */
static void save_played(void) {
  if (s_app_id == 0 || play_ms < 10000)
    return;
  session_entry s;
  memset(&s, 0, sizeof(s));
  snprintf(s.when, sizeof(s.when), "%04u-%02u-%02u %02u:%02u", s_start_time.year % 10000u, s_start_time.month % 100u,
           s_start_time.day % 100u, s_start_time.hour % 100u, s_start_time.minute % 100u);
  s.id = s_app_id;
  s.seconds = (unsigned)(play_ms / 1000);
  s.fps_x10 = (int)(play_shown * 10000 / play_ms);
  s.asked_fps = s_fps;
  s.asked_kbps = s_asked_kbps;
  s.delay_x10 = play_r2p_n ? (int)(play_r2p_sum / play_r2p_n / 100) : 0;
  s.kbps = (unsigned)(play_bytes * 8 / play_ms);
  s.lost = (unsigned)play_lost;
  s.sound = play_sound_known ? (int)play_sound : -1;
  s.cuts = (int)play_cuts;
  s.frozen_ms = play_cut_ms;
  s.signal = play_signal_n ? (int)(play_signal_sum / play_signal_n) : -1;
  s.battery = battery_so_far();
  s.held = play_seconds ? (int)(play_held * 100 / play_seconds) : -1;
  s.start_ms = s_start_ms;
  s_start_ms = 0;
  s.away = config.away;
  session_squeeze(play_marks, play_mark_count, s.marks);
  snprintf(s.pc, sizeof(s.pc), "%s", s_app_pc);
  snprintf(s.name, sizeof(s.name), "%s", s_app_name);
  sessions_stream_save(&s);
}

/* Takes (and resets) every counter for the window that just ended, writes the
 * CSV line and the line of the overlay. Runs on the stats thread only. */
static void emit_second(uint64_t t_us, uint64_t win_us, int vblanks) {
  uint32_t recv = cnt_take(&c.recv);
  uint32_t lost = cnt_take(&c.lost);
  uint32_t ooo = cnt_take(&c.ooo);
  uint32_t idr = cnt_take(&c.idr);
  uint32_t bytes = cnt_take(&c.bytes);
  uint32_t dec_err = cnt_take(&c.dec_err);
  uint32_t dec_noout = cnt_take(&c.dec_noout);
  uint32_t dropped = cnt_take(&c.dropped);
  uint32_t shown = cnt_take(&c.shown);
  uint32_t poor = cnt_take(&c.poor);
  uint32_t aud_pkts = cnt_take(&c.aud_pkts);
  uint32_t aud_err = cnt_take(&c.aud_err);
  acc_snap_t rx = acc_take(&c.rx_us);
  acc_snap_t queue = acc_take(&c.queue_us);
  acc_snap_t host = acc_take(&c.host_us);
  acc_snap_t dec = acc_take(&c.dec_us);
  acc_snap_t hold = acc_take(&c.hold);
  acc_snap_t render = acc_take(&c.render_us);
  acc_snap_t swap = acc_take(&c.swap_us);
  acc_snap_t r2p = acc_take(&c.r2p_us);
  acc_snap_t aud_out = acc_take(&c.aud_out_us);
  acc_snap_t aud_buf = acc_take(&c.aud_buf_us);
  uint32_t aud_underrun = cnt_take(&c.aud_underrun);
  uint32_t aud_skip_us = cnt_take(&c.aud_skip_us);
  uint32_t replaced = cnt_take(&c.replaced);
  uint32_t idle = cnt_take(&c.idle);
  acc_snap_t qd = acc_take(&c.queue_depth);
  uint32_t late = cnt_take(&c.late);
  acc_snap_t budget = acc_take(&c.budget_us);
  uint32_t pull_try = cnt_take(&c.pull_try);
  uint32_t pull_got = cnt_take(&c.pull_got);
  acc_snap_t aud_target = acc_take(&c.aud_target_us);
  uint32_t late_hidden = cnt_take(&c.late_hidden);
  acc_snap_t aud_wait = acc_take(&c.aud_wait_us);
  uint32_t host_min = min_take(&c.host_min_us);
  acc_snap_t fbytes = acc_take(&c.fbytes);
  uint32_t rate_bytes = cnt_take(&c.rate_bytes);
  uint32_t rate_us = cnt_take(&c.rate_us);
  uint32_t rx_rate_kbps = rate_us ? (uint32_t)((uint64_t)rate_bytes * 8000u / rate_us) : 0;
  acc_snap_t pc_int = acc_take(&c.pc_int_us);
  uint32_t pc_int_over = cnt_take(&c.pc_int_over);
  acc_snap_t net_jit = acc_take(&c.net_jit_us);
  acc_snap_t in_gap = acc_take(&c.in_gap_us);
  acc_snap_t in_proc = acc_take(&c.in_proc_us);
  acc_snap_t in_wire = acc_take(&c.in_wire_us);
  uint32_t new_vis = cnt_take(&c.new_vis);
  uint32_t superseded = cnt_take(&c.superseded);
  uint32_t no_new = (uint32_t)vblanks > new_vis ? (uint32_t)vblanks - new_vis : 0;
  uint32_t late_arr = cnt_take(&c.late_arr);
  uint32_t stall_ms = cnt_take(&c.stall_max_ms);

  uint32_t slack_p10, slack_p50, r2p_p50, r2p_p95;
  take_percentiles(slack_sec, SLACK_SEC_BUCKETS, SLACK_SEC_STEP_US, 10, &slack_p10, 50, &slack_p50);
  take_percentiles(r2p_sec, R2P_SEC_BUCKETS, 1000, 50, &r2p_p50, 95, &r2p_p95);

  // In-game presses (press_meter.h)
  uint32_t press_n = 0, press_avg_us = 0;
  take_presses(&press_n, &press_avg_us);
  press_counters pc;
  press_meter_counters(&pc);
  uint32_t presses = pc.presses >= press_prev.presses ? pc.presses - press_prev.presses : pc.presses;
  press_prev = pc;
  sess_presses = pc.presses;

  // CPU time of the stream's threads
  uint32_t cpu_us[TS_COUNT], preempt[TS_COUNT];
  thread_stats_sample(cpu_us, preempt);

  uint32_t mark = take_marker();

  SceDateTime clock_now;
  sceRtcGetCurrentClockLocalTime(&clock_now);

  uint32_t win_ms = (uint32_t)(win_us / 1000);
  uint32_t kbps = win_ms ? (uint32_t)(((uint64_t)bytes * 8) / win_ms) : 0;
  uint32_t rtt = 0, rtt_var = 0;
  if (!LiGetEstimatedRttInfo(&rtt, &rtt_var)) {
    rtt = 0;
    rtt_var = 0;
  }
  int pend_vid = LiGetPendingVideoFrames();
  int pend_aud = LiGetPendingAudioFrames();
  int cpu = scePowerGetArmClockFrequency();
  int gpu = scePowerGetGpuClockFrequency();
  /* Plain counters written by the video receive thread: a second's delta is
   * enough even if a read lands between two increments. */
  RTP_VIDEO_STATS rtp = *LiGetRTPVideoStats();
  uint32_t fec_saved = rtp.packetCountFecRecovered - rtp_prev.packetCountFecRecovered;
  uint32_t fec_failed = rtp.packetCountFecFailed - rtp_prev.packetCountFecFailed;
  uint32_t pkt_ooo = rtp.packetCountOOS - rtp_prev.packetCountOOS;
  uint32_t reorder_held = rtp.packetCountHeldForReorder - rtp_prev.packetCountHeldForReorder;
  uint32_t reorder_saved = rtp.frameCountReorderRescued - rtp_prev.frameCountReorderRescued;
  uint32_t pkts = rtp.packetCountReceived - rtp_prev.packetCountReceived;
  uint32_t pkt_gaps = rtp.packetCountSeqGap - rtp_prev.packetCountSeqGap;
  uint32_t pkt_late = rtp.packetCountSeqLate - rtp_prev.packetCountSeqLate;
  rtp_prev = rtp;
  SceNetCtlInfo net;
  int wifi_pct = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &net) >= 0 ? (int)net.rssi_percentage : -1;
  int wifi_dbm = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_DBM, &net) >= 0 ? (int)net.rssi_dbm : WIFI_DBM_UNKNOWN;

  s_min.seconds++;
  s_min.shown += shown;
  s_min.recv += recv;
  s_min.lost += lost;
  s_min.idr += idr;
  s_min.dec_err += dec_err;
  s_min.late += late;
  s_min.aud_underrun += aud_underrun;
  s_min.poor_s += poor ? 1 : 0;
  s_min.kbps += kbps;
  s_min.rtt += rtt;
  s_min.host_us += host.avg;
  sess_host_sum += (uint64_t)host.avg * host.n;
  sess_host_n += host.n;
  s_min.dec_us += dec.avg;
  s_min.r2p_us += r2p.avg;
  if (r2p.max > s_min.r2p_max_us)
    s_min.r2p_max_us = r2p.max;
  if (wifi_pct >= 0 && wifi_pct < s_min.wifi_min)
    s_min.wifi_min = wifi_pct;
  s_min.pkts += pkts;
  s_min.pkt_lost += pkt_gaps >= pkt_late ? pkt_gaps - pkt_late : 0;
  s_min.presses += presses;
  s_min.press_n += press_n;
  s_min.press_us += (uint64_t)press_avg_us * press_n;
  if (s_min.seconds >= 60)
    minute_log("last");

  /* One CSV line: integers only (and the clock), so no decimal-separator issue
   * in Excel. */
  char line[2048];
  int len = snprintf(line, sizeof(line),
           "%u;%u;%d;%u;%u;%u;%u;%u;%u;%u;%u;%u;"
           "%u;%u;%u;%u;%u;%u;"
           "%u;%u;%u;%u;%u;%u;"
           "%u;%u;%u;%u;%u;%u;%u;"
           "%d;%d;%u;%u;%u;%u;%d;%d;"
           "%u;%u;%u;%u;%u;%u;%u;%u;"
           "%u;%u;%u;%u;%u;%d;"
           "%u;%u;%u;%u;%u;%u;"
           "%u;%u;",
           (unsigned)(t_us / 1000), win_ms, vblanks,
           recv, shown, lost, dropped, idr, dec_err, dec_noout, ooo, kbps,
           rx.avg, rx.max, queue.avg, queue.max, host.avg, host.max,
           dec.avg, dec.max, hold.avg_x100, hold.max, render.avg, render.max,
           swap.avg, swap.max, r2p.avg, r2p.max, rtt, rtt_var, poor,
           pend_vid, pend_aud, aud_pkts, aud_err, aud_out.avg, aud_out.max, cpu, gpu,
           aud_buf.avg, aud_buf.max, aud_underrun, aud_skip_us, replaced, idle, qd.avg_x100, qd.max,
           late, budget.avg, pull_try, pull_got, aud_target.avg, wifi_pct,
           0u, fec_saved, fec_failed, pkt_ooo, reorder_held, reorder_saved,
           late_hidden, aud_wait.max);
  if (len > 0 && (size_t)len < sizeof(line))
    len += snprintf(line + len, sizeof(line) - len,
                    "%u;%u;%u;%u;%u;%u;"
                    "%u;%u;%u;%u;%u;%u;%u;"
                    "%u;%u;%u;%u;%u;%u;"
                    "%u;%u;%u;",
                    host_min, r2p_p50, r2p_p95, fbytes.avg, fbytes.max, rx_rate_kbps,
                    pc_int.max, pc_int_over, net_jit.avg, net_jit.max, pkts, pkt_gaps, pkt_late,
                    in_proc.n, in_proc.avg, in_proc.max, in_wire.avg, in_wire.max, in_gap.max,
                    presses, press_n, press_avg_us);
  if (len > 0 && (size_t)len < sizeof(line))
    len += snprintf(line + len, sizeof(line) - len, "%u;%u;%u;%u;%u;%d;%u;%u;%d;",
                    new_vis, no_new, superseded, slack_p10, slack_p50, wifi_dbm, stall_ms,
                    late_arr, frame_trace_active() ? 1 : 0);
  for (int i = 0; i < TS_COUNT && len > 0 && (size_t)len < sizeof(line); i++)
    len += snprintf(line + len, sizeof(line) - len, "%u;", (unsigned)cpu_us[i]);
  for (int i = 0; i < TS_COUNT && len > 0 && (size_t)len < sizeof(line); i++)
    len += snprintf(line + len, sizeof(line) - len, "%u;", (unsigned)preempt[i]);
  if (len > 0 && (size_t)len < sizeof(line))
    snprintf(line + len, sizeof(line) - len, "%u;%02d:%02d:%02d\n", (unsigned)mark,
             clock_now.hour, clock_now.minute, clock_now.second);
  write_fd(s_fd, line);

  sess_ms += win_ms;
  sess_vblanks += (uint32_t)vblanks;
  sess_late_arr += late_arr;
  sess_new_vis += new_vis;
  sess_superseded += superseded;
  sess_shown += shown;
  sess_lost += lost;
  sess_r2p_sum += (uint64_t)r2p.avg * r2p.n;
  sess_r2p_n += r2p.n;

  add_played(win_ms, shown, lost, (uint64_t)r2p.avg * r2p.n, r2p.n, bytes, wifi_pct, aud_underrun);
  const overlay_figures figures = {
    .fps = win_ms ? (shown * 1000u + win_ms / 2) / win_ms : 0, .r2p_us = r2p.avg, .kbps = kbps, .rtt_ms = rtt,
    .rtt_var_ms = rtt_var, .decode_us = dec.avg, .draw_us = render.avg, .lost = (uint32_t)play_lost,
    .late = (uint32_t)sess_late_arr, .signal = wifi_pct};
  update_overlay(&figures);
}

/* What the test of an option compares (option_test.c), copied once a second for
 * the menus' thread: these counters are 64 bits wide, a write takes two steps. */
static pthread_mutex_t totals_lock = PTHREAD_MUTEX_INITIALIZER;
static stream_totals totals;

bool stream_stats_totals(stream_totals *out) {
  pthread_mutex_lock(&totals_lock);
  *out = totals;
  pthread_mutex_unlock(&totals_lock);
  return s_running && out->ms > 0;
}

static void copy_totals(void) {
  pthread_mutex_lock(&totals_lock);
  totals = (stream_totals){sess_ms, sess_new_vis, sess_r2p_sum, sess_r2p_n};
  pthread_mutex_unlock(&totals_lock);
}

/* Wakes up every second (in 100 ms steps so the session can stop quickly) and
 * counts the screen refreshes (vblanks) elapsed since the previous window.
 * A pthread, since it calls into moonlight-common-c, whose locks are pthread
 * ones (dubleyu/vita-moonlight-relay saw crashes when kernel threads did). */
static void *stats_thread_main(void *argp) {
  thread_place(0, CORE_UI);
  uint64_t t_start = sceKernelGetProcessTimeWide();
  uint64_t t_prev = t_start;
  int vc_prev = sceDisplayGetVcount();

  open_session_files();        /* here and not at the start of the stream, which would wait for them */
  prune_session_files(s_dir);

  while (s_running) {
    uint64_t target = t_prev + 1000000;
    while (s_running) {
      uint64_t now = sceKernelGetProcessTimeWide();
      if (now >= target)
        break;
      uint64_t rem = target - now;
      sceKernelDelayThread(rem > 100000 ? 100000 : (SceUInt)rem);
    }
    if (!s_running)
      break;

    uint64_t now = sceKernelGetProcessTimeWide();
    int vc = sceDisplayGetVcount();
    /* The count wraps at 16 bits (every 65536 refreshes, about 18 min 13 s:
     * seen as -65476 in sessions of 1.0.0-beta.11). */
    emit_second(now - t_start, now - t_prev, (vc - vc_prev) & 0xFFFF);
    copy_totals();
    latency_test_poll();   /* a press-to-picture test that just ended: its result file */
    frame_trace_poll();    /* the finished lines of a frame trace */
    t_prev = now;
    vc_prev = vc;
  }
  return NULL;
}

/* ---- session ---- */

/* Called when the video decoder is set up (start of a stream) and torn down. */
void stream_stats_session_start(int width, int height, int fps, uint32_t refresh_us) {
  if (s_running)
    stream_stats_session_end();

  memset(&c, 0, sizeof(c));
  c.host_min_us = UINT32_MAX;
  memset(r2p_sec, 0, sizeof(r2p_sec));
  memset(slack_sec, 0, sizeof(slack_sec));
  sess_host_sum = sess_host_n = 0;
  sess_ms = sess_shown = sess_lost = sess_r2p_sum = sess_r2p_n = 0;
  sess_vblanks = sess_new_vis = sess_superseded = 0;
  copy_totals();
  sess_late_arr = 0;
  s_summary_at = 0;
  sess_presses = sess_samples = sess_clean = 0;
  sess_stalls = sess_stall_ms = sess_stall_lost = sess_stall_max_ms = 0;
  play_ms = play_shown = play_r2p_sum = play_r2p_n = play_bytes = play_lost = play_signal_sum = play_signal_n = 0;
  play_seconds = play_held = 0;
  battery_used = 0;
  battery_known = scePowerGetBatteryLifePercent() > 0;
  battery_count_from_now();
  play_cuts = play_cut_ms = 0;
  play_sound = mark_sound = 0;
  play_sound_known = config.low_latency_audio;
  play_mark_count = 0;
  cut_seen = '.';
  s_paused = false;
  sessions_stream_begin();
  hist_reset(&h_r2p);
  hist_reset(&h_interval);
  hist_reset(&h_decode);
  hist_reset(&h_input);
  hist_reset(&h_press_first);
  hist_reset(&h_press_shown);
  hist_reset(&h_press_react);
  hist_reset(&h_slack);
  last_flip_visible_us = 0;
  stall_prev_receive_us = 0;
  s_half_refresh_us = (refresh_us ? refresh_us : 16683) / 2;
  memset(&press_prev, 0, sizeof(press_prev));
  marks_written = 0;
  press_meter_session_start();
  last_visible_us = 0;
  interval_over = 0;
  last_pts_us = last_receive_us = 0;
  sceRtcGetCurrentClockLocalTime(&s_start_time);
  s_start_us = sceKernelGetProcessTimeWide();
  s_start_li_us = LiGetMicroseconds();
  memset(rx_ring_us, 0, sizeof(rx_ring_us));
  for (int i = 0; i < RX_RING; i++)
    rx_ring_fn[i] = -1;
  last_frame_number = -1;
  s_overlay_valid = false;
  s_overlay_idx = 0;
  s_overlay_measured = -1;

  s_width = width;
  s_height = height;
  s_fps = fps;
  memset(&s_min, 0, sizeof(s_min));
  s_min.wifi_min = 100;
  memset(&rtp_prev, 0, sizeof(rtp_prev));
  name_session_files();
  frame_trace_session_start(s_trace_base, fps, refresh_us);
  LOGI("stats", "this stream's statistics: %s and .csv", s_info_path);

  s_running = true;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x10000);
  int err = pthread_create(&s_thread, &attr, stats_thread_main, NULL);
  pthread_attr_destroy(&attr);
  if (err != 0) {
    vita_debug_log("stream_stats: cannot create thread (%d)\n", err);
    s_running = false;
    return;
  }
  s_thread_created = true;
}

/* Cuts the file at `path` back to its first `size` bytes (the Vita's file
 * calls have no truncate: read, then written again). False if it failed, the
 * file then being as it was or, at worst, shorter. */
static bool cut_file(const char *path, uint32_t size) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return false;
  char *buf = malloc(size ? size : 1);
  int got = buf ? sceIoRead(fd, buf, size) : -1;
  sceIoClose(fd);
  if (got != (int)size) {
    free(buf);
    return false;
  }
  fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  int put = fd >= 0 ? sceIoWrite(fd, buf, size) : -1;
  if (fd >= 0)
    sceIoClose(fd);
  free(buf);
  return put == (int)size;
}

/* Percentiles of the session so far, at the end of its description file:
 * heading names the summary ("whole session", or the one written at a pause,
 * at_pause, which the next summary replaces). */
static void write_summary(const char *heading, bool at_pause) {
  if (s_summary_at > 0) {
    if (!cut_file(s_info_path, s_summary_at))
      LOGW("stats", "the summary written at the pause could not be replaced: the file has both");
    s_summary_at = 0;
  }
  SceUID fd = sceIoOpen(s_info_path, SCE_O_WRONLY | SCE_O_APPEND, 0777);
  if (fd >= 0) {
    if (at_pause) {
      SceOff end = sceIoLseek(fd, 0, SCE_SEEK_END);
      s_summary_at = end > 0 && end < 0x7FFFFFFF ? (uint32_t)end : 0;
    }
    char line[384];
    snprintf(line, sizeof(line), "\n%s, %u s (percentiles: upper bound of buckets of 0.5 / 0.25 / 0.05 ms):\n",
             heading, (unsigned)(sess_ms / 1000));
    write_fd(fd, line);
    hist_format(line, sizeof(line), "first packet -> visible (r2p)", &h_r2p);
    write_fd(fd, line);
    hist_format(line, sizeof(line), "interval between shown frames", &h_interval);
    write_fd(fd, line);
    uint32_t intervals = h_interval.n;
    snprintf(line, sizeof(line), "  %-32s %u of %u (%u.%u %%)\n", "intervals over 1.5 frame times",
             (unsigned)interval_over, (unsigned)intervals,
             (unsigned)(intervals ? (uint64_t)interval_over * 100 / intervals : 0),
             (unsigned)(intervals ? (uint64_t)interval_over * 1000 / intervals % 10 : 0));
    write_fd(fd, line);
    hist_format(line, sizeof(line), "hardware decode", &h_decode);
    write_fd(fd, line);
    snprintf(line, sizeof(line), "  %-32s %u (frames whose first packet came 35 ms or more late)\n",
             "late arrivals", (unsigned)sess_late_arr);
    write_fd(fd, line);
    // How often the controls were really read (1.7.0-rc.1): the wait between
    // a press and its reading, half an interval on average, is not in the
    // in-game delay meter (which starts at the reading).
    hist_format(line, sizeof(line), "between two controller reads", &h_input);
    write_fd(fd, line);
    // Frames on screen: refreshes with a new frame, without, flips never seen.
    uint64_t refreshes = sess_vblanks;
    uint64_t no_new = refreshes > sess_new_vis ? refreshes - sess_new_vis : 0;
    snprintf(line, sizeof(line),
             "  %-32s %u.%u a second; refreshes with no new frame %u.%u %%; flips never seen %u\n",
             "new frames on screen", (unsigned)(sess_ms ? sess_new_vis * 1000 / sess_ms : 0),
             (unsigned)(sess_ms ? sess_new_vis * 10000 / sess_ms % 10 : 0),
             (unsigned)(refreshes ? no_new * 100 / refreshes : 0),
             (unsigned)(refreshes ? no_new * 1000 / refreshes % 10 : 0), (unsigned)sess_superseded);
    write_fd(fd, line);
    uint32_t s10 = hist_percentile(&h_slack, 10), s50 = hist_percentile(&h_slack, 50);
    snprintf(line, sizeof(line), "  %-32s p10 %u.%02u ms, p50 %u.%02u ms (%u flips)\n",
             "flip -> the refresh that shows it", (unsigned)(s10 / 1000), (unsigned)(s10 % 1000 / 10),
             (unsigned)(s50 / 1000), (unsigned)(s50 % 1000 / 10), (unsigned)h_slack.n);
    write_fd(fd, line);
    snprintf(line, sizeof(line), "  %-32s %u (%u ms in all, longest %u ms, %u frames lost in them)\n",
             "stalls of 100 ms or more", (unsigned)sess_stalls, (unsigned)sess_stall_ms,
             (unsigned)sess_stall_max_ms, (unsigned)sess_stall_lost);
    write_fd(fd, line);
    press_counters pc;
    press_meter_counters(&pc);
    snprintf(line, sizeof(line),
             "\nin-game delay meter: %u presses sent, %u measured, %u reliable (in order, unambiguous, "
             "screen still); no answer within 0.4 s %u, queue full %u, answers with no press waiting %u, "
             "doubtful answers (over 200 ms on a still screen, not taken) %u, lost %u\n",
             (unsigned)sess_presses, (unsigned)sess_samples, (unsigned)sess_clean, (unsigned)pc.expired,
             (unsigned)pc.full, (unsigned)pc.unmatched, (unsigned)pc.doubtful, (unsigned)pc.lost);
    write_fd(fd, line);
    if (sess_clean > 0) {
      hist_format(line, sizeof(line), "press -> first packet", &h_press_first);
      write_fd(fd, line);
      hist_format(line, sizeof(line), "press -> visible", &h_press_shown);
      write_fd(fd, line);
      if (h_press_react.n > 0) {
        hist_format(line, sizeof(line), "PC reaction (below 0 counted as 0)", &h_press_react);
        write_fd(fd, line);
      }
    }
    // Then the log of the stream, from its launch (1.7.0-rc.1): with the
    // settings above and this summary, one file says what happened.
    write_fd(fd, "\nlog of this stream, from its launch (the whole run of VitaMoon is in logs/):\n");
    if (log_copy_session(fd) == 0)
      write_fd(fd, "(not available here: see the log of this run in logs/)\n");
    sceIoClose(fd);
  }
}

#define STARTS_MAX (64 * 1024)

/* The line of this stream in starts.csv. */
static void write_start(void) {
  if (!s_start.all || sess_ms < 10000 || !s_dir[0])
    return;
  char path[640], line[256];
  snprintf(path, sizeof(path), "%s/starts.csv", s_dir);
  SceIoStat st;
  memset(&st, 0, sizeof(st));
  bool fresh = sceIoGetstat(path, &st) < 0 || st.st_size > STARTS_MAX;
  SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | (fresh ? SCE_O_TRUNC : SCE_O_APPEND), 0777);
  if (fd < 0)
    return;
  if (fresh)
    write_fd(fd, "stream;version;away;resumed;told_before;all_ms;found_ms;started_ms;running_ms;picture_ms;seconds;"
                 "fps_x10;r2p_us;press_first_p50_us;host_us\n");
  uint32_t press = h_press_first.n ? hist_percentile(&h_press_first, 50) : 0;
  snprintf(line, sizeof(line), "%s;%s;%d;%d;%d;%u;%u;%u;%u;%u;%u;%u;%u;%u;%u\n", s_stamp, VERSION_TEXT, s_start.away,
           s_start.resumed, s_start.told_before, s_start.all, s_start.found, s_start.started, s_start.running,
           s_start.picture, (unsigned)(sess_ms / 1000), (unsigned)(sess_shown * 10000 / sess_ms),
           (unsigned)(sess_r2p_n ? sess_r2p_sum / sess_r2p_n : 0), (unsigned)(press == UINT32_MAX ? 0 : press),
           (unsigned)(sess_host_n ? sess_host_sum / sess_host_n : 0));
  write_fd(fd, line);
  sceIoClose(fd);
  s_start.all = 0;
}

void stream_stats_session_end(void) {
  bool was_running = s_running;
  /* The stream died in silence: the wait for its end was a cut as well. */
  uint64_t last_us = stall_prev_receive_us;
  if (was_running && last_us != 0 && LiGetMicroseconds() > last_us) {
    uint64_t gap_ms = (LiGetMicroseconds() - last_us) / 1000;
    note_cut(gap_ms > 10000 ? 10000 : (uint32_t)gap_ms);
    if (!s_paused && play_mark_count > 0)
      play_marks[play_mark_count - 1] = session_worse(play_marks[play_mark_count - 1], cut_seen);
  }
  s_running = false;
  if (s_thread_created) {
    pthread_join(s_thread, NULL);   /* the thread checks s_running every 100 ms */
    s_thread_created = false;
  }
  if (was_running) {
    uint32_t n, avg;
    take_presses(&n, &avg);   /* presses finished since the last second */
  }
  frame_trace_session_end();   /* a trace in progress: written to the end */
  if (s_fd >= 0) {
    sceIoClose(s_fd);
    s_fd = -1;
  }
  if (s_press_fd >= 0) {
    sceIoClose(s_press_fd);
    s_press_fd = -1;
  }
  s_overlay_valid = false;
  latency_test_poll();   /* a test stopped by the end of the stream: what it measured */
  if (was_running) {
    write_start();
    minute_log("last");
    if (sess_ms >= 1000) {
      LOGI("stats", "whole stream %u s: %.1f frames shown a second, %u lost, to screen %.1f ms on average",
           (unsigned)(sess_ms / 1000), sess_shown * 1000.0f / (float)sess_ms, (unsigned)sess_lost,
           sess_r2p_n ? (float)(sess_r2p_sum / sess_r2p_n) / 1000.0f : 0.0f);
      uint32_t in_p50 = hist_percentile(&h_input, 50), in_p95 = hist_percentile(&h_input, 95);
      if (h_input.n > 0 && in_p50 != UINT32_MAX && in_p95 != UINT32_MAX)
        LOGI("input", "controls read every %u.%u ms (median), %u.%u ms at the 95th percentile, longest %u ms: "
             "%u reads in %u s", (unsigned)(in_p50 / 1000), (unsigned)(in_p50 % 1000 / 100),
             (unsigned)(in_p95 / 1000), (unsigned)(in_p95 % 1000 / 100), (unsigned)(h_input.max / 1000),
             (unsigned)h_input.n, (unsigned)(sess_ms / 1000));
      LOGI("stats", "whole stream: %.1f new frames on screen a second, %u flips never seen, %u stalls of 100 ms "
           "or more (%u ms in all, longest %u ms, %u frames lost in them)",
           sess_new_vis * 1000.0f / (float)sess_ms, (unsigned)sess_superseded, (unsigned)sess_stalls,
           (unsigned)sess_stall_ms, (unsigned)sess_stall_max_ms, (unsigned)sess_stall_lost);
    }
  }

  /* Percentiles of the whole session, at the end of its description file, and
   * its line in the list of the sessions. */
  if (was_running && s_info_path[0])
    write_summary("whole session", false);
  if (was_running)
    save_played();
}

/* The stream is paused (Quick menu > Pause, START + L + R): the summaries are
 * written now as well (1.7.0-beta.3), as VitaMoon is often closed from the
 * library while a stream is paused, which used to lose them. The end of the
 * stream (or the next pause) writes its summary in place of this one. */
void stream_stats_on_pause(void) {
  if (!s_running || sess_ms < 1000)
    return;
  if (s_info_path[0])
    write_summary("summary at the pause (in case VitaMoon is closed while paused; replaced by the whole session's "
                  "at the end of the stream)", true);
  int used = battery_so_far();
  if (used >= 0)
    battery_used = used;
  s_paused = true;
  save_played();
  LOGI("stats", "summary written at the pause, %u s into the stream", (unsigned)(sess_ms / 1000));
}

void stream_stats_on_resume(void) {
  s_paused = false;
  battery_count_from_now();
}

void stream_stats_set_start(const start_times *t) {
  s_start = *t;
  s_start_ms = (int)t->all;
}

uint32_t stream_stats_elapsed_s(void) {
  uint64_t start = s_start_us;
  if (!s_running || start == 0)
    return 0;
  return (uint32_t)((sceKernelGetProcessTimeWide() - start) / 1000000u);
}

void stream_stats_set_app(int app_id, const char *name, const char *pc, int kbps) {
  s_asked_kbps = kbps;
  s_app_id = app_id;
  snprintf(s_app_name, sizeof(s_app_name), "%s", name);
  snprintf(s_app_pc, sizeof(s_app_pc), "%s", pc);
}

bool stream_stats_read_last(int app_id, stream_last_session *out) {
  char path[640], buf[160];
  snprintf(path, sizeof(path), "%.400s/stats/last_%d.txt", config.key_dir, app_id);
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return false;
  int n = sceIoRead(fd, buf, sizeof(buf) - 1);
  sceIoClose(fd);
  if (n <= 0)
    return false;
  buf[n] = 0;
  unsigned fps, r2p, lost, secs;
  char when[20] = "";
  if (sscanf(buf, "%u;%u;%u;%u;%19[^\n]", &fps, &r2p, &lost, &secs, when) < 4)
    return false;
  out->shown_fps_x10 = (int)fps;
  out->r2p_ms_x10 = (int)r2p;
  out->lost = lost;
  out->seconds = secs;
  snprintf(out->when, sizeof(out->when), "%s", when);
  return true;
}

void stream_stats_draw_overlay(bool full) {
  static bool measured_full = false;
  int lines = full ? OVERLAY_LINES : 1;
  if (!s_overlay_valid)
    return;
  /* The text changes once per second: measure it once, not on every frame. */
  int idx = s_overlay_idx;
  if (idx != s_overlay_measured || full != measured_full) {
    s_overlay_width = 0;
    for (int i = 0; i < lines; i++) {
      int lw = theme_text_width(TS_SMALL, s_overlay[idx][i]);
      if (lw > s_overlay_width) s_overlay_width = lw;
    }
    s_overlay_measured = idx;
    measured_full = full;
  }
  float w = s_overlay_width + 28, h = 30 + (lines - 1) * 20, x = 960 - 16 - w, y = 14;
  theme_rounded_rect(x, y, w, h, full ? 12 : 15, theme_alpha(TH_PANEL, 205));
  for (int i = 0; i < lines; i++)
    theme_text(x + 14, y + 20 + i * 20, i == 0 ? TH_TEXT : TH_TEXT2, TS_SMALL, s_overlay[idx][i]);
}
