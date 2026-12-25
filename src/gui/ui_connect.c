#include "ui_connect.h"

#include "Limelight.h"
#include "errors.h"
#include "guilib.h"
#include "ime.h"
#include "ui_settings.h"
#include "boxart.h"
#include "ui_library.h"
#include "../video/stream_stats.h"

#include "../connection.h"
#include "../configuration.h"
#include "../video.h"
#include "../config.h"
#include "../util.h"
#include "../device.h"
#include "../debug.h"
#include "../log.h"

#include "client.h"
#include "http.h"
#include "../platform.h"

#include "../power/vita.h"
#include "../input/vita.h"
#include "../reconnect.h"
#include "../wake_on_lan.h"
#include "quickmenu.h"
#include "moon.h"
#include "../device_name.h"
#include "../route.h"
#include "../net_address.h"
#include "preview_hooks.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>

#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/stat.h>
#include <vita2d.h>
#include "../i18n.h"

SERVER_DATA server;
PAPP_LIST server_applist;
int pos[2];

/* The name of app `id` in the PC's list, cut to fit; false if it is not there. */
static bool app_name_of(int id, char *out, size_t n) {
  for (PAPP_LIST a = server_applist; a != NULL; a = a->next) {
    if (a->id == id) {
      snprintf(out, n, "%s", a->name ? a->name : "");
      return true;
    }
  }
  return false;
}

/* Explains why a PC could not be reached (ret is the gs_init result). */
static void report_host_error(int ret, const char *address) {
  switch (ret) {
    case GS_OUT_OF_MEMORY:
      display_error(tr("Not enough memory"));
      break;
    case GS_INVALID:
      display_error(tr("Unexpected answer from %s:\n%s"), address, gs_error ? gs_error : "");
      break;
    case GS_UNSUPPORTED_VERSION:
      display_error(tr("This Sunshine or GameStream version is not supported:\n%s"), gs_error ? gs_error : "");
      break;
    case GS_ERROR:
      display_error(tr("The PC answered with an error:\n%s"), gs_error ? gs_error : "");
      break;
    default:
      display_error(tr("No answer from %s.\nIs the PC on, with Sunshine running?"), address);
      break;
  }
}

/* When host_open() last read the PC's status (0: not since the last visit of
 * its screens). The library's visit right after it does not ask again: the
 * three /serverinfo requests of a launch from the home screen were one too
 * many (about 0.3 s of a still moon, log of 22 December 2026). */
static SceUInt64 host_status_us = 0;
#define HOST_STATUS_FRESH_US (3 * 1000 * 1000ULL)

/* Reads the status of a PC (one plain and one secure request) and keeps it in
 * `server`. Returns GS_OK when the PC can be used. */
static int host_open(const char *name, char *address, uint16_t port) {
  char key_dir[sizeof(config.key_dir) + 260];
  snprintf(key_dir, sizeof(key_dir), "%s/%s", config.key_dir, name);
  http_set_reuse(config.http_keepalive);
  vitapower_busy_begin();
  int ret = gs_init(&server, address, port, key_dir, config.save_debug_log ? 3 : 0, true);
  vitapower_busy_end();
  if (ret == GS_UNSUPPORTED_VERSION && config.unsupported_version)
    ret = GS_OK;
  host_status_us = ret == GS_OK ? sceKernelGetProcessTimeWide() : 0;
  char address_log[64];
  route_address_for_log(address, address_log, sizeof(address_log));
  if (ret == GS_OK) {
    LOGI("host", "%s at %s:%d: %s %s, GPU %s, %s, game running %d, codecs 0x%x, MAC %s", name, address_log, port,
         server.isNvidiaSoftware ? "GeForce Experience" : "Sunshine",
         server.serverInfo.serverInfoAppVersion ? server.serverInfo.serverInfoAppVersion : "?",
         server.gpuType ? server.gpuType : "?", server.paired ? "paired" : "not paired", server.currentGame,
         (unsigned)server.serverInfo.serverCodecModeSupport, server.mac[0] ? server.mac : "unknown");
  } else {
    LOGW("host", "%s at %s:%d: no usable answer (%d) %s", name, address_log, port, ret, gs_error ? gs_error : "");
  }
  return ret;
}

/* Settings that only take effect when a stream starts (they shape the
 * connection, the decoder, the display or the threads). Remembered when a
 * stream starts: if they differ when a paused stream is resumed, the user is
 * offered to restart it (juanjsebgarcia/vita-moonlight offers a restart too). */
typedef struct {
  int width, height, fps, bitrate, packet_size;
  bool sops, localaudio, rfi, match_refresh, crop;
  int display_mode;
  bool low_latency_audio, decoder_catchup, decode_yuv, thread_pinning;
  int reorder_wait_ms;
  bool test_immediate_flip;   /* the decoder's tuning follows display_mode (config_decoder_tuned) */
} stream_start_settings;

static stream_start_settings started_with;

static void read_start_settings(stream_start_settings *out, int width, int height) {
  memset(out, 0, sizeof(*out));   /* padding too, for memcmp */
  out->width = width;
  out->height = height;
  out->fps = config.stream.fps;
  out->bitrate = config_stream_bitrate(&config);   /* Home or Away */
  out->packet_size = config.stream.packetSize;
  out->sops = config.sops;
  out->localaudio = config.localaudio;
  out->rfi = config.enable_ref_frame_invalidation;
  out->match_refresh = config.match_refresh_rate;
  out->crop = config.center_region_only;
  out->display_mode = config.display_mode;
  out->low_latency_audio = config.low_latency_audio;
  out->decoder_catchup = config.decoder_catchup;
  out->decode_yuv = config.decode_yuv;
  out->thread_pinning = config.thread_pinning;
  out->reorder_wait_ms = config.video_reorder_wait_ms;
  out->test_immediate_flip = config.test_immediate_flip;
}

