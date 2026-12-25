#pragma once
#include <stdbool.h>
#include <vita2d.h>

#include <psp2/touch.h>

#define WIDTH 960
#define HEIGHT 544

/* The icon font (icons.ttf: only the icons below, tools/art/make_icons.py). It draws them at about
 * 0.6 of its size: 28 gives icons of about 17 px. vita2d keeps each icon at
 * the first size it is drawn with, so each is only used at one. */
#define ICON_SIZE         28
#define ICON_GAMEPAD      "\xef\x84\x9b"   /* U+F11B */
#define ICON_DESKTOP      "\xef\x84\x88"   /* U+F108 */
#define ICON_HISTORY      "\xef\x87\x9a"   /* U+F1DA */
#define ICON_COG          "\xef\x80\x93"   /* U+F013 */
#define ICON_HELP         "\xef\x81\x99"   /* U+F059 */
#define ICON_POWER        "\xef\x80\x91"   /* U+F011 */
#define ICON_WARN         "\xef\x81\xb1"   /* U+F071 */
#define ICON_INFO         "\xef\x81\x9a"   /* U+F05A */
#define ICON_SMALL        20
#define ICON_PLAY         "\xef\x81\x8b"   /* U+F04B */
#define ICON_PLUS         "\xef\x81\xa7"   /* U+F067 */
#define ICON_CHECK        "\xef\x80\x8c"   /* U+F00C */
#define ICON_STAR_SIZE    22
#define ICON_STAR         "\xef\x80\x85"   /* U+F005, favourite games */
/* Over the game (video/vita.c). */
#define ICON_NETWORK      "\xef\xa6\x8c"
#define ICON_SPRINTING    "\xeF\xa5\xaD"

/* The icon font, for the menus (kit_icon) and the stream's indicators. All
 * the text goes through theme_text(). */
extern vita2d_font *font;

/* Added to the buttons while one is held down (read_buttons repeats them). */
#define SCE_CTRL_HOLD 0x80000000

/* Front-panel tap: true on the frame the finger is lifted without having
 * moved, with the screen position of the tap. */
bool gui_touch_tap(const SceTouchData *touch, int *x, int *y);
/* Ignores the touch in progress (call when a screen opens). */
void gui_touch_reset(void);

/* Frame brackets: ui_start() begins a frame and draws the background,
 * ui_end() presents it. Both do nothing when called twice in a row. */
void ui_start(void);
void ui_end(void);

/* Menu smoothness, logged per page: the page now drawn is `name` (a literal);
 * the figures of the page before (frames, worst frame, drawing time) go to
 * the log. NULL logs them without starting another page. */
void gui_perf_page(const char *name);
int read_buttons(void);

/* Whether 4x multisampling is in use (chosen when the app starts). */
bool gui_msaa_active(void);

/* One picture of the moon (moon.h): top-left corner, scale, opacity. */
void guilib_draw_moon(int phase, float x, float y, float scale, float alpha);
/* Frees it (before a stream's video starts). */
void guilib_free_moon(void);

/* Everything the menus need. In parts for the start-up screen (splash.c):
 * vita2d and what the first frame needs, then the icon font. */
void guilib_init(void);
void guilib_init_display(void);
bool guilib_display_ready(void);
void guilib_load_icons(void);

#include "theme.h"
#include "moon.h"
