/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * From a game chosen to the end of its stream; see play.h.
 */
#include "play.h"
#include "add_pc.h"
#include "games.h"
#include "gamesay.h"
#include "guilib.h"
#include "kit.h"
#include "preview_hooks.h"
#include "quickmenu.h"
#include "say.h"
#include "settings.h"
#include "shell.h"
#include "sound.h"

#include "../audio.h"
#include "../check_host.h"
#include "../config.h"
#include "../connection.h"
#include "../debug.h"
#include "../i18n.h"
#include "../input/vita.h"
#include "../log.h"
#include "../net_address.h"
#include "../option_test.h"
#include "../platform.h"
#include "../power/battery_logic.h"
#include "../power/vita.h"
#include "../reconnect.h"
#include "../route.h"
#include "../sessions.h"
#include "../text.h"
#include "../video.h"
#include "../video/stream_stats.h"
#include "../video/vita.h"
#include "../wake_on_lan.h"
#include "../wifi_rate.h"

#include "client.h"
#include "errors.h"
#include "http.h"

#include <Limelight.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>

#include <stdio.h>
#include <string.h>

/* The session with the PC. */
static SERVER_DATA server;
static char server_address[256];
static struct {
  char pc[128];
  int id;                  /* the game open on the PC, 0: none */
  char name[96];
  SceUInt64 paused_at;
} open_game;

static bool wifi_connected(void) {
  int state = 0;
  return sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED;
}

/* ---------------- how long a start takes ---------------- */

/* From the press to the first picture, in its parts: written in the log and in
 * the session's file, shown in Sessions. */
static struct {
  SceUInt64 press, found, started, running;   /* 0: not reached */
  bool told_before;                           /* the PC had just answered: not asked again */
  bool reused;                                /* ... and this start relies on it */
  bool quiet;                                 /* tried again without a word: the same press */
  bool resumed;                               /* the game was already open on the PC */
} timed;

static unsigned ms_between(SceUInt64 a, SceUInt64 b) {
  return a && b > a ? (unsigned)((b - a) / 1000) : 0;
}

/* The first picture of a start is on the screen. */
static void time_first_picture(void) {
  SceUInt64 now = sceKernelGetProcessTimeWide();
  unsigned all = ms_between(timed.press, now);
  if (!all)
    return;
  const start_times t = {.all = all, .found = ms_between(timed.press, timed.found),
                         .started = ms_between(timed.found, timed.started),
                         .running = ms_between(timed.started, timed.running), .picture = ms_between(timed.running, now),
                         .told_before = timed.told_before, .resumed = timed.resumed, .away = config.away};
  LOGI("stream", "%u ms from the press to the first picture: PC found %u%s, game %s %u, stream %u, picture %u", t.all,
       t.found, t.told_before ? " (it had just answered)" : "", t.resumed ? "resumed" : "started", t.started, t.running,
       t.picture);
  stream_stats_set_start(&t);
  timed.press = 0;
}

/* ---------------- the screen of a start ---------------- */

enum { STEP_PC, STEP_GAME, STEP_STREAM, STEP_PICTURE, STEP_COUNT };

static struct {
  char game[96], where[160], note[160], detail[96];
  int step;
  float part, shown;       /* the bar: where it goes, where it is */
  bool cancelled;
  bool drawing;            /* false once the video thread may draw */
  SceUInt64 last;
} start;

#define START_X 372

static void draw_start(void) {
  theme_topbar(NULL);
  start.shown += (start.part - start.shown) * 0.2f;
  int phase = moon_phase((unsigned)(start.shown * 1000), 1000);
  guilib_draw_moon(phase, 188, 198, 1.0f, 1.0f);
  theme_text_fit(START_X, 176, TH_TEXT, TS_TITLE, start.game, K_RIGHT - START_X);
  theme_text_fit(START_X, 204, TH_TEXT3, TS_HINT, start.where, K_RIGHT - START_X);
  char launched[160];
  snprintf(launched, sizeof(launched), tr("%s started"), start.game);
  const char *const labels[STEP_COUNT] = {tr("PC found"), launched, tr("Stream prepared"), tr("First picture")};
  for (int i = 0; i < STEP_COUNT; i++) {
    float cy = 244 + i * 38;
    if (i < start.step)
      kit_icon(ICON_CHECK, START_X + 10, cy, ICON_SMALL, TH_OK);
    else if (i == start.step)
      theme_circle(START_X + 10, cy, 4.5f, TH_ACCENT);
    else
      theme_ring(START_X + 10, cy, 4.5f, 1.5f, TH_TEXT3);
    theme_text_fit(START_X + 34, cy + 6, i <= start.step ? TH_TEXT : TH_TEXT3, TS_BODY, labels[i], K_RIGHT - START_X - 34);
  }
  kit_bar(START_X, 396, 400, 4, start.shown);
  theme_text_fit(START_X, 426, start.note[0] ? TH_ACCENT : TH_TEXT3, TS_SMALL, start.note[0] ? start.note : start.detail,
                 K_RIGHT - START_X);
  const theme_hint_item hint = {theme_cancel_glyph(), tr("Cancel")};
  kit_hints(&hint, 1, START_X);
}

/* A PC that wakes up, a Wi-Fi that comes back: nobody touches the Vita
 * meanwhile, which may be set to go to sleep after a minute. */
static void stay_awake(void) {
  sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
}

static void start_frame(void) {
  if (!start.drawing)
    return;
  kit_input input;
  kit_read(&input);
  if (kit_cancel(&input) && !start.cancelled) {
    start.cancelled = true;
    LOGI("stream", "start cancelled at step %d", start.step);
  }
  kit_begin();
  draw_start();
  kit_end();
  stay_awake();
  start.last = sceKernelGetProcessTimeWide();
}

/* Called while a request waits for the PC (http_set_cancel). */
static bool start_waits(void) {
  if (sceKernelGetProcessTimeWide() - start.last > 40 * 1000)
    start_frame();
  return start.cancelled;
}

