/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The games of the PC in use; see games.h.
 */
#include "games.h"
#include "boxart.h"
#include "../check_host.h"
#include "../config.h"
#include "../log.h"
#include "../net_address.h"
#include "../route.h"
#include "../safe_file.h"
#include "../sessions.h"
#include "../text.h"
#include "../video/stream_stats.h"

#include "client.h"
#include "errors.h"
#include "http.h"

#include <pthread.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static games_list list;
static void complete(void);

static void data_path(char *out, size_t n, const char *pc, const char *file) {
  size_t l = strlen(config.key_dir);
  const char *sep = l && config.key_dir[l - 1] == '/' ? "" : "/";
  if (pc)
    snprintf(out, n, "%.400s%s%.120s/%s", config.key_dir, sep, pc, file);
  else
    snprintf(out, n, "%.400s%s%s", config.key_dir, sep, file);
}

/* ---------------- the PC in use ---------------- */

int games_pc_index(void) {
  int first = -1;
  for (int i = 0; i < known_devices.count && i < MAX_HOSTS; i++) {
    if (!known_devices.devices[i].paired)
      continue;
    if (config.active_pc[0] && !strcmp(known_devices.devices[i].name, config.active_pc))
      return i;
    if (first < 0)
      first = i;
  }
  return first;
}

device_info_t *games_pc(void) {
  int i = games_pc_index();
  return i < 0 ? NULL : &known_devices.devices[i];
}

void games_use_pc(const char *name) {
  if (strcmp(config.active_pc, name) == 0)
    return;
  games_update_stop();
  snprintf(config.active_pc, sizeof(config.active_pc), "%s", name);
  config_save(config_path, &config);
  games_load();
}

/* ---------------- favourites, and hidden games ---------------- */

/* App ids, one per line in a file, whatever the PC. */
typedef struct {
  const char *file;
  int id[GAMES_MAX];
  int count;
  bool read;
} id_set;
static id_set favourites = {.file = "favorites.txt"};   /* since 1.1 */
static id_set hidden = {.file = "hidden.txt"};

static int set_find(id_set *s, int id) {
  if (!s->read) {
    s->read = true;
    char path[512];
    data_path(path, sizeof(path), NULL, s->file);
    FILE *f = safe_file_read(path);
    int one;
    while (f && s->count < GAMES_MAX && fscanf(f, "%d", &one) == 1)
      s->id[s->count++] = one;
    if (f)
      fclose(f);
  }
  for (int i = 0; i < s->count; i++)
    if (s->id[i] == id)
      return i;
  return -1;
}

/* False when nothing changed. */
static bool set_change(id_set *s, int id, bool on) {
  int at = set_find(s, id);
  if (on == (at >= 0) || (on && s->count >= GAMES_MAX))
    return false;
  if (on)
    s->id[s->count++] = id;
  else
    s->id[at] = s->id[--s->count];
  char path[512];
  data_path(path, sizeof(path), NULL, s->file);
  FILE *f = safe_file_write(path);
  if (!f) {
    LOGW("games", "%s cannot be written: not kept for next time", path);
    return true;
  }
  for (int i = 0; i < s->count; i++)
    fprintf(f, "%d\n", s->id[i]);
  if (!safe_file_done(f, path, true))
    LOGW("games", "%s not fully written: not kept for next time", path);
  return true;
}

void games_set_favourite(int id, bool on) {
  if (set_change(&favourites, id, on))
    complete();
}

void games_set_hidden(int id, bool on) {
  if (set_change(&hidden, id, on))
    complete();
}

/* ---------------- settings for one game ---------------- */

static game_options options[GAMES_MAX];
static int option_count = -1;

static void options_load(void) {
  if (option_count >= 0)
    return;
  option_count = 0;
  char path[512], line[96];
  data_path(path, sizeof(path), NULL, "game_options.txt");
  FILE *f = safe_file_read(path);
  if (!f)
    return;
  while (option_count < GAMES_MAX && fgets(line, sizeof(line), f))
    if (game_options_parse(line, &options[option_count]))
      option_count++;
  fclose(f);
}

game_options games_options(int id) {
  options_load();
  for (int i = 0; i < option_count; i++)
    if (options[i].id == id)
      return options[i];
  return (game_options){.id = id};
}

