#include "assets.h"
#include "app_info.h"

#include <stdio.h>

#ifndef ASSET_PREFIX
#define ASSET_PREFIX "app0:assets/"
#endif

static bool on_card = false;

const char *assets_folder(void) {
  return on_card ? "ux0:app/" APP_TITLE_ID "/assets/" : ASSET_PREFIX;
}

const char *assets_path(char *out, unsigned size, const char *file) {
  snprintf(out, size, "%s%s", assets_folder(), file);
  return out;
}

void assets_moved(bool moved) {
  on_card = moved;
}
