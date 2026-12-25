/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * New versions of VitaMoon; see update.h.
 */
#include "update.h"
#include "app_info.h"
#include "config.h"
#include "i18n.h"
#include "log.h"
#include "vpk.h"

#include <curl/curl.h>
#include <openssl/evp.h>
#include <pthread.h>

#include <psp2/appmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

/* The tests put a folder and a server of their own in the place of these. */
#ifndef UPDATE_APP
#define UPDATE_APP    "ux0:app/" APP_TITLE_ID
#define UPDATE_API    "https://api.github.com/repos/LouisF37/VitaMoon/releases"
#define UPDATE_ROOTS  ASSET_PREFIX "roots.pem"
#define UPDATE_BY     "https"
#endif
#ifndef ASSET_PREFIX
#define ASSET_PREFIX "app0:assets/"
#endif
#define VITA_ROOTS "vs0:data/external/cert/CA_LIST.cer"
#define ANSWER_MAX (512 * 1024)   /* eight versions with their notes: 70 KB in December 2026 */

/* ---------------- files ---------------- */

static void data_path(char *out, size_t n, const char *file) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%.400s%s%s", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/", file);
}

/* update/<version>.vpk */
static void package_path(char *out, size_t n, const char *version_text) {
  char file[80];
  snprintf(file, sizeof(file), "update/VitaMoon-%.31s.vpk", version_text);
  data_path(out, n, file);
}

static bool there(const char *path) {
  SceIoStat st;
  return sceIoGetstat(path, &st) >= 0;
}

/* Betas count when they were asked for, and for those who play one. */
static bool betas_count(void) {
  version mine;
  return config.check_betas || (version_parse(VERSION_TEXT, &mine) && mine.stage != 3);
}

/* ---------------- GitHub ---------------- */

typedef struct {
  char *text;
  size_t size;
} answer;

static size_t take(void *data, size_t size, size_t count, void *user) {
  answer *a = user;
  size_t n = size * count;
  if (a->size + n >= ANSWER_MAX)
    return 0;   /* not what was asked for: the request stops */
  memcpy(a->text + a->size, data, n);
  a->size += n;
  a->text[a->size] = 0;
  return n;
}

static int stop_asked(void *user, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
  const volatile bool *stop = user;
  return stop && *stop;
}

/* What every request has: the certificate checked against the authorities that
 * come with VitaMoon, encryption all the way, an end when nothing comes. */
static CURL *request(const char *url, const volatile bool *stop) {
  CURL *curl = curl_easy_init();
  if (!curl)
    return NULL;
  curl_easy_setopt(curl, CURLOPT_URL, url);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "VitaMoon");
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
  curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, UPDATE_BY);
  curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, UPDATE_BY);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
  curl_easy_setopt(curl, CURLOPT_CAINFO, UPDATE_ROOTS);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 300L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, stop_asked);
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)stop);
  return curl;
}

/* An authority that GitHub may use one day and VitaMoon does not know: the
 * list of the Vita is tried then. The check itself is never left out. */
static CURLcode perform(CURL *curl) {
  CURLcode ret = curl_easy_perform(curl);
  if (ret == CURLE_PEER_FAILED_VERIFICATION || ret == CURLE_SSL_CACERT_BADFILE) {
    LOGI("update", "certificate not known (%s), tried with the Vita's list", curl_easy_strerror(ret));
    curl_easy_setopt(curl, CURLOPT_CAINFO, VITA_ROOTS);
    CURLcode again = curl_easy_perform(curl);
    ret = again == CURLE_SSL_CACERT_BADFILE ? CURLE_PEER_FAILED_VERIFICATION : again;
  }
  return ret;
}

static update_failure why_of(CURLcode ret) {
  return ret == CURLE_PEER_FAILED_VERIFICATION || ret == CURLE_SSL_CONNECT_ERROR ? UPDATE_NOT_SAFE
         : ret == CURLE_HTTP_RETURNED_ERROR || ret == CURLE_WRITE_ERROR          ? UPDATE_ODD_ANSWER
                                                                                 : UPDATE_NO_ANSWER;
}

