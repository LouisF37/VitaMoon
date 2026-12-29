/*
 * From what Opus gives to what the Vita plays. The Opus library of the SDK
 * works in floating point and ends with one call to lrintf() a sample, 96,000 a
 * second; the same rounding is done here four samples at a time. Between the
 * two, the louder sound (Settings > Louder sound) when it is asked for.
 * No Vita code: tools/tests/test_sound_out.c.
 */
#pragma once

#include <math.h>
#include <stdint.h>

#ifdef __ARM_NEON
#include <arm_neon.h>
#define SOUND_OUT_NEON
#endif

static inline short sound_sample(float x) {
  x *= 32768.0f;
  x = x < -32768.0f ? -32768.0f : x > 32767.0f ? 32767.0f : x;
  return (short)lrintf(x);
}

/* As the library does it, to the last bit. */
static inline void sound_to_short(const float *in, short *out, int count) {
  int i = 0;
#ifdef SOUND_OUT_NEON
  /* added to 1.5 x 2^23, a number is left rounded in the low bits */
  const float32x4_t low = vdupq_n_f32(-32768.0f), high = vdupq_n_f32(32767.0f), magic = vdupq_n_f32(12582912.0f);
  const int32x4_t magic_bits = vdupq_n_s32(0x4B400000);
  for (; i + 8 <= count; i += 8) {
    float32x4_t a = vmulq_n_f32(vld1q_f32(in + i), 32768.0f), b = vmulq_n_f32(vld1q_f32(in + i + 4), 32768.0f);
    a = vaddq_f32(vminq_f32(vmaxq_f32(a, low), high), magic);
    b = vaddq_f32(vminq_f32(vmaxq_f32(b, low), high), magic);
    vst1q_s16(out + i, vcombine_s16(vmovn_s32(vsubq_s32(vreinterpretq_s32_f32(a), magic_bits)),
                                    vmovn_s32(vsubq_s32(vreinterpretq_s32_f32(b), magic_bits))));
  }
#endif
  for (; i < count; i++)
    out[i] = sound_sample(in[i]);
}

/* ---- louder ---- */

#define LOUD_TOP      0.98f     /* no moment goes over it, the PC's own aside */
#define LOUD_DOWN     48        /* frames to come down: 1 ms */
#define LOUD_UP       0.0004f   /* a frame: from 1 to 1.5 in 26 ms at most... */
#define LOUD_HOLD     9600      /* ... but only 200 ms after the last loud moment */

typedef struct {
  float gain;      /* the one in use; 0: a new stream */
  int hold;        /* frames before it may rise */
} sound_loud;

/* Stereo, `frames` of them, changed in place. want: 1.25 for 25 % louder. The
 * peak of the block says how far it can go: a loud moment is held back as a
 * whole instead of being cut flat, which is what crackles. */
static inline void sound_louder(sound_loud *l, float *pcm, int frames, float want) {
  if (l->gain == 0)
    l->gain = want;
  float peak = 0;
  for (int i = 0; i < 2 * frames; i++) {
    float a = fabsf(pcm[i]);
    if (a > peak)
      peak = a;
  }
  float to = want;
  if (peak * want > LOUD_TOP)
    to = LOUD_TOP / peak;
  if (to < 1.0f)
    to = 1.0f;     /* never quieter than what the PC sends */
  if (to < l->gain) {
    float down = (l->gain - to) / LOUD_DOWN;
    for (int i = 0; i < frames; i++) {
      if (l->gain > to)
        l->gain = l->gain - down > to ? l->gain - down : to;
      pcm[2 * i] *= l->gain;
      pcm[2 * i + 1] *= l->gain;
    }
    l->hold = LOUD_HOLD;
    return;
  }
  for (int i = 0; i < frames; i++) {
    if (l->hold > 0)
      l->hold--;
    else if (l->gain < to)
      l->gain = l->gain + LOUD_UP < to ? l->gain + LOUD_UP : to;
    pcm[2 * i] *= l->gain;
    pcm[2 * i + 1] *= l->gain;
  }
}
