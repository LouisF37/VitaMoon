/*
 * PC-side test of the sound (src/audio/vita.c with reserve.h): the real code of
 * the low-latency output, on a clock of its own. The packets come when the test
 * says, the port plays 5.33 ms at a time; what is counted is what would be heard.
 */
#include "test.h"

#include <math.h>
#include <stdlib.h>

#include "../../src/audio/vita.c"

CONFIGURATION config;

/* ---------------- the clock, the network, the port ---------------- */

#define PACKET_US 10000
static uint64_t clock_us;                       /* the time the code sees */
static uint64_t real_us, end_us;                /* where the output thread is */
static uint64_t began_us;                       /* the PC sends packet k at began + k * 10 ms */
static uint32_t sent;                           /* packets handed over so far */
static uint64_t (*held_until)(uint64_t us);     /* when what is sent at `us` can come */

static int gaps, out_of_ring;                   /* counted by the code */
static double silence_ms, longest_silence_ms;   /* the port had nothing to play */
static int steepest;                            /* largest jump from one sample to the next: a click */
static double port_free_us;                     /* the port has played all it had */
static double grain_us = 256 / 0.048;           /* a little less or more: the clock of the Vita is not the PC's */
static short last_left;

static void deliver(void) {
  for (;;) {
    uint64_t at = began_us + (uint64_t)sent * PACKET_US;
    uint64_t comes = held_until(at - began_us) + began_us;
    if (comes > real_us)
      return;
    static uint64_t before;                     /* the network keeps the order */
    if (sent == 0 || comes > before)
      before = comes;
    clock_us = before;
    uint32_t number = sent++;
    audio_callbacks_vita.decodeAndPlaySample((char *)&number, sizeof(number));
  }
}

static void go_to(uint64_t us) {
  while (real_us < us) {                        /* the packets come at their time, not all at the end */
    real_us = us - real_us > 1000 ? real_us + 1000 : us;
    deliver();
  }
  clock_us = real_us;
  if (real_us >= end_us)
    ll_running = false;
}

static void heard(short left) {
  int step = abs(left - last_left);
  if (step > steepest)
    steepest = step;
  last_left = left;
}

int sceAudioOutOutput(int p, const void *buf) {
  const short *s = buf;
  if (real_us > port_free_us) {
    double ms = (real_us - port_free_us) / 1000.0;
    if (port_free_us) {
      silence_ms += ms;
      if (ms > longest_silence_ms)
        longest_silence_ms = ms;
      heard(0);
    }
    port_free_us = real_us;
  }
  for (int i = 0; i < LL_GRAIN; i++)
    heard(s[2 * i]);
  port_free_us += grain_us;
  go_to((uint64_t)(port_free_us - grain_us));   /* it takes a block while it plays the one before */
  return 0;
}
int sceAudioOutOpenPort(SceAudioOutPortType t, int len, int freq, SceAudioOutMode m) { return 1; }
int sceAudioOutReleasePort(int p) { return 0; }
int sceAudioOutSetConfig(int p, SceSize len, int freq, SceAudioOutMode m) { return 0; }
int sceKernelDelayThread(SceUInt us) { go_to(real_us + us); return 0; }
SceUInt64 sceKernelGetProcessTimeWide(void) { return clock_us; }
uint64_t LiGetMicroseconds(void) { return clock_us; }

/* A tone: a click is then a jump that it does not have. */
#define LOUD 12000
OpusMSDecoder *opus_multistream_decoder_create(opus_int32 fs, int ch, int st, int co, const unsigned char *map, int *e) {
  *e = 0;
  return (OpusMSDecoder *)&config;
}
void opus_multistream_decoder_destroy(OpusMSDecoder *d) {}
int opus_multistream_decode_float(OpusMSDecoder *d, const unsigned char *data, opus_int32 len, float *pcm, int size, int fec) {
  uint32_t number;
  memcpy(&number, data, sizeof(number));
  static short tone[1200];                      /* 11 turns of 440 Hz */
  for (int i = 0; i < 1200 && !tone[1199]; i++)
    tone[i] = (short)(LOUD * sin(2 * M_PI * 11 * i / 1200.0));
  for (int i = 0; i < 480; i++)
    pcm[2 * i] = pcm[2 * i + 1] = tone[(number % 5 * 480 + i) % 1200] / 32768.0f;
  return 480;
}

/* The output thread runs when the test calls it. */
static SceKernelThreadEntry thread_main;
SceUID sceKernelCreateThread(const char *n, SceKernelThreadEntry e, int p, SceSize s, SceUInt a, int c, const SceKernelThreadOptParam *o) {
  thread_main = e;
  return 1;
}
int sceKernelStartThread(SceUID t, SceSize n, void *a) { return 0; }
int sceKernelWaitThreadEnd(SceUID t, int *s, SceUInt *u) { return 0; }
int sceKernelDeleteThread(SceUID t) { return 0; }
void thread_place(SceUID t, int core) {}
void thread_stats_register(int id, SceUID t) {}
int LiGetPendingAudioFrames(void) { return 0; }
int LiGetPendingAudioDuration(void) { return 0; }
void log_write(log_level l, const char *tag, const char *f, ...) {}
void stream_stats_on_audio_packet(bool ok) {}
void stream_stats_on_audio_output(uint32_t us) {}
void stream_stats_on_audio_fill(uint32_t us, uint32_t target) {}
void stream_stats_on_audio_underrun(void) { gaps++; }
void stream_stats_on_audio_skip(uint32_t us) { if (us == 10000) out_of_ring++; }
void stream_stats_on_audio_arrival(uint32_t us) {}

