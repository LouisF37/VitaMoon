/*
 * UI preview: renders the real menu code (src/gui) to PNG files on a PC.
 *
 *   preview <scenario> <language: en|fr|es> <output folder>
 *
 * A scenario presses buttons and takes snapshots through the script helpers
 * of preview_sys.c, then calls the real screen function, which runs until the
 * script ends. Everything outside src/gui is replaced by the stand-ins below.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include <psp2/ctrl.h>
#include <Limelight.h>

#include "preview.h"
#include "config.h"
#include "device.h"
#include "check_host.h"
#include "route.h"
#include "connection.h"
#include "quickmenu.h"
#include "netwarn.h"
#include "client.h"
#include "errors.h"
#include "i18n.h"
#include "platform.h"
#include "gui/guilib.h"
#include "gui/theme.h"
#include "gui/kit.h"
#include "gui/shell.h"
#include "gui/games.h"
#include "gui/pcs.h"
#include "gui/play.h"
#include "gui/add_pc.h"
#include "gui/settings.h"
#include "gui/say.h"
#include "report.h"
#include "gui/moon.h"
#include "gui/splash.h"
#include "gui/boxart.h"
#include "gui/cover_shape.h"
#include "conn_test.h"
#include "update.h"
#include "sessions.h"
#include "udp_sniffer_vita.h"
#include "video/stream_stats.h"
#include "video/picture_clock.h"
#include "gui/gamesay.h"
#include "http.h"
#include "input/vita.h"
#include <sys/stat.h>

/* ---------------- stand-ins for the rest of the app ---------------- */

static device_info_t fake_devices[4];
device_infos_t known_devices = {4, 0, fake_devices};
struct host_status g_host_status[MAX_HOSTS];
volatile int g_host_scan_thread_status = 0;
volatile int g_host_status_changed = 0;
const char *gs_error = "";
int gs_status_code = 0;

void vita_debug_log(const char *fmt, ...) {}
void start_host_scan_thread(void) { g_host_scan_thread_status = 1; }
void stop_host_scan_thread(void) { g_host_scan_thread_status = 0; }
/* What src/connection.c (real here) drives when a stream starts, pauses or ends. */
motion_data_state motion_state;
void vitainput_start(void) {}
void vitainput_stop(void) {}
void vitavideo_start(void) {}
void vitavideo_stop(void) {}
void vitaaudio_start(void) {}
void vitaaudio_stop(void) {}
void vitapower_start(void) {}
void vitapower_stop(void) {}
void vitavideo_show_poor_net_indicator(void) {}
void vitavideo_hide_poor_net_indicator(void) {}
/* The pictures of the stream: they come from the start of the stream on, until a
 * journey stops them (DO_FREEZE). */
unsigned long long preview_frozen_at;
bool vitavideo_has_picture(void) { return preview_stream_open(); }
uint32_t vitavideo_since_picture_ms(void) {
  /* the sums of the app itself, on a picture just shown when nothing is frozen */
  uint32_t last = picture_mark(preview_frozen_at ? preview_frozen_at : sceKernelGetProcessTimeWide());
  return preview_stream_open() ? picture_silent_ms(last, sceKernelGetProcessTimeWide()) : 0;
}
/* The options on trial: with the signal the Vita is 2 ms quicker. */
static bool fake_signal;
static unsigned long long totals_from;
static stream_totals fake_totals;
void vitainput_buttons(const char *text) { if (text && text[0]) preview_record("buttons %s", text); }
void vitavideo_use_signal(bool on) { fake_signal = on; }
void vitavideo_use_direct(bool on) {}
bool vitavideo_signal_refused(void) { return false; }
bool vitavideo_direct_refused(void) { return true; }
bool stream_stats_totals(stream_totals *out) {
  unsigned long long now = sceKernelGetProcessTimeWide() / 1000;
  if (!preview_stream_open()) {
    totals_from = 0;
    return false;
  }
  if (!totals_from) {
    totals_from = now;
    memset(&fake_totals, 0, sizeof(fake_totals));
  }
  unsigned long long ms = now - totals_from - fake_totals.ms;
  fake_totals.ms += ms;
  fake_totals.pictures += ms * 587 / 10000;
  fake_totals.delay_n += ms * 6 / 100;
  fake_totals.delay_us += ms * 6 / 100 * (fake_signal ? 27100 : 29100);
  *out = fake_totals;
  return true;
}
void LiRequestIdrFrame(void) { preview_record("whole picture"); }
void vitavideo_request_display_mode(int mode) { preview_record("display %d", mode); }
void stream_stats_on_conn_status(bool poor) {}
void save_device_info(const device_info_t *info) {}
bool update_device(device_info_t *info) {
  device_info_t *known = find_device(info->name);
  if (!known)
    return false;
  known->paired = info->paired;
  snprintf(known->internal, sizeof(known->internal), "%s", info->internal);
  known->port = info->port;
  return true;
}
void device_learn_host(device_info_t *info, const char *host) { snprintf(info->host, sizeof(info->host), "%s", host); }
bool remove_device(const char *name) {
  for (int i = 0; i < known_devices.count; i++) {
    if (strcmp(known_devices.devices[i].name, name) != 0)
      continue;
    for (int k = i; k + 1 < known_devices.count; k++)
      known_devices.devices[k] = known_devices.devices[k + 1];
    known_devices.count--;
    return true;
  }
  return false;
}
bool rename_device(device_info_t *info, const char *new_name) {
  snprintf(info->name, sizeof(info->name), "%s", new_name);
  return true;
}
device_info_t *find_device(const char *name) {
  for (int i = 0; i < known_devices.count; i++)
    if (!strcmp(known_devices.devices[i].name, name))
      return &known_devices.devices[i];
  return NULL;
}
void devices_lock(void) {}
void devices_unlock(void) {}
/* The Away connection: names resolve to a documentation address, the box's
 * public address is 203.0.113.7 (RFC 5737 examples, never a real one). */
bool net_resolve_ipv4(const char *host, char *out, size_t n) {
  if (route_is_ipv4(host)) { snprintf(out, n, "%s", host); return true; }
  snprintf(out, n, "%s", "203.0.113.7");
  return host && host[0];
}
bool net_find_public_ipv4(char *out, size_t n) { snprintf(out, n, "%s", "203.0.113.7"); return true; }
static char fake_public_ip[16] = "";
bool host_scan_public_ip(char *out, size_t n) { snprintf(out, n, "%s", fake_public_ip); return out[0] != 0; }
device_info_t *append_device(device_info_t *info) {
  if (find_device(info->name) || known_devices.count >= 4)
    return NULL;
  known_devices.devices[known_devices.count] = *info;
  return &known_devices.devices[known_devices.count++];
}
int ime_dialog_string(char *text, const char *title, const char *def) { return -1; }
int ime_dialog_number(char *text, const char *title, const char *def) { return -1; }
bool vitavideo_initialized(void) { return false; }
bool vitavideo_decoder_delay_used(void) { return false; }
void vitapower_config(CONFIGURATION c) {}
static int fake_wifi_power_save = 0;
int vitapower_wifi_power_save(void) { return fake_wifi_power_save; }
static int fake_bluetooth = 0;
int vitapower_bluetooth(void) { return fake_bluetooth; }
int sceKernelPowerTick(int type) { return 0; }
int sceShellUtilLock(int type) { return 0; }
int sceShellUtilUnlock(int type) { return 0; }
void vitapower_busy_begin(void) {}
void vitapower_busy_end(void) {}
void LiSetVideoReorderWaitUs(uint32_t wait_us) {}
void vitainput_config(CONFIGURATION c) {}
void touchabsolute_enable(bool enable) {}
void keyboardsystem_set_layout(int layout) {}
void keyboardsystem_open_keyboard(void) {}
/* The sounds of the menus: src/gui/sound.c needs the Vita's audio output.
 * PREVIEW_SOUNDS=1 says which are asked for, and when, to put them on a film. */
