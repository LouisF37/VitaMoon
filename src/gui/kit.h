/*
 * This file is part of Moonlight Embedded.
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * The parts every screen of VitaMoon 2.0 is made of: one grid, one frame
 * around what is selected, one kind of row, one side sheet, one message. The
 * buttons mean the same everywhere: the arrows only move, X opens, O goes
 * back, triangle gives the options of what is selected, L and R change tab.
 * Everything that can be selected is also a zone to touch, the hints at the
 * bottom of the screen included.
 */
#pragma once

#include "theme.h"
#include "../config.h"

#include <stdbool.h>
#include <stddef.h>

/* ---- the two layouts (Settings > Look > Menus) ---- */
/* Classic: the menu on the left, frames around the rows, the detail in a card.
 * Plain: tabs at the top that L and R turn from everywhere, one frame only, the
 * one of the selection. The sections are written once: the grid, the rows and
 * the card below know the difference. */
#define K_PLAIN       (config.menu_layout == MENU_PLAIN)

/* ---- the grid (960 x 544) ---- */
#define K_MENU_X      24
#define K_MENU_W      176
#define K_MENU_Y      64
#define K_MENU_STEP   56
#define K_MENU_H      48
#define K_RULE_X      (K_PLAIN ? 0 : 216)
#define K_X           (K_PLAIN ? 24 : 232)     /* left edge of the content */
#define K_PAGE_X      232     /* ... of the full screens (adding a PC, the report), the same in both */
#define K_PAGE_W      (K_RIGHT - K_PAGE_X)
#define K_RIGHT       936
#define K_W           (K_RIGHT - K_X)
#define K_TOP         64      /* lists and cards start here, level with the menu... */
#define K_TOP_UNDER   112     /* ... or under tabs, or the title of a page that the menu does not name */
#define K_BOTTOM      480     /* ... and end here: the hints stay apart */
#define K_TITLE_BASE  84      /* baseline of such a title */
#define K_ROW_H       48
#define K_ROW_STEP    56
#define K_LIST_W      (K_PLAIN ? 440 : 344)
#define K_LIST_H      (K_BOTTOM - K_TOP)
/* Under tabs, seven rows: whole ones, down to K_BOTTOM. */
#define K_TIGHT_H     46
#define K_TIGHT_STEP  54
#define K_TIGHT_LIST  (6 * K_TIGHT_STEP + K_TIGHT_H)
#define K_CARD_X      (K_PLAIN ? 492 : 604)
#define K_CARD_W      (K_PLAIN ? 464 : 332)
#define K_CARD_PAD    20
#define K_SHEET_X     568
#define K_SHEET_Y     64
#define K_SHEET_W     368
#define K_HINT_BASE   524

/* ---- colours (they follow the theme) ---- */
#define KC_PANEL      theme_alpha(th_pal.panel, 178)   /* the sky shows through a little */
#define KC_ROW_ON     RGBA8(255, 255, 255, 26)     /* over the panel, for the selected row */
#define KC_EDGE       RGBA8(255, 255, 255, 26)
#define KC_LINE       RGBA8(255, 255, 255, 23)
#define KC_SCRIM      theme_alpha(TH_INK, 184)

/* ---- what the user does ---- */

/* Zones: a page numbers its own from 0 (below K_ZONE_MENU). */
#define K_ZONE_MENU   0x1000
#define K_ZONE_HINT   0x2000

typedef struct {
  unsigned pressed;   /* SCE_CTRL_*: just pressed; the arrows repeat while held */
  int tap;            /* the zone touched, -1: none */
} kit_input;

/* Reads the buttons and the front screen, for the frame drawn last. A touch on
 * a hint counts as its button; a finger that slides up or down moves as the
 * arrows do. */
void kit_read(kit_input *in);
bool kit_confirm(const kit_input *in);
bool kit_cancel(const kit_input *in);
/* A place to touch, declared while drawing. */
void kit_zone(int id, float x, float y, float w, float h);

/* ---- frames ---- */

/* Opens a frame (background, zones and frame of the selection forgotten) and
 * ends it (message at the bottom, frame of the selection, then the screen). */
void kit_begin(void);
void kit_end(void);
/* What the sheets and messages are drawn over: the page they were opened
 * from, drawn with nothing selected. */
typedef void (*kit_page_draw)(void);
void kit_set_page(kit_page_draw draw);
kit_page_draw kit_page(void);

/* The white frame around what is selected; it glides from one place to the
 * next. Called once a frame by whoever draws the selected thing. */
void kit_select(float x, float y, float w, float h, float r);
/* The next frame of the selection appears where it is, without gliding. */
void kit_select_jump(void);

/* What is drawn from here on cannot be touched (the section that fades away),
 * until it is called with false. */
void kit_ghost(bool on);

/* A value on its way to another, at this pace a frame (0.38: a third of the way
 * and more); there at once when the transitions are turned off. */
float kit_glide(float from, float to, float pace);

/* A value that follows its target, frame after frame, by key. */
float kit_follow(int key, float target);

/* ---- pieces ---- */

