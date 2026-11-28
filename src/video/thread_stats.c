/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * CPU time of the stream's threads; see thread_stats.h.
 */
#include "thread_stats.h"

#include <psp2/kernel/threadmgr.h>

#include <string.h>

const char *const thread_stats_names[TS_COUNT] = {
  "vrecv", "vdec", "disp", "arecv", "adec", "aout", "input", "isend", "ctrl",
};

static volatile SceUID s_uid[TS_COUNT];

/* Statistics thread only */
static SceUID s_prev_uid[TS_COUNT];
static uint64_t s_prev_clock[TS_COUNT];
static uint32_t s_prev_preempt[TS_COUNT];

int thread_stats_slot_for_name(const char *name) {
  if (name == NULL)
    return -1;
  if (strcmp(name, "VideoRecv") == 0) return TS_VIDEO_RECV;
  if (strcmp(name, "VideoDec") == 0) return TS_VIDEO_DEC;
  if (strcmp(name, "AudioRecv") == 0) return TS_AUDIO_RECV;
  if (strcmp(name, "AudioDec") == 0) return TS_AUDIO_DEC;
  if (strcmp(name, "InputSend") == 0) return TS_INPUT_SEND;
  if (strcmp(name, "ControlRecv") == 0) return TS_CONTROL;
  return -1;
}

void thread_stats_register(int slot, SceUID uid) {
  if (slot < 0 || slot >= TS_COUNT)
    return;
  s_uid[slot] = uid != 0 ? uid : sceKernelGetThreadId();
}

void thread_stats_sample(uint32_t cpu_us[TS_COUNT], uint32_t preempt[TS_COUNT]) {
  for (int i = 0; i < TS_COUNT; i++) {
    cpu_us[i] = 0;
    preempt[i] = 0;
    SceUID uid = s_uid[i];
    if (uid <= 0) {
      s_prev_uid[i] = 0;
      continue;
    }
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (sceKernelGetThreadInfo(uid, &info) < 0) {
      // The thread has ended (end of a stream): forget it.
      s_prev_uid[i] = 0;
      continue;
    }
    uint64_t clock = info.runClocks;
    uint32_t pre = info.intrPreemptCount + info.threadPreemptCount;
    if (s_prev_uid[i] == uid) {
      uint64_t d = clock >= s_prev_clock[i] ? clock - s_prev_clock[i] : 0;
      cpu_us[i] = d > UINT32_MAX ? UINT32_MAX : (uint32_t)d;
      preempt[i] = pre - s_prev_preempt[i];
    }
    s_prev_uid[i] = uid;
    s_prev_clock[i] = clock;
    s_prev_preempt[i] = pre;
  }
}
