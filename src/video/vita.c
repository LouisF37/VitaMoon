/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2016 Ilya Zhuravlev
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#include "../video.h"
#include "../config.h"
#include "../debug.h"
#include "../gui/guilib.h"
#include "../input/vita.h"
#include "vita.h"
#include "sps.h"
#include "stream_stats.h"
#include "adaptive_logic.h"
#include "latency_test.h"
#include "press_meter.h"
#include "thread_stats.h"
#include "frame_trace.h"
#include "net_indicator_logic.h"
#include "picture_clock.h"
#include "../gui/gamesay.h"
#include "../connection_overlay.h"
#include "../keyboardsystem.h"
#include "../option_test.h"
#include "scan_out.h"
#include "../gui/netwarn.h"
#include "../thread_policy.h"

#include <Limelight.h>

#include <stdbool.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/display.h>
#include <psp2/videodec.h>
#include "../gui/quickmenu.h"
#include <vita2d.h>
#include "vita2d_smoothing.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#include "../log.h"
#define printf vita_debug_log

extern double_click_tracker dc_tracker;

void draw_streaming(vita2d_texture *frame_texture);
void draw_fps();
static void draw_indicators(bool new_picture);
static void redraw_for_warning(void);

enum {
  VITA_VIDEO_INIT_OK                    = 0,
  VITA_VIDEO_ERROR_NO_MEM               = 0x80010001,
  VITA_VIDEO_ERROR_INIT_LIB             = 0x80010002,
  VITA_VIDEO_ERROR_QUERY_DEC_MEMSIZE    = 0x80010003,
  VITA_VIDEO_ERROR_ALLOC_MEM            = 0x80010004,
  VITA_VIDEO_ERROR_GET_MEMBASE          = 0x80010005,
  VITA_VIDEO_ERROR_CREATE_DEC           = 0x80010006,
  VITA_VIDEO_ERROR_CREATE_DISPLAY       = 0x80010007,
};

#define DECODER_BUFFER_SIZE (128 * 1024)

#define AV_INPUT_BUFFER_PADDING_SIZE 64
#define SPS_GROWTH_MAX GS_SPS_MAX_REWRITE  /* a rewritten SPS grows by less than this */

static char* decoder_buffer = NULL;

static size_t decoder_buffer_size = 0;

enum {
  SCREEN_WIDTH = 960,
  SCREEN_HEIGHT = 544,
  LINE_SIZE = 960,
  FRAMEBUFFER_SIZE = 2 * 1024 * 1024,
  FRAMEBUFFER_ALIGNMENT = 256 * 1024
};

enum VideoStatus {
  NOT_INIT,
  INIT_GS,
  INIT_FRAMEBUFFER,
  INIT_AVC_LIB,
  INIT_DECODER_MEMBLOCK,
  INIT_AVC_DEC,
};

enum VideoStatus video_status = NOT_INIT;

/*
 * Frames are decoded on moonlight-common-c's VideoDec thread (no
 * CAPABILITY_DIRECT_SUBMIT): the VideoRecv thread only reads the network, so a
 * slow decode or draw never leaves packets waiting in the socket. Both forks
 * this was taken from measured the receive path this way on a Vita
 * (dubleyu/vita-moonlight-relay, juanjsebgarcia/vita-moonlight).
 *
 * Display modes (setting "Display mode"):
 *   LOW_LATENCY the decode thread only decodes; a display thread draws the
 *               newest decoded frame as soon as it is ready (older ones are
 *               skipped).
 *   SMOOTH      the display thread shows exactly one frame per screen refresh,
 *               oldest first, so bursts of frames are spread out instead of
 *               overwriting each other.
 *
 * (A third one, Paced, showed each frame at the cadence the PC captured it. It
 * was measured once, brought nothing, and was removed in 2.0.0-rc.4.)
 *
 * SMOOTH draws "just in time": after each vertical blank the thread
 * sleeps until only the time needed to draw remains before the next one, and
 * only then picks the frame. A frame that arrives during most of a refresh is
 * still shown at the end of that same refresh, instead of waiting a whole extra
 * one. The time kept for drawing (the budget) follows the measured cost.
 *
 * With "Fast colour decoding" the decoder writes YUV (NV21) instead of RGBA and
 * the GPU converts it while drawing: measured on a Vita by
 * juanjsebgarcia/vita-moonlight, hardware decode 4.6 -> 2.4 ms per frame.
 *
 * Buffer flips are always queued for the next vertical blank
 * (SCE_DISPLAY_SETBUF_NEXTFRAME in vita2d), so no mode tears.
 *
 * Decoded frames go into a small pool of textures ("slots") so that the decoder
 * never writes into the texture being drawn.
 */
#define VIDEO_SLOTS 3
#define DIRECT_SLOTS 4            /* one more: the screen reads one of them */
#define SMOOTH_BACKLOG_LIMIT 20   /* refreshes in a row with 2+ frames waiting before one is dropped */

/* Just-in-time drawing (SMOOTH): time kept before the vertical blank. */
#define LATCH_BUDGET_MIN_US   3500
#define LATCH_BUDGET_MAX_US   12000
#define LATCH_MARGIN_START_US 2000
#define LATCH_MARGIN_MIN_US   1500
#define LATCH_MARGIN_MAX_US   5000
#define LATCH_BUDGET_MENU_US  15000  /* quick menu open: drawn 1.7 ms after the blank */
#define FLIP_GUARD_US         400    /* a flip queued this close to the blank counts as late */

/* vita2d has 3 screen buffers: a third draw inside one refresh would go into
 * the buffer still on screen. */
#define MAX_DRAWS_PER_REFRESH 2

enum { SLOT_FREE, SLOT_DECODING, SLOT_READY, SLOT_DRAWING, SLOT_ON_SCREEN };

typedef struct {
  vita2d_texture *tex;
  vita2d_texture other;  /* the same memory read as the other format (direct display) */
  bool yuv;              /* what the decoder wrote in it */
  int state;
  int frame_number;
  uint64_t receive_us;   /* first packet of that frame, for latency statistics */
  uint32_t seq;          /* order in which frames became ready */
  uint32_t gen;          /* decodes into this slot: its picture is unchanged while it stays */
} video_slot;

/* When the PC captured each recent frame, by frame number. */
#define PTS_RING 64
static uint64_t pts_ring[PTS_RING];

/* Advanced > Direct display (2.1), on trial: the decoder writes RGBA into a
 * buffer of the size of the screen, which is given to the screen as it is, for
 * its next refresh. No drawing: the picture is chosen about 2 ms before the
 * refresh instead of 7, and the graphics chip rests. Idea of GreenVita. Only for
 * the Smooth display in 960 x 544, and only while nothing is written over the
 * game: otherwise that picture is drawn as usual. The three-buffer rule above
 * becomes scan_out.h. The option can change during a stream (option_test.c) when
 * the stream began with room for it (direct_ready). */
#define DIRECT_BUDGET_START_US 2000
#define DIRECT_BUDGET_MIN_US   1500
#define DIRECT_BUDGET_MAX_US   4000
static bool direct_ready = false;                  /* the fourth buffer is there, the sizes suit */
static volatile bool direct_wanted = false, direct_refused = false;
static scan_out scan;                              /* under slot_mutex */
static uint32_t direct_shown = 0, direct_drawn = 0, direct_late = 0, direct_errors = 0;
static void direct_leave_screen(void);
static void note_picture(uint64_t now);

static video_slot slots[DIRECT_SLOTS];
static int slot_count = 0;
static int display_mode = DISPLAY_MODE_SMOOTH;
/* Fixed for a stream at setup, as the textures are created for one format. */
static bool decode_yuv = false;
static uint32_t ready_seq = 0;
static SceUID slot_mutex = -1;   /* protects slot states */
static SceUID ready_sema = -1;   /* LOW_LATENCY: signalled when a frame is ready */
static SceUID draw_mutex = -1;   /* held while a stream frame is drawn (every mode) */
static SceUID display_thread = -1;
static volatile bool display_running = false;

/* Screen timing. The thread that waits for the vertical blank stores when it
 * happened (low 32 bits of the microsecond clock: only differences are used). */
static uint32_t refresh_period_us = 16683;
static volatile uint32_t last_vblank_lo = 0;
static volatile uint32_t vblank_count = 0;
static SceUID vblank_thread = -1;
static volatile bool vblank_running = false;

/* Decoder bookkeeping (receive thread only). hold = pictures still inside. */
static uint32_t dec_fed = 0;
static uint32_t dec_handed = 0;
static uint32_t pull_floor = 0;
static uint32_t pull_base = 0;
static bool pull_base_set = false;
static bool pull_disabled = false;
static uint64_t pull_floor_change_us = 0;
#define PULL_FLOOR_DECAY_US 3000000

/* moonlight-common-c (third_party/patches, 0005): how many complete frames may
 * wait for the decoder. 60 instead of its 15 since 1.7 (a test of the 1.6
 * betas, T6): the frames of a Wi-Fi freeze, arriving together, are no longer
 * thrown away by an overflow, which then waits for a key frame. */
int LiVitaDecodeQueueSize(void) {
  return 60;
}

/* moonlight-common-c (third_party/patches, 0006): Settings > Keep going after
 * a loss. */
bool LiVitaContinueOnLoss(void) {
  return config.continue_on_loss;
}

/* ... (0009): Settings > Advanced > Tasks at rest. */
bool LiVitaKernelWaits(void) {
  return config.kernel_waits;
}

/* The stronger catch-up (a test of 1.6.0-beta.4 to 1.7.0-beta.3, T5: an
 * empty answer of the catch-up asked again a little later) was removed in
 * beta.4: no measurable gain, and the two-step decoder reads its pictures
 * itself. */

/* Frame number of each frame fed to the decoder, by feeding count: the decoder
 * hands pictures back in the order it was fed (Sunshine sends no B-frames), so
 * the n-th picture out is the n-th frame in. This order is checked against the
 * timestamps (order_checked, order_mismatch, logged at the end of the stream),
 * and it names the picture when its timestamp cannot be trusted. Receive
 * thread only. (1.7.0-beta.1 also fed frames without timestamps, a test, T8,
 * that changed nothing: removed in beta.2.) */
#define FED_RING 64
static int fed_ring[FED_RING];
static uint32_t order_checked = 0;
static uint32_t order_mismatch = 0;

/* Advanced > Spaced decoder calls (a test of 1.7.0-beta.1, T9; on by default
 * since beta.2): a frame is fed at least SPACING_MIN_US after the start of the
 * previous feed, unless SPACING_SKIP_QUEUE frames or more wait. In the 1.6
 * traces, feeds closer than 8 ms gave no picture 7 to 10 % of the time (0 to
 * 1 % from 9 ms), and each of these leaves one picture more inside the
 * decoder; with the spacing the decoder kept 2.1 pictures instead of 3.2 and
 * the Vita side was 17 to 20 ms shorter, as smooth. Gaps and empty answers are
 * counted in every stream (gap_calls, gap_empty: [0] closer than 8 ms, [1] the
 * others). */
#define SPACING_MIN_US     10000
#define SPACING_SKIP_QUEUE 3
#define SPACING_CLOSE_US   8000
static uint64_t last_feed_us = 0;
static uint32_t spacing_waits = 0;
static uint64_t spacing_wait_total_us = 0;
static uint32_t gap_calls[2], gap_empty[2];

/* Tests (beta) > Two-step decoder (T12, 1.7.0-beta.2). The decoder is set up
 * through the firmware's internal calls, as OpenNOW-vita, VitaIPTV and
 * FFmpeg-vita do: sceVideodecSetConfigInternal(2) and decode mode 0x80 ("hand
 * pictures out as they are ready", VitaIPTV's notes), its working memory in
 * video memory handed to the codec engine. A frame then goes in with one call
 * (sceAvcdecDecodeAuInternal) and a ready picture comes out with another
 * (sceAvcdecDecodeGetPictureWithWorkPictureInternal). The second one is asked
 * again every TWO_STEP_POLL_US, up to TWO_STEP_POLL_MAX_US after the feed: a
 * picture finished between two arrivals leaves at once instead of with the
 * next frame. The decoder catch-up (empty calls of the usual decoder) is not
 * used then. If a step of the set-up is refused, the usual decoder is set up
 * instead and the log says which step.
 *
 * 1.7.0-beta.3, from the frame trace of 13/12: a picture leaves 10.7 ms after
 * its feed (median; 99 % before 13 ms), while beta.2 stopped reading as soon
 * as the next frame waited, which it does 9.7 ms after the feed (the spacing):
 * the picture then left with the next feed and was overwritten by the next
 * picture, never shown (10 to 14 % of the frames). Now the reads go on while
 * the next frame waits, until this call has a picture; they stop early only
 * when TWO_STEP_QUEUE_STOP frames wait and the decoder holds fewer than
 * TWO_STEP_MAX_AHEAD. That keeps the decoder at most TWO_STEP_MAX_AHEAD frames
 * ahead after a Wi-Fi freeze, the rest waiting in moonlight-common-c's queue.
 * The reads came every 1.9 ms with a 1 ms wait asked: the wait is now 0.5 ms,
 * and the log gives the real interval.
 *
 * The decoder's "work picture" is left empty, as every other project does.
 * Beta.2 gave it a spare texture for the first 600 reads of each stream (the
 * probe of the work picture): nothing ever came out (12 and 13/12), so the
 * probe was removed in beta.3.
 *
 * The vita-headers do not declare these calls; libSceVideodec_stub has them
 * (SceVideodecUser), and libSceCodecEngine_stub the codec engine's, which is
 * how VitaIPTV links them. The prototypes are VitaIPTV's (src/tsplayer.c). */