/* Asks for the last version. False when there is no usable answer (*why). */
static bool ask(update_offer *out, const volatile bool *stop, update_failure *why) {
  answer a = {.text = malloc(ANSWER_MAX)};
  static const char *const k_languages[LANG_COUNT] = {[LANG_EN] = "en", [LANG_FR] = "fr", [LANG_ES] = "es"};
  bool betas = betas_count(), ok = false;
  *why = UPDATE_NO_ANSWER;
  char url[160];
  snprintf(url, sizeof(url), "%s%s", UPDATE_API, betas ? "?per_page=8" : "/latest");
  CURL *curl = a.text ? request(url, stop) : NULL;
  if (curl) {
    a.text[0] = 0;
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, take);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &a);
    CURLcode ret = perform(curl);
    if (ret != CURLE_OK) {
      long code = 0;
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
      LOGI("update", "GitHub gave no answer: %s (%ld)", curl_easy_strerror(ret), code);
      *why = why_of(ret);
    } else if (!update_choose(a.text, betas, k_languages[config.language], out)) {
      LOGW("update", "GitHub's answer has no version in it (%u bytes)", (unsigned)a.size);
      *why = UPDATE_ODD_ANSWER;
    } else {
      LOGI("update", "last version published%s: %s, %u bytes", betas ? ", betas included" : "", out->version, (unsigned)out->size);
      ok = true;
    }
    curl_easy_cleanup(curl);
  }
  free(a.text);
  return ok;
}

static bool newer(const char *text) {
  version last, mine;
  return version_parse(text, &last) && version_parse(VERSION_TEXT, &mine) && version_compare(&last, &mine) > 0;
}

/* ---------------- once a day ---------------- */

static struct {
  char newest[32];           /* of the file, or of the answer */
  char day[16];
  volatile bool answered;
  char answer[32];
} daily;

static bool pthread_go(pthread_t *thread, void *(*run)(void *), bool detached) {
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 0x20000);
  if (detached)
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  bool ok = pthread_create(thread, &attr, run, NULL) == 0;
  pthread_attr_destroy(&attr);
  return ok;
}

static void *daily_main(void *arg) {
  (void)arg;
  sceKernelChangeThreadPriority(sceKernelGetThreadId(), 180);
  sceKernelDelayThread(5 * 1000 * 1000);   /* the menus and the PC come first */
  static update_offer found;
  update_failure why;
  if (ask(&found, NULL, &why)) {
    snprintf(daily.answer, sizeof(daily.answer), "%s", found.version);
    daily.answered = true;
  }
  return NULL;
}

void update_daily(void) {
  if (!config.check_versions)
    return;
  char path[512], line[64] = "", day[16] = "";
  data_path(path, sizeof(path), "new_version.txt");
  FILE *f = fopen(path, "r");
  if (f) {
    if (fgets(line, sizeof(line), f))
      sscanf(line, "%15[0-9-]\t%31[^\r\n]", day, daily.newest);
    fclose(f);
  }
  SceDateTime now;
  if (sceRtcGetCurrentClockLocalTime(&now) < 0)
    return;
  snprintf(daily.day, sizeof(daily.day), "%04u-%02u-%02u", now.year % 10000u, now.month % 100u, now.day % 100u);
  pthread_t thread;
  if (strcmp(day, daily.day) != 0)
    pthread_go(&thread, daily_main, true);
}

static void remember(const char *text) {
  snprintf(daily.newest, sizeof(daily.newest), "%s", text);
  char path[512];
  data_path(path, sizeof(path), "new_version.txt");
  FILE *f = daily.day[0] ? fopen(path, "w") : NULL;
  if (f) {
    fprintf(f, "%s\t%s\n", daily.day, daily.newest);
    fclose(f);
  }
}

const char *update_known(void) {
  if (daily.answered) {   /* taken on the menus' thread, written for the rest of the day */
    daily.answered = false;
    remember(daily.answer);
  }
  version last;
  return config.check_versions && newer(daily.newest) && version_parse(daily.newest, &last) &&
         (last.stage == 3 || betas_count()) ? daily.newest : NULL;
}

/* ---------------- one job at a time, for the page ---------------- */

static struct {
  pthread_t thread;
  bool created;
  volatile bool stop;
  volatile int state;        /* update_state */
  volatile int why;
  volatile uint32_t done, all;
  update_offer offer;
} job;

static void job_end(void) {
  if (job.created)
    pthread_join(job.thread, NULL);
  job.created = false;
}

static void job_start(update_state state, void *(*run)(void *)) {
  job.stop = true;
  job_end();
  job.stop = false;
  job.done = 0;
  job.all = 0;
  job.state = state;
  job.created = pthread_go(&job.thread, run, false);
  if (!job.created) {
    job.why = UPDATE_NO_ANSWER;
    job.state = UPDATE_FAILED;
  }
}