void games_set_options(const game_options *o) {
  options_load();
  int at = 0;
  while (at < option_count && options[at].id != o->id)
    at++;
  if (!game_options_any(o)) {
    if (at == option_count)
      return;
    options[at] = options[--option_count];
  } else {
    if (at == GAMES_MAX)
      return;
    options[at] = *o;
    if (at == option_count)
      option_count++;
  }
  char path[512];
  data_path(path, sizeof(path), NULL, "game_options.txt");
  FILE *f = safe_file_write(path);
  if (!f) {
    LOGW("games", "the settings of the game are not saved: %s cannot be written", path);
    return;
  }
  for (int i = 0; i < option_count; i++)
    fprintf(f, options[i].buttons[0] ? "%d\t%d\t%d\t%s\n" : "%d\t%d\t%d\n", options[i].id, options[i].display,
            options[i].kbps, options[i].buttons);
  if (!safe_file_done(f, path, true))
    LOGW("games", "the settings of the game are not saved: %s not fully written", path);
}

/* ---------------- the list ---------------- */

static bool read_list(const char *pc, const char *file, games_list *out) {
  char path[640], line[400];
  data_path(path, sizeof(path), pc, file);
  memset(out, 0, sizeof(*out));
  FILE *f = safe_file_read(path);
  if (!f)
    return false;
  bool first = true, ok = true;
  while (ok && fgets(line, sizeof(line), f)) {
    ok = games_parse_line(out, line, first);
    first = false;
  }
  fclose(f);
  return ok && !first;
}

static void write_list(const char *pc, const games_list *g) {
  char path[640];
  data_path(path, sizeof(path), pc, "games.txt");
  FILE *f = safe_file_write(path);
  if (!f) {
    LOGW("games", "%s cannot be written", path);
    return;
  }
  fprintf(f, "%s\ncovers\t%s\n", GAMES_HEADER, g->covers);
  for (int i = 0; i < g->count; i++)
    fprintf(f, "game\t%d\t%s\n", g->game[i].id, g->game[i].name);
  if (!safe_file_done(f, path, true))
    LOGW("games", "%s not fully written", path);
}

/* Up to 1.7 each game had its last session in its own file: they start the
 * list of the sessions, once. */
static void import_sessions(const char *pc) {
  if (sessions_known() || list.count == 0)
    return;
  int found = 0;
  for (int i = 0; i < list.count; i++) {
    stream_last_session old;
    if (!stream_stats_read_last(list.game[i].id, &old) || !old.when[0])
      continue;
    session_entry s;
    memset(&s, 0, sizeof(s));
    snprintf(s.when, sizeof(s.when), "%s", old.when);
    s.id = list.game[i].id;
    s.seconds = old.seconds;
    s.fps_x10 = old.shown_fps_x10;
    s.delay_x10 = old.r2p_ms_x10;
    s.lost = old.lost;
    s.cuts = -1;
    s.sound = s.battery = s.held = -1;
    s.signal = -1;
    snprintf(s.pc, sizeof(s.pc), "%s", pc);
    snprintf(s.name, sizeof(s.name), "%s", list.game[i].name);
    sessions_import(&s);
    found++;
  }
  sessions_import_end();
  LOGI("games", "last sessions taken over from the version before: %d", found);
}

/* What the Vita knows of each game: favourite or hidden, when it was last played. */
static void complete(void) {
  const device_info_t *pc = games_pc();
  for (int i = 0; i < list.count; i++) {
    const session_entry *last = sessions_last_of(pc ? pc->name : "", list.game[i].id);
    list.game[i].favourite = set_find(&favourites, list.game[i].id) >= 0;
    list.game[i].hidden = set_find(&hidden, list.game[i].id) >= 0;
    list.game[i].when = last ? last->when : "";
  }
  games_sort(&list);
}

void games_load(void) {
  static char covers_from[256] = "";
  device_info_t *pc = games_pc();
  if (!pc) {
    memset(&list, 0, sizeof(list));
  } else if (!read_list(pc->name, "games.txt", &list)) {
    read_list(pc->name, "home.txt", &list);
  }
  if (strcmp(covers_from, list.covers) != 0) {
    games_covers_free();
    snprintf(covers_from, sizeof(covers_from), "%s", list.covers);
  }
  if (pc)
    import_sessions(pc->name);
  complete();
}

const games_list *games(void) {
  return &list;
}

const game_entry *games_find(int id) {
  for (int i = 0; i < list.count; i++)
    if (list.game[i].id == id)
      return &list.game[i];
  return NULL;
}

