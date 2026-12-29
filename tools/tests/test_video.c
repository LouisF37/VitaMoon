/*
 * The display of the game itself (src/video/vita.c) and its statistics
 * (stream_stats.c), in real time, on a model of the console: a screen that
 * takes a new buffer at its refresh, the graphics chip and vita2d's queue, a
 * decoder that gives its pictures some milliseconds later, frames that come
 * from a network. Until 2.1.0-beta.1 only their sums were tested, one by one,
 * and the menus' tests answered in the place of this code: a fault between the
 * two was published. Each stream is a process of its own, all at once.
 *   out/test_video [folder]
 */
#include "test.h"
#include "config.h"
#include "option_test.h"
#include "reconnect.h"
#include "sessions.h"
#include "video/stream_stats.h"
#include "video/vita.h"
#include "gui/guilib.h"
#include "gui/theme.h"
#include "input/vita.h"
#include "log.h"

#include <Limelight.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/rtc.h>
#include <psp2/videodec.h>
#include <vita2d.h>

#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern DECODER_RENDERER_CALLBACKS decoder_callbacks_vita;
int mkdir(const char *path, unsigned mode);
int open(const char *path, int flags, ...);
int close(int fd);
int usleep(unsigned us);
int fork(void);
int waitpid(int pid, int *status, int options);
void _exit(int status);
long read(int fd, void *to, unsigned long n), write(int fd, const void *from, unsigned long n), lseek(int fd, long at, int from);

/* ---------------- the clock ---------------- */

static uint64_t clock_from;
static uint64_t now_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
uint64_t LiGetMicroseconds(void) { return now_us() - clock_from + 1000000; }
SceUInt64 sceKernelGetProcessTimeWide(void) { return LiGetMicroseconds(); }
int sceKernelDelayThread(SceUInt us) { usleep(us); return 0; }

/* ---------------- threads, locks ---------------- */

#define IDS 64
static struct { pthread_t t; SceKernelThreadEntry entry; } threads[IDS];
static pthread_mutex_t mutexes[IDS];
static sem_t semas[IDS];
static int made_threads, made_mutexes, made_semas;

SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int priority, SceSize stack, SceUInt attr, int cpu,
                             const SceKernelThreadOptParam *option) {
  threads[++made_threads].entry = entry;
  return made_threads;
}
static void *thread_main(void *arg) { ((SceKernelThreadEntry)arg)(0, NULL); return NULL; }
int sceKernelStartThread(SceUID id, SceSize n, void *arg) { return pthread_create(&threads[id].t, NULL, thread_main, threads[id].entry); }
int sceKernelWaitThreadEnd(SceUID id, int *stat, SceUInt *timeout) { return pthread_join(threads[id].t, NULL); }
int sceKernelDeleteThread(SceUID id) { return 0; }
int sceKernelGetThreadId(void) { return 1; }
int sceKernelGetThreadInfo(SceUID id, SceKernelThreadInfo *info) { return -1; }
SceUID sceKernelCreateMutex(const char *name, SceUInt attr, int count, SceKernelMutexOptParam *option) {
  pthread_mutex_init(&mutexes[++made_mutexes], NULL);
  return made_mutexes;
}
int sceKernelDeleteMutex(SceUID id) { return 0; }
int sceKernelLockMutex(SceUID id, int n, unsigned int *timeout) { return pthread_mutex_lock(&mutexes[id]); }
int sceKernelUnlockMutex(SceUID id, int n) { return pthread_mutex_unlock(&mutexes[id]); }
SceUID sceKernelCreateSema(const char *name, SceUInt attr, int from, int max, SceKernelSemaOptParam *option) {
  sem_init(&semas[++made_semas], 0, (unsigned)from);
  return made_semas;
}
int sceKernelDeleteSema(SceUID id) { return 0; }
int sceKernelSignalSema(SceUID id, int n) { while (n-- > 0) sem_post(&semas[id]); return 0; }
int sceKernelWaitSema(SceUID id, int n, SceUInt *timeout) {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  uint64_t ns = (uint64_t)t.tv_nsec + (timeout ? *timeout : 1000000) * 1000ull;
  t.tv_sec += (time_t)(ns / 1000000000ull);
  t.tv_nsec = (long)(ns % 1000000000ull);
  return sem_timedwait(&semas[id], &t) == 0 ? 0 : -1;
}
SceUID sceKernelAllocMemBlock(const char *name, SceKernelMemBlockType type, SceSize size, SceKernelAllocMemBlockOpt *opt) { return 1; }
int sceKernelFreeMemBlock(SceUID id) { return 0; }
int sceKernelGetMemBlockBase(SceUID id, void **base) { static char block[16]; *base = block; return 0; }