static bool start_settings_changed(void) {
  stream_start_settings now;
  read_start_settings(&now, config.stream.width, config.stream.height);
  return memcmp(&now, &started_with, sizeof(now)) != 0;
}

static char connected_host_name[128] = "";
/* A game the home screen asked to start (or resume) as soon as the PC's list
 * is read, instead of showing the library first. 0: none. */
static int pending_launch_id = 0;

/* ---------------- the waiting moon during a stream start ---------------- */

/* The moon fills over the stages up to the start of the video, and is full as
 * that one begins. From there the video thread may draw on the screen, so the
 * menus stop drawing: the last stages (video, sound and controls start) are
 * short. Each picture is drawn on this thread, inside LiStartConnection, at
 * most one per MOON_MIN_INTERVAL_US; their total time is logged. */
#define MOON_LAST_STAGE STAGE_VIDEO_STREAM_START
static char moon_title[192];
static SceUInt64 moon_last_us;
static int moon_draws;
static SceUInt64 moon_draw_us;

static const char *stage_caption(int stage) {
  switch (stage) {
    case STAGE_PLATFORM_INIT: return tr("Getting ready...");
    case STAGE_NAME_RESOLUTION: return tr("Finding the PC...");
    case STAGE_AUDIO_STREAM_INIT: return tr("Preparing the sound...");
    case STAGE_RTSP_HANDSHAKE: return tr("Agreeing on the stream with the PC...");
    case STAGE_CONTROL_STREAM_INIT: return tr("Preparing the control link...");
    case STAGE_VIDEO_STREAM_INIT: return tr("Preparing the video...");
    case STAGE_INPUT_STREAM_INIT: return tr("Preparing the controls...");
    case STAGE_CONTROL_STREAM_START: return tr("Starting the control link...");
    case STAGE_VIDEO_STREAM_START: return tr("Starting the video...");
    default: return "";
  }
}

/* First picture, a new moon, before the PC is asked to start the game. */
static void moon_begin(const char *caption) {
  snprintf(moon_title, sizeof(moon_title), tr("Connecting to %s..."), connected_host_name);
  flash_moon(0, moon_title, caption, false);
  moon_last_us = sceKernelGetProcessTimeWide();
  moon_draws = 0;
  moon_draw_us = 0;
}

static void moon_stage(int stage) {
  if (stage < STAGE_PLATFORM_INIT || stage > MOON_LAST_STAGE)
    return;
  int phase = moon_phase(stage - STAGE_PLATFORM_INIT, MOON_LAST_STAGE - STAGE_PLATFORM_INIT);
  SceUInt64 now = sceKernelGetProcessTimeWide();
  if (!moon_should_draw(moon_last_us, now, phase))
    return;
  flash_moon(phase, moon_title, stage_caption(stage), false);
  // The full moon is the last picture before the video thread may draw: the
  // picture is freed now, while nothing else draws, not during the game.
  if (stage == MOON_LAST_STAGE)
    flash_moon_release();
  moon_last_us = sceKernelGetProcessTimeWide();
  moon_draws++;
  moon_draw_us += moon_last_us - now;
}

#ifdef UI_PREVIEW
void ui_connect_preview_host(const char *name) {
  snprintf(connected_host_name, sizeof(connected_host_name), "%.127s", name);
}

/* The preview draws the moon of a stage as a stream start would. */
void ui_connect_preview_moon(const char *host, int stage) {
  snprintf(connected_host_name, sizeof(connected_host_name), "%s", host);
  if (stage == 0) {
    moon_begin(tr("Starting stream..."));
    return;
  }
  snprintf(moon_title, sizeof(moon_title), tr("Connecting to %s..."), connected_host_name);
  moon_last_us = 0;
  moon_stage(stage);
}
#endif

/* Starts the stream of appId (launch, or resume when the PC already runs it).
 * Returns 0 when the stream runs; on failure, explains it on screen when
 * report_errors is set (a reconnection retries quietly instead). */