static void start_begin(const char *game, const char *pc) {
  memset(&start, 0, sizeof(start));
  snprintf(start.game, sizeof(start.game), "%s", game);
  snprintf(start.where, sizeof(start.where), "%s \xC2\xB7 %s", pc, config.away ? tr("Away") : tr("At home"));
  char fps[24];
  snprintf(fps, sizeof(fps), tr("%d fps"), config.stream.fps);
  snprintf(start.detail, sizeof(start.detail), "%d x %d \xC2\xB7 %s \xC2\xB7 %s", config.stream.width,
           config.stream.height, fps, settings_display_name(config.display_mode));
  start.drawing = true;
  start.part = 0.06f;
  gui_touch_reset();
  read_buttons();
  PREVIEW_SCREEN("start");
  start_frame();
}

static void start_step(int step, float part) {
  start.step = step;
  start.part = part;
  start.note[0] = 0;
  start_frame();
}

/* The stages of moonlight-common-c, on this thread inside LiStartConnection.
 * From the start of the video on, the video thread draws: the menus stop. */
#define LAST_STAGE STAGE_VIDEO_STREAM_START

static void start_stage(int stage) {
  if (stage < STAGE_PLATFORM_INIT || stage > LAST_STAGE || !start.drawing)
    return;
  start.step = stage == LAST_STAGE ? STEP_PICTURE : STEP_STREAM;
  start.part = 0.5f + 0.5f * (stage - STAGE_PLATFORM_INIT) / (LAST_STAGE - STAGE_PLATFORM_INIT);
  if (stage == LAST_STAGE)
    start.shown = start.part = 1.0f;
  if (stage == LAST_STAGE || sceKernelGetProcessTimeWide() - start.last > MOON_MIN_INTERVAL_US)
    start_frame();
  if (stage == LAST_STAGE) {
    start.drawing = false;
    guilib_free_moon();   /* now, not during the game */
  }
  if (start.cancelled)
    LiInterruptConnection();
}

/* ---------------- the PC ---------------- */

int play_open_pc(struct _SERVER_DATA *s, const char *name, char *address, unsigned short port) {
  char key_dir[sizeof(config.key_dir) + 260];
  snprintf(key_dir, sizeof(key_dir), "%s/%s", config.key_dir, name);
  http_set_connect_timeout(config.away ? HTTP_CONNECT_AWAY_S : HTTP_CONNECT_HOME_S);
  vitapower_busy_begin();
  int ret = gs_init(s, address, port, key_dir, config.save_debug_log ? 3 : 0, true);
  vitapower_busy_end();
  if (ret == GS_UNSUPPORTED_VERSION && config.unsupported_version)
    ret = GS_OK;
  char shown[64];
  route_address_for_log(address, shown, sizeof(shown));
  if (ret == GS_OK)
    LOGI("host", "%s at %s:%d: %s %s, GPU %s, %s, game running %d, codecs 0x%x, MAC %s", name, shown, port,
         s->isNvidiaSoftware ? "GeForce Experience" : "Sunshine",
         s->serverInfo.serverInfoAppVersion ? s->serverInfo.serverInfoAppVersion : "?", s->gpuType ? s->gpuType : "?",
         s->paired ? "paired" : "not paired", s->currentGame, (unsigned)s->serverInfo.serverCodecModeSupport,
         s->mac[0] ? s->mac : "unknown");
  else
    LOGW("host", "%s at %s:%d: no usable answer (%d) %s", name, shown, port, ret, gs_error ? gs_error : "");
  return ret;
}

static const char *detail(void) {
  return gs_error ? gs_error : "";
}

void play_say_unreachable(int code, const char *pc) {
  char title[192];
  switch (code) {
    case GS_OUT_OF_MEMORY:
      kit_error(tr("Not enough memory"), "%s", tr("Close VitaMoon, open it again, then try once more."));
      break;
    case GS_BAD_KEY:
      snprintf(title, sizeof(title), tr("The pairing with %s cannot be read"), pc);
      kit_error(title, "%s", tr("Its files were left as they are: close VitaMoon and try again. If it goes on, forget this PC in its options and add it again. Do it near the PC: a code has to be typed there."));
      break;
    case GS_UNSUPPORTED_VERSION:
      kit_error(tr("This version of Sunshine is not supported"), "%s", detail());
      break;
    case GS_INVALID:
    case GS_ERROR:
      snprintf(title, sizeof(title), tr("%s answered with an error"), pc);
      kit_error(title, "%s", detail());
      break;
    default:
      snprintf(title, sizeof(title), tr("%s does not answer"), pc);
      kit_error(title, "%s", tr("Check that the PC is on, with Sunshine running, and that the Vita is on the same Wi-Fi."));
      break;
  }
}

static void save_settings(void);

/* The address of the PC for the connection in use, a name looked up. False,
 * said on screen, when there is none. */
static bool find_address(const device_info_t *pc) {
  if (!config.away) {
    snprintf(server_address, sizeof(server_address), "%s", pc->internal);
    return true;
  }
  char title[192];
  if (!route_internet_address_usable(pc->external)) {
    snprintf(title, sizeof(title), tr("The Internet address of %s is not known"), pc->name);
    kit_error(title, "%s", tr("Play once at home and VitaMoon will find it, or type it in the options of the PC."));
    return false;
  }
  if (route_is_ipv4(pc->external)) {
    snprintf(server_address, sizeof(server_address), "%s", pc->external);
    return true;
  }
  if (net_resolve_ipv4(pc->external, server_address, sizeof(server_address)))
    return true;
  snprintf(title, sizeof(title), tr("%s was not found on the Internet"), pc->external);
  kit_error(title, "%s", tr("Check this name in the options of the PC."));
  return false;
}

static void use_connection(bool away) {
  config.away = away;
  wifi_rate_follow();
  save_settings();
  stop_host_scan_thread();   /* what it found was for the other connection */
  LOGI("route", "connection switched to %s", away ? "Away" : "Home");
}

