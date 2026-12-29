/*
 * One line said over the game for a few seconds, at the bottom of the screen:
 * how to open the in-game menu, the battery that runs low, the test of an
 * option that goes on. Asked from any thread, drawn by the display thread.
 */
#pragma once

#include <stdbool.h>

/* The characters of what may be said, rendered before the stream: the display
 * thread must not render any (menu thread). */
void gamesay_prepare(void);
/* Takes the place of what was there. */
void gamesay(const char *text, unsigned ms);
void gamesay_clear(void);
/* Something is there, or fades away. */
bool gamesay_active(void);
void gamesay_draw(void);