static int start_stream(int appId, bool report_errors) {
  const SceUInt64 began = sceKernelGetProcessTimeWide();
  // The statistics file of this stream ends with the log from here (log.h).
  log_session_mark();
  // The menu page being timed ends here (its line is logged): until 1.7.0-
  // beta.1 the home page went on counting through the stream, and the line
  // written when it came back held the whole stream as one frame.
  gui_perf_page(NULL);
  // The Away connection has its own bitrate: the stream starts from a copy of
  // the settings that carries it (gs_start_app and LiStartConnection both read
  // the copy; gs_start_app also writes the input key in it for the other).
  STREAM_CONFIGURATION stream = config.stream;
  stream.bitrate = config_stream_bitrate(&config);
  bool auto_bitrate = config.away ? config.away_auto_bitrate : config.auto_bitrate;
  LOGI("stream", "%s app %d: %dx%d at %d fps, %d kbps%s, packets %d bytes, %s connection, %s, adapt the PC screen %d, "
       "sound on the PC %d",
       server.currentGame == appId ? "resuming" : "launching", appId, stream.width, stream.height,
       stream.fps, stream.bitrate, auto_bitrate ? " (auto)" : "", stream.packetSize, config.away ? "Away" : "Home",
       stream.streamingRemotely == STREAM_CFG_REMOTE ? "optimised for the Internet" : "not optimised for the Internet",
       config.sops, config.localaudio);
  LOGI("stream", "display mode %d, low-latency sound %d, decoder catch-up %d, fast colour %d, reorder wait %d ms, "
       "cores %d, controls in step %d, clocks %d, reference frame invalidation %d, controller type %d, touch mode %d",
       config.display_mode, config.low_latency_audio, config.decoder_catchup, config.decode_yuv,
       config.video_reorder_wait_ms, config.thread_pinning, config.input_sync, config.boost_clocks,
       config.enable_ref_frame_invalidation, config.controller_type, config.touchscreen_mode);
  log_system_state("before the stream");
  // Clocks up from the launch request to the end of the stream setup (RTSP).
  vitapower_busy_begin();
  int ret = gs_start_app(&server, &stream, appId, config.sops, config.localaudio, 1);
  if (ret < 0) {
    vitapower_busy_end();
    LOGE("stream", "the PC refused to start the app: %d %s", ret, gs_error ? gs_error : "");
    if (!report_errors)
      return ret;
    if (ret == GS_NOT_SUPPORTED_4K)
      display_error(tr("The PC cannot stream in 4K."));
    else if (ret == GS_NOT_SUPPORTED_MODE)
      display_error(tr("The PC cannot stream at %d x %d, %d fps.\nChoose another resolution in Settings."),
                    config.stream.width, config.stream.height, config.stream.fps);
    else
      display_error(tr("The PC could not start the game (error %d).\n%s"), ret, gs_error ? gs_error : "");

    return ret;
  }
  LOGI("stream", "the PC started the app in %u ms", (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000));

  enum platform system = VITA;
  int drFlags = 0;

  if (config.fullscreen)
    drFlags |= DISPLAY_FULLSCREEN;

  DECODER_RENDERER_CALLBACKS *video_callback = platform_get_video(system);
  if (config.enable_ref_frame_invalidation) {
    video_callback->capabilities |= CAPABILITY_REFERENCE_FRAME_INVALIDATION_AVC;
  } else {
    video_callback->capabilities &= ~CAPABILITY_REFERENCE_FRAME_INVALIDATION_AVC;
  }

  // The stream configuration may be adjusted by LiStartConnection: keep the
  // resolution the user asked for and restore it afterwards.
  int orig_width = config.stream.width;
  int orig_height = config.stream.height;

  // Tell the host the Vita's exact refresh rate (e.g. 59.94 instead of 60) so it
  // captures and encodes at the cadence of the screen. Sunshine only accepts it
  // within 1 % of the requested fps, so it is scaled for 30 fps (half rate) and
  // left at 0 (= not sent) for rates that are not a divisor of the screen rate.
  config.stream.clientRefreshRateX100 = 0;
  if (config.match_refresh_rate && config.stream.fps > 0) {
    float screen_hz = 0.0f;
    if (sceDisplayGetRefreshRate(&screen_hz) == 0 && screen_hz > 1.0f) {
      int divisor = (int)(screen_hz / config.stream.fps + 0.5f);
      if (divisor >= 1) {
        float target = screen_hz / divisor;
        float ratio = target / config.stream.fps;
        if (ratio > 0.99f && ratio < 1.01f)
          config.stream.clientRefreshRateX100 = (int)(target * 100.0f + 0.5f);
      }
    }
    LOGI("stream", "Vita screen %.4f Hz: rate sent to the PC %d (x100, 0 = not sent)", screen_hz,
         config.stream.clientRefreshRateX100);
  }

  wake_pc_stop();   // the PC answers: no more wake-up signals next to the stream
  stream_stats_set_app(appId);
  read_start_settings(&started_with, orig_width, orig_height);
  // Wait for late video packets before giving a frame up (juanjsebgarcia's
  // reorder window, third_party/patches/moonlight-common-c).
  LiSetVideoReorderWaitUs((uint32_t)(config.video_reorder_wait_ms > 0 ? config.video_reorder_wait_ms : 0) * 1000);
  // A reconnection draws its own screen between tries: the moon of the stages
  // is for a start asked by the user.
  if (report_errors)
    connection_set_stage_hook(moon_stage);
  // The decoder probe of the start-up (ui_settings.c) uses the decoder too.
  ui_settings_probe_wait();
  // 10 ms sound packets: moonlight-common-c asks the PC for them when the
  // renderer declares a slow Opus decoder, for 5 ms ones otherwise
  // (SdpGenerator.c). 5 ms packets were offered as a test in 1.6.0-beta.3 and
  // failed (the sound queue of about 30 packets then holds 150 ms instead of
  // 300 and overflows at the first Wi-Fi freeze). Decoding stays on its
  // AudioDec thread either way (no CAPABILITY_DIRECT_SUBMIT).
  AUDIO_RENDERER_CALLBACKS *audio_callback = platform_get_audio(system);
  if (audio_callback != NULL)
    audio_callback->capabilities |= CAPABILITY_SLOW_OPUS_DECODER;
  ret = LiStartConnection(&server.serverInfo, &stream, &connection_callbacks,
                          video_callback, audio_callback,
                          NULL, drFlags, NULL, 0);
  connection_set_stage_hook(NULL);
  if (ret != 0)
    flash_moon_release();   // failed before the video: no other thread draws
  vitapower_busy_end();
  if (report_errors)
    LOGI("stream", "waiting moon: %d pictures drawn in %u ms", moon_draws, (unsigned)(moon_draw_us / 1000));

  // Restore the requested resolution
  config.stream.width = orig_width;
  config.stream.height = orig_height;

  if (ret == 0) {
    server.currentGame = appId;
    LOGI("stream", "started in %u ms", (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000));
    return 0;
  }
  LOGE("stream", "could not start: step %s, error %d", LiGetStageName(connection_stage), ret);
  if (report_errors)
    display_error(tr("The stream could not start.\nFailed step: %s (error %d)"),
                  LiGetStageName(connection_stage), ret);
  return ret < 0 ? ret : -1;
}

void ui_connect_stream(int appId) {
  start_stream(appId, true);
}

