/*
 * Updating VitaMoon from itself: src/update.c and src/vpk.c as they are, with a
 * folder of this computer in the place of the Vita's card and a server that
 * plays GitHub, well and badly.
 */
#include "test.h"
#include "update.h"
#include "vpk.h"
#include "config.h"
#include "i18n.h"
#include "log.h"

#include <psp2/io/devctl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/rtc.h>
#undef st_atime
#undef st_ctime
#undef st_mtime

#include <openssl/evp.h>
#include <arpa/inet.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------------- the Vita ---------------- */

CONFIGURATION config;
char test_app[200], test_api[100];
static const char *scripts;         /* where make_vpk.py is */
static char refuse_rename[64];      /* a name the system keeps open */
static uint64_t card_left = 1u << 30;
static int restarts;
static bool locked = true;           /* the folder of the app, until app0: is let go of */
static int locked_writes;
static char spoil[64];              /* a file that reaches its place damaged */

void log_write(log_level level, const char *tag, const char *fmt, ...) {
  if (!getenv("TEST_LOG"))
    return;
  va_list va;
  va_start(va, fmt);
  printf("    [%s] ", tag);
  vprintf(fmt, va);
  printf("\n");
  va_end(va);
}
static void writing(const char *path) {
  if (locked && !strncmp(path, test_app, strlen(test_app)))
    locked_writes++;
}
int sceAppMgrUmount(const char *mount) { locked = strcmp(mount, "app0:") != 0; return 0; }
int sceIoGetstat(const char *path, SceIoStat *st) { struct stat s; return stat(path, &s) == 0 ? 0 : -1; }
int sceIoMkdir(const char *path, SceMode mode) { writing(path); return mkdir(path, 0755) == 0 ? 0 : -1; }
int sceIoRmdir(const char *path) { return rmdir(path) == 0 ? 0 : -1; }
int sceIoRemove(const char *path) { writing(path); return unlink(path) == 0 ? 0 : -1; }
/* as on the Vita: never over a file that is there */
int sceIoRename(const char *from, const char *to) {
  if (access(to, F_OK) == 0)
    return -17;
  if (refuse_rename[0] && strstr(from, refuse_rename))
    return -16;
  writing(to);
  if (rename(from, to) != 0)
    return -1;
  if (spoil[0] && strstr(to, spoil) && !strncmp(to, test_app, strlen(test_app)) && strstr(from, ".new")) {
    FILE *f = fopen(to, "ab");
    fputc('!', f);
    fclose(f);
  }
  return 0;
}
static DIR *folders[4];
SceUID sceIoDopen(const char *path) {
  for (int i = 0; i < 4; i++)
    if (!folders[i])
      return (folders[i] = opendir(path)) ? i : -1;
  return -1;
}
int sceIoDread(SceUID d, SceIoDirent *out) {
  struct dirent *e = readdir(folders[d]);
  if (e)
    snprintf(out->d_name, sizeof(out->d_name), "%s", e->d_name);
  return e != NULL;
}
int sceIoDclose(SceUID d) { closedir(folders[d]); folders[d] = NULL; return 0; }
static int card_answer;
int sceIoDevctl(const char *dev, unsigned int cmd, void *in, int in_size, void *out, int out_size) {
  SceIoDevInfo *info = out;
  THAT(!strcmp(dev, "ux0:") && cmd == 0x3001 && out_size == sizeof(*info));
  info->max_size = 60LL << 30;
  info->free_size = (SceOff)card_left;
  return card_answer;
}
int sceAppMgrLoadExec(const char *path, char *const argv[], const void *opt) { restarts++; return 0; }
int sceRtcGetCurrentClockLocalTime(SceDateTime *t) { *t = (SceDateTime){.year = 2026, .month = 12, .day = 26}; return 0; }
int sceKernelDelayThread(SceUInt us) { return 0; }
int sceKernelGetThreadId(void) { return 0; }
int sceKernelChangeThreadPriority(SceUID id, int priority) { return 0; }

