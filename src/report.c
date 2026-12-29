/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The report of a session; see report.h. One thread reads the files, takes
 * out what is private (report_logic.h), then answers the browsers: several at
 * once, since a phone opens connections ahead that it may never use.
 */
#include "report.h"
#include "report_logic.h"
#include "app_info.h"
#include "config.h"
#include "device.h"
#include "i18n.h"
#include "log.h"

#include <psp2/io/dirent.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/rng.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define FILES_MAX  24
#define BYTES_MAX  (24 * 1024 * 1024)
#define CLIENTS    8
#define PORT_FIRST 8080
#define PORT_TRIES 8
#define QUIET_US   (20 * 1000 * 1000ULL)   /* a connection that says nothing is closed */

typedef struct {
  char name[64];             /* as the phone saves it */
  char title[96];            /* above it in the file that holds them all */
  char *data;
  size_t size;
} report_file;

static struct {
  pthread_t thread;
  bool created;
  volatile bool stop;
  volatile int state;        /* report_state */
  session_entry session;
  char next[20], ip[48], token[8], url[96], whole[64];
  report_file file[FILES_MAX];
  int count;
  char page[6000];
  size_t page_size, whole_size;
} r;

/* ---------------- the files ---------------- */

static void stats_dir(char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%.400s%sstats", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/");
}

static char *read_whole(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  char *data = NULL;
  long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  if (n > 0 && n < BYTES_MAX && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t)n)) != NULL)
    *size = fread(data, 1, (size_t)n, f);
  fclose(f);
  return data;
}

static int by_name(const void *a, const void *b) {
  return strcmp(((const report_file *)a)->name, ((const report_file *)b)->name);
}

static void read_files(void) {
  static report_private secret;
  memset(&secret, 0, sizeof(secret));
  devices_lock();
  for (int i = 0; i < known_devices.count; i++) {
    report_add_name(&secret, known_devices.devices[i].name);
    if (known_devices.devices[i].host[0])
      report_add_name(&secret, known_devices.devices[i].host);
    const char *external = known_devices.devices[i].external;
    if (external[0] && !isdigit((unsigned char)external[0]))   /* a DynDNS name */
      report_add_name(&secret, external);
  }
  devices_unlock();
  if (r.session.pc[0])
    report_add_name(&secret, r.session.pc);

  char dir[512], path[640];
  stats_dir(dir, sizeof(dir));
  SceUID d = sceIoDopen(dir);
  if (d < 0)
    return;
  SceIoDirent ent;
  memset(&ent, 0, sizeof(ent));
  while (r.count < FILES_MAX && sceIoDread(d, &ent) > 0) {
    const char *stamp = stats_session_stamp(ent.d_name);
    if (stamp && report_has_stream(&r.session, r.next, stamp))
      snprintf(r.file[r.count++].name, sizeof(r.file[0].name), "%s", ent.d_name);
    memset(&ent, 0, sizeof(ent));
  }
  sceIoDclose(d);
  qsort(r.file, (size_t)r.count, sizeof(r.file[0]), by_name);
  if (r.count && r.count < FILES_MAX)   /* how long the last starts took, to compare with */
    snprintf(r.file[r.count++].name, sizeof(r.file[0].name), "%s", "starts.csv");

  size_t total = 0;
  int kept = 0;
  for (int i = 0; i < r.count && !r.stop; i++) {
    size_t size = 0;
    snprintf(path, sizeof(path), "%s/%s", dir, r.file[i].name);
    char *raw = read_whole(path, &size);
    if (!raw)
      continue;
    /* the figures have no names in them, and are most of the bytes */
    bool figures = strstr(r.file[i].name, ".csv") != NULL;
    char *clean = figures ? raw : malloc(report_clean_room(size));
    if (clean && !figures) {
      size = report_clean(&secret, raw, size, clean);
      free(raw);
      char *fit = realloc(clean, size + 1);
      clean = fit ? fit : clean;
    }
    if (!clean || total + size > BYTES_MAX) {
      free(clean ? clean : raw);
      LOGW("report", "%s left out: too large", r.file[i].name);
      continue;
    }
    total += size;
    report_file *f = &r.file[kept];
    if (kept != i)
      *f = r.file[i];
    char name[sizeof(f->name)];
    memcpy(name, f->name, sizeof(name));
    snprintf(f->title, sizeof(f->title), "%s===== %s =====\n", kept ? "\n" : "", name);
    f->data = clean;
    f->size = size;
    r.whole_size += strlen(f->title) + size;
    kept++;
  }
  r.count = kept;
}