/* ---------------- the screen ---------------- */

#define PERIOD_US 16683.35
#define SIZE (960 * 544 * 4)

/* What may be on the screen or drawn: the pictures of the decoder, then the
 * two buffers of vita2d. */
#define PLACES 8
typedef struct {
  unsigned char *data;
  int frame;               /* the frame of the game it shows; -1: the menus */
  uint32_t format;         /* what is written in it: RGBA (0) or YUV (1) */
  bool drawn_from;         /* the chip reads it */
} place;
static place places[PLACES];
static pthread_mutex_t screen = PTHREAD_MUTEX_INITIALIZER;
static int front = -1, next = -1;
static int next_at;                  /* the refresh during which it was given */
static int last_shown, back_in_time; /* a frame older than the one before it */
static unsigned shown, refused_calls;
static volatile unsigned torn, wrong_format, freed_on_screen;
static bool screen_refuses;

static int refresh_now(void) { return (int)((double)LiGetMicroseconds() / PERIOD_US); }
int sceDisplayGetVcount(void) { return refresh_now() & 0xFFFF; }
int sceDisplayGetRefreshRate(float *hz) { *hz = (float)(1000000.0 / PERIOD_US); return 0; }
int sceDisplayWaitVblankStart(void) {
  int at = refresh_now();
  uint64_t until = (uint64_t)((at + 1) * PERIOD_US) + 1, now = LiGetMicroseconds();
  if (until > now)
    usleep((unsigned)(until - now));
  while (refresh_now() == at)
    usleep(20);
  return 0;
}

static int place_of(const void *data) {
  for (int i = 0; i < PLACES; i++)
    if (data && places[i].data == data)
      return i;
  return -1;
}

/* Under the lock: what was given during a refresh before this one is there. */
static void settle(void) {
  if (next < 0 || refresh_now() == next_at)
    return;
  if (front != next && places[next].frame >= 0) {
    shown++;
    back_in_time += places[next].frame < last_shown;
    last_shown = places[next].frame;
  }
  front = next;
  next = -1;
}

int sceDisplaySetFrameBuf(const SceDisplayFrameBuf *fb, SceDisplaySetBufSync sync) {
  if (screen_refuses && fb && place_of(fb->base) < 4) {
    refused_calls++;
    return (int)0x80290003;
  }
  pthread_mutex_lock(&screen);
  settle();
  next = fb ? place_of(fb->base) : -1;
  next_at = refresh_now();
  if (!fb)
    front = -1;
  pthread_mutex_unlock(&screen);
  return 0;
}
int sceDisplayGetFrameBuf(SceDisplayFrameBuf *fb, SceDisplaySetBufSync sync) {
  pthread_mutex_lock(&screen);
  settle();
  int at = next >= 0 ? next : front;
  fb->base = at >= 0 ? places[at].data : NULL;
  fb->pitch = 960;
  pthread_mutex_unlock(&screen);
  return 0;
}

/* ---------------- the graphics chip ---------------- */

static int drawing_in, reading = -1, drawn_frame;
static volatile int queued = -1;      /* vita2d's queue gives its buffer a little later, from a thread of its own */
static uint64_t done_at;

static void *queue_main(void *arg) {
  for (;;) {
    usleep(50);
    if (queued < 0)
      continue;
    usleep(100 + (unsigned)rand() % 500);
    SceDisplayFrameBuf fb = {.base = places[queued].data};
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    __sync_synchronize();
    queued = -1;
  }
  return NULL;
}
int sceGxmDisplayQueueFinish(void) { while (queued >= 0) usleep(20); return 0; }