enum {
  CONNECT_PAIR = 13,
  CONNECT_DISCONNECT,
  CONNECT_QUITAPP
};

#define QUIT_RELOAD 2

static bool wifi_connected(void) {
  int state = 0;
  return sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED;
}

typedef enum { RECONNECTED, RECONNECT_CANCELLED, RECONNECT_FAILED, RECONNECT_GAME_CLOSED } reconnect_result;

/* A stream was lost while it ran (Wi-Fi drop, sleep): waits for the Wi-Fi and
 * starts the stream of the same game again. The game kept running on the PC,
 * which resumes it. Tries every RECONNECT_RETRY_MS for RECONNECT_GIVE_UP_MS,
 * until the user cancels. */
static reconnect_result reconnect_stream(int id) {
  LOGW("reconn", "stream lost (%s, code %d): reconnecting", connection_error_name(connection_last_error()),
       connection_last_error());
  const SceUInt64 start = sceKernelGetProcessTimeWide();
  // The first try waits a moment: the PC has to notice that the old stream is gone.
  SceUInt64 next_try = start + 1000 * 1000ULL;
  int attempt = 0;
  char message[256];
  read_buttons();   // a button held from the game does not count as a press
  bool wifi_logged = true;

  while (sceKernelGetProcessTimeWide() - start < RECONNECT_GIVE_UP_MS * 1000ULL) {
    bool wifi = wifi_connected();
    if (wifi != wifi_logged) {
      LOGI("reconn", "Wi-Fi %s", wifi ? "back" : "not connected");
      wifi_logged = wifi;
    }
    if (wifi && attempt > 0)
      snprintf(message, sizeof(message), tr("Reconnecting to %s (try %d)..."), connected_host_name, attempt);
    else if (wifi)
      snprintf(message, sizeof(message), tr("Reconnecting to %s..."), connected_host_name);
    else
      snprintf(message, sizeof(message), "%s", tr("Waiting for the Wi-Fi..."));
    // The moon fills as the minute of tries goes by.
    unsigned elapsed_ms = (unsigned)((sceKernelGetProcessTimeWide() - start) / 1000);
    flash_moon(moon_phase(elapsed_ms, RECONNECT_GIVE_UP_MS), tr("Connection lost"), message, true);

    int buttons = read_buttons();
    if ((buttons & config.btn_cancel) && !(buttons & SCE_CTRL_HOLD)) {
      LOGI("reconn", "cancelled after %d tries", attempt);
      return RECONNECT_CANCELLED;
    }

    if (wifi && sceKernelGetProcessTimeWide() >= next_try) {
      attempt++;
      LOGI("reconn", "try %d, %u ms after the loss", attempt,
           (unsigned)((sceKernelGetProcessTimeWide() - start) / 1000));
      if (connection_get_status() == LI_DISCONNECTED)
        connection_reset();
      connection_paired();
      // A try that works goes straight into the game: the moon picture is freed
      // before it (and loaded again for the next frame if the try fails).
      flash_moon_release();
      if (start_stream(id, false) == 0) {
        LOGI("reconn", "reconnected after %d tries, %u ms after the loss", attempt,
             (unsigned)((sceKernelGetProcessTimeWide() - start) / 1000));
        return RECONNECTED;
      }
      // Closed on the PC meanwhile? Resuming can never work then, and starting
      // it again is not what was lost.
      if (gs_update_status(&server) == GS_OK && server.currentGame == 0) {
        LOGW("reconn", "the game is no longer running on the PC: no more tries");
        return RECONNECT_GAME_CLOSED;
      }
      next_try = sceKernelGetProcessTimeWide() + RECONNECT_RETRY_MS * 1000ULL;
    }
    sceKernelDelayThread(100 * 1000);
  }
  LOGW("reconn", "gave up after %d tries", attempt);
  return RECONNECT_FAILED;
}

static int ui_quit_app(void);

/* Ends the paused stream and starts a new one of the same game, which keeps
 * running on the PC meanwhile. */
static void restart_stream(int id) {
  moon_begin(tr("Restarting the stream..."));
  connection_terminate();
  // The PC has to notice that the old stream is gone.
  sceKernelDelayThread(1000 * 1000);
  connection_reset();
  connection_paired();
  ui_connect_stream(id);
}

/* Start (or resume) an app and wait for the stream to end. Returns QUIT_RELOAD
 * to show the library/menu again, 1 if the connection was lost. */