typedef struct {
  SceAvcdecBuf memBuf;
  SceUID memBufUid;
  SceUIntVAddr vaContext;
  SceUInt32 contextSize;
  /* OpenNOW-vita describes the same structure as 24 reserved bytes, then the
   * address and the size: tried second, if the first layout is refused. */
  SceUInt32 pad;
  SceUIntVAddr vaContextAt24;
  SceUInt32 contextSizeAt28;
} two_step_lib_ctrl;

int sceVideodecSetConfigInternal(SceVideodecType type, SceInt32 cfg);
int sceAvcdecSetDecodeMode(SceVideodecType type, SceInt32 mode);
int sceVideodecQueryMemSizeInternal(SceVideodecType type, SceVideodecQueryInitInfo *query, SceUInt32 *size);
int sceAvcdecQueryDecoderMemSizeInternal(SceVideodecType type, SceAvcdecQueryDecoderInfo *query,
                                         SceAvcdecDecoderInfo *info);
int sceVideodecInitLibraryWithUnmapMemInternal(SceVideodecType type, two_step_lib_ctrl *ctrl,
                                               SceVideodecQueryInitInfo *query);
int sceAvcdecCreateDecoderInternal(SceVideodecType type, SceAvcdecCtrl *decoder, SceAvcdecQueryDecoderInfo *query);
int sceAvcdecDecodeAuInternal(SceAvcdecCtrl *decoder, SceAvcdecAu *au, SceInt32 *state);
int sceAvcdecDecodeGetPictureWithWorkPictureInternal(SceAvcdecCtrl *decoder, SceAvcdecArrayPicture *pictures,
                                                      SceAvcdecArrayPicture *work, SceInt32 *state);
SceUID sceCodecEngineOpenUnmapMemBlock(void *base, SceSize size);
int sceCodecEngineCloseUnmapMemBlock(SceUID uid);
SceUIntVAddr sceCodecEngineAllocMemoryFromUnmapMemBlock(SceUID uid, SceUInt32 size, SceUInt32 align);
int sceCodecEngineFreeMemoryFromUnmapMemBlock(SceUID uid, SceUIntVAddr addr);

#define TWO_STEP_CONFIG         2
#define TWO_STEP_DECODE_MODE    0x80
#define TWO_STEP_POLL_US        500
#define TWO_STEP_POLL_MAX_US    13000   /* 99 % of the pictures are out by then (trace of 13/12) */
#define TWO_STEP_QUEUE_STOP     3       /* frames waiting: stop waiting for the picture (as the spacing does) */
#define TWO_STEP_MAX_AHEAD      3       /* ... unless the decoder already holds this many */
#define TWO_STEP_ES_FULL        0x8062000Au   /* the decoder has no room for the frame yet */
#define TWO_STEP_ES_INVALID     0x8062000Du   /* seen by VitaIPTV on frames that decoded fine */
static bool two_step = false;            /* this stream's decoder came from the internal calls */
static bool two_step_used_this_run = false;  /* the internal settings were sent since VitaMoon started */
static SceInt32 two_step_state = 0;      /* the int both internal decode calls share */
static SceUID two_step_cdram = -1;       /* the codec engine's working memory */
static SceUID two_step_unmap = -1;
static SceUIntVAddr two_step_vaddr = 0;
static uint32_t ts_at_once, ts_polled, ts_polls, ts_none, ts_full, ts_invalid;
static uint32_t ts_waited, ts_capped;    /* reads that went on while the next frame waited; with the decoder full */
static uint64_t ts_poll_us_total, ts_read_us_total;

/* The decoder's signal (two_step_feed). */
static bool signal_on = false;
static volatile bool signal_wanted = false, signal_refused = false;
static uint32_t sig_waits, sig_there, sig_ran_out;
static uint64_t sig_us_total;

/* The press-to-picture test. Receive thread only. */
static uint16_t host_ring[PTS_RING];     /* the PC's time for each recent frame, 0.1 ms */
static int sps_refs_logged = -2;         /* reference frames of the stream's SPS, once logged */

/* Tests (beta) > Show frames at once (Low latency display only). */
static bool immediate_flip = false;
static bool immediate_failed_logged = false;

SceAvcdecCtrl *decoder = NULL;
SceUID displayblock = -1;
SceUID decoderblock = -1;
SceVideodecQueryInitInfoHwAvcdec *init = NULL;
SceAvcdecQueryDecoderInfo *decoder_info = NULL;

//static unsigned numframes;
static bool active_video_thread = true;

/* General > Connection warning (net_indicator_logic.h). net_poor is set by
 * moonlight-common-c's callback, the rest belongs to the display thread. */
static volatile bool net_poor = false;
static volatile bool net_reset = true;     /* a stream starts or resumes */
static ni_state net_state;
static ni_view net_drawn;                  /* what the last flip showed */
static uint64_t last_picture_us = 0;       /* the last new picture drawn */
static volatile uint32_t last_picture_ms = 0;   /* ... for the other threads; 0: none since the start or the resume */
static int last_drawn_slot = -1;           /* its slot, and the slot's gen then */
static uint32_t last_drawn_gen = 0;

/* Quick menu > Display: Smooth or Low latency, switched by the display thread. */
static volatile int pending_display_mode = -1;

/* Late frames (adaptive_logic.h), counted for the statistics by the decode
 * thread. The Adaptive Smooth test of 1.7.0-beta.4 used them; removed in rc.1. */
static adapt_arrivals adapt_arr;               /* decode thread */

typedef struct {
  unsigned int texture_width;
  unsigned int texture_height;
  float origin_x;
  float origin_y;
  float region_x1;
  float region_y1;
  float region_x2;
  float region_y2;
} image_scaling_settings;

static image_scaling_settings image_scaling = {0};

void update_scaling_settings(int width, int height) {
  image_scaling.texture_width = SCREEN_WIDTH;
  image_scaling.texture_height = SCREEN_HEIGHT;
  image_scaling.origin_x = 0;
  image_scaling.origin_y = 0;
  image_scaling.region_x1 = 0;
  image_scaling.region_y1 = 0;
  image_scaling.region_x2 = image_scaling.texture_width;
  image_scaling.region_y2 = image_scaling.texture_height;

  double scaled_width = (double) SCREEN_HEIGHT * width / height;
  double scaled_height = (double) SCREEN_WIDTH * height / width;

  if (SCREEN_WIDTH * height == SCREEN_HEIGHT * width) {
    // streaming resolution ratio matches Vita's screen ratio
    // use default setting
  } else if (SCREEN_WIDTH * height > SCREEN_HEIGHT * width) {
    // host ratio example: 4:3, 16:10
    // Vita ratio range: 2:16 (64 x 544) - native (960 x 544)
    if (config.center_region_only) {
      image_scaling.texture_height = VITA_DECODER_RESOLUTION(scaled_height);
      image_scaling.region_y1 = VITA_DECODER_RESOLUTION((scaled_height - SCREEN_HEIGHT) / 2);
      image_scaling.region_y2 = VITA_DECODER_RESOLUTION((scaled_height + SCREEN_HEIGHT) / 2);
    } else {
      image_scaling.texture_width = VITA_DECODER_RESOLUTION(scaled_width);
      image_scaling.region_x2 = VITA_DECODER_RESOLUTION(scaled_width);
      image_scaling.origin_x = round((double) (SCREEN_WIDTH - image_scaling.texture_width) / 2);
    }
  } else {
    // host ratio example: 16:9, 21:9, 32:9
    // Vita ratio range: native (960 x 544) - 15:1 (960 x 64)
    if (config.center_region_only) {
      image_scaling.texture_width = VITA_DECODER_RESOLUTION(scaled_width);
      image_scaling.region_x1 = VITA_DECODER_RESOLUTION((scaled_width - SCREEN_WIDTH) / 2);
      image_scaling.region_x2 = VITA_DECODER_RESOLUTION((scaled_width + SCREEN_WIDTH) / 2);
    } else {
      image_scaling.texture_height = VITA_DECODER_RESOLUTION(scaled_height);
      image_scaling.region_y2 = VITA_DECODER_RESOLUTION(scaled_height);
      image_scaling.origin_y = round((double) (SCREEN_HEIGHT - image_scaling.texture_height) / 2);
    }
  }

  printf("update_scaling_settings: width = %u\n", width);
  printf("update_scaling_settings: height = %u\n", height);
  printf("update_scaling_settings: scaled_width = %f\n", scaled_width);
  printf("update_scaling_settings: scaled_height = %f\n", scaled_height);
  printf("update_scaling_settings: image_scaling.texture_width = %u\n", image_scaling.texture_width);
  printf("update_scaling_settings: image_scaling.texture_height = %u\n", image_scaling.texture_height);
  printf("update_scaling_settings: image_scaling.origin_x = %f\n", image_scaling.origin_x);
  printf("update_scaling_settings: image_scaling.origin_y = %f\n", image_scaling.origin_y);
  printf("update_scaling_settings: image_scaling.region_x1 = %f\n", image_scaling.region_x1);
  printf("update_scaling_settings: image_scaling.region_y1 = %f\n", image_scaling.region_y1);
  printf("update_scaling_settings: image_scaling.region_x2 = %f\n", image_scaling.region_x2);
  printf("update_scaling_settings: image_scaling.region_y2 = %f\n", image_scaling.region_y2);
}

static void display_stop(void);
static bool display_start(void);
static void vblank_clock_stop(void);
static bool vblank_clock_start(void);

/* Two-step decoder: the codec engine's working memory, once the library that
 * used it is closed (VitaIPTV's order). */
static void two_step_free_codec_memory(void) {
  if (two_step_vaddr != 0 && two_step_unmap > 0)
    sceCodecEngineFreeMemoryFromUnmapMemBlock(two_step_unmap, two_step_vaddr);
  two_step_vaddr = 0;
  if (two_step_unmap > 0)
    sceCodecEngineCloseUnmapMemBlock(two_step_unmap);
  two_step_unmap = -1;
  if (two_step_cdram >= 0)
    sceKernelFreeMemBlock(two_step_cdram);
  two_step_cdram = -1;
}

/* Undoes the decoder stages (INIT_AVC_DEC down to INIT_AVC_LIB), back to
 * INIT_FRAMEBUFFER; the decoder's memory is freed whatever stage was reached
 * (a failure between its allocations used to leave it behind). */
static void decoder_release(void) {
  if (video_status == INIT_AVC_DEC) {
    sceAvcdecDeleteDecoder(decoder);
    video_status--;
  }
  if (video_status == INIT_DECODER_MEMBLOCK)
    video_status--;
  if (video_status <= INIT_AVC_LIB) {
    if (decoderblock >= 0) {
      sceKernelFreeMemBlock(decoderblock);
      decoderblock = -1;
    }
    if (decoder != NULL) {
      free(decoder);
      decoder = NULL;
    }
    if (decoder_info != NULL) {
      free(decoder_info);
      decoder_info = NULL;
    }
  }
  if (video_status == INIT_AVC_LIB) {
    sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
    if (init != NULL) {
      free(init);
      init = NULL;
    }
    video_status--;
  }
  two_step_free_codec_memory();
  two_step = false;
}

/* Tests (beta) > Two-step decoder: library, codec memory and decoder through
 * the internal calls, from INIT_FRAMEBUFFER up to INIT_AVC_DEC (init already
 * filled in by decoder_open). On a refusal everything it made is undone, the
 * log says which step, and false is returned: decoder_open() then sets up the
 * usual decoder. */
