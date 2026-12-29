#include "gamesay.h"
#include "theme.h"
#include "../i18n.h"
#include "../option_test.h"

#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define SCREEN_W 960
#define SCREEN_H 544
#define FADE_US 250000.0f

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
  char text[160];
  SceUInt64 from, until;
  int width;               /* measured by the display thread, once per text; 0: not yet */
} say;

void gamesay_prepare(void) {
  char sample[200];
  snprintf(sample, sizeof(sample), "%s 0123456789 %% L + R + SELECT", tr("Menu of the game: %s"));
  theme_prepare_text(TS_SMALL, sample);
  theme_prepare_text(TS_SMALL, tr("Battery: %d %% left"));
  theme_prepare_text(TS_SMALL, tr("Battery: %d %% left. Save your game."));
  char names[200];
  snprintf(names, sizeof(names), "%s %s %s %s %s", option_test_name(TRY_SIGNAL), option_test_name(TRY_DIRECT),
           option_test_name(TRY_LOW_LATENCY), tr("on"), tr("off"));
  theme_prepare_text(TS_SMALL, names);
  theme_prepare_text(TS_SMALL, tr("Test of %s: part %d of 3, %s"));
  theme_prepare_text(TS_SMALL, tr("Test of %s: over. The result comes when you leave the game."));
}

void gamesay(const char *text, unsigned ms) {
  pthread_mutex_lock(&lock);
  snprintf(say.text, sizeof(say.text), "%s", text);
  say.from = sceKernelGetProcessTimeWide();
  say.until = say.from + ms * 1000ULL;
  say.width = 0;
  pthread_mutex_unlock(&lock);
}

void gamesay_clear(void) {
  pthread_mutex_lock(&lock);
  say.until = 0;
  pthread_mutex_unlock(&lock);
}

bool gamesay_active(void) {
  pthread_mutex_lock(&lock);
  bool yes = say.until > sceKernelGetProcessTimeWide();
  pthread_mutex_unlock(&lock);
  return yes;
}

void gamesay_draw(void) {
  char text[sizeof(say.text)];
  pthread_mutex_lock(&lock);
  SceUInt64 now = sceKernelGetProcessTimeWide(), from = say.from, until = say.until;
  if (now < until) {
    memcpy(text, say.text, sizeof(text));
    if (!say.width)
      say.width = theme_text_width(TS_SMALL, text);
  }
  int width = say.width;
  pthread_mutex_unlock(&lock);
  if (now >= until)
    return;
  float in = (float)(now - from) / FADE_US, out = (float)(until - now) / FADE_US;
  float alpha = in < out ? in : out;
  theme_set_alpha(alpha > 1.0f ? 1.0f : alpha);
  float w = (float)width + 36, x = (SCREEN_W - w) / 2.0f, y = SCREEN_H - 50;
  theme_rounded_rect(x, y, w, 34, 17, TH_PANEL);
  theme_rounded_outline(x, y, w, 34, 17, TH_PANEL_EDGE);
  theme_text(x + 18, y + 23, TH_TEXT, TS_SMALL, text);
  theme_set_alpha(1.0f);
}