void ui_sound(ui_sound_kind kind) {
  if (getenv("PREVIEW_SOUNDS"))
    fprintf(stderr, "sound %d at frame %d\n", kind, preview_frame_number());
}
void ui_sound_stop(void) {}
/* The report given to a phone (src/report.c, tested by tools/tests/test_report.c):
 * its states follow each other, a second each. PREVIEW_REPORT_GONE: no files left. */
static SceUInt64 report_began;
bool report_start(const session_entry *s, const char *next, const char *ip) {
  report_began = sceKernelGetProcessTimeWide();
  return true;
}
report_state report_get_state(void) {
  SceUInt64 since = (sceKernelGetProcessTimeWide() - report_began) / 1000000;
  if (getenv("PREVIEW_REPORT_GONE"))
    return REPORT_NO_FILES;
  return since < 1 ? REPORT_PREPARING : since < 3 ? REPORT_WAITING : since < 5 ? REPORT_OPENED : REPORT_SENT;
}
const char *report_address(void) { return "http://192.168.1.50:8080/k7f3qx"; }
size_t report_size(void) { return 912000; }
void report_stop(void) {}
/* A stream counts as a session of 42 minutes, without a cut. */
void stream_stats_set_start(const start_times *t) { preview_record("first picture"); }
void stream_stats_set_app(int app_id, const char *name, const char *pc, int kbps) {
  session_entry e;
  memset(&e, 0, sizeof(e));
  snprintf(e.when, sizeof(e.when), "%s", "2026-11-15 20:58");
  e.id = app_id;
  e.seconds = 42 * 60;
  e.fps_x10 = 586;
  e.asked_fps = 60;
  e.asked_kbps = kbps;
  e.delay_x10 = 412;
  e.kbps = 5900;
  e.signal = 64;
  memset(e.marks, '.', SESSION_MARKS);
  snprintf(e.pc, sizeof(e.pc), "%s", pc);
  snprintf(e.name, sizeof(e.name), "%s", name);
  sessions_stream_begin();
  sessions_stream_save(&e);
}
void stream_stats_on_resume(void) {}
session_rating stream_stats_rating(void) { return SESSION_GOOD; }
uint32_t stream_stats_elapsed_s(void) { return 34 * 60; }
void stream_stats_mark(uint64_t t_us) {}
void stream_stats_on_pause(void) {}
uint64_t LiGetMicroseconds(void) { return 0; }
static bool fake_latency_running = false;
bool latency_test_running(void) { return fake_latency_running; }
void latency_test_toggle(void) { fake_latency_running = !fake_latency_running; }
void latency_test_prepare_text(void) {}
static bool fake_trace_running = false;
void frame_trace_toggle(void) { fake_trace_running = !fake_trace_running; }
bool frame_trace_active(void) { return fake_trace_running; }
uint32_t frame_trace_seconds_left(void) { return 4 * 60 + 12; }
bool wake_pc_start(const char *mac, const char *ip) { return true; }
void wake_pc_stop(void) { }
int sceKernelGetModelForCDialog(void) { return 0; }
int sceIoMkdir(const char *dir, int mode) { return 0; }
int sceDisplayGetRefreshRate(float *fps) { *fps = 59.94f; return 0; }
void LiInitializeStreamConfiguration(PSTREAM_CONFIGURATION c) { memset(c, 0, sizeof(*c)); }
void boxart_prefetch(PSERVER_DATA server, PAPP_LIST apps) {}

/* PREVIEW_COVERS=1: some games have a downloaded cover, drawn here as
 * abstract pictures (two light, two dark, one bright), rounded as the Vita's
 * loader does; the others keep their coloured tile. Otherwise no game has a
 * cover yet. */
static vita2d_texture *fake_cover(int app_id) {
  static const struct { int id; uint8_t top[3], bottom[3], disc[3], band[3]; } art[] = {
    {1000, {246, 240, 226}, {214, 226, 240}, {255, 255, 255}, {170, 190, 215}},   /* light */
    {1002, {22, 28, 64}, {70, 36, 96}, {236, 200, 120}, {12, 14, 30}},           /* dark */
    {1006, {28, 30, 36}, {20, 70, 80}, {200, 230, 235}, {10, 12, 14}},           /* dark */
    {1007, {250, 214, 226}, {255, 244, 232}, {255, 120, 150}, {240, 170, 190}},  /* light */
    {1001, {170, 30, 40}, {240, 140, 40}, {255, 230, 170}, {90, 10, 20}},        /* bright */
  };
  if (!getenv("PREVIEW_COVERS"))
    return NULL;
  int k = -1;
  for (int i = 0; i < (int)(sizeof(art) / sizeof(art[0])); i++)
    if (art[i].id == app_id) k = i;
  if (k < 0)
    return NULL;
  vita2d_texture *tex = vita2d_create_empty_texture(BOXART_W, BOXART_H);
  uint8_t *data = vita2d_texture_get_datap(tex);
  unsigned stride = vita2d_texture_get_stride(tex);
  for (int y = 0; y < BOXART_H; y++) {
    for (int x = 0; x < BOXART_W; x++) {
      uint8_t *p = data + (size_t)y * stride + x * 4;
      float t = (float)y / (BOXART_H - 1);
      for (int c = 0; c < 3; c++)
        p[c] = (uint8_t)(art[k].top[c] + (art[k].bottom[c] - art[k].top[c]) * t);
      float dx = x - 120.0f, dy = y - 86.0f;
      if (dx * dx + dy * dy < 46.0f * 46.0f)
        memcpy(p, art[k].disc, 3);
      if (y > 188 && y < 226)
        memcpy(p, art[k].band, 3);
      p[3] = 255;
    }
  }
  /* what boxart_load_texture_from() does to a loaded cover */
  cover_round_corners(data, BOXART_W, BOXART_H, stride, COVER_RADIUS_TEX);
  return tex;
}
void boxart_cover_dir(PSERVER_DATA server, char *out, size_t len) { snprintf(out, len, "%s", "ux0:data/vitamoon/boxart/AA-BB-CC-DD-EE-FF"); }
vita2d_texture *boxart_load_texture(const char *dir, int app_id, bool *blank) { *blank = false; return fake_cover(app_id); }
bool stream_stats_read_last(int app_id, stream_last_session *out) { return false; }

