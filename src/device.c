#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <ini.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>

#include "device.h"
#include "route.h"
#include "device_name.h"
#include "debug.h"
#include "config.h"
#include "log.h"
#include "safe_file.h"
#include "text.h"

#define DEVICE_FILE "device.ini"


#define INT(v) atoi((v))
#define BOOL(v) strcmp((v), "true") == 0
#define write_int(fd, key, value) fprintf(fd, "%s = %d\n", key, value)
#define write_bool(fd, key, value) fprintf(fd, "%s = %s\n", key, value ? "true" : "false");
#define write_string(fd, key, value) fprintf(fd, "%s = %s\n", key, value)

// Renames a PC: its folder (keys, settings) follows the new name. Names that
// are not plain folder names (a path separator, "." or "..") are refused.
bool rename_device(device_info_t *info, const char *new_name) {
  if (!device_name_valid(new_name) || find_device(new_name))
    return false;
  char old_dir[512], new_dir[512];
  snprintf(old_dir, sizeof(old_dir), "%s%s", config.key_dir, info->name);
  snprintf(new_dir, sizeof(new_dir), "%s%s", config.key_dir, new_name);
  int ret = sceIoRename(old_dir, new_dir);
  if (ret < 0) {
    vita_debug_log("rename_device: %s -> %s failed: 0x%x\n", old_dir, new_dir, ret);
    return false;
  }
  devices_lock();
  snprintf(info->name, sizeof(info->name), "%s", new_name);
  devices_unlock();
  save_device_info(info);
  return true;
}

bool remove_device(const char *in_list) {
  // A copy: the menus give the name kept in the list, whose place the next PC
  // takes below. Up to 2.0.0-rc.2 the folder of that one was deleted, its
  // pairing with it, and the folder of the PC to forget stayed.
  char name[sizeof(((device_info_t *)0)->name)];
  TEXT_SET(name, in_list);
  // Its folder is emptied below: never for a name that would point elsewhere.
  if (!device_name_valid(name))
    return false;
  int idx = -1;
  for (int i = 0; i < known_devices.count; i++) {
    if (!strcmp(known_devices.devices[i].name, name)) {
      idx = i;
      break;
    }
  }
  if (idx == -1) {
    vita_debug_log("remove_device: device %s not found\n", name);
    return false;
  }
  // Remove from the array
  devices_lock();
  for (int i = idx; i < known_devices.count - 1; i++) {
    known_devices.devices[i] = known_devices.devices[i + 1];
  }
  known_devices.count--;
  devices_unlock();

  // Remove from disk
  char dir_path[512];
  snprintf(dir_path, sizeof(dir_path), "%s/%s", config.key_dir, name);
  char file_path[512];
  device_file_path(file_path, name);
  sceIoRemove(file_path); // Deletes device.ini
  // Delete every file in the folder before removing the folder. Again when it is
  // not empty yet: files deleted while a folder is read can make it miss some.
  bool gone = false;
  for (int tries = 0; tries < 3 && !gone; tries++) {
    SceIoDirent dirent;
    memset(&dirent, 0, sizeof(dirent));
    SceUID dfd = sceIoDopen(dir_path);
    if (dfd < 0)
      break;
    while (sceIoDread(dfd, &dirent) > 0) {
      if (strcmp(dirent.d_name, ".") != 0 && strcmp(dirent.d_name, "..") != 0) {
        char full_path[sizeof(dir_path) + sizeof(dirent.d_name) + 1];
        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, dirent.d_name);
        sceIoRemove(full_path);
      }
      memset(&dirent, 0, sizeof(dirent));
    }
    sceIoDclose(dfd);
    gone = sceIoRmdir(dir_path) >= 0;
  }
  if (gone)
    LOGI("host", "%s forgotten", name);
  else
    LOGW("host", "%s forgotten, but its folder could not be emptied", name);
  return true;
}


device_infos_t known_devices = {0};

static pthread_mutex_t devices_mutex = PTHREAD_MUTEX_INITIALIZER;
void devices_lock(void) { pthread_mutex_lock(&devices_mutex); }
void devices_unlock(void) { pthread_mutex_unlock(&devices_mutex); }

device_info_t* find_device(const char *name) {
  // TODO: mutex
  for (int i = 0; i < known_devices.count; i++) {
    if (!strcmp(name, known_devices.devices[i].name)) {
      return &known_devices.devices[i];
    }
  }
  return NULL;
}

void device_file_path(char *out, const char *dir) {
  snprintf(out, 512, "%s%s/%s", config.key_dir, dir, DEVICE_FILE);
}

static int device_ini_handle(void *out, const char *section, const char *name,
                             const char *value) {
  device_info_t *info = out;

  if (strcmp(name, "paired") == 0) {
    info->paired = BOOL(value);
  } else if (strcmp(name, "internal") == 0) {
    TEXT_SET(info->internal, value);
  } else if (strcmp(name, "external") == 0) {
    TEXT_SET(info->external, value);
  } else if (strcmp(name, "mac") == 0) {
    TEXT_SET(info->mac, value);
  } else if (strcmp(name, "port") == 0) {
    info->port = INT(value);
  } else if (strcmp(name, "host") == 0) {   // since 2.0.0-rc.3
    TEXT_SET(info->host, value);
  }
  // "prefer_external" (up to 1.5) is no longer read: the Connection setting
  // chooses the address (route.h).
  return 1;
}

