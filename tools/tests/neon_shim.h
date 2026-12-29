/* The few NEON operations of src/audio/sound_out.h, written out in C: the code
 * meant for the Vita is then the one tested. */
#pragma once
#include <stdint.h>
typedef struct { float v[4]; } float32x4_t;
typedef struct { int32_t v[4]; } int32x4_t;
typedef struct { int16_t v[4]; } int16x4_t;
typedef struct { int16_t v[8]; } int16x8_t;
#define EACH(T, e) ({ T r_; for (int i_ = 0; i_ < 4; i_++) r_.v[i_] = (e); r_; })
#define vdupq_n_f32(x) EACH(float32x4_t, x)
#define vdupq_n_s32(x) EACH(int32x4_t, x)
#define vld1q_f32(p) ({ const float *p_ = (p); EACH(float32x4_t, p_[i_]); })
#define vmulq_n_f32(a, x) ({ float32x4_t a_ = (a); EACH(float32x4_t, a_.v[i_] * (x)); })
static inline float32x4_t vaddq_f32(float32x4_t a, float32x4_t b) { volatile float s; for (int i = 0; i < 4; i++) { s = a.v[i] + b.v[i]; a.v[i] = s; } return a; }
static inline float32x4_t vminq_f32(float32x4_t a, float32x4_t b) { return EACH(float32x4_t, a.v[i_] < b.v[i_] ? a.v[i_] : b.v[i_]); }
static inline float32x4_t vmaxq_f32(float32x4_t a, float32x4_t b) { return EACH(float32x4_t, a.v[i_] > b.v[i_] ? a.v[i_] : b.v[i_]); }
static inline int32x4_t vreinterpretq_s32_f32(float32x4_t a) { union { float32x4_t f; int32x4_t i; } u = {a}; return u.i; }
static inline int32x4_t vsubq_s32(int32x4_t a, int32x4_t b) { return EACH(int32x4_t, a.v[i_] - b.v[i_]); }
static inline int16x4_t vmovn_s32(int32x4_t a) { return EACH(int16x4_t, (int16_t)a.v[i_]); }
static inline int16x8_t vcombine_s16(int16x4_t a, int16x4_t b) { int16x8_t r; for (int i = 0; i < 4; i++) { r.v[i] = a.v[i]; r.v[i + 4] = b.v[i]; } return r; }
static inline void vst1q_s16(int16_t *p, int16x8_t a) { for (int i = 0; i < 8; i++) p[i] = a.v[i]; }