/* The search of the network finds two PCs at once. */
static moonlight_found_cb found_cb = NULL;
void udp_sniffer_vita_init(void) {}
void udp_sniffer_vita_deinit(void) {}
void udp_sniffer_vita_set_callback(moonlight_found_cb cb) { found_cb = cb; }
void udp_sniffer_vita_poll(void) {
  if (found_cb && !getenv("PREVIEW_FIND_NONE")) {
    found_cb(0, "mini", "MINI-PC", "192.168.1.24", 47989);
    found_cb(1, "bureau", "DESKTOP-BUREAU", "192.168.1.31", 47989);
  }
  found_cb = NULL;
}

/* The connection test takes thirty frames, and says what `test_result` says. */
static conn_result test_result = {"2026-11-15 21:40", false, 52, 18, 0, 64, CONN_GOOD};
static int test_frames = 0;
bool conn_test_start(const char *address, uint16_t port, bool away) { test_frames = 0; return address[0] != 0; }
float conn_test_progress(conn_result *out) {
  if (++test_frames < 30)
    return test_frames / 30.0f;
  *out = test_result;
  return 1.0f;
}
void conn_test_stop(void) {}
bool conn_test_load(const char *pc, conn_result *out) {
  memset(out, 0, sizeof(*out));
  if (strcmp(pc, "MINI-PC") != 0)
    return false;
  *out = test_result;
  return true;
}
void conn_test_save(const char *pc, const conn_result *r) {}

/* The update (src/update.c, tested by tools/tests/test_update.c). PREVIEW_UPDATE:
 * "latest", "offline", "damaged", "stuck"; otherwise a version is offered. Each step
 * takes two seconds. */
void update_daily(void) {}
const char *update_known(void) { return getenv("PREVIEW_NEW_VERSION"); }
bool update_just_done(void) { return getenv("PREVIEW_JUST_UPDATED") != NULL; }
static update_state fake_update = UPDATE_IDLE;
static SceUInt64 fake_update_at;
static bool fake_update_is(const char *what) { const char *is = getenv("PREVIEW_UPDATE"); return is && !strcmp(is, what); }
static void fake_update_go(update_state s) { fake_update = s; fake_update_at = sceKernelGetProcessTimeWide(); preview_record("update %d", (int)s); }
void update_ask(void) { fake_update_go(UPDATE_ASKING); }
void update_download(void) { fake_update_go(UPDATE_DOWNLOADING); }
void update_install(void) { fake_update_go(UPDATE_INSTALLING); }
float update_progress(void) {
  float part = (float)(sceKernelGetProcessTimeWide() - fake_update_at) / 2000000.0f;
  return part > 1.0f ? 1.0f : part;
}
update_state update_get_state(void) {
  if (update_progress() < 1.0f)
    return fake_update;
  switch (fake_update) {
    case UPDATE_ASKING: return fake_update = fake_update_is("latest") ? UPDATE_LATEST : fake_update_is("offline") ? UPDATE_FAILED : UPDATE_OFFERED;
    case UPDATE_DOWNLOADING: return fake_update = fake_update_is("damaged") ? UPDATE_FAILED : UPDATE_READY;
    case UPDATE_INSTALLING: return fake_update = fake_update_is("stuck") ? UPDATE_FAILED : UPDATE_INSTALLED;
    default: return fake_update;
  }
}
update_failure update_why(void) {
  return fake_update_is("damaged") ? UPDATE_DAMAGED : fake_update_is("stuck") ? UPDATE_NOT_WRITTEN : UPDATE_NO_ANSWER;
}
void update_confirm(void) {}
bool update_just_back(void) { return fake_update_is("back"); }
bool update_room(unsigned *free_mb, unsigned *needed_mb) {
  *free_mb = fake_update_is("full") ? 11 : 23456;
  *needed_mb = 16;
  return *free_mb >= *needed_mb;
}
const update_offer *update_offered(void) {
  static update_offer o = {.version = "2.1.0", .date = "2027-01-10", .size = 3812711};
  if (getenv("PREVIEW_NOTES")) snprintf(o.notes, sizeof(o.notes), "%s", getenv("PREVIEW_NOTES")); else snprintf(o.notes, sizeof(o.notes), "%s", config.language == LANG_FR ?
    "Un exemple de ce que dit une nouvelle version : ce qui change pour vous, en quelques phrases, dans votre langue. Les notes complètes restent sur GitHub, avec les fichiers de chaque version et ce que les essais ont montré." :
    "An example of what a new version says: what changes for you, in a few sentences, in your language. The full notes stay on GitHub, with the files of each version and what its tests showed.");
  return &o;
}
void update_stop(void) { fake_update = UPDATE_IDLE; }
bool update_restart(void) { preview_record("restart"); return false; }

/* ---------------- scenarios ---------------- */

static void fake_hosts(void) {
  known_devices.count = 3;
  const char *names[] = {"MINI-PC", "DESKTOP-BUREAU", "Living room PC with a rather long name"};
  const char *ips[] = {"192.168.1.24", "192.168.1.31", "192.168.1.57"};
  for (int i = 0; i < 3; i++) {
    snprintf(fake_devices[i].name, sizeof(fake_devices[i].name), "%s", names[i]);
    snprintf(fake_devices[i].internal, sizeof(fake_devices[i].internal), "%s", ips[i]);
    fake_devices[i].port = i == 1 ? 48989 : 47989;
    fake_devices[i].paired = true;
  }
  snprintf(fake_devices[0].mac, sizeof(fake_devices[0].mac), "AA:BB:CC:DD:EE:FF");
  g_host_status[0].status = HOST_ONLINE;
  g_host_status[1].status = HOST_OFFLINE;
  g_host_status[2].status = HOST_IP_CHANGED;
  snprintf(g_host_status[2].current_ip, sizeof(g_host_status[2].current_ip), "192.168.1.90");
}

/* What the Vita remembers of MINI-PC (games.txt), and the last sessions (the
 * preview's clock says 2026-11-15 21:42). */
static void fake_games(void) {
  static const struct { int id; const char *name; } k_games[] = {
    {1005, "Desktop"}, {1004, "Steam Big Picture"}, {1000, "Final Fantasy IX"}, {1001, "Final Fantasy VIII"},
    {1002, "Chrono Cross"}, {1003, "DuckStation"}, {1006, "Hollow Knight"}, {1007, "Celeste"},
  };
  mkdir(PREVIEW_KEY_DIR, 0777);
  mkdir(PREVIEW_KEY_DIR "/MINI-PC", 0777);
  FILE *f = fopen(PREVIEW_KEY_DIR "/MINI-PC/games.txt", "w");
  fprintf(f, "%s\ncovers\tux0:data/vitamoon/boxart/AA-BB-CC-DD-EE-FF\n", GAMES_HEADER);
  for (int i = 0; i < 8; i++)
    fprintf(f, "game\t%d\t%s\n", k_games[i].id, k_games[i].name);
  fclose(f);
}

typedef struct {
  const char *when;
  int id;
  const char *name;
  unsigned seconds;
  int fps_x10, delay_x10, kbps, lost, cuts, frozen_ms, signal;
  bool away;
  const char *marks;
  int sound;   /* gaps in the sound, -1: not known */
  int battery, held, start_ms;   /* -1, -1, 0: not known */
} fake_session;