static int make_place(int from, int to) {
  for (int i = from; i < to; i++)
    if (!places[i].data) {
      places[i].data = calloc(1, SIZE);
      places[i].frame = -1;
      return i;
    }
  return -1;
}
static uint32_t is_yuv(SceGxmTextureFormat format) { return format != SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR; }
vita2d_texture *vita2d_create_empty_texture_format(unsigned int w, unsigned int h, SceGxmTextureFormat format) {
  vita2d_texture *t = calloc(1, sizeof(*t));
  t->data_UID = make_place(0, 4);
  t->palette_UID = (SceUID)is_yuv(format);
  return t;
}
void *vita2d_texture_get_datap(const vita2d_texture *t) { return places[t->data_UID].data; }
void vita2d_free_texture(vita2d_texture *t) {
  pthread_mutex_lock(&screen);
  settle();
  freed_on_screen += front == t->data_UID || next == t->data_UID;
  pthread_mutex_unlock(&screen);
  free(places[t->data_UID].data);
  memset(&places[t->data_UID], 0, sizeof(places[0]));
  free(t);
}
int sceGxmTextureInitLinear(SceGxmTexture *t, const void *data, SceGxmTextureFormat format, unsigned int w, unsigned int h,
                            unsigned int mips) {
  ((vita2d_texture *)t)->palette_UID = (SceUID)is_yuv(format);   /* its first field */
  return 0;
}
void vita2d_start_drawing(void) {
  sceGxmDisplayQueueFinish();
  pthread_mutex_lock(&screen);
  settle();
  drawing_in = (next >= 0 ? next : front) == 6 ? 7 : 6;
  pthread_mutex_unlock(&screen);
  drawn_frame = -1;
  reading = -1;
}
void vita2d_draw_texture_part(const vita2d_texture *t, float x, float y, float tx, float ty, float tw, float th) {
  reading = t->data_UID;
  places[reading].drawn_from = true;
  drawn_frame = places[reading].frame;
  wrong_format += places[reading].format != (uint32_t)t->palette_UID;
}
void vita2d_end_drawing(void) { done_at = LiGetMicroseconds() + 2500 + (uint64_t)(rand() % 1500); }
void vita2d_wait_rendering_done(void) {
  uint64_t now = LiGetMicroseconds();
  if (done_at > now)
    usleep((unsigned)(done_at - now));
  if (reading < 0)
    return;
  torn += places[reading].frame != drawn_frame;
  places[reading].drawn_from = false;
  reading = -1;
}
void vita2d_swap_buffers(void) {
  pthread_mutex_lock(&screen);
  places[drawing_in].frame = drawn_frame;
  pthread_mutex_unlock(&screen);
  queued = drawing_in;
}
void *vita2d_get_current_fb(void) { return places[drawing_in].data; }
void vita2d_clear_screen(void) {}
void vita2d_set_vblank_wait(int on) {}
void vita2d_set_smoothing(int on) {}
int vita2d_smoothing_optional(void) { return 1; }
int vita2d_font_draw_text(vita2d_font *f, int x, int y, unsigned int color, unsigned int size, const char *text) { return 0; }

/* ---------------- the decoder ---------------- */

typedef struct { uint32_t vaContext, contextSize; } lib_ctrl;
#define IN_IT 4
static struct { uint32_t frame; uint64_t ready; } inside[IN_IT];
static int held;
static uint64_t last_ready;
static bool knows_the_wait = true;    /* the time given is a time to wait */