static int ui_launch_app(int id) {
  int status = connection_get_status();
  // Opening a PC leaves the session READY; it becomes PAIRED once the PC is
  // known to accept this Vita. Only the classic menu (triangle) did that, so
  // Play in the library did nothing at all (Lune beta.1 to VitaMoon beta.7).
  if (status == LI_READY && server.paired) {
    connection_paired();
    status = connection_get_status();
  }
  bool restart = status == LI_MINIMIZED && server.currentGame == id && start_settings_changed() &&
                 display_confirm(tr("Some settings you changed only apply to a new stream.\nRestart the stream now? The game keeps running on the PC."));
  vitapower_config(config);
  vitainput_config(config);
  // Header of the in-game quick menu: this PC and this game.
  const char *game = "";
  for (PAPP_LIST app = server_applist; app; app = app->next) {
    if (app->id == id) {
      game = app->name;
      break;
    }
  }
  quickmenu_set_context(connected_host_name, game);
  // The stream draws from its own thread: no menu frame may be left open.
  ui_end();

  if (status == LI_MINIMIZED && server.currentGame == id && restart) {
    // Settings that apply to a new stream changed during the pause: end this
    // stream (the game keeps running on the PC) and start a new one.
    LOGI("stream", "restarting the stream to apply new settings");
    restart_stream(id);
  } else if (status == LI_MINIMIZED && server.currentGame == id) {
    // paused stream of this game: let the button be released, then carry on
    sceKernelDelayThread(500 * 1000);
    connection_resume();
  } else if (status == LI_MINIMIZED) {
    // A paused stream of another game (the PC no longer reports it running):
    // end it before a new one, moonlight-common-c runs one stream at a time.
    moon_begin(tr("Starting stream..."));
    LOGI("stream", "ending the paused stream of app %d before app %d", server.currentGame, id);
    connection_terminate();
    connection_reset();
    connection_paired();
    ui_connect_stream(id);
  } else if (status == LI_PAIRED) {
    moon_begin(tr("Starting stream..."));
    ui_connect_stream(id);
  } else if (status != LI_DISCONNECTED) {
    // Never silent: a press that starts nothing is logged and explained (a
    // session that ended is handled below, as before).
    LOGE("stream", "cannot start app %d: session state %d, paired %d", id, status, server.paired);
    display_error(tr("The stream could not start: the session with the PC is not ready.\nGo back and open the PC again."));
    return QUIT_RELOAD;
  }

  // The stream runs on its own threads: wait here until it is paused or ends.
  // A stream lost while it ran (Wi-Fi drop, sleep) is started again.
  int quick_losses = 0;
  for (;;) {
    const SceUInt64 began = sceKernelGetProcessTimeWide();
    while (connection_is_connected()) {
      sceKernelDelayThread(100 * 1000);
    }
    // Asked from the quick menu: the same game again, on a new connection.
    if (quickmenu_take_restart_request() && connection_get_status() == LI_MINIMIZED) {
      restart_stream(id);
      continue;
    }
    if (connection_get_status() != LI_DISCONNECTED || !connection_was_lost() || !config.auto_reconnect)
      break;
    unsigned ran_ms = (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000);
    if (!reconnect_should_retry(&quick_losses, ran_ms)) {
      LOGW("reconn", "stream lost %d times soon after starting: no more reconnection", quick_losses);
      display_error(tr("The connection keeps dropping.\nThe game should still be running on the PC: connect again to resume it."));
      break;
    }
    reconnect_result r = reconnect_stream(id);
    if (r == RECONNECTED)
      continue;
    connection_close_idle();   // a failed try leaves the session paired: end it
    if (r == RECONNECT_FAILED)
      display_error(tr("Could not reconnect.\nThe game should still be running on the PC: connect again to resume it."));
    else if (r == RECONNECT_GAME_CLOSED)
      display_error(tr("The game is no longer running on the PC."));
    break;
  }

  // Asked from the in-game quick menu: keep the statistics setting, quit the game.
  if (quickmenu_take_config_changed())
    config_save(config_path, &config);
  bool quit = quickmenu_take_quit_request();
  if (quit && connection_get_status() == LI_MINIMIZED)
    return ui_quit_app();

  if (connection_get_status() == LI_DISCONNECTED) {
    flash_message(tr("Disconnecting..."));
    connection_terminate();
    sceKernelDelayThread(1000 * 1000);
    return 1;
  }
  return QUIT_RELOAD;
}

/* Quit the app running on the host. */
static int ui_quit_app(void) {
  flash_message(tr("Quitting game..."));
  // A paused stream is ended here first. Otherwise quitting the game ends it
  // on the PC, moonlight-common-c reports that from its own thread while this
  // one carries on, and the Vita falls back to the home screen.
  int status = connection_get_status();
  if (status == LI_MINIMIZED || status == LI_CONNECTED) {
    connection_terminate();
    connection_reset();
    connection_paired();
  }
  vitapower_busy_begin();
  int ret = gs_quit_app(&server);
  vitapower_busy_end();
  log_write(ret == GS_OK ? LOG_INFO : LOG_ERROR, "host", "quit the game: %s (%d) %s",
            ret == GS_OK ? "done" : "failed", ret, ret == GS_OK || !gs_error ? "" : gs_error);
  if (ret == GS_OK) {
    connection_paired();
    server.currentGame = 0;
    return QUIT_RELOAD;
  }
  display_error(tr("Could not quit the game (error %d).\n%s"), ret, gs_error ? gs_error : "");
  return 0;
}

/* The cancel button, read while gs_pair() waits for the PC (curl asks at least
 * once a second). A press counts, not a button still held from before the wait. */
static bool pair_cancel_armed;

static bool pair_cancel_pressed(void) {
  SceCtrlData pad;
  if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0)
    return false;
  bool down = (pad.buttons & config.btn_cancel) != 0;
  if (!down) {
    pair_cancel_armed = true;
    return false;
  }
  return pair_cancel_armed;
}

/* Shows a four-digit code and waits until it has been typed on the PC (Sunshine
 * holds the request until then, 5 minutes at most) or the user cancels.
 * Sunshine's web page listens on the port after the one Moonlight connects to
 * (47990 by default). */
static int pair_with_code(const char *host_name) {
  char pin[5] = {0};
  for (int i = 0; i < 4; i++)
    pin[i] = (char)('0' + (unsigned)rand() % 10u);
  char url[320];
  snprintf(url, sizeof(url), "https://%s:%d", server.serverInfo.address, server.httpPort + 1);
  flash_pairing_code(host_name, pin, url);
  LOGI("pair", "%s: waiting for the code to be typed on the PC", host_name);
  vitapower_busy_begin();
  pair_cancel_armed = false;
  pair_cancel_pressed();   // arms it unless the button is still held
  int ret = gs_pair(&server, pin, pair_cancel_pressed);
  vitapower_busy_end();
  if (ret == GS_CANCELLED) {
    LOGI("pair", "%s: cancelled on the Vita", host_name);
    read_buttons();   // the cancel press is not seen again by the menu ("back")
    return ret;
  }
  log_write(ret == GS_OK ? LOG_INFO : LOG_ERROR, "pair", "%s: %s (%d, PC status %d) %s", host_name,
            ret == GS_OK ? "paired" : "failed", ret, gs_status_code, ret == GS_OK || !gs_error ? "" : gs_error);
  if (ret == GS_OK)
    return ret;
  // Sunshine's refusals with their own explanation (nvhttp.cpp, 2026.914).
  if (gs_status_code == 409)
    display_error(tr("A pairing request from this Vita is still waiting on the PC.\nCancel it on Sunshine's PIN page, or wait 5 minutes, then try again."));
  else if (gs_status_code == 408)
    display_error(tr("The code was not typed on the PC within 5 minutes.\nTry again."));
  else
    display_error(tr("Pairing failed (error %d).\n%s\nCheck the code typed on the PC, then try again."),
                  ret, gs_error ? gs_error : "");
  return ret;
}