static void fail(update_failure why) {
  job.why = why;
  __sync_synchronize();
  job.state = job.stop ? UPDATE_IDLE : UPDATE_FAILED;
}

static void *ask_main(void *arg) {
  (void)arg;
  update_failure why;
  if (!ask(&job.offer, &job.stop, &why)) {
    fail(why);
    return NULL;
  }
  __sync_synchronize();
  job.state = newer(job.offer.version) ? UPDATE_OFFERED : UPDATE_LATEST;
  return NULL;
}

void update_ask(void) {
  job_start(UPDATE_ASKING, ask_main);
}

/* ---- download ---- */

typedef struct {
  FILE *f;
  EVP_MD_CTX *sum;
  bool written, longer;      /* longer: than GitHub said */
} landing;

static size_t land(void *data, size_t size, size_t count, void *user) {
  landing *l = user;
  size_t n = size * count;
  l->longer = job.done + n > job.all;
  if (job.stop || l->longer)
    return 0;
  l->written = fwrite(data, 1, n, l->f) == n;
  if (!l->written)
    return 0;
  EVP_DigestUpdate(l->sum, data, n);
  job.done += (uint32_t)n;
  return n;
}

/* The app's files, twice (those in use and the new ones), and the package. */
static bool room_for(uint32_t package) {
  uint64_t all = 0, left = 0;
  if (sceAppMgrGetDevInfo("ux0:", &all, &left) < 0)
    return true;   /* not known: a full card is met on the way */
  return left > (uint64_t)package * 4;
}

/* The package on the card is VitaMoon's. */
static bool package_good(const char *path) {
  static vpk v;
  char title[16] = "";
  bool ok = vpk_open(&v, path) && vpk_title(&v, title) && strcmp(title, APP_TITLE_ID) == 0 && vpk_find(&v, "eboot.bin") >= 0;
  vpk_close(&v);
  return ok;
}

static void empty_folder(const char *path) {
  SceUID d = sceIoDopen(path);
  if (d < 0)
    return;
  static char names[16][64];
  int count = 0;
  SceIoDirent ent;
  memset(&ent, 0, sizeof(ent));
  while (count < 16 && sceIoDread(d, &ent) > 0) {
    if (ent.d_name[0] != '.' && strlen(ent.d_name) < sizeof(names[0]))
      strcpy(names[count++], ent.d_name);
    memset(&ent, 0, sizeof(ent));
  }
  sceIoDclose(d);
  for (int i = 0; i < count; i++) {
    char file[640];
    snprintf(file, sizeof(file), "%.500s/%.63s", path, names[i]);
    sceIoRemove(file);
  }
}

static void *download_main(void *arg) {
  (void)arg;
  char folder[512], path[560], part[570];
  data_path(folder, sizeof(folder), "update");
  package_path(path, sizeof(path), job.offer.version);
  snprintf(part, sizeof(part), "%s.part", path);
  sceIoMkdir(folder, 0777);
  empty_folder(folder);
  job.all = job.offer.size;
  if (!room_for(job.offer.size)) {
    fail(UPDATE_CARD_FULL);
    return NULL;
  }
  landing l = {.f = fopen(part, "wb"), .sum = EVP_MD_CTX_new(), .written = true};
  CURL *curl = l.f && l.sum ? request(job.offer.url, &job.stop) : NULL;
  update_failure why = l.f ? UPDATE_NO_ANSWER : UPDATE_NOT_WRITTEN;
  bool ok = false;
  if (curl) {
    EVP_DigestInit_ex(l.sum, EVP_sha256(), NULL);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, land);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &l);
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 128L * 1024);
    CURLcode ret = perform(curl);
    ok = ret == CURLE_OK;
    if (!ok) {
      LOGW("update", "download stopped at %u of %u bytes: %s", (unsigned)job.done, (unsigned)job.all, curl_easy_strerror(ret));
      why = l.longer ? UPDATE_DAMAGED : !l.written ? UPDATE_CARD_FULL : job.done ? UPDATE_CUT : why_of(ret);
    }
    curl_easy_cleanup(curl);
  }
  if (l.f && fclose(l.f) != 0 && ok) {
    ok = false;
    why = UPDATE_CARD_FULL;
  }
  if (ok) {
    unsigned char sum[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    char said[65] = "";
    EVP_DigestFinal_ex(l.sum, sum, &n);
    for (unsigned int i = 0; i < n && i < 32; i++)
      snprintf(said + i * 2, 3, "%02x", sum[i]);
    ok = job.done == job.offer.size && (!job.offer.sha256[0] || strcmp(said, job.offer.sha256) == 0) && package_good(part) &&
         sceIoRename(part, path) >= 0;
    why = UPDATE_DAMAGED;
    LOGI("update", "%s downloaded, %u bytes, sum %.16s...: %s", job.offer.version, (unsigned)job.done, said,
         ok ? "the one published" : "refused");
  }
  if (l.sum)
    EVP_MD_CTX_free(l.sum);
  if (!ok) {
    sceIoRemove(part);
    fail(why);
    return NULL;
  }
  __sync_synchronize();
  job.state = UPDATE_READY;
  return NULL;
}

