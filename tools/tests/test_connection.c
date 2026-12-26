/*
 * PC-side test of the state of the stream (src/connection.c): its end, which
 * comes from a thread of moonlight-common-c, against a pause asked for at the
 * same moment by the player.
 */
#include "test.h"

#include <pthread.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include "connection.h"
#include "input/vita.h"
#include "log.h"
#include "video/stream_stats.h"
#include <Limelight.h>

CONFIGURATION config;
motion_data_state motion_state;

static volatile int stopped, outputs;   /* calls of LiStopConnection; the output runs */
static volatile bool stopping;

void LiStopConnection(void) {
  stopping = true;
  usleep(200 * 1000);   /* its threads take a while to end */
  stopped++;
  stopping = false;
}
const char *LiGetStageName(int stage) { return "stage"; }
unsigned long long test_clock(void) { return 1000000; }

void vitainput_start(void) { outputs++; }
void vitainput_stop(void) { outputs--; }
void vitavideo_start(void) {}
void vitavideo_stop(void) {}
void vitavideo_show_poor_net_indicator(void) {}
void vitavideo_hide_poor_net_indicator(void) {}
void vitaaudio_start(void) {}
void vitaaudio_stop(void) {}
void vitapower_start(void) {}
void vitapower_stop(void) {}
void stream_stats_on_pause(void) {}
void stream_stats_on_resume(void) {}
void stream_stats_on_conn_status(bool poor) {}
void log_write(log_level level, const char *tag, const char *format, ...) {}
void log_mcc(const char *format, ...) {}
void log_flush(void) {}
void log_system_state(const char *when) {}
void vita_debug_log(const char *format, ...) {}
SceUInt64 sceKernelGetProcessTimeWide(void) { return test_clock(); }

static void *lose(void *arg) {
  connection_callbacks.connectionTerminated(*(int *)arg);
  return NULL;
}

static void play(void) {
  connection_close_idle();
  connection_reset();
  connection_paired();
  connection_callbacks.connectionStarted();
}

int main(void) {
  TEST_BEGIN("end of a stream, and pause");
  int lost = -1, ended = ML_ERROR_GRACEFUL_TERMINATION;
  pthread_t t;

  play();
  CHECK(connection_get_status() == LI_CONNECTED && outputs == 1, "playing");
  CHECK(connection_minimize() == 0 && connection_get_status() == LI_MINIMIZED && outputs == 0, "paused");
  CHECK(connection_resume() == 0 && connection_get_status() == LI_CONNECTED && outputs == 1, "resumed");

  /* the picture freezes: the player pauses while the end is under way */
  pthread_create(&t, NULL, lose, &lost);
  while (!stopping)
    usleep(1000);
  CHECK(connection_minimize() == -1, "a pause during a loss is refused");
  pthread_join(t, NULL);
  CHECK(connection_get_status() == LI_DISCONNECTED && connection_was_lost() && outputs == 0 && stopped == 1,
        "the loss stays a loss: the stream is connected again");

  /* lost while paused: left to the menus */
  play();
  connection_minimize();
  pthread_create(&t, NULL, lose, &lost);
  while (!stopping)
    usleep(1000);
  CHECK(connection_resume() == -1, "a resume during a loss is refused");
  pthread_join(t, NULL);
  CHECK(connection_get_status() == LI_DISCONNECTED && !connection_was_lost() && outputs == 0, "lost while paused");

  /* ended by the PC and by the menus at once: once only */
  play();
  stopped = 0;
  pthread_create(&t, NULL, lose, &ended);
  while (!stopping)
    usleep(1000);
  connection_terminate();
  pthread_join(t, NULL);
  CHECK(stopped == 1 && connection_get_status() == LI_DISCONNECTED && !connection_was_lost() && outputs == 0,
        "ended twice: stopped once");
  return TEST_END();
}
