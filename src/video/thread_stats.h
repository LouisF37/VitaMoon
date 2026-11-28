/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * CPU time of the stream's threads, for the per-second statistics
 * (stream_stats.c). Each thread is registered when it starts; once a second
 * the statistics thread reads, for each one, the time it ran
 * (SceKernelThreadInfo.runClocks, microseconds) and how often it was
 * interrupted or pushed aside by another thread (intrPreemptCount +
 * threadPreemptCount). A thread that saturates its core, or that is often
 * pushed aside, shows there at the moment of a stutter.
 */
#pragma once

#include <psp2/types.h>
#include <stdint.h>

/* The threads followed, in the order of the CSV columns. */
typedef enum {
  TS_VIDEO_RECV,   /* moonlight-common-c "VideoRecv": video packets */
  TS_VIDEO_DEC,    /* "VideoDec": hardware decode (and drawing in Direct mode) */
  TS_DISPLAY,      /* VitaMoon "vid_display": drawing and flips */
  TS_AUDIO_RECV,   /* "AudioRecv" */
  TS_AUDIO_DEC,    /* "AudioDec": Opus decode and output (normal audio) */
  TS_AUDIO_OUT,    /* VitaMoon "vita_audio_out" (low-latency audio) */
  TS_INPUT,        /* VitaMoon's input thread: controller and touch */
  TS_INPUT_SEND,   /* "InputSend": controller packets to the PC */
  TS_CONTROL,      /* "ControlRecv": control stream (ENet) */
  TS_COUNT
} ts_slot;

/* Column names, "vrecv", "vdec"... */
extern const char *const thread_stats_names[TS_COUNT];

/* The slot of a moonlight-common-c thread name, or -1. */
int thread_stats_slot_for_name(const char *name);

/* Registers a thread: uid 0 means the calling thread. A new thread in a slot
 * replaces the previous one (the next stream starts new threads). */
void thread_stats_register(int slot, SceUID uid);

/* Statistics thread, once a second: run time (us) and preemptions of each
 * slot since the previous call; 0 for a slot without a live thread or seen
 * for the first time. */
void thread_stats_sample(uint32_t cpu_us[TS_COUNT], uint32_t preempt[TS_COUNT]);
