/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#include "http.h"
#include "errors.h"

#include <stdbool.h>
#include <string.h>
#include <curl/curl.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <psp2/kernel/processmgr.h>
#include "../src/log.h"

static CURL *curl;
/* One curl handle is shared by every request; the box-art downloader runs on its
 * own thread, so requests are serialised. */
static pthread_mutex_t curl_lock = PTHREAD_MUTEX_INITIALIZER;

static bool debug;

static size_t _write_curl(void *contents, size_t size, size_t nmemb, void *userp)
{
  size_t realsize = size * nmemb;
  PHTTP_DATA mem = (PHTTP_DATA)userp;

  char *bigger = realloc(mem->memory, mem->size + realsize + 1);
  if (bigger == NULL)
    return 0;   /* curl stops there; what was received is freed with the rest */
  mem->memory = bigger;

  memcpy(&(mem->memory[mem->size]), contents, realsize);
  mem->size += realsize;
  mem->memory[mem->size] = 0;

  return realsize;
}

/* Longest wait for the PC to accept a connection. A PC that is off or asleep
 * never answers; without this limit a request to it blocked the menu for curl's
 * default of up to 300 s. 3 s at home as in juanjsebgarcia/vita-moonlight. */
static volatile long connect_timeout_s = HTTP_CONNECT_HOME_S;

void http_set_connect_timeout(long seconds) {
  connect_timeout_s = seconds > 0 ? seconds : HTTP_CONNECT_HOME_S;
}

static bool reuse_connections = false;

/* Keep the connections to the PC open between requests, and resume TLS
 * sessions instead of a full handshake each time (off by default: the original
 * port closes them after every request). */
void http_set_reuse(bool reuse) {
  reuse_connections = reuse;
}

/* From memory rather than from files: nothing is read from the memory card at
 * each request. */
static void set_pem(CURLoption option, const char *pem) {
  struct curl_blob blob = {.data = (void *)pem, .len = strlen(pem), .flags = CURL_BLOB_COPY};
  CURLcode ret = curl_easy_setopt(curl, option, &blob);
  if (ret != CURLE_OK)
    LOGE("http", "certificate or key refused: %s", curl_easy_strerror(ret));
}

int http_init(const char *cert_pem, const char *key_pem, int logLevel) {
  pthread_mutex_lock(&curl_lock);
  /* called once per connection to a PC: release the handle of the previous one */
  if (curl)
    curl_easy_cleanup(curl);
  curl = curl_easy_init();
  debug = logLevel >= 2;
  if (!curl) {
    pthread_mutex_unlock(&curl_lock);
    return GS_FAILED;
  }

  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
  curl_easy_setopt(curl, CURLOPT_SSLENGINE_DEFAULT, 1L);
  curl_easy_setopt(curl, CURLOPT_SSLCERTTYPE,"PEM");
  set_pem(CURLOPT_SSLCERT_BLOB, cert_pem);
  curl_easy_setopt(curl, CURLOPT_SSLKEYTYPE, "PEM");
  set_pem(CURLOPT_SSLKEY_BLOB, key_pem);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, _write_curl);
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_SSL_SESSIONID_CACHE, reuse_connections ? 1L : 0L);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

  pthread_mutex_unlock(&curl_lock);
  return GS_OK;
}

static int http_request_unlocked(char* url, PHTTP_DATA data, long timeout_s);

int http_request(char* url, PHTTP_DATA data) {
  return http_request_timeout(url, data, HTTP_REQUEST_TIMEOUT);
}

/* What http_set_cancel() asked for, by thread: the menus start a game while
 * another thread updates the games, and a third downloads the covers. */
#define CANCEL_THREADS 4
static struct {
  bool (*cancel)(void);   /* NULL: a free place */
  pthread_t thread;
} cancels[CANCEL_THREADS];
static pthread_mutex_t cancels_lock = PTHREAD_MUTEX_INITIALIZER;

void http_set_cancel(bool (*cancel)(void)) {
  int place = -1;
  pthread_mutex_lock(&cancels_lock);
  for (int i = 0; i < CANCEL_THREADS; i++) {
    if (cancels[i].cancel && pthread_equal(pthread_self(), cancels[i].thread)) {
      place = i;
      break;
    }
    if (!cancels[i].cancel && place < 0)
      place = i;
  }
  if (place >= 0) {
    cancels[place].cancel = cancel;
    cancels[place].thread = pthread_self();
  }
  pthread_mutex_unlock(&cancels_lock);
}

static bool (*cancel_of_this_thread(void))(void) {
  bool (*cancel)(void) = NULL;
  pthread_mutex_lock(&cancels_lock);
  for (int i = 0; i < CANCEL_THREADS && !cancel; i++)
    if (cancels[i].cancel && pthread_equal(pthread_self(), cancels[i].thread))
      cancel = cancels[i].cancel;
  pthread_mutex_unlock(&cancels_lock);
  return cancel;
}

static volatile http_failure last_failure = HTTP_SILENT;

http_failure http_last_failure(void) {
  return last_failure;
}

/* The numbers of the Vita's network, which curl reads from the socket as they
 * are; those of the C library are others. */
