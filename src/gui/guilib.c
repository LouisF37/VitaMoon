#include "guilib.h"
#include "vita2d_smoothing.h"
#include "theme.h"

#include "../assets.h"
#include "../config.h"
#include "../platform.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>

#include <psp2/net/net.h>
#include <psp2/sysmodule.h>

#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/rtc.h>
#include <psp2/power.h>
#include "../i18n.h"
#include "moon.h"
#include "preview_hooks.h"
#include "../log.h"
#include <psp2/kernel/processmgr.h>


/* Icon font (stream indicators). All interface text uses theme_text(). */
vita2d_font *font;

/* ---------------- input helpers ---------------- */

static struct {
  bool down, ignore;
  int x0, y0, x, y;
} tap;

void gui_touch_reset(void) {
  tap.down = false;
  tap.ignore = true;   /* until the finger currently on the screen is lifted */
}

bool gui_touch_tap(const SceTouchData *touch, int *x, int *y) {
  if (touch->reportNum > 0) {
    if (tap.ignore)
      return false;
    int px = touch->report[0].x * WIDTH / 1920;
    int py = touch->report[0].y * HEIGHT / 1088;
    if (!tap.down) {
      tap.down = true;
      tap.x0 = px;
      tap.y0 = py;
    }
    tap.x = px;
    tap.y = py;
    return false;
  }
  tap.ignore = false;
  if (tap.down) {
    tap.down = false;
    if (abs(tap.x - tap.x0) < 24 && abs(tap.y - tap.y0) < 24) {
      *x = tap.x;
      *y = tap.y;
      return true;
    }
  }
  return false;
}

int read_buttons(void) {
    SceCtrlData pad = {0};
    static int old;
    static int hold_times;
    int curr, btn;

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceCtrlPeekBufferPositive(0, &pad, 1);

    if (pad.ly < 0x10) {
        pad.buttons |= SCE_CTRL_UP;
    } else if (pad.ly > 0xef) {
        pad.buttons |= SCE_CTRL_DOWN;
    }
    curr = pad.buttons;
    btn = pad.buttons & ~old;
    if (curr && old == curr) {
        hold_times += 1;
        if (hold_times >= 14) {       /* held: repeat every 4 frames */
            btn = curr;
            hold_times = 10;
            btn |= SCE_CTRL_HOLD;
        }
    } else {
        hold_times = 0;
        old = curr;
    }
    return btn;
}

/* ---------------- frames ---------------- */

/* Menus open sub-menus and dialogs from inside their own frame; tracking the
 * state keeps a frame from being presented twice (which showed a stale buffer
 * for one refresh). */
static bool frame_open = false;
static bool msaa_active = false;

/* Whether multisampling is in use (fixed when the graphics start). */
bool gui_msaa_active(void) {
  return msaa_active;
}

/* Menu frame times of the current page (gui_perf_page). */
static struct {
  const char *page;
  SceUInt64 since_us, last_end_us, start_us;
  uint32_t frames, slow, worst_us, first_us;
  uint64_t draw_total_us;
  uint32_t draw_worst_us;
} perf;

void gui_perf_page(const char *name) {
  if (perf.page != NULL && perf.frames > 0) {
    SceUInt64 span = perf.last_end_us - perf.since_us;
    LOGI("menu", "%s: first frame after %u ms, then %u frames in %u ms (%.1f a second), worst %u ms, "
         "%u over 20 ms; drawing %u ms on average, %u at most",
         perf.page, perf.first_us / 1000, perf.frames - 1, (unsigned)(span / 1000),
         span ? (perf.frames - 1) * 1000000.0 / span : 0.0, perf.worst_us / 1000, perf.slow,
         (unsigned)(perf.draw_total_us / perf.frames / 1000), perf.draw_worst_us / 1000);
  }
  /* A page's first frame counts from the last frame of the page before: the
   * wait between them is what the user sees as a freeze. NULL ends the
   * timing (a stream starts): the next page counts from its own start. */
  SceUInt64 from = perf.page != NULL ? perf.last_end_us : sceKernelGetProcessTimeWide();
  memset(&perf, 0, sizeof(perf));
  perf.page = name;
  perf.last_end_us = from;
}

void ui_start(void) {
  if (frame_open)
    return;
  frame_open = true;
  perf.start_us = sceKernelGetProcessTimeWide();
  vita2d_set_smoothing(true);   // the stream turns it off for its own frames (video/vita.c)
  vita2d_start_drawing();
  vita2d_clear_screen();
  theme_set_alpha(1.0f);
  theme_draw_background();
}

