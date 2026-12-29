/*
 * The test of an option during a game (option_test_logic.h), and the net under
 * the options on trial: a game that ends badly with one of them turns it off.
 * Menu thread.
 */
#pragma once

#include <stdbool.h>

typedef enum { TRY_NOTHING, TRY_SIGNAL, TRY_DIRECT, TRY_LOW_LATENCY, TRY_COUNT } tried_option;

/* Asked in Settings > Advanced: it begins with the next game. */
void option_test_ask(tried_option which);
tried_option option_test_asked(void);
const char *option_test_name(tried_option which);

/* A game starts; ten times a second while it is played; it is over, the menus
 * are back: says the result, if there is one, and turns the option on when the
 * user wants it. */
void option_test_drop(void);   /* another game starts: the one that was paused is over */
/* The test asked for, or under way, is that of this option. */
bool option_test_wants(tried_option which);
void option_test_begin(void);
void option_test_tick(void);
void option_test_end(void);

/* ---- the net ---- */

/* A stream starts, or a trial option is turned on in it: a mark is left on the
 * card, taken away by trial_held() when the picture has come for a minute, or
 * when the stream ends as it should. */
void trial_begin(void);
void trial_seen(unsigned ms);   /* pictures have come for so long since the last call */
void trial_held(void);
/* At the start of VitaMoon: the mark is still there, the last game ended badly
 * with an option on trial. They are all turned off. */
bool trial_failed(void);