/* ---------------- GitHub ---------------- */

static int port;
static char page[20000];            /* what it answers for the versions */
static int page_code = 200;
static char asked[200];             /* the last path asked */
static char *file_data;
static size_t file_size;
static enum { GIVE, CUT, HANG } file_way;

static void *serve(void *arg) {
  int listener = *(int *)arg;
  for (;;) {
    int s = accept(listener, NULL, NULL);
    char in[2000], out[300], path[160] = "";
    ssize_t n = recv(s, in, sizeof(in) - 1, 0);
    if (n <= 0) { close(s); continue; }
    in[n] = 0;
    sscanf(in, "GET %159s", path);
    snprintf(asked, sizeof(asked), "%s", path);
    if (!strncmp(path, "/api", 4)) {
      n = snprintf(out, sizeof(out), "HTTP/1.1 %d X\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", page_code, strlen(page));
      send(s, out, n, MSG_NOSIGNAL);
      send(s, page, strlen(page), MSG_NOSIGNAL);
    } else if (!strncmp(path, "/files/", 7)) {   /* GitHub sends elsewhere first */
      n = snprintf(out, sizeof(out), "HTTP/1.1 302 X\r\nLocation: http://127.0.0.1:%d/store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", port);
      send(s, out, n, MSG_NOSIGNAL);
    } else {
      n = snprintf(out, sizeof(out), "HTTP/1.1 200 X\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", file_size);
      send(s, out, n, MSG_NOSIGNAL);
      send(s, file_data, file_way == GIVE ? file_size : file_size / 2, MSG_NOSIGNAL);
      if (file_way == HANG)
        usleep(700 * 1000);
    }
    shutdown(s, SHUT_RDWR);
    close(s);
  }
  return NULL;
}

/* ---------------- helpers ---------------- */

static char root[] = "/tmp/vitamoon-update-XXXXXX";