static void fake_sessions(void) {
  static const fake_session k_sessions[] = {
    {"2026-10-02 18:00", 1003, "DuckStation", 540, 571, 980, 0, 12, -1, 0, -1, false, "", -1, -1, -1, 0},
    {"2026-11-10 18:05", 1006, "Hollow Knight", 2460, 430, 402, 6100, 4, 0, 0, 71, false, "", 3, -1, -1, 0},
    {"2026-11-12 21:15", 1007, "Celeste", 1500, 566, 455, 4900, 81, 9, 5200, 38, false, "cc...c........c..s...c.....c", 22, 6, 4, 5100},
    {"2026-11-13 23:13", 1000, "Final Fantasy IX", 720, 412, 581, 4100, 212, 14, 21400, 66, false,
     "..c..C.c.C...cC..c.C.CC..c...C..c", 41, 3, 2, 6400},
    {"2026-11-14 21:10", 1002, "Chrono Cross", 4320, 581, 433, 5200, 31, 8, 6900, 70, true, "....c...c.....c...c", 9, 17, 71, 5300},
    {"2026-11-14 22:40", 1001, "Final Fantasy VIII", 3900, 584, 409, 5900, 3, 0, 0, 64, false, "........ss.........s........ss.........s", 180, 15, 20, 4900},
    {"2026-11-15 19:46", 1000, "Final Fantasy IX", 2520, 586, 412, 5900, 3, 1, 420, 64, false, ".........................c", 2, 9, 12, 4600},
  };
  for (int i = 0; i < (int)(sizeof(k_sessions) / sizeof(k_sessions[0])); i++) {
    const fake_session *k = &k_sessions[i];
    session_entry e;
    memset(&e, 0, sizeof(e));
    snprintf(e.when, sizeof(e.when), "%s", k->when);
    e.id = k->id;
    e.seconds = k->seconds;
    e.fps_x10 = k->fps_x10;
    e.asked_fps = k->cuts < 0 ? 0 : 60;
    e.asked_kbps = k->cuts < 0 ? 0 : k->away ? 6000 : 8000;
    e.delay_x10 = k->delay_x10;
    e.kbps = (unsigned)k->kbps;
    e.lost = (unsigned)k->lost;
    e.sound = k->sound;
    e.battery = k->battery;
    e.held = k->held;
    e.start_ms = k->start_ms;
    e.cuts = k->cuts;
    e.frozen_ms = (unsigned)k->frozen_ms;
    e.signal = k->signal;
    e.away = k->away;
    if (k->cuts >= 0) {
      memset(e.marks, '.', SESSION_MARKS);
      memcpy(e.marks, k->marks, strlen(k->marks));
    }
    snprintf(e.pc, sizeof(e.pc), "MINI-PC");
    snprintf(e.name, sizeof(e.name), "%s", k->name);
    sessions_import(&e);
  }
  sessions_import_end();
}

void preview_fake_games(void) {
  fake_games();
  fake_sessions();
}

static void fake_all(void) {
  preview_wait(6);   /* the first frames, before the first button */
  fake_hosts();
  fake_games();
  fake_sessions();
}

#define X   SCE_CTRL_CROSS
#define O   SCE_CTRL_CIRCLE
#define SQ  SCE_CTRL_SQUARE
#define TRI SCE_CTRL_TRIANGLE
#define UP  SCE_CTRL_UP
#define DN  SCE_CTRL_DOWN
#define LT  SCE_CTRL_LEFT
#define RT  SCE_CTRL_RIGHT
#define LTR SCE_CTRL_LTRIGGER
#define RTR SCE_CTRL_RTRIGGER

static void press_all(const unsigned *buttons) {
  for (; *buttons; buttons++)
    preview_press(*buttons);
}
#define PRESS(...) press_all((const unsigned[]){__VA_ARGS__, 0})
/* Lets the movements end, then takes the picture. */
static void snap(const char *name) {
  preview_wait(24);
  preview_snap(name);
}

/* Games: the large card, the covers, the options of a game. */
static void scenario_games(void) {
  fake_all();
  FILE *f = fopen(PREVIEW_KEY_DIR "/favorites.txt", "w");
  fprintf(f, "1000\n1001\n");
  fclose(f);
  snap("games_1_continue");
  PRESS(DN);
  snap("games_2_first_row");
  PRESS(DN, RT, RT);
  snap("games_3_second_row");
  PRESS(O);
  snap("games_4_menu");
  PRESS(X, UP, UP);
  PRESS(TRI);
  snap("games_5_options");
  PRESS(DN, X, DN, X);
  snap("games_6_own_display");
  PRESS(DN, X);
  snap("games_7_own_display_chosen");
  PRESS(DN, X);
  snap("games_8_own_bitrate");
  PRESS(O, O);
  snap("games_9_back");
  /* the same with the finger: a touch selects, a touch on it acts */
  preview_tap(440, 380);
  snap("games_10_touched");
  preview_tap(400, 518);   /* "Options", at the bottom */
  snap("games_11_options_touched");
  preview_tap(200, 300);   /* out of the sheet: nothing */
  PRESS(O);
  preview_tap(100, 200);
  snap("games_12_sessions_touched");
  preview_wait(2);
  shell_run();
}

/* Games left out of the list, one, then all; the way back in the PC's options. */
static void scenario_games_hidden(void) {
  fake_all();
  PRESS(DN, DN, DN, TRI, UP);
  snap("hidden_1_option");
  PRESS(X);
  snap("hidden_2_one_less");
  PRESS(UP, TRI, UP, X);
  PRESS(O, DN, X, TRI, DN, DN, DN, DN, DN);
  snap("hidden_3_pc_options");
  PRESS(X);
  snap("hidden_4_list");
  PRESS(X);
  snap("hidden_5_one_back");
  PRESS(O, O, O, UP, X);
  for (int i = 0; i < 7; i++)
    PRESS(DN, TRI, UP, X);
  snap("hidden_6_all");
  PRESS(X);
  snap("hidden_7_all_back");
  preview_wait(2);
  shell_run();
}

/* Help, About, then a whole update; PREVIEW_UPDATE gives it another end. */
static void scenario_update(void) {
  fake_all();
  const char *end = getenv("PREVIEW_UPDATE");
  char name[64];
  PRESS(O, DN, DN, DN, DN, X, DN, DN, DN, DN, DN);
  if (!end)
    snap("update_1_about");
  PRESS(X);
  preview_wait(30);
  if (!end)
    preview_snap("update_2_asking");
  preview_wait(130);
  snprintf(name, sizeof(name), "update_3_%s", end ? end : "offered");
  if (!end || strcmp(end, "damaged"))
    preview_snap(name);
  if (!end || !strcmp(end, "damaged")) {
    PRESS(X);
    preview_wait(80);
    if (!end)
      preview_snap("update_4_downloading");
    preview_wait(60);
    snprintf(name, sizeof(name), "update_5_%s", end ? end : "installing");
    preview_wait(end ? 30 : 60);
    preview_snap(name);
    preview_wait(80);
    if (!end)
      preview_snap("update_6_installed");
  }
  preview_wait(4);
  shell_run();
}