/* ---------------- the page ---------------- */

static void say_size(size_t bytes, char *out, size_t n) {
  if (bytes < 1000 * 1000)
    snprintf(out, n, tr("%u KB"), (unsigned)((bytes + 999) / 1000));
  else
    snprintf(out, n, tr("%u.%u MB"), (unsigned)(bytes / 1000000), (unsigned)(bytes / 100000 % 10));
}

/* Text of the user's (the name of a game) in the page. */
static void escape(const char *in, char *out, size_t n) {
  size_t w = 0;
  out[0] = 0;
  for (; *in && w + 7 < n; in++) {
    const char *as = *in == '<' ? "&lt;" : *in == '>' ? "&gt;" : *in == '&' ? "&amp;" : *in == '"' ? "&quot;" : NULL;
    if (as)
      w += (size_t)snprintf(out + w, n - w, "%s", as);
    else
      out[w++] = *in;
    out[w] = 0;
  }
}

static void make_page(void) {
  static char page[sizeof(r.page)];
  char name[400], size[32];
  escape(r.session.name, name, sizeof(name));
  say_size(r.whole_size, size, sizeof(size));
  static const char k_languages[LANG_COUNT][3] = {"en", "fr", "es"};
  int lang = i18n_language();
  size_t w = (size_t)snprintf(
      page, sizeof(page),
      "<!doctype html><html lang=\"%s\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,"
      "initial-scale=1\"><title>" APP_NAME "</title><style>"
      "body{margin:0;background:#0b0c0f;color:#eceef2;font:17px/1.45 -apple-system,system-ui,sans-serif}"
      "main{max-width:34rem;margin:auto;padding:28px 20px}h1{font-size:24px;margin:0 0 4px}p{color:#a9aeb8;margin:0 0 20px}"
      "a.main{display:block;background:#eab54f;color:#15130c;text-align:center;font-weight:600;padding:15px;border-radius:14px;"
      "text-decoration:none;margin:0 0 20px}ul{list-style:none;padding:0;margin:0}li{border-top:1px solid #24272e}"
      "li a{display:flex;justify-content:space-between;gap:12px;color:#eceef2;text-decoration:none;padding:13px 0;font-size:15px}"
      "li span{color:#a9aeb8;white-space:nowrap}</style><main><h1>%s</h1><p>%s</p>"
      "<a class=\"main\" href=\"/%s/%s\" download>%s \xC2\xB7 %s</a><p>%s</p><ul>",
      k_languages[lang >= 0 && lang < LANG_COUNT ? lang : 0], name, r.session.when, r.token, r.whole,
      tr("Download the report"), size,
      tr("Everything in one file. Your addresses and the names of your PCs have been taken out. The same, file by file:"));
  for (int i = 0; i < r.count && w < sizeof(page); i++) {
    say_size(r.file[i].size, size, sizeof(size));
    w += (size_t)snprintf(page + w, sizeof(page) - w, "<li><a href=\"/%s/%s\" download>%s <span>%s</span></a>", r.token,
                          r.file[i].name, r.file[i].name, size);
  }
  if (w < sizeof(page))
    w += (size_t)snprintf(page + w, sizeof(page) - w, "</ul></main></html>");
  r.page_size = w < sizeof(page) ? w : sizeof(page) - 1;
  memcpy(r.page, page, sizeof(page));
}

/* ---------------- the browsers ---------------- */

typedef struct {
  int sock;                  /* -1: free */
  SceUInt64 last;            /* when something last went through */
  char request[1500];
  int received;
  bool answering, ending;
  char head[400];
  size_t head_size, sent;    /* sent: of the headers and what follows them */
  int file;                  /* what follows: a file, -1: the page, -2: all of them, -3: nothing */
} client;
static client clients[CLIENTS];

static void set_waiting(int sock) {
#ifdef __vita__
  int on = 1;
  setsockopt(sock, SOL_SOCKET, SO_NONBLOCK, (const char *)&on, sizeof(on));
#endif
  (void)sock;
}

static void client_end(client *c) {
  if (c->sock >= 0)
    close(c->sock);
  c->sock = -1;
}

