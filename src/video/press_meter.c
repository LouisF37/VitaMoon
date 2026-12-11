/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * In-game press-to-picture meter; see press_meter.h and press_logic.h.
 *
 * Path of a press: input thread -> ring_in -> decode thread (detector; the
 * matched press waits there until a picture of its frame leaves the decoder)
 * -> ring_disp -> display thread (waits until such a picture is visible)
 * -> ring_out -> statistics thread. Each ring has one writer and one reader.
 * A stream start bumps the generation: every thread drops what it holds from
 * an older one the next time it runs, so nothing is reset under its feet.
 */
#include "press_meter.h"

#include <string.h>

#define RING_N 32           /* power of two */
#define HELD_N 8            /* samples waiting on one thread */
#define HOLD_MAX_US 1000000u /* a matched press whose picture does not come within this is dropped */

typedef struct {
  press_sample s;
  uint32_t gen;
} entry_t;

typedef struct {
  entry_t e[RING_N];
  uint32_t head;   /* written by the producer */
  uint32_t tail;   /* written by the consumer */
} ring_t;

static bool ring_push(ring_t *r, const entry_t *v) {
  uint32_t h = __atomic_load_n(&r->head, __ATOMIC_RELAXED);
  uint32_t t = __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE);
  if (h - t >= RING_N)
    return false;
  r->e[h & (RING_N - 1)] = *v;
  __atomic_store_n(&r->head, h + 1, __ATOMIC_RELEASE);
  return true;
}

static bool ring_pop(ring_t *r, entry_t *v) {
  uint32_t t = __atomic_load_n(&r->tail, __ATOMIC_RELAXED);
  uint32_t h = __atomic_load_n(&r->head, __ATOMIC_ACQUIRE);
  if (t == h)
    return false;
  *v = r->e[t & (RING_N - 1)];
  __atomic_store_n(&r->tail, t + 1, __ATOMIC_RELEASE);
  return true;
}

static ring_t ring_in, ring_disp, ring_out;
static volatile uint32_t s_gen = 1;
static uint32_t s_lost;   /* atomic */

/* Input thread */
static uint32_t in_gen, in_seq;

/* Decode thread */
static uint32_t dec_gen;
static press_det det;
static entry_t dec_held[HELD_N];
static bool dec_used[HELD_N];

/* Display thread */
static uint32_t disp_gen;
static entry_t disp_held[HELD_N];
static bool disp_used[HELD_N];

static void lost_one(void) {
  __atomic_fetch_add(&s_lost, 1, __ATOMIC_RELAXED);
}

void press_meter_session_start(void) {
  __atomic_store_n(&s_lost, 0, __ATOMIC_RELAXED);
  __atomic_fetch_add(&s_gen, 1, __ATOMIC_RELEASE);
}

void press_meter_on_press(uint64_t read_us, uint64_t sent_us) {
  uint32_t gen = __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE);
  if (in_gen != gen) {
    in_gen = gen;
    in_seq = 0;
  }
  entry_t v;
  memset(&v, 0, sizeof(v));
  v.gen = gen;
  v.s.press.seq = ++in_seq;
  v.s.press.read_us = read_us;
  v.s.press.sent_us = sent_us;
  if (!ring_push(&ring_in, &v))
    lost_one();
}

static void dec_sync(uint32_t gen) {
  if (dec_gen == gen)
    return;
  press_det_reset(&det);
  memset(dec_used, 0, sizeof(dec_used));
  __atomic_store_n(&dec_gen, gen, __ATOMIC_RELEASE);   /* after the reset: see press_meter_counters */
}