/* A call the firmware does not have. The decoder's and the codec engine's
 * stub libraries are linked weak (CMakeLists.txt, 1.7.0-beta.4): an internal
 * call missing from some firmware no longer stops VitaMoon from starting; the
 * loader leaves its stub as VitaSDK made it, "mvn r0, #0; bx lr" (return -1).
 * Checked before any internal call, so that a missing one means the usual
 * decoder, untouched. */
static bool import_missing(const void *fn) {
  const volatile uint32_t *code = (const volatile uint32_t *)fn;
  return code[0] == 0xE3E00000u && code[1] == 0xE12FFF1Eu;
}

static bool two_step_calls_missing(void) {
  static const struct { const char *name; const void *fn; } calls[] = {
    {"sceVideodecSetConfigInternal", (const void *)sceVideodecSetConfigInternal},
    {"sceAvcdecSetDecodeMode", (const void *)sceAvcdecSetDecodeMode},
    {"sceVideodecQueryMemSizeInternal", (const void *)sceVideodecQueryMemSizeInternal},
    {"sceAvcdecQueryDecoderMemSizeInternal", (const void *)sceAvcdecQueryDecoderMemSizeInternal},
    {"sceVideodecInitLibraryWithUnmapMemInternal", (const void *)sceVideodecInitLibraryWithUnmapMemInternal},
    {"sceAvcdecCreateDecoderInternal", (const void *)sceAvcdecCreateDecoderInternal},
    {"sceAvcdecDecodeAuInternal", (const void *)sceAvcdecDecodeAuInternal},
    {"sceAvcdecDecodeGetPictureWithWorkPictureInternal", (const void *)sceAvcdecDecodeGetPictureWithWorkPictureInternal},
    {"sceCodecEngineOpenUnmapMemBlock", (const void *)sceCodecEngineOpenUnmapMemBlock},
    {"sceCodecEngineCloseUnmapMemBlock", (const void *)sceCodecEngineCloseUnmapMemBlock},
    {"sceCodecEngineAllocMemoryFromUnmapMemBlock", (const void *)sceCodecEngineAllocMemoryFromUnmapMemBlock},
    {"sceCodecEngineFreeMemoryFromUnmapMemBlock", (const void *)sceCodecEngineFreeMemoryFromUnmapMemBlock},
  };
  bool missing = false;
  for (unsigned i = 0; i < sizeof(calls) / sizeof(calls[0]); i++) {
    if (import_missing(calls[i].fn)) {
      LOGW("video", "two-step decoder: %s is not in this firmware", calls[i].name);
      missing = true;
    }
  }
  return missing;
}

static bool two_step_open(void) {
  const SceVideodecType avc = SCE_VIDEODEC_TYPE_HW_AVCDEC;
  if (two_step_calls_missing()) {
    LOGW("video", "two-step decoder: the usual decoder instead");
    return false;
  }
  int r_config = sceVideodecSetConfigInternal(avc, TWO_STEP_CONFIG);
  if (r_config < 0) {
    LOGW("video", "two-step decoder: config %d refused (0x%08x): the usual decoder instead", TWO_STEP_CONFIG,
         (unsigned)r_config);
    return false;
  }
  two_step_used_this_run = true;
  int r_mode = sceAvcdecSetDecodeMode(avc, TWO_STEP_DECODE_MODE);
  if (r_mode < 0) {
    LOGW("video", "two-step decoder: decode mode 0x%x refused (0x%08x): the usual decoder instead",
         TWO_STEP_DECODE_MODE, (unsigned)r_mode);
    return false;
  }
  SceVideodecQueryInitInfo query;
  memset(&query, 0, sizeof(query));
  query.hwAvc = *init;
  SceUInt32 codec_size = 0;
  int r = sceVideodecQueryMemSizeInternal(avc, &query, &codec_size);
  LOGI("video", "two-step decoder: config %d -> 0x%08x, decode mode 0x%x -> 0x%08x, codec memory %u KiB -> 0x%08x",
       TWO_STEP_CONFIG, (unsigned)r_config, TWO_STEP_DECODE_MODE, (unsigned)r_mode, (unsigned)(codec_size / 1024),
       (unsigned)r);
  if (r < 0 || codec_size == 0) {
    LOGW("video", "two-step decoder: size of the codec memory refused (0x%08x): the usual decoder instead",
         (unsigned)r);
    return false;
  }

  // The codec engine's memory: video memory, 1 MiB aligned, opened as
  // "unmapped" memory, an address taken in it 256 KiB aligned (VitaIPTV).
  SceKernelAllocMemBlockOpt opt;
  memset(&opt, 0, sizeof(opt));
  opt.size = sizeof(opt);
  opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
  opt.alignment = 1024 * 1024;
  uint32_t block_size = (codec_size + 0xFFFFF) & ~0xFFFFFu;
  two_step_cdram = sceKernelAllocMemBlock("two_step_codec", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, block_size, &opt);
  void *base = NULL;
  if (two_step_cdram < 0 || sceKernelGetMemBlockBase(two_step_cdram, &base) < 0) {
    LOGW("video", "two-step decoder: %u KiB of video memory refused (0x%08x): the usual decoder instead",
         (unsigned)(block_size / 1024), (unsigned)two_step_cdram);
    two_step_cdram = -1;
    return false;
  }
  two_step_unmap = sceCodecEngineOpenUnmapMemBlock(base, block_size);
  if (two_step_unmap <= 0) {
    LOGW("video", "two-step decoder: codec engine memory refused (0x%08x): the usual decoder instead",
         (unsigned)two_step_unmap);
    two_step_free_codec_memory();
    return false;
  }
  two_step_vaddr = sceCodecEngineAllocMemoryFromUnmapMemBlock(two_step_unmap, codec_size, 256 * 1024);
  if (two_step_vaddr == 0 || two_step_vaddr == 0xFFFFFFFFu) {   /* 0xFFFFFFFF: an error code, not an address */
    two_step_vaddr = 0;
    LOGW("video", "two-step decoder: no address in the codec engine memory: the usual decoder instead");
    two_step_free_codec_memory();
    return false;
  }

  // The library: VitaIPTV's layout of its control structure first, then
  // OpenNOW-vita's.
  two_step_lib_ctrl ctrl;
  int r_lib = -1;
  for (int layout = 0; layout < 2 && r_lib < 0; layout++) {
    memset(&ctrl, 0, sizeof(ctrl));
    if (layout == 0) {
      ctrl.vaContext = two_step_vaddr;
      ctrl.contextSize = codec_size;
    } else {
      ctrl.vaContextAt24 = two_step_vaddr;
      ctrl.contextSizeAt28 = (codec_size + 256 * 1024 - 1) & ~(256u * 1024 - 1);
    }
    r_lib = sceVideodecInitLibraryWithUnmapMemInternal(avc, &ctrl, &query);
    LOGI("video", "two-step decoder: library (%s layout) -> 0x%08x", layout == 0 ? "VitaIPTV's" : "OpenNOW's",
         (unsigned)r_lib);
    if (r_lib < 0)
      sceVideodecTermLibrary(avc);
  }
  if (r_lib < 0) {
    LOGW("video", "two-step decoder: library refused: the usual decoder instead");
    two_step_free_codec_memory();
    return false;
  }
  video_status = INIT_AVC_LIB;

  decoder_info = calloc(1, sizeof(SceAvcdecQueryDecoderInfo));
  decoder = calloc(1, sizeof(SceAvcdecCtrl));
  if (decoder_info == NULL || decoder == NULL) {
    LOGE("video", "decoder control: not enough memory");
    decoder_release();
    return false;
  }
  decoder_info->horizontal = init->horizontal;
  decoder_info->vertical = init->vertical;
  decoder_info->numOfRefFrames = init->numOfRefFrames;
  SceAvcdecDecoderInfo decoder_info_out = {0};
  r = sceAvcdecQueryDecoderMemSizeInternal(avc, decoder_info, &decoder_info_out);
  if (r < 0) {
    LOGW("video", "two-step decoder: frame memory size refused (0x%08x): the usual decoder instead", (unsigned)r);
    decoder_release();
    return false;
  }
  // The frame memory as for the usual decoder (VitaIPTV found the internal
  // decoder accepts it in video memory too).
  size_t sz = (decoder_info_out.frameMemSize + 0xFFFFF) & ~0xFFFFF;
  decoder->frameBuf.size = sz;
  decoderblock = sceKernelAllocMemBlock("decoder", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, sz, NULL);
  if (decoderblock < 0 || sceKernelGetMemBlockBase(decoderblock, &decoder->frameBuf.pBuf) < 0) {
    LOGW("video", "two-step decoder: frame memory of %u KiB refused (0x%08x): the usual decoder instead",
         (unsigned)(sz / 1024), (unsigned)decoderblock);
    decoder_release();
    return false;
  }
  video_status = INIT_DECODER_MEMBLOCK;
  r = sceAvcdecCreateDecoderInternal(avc, decoder, decoder_info);
  if (r < 0) {
    LOGW("video", "two-step decoder: decoder refused (0x%08x): the usual decoder instead", (unsigned)r);
    decoder_release();
    return false;
  }
  video_status = INIT_AVC_DEC;
  two_step = true;
  two_step_state = 0;
  LOGI("video", "two-step decoder: ready (frame memory %u KiB)", (unsigned)(sz / 1024));
  return true;
}

/* The decoder's size and reference frames, kept in init. */
static int decoder_init_info(int width, int height, unsigned int refs) {
  if (init == NULL) {
    init = calloc(1, sizeof(SceVideodecQueryInitInfoHwAvcdec));
    if (init == NULL) {
      LOGE("video", "decoder setup: not enough memory");
      return VITA_VIDEO_ERROR_NO_MEM;
    }
  }
  init->size = sizeof(SceVideodecQueryInitInfoHwAvcdec);
  init->horizontal = VITA_DECODER_RESOLUTION(width);
  init->vertical = VITA_DECODER_RESOLUTION(height);
  init->numOfRefFrames = refs;
  init->numOfStreams = 1;
  return 0;
}

/* From INIT_FRAMEBUFFER: library, decoder memory and decoder for `refs`
 * reference frames, up to INIT_AVC_DEC: the two-step decoder through the
 * internal calls, the usual way if they are refused. On failure everything it
 * made is undone (back to INIT_FRAMEBUFFER) and the error code
 * is returned. */
static int decoder_open(int width, int height, unsigned int refs) {
  int ret = decoder_init_info(width, height, refs);
  if (ret < 0)
    return ret;
  if (two_step_open())
    return 0;
  // A refusal past the library freed init with the rest.
  ret = decoder_init_info(width, height, refs);
  if (ret < 0)
    return ret;

  // The decoder's delay mode (sceAvcdecSetLowDelayModeNongameapp) was offered
  // as a test from 1.1.0-beta.1 to 1.6.0-beta.3: Low equalled Off at 960 x 544,
  // the other modes were refused (0x80620002), and the mode is meant for
  // streams with B-frames, which Sunshine does not send. Removed in beta.4.
  ret = sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC, init);
  if (ret < 0) {
    LOGE("video", "sceVideodecInitLibrary failed: 0x%x (%u reference frames)", ret, refs);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }
  printf("Initalized AVC library");
  video_status = INIT_AVC_LIB;

  decoder_info = calloc(1, sizeof(SceAvcdecQueryDecoderInfo));
  decoder = calloc(1, sizeof(SceAvcdecCtrl));
  if (decoder_info == NULL || decoder == NULL) {
    LOGE("video", "decoder control: not enough memory");
    decoder_release();
    return VITA_VIDEO_ERROR_ALLOC_MEM;
  }
  decoder_info->horizontal = init->horizontal;
  decoder_info->vertical = init->vertical;
  decoder_info->numOfRefFrames = init->numOfRefFrames;

  SceAvcdecDecoderInfo decoder_info_out = {0};
  ret = sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC, decoder_info, &decoder_info_out);
  if (ret < 0) {
    LOGE("video", "sceAvcdecQueryDecoderMemSize failed: 0x%x", ret);
    decoder_release();
    return VITA_VIDEO_ERROR_QUERY_DEC_MEMSIZE;
  }

  size_t sz = (decoder_info_out.frameMemSize + 0xFFFFF) & ~0xFFFFF;
  decoder->frameBuf.size = sz;
  printf("allocating size 0x%x\n", sz);
  decoderblock = sceKernelAllocMemBlock("decoder", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, sz, NULL);
  if (decoderblock < 0) {
    LOGE("video", "decoder memory block of %u KiB refused: 0x%08x", (unsigned)(sz / 1024), decoderblock);
    decoder_release();
    return VITA_VIDEO_ERROR_ALLOC_MEM;
  }
  ret = sceKernelGetMemBlockBase(decoderblock, &decoder->frameBuf.pBuf);
  if (ret < 0) {
    LOGE("video", "sceKernelGetMemBlockBase failed: 0x%x", ret);
    decoder_release();
    return VITA_VIDEO_ERROR_GET_MEMBASE;
  }
  video_status = INIT_DECODER_MEMBLOCK;
  printf("base: 0x%08x\n", (unsigned int)decoder->frameBuf.pBuf);

  ret = sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC, decoder, decoder_info);
  if (ret < 0) {
    LOGE("video", "sceAvcdecCreateDecoder failed: 0x%x (%u reference frames)", ret, refs);
    decoder_release();
    return VITA_VIDEO_ERROR_CREATE_DEC;
  }
  video_status = INIT_AVC_DEC;
  return 0;
}