int sceVideodecSetConfigInternal(SceVideodecType type, SceInt32 cfg) { return 0; }
int sceAvcdecSetDecodeMode(SceVideodecType type, SceInt32 mode) { return 0; }
int sceVideodecQueryMemSizeInternal(SceVideodecType type, SceVideodecQueryInitInfo *q, SceUInt32 *size) { *size = 1 << 20; return 0; }
int sceAvcdecQueryDecoderMemSizeInternal(SceVideodecType type, SceAvcdecQueryDecoderInfo *q, SceAvcdecDecoderInfo *out) {
  out->frameMemSize = 1 << 20;
  return 0;
}
int sceVideodecInitLibraryWithUnmapMemInternal(SceVideodecType type, void *ctrl, SceVideodecQueryInitInfo *q) { return 0; }
int sceAvcdecCreateDecoderInternal(SceVideodecType type, SceAvcdecCtrl *d, SceAvcdecQueryDecoderInfo *q) { return 0; }
SceUID sceCodecEngineOpenUnmapMemBlock(void *base, SceSize size) { return 1; }
int sceCodecEngineCloseUnmapMemBlock(SceUID id) { return 0; }
SceUIntVAddr sceCodecEngineAllocMemoryFromUnmapMemBlock(SceUID id, SceUInt32 size, SceUInt32 align) { return 0x100000; }
int sceCodecEngineFreeMemoryFromUnmapMemBlock(SceUID id, SceUIntVAddr at) { return 0; }
int sceVideodecInitLibrary(SceVideodecType type, const SceVideodecQueryInitInfoHwAvcdec *info) { return -1; }
int sceVideodecTermLibrary(SceVideodecType type) { return 0; }
int sceAvcdecQueryDecoderMemSize(SceVideodecType type, const SceAvcdecQueryDecoderInfo *q, SceAvcdecDecoderInfo *out) { return -1; }
int sceAvcdecCreateDecoder(SceVideodecType type, SceAvcdecCtrl *d, const SceAvcdecQueryDecoderInfo *q) { return -1; }
int sceAvcdecDeleteDecoder(SceAvcdecCtrl *d) { held = 0; return 0; }
int sceAvcdecDecode(const SceAvcdecCtrl *d, const SceAvcdecAu *au, SceAvcdecArrayPicture *out) { return -1; }

int sceAvcdecDecodeAuInternal(SceAvcdecCtrl *d, SceAvcdecAu *au, SceInt32 *wait_us) {
  if (held == IN_IT)
    return (int)0x80620002;
  uint64_t now = LiGetMicroseconds(), from = last_ready > now ? last_ready : now;
  inside[held].frame = au->pts.lower;
  inside[held].ready = last_ready = from + 6500 + (uint64_t)(rand() % 2500);
  held++;
  if (*wait_us <= 0 || !knows_the_wait)
    return 0;
  uint64_t until = now + (uint64_t)*wait_us;
  if (inside[0].ready > until) {
    usleep((unsigned)(until - now));
    return (int)0x80028005;
  }
  if (inside[0].ready > now)
    usleep((unsigned)(inside[0].ready - now));
  return 0;
}

/* The decoder writes a whole picture: never in what the screen or the chip reads. */
static void write_in(int at, int frame, uint32_t format) {
  for (int half = 0; half < 2; half++) {
    pthread_mutex_lock(&screen);
    settle();
    torn += at == front || at == next || places[at].drawn_from;
    places[at].frame = frame;
    places[at].format = format;
    memset(places[at].data + half * SIZE / 2, frame & 0xFF, SIZE / 2);
    pthread_mutex_unlock(&screen);
    usleep(300);
  }
}
int sceAvcdecDecodeGetPictureWithWorkPictureInternal(SceAvcdecCtrl *d, SceAvcdecArrayPicture *out, SceAvcdecArrayPicture *work,
                                                     SceInt32 *state) {
  out->numOfOutput = 0;
  if (!held || inside[0].ready > LiGetMicroseconds())
    return 0;
  SceAvcdecPicture *p = out->pPicture[0];
  write_in(place_of(p->frame.pPicture[0]), (int)inside[0].frame, p->frame.pixelType != SCE_AVCDEC_PIXELFORMAT_RGBA8888);
  p->info.pts.upper = 0;
  p->info.pts.lower = inside[0].frame;
  out->numOfOutput = 1;
  memmove(&inside[0], &inside[1], (size_t)--held * sizeof(inside[0]));
  return 0;
}

/* ---------------- the files, the rest of the console ---------------- */

