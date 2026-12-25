#ifndef GUI_NETWARN_H
#define GUI_NETWARN_H
/* Drawing of the connection warning over the stream (the choice of what to
 * show is in src/video/net_indicator_logic.h; src/video/vita.c calls this from
 * its display thread). Separate so that the UI preview draws it too. */
#include <stdbool.h>

/* level: 1 poor (orange), 2 no picture (red). style: NET_INDICATOR_PILL or
 * NET_INDICATOR_LINE (config.h). phrase: in words, else the sign in the corner.
 * below: what the statistics take at the top of the screen, in pixels. */
void netwarn_draw(int level, bool phrase, int style, int below);

/* Menu thread, before a stream: the glyphs of its words, rendered ahead. */
void netwarn_prepare_text(void);

#endif