/* ---------------- the update ---------------- */

typedef enum { UPDATE_NONE, UPDATE_RUNNING, UPDATE_ANSWERED, UPDATE_FAILED } update_state;

static struct {
  pthread_t thread;
  bool created;
  volatile int state;          /* update_state */
  volatile bool stop;
  volatile bool hurry;         /* the state of the PC is enough: a game is being started */
  char pc[128], address[256], key_dir[400];
  uint16_t port;
  int running;                 /* the game open on the PC */
  games_list list;             /* what the PC said */
} up;

/* What the PC last said of itself, for a game started soon after. */
static struct {
  SERVER_DATA server;
  char pc[128], address[64];
  uint16_t port;
  SceUInt64 at;                /* 0: nothing, or taken */
  unsigned opened;             /* gs_opened() then */
} said;

void games_forget_server(void) {
  said.at = 0;
}

bool games_take_server(struct _SERVER_DATA *to, const char *pc, const char *address, uint16_t port) {
  if (up.created || !said.at || said.opened != gs_opened() || strcmp(said.pc, pc) != 0 ||
      strcmp(said.address, address) != 0 || said.port != port)
    return false;
  unsigned age_ms = (unsigned)((sceKernelGetProcessTimeWide() - said.at) / 1000);
  said.at = 0;
  if (age_ms > SERVER_FRESH_MS)
    return false;
  gs_move_server(to, &said.server);
  LOGI("host", "%s answered %u ms ago: not asked again", pc, age_ms);
  return true;
}

/* Asked while a request waits for the PC (http_set_cancel). */
static bool update_stopped(void) {
  return up.stop;
}

static void update_ask(void);

static void *update_main(void *arg) {
  (void)arg;
  http_set_cancel(update_stopped);
  update_ask();
  http_set_cancel(NULL);
  if (up.state == UPDATE_RUNNING)
    up.state = UPDATE_FAILED;
  return NULL;
}

static void keep_server(SERVER_DATA *server, const char *address, SceUInt64 at) {
  gs_move_server(&said.server, server);
  snprintf(said.pc, sizeof(said.pc), "%s", up.pc);
  snprintf(said.address, sizeof(said.address), "%s", address);
  said.port = up.port;
  said.opened = gs_opened();
  said.at = at;
}

/* What the thread does; the state stays "running" when the PC gave nothing. */
static void update_ask(void) {
  sceKernelChangeThreadPriority(sceKernelGetThreadId(), 170);   /* below the menus */
  static SERVER_DATA server;
  static char address[256], resolved[64];
  PAPP_LIST apps = NULL;
  memset(&server, 0, sizeof(server));
  snprintf(address, sizeof(address), "%s", up.address);
  char *at = address;
  if (!route_is_ipv4(address))
    at = net_resolve_ipv4(address, resolved, sizeof(resolved)) ? resolved : NULL;
  int ret = GS_FAILED;
  if (at && !up.stop) {
    http_set_connect_timeout(config.away ? HTTP_CONNECT_AWAY_S : HTTP_CONNECT_HOME_S);
    ret = gs_init(&server, at, up.port, up.key_dir, config.save_debug_log ? 3 : 0, true);
    if (ret == GS_UNSUPPORTED_VERSION && config.unsupported_version)
      ret = GS_OK;
  }
  if (ret == GS_OK && !server.paired)
    ret = GS_FAILED;
  const bool known = ret == GS_OK;
  const SceUInt64 known_at = sceKernelGetProcessTimeWide();
  if (known && !up.stop && !up.hurry)
    ret = gs_applist(&server, &apps);
  if (ret != GS_OK || up.stop || up.hurry) {
    xml_free_applist(apps);
    if (known)
      keep_server(&server, at, known_at);
    return;
  }
  /* libgamestream links the games in reverse: put them back in the PC's order */
  int total = 0;
  for (PAPP_LIST a = apps; a; a = a->next)
    total++;
  memset(&up.list, 0, sizeof(up.list));
  boxart_cover_dir(&server, up.list.covers, sizeof(up.list.covers));
  for (int i = total - 1; i >= 0; i--) {
    PAPP_LIST a = apps;
    for (int k = 0; k < i; k++)
      a = a->next;
    games_add(&up.list, a->id, a->name);
  }
  up.running = server.currentGame;
  boxart_prefetch(&server, apps);   /* takes its own copy */
  xml_free_applist(apps);
  keep_server(&server, at, known_at);
  up.state = UPDATE_ANSWERED;
}