static void vita_cleanup() {
  latency_test_stop();
  display_stop();
  vblank_clock_stop();
  if (draw_mutex >= 0) {
    sceKernelDeleteMutex(draw_mutex);
    draw_mutex = -1;
  }
  if (gap_calls[0] + gap_calls[1] > 0) {
    LOGI("video", "decoder calls: %u less than 8 ms after the previous one (%u without a picture), %u later "
         "(%u without a picture)", gap_calls[0], gap_empty[0], gap_calls[1], gap_empty[1]);
    LOGI("video", "spaced decoder calls: %u waits, %u ms on average", spacing_waits,
           spacing_waits ? (unsigned)(spacing_wait_total_us / spacing_waits / 1000) : 0u);
    LOGI("video", "picture order: %u of %u pictures out of feeding order", order_mismatch, order_checked);
  }
  if (two_step && dec_fed > 0) {
    LOGI("video", "two-step decoder: %u frames fed, %u pictures out at once, %u by a later read (%u ms after the "
         "feed on average), %u later reads, %u frames without a picture; no room %u, called invalid %u",
         dec_fed, ts_at_once, ts_polled,
         ts_polled ? (unsigned)(ts_poll_us_total / ts_polled / 1000) : 0u, ts_polls, ts_none, ts_full, ts_invalid);
    LOGI("video", "two-step decoder: a read every %u.%u ms on average (%u us asked); %u reads went on while the next "
         "frame waited, %u of them with %d frames already in the decoder",
         ts_polls ? (unsigned)(ts_read_us_total / ts_polls / 1000) : 0u,
         ts_polls ? (unsigned)(ts_read_us_total / ts_polls / 100 % 10) : 0u, (unsigned)TWO_STEP_POLL_US, ts_waited,
         ts_capped, TWO_STEP_MAX_AHEAD);
    if (sig_waits)
      LOGI("video", "decoder's signal: %u waits of %u.%u ms on average, %u with their picture, %u ran out", sig_waits,
           (unsigned)(sig_us_total / sig_waits / 1000), (unsigned)(sig_us_total / sig_waits / 100 % 10), sig_there,
           sig_ran_out);
  }
  if (direct_ready)
    LOGI("video", "direct display: %u pictures given to the screen, %u drawn meanwhile, %u late%s", direct_shown, direct_drawn,
         direct_late, direct_refused ? "; refused" : "");
  direct_leave_screen();
  stream_stats_session_end();

  decoder_release();

  if (video_status == INIT_FRAMEBUFFER) {
    for (int i = 0; i < slot_count; i++) {
      if (slots[i].tex != NULL)
        vita2d_free_texture(slots[i].tex);
      slots[i].tex = NULL;
    }
    slot_count = 0;

    if (decoder_buffer != NULL) {
      free(decoder_buffer);
      decoder_buffer = NULL;
    }
    video_status--;
  }

  if (video_status == INIT_GS) {
    gs_sps_stop();
    video_status--;
  }
}

/* Room for the direct display, when it is asked for, or its test is: a fourth
 * buffer, and each one also as a texture of the other format, so that the option
 * can change during the stream. Without that room, or in another size, pictures
 * are drawn as usual. */
static void direct_setup(void) {
  scan_reset(&scan);
  direct_shown = direct_drawn = direct_late = direct_errors = 0;
  direct_ready = direct_refused = false;
  direct_wanted = config.direct_display;
  if (!config.direct_display && !option_test_wants(TRY_DIRECT))
    return;
  bool whole = image_scaling.texture_width == LINE_SIZE && image_scaling.texture_height == SCREEN_HEIGHT &&
               image_scaling.origin_x == 0 && image_scaling.origin_y == 0 && image_scaling.region_x1 == 0 &&
               image_scaling.region_y1 == 0 && image_scaling.region_x2 == SCREEN_WIDTH && image_scaling.region_y2 == SCREEN_HEIGHT;
  if (!whole) {
    LOGI("video", "direct display: only for a picture of the size of the screen");
    return;
  }
  const SceGxmTextureFormat usual = decode_yuv ? SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC0 : SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR;
  memset(&slots[VIDEO_SLOTS], 0, sizeof(slots[0]));
  slots[VIDEO_SLOTS].tex = vita2d_create_empty_texture_format(LINE_SIZE, SCREEN_HEIGHT, usual);
  if (slots[VIDEO_SLOTS].tex == NULL) {
    LOGW("video", "direct display: not enough video memory for a fourth buffer");
    return;
  }
  slot_count = DIRECT_SLOTS;
  for (int i = 0; i < slot_count; i++) {
    slots[i].yuv = decode_yuv;
    slots[i].other = *slots[i].tex;
    if (decode_yuv && sceGxmTextureInitLinear(&slots[i].other.gxm_tex, vita2d_texture_get_datap(slots[i].tex),
                                              SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, LINE_SIZE, SCREEN_HEIGHT, 0) < 0) {
      LOGW("video", "direct display: the graphics chip refused a texture");
      return;
    }
  }
  direct_ready = true;
}

