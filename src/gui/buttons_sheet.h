/*
 * The sheet where each button of the Vita gets what it sends to the game: for
 * every game (Settings > Controls > Buttons) or for one (its options).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* text: input/buttons.h, in and out; its size is that of config.buttons. */
void buttons_sheet(const char *title, const char *sub, char *text, size_t n);
/* The same for all the games: config.buttons, the swap of L and R and the file
 * of buttons, which are one choice. */
void buttons_sheet_all(void);
/* What every game uses, in a few words. */
const char *buttons_all_name(void);
/* The usual layout with L and R swapped, as a text. */
const char *buttons_swapped_text(void);