/* The piece of the answer that starts `at` bytes into it; NULL at its end. */
static const char *piece(const client *c, size_t at, size_t *n) {
  if (at < c->head_size) {
    *n = c->head_size - at;
    return c->head + at;
  }
  at -= c->head_size;
  if (c->file == -1 || c->file >= 0) {
    const char *data = c->file == -1 ? r.page : r.file[c->file].data;
    size_t size = c->file == -1 ? r.page_size : r.file[c->file].size;
    *n = at < size ? size - at : 0;
    return at < size ? data + at : NULL;
  }
  for (int i = 0; c->file == -2 && i < r.count; i++) {
    size_t title = strlen(r.file[i].title);
    if (at < title) {
      *n = title - at;
      return r.file[i].title + at;
    }
    at -= title;
    if (at < r.file[i].size) {
      *n = r.file[i].size - at;
      return r.file[i].data + at;
    }
    at -= r.file[i].size;
  }
  return NULL;
}

static void answer(client *c) {
  char name[96] = "";
  bool head = false;
  report_ask ask = report_read_request(c->request, r.token, name, sizeof(name), &head);
  if (ask == REPORT_ASK_MORE) {
    if (c->received >= (int)sizeof(c->request) - 1)
      client_end(c);
    return;
  }
  size_t size = 0;
  const char *type = "text/plain; charset=utf-8";
  c->file = -3;
  if (ask == REPORT_ASK_PAGE) {
    c->file = -1;
    size = r.page_size;
    type = "text/html; charset=utf-8";
    if (r.state == REPORT_WAITING)
      r.state = REPORT_OPENED;
  } else if (ask == REPORT_ASK_FILE && !strcmp(name, r.whole)) {
    c->file = -2;
    size = r.whole_size;
  } else if (ask == REPORT_ASK_FILE) {
    for (int i = 0; i < r.count; i++) {
      if (!strcmp(name, r.file[i].name)) {
        c->file = i;
        size = r.file[i].size;
        type = strstr(name, ".csv") ? "text/csv; charset=utf-8" : type;
      }
    }
  }
  char save[140] = "";
  if (c->file >= 0 || c->file == -2)
    snprintf(save, sizeof(save), "Content-Disposition: attachment; filename=\"%s\"\r\n", name);
  int n = snprintf(c->head, sizeof(c->head),
                   "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n%sCache-Control: no-store\r\n"
                   "Connection: close\r\n\r\n",
                   ask == REPORT_ASK_BAD ? "405 Method Not Allowed" : c->file == -3 ? "404 Not Found" : "200 OK", type,
                   (unsigned)size, save);
  c->head_size = (size_t)n;
  if (head)
    c->file = -3;
  c->answering = true;
}

static void client_send(client *c) {
  size_t n;
  const char *data = piece(c, c->sent, &n);
  if (!data) {
    if (c->file >= 0 || c->file == -2) {
      LOGI("report", "file sent, %u bytes", (unsigned)(c->sent - c->head_size));
      r.state = REPORT_SENT;
    }
    shutdown(c->sock, SHUT_WR);   /* the phone closes once it has read it all */
    c->ending = true;
    return;
  }
  ssize_t done = send(c->sock, data, n > 32 * 1024 ? 32 * 1024 : n, MSG_DONTWAIT | MSG_NOSIGNAL);
  if (done > 0) {
    c->sent += (size_t)done;
    c->last = sceKernelGetProcessTimeWide();
  } else if (done < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
    client_end(c);
  }
}

static void client_read(client *c) {
  char drop[256];
  bool asking = !c->answering;
  char *to = asking ? c->request + c->received : drop;
  size_t room = asking ? sizeof(c->request) - 1 - (size_t)c->received : sizeof(drop);
  ssize_t n = recv(c->sock, to, room, MSG_DONTWAIT);
  if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
    client_end(c);
  } else if (n > 0 && asking) {
    c->received += (int)n;
    c->request[c->received] = 0;
    c->last = sceKernelGetProcessTimeWide();
    answer(c);
  }
}

static int listen_on(int *port) {
  for (int i = 0; i < PORT_TRIES; i++) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
      return -1;
    int on = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof(on));
    struct sockaddr_in at;
    memset(&at, 0, sizeof(at));
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_ANY);
    at.sin_port = htons((uint16_t)(PORT_FIRST + i));
    if (bind(sock, (struct sockaddr *)&at, sizeof(at)) == 0 && listen(sock, CLIENTS) == 0) {
      *port = PORT_FIRST + i;
      return sock;
    }
    close(sock);
  }
  return -1;
}