/* A game open on the PC and paused here. */
static void scenario_games_open(void) {
  fake_all();
  preview_pc.running = 1000;
  connection_reset();
  connection_paired();
  extern CONNECTION_LISTENER_CALLBACKS connection_callbacks;
  connection_callbacks.connectionStarted();
  connection_minimize();
  play_preview_paused("MINI-PC", 1000, "Final Fantasy IX");
  snap("open_1_games");
  PRESS(DN);
  snap("open_2_first_row");
  PRESS(TRI);
  snap("open_3_options");
  PRESS(UP);
  snap("open_4_options_quit");
  PRESS(X);
  snap("open_5_quit_question");
  PRESS(O);
  PRESS(RT, X);
  snap("open_6_other_game");
  PRESS(O);
  PRESS(LT, LT);
  PRESS(DN, DN, DN, DN, DN, DN);
  snap("open_7_quit_vitamoon");
  preview_wait(2);
  shell_run();
}

static void scenario_games_states(void) {
  fake_all();
  const char *which = getenv("PREVIEW_STATE");
  if (!which) which = "off";
  char name[48];
  snprintf(name, sizeof(name), "games_state_%s", which);
  if (!strcmp(which, "off")) {
    g_host_status[0].status = HOST_OFFLINE;
    preview_wait(500);
  } else if (!strcmp(which, "none") || !strcmp(which, "none_off")) {
    remove(PREVIEW_KEY_DIR "/MINI-PC/games.txt");
    preview_pc.answers = false;
    g_host_status[0].status = !strcmp(which, "none") ? HOST_ONLINE : HOST_OFFLINE;
    preview_wait(500);
  } else if (!strcmp(which, "version")) {
    setenv("PREVIEW_NEW_VERSION", "2.1.0", 1);
  } else if (!strcmp(which, "away")) {
    config.away = true;
    snprintf(fake_devices[0].external, sizeof(fake_devices[0].external), "%s", "203.0.113.7");
  } else if (!strcmp(which, "away_only")) {
    snprintf(fake_devices[0].external, sizeof(fake_devices[0].external), "%s", "203.0.113.7");
    g_host_status[0].status = HOST_OFFLINE;
    g_host_status[0].via_internet = true;
    PRESS(X);
  } else if (!strcmp(which, "at_home")) {
    config.away = true;
    snprintf(fake_devices[0].external, sizeof(fake_devices[0].external), "%s", "203.0.113.7");
    g_host_status[0].on_lan = true;
    g_host_status[0].status = HOST_OFFLINE;
    PRESS(X);
  } else if (!strcmp(which, "no_pc")) {
    known_devices.count = 0;
    PRESS(O);   /* out of the guided way in */
  }
  snap(name);
  preview_wait(2);
  shell_run();
}

/* The PC section, its options and its questions. */
static void scenario_pcs(void) {
  fake_all();
  PRESS(O, DN);
  snap("pc_1_from_menu");
  PRESS(X);
  snap("pc_2_online");
  PRESS(DN);
  snap("pc_3_offline");
  PRESS(DN);
  snap("pc_4_new_address");
  PRESS(DN);
  snap("pc_5_add");
  PRESS(UP, UP, TRI);
  snap("pc_6_options_offline");
  PRESS(O, UP, TRI);
  snap("pc_7_options");
  PRESS(DN, DN, X);
  snap("pc_8_connection");
  PRESS(DN, X);
  snap("pc_9_away_chosen");
  PRESS(DN, DN, DN);
  snap("pc_10_options_end");
  PRESS(X);
  snap("pc_11_forget_question");
  PRESS(O, O);
  snap("pc_12_away");
  preview_wait(2);
  shell_run();
}

static void scenario_sessions(void) {
  fake_all();
  PRESS(O, DN, DN, X);
  snap("sessions_1_good");
  PRESS(DN);
  snap("sessions_2_sound");
  PRESS(DN);
  snap("sessions_2_away");
  PRESS(DN);
  snap("sessions_3_bad");
  PRESS(DN);
  snap("sessions_4_weak_signal");
  PRESS(TRI);
  snap("sessions_4_weak_signal_options");
  PRESS(DN, DN, DN, X);
  preview_wait(70);
  preview_snap("sessions_9_report");
  preview_wait(300);
  preview_snap("sessions_9_report_sent");
  PRESS(O, TRI);
  PRESS(O, SQ);
  snap("sessions_4_weak_signal_lowered");
  PRESS(DN);
  snap("sessions_5_slow_pc");
  PRESS(DN);
  snap("sessions_6_older");
  PRESS(UP, UP, UP, TRI);
  snap("sessions_7_options");
  PRESS(DN, X);
  snap("sessions_8_one_game");
  preview_wait(2);
  shell_run();
}

static void scenario_sessions_none(void) {
  preview_wait(6);
  fake_hosts();
  fake_games();
  PRESS(O, DN, DN, X);
  snap("sessions_none");
  preview_wait(2);
  shell_run();
}

/* The five tabs, a few lists of values, the two pages with a drawing. */
static void scenario_settings(void) {
  fake_all();
  PRESS(O, DN, DN, DN, X);
  snap("settings_1_general");
  PRESS(DN, DN, X);
  snap("settings_2_statistics");
  PRESS(DN, X);
  snap("settings_3_statistics_light");
  PRESS(RTR);
  snap("settings_4_picture");
  PRESS(X);
  snap("settings_5_display");
  PRESS(O, DN, X);
  snap("settings_6_resolution");
  PRESS(O, DN, DN, X);
  snap("settings_7_bitrate");
  PRESS(O, DN, X);
  snap("settings_8_after_a_loss");
  PRESS(RTR);
  snap("settings_9_controls");
  PRESS(DN, X);
  snap("settings_9_buttons");
  PRESS(DN, DN, DN, X);
  snap("settings_9_button");
  PRESS(O, O, DN, DN, DN, DN, X);
  snap("settings_10_corners_off");
  PRESS(X, DN);
  snap("settings_11_corners_on");
  PRESS(X);
  snap("settings_12_corner_action");
  PRESS(O, O, RTR);
  snap("settings_13_look");
  PRESS(X);
  snap("settings_14_theme");
  PRESS(O, RTR);
  snap("settings_15_advanced");
  for (int i = 0; i < 16; i++) preview_press(DN);
  snap("settings_16_advanced_end");
  PRESS(X);
  snap("settings_17_edges");
  preview_wait(2);
  shell_run();
}

/* Every row of every tab, its card, then its list of values: the texts that do
 * not fit are reported (kit_text, theme_text_fit). */
static void scenario_settings_all(void) {
  extern int settings_preview_rows(int tab);
  extern void settings_preview_all_sizes(void);
  settings_preview_all_sizes();
  config.enable_motion_controls = true;
  fake_all();
  PRESS(O, DN, DN, DN, X);
  for (int t = 0; t < 5; t++) {
    int n = settings_preview_rows(t);
    for (int r = 0; r < n; r++) {
      preview_wait(3);
      if (t != 0 || r != 1) {   /* not the language */
        preview_press(X);       /* a switch, or the list of its values */
        for (int k = 0; k < 11; k++) preview_press(DN);
        preview_press(O);
        for (int k = 0; k < 24; k++) preview_press(UP);
        preview_press(X);       /* back as it was, whatever it was */
        preview_press(O);
        preview_press(X);
        for (int k = 0; k < 24; k++) preview_press(UP);
      }
      for (int k = 0; k <= r; k++) preview_press(DN);
    }
    preview_press(RTR);
  }
  settings_preview_rows(0);
  preview_wait(2);
  shell_run();
}

