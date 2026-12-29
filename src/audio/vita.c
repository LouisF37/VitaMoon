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

#include "../log.h"
#include "reserve.h"
#include "sound_out.h"
#include "../audio.h"
#include "../config.h"
#include "../debug.h"

#include <stdio.h>
#include <string.h>
#include <opus/opus_multistream.h>
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "../video/stream_stats.h"
#include "../thread_policy.h"
#include "../video/thread_stats.h"

#include <Limelight.h>

enum {
  VITA_AUDIO_INIT_OK        = 0,
  VITA_AUDIO_ERROR_BAD_OPUS = 0x80020001,
  VITA_AUDIO_ERROR_PORT     = 0x80020002,
};

/*
 * Two output modes (setting "Low-latency audio"):
 *
 * Decoding runs on moonlight-common-c's AudioDec thread (the renderer does
 * not declare CAPABILITY_DIRECT_SUBMIT): the AudioRecv thread only reads the
 * network, as in dubleyu/vita-moonlight-relay and juanjsebgarcia/vita-moonlight.
 * CAPABILITY_SLOW_OPUS_DECODER makes the PC send 10 ms packets instead of 5
 * (tried in the 1.1 betas and in 1.6.0-beta.3: play.c says why not).
 *
 * Classic (original): packets are accumulated up to 20 ms, then handed to a
 * 20 ms audio port, which blocks until the previous 20 ms have played. Two
 * blocks are used in turn, so a block is never rewritten while it may still be
 * playing. After a network stall, packets that queued up beyond 60 ms are
 * decoded (to keep the decoder's state) but not played, so the sound does not
 * stay behind the picture (dubleyu/vita-moonlight-relay).
 *
 * Low latency: decoded packets go into a ring buffer; a dedicated thread feeds a
 * 5.33 ms port (256 frames; the port size must be a multiple of 64 frames) and
 * the receive thread never blocks on audio. The ring is an adaptive jitter
 * buffer:
 *   - playback (re)starts once a cushion ("target") is buffered;
 *   - the target follows the longest wait between two packets of the last
 *     quarter of an hour, up to 80 ms (reserve.h);
 *   - a gap (the ring ran empty) is softened: the sound fades out over its own
 *     end played backwards, and fades in when it comes back, instead of
 *     stopping and starting dead;
 *   - delay that builds up (a burst after a Wi-Fi stall, clock drift between
 *     PC and Vita) is trimmed back to the target, based on the smallest cushion
 *     seen over the last half second; a cushion that is too small, by the
 *     largest one seen, grows by a few milliseconds played twice. Both with a
 *     short cross-fade, between two places that sound alike.
 *
 * In both modes a lost packet is replaced by Opus loss concealment, which
 * keeps the timing and avoids a hard gap.
 */
#define FRAME_SIZE 240
#define VITA_SAMPLES 960
#define BUFFER_SIZE (2 * VITA_SAMPLES)

#define LL_GRAIN 256            /* frames per port write: 5.33 ms at 48 kHz */
#define LL_RING_FRAMES 16384    /* ring capacity: 341 ms (power of two), for what a cut brings at once */
#define LL_TRIM_SLACK 240       /* extra cushion tolerated before trimming: 5 ms */
#define LL_HARD_EXCESS 2880     /* trim at once above target + 60 ms */
#define LL_WINDOW_GRAINS 96     /* the cushion is judged over ~0.5 s */
#define LL_XFADE 64             /* cross-fade length when the place changes: 1.3 ms */
#define LL_LOOK 240             /* two places that sound alike are looked for over 5 ms */
#define LL_GROW 120             /* what is played twice: 2.5 to 7.5 ms, twice a second at most */
#define LL_OUT_BUFFERS 4        /* output blocks used in rotation */
#define LL_MAX_PACKET 960       /* largest Opus packet accepted: 20 ms */

#define CLASSIC_CATCHUP_MS 60   /* audio queued beyond this is skipped (classic mode) */