void press_meter_on_frame(int frame, uint32_t bytes, bool key_frame, uint64_t first_us, uint64_t assembled_us,
                          uint32_t host_us, uint32_t rtt_ms) {
  uint32_t gen = __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE);
  dec_sync(gen);
  entry_t v;
  while (ring_pop(&ring_in, &v)) {
    if (v.gen == gen)
      press_det_add_press(&det, v.s.press.seq, v.s.press.read_us, v.s.press.sent_us);
  }
  // A matched press whose picture never left the decoder (decode errors)
  for (int i = 0; i < HELD_N; i++) {
    if (dec_used[i] && assembled_us > dec_held[i].s.assembled_us &&
        assembled_us - dec_held[i].s.assembled_us > HOLD_MAX_US) {
      dec_used[i] = false;
      lost_one();
    }
  }
  press_sample m;
  if (!press_det_on_frame(&det, frame, bytes, key_frame, first_us, assembled_us, &m))
    return;
  m.host_us = host_us;
  m.rtt_ms = rtt_ms;
  for (int i = 0; i < HELD_N; i++) {
    if (!dec_used[i]) {
      dec_held[i].s = m;
      dec_held[i].gen = gen;
      dec_used[i] = true;
      return;
    }
  }
  lost_one();
}

void press_meter_on_decoded(int frame, uint64_t t_us) {
  uint32_t gen = __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE);
  if (dec_gen != gen)
    return;
  for (int i = 0; i < HELD_N; i++) {
    if (!dec_used[i] || dec_held[i].s.frame > frame)
      continue;
    dec_used[i] = false;
    dec_held[i].s.decoded_us = t_us;
    if (!ring_push(&ring_disp, &dec_held[i]))
      lost_one();
  }
}

void press_meter_on_visible(int frame, uint64_t t_us) {
  uint32_t gen = __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE);
  if (disp_gen != gen) {
    disp_gen = gen;
    memset(disp_used, 0, sizeof(disp_used));
  }
  entry_t v;
  while (ring_pop(&ring_disp, &v)) {
    if (v.gen != gen)
      continue;
    int i = 0;
    while (i < HELD_N && disp_used[i])
      i++;
    if (i == HELD_N) {
      lost_one();
      continue;
    }
    disp_held[i] = v;
    disp_used[i] = true;
  }
  for (int i = 0; i < HELD_N; i++) {
    if (!disp_used[i])
      continue;
    if (disp_held[i].s.frame <= frame) {
      disp_used[i] = false;
      disp_held[i].s.shown_us = t_us;
      if (!ring_push(&ring_out, &disp_held[i]))
        lost_one();
    } else if (t_us > disp_held[i].s.decoded_us && t_us - disp_held[i].s.decoded_us > HOLD_MAX_US) {
      disp_used[i] = false;
      lost_one();
    }
  }
}

int press_meter_take(press_sample *out, int max) {
  uint32_t gen = __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE);
  int n = 0;
  entry_t v;
  while (n < max && ring_pop(&ring_out, &v)) {
    if (v.gen == gen)
      out[n++] = v.s;
  }
  return n;
}

void press_meter_counters(press_counters *out) {
  memset(out, 0, sizeof(*out));
  out->lost = __atomic_load_n(&s_lost, __ATOMIC_RELAXED);
  // Written by the decode thread, which resets them at the first frame of a
  // stream: until then they are the previous stream's, so none are given.
  if (__atomic_load_n(&dec_gen, __ATOMIC_ACQUIRE) != __atomic_load_n(&s_gen, __ATOMIC_ACQUIRE))
    return;
  out->presses = __atomic_load_n(&det.presses, __ATOMIC_RELAXED);
  out->full = __atomic_load_n(&det.full, __ATOMIC_RELAXED);
  out->expired = __atomic_load_n(&det.expired, __ATOMIC_RELAXED);
  out->unmatched = __atomic_load_n(&det.unmatched, __ATOMIC_RELAXED);
  out->ambiguous = __atomic_load_n(&det.ambiguous, __ATOMIC_RELAXED);
  out->inburst = __atomic_load_n(&det.inburst, __ATOMIC_RELAXED);
  out->jumps = __atomic_load_n(&det.jumps, __ATOMIC_RELAXED);
  out->doubtful = __atomic_load_n(&det.doubtful, __ATOMIC_RELAXED);
}