typedef enum { DONE, AGAIN, STOP } outcome;

/* No answer: what is known of the cause, and what the user can do about it. */
static outcome say_no_answer(const device_info_t *pc) {
  char title[192];
  bool other = config.away || route_internet_address_usable(pc->external);
  http_failure why = http_last_failure();
  if (!wifi_connected() || why == HTTP_NO_WAY) {
    const char *const wifi_buttons[] = {tr("Close"), tr("Try again")};
    return kit_message(MSG_WARNING, tr("The Vita is not connected"),
                       tr("Its Wi-Fi is off, or gives no way to the Internet. Look at the Vita's own settings, then try again."),
                       wifi_buttons, 2, 1) == 1 ? AGAIN : STOP;
  }
  const char *text;
  if (why == HTTP_REFUSED) {
    snprintf(title, sizeof(title), tr("Sunshine does not answer on %s"), pc->name);
    text = config.away
      ? tr("Something answers at this address, but not Sunshine: it may be stopped on the PC, or its ports closed on the box.")
      : tr("The PC is on, but Sunshine takes no connection: start it again on the PC.");
  } else {
    snprintf(title, sizeof(title), config.away ? tr("%s does not answer over the Internet") : tr("%s does not answer"),
             pc->name);
    text = config.away
      ? tr("Nothing came back: the PC is off or asleep, or the box is cut off. From here, VitaMoon cannot tell which.")
      : tr("It may be off, or the Vita is not on the home Wi-Fi.");
  }
  const char *buttons[3];
  int n = 0;
  buttons[n++] = tr("Close");
  if (other)
    buttons[n++] = config.away ? tr("I am at home") : tr("I am away");
  buttons[n++] = tr("Try again");
  int chosen = kit_message(MSG_WARNING, title, text, buttons, n, n - 1);
  if (chosen == n - 1)
    return AGAIN;
  if (other && chosen == 1) {
    use_connection(!config.away);
    return AGAIN;
  }
  return STOP;
}

/* Whether the Vita is on the PC's network: the signal that wakes it up goes no
 * further, and waiting for a PC left at home would be for nothing. */
static bool on_network_of(const char *ip) {
  SceNetCtlInfo own, mask;
  return sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &own) < 0 ||
         sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask) < 0 ||
         route_same_network(own.ip_address, ip, mask.netmask);
}

/* A PC that does not answer at home is woken up, and waited for this long. */
#define WAKE_WAIT_S 75
#define WIFI_WAIT_S 8
#define UPDATE_WAIT_MS 2000

/* Step 1: the PC. */
static outcome find_pc(device_info_t *pc) {
  if (!find_address(pc))
    return STOP;
  LOGI("host", "%s: %s connection", pc->name, config.away ? "Away" : "Home");
  timed.reused = games_take_server(&server, pc->name, server_address, pc->port);
  if (timed.reused) {
    server.serverInfo.address = server_address;
    timed.told_before = true;
    return DONE;
  }
  /* the Wi-Fi takes a few seconds to come back when the Vita was asleep */
  SceUInt64 wifi_until = sceKernelGetProcessTimeWide() + WIFI_WAIT_S * 1000000ULL;
  while (!wifi_connected() && !start.cancelled && sceKernelGetProcessTimeWide() < wifi_until) {
    snprintf(start.note, sizeof(start.note), "%s", tr("Waiting for the Wi-Fi"));
    start_frame();
  }
  start.note[0] = 0;
  if (start.cancelled)
    return STOP;
  if (!wifi_connected())
    return say_no_answer(pc);   /* nothing can answer */
  http_set_cancel(start_waits);
  int ret = play_open_pc(&server, pc->name, server_address, pc->port);
  if (ret == GS_IO_ERROR || ret == GS_FAILED || ret == GS_CANCELLED) {
    /* asleep? A signal wakes it up, then it needs half a minute or more */
    if (!start.cancelled && !config.away && http_last_failure() != HTTP_REFUSED && pc->mac[0] && on_network_of(pc->internal) &&
        wake_pc_start(pc->mac, pc->internal)) {
      SceUInt64 began = sceKernelGetProcessTimeWide();
      LOGI("host", "%s does not answer: woken up, waited for %d s", pc->name, WAKE_WAIT_S);
      while (!start.cancelled && ret != GS_OK) {
        unsigned s = (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000000);
        if (s >= WAKE_WAIT_S)
          break;
        snprintf(start.note, sizeof(start.note), tr("The PC is asleep: waking it up (%u s)"), s);
        start.part = 0.06f + 0.16f * s / WAKE_WAIT_S;
        SceUInt64 next = sceKernelGetProcessTimeWide() + 2 * 1000 * 1000ULL;
        while (!start.cancelled && sceKernelGetProcessTimeWide() < next)
          start_frame();
        if (!start.cancelled)
          ret = play_open_pc(&server, pc->name, server_address, pc->port);
      }
      wake_pc_stop();
    }
  }
  http_set_cancel(NULL);
  if (start.cancelled)
    return STOP;
  if (ret == GS_OK) {
    /* The status asked in clear always says "not paired": one more try over
     * the secure way before believing it, a packet may have been lost. */
    if (!server.paired)
      gs_update_status(&server);
    if (server.paired)
      device_learn_host(pc, server.hostname);
    return DONE;
  }
  if (ret == GS_OUT_OF_MEMORY || ret == GS_INVALID || ret == GS_UNSUPPORTED_VERSION || ret == GS_ERROR ||
      ret == GS_BAD_KEY) {
    play_say_unreachable(ret, pc->name);
    return STOP;
  }
  return say_no_answer(pc);
}

/* ---------------- the stream ---------------- */

/* Settings that only take effect when a stream starts. Remembered then: if
 * they differ when a paused stream is resumed, a new stream is offered
 * (juanjsebgarcia/vita-moonlight offers a restart too). */