static int vita_setup(int videoFormat, int width, int height, int redrawRate, void* context, int drFlags) {
  int ret;
  printf("vita video setup\n");

  if (video_status == NOT_INIT) {
    // INIT_GS
    gs_sps_init(width, height);
    video_status++;
  }

  if (video_status == INIT_GS) {
    // INIT_FRAMEBUFFER
    update_scaling_settings(width, height);

    decoder_buffer_size = DECODER_BUFFER_SIZE + SPS_GROWTH_MAX + AV_INPUT_BUFFER_PADDING_SIZE;
    decoder_buffer = malloc(decoder_buffer_size);
    if (decoder_buffer == NULL) {
      LOGE("video", "decoder buffer: not enough memory");
      ret = VITA_VIDEO_ERROR_NO_MEM;
      goto cleanup;
    } 

    display_mode = config.display_mode;
    decode_yuv = config.decode_yuv;
    printf("video output: %s\n", decode_yuv ? "YUV (NV21), converted by the GPU" : "RGBA from the decoder");
    for (slot_count = 0; slot_count < VIDEO_SLOTS; slot_count++) {
      memset(&slots[slot_count], 0, sizeof(video_slot));
      // YUV: the decoder writes NV21 (a Y plane, then interleaved V/U, hence
      // the YVU format; YUV would swap red and blue) and the texture unit
      // converts while sampling. CSC0 is BT.601 limited range, which
      // config_parse() asks the host for (stream.colorSpace / colorRange):
      // change them together. Format and colours were checked on a Vita by
      // juanjsebgarcia/vita-moonlight against the decoder's own RGBA output.
      // vita2d sizes an unknown format at 4 bytes per pixel, more than the 1.5
      // NV21 needs.
      slots[slot_count].tex = vita2d_create_empty_texture_format(image_scaling.texture_width, image_scaling.texture_height,
                                                                 decode_yuv ? SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC0
                                                                            : SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
      if (slots[slot_count].tex == NULL) {
        LOGE("video", "frame textures: not enough video memory (%d of %d made)", slot_count, VIDEO_SLOTS);
        ret = VITA_VIDEO_ERROR_NO_MEM;
        goto cleanup;
      }
    }
    printf("Initalized Framebuffer");

    direct_setup();

    video_status++;
  }

  if (video_status == INIT_FRAMEBUFFER) {
    // INIT_AVC_LIB, INIT_DECODER_MEMBLOCK, INIT_AVC_DEC
    // 4 reference frames, as VitaMoon 1.0. Fewer were offered as a test from
    // 1.1.0-beta.1 to 1.6.0-beta.3: 1 at 1280 x 720 left as many pictures in
    // the decoder and made the test page worse; removed in 1.6.0-beta.4.
    ret = decoder_open(width, height, DECODER_REF_FRAMES);
    if (ret < 0)
      goto cleanup;
  }

  // Screen timing for the just-in-time display and the latency statistics.
  float refresh_hz = 0.0f;
  if (sceDisplayGetRefreshRate(&refresh_hz) == 0 && refresh_hz > 20.0f && refresh_hz < 240.0f)
    refresh_period_us = (uint32_t)(1000000.0f / refresh_hz + 0.5f);
  else
    refresh_period_us = 16683;
  last_vblank_lo = 0;
  vblank_count = 0;

  net_poor = false;
  net_reset = true;
  last_drawn_slot = -1;
  pending_display_mode = -1;
  adapt_arrivals_reset(&adapt_arr);
  memset(pts_ring, 0, sizeof(pts_ring));
  memset(host_ring, 0, sizeof(host_ring));
  sps_refs_logged = -2;
  immediate_flip = config.test_immediate_flip && display_mode == DISPLAY_MODE_LOW_LATENCY;
  immediate_failed_logged = false;
  last_feed_us = 0;
  spacing_waits = 0;
  spacing_wait_total_us = 0;
  memset(gap_calls, 0, sizeof(gap_calls));
  memset(gap_empty, 0, sizeof(gap_empty));
  memset(fed_ring, 0, sizeof(fed_ring));
  order_checked = order_mismatch = 0;
  ts_at_once = ts_polled = ts_polls = ts_none = ts_full = ts_invalid = 0;
  signal_wanted = config.decoder_signal;
  signal_refused = !two_step;
  sig_waits = sig_there = sig_ran_out = 0;
  sig_us_total = 0;
  ts_waited = ts_capped = 0;
  ts_poll_us_total = ts_read_us_total = 0;

  // Frames are drawn under this lock, so that vitavideo_stop() can wait for the
  // one being drawn before the menus take the screen back.
  if (draw_mutex < 0)
    draw_mutex = sceKernelCreateMutex("vid_draw", 0, 0, NULL);

  dec_fed = dec_handed = 0;
  pull_floor = pull_base = 0;
  pull_base_set = false;
  pull_disabled = false;
  pull_floor_change_us = 0;

  if (!display_start()) {
    LOGE("video", "display thread not created");
    ret = VITA_VIDEO_ERROR_CREATE_DISPLAY;
    goto cleanup;
  }
  // SMOOTH follows the vertical blank itself; LOW_LATENCY needs the clock.
  if (display_mode == DISPLAY_MODE_LOW_LATENCY)
    vblank_clock_start();

  stream_stats_session_start(width, height, redrawRate, refresh_period_us);
  {
    static const char *const mode_names[] = { "", "low latency", "smooth", "" };
    LOGI("video", "%dx%d at %d fps, decoder %ux%u with %u reference frames, frame memory %u KiB, %s, "
         "display %s with %d frame slots, screen %.3f Hz",
         width, height, redrawRate, (unsigned)init->horizontal, (unsigned)init->vertical,
         (unsigned)init->numOfRefFrames, (unsigned)(decoder->frameBuf.size / 1024),
         decode_yuv ? "YUV converted by the GPU" : "RGBA from the decoder",
         mode_names[display_mode & 3], slot_count, refresh_hz);
    LOGI("video", "show frames at once %s%s, two-step decoder %s%s; frame queue 60 frames",
         immediate_flip ? "on" : "off",
         config.test_immediate_flip && !immediate_flip ? " (asked, but only for the Low latency display)" : "",
         two_step ? "on" : "off",
         !two_step ? " (refused: the usual decoder, see above)" : "");
    LOGI("video", "edge smoothing (4x): %s",
         vita2d_smoothing_optional() ? "menus only, the game is drawn without it"
         : config.ui_msaa            ? "could not be turned off for the game"
                                     : "off");
    if (!two_step && two_step_used_this_run)
      LOGW("video", "the two-step decoder was used earlier since VitaMoon started: its settings stay in the "
           "decoder until VitaMoon is restarted, so this usual decoder may not behave as usual");
  }

  return VITA_VIDEO_INIT_OK;

cleanup:
  vita_cleanup();
  return ret;
}

/* ---------------- slots and display thread (LOW_LATENCY / SMOOTH) ---------------- */

/* The pictures that the screen has finished with are free again (slot_mutex held). */
static void scan_release(void) {
  int slot;
  uint16_t now = scan.count ? (uint16_t)sceDisplayGetVcount() : 0;
  while ((slot = scan_gone(&scan, now)) >= 0)
    slots[slot].state = SLOT_FREE;
}

/* Receive thread: get a texture to decode into. If none is free, the oldest
 * frame still waiting is dropped (it would have been shown too late). */
static int slot_acquire_for_decode(void) {
  int pick = -1;
  sceKernelLockMutex(slot_mutex, 1, NULL);
  for (int tries = 0; ; tries++) {
    scan_release();
    bool waiting = false;
    for (int i = 0; i < slot_count && pick < 0; i++) {
      if (slots[i].state == SLOT_FREE)
        pick = i;
      waiting |= slots[i].state == SLOT_READY;
    }
    if (pick >= 0 || waiting || !scan.count || tries == 80)
      break;
    /* direct display: all the others are on the screen, or leave it at the next
     * refresh; writing in one of them would show */
    sceKernelUnlockMutex(slot_mutex, 1);
    sceKernelDelayThread(500);
    sceKernelLockMutex(slot_mutex, 1, NULL);
  }
  if (pick < 0) {
    for (int i = 0; i < slot_count; i++) {
      if (slots[i].state == SLOT_READY && (pick < 0 || slots[i].seq < slots[pick].seq))
        pick = i;
    }
    if (pick >= 0) {
      stream_stats_on_frame_replaced();
      frame_trace_on_replaced(slots[pick].frame_number);
    }
  }
  if (pick < 0)
    pick = 0; /* cannot happen with one decoder and one drawer; stay safe */
  slots[pick].state = SLOT_DECODING;
  slots[pick].gen++;
  sceKernelUnlockMutex(slot_mutex, 1);
  return pick;
}

static void slot_set_free(int slot) {
  sceKernelLockMutex(slot_mutex, 1, NULL);
  slots[slot].state = SLOT_FREE;
  sceKernelUnlockMutex(slot_mutex, 1);
}

/* Decode thread: a decoded picture is ready to be shown. */
static void slot_publish(int slot, int frame_number, uint64_t receive_us) {
  sceKernelLockMutex(slot_mutex, 1, NULL);
  slots[slot].frame_number = frame_number;
  slots[slot].receive_us = receive_us;
  slots[slot].seq = ++ready_seq;
  slots[slot].state = SLOT_READY;
  sceKernelUnlockMutex(slot_mutex, 1);
  if (display_mode == DISPLAY_MODE_LOW_LATENCY)
    sceKernelSignalSema(ready_sema, 1);
}

/* Display thread: choose the frame to draw. LOW_LATENCY takes the newest and
 * frees the others; SMOOTH takes the oldest and trims a lasting backlog. */
static int slot_pick_for_display(int *backlog) {
  int pick = -1, ready = 0;
  sceKernelLockMutex(slot_mutex, 1, NULL);
  scan_release();
  for (int i = 0; i < slot_count; i++) {
    if (slots[i].state != SLOT_READY)
      continue;
    ready++;
    if (pick < 0)
      pick = i;
    else if (display_mode == DISPLAY_MODE_LOW_LATENCY ? slots[i].seq > slots[pick].seq
                                                      : slots[i].seq < slots[pick].seq)
      pick = i;
  }
  if (pick >= 0) {
    slots[pick].state = SLOT_DRAWING;
    if (display_mode == DISPLAY_MODE_LOW_LATENCY) {
      for (int i = 0; i < slot_count; i++) {
        if (slots[i].state == SLOT_READY) {
          slots[i].state = SLOT_FREE;
          stream_stats_on_frame_replaced();
          frame_trace_on_replaced(slots[i].frame_number);
        }
      }
    } else {
      // SMOOTH: 2+ frames waiting at every refresh means latency has grown by a
      // frame for good (e.g. host slightly faster than the screen): drop one.
      *backlog = ready >= 2 ? *backlog + 1 : 0;
      if (*backlog > SMOOTH_BACKLOG_LIMIT) {
        int oldest = -1;
        for (int i = 0; i < slot_count; i++) {
          if (slots[i].state == SLOT_READY && (oldest < 0 || slots[i].seq < slots[oldest].seq))
            oldest = i;
        }
        if (oldest >= 0) {
          slots[oldest].state = SLOT_FREE;
          stream_stats_on_frame_replaced();
          frame_trace_on_replaced(slots[oldest].frame_number);
        }
        *backlog = 0;
      }
    }
  }
  sceKernelUnlockMutex(slot_mutex, 1);
  stream_stats_on_display_queue((uint32_t)ready);
  return pick;
}

/* ---- direct display ---- */

static bool direct_on(void) {
  return direct_ready && direct_wanted && !direct_refused && display_mode == DISPLAY_MODE_SMOOTH;
}

/* Something is written over the game: the graphics chip is needed. */
static bool overlay_needed(void) {
  if (quickmenu_is_open() || keyboardsystem_is_open() || pause_overlay_is_open() || config.stats_level != STATS_NONE ||
      dc_tracker.currently_sprinting || latency_test_on_screen() || gamesay_active())
    return true;
  if (config.net_indicator == NET_INDICATOR_OFF)
    return false;
  uint64_t now = LiGetMicroseconds();
  ni_state probe = net_state;
  return !net_reset && ni_update(&probe, ni_cause(net_poor, last_picture_us, now), now).level > 0;
}

/* Gives the decoder's picture to the screen. False when it is refused. */
static bool direct_show(int slot) {
  SceDisplayFrameBuf fb;
  memset(&fb, 0, sizeof(fb));
  fb.size = sizeof(fb);
  fb.base = vita2d_texture_get_datap(slots[slot].tex);
  fb.pitch = LINE_SIZE;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = SCREEN_WIDTH;
  fb.height = SCREEN_HEIGHT;
  int ret = sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  if (ret < 0) {
    direct_refused = true;
    LOGW("video", "direct display refused by the screen (0x%08x): pictures drawn as usual", (unsigned)ret);
    return false;
  }
  sceKernelLockMutex(slot_mutex, 1, NULL);
  slots[slot].state = SLOT_ON_SCREEN;
  scan_show(&scan, slot, (uint16_t)sceDisplayGetVcount());
  sceKernelUnlockMutex(slot_mutex, 1);
  return true;
}

/* The end of the stream: the textures are about to go, the screen must not be
 * reading one. Black until the menus draw. */
static void direct_leave_screen(void) {
  if (!direct_shown)
    return;
  sceDisplayWaitVblankStart();
  SceDisplayFrameBuf fb;
  memset(&fb, 0, sizeof(fb));
  fb.size = sizeof(fb);
  bool ours = sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0;   /* not known: as if */
  for (int i = 0; i < slot_count && !ours; i++)
    ours = slots[i].tex && fb.base == vita2d_texture_get_datap(slots[i].tex);
  if (!ours)
    return;
  sceDisplaySetFrameBuf(NULL, SCE_DISPLAY_SETBUF_NEXTFRAME);
  sceDisplayWaitVblankStart();
  sceDisplayWaitVblankStart();
}

/* When a flip queued at t_queued becomes visible: the next vertical blank
 * (t_queued itself if the screen timing is not known yet). */
static uint64_t visible_time(uint64_t t_queued) {
  uint64_t t = t_queued + FLIP_GUARD_US;
  if (vblank_count == 0)
    return t_queued;
  uint32_t since = (uint32_t)t - last_vblank_lo;
  if (since > 1000000)
    return t_queued;
  return t + (refresh_period_us - (since % refresh_period_us));
}

/* Keeps the screen timing up to date in the modes whose display code does not
 * wait for the vertical blank itself (LOW_LATENCY). */
static int vblank_thread_main(SceSize args, void *argp) {
  while (vblank_running) {
    sceDisplayWaitVblankStart();
    last_vblank_lo = (uint32_t)LiGetMicroseconds();
    vblank_count++;
  }
  return 0;
}

/* Tests (beta) > Show frames at once: the buffer just queued goes on screen
 * now, wherever the screen is in its refresh (the picture can show cut in
 * two), instead of at the next vertical blank. vita2d's display queue still
 * sets the same buffer for the next blank, which changes nothing. Size, pitch
 * and pixel format are taken from the buffer on screen, as vita2d set them. */
static bool present_now(void) {
  SceDisplayFrameBuf fb;
  memset(&fb, 0, sizeof(fb));
  fb.size = sizeof(fb);
  if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_IMMEDIATE) < 0 || fb.pitch == 0 || fb.base == NULL)
    return false;
  fb.base = vita2d_get_current_fb();   /* after vita2d_swap_buffers: the buffer just queued */
  return sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_IMMEDIATE) >= 0;
}

/* The texture that reads a slot as the decoder wrote it. */
static vita2d_texture *slot_texture(int slot) {
  return slots[slot].yuv == decode_yuv ? slots[slot].tex : &slots[slot].other;
}

/* Draws one frame and queues the buffer flip. Returns when the flip is queued.
 * *render_us covers drawing until the GPU is done, *swap_us the flip call. */
static uint64_t draw_and_flip(vita2d_texture *tex, uint32_t *render_us, uint32_t *swap_us, bool new_picture) {
  uint64_t t0 = LiGetMicroseconds();
  // Four samples per pixel do nothing for a picture that covers the screen, and
  // cost the GPU time: only the quick menu's shapes need them.
  vita2d_set_smoothing(quickmenu_is_open());
  vita2d_start_drawing();
  draw_streaming(tex);
  // Under the open quick menu the statistics would be dimmed anyway: not drawn,
  // which keeps the frame light enough for the Smooth display.
  if (!quickmenu_is_open())
    draw_fps();
  draw_indicators(new_picture);
  quickmenu_draw();                   // over everything, when it is open
  vita2d_end_drawing();
  vita2d_wait_rendering_done();       // the GPU has finished reading the texture
  uint64_t t1 = LiGetMicroseconds();
  vita2d_swap_buffers();              // shown at the next vertical blank
  if (immediate_flip && !present_now() && !immediate_failed_logged) {
    immediate_failed_logged = true;
    LOGW("video", "show frames at once: the screen refused the buffer, frames wait for the refresh");
  }
  sceKernelLockMutex(slot_mutex, 1, NULL);
  scan_drawn(&scan, (uint16_t)sceDisplayGetVcount());   /* the picture given directly, if any, leaves */
  sceKernelUnlockMutex(slot_mutex, 1);
  uint64_t t2 = LiGetMicroseconds();
  *render_us = (uint32_t)(t1 - t0);
  *swap_us = (uint32_t)(t2 - t1);
  return t2;
}

/* Display thread: Quick menu > Display. Smooth and Low latency use the same
 * frame slots; Low latency needs the clock of the vertical blank, which Smooth
 * keeps itself. The
 * setting is saved by the quick menu, for the next streams. */
static void switch_display_mode(int mode) {
  static const char *const names[] = { "", "low latency", "smooth", "" };
  if (mode == display_mode)
    return;
  int was = display_mode;
  if (mode == DISPLAY_MODE_LOW_LATENCY && !vblank_running)
    vblank_clock_start();
  display_mode = mode;
  if (mode != DISPLAY_MODE_LOW_LATENCY)
    vblank_clock_stop();
  immediate_flip = config.test_immediate_flip && display_mode == DISPLAY_MODE_LOW_LATENCY;
  LOGI("video", "display switched from the quick menu: %s, now %s", names[was & 3], names[mode & 3]);
}