static void scenario_help(void) {
  static const char *names[] = {"help_1_pc", "help_2_games", "help_3_during", "help_4_away", "help_5_stutter", "help_6_about"};
  fake_all();
  if (getenv("PREVIEW_VITA_WIFI")) {
    fake_wifi_power_save = 1;
    PRESS(O, DN, DN, DN, DN, X, DN, DN, DN, DN);
    snap("help_5_stutter_warning");
  } else {
    PRESS(O, DN, DN, DN, DN, X);
    for (int i = 0; i < 6; i++) {
      snap(names[i]);
      PRESS(DN);
    }
  }
  preview_wait(2);
  shell_run();
}

/* The start of a game, step by step, then a lost connection. */
static void scenario_start(void) {
  static const struct { int step; float part; const char *note; } k[] = {
    {0, 0.06f, NULL}, {0, 0.14f, "wake"}, {1, 0.3f, NULL}, {2, 0.62f, NULL}, {3, 1.0f, NULL}};
  /* the pictures to take first: the preview ends with its last step */
  for (int i = 0; i < 5; i++) {
    char name[32];
    snprintf(name, sizeof(name), "start_%d", i + 1);
    preview_wait(1);   /* start_begin draws a first frame */
    preview_snap(name);
  }
  preview_snap("reconnect");
  for (int i = 0; i < 5; i++) {
    char note[128];
    snprintf(note, sizeof(note), tr("The PC is asleep: waking it up (%u s)"), 24u);
    play_preview_steps("Final Fantasy IX", "MINI-PC", k[i].step, k[i].part, k[i].note ? note : NULL);
  }
  play_preview_reconnect("MINI-PC", 24);
}

/* A walk through the five sections at a human pace, for a film (PREVIEW_FRAMES). */
typedef struct { unsigned button; int frames; } pace;

static void walk(const pace *k, int count) {
  fake_all();
  for (int i = 0; i < count; i++) {
    if (k[i].button)
      preview_press(k[i].button);
    preview_wait(k[i].frames);
  }
  shell_run();
}

/* What came after beta.2: a game hidden, a bitrate lowered, a report on a
 * phone, the size of the text, an update. */
static void scenario_tour_next(void) {
  static const pace k[] = {
    {0, 50}, {DN, 16}, {DN, 14}, {RT, 10}, {RT, 30}, {TRI, 40}, {UP, 40}, {X, 90},
    {O, 26}, {DN, 14}, {DN, 26}, {X, 16}, {DN, 8}, {DN, 8}, {DN, 8}, {DN, 70}, {SQ, 100}, {TRI, 26}, {DN, 12}, {DN, 26}, {X, 210}, {O, 26},
    {O, 20}, {DN, 26}, {X, 16}, {RTR, 12}, {RTR, 12}, {RTR, 26}, {DN, 26}, {X, 40}, {DN, 26}, {X, 90}, {X, 26}, {UP, 26}, {X, 70},
    {O, 20}, {DN, 26}, {X, 14}, {DN, 6}, {DN, 6}, {DN, 6}, {DN, 6}, {DN, 60}, {X, 260}, {X, 400}};
  walk(k, sizeof(k) / sizeof(k[0]));
}

static void scenario_tour(void) {
  static const pace k[] = {
    {0, 50}, {DN, 22}, {RT, 14}, {RT, 14}, {RT, 40}, {TRI, 60}, {DN, 16}, {DN, 16}, {X, 70}, {O, 26}, {O, 26},
    {O, 26}, {DN, 60}, {DN, 26}, {X, 26}, {DN, 20}, {DN, 20}, {DN, 80}, {O, 22}, {DN, 22}, {X, 30}, {RTR, 26},
    {X, 60}, {DN, 26}, {O, 22}, {RTR, 40}, {RTR, 40}, {RTR, 40}, {O, 22}, {DN, 22}, {X, 26}, {DN, 26}, {DN, 60},
    {O, 20}, {UP, 12}, {UP, 12}, {UP, 12}, {UP, 12}, {X, 70}};
  walk(k, sizeof(k) / sizeof(k[0]));
}

/* The messages of a game that does not start. */
static void scenario_messages(void) {
  fake_all();
  preview_pc.answers = false;
  snprintf(fake_devices[0].external, sizeof(fake_devices[0].external), "%s", "203.0.113.7");
  fake_devices[0].mac[0] = 0;
  PRESS(X);
  preview_wait(20);
  snap("message_1_no_answer");
  PRESS(LT);
  snap("message_2_no_answer_away");
  PRESS(X);
  preview_wait(20);
  snap("message_3_no_answer_over_internet");
  PRESS(O);
  preview_wait(2);
  shell_run();
}

static void scenario_messages_start(void) {
  fake_all();
  preview_pc.refuse_start = 1;
  preview_pc.fail_connect = 1;
  PRESS(X);
  preview_wait(40);
  snap("message_4_refused");
  PRESS(X);
  preview_wait(40);
  snap("message_5_stream");
  PRESS(O);
  preview_wait(2);
  shell_run();
}

/* Pairing files that are there and cannot be read; gone with this picture. */
static const char *const pairing_files[] = {PREVIEW_KEY_DIR "/MINI-PC/client.pem", PREVIEW_KEY_DIR "/MINI-PC/key.pem"};

static void remove_pairing(void) {
  remove(pairing_files[0]);
  remove(pairing_files[1]);
}

static void scenario_messages_pairing(void) {
  fake_all();
  atexit(remove_pairing);
  for (int i = 0; i < 2; i++) {
    FILE *f = fopen(pairing_files[i], "w");
    fputs("unreadable", f);
    fclose(f);
  }
  PRESS(X);
  preview_wait(20);
  snap("message_7_pairing_unreadable");
  PRESS(O);
  preview_wait(2);
  shell_run();
}

/* The Vita refuses its keyboard: the message of ime.c, which the preview does not
 * build. */
static void scenario_messages_keyboard(void) {
  snap("message_8_keyboard");
  preview_wait(2);
  kit_error(tr("The keyboard did not open"), "%s", tr("Close VitaMoon, open it again, then try once more."));
}

static void scenario_messages_other(void) {
  fake_all();
  preview_pc.running = 1002;
  PRESS(X);
  preview_wait(40);
  snap("message_6_other_game");
  PRESS(O);
  preview_wait(2);
  shell_run();
}

/* The first launch: find, pair, test. */
static void scenario_first_launch(void) {
  known_devices.count = 0;
  preview_pc.paired = false;
  snap("first_1_find");
  PRESS(DN);
  snap("first_2_find_other");
  PRESS(UP, X);
  preview_snap("first_3_pairing");
  preview_wait(60);
  snap("first_4_tested");
  PRESS(X);
  preview_wait(30);
  snap("first_5_games");
  preview_wait(2);
  shell_run();
}