/* After a successful pairing: remember it, with the PC's MAC for Wake-on-LAN. */
static void remember_pairing(device_info_t *dev) {
  dev->paired = true;
  char mac[18] = {0};
  if (gs_get_server_mac(&server, mac, sizeof(mac)) == GS_OK && mac[0]) {
    snprintf(dev->mac, sizeof(dev->mac), "%s", mac);
    LOGI("pair", "MAC saved for %s: %s", dev->name, dev->mac);
  } else {
    LOGI("pair", "the PC did not report a MAC (no Wake-on-LAN)");
  }
  save_device_info(dev);
}

int ui_connect_loop(int id, void *context, const input_data *input) {
  int status = connection_get_status();

  if (status == LI_DISCONNECTED) {
      goto disconnect;
  }

  menu_entry *menu = context;
  for (int i = pos[0]; i < pos[1]; i += 1) {
    menu[i].disabled = (server.currentGame != 0);
  }

  if ((input->buttons & config.btn_confirm) == 0 || input->buttons & SCE_CTRL_HOLD) {
    return 0;
  }

  switch (id) {
    case CONNECT_PAIR: {
      // The PC no longer knows this Vita (pairing removed on its side): pair again
      if (pair_with_code(connected_host_name) != GS_OK)
        return 0;
      connection_paired();
      device_info_t *dev = find_device(connected_host_name);
      if (dev)
        remember_pairing(dev);
      display_notice(1500, tr("%s is paired with this Vita."), connected_host_name);
      return QUIT_RELOAD;
    }

    case CONNECT_DISCONNECT:
      goto disconnect;

    case CONNECT_QUITAPP:
      return ui_quit_app();

    // application launcher / resume
    default:
      return ui_launch_app(id);
  }

disconnect:
  flash_message(tr("Disconnecting..."));
  connection_terminate();
  sceKernelDelayThread(1000 * 1000);
  return 1;
}