static void in_app(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", test_app, name); }

static bool holds(const char *name, const char *start) {
  char path[400], text[64] = "";
  in_app(path, sizeof(path), name);
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  size_t n = fread(text, 1, strlen(start), f);
  fclose(f);
  return n == strlen(start) && !memcmp(text, start, n);
}

static bool in_data(const char *name) {
  char path[400];
  snprintf(path, sizeof(path), "%s/data/%s", root, name);
  return access(path, F_OK) == 0;
}

static int count_ending(const char *folder, const char *end) {
  char command[600];
  snprintf(command, sizeof(command), "find '%s' -name '*%s' | wc -l", folder, end);
  FILE *f = popen(command, "r");
  int n = -1;
  if (fscanf(f, "%d", &n) != 1) n = -1;
  pclose(f);
  return n;
}

static void package(const char *title, const char *word, const char *extra) {
  char command[900], path[300];
  snprintf(path, sizeof(path), "%s/new.vpk", root);
  snprintf(command, sizeof(command), "python3 '%s/make_vpk.py' '%s' %s %s %s", scripts, path, title, word, extra);
  if (system(command) != 0)
    exit(2);
  FILE *f = fopen(path, "rb");
  fseek(f, 0, SEEK_END);
  file_size = (size_t)ftell(f);
  rewind(f);
  free(file_data);
  file_data = malloc(file_size);
  if (fread(file_data, 1, file_size, f) != file_size)
    exit(2);
  fclose(f);
}

static void sum_of(const char *data, size_t n, char out[65]) {
  unsigned char sum[32];
  unsigned int l;
  EVP_Digest(data, n, sum, &l, EVP_sha256(), NULL);
  for (int i = 0; i < 32; i++)
    snprintf(out + i * 2, 3, "%02x", sum[i]);
}

/* What GitHub says of one version. */
static int say_version(char *out, size_t n, const char *tag, const char *sum) {
  return snprintf(out, n,
      "{\"url\":\"x\",\"tag_name\":\"%s\",\"draft\":false,\"prerelease\":true,\"published_at\":\"2026-12-26T10:00:00Z\",\"assets\":["
      "{\"name\":\"vitamoon-%s.elf.xz\",\"size\":9999999,\"digest\":null,\"browser_download_url\":\"http://127.0.0.1:%d/files/a.xz\"},"
      "{\"name\":\"vitamoon-%s.vpk\",\"uploader\":{\"login\":\"b[o]t\"},\"size\":%zu,\"digest\":\"sha256:%s\","
      "\"browser_download_url\":\"http://127.0.0.1:%d/files/%s.vpk\"}],"
      "\"body\":\"Intro\\r\\n\\r\\n**What it brought.** The `short` story.\\r\\n\\r\\nMore\\r\\n<!-- vitamoon:fr L'histoire \\u00e9crite. -->\"}",
      tag, tag, port, tag, file_size, sum, port, tag);
}

static update_state wait_end(void) {
  for (int i = 0; i < 1000; i++) {
    update_state s = update_get_state();
    if (s != UPDATE_ASKING && s != UPDATE_DOWNLOADING && s != UPDATE_INSTALLING)
      return s;
    usleep(5000);
  }
  return update_get_state();
}

static void old_app(void) {
  char command[900];
  snprintf(command, sizeof(command),
           "rm -rf '%s' && mkdir -p '%s/assets' '%s/sce_sys/package' && cd '%s' && printf 'old program' > eboot.bin && "
           "printf old > assets/icon.png && printf old > assets/gone.ttf && printf old > sce_sys/param.sfo && "
           "printf keep > sce_sys/package/head.bin", test_app, test_app, test_app, test_app);
  if (system(command) != 0)
    exit(2);
}

static bool app_is_old(void) {
  return holds("eboot.bin", "old program") && holds("assets/icon.png", "old") && holds("assets/gone.ttf", "old") &&
         count_ending(test_app, ".new") == 0 && count_ending(test_app, ".old") == 0;
}

static bool app_is(const char *word) {
  return holds("eboot.bin", word) && holds("assets/icon.png", word) && !holds("assets/gone.ttf", "old") &&
         holds("sce_sys/livearea/contents/template.xml", word) && holds("sce_sys/package/head.bin", "keep") &&
         count_ending(test_app, ".new") == 0 && count_ending(test_app, ".old") == 0;
}

/* ---------------- the tests ---------------- */

static void offer(const char *tag) {
  char sum[65];
  sum_of(file_data, file_size, sum);
  say_version(page, sizeof(page), tag, sum);
  update_ask();
  wait_end();
}

static void test_ask(void) {
  /* this build is a final one (VERSION_TEXT, run.sh): only final versions count */
  offer("v2.1.0");
  THAT(update_get_state() == UPDATE_OFFERED && !strcmp(asked, "/api/latest"));
  THAT(!strcmp(update_offered()->version, "2.1.0") && !strcmp(update_offered()->date, "2026-12-26") &&
       !strcmp(update_offered()->notes, "L'histoire \xC3\xA9""crite.") && update_offered()->size == file_size);
  config.language = LANG_ES;
  offer("v2.1.0");
  THAT(!strcmp(update_offered()->notes, "The short story."));
  offer("v2.0.0");
  THAT(update_get_state() == UPDATE_LATEST);
  offer("v2.1.0-beta.1");
  THAT(update_get_state() == UPDATE_FAILED && update_why() == UPDATE_ODD_ANSWER);
  config.check_betas = true;
  offer("v2.1.0-beta.1");
  THAT(update_get_state() == UPDATE_OFFERED && !strcmp(asked, "/api?per_page=8"));

  /* a list: the latest version, not the first of the list; other pages and other people's files left out */
  char one[4000], sum[65];
  sum_of(file_data, file_size, sum);
  int n = snprintf(page, sizeof(page), "[ {\"tag_name\":\"build-main\",\"assets\":[]}, ");
  const char *const tags[] = {"v2.0.1-beta.2", "v2.0.1-beta.10", "v2.0.0"};
  for (int i = 0; i < 3; i++) {
    say_version(one, sizeof(one), tags[i], sum);
    n += snprintf(page + n, sizeof(page) - n, "%s%s", i ? "," : "", one);
  }
  snprintf(page + n, sizeof(page) - n, ",{\"tag_name\":\"v9.0.0\",\"assets\":[{\"name\":\"x.vpk\",\"size\":%zu,"
           "\"browser_download_url\":\"https://example.com/x.vpk\"}]}]", file_size);
  update_ask();
  THAT(wait_end() == UPDATE_OFFERED && !strcmp(update_offered()->version, "2.0.1-beta.10"));
  config.check_betas = false;

  strcpy(page, "{\"message\":\"API rate limit exceeded\"}");
  page_code = 403;
  update_ask();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_ODD_ANSWER);
  page_code = 200;
  strcpy(page, "<html>Sign in to the Wi-Fi</html>");   /* a hotel */
  update_ask();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_ODD_ANSWER);
  char right[100];
  strcpy(right, test_api);
  strcpy(test_api, "http://127.0.0.1:1/api");
  update_ask();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_NO_ANSWER);
  strcpy(test_api, right);
}