void kit_panel(float x, float y, float w, float h, float r);
void kit_icon(const char *icon, float cx, float cy, int size, unsigned int color);
int  kit_icon_width(const char *icon, int size);
/* The title of a page inside a section. The sections have none: the menu says
 * where one is. */
void kit_title(const char *title);
/* Text in a pill of the top bar, before the Wi-Fi; dot: a colour, 0 for none.
 * from: it never starts before this x (0: right after the name). */
void kit_pill(const char *text, unsigned int dot, float from);
/* The card on the right, as tall as what it says: `bottom` is the baseline that
 * would come after its last line. It is drawn first; it grows at once and
 * shrinks smoothly, so that no text is ever out of it. */
void kit_card(float y, float bottom);
/* The same text on its own, ending at `right`; returns its width. */
int  kit_chip(const char *text, unsigned int dot, float right, float cy, int max_w);
/* Small green (or `color`) label in its own shape; returns its width. */
int  kit_tag(float x, float cy, const char *text, unsigned int color);
/* A button; main: filled with the theme's colour. Returns its width. */
int  kit_button(int zone, float x, float y, float h, const char *icon, const char *label, bool main, bool on);
int  kit_button_width(const char *icon, const char *label);
/* A number in a disc: the steps of an explanation. */
void kit_step(float x, float cy, int number);
/* Text on several lines of `line` px; returns the baseline after the last. */
float kit_text(float x, float base, int size, unsigned int color, const char *text, int max_w, int max_lines, float line);
/* The same baseline, nothing drawn: to know how tall a card must be. */
float kit_text_end(float base, int size, const char *text, int max_w, int max_lines, float line);
/* "Label ........ value" with a line under it, in a card. */
void kit_pair(float x, float y, float w, const char *label, const char *value);
void kit_bar(float x, float y, float w, float h, float part);
/* Row of hints from x; each one can be touched. */
void kit_hints(const theme_hint_item *items, int count, float x);

typedef struct {
  const char *label;
  const char *sub;             /* a second, smaller line; NULL: none */
  const char *value;           /* on the right */
  unsigned int value_color;    /* 0: the usual one */
  unsigned int dot;            /* a coloured dot before the label; 0: none */
  const char *icon;            /* an icon before the label; NULL: none */
  const char *tag;             /* "Recommended", after the label */
  int toggle;                  /* 1 + (0 or 1); 0: no switch */
  int radio;                   /* 1 + (0 or 1); 0: none */
  bool chevron, disabled, danger, on;
} kit_row_look;

void kit_row(int zone, float x, float y, float w, float h, const kit_row_look *look);

/* ---- a list that scrolls by whole rows ---- */
typedef struct {
  int count, at;               /* rows, the selected one */
  float row_h, step;
  float x, y, w, h;            /* where it is shown */
  float scroll;                /* animated */
  bool placed;
  bool page;                   /* the list of a section: its x and w are the layout's */
} kit_list;

/* Up and down: true when the selection moved. */
bool kit_list_move(kit_list *l, unsigned pressed);
/* Between the two, the rows are cut to the list's place; kit_list_y() gives
 * the top of row i, kit_list_seen() says whether it shows. */
void kit_list_begin(kit_list *l);
float kit_list_y(const kit_list *l, int i);
bool kit_list_seen(const kit_list *l, int i);
void kit_list_end(kit_list *l);

/* ---- the side sheet ---- */
typedef enum { SHEET_ACTION, SHEET_TOGGLE, SHEET_VALUE, SHEET_DANGER, SHEET_HEADING, SHEET_GAP } sheet_kind;
typedef struct {
  int id;                      /* > 0 */
  sheet_kind kind;
  const char *label;
  char value[64];
  bool on;
} sheet_row;

/* Shows the sheet until a row is chosen (its id) or O (0). `at`: the row
 * selected first (its id, 0 for the first one). `again`: it was open already,
 * so it does not slide in. */
int kit_sheet(const char *title, const char *sub, const sheet_row *rows, int count, int at, bool again);

typedef struct {
  const char *label;
  const char *desc;            /* NULL: a plain list */
  bool recommended;
} kit_choice;

/* The values of a setting; returns the one chosen, or -1. */
int kit_pick(const char *title, const char *sub, const kit_choice *choices, int count, int current);

/* ---- messages ---- */
typedef enum { MSG_INFO, MSG_QUESTION, MSG_WARNING } kit_msg;

/* A message with its buttons (three at most), the last one being the main one.
 * Returns the button chosen, or -1 for O. `at`: the one selected first. */
int kit_message(kit_msg kind, const char *title, const char *text, const char *const buttons[], int count, int at);
/* An error with "Close". */
void kit_error(const char *title, const char *format, ...);
/* A question: true for `yes`. `careful`: what is asked cannot be undone, so
 * the other button is the one selected first. */
bool kit_ask(const char *title, const char *text, const char *yes, bool careful);
/* A line at the bottom of the screen for a few seconds; nothing waits for it. */
void kit_toast(const char *format, ...);
/* One frame saying what is being done, before something that takes a moment. */
void kit_busy(const char *text);