typedef struct {
  int width, height, fps, bitrate, packet_size;
  bool sops, localaudio, rfi, crop;
  int display_mode;
  bool low_latency_audio;
  int reorder_wait_ms;
  bool immediate_flip;
} start_settings;

static start_settings started_with;

/* The settings of this game (games_options) take the place of the usual ones
 * for the time of its stream. */
static struct {
  bool on;
  int id, usual_display, display, kbps;
} own;

static void own_settings_begin(int id) {
  game_options o = games_options(id);
  own.on = true;
  own.id = id;
  own.usual_display = config.display_mode;
  own.kbps = o.kbps;
  if (o.display)
    config.display_mode = o.display;
  own.display = config.display_mode;
  vitainput_buttons(o.buttons[0] ? o.buttons : config.buttons);
}

/* A display chosen in the in-game menu is kept where the game had it from:
 * its own setting, else the usual one. */
static void own_settings_end(void) {
  if (!own.on)
    return;
  own.on = false;
  if (config.display_mode != own.display) {
    game_options o = games_options(own.id);
    if (!o.display)
      return;
    o.display = config.display_mode;
    games_set_options(&o);
  }
  config.display_mode = own.usual_display;
}

/* The settings file never takes the display of one game for the one of all
 * (it did up to 2.0.0-rc.2, when the connection was changed while the game was
 * starting). */
static void save_settings(void) {
  int display = config.display_mode;
  if (own.on)
    config.display_mode = own.usual_display;
  config_save(config_path, &config);
  config.display_mode = display;
}

static int stream_kbps(void) {
  return own.on && own.kbps ? own.kbps : config_stream_bitrate(&config);
}

static start_settings read_start_settings(void) {
  start_settings s;
  memset(&s, 0, sizeof(s));   /* padding too, for memcmp */
  s.width = config.stream.width;
  s.height = config.stream.height;
  s.fps = config.stream.fps;
  s.bitrate = stream_kbps();
  s.packet_size = config.stream.packetSize;
  s.sops = config.sops;
  s.localaudio = config.localaudio;
  s.rfi = config.enable_ref_frame_invalidation;
  s.crop = config.center_region_only;
  s.display_mode = config.display_mode;
  s.low_latency_audio = config.low_latency_audio;
  s.reorder_wait_ms = config.video_reorder_wait_ms;
  s.immediate_flip = config.test_immediate_flip;
  return s;
}

/* A display chosen in the settings during a pause: Smooth and Lowest latency
 * follow each other in the same stream, as from the in-game menu. */
static void follow_display(void) {
  int was = started_with.display_mode, now = config.display_mode;
  if (was == now)
    return;
  LOGI("stream", "display changed during the pause: %d, now %d", was, now);
  vitavideo_request_display_mode(now);
  started_with.display_mode = now;
}

/* The exact refresh rate of the Vita (59.94), so that the PC captures and
 * encodes at the cadence of the screen. Sunshine only accepts it within 1 % of
 * the frame rate asked: halved for 30, left at 0 (not sent) for the rates that
 * do not divide the screen's. */
static int refresh_rate_x100(void) {
  float hz = 0.0f;
  int rate = 0;
  if (config.stream.fps > 0 && sceDisplayGetRefreshRate(&hz) == 0 && hz > 1.0f) {
    int divisor = (int)(hz / config.stream.fps + 0.5f);
    float target = divisor >= 1 ? hz / divisor : 0.0f, ratio = target / config.stream.fps;
    if (ratio > 0.99f && ratio < 1.01f)
      rate = (int)(target * 100.0f + 0.5f);
  }
  LOGI("stream", "Vita screen %.4f Hz: rate sent to the PC %d (x100, 0 = not sent)", hz, rate);
  return rate;
}

static void log_start(int id, const STREAM_CONFIGURATION *stream) {
  LOGI("stream", "%s app %d: %dx%d at %d fps, %d kbps%s, packets %d bytes, %s connection, adapt the PC screen %d, "
       "sound on the PC %d",
       server.currentGame == id ? "resuming" : "launching", id, stream->width, stream->height, stream->fps,
       stream->bitrate, own.kbps ? " (this game's own)" : "", stream->packetSize, config.away ? "Away" : "Home",
       config.sops, config.localaudio);
  LOGI("stream", "display mode %d, low-latency sound %d, reorder wait %d ms, go on after a loss %d, clocks %d, "
       "reference frame invalidation %d, controller type %d, touch mode %d",
       config.display_mode, config.low_latency_audio, config.video_reorder_wait_ms, config.continue_on_loss,
       config.boost_clocks, config.enable_ref_frame_invalidation, config.controller_type, config.touchscreen_mode);
  log_system_state("before the stream");
}

static bool close_game(void);

/* A game left open on the PC may be what stands in the way: it can be quit from
 * here, for want of being in front of the PC. */
static outcome start_failed(const char *title, const char *text) {
  const char *buttons[3] = {tr("Close"), tr("Quit the game on the PC"), tr("Try again")};
  if (server.currentGame == 0) {
    const char *const two[] = {buttons[0], buttons[2]};
    return kit_message(MSG_WARNING, title, text, two, 2, 1) == 1 ? AGAIN : STOP;
  }
  int chosen = kit_message(MSG_WARNING, title, text, buttons, 3, 2);
  if (chosen == 1) {
    LOGI("host", "app %d quit after a failed start", server.currentGame);
    return close_game() ? AGAIN : STOP;
  }
  return chosen == 2 ? AGAIN : STOP;
}

/* Starts the stream of a game (launch, or resume when the PC already runs
 * it). visible: with the steps on screen and its failures said; otherwise a
 * reconnection, which draws its own screen between its tries. */