static void test_download(void) {
  offer("v2.1.0");
  update_download();
  THAT(wait_end() == UPDATE_READY && update_progress() == 1.0f && in_data("update/VitaMoon-2.1.0.vpk"));
  file_way = CUT;
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_CUT && !in_data("update/VitaMoon-2.1.0.vpk") &&
       !in_data("update/VitaMoon-2.1.0.vpk.part"));
  file_way = HANG;   /* stopped by the user */
  update_download();
  usleep(100 * 1000);
  THAT(update_get_state() == UPDATE_DOWNLOADING && update_progress() > 0.4f && update_progress() < 0.6f);
  update_stop();
  THAT(update_get_state() == UPDATE_IDLE && !in_data("update/VitaMoon-2.1.0.vpk.part"));
  file_way = GIVE;
  file_data[file_size / 2] ^= 1;   /* one bit */
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_DAMAGED && !in_data("update/VitaMoon-2.1.0.vpk"));
  file_data[file_size / 2] ^= 1;
  file_size += 5;                  /* longer than it was said */
  file_data = realloc(file_data, file_size);
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_DAMAGED);
  file_size -= 5;
  card_left = file_size * 3;
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_CARD_FULL);
  unsigned left, needed;
  THAT(update_room(&left, &needed) && left == file_size * 3 / 1000000 && needed == (file_size * 4 + 999999) / 1000000);
  card_answer = -1;                /* a card that does not say: never in the way */
  update_download();
  THAT(wait_end() == UPDATE_READY && !update_room(&left, &needed));
  card_answer = 0;
  card_left = 23ULL << 30;         /* the one that 2.0.0-rc.4 called full */
  update_download();
  THAT(wait_end() == UPDATE_READY);
  card_left = 1u << 30;
  package("OTHER0001", "wrong", "");   /* a good package, of something else */
  offer("v2.1.0");
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_DAMAGED);
  package("VMOON0001", "wrong", "../outside.txt");
  offer("v2.1.0");
  update_download();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_DAMAGED);
  THAT(app_is_old());
}

static void ready(const char *word, const char *extra) {
  old_app();
  package("VMOON0001", word, extra);
  offer("v2.1.0");
  update_download();
  if (wait_end() != UPDATE_READY)
    printf("    not ready\n");
}

static void test_install(void) {
  ready("fresh", "assets/deep/er/new.txt");
  update_install();
  THAT(wait_end() == UPDATE_INSTALLED && update_progress() == 1.0f);
  THAT(app_is("fresh") && holds("assets/deep/er/new.txt", "fresh") && holds("sce_sys/param.sfo", "\0PSF"));
  THAT(in_data("update/VitaMoon-2.1.0.vpk"));   /* until the new one has started */
  THAT(!update_restart() && restarts == 1);
  /* started, but still this version: said, put away */
  THAT(!update_settle() && !in_data("update"));

  /* the system keeps the program open: written over */
  ready("other", "");
  strcpy(refuse_rename, "/eboot.bin");
  update_install();
  THAT(wait_end() == UPDATE_INSTALLED && app_is("other"));
  refuse_rename[0] = 0;

  /* a file cannot be written: nothing has changed */
  ready("third", "");
  char path[400];
  in_app(path, sizeof(path), "assets/icon.png.new");
  mkdir(path, 0755);
  update_install();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_CARD_FULL);
  rmdir(path);
  THAT(app_is_old() && !in_data("update/state.txt"));
}