void games_update_start(void) {
  device_info_t *pc = games_pc();
  if (up.created || !pc)
    return;
  const char *address = route_address(pc, config.away);
  if (!address[0] || (config.away && !route_internet_address_usable(address)))
    return;
  TEXT_SET(up.pc, pc->name);
  snprintf(up.address, sizeof(up.address), "%s", address);
  data_path(up.key_dir, sizeof(up.key_dir), pc->name, "");
  up.key_dir[strlen(up.key_dir) - 1] = 0;   /* its last slash */
  up.port = pc->port;
  up.stop = up.hurry = false;
  up.state = UPDATE_RUNNING;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x20000);
  up.created = pthread_create(&up.thread, &attr, update_main, NULL) == 0;
  pthread_attr_destroy(&attr);
}

static void update_join(void) {
  if (up.created)
    pthread_join(up.thread, NULL);
  up.created = false;
  up.state = UPDATE_NONE;
}

void games_update_cancel(void) {
  up.stop = true;
}

void games_update_hurry(void) {
  up.hurry = true;
}

bool games_update_running(void) {
  return up.created && up.state == UPDATE_RUNNING;
}

void games_update_stop(void) {
  games_update_cancel();
  update_join();
}

bool games_update_done(int *running) {
  if (!up.created || up.state == UPDATE_RUNNING)
    return false;
  bool answered = up.state == UPDATE_ANSWERED;
  update_join();
  device_info_t *pc = games_pc();
  if (!answered || !pc || strcmp(pc->name, up.pc) != 0)
    return false;
  *running = up.running;
  /* what the Vita adds to each game is not compared */
  if (!games_same(&list, &up.list)) {
    LOGI("games", "%s: %d games", up.pc, up.list.count);
    write_list(up.pc, &up.list);
    if (strcmp(list.covers, up.list.covers) != 0)
      games_covers_free();
    list = up.list;
    import_sessions(up.pc);
    complete();
  }
  return true;
}

/* ---------------- covers ---------------- */

/* As many as three screens of games; the one not drawn for longest goes. */
#define COVERS_KEPT 32
static struct {
  int id;
  vita2d_texture *tex;
  bool blank;            /* there, but empty: the game's name is shown instead */
  SceUInt64 retry_at;    /* not there: looked for again later, it may be on its way */
  unsigned used;
} covers[COVERS_KEPT];
static int cover_count = 0;
static unsigned cover_clock = 0;
static vita2d_texture *going = NULL;   /* freed at the next frame: the GPU may still read it */

vita2d_texture *games_cover(int id) {
  for (int i = 0; i < cover_count; i++) {
    if (covers[i].id == id) {
      covers[i].used = ++cover_clock;
      return covers[i].tex;
    }
  }
  int slot = cover_count;
  if (cover_count == COVERS_KEPT) {
    if (going)
      return NULL;   /* one goes at a time */
    slot = 0;
    for (int i = 1; i < COVERS_KEPT; i++)
      if (covers[i].used < covers[slot].used)
        slot = i;
    going = covers[slot].tex;
  } else {
    cover_count++;
  }
  memset(&covers[slot], 0, sizeof(covers[slot]));
  covers[slot].id = id;
  covers[slot].used = ++cover_clock;
  return NULL;
}

void games_covers_tick(void) {
  if (going) {
    vita2d_free_texture(going);   /* the frame that drew it is over (ui_end waits for the GPU) */
    going = NULL;
  }
  if (!list.covers[0])
    return;
  SceUInt64 now = sceKernelGetProcessTimeWide();
  for (int i = 0; i < cover_count; i++) {
    if (covers[i].tex || covers[i].blank || now < covers[i].retry_at)
      continue;
    covers[i].tex = boxart_load_texture(list.covers, covers[i].id, &covers[i].blank);
    covers[i].retry_at = now + 2000 * 1000ULL;
    return;
  }
}

void games_covers_free(void) {
  for (int i = 0; i < cover_count; i++)
    if (covers[i].tex)
      vita2d_free_texture(covers[i].tex);
  if (going)
    vita2d_free_texture(going);
  going = NULL;
  memset(covers, 0, sizeof(covers));
  cover_count = 0;
}