SceUID sceIoOpen(const char *path, int flags, SceMode mode) {
  int f = (flags & SCE_O_RDWR) == SCE_O_RDWR ? 2 : (flags & SCE_O_WRONLY) ? 1 : 0;
  int fd = open(path, f | ((flags & SCE_O_CREAT) ? 0100 : 0) | ((flags & SCE_O_TRUNC) ? 01000 : 0) |
                          ((flags & SCE_O_APPEND) ? 02000 : 0), 0644);
  return fd < 0 ? -1 : fd;
}
int sceIoClose(SceUID fd) { return close(fd); }
SceSSize sceIoRead(SceUID fd, void *to, SceSize n) { return (SceSSize)read(fd, to, n); }
SceSSize sceIoWrite(SceUID fd, const void *from, SceSize n) { return (SceSSize)write(fd, from, n); }
SceOff sceIoLseek(SceUID fd, SceOff at, int from) { return lseek(fd, (long)at, from); }
int sceIoMkdir(const char *path, SceMode mode) { return mkdir(path, 0777); }
int sceIoRemove(const char *path) { return remove(path); }
SceUID sceIoDopen(const char *path) { return -1; }
int sceIoDread(SceUID fd, SceIoDirent *out) { return 0; }
int sceIoDclose(SceUID fd) { return 0; }
int sceIoGetstat(const char *path, SceIoStat *st) {
  int fd = open(path, 0);
  if (fd < 0)
    return -1;
  st->st_size = lseek(fd, 0, 2);
  close(fd);
  return 0;
}

static int battery = 80;
int scePowerGetBatteryLifePercent(void) { return battery; }
SceBool scePowerIsBatteryCharging(void) { return 0; }
int scePowerGetArmClockFrequency(void) { return 444; }
int scePowerGetBusClockFrequency(void) { return 222; }
int scePowerGetGpuClockFrequency(void) { return 222; }
int scePowerGetGpuXbarClockFrequency(void) { return 166; }
int sceRtcGetCurrentClockLocalTime(SceDateTime *t) {
  *t = (SceDateTime){.year = 2026, .month = 12, .day = 29, .hour = 12};
  return 0;
}
int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info) { info->rssi_percentage = 80; return 0; }
int vitapower_wifi_power_save(void) { return 0; }
int vitapower_bluetooth(void) { return 0; }
void thread_place(SceUID id, int core) {}
void vita_debug_log(const char *s, ...) {}

/* ---------------- the rest of the app ---------------- */

static char log_text[256 * 1024];
void log_write(log_level level, const char *tag, const char *fmt, ...) {
  static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  va_list va;
  pthread_mutex_lock(&lock);
  size_t at = strlen(log_text);
  int n = snprintf(log_text + at, sizeof(log_text) - at, "%s: ", tag);
  va_start(va, fmt);
  n += vsnprintf(log_text + at + n, sizeof(log_text) - at - (size_t)n, fmt, va);
  va_end(va);
  snprintf(log_text + at + n, sizeof(log_text) - at - (size_t)n, "\n");
  pthread_mutex_unlock(&lock);
}
uint32_t log_copy_session(int out) { return 0; }
const char *tr(const char *s) { return s; }

theme_palette th_pal;
vita2d_font *font;
double_click_tracker dc_tracker;
int sceKernelGetModelForCDialog(void) { return 0; }
void LiInitializeStreamConfiguration(PSTREAM_CONFIGURATION c) { memset(c, 0, sizeof(*c)); }
void theme_set_alpha(float a) {}
void theme_glass(float x, float y, float w, float h, float r) {}
void theme_rounded_rect(float x, float y, float w, float h, float r, unsigned int color) {}
unsigned int theme_alpha(unsigned int color, unsigned int alpha) { return color; }
void theme_text(float x, float y, unsigned int color, int size, const char *text) {}
void theme_text_fit(float x, float y, unsigned int color, int size, const char *text, int max_w) {}
int theme_text_width(int size, const char *text) { return 10; }
void theme_prepare_text(int size, const char *text) {}
bool option_test_wants(tried_option which) { return false; }

static volatile bool menu_open, saying;
bool quickmenu_is_open(void) { return menu_open; }
void quickmenu_draw(void) {}
bool keyboardsystem_is_open(void) { return false; }
bool pause_overlay_is_open(void) { return false; }
bool gamesay_active(void) { return saying; }
void gamesay_draw(void) {}
void gamesay(const char *text, unsigned ms) {}
void netwarn_draw(int level, bool phrase, int style, int below) {}
bool gui_msaa_active(void) { return true; }
void gs_sps_init(int w, int h) {}
void gs_sps_stop(void) {}
void gs_sps_fix(PLENTRY sps, int flags, uint8_t *out, uint32_t *at) {}
int gs_sps_source_ref_frames(void) { return 1; }

