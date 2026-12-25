/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The sounds of the menus; see sound.h. A thread of its own makes them once
 * (sound_synth.h) and plays them: the menus only say which. The output is
 * opened for the first one and closed after a few seconds of silence.
 */
#include "sound.h"
#include "../config.h"
#include "../log.h"

#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

#include <stdbool.h>
#include <string.h>

#define GRAIN      256               /* samples a block: 5.3 ms */
#define IDLE_US    (4 * 1000 * 1000)
#define JOIN       96                /* samples over which a sound cut by the next one dies */

static int16_t samples[SOUND_COUNT][SOUND_MAX];
static int lengths[SOUND_COUNT];
static SceUID thread = -1, wake = -1;
static volatile int wanted = -1;     /* the sound to play next */
static volatile bool running = false;
static bool failed = false;          /* no thread: not tried again */
static int port = -1;

static void port_close(void) {
  if (port >= 0)
    sceAudioOutReleasePort(port);
  port = -1;
}

static bool port_open(void) {
  static bool refused = false;
  if (port >= 0)
    return true;
  port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, SOUND_RATE, SCE_AUDIO_OUT_MODE_MONO);
  if (port < 0 && !refused) {
    refused = true;
    LOGW("sound", "output refused (0x%08x): no sounds in the menus", (unsigned)port);
  }
  return port >= 0;
}

/* Plays a sound, and those asked for meanwhile, each cutting the one before. */
static void play(int kind) {
  static int16_t block[2][GRAIN];
  static int turn = 0;
  int at = 0, last = 0, fade = JOIN, from = 0;
  while (running && at < lengths[kind]) {
    int next = wanted;
    if (next >= 0) {
      wanted = -1;
      kind = next;
      at = 0;
      from = last;
      fade = 0;
    }
    int16_t *b = block[turn ^= 1];
    for (int i = 0; i < GRAIN; i++) {
      int v = at < lengths[kind] ? samples[kind][at++] : 0;
      if (fade < JOIN)
        v += from * (JOIN - ++fade) / JOIN;
      b[i] = (int16_t)v;
      last = v;
    }
    if (sceAudioOutOutput(port, b) < 0) {   /* after a sleep of the Vita, for example */
      port_close();
      return;
    }
  }
}

static int sound_main(SceSize size, void *arg) {
  (void)size;
  (void)arg;
  if (!lengths[0])
    for (int i = 0; i < SOUND_COUNT; i++)
      lengths[i] = sound_synth((ui_sound_kind)i, samples[i]);
  while (running) {
    SceUInt timeout = IDLE_US;
    if (sceKernelWaitSema(wake, 1, port >= 0 ? &timeout : NULL) < 0) {
      port_close();
      continue;
    }
    int kind = wanted;
    wanted = -1;
    if (running && kind >= 0 && port_open())
      play(kind);
  }
  port_close();
  return 0;
}

void ui_sound(ui_sound_kind kind) {
  if (!config.menu_sounds || failed)
    return;
  if (thread < 0) {
    wake = sceKernelCreateSema("ui_sound", 0, 0, 1, NULL);
    running = true;
    thread = sceKernelCreateThread("ui_sound", sound_main, 96, 0x4000, 0, 0, NULL);
    if (wake < 0 || thread < 0 || sceKernelStartThread(thread, 0, NULL) < 0) {
      LOGW("sound", "no thread for the sounds of the menus (0x%08x)", (unsigned)thread);
      if (thread >= 0)
        sceKernelDeleteThread(thread);
      if (wake >= 0)
        sceKernelDeleteSema(wake);
      thread = wake = -1;
      failed = true;
      return;
    }
  }
  wanted = kind;
  sceKernelSignalSema(wake, 1);
}

void ui_sound_stop(void) {
  if (thread < 0)
    return;
  running = false;
  sceKernelSignalSema(wake, 1);
  sceKernelWaitThreadEnd(thread, NULL, NULL);
  sceKernelDeleteThread(thread);
  sceKernelDeleteSema(wake);
  thread = wake = -1;
  wanted = -1;
}