static void set_state(const char *word, const char *from, const char *to) {
  char path[400];
  snprintf(path, sizeof(path), "%s/data/update/state.txt", root);
  FILE *f = fopen(path, "w");
  fprintf(f, "%s\t%s\t%s\n", word, from, to);
  fclose(f);
}

static bool gone_soon(void) {
  for (int i = 0; i < 400 && in_data("update"); i++)
    usleep(5000);
  return !in_data("update");
}

/* Installed as this version, so that the next starts are its own. */
static void installed_as_this(const char *word, const char *extra) {
  ready(word, extra);
  update_install();
  if (wait_end() != UPDATE_INSTALLED)
    printf("    not installed\n");
  char from[400], to[400];
  snprintf(from, sizeof(from), "%s/data/update/VitaMoon-2.1.0.vpk", root);
  snprintf(to, sizeof(to), "%s/data/update/VitaMoon-2.0.0.vpk", root);
  rename(from, to);
  set_state("done", "v1.7.0", "2.0.0");
}

static void test_way_back(void) {
  /* the first screen shows: the version before is thrown away */
  installed_as_this("fresh", "");
  THAT(in_data("update/before/eboot.bin") && in_data("update/before/assets/gone.ttf"));
  THAT(update_settle() && update_just_done() && in_data("update/before"));
  update_confirm();
  THAT(gone_soon() && app_is("fresh"));
  update_confirm();   /* at each screen: nothing more */

  /* closed during its first start, then fine */
  installed_as_this("fresh", "");
  THAT(update_settle() && !update_settle() && !update_just_back());
  update_confirm();
  THAT(gone_soon() && app_is("fresh"));

  /* twice without a screen: the old one comes back, whole, and says so */
  installed_as_this("fresh", "assets/deep/er/new.txt");
  int before = restarts;
  THAT(update_settle() && !update_settle() && restarts == before);
  THAT(!update_settle() && restarts == before + 1 && app_is_old() && !holds("assets/deep/er/new.txt", "fresh"));
  THAT(holds("sce_sys/package/head.bin", "keep") && !holds("sce_sys/livearea/contents/template.xml", "fresh"));
  THAT(!update_settle() && update_just_back() && !update_just_back() && !in_data("update"));

  /* the same without its package: what the new one had alone stays, unused */
  installed_as_this("fresh", "");
  char path[400];
  snprintf(path, sizeof(path), "%s/data/update/VitaMoon-2.0.0.vpk", root);
  unlink(path);
  THAT(update_settle() && !update_settle() && !update_settle() && holds("eboot.bin", "old program") && holds("assets/gone.ttf", "old"));
  THAT(!update_settle() && update_just_back());

  /* the battery dies on the way back, after any number of files */
  for (int stop = 0; stop <= 4; stop++) {
    installed_as_this("fresh", "assets/deep/er/new.txt");
    update_settle();
    update_settle();
    static const char *const k_back[] = {"assets/gone.ttf", "assets/icon.png", "sce_sys/param.sfo", "eboot.bin"};
    char command[1200];
    snprintf(command, sizeof(command), "rm '%s/assets/deep/er/new.txt' '%s/sce_sys/livearea/contents/template.xml'", test_app, test_app);
    bool ok = system(command) == 0;
    for (int i = 0; i < stop; i++) {
      snprintf(command, sizeof(command), "mv '%s/data/update/before/%s' '%s/%s'", root, k_back[i], test_app, k_back[i]);
      ok = ok && system(command) == 0;
    }
    set_state("return", "v1.7.0", "2.0.0");
    char what[80];
    snprintf(what, sizeof(what), "way back stopped after %d files: finished at the next start", stop);
    CHECK(ok && !update_settle() && app_is_old(), what);
    THAT(!update_settle() && update_just_back());
  }

  /* nothing to go back to: this version goes on, and is not refused for ever */
  installed_as_this("fresh", "");
  snprintf(path, sizeof(path), "rm -rf '%s/data/update/before'", root);
  THAT(system(path) == 0 && update_settle() && !update_settle() && !update_settle() && holds("eboot.bin", "fresh"));
  update_confirm();
  gone_soon();
  snprintf(path, sizeof(path), "rm -rf '%s/data/update'", root);
  THAT(system(path) == 0 && !update_settle());

  /* a file damaged on its way to its place: read again, seen, put back */
  ready("fresh", "");
  strcpy(spoil, "icon.png");
  update_install();
  THAT(wait_end() == UPDATE_FAILED && update_why() == UPDATE_PUT_BACK && app_is_old() && !in_data("update/state.txt"));
  spoil[0] = 0;
  THAT(!locked && locked_writes == 0);   /* never before the folder was let go of */
}