void ui_end(void) {
  if (!frame_open)
    return;
  frame_open = false;
  SceUInt64 built = sceKernelGetProcessTimeWide();
  vita2d_end_drawing();
  vita2d_wait_rendering_done();
  theme_end_frame();   // textures the frame used can go now
  vita2d_swap_buffers();
  if (perf.page != NULL) {
    SceUInt64 now = sceKernelGetProcessTimeWide();
    uint32_t frame_us = (uint32_t)(now - perf.last_end_us);
    uint32_t draw_us = (uint32_t)(built - perf.start_us);
    perf.last_end_us = now;
    if (perf.frames++ == 0) {
      perf.first_us = frame_us;   /* the frames after it are what the figures are about */
      perf.since_us = now;
    } else {
      if (frame_us > perf.worst_us) perf.worst_us = frame_us;
      if (frame_us > 20000) perf.slow++;
    }
    perf.draw_total_us += draw_us;
    if (draw_us > perf.draw_worst_us) perf.draw_worst_us = draw_us;
  }
}

/* ---------------- the waiting moon ---------------- */

static vita2d_texture *moon_sheet = NULL;

/* One picture of the moon (moon.h), its top-left corner at (x, y), scaled and
 * faded: the start-up screen's moon. */
void guilib_draw_moon(int phase, float x, float y, float scale, float alpha) {
  if (!moon_sheet) {
    char path[96];
    moon_sheet = vita2d_load_PNG_file(assets_path(path, sizeof(path), "moon.png"));
  }
  if (!moon_sheet || phase < 0 || phase > MOON_PHASES - 1 || alpha <= 0.0f)
    return;
  unsigned int a = alpha >= 1.0f ? 255u : (unsigned int)(alpha * 255.0f + 0.5f);
  vita2d_draw_texture_tint_part_scale(moon_sheet, x, y, phase * MOON_CELL, 0, MOON_CELL, MOON_CELL,
                                      scale, scale, RGBA8(255, 255, 255, a));
}

/* Frees the moon picture before a stream's video starts, so that the game runs
 * with the same memory as without it; the next wait loads it again. Called on
 * the menu thread after a frame was finished (ui_end waits for the GPU). */
void guilib_free_moon(void) {
  if (moon_sheet) {
    vita2d_free_texture(moon_sheet);
    moon_sheet = NULL;
  }
}

static bool display_ready = false;

void guilib_init_display(void) {
  if (display_ready)
    return;
  display_ready = true;
  /* 4x multisampling smooths rounded shapes and diagonal strokes (VitaRPS5
   * initialises vita2d the same way). The game's picture has no edge of ours to
   * smooth: its frames are drawn without it (vita2d_set_smoothing, video/vita.c). */
  SceUInt64 began = sceKernelGetProcessTimeWide();
  msaa_active = config.ui_msaa;
  vita2d_init_advanced_with_msaa(1 * 1024 * 1024,
                                 msaa_active ? SCE_GXM_MULTISAMPLE_4X : SCE_GXM_MULTISAMPLE_NONE);
  vita2d_set_clear_color(0xff000000);
  SceUInt64 graphics = sceKernelGetProcessTimeWide();
  theme_init_display();
  LOGI("app", "display: started at %u ms, graphics %u ms, sky and mark %u ms", (unsigned)(began / 1000),
       (unsigned)((graphics - began) / 1000), (unsigned)((sceKernelGetProcessTimeWide() - graphics) / 1000));
}

bool guilib_display_ready(void) {
  return display_ready;
}

void guilib_load_icons(void) {
  static bool done = false;
  if (done)
    return;
  done = true;
  /* From the memory, as the fonts of the texts: from its file, an icon not drawn
   * yet would be looked for in a folder that an update has let go of. */
  unsigned int size = 0;
  void *data = theme_read_asset("icons.ttf", &size);
  font = data ? vita2d_load_font_mem(data, size) : NULL;
  if (font) {
    // The stream's two icons (draw_indicators), rendered now rather than by the
    // display thread the first time the Wi-Fi weakens.
    vita2d_font_text_width(font, 64, ICON_NETWORK);
    vita2d_font_text_width(font, 48, ICON_SPRINTING);
    // Those of the menus, each at the one size it is drawn at.
    vita2d_font_text_width(font, ICON_STAR_SIZE, ICON_STAR);
    vita2d_font_text_width(font, ICON_SIZE, ICON_GAMEPAD ICON_DESKTOP ICON_HISTORY ICON_COG ICON_HELP ICON_POWER
                           ICON_WARN ICON_INFO);
    vita2d_font_text_width(font, ICON_SMALL, ICON_PLAY ICON_PLUS ICON_CHECK);
  }
}

/* Everything at once; the start-up screen (splash.c) does the same in steps
 * first, and then this has nothing left to do. */
void guilib_init(void) {
  guilib_init_display();
  guilib_load_icons();
  theme_load_fonts();
  theme_prewarm((SceUInt64)-1, NULL);
}