/* Plays `seconds` of a stream over this network. */
static void play(double seconds, uint64_t (*network)(uint64_t)) {
  static OPUS_MULTISTREAM_CONFIGURATION opus = {.sampleRate = 48000, .channelCount = 2, .streams = 1, .coupledStreams = 1,
                                                .samplesPerFrame = 480, .mapping = {0, 1}};
  config.low_latency_audio = true;
  held_until = network;
  gaps = out_of_ring = steepest = 0;
  silence_ms = longest_silence_ms = 0;
  sent = 0;
  last_left = 0;
  port_free_us = 0;
  real_us += 1000000;
  clock_us = began_us = real_us;
  end_us = real_us + (uint64_t)(seconds * 1e6);
  vitaaudio_start();
  audio_callbacks_vita.init(0, &opus, NULL, 0);
  thread_main(0, NULL);
  audio_callbacks_vita.cleanup();
}

/* ---------------- networks ---------------- */

static uint64_t good(uint64_t us) {
  return us + (us / PACKET_US % 7) * 800;       /* up to 5 ms late */
}

/* What was measured in December 2026: 45 times in 10 s, every 610 s, everything
 * waits for 40 to 70 ms. */
static uint64_t ten_minutes(uint64_t us) {
  static const int every_ms[] = {143, 143, 204, 284, 166, 165, 285};
  uint64_t ms = us / 1000, in = ms % 610000;
  if (in >= 60000 && in < 70000) {
    uint64_t at = 60000;
    for (int i = 0; at < 70000; i++) {
      uint64_t lasts = 40 + i * 13 % 31;
      if (in >= at && in < at + lasts)
        return (ms - in + at + lasts) * 1000;
      at += every_ms[i % 7];
    }
  }
  return good(us);
}

static uint64_t one_cut(uint64_t us) {
  return us >= 20000000 && us < 20300000 ? 20300000 : good(us);
}

static double reserve_ms(void) {
  return reserve.target_us / 1000.0;
}

static void test_rules(void) {
  TEST_BEGIN("sound reserve");
  sound_reserve r = {0};
  uint64_t t = 5 * 3600 * 1000000ull, minute = 60000000;
  reserve_begin(&r, t);
  CHECK(r.target_us == 30000, "a stream begins with 30 ms");
  reserve_wait(&r, t, 52000);
  CHECK(r.target_us == 58000, "at once what a wait asks for");
  reserve_more(&r, t);
  CHECK(r.target_us == 63000, "a gap that no wait explains: 5 ms more");
  for (int s = 0; s < 14 * 60; s++)
    reserve_play(&r, t + s * 1000000ull);
  CHECK(r.target_us == 58000, "down to what is needed, and there for a quarter of an hour");
  reserve_wait(&r, t + 14 * minute, 50000);
  for (int s = 14 * 60; s < 28 * 60; s++)
    reserve_play(&r, t + s * 1000000ull);
  CHECK(r.target_us == 56000, "the same wait covered since: it still counts");
  for (int s = 28 * 60; s < 60 * 60; s++)
    reserve_play(&r, t + s * 1000000ull);
  CHECK(r.target_us == RESERVE_MIN_US, "nothing any more: down to the least");
  reserve_wait(&r, t + 61 * minute, 95000);
  CHECK(r.target_us == 80000, "never above 80 ms");
  reserve_more(&r, t + 61 * minute);
  CHECK(r.target_us == 80000, "nor by a gap after that");
  reserve_begin(&r, t + 70 * minute);
  CHECK(r.target_us == 80000, "a stream started again remembers");
  reserve_begin(&r, t + 90 * minute);
  CHECK(r.target_us == 30000, "a quarter of an hour later it does not");
  reserve_wait(&r, t + 90 * minute, 400000);
  CHECK(r.target_us == 30000, "a cut that no reserve covers is not remembered");
  reserve_begin(&r, 0);
  CHECK(r.target_us == 30000, "a clock that goes back: everything forgotten");
}

int main(void) {
  test_rules();

  TEST_BEGIN("sound output");
  play(20 * 60, good);
  CHECK(gaps == 0 && silence_ms == 0, "a good network: no gap in 20 min");
  CHECK(reserve_ms() < 25, "and a small reserve after a while");
  CHECK(steepest < 1200, "no click, also when the delay is trimmed");

  for (int way = -1; way <= 1; way += 2) {
    real_us += 3600 * 1000000ull;
    grain_us = 256 / 0.048 * (1 + way * 100e-6);
    play(20 * 60, good);
    CHECK(gaps == 0 && reserve_ms() < 25, way < 0 ? "a Vita that plays faster than the PC sends: no gap either"
                                                  : "a Vita that plays slower: nor");
    CHECK(steepest < 1200, "no click");
  }
  grain_us = 256 / 0.048;

  real_us += 3600 * 1000000ull;
  play(41 * 60, ten_minutes);
  printf("        four bad moments of 45 waits: %d gaps, %.0f ms of silence, reserve %.0f ms\n", gaps, silence_ms, reserve_ms());
  CHECK(gaps <= 4, "four bad moments of ten seconds: 4 gaps at most, in the first one");
  CHECK(reserve_ms() >= 66 && reserve_ms() <= 80, "the reserve covers the longest wait, 80 ms at most");
  CHECK(steepest < 1200, "no click around a gap");

  play(120, ten_minutes);
  CHECK(gaps == 0, "the connection started again: nothing to learn");

  real_us += 3600 * 1000000ull;
  play(60, one_cut);
  CHECK(gaps == 1, "a cut of 300 ms: one gap");
  CHECK(reserve_ms() <= 35, "which does not make the sound late afterwards");
  CHECK(out_of_ring == 0, "and what comes at once after it has its place");
  CHECK(steepest < 1200, "no click");
  return TEST_END();
}