/* The battery dies while the files change places: `kept` first renames done. */
static void test_interrupted(void) {
  for (int done = 0; done <= 5; done++) {
    ready("later", "");
    char vpk_path[400], next[400], now[400];
    snprintf(vpk_path, sizeof(vpk_path), "%s/data/update/VitaMoon-2.1.0.vpk", root);
    static vpk v;
    bool ok = vpk_open(&v, vpk_path);
    for (int i = 0, n = 0; ok && i < v.count; i++) {
      snprintf(next, sizeof(next), "%s/%s.new", test_app, v.file[i].name);
      snprintf(now, sizeof(now), "%s/%s", test_app, v.file[i].name);
      char folder[400];
      snprintf(folder, sizeof(folder), "mkdir -p \"$(dirname '%s')\"", next);
      ok = system(folder) == 0 && vpk_unpack(&v, i, next, NULL);
      if (n++ < done)
        ok = ok && rename(next, now) == 0;
    }
    vpk_close(&v);
    char state[400];
    snprintf(state, sizeof(state), "%s/data/update/state.txt", root);
    FILE *f = fopen(state, "w");
    fprintf(f, "ready\tv2.0.0\t2.1.0\n");
    fclose(f);
    int before = restarts;
    char what[80];
    snprintf(what, sizeof(what), "stopped after %d files: finished at the next start", done);
    CHECK(ok && !update_settle() && restarts == before + 1 && app_is("later"), what);
    THAT(!update_settle() && !in_data("update"));
  }
  /* the version that starts is the one installed */
  char state[400];
  snprintf(state, sizeof(state), "mkdir -p '%s/data/update' && printf 'done\\tv1.7.0\\t2.0.0\\n' > '%s/data/update/state.txt'", root, root);
  THAT(system(state) == 0 && update_settle());
  update_confirm();
  THAT(gone_soon());
  THAT(!update_settle());
  /* its package was deleted by hand: not tried for ever */
  snprintf(state, sizeof(state), "mkdir -p '%s/data/update' && printf 'ready\\tv1.7.0\\t2.0.0\\n' > '%s/data/update/state.txt'", root, root);
  THAT(system(state) == 0 && !update_settle() && !in_data("update/state.txt"));
}

static void test_daily(void) {
  config.check_versions = true;
  package("VMOON0001", "fresh", "");
  char sum[65];
  sum_of(file_data, file_size, sum);
  say_version(page, sizeof(page), "v2.1.0", sum);
  THAT(update_known() == NULL);
  asked[0] = 0;
  update_daily();
  for (int i = 0; i < 200 && !update_known(); i++)
    usleep(5000);
  THAT(update_known() && !strcmp(update_known(), "2.1.0"));
  asked[0] = 0;
  update_daily();   /* the same day: from its file */
  usleep(100 * 1000);
  THAT(!asked[0] && update_known());
  config.check_versions = false;
  THAT(update_known() == NULL);
}

