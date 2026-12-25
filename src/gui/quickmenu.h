#ifndef QUICKMENU_H
#define QUICKMENU_H

/* In-game quick menu, opened with L + R + SELECT or three fingers on the
 * screen during a stream, used with the buttons or the finger. It is drawn
 * over the live picture by the display thread and driven by the input thread,
 * while the game keeps running on the PC; the game receives no button while it
 * is open. First what serves to play (display, statistics, keyboard, restart
 * the connection, pause, quit), then the measuring tools behind one row. The
 * decisions are in quickmenu_logic.h. */

#include <stdbool.h>
#include <stdint.h>

/* Menu thread, before a stream starts: the PC and the game shown in the
 * menu's header. */
void quickmenu_set_context(const char *host, const char *game);

/* Input thread, once per sample, before anything is sent to the PC: opens the
 * menu, handles its buttons and touches, and returns true while the
 * game must receive nothing (open, or closed with a button or a finger still down). */
typedef struct quickmenu_touch {
  int fingers;     /* on the front panel */
  int x, y;        /* the first one, in pixels of the screen */
} quickmenu_touch;
bool quickmenu_handle_input(uint32_t buttons, quickmenu_touch touch);

/* Input thread, when a stream starts: forgets an earlier menu. */
void quickmenu_reset(void);

/* Display thread: draws the menu over the frame when it is open. */
void quickmenu_draw(void);

/* Display thread: whether the menu is drawn over the game. */
bool quickmenu_is_open(void);

/* Menu thread, once the stream is paused or over: what was asked from the
 * menu, each returned once. */
bool quickmenu_take_quit_request(void);
bool quickmenu_take_restart_request(void);
bool quickmenu_take_config_changed(void);

#endif // QUICKMENU_H