/* When each frame of the PC is there; the display code asks how many wait. */
#define FRAMES 2000
static uint64_t there_at[FRAMES];
static int planned;
static volatile int sent;
int LiGetPendingVideoFrames(void) {
  uint64_t now = LiGetMicroseconds();
  int n = 0;
  while (sent + n < planned && there_at[sent + n] <= now)
    n++;
  return n;
}
int LiGetPendingAudioFrames(void) { return 0; }
bool LiGetEstimatedRttInfo(uint32_t *rtt, uint32_t *spread) {
  if (rtt) *rtt = 4;
  if (spread) *spread = 1;
  return true;
}
const RTP_VIDEO_STATS *LiGetRTPVideoStats(void) { static RTP_VIDEO_STATS none; return &none; }

/* ---------------- a stream ---------------- */

static volatile bool feeding, stopped_pc;

/* The frames of the PC: every 16.7 ms, each up to 6 ms late, now and then 25;
 * on a rough network up to 30 ms late, so that they come close together. */
static unsigned spread_us = 6000;
static void plan_frames(void) {
  uint64_t due = LiGetMicroseconds();
  for (int i = planned = sent; i < FRAMES; planned = ++i) {
    due += 16683;
    there_at[i] = due + (uint64_t)((unsigned)rand() % spread_us) + (rand() % 200 == 0 ? 25000 : 0);
    if (i > sent && there_at[i] <= there_at[i - 1])
      there_at[i] = there_at[i - 1] + 200;
  }
}

static void *feed_main(void *arg) {
  static char bytes[8000];
  while (feeding && !stopped_pc && sent < planned) {
    uint64_t at = there_at[sent], now = LiGetMicroseconds();
    if (at > now)
      usleep((unsigned)(at - now));
    LENTRY entry = {.data = bytes, .length = sizeof(bytes), .bufferType = BUFFER_TYPE_PICDATA};
    int number = ++sent;
    DECODE_UNIT unit = {.frameNumber = number, .frameType = number == 1 ? FRAME_TYPE_IDR : FRAME_TYPE_PFRAME,
                        .frameHostProcessingLatency = 60, .receiveTimeUs = at - 1500, .enqueueTimeUs = at,
                        .presentationTimeUs = (uint64_t)number * 16683, .fullLength = sizeof(bytes), .bufferList = &entry};
    decoder_callbacks_vita.submitDecodeUnit(&unit);
  }
  planned = sent;
  return NULL;
}

/* play.c's look at the game, for that long. */
static struct { stall_watch stall; int asks, relaunches, asks_before; uint32_t longest; } watch;
static void watch_for(unsigned ms) {
  for (unsigned t = 0; t < ms; t += 100) {
    usleep(100000);
    uint32_t silent = vitavideo_since_picture_ms();
    if (silent > watch.longest)
      watch.longest = silent;
    stall_step s = stall_look(&watch.stall, silent, 100);
    watch.asks += s == STALL_ASK;
    if (s == STALL_RELAUNCH && watch.relaunches++ == 0)
      watch.asks_before = watch.asks;
  }
}

static pthread_t feeder;
static void stream_begin(void) {
  stream_stats_set_app(7, "A game", "MY-PC", 8000);
  if (decoder_callbacks_vita.setup(VIDEO_FORMAT_H264, 960, 544, 60, NULL, 0) != 0)
    printf("    the stream did not open\n");
  vitavideo_start();
  feeding = true;
  plan_frames();
  pthread_create(&feeder, NULL, feed_main, NULL);
}
static void stream_end(void) {
  feeding = false;
  pthread_join(feeder, NULL);
  vitavideo_stop();
  decoder_callbacks_vita.cleanup();
}

static bool said(const char *what) { return strstr(log_text, what) != NULL; }
static unsigned number_after(const char *what) {
  const char *at = strstr(log_text, what);
  return at ? (unsigned)strtoul(at + strlen(what), NULL, 10) : 0;
}