int ui_connected_menu() {
  int ret;
  int app_count = 0;
  if (server.paired) {
    vitapower_busy_begin();
    // What runs on the PC may have changed since the PC was opened (a game
    // closed there, a launch refused): the library and its Play / Resume
    // follow the PC, not what the Vita last believed. Not when host_open()
    // has just read it.
    SceUInt64 status_age_us = host_status_us ? sceKernelGetProcessTimeWide() - host_status_us : 0;
    host_status_us = 0;
    if (status_age_us != 0 && status_age_us < HOST_STATUS_FRESH_US)
      LOGD("host", "status read %u ms ago: not asked again", (unsigned)(status_age_us / 1000));
    else if (gs_update_status(&server) != GS_OK)
      LOGW("host", "status not read again: %s", gs_error ? gs_error : "");
    // A game started from the home screen: the moon says what it waits for.
    if (pending_launch_id != 0) {
      char title[192];
      snprintf(title, sizeof(title), tr("Connecting to %s..."), connected_host_name);
      flash_moon(0, title, tr("Reading the games of the PC..."), false);
    }
    // The list read last time goes: one more copy of every title was kept per
    // visit (the screens copy what they keep from it).
    xml_free_applist(server_applist);
    server_applist = NULL;
    ret = gs_applist(&server, &server_applist);
    vitapower_busy_end();
    if (ret != GS_OK) {
      LOGE("host", "game list: error %d %s", ret, gs_error ? gs_error : "");
      display_error(tr("Could not get the list of games (error %d).\n%s"), ret, gs_error ? gs_error : "");
      return 0;
    }

    if (server_applist != NULL) {
      // Download missing covers in the background for the new library screen.
      boxart_prefetch(&server, server_applist);
      sort_app_list(server_applist);
      PAPP_LIST list = server_applist;
      while (list) {
        list = list->next;
        app_count += 1;
      }
    }
  }

  // Asked from the home screen: start that game straight away. A game no
  // longer on the PC's list, or a switch the user declines, shows the library.
  if (pending_launch_id != 0) {
    int id = pending_launch_id;
    pending_launch_id = 0;
    if (server.paired && server_applist != NULL) {
      char name[256];
      if (!app_name_of(id, name, sizeof(name))) {
        LOGW("host", "app %d from the home screen is no longer on the PC's list", id);
      } else if (server.currentGame == 0 || server.currentGame == id) {
        LOGI("host", "app %d started from the home screen", id);
        return ui_launch_app(id);
      } else {
        char running[256], question[600];
        if (!app_name_of(server.currentGame, running, sizeof(running)))
          snprintf(running, sizeof(running), "%s", "?");
        snprintf(question, sizeof(question), tr("%s is running on the PC.\nQuit it and start %s?"), running, name);
        if (display_confirm(question)) {
          LOGI("host", "switching from app %d to app %d (home screen)", server.currentGame, id);
          if (ui_quit_app() == QUIT_RELOAD && connection_get_status() == LI_PAIRED)
            return ui_launch_app(id);
          return QUIT_RELOAD;
        }
      }
    }
  }

  // New library screen first; the classic menu stays reachable with triangle
  // (pairing, disconnect, plain list of apps).
  static bool show_classic = false;
  if (server.paired && server_applist != NULL && !show_classic) {
    int app_id = 0;
    switch (ui_library(&server, server_applist, connected_host_name, &app_id)) {
      case LIBRARY_LAUNCH:
        return ui_launch_app(app_id);
      case LIBRARY_QUIT_APP:
        ui_quit_app();
        return QUIT_RELOAD;
      case LIBRARY_SWITCH:
        LOGI("host", "switching from app %d to app %d", server.currentGame, app_id);
        if (ui_quit_app() == QUIT_RELOAD && connection_get_status() == LI_PAIRED)
          return ui_launch_app(app_id);
        return QUIT_RELOAD;
      case LIBRARY_SETTINGS:
        ui_settings_menu();
        return QUIT_RELOAD;
      case LIBRARY_OPTIONS:
        show_classic = true;
        break;
      case LIBRARY_BACK:
      default:
        return 1;
    }
  }
  bool from_library = show_classic;
  show_classic = false;

  // Eleven rows at most besides the games. On the heap: a row is about 1 KB, and
  // a PC with some two hundred games overflowed the stack here.
  menu_entry *menu = calloc(app_count + 16, sizeof(*menu));
  if (menu == NULL) {
    display_error(tr("Not enough memory for the list of games."));
    return 0;
  }

  int idx = 0;

#define MENU_CATEGORY(NAME) \
  do { \
    menu[idx] = (menu_entry) { .name = (NAME), .disabled = true, .separator = true }; \
    idx++; \
  } while (0)
#define MENU_ENTRY(ID, NAME) \
  do { \
    menu[idx] = (menu_entry) { .name = (NAME), .id = (ID) }; \
    idx++; \
  } while(0)
#define MENU_MESSAGE(MESSAGE, COLOR) \
  do { \
    menu[idx] = (menu_entry) { .name = (MESSAGE), .disabled = true, .color = (COLOR) }; \
    idx++; \
  } while(0)

  // One line about the PC, under the page title (its name)
  char server_info[256];
  unsigned short port = server.httpPort ? server.httpPort : server.httpsPort;
  snprintf(server_info, sizeof(server_info), "%s : %d", server.serverInfo.address, port);
  MENU_MESSAGE(server_info, 0xffffffff);
  snprintf(menu[idx - 1].subname, sizeof(menu[idx - 1].subname), "%s", server.gpuType ? server.gpuType : "");

  // Filled even when a branch below returns early, so the loop never reads stale positions
  pos[0] = pos[1] = 0;
  char current_status[256];

  if (!server.paired) {
    // pairing
    MENU_CATEGORY(tr("Not paired"));
    MENU_ENTRY(CONNECT_PAIR, tr("Pair"));

    MENU_ENTRY(CONNECT_DISCONNECT, tr("Disconnect"));
  } else {
    // current stream
    if (server.currentGame != 0) {
      char current_appname[200];
      if (!app_name_of(server.currentGame, current_appname, sizeof(current_appname)))
        snprintf(current_appname, sizeof(current_appname), "%s", tr("unknown"));
      snprintf(current_status, sizeof(current_status), tr("Streaming %s"), current_appname);

      MENU_CATEGORY(current_status);
      MENU_ENTRY(server.currentGame, tr("Resume"));
      MENU_ENTRY(CONNECT_QUITAPP, tr("Quit"));
    }

    // pairing
    MENU_CATEGORY(tr("Paired"));
    connection_paired();

    MENU_ENTRY(CONNECT_DISCONNECT, tr("Disconnect"));

    // app list
    if (server_applist != NULL) {
      MENU_CATEGORY(tr("Applications"));

      pos[0] = idx;

      PAPP_LIST list = server_applist;
      while (list) {
        MENU_ENTRY(list->id, list->name);
        list = list->next;
      }

      pos[1] = idx;
    }
  }

  gui_set_next_title(connected_host_name[0] ? connected_host_name : tr("Computer"));
  PREVIEW_SCREEN("menu");
  int menu_ret = display_menu(menu, idx, NULL, &ui_connect_loop, NULL, NULL, menu);
  free(menu);
  // Back from the classic menu opened from the library: return to the library.
  if (from_library && menu_ret == 1 && connection_get_status() != LI_DISCONNECTED)
    return QUIT_RELOAD;
  return menu_ret;
}

/* Runs the connected screens (library, classic menu) until the user leaves.
 * A session without a running or paused stream is then forgotten, so the home
 * screen lists the PCs again instead of only offering to resume. */
static void connected_screens(void) {
  while (ui_connected_menu() == QUIT_RELOAD);
  connection_close_idle();
}

/* Adds a PC (found by the search or typed by hand) and pairs with it.
 * Returns the saved entry, or NULL. */
device_info_t* ui_connect_and_pairing(device_info_t *info) {
  if (!info->port)
    info->port = 47989;
  char title[192];
  snprintf(title, sizeof(title), tr("Connecting to %s..."), info->internal);
  flash_moon(0, title, NULL, false);
  vita_debug_log("[CONNECT] adding name=%s, ip=%s, port=%d", info->name, info->internal, info->port);

  int ret = host_open(info->name, info->internal, info->port);
  host_status_us = 0;   /* pairing changes the status: the next visit reads it */
  if (ret != GS_OK) {
    report_host_error(ret, info->internal);
    return NULL;
  }

  // Save the PC now (its folder also holds the pairing keys), then work on the
  // saved entry: `info` may be a temporary of the caller.
  device_info_t *saved = append_device(info);
  if (saved == NULL) {
    if (!update_device(info)) {
      display_error(tr("Could not save this PC."));
      return NULL;
    }
    saved = find_device(info->name);
    if (saved == NULL)
      return NULL;
  }
  info = saved;
  server.serverInfo.address = info->internal;
  save_device_info(info);

  if (!server.paired && pair_with_code(info->name) != GS_OK)
    return NULL;

  remember_pairing(info);
  // Its Internet address comes from the scan, back on the menus: the box's
  // public address (STUN) once the PC answers at home
  // (ui_hosts_refresh_internet_address).
  display_notice(1500, tr("%s is paired with this Vita."), info->name);
  return info;
}