static int display_thread_main(SceSize args, void *argp) {
  int backlog = 0;
  // SMOOTH: time kept before the vertical blank = measured cost + safety margin.
  uint32_t cost_peak_us = 4000;
  uint32_t margin_us = LATCH_MARGIN_START_US;
  uint32_t on_time_run = 0;
  // Direct display: the same, without a cost to add.
  uint32_t direct_budget_us = DIRECT_BUDGET_START_US;
  uint32_t direct_on_time = 0;
  bool chip_drew = true;        // vita2d may still have a flip on its way
  // LOW_LATENCY: draws already made during the current refresh.
  uint32_t draws_vblank = 0;
  int draws_this_refresh = 0;

  while (display_running) {
    uint64_t t_vblank = 0;      // SMOOTH: start of the current refresh
    uint64_t t_latch = 0;       // SMOOTH: when the frame was picked
    bool menu_open = false;     // SMOOTH: the quick menu was open at the latch
    bool direct = false;        // SMOOTH: this picture goes to the screen as it is

    int wanted_mode = pending_display_mode;
    if (wanted_mode >= 0) {
      pending_display_mode = -1;
      switch_display_mode(wanted_mode);
      backlog = 0;
    }

    if (!active_video_thread)
      chip_drew = true;           // the menus draw meanwhile

    bool latched = display_mode == DISPLAY_MODE_SMOOTH;
    if (latched) {
      sceDisplayWaitVblankStart();
      t_vblank = LiGetMicroseconds();
      last_vblank_lo = (uint32_t)t_vblank;
      vblank_count++;
      if (!display_running)
        break;
      if (active_video_thread) {
        // Sleep until just enough time is left to draw before the next blank.
        uint32_t budget = cost_peak_us + margin_us;
        if (budget < LATCH_BUDGET_MIN_US) budget = LATCH_BUDGET_MIN_US;
        if (budget > LATCH_BUDGET_MAX_US) budget = LATCH_BUDGET_MAX_US;
        // The quick menu doubles the cost of a frame (12 ms instead of 6 in
        // 1.6): with the usual budget every frame missed its refresh (30 a
        // second), and the misses raised the margin for minutes after. While
        // it is open the frame is drawn early, and the cost is not learnt.
        menu_open = quickmenu_is_open();
        if (menu_open)
          budget = refresh_period_us > LATCH_BUDGET_MENU_US + 1000 ? LATCH_BUDGET_MENU_US : refresh_period_us - 1000;
        direct = !menu_open && direct_on() && !overlay_needed();
        if (direct && chip_drew) {
          sceGxmDisplayQueueFinish();   // else its flip could come after ours
          chip_drew = false;
        }
        if (direct)
          budget = direct_budget_us;
        if (refresh_period_us > budget + 500)
          sceKernelDelayThread(refresh_period_us - budget);
        stream_stats_on_latch_budget(budget);
      }
      t_latch = LiGetMicroseconds();
    } else {
      SceUInt timeout = 100000;
      if (sceKernelWaitSema(ready_sema, 1, &timeout) < 0) {
        redraw_for_warning();
        continue;
      }
      // Never draw into the buffer that is still on screen: after two draws in
      // one refresh, wait for the next one (the newest frame is picked then).
      if (vblank_running) {
        if (vblank_count == draws_vblank && draws_this_refresh >= MAX_DRAWS_PER_REFRESH) {
          while (display_running && vblank_count == draws_vblank)
            sceKernelDelayThread(500);
        }
        if (vblank_count != draws_vblank) {
          draws_vblank = vblank_count;
          draws_this_refresh = 0;
        }
      }
    }
    if (!display_running)
      break;

    int slot = slot_pick_for_display(&backlog);
    if (slot < 0) {
      if (latched && active_video_thread)
        stream_stats_on_display_idle(); // a refresh with no new frame
      redraw_for_warning();
      continue;
    }
    frame_trace_on_pick(slots[slot].frame_number, LiGetMicroseconds());
    sceKernelLockMutex(draw_mutex, 1, NULL);
    // Checked with the mutex held: vitavideo_stop() clears the flag and then takes
    // the mutex, so the menus never start drawing while a frame is being drawn here.
    if (!active_video_thread) {         // stream paused: menus own the screen
      sceKernelUnlockMutex(draw_mutex, 1);
      slot_set_free(slot);
      continue;
    }
    uint32_t render_us, swap_us;
    uint64_t receive_us = slots[slot].receive_us;
    int frame_number = slots[slot].frame_number;
    last_drawn_slot = slot;
    last_drawn_gen = slots[slot].gen;
    uint64_t t_done;
    direct = direct && !slots[slot].yuv && direct_show(slot);
    if (direct) {
      t_done = LiGetMicroseconds();
      render_us = 0;
      swap_us = (uint32_t)(t_done - t_latch);
      note_picture(t_done);
      direct_shown++;
    } else {
      t_done = draw_and_flip(slot_texture(slot), &render_us, &swap_us, true);
      slot_set_free(slot);                // drawing is finished: the texture can be reused
      chip_drew = true;
      if (direct_on())
        direct_drawn++;
    }
    sceKernelUnlockMutex(draw_mutex, 1);
    draws_this_refresh++;

    uint64_t visible_us;
    if (latched) {
      // Was the flip queued before the blank it was meant for?
      uint64_t deadline = t_vblank + refresh_period_us;
      bool late = t_done + FLIP_GUARD_US > deadline;
      uint32_t cost = (uint32_t)(t_done - t_latch);
      if (late)
        stream_stats_on_display_late();
      if (direct) {
        if (late) {
          direct_late++;
          direct_on_time = 0;
          if (direct_budget_us < DIRECT_BUDGET_MAX_US) direct_budget_us += 500;
        } else if (++direct_on_time >= 600) {
          direct_on_time = 0;
          if (direct_budget_us > DIRECT_BUDGET_MIN_US) direct_budget_us -= 100;
        }
      } else if (!menu_open) {
        // Peak cost with a slow decay towards the current cost (about 1 s).
        cost_peak_us = cost > cost_peak_us ? cost : cost_peak_us - (cost_peak_us - cost) / 64;
        if (late) {
          if (margin_us < LATCH_MARGIN_MAX_US) margin_us += 500;
          on_time_run = 0;
        } else if (++on_time_run >= 600) {    // ~10 s without a miss: tighten a little
          if (margin_us > LATCH_MARGIN_MIN_US) margin_us -= 100;
          on_time_run = 0;
        }
      }
      visible_us = late ? deadline + refresh_period_us : deadline;
    } else if (immediate_flip) {
      visible_us = t_done;    /* on screen from now on (partly, until the next refresh) */
    } else {
      visible_us = visible_time(t_done);
    }
    stream_stats_on_present(render_us, swap_us, receive_us, t_done, visible_us, !immediate_flip);
    frame_trace_on_flip(frame_number, t_done, visible_us, !immediate_flip);
    latency_test_on_visible(frame_number, visible_us);
    press_meter_on_visible(frame_number, visible_us);
  }
  return 0;
}

static bool vblank_clock_start(void) {
  vblank_running = true;
  vblank_thread = sceKernelCreateThread("vid_vblank", vblank_thread_main, STREAM_THREAD_PRIORITY, 0x4000, 0, 0, NULL);
  if (vblank_thread < 0) {
    vblank_running = false;
    return false;
  }
  thread_place(vblank_thread, CORE_UI);
  sceKernelStartThread(vblank_thread, 0, NULL);
  return true;
}

static void vblank_clock_stop(void) {
  if (vblank_running) {
    vblank_running = false;
    SceUInt timeout = 1000000;
    int thread_ret = 0;
    sceKernelWaitThreadEnd(vblank_thread, &thread_ret, &timeout);
    sceKernelDeleteThread(vblank_thread);
  }
  vblank_thread = -1;
}

static bool display_start(void) {
  slot_mutex = sceKernelCreateMutex("vid_slots", 0, 0, NULL);
  ready_sema = sceKernelCreateSema("vid_ready", 0, 0, 64, NULL);
  if (slot_mutex < 0 || draw_mutex < 0 || ready_sema < 0)
    return false;
  ready_seq = 0;
  display_running = true;
  // 256 KB of stack, as moonlight-common-c's threads: this thread draws the quick
  // menu and the statistics, and a glyph not drawn before is rendered here by
  // FreeType, whose auto-hinter took up to 69 KB on a PC (Poppins).
  display_thread = sceKernelCreateThread("vid_display", display_thread_main, STREAM_THREAD_PRIORITY, 0x40000, 0, 0, NULL);
  if (display_thread < 0) {
    display_running = false;
    return false;
  }
  thread_place(display_thread, CORE_UI);
  thread_stats_register(TS_DISPLAY, display_thread);
  sceKernelStartThread(display_thread, 0, NULL);
  return true;
}

static void display_stop(void) {
  if (display_running) {
    display_running = false;
    if (ready_sema >= 0)
      sceKernelSignalSema(ready_sema, 1);
    SceUInt timeout = 1000000;
    int thread_ret = 0;
    sceKernelWaitThreadEnd(display_thread, &thread_ret, &timeout);
    sceKernelDeleteThread(display_thread);
  }
  display_thread = -1;
  if (ready_sema >= 0) { sceKernelDeleteSema(ready_sema); ready_sema = -1; }
  if (slot_mutex >= 0) { sceKernelDeleteMutex(slot_mutex); slot_mutex = -1; }
}

/*
 * Decoder catch-up (idea and method from VitaRPS5, issue #413).
 *
 * The hardware decoder hands back at most one picture per sceAvcdecDecode
 * call, so each call that returns none leaves one more picture inside for the
 * rest of the stream: one frame of delay that never goes away. When pictures
 * are held (fed - handed > floor), one extra call with an empty access unit
 * feeds nothing and only lets the decoder hand a picture back.
 *
 * An empty answer means the pictures inside are not ready: the floor rises to
 * the current hold so the same level is not probed again, and steps back down
 * every few seconds. An error turns the catch-up off for the session.
 *
 * (The stronger catch-up of 1.6.0-beta.4 to 1.7.0-beta.3, which kept the
 * floor at the first empty answer and asked again a little later, was
 * removed in beta.4.)
 */
typedef enum { PULL_NOT_TRIED, PULL_GOT_PICTURE, PULL_NO_PICTURE, PULL_FAILED } pull_result;

static pull_result decoder_pull(const SceAvcdecAu *fed_au, SceAvcdecArrayPicture *array_picture,
                                struct SceAvcdecPicture *picture, uint64_t now_us) {
  if (!config.decoder_catchup || pull_disabled || dec_handed == 0)
    return PULL_NOT_TRIED;
  if (pull_floor > pull_base && now_us - pull_floor_change_us >= PULL_FLOOR_DECAY_US) {
    pull_floor--;
    pull_floor_change_us = now_us;
  }
  if (dec_fed - dec_handed <= pull_floor)
    return PULL_NOT_TRIED;

  SceAvcdecAu pull_au = *fed_au;
  pull_au.es.pBuf = NULL;
  pull_au.es.size = 0;
  picture->info.pts.lower = 0xFFFFFFFF;
  picture->info.pts.upper = 0xFFFFFFFF;
  array_picture->numOfOutput = 0;
  int ret = sceAvcdecDecode(decoder, &pull_au, array_picture);
  if (ret < 0) {
    pull_disabled = true;
    LOGW("video", "decoder catch-up: error 0x%x, turned off for this stream", ret);
    return PULL_FAILED;
  }
  if (array_picture->numOfOutput == 1) {
    dec_handed++;
    return PULL_GOT_PICTURE;
  }
  pull_floor = dec_fed - dec_handed;
  pull_floor_change_us = now_us;
  if (!pull_base_set) {
    pull_base = pull_floor;
    pull_base_set = true;
    LOGI("video", "decoder catch-up: %u picture%s kept by the decoder at the first empty answer", (unsigned)pull_base,
         pull_base == 1 ? "" : "s");
  }
  return PULL_NO_PICTURE;
}

/* Frame number carried by the picture the decoder just handed back (it copies
 * the pts of the access unit); -1 when it cannot be trusted. */
static int picture_frame_number(const struct SceAvcdecPicture *picture, int fed_frame) {
  if (picture->info.pts.upper != 0)
    return -1;
  uint32_t lag = (uint32_t)fed_frame - picture->info.pts.lower;
  return lag < 64 ? (int)picture->info.pts.lower : -1;
}

/* Frame of the picture just handed back (dec_handed already counts it): its
 * pts, checked against its place in the feeding order, which stands in when
 * the pts cannot be trusted. */
static int handed_frame(const struct SceAvcdecPicture *picture, int fed_frame) {
  int by_order = -1;
  if (dec_handed > 0 && dec_fed - dec_handed < FED_RING) {
    by_order = fed_ring[(dec_handed - 1) % FED_RING];
    if ((uint32_t)fed_frame - (uint32_t)by_order >= 64)
      by_order = -1;
  }
  int by_pts = picture_frame_number(picture, fed_frame);
  if (by_pts >= 0 && by_order >= 0) {
    order_checked++;
    if (by_pts != by_order)
      order_mismatch++;
  }
  return by_pts >= 0 ? by_pts : by_order;
}

/* ---- Two-step decoder: the decode calls ---- */

/* Advanced > Decoder's signal (2.1). What is taken above for a state is a time
 * to wait, in microseconds (docs/design/hardware.md): with 0 the call returns
 * at once and the picture is asked for every 0.5 ms; with a real time it sleeps
 * until the decoder says that the picture is there. Never when frames pile up:
 * the decoder then takes the next one while it works. The signal can be that of
 * the picture before, and the time can run out: the reads go on after it, as
 * without the signal. A refusal, or a signal that brings nothing, turns it off
 * for the rest of the stream. */
