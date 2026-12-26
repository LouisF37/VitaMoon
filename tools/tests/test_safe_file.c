/*
 * PC-side test of the files that must not be lost (src/safe_file.c) and of the
 * list of the PCs (src/device.c), on a folder of the PC, with the two ways the
 * Vita renames: its system refuses a name that exists; its C library deletes the
 * file that has it first, whether or not there is one to put in its place.
 */
#include "test.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "config.h"
#include "device.h"
#include "device_name.h"
#include "safe_file.h"

#include <psp2/io/dirent.h>

CONFIGURATION config;
static char dir[200];

/* ---------------- the Vita's file calls, on the PC's ---------------- */

int safe_test_mkdir(const char *path);
int safe_test_is_folder(const char *path);
int safe_test_rename(const char *from, const char *to);
void safe_test_no_more_files(bool on);

static int refuse_rename = 0;   /* the app is closed just before this one */

int sceIoRename(const char *from, const char *to) {
  if (refuse_rename || access(to, F_OK) == 0)
    return -1;
  return safe_test_rename(from, to);
}
/* rename() of the C library, as read in the code of _rename_r() */
int vita_rename(const char *from, const char *to) {
  unlink(to);
  return sceIoRename(from, to);
}

static DIR *open_dir;
SceUID sceIoDopen(const char *path) {
  open_dir = opendir(path);
  return open_dir ? 5 : -1;
}
int sceIoDread(SceUID fd, SceIoDirent *out) {
  struct dirent *e = readdir(open_dir);
  if (!e)
    return 0;
  snprintf(out->d_name, sizeof(out->d_name), "%s", e->d_name);
  char path[600];
  snprintf(path, sizeof(path), "%s%s", config.key_dir, e->d_name);
  out->d_stat.st_mode = safe_test_is_folder(path) ? SCE_S_IFDIR : SCE_S_IFREG;
  return 1;
}
int sceIoDclose(SceUID fd) { return closedir(open_dir); }
int sceIoRemove(const char *path) { return unlink(path); }
int sceIoRmdir(const char *path) { return rmdir(path); }

void vita_debug_log(const char *format, ...) {}
void log_write(int level, const char *tag, const char *format, ...) {}
const char *route_address_for_log(const char *address, char *out, size_t n) { out[0] = 0; return out; }

/* ---------------- */

static const char *in_dir(const char *name) {
  static char path[4][600];
  static int turn = 0;
  turn = (turn + 1) % 4;
  snprintf(path[turn], sizeof(path[0]), "%s/%s", dir, name);
  return path[turn];
}

static bool there(const char *name) { return access(in_dir(name), F_OK) == 0; }

static bool holds(const char *name, const char *text) {
  char got[200] = "";
  FILE *f = safe_file_read(in_dir(name));
  if (!f)
    return false;
  got[fread(got, 1, sizeof(got) - 1, f)] = 0;
  fclose(f);
  return strcmp(got, text) == 0;
}

static void put(const char *name, const char *text) {
  FILE *f = fopen(in_dir(name), "wb");
  fputs(text, f);
  fclose(f);
}

static bool save(const char *name, const char *text) {
  FILE *f = safe_file_write(in_dir(name));
  return f && safe_file_done(f, in_dir(name), fputs(text, f) >= 0);
}

static void test_files(void) {
  CHECK(save("a.txt", "one") && holds("a.txt", "one") && !there("a.txt.new"), "a first file");
  CHECK(save("a.txt", "two") && holds("a.txt", "two") && !there("a.txt.new"), "replaced");

  /* the app closed while the new content was being written */
  FILE *f = safe_file_write(in_dir("a.txt"));
  fputs("thr", f);
  fclose(f);
  CHECK(holds("a.txt", "two"), "closed while writing: the file is as it was");
  CHECK(save("a.txt", "four") && holds("a.txt", "four"), "and what was left does not stop the next save");

  /* the app closed between the old file and the new one */
  refuse_rename = 1;
  CHECK(!save("a.txt", "five") && !there("a.txt") && there("a.txt.new"), "closed between the two");
  refuse_rename = 0;
  CHECK(holds("a.txt", "five") && !there("a.txt.new"), "the new content takes its place at the next reading");

  /* a full card */
  f = safe_file_write(in_dir("a.txt"));
  fputs("si", f);
  CHECK(!safe_file_done(f, in_dir("a.txt"), false) && holds("a.txt", "five") && !there("a.txt.new"),
        "not whole: the file is as it was");
  CHECK(safe_file_read(in_dir("none.txt")) == NULL, "no file: nothing");

  /* a file that is there but cannot be opened, here for want of a free place */
  safe_test_no_more_files(true);
  f = safe_file_read(in_dir("a.txt"));
  safe_test_no_more_files(false);
  CHECK(f == NULL && holds("a.txt", "five"), "a file that cannot be opened for now is not touched");
}