#define VITA_ENETDOWN 50
#define VITA_ENETUNREACH 51
#define VITA_ECONNREFUSED 61

/* Only what is certain: a PC asleep, or one behind a box that drops the
 * packets, is silent whatever the system calls it. */
static http_failure failure_of(CURLcode res, long os_error) {
  if (res == CURLE_OPERATION_TIMEDOUT)
    return HTTP_SILENT;
  if (res != CURLE_COULDNT_CONNECT)
    return HTTP_BROKEN;
  if (os_error == ECONNREFUSED || os_error == VITA_ECONNREFUSED)
    return HTTP_REFUSED;
  if (os_error == ENETUNREACH || os_error == ENETDOWN || os_error == VITA_ENETUNREACH || os_error == VITA_ENETDOWN)
    return HTTP_NO_WAY;
  return HTTP_SILENT;
}

int http_request_timeout(char* url, PHTTP_DATA data, long timeout_s) {
  bool (*cancel)(void) = cancel_of_this_thread();
  if (cancel)
    return http_request_cancelable(url, data, timeout_s, cancel);
  pthread_mutex_lock(&curl_lock);
  int ret = http_request_unlocked(url, data, timeout_s);
  pthread_mutex_unlock(&curl_lock);
  return ret;
}

/* curl calls it at least once a second while nothing arrives, more often during a
 * transfer; non-zero aborts the transfer (CURLE_ABORTED_BY_CALLBACK). */
static int cancel_progress(void *clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal,
                           curl_off_t ulnow) {
  bool (*cancel)(void) = (bool (*)(void))clientp;
  return cancel && cancel() ? 1 : 0;
}

int http_request_cancelable(char* url, PHTTP_DATA data, long timeout_s, bool (*cancel)(void)) {
  /* Another thread's request may hold the lock for a few seconds: the user
   * can give up during that wait as well. */
  while (pthread_mutex_trylock(&curl_lock) != 0) {
    if (cancel && cancel())
      return GS_CANCELLED;
    sceKernelDelayThread(10 * 1000);
  }
  if (curl) {
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, cancel_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)cancel);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  }
  int ret = http_request_unlocked(url, data, timeout_s);
  if (curl) {
    /* the handle is shared: the other requests run without the callback */
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, NULL);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, NULL);
  }
  pthread_mutex_unlock(&curl_lock);
  return ret;
}

static int http_request_unlocked(char* url, PHTTP_DATA data, long timeout_s) {
  if (!curl) {
    gs_error = "No connection to the PC";
    return GS_FAILED;
  }
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, data);
  curl_easy_setopt(curl, CURLOPT_URL, url);
  long connect_s = connect_timeout_s;
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, connect_s);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT,
                   timeout_s > 0 && connect_s > HTTP_CONNECT_HOME_S ? timeout_s + connect_s - HTTP_CONNECT_HOME_S : timeout_s);
  curl_easy_setopt(curl, CURLOPT_FORBID_REUSE, reuse_connections ? 0L : 1L);

  // The log names the request without its query, which holds the client's
  // identifiers and, for a launch, the stream's key.
  char what[96];
  const char *path = strstr(url, "://");
  path = path ? strchr(path + 3, '/') : NULL;
  snprintf(what, sizeof(what), "%.*s", path ? (int)strcspn(path, "?") : 0, path ? path : "");
  LOGD("http", "request %s", what);
  uint64_t t0 = sceKernelGetProcessTimeWide();

  if (data->size > 0) {
    free(data->memory);
    data->memory = malloc(1);
    if(data->memory == NULL)
      return GS_OUT_OF_MEMORY;

    data->size = 0;
  }
  CURLcode res = curl_easy_perform(curl);
  unsigned ms = (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000);

  if (res == CURLE_ABORTED_BY_CALLBACK) {
    gs_error = "Cancelled";
    LOGI("http", "%s cancelled after %u ms", what, ms);
    return GS_CANCELLED;
  } else if(res != CURLE_OK) {
    gs_error = curl_easy_strerror(res);
    long os_error = 0;
    curl_easy_getinfo(curl, CURLINFO_OS_ERRNO, &os_error);
    last_failure = failure_of(res, os_error);
    LOGW("http", "%s failed after %u ms: %s (system %ld)", what, ms, gs_error, os_error);
    return GS_FAILED;
  } else if (data->memory == NULL) {
    return GS_OUT_OF_MEMORY;
  }

  LOGD("http", "%s answered in %u ms, %u bytes: %.600s", what, ms, (unsigned)data->size, data->memory);

  return GS_OK;
}

void http_cleanup() {
  pthread_mutex_lock(&curl_lock);
  if (curl)
    curl_easy_cleanup(curl);
  curl = NULL;
  pthread_mutex_unlock(&curl_lock);
}

PHTTP_DATA http_create_data() {
  PHTTP_DATA data = malloc(sizeof(HTTP_DATA));
  if (data == NULL)
    return NULL;

  data->memory = malloc(1);
  if(data->memory == NULL) {
    free(data);
    return NULL;
  }
  data->size = 0;

  return data;
}

void http_free_data(PHTTP_DATA data) {
  if (data != NULL) {
    if (data->memory != NULL)
      free(data->memory);

    free(data);
  }
}