#define SIGNAL_WAIT_US   12500
#define SIGNAL_TRY       240          /* waits after which it is judged */
#define WAIT_RAN_OUT     0x80028005u  /* the kernel's "timed out" */

static void signal_off(const char *why, int ret) {
  signal_on = false;
  signal_refused = true;
  LOGW("video", "decoder's signal turned off for this stream: %s (0x%08x; %u waits, %u with their picture)", why,
       (unsigned)ret, sig_waits, sig_there);
}

static int two_step_feed(SceAvcdecAu *au, bool *waited) {
  signal_on = signal_wanted && !signal_refused;
  *waited = signal_on && LiGetPendingVideoFrames() < TWO_STEP_QUEUE_STOP;
  two_step_state = *waited ? SIGNAL_WAIT_US : 0;
  uint64_t t = LiGetMicroseconds();
  int ret = sceAvcdecDecodeAuInternal(decoder, au, &two_step_state);
  two_step_state = 0;
  if (!*waited)
    return ret;
  sig_waits++;
  sig_us_total += LiGetMicroseconds() - t;
  if ((unsigned)ret == WAIT_RAN_OUT) {
    sig_ran_out++;
    return 0;   /* the frame is in, its picture not out yet */
  }
  if (ret < 0 && (unsigned)ret != TWO_STEP_ES_FULL && (unsigned)ret != TWO_STEP_ES_INVALID)
    signal_off("refused", ret);
  return ret;
}

static void signal_judge(bool there) {
  if (there)
    sig_there++;
  if (sig_waits == SIGNAL_TRY && sig_there < SIGNAL_TRY / 2)
    signal_off("the picture is seldom there after it", 0);
}

/* One read: a ready picture into the texture of pictures->pPicture[0]; no
 * work picture (numOfElm 0, as every other project leaves it). */
static int two_step_get(SceAvcdecArrayPicture *pictures) {
  struct SceAvcdecPicture wp;
  struct SceAvcdecPicture *wpp = &wp;
  SceAvcdecArrayPicture work;
  memset(&wp, 0, sizeof(wp));
  memset(&work, 0, sizeof(work));
  work.pPicture = &wpp;
  pictures->numOfOutput = 0;
  return sceAvcdecDecodeGetPictureWithWorkPictureInternal(decoder, pictures, &work, &two_step_state);
}

/* The frame in, then the picture that is ready, if any. "No room yet": a
 * picture is taken out first, then the frame is offered again (VitaIPTV). */
static int two_step_decode(SceAvcdecAu *au, SceAvcdecArrayPicture *pictures) {
  bool waited;
  int ret = two_step_feed(au, &waited);
  if ((unsigned)ret == TWO_STEP_ES_FULL) {
    ts_full++;
    int got = two_step_get(pictures);
    if (got < 0)
      return got;
    ret = sceAvcdecDecodeAuInternal(decoder, au, &two_step_state);
    if (ts_full <= 3)
      LOGI("video", "two-step decoder: no room for frame %u, a picture taken out first, frame given again -> 0x%08x",
           (unsigned)au->pts.lower, (unsigned)ret);
    if (ret < 0 && (unsigned)ret != TWO_STEP_ES_INVALID)
      return ret;
    return 0;   /* the picture taken out stands for this call */
  }
  if ((unsigned)ret == TWO_STEP_ES_INVALID) {
    if (ts_invalid++ < 5)
      LOGI("video", "two-step decoder: frame %u called invalid (0x8062000D), continuing", (unsigned)au->pts.lower);
  } else if (ret < 0) {
    return ret;
  }
  ret = two_step_get(pictures);
  if (waited && signal_on)
    signal_judge(ret >= 0 && pictures->numOfOutput > 0);
  return ret;
}

/* Whether to stop reading the decoder for this call (see the comment at
 * TWO_STEP_POLL_US): too long after the feed; or the next frame waits and this
 * call already has a picture to show (another read would overwrite it); or
 * frames pile up while the decoder still has room. */
static bool two_step_poll_stop(uint64_t t_fed, bool had_picture) {
  if (LiGetMicroseconds() - t_fed >= TWO_STEP_POLL_MAX_US)
    return true;
  int waiting = LiGetPendingVideoFrames();
  if (waiting <= 0)
    return false;
  if (had_picture)
    return true;
  bool full = dec_fed - dec_handed >= TWO_STEP_MAX_AHEAD;
  if (waiting >= TWO_STEP_QUEUE_STOP && !full)
    return true;
  ts_waited++;
  if (full)
    ts_capped++;
  return false;
}

/* After the frame went in: the picture is asked for again every
 * TWO_STEP_POLL_US while the decoder holds some, until two_step_poll_stop().
 * A picture that comes out while no frame waits replaces the one already in
 * the texture (as the catch-up does). Returns how many came out, -1 on an
 * error; *frame and *out_us describe the last one. */
static int two_step_poll(SceAvcdecArrayPicture *pictures, struct SceAvcdecPicture *picture, uint64_t t_fed,
                         int fed_frame, bool had_picture, int *frame, uint64_t *out_us) {
  int got = 0;
  while (dec_fed - dec_handed > 0) {
    if (two_step_poll_stop(t_fed, had_picture))
      break;
    uint64_t t_read = LiGetMicroseconds();
    sceKernelDelayThread(TWO_STEP_POLL_US);
    picture->info.pts.lower = 0xFFFFFFFF;
    picture->info.pts.upper = 0xFFFFFFFF;
    int ret = two_step_get(pictures);
    ts_polls++;
    ts_read_us_total += LiGetMicroseconds() - t_read;
    if (ret < 0) {
      LOGW("video", "two-step decoder: read error 0x%08x", (unsigned)ret);
      return -1;
    }
    bool out = pictures->numOfOutput > 0;
    stream_stats_on_decoder_pull(out);
    if (!out)
      continue;
    dec_handed++;
    if (had_picture) {
      stream_stats_on_frame_replaced();
      frame_trace_on_replaced(*frame >= 0 ? *frame : fed_frame);
    }
    had_picture = true;
    *frame = handed_frame(picture, fed_frame);
    *out_us = LiGetMicroseconds();
    ts_polled++;
    ts_poll_us_total += *out_us - t_fed;
    got++;
  }
  return got;
}

/* A frame on its way through the decoder (vita_submit_decode_unit). */
typedef struct {
  PDECODE_UNIT unit;
  uint32_t length;                       /* bytes in decoder_buffer */
  int slot;                              /* the texture it is decoded into */
  struct SceAvcdecPicture picture;
  bool has_output;                       /* the decoder gave a picture */
  int shown_frame;                       /* its frame number, -1 when not known */
  uint64_t out_us;                       /* when it came out */
  uint32_t decode_us;                    /* length of the decoder call */
  int how;                               /* FRAME_TRACE_*: which call gave it */
} decoding;

/* 1. Statistics: frame number, size and arrival times (stream_stats.c), and the
 * frame trace when one runs (Quick menu, frame_trace.h). */
static void note_arrival(PDECODE_UNIT unit) {
  pts_ring[(uint32_t)unit->frameNumber % PTS_RING] = unit->presentationTimeUs;
  host_ring[(uint32_t)unit->frameNumber % PTS_RING] = unit->frameHostProcessingLatency;
  uint64_t t_submit = LiGetMicroseconds();
  stream_stats_on_frame(unit->frameNumber, unit->frameType, unit->fullLength, unit->receiveTimeUs, unit->enqueueTimeUs,
                        unit->frameHostProcessingLatency, t_submit, unit->presentationTimeUs);
  frame_trace_on_frame(unit->frameNumber, unit->frameType == FRAME_TYPE_IDR,
                       unit->fullLength > 0 ? (uint32_t)unit->fullLength : 0, unit->frameHostProcessingLatency,
                       unit->presentationTimeUs, unit->receiveTimeUs, unit->enqueueTimeUs, t_submit);
}

/* How many reference frames the PC's encoder declares, before the rewrite sets
 * 1: logged once per stream, and when it changes. More than the decoder was
 * made for would break the picture. */
static void log_source_refs(void) {
  int source_refs = gs_sps_source_ref_frames();
  if (source_refs == sps_refs_logged)
    return;
  sps_refs_logged = source_refs;
  if (source_refs > (int)init->numOfRefFrames)
    LOGW("video", "the PC's encoder declares %d reference frames, the decoder was made for %u: the picture may break up",
         source_refs, (unsigned)init->numOfRefFrames);
  else
    LOGI("video", "the PC's encoder declares %d reference frame%s (decoder made for %u)", source_refs,
         source_refs == 1 ? "" : "s", (unsigned)init->numOfRefFrames);
}

/* 2. The frame arrives as a chain of buffers: puts them one after the other in
 * decoder_buffer. The SPS (stream parameters) goes through gs_sps_fix
 * (libgamestream/sps.c), which sets the low-latency hints for the decoder: no
 * reordering, max_dec_frame_buffering = 1. False when there is no memory. */
static bool gather_frame(decoding *d) {
  // The patched SPS can be a few bytes longer than the one received.
  size_t needed = (size_t)d->unit->fullLength + SPS_GROWTH_MAX + AV_INPUT_BUFFER_PADDING_SIZE;
  if (decoder_buffer_size < needed) {
    char *bigger = realloc(decoder_buffer, needed);
    if (bigger == NULL) {
      // Keep the old buffer and skip this frame: the next key frame resynchronises.
      LOGE("video", "could not grow the decoder buffer to %u bytes", (unsigned)needed);
      return false;
    }
    decoder_buffer = bigger;
    decoder_buffer_size = needed;
  }
  uint32_t length = 0;
  for (PLENTRY entry = d->unit->bufferList; entry != NULL; entry = entry->next) {
    if (entry->bufferType == BUFFER_TYPE_SPS) {
      gs_sps_fix(entry, GS_SPS_BITSTREAM_FIXUP, decoder_buffer, &length);
      log_source_refs();
    } else {
      memcpy(decoder_buffer + length, entry->data, entry->length);
      length += entry->length;
    }
  }
  // Zero padding after the data, as hardware bitstream readers expect.
  memset(decoder_buffer + length, 0, AV_INPUT_BUFFER_PADDING_SIZE);
  // The real length: the original code passed fullLength, which is wrong
  // whenever patching the SPS changed its size (key frames).
  d->length = length;
  return true;
}

/* Where the decoder writes the picture: a texture nobody is drawing. */
static void prepare_picture(decoding *d) {
  struct SceAvcdecPicture *picture = &d->picture;
  d->slot = slot_acquire_for_decode();
  picture->size = sizeof(*picture);
  const bool yuv = decode_yuv && !direct_on();
  slots[d->slot].yuv = yuv;
  picture->frame.pixelType = yuv ? SCE_AVCDEC_PIXELFORMAT_YUV420_PACKED_RASTER : SCE_AVCDEC_PIXELFORMAT_RGBA8888;
  picture->frame.framePitch = image_scaling.texture_width;
  picture->frame.frameWidth = image_scaling.texture_width;
  picture->frame.frameHeight = image_scaling.texture_height;
  picture->frame.pPicture[0] = vita2d_texture_get_datap(slots[d->slot].tex);
  // GXM's two-plane YUV420 texture expects the V/U plane right after the Y plane.
  if (yuv)
    picture->frame.pPicture[1] = (uint8_t *)picture->frame.pPicture[0] + image_scaling.texture_width * image_scaling.texture_height;
  picture->info.pts.lower = 0xFFFFFFFF;
  picture->info.pts.upper = 0xFFFFFFFF;
}

/* Spaced decoder calls: waits when the previous one is too recent. Returns the
 * time at which the decoder is called. */
static uint64_t wait_for_spacing(void) {
  uint64_t now = LiGetMicroseconds();
  if (last_feed_us == 0 || now - last_feed_us >= SPACING_MIN_US ||
      LiGetPendingVideoFrames() >= SPACING_SKIP_QUEUE)
    return now;
  uint32_t wait_us = (uint32_t)(SPACING_MIN_US - (now - last_feed_us));
  sceKernelDelayThread(wait_us);
  spacing_waits++;
  spacing_wait_total_us += wait_us;
  return LiGetMicroseconds();
}

/* A picture came out of the decoder: which frame it is. */
static void take_picture(decoding *d, int how, uint64_t out_us) {
  d->shown_frame = handed_frame(&d->picture, d->unit->frameNumber);
  d->has_output = true;
  d->how = how;
  d->out_us = out_us;
}

/* 3. Decodes the frame, then takes back what the decoder still holds: by the
 * later reads of the two-step decoder, or by the catch-up. False when the
 * decoder failed: a key frame is needed. */
