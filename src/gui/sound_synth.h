/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sounds of the menus, made of a few pure notes that die away: nothing to
 * load, nothing of anyone else's. No Vita code: tools/tests/test_sounds.c,
 * which also writes them as .wav files to listen to.
 */
#pragma once

#include <math.h>
#include <stdint.h>

typedef enum { SOUND_MOVE, SOUND_OPEN, SOUND_BACK, SOUND_WARN, SOUND_DONE, SOUND_COUNT } ui_sound_kind;

#define SOUND_RATE 48000
#define SOUND_MAX  (SOUND_RATE * 46 / 100)   /* samples of the longest one */

/* A note: when it starts, its pitch, how fast it dies (time to 37 %), how loud
 * (1: full scale). Each has a softer one an octave and a half above. */
typedef struct {
  float at_ms, hz, decay_ms, level;
} sound_note;

typedef struct {
  float length_ms;
  int count;
  sound_note note[3];
} sound_def;

static const sound_def k_sound_defs[SOUND_COUNT] = {
  [SOUND_MOVE] = {40, 1, {{0, 1175, 7, 0.045f}}},
  [SOUND_OPEN] = {190, 2, {{0, 880, 34, 0.060f}, {26, 1319, 38, 0.045f}}},
  [SOUND_BACK] = {190, 2, {{0, 880, 30, 0.045f}, {26, 659, 38, 0.060f}}},
  [SOUND_WARN] = {330, 2, {{0, 587, 48, 0.075f}, {120, 494, 52, 0.075f}}},
  [SOUND_DONE] = {460, 3, {{0, 880, 60, 0.050f}, {85, 1109, 60, 0.050f}, {170, 1319, 80, 0.055f}}},
};

/* Writes a sound (at most SOUND_MAX samples) and returns its length. It starts
 * and ends in silence. */
static inline int sound_synth(ui_sound_kind kind, int16_t *out) {
  const sound_def *d = &k_sound_defs[kind];
  int n = (int)(d->length_ms * SOUND_RATE / 1000);
  if (n > SOUND_MAX)
    n = SOUND_MAX;
  for (int i = 0; i < n; i++) {
    float ms = (float)i * 1000.0f / SOUND_RATE, sum = 0.0f;
    for (int k = 0; k < d->count; k++) {
      const sound_note *t = &d->note[k];
      float since = ms - t->at_ms;
      if (since <= 0.0f)
        continue;
      float rise = since < 3.0f ? since / 3.0f : 1.0f;   /* no click at the start */
      float turn = 6.2831853f * t->hz * since / 1000.0f;
      sum += t->level * rise * expf(-since / t->decay_ms) *
             (sinf(turn) + 0.22f * sinf(turn * 3.0f) * expf(-since / (t->decay_ms * 0.4f)));
    }
    float left = d->length_ms - ms;
    if (left < 8.0f)
      sum *= left / 8.0f;
    out[i] = (int16_t)(sum * 32767.0f);
  }
  return n;
}