static outcome start_stream(int id, bool visible) {
  const SceUInt64 began = sceKernelGetProcessTimeWide();
  log_session_mark();      /* the session's file ends with the log from here */
  gui_perf_page(NULL);     /* the timing of the menu page ends here */
  /* A copy of the settings: gs_start_app writes the input key in it for
   * LiStartConnection, and both may adjust it. */
  STREAM_CONFIGURATION stream = config.stream;
  stream.bitrate = stream_kbps();
  stream.clientRefreshRateX100 = 0;
  timed.resumed = server.currentGame == id;
  log_start(id, &stream);

  vitapower_busy_begin();
  if (visible) {
    start_step(STEP_GAME, 0.3f);
    if (start.cancelled) {
      vitapower_busy_end();
      return STOP;
    }
    http_set_cancel(start_waits);
  }
  int ret = gs_start_app(&server, &stream, id, config.sops, config.localaudio, 1);
  http_set_cancel(NULL);
  if (ret < 0 || start.cancelled) {
    vitapower_busy_end();
    if (start.cancelled && visible)
      return STOP;
    LOGE("stream", "the PC refused to start the game: %d %s", ret, detail());
    if (!visible)
      return STOP;
    if (timed.reused) {   /* it answered a moment ago, and no longer does as it said: asked again */
      timed.reused = timed.told_before = false;
      timed.quiet = true;
      return AGAIN;
    }
    if (ret == GS_NOT_SUPPORTED_4K || ret == GS_NOT_SUPPORTED_MODE) {
      kit_error(tr("The PC cannot stream at this size"),
                tr("It was asked for %d x %d at %d fps. Choose another resolution in Settings, Picture."),
                config.stream.width, config.stream.height, config.stream.fps);
      return STOP;
    }
    char text[256];
    snprintf(text, sizeof(text), tr("Look at the PC: a window may be waiting for an answer. (%s)"), detail());
    return start_failed(tr("The PC could not start the game"), text);
  }
  LOGI("stream", "the PC started the app in %u ms", (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000));
  server.currentGame = id;
  games_forget_server();
  timed.started = sceKernelGetProcessTimeWide();

  stream.clientRefreshRateX100 = refresh_rate_x100();
  config.stream.clientRefreshRateX100 = stream.clientRefreshRateX100;   /* for the session's file */
  DECODER_RENDERER_CALLBACKS *video = platform_get_video(VITA);
  if (config.enable_ref_frame_invalidation)
    video->capabilities |= CAPABILITY_REFERENCE_FRAME_INVALIDATION_AVC;
  else
    video->capabilities &= ~CAPABILITY_REFERENCE_FRAME_INVALIDATION_AVC;
  /* 10 ms sound packets: moonlight-common-c asks for them when the renderer
   * declares a slow Opus decoder. 5 ms ones were tried in 1.6.0-beta.3 and
   * overflowed its queue at the first Wi-Fi freeze. */
  AUDIO_RENDERER_CALLBACKS *audio = platform_get_audio(VITA);
  if (audio)
    audio->capabilities |= CAPABILITY_SLOW_OPUS_DECODER;

  wake_pc_stop();          /* the network is for the stream now */
  stream_stats_set_app(id, open_game.name, open_game.pc, stream.bitrate);
  started_with = read_start_settings();
  LiSetVideoReorderWaitUs((uint32_t)(config.video_reorder_wait_ms > 0 ? config.video_reorder_wait_ms : 0) * 1000);
  if (visible)
    games_covers_free();   /* the stream needs the memory */
  ui_sound_stop();
  theme_prewarm_rest((SceUInt64)-1);   /* nothing, unless the game is started within a second of opening */
  settings_probe_wait();   /* the decoder probe of the start-up uses the decoder too */
  if (visible) {
    start_step(STEP_STREAM, 0.5f);
    connection_set_stage_hook(start_stage);
  }
  ret = LiStartConnection(&server.serverInfo, &stream, &connection_callbacks, video, audio, NULL,
                          config.fullscreen ? DISPLAY_FULLSCREEN : 0, NULL, 0);
  connection_set_stage_hook(NULL);
  vitapower_busy_end();
  if (ret == 0) {
    timed.running = sceKernelGetProcessTimeWide();
    open_game.id = id;
    LOGI("stream", "started in %u ms", (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000));
    return DONE;
  }
  guilib_free_moon();      /* failed before the video: nothing else draws */
  if (start.cancelled && visible)
    return STOP;
  LOGE("stream", "could not start: step %s, error %d", LiGetStageName(connection_stage), ret);
  if (!visible)
    return STOP;
  char text[400];
  snprintf(text, sizeof(text), "%s (%s, %d)",
           config.away ? tr("The PC answered, but the stream did not get through: check the ports open on the box.")
                       : tr("The PC answered, but the stream did not get through: a firewall on the PC may block it."),
           LiGetStageName(connection_stage), ret);
  return start_failed(tr("The stream could not start"), text);
}

/* ---------------- while it runs ---------------- */

static struct {
  char title[160], text[192];
  float part;
} lost;

static void draw_lost(void) {
  theme_topbar(NULL);
  guilib_draw_moon(moon_phase((unsigned)(lost.part * 1000), 1000), 188, 198, 1.0f, 1.0f);
  theme_text_fit(START_X, 236, TH_TEXT, TS_TITLE, tr("Connection lost"), K_RIGHT - START_X);
  kit_text(START_X, 268, TS_HINT, TH_TEXT2, lost.text, K_RIGHT - START_X, 3, 22);
  kit_bar(START_X, 330, 400, 4, lost.part);
  const theme_hint_item hint = {theme_cancel_glyph(), tr("Cancel")};
  kit_hints(&hint, 1, START_X);
}

typedef enum { RECONNECTED, RECONNECT_CANCELLED, RECONNECT_FAILED, RECONNECT_GAME_CLOSED } reconnect_result;

/* A stream was lost while it ran (Wi-Fi drop, sleep): waits for the Wi-Fi and
 * starts the stream of the same game again; the game kept running on the PC.
 * Tries every RECONNECT_RETRY_MS for RECONNECT_GIVE_UP_MS, until cancelled. */