void update_download(void) {
  job_start(UPDATE_DOWNLOADING, download_main);
}

/* ---- installation ---- */

/* update/state.txt: "ready" once all the new files are written next to the old
 * ones, "done" once they have taken their place; then the version left and the
 * new one. */
static bool state_write(const char *word, const char *from, const char *to) {
  char path[512];
  data_path(path, sizeof(path), "update/state.txt");
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  bool ok = fprintf(f, "%s\t%s\t%s\n", word, from, to) > 0;
  return fclose(f) == 0 && ok;
}

static bool state_read(char word[16], char from[32], char to[32]) {
  char path[512], line[128] = "";
  data_path(path, sizeof(path), "update/state.txt");
  FILE *f = fopen(path, "r");
  if (!f)
    return false;
  bool ok = fgets(line, sizeof(line), f) && sscanf(line, "%15s %31s %31s", word, from, to) == 3;
  fclose(f);
  return ok;
}

static void make_folders(const char *path) {
  char folder[400];
  snprintf(folder, sizeof(folder), "%s", path);
  for (char *p = folder + strlen(UPDATE_APP) + 1; (p = strchr(p, '/')) != NULL; p++) {
    *p = 0;
    sceIoMkdir(folder, 0777);
    *p = '/';
  }
}

static bool copy_over(const char *from, const char *to) {
  FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
  char *room = malloc(64 * 1024);
  bool ok = in && out && room;
  size_t n;
  while (ok && (n = fread(room, 1, 64 * 1024, in)) > 0)
    ok = fwrite(room, 1, n, out) == n;
  ok = ok && !ferror(in);
  if (out && fclose(out) != 0)
    ok = false;
  if (in)
    fclose(in);
  free(room);
  return ok;
}

/* The new file takes the place of the old one: by its name, at once; by its
 * content when the system keeps the old one open. */
static bool place(const char *name) {
  char now[360], next[370], old[370];
  snprintf(now, sizeof(now), "%s/%s", UPDATE_APP, name);
  snprintf(next, sizeof(next), "%s.new", now);
  snprintf(old, sizeof(old), "%s.old", now);
  if (!there(next))
    return true;   /* placed already, before an interruption */
  sceIoRemove(old);
  bool had = there(now);
  int ret = had ? sceIoRename(now, old) : 0;
  if (ret >= 0) {
    ret = sceIoRename(next, now);
    if (ret >= 0) {
      sceIoRemove(old);
      return true;
    }
    if (had)
      sceIoRename(old, now);
  }
  LOGI("update", "%s cannot be renamed (0x%08x): written over", name, (unsigned)ret);
  if (!copy_over(next, now))
    return false;
  sceIoRemove(next);
  return true;
}

/* Every file in its place, the program last: until then the old one starts. */
static bool place_all(const vpk *v) {
  int program = vpk_find(v, "eboot.bin");
  for (int i = 0; i < v->count; i++)
    if (i != program && !place(v->file[i].name))
      return false;
  return place("eboot.bin");
}

/* What the old version had in assets and the new one no longer has. */
static void drop_leftovers(const vpk *v) {
  static char names[VPK_FILES][64];
  int count = 0;
  char folder[300];
  snprintf(folder, sizeof(folder), "%s/assets", UPDATE_APP);
  SceUID d = sceIoDopen(folder);
  if (d < 0)
    return;
  SceIoDirent ent;
  memset(&ent, 0, sizeof(ent));
  while (count < VPK_FILES && sceIoDread(d, &ent) > 0) {
    if (ent.d_name[0] != '.' && strlen(ent.d_name) < sizeof(names[0]))
      strcpy(names[count++], ent.d_name);
    memset(&ent, 0, sizeof(ent));
  }
  sceIoDclose(d);
  for (int i = 0; i < count; i++) {
    char inside[80], path[360];
    snprintf(inside, sizeof(inside), "assets/%.63s", names[i]);
    snprintf(path, sizeof(path), "%s/%s", UPDATE_APP, inside);
    if (vpk_find(v, inside) < 0 && sceIoRemove(path) >= 0)
      LOGI("update", "%s is no longer used: deleted", inside);
  }
}