static void serve(int listener) {
  for (int i = 0; i < CLIENTS; i++)
    clients[i].sock = -1;
  while (!r.stop) {
    struct pollfd wait[CLIENTS + 1];
    client *who[CLIENTS + 1] = {NULL};
    int n = 0;
    wait[n] = (struct pollfd){.fd = listener, .events = POLLIN};
    who[n++] = NULL;
    SceUInt64 now = sceKernelGetProcessTimeWide();
    for (int i = 0; i < CLIENTS; i++) {
      client *c = &clients[i];
      if (c->sock >= 0 && now - c->last > (c->ending ? QUIET_US / 8 : QUIET_US))
        client_end(c);
      if (c->sock < 0)
        continue;
      wait[n] = (struct pollfd){.fd = c->sock, .events = c->answering && !c->ending ? POLLOUT : POLLIN};
      who[n++] = c;
    }
    if (poll(wait, (nfds_t)n, 150) <= 0)
      continue;
    for (int i = 1; i < n; i++) {
      if (!wait[i].revents)
        continue;
      if (wait[i].events == POLLOUT && (wait[i].revents & POLLOUT))
        client_send(who[i]);
      else
        client_read(who[i]);
    }
    if (wait[0].revents & POLLIN) {
      int sock = accept(listener, NULL, NULL);
      client *c = NULL;
      for (int i = 0; i < CLIENTS && !c; i++)
        c = clients[i].sock < 0 ? &clients[i] : NULL;
      if (sock >= 0 && !c)   /* all taken: the quietest one leaves its place */
        for (int i = 0; i < CLIENTS; i++)
          if (!clients[i].answering && (!c || clients[i].last < c->last))
            c = &clients[i];
      if (sock >= 0 && c) {
        client_end(c);
        memset(c, 0, sizeof(*c));
        c->sock = sock;
        c->last = sceKernelGetProcessTimeWide();
        set_waiting(sock);
      } else if (sock >= 0) {
        close(sock);
      }
    }
  }
  for (int i = 0; i < CLIENTS; i++)
    client_end(&clients[i]);
}

static void *report_main(void *arg) {
  (void)arg;
  SceUInt64 began = sceKernelGetProcessTimeWide();
  read_files();
  if (r.count == 0) {
    r.state = REPORT_NO_FILES;
    return NULL;
  }
  static const char k_letters[] = "abcdefghjkmnpqrstuvwxyz23456789";   /* none that look alike */
  unsigned char random[6] = {0};
  sceKernelGetRandomNumber(random, sizeof(random));
  for (int i = 0; i < 6; i++)
    r.token[i] = k_letters[random[i] % (sizeof(k_letters) - 1)];
  snprintf(r.whole, sizeof(r.whole), APP_NAME "-%.4s%.2s%.2s-%.2s%.2s.txt", r.session.when, r.session.when + 5,
           r.session.when + 8, r.session.when + 11, r.session.when + 14);
  make_page();
  int port = 0, listener = listen_on(&port);
  if (listener < 0) {
    LOGW("report", "no port to answer on (%d)", errno);
    r.state = REPORT_NO_NETWORK;
    return NULL;
  }
  snprintf(r.url, sizeof(r.url), "http://%s:%d/%s", r.ip, port, r.token);
  LOGI("report", "%d files, %u bytes, ready in %u ms, port %d", r.count, (unsigned)r.whole_size,
       (unsigned)((sceKernelGetProcessTimeWide() - began) / 1000), port);
  r.state = REPORT_WAITING;
  serve(listener);
  close(listener);
  return NULL;
}

bool report_start(const session_entry *s, const char *next, const char *ip) {
  report_stop();
  memset(&r, 0, sizeof(r));
  r.session = *s;
  snprintf(r.next, sizeof(r.next), "%s", next);
  snprintf(r.ip, sizeof(r.ip), "%s", ip);
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x20000);
  r.created = pthread_create(&r.thread, &attr, report_main, NULL) == 0;
  pthread_attr_destroy(&attr);
  return r.created;
}

report_state report_get_state(void) {
  return (report_state)r.state;
}

const char *report_address(void) {
  return r.url;
}

size_t report_size(void) {
  return r.whole_size;
}

void report_stop(void) {
  r.stop = true;
  if (r.created)
    pthread_join(r.thread, NULL);
  r.created = false;
  for (int i = 0; i < r.count; i++)
    free(r.file[i].data);
  r.count = 0;
}