/* A package cut or changed anywhere is refused, or read without harm. */
static void test_damaged(void) {
  package("VMOON0001", "fresh", "");
  char path[300];
  snprintf(path, sizeof(path), "%s/bad.vpk", root);
  srand(4);
  int whole = 0;
  for (int k = 0; k < 400; k++) {
    char *copy = malloc(file_size);
    memcpy(copy, file_data, file_size);
    size_t n = k % 3 ? file_size : (size_t)rand() % file_size;
    for (int j = 0; j < k % 4 + 1; j++)   /* its list, at the end, more often */
      copy[j % 2 ? (size_t)rand() % file_size : file_size - 1 - (size_t)rand() % 600] ^= (char)(1 << rand() % 8);
    FILE *f = fopen(path, "wb");
    fwrite(copy, 1, n, f);
    fclose(f);
    free(copy);
    static vpk v;
    char title[16];
    if (vpk_open(&v, path)) {
      bool ok = vpk_title(&v, title);
      for (int i = 0; i < v.count; i++)
        ok = vpk_unpack(&v, i, NULL, NULL) && ok;
      whole += ok;
      vpk_close(&v);
    }
  }
  char what[100];
  snprintf(what, sizeof(what), "400 damaged packages: %d read whole (a change in what is not used)", whole);
  CHECK(whole < 200, what);
}

/* Files that zlib still gives content of once all of them has been read: of a
 * little more than a multiple of 64 KB, very repetitive. */
static void test_repetitive(void) {
  char command[700], path[300];
  snprintf(path, sizeof(path), "%s/zeros.vpk", root);
  snprintf(command, sizeof(command),
           "python3 -c \"import zipfile; z = zipfile.ZipFile('%s', 'w', zipfile.ZIP_DEFLATED); "
           "[z.writestr('assets/%%d-%%d' %% (k, m), b'\\0' * (k * 65536 + m)) for k in range(4) for m in (0, 1, 2, 100, 257, 300, 1000)]; "
           "z.close()\"", path);
  static vpk v;
  int whole = 0;
  if (system(command) != 0 || !vpk_open(&v, path))
    exit(2);
  for (int i = 0; i < v.count; i++)
    whole += vpk_unpack(&v, i, NULL, NULL);
  char what[100];
  snprintf(what, sizeof(what), "%d repetitive files of %d read whole", whole, v.count);
  CHECK(v.count == 28 && whole == v.count, what);
  vpk_close(&v);
}

int main(void) {
  TEST_BEGIN("update from the app");
  scripts = getenv("TESTS_DIR") ? getenv("TESTS_DIR") : "tools/tests";
  if (!mkdtemp(root))
    return 2;
  snprintf(test_app, sizeof(test_app), "%s/app", root);
  snprintf(config.key_dir, sizeof(config.key_dir), "%s/data/", root);
  mkdir(config.key_dir, 0755);
  curl_global_init(CURL_GLOBAL_ALL);
  int listener = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t n = sizeof(at);
  bind(listener, (struct sockaddr *)&at, n);
  listen(listener, 8);
  getsockname(listener, (struct sockaddr *)&at, &n);
  port = ntohs(at.sin_port);
  snprintf(test_api, sizeof(test_api), "http://127.0.0.1:%d/api", port);
  pthread_t t;
  pthread_create(&t, NULL, serve, &listener);
  config.language = LANG_FR;
  old_app();
  package("VMOON0001", "fresh", "");
  test_ask();
  test_download();
  test_install();
  test_way_back();
  test_interrupted();
  test_daily();
  test_damaged();
  test_repetitive();
  update_stop();
  char command[128];
  snprintf(command, sizeof(command), "rm -rf %s", root);
  if (system(command) != 0)
    return 2;
  return TEST_END();
}
