/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * In-game press-to-picture meter (rules in press_logic.h): connects the
 * detector to the input, decode and display threads through single-producer,
 * single-consumer rings, so that none of them waits for another. The
 * statistics thread takes the finished samples once a second
 * (stream_stats.c writes them to session-<date>-presses.csv).
 */
#pragma once

#include "press_logic.h"

#include <stdbool.h>
#include <stdint.h>

/* Start of a stream: forgets everything of the previous one. */
void press_meter_session_start(void);

/* Input thread: a button went from released to pressed in the controller
 * state just handed to moonlight-common-c. */
void press_meter_on_press(uint64_t read_us, uint64_t sent_us);

/* Decode thread: every frame received, in order, with its capture + encode
 * time on the PC and the estimated ping then (0: unknown); then every picture
 * out of the decoder (frame: the frame it belongs to). */
void press_meter_on_frame(int frame, uint32_t bytes, bool key_frame, uint64_t first_us, uint64_t assembled_us,
                          uint32_t host_us, uint32_t rtt_ms);
void press_meter_on_decoded(int frame, uint64_t t_us);

/* Display thread (the decode thread in Direct mode): a picture of `frame`
 * became visible at t_us. */
void press_meter_on_visible(int frame, uint64_t t_us);

/* Statistics thread: up to max finished samples, oldest first. */
int press_meter_take(press_sample *out, int max);

typedef struct {
  uint32_t presses, full, expired, unmatched, ambiguous, inburst, jumps;
  uint32_t doubtful;   /* late answers on a still screen, not taken (press_logic.h) */
  uint32_t lost;   /* samples dropped: a ring was full, or no picture came within a second */
} press_counters;

/* Statistics thread: the counters of the current stream. */
void press_meter_counters(press_counters *out);