static reconnect_result reconnect(int id) {
  LOGW("reconn", "stream lost (%s, code %d): reconnecting", connection_error_name(connection_last_error()),
       connection_last_error());
  const SceUInt64 began = sceKernelGetProcessTimeWide();
  SceUInt64 next_try = began + 1000 * 1000ULL;   /* the PC has to notice that the old stream is gone */
  int attempt = 0;
  bool wifi_logged = true;
  read_buttons();   /* a button held from the game does not count as a press */
  gui_touch_reset();

  while (sceKernelGetProcessTimeWide() - began < RECONNECT_GIVE_UP_MS * 1000ULL) {
    bool wifi = wifi_connected();
    if (wifi != wifi_logged) {
      LOGI("reconn", "Wi-Fi %s", wifi ? "back" : "not connected");
      wifi_logged = wifi;
    }
    if (wifi)
      snprintf(lost.text, sizeof(lost.text), tr("Reconnecting to %s. The game is still open."), open_game.pc);
    else
      snprintf(lost.text, sizeof(lost.text), "%s", tr("Waiting for the Wi-Fi. The game is still open on the PC."));
    unsigned ms = (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000);
    lost.part = (float)ms / RECONNECT_GIVE_UP_MS;
    kit_input input;
    kit_read(&input);
    kit_begin();
    draw_lost();
    kit_end();
    stay_awake();
    if (kit_cancel(&input)) {
      LOGI("reconn", "cancelled after %d tries", attempt);
      return RECONNECT_CANCELLED;
    }
    if (!wifi || sceKernelGetProcessTimeWide() < next_try)
      continue;
    attempt++;
    LOGI("reconn", "try %d, %u ms after the loss", attempt, ms);
    if (connection_get_status() == LI_DISCONNECTED)
      connection_reset();
    connection_paired();
    guilib_free_moon();   /* a try that works goes straight into the game */
    if (start_stream(id, false) == DONE) {
      LOGI("reconn", "reconnected after %d tries, %u ms after the loss", attempt,
           (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000));
      return RECONNECTED;
    }
    /* Closed on the PC meanwhile? Resuming can never work then, and starting
     * it again is not what was lost. */
    if (gs_update_status(&server) == GS_OK && server.currentGame == 0) {
      LOGW("reconn", "the game is no longer running on the PC: no more tries");
      return RECONNECT_GAME_CLOSED;
    }
    next_try = sceKernelGetProcessTimeWide() + RECONNECT_RETRY_MS * 1000ULL;
  }
  LOGW("reconn", "gave up after %d tries", attempt);
  return RECONNECT_FAILED;
}

/* Ends the stream and starts a new one of the same game, which stays open; again
 * as long as it fails and the user asks for it. False: back to the menus, no
 * stream. */
static bool restart_stream(int id) {
  outcome o;
  do {
    start_begin(open_game.name, open_game.pc);
    start.step = STEP_GAME;
    bool first = connection_get_status() != LI_DISCONNECTED;
    connection_terminate();
    SceUInt64 until = sceKernelGetProcessTimeWide() + 1000 * 1000ULL;   /* the PC has to notice */
    while (sceKernelGetProcessTimeWide() < until)
      start_frame();
    if (!first) {
      /* what runs on the PC now decides between a launch and a resume */
      http_set_cancel(start_waits);
      gs_update_status(&server);
      http_set_cancel(NULL);
    }
    connection_reset();
    connection_paired();
    o = start_stream(id, true);
    if (o != DONE) {
      connection_close_idle();   /* a failed start leaves the session open */
      open_game.id = server.currentGame;
    }
  } while (o == AGAIN);
  return o == DONE;
}

static bool close_game(void);

/* The stream runs on its own threads: waits here until it is paused or ends. */
static bool played = false;

/* Says why the game is over, before the menus. */
static void after_reconnect_failed(reconnect_result r) {
  connection_close_idle();   /* a failed try leaves the session open */
  guilib_free_moon();
  if (r == RECONNECT_FAILED) {
    kit_error(tr("The connection did not come back"), "%s",
              tr("The game should still be open on the PC: start it again to go on."));
  } else if (r == RECONNECT_GAME_CLOSED) {
    kit_error(tr("The game is closed"), "%s", tr("It is no longer running on the PC."));
    open_game.id = 0;
  }
}

/* What is watched while a game is played, ten times a second. */
#define WATCH_MS 100
static struct {
  battery_watch battery;
  stall_watch stall;
  unsigned turn;
  unsigned hint_in_ms;     /* the in-game menu is told about in so long; 0: not to be told */
} watch;

static void watch_battery(void) {
  int level = battery_to_say(&watch.battery, scePowerGetBatteryLifePercent(), scePowerIsBatteryCharging());
  if (!level)
    return;
  char text[128];
  int left = scePowerGetBatteryLifePercent();
  snprintf(text, sizeof(text), level == BATTERY_VERY_LOW ? tr("Battery: %d %% left. Save your game.") : tr("Battery: %d %% left"), left);
  LOGI("power", "battery at %d %%: said over the game", left);
  gamesay(text, level == BATTERY_VERY_LOW ? 12000 : 7000);
}

/* Once in the life of VitaMoon: Help says it as well. */
static void tell_the_menu(void) {
  char text[128];
  snprintf(text, sizeof(text), tr("Menu of the game: %s"), "L + R + SELECT");
  gamesay(text, 8000);
  config.menu_hint_shown = true;
  save_settings();
}

