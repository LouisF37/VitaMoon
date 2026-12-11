/*
 * Connection warning over the stream (netwarn.h): in words, a pill at the top
 * in the middle with signal bars in the colour of the cause; then a small sign
 * in the top right corner; or, in the Line style, a thin bar across the top.
 * No pulsing (the icon of 1.6 blinked in the bottom left corner).
 */
#include "netwarn.h"
#include "theme.h"
#include "../config.h"
#include "../i18n.h"

#define SCREEN_W 960

static const char *words(int level) {
  return level >= 2 ? tr("No picture from the PC") : tr("Weak connection");
}

void netwarn_prepare_text(void) {
  theme_prepare_text(TS_SMALL, words(1));
  theme_prepare_text(TS_SMALL, words(2));
}

void netwarn_draw(int level, bool phrase, int style, bool stats_shown) {
  if (level <= 0)
    return;
  unsigned int color = level >= 2 ? TH_ERR : TH_WARN;
  int bars = level >= 2 ? 0 : 1;
  theme_set_alpha(1.0f);
  if (style == NET_INDICATOR_LINE) {
    theme_rect(0, 0, SCREEN_W, 3, color);
    return;
  }
  if (phrase) {
    const char *text = words(level);
    static const char *measured = NULL;   /* measured once per text (and language) */
    static int text_w = 0;
    if (text != measured) {
      text_w = theme_text_width(TS_SMALL, text);
      measured = text;
    }
    float w = 14 + 18 + 10 + text_w + 16;
    float x = (SCREEN_W - w) / 2.0f;
    float y = stats_shown ? 46 : 10;
    theme_rounded_rect(x, y, w, 30, 15, TH_PANEL);
    theme_rounded_outline(x, y, w, 30, 15, (color & 0x00FFFFFF) | (150u << 24));
    theme_signal(x + 14, y + 22, bars, color);
    theme_text(x + 14 + 18 + 10, y + 20, TH_TEXT, TS_SMALL, text);
  } else {
    float x = SCREEN_W - 10 - 36, y = 10;
    theme_rounded_rect(x, y, 36, 26, 13, TH_PANEL);
    theme_rounded_outline(x, y, 36, 26, 13, (color & 0x00FFFFFF) | (150u << 24));
    theme_signal(x + 9, y + 20, bars, color);
  }
}