void ui_connect_resume() {
  connected_screens();
}

int ui_connect_resume_paused(void) {
  if (connection_get_status() != LI_MINIMIZED)
    return 0;
  return ui_launch_app(server.currentGame);
}

void ui_connect_manual() {
  device_info_t info = {0};
  if (ime_dialog_string(info.internal, tr("Address of the PC (for example 192.168.1.20)"), "") != 0 || !info.internal[0]) {
    return;
  }
  // Suggest a name that is not taken: an existing name means "same PC, new address"
  char suggestion[32] = "PC";
  for (int n = 2; find_device(suggestion) && n < 100; n++)
    snprintf(suggestion, sizeof(suggestion), "PC %d", n);
  if (ime_dialog_string(info.name, tr("Name for this PC"), suggestion) != 0) {
    return;
  }
  // The name is also a folder name: fall back on the suggestion
  if (!device_name_valid(info.name))
    snprintf(info.name, sizeof(info.name), "%s", suggestion);
  info.port = 47989;
  ui_connect_and_pairing(&info);
}

/* An IP to reach a PC at for the connection in use: its home address, or
 * its Internet address with a name looked up (kept here, the session reads it
 * for as long as it lasts: server.serverInfo.address). NULL, said on screen,
 * when there is none. */
static char *connection_address(device_info_t *info) {
  static char resolved[64];
  if (!config.away)
    return info->internal;
  if (!route_internet_address_usable(info->external)) {
    display_error(tr("The Internet address of %s is not known yet.\nConnect to it once at home, or type it in its options."),
                  info->name);
    return NULL;
  }
  if (route_is_ipv4(info->external))
    return info->external;
  if (!net_resolve_ipv4(info->external, resolved, sizeof(resolved))) {
    display_error(tr("The name %s could not be found on the Internet.\nCheck it in the options of %s."), info->external,
                  info->name);
    return NULL;
  }
  return resolved;
}

void ui_connect_paired_device(device_info_t *info) {
  // A stream is running or paused: go back to it
  if (connection_is_ready()) {
    connected_screens();
    return;
  }
  if (!info->paired) {
    display_error(tr("%s is not paired with this Vita.\nAdd it again from the home screen."), info->name);
    return;
  }

  char title[192];
  snprintf(title, sizeof(title), tr("Connecting to %s..."), info->name);
  flash_moon(0, title, NULL, false);

  // One address, the one of the connection in use (route.h): the home address
  // at home, the Internet address away. One status request; the PC that
  // answers is used as it is.
  char *addr = connection_address(info);
  if (addr == NULL)
    return;
  char addr_log[64];
  LOGI("host", "%s: %s connection, at %s", info->name, config.away ? "Away" : "Home",
       route_address_for_log(addr, addr_log, sizeof(addr_log)));
  int ret = host_open(info->name, addr, info->port);
  if (ret != GS_OK) {
    bool silent = ret != GS_OUT_OF_MEMORY && ret != GS_INVALID && ret != GS_UNSUPPORTED_VERSION && ret != GS_ERROR;
    if (silent && config.away) {
      display_error(tr("No answer from %s over the Internet (%s).\nIs the PC on, with Sunshine running and its ports open on the box?"),
                    info->name, addr);
    } else if (silent && route_internet_address_usable(info->external)) {
      // Not at home, maybe: offer the Internet address (once: Away does not offer it again)
      char msg[512];
      snprintf(msg, sizeof(msg), tr("No answer from %s.\nIs the PC on, with Sunshine running?\n\nAway from home?\nSwitch the connection to Away?"),
               info->name);
      if (display_confirm(msg)) {
        config.away = true;
        ui_settings_save_config();
        LOGI("host", "connection switched to Away after no answer at home");
        ui_connect_paired_device(info);
      }
    } else {
      // no Internet address to offer, or the PC answered wrongly: said as before
      report_host_error(ret, info->name);
    }
    return;
  }

  snprintf(connected_host_name, sizeof(connected_host_name), "%.127s", info->name);
  connection_reset();
  connected_screens();
}

bool ui_connect_connected() {
  return connection_is_ready();
}

void ui_connect_paired_device_launch(device_info_t *info, int app_id) {
  pending_launch_id = app_id;
  ui_connect_paired_device(info);
  pending_launch_id = 0;
}

void ui_connect_resume_launch(void) {
  pending_launch_id = server.currentGame;
  connected_screens();
  pending_launch_id = 0;
}

int ui_connect_current_game_id(void) {
  return connection_is_ready() ? server.currentGame : 0;
}

const char *ui_connect_current_game_name(void) {
  static char name[256];
  name[0] = 0;
  if (connection_is_ready() && server.currentGame && !app_name_of(server.currentGame, name, sizeof(name)))
    name[0] = 0;
  return name;
}

void ui_connect_address(char *addr) {
  strcpy(addr, server.serverInfo.address);
}

/* Name of the PC of the current session (its address if the name is unknown). */
const char *ui_connect_host_label(void) {
  return connected_host_name[0] ? connected_host_name : server.serverInfo.address;
}