/* True when the stream is to be started again: it runs, without a picture. */
static bool watch_the_game(void) {
  if (vitavideo_has_picture()) {
    if (timed.press)
      time_first_picture();
    if (watch.hint_in_ms && (watch.hint_in_ms -= WATCH_MS) == 0)
      tell_the_menu();
  }
  if (watch.turn % (10000 / WATCH_MS) == 0)
    watch_battery();
  if (watch.turn++ % (1000 / WATCH_MS) == 0) {
    option_test_tick();
    if (vitavideo_has_picture() && vitavideo_since_picture_ms() < 1000)
      trial_seen(1000);
  }
  if (quickmenu_is_open())   /* the connection can be started again from there */
    return false;
  unsigned silent = vitavideo_since_picture_ms();
  switch (stall_look(&watch.stall, silent, WATCH_MS)) {
    case STALL_ASK:
      LOGW("stream", "no picture for %u ms, the connection holds: a whole one asked for", silent);
      LiRequestIdrFrame();
      return false;
    case STALL_RELAUNCH:
      if (!config.auto_reconnect)
        return false;
      LOGW("stream", "still no picture after %u ms: started again, once", silent);
      return true;
    default:
      return false;
  }
}

static void while_playing(int id) {
  int quick_losses = 0;
  memset(&watch, 0, sizeof(watch));
  trial_begin();
  option_test_begin();
  watch.hint_in_ms = config.menu_hint_shown ? 0 : 2000;
  const int display = config.display_mode;
  bool quit = false;
  played = true;
  for (;;) {
    const SceUInt64 began = sceKernelGetProcessTimeWide();
    bool frozen = false;
    while (connection_is_connected() && !frozen) {
      sceKernelDelayThread(WATCH_MS * 1000);
      frozen = watch_the_game();
    }
    if (frozen) {
      connection_terminate();
      reconnect_result again = reconnect(id);
      if (again == RECONNECTED)
        continue;
      after_reconnect_failed(again);
      break;
    }
    /* "Quit the game" is done even when the connection was lost at that very
     * moment, and is never left for the next pause. */
    quit = quickmenu_take_quit_request();
    if (quit)
      break;
    /* asked from the in-game menu: the same game again, on a new connection */
    if (quickmenu_take_restart_request() && connection_get_status() == LI_MINIMIZED) {
      LOGI("stream", "restarted from the in-game menu");
      if (!restart_stream(id))
        break;
      continue;
    }
    if (connection_get_status() != LI_DISCONNECTED || !connection_was_lost() || !config.auto_reconnect)
      break;
    unsigned ran_ms = (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000);
    if (!reconnect_should_retry(&quick_losses, ran_ms)) {
      LOGW("reconn", "stream lost %d times soon after starting: no more reconnection", quick_losses);
      kit_error(tr("The connection keeps dropping"), "%s",
                tr("The game is still open on the PC: start it again to go on. Closer to the box, it should hold."));
      break;
    }
    reconnect_result r = reconnect(id);
    if (r == RECONNECTED)
      continue;
    after_reconnect_failed(r);
    break;
  }

  trial_held();   /* it ended, or paused, as it should */
  if (config.display_mode != display)   /* by the in-game menu, at once */
    started_with.display_mode = config.display_mode;
  own_settings_end();
  if (quickmenu_take_config_changed())
    save_settings();
  if (quit) {
    close_game();
    return;
  }
  if (connection_get_status() == LI_MINIMIZED)
    open_game.paused_at = sceKernelGetProcessTimeWide();
  else if (connection_get_status() != LI_DISCONNECTED)
    connection_close_idle();
}

/* ---------------- one game ---------------- */

/* Quits what is open on the PC, on the session already opened. */
static bool close_game(void) {
  char text[160];
  snprintf(text, sizeof(text), tr("Quitting %s..."), open_game.name);
  kit_busy(text);
  /* A paused stream ends first: otherwise quitting the game ends it on the PC,
   * and moonlight-common-c says so from its own thread meanwhile. */
  int status = connection_get_status();
  if (status == LI_MINIMIZED || status == LI_CONNECTED)
    connection_terminate();
  connection_close_idle();
  games_forget_server();
  vitapower_busy_begin();
  int ret = gs_quit_app(&server);
  vitapower_busy_end();
  log_write(ret == GS_OK ? LOG_INFO : LOG_ERROR, "host", "quit the game: %s (%d) %s", ret == GS_OK ? "done" : "failed",
            ret, ret == GS_OK ? "" : detail());
  if (ret != GS_OK) {
    kit_error(tr("The game could not be closed"), tr("Close it on the PC. (%s)"), detail());
    return false;
  }
  server.currentGame = 0;
  open_game.id = 0;
  return true;
}

/* Another game is open on the PC: quit it for this one? */
static bool make_room(const char *open_name, const char *name) {
  char title[256];
  snprintf(title, sizeof(title), tr("%s is open on the PC"), open_name);
  if (!kit_ask(title, tr("Only one game runs at a time. Anything not saved in it would be lost."),
               tr("Quit it and play"), true))
    return false;
  LOGI("host", "switching from app %d to %s", server.currentGame, name);
  return close_game();
}

static outcome start_game(int id, const char *name) {
  device_info_t *pc = games_pc();
  if (!pc)
    return STOP;
  start_begin(name, pc->name);
  /* the update of the games may be waiting for the PC: it stops within a second,
   * the screen of the start already there */
  SceUInt64 asked = sceKernelGetProcessTimeWide();
  while (games_update_running()) {
    /* its answer serves this start; one that is long to come is asked for anew */
    if (start.cancelled || sceKernelGetProcessTimeWide() - asked > UPDATE_WAIT_MS * 1000ULL)
      games_update_cancel();
    start_frame();
  }
  games_update_stop();
  if (start.cancelled)
    return STOP;
  outcome found = find_pc(pc);
  if (found != DONE)
    return found;
  timed.found = sceKernelGetProcessTimeWide();
  start_step(STEP_GAME, 0.24f);
  char pc_name[128];
  TEXT_SET(pc_name, pc->name);
  if (!server.paired) {
    char title[192];
    snprintf(title, sizeof(title), tr("%s no longer knows this Vita"), pc_name);
    if (!kit_ask(title, tr("Its pairing was removed on the PC. Pair it again: it takes a minute."), tr("Pair"), false))
      return STOP;
    return add_pc_pair_again(pc) ? AGAIN : STOP;
  }
  connection_reset();
  connection_paired();
  if (server.currentGame != 0 && server.currentGame != id) {
    const game_entry *other = games_find(server.currentGame);
    snprintf(open_game.name, sizeof(open_game.name), "%s", other ? other->name : tr("Another game"));
    open_game.id = server.currentGame;
    if (!make_room(open_game.name, name)) {
      connection_close_idle();
      return STOP;
    }
    start_begin(name, pc_name);
    connection_reset();
    connection_paired();
  }
  snprintf(open_game.pc, sizeof(open_game.pc), "%s", pc_name);
  snprintf(open_game.name, sizeof(open_game.name), "%s", name);
  outcome started = start_stream(id, true);
  if (started != DONE) {
    connection_close_idle();
    open_game.id = server.currentGame;
    return started;
  }
  while_playing(id);
  return DONE;
}