/* Of every stream, whatever its settings. */
static void screen_was_right(unsigned seconds) {
  printf("    %d frames sent, %u on the screen, %u ms without one at most\n", sent, shown, watch.longest);
  CHECK(shown > seconds * 25, "the pictures reach the screen");
  CHECK(torn == 0, "nothing is written in what the screen or the chip reads");
  CHECK(back_in_time == 0, "never a picture older than the one before");
  CHECK(wrong_format == 0, "each picture read as it was written");
  CHECK(freed_on_screen == 0, "nothing on the screen is given back to the system");
}
static void nothing_wrongly_done(void) {
  CHECK(watch.longest < 1000 && watch.asks == 0 && watch.relaunches == 0, "pictures that come are never taken for stopped");
}

static void usual(void) {
  stream_begin();
  usleep(500000);
  CHECK(vitavideo_has_picture(), "the first picture is seen");
  stream_stats_set_start(&(start_times){.all = 5200, .found = 900, .started = 2000, .running = 1500, .picture = 800});
  watch_for(6000);
  battery = 78;
  watch_for(6000);
  stream_totals t;
  CHECK(stream_stats_totals(&t) && t.ms > 10000 && t.pictures > 400 && t.delay_n > 400, "the figures of the stream");
  printf("    %.1f pictures a second, %.1f ms on the Vita\n", t.pictures * 1000.0 / t.ms, t.delay_us / 1000.0 / t.delay_n);
  CHECK(t.pictures * 1000.0 / t.ms > 45 && t.pictures * 1000.0 / t.ms < 61 && t.delay_us / t.delay_n > 5000 &&
        t.delay_us / t.delay_n < 60000, "and they make sense");
  stream_end();
  screen_was_right(12);
  nothing_wrongly_done();
  const session_entry *s = sessions_last_of("MY-PC", 7);
  CHECK(s && s->battery == 2 && s->start_ms == 5200 && s->held >= 0 && s->seconds >= 11, "the session: its battery, its start");
  char path[600], line[400] = "";
  snprintf(path, sizeof(path), "%s/stats/starts.csv", config.key_dir);
  FILE *f = fopen(path, "r");
  int lines = 0, fields = 1, titles = 1;
  while (f && fgets(line, sizeof(line), f))
    if (++lines == 1)
      for (char *c = line; *c; c++) titles += *c == ';';
  for (char *c = line; *c; c++) fields += *c == ';';
  CHECK(lines == 2 && fields == titles && titles == 15 && strstr(line, ";5200;900;2000;1500;800;"), "the line of the start");
  if (f) fclose(f);
}

static void paused(void) {
  stream_begin();
  watch_for(3000);
  feeding = false;
  pthread_join(feeder, NULL);
  vitavideo_stop();
  stream_stats_on_pause();
  usleep(1500000);
  CHECK(vitavideo_since_picture_ms() == 0, "a pause is no silence");
  stream_stats_on_resume();
  vitavideo_start();
  feeding = true;
  plan_frames();
  pthread_create(&feeder, NULL, feed_main, NULL);
  watch_for(4000);
  nothing_wrongly_done();
  stopped_pc = true;                 /* now the pictures do stop */
  watch_for(12000);
  CHECK(watch.asks_before == 1 && watch.relaunches == 1, "pictures that stop: a whole one asked for, then started again");
  stream_end();
  screen_was_right(6);
}

static void direct(void) {
  config.direct_display = true;
  stream_begin();
  watch_for(3000);
  saying = true;                     /* something to write over the game: the chip draws */
  watch_for(1000);
  saying = false;
  watch_for(1500);
  menu_open = true;
  watch_for(1000);
  menu_open = false;
  watch_for(1500);
  vitavideo_use_direct(false);       /* as the test of an option does */
  watch_for(1500);
  vitavideo_use_direct(true);
  watch_for(2500);
  stream_end();
  screen_was_right(12);
  nothing_wrongly_done();
  unsigned given = number_after("direct display: ");
  printf("    %u pictures given to the screen as they are\n", given);
  CHECK(given > 300, "most of them without the chip");
}