static int decode_offset;
static int port = -1;
static int samples_per_frame = FRAME_SIZE;
static int classic_block = 0;     /* which of the two classic output blocks is filled */

static int active_audio_thread = true;
static OpusMSDecoder* decoder = NULL;

static short buffer[2][BUFFER_SIZE];

/* Low-latency mode state. Single producer (receive thread writes ll_head),
 * single consumer (output thread writes ll_tail): no lock needed. */
static bool ll_mode = false;
static short ll_ring[LL_RING_FRAMES * 2];
static uint32_t ll_head;
static uint32_t ll_tail;
static short ll_packet[LL_MAX_PACKET * 2];
static float decoded[LL_MAX_PACKET * 2];
static sound_loud loud;                 /* the AudioDec thread only */
/* The SDK does not say whether sceAudioOutOutput copies the block before it
 * returns, so a block is not rewritten until three more have been handed over
 * (same precaution as VitaRPS5). */
static short ll_out[LL_OUT_BUFFERS][LL_GRAIN * 2];
static volatile bool ll_running = false;
static SceUID ll_thread = -1;

/* Sound gap diagnostics (written by the AudioDec thread, read by the output
 * thread): when the last packet came, and packets lost since the last gap; the
 * longest wait between two packets since the output thread last asked. */
static uint64_t last_packet_us = 0;     /* __atomic: 64 bits on a 32-bit CPU */
static volatile uint32_t lost_packets = 0;
static uint32_t longest_wait_us = 0;    /* __atomic */
static sound_reserve reserve;           /* the output thread only; kept from one stream to the next */
static uint32_t gap_count = 0;

/* Output thread, when the sound comes back after a gap: one log line saying
 * whether it had stopped coming (long wait: Wi-Fi or PC) or came too slowly
 * for the output (short wait: the Vita side). At most one line a second; the
 * gaps in between are counted in the next one. */
static void log_gap(uint32_t wait_us) {
  static uint64_t last_log_us = 0;
  static uint32_t unlogged = 0;
  uint64_t now = LiGetMicroseconds();
  if (last_log_us != 0 && now - last_log_us < 1000000) {
    unlogged++;
    return;
  }
  uint32_t lost = __atomic_exchange_n(&lost_packets, 0, __ATOMIC_RELAXED);
  LOGI("audio", "sound gap %u: %u ms between two packets, %d packets waiting, %u lost and %u gaps not logged "
       "since the previous line, reserve now %u ms",
       gap_count, wait_us / 1000, LiGetPendingAudioFrames(), lost, unlogged, reserve.target_us / 1000);
  unlogged = 0;
  last_log_us = now;
}

static inline uint32_t frames_to_us(uint32_t frames) {
  return frames * 125 / 6; /* 1e6 / 48000 */
}

static inline uint32_t us_to_frames(uint32_t us) {
  return us * 6 / 125;
}

static inline void ring_read(uint32_t pos, short *left, short *right) {
  uint32_t idx = pos & (LL_RING_FRAMES - 1);
  *left = ll_ring[2 * idx];
  *right = ll_ring[2 * idx + 1];
}

/* The last block before a gap: the `left` frames there still are, then the
 * sound before them played backwards while it fades out. Backwards, it goes on
 * from the value it had: no click. Those frames are still in the ring, which
 * is far from full when it runs empty. */
static void ll_fade_out(uint32_t tail, uint32_t left, short *out) {
  for (uint32_t i = 0; i < LL_GRAIN; i++) {
    short l, r;
    if (i < left) {
      ring_read(tail + i, &l, &r);
    } else {
      int fade = (int)(LL_GRAIN - i), over = (int)(LL_GRAIN - left);
      ring_read(tail + left - 1 - (i - left), &l, &r);
      l = (short)(l * fade / over);
      r = (short)(r * fade / over);
    }
    out[2 * i] = l;
    out[2 * i + 1] = r;
  }
}