/* A line on the way back to the menus: how the session went. */
static void say_how_it_went(int id) {
  static const char *const k_ratings[] = {NULL, N_("good connection"), N_("average connection"), N_("poor connection")};
  const session_entry *last = sessions_last_of(open_game.pc, id);
  if (!played || play_paused() || !last || !k_ratings[session_rate(last)])
    return;
  char length[32];
  say_length(last->seconds, length, sizeof(length));
  kit_toast("%s \xC2\xB7 %s \xC2\xB7 %s", last->name, length, tr(k_ratings[session_rate(last)]));
}

void play_game(int id, const char *name) {
  memset(&timed, 0, sizeof(timed));
  timed.press = sceKernelGetProcessTimeWide();
  games_update_hurry();
  stop_host_scan_thread();
  vitapower_config(config);
  vitainput_config(config);
  played = false;

  if (play_paused())
    games_update_stop();
  if (play_paused() && open_game.id != id) {
    if (!make_room(open_game.name, name))
      return;
  }
  if (play_paused()) {
    timed.press = 0;   /* no start */
    own_settings_begin(id);
    follow_display();
    start_settings now = read_start_settings();
    quickmenu_set_context(open_game.pc, open_game.name);
    const char *const buttons[] = {tr("Not now"), tr("Restart the stream")};
    bool back = true;
    if (memcmp(&now, &started_with, sizeof(now)) != 0 &&
        kit_message(MSG_QUESTION, tr("Some settings need a new stream"),
                    tr("You changed settings that only apply when a stream starts. The game stays open."), buttons, 2, 1) == 1) {
      LOGI("stream", "restarting the stream to apply new settings");
      back = restart_stream(id);
    } else if (play_paused()) {
      ui_end();
      gui_perf_page(NULL);
      games_covers_free();
      sceKernelDelayThread(300 * 1000);   /* lets the button be released */
      connection_resume();
    }
    if (back && connection_get_status() != LI_DISCONNECTED)
      while_playing(id);
    else
      own_settings_end();
  } else {
    quickmenu_set_context(games_pc() ? games_pc()->name : "", name);
    wifi_rate_follow();
    option_test_drop();
    outcome o;
    do {
      own_settings_begin(id);
      o = start_game(id, name);
      own_settings_end();
      if (o == AGAIN && !timed.quiet) {
        memset(&timed, 0, sizeof(timed));
        timed.press = sceKernelGetProcessTimeWide();
      }
      timed.quiet = false;
    } while (o == AGAIN);
    connection_close_idle();
  }
  guilib_free_moon();
  gui_touch_reset();
  shell_stale();
  if (!play_paused())
    option_test_end();
  say_how_it_went(id);
}

bool play_quit(void) {
  games_update_stop();
  if (play_paused())
    return close_game();
  /* open on the PC, but not from here: the PC is asked first */
  device_info_t *pc = games_pc();
  if (!pc || !find_address(pc))
    return false;
  kit_busy(tr("Asking the PC..."));
  int ret = play_open_pc(&server, pc->name, server_address, pc->port);
  if (ret != GS_OK) {
    play_say_unreachable(ret, pc->name);
    return false;
  }
  if (server.currentGame == 0) {   /* closed meanwhile */
    open_game.id = 0;
    return true;
  }
  return close_game();
}

/* ---------------- what is open ---------------- */

bool play_paused(void) {
  return connection_get_status() == LI_MINIMIZED;
}

int play_open_id(void) {
  return open_game.id;
}

const char *play_paused_pc(void) {
  return open_game.pc;
}

unsigned play_paused_s(void) {
  return play_paused() ? (unsigned)((sceKernelGetProcessTimeWide() - open_game.paused_at) / 1000000) : 0;
}

void play_note_open(int id, const char *name) {
  if (play_paused())
    return;
  open_game.id = id;
  snprintf(open_game.name, sizeof(open_game.name), "%s", name ? name : "");
}

void play_leave(void) {
  if (connection_get_status() != LI_DISCONNECTED) {
    connection_terminate();
    connection_close_idle();
  }
}

#ifdef UI_PREVIEW
void play_preview_steps(const char *game, const char *pc, int step, float part, const char *note) {
  start_begin(game, pc);
  start.step = step;
  start.part = start.shown = part;
  snprintf(start.note, sizeof(start.note), "%s", note ? note : "");
  start_frame();
}

void play_preview_reconnect(const char *pc, int seconds) {
  snprintf(lost.text, sizeof(lost.text), tr("Reconnecting to %s. The game is still open."), pc);
  lost.part = seconds * 1000.0f / RECONNECT_GIVE_UP_MS;
  kit_begin();
  draw_lost();
  kit_end();
}

void play_preview_paused(const char *pc, int id, const char *name) {
  snprintf(open_game.pc, sizeof(open_game.pc), "%s", pc);
  snprintf(open_game.name, sizeof(open_game.name), "%s", name);
  open_game.id = id;
  open_game.paused_at = sceKernelGetProcessTimeWide() - 130 * 1000000ULL;
}
#endif
