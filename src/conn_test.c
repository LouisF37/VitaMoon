/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The connection test; see conn_test.h. Opening a TCP connection takes one
 * round trip and asks nothing of Sunshine, whatever its version.
 */
#include "conn_test.h"
#include "config.h"
#include "log.h"
#include "safe_file.h"

#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>
#include <psp2/rtc.h>

#define TRIP_TIMEOUT_MS 600
#define TRIP_PAUSE_US   50000

static struct {
  pthread_t thread;
  bool created;
  volatile bool stop, over;
  volatile int done;
  char address[64];
  uint16_t port;
  conn_result result;
} test;

/* One round trip, in tenths of a millisecond. */
static int trip(const struct sockaddr_in *to) {
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0)
    return CONN_LOST;
  int on = 1, answer = CONN_LOST;
  setsockopt(sock, SOL_SOCKET, SO_NONBLOCK, (const char *)&on, sizeof(on));
  SceUInt64 began = sceKernelGetProcessTimeWide();
  bool there = connect(sock, (const struct sockaddr *)to, sizeof(*to)) == 0;
  if (!there) {
    struct pollfd wait = {.fd = sock, .events = POLLOUT, .revents = 0};
    if (poll(&wait, 1, TRIP_TIMEOUT_MS) > 0) {
      int error = 0;
      socklen_t size = sizeof(error);
      getsockopt(sock, SOL_SOCKET, SO_ERROR, (char *)&error, &size);
      there = error == 0 && (wait.revents & POLLOUT) != 0;
    }
  }
  if (there)
    answer = (int)((sceKernelGetProcessTimeWide() - began) / 100);
  close(sock);
  return answer;
}

static void *test_main(void *arg) {
  (void)arg;
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(test.port)};
  int trips[CONN_TRIPS], count = 0;
  if (inet_pton(AF_INET, test.address, &to.sin_addr) == 1) {
    trip(&to);   /* the first one also wakes the Wi-Fi up: not counted */
    for (; count < CONN_TRIPS && !test.stop; count++) {
      trips[count] = trip(&to);
      test.done = count + 1;
      sceKernelDelayThread(TRIP_PAUSE_US);
      /* a PC that is not there: said after three tries, not after thirty */
      if (count == 2 && trips[0] < 0 && trips[1] < 0 && trips[2] < 0) {
        count++;
        break;
      }
    }
  }
  SceNetCtlInfo info;
  test.result.signal = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &info) >= 0 ? (int)info.rssi_percentage : -1;
  conn_judge(trips, count, &test.result);
  SceDateTime now;
  if (sceRtcGetCurrentClockLocalTime(&now) >= 0)
    snprintf(test.result.when, sizeof(test.result.when), "%04u-%02u-%02u %02u:%02u", now.year % 10000u, now.month % 100u,
             now.day % 100u, now.hour % 100u, now.minute % 100u);
  LOGI("test", "connection test: round trip %d.%d ms, +/- %d.%d ms, %d of %d lost, Wi-Fi %d %%, verdict %d",
       test.result.trip_x10 / 10, test.result.trip_x10 % 10, test.result.spread_x10 / 10, test.result.spread_x10 % 10,
       test.result.lost, count, test.result.signal, (int)test.result.verdict);
  test.over = true;
  return NULL;
}

bool conn_test_start(const char *address, uint16_t port, bool away) {
  conn_test_stop();
  memset(&test, 0, sizeof(test));
  snprintf(test.address, sizeof(test.address), "%s", address);
  test.port = port;
  test.result.away = away;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x10000);
  test.created = pthread_create(&test.thread, &attr, test_main, NULL) == 0;
  pthread_attr_destroy(&attr);
  return test.created;
}

float conn_test_progress(conn_result *out) {
  if (!test.over)
    return 0.98f * (float)test.done / CONN_TRIPS;
  conn_test_stop();
  *out = test.result;
  return 1.0f;
}

void conn_test_stop(void) {
  test.stop = true;
  if (test.created)
    pthread_join(test.thread, NULL);
  test.created = false;
}

static void test_path(const char *pc, char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%.400s%s%.120s/connection.txt", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/", pc);
}

bool conn_test_load(const char *pc, conn_result *out) {
  char path[640], line[128] = "";
  memset(out, 0, sizeof(*out));   /* not the result of the PC shown before */
  test_path(pc, path, sizeof(path));
  FILE *f = safe_file_read(path);
  if (!f)
    return false;
  bool ok = fgets(line, sizeof(line), f) != NULL;
  fclose(f);
  return ok && conn_parse(line, out);
}

void conn_test_save(const char *pc, const conn_result *r) {
  char path[640], line[128];
  test_path(pc, path, sizeof(path));
  conn_format(r, line, sizeof(line));
  FILE *f = safe_file_write(path);
  if (!f)
    return;
  bool written = fputs(line, f) >= 0;
  safe_file_done(f, path, written);
}