static void ll_fade_in(short *out) {
  for (int i = 0; i < 2 * LL_GRAIN; i++)
    out[i] = (short)(out[i] * (i / 2) / LL_GRAIN);
}

/* How far from `from` + `to_least` a place sounds most like `from`, over the
 * next LL_LOOK frames: joining the two there is hardly heard. */
static int ll_alike(uint32_t from, int to_least) {
  int best = 0;
  uint32_t best_gap = 0xFFFFFFFF;
  for (int d = 0; d < LL_LOOK; d += 2) {
    uint32_t gap = 0;
    for (int i = 0; i < LL_XFADE && gap < best_gap; i += 4) {
      short al, ar, bl, br;
      ring_read(from + i, &al, &ar);
      ring_read(from + to_least + d + i, &bl, &br);
      gap += (uint32_t)(al > bl ? al - bl : bl - al) + (uint32_t)(ar > br ? ar - br : br - ar);
    }
    if (gap < best_gap) {
      best_gap = gap;
      best = d;
    }
  }
  return best;
}

/* One block that leaves `tail` for `tail` + jump, back or ahead. */
static void ll_jump(uint32_t tail, int jump, short *out) {
  for (int i = 0; i < LL_GRAIN; i++) {
    short nl, nr;
    ring_read(tail + jump + i, &nl, &nr);
    if (i < LL_XFADE) {
      short ol, or_;
      ring_read(tail + i, &ol, &or_);
      nl = (short)((ol * (LL_XFADE - i) + nl * i) / LL_XFADE);
      nr = (short)((or_ * (LL_XFADE - i) + nr * i) / LL_XFADE);
    }
    out[2 * i] = nl;
    out[2 * i + 1] = nr;
  }
}

static void ll_play(short *out) {
  SceUInt64 t0 = sceKernelGetProcessTimeWide();
  sceAudioOutOutput(port, out); // blocks until the port accepts 256 more frames
  stream_stats_on_audio_output((uint32_t)(sceKernelGetProcessTimeWide() - t0));
}

