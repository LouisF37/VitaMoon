/*
 * PC-side test of the requests to the PC (libgamestream/http.c): each thread
 * gives up its own ones, soon, against a PC that accepts and never answers.
 */
#include "test.h"

#include <arpa/inet.h>
#include <curl/curl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "errors.h"
#include "http.h"

const char *gs_error;

static double now_s(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
unsigned long long sceKernelGetProcessTimeWide(void) { return (unsigned long long)(now_s() * 1e6); }
int sceKernelDelayThread(unsigned int us) { return usleep(us); }
void log_write(int level, const char *tag, const char *format, ...) {}

static char url[64];
static volatile bool give_up;
static bool asked_to_stop(void) { return give_up; }
static volatile int drawn;
static bool never(void) { drawn++; return false; }

static int request(void) {
  PHTTP_DATA data = http_create_data();
  int ret = http_request(url, data);
  http_free_data(data);
  return ret;
}

static int background_result;
static double background_end;
static void *background(void *arg) {
  http_set_cancel(asked_to_stop);
  background_result = request();
  http_set_cancel(NULL);
  background_end = now_s();
  return NULL;
}

int main(void) {
  TEST_BEGIN("requests given up");
  int listener = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t n = sizeof(at);
  bind(listener, (struct sockaddr *)&at, n);
  listen(listener, 8);   /* connections are accepted by the system, never answered */
  getsockname(listener, (struct sockaddr *)&at, &n);
  snprintf(url, sizeof(url), "http://127.0.0.1:%d/serverinfo?a=b", ntohs(at.sin_port));
  curl_global_init(CURL_GLOBAL_ALL);
  http_init("", "", 0);

  /* a game is started while the games are being updated from another thread */
  pthread_t t;
  double began = now_s();
  pthread_create(&t, NULL, background, NULL);
  usleep(300 * 1000);
  http_set_cancel(never);   /* the menus have their own question, and keep it */
  give_up = true;
  pthread_join(t, NULL);
  CHECK(background_result == GS_CANCELLED && background_end - began < 2.0, "the update gives up within a second or so");

  /* the menus wait on, for as long as they were told to */
  give_up = false;
  began = now_s();
  PHTTP_DATA data = http_create_data();
  int ret = http_request_timeout(url, data, 2);
  double took = now_s() - began;
  CHECK(ret == GS_FAILED && took > 1.8 && took < 3.5 && drawn > 0, "the menus are not concerned: 2 s asked, 2 s waited");

  CHECK(http_last_failure() == HTTP_SILENT, "nobody answered: silent");
  int closed = socket(AF_INET, SOCK_STREAM, 0);   /* a port nobody listens to */
  struct sockaddr_in free_at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t free_n = sizeof(free_at);
  bind(closed, (struct sockaddr *)&free_at, free_n);
  getsockname(closed, (struct sockaddr *)&free_at, &free_n);
  close(closed);
  char refused[100];
  snprintf(refused, sizeof(refused), "http://127.0.0.1:%d/serverinfo?a=b", ntohs(free_at.sin_port));
  ret = http_request_timeout(refused, data, 2);
  CHECK(ret != GS_OK && http_last_failure() == HTTP_REFUSED, "the port is closed: the PC is there, not Sunshine");

  /* away: what is given to the connection is given to the whole request */
  http_set_connect_timeout(HTTP_CONNECT_HOME_S + 1);
  began = now_s();
  ret = http_request_timeout(url, data, 1);
  took = now_s() - began;
  CHECK(ret == GS_FAILED && took > 1.8 && took < 3.5, "a longer connection makes a longer request");
  http_set_connect_timeout(HTTP_CONNECT_HOME_S);

  http_set_cancel(asked_to_stop);
  give_up = true;
  CHECK(http_request_timeout(url, data, 10) == GS_CANCELLED, "given up by the menus");
  http_set_cancel(NULL);
  began = now_s();
  CHECK(http_request_timeout(url, data, 1) == GS_FAILED && now_s() - began > 0.8, "no question any more: nothing is given up");
  http_free_data(data);
  http_cleanup();
  curl_global_cleanup();
  return TEST_END();
}