static void unpacked(uint32_t bytes) {
  job.done += bytes;
}

static void *install_main(void *arg) {
  (void)arg;
  static vpk v;
  char path[560], file[370];
  package_path(path, sizeof(path), job.offer.version);
  bool ok = vpk_open(&v, path);
  update_failure why = UPDATE_DAMAGED;
  job.all = v.total;
  int i = 0;
  for (; ok && i < v.count; i++) {
    snprintf(file, sizeof(file), "%s/%s.new", UPDATE_APP, v.file[i].name);
    make_folders(file);
    ok = vpk_unpack(&v, i, file, unpacked);
    why = UPDATE_CARD_FULL;
  }
  if (ok)
    ok = state_write("ready", VERSION_TEXT, job.offer.version);
  if (!ok) {   /* the files in use were not touched */
    LOGE("update", "%s could not be unpacked", i ? v.file[i - 1].name : path);
    for (int k = 0; k < i; k++) {
      snprintf(file, sizeof(file), "%s/%s.new", UPDATE_APP, v.file[k].name);
      sceIoRemove(file);
    }
    vpk_close(&v);
    fail(why);
    return NULL;
  }
  ok = place_all(&v);
  if (ok) {
    drop_leftovers(&v);
    state_write("done", VERSION_TEXT, job.offer.version);
    LOGI("update", "%s installed over %s, %d files", job.offer.version, VERSION_TEXT, v.count);
  } else {
    LOGE("update", "the files could not all be put in place");
  }
  vpk_close(&v);
  job.why = UPDATE_NOT_WRITTEN;
  __sync_synchronize();
  job.state = ok ? UPDATE_INSTALLED : UPDATE_FAILED;
  return NULL;
}

void update_install(void) {
  job_start(UPDATE_INSTALLING, install_main);
}

update_state update_get_state(void) {
  return (update_state)job.state;
}

update_failure update_why(void) {
  return (update_failure)job.why;
}

const update_offer *update_offered(void) {
  return &job.offer;
}

float update_progress(void) {
  uint32_t all = job.all;
  float part = all ? (float)job.done / (float)all : 0.0f;
  return part > 1.0f ? 1.0f : part;
}

void update_stop(void) {
  job.stop = true;
  job_end();
  job.state = UPDATE_IDLE;
}

bool update_restart(void) {
  LOGI("update", "starting %s", job.offer.version);
  sceKernelDelayThread(1200 * 1000);   /* the log reaches the card */
  int ret = sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
  LOGE("update", "the new version could not be started (0x%08x)", (unsigned)ret);
  return false;
}

/* ---------------- at start-up ---------------- */

static bool just_done = false;

bool update_just_done(void) {
  bool yes = just_done;
  just_done = false;
  return yes;
}

bool update_settle(void) {
  char word[16] = "", from[32] = "", to[32] = "", folder[512], path[560];
  if (!state_read(word, from, to))
    return false;
  data_path(folder, sizeof(folder), "update");
  if (!strcmp(word, "ready")) {
    /* stopped while the files were changing places: they still can */
    static vpk v;
    package_path(path, sizeof(path), to);
    bool have = vpk_open(&v, path), ok = have && place_all(&v);
    if (ok)
      drop_leftovers(&v);
    vpk_close(&v);
    if (!have) {   /* the package is gone: nothing more can be done from here */
      data_path(path, sizeof(path), "update/state.txt");
      sceIoRemove(path);
    }
    LOGW("update", "update to %s interrupted, finished now: %s", to, ok ? "done" : "failed");
    if (ok && state_write("done", from, to))
      sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
    return false;
  }
  version mine, wanted;
  bool updated = version_parse(VERSION_TEXT, &mine) && version_parse(to, &wanted) && version_compare(&mine, &wanted) == 0;
  LOGI("update", "%s, updated from %s%s", VERSION_TEXT, from, updated ? "" : ": not the version expected");
  /* the package is only needed while the new version has not started */
  empty_folder(folder);
  sceIoRmdir(folder);
  just_done = updated;
  return updated;
}