static int ll_output_thread(SceSize args, void *argp) {
  thread_place(0, CORE_MEDIA);
  bool playing = false;
  bool ran_out = false;               /* the ring ran empty, and nothing was played since */
  uint32_t win_min = 0xFFFFFFFF;      /* smallest cushion seen in the current window... */
  uint32_t win_max = 0;               /* ... and the largest */
  int win_n = 0;
  int out_idx = 0;

  reserve_begin(&reserve, sceKernelGetProcessTimeWide());
  while (ll_running) {
    uint32_t tail = ll_tail;
    uint32_t fill = __atomic_load_n(&ll_head, __ATOMIC_ACQUIRE) - tail;

    if (!active_audio_thread) {
      // Stream paused: discard what arrives so playback resumes without delay.
      __atomic_store_n(&ll_tail, tail + fill, __ATOMIC_RELEASE);
      playing = false;
      ran_out = false;
      sceKernelDelayThread(5000);
      continue;
    }

    // What the packets that just came say of the network (written before them).
    uint32_t wait = __atomic_exchange_n(&longest_wait_us, 0, __ATOMIC_RELAXED);
    uint32_t before = reserve.target_us;
    if (wait)
      reserve_wait(&reserve, sceKernelGetProcessTimeWide(), wait);
    if (ran_out && fill > 0) {
      // The sound is back: the wait that emptied the ring is known now.
      ran_out = false;
      if (reserve.target_us == before)
        reserve_more(&reserve, sceKernelGetProcessTimeWide());
      log_gap(wait);
    }
    uint32_t target = us_to_frames(reserve.target_us);   /* cushion wanted in the ring */

    bool starts = !playing;
    if (!playing) {
      // (Re)start only once the cushion is there, and from the newest audio.
      if (fill < target + LL_GRAIN) {
        sceKernelDelayThread(1000);
        continue;
      }
      if (fill > target + LL_GRAIN) {
        uint32_t drop = fill - (target + LL_GRAIN);
        tail += drop;
        fill -= drop;
        __atomic_store_n(&ll_tail, tail, __ATOMIC_RELEASE);
        stream_stats_on_audio_skip(frames_to_us(drop));
      }
      playing = true;
      win_min = 0xFFFFFFFF;
      win_max = 0;
      win_n = 0;
    }

    short *out = ll_out[out_idx];
    out_idx = (out_idx + 1) % LL_OUT_BUFFERS;
    if (fill < LL_GRAIN) {
      // Gap: the ring ran empty. The cushion is built again before going on.
      stream_stats_on_audio_underrun();
      gap_count++;
      playing = false;
      ran_out = true;
      ll_fade_out(tail, fill, out);
      __atomic_store_n(&ll_tail, tail + fill, __ATOMIC_RELEASE);
      ll_play(out);
      continue;
    }

    // How much delay can be removed without touching the cushion we need, or
    // is missing: `jump` frames ahead, or back.
    uint32_t cushion = fill - LL_GRAIN;
    int jump = 0;
    if (cushion > target + LL_HARD_EXCESS) {
      jump = (int)(cushion - target);
    } else {
      if (cushion < win_min)
        win_min = cushion;
      if (cushion > win_max)
        win_max = cushion;
      if (++win_n >= LL_WINDOW_GRAINS) {
        if (win_min > target + LL_TRIM_SLACK)
          jump = (int)(win_min - target);
        else if (win_max < target)
          jump = -(LL_GROW + LL_LOOK);
        win_min = 0xFFFFFFFF;
        win_max = 0;
        win_n = 0;
      }
    }

    if (jump) {
      if (jump >= LL_LOOK)            // up to 5 ms less than what could go
        jump += ll_alike(tail, jump - LL_LOOK) - LL_LOOK;
      else if (jump < 0)
        jump += ll_alike(tail, jump);
      ll_jump(tail, jump, out);
      tail += jump;
      if (jump > 0)
        stream_stats_on_audio_skip(frames_to_us((uint32_t)jump));
      win_min = 0xFFFFFFFF;
      win_max = 0;
      win_n = 0;
    } else {
      for (int i = 0; i < LL_GRAIN; i++)
        ring_read(tail + i, &out[2 * i], &out[2 * i + 1]);
    }
    if (starts)
      ll_fade_in(out);
    __atomic_store_n(&ll_tail, tail + LL_GRAIN, __ATOMIC_RELEASE);
    stream_stats_on_audio_fill(frames_to_us(fill), reserve.target_us);
    reserve_play(&reserve, sceKernelGetProcessTimeWide());
    ll_play(out);
  }
  return 0;
}

static void vita_renderer_cleanup() {
  if (gap_count)
    LOGI("audio", "%u sound gaps during this stream", gap_count);
  if (ll_running) {
    ll_running = false;
    SceUInt timeout = 500000;
    int thread_ret = 0;
    sceKernelWaitThreadEnd(ll_thread, &thread_ret, &timeout);
    sceKernelDeleteThread(ll_thread);
    ll_thread = -1;
  }
  // The original code never released the port, leaking one per stream.
  if (port >= 0) {
    sceAudioOutReleasePort(port);
    port = -1;
  }
  if (decoder != NULL) {
    opus_multistream_decoder_destroy(decoder);
    decoder = NULL;
  }
}