static void direct_on_a_rough_network(void) {
  config.direct_display = true;
  spread_us = 30000;
  stream_begin();
  watch_for(12000);
  stream_end();
  screen_was_right(12);
  nothing_wrongly_done();
}

static void direct_refused_by_the_screen(void) {
  config.direct_display = screen_refuses = true;
  stream_begin();
  watch_for(4000);
  CHECK(vitavideo_direct_refused() && refused_calls == 1 && said("direct display refused by the screen"), "refused once, said, not asked again");
  stream_end();
  screen_was_right(3);
  nothing_wrongly_done();
}

static void by_signal(void) {
  config.decoder_signal = true;
  stream_begin();
  watch_for(7000);
  CHECK(!vitavideo_signal_refused(), "the decoder's signal serves");
  stream_end();
  screen_was_right(7);
  nothing_wrongly_done();
}

static void signal_unknown(void) {
  config.decoder_signal = true;
  knows_the_wait = false;
  stream_begin();
  watch_for(7000);
  CHECK(vitavideo_signal_refused() && said("decoder's signal turned off for this stream"), "a signal that brings nothing: turned off");
  stream_end();
  screen_was_right(7);
  nothing_wrongly_done();
}

static void lowest_latency(void) {
  config.display_mode = DISPLAY_MODE_LOW_LATENCY;
  stream_begin();
  watch_for(3000);
  vitavideo_request_display_mode(DISPLAY_MODE_SMOOTH);
  watch_for(2000);
  vitavideo_request_display_mode(DISPLAY_MODE_LOW_LATENCY);
  watch_for(2000);
  stream_end();
  screen_was_right(7);
  nothing_wrongly_done();
}

int main(int argc, char **argv) {
  static const struct { const char *name; void (*run)(void); } k_streams[] = {
    {"a game in Smooth", usual}, {"a pause, then pictures that stop", paused}, {"the direct display", direct},
    {"the direct display on a rough network", direct_on_a_rough_network},
    {"a screen that refuses it", direct_refused_by_the_screen}, {"the decoder's signal", by_signal},
    {"a decoder without it", signal_unknown}, {"the lowest latency, and back", lowest_latency}};
  enum { STREAMS = sizeof(k_streams) / sizeof(k_streams[0]) };
  char fresh[] = "/tmp/test_video_XXXXXX";
  const char *folder = argc > 1 ? argv[1] : mkdtemp(fresh);
  int pid[STREAMS], failed = 0;
  char path[STREAMS][500];
  for (int i = 0; i < STREAMS; i++) {
    snprintf(path[i], sizeof(path[i]), "%s/video_%d", folder, i);
    mkdir(path[i], 0777);
    pid[i] = fork();
    if (pid[i])
      continue;
    char out[600];
    snprintf(out, sizeof(out), "%s/out.txt", path[i]);
    if (!freopen(out, "w", stdout))
      _exit(1);
    snprintf(out, sizeof(out), "display: %s", k_streams[i].name);
    TEST_BEGIN(out);
    srand((unsigned)i + 1);
    clock_from = now_us();
    config_set_defaults(&config);
    snprintf(config.key_dir, sizeof(config.key_dir), "%s", path[i]);
    config.stats_level = STATS_NONE;
    make_place(6, 8);
    make_place(6, 8);
    pthread_t queue;
    pthread_create(&queue, NULL, queue_main, NULL);
    k_streams[i].run();
    int r = TEST_END();
    if (r)
      fputs(log_text, stdout);
    fflush(stdout);
    _exit(r);
  }
  for (int i = 0; i < STREAMS; i++) {
    int status = 0;
    waitpid(pid[i], &status, 0);
    char out[600], line[600];
    snprintf(out, sizeof(out), "%s/out.txt", path[i]);
    FILE *f = fopen(out, "r");
    while (f && fgets(line, sizeof(line), f))
      if (status || line[0] == '[' || !strncmp(line, "  ", 2))   /* the app's own words: only when something is wrong */
        fputs(line, stdout);
    if (f) fclose(f);
    if (status) {
      printf("  FAIL  %s (status %x)\n", k_streams[i].name, status);
      failed = 1;
    }
  }
  return failed;
}