static device_info_t *add(const char *name, const char *address) {
  device_info_t d;
  memset(&d, 0, sizeof(d));
  snprintf(d.name, sizeof(d.name), "%s", name);
  snprintf(d.internal, sizeof(d.internal), "%s", address);
  d.paired = true;
  d.port = 47989;
  char key[300];
  safe_test_mkdir(in_dir(name));
  snprintf(key, sizeof(key), "%s/key.pem", name);
  put(key, name);
  device_info_t *kept = append_device(&d);
  save_device_info(kept);
  return kept;
}

static void start_again(void) {
  known_devices.count = 0;
  load_all_known_devices();
}

static void test_devices(void) {
  add("SALON", "192.0.2.1");
  add("BUREAU", "192.0.2.2");
  add("CHAMBRE", "192.0.2.3");
  /* as the menus do: the name given is the one in the list */
  CHECK(remove_device(known_devices.devices[0].name), "the first of three PCs is forgotten");
  CHECK(!there("SALON"), "its folder is gone");
  CHECK(there("BUREAU/key.pem") && there("BUREAU/device.ini") && there("CHAMBRE/key.pem"), "the others keep theirs");
  start_again();
  CHECK(known_devices.count == 2 && !find_device("SALON") && find_device("BUREAU")->paired && find_device("CHAMBRE")->paired,
        "at the next start too");
  CHECK(remove_device(known_devices.devices[1].name) && known_devices.count == 1, "the last of the list");

  /* the name the PC announces */
  device_info_t *pc = &known_devices.devices[0];
  char name[256];
  snprintf(name, sizeof(name), "%s", pc->name);
  device_learn_host(pc, "MINI-PC");
  CHECK(rename_device(pc, "Mon PC"), "renamed");
  start_again();
  pc = find_device("Mon PC");
  CHECK(pc && !strcmp(pc->host, "MINI-PC") && pc->paired, "a renamed PC keeps the name it announces");
  device_learn_host(pc, "PC\nexternal = 203.0.113.9");
  CHECK(!strcmp(pc->host, "MINI-PC"), "a name on two lines is not kept");
  start_again();
  pc = find_device("Mon PC");
  CHECK(pc && !pc->external[0], "and writes nothing in its file");
  snprintf(pc->external, sizeof(pc->external), "%s", "203.0.113.7");
  device_info_t again;
  memset(&again, 0, sizeof(again));
  snprintf(again.name, sizeof(again.name), "%s", "Mon PC");
  snprintf(again.internal, sizeof(again.internal), "%s", "192.0.2.9");
  CHECK(update_device(&again) && !strcmp(pc->external, "203.0.113.7") && !strcmp(pc->host, "MINI-PC"),
        "found again: what the search does not know is kept");

  CHECK(device_same_host("MINI-PC", "mini-pc.local") && device_same_host("MINI-PC.local", "MINI-PC.local"), "the same PC");
  CHECK(!device_same_host("MINI-PC", "MINI-PC2.local") && !device_same_host("", "") && !device_same_host("MINI", "MINI-PC"),
        "another PC");
}

int main(void) {
  TEST_BEGIN("files that must not be lost, and the PCs");
  char template[] = "/tmp/vitamoon-safe-XXXXXX";
  if (!mkdtemp(template))
    return 1;
  snprintf(dir, sizeof(dir), "%s", template);
  snprintf(config.key_dir, sizeof(config.key_dir), "%.100s/", dir);
  test_files();
  test_devices();
  char clean[300];
  snprintf(clean, sizeof(clean), "rm -rf '%s'", dir);
  if (system(clean) != 0)
    return 1;
  return TEST_END();
}