static void scenario_add_pc_screens(void) {
  extern void add_pc_preview_found(const char *const names[], const char *const addresses[], int count, bool over);
  extern void add_pc_preview_pair(const char *name, const char *address, const char *code);
  extern void add_pc_preview_test(const conn_result *r, float part, bool for_you, int lower_kbps);
  static const char *const names[] = {"MINI-PC", "DESKTOP-BUREAU"}, *const ips[] = {"192.168.1.24", "192.168.1.31"};
  conn_result fair = {"2026-11-15 21:40", false, 184, 71, 1, 52, CONN_FAIR}, poor = {"2026-11-15 21:40", true, 1440, 262, 5, 31, CONN_POOR},
              none = {"2026-11-15 21:40", false, 0, 0, 3, 70, CONN_NO_ANSWER};
  const char *shots[] = {"add_1_looking", "add_2_none", "add_3_found", "add_4_code", "add_5_testing", "add_6_good", "add_7_fair",
                         "add_8_poor", "add_9_no_answer"};
  for (int i = 0; i < 9; i++)
    preview_snap(shots[i]);
  preview_wait(1);
  add_pc_preview_found(names, ips, 0, false);
  add_pc_preview_found(names, ips, 0, true);
  add_pc_preview_found(names, ips, 2, true);
  add_pc_preview_pair("MINI-PC", "192.168.1.24", "4817");
  add_pc_preview_test(NULL, 0.45f, false, 0);
  add_pc_preview_test(&test_result, 1, true, 0);
  add_pc_preview_test(&fair, 1, false, 6000);
  add_pc_preview_test(&poor, 1, false, 4000);
  add_pc_preview_test(&none, 1, false, 0);
}

static vita2d_texture *game_picture(void) {
  return vita2d_load_PNG_file(ASSET_PREFIX "../sce_sys/livearea/contents/bg.png");
}

/* The in-game menu over a picture (the display thread's side of it). */
static void scenario_quickmenu(void) {
  static const char *names[] = {"ingame_1_menu", "ingame_2_quit", "ingame_3_quit_again", "ingame_4_tools", "ingame_5_touched"};
  const quickmenu_touch none = {0, 0, 0}, on_stats = {1, 120, 200};
  static const unsigned combo = SCE_CTRL_SELECT | SCE_CTRL_L1 | SCE_CTRL_R1;
  vita2d_texture *game = game_picture();
  for (int i = 0; i < 5; i++)
    preview_snap(names[i]);
  preview_wait(1);
  quickmenu_set_context("MINI-PC", "Final Fantasy IX");
  quickmenu_reset();
  config.stats_level = STATS_LIGHT;
  quickmenu_handle_input(combo, none);
  quickmenu_handle_input(0, none);
  for (int i = 0; i < 6; i++) {
    if (i == 1) quickmenu_handle_input(UP, none);
    if (i == 2) quickmenu_handle_input(X, none);
    if (i == 3) {
      quickmenu_handle_input(UP, none); quickmenu_handle_input(0, none);
      quickmenu_handle_input(UP, none); quickmenu_handle_input(0, none);
      quickmenu_handle_input(X, none);
    }
    if (i == 4) {
      quickmenu_handle_input(0, none);
      quickmenu_handle_input(O, none);
      quickmenu_handle_input(0, none);
      quickmenu_handle_input(0, on_stats);
    }
    quickmenu_handle_input(0, none);
    ui_start();
    if (game)
      vita2d_draw_texture_scale(game, 0, 0, 960.0f / 840.0f, 544.0f / 500.0f);
    quickmenu_draw();
    ui_end();
  }
  config.stats_level = STATS_NONE;
}

static void scenario_net_warning(void) {
  static const char *names[] = {"netwarn_1_weak", "netwarn_2_weak_sign", "netwarn_3_lost", "netwarn_4_lost_sign",
                                "netwarn_5_line"};
  for (int i = 0; i < 5; i++)
    preview_snap(names[i]);
  preview_wait(1);
  vita2d_texture *game = game_picture();
  static const int level[5] = {1, 1, 2, 2, 2};
  static const bool phrase[5] = {true, false, true, false, false};
  netwarn_prepare_text();
  for (int f = 0; f < 6; f++) {
    int k = f < 5 ? f : 4;
    ui_start();
    if (game)
      vita2d_draw_texture_scale(game, 0, 0, 960.0f / 840.0f, 544.0f / 500.0f);
    netwarn_draw(level[k], phrase[k], k == 4 ? NET_INDICATOR_LINE : NET_INDICATOR_PILL, 0);
    ui_end();
  }
}

/* ---- the plain layout ---- */

static void scenario_plain(void) {
  fake_all();
  snap("plain_1_games");
  PRESS(RT, RT, DN);
  snap("plain_2_games_second_row");
  PRESS(TRI);
  snap("plain_3_options");
  PRESS(O, RTR);
  snap("plain_4_pcs");
  PRESS(DN);
  snap("plain_5_pcs_second");
  PRESS(RTR);
  snap("plain_6_sessions");
  PRESS(DN, DN, DN);
  snap("plain_7_sessions_bad");
  PRESS(TRI);
  snap("plain_8_session_options");
  PRESS(O, RTR);
  snap("plain_9_settings");
  PRESS(RT);
  snap("plain_10_picture");
  PRESS(DN, DN, DN, X);
  snap("plain_11_bitrate");
  PRESS(O, RT, DN, DN, DN, DN, DN, X);
  snap("plain_12_corners");
  PRESS(O, RT, DN, X);
  snap("plain_13_layout");
  PRESS(O, RTR);
  snap("plain_14_help");
  PRESS(DN, DN, DN, DN, DN);
  snap("plain_15_about");
  PRESS(O);
  snap("plain_16_quit");
  PRESS(O, RTR);
  snap("plain_17_games_again");
  preview_wait(2);
  shell_run();
}

/* The layout changed from Settings: each way, at once. */
static void scenario_plain_switch(void) {
  fake_all();
  PRESS(LTR, LTR, RT, RT, RT, DN, X);
  PRESS(UP, X);
  snap("plain_20_to_classic");
  PRESS(X, DN, X);
  snap("plain_21_back_to_plain");
  preview_wait(2);
  shell_run();
}

static void scenario_plain_states(void) {
  const char *state = getenv("PREVIEW_STATE");
  fake_all();
  if (state && !strcmp(state, "open")) {
    preview_pc.running = 1006;
    connection_reset();
    connection_paired();
    extern CONNECTION_LISTENER_CALLBACKS connection_callbacks;
    connection_callbacks.connectionStarted();
    connection_minimize();
    play_preview_paused("MINI-PC", 1006, "Hollow Knight");
  }
  char name[64];
  snprintf(name, sizeof(name), "plain_state_%s", state ? state : "usual");
  snap(name);
  preview_wait(2);
  shell_run();
}