static bool decode_frame(decoding *d) {
  SceAvcdecAu au = {0};
  struct SceAvcdecPicture *pictures = &d->picture;
  SceAvcdecArrayPicture array_picture = {.numOfElm = 1, .pPicture = &pictures};
  const int frame_number = d->unit->frameNumber;
  au.es.pBuf = decoder_buffer;
  au.es.size = d->length;
  au.dts.lower = 0xFFFFFFFF;
  au.dts.upper = 0xFFFFFFFF;
  // Tag the access unit with its frame number: the decoder copies the pts of the
  // picture it outputs into picture.info.pts, which tells which frame is shown and
  // how many frames the decoder is holding back.
  au.pts.lower = (uint32_t)frame_number;

  uint64_t t_fed = wait_for_spacing();
  bool gap_known = last_feed_us != 0;
  int gap = gap_known && t_fed - last_feed_us < SPACING_CLOSE_US ? 0 : 1;
  last_feed_us = t_fed;
  int ret = two_step ? two_step_decode(&au, &array_picture) : sceAvcdecDecode(decoder, &au, &array_picture);
  uint64_t t_done = LiGetMicroseconds();
  d->decode_us = (uint32_t)(t_done - t_fed);
  frame_trace_on_decode(frame_number, t_fed, t_done);
  if (ret < 0) {
    stream_stats_on_decode(d->decode_us, ret, false, STREAM_STATS_HOLD_UNKNOWN);
    LOGW("video", "decode error 0x%x on frame %d (%u bytes)", ret, frame_number, (unsigned)d->length);
    return false;
  }

  bool at_once = array_picture.numOfOutput == 1;
  fed_ring[dec_fed % FED_RING] = frame_number;
  dec_fed++;
  if (at_once)
    dec_handed++;
  if (gap_known) {
    gap_calls[gap]++;
    if (!at_once)
      gap_empty[gap]++;
  }
  if (at_once) {
    take_picture(d, FRAME_TRACE_FROM_DECODE, t_done);
    frame_trace_on_picture(d->shown_frame >= 0 ? d->shown_frame : frame_number, t_done, dec_fed - dec_handed,
                           FRAME_TRACE_FROM_DECODE);
  }

  if (two_step) {
    // The picture asked for again until the next frame.
    if (at_once)
      ts_at_once++;
    int polled = two_step_poll(&array_picture, &d->picture, t_done, frame_number, at_once, &d->shown_frame, &d->out_us);
    if (polled < 0) {
      stream_stats_on_decode(d->decode_us, -1, false, STREAM_STATS_HOLD_UNKNOWN);
      return false;
    }
    if (polled > 0) {
      d->has_output = true;
      d->how = FRAME_TRACE_FROM_POLL;
    } else if (!at_once) {
      ts_none++;
    }
  } else {
    // Catch-up: take one more picture out when the decoder is holding some back.
    // A pulled picture replaces the one just decoded (same texture), which is
    // therefore skipped on screen: that skip is the delay being recovered.
    switch (decoder_pull(&au, &array_picture, &d->picture, t_done)) {
      case PULL_NO_PICTURE:
        stream_stats_on_decoder_pull(false);
        break;
      case PULL_GOT_PICTURE:
        stream_stats_on_decoder_pull(true);
        if (at_once) {
          stream_stats_on_frame_replaced();
          frame_trace_on_replaced(d->shown_frame >= 0 ? d->shown_frame : frame_number);
        }
        take_picture(d, FRAME_TRACE_FROM_PULL, LiGetMicroseconds());
        break;
      case PULL_FAILED:
        // The texture may be partly written: show nothing from this call.
        stream_stats_on_decode(d->decode_us, -1, false, STREAM_STATS_HOLD_UNKNOWN);
        return false;
      default:
        break;
    }
  }
  stream_stats_on_decode(d->decode_us, ret, d->has_output, dec_fed - dec_handed);
  return true;
}

/* 4. Hands the picture to the display thread, after the measures that look at
 * it. */
static void show_picture(decoding *d) {
  const int frame = d->shown_frame >= 0 ? d->shown_frame : d->unit->frameNumber;
  const uint64_t receive_us = stream_stats_receive_time(frame);
  const uint64_t pts_us = pts_ring[(uint32_t)frame % PTS_RING];
  if (d->how != FRAME_TRACE_FROM_DECODE)
    frame_trace_on_picture(frame, d->out_us, dec_fed - dec_handed, d->how);
  // In-game delay meter: a picture of this frame left the decoder (before it is
  // handed to the display thread, which completes the measure).
  press_meter_on_decoded(frame, d->out_us);

  // Press-to-picture test (quick menu): the centre of the picture tells when
  // the test page turned white.
  if (latency_test_watching())
    latency_test_on_decoded(frame, d->picture.frame.pPicture[0], slots[d->slot].yuv, (int)image_scaling.texture_width,
                            (int)image_scaling.texture_height, d->out_us, receive_us,
                            (uint32_t)host_ring[(uint32_t)frame % PTS_RING] * 100u);

  // A frame much later than the previous one (adaptive_logic.h), for the
  // statistics, in every mode.
  if (adapt_lateness(&adapt_arr, frame, receive_us, pts_us) >= ADAPT_LATE_US)
    stream_stats_on_late_arrival();

  slot_publish(d->slot, frame, receive_us);
}

/*
 * Called by moonlight-common-c for each complete video frame, on its VideoDec
 * thread (priority and core set in thread_policy.c): statistics, the frame
 * copied for the decoder, the hardware decoding straight into a texture, and
 * that texture handed to the display thread.
 */
static int vita_submit_decode_unit(PDECODE_UNIT unit) {
  decoding d = {.unit = unit, .shown_frame = -1, .how = FRAME_TRACE_FROM_DECODE};
  note_arrival(unit);
  if (!gather_frame(&d))
    return DR_NEED_IDR;
  prepare_picture(&d);
  bool decoded = decode_frame(&d);
  if (decoded && d.has_output)
    show_picture(&d);
  else
    slot_set_free(d.slot);
  if (!decoded && direct_ready && slots[d.slot].yuv != decode_yuv && ++direct_errors == 3) {
    direct_refused = true;
    LOGW("video", "direct display: the decoder fails with its format, pictures drawn as usual");
  }
  return decoded ? DR_OK : DR_NEED_IDR;
}

void draw_streaming(vita2d_texture *frame_texture) {
  // A picture that covers the whole screen overwrites every pixel: clearing
  // first would be a redundant full-screen write (dubleyu/vita-moonlight-relay).
  // Letterboxed or cropped layouts still need the black borders.
  bool covers_screen = image_scaling.origin_x == 0 && image_scaling.origin_y == 0 &&
                       image_scaling.region_x1 == 0 && image_scaling.region_y1 == 0 &&
                       image_scaling.region_x2 == SCREEN_WIDTH && image_scaling.region_y2 == SCREEN_HEIGHT;
  if (!covers_screen)
    vita2d_clear_screen();
  vita2d_draw_texture_part(frame_texture,
                           image_scaling.origin_x,
                           image_scaling.origin_y,
                           image_scaling.region_x1,
                           image_scaling.region_y1,
                           image_scaling.region_x2,
                           image_scaling.region_y2);
}

void draw_fps() {
  if (config.stats_level != STATS_NONE)
    stream_stats_draw_overlay(config.stats_level == STATS_FULL);
}

static void note_picture(uint64_t now) {
  last_picture_us = now;
  last_picture_ms = picture_mark(now);
}

/* General > Connection warning, over the picture (net_indicator_logic.h).
 * new_picture: a new frame is being drawn (else the last one again). */
static void draw_net_warning(bool new_picture) {
  uint64_t now = LiGetMicroseconds();
  if (net_reset) {
    net_reset = false;
    memset(&net_state, 0, sizeof(net_state));
    last_picture_us = 0;
  }
  if (new_picture)
    note_picture(now);
  ni_view v = ni_update(&net_state, ni_cause(net_poor, last_picture_us, now), now);
  net_drawn = v;
  if (config.net_indicator != NET_INDICATOR_OFF)
    netwarn_draw(v.level, v.phrase, config.net_indicator, config.stats_level == STATS_NONE ? 0 : config.stats_level == STATS_LIGHT ? 40 : 108);
}

static void draw_indicators(bool new_picture) {
  draw_net_warning(new_picture);

  if (dc_tracker.currently_sprinting) {
    vita2d_font_draw_text(font, 40, 50, RGBA8(0xFF, 0xFF, 0xFF, 0xAA), 48, ICON_SPRINTING);
  }

  latency_test_draw();   /* press-to-picture test: progress, then its result */
  if (!quickmenu_is_open())
    gamesay_draw();
}

/* Display thread, no new frame to draw: the last picture is drawn again when
 * the warning must change (the picture stopped, its words give way to the
 * sign), else a frozen stream would show nothing. Only while that picture is
 * still in its slot, untouched by the decoder. */
static void redraw_for_warning(void) {
  if (config.net_indicator == NET_INDICATOR_OFF || last_drawn_slot < 0 || !active_video_thread || net_reset)
    return;
  uint64_t now = LiGetMicroseconds();
  ni_state probe = net_state;
  ni_view v = ni_update(&probe, ni_cause(net_poor, last_picture_us, now), now);
  if (v.level == net_drawn.level && v.phrase == net_drawn.phrase)
    return;
  int slot = last_drawn_slot;
  sceKernelLockMutex(slot_mutex, 1, NULL);
  bool same = (slots[slot].state == SLOT_FREE || slots[slot].state == SLOT_ON_SCREEN) && slots[slot].gen == last_drawn_gen;
  const bool on_screen = slots[slot].state == SLOT_ON_SCREEN;   /* it stays so: the decoder keeps away from it */
  if (same && !on_screen)
    slots[slot].state = SLOT_DRAWING;
  sceKernelUnlockMutex(slot_mutex, 1);
  if (!same)
    return;
  sceKernelLockMutex(draw_mutex, 1, NULL);
  if (active_video_thread) {
    uint32_t render_us, swap_us;
    draw_and_flip(slot_texture(slot), &render_us, &swap_us, false);
  }
  sceKernelUnlockMutex(draw_mutex, 1);
  if (!on_screen)
    slot_set_free(slot);
}

uint32_t vitavideo_since_picture_ms(void) {
  uint32_t last = last_picture_ms;   /* before the time: it can only be older */
  return active_video_thread ? picture_silent_ms(last, LiGetMicroseconds()) : 0;
}

bool vitavideo_has_picture(void) {
  return last_picture_ms != 0;
}

void vitavideo_start() {
  net_reset = true;   /* the pause is not a lost picture */
  last_picture_ms = 0;
  adapt_arrivals_reset(&adapt_arr);   /* the pause is not a late frame (decode thread idle while paused) */
  active_video_thread = true;
  // The display thread paces itself; vita2d must not block its swaps.
  vita2d_set_vblank_wait(false);
}

void vitavideo_stop() {
  latency_test_stop();   /* a pause ends a press-to-picture test: it must not go on pressing A after it */
  vita2d_set_vblank_wait(true);
  active_video_thread = false;
  // Let a draw in progress finish before the menus start drawing.
  if (draw_mutex >= 0) {
    sceKernelLockMutex(draw_mutex, 1, NULL);
    sceKernelUnlockMutex(draw_mutex, 1);
  }
}

void vitavideo_show_poor_net_indicator() {
  net_poor = true;
}

void vitavideo_hide_poor_net_indicator() {
  net_poor = false;
}

void vitavideo_request_display_mode(int mode) {
  if (mode == DISPLAY_MODE_SMOOTH || mode == DISPLAY_MODE_LOW_LATENCY)
    pending_display_mode = mode;
}

void vitavideo_use_signal(bool on) {
  signal_wanted = on;
}

void vitavideo_use_direct(bool on) {
  direct_wanted = on;
}

bool vitavideo_direct_refused(void) {
  return !direct_ready || direct_refused;
}

bool vitavideo_signal_refused(void) {
  return signal_refused;
}

int vitavideo_initialized() {
  return video_status != NOT_INIT;
}

DECODER_RENDERER_CALLBACKS decoder_callbacks_vita = {
  .setup = vita_setup,
  .cleanup = vita_cleanup,
  .submitDecodeUnit = vita_submit_decode_unit,
  // No CAPABILITY_DIRECT_SUBMIT: decoding runs on common-c's VideoDec thread,
  // so the VideoRecv thread keeps reading the network meanwhile.
  .capabilities = CAPABILITY_SLICES_PER_FRAME(2)
};