device_info_t* append_device(device_info_t *info) {
  if (find_device(info->name)) {
    vita_debug_log("append_device: device %s is already in the list\n", info->name);
    return NULL;
  }
  devices_lock();
  if (known_devices.size == 0) {
    vita_debug_log("append_device: allocating memory for the initial device list...\n");
    known_devices.devices = malloc(sizeof(device_info_t) * 4);
    if (known_devices.devices == NULL) {
      vita_debug_log("append_device: failed to allocate memory for the initial device list\n");
      devices_unlock();
      return NULL;
    }
    known_devices.size = 4;
  } else if (known_devices.size == known_devices.count) {
    vita_debug_log("append_device: the device list is full, resizing...\n");
    //if (known_devices.size == 64) {
    //  return false;
    //}
    size_t new_size = sizeof(device_info_t) * (known_devices.size * 2);
    device_info_t *tmp = realloc(known_devices.devices, new_size);
    if (tmp == NULL) {
      vita_debug_log("append_device: failed to resize the device list\n");
      devices_unlock();
      return NULL;
    }
    known_devices.devices = tmp;
    known_devices.size *= 2;
  }
  device_info_t *p = &known_devices.devices[known_devices.count];

  snprintf(p->name, sizeof(p->name), "%s", info->name);
  p->paired = info->paired;
  snprintf(p->internal, sizeof(p->internal), "%s", info->internal);
  snprintf(p->external, sizeof(p->external), "%s", info->external);
  snprintf(p->mac, sizeof(p->mac), "%s", info->mac);
  TEXT_SET(p->host, info->host);
  p->port = info->port;
  vita_debug_log("append_device: device %s is added to the list\n", p->name);

  known_devices.count++;
  devices_unlock();
  return p;
}

bool update_device(device_info_t *info) {
  device_info_t *p = find_device(info->name);
  if (p == NULL) {
    return false;
  }

  devices_lock();
  p->paired = info->paired;
  snprintf(p->internal, sizeof(p->internal), "%s", info->internal);
  // A PC added again (search, typed address) comes with no Internet address:
  // the saved one is kept.
  if (info->external[0])
    snprintf(p->external, sizeof(p->external), "%s", info->external);
  if (info->host[0])
    TEXT_SET(p->host, info->host);
  p->port = info->port;
  devices_unlock();
  return true;
}

void load_all_known_devices() {
  //struct stat st;
  device_info_t info;

  SceUID dfd = sceIoDopen(config.key_dir);
  if (dfd < 0) {
    return;
  }
  do {
    SceIoDirent ent = {0};
    if (sceIoDread(dfd, &ent) <= 0) {
      break;
    }
    if (strcmp(".", ent.d_name) == 0 || strcmp("..", ent.d_name) == 0) {
      continue;
    }
    if (!SCE_S_ISDIR(ent.d_stat.st_mode)) {
      continue;
    }

    memset(&info, 0, sizeof(device_info_t));
    TEXT_SET(info.name, ent.d_name);
    if (!load_device_info(&info)) {
      continue;
    }
    append_device(&info);
  } while(true);

  sceIoDclose(dfd);
  return;
}

void device_learn_host(device_info_t *info, const char *host) {
  if (!device_host_usable(host) || device_same_host(info->host, host))
    return;
  devices_lock();
  TEXT_SET(info->host, host);
  devices_unlock();
  save_device_info(info);
}

bool load_device_info(device_info_t *info) {
  char path[512] = {0};
  device_file_path(path, info->name);
  vita_debug_log("load_device_info: reading %s\n", path);

  // for backward compatibility
  info->port = 47989;
  safe_file_recover(path);
  int ret = ini_parse(path, device_ini_handle, info);
  if (!ret) {
    vita_debug_log("load_device_info: device found (%d):\n", ret);
    vita_debug_log("load_device_info:   info->name = %s\n", info->name);
    vita_debug_log("load_device_info:   info->paired = %s\n", info->paired ? "true" : "false");
    vita_debug_log("load_device_info:   info->internal = %s\n", info->internal);
    char external_log[64];
    vita_debug_log("load_device_info:   info->external = %s\n",
                   route_address_for_log(info->external, external_log, sizeof(external_log)));
    vita_debug_log("load_device_info:   info->port= %d\n", info->port);
    return true;
  } else {
    vita_debug_log("load_device_info: ini_parse returned %d\n", ret);
    return false;
  }
}

void save_device_info(const device_info_t *info) {
  char path[512] = {0};
  device_file_path(path, info->name);
  vita_debug_log("save_device_info: device file path: %s\n", path);

  // The MAC is no longer looked up via ARP; only the one in info->mac is saved.

  FILE* fd = safe_file_write(path);
  if (!fd) {
    LOGE("host", "%s is not saved: its file could not be opened", info->name);
    return;
  }

  vita_debug_log("save_device_info: paired = %s\n", info->paired ? "true" : "false");
  write_bool(fd, "paired", info->paired);

  vita_debug_log("save_device_info: internal = %s\n", info->internal);
  write_string(fd, "internal", info->internal);

  char external_log[64];
  vita_debug_log("save_device_info: external = %s\n",
                 route_address_for_log(info->external, external_log, sizeof(external_log)));
  write_string(fd, "external", info->external);

  vita_debug_log("save_device_info: mac = %s\n", info->mac);
  write_string(fd, "mac", info->mac);

  vita_debug_log("save_device_info: port = %d\n", info->port);
  write_int(fd, "port", info->port);

  if (info->host[0])
    write_string(fd, "host", info->host);

  if (!safe_file_done(fd, path, true))
    LOGE("host", "%s is not saved: its file could not be written", info->name);
}
