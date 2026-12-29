#include "wifi_rate.h"
#include "wifi_rate_logic.h"
#include "config.h"
#include "log.h"
#include "safe_file.h"

#include <psp2/net/netctl.h>

static wifi_rates list;
static bool loaded;

static void file_path(char *out, size_t n) {
  size_t l = strlen(config.key_dir);
  snprintf(out, n, "%s%swifi.txt", config.key_dir, l && config.key_dir[l - 1] == '/' ? "" : "/");
}

static void load(void) {
  if (loaded)
    return;
  loaded = true;
  char path[600], line[64];
  file_path(path, sizeof(path));
  FILE *f = safe_file_read(path);
  if (!f)
    return;
  while (fgets(line, sizeof(line), f))
    wifi_rates_line(&list, line);   /* the header is no line of the list */
  fclose(f);
}

static void save(void) {
  char path[600];
  file_path(path, sizeof(path));
  FILE *f = safe_file_write(path);
  if (!f)
    return;
  bool ok = fprintf(f, "%s\n", WIFI_RATES_HEADER) > 0;
  for (int i = 0; i < list.count && ok; i++)
    ok = fprintf(f, "%08x\t%d\n", (unsigned)list.rate[i].wifi, list.rate[i].kbps) > 0;
  if (!safe_file_done(f, path, ok))
    LOGW("route", "the bitrates of the Wi-Fi networks could not be saved");
}

static uint32_t wifi_now(void) {
  SceNetCtlInfo info;
  memset(&info, 0, sizeof(info));
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_SSID, &info) < 0 || !info.ssid[0])
    return 0;
  info.ssid[sizeof(info.ssid) - 1] = 0;
  return wifi_number(info.ssid);
}

void wifi_rate_keep(void) {
  uint32_t wifi = wifi_now();
  load();
  if (wifi && wifi_rates_keep(&list, wifi, config.away_auto_bitrate ? 0 : config.away_bitrate))
    save();
}

void wifi_rate_follow(void) {
  if (!config.away)
    return;
  uint32_t wifi = wifi_now();
  if (!wifi)
    return;
  load();
  const wifi_rate *known = wifi_rates_find(&list, wifi);
  if (known) {
    int kbps = known->kbps, before = config.away_bitrate;
    config.away_auto_bitrate = kbps == 0;
    if (kbps)
      config.away_bitrate = kbps;
    else
      config_apply_auto_bitrate(&config);
    if (config.away_bitrate != before)
      LOGI("route", "Away bitrate of this Wi-Fi: %d kb/s (was %d)", config.away_bitrate, before);
  }
  wifi_rate_keep();
}