static int vita_renderer_init(int audioConfiguration, POPUS_MULTISTREAM_CONFIGURATION opusConfig, void* audioContext, int arFlags) {
  int rc;
  // Both output paths write 2 interleaved channels: anything else would
  // overflow their buffers. The stream is always set up as stereo
  // (config.c), so this only guards against a future change there.
  if (opusConfig->channelCount != 2) {
    LOGE("audio", "%d channels: only stereo is supported", opusConfig->channelCount);
    return VITA_AUDIO_ERROR_BAD_OPUS;
  }
  decoder = opus_multistream_decoder_create(opusConfig->sampleRate,
                                            opusConfig->channelCount,
                                            opusConfig->streams,
                                            opusConfig->coupledStreams,
                                            opusConfig->mapping,
                                            &rc);

  if (rc < 0) {
      LOGE("audio", "Opus decoder not created (%d)", rc);
      return VITA_AUDIO_ERROR_BAD_OPUS;
  }

  samples_per_frame = opusConfig->samplesPerFrame > 0 && opusConfig->samplesPerFrame <= LL_MAX_PACKET
                          ? opusConfig->samplesPerFrame : FRAME_SIZE;

  ll_mode = config.low_latency_audio;
  decode_offset = 0;
  __atomic_store_n(&last_packet_us, 0, __ATOMIC_RELAXED);
  __atomic_store_n(&longest_wait_us, 0, __ATOMIC_RELAXED);
  lost_packets = 0;
  gap_count = 0;
  memset(&loud, 0, sizeof(loud));
  classic_block = 0;
  // Classic mode fills 20 ms blocks with whole packets: the packet length must
  // divide 960 frames (5, 10 and 20 ms packets do).
  if (!ll_mode && (VITA_SAMPLES % samples_per_frame) != 0) {
    LOGW("audio", "%d-sample packets do not fit 20 ms blocks", samples_per_frame);
    opus_multistream_decoder_destroy(decoder);
    decoder = NULL;
    return VITA_AUDIO_ERROR_BAD_OPUS;
  }
  port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, ll_mode ? LL_GRAIN : VITA_SAMPLES,
                             48000, SCE_AUDIO_OUT_MODE_STEREO);

  if (port < 0) {
      LOGE("audio", "audio output port refused (0x%x)", (unsigned)port);
      vita_renderer_cleanup();
      return VITA_AUDIO_ERROR_PORT;
  }

  if (ll_mode) {
    ll_head = 0;
    ll_tail = 0;
    ll_running = true;
    ll_thread = sceKernelCreateThread("vita_audio_out", ll_output_thread, STREAM_THREAD_PRIORITY, 0x8000, 0, 0, NULL);
    if (ll_thread >= 0) {
      thread_stats_register(TS_AUDIO_OUT, ll_thread);   /* CPU time in the statistics */
      sceKernelStartThread(ll_thread, 0, NULL);
    } else {
      // Could not start the output thread: fall back to the classic mode.
      LOGW("audio", "output thread not created (0x%x): classic sound instead", (unsigned)ll_thread);
      ll_running = false;
      ll_mode = false;
      sceAudioOutSetConfig(port, VITA_SAMPLES, -1, (SceAudioOutMode)-1);
    }
  }

  LOGI("audio", "%d Hz, %d channels, %d-sample packets (%.1f ms), level %d %%, %s", opusConfig->sampleRate,
       opusConfig->channelCount, samples_per_frame, samples_per_frame * 1000.0 / opusConfig->sampleRate, config.sound_level,
       ll_mode ? "low-latency output (5.33 ms blocks, adaptive buffer)" : "classic output (20 ms blocks)");
  return VITA_AUDIO_INIT_OK;
}

/* One packet, as the Vita plays it. data == NULL: it was lost, Opus makes up a
 * replacement. Returns its frames, or an error below 0. */
static int decode_packet(const char *data, int length, short *out, int room) {
  int n = opus_multistream_decode_float(decoder, (const unsigned char *)data, data ? length : 0, decoded,
                                        data ? room : samples_per_frame, 0);
  if (n <= 0)
    return n;
  if (config.sound_level > 100)
    sound_louder(&loud, decoded, n, config.sound_level / 100.0f);
  sound_to_short(decoded, out, 2 * n);
  return n;
}