/* What is said over the game: the menu told about once, the battery. */
static void scenario_gamesay(void) {
  static const char *const k_snaps[] = {"say_1_menu", "say_2_battery", "say_3_battery_low"};
  char text[3][160];
  snprintf(text[0], sizeof(text[0]), tr("Menu of the game: %s"), "L + R + SELECT");
  snprintf(text[1], sizeof(text[1]), tr("Battery: %d %% left"), 15);
  snprintf(text[2], sizeof(text[2]), tr("Battery: %d %% left. Save your game."), 5);
  vita2d_texture *game = game_picture();
  gamesay_prepare();
  for (int i = 0; i < 3; i++) {
    preview_wait(30);
    preview_snap(k_snaps[i]);
  }
  for (int f = 0; f < 100; f++) {
    if (f % 30 == 1 && f < 90)
      gamesay(text[f / 30], 3000);
    ui_start();
    if (game)
      vita2d_draw_texture_scale(game, 0, 0, 960.0f / 840.0f, 544.0f / 500.0f);
    gamesay_draw();
    ui_end();
  }
}

/* Why a PC does not answer, as far as it is known. */
static void scenario_messages_silent(void) {
  fake_all();
  preview_pc.answers = false;
  preview_pc.failure = HTTP_REFUSED;
  PRESS(X);
  preview_wait(40);
  snap("message_6_sunshine");
  PRESS(O);
  preview_wait(20);
  shell_run();
}

/* The moving sky, 12 s on Games (PREVIEW_FRAMES=<folder> for a video,
 * PREVIEW_TIME_SCALE to see the path of the stars faster, PREVIEW_SKY_SPEED=1..4
 * and PREVIEW_SKY_ANTICLOCKWISE=1 for the other speeds and the other way). */
static void scenario_sky(void) {
  const char *speed = getenv("PREVIEW_SKY_SPEED");
  config.sky_speed = speed && atoi(speed) > SKY_STILL && atoi(speed) < SKY_SPEED_COUNT ? atoi(speed) : 2;
  config.sky_anticlockwise = getenv("PREVIEW_SKY_ANTICLOCKWISE") != NULL;
  if (getenv("PREVIEW_TIME_SCALE"))
    config.twinkle_stars = false;   /* sped up, it would flicker: the path only */
  theme_select(config.theme);
  fake_all();
  preview_wait(12);
  preview_snap("sky_1");
  preview_wait(708);
  preview_snap("sky_2");
  shell_run();
}

/* The start-up screen, from its first frame to Games. The steps of main.c run
 * on a thread of their own on the Vita, alongside the fonts; here threads run
 * when started, so they take no time, and each glyph rendered costs 0.5 ms of
 * the virtual clock, to play the screen at about a Vita's pace. */
static const char *splash_fake_network(void) { return NULL; }
static const char *splash_fake_controls(void) { return NULL; }
static const char *splash_fake_probe(void) { settings_probe_start(); return NULL; }
static const char *splash_fake_hosts(void) { return NULL; }

static void scenario_splash(void) {
  static const int at[] = {0, 3, 12, 24, 36, 50, 56, 62, 68, 76, 92};
  static const char *names[] = {"splash_00_first_frame", "splash_01_name", "splash_02_waxing", "splash_03_waxing",
                                "splash_04_full", "splash_05_glide", "splash_06_glide", "splash_07_glide",
                                "splash_08_top_bar", "splash_09_games", "splash_10_games_settled"};
  int frame = 0;
  fake_all();
  for (int i = 0; i < (int)(sizeof(at) / sizeof(at[0])); i++) {
    preview_wait(at[i] - frame);
    preview_snap(names[i]);
    frame = at[i] + 1;
  }
  static const splash_step steps[] = {
    {"network", splash_fake_network, 3},
    {"controls", splash_fake_controls, 1},
    {"decoder probe", splash_fake_probe, 0},
    {"hosts", splash_fake_hosts, 1},
  };
  preview_glyph_cost_us = 500;
  const char *error = splash_run(steps, sizeof(steps) / sizeof(steps[0]));
  preview_glyph_cost_us = 0;
  if (error)
    fprintf(stderr, "splash: %s\n", error);
  guilib_init();
  shell_run();
}

static const struct {
  const char *name;
  void (*run)(void);
} k_scenarios[] = {
  {"games", scenario_games}, {"games_open", scenario_games_open}, {"games_states", scenario_games_states},
  {"games_hidden", scenario_games_hidden}, {"update", scenario_update}, {"pcs", scenario_pcs}, {"sessions", scenario_sessions}, {"sessions_none", scenario_sessions_none},
  {"settings", scenario_settings}, {"settings_all", scenario_settings_all}, {"help", scenario_help},
  {"start", scenario_start}, {"messages", scenario_messages}, {"messages_start", scenario_messages_start},
  {"messages_other", scenario_messages_other}, {"messages_pairing", scenario_messages_pairing}, {"messages_keyboard", scenario_messages_keyboard}, {"first_launch", scenario_first_launch},
  {"add_pc", scenario_add_pc_screens}, {"quickmenu", scenario_quickmenu}, {"net_warning", scenario_net_warning},
  {"plain", scenario_plain}, {"plain_switch", scenario_plain_switch}, {"plain_states", scenario_plain_states},
  {"gamesay", scenario_gamesay}, {"messages_silent", scenario_messages_silent},
  {"sky", scenario_sky}, {"tour", scenario_tour}, {"tour_next", scenario_tour_next},
};

int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "usage: %s <scenario> <en|fr|es> <output folder>\n", argv[0]);
    return 2;
  }
  preview_set_output(argv[3]);

  static char *no_args[] = {"preview", NULL};
  config_path = "/nonexistent/vitamoon.conf";
  config_parse(1, no_args, &config);
  /* the pairing keys of the fake PCs (libgamestream makes them the first time) */
  snprintf(config.key_dir, sizeof(config.key_dir), "%s", PREVIEW_KEY_DIR);
  /* every run starts from the same Vita */
  static const char *const k_files[] = {"favorites.txt", "sessions.txt", "game_options.txt", "MINI-PC/games.txt", "MINI-PC/home.txt", "hidden.txt"};
  for (int i = 0; i < 6; i++) {
    char path[256];
    snprintf(path, sizeof(path), "%s/%s", PREVIEW_KEY_DIR, k_files[i]);
    remove(path);
  }
  int lang = !strcmp(argv[2], "fr") ? LANG_FR : (!strcmp(argv[2], "es") ? LANG_ES : LANG_EN);
  config.language = lang;
  i18n_set_language(lang);
  // Colour theme (THEME_* index), for the theme pages of run.sh.
  const char *theme = getenv("PREVIEW_THEME");
  if (theme)
    config.theme = atoi(theme);

  const char *text = getenv("PREVIEW_TEXT");   /* "large": Settings, Look, Text size */
  config.large_text = text && !strcmp(text, "large");

  const char *layout = getenv("PREVIEW_LAYOUT");   /* "plain": Settings, Look, Layout */
  config.menu_layout = (layout && !strcmp(layout, "plain")) || !strncmp(argv[1], "plain", 5) ? MENU_PLAIN : MENU_CLASSIC;

  const char *s = argv[1];
  if (!strcmp(s, "splash")) {   /* it brings the menus up itself */
    scenario_splash();
    return 0;
  }
  guilib_init();
  for (int i = 0; i < (int)(sizeof(k_scenarios) / sizeof(k_scenarios[0])); i++) {
    if (!strcmp(s, k_scenarios[i].name)) {
      k_scenarios[i].run();
      return 0;
    }
  }
  if (journey_run(s))
    return 0;
  fprintf(stderr, "unknown scenario %s\n", s);
  return 2;
}