static void ll_queue_packet(char* data, int length) {
  int n = decode_packet(data, length, ll_packet, LL_MAX_PACKET);
  stream_stats_on_audio_packet(data != NULL && n > 0);
  if (n <= 0) {
    LOGW("audio", "Opus decode error %d", n);
    return;
  }
  uint32_t head = ll_head;
  uint32_t used = head - __atomic_load_n(&ll_tail, __ATOMIC_ACQUIRE);
  if (used + (uint32_t)n > LL_RING_FRAMES) {
    // Ring full (output stalled): drop this packet rather than block.
    stream_stats_on_audio_skip(frames_to_us((uint32_t)n));
    return;
  }
  for (int i = 0; i < n; i++) {
    uint32_t idx = (head + i) & (LL_RING_FRAMES - 1);
    ll_ring[2 * idx] = ll_packet[2 * i];
    ll_ring[2 * idx + 1] = ll_packet[2 * i + 1];
  }
  __atomic_store_n(&ll_head, head + (uint32_t)n, __ATOMIC_RELEASE);
}

/* Runs on moonlight-common-c's AudioDec thread (priority and core set in
 * thread_policy.c). data == NULL: a lost packet, concealed by Opus. */
static void vita_renderer_decode_and_play_sample(char* data, int length) {
  // Time between two packets handed over by moonlight-common-c (statistics:
  // aud_wait_max_us), and lost ones (concealed) for the gap log.
  uint64_t now = LiGetMicroseconds();
  uint64_t prev = __atomic_load_n(&last_packet_us, __ATOMIC_RELAXED);
  if (prev != 0 && now > prev) {
    uint32_t wait = now - prev > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)(now - prev);
    stream_stats_on_audio_arrival(wait);
    if (wait > __atomic_load_n(&longest_wait_us, __ATOMIC_RELAXED))
      __atomic_store_n(&longest_wait_us, wait, __ATOMIC_RELAXED);
  }
  __atomic_store_n(&last_packet_us, now, __ATOMIC_RELAXED);
  if (data == NULL)
    __atomic_fetch_add(&lost_packets, 1, __ATOMIC_RELAXED);
  if (ll_mode) {
    ll_queue_packet(data, length);
    return;
  }

  // Classic mode: packets are accumulated up to VITA_SAMPLES (20 ms) before
  // being handed to the audio port, which blocks until the previous 20 ms have
  // been played.
  if (LiGetPendingAudioDuration() > CLASSIC_CATCHUP_MS) {
    // Behind after a stall: decode to keep the decoder's state, do not play.
    static short scratch[LL_MAX_PACKET * 2];
    int n = decode_packet(data, length, scratch, samples_per_frame);
    stream_stats_on_audio_packet(data != NULL && n > 0);
    if (n > 0)
      stream_stats_on_audio_skip(frames_to_us((uint32_t)n));
    return;
  }
  short *block = buffer[classic_block];
  int decodeLen = decode_packet(data, length, block + 2 * decode_offset, samples_per_frame);
  stream_stats_on_audio_packet(data != NULL && decodeLen == samples_per_frame);
  if (decodeLen > 0) {
    if (decodeLen != samples_per_frame)
      return;
    decode_offset += decodeLen;

    if (decode_offset == VITA_SAMPLES) {
      decode_offset = 0;
      classic_block ^= 1;   // the next 20 ms go into the other block
      if (active_audio_thread) {
        SceUInt64 t0 = sceKernelGetProcessTimeWide();
        sceAudioOutOutput(port, block);
        stream_stats_on_audio_output((uint32_t)(sceKernelGetProcessTimeWide() - t0));
      }
    }
  } else {
    LOGW("audio", "Opus decode error %d", decodeLen);
  }
}

AUDIO_RENDERER_CALLBACKS audio_callbacks_vita = {
  .init = vita_renderer_init,
  .cleanup = vita_renderer_cleanup,
  .decodeAndPlaySample = vita_renderer_decode_and_play_sample,
  // Decode on common-c's AudioDec thread, not on the network receive thread.
  .capabilities = CAPABILITY_SLOW_OPUS_DECODER,
};


void vitaaudio_start() {
  active_audio_thread = true;
}

void vitaaudio_stop() {
  active_audio_thread = false;
}
